// Program start, the main loop, and the per-frame update / draw lists.
// updateGame() and drawGame() are the "table of contents" of one frame: each line calls one feature.
#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "Audio.h"
#include "Features.h"
#include "Helpers.h"
#include "Primitives.h"
#include "Texture.h"

constexpr int kWindowWidth = 1600;
constexpr int kWindowHeight = 900;
constexpr float kMaxFrameTime = 0.1f;   // a long pause (e.g. dragging the window) never makes the game jump

// =============================================================================================
// Start-up
// =============================================================================================

// Loads everything the game needs: the scene shader, the HUD, both rooms with their walls,
// and the models used later (so nothing stalls mid-game). Then enters the Library.
// Returns false if the shader cannot be loaded (nothing could be drawn).
bool setupGame(GameState& g, GLFWwindow* window) {
    g.window = window;
    glfwGetFramebufferSize(window, &g.fbW, &g.fbH);

    // The main lighting shader; its texture sampler reads texture unit 0.
    if (!g.shader.load("shaders/scene.vert", "shaders/scene.frag")) {
        std::fprintf(stderr, "[Game] failed to load the scene shader\n");
        return false;
    }
    g.shader.use();
    g.shader.setInt("uDiffuse", 0);

    // The 2D overlay (the game still runs without it).
    if (!g.hud.init()) {
        std::fprintf(stderr, "[Game] HUD init failed; continuing without the overlay\n");
    }

    // Both rooms: objects and lights come from Scene.cpp, the walls from buildRoomWalls.
    g.rooms[0].scene = buildLibrary(g.models);
    g.rooms[1].scene = buildBedroom(g.models);
    buildRoomWalls(g.rooms[0]);
    buildRoomWalls(g.rooms[1]);

    // Load these models now so the first third-person frame and the jump scare never wait for the disk.
    g.models.get("player");
    g.models.get("scare_doll");

    // A small white box: the glowing shard of the horror ghost light.
    g.wispMesh = makeBox(glm::vec3(0.08f), 1.0f, whiteTexture());

    // Start in the Library.
    enterRoom(g, 0);
    return true;
}

// Stops the sounds that loop forever (room ambience and the horror heartbeat).
void shutdownGame(GameState& g) {
    Audio::stop(currentScene(g).ambientSound);
    Audio::stop("heartbeat");
}

// =============================================================================================
// One frame
// =============================================================================================

// One frame of game logic. Every line is one feature; the ORDER matters and is explained per step.
void updateGame(GameState& g, float dt) {
    // Window size (it may have been resized) and the clocks.
    glfwGetFramebufferSize(g.window, &g.fbW, &g.fbH);
    g.time += dt;
    g.titleTimer += dt;

    // Quest timers (play time, map glow, toast, objective flash, riddle/win panels).
    updateQuest(g, dt);

    // Room switch fade: may swap rooms, so it runs before anything that reads the current room.
    updateRoomFade(g, dt);

    // Furniture boxes of the (possibly new) room, needed by movement collision and the camera.
    collectSolidObjects(g);

    // Walk / turn the player (counts down the boundary hint and bump sound timers too).
    movePlayer(g, dt);

    // Camera: during an interaction the interaction flies the camera, otherwise it follows the view.
    // Both use the player's NEW position from movePlayer.
    if (g.phase != InteractPhase::None) {
        updateInteraction(g, dt);
    } else {
        updateCamera(g, dt);
    }

    // Horror: fade the effect in/out, then move the haunted objects with the new blend.
    updateHorrorBlend(g, dt);
    horrorObjectAnimations(g, dt);

    // Which object the "[E]" prompt points at, from the player's final position this frame.
    g.promptObject = findObjectToInteract(g);

    // Shake is added on top of the final camera pose, so it comes after the camera update.
    horrorCameraShake(g);

    // Jump scare timeline. It ADDS its violent shake to the horror shake, so it must come after it
    // (horrorCameraShake starts from zero every frame and would wipe it).
    updateJumpScare(g, dt);

    // Lights last: the flashlight follows the final player pose, then horror dims/flickers the result.
    updateLights(g);
    horrorLightEffects(g);
}

