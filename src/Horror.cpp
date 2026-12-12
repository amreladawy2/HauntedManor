// Horror.cpp — the H key: sounds, camera shake, scary lights, objects that move on their own.
// Every effect is multiplied by g.horrorBlend (0..1), so horror fades in and out smoothly.
#include <algorithm>
#include <cmath>

#include "Audio.h"
#include "Features.h"
#include "Helpers.h"

namespace {
constexpr float kFadeInSeconds = 1.5f;       // horror takes 1.5 s to fully appear
constexpr float kFadeOutSeconds = 0.9f;      // and 0.9 s to disappear
constexpr float kWhisperMin = 6.0f;          // seconds between whispers: random 6..12
constexpr float kWhisperMax = 12.0f;
constexpr float kHauntEaseSeconds = 0.8f;    // horror motion eases back in after an interaction
constexpr float kSpinSpeedDeg = 90.0f;       // Spin objects turn 90 degrees per second
}  // namespace

// REQ: H turns horror mode on / off (with sounds).
// Turning on plays a sting, starts a looping heartbeat and schedules the first whisper.
// Turning off stops the heartbeat; the effects then fade out in updateHorrorBlend.
void toggleHorror(GameState& g) {
    g.horror = !g.horror;

    if (g.horror) {
        // If horror had fully faded out, spinning objects start again from angle 0.
        if (g.horrorBlend <= 0.0f) {
            std::fill(g.hauntAngle.begin(), g.hauntAngle.end(), 0.0f);
        }

        // Sounds: a sting once, a heartbeat in a loop.
        Audio::play("horror_on");
        Audio::loop("heartbeat");

        // The first whisper comes after a random 6..12 seconds.
        std::uniform_real_distribution<float> randomDelay(kWhisperMin, kWhisperMax);
        g.whisperTimer = randomDelay(g.rng);
    } else {
        Audio::stop("heartbeat");
    }
}

// REQ: horror fades in / out smoothly; random whispers while it is on.
// Moves g.horrorBlend towards 1 (on) or 0 (off), remembering last frame's value.
// When the blend reaches 0, every object is put back at rest.
void updateHorrorBlend(GameState& g, float dt) {
    // Remember last frame's blend (Spin objects need it to unwind).
    g.horrorBlendPrev = g.horrorBlend;

    // Ease the blend up when horror is on, down when it is off.
    if (g.horror) {
        g.horrorBlend = std::min(1.0f, g.horrorBlend + dt / kFadeInSeconds);
    } else {
        g.horrorBlend = std::max(0.0f, g.horrorBlend - dt / kFadeOutSeconds);
    }

    // While horror is on, count down to the next whisper and play it.
    if (g.horror) {
        g.whisperTimer -= dt;
        if (g.whisperTimer <= 0.0f) {
            Audio::play("whisper");
            std::uniform_real_distribution<float> randomDelay(kWhisperMin, kWhisperMax);
            g.whisperTimer = randomDelay(g.rng);
        }
    }

    // Horror has just fully faded out: put every object back at rest
    // (except the one being interacted with, which the interaction controls).
    bool justFinishedFading = g.horrorBlend <= 0.0f && g.horrorBlendPrev > 0.0f;
    if (justFinishedFading) {
        std::vector<SceneObject>& objects = currentScene(g).objects;
        for (size_t i = 0; i < objects.size(); ++i) {
            if (int(i) != g.activeObject) {
                objects[i].resetAnim();
            }
        }
    }
}

