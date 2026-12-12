#pragma once
// ============================================================================================
//  TABLE OF CONTENTS — every feature of the game is ONE function listed here.
//  To answer "where is X?": find X below, open that file, read that single function.
//  All functions take the whole game as `GameState& g` (see GameState.h).
// ============================================================================================
#include <string>

#include "GameState.h"

// ---- main.cpp: start-up and the main loop --------------------------------------------------
bool setupGame(GameState& g, GLFWwindow* window);   // load shader, HUD, both rooms, enter the Library
void updateGame(GameState& g, float dt);            // one frame of logic: calls the update functions in order
void drawGame(GameState& g);                        // one frame of drawing: calls the draw functions in order
void shutdownGame(GameState& g);                    // stop looping sounds

// ---- Rooms.cpp: the two scenes --------------------------------------------------------------
void buildRoomWalls(Room& room);                    // REQ ground surface: floor, ceiling, 4 walls, skirting
void enterRoom(GameState& g, int index);            // place the player (spawn or saved spot), start ambient sound
void requestRoomSwitch(GameState& g, int index);    // REQ switch scenes any time: TAB / F1 / F2
void updateRoomFade(GameState& g, float dt);        // fade to black, swap rooms, fade back in
void collectSolidObjects(GameState& g);            // furniture boxes used for collision

// ---- Movement.cpp: keyboard navigation -----------------------------------------------------
void movePlayer(GameState& g, float dt);           // REQ W/S/A/D + arrows, time-based, boundaries, collision, footsteps

// ---- Cameras.cpp: first/third person and the fixed views -----------------------------------
CameraPose firstPersonCamera(const GameState& g);  // REQ camera = player's eyes
CameraPose thirdPersonCamera(const GameState& g);  // REQ over the shoulder, upper body visible
CameraPose topViewCamera(const GameState& g);      // REQ Top button: whole room from above
CameraPose frontViewCamera(const GameState& g);    // REQ Front button: whole room from the front
CameraPose sideViewCamera(const GameState& g);     // REQ Side button: whole room from the side
void updateCamera(GameState& g, float dt);         // pick the pose for g.view and glide smoothly to it
glm::mat4 viewMatrix(const GameState& g);          // lookAt, plus horror shake/roll
glm::mat4 projectionMatrix(const GameState& g);    // perspective, 60 degrees

// ---- ViewButtons.cpp: the four on-screen buttons -------------------------------------------
void pressViewButton(GameState& g, int button);    // REQ 0 Top, 1 Front, 2 Side, 3 Perspective (1st <-> 3rd person)
void drawViewButtons(GameState& g);                // REQ four buttons, clickable with the mouse

// ---- Interactions.cpp: pressing E near an object --------------------------------------------
int  findObjectToInteract(const GameState& g);     // REQ object within ITS range AND ITS view angle, else -1
void startInteraction(GameState& g, int index);    // E pressed: remember camera, play sound
void animateObject(SceneObject& o, float t);       // REQ rotate / swing / translate / scale / colour change
void updateInteraction(GameState& g, float dt);    // REQ camera flies to object -> animate -> camera returns -> reset
void cancelInteraction(GameState& g);              // reset the object (used when switching rooms)

// ---- Lights.cpp: three light types -----------------------------------------------------------
void updateLights(GameState& g);                   // REQ directional moon + flickering point lights + flashlight spot
void changeLightLevel(GameState& g, int key);      // REQ Z/X moon, C/V lamps, B/N flashlight intensity

// ---- Horror.cpp: the H key -------------------------------------------------------------------
void toggleHorror(GameState& g);                   // REQ H turns horror on/off (sounds)
void updateHorrorBlend(GameState& g, float dt);    // fade horror in/out, random whispers
void horrorCameraShake(GameState& g);              // REQ horror: camera movement
void horrorLightEffects(GameState& g);             // REQ horror: lights dim, flicker, ghost light wanders
void horrorObjectAnimations(GameState& g, float dt);  // REQ horror: objects move on their own

// ---- Quest.cpp: map -> key -> riddle -> win --------------------------------------------------
void updateQuest(GameState& g, float dt);          // play time, map reveal glow, objective-change flash, panel timers
void onInteractionAnimated(GameState& g, int index);  // animation ended: the map is taken (vanishes) right here
void onInteractionFinished(GameState& g, int index);  // camera back: count Library clues, key opens the riddle
bool isObjectHidden(const GameState& g, const SceneObject& o);  // map before it appears / after taken, key after win
bool isObjectLocked(const GameState& g, const SceneObject& o);  // key before you have the map
std::string currentObjective(const GameState& g);  // objective line text
void toggleMap(GameState& g);                      // M key
void openRiddle(GameState& g);                     // shuffle answers, show the riddle
void answerRiddle(GameState& g, int button);       // right -> win screen, wrong -> jump scare
void drawNurseryMap(GameState& g);                 // parchment map with the red X
void drawRiddle(GameState& g);                     // riddle panel with 4 answer buttons
void drawWinScreen(GameState& g);                  // "YOU ESCAPED THE MANOR"

// ---- JumpScare.cpp: the J key / wrong answer -------------------------------------------------
void startJumpScare(GameState& g);
void updateJumpScare(GameState& g, float dt);
void drawJumpScare(GameState& g);                  // doll lunges at the camera, flashes, shake

// ---- Drawing.cpp: the 3D world --------------------------------------------------------------
void setupFrameUniforms(GameState& g);             // camera, fog, time, horror, lights -> shader
void drawRoom(GameState& g);                       // walls (the wall nearest a fixed-view camera is cut away)
void drawObjects(GameState& g);                    // REQ each model with its own model matrix
void drawPlayerModel(GameState& g);                // REQ player model (hidden in first person)
void drawHorrorWisp(GameState& g);                 // glowing shard at the ghost light

// ---- HudPanels.cpp: 2D overlay ---------------------------------------------------------------
void drawHud(GameState& g);                        // calls the panels below + view buttons + quest panels
void drawRoomPanel(GameState& g);                  // room name, light levels, objective
void drawInteractPrompt(GameState& g);             // "[E] Spin the globe"
void drawControlsHelp(GameState& g);               // I key
void drawHorrorMessage(GameState& g);              // flickering red text
void drawTitleCard(GameState& g);                  // "HAUNTED MANOR" at start
void drawToast(GameState& g);                      // short messages
void showToast(GameState& g, const std::string& text, float seconds = 3.5f);

// ---- Input.cpp: every key in one place -------------------------------------------------------
void onKeyPressed(GameState& g, int key, int action);   // the full key map (see README controls table)
void onMouseClicked(GameState& g);

// ---- EvalOverlay.cpp: evaluation helper only (F10) ---------------------------------------------
void drawEvaluationPanel(GameState& g);            // live numbers: FPS/dt/speed, interact test per object, lights, view

// ---- DevTour.cpp: automatic test --------------------------------------------------------------
void runScreenshotTour(GameState& g, const std::string& outDir);   // --shots: plays every feature, PASS/FAIL