// One frame of drawing, back to front: 3D world first, then the 2D HUD on top
// (while a jump scare plays, drawHud draws the scare doll and its flashes instead of the normal HUD).
void drawGame(GameState& g) {
    // Minimised window: nothing to draw (and forget any click).
    if (g.fbW <= 0 || g.fbH <= 0) {
        g.mouseClicked = false;
        return;
    }

    // Camera, fog and lights into the shader, and clear the screen.
    setupFrameUniforms(g);

    // The 3D world: room, furniture, the player, the horror ghost light.
    drawRoom(g);
    drawObjects(g);
    drawPlayerModel(g);
    drawHorrorWisp(g);

    // 2D overlay last so it is always on top (it also draws the jump scare, over the finished room).
    drawHud(g);

    // A click only counts for the frame it happened in (the buttons have read it by now).
    g.mouseClicked = false;
}

// =============================================================================================
// Window and main loop
// =============================================================================================

static void printGlfwError(int code, const char* message) {
    std::fprintf(stderr, "[GLFW] error %d: %s\n", code, message);
}

// Opens the 1600x900 window. Tries OpenGL 4.6 core first, then 4.3 and 3.3
// (the shaders need 4.6, so an older context only prints a warning).
static GLFWwindow* createWindow() {
    const int versions[3][2] = {{4, 6}, {4, 3}, {3, 3}};
    for (int i = 0; i < 3; ++i) {
        const int major = versions[i][0];
        const int minor = versions[i][1];

        // Core profile, 4x anti-aliasing.
        glfwDefaultWindowHints();
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, major);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, minor);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        glfwWindowHint(GLFW_SAMPLES, 4);

        GLFWwindow* window = glfwCreateWindow(kWindowWidth, kWindowHeight, "Haunted Manor", nullptr, nullptr);
        if (window) {
            if (major != 4 || minor != 6) {
                std::fprintf(stderr, "[main] warning: running on an OpenGL %d.%d context; "
                                     "the #version 460 shaders may fail to compile\n", major, minor);
            }
            return window;
        }
        std::fprintf(stderr, "[main] OpenGL %d.%d core context unavailable\n", major, minor);
    }
    return nullptr;
}

// GLFW calls these when a key or mouse button is pressed; they forward to Input.cpp.
static void keyCallback(GLFWwindow* window, int key, int, int action, int) {
    GameState* g = static_cast<GameState*>(glfwGetWindowUserPointer(window));
    onKeyPressed(*g, key, action);
}

static void mouseCallback(GLFWwindow* window, int button, int action, int) {
    GameState* g = static_cast<GameState*>(glfwGetWindowUserPointer(window));
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        onMouseClicked(*g);
    }
}

// Opens the window, sets up OpenGL, sound and the game, then runs the loop:
// read input -> update -> draw -> show the frame. "--shots <dir>" runs the automatic test tour instead.
int main(int argc, char** argv) {
    // GLFW (window + input library).
    glfwSetErrorCallback(printGlfwError);
    if (!glfwInit()) {
        std::fprintf(stderr, "[main] glfwInit failed\n");
        return 1;
    }

    // Window with an OpenGL context, vsync on.
    GLFWwindow* window = createWindow();
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // GLEW loads the OpenGL functions.
    glewExperimental = GL_TRUE;
    const GLenum glewError = glewInit();
    if (glewError != GLEW_OK) {
        std::fprintf(stderr, "[main] glewInit failed: %s\n", reinterpret_cast<const char*>(glewGetErrorString(glewError)));
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    glGetError();   // glewInit can leave GL_INVALID_ENUM behind on core profiles
    std::printf("OpenGL %s | %s\n", reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                reinterpret_cast<const char*>(glGetString(GL_RENDERER)));

    // OpenGL state: depth test, back-face culling (the room walls face inward,
    // so their outsides vanish in the cut-away views) and multisampling.
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_MULTISAMPLE);

    // Sound, then the game itself.
    Audio::init();
    GameState g;
    if (!setupGame(g, window)) {
        Audio::shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    // Input callbacks find the game through the window's user pointer.
    glfwSetWindowUserPointer(window, &g);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetMouseButtonCallback(window, mouseCallback);

    // Test mode: play the scripted screenshot tour and quit.
    const bool tour = argc >= 3 && std::string(argv[1]) == "--shots";
    if (tour) {
        runScreenshotTour(g, argv[2]);
    }

    // Main loop (skipped after the tour).
    double lastTime = glfwGetTime();
    while (!tour && !glfwWindowShouldClose(window)) {
        glfwPollEvents();

        // Time since the last frame, capped so a long pause does not make everything jump.
        const double now = glfwGetTime();
        const float dt = std::min(float(now - lastTime), kMaxFrameTime);
        lastTime = now;

        updateGame(g, dt);
        drawGame(g);
        glfwSwapBuffers(window);
    }

    // Clean up.
    shutdownGame(g);
    Audio::shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
