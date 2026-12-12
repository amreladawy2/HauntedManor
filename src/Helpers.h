#pragma once
// Small reusable helpers shared by the feature files. Each one does one obvious thing.
#include <string>

#include "GameState.h"

// ---- math
float smooth01(float t);                           // clamp to 0..1 and ease in/out
float hash1(float n);                              // repeatable pseudo-random number 0..1
float noise1(float x);                             // smooth random wiggle -1..1
float wrap180(float degrees);                      // angle into -180..180
glm::vec3 wrap180(const glm::vec3& degrees);
CameraPose lerpPose(const CameraPose& a, const CameraPose& b, float t);
std::string toUpper(std::string s);

// ---- game lookups
Scene& currentScene(GameState& g);
const Scene& currentScene(const GameState& g);
float aspectRatio(const GameState& g);
float uiScale(const GameState& g);                 // HUD scale, 1.0 at 900 px tall
bool isFixedView(ViewMode v);                      // Top / Front / Side
bool keyDown(const GameState& g, int glfwKey);
void cursorPosition(const GameState& g, double& x, double& y);   // mouse in framebuffer pixels

// ---- player
glm::vec3 playerForward(const GameState& g);       // horizontal facing
glm::vec3 playerRight(const GameState& g);
glm::vec3 playerLookDirection(const GameState& g); // facing including up/down look
glm::vec3 playerEyePosition(const GameState& g);   // eye height with head bob
glm::mat4 playerModelMatrix(const GameState& g);   // player model with walking bob and sway
void placePlayer(GameState& g, const glm::vec3& feet, float yawDeg, float pitchDeg = 0.0f);

// ---- objects
Box3 worldBox(const SceneObject& o);               // model bounding box after the object's model matrix

// ---- drawing
void setObjectUniforms(GameState& g, const glm::mat4& model, const glm::vec3& tint, const glm::vec3& emissive);

// ---- HUD look (dark Victorian panels)
inline const glm::vec4 kParchment{0.93f, 0.87f, 0.75f, 1.0f};
inline const glm::vec4 kDimText{0.78f, 0.72f, 0.62f, 0.92f};
inline const glm::vec4 kAccent{0.96f, 0.63f, 0.22f, 1.0f};
inline const glm::vec4 kPanel{0.02f, 0.015f, 0.015f, 0.62f};
glm::vec4 withAlpha(glm::vec4 c, float a);         // multiplies the alpha
float textScale(float base, float ui);             // whole-number text size (stb_easy_font looks bad when fractional)
void panelFrame(Hud& hud, float x, float y, float w, float h, float thickness, const glm::vec4& color);
void parchmentPanel(Hud& hud, float x, float y, float w, float h, float ui, float alpha);
void centeredText(Hud& hud, float centerX, float y, const std::string& s, float scale, const glm::vec4& color);
