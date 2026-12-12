// Small reusable helpers shared by the feature files (see Helpers.h). Each one does one obvious thing.
#include "Helpers.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

constexpr float kEyeHeight = 1.65f;   // player eye height above the feet (metres)

// =============================================================================================
// Math
// =============================================================================================

// Smoothstep: clamps t to 0..1, then eases it so motion starts and ends gently.
// Used for every fade and camera glide in the game.
float smooth01(float t) {
    // Keep t inside 0..1.
    t = std::clamp(t, 0.0f, 1.0f);

    // 3t^2 - 2t^3: slow at both ends, fast in the middle.
    return t * t * (3.0f - 2.0f * t);
}

// Repeatable pseudo-random number in [0, 1): the same input always gives the same output.
// Used for flicker and glitch effects that must look random but not change between runs.
float hash1(float n) {
    // A big sine value whose fractional part looks random.
    const double s = std::sin(double(n) * 127.1 + 311.7) * 43758.5453;

    // Keep only the part after the decimal point.
    return float(s - std::floor(s));
}

// Smooth random wiggle in [-1, 1] (1D value noise).
// Picks a random value at every whole number and blends smoothly between neighbours.
float noise1(float x) {
    // Split x into the whole number and how far we are towards the next one.
    const float whole = std::floor(x);
    const float fraction = x - whole;

    // Ease the fraction so the curve has no sharp corners.
    const float eased = fraction * fraction * (3.0f - 2.0f * fraction);

    // Blend the two random values, then stretch 0..1 to -1..1.
    const float value = glm::mix(hash1(whole), hash1(whole + 1.0f), eased);
    return value * 2.0f - 1.0f;
}

// Brings any angle into the range -180..180 degrees (e.g. 270 becomes -90).
// Used so rotations ease back "the short way round".
float wrap180(float degrees) {
    // Shift, take the remainder of 360, and make it positive.
    degrees = std::fmod(degrees + 180.0f, 360.0f);
    if (degrees < 0.0f) {
        degrees += 360.0f;
    }

    // Shift back.
    return degrees - 180.0f;
}

// Same as above for each of the three Euler angles.
glm::vec3 wrap180(const glm::vec3& degrees) {
    return glm::vec3(wrap180(degrees.x), wrap180(degrees.y), wrap180(degrees.z));
}

// Blends two camera poses: t = 0 gives a, t = 1 gives b.
// Used for every smooth camera move (view switches, interaction fly-in / fly-out).
CameraPose lerpPose(const CameraPose& a, const CameraPose& b, float t) {
    CameraPose result;

    // Blend eye, target and up vector separately.
    result.eye = glm::mix(a.eye, b.eye, t);
    result.target = glm::mix(a.target, b.target, t);
    result.up = glm::mix(a.up, b.up, t);

    // The blended up vector may be shorter than 1, so make it unit length again (fall back to b's up).
    if (glm::length(result.up) > 1e-4f) {
        result.up = glm::normalize(result.up);
    } else {
        result.up = b.up;
    }
    return result;
}

