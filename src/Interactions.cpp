// Interactions.cpp — pressing E near an object: find it, fly the camera in, animate it, fly back.
#include <algorithm>
#include <cfloat>
#include <cmath>

#include "Audio.h"
#include "Features.h"
#include "Helpers.h"

namespace {
constexpr float kPi = 3.14159265359f;
constexpr float kCameraEaseSeconds = 0.9f;   // camera flies in / out in this time
constexpr float kMinDuration = 0.1f;         // guards against a zero animation duration
}  // namespace

// REQ: interaction only inside the object's own distance AND its own viewing angle.
// Looks at every object of the room and returns the index of the nearest one the player
// may use right now, or -1 if there is none. Each object has its own range and view angle.
int findObjectToInteract(const GameState& g) {
    // While an interaction is already playing, nothing else can be picked.
    if (g.phase != InteractPhase::None) {
        return -1;
    }

    // While the room is switching, nothing can be picked.
    if (g.pendingRoom >= 0) {
        return -1;
    }

    // While the riddle, the win screen or the jump scare is on screen, nothing can be picked.
    if (g.riddleOpen || g.winScreen || g.scareTime >= 0.0f) {
        return -1;
    }

    // The player's position and facing direction, seen from above (X and Z only).
    glm::vec2 playerSpot(g.playerPos.x, g.playerPos.z);
    glm::vec3 forward3d = playerForward(g);
    glm::vec2 facing(forward3d.x, forward3d.z);

    // Remember the best object found so far.
    const std::vector<SceneObject>& objects = currentScene(g).objects;
    int bestIndex = -1;
    float bestDistance = FLT_MAX;

    for (size_t i = 0; i < objects.size(); ++i) {
        const SceneObject& object = objects[i];
        const Interaction& interaction = object.interaction;

        // Skip objects that cannot be used at all, are hidden by the quest, or are still locked.
        if (!interaction.enabled) {
            continue;
        }
        if (isObjectHidden(g, object) || isObjectLocked(g, object)) {
            continue;
        }

        // Check 1: is the player close enough? (horizontal distance to the object's position)
        glm::vec2 objectSpot(object.position.x, object.position.z);
        float distance = glm::length(objectSpot - playerSpot);
        if (distance > interaction.range) {
            continue;
        }

        // Check 2: is the player looking at it? Compare the facing direction with the
        // direction to the object's centre; the angle between them must be small enough.
        glm::vec3 center = object.worldCenter();
        glm::vec2 toObject(center.x - playerSpot.x, center.z - playerSpot.y);
        if (glm::length(toObject) > 0.001f) {
            float cosAngle = glm::dot(glm::normalize(toObject), facing);
            float cosLimit = std::cos(glm::radians(interaction.viewAngleDeg));
            if (cosAngle < cosLimit) {
                continue;
            }
        }

        // Both checks passed: keep it if it is the nearest so far.
        if (distance < bestDistance) {
            bestDistance = distance;
            bestIndex = int(i);
        }
    }
    return bestIndex;
}

// REQ: pressing E starts the interaction.
// Puts the object back at rest, remembers where the camera is now (so it can fly back
// later), switches to the "camera flies in" phase and plays the object's sound.
void startInteraction(GameState& g, int index) {
    SceneObject& object = currentScene(g).objects[size_t(index)];

    // Drop any horror pose: the interaction animates the object from its normal state.
    object.resetAnim();

    // Horror motion of this object restarts from rest afterwards and eases back in slowly.
    if (size_t(index) < g.hauntAngle.size()) {
        g.hauntAngle[size_t(index)] = 0.0f;
        g.hauntWeight[size_t(index)] = 0.0f;
    }

    // Start the first phase: the camera flies from its current pose to the object.
    g.activeObject = index;
    g.phase = InteractPhase::CameraIn;
    g.phaseTime = 0.0f;
    g.cameraBefore = g.camera;

    // Play the object's own sound, or the default one.
    std::string sound = object.interaction.sound;
    if (sound.empty()) {
        sound = "interact";
    }
    Audio::play(sound);
}

// REQ: rotate / swing / translate / scale / colour change.
// Sets the object's animation values for time t (seconds since the animation began).
// Each object chooses which animations it uses with the AnimFlags bits (see Scene.h).
void animateObject(SceneObject& o, float t) {
    const Interaction& it = o.interaction;
    float duration = std::max(it.duration, kMinDuration);

    // Start from rest, then add each chosen animation.
    o.resetAnim();

    // Rotate: keeps spinning around rotAxis at rotSpeedDeg degrees per second.
    if (it.anims & ANIM_ROTATE) {
        float angle = std::fmod(it.rotSpeedDeg * t, 360.0f);
        o.animRotDeg += it.rotAxis * angle;
    }

    // Swing: turns back and forth around rotAxis like a pendulum (sine wave).
    if (it.anims & ANIM_SWING) {
        float angle = it.swingAmpDeg * std::sin(2.0f * kPi * it.swingFreq * t);
        o.animRotDeg += it.rotAxis * angle;
    }

    // Translate: slides smoothly to translateBy during the first 40% of the time, then stays there.
    if (it.anims & ANIM_TRANSLATE) {
        float progress = smooth01(t / (0.4f * duration));
        o.animTranslate = it.translateBy * progress;
    }

    // Scale: grows to scaleTo and shrinks back to 1, once per second.
    if (it.anims & ANIM_SCALE) {
        float pulse = 0.5f - 0.5f * std::cos(2.0f * kPi * 1.0f * t);
        o.animScale = 1.0f + (it.scaleTo - 1.0f) * pulse;
    }

    // Colour: tint and glow fade in during the first 30% of the time.
    if (it.anims & ANIM_COLOR) {
        float progress = smooth01(t / (0.3f * duration));
        o.animTint = glm::mix(glm::vec3(1.0f), it.colorTo, progress);
        o.animEmissive = it.emissiveTo * progress;
    }
}

