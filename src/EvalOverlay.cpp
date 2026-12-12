// EVALUATION HELPER ONLY — not part of the game itself.
// Press F10 in the game to show a panel with live numbers that prove the requirements while you demo:
// frame time (time-based movement), player speed, boundaries, the distance/angle test for every interactive
// object, the current camera view, and the strength of every light.
#include <algorithm>
#include <cfloat>
#include <vector>
#include <cmath>
#include <cstdio>
#include <string>

#include "Features.h"
#include "Helpers.h"

// Draws the F10 evaluation panel on the right side of the screen (only when g.evalPanelOpen is true).
// REQ helpers: shows that movement is time-based, that E only works inside each object's own range and
// view angle, which view is active, and the live light intensities. It only READS the game; it changes nothing.
void drawEvaluationPanel(GameState& g) {
    if (!g.evalPanelOpen) {
        return;
    }

    // Frame time: how many seconds passed since the last frame (g.time grows by dt every frame).
    float dt = g.time - g.evalPrevTime;
    g.evalPrevTime = g.time;
    float fps = 0.0f;
    if (dt > 0.0f) {
        fps = 1.0f / dt;
    }

    // Measured player speed: distance moved since the last frame divided by the frame time.
    float speed = 0.0f;
    if (dt > 0.0f) {
        speed = glm::length(glm::vec2(g.playerPos.x - g.evalPrevPos.x, g.playerPos.z - g.evalPrevPos.z)) / dt;
    }
    g.evalPrevPos = g.playerPos;

    // Collect every line of text first, then draw them in one panel.
    std::vector<std::pair<std::string, glm::vec4>> lines;
    char buf[200];
    const glm::vec4 white = kParchment;
    const glm::vec4 green(0.45f, 0.95f, 0.45f, 1.0f);
    const glm::vec4 red(0.95f, 0.45f, 0.40f, 1.0f);
    const glm::vec4 title = kAccent;

    lines.push_back({"EVALUATION PANEL  [F10]", title});

    // --- Time-based movement
    lines.push_back({"MOVEMENT (time-based: move = speed * dt)", title});
    std::snprintf(buf, sizeof buf, "FPS %.0f   dt %.1f ms   speed %.2f m/s", fps, dt * 1000.0f, speed);
    lines.push_back({buf, white});

    // --- Position and boundaries
    const Scene& scene = currentScene(g);
    std::snprintf(buf, sizeof buf, "player x %.2f  z %.2f   yaw %.0f  pitch %.0f", g.playerPos.x, g.playerPos.z,
                  g.playerYaw, g.playerPitch);
    lines.push_back({buf, white});
    std::snprintf(buf, sizeof buf, "bounds x %.2f..%.2f  z %.2f..%.2f", scene.boundsMin.x, scene.boundsMax.x,
                  scene.boundsMin.y, scene.boundsMax.y);
    lines.push_back({buf, white});

    // --- Camera view
    const char* viewNames[] = {"First person", "Third person", "Top", "Front", "Side"};
    std::snprintf(buf, sizeof buf, "VIEW: %s", viewNames[int(g.view)]);
    lines.push_back({buf, title});

    // --- Interaction test for every interactive object in this room (same maths as findObjectToInteract)
    lines.push_back({"INTERACT TEST (dist <= range AND angle <= limit)", title});
    glm::vec2 playerSpot(g.playerPos.x, g.playerPos.z);
    glm::vec3 forward3d = playerForward(g);
    glm::vec2 facing(forward3d.x, forward3d.z);
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        const SceneObject& object = scene.objects[i];
        const Interaction& it = object.interaction;
        if (!it.enabled) {
            continue;
        }

        // Distance on the floor from the player to the object.
        float distance = glm::length(glm::vec2(object.position.x, object.position.z) - playerSpot);

        // Angle between where the player faces and the direction to the object's centre.
        glm::vec3 center = object.worldCenter();
        glm::vec2 toObject(center.x - playerSpot.x, center.z - playerSpot.y);
        float angle = 0.0f;
        if (glm::length(toObject) > 0.001f) {
            float cosAngle = glm::clamp(glm::dot(glm::normalize(toObject), facing), -1.0f, 1.0f);
            angle = glm::degrees(std::acos(cosAngle));
        }

        // Green = E would work on it right now (it is the object the prompt points at).
        bool inReach = (int(i) == g.promptObject);
        std::string state = inReach ? "  <- E WORKS" : "";
        if (isObjectHidden(g, object)) {
            state = "  (hidden by quest)";
        } else if (isObjectLocked(g, object)) {
            state = "  (locked: need the map)";
        }
        std::snprintf(buf, sizeof buf, "%-18s %4.1f/%3.1fm  %3.0f/%2.0f deg%s", object.name.c_str(), distance, it.range,
                      angle, it.viewAngleDeg, state.c_str());
        lines.push_back({buf, inReach ? green : (distance <= it.range && angle <= it.viewAngleDeg ? white : red)});
    }

    // --- Lights (this frame's values after keys, flicker and horror)
    lines.push_back({"LIGHTS (directional / point / spot)", title});
    std::snprintf(buf, sizeof buf, "moon (directional) %.2f   dimmers Z/X %.1f  C/V %.1f  B/N %.1f",
                  g.lights.dir.intensity, g.moonLevel, g.lampLevel, g.flashLevel);
    lines.push_back({buf, white});
    for (size_t i = 0; i < g.lights.points.size(); ++i) {
        std::snprintf(buf, sizeof buf, "point %zu: %.2f at (%.1f, %.1f, %.1f)", i, g.lights.points[i].intensity,
                      g.lights.points[i].position.x, g.lights.points[i].position.y, g.lights.points[i].position.z);
        lines.push_back({buf, white});
    }
    std::snprintf(buf, sizeof buf, "flashlight (spot): %s  %.2f", g.lights.spot.on ? "ON" : "OFF", g.lights.spot.intensity);
    lines.push_back({buf, white});

    // --- Horror, interaction phase, quest
    const char* phaseNames[] = {"none", "camera in", "animate", "camera out"};
    const char* questNames[] = {"investigate", "take map", "search key", "riddle", "won"};
    std::snprintf(buf, sizeof buf, "horror %.2f   interaction: %s   quest: %s", g.horrorBlend, phaseNames[int(g.phase)],
                  questNames[int(g.quest)]);
    lines.push_back({buf, white});

    // Draw the panel on the right side, below the view buttons.
    float ui = uiScale(g);
    float scale = textScale(2.0f, ui);
    float lineHeight = 11.0f * scale;
    float width = 0.0f;
    for (const auto& line : lines) {
        width = std::max(width, g.hud.textWidth(line.first, scale));
    }
    float pad = 12.0f * ui;
    float x = float(g.fbW) - width - 3.0f * pad;
    float y = 90.0f * ui;
    g.hud.rect(x - pad, y - pad, width + 2.0f * pad, lineHeight * float(lines.size()) + 2.0f * pad,
               {0.0f, 0.0f, 0.0f, 0.78f});
    for (const auto& line : lines) {
        g.hud.text(x, y, line.first, scale, line.second);
        y += lineHeight;
    }
}
