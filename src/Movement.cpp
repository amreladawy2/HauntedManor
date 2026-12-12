// Keyboard navigation: walking, turning, looking, collision, room boundaries and footsteps.
#include <algorithm>
#include <cmath>

#include "Audio.h"
#include "Features.h"
#include "Helpers.h"

constexpr float kWalkSpeed = 2.6f;        // metres per second
constexpr float kRunFactor = 1.7f;        // Shift multiplies the speed by this
constexpr float kTurnSpeed = 100.0f;      // degrees per second (LEFT / RIGHT arrows)
constexpr float kPitchSpeed = 70.0f;      // degrees per second (UP / DOWN arrows)
constexpr float kMaxPitch = 80.0f;        // look up/down limit in degrees
constexpr float kPlayerRadius = 0.25f;    // collision circle around the feet
constexpr float kStepInterval = 0.45f;    // seconds between footsteps at walking speed
constexpr float kBoundaryHintTime = 1.6f; // how long the "edge of the room" hint shows
constexpr float kBumpCooldown = 0.6f;     // minimum time between two "bump" sounds
constexpr float kTwoPi = 6.28318530718f;

// Moves the player with the keyboard. REQ: time-based movement (W/S forward/back, A/D strafe,
// arrow keys turn and look), stay inside the room, never walk through furniture, footstep sounds.
// How: read keys -> turn -> compute a step (speed * dt) -> test X and Z separately against furniture
// boxes -> clamp to the room rectangle -> advance the walk animation and play footsteps.
void movePlayer(GameState& g, float dt) {
    // Count down the boundary hint and the bump sound cooldown.
    g.boundaryHintTimer = std::max(0.0f, g.boundaryHintTimer - dt);
    g.bumpCooldown = std::max(0.0f, g.bumpCooldown - dt);

    // Keys are ignored during an object interaction, the riddle, the win screen and the jump scare.
    // (The walk animation below still runs, so the player settles back to standing still.)
    bool acceptInput = true;
    if (g.phase != InteractPhase::None) acceptInput = false;
    if (g.riddleOpen || g.winScreen) acceptInput = false;
    if (g.scareTime >= 0.0f) acceptInput = false;

    // Read the keys as numbers: +1 for one key, -1 for the opposite key, 0 for none (or both).
    float forwardInput = 0.0f, strafeInput = 0.0f, turnInput = 0.0f, lookInput = 0.0f;
    bool running = false;
    if (acceptInput) {
        if (keyDown(g, GLFW_KEY_W)) forwardInput += 1.0f;
        if (keyDown(g, GLFW_KEY_S)) forwardInput -= 1.0f;
        if (keyDown(g, GLFW_KEY_D)) strafeInput += 1.0f;
        if (keyDown(g, GLFW_KEY_A)) strafeInput -= 1.0f;
        if (keyDown(g, GLFW_KEY_LEFT)) turnInput += 1.0f;    // positive yaw = turn left
        if (keyDown(g, GLFW_KEY_RIGHT)) turnInput -= 1.0f;
        if (keyDown(g, GLFW_KEY_UP)) lookInput += 1.0f;
        if (keyDown(g, GLFW_KEY_DOWN)) lookInput -= 1.0f;
        running = keyDown(g, GLFW_KEY_LEFT_SHIFT) || keyDown(g, GLFW_KEY_RIGHT_SHIFT);
    }

    // Turn left/right and look up/down: degrees per second times dt, so it is the same at any frame rate.
    g.playerYaw = std::fmod(g.playerYaw + turnInput * kTurnSpeed * dt, 360.0f);
    g.playerPitch = std::clamp(g.playerPitch + lookInput * kPitchSpeed * dt, -kMaxPitch, kMaxPitch);

    // Walking direction on the floor (x, z): forward/back plus sideways.
    glm::vec3 forward = playerForward(g);
    glm::vec3 right = playerRight(g);
    glm::vec2 direction = glm::vec2(forward.x, forward.z) * forwardInput + glm::vec2(right.x, right.z) * strafeInput;

    // Walking diagonally (W + D) must not be faster than walking straight.
    if (glm::length(direction) > 1.0f) direction = glm::normalize(direction);

    // The step for this frame = direction * speed * dt (time-based). Shift makes it faster.
    float speed = kWalkSpeed;
    if (running) speed = kWalkSpeed * kRunFactor;
    glm::vec2 step = direction * speed * dt;

    // Collision test: is the point (x, z) inside a furniture box made bigger by the player's radius?
    auto insideBox = [](glm::vec2 point, const Box2& box) {
        return point.x > box.min.x - kPlayerRadius && point.x < box.max.x + kPlayerRadius &&
               point.y > box.min.y - kPlayerRadius && point.y < box.max.y + kPlayerRadius;
    };

    // A move is blocked only when it ENTERS a box. If we already stand inside one, we may walk out of it.
    auto isBlocked = [&](glm::vec2 from, glm::vec2 to) {
        for (const Box2& box : g.solids2d) {
            if (insideBox(to, box) && !insideBox(from, box)) return true;
        }
        return false;
    };

    // Move along X first, then along Z. Testing each axis alone lets the player slide along furniture.
    glm::vec2 start(g.playerPos.x, g.playerPos.z);
    glm::vec2 position = start;
    glm::vec2 tryX(position.x + step.x, position.y);
    if (!isBlocked(position, tryX)) position = tryX;
    glm::vec2 tryZ(position.x, position.y + step.y);
    if (!isBlocked(position, tryZ)) position = tryZ;

    // Room boundary: keep the player inside the walkable rectangle of this room.
    const Scene& scene = currentScene(g);
    glm::vec2 clamped = glm::clamp(position, scene.boundsMin, scene.boundsMax);

    // If we were walking and the boundary stopped us: show the hint and play a "bump" (not too often).
    bool tryingToMove = glm::length(step) > 0.0f;
    bool hitBoundary = glm::length(clamped - position) > 1e-6f;
    if (tryingToMove && hitBoundary) {
        g.boundaryHintTimer = kBoundaryHintTime;
        if (g.bumpCooldown <= 0.0f) {
            Audio::play("bump");
            g.bumpCooldown = kBumpCooldown;
        }
    }

    // Store the final position (the feet stay at the same height).
    position = clamped;
    g.playerPos.x = position.x;
    g.playerPos.z = position.y;

    // Walk animation: we count as "moving" when we really covered ground (not when walking into a wall).
    float moved = glm::length(position - start);
    bool moving = dt > 0.0f && moved / dt > 0.3f;

    // moveBlend eases smoothly toward 1 while walking and toward 0 when standing (drives head bob / body sway).
    float target = 0.0f;
    if (moving) target = 1.0f;
    g.moveBlend += (target - g.moveBlend) * (1.0f - std::exp(-8.0f * dt));

    if (moving) {
        // rate = 1 at walking speed, about 1.7 when running.
        float rate = moved / dt / kWalkSpeed;

        // walkPhase goes once around the circle (2 pi) every two steps.
        g.walkPhase = std::fmod(g.walkPhase + dt * rate * kTwoPi / (2.0f * kStepInterval), kTwoPi);

        // Footstep sound each time the step timer runs out (faster steps when running).
        g.stepTimer -= dt;
        if (g.stepTimer <= 0.0f) {
            Audio::play("footstep");
            g.stepTimer = kStepInterval / std::max(rate, 0.5f);
        }
    } else {
        // Standing still: the first step will sound shortly after we start walking again.
        g.stepTimer = 0.12f;
    }
}
