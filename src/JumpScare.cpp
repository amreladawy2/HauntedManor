// Jump scare (J key, or a wrong riddle answer): the screen goes dark, a doll lunges at the camera
// with red/white flashes and a scream, then a hard cut to black that fades back to the game.
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "Audio.h"
#include "Features.h"
#include "Helpers.h"

// Timeline (seconds since the scare started): darkness, lunge, twitching hold, hard cut to black, fade back.
constexpr float kScareDark = 0.18f;    // screen darkens, then the doll appears
constexpr float kScareLunge = 0.25f;   // time for the doll to fly from 3 m to 0.4 m
constexpr float kScareCut = 1.42f;     // hard cut to black
constexpr float kScareLength = 1.8f;   // scare over, the game is back
constexpr float kStartDistance = 3.0f; // doll distance in front of the camera at the start of the lunge
constexpr float kEndDistance = 0.4f;   // ...and at the end (right in your face)

// Starts the jump scare (J key or a wrong answer to the riddle).
// It does nothing if a scare is already playing or the win screen is shown.
void startJumpScare(GameState& g) {
    // Already scaring, or the game is won: ignore.
    if (g.scareTime >= 0.0f || g.winScreen) {
        return;
    }

    // scareTime >= 0 means "scare active"; the sound has not played yet.
    g.scareTime = 0.0f;
    g.scareSounded = false;
}

// Advances the scare timer every frame.
// When the darkness ends and the doll appears, it plays the hit sound and the scream (once).
// While the doll is on screen the camera shakes violently. After 1.8 seconds the scare ends.
// Must run AFTER horrorCameraShake, because it adds (+=) to the shake that function sets.
void updateJumpScare(GameState& g, float dt) {
    // Not active: nothing to do.
    if (g.scareTime < 0.0f) {
        return;
    }
    g.scareTime += dt;

    // The doll appears: play the sounds once.
    if (!g.scareSounded && g.scareTime >= kScareDark) {
        Audio::play("scare_hit");
        Audio::play("scream");
        g.scareSounded = true;
    }

    // Scare finished.
    if (g.scareTime >= kScareLength) {
        g.scareTime = -1.0f;
        return;
    }

    // Violent camera shake while the doll is in your face; it grows as the doll lands.
    if (g.scareTime >= kScareDark && g.scareTime < kScareCut) {
        const float t = g.time;
        const float landed = smooth01((g.scareTime - kScareDark) / kScareLunge);
        const float amount = 0.012f + 0.03f * landed;

        // Fast noise on the eye position and (3x stronger) on the look-at point, plus a roll.
        g.shakeEye += glm::vec3(noise1(t * 47.0f), noise1(t * 53.0f + 3.0f), noise1(t * 59.0f + 7.0f)) * amount;
        g.shakeTarget += glm::vec3(noise1(t * 43.0f + 11.0f), noise1(t * 39.0f + 13.0f), noise1(t * 51.0f + 17.0f)) *
                         (amount * 3.0f);
        g.shakeRoll += noise1(t * 37.0f + 19.0f) * 6.0f * landed;
    }
}

