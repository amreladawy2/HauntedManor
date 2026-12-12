// Development aid: `HauntedManor.exe --shots <dir>` plays a scripted tour of both rooms (every camera view,
// every interaction triggered through the real E key, the quest from the Library clues to the win screen,
// the jump scare, horror mode), prints PASS/FAIL checks and saves PNG screenshots.
#include "Features.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

constexpr float kTourFrameTime = 1.0f / 60.0f;   // fixed time step, so every run gives the same pictures
constexpr int kGrandfatherClock = 1;             // index of the right riddle answer ("The grandfather clock")

// Automatic test of the whole game. It presses keys exactly like a player (through onKeyPressed),
// runs the normal updateGame/drawGame frames, checks the results (PASS/FAIL lines on the console)
// and saves screenshots of every feature into outDir.
void runScreenshotTour(GameState& g, const std::string& outDir) {
    std::filesystem::create_directories(outDir);
    int shotNumber = 0;
    int failures = 0;

    // Save the current frame as "NN_name.png" (read the pixels back from OpenGL).
    auto capture = [&](const std::string& name) {
        std::vector<unsigned char> pixels(size_t(g.fbW) * size_t(g.fbH) * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, g.fbW, g.fbH, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        char file[96];
        std::snprintf(file, sizeof file, "%02d_%s.png", shotNumber, name.c_str());
        shotNumber++;
        stbi_flip_vertically_on_write(1);   // OpenGL rows start at the bottom, PNG rows at the top
        const std::string path = (std::filesystem::path(outDir) / file).string();
        stbi_write_png(path.c_str(), g.fbW, g.fbH, 3, pixels.data(), g.fbW * 3);
    };

    // Play the game for some seconds; optionally save the last frame.
    auto run = [&](float seconds, const std::string& shot = "") {
        const int frames = std::max(1, int(seconds / kTourFrameTime + 0.5f));
        for (int f = 0; f < frames && !glfwWindowShouldClose(g.window); ++f) {
            glfwPollEvents();
            updateGame(g, kTourFrameTime);
            drawGame(g);
            if (f == frames - 1 && !shot.empty()) {
                capture(shot);
            }
            glfwSwapBuffers(g.window);
        }
    };

    // Press a key as the player would.
    auto press = [&](int key) { onKeyPressed(g, key, GLFW_PRESS); };

    // Put the camera straight at the pose for the current view (no glide).
    auto snapCamera = [&]() {
        switch (g.view) {
        case ViewMode::FirstPerson: g.camera = firstPersonCamera(g); break;
        case ViewMode::ThirdPerson: g.camera = thirdPersonCamera(g); break;
        case ViewMode::Top: g.camera = topViewCamera(g); break;
        case ViewMode::Front: g.camera = frontViewCamera(g); break;
        case ViewMode::Side: g.camera = sideViewCamera(g); break;
        }
    };

    // Teleport the player and snap the camera.
    auto place = [&](const glm::vec3& feet, float yaw) {
        placePlayer(g, feet, yaw);
        collectSolidObjects(g);
        snapCamera();
    };

    // Print one PASS/FAIL line.
    auto check = [&](bool ok, const std::string& what) {
        std::printf("[tour] %s %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) {
            failures++;
        }
    };

    // Index of an object in the current room by name, or -1.
    auto find = [&](const char* name) -> int {
        const std::vector<SceneObject>& objects = currentScene(g).objects;
        for (size_t i = 0; i < objects.size(); ++i) {
            if (objects[i].name == name) return int(i);
        }
        return -1;
    };

    // Quest shortcuts.
    auto mapOnDesk = [&]() { return g.quest == QuestStage::TakeMap; };
    auto hasMap = [&]() { return g.quest == QuestStage::SearchKey || g.quest == QuestStage::Riddle || g.quest == QuestStage::Won; };
    auto isCorrect = [&](int button) { return g.riddleOrder[size_t(button)] == kGrandfatherClock; };
    auto scareActive = [&]() { return g.scareTime >= 0.0f; };
    auto hidden = [&](int index) { return isObjectHidden(g, currentScene(g).objects[size_t(index)]); };

    // Stand between the object and its interaction camera, inside its range, facing the object.
    auto approach = [&](int index) {
        const SceneObject& o = currentScene(g).objects[size_t(index)];
        const Interaction& it = o.interaction;
        const glm::vec3 center = o.worldCenter();
        glm::vec2 towardCamera(it.camPos.x - o.position.x, it.camPos.z - o.position.z);
        if (glm::length(towardCamera) > 1e-3f) {
            towardCamera = glm::normalize(towardCamera);
        } else {
            towardCamera = glm::vec2(0, 1);
        }
        const glm::vec2 stand = glm::vec2(o.position.x, o.position.z) + towardCamera * std::min(it.range * 0.7f, 1.5f);
        const glm::vec2 toObject = glm::vec2(center.x, center.z) - stand;
        place(glm::vec3(stand.x, 0.0f, stand.y), glm::degrees(std::atan2(-toObject.x, -toObject.y)));
    };

    // A full interaction through the E key; returns false if E did not start it.
    auto interact = [&](int index, const std::string& prefix, bool shots) {
        const std::string name = currentScene(g).objects[size_t(index)].name;
        const float duration = currentScene(g).objects[size_t(index)].interaction.duration;
        approach(index);
        run(0.3f, shots ? prefix + "_near_" + name : "");
        press(GLFW_KEY_E);
        check(g.phase != InteractPhase::None, prefix + ": E triggers " + name);
        if (g.phase == InteractPhase::None) {
            return false;
        }
        run(0.9f + duration * 0.5f, shots ? prefix + "_interact_" + name : "");
        run(duration * 0.5f + 1.2f);
        const SceneObject& after = currentScene(g).objects[size_t(index)];
        check(g.phase == InteractPhase::None && after.animScale == 1.0f && after.animTranslate == glm::vec3(0.0f) &&
                  after.animRotDeg == glm::vec3(0.0f) && after.animTint == glm::vec3(1.0f),
              prefix + ": " + name + " back to initial state");
        return true;
    };

    // ---- Start: title card, and M before having the map.
    run(4.6f, "start");
    press(GLFW_KEY_M);
    run(0.3f);
    check(!g.mapOpen && g.toast == "You have no map." && g.toastTimer > 0.0f, "M before finding the map: 'You have no map.'");

    // ---- Both rooms: s = 0 Library, s = 1 Nursery.
    for (int s = 0; s < 2; ++s) {
        if (s == 1) {
            run(0.1f);
            press(GLFW_KEY_TAB);
            run(1.4f);
        }
        const std::string p = s == 0 ? "lib" : "bed";

        // Every camera view.
        run(0.5f, p + "_first_person");
        press(GLFW_KEY_4), run(1.5f, p + "_third_person");
        press(GLFW_KEY_1), run(1.5f, p + "_top");
        press(GLFW_KEY_2), run(1.5f, p + "_front");
        press(GLFW_KEY_3), run(1.5f, p + "_side");
        if (s == 0) {   // the scare must read in a far fixed view too
            press(GLFW_KEY_1), run(1.5f), press(GLFW_KEY_J), run(0.5f, "scare_in_top_view"), run(1.5f);
            check(!scareActive(), "jump scare in the Top view finishes");
        }
        press(GLFW_KEY_4), run(1.0f);

        // E while facing away from everything at spawn must do nothing.
        place(currentScene(g).spawnPos, currentScene(g).spawnYawDeg + 180.0f);
        press(GLFW_KEY_E);
        check(g.phase == InteractPhase::None, p + ": E out of range/view does nothing");

        const int mapIndex = find("lib_map");
        const int keyIndex = find("bed_key");
        if (s == 0) {
            check(mapIndex >= 0, "lib_map is placed in the Library");
            if (mapIndex >= 0) {
                approach(mapIndex), run(0.2f);
                press(GLFW_KEY_E);
                check(g.phase == InteractPhase::None && hidden(mapIndex), "map hidden and not interactable before the 4 clues");
            }
        }

        // Every ordinary interaction (in the Library these are the 4 clues).
        for (size_t i = 0; i < currentScene(g).objects.size(); ++i) {
            const SceneObject& o = currentScene(g).objects[i];
            if (!o.interaction.enabled || int(i) == mapIndex || int(i) == keyIndex) continue;
            interact(int(i), p, true);
            if (s == 0) check(currentObjective(g).find("Investigate") == 0 || mapOnDesk(), "objective tracks clues");
        }

        // Library: the map appears, is taken, and can be read with M.
        if (s == 0 && mapIndex >= 0) {
            check(mapOnDesk() && !hidden(mapIndex), "4 Library clues reveal the map");
            check(g.toast == "Something rustles on the desk...", "reveal toast shown");
            press(GLFW_KEY_4);   // first person, looking down at the desk
            approach(mapIndex);
            g.playerPitch = -32.0f;
            snapCamera();
            g.revealTime = 0.0f;   // replay the materialising for the screenshots
            run(0.6f, "lib_map_appearing"), run(1.8f, "lib_map_on_desk");
            interact(mapIndex, p, true);
            check(hasMap() && hidden(mapIndex), "map taken and gone from the desk");
            check(g.toast.find("Press M") != std::string::npos, "map pickup toast shown");
            press(GLFW_KEY_M), run(0.5f, "map_overlay_from_library");
            check(g.mapOpen, "M opens the map once taken");
            press(GLFW_KEY_ESCAPE), run(0.1f);
            check(!g.mapOpen && !glfwWindowShouldClose(g.window), "Esc closes the map without quitting");
            press(GLFW_KEY_4);   // back to third person
        }

        // Nursery: the key, the riddle (wrong answer -> scare, right answer -> win).
        if (s == 1) {
            check(keyIndex >= 0, "bed_key is placed in the Nursery");
            press(GLFW_KEY_M), run(0.5f, "map_overlay_in_nursery"), press(GLFW_KEY_M);
            if (keyIndex >= 0) {
                interact(keyIndex, p, true);
                check(g.riddleOpen, "finishing the key interaction opens the riddle");
                run(0.6f, "riddle");
                int wrong = 0;
                while (isCorrect(wrong)) wrong++;
                press(GLFW_KEY_1 + wrong);
                check(!g.riddleOpen && scareActive(), "wrong answer closes the riddle and fires the jump scare");
                run(0.45f, "scare_wrong_answer");
                run(1.5f);
                check(!scareActive() && g.triedWrong && !hidden(keyIndex) && currentObjective(g) == "Try the key again...",
                      "scare ends, key stays, objective 'Try the key again...'");

                const auto firstOrder = g.riddleOrder;
                interact(keyIndex, p, false);
                check(g.riddleOpen && g.riddleOrder != firstOrder, "riddle re-opens with reshuffled answers");
                press(GLFW_KEY_ESCAPE), run(0.1f);
                check(!g.riddleOpen && !glfwWindowShouldClose(g.window), "Esc puts the key down without quitting");

                interact(keyIndex, p, false);
                int right = 0;
                while (!isCorrect(right)) right++;
                check(g.riddleOrder[size_t(right)] == kGrandfatherClock, "correct answer is the grandfather clock");
                press(GLFW_KEY_1 + right);
                check(g.winScreen && g.quest == QuestStage::Won && hidden(keyIndex), "right answer: win screen, key gone");
                run(1.8f, "win_screen");
                press(GLFW_KEY_J);
                check(!scareActive(), "J ignored while the win screen shows");
                press(GLFW_KEY_ENTER), run(0.3f);
                check(!g.winScreen && currentObjective(g) == "The manor is quiet... for now.",
                      "ENTER continues; objective 'The manor is quiet... for now.'");
            }
            press(GLFW_KEY_J), run(0.5f, "jump_scare_key_J");
            check(scareActive(), "J fires the jump scare");
            run(1.5f);
            check(!scareActive(), "jump scare finishes");
        }

        // Horror mode in third and first person, and a scare under horror.
        place(currentScene(g).spawnPos, currentScene(g).spawnYawDeg);
        press(GLFW_KEY_H), run(2.5f, p + "_horror_third_person");
        press(GLFW_KEY_4), run(1.0f, p + "_horror_first_person");
        press(GLFW_KEY_J), run(0.5f, p + "_horror_scare_first_person"), run(1.5f);
        press(GLFW_KEY_4), press(GLFW_KEY_H), run(1.5f);
    }

    // Controls help panel.
    press(GLFW_KEY_I), run(0.3f, "controls_help"), press(GLFW_KEY_I);

    // F10 evaluation panel: opens, then closes again.
    press(GLFW_KEY_F10), run(0.5f, "evaluation_panel");
    check(g.evalPanelOpen, "F10 opens the evaluation panel");
    press(GLFW_KEY_F10), run(0.1f);
    check(!g.evalPanelOpen, "F10 closes the evaluation panel");
    std::printf("[tour] %d screenshots in %s, %d failure(s)\n", shotNumber, outDir.c_str(), failures);
}