// Returns the text in capital letters (for titles on the HUD).
std::string toUpper(std::string s) {
    for (char& c : s) {
        c = char(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

// =============================================================================================
// Game lookups
// =============================================================================================

// The scene (objects, lights, room size) of the room the player is in now.
Scene& currentScene(GameState& g) {
    return g.rooms[size_t(g.room)].scene;
}

const Scene& currentScene(const GameState& g) {
    return g.rooms[size_t(g.room)].scene;
}

// Window width divided by height, used by the projection matrix (16:9 if the window is minimised).
float aspectRatio(const GameState& g) {
    if (g.fbH <= 0) {
        return 16.0f / 9.0f;
    }
    return float(g.fbW) / float(g.fbH);
}

// HUD scale so text stays readable on any resolution: 1.0 at 900 pixels tall, never below 0.75.
float uiScale(const GameState& g) {
    return std::max(0.75f, float(g.fbH) / 900.0f);
}

// True for the three fixed whole-room views (Top, Front, Side).
bool isFixedView(ViewMode v) {
    return v == ViewMode::Top || v == ViewMode::Front || v == ViewMode::Side;
}

// True while the given keyboard key is held down.
bool keyDown(const GameState& g, int glfwKey) {
    return glfwGetKey(g.window, glfwKey) == GLFW_PRESS;
}

// Mouse position in framebuffer pixels (needed to click the view buttons).
// On HiDPI screens window coordinates and pixels differ, so we rescale.
void cursorPosition(const GameState& g, double& x, double& y) {
    // Mouse position in window coordinates.
    double cursorX = 0.0;
    double cursorY = 0.0;
    glfwGetCursorPos(g.window, &cursorX, &cursorY);

    // Window size in the same coordinates.
    int windowW = 0;
    int windowH = 0;
    glfwGetWindowSize(g.window, &windowW, &windowH);

    // Rescale to framebuffer pixels (skip if the window has no size).
    x = cursorX;
    y = cursorY;
    if (windowW > 0) {
        x = cursorX * double(g.fbW) / double(windowW);
    }
    if (windowH > 0) {
        y = cursorY * double(g.fbH) / double(windowH);
    }
}

// =============================================================================================
// Player (yaw 0 faces -Z, positive yaw turns left)
// =============================================================================================

// Direction the player faces on the floor (no up/down), length 1.
glm::vec3 playerForward(const GameState& g) {
    const float yaw = glm::radians(g.playerYaw);
    return glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw));
}

// Direction to the player's right on the floor, length 1.
glm::vec3 playerRight(const GameState& g) {
    const float yaw = glm::radians(g.playerYaw);
    return glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
}

// Direction the player looks, including looking up/down (pitch), length 1.
glm::vec3 playerLookDirection(const GameState& g) {
    const float yaw = glm::radians(g.playerYaw);
    const float pitch = glm::radians(g.playerPitch);
    return glm::vec3(-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
}

// Where the first-person camera sits: eye height above the feet,
// plus a small head bob (up/down) and sway (left/right) while walking.
glm::vec3 playerEyePosition(const GameState& g) {
    // Bob and sway follow the walk cycle; moveBlend is 0 when standing still so they vanish.
    const float bobUp = 0.045f * (std::fabs(std::sin(g.walkPhase)) - 0.5f) * g.moveBlend;
    const float swaySide = 0.025f * std::sin(g.walkPhase) * g.moveBlend;

    // Feet + eye height + bob, then shift sideways by the sway.
    const glm::vec3 eye = g.playerPos + glm::vec3(0.0f, kEyeHeight + bobUp, 0.0f);
    return eye + playerRight(g) * swaySide;
}

// Model matrix of the player character (requirement: each model has its own transform).
// Translate to the feet, turn to face the walking direction, then add walking bob, lean and sway.
glm::mat4 playerModelMatrix(const GameState& g) {
    // Small hop on every step.
    const float bob = 0.035f * std::fabs(std::sin(g.walkPhase)) * g.moveBlend;
    glm::mat4 m = glm::translate(glm::mat4(1.0f), g.playerPos + glm::vec3(0.0f, bob, 0.0f));

    // The model faces +Z; turning by yaw + 180 makes it face playerForward(). Hips twist a little while walking.
    const float turnDeg = g.playerYaw + 180.0f + 3.0f * std::sin(g.walkPhase) * g.moveBlend;
    m = glm::rotate(m, glm::radians(turnDeg), glm::vec3(0, 1, 0));

    // Lean forward while walking.
    m = glm::rotate(m, glm::radians(3.0f * g.moveBlend), glm::vec3(1, 0, 0));

    // Sway left/right with each step.
    m = glm::rotate(m, glm::radians(2.5f * std::sin(g.walkPhase) * g.moveBlend), glm::vec3(0, 0, 1));
    return m;
}

// Puts the player at a position and facing, and restarts the walk cycle
// (used when entering a room and by the screenshot tour).
void placePlayer(GameState& g, const glm::vec3& feet, float yawDeg, float pitchDeg) {
    // Position and facing.
    g.playerPos = feet;
    g.playerYaw = yawDeg;
    g.playerPitch = pitchDeg;

    // Standing still: no walk cycle, no footstep pending.
    g.walkPhase = 0.0f;
    g.moveBlend = 0.0f;
    g.stepTimer = 0.0f;
}

// =============================================================================================
// Objects
// =============================================================================================

// World-space box around an object (used for collision).
// Moves the 8 corners of the model's own box through the object's model matrix and keeps the min/max.
Box3 worldBox(const SceneObject& o) {
    const glm::mat4 m = o.modelMatrix();
    const glm::vec3 lo = o.model->boundsMin;
    const glm::vec3 hi = o.model->boundsMax;

    // Start with an "empty" box that any point will grow.
    Box3 box;
    box.min = glm::vec3(FLT_MAX);
    box.max = glm::vec3(-FLT_MAX);

    // The 8 corners: each bit of i chooses low or high on one axis.
    for (int i = 0; i < 8; ++i) {
        glm::vec3 corner = lo;
        if (i & 1) corner.x = hi.x;
        if (i & 2) corner.y = hi.y;
        if (i & 4) corner.z = hi.z;

        // Move the corner into the world and grow the box around it.
        const glm::vec3 world = glm::vec3(m * glm::vec4(corner, 1.0f));
        box.min = glm::min(box.min, world);
        box.max = glm::max(box.max, world);
    }
    return box;
}

// =============================================================================================
// Drawing
// =============================================================================================

// Sends one object's model matrix, normal matrix, colour tint and glow to the shader before drawing it.
// The normal matrix keeps lighting correct when the object is rotated or scaled.
void setObjectUniforms(GameState& g, const glm::mat4& model, const glm::vec3& tint, const glm::vec3& emissive) {
    g.shader.setMat4("uModel", model);
    g.shader.setMat3("uNormalMat", glm::transpose(glm::inverse(glm::mat3(model))));
    g.shader.setVec3("uTint", tint);
    g.shader.setVec3("uEmissive", emissive);
}

// =============================================================================================
// HUD look
// =============================================================================================

// Same colour with its transparency multiplied by a (used to fade HUD elements in and out).
glm::vec4 withAlpha(glm::vec4 c, float a) {
    c.a = c.a * a;
    return c;
}

// Text size rounded to a whole number (stb_easy_font letters look uneven at fractional sizes).
float textScale(float base, float ui) {
    return std::max(1.0f, std::floor(base * ui + 0.25f));
}

// Outline of a rectangle drawn as four bars: top, bottom, left, right.
void panelFrame(Hud& hud, float x, float y, float w, float h, float thickness, const glm::vec4& color) {
    const float t = thickness;
    hud.rect(x, y, w, t, color);                       // top
    hud.rect(x, y + h - t, w, t, color);               // bottom
    hud.rect(x, y + t, t, h - 2.0f * t, color);        // left
    hud.rect(x + w - t, y + t, t, h - 2.0f * t, color); // right
}

// Old paper sheet used by the map, riddle and win screen:
// warm paper, edges that darken towards the rim, and a double ink border.
void parchmentPanel(Hud& hud, float x, float y, float w, float h, float ui, float alpha) {
    const glm::vec4 ink(0.22f, 0.13f, 0.07f, 1.0f);

    // The paper itself.
    hud.rect(x, y, w, h, glm::vec4(0.85f, 0.77f, 0.58f, 0.97f * alpha));

    // Scorched edges: 7 brown frames, each a bit further in and a bit lighter.
    const float band = std::max(2.0f, std::round(5.0f * ui));
    for (int i = 0; i < 7; ++i) {
        const float inset = float(i) * band;
        const glm::vec4 burn(0.42f, 0.27f, 0.10f, (0.26f - 0.035f * float(i)) * alpha);
        panelFrame(hud, x + inset, y + inset, w - 2.0f * inset, h - 2.0f * inset, band, burn);
    }

    // Thick ink line, and a thin one just inside it.
    const float margin = std::round(12.0f * ui);
    const float line = std::max(1.0f, std::round(2.0f * ui));
    panelFrame(hud, x + margin, y + margin, w - 2.0f * margin, h - 2.0f * margin, line, withAlpha(ink, 0.75f * alpha));
    const float inner = margin + 4.0f * line;
    panelFrame(hud, x + inner, y + inner, w - 2.0f * inner, h - 2.0f * inner, 1.0f, withAlpha(ink, 0.35f * alpha));
}

// Draws text centred horizontally on centerX.
void centeredText(Hud& hud, float centerX, float y, const std::string& s, float scale, const glm::vec4& color) {
    // textWidth includes one trailing letter gap of 'scale' pixels, so remove it before centring.
    const float width = hud.textWidth(s, scale) - scale;
    hud.text(centerX - width * 0.5f, y, s, scale, color);
}