// Draws the jump scare on top of the 3D room (called from drawHud while the scare is active).
// Part 1 (3D): the doll is drawn in front of the camera with the depth buffer cleared and its own lights.
// Part 2 (2D): darkness, red/white strobe flashes, a red vignette, then the hard cut to black.
void drawJumpScare(GameState& g) {
    // Not active: nothing to draw.
    if (g.scareTime < 0.0f) {
        return;
    }
    const float t = g.scareTime;
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);

    // ---------------- Part 1: the 3D doll (only between the darkness and the hard cut) ----------------
    if (t >= kScareDark && t < kScareCut) {
        const Model* doll = g.models.get("scare_doll");

        // The room sinks into darkness behind the doll.
        g.hud.begin(g.fbW, g.fbH);
        g.hud.rect(0, 0, screenW, screenH, {0.0f, 0.0f, 0.0f, 0.74f});
        g.hud.end();

        // Camera axes from the smoothed (unshaken) camera, so the shaking view makes the doll jolt on screen.
        const glm::vec3 eye = g.camera.eye;
        glm::vec3 forward = g.camera.target - eye;
        if (glm::length(forward) > 1e-4f) {
            forward = glm::normalize(forward);
        } else {
            forward = glm::vec3(0.0f, 0.0f, -1.0f);
        }
        glm::vec3 right = glm::cross(forward, g.camera.up);
        if (glm::length(right) > 1e-4f) {
            right = glm::normalize(right);
        } else {
            right = glm::vec3(1.0f, 0.0f, 0.0f);
        }
        const glm::vec3 up = glm::normalize(glm::cross(right, forward));

        // Lunge: lungeAmount goes 0..1; squared, so the doll accelerates towards the camera.
        const float lungeAmount = std::clamp((t - kScareDark) / kScareLunge, 0.0f, 1.0f);
        const float distance = glm::mix(kStartDistance, kEndDistance, lungeAmount * lungeAmount);
        const float strength = glm::mix(0.35f, 1.0f, lungeAmount);

        // Twitching: fast noise on the head angles, plus a sudden jerk on some of the 1/9 s steps.
        float jerk = 0.0f;
        if (hash1(std::floor(t * 9.0f) + 5.0f) > 0.55f) {
            jerk = 1.0f;
        }
        const float twitchX = noise1(t * 38.0f) * 6.0f + jerk * 10.0f * noise1(std::floor(t * 9.0f) * 3.1f);
        const float twitchY = noise1(t * 31.0f + 4.0f) * 8.0f;
        const float twitchZ = noise1(t * 45.0f + 8.0f) * 9.0f + jerk * 16.0f;

        // Small sideways/up-down jitter of the whole doll.
        const glm::vec3 jitter = (right * noise1(t * 41.0f + 2.0f) + up * noise1(t * 37.0f + 6.0f)) * (0.015f * strength);

        // Anchor point near the doll's face (80% up the model, centred), so the face lands mid-screen.
        const glm::vec3 boxMin = doll->boundsMin;
        const glm::vec3 boxMax = doll->boundsMax;
        const glm::vec3 anchor((boxMin.x + boxMax.x) * 0.5f, glm::mix(boxMin.y, boxMax.y, 0.8f),
                               (boxMin.z + boxMax.z) * 0.5f);

        // Rotation that turns the doll to face the camera: model X = camera right, Y = up, Z (its face) = towards us.
        glm::mat4 facing(1.0f);
        facing[0] = glm::vec4(right, 0.0f);
        facing[1] = glm::vec4(up, 0.0f);
        facing[2] = glm::vec4(-forward, 0.0f);

        // Model matrix: move in front of the camera, face it, twitch, and centre on the face anchor.
        glm::mat4 model = glm::translate(glm::mat4(1.0f), eye + forward * distance + jitter) * facing;
        model = glm::rotate(model, glm::radians(twitchY * strength), glm::vec3(0, 1, 0));
        model = glm::rotate(model, glm::radians(twitchX * strength), glm::vec3(1, 0, 0));
        model = glm::rotate(model, glm::radians(twitchZ * strength), glm::vec3(0, 0, 1));
        model = glm::translate(model, -anchor);

        // Its own lights: a very weak bluish directional light...
        LightRig rig;
        rig.dir.direction = forward - up * 0.5f;
        rig.dir.color = glm::vec3(0.6f, 0.6f, 0.9f);
        rig.dir.intensity = 0.08f;

        // ...a hot orange flickering light just below the face...
        PointLight underLight;
        underLight.position = eye + forward * (distance * 0.55f) - up * 0.42f;
        underLight.color = glm::vec3(1.0f, 0.42f, 0.22f);
        underLight.intensity = 3.2f * (0.85f + 0.15f * noise1(t * 30.0f));
        underLight.range = 3.0f;

        // ...and a cold blue rim light behind it. No flashlight.
        PointLight rimLight;
        rimLight.position = eye + forward * (distance + 0.6f) + up * 0.7f - right * 0.5f;
        rimLight.color = glm::vec3(0.55f, 0.65f, 1.0f);
        rimLight.intensity = 2.2f;
        rimLight.range = 3.0f;
        rig.points = {underLight, rimLight};
        rig.spot.on = false;

        // Clear depth so the doll is always in front of the room, then draw it with these lights (no fog).
        glClear(GL_DEPTH_BUFFER_BIT);
        g.shader.use();
        uploadLights(g.shader, rig);
        g.shader.setVec3("uAmbient", glm::vec3(0.06f, 0.02f, 0.02f));
        g.shader.setFloat("uFogDensity", 0.0f);
        g.shader.setFloat("uHorror", std::max(g.horrorBlend, 0.55f));
        setObjectUniforms(g, model, glm::vec3(1.1f, 1.0f, 1.0f), glm::vec3(0.03f, 0.0f, 0.0f));
        doll->draw(g.shader);
    }

    // ---------------- Part 2: the 2D overlay ----------------
    g.hud.begin(g.fbW, g.fbH);

    if (t < kScareDark) {
        // Before the doll: the screen quickly goes almost black.
        const float darkness = 0.94f * smooth01(t / (kScareDark * 0.8f));
        g.hud.rect(0, 0, screenW, screenH, {0.0f, 0.0f, 0.0f, darkness});
    } else if (t >= kScareCut) {
        // Hard cut: fully black for 0.1 s, then fade back to the game.
        const float hold = 0.1f;
        float blackness = 1.0f;
        if (t >= kScareCut + hold) {
            blackness = 1.0f - smooth01((t - kScareCut - hold) / (kScareLength - kScareCut - hold));
        }
        g.hud.rect(0, 0, screenW, screenH, {0.0f, 0.0f, 0.0f, blackness});
    } else {
        // Doll on screen: 14 stacked red frames from the screen edge build a thick pulsing red vignette.
        const float step = std::min(screenW, screenH) * 0.024f;
        const float pulse = 0.85f + 0.15f * std::sin(t * 40.0f);
        for (int i = 0; i < 14; ++i) {
            panelFrame(g.hud, 0, 0, screenW, screenH, step * float(i + 1), {0.5f, 0.0f, 0.0f, 0.085f * pulse});
        }

        const float sinceDoll = t - kScareDark;
        if (sinceDoll < 0.5f) {
            // First half second: strobe at 30 frames per second - white, red, nothing, white, ... (fading out).
            const int frame = int(sinceDoll * 30.0f);
            const float fadeOut = 1.0f - sinceDoll / 0.5f;
            if (frame % 3 == 0) {
                g.hud.rect(0, 0, screenW, screenH, {1.0f, 0.95f, 0.9f, 0.65f * fadeOut});
            } else if (frame % 3 == 1) {
                g.hud.rect(0, 0, screenW, screenH, {0.85f, 0.0f, 0.0f, 0.5f * fadeOut});
            }
        } else if (hash1(std::floor(t * 18.0f) + 7.0f) > 0.82f) {
            // Afterwards: random short red flashes.
            g.hud.rect(0, 0, screenW, screenH, {0.9f, 0.04f, 0.02f, 0.3f});
        }
    }

    g.hud.end();
}
