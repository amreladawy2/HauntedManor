#pragma once
// ALL game data lives in this one struct. Every feature function (see Features.h) takes `GameState& g`
// and reads/writes these fields directly, so there are no hidden objects to chase.
#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <array>
#include <glm/glm.hpp>
#include <random>
#include <string>
#include <vector>

#include "Hud.h"
#include "Lighting.h"
#include "Model.h"
#include "Scene.h"
#include "Shader.h"

enum class ViewMode { FirstPerson, ThirdPerson, Top, Front, Side };
enum class InteractPhase { None, CameraIn, Animate, CameraOut };
enum class QuestStage { Investigate, TakeMap, SearchKey, Riddle, Won };
enum WallSide { WALL_FLOOR, WALL_CEILING, WALL_BACK /* -Z */, WALL_FRONT /* +Z */, WALL_LEFT /* -X */, WALL_RIGHT /* +X */ };

struct Box3 { glm::vec3 min{0.0f}, max{0.0f}; };   // world-space box
struct Box2 { glm::vec2 min{0.0f}, max{0.0f}; };   // floor footprint: x = world X, y = world Z

struct CameraPose {
    glm::vec3 eye{0.0f, 1.65f, 0.0f};
    glm::vec3 target{0.0f, 1.65f, -1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
};

struct WallPiece {
    Mesh mesh;
    glm::mat4 model{1.0f};
    WallSide side = WALL_FLOOR;
};

struct Room {
    Scene scene;                       // objects, lights, bounds (built in Scene.cpp)
    std::vector<WallPiece> walls;      // floor, ceiling, 4 walls, skirting boards
    bool visited = false;
    glm::vec3 savedPos{0.0f};          // player position when we left this room
    float savedYaw = 0.0f, savedPitch = 0.0f;
};

struct GameState {
    // ---- window / engine
    GLFWwindow* window = nullptr;
    int fbW = 1600, fbH = 900;         // framebuffer size in pixels
    Shader shader;
    Hud hud;
    ModelCache models;
    float time = 0.0f;                 // seconds since start
    std::mt19937 rng{20261212u};

    // ---- rooms (0 = Library, 1 = Nursery)
    std::array<Room, 2> rooms;
    int room = 0;
    int pendingRoom = -1;              // room we switch to once the fade-out is black
    float fade = 0.0f;                 // black overlay 0..1
    std::vector<Box3> solids3d;        // solid furniture boxes (third-person camera)
    std::vector<Box2> solids2d;        // same, as floor footprints (player collision)

    // ---- player
    glm::vec3 playerPos{0.0f};         // feet
    float playerYaw = 0.0f;            // degrees, 0 = facing -Z, positive = turn left
    float playerPitch = 0.0f;          // degrees, view only, -80..80
    float walkPhase = 0.0f, moveBlend = 0.0f, stepTimer = 0.0f;   // walk cycle / footsteps
    float boundaryHintTimer = 0.0f, bumpCooldown = 0.0f;

    // ---- camera
    ViewMode view = ViewMode::FirstPerson;
    ViewMode navView = ViewMode::FirstPerson;   // last first/third person (restored from Top/Front/Side)
    CameraPose camera;                 // smoothed pose used for drawing
    float viewTransition = 0.0f;       // > 0 while gliding between views
    glm::vec3 shakeEye{0.0f}, shakeTarget{0.0f};
    float shakeRoll = 0.0f;            // horror camera shake

    // ---- interaction with objects
    InteractPhase phase = InteractPhase::None;
    int activeObject = -1;             // object being animated
    int promptObject = -1;             // object the "[E]" prompt points at
    float phaseTime = 0.0f;
    CameraPose cameraBefore;           // where the camera was when E was pressed
    SceneObject animEnd;               // object pose at the end of the animation (eased back to rest)

    // ---- lights
    LightRig lights;                   // this frame's lights (copied from the room, then modified)
    bool flashlightOn = true;
    float moonLevel = 1.0f, lampLevel = 1.0f, flashLevel = 1.0f;   // keyboard dimmers 0..3
    float interactionBoost = 0.0f;     // extra intensity added this frame to the active object's linked lamp

    // ---- horror mode
    bool horror = false;
    float horrorBlend = 0.0f;          // eases 0..1, drives every horror effect
    float horrorBlendPrev = 0.0f;      // last frame's blend (Spin objects unwind in step with it)
    float whisperTimer = 8.0f;
    std::vector<float> hauntAngle;     // per object, for Spin / StareAtPlayer
    std::vector<float> hauntWeight;    // per object 0..1, eases horror motion back in after an interaction
    glm::vec3 wispPos{0.0f};           // the wandering ghost light
    Mesh wispMesh;

    // ---- HUD
    bool helpOpen = false;
    bool evalPanelOpen = false;        // F10 evaluation panel (EvalOverlay.cpp)
    float evalPrevTime = 0.0f;         // used by the panel to measure dt and speed
    glm::vec3 evalPrevPos{0.0f};
    float titleTimer = 0.0f;
    bool mouseClicked = false;         // left click this frame
    std::string toast;
    float toastTimer = 0.0f, toastLength = 1.0f;
    std::string lastObjective;
    float objectiveFlash = 0.0f;
    float roomPanelRight = 0.0f;       // right edge of the room/objective panels (the map sheet sits right of it)

    // ---- quest: 4 clues -> map -> key -> riddle -> win
    QuestStage quest = QuestStage::Investigate;
    std::array<bool, 4> cluesDone{};   // globe, bookshelf, candelabra, clock
    bool triedWrong = false;
    float playTime = 0.0f, revealTime = 0.0f;
    std::array<int, 4> riddleOrder{0, 1, 2, 3};   // button -> answer index
    bool mapOpen = false, riddleOpen = false, winScreen = false;
    float riddleTime = 0.0f, winTime = 0.0f;

    // ---- jump scare
    float scareTime = -1.0f;           // seconds into the scare, < 0 when idle
    bool scareSounded = false;
};