// REQ: camera flies to the object -> object animates -> camera returns -> object resets.
// Runs every frame while an interaction is playing and moves through three phases:
// CameraIn (0.9 s), Animate (the object's duration), CameraOut (0.9 s). Writes g.camera directly.
void updateInteraction(GameState& g, float dt) {
    // No interaction playing: nothing to do.
    if (g.phase == InteractPhase::None) {
        return;
    }

    // Safety: if the object index is no longer valid, stop the interaction.
    std::vector<SceneObject>& objects = currentScene(g).objects;
    if (g.activeObject < 0 || size_t(g.activeObject) >= objects.size()) {
        cancelInteraction(g);
        return;
    }
    SceneObject& object = objects[size_t(g.activeObject)];
    const Interaction& interaction = object.interaction;
    float duration = std::max(interaction.duration, kMinDuration);

    // The close-up camera pose defined for this object.
    CameraPose closeUp;
    closeUp.eye = interaction.camPos;
    closeUp.target = interaction.camTarget;
    closeUp.up = glm::vec3(0.0f, 1.0f, 0.0f);

    // Time spent in the current phase.
    g.phaseTime += dt;

    // ---- Phase 1: the camera glides from where it was to the close-up.
    if (g.phase == InteractPhase::CameraIn) {
        float progress = smooth01(g.phaseTime / kCameraEaseSeconds);
        g.camera = lerpPose(g.cameraBefore, closeUp, progress);

        // Arrived: start animating the object.
        if (g.phaseTime >= kCameraEaseSeconds) {
            g.phase = InteractPhase::Animate;
            g.phaseTime = 0.0f;
        }
        return;
    }

    // ---- Phase 2: the camera holds the close-up while the object animates.
    if (g.phase == InteractPhase::Animate) {
        g.camera = closeUp;
        animateObject(object, std::min(g.phaseTime, duration));

        // Animation finished: remember the final pose so it can ease back to rest.
        if (g.phaseTime >= duration) {
            g.animEnd = object;
            // Wrap the angle into -180..180 so the object turns back the short way round.
            g.animEnd.animRotDeg = wrap180(object.animRotDeg);
            g.phase = InteractPhase::CameraOut;
            g.phaseTime = 0.0f;

            // Let the quest react (for example the map is taken right here).
            onInteractionAnimated(g, g.activeObject);
        }
        return;
    }

    // ---- Phase 3: the camera glides back while the object eases back to rest.

    // Work out the normal camera pose for the current view: that is where we fly back to.
    CameraPose navigation;
    if (g.view == ViewMode::FirstPerson) {
        navigation = firstPersonCamera(g);
    } else if (g.view == ViewMode::ThirdPerson) {
        navigation = thirdPersonCamera(g);
    } else if (g.view == ViewMode::Top) {
        navigation = topViewCamera(g);
    } else if (g.view == ViewMode::Front) {
        navigation = frontViewCamera(g);
    } else {
        navigation = sideViewCamera(g);
    }

    // Blend the object from its final pose back to rest.
    float progress = smooth01(g.phaseTime / kCameraEaseSeconds);
    object.animTranslate = glm::mix(g.animEnd.animTranslate, glm::vec3(0.0f), progress);
    object.animRotDeg = glm::mix(g.animEnd.animRotDeg, glm::vec3(0.0f), progress);
    object.animScale = glm::mix(g.animEnd.animScale, 1.0f, progress);
    object.animTint = glm::mix(g.animEnd.animTint, glm::vec3(1.0f), progress);
    object.animEmissive = glm::mix(g.animEnd.animEmissive, glm::vec3(0.0f), progress);

    // Blend the camera from the close-up back to the normal view.
    g.camera = lerpPose(closeUp, navigation, progress);

    // Finished: the object is exactly at rest, the camera is back, the quest may react.
    if (g.phaseTime >= kCameraEaseSeconds) {
        object.resetAnim();
        int finishedObject = g.activeObject;
        g.phase = InteractPhase::None;
        g.activeObject = -1;
        g.phaseTime = 0.0f;
        g.camera = navigation;
        onInteractionFinished(g, finishedObject);
    }
}

// REQ: an interrupted interaction leaves the object at rest.
// Used when the player switches rooms in the middle of an interaction:
// the object is put back to its normal pose and the interaction simply ends.
void cancelInteraction(GameState& g) {
    // Nothing is playing: nothing to cancel.
    if (g.phase == InteractPhase::None) {
        return;
    }

    // Put the object back at rest (if the index is still valid).
    std::vector<SceneObject>& objects = currentScene(g).objects;
    if (g.activeObject >= 0 && size_t(g.activeObject) < objects.size()) {
        objects[size_t(g.activeObject)].resetAnim();
    }

    // Back to "no interaction".
    g.phase = InteractPhase::None;
    g.activeObject = -1;
    g.phaseTime = 0.0f;
}