// REQ: horror camera movement.
// Computes small offsets for the camera eye, the look-at point and a roll angle:
// a shaky noise with occasional jolts, a slow breathing sway and a slight tilt.
// viewMatrix() adds these offsets to the camera. All zero when horror is off.
void horrorCameraShake(GameState& g) {
    // Start with no shake.
    g.shakeEye = glm::vec3(0.0f);
    g.shakeTarget = glm::vec3(0.0f);
    g.shakeRoll = 0.0f;

    // Horror fully off: no shake at all.
    float h = g.horrorBlend;
    if (h <= 0.0f) {
        return;
    }
    float t = g.time;

    // One shaky value = slow + medium + fast noise added together (offset picks a different wiggle).
    auto layeredNoise = [t](float offset) {
        float slow = noise1(t * 2.1f + offset) * 0.55f;
        float medium = noise1(t * 7.3f + offset * 1.7f) * 0.3f;
        float fast = noise1(t * 19.0f + offset * 2.3f) * 0.15f;
        return slow + medium + fast;
    };

    // The camera's own directions (forward, right, up), so the sway is relative to the view.
    glm::vec3 toTarget = g.camera.target - g.camera.eye;
    float distance = glm::length(toTarget);
    glm::vec3 forward(0.0f, 0.0f, -1.0f);
    if (distance > 0.0001f) {
        forward = toTarget / distance;
    }
    glm::vec3 right(1.0f, 0.0f, 0.0f);
    glm::vec3 rightRaw = glm::cross(forward, g.camera.up);
    if (glm::length(rightRaw) > 0.0001f) {
        right = glm::normalize(rightRaw);
    }
    glm::vec3 up = glm::normalize(glm::cross(right, forward));

    // The fixed views are far away, so the shake is made stronger there to stay visible.
    float distanceFactor = std::max(1.0f, distance / 3.0f);

    // Every few seconds a stronger jolt; a slow breathing rhythm (~13 breaths per minute).
    float jolt = smooth01((noise1(t * 0.45f + 50.0f) - 0.5f) * 4.0f);
    float amplitude = (0.022f + 0.05f * jolt) * h * distanceFactor;
    float breath = std::sin(t * 1.35f);

    // Eye: shaky noise plus breathing up and down.
    glm::vec3 eyeNoise(layeredNoise(0.0f), layeredNoise(13.0f), layeredNoise(29.0f));
    g.shakeEye = eyeNoise * amplitude + up * (0.035f * breath * h * distanceFactor);

    // Look-at point: stronger shaky noise plus a slow sideways and up/down sway.
    glm::vec3 targetNoise(layeredNoise(41.0f), layeredNoise(57.0f), layeredNoise(73.0f));
    glm::vec3 sway = right * (0.07f * std::sin(t * 0.62f)) + up * (0.03f * std::sin(t * 1.35f + 0.6f));
    g.shakeTarget = targetNoise * (amplitude * 2.0f) + sway * (h * distanceFactor);

    // Roll: a slow tilt from side to side plus noise that gets stronger during jolts.
    float slowTilt = 1.4f * std::sin(t * 0.5f);
    float noisyTilt = layeredNoise(91.0f) * 1.2f * (1.0f + 2.0f * jolt);
    g.shakeRoll = (slowTilt + noisyTilt) * h;
}

