// Lights.cpp — the three light types: directional moon, flickering point lights, flashlight spot.
#include <algorithm>
#include <cmath>

#include "Features.h"
#include "Helpers.h"

namespace {
constexpr float kCameraEaseSeconds = 0.9f;   // same as Interactions.cpp: the lamp boost fades out with the camera
constexpr float kMinDuration = 0.1f;         // guards against a zero animation duration
constexpr float kLevelStep = 0.1f;           // one key press changes a dimmer by this much
constexpr float kLevelMax = 3.0f;            // dimmers go from 0 to 3
}  // namespace

// REQ: directional moonlight + automatically flickering point lights + flashlight spot light.
// Every frame we copy the room's lights and then change the copy: user dimmers,
// natural flicker of lamps and candles, a lamp boost during an interaction, and the flashlight.
void updateLights(GameState& g) {
    const Scene& scene = currentScene(g);
    float t = g.time;

    // Start from the room's original lights every frame.
    g.lights = scene.lights;

    // Moonlight (directional light): apply the user's dimmer (Z/X keys).
    g.lights.dir.intensity *= g.moonLevel;

    // Lamps, candles and fire (point lights): natural flicker, then the user's dimmer (C/V keys).
    for (size_t i = 0; i < g.lights.points.size(); ++i) {
        PointLight& light = g.lights.points[i];

        // A different number per light, so they don't flicker together.
        float seed = float(i) * 7.31f;

        // Flicker = three sine waves of different speeds plus a little noise.
        float flicker = 1.0f;
        if (light.flicker > 0.0f) {
            float wave = 0.5f * std::sin(t * 7.3f + seed)
                       + 0.3f * std::sin(t * 13.1f + seed * 1.3f)
                       + 0.2f * std::sin(t * 23.7f + seed * 0.7f);
            float noise = noise1(t * 11.0f + seed);
            flicker = 1.0f + light.flicker * (0.22f * wave + 0.18f * noise);
        }

        // Never negative, then the dimmer.
        light.intensity *= std::max(flicker, 0.0f) * g.lampLevel;
    }

    // During an interaction an object may brighten a linked lamp (for example the candelabra).
    // The boost grows with the colour change and fades out while the camera flies back.
    g.interactionBoost = 0.0f;
    if (g.activeObject >= 0) {
        const Interaction& interaction = scene.objects[size_t(g.activeObject)].interaction;
        float duration = std::max(interaction.duration, kMinDuration);

        // How strong the boost is right now (0..1), depending on the phase.
        float weight = 0.0f;
        if (g.phase == InteractPhase::Animate) {
            weight = smooth01(g.phaseTime / (0.3f * duration));
        }
        if (g.phase == InteractPhase::CameraOut) {
            weight = 1.0f - smooth01(g.phaseTime / kCameraEaseSeconds);
        }

        // Add the boost to the linked lamp (if the object has one).
        int lampIndex = interaction.linkedPointLight;
        if (lampIndex >= 0 && size_t(lampIndex) < g.lights.points.size()) {
            g.interactionBoost = interaction.lightBoost * weight;
            g.lights.points[size_t(lampIndex)].intensity += g.interactionBoost;
        }
    }

    // Flashlight (spot light): on/off with F, dimmer with B/N.
    SpotLight& flashlight = g.lights.spot;
    flashlight.on = g.flashlightOn;
    flashlight.intensity *= g.flashLevel;

    // In first person it shines from the eyes (a bit right and down); otherwise from the chest.
    if (g.view == ViewMode::FirstPerson) {
        flashlight.position = playerEyePosition(g) + playerRight(g) * 0.08f - glm::vec3(0.0f, 0.08f, 0.0f);
    } else {
        flashlight.position = g.playerPos + glm::vec3(0.0f, 1.3f, 0.0f) + playerForward(g) * 0.3f;
    }

    // It always points where the player looks (including up / down).
    flashlight.direction = playerLookDirection(g);
}

// REQ: Z/X moon, C/V lamps, B/N flashlight intensity.
// Each key press (or key repeat) changes one dimmer by 0.1, kept between 0 and 3.
// Other keys are ignored.
void changeLightLevel(GameState& g, int key) {
    // Pick which dimmer the key changes and in which direction.
    float* level = nullptr;
    float change = 0.0f;
    if (key == GLFW_KEY_Z) { level = &g.moonLevel;  change = -kLevelStep; }
    if (key == GLFW_KEY_X) { level = &g.moonLevel;  change = +kLevelStep; }
    if (key == GLFW_KEY_C) { level = &g.lampLevel;  change = -kLevelStep; }
    if (key == GLFW_KEY_V) { level = &g.lampLevel;  change = +kLevelStep; }
    if (key == GLFW_KEY_B) { level = &g.flashLevel; change = -kLevelStep; }
    if (key == GLFW_KEY_N) { level = &g.flashLevel; change = +kLevelStep; }

    // Not a dimmer key.
    if (level == nullptr) {
        return;
    }

    // Apply the step, round to one decimal (so it never drifts like 0.30000001), keep it in 0..3.
    float rounded = std::round((*level + change) * 10.0f) / 10.0f;
    *level = std::clamp(rounded, 0.0f, kLevelMax);
}