// REQ: horror lights — the moon dims and turns green, lamps dim erratically,
// a ghost light wanders the room and the flashlight stutters.
// Runs AFTER updateLights and multiplies extra horror factors onto its result.
void horrorLightEffects(GameState& g) {
    // Horror fully off: lights stay as updateLights left them.
    float h = g.horrorBlend;
    if (h <= 0.0f) {
        return;
    }
    float t = g.time;
    const Scene& scene = currentScene(g);

    // ---- Moonlight: weaker, slowly pulsing, and a sickly green colour.
    float moonDim = glm::mix(1.0f, 0.6f + 0.1f * std::sin(t * 0.7f), h);
    g.lights.dir.intensity *= moonDim;
    glm::vec3 sicklyGreen(0.55f, 0.85f, 0.4f);
    g.lights.dir.color = glm::mix(g.lights.dir.color, sicklyGreen, 0.75f * h);

    // ---- Point lights: erratic dimming with brief dropouts.
    // The lamp boosted by an interaction keeps its full boost: only its normal part is dimmed.
    int boostedLamp = -1;
    if (g.activeObject >= 0) {
        boostedLamp = scene.objects[size_t(g.activeObject)].interaction.linkedPointLight;
    }
    for (size_t i = 0; i < g.lights.points.size(); ++i) {
        PointLight& light = g.lights.points[i];
        float seed = float(i) * 7.31f;

        // Random dimming between 10% and 100%.
        float erratic = 0.55f + 0.45f * noise1(t * 9.0f + seed * 3.0f);

        // About 15% of the time the light almost goes out for an eighth of a second.
        if (hash1(std::floor(t * 8.0f) + seed) > 0.85f) {
            erratic *= 0.12f;
        }

        // Dim the light, leaving the interaction boost (if any) untouched.
        float boost = 0.0f;
        if (int(i) == boostedLamp) {
            boost = g.interactionBoost;
        }
        float dim = glm::mix(1.0f, 0.9f * erratic, h);
        light.intensity = (light.intensity - boost) * dim + boost;
    }

    // ---- Ghost light: a green light wandering around the room on a looping path.
    glm::vec3 roomSize = scene.room.size;
    float pathAngle = t * 0.38f;
    g.wispPos.x = std::cos(pathAngle) * roomSize.x * 0.32f + noise1(t * 0.7f) * 0.4f;
    g.wispPos.y = 1.35f + 0.5f * std::sin(t * 0.9f) + 0.2f * noise1(t * 1.3f + 5.0f);
    g.wispPos.z = std::sin(pathAngle * 1.3f) * roomSize.z * 0.32f + noise1(t * 0.6f + 9.0f) * 0.4f;

    PointLight wisp;
    wisp.position = g.wispPos;
    wisp.color = glm::vec3(0.45f, 1.0f, 0.75f);
    wisp.intensity = 1.8f * h * (0.75f + 0.25f * std::sin(t * 5.0f));
    wisp.range = 5.0f;

    // Add it as an extra point light (if the shader has no free slot, it replaces the last one).
    if (g.lights.points.size() < size_t(MAX_POINT_LIGHTS)) {
        g.lights.points.push_back(wisp);
    } else {
        g.lights.points.back() = wisp;
    }

    // ---- Flashlight: a fast weak flutter, sometimes a rapid stutter, sometimes it dies for a moment.
    float stutter = 1.0f - 0.25f * h * (0.5f + 0.5f * std::sin(t * 37.0f));
    if (hash1(std::floor(t * 14.0f) + 3.0f) < 0.12f * h) {
        stutter = 0.05f;
    }
    if (h > 0.5f && noise1(t * 0.5f + 77.0f) > 0.72f) {
        stutter = 0.03f;
    }
    g.lights.spot.intensity *= stutter;
}

// REQ: horror — objects move on their own.
// Each object has a HorrorAnim type (set in Scene.cpp): Sway, Float, Rattle, Rock,
// Spin, StareAtPlayer or Pulse. We compute its animation values from the time,
// scaled by the horror blend so the motion fades in and out.
void horrorObjectAnimations(GameState& g, float dt) {
    // Horror fully off: objects are left at rest.
    if (g.horrorBlend <= 0.0f) {
        return;
    }
    float t = g.time;
    std::vector<SceneObject>& objects = currentScene(g).objects;

    // Make sure there is one angle and one weight per object.
    if (g.hauntAngle.size() != objects.size()) {
        g.hauntAngle.assign(objects.size(), 0.0f);
        g.hauntWeight.assign(objects.size(), 1.0f);
    }

    for (size_t i = 0; i < objects.size(); ++i) {
        // The object being interacted with is controlled by the interaction, not by horror.
        if (int(i) == g.activeObject) {
            continue;
        }
        SceneObject& o = objects[i];

        // After an interaction the weight restarts at 0 and grows back to 1 in 0.8 s.
        g.hauntWeight[i] = std::min(1.0f, g.hauntWeight[i] + dt / kHauntEaseSeconds);

        // h = how strong the effect is for this object right now (0..1).
        float h = g.horrorBlend * smooth01(g.hauntWeight[i]);

        // A different time offset per object, so they don't all move together.
        float ph = float(i) * 1.37f;

        if (o.horror == HorrorAnim::Sway) {
            // Hanging things swing slowly from their pivot.
            o.animRotDeg = glm::vec3(1.5f * std::sin(t * 0.9f + ph), 0.0f, 5.0f * std::sin(t * 1.3f + ph)) * h;
        }

        if (o.horror == HorrorAnim::Float) {
            // Rises a little and bobs, while slowly tilting and turning.
            o.animTranslate = glm::vec3(0.0f, 0.18f + 0.08f * std::sin(t * 1.6f + ph), 0.0f) * h;
            o.animRotDeg = glm::vec3(4.0f * std::sin(t * 0.8f + ph),
                                     12.0f * std::sin(t * 0.5f + ph),
                                     3.0f * std::sin(t * 1.1f + ph)) * h;
        }

        if (o.horror == HorrorAnim::Rattle) {
            // Violent shaking in bursts every few seconds, still in between.
            float burst = smooth01((noise1(t * 0.6f + ph * 3.0f) - 0.25f) * 3.0f) * h;

            // Fast random turning...
            o.animRotDeg = glm::vec3(noise1(t * 31.0f + ph) * 1.2f,
                                     noise1(t * 27.0f + ph + 5.0f) * 1.5f,
                                     noise1(t * 35.0f + ph + 9.0f) * 1.2f) * burst;

            // ...and small hops (never below the floor, hence fabs on Y).
            o.animTranslate = glm::vec3(noise1(t * 29.0f + ph + 2.0f) * 0.012f,
                                        std::fabs(noise1(t * 33.0f + ph + 4.0f)) * 0.01f,
                                        noise1(t * 25.0f + ph + 7.0f) * 0.012f) * burst;
        }

        if (o.horror == HorrorAnim::Rock) {
            // Rocks back and forth on its rockers (around the model's X axis).
            o.animRotDeg = glm::vec3(9.0f * std::sin(t * 2.1f + ph), 0.0f, 0.0f) * h;
        }

        if (o.horror == HorrorAnim::Spin) {
            float& angle = g.hauntAngle[i];
            if (g.horror) {
                // Horror on: keep turning, faster as the blend grows.
                angle = std::fmod(angle + kSpinSpeedDeg * h * dt, 360.0f);
            } else if (g.horrorBlendPrev > 0.0f) {
                // Horror off: unwind the short way round, shrinking together with the blend,
                // so the angle is exactly 0 when the blend reaches 0.
                angle = wrap180(angle) * (g.horrorBlend / g.horrorBlendPrev);
            } else {
                angle = 0.0f;
            }
            o.animRotDeg = glm::vec3(0.0f, angle, 0.0f);
        }

        if (o.horror == HorrorAnim::StareAtPlayer) {
            // Slowly turn around Y so the model's front (+Z) faces the player.
            glm::vec3 center = o.worldCenter();
            float wantedAngle = glm::degrees(std::atan2(g.playerPos.x - center.x, g.playerPos.z - center.z));
            float relativeAngle = wrap180(wantedAngle - o.rotationDeg.y);

            // Move a fraction of the remaining turn each frame (smooth, frame-rate independent).
            float& angle = g.hauntAngle[i];
            float fraction = 1.0f - std::exp(-2.5f * dt);
            angle = wrap180(angle + wrap180(relativeAngle - angle) * fraction);
            o.animRotDeg = glm::vec3(0.0f, angle * h, 0.0f);
        }

        if (o.horror == HorrorAnim::Pulse) {
            // Heartbeat: a sharp swell (sine raised to the power 3) with a blood-red glow.
            float beat = std::pow(0.5f + 0.5f * std::sin(t * 3.2f + ph), 3.0f);
            o.animScale = 1.0f + 0.05f * beat * h;
            o.animTint = glm::mix(glm::vec3(1.0f), glm::vec3(1.5f, 0.55f, 0.5f), h * (0.4f + 0.6f * beat));
            o.animEmissive = glm::vec3(0.22f, 0.01f, 0.0f) * beat * h;
        }
    }
}
