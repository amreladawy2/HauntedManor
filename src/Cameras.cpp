// The five camera modes, smooth camera following, and the view/projection matrices.
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "Features.h"
#include "Helpers.h"

constexpr float kFovDeg = 60.0f;         // vertical field of view in degrees
constexpr float kNearPlane = 0.05f;
constexpr float kFarPlane = 100.0f;
constexpr float kFixedViewTilt = 32.0f;  // Front/Side views look down at the room by this many degrees

// Geometry helper for the third-person camera: the line goes from 'from' (inside the room box) to 'to'.
// Returns how much of the line (0..1) stays inside the box [lo, hi]. 1 = the whole line is inside.
static float clipToBox(const glm::vec3& from, const glm::vec3& to, const glm::vec3& lo, const glm::vec3& hi) {
    float fraction = 1.0f;
    // Check the three axes x, y, z one by one.
    for (int axis = 0; axis < 3; ++axis) {
        float length = to[axis] - from[axis];
        // The line leaves through the high side: shorten it so it ends on that side.
        if (to[axis] > hi[axis] && length > 1e-6f) fraction = std::min(fraction, (hi[axis] - from[axis]) / length);
        // The line leaves through the low side: same idea.
        if (to[axis] < lo[axis] && length < -1e-6f) fraction = std::min(fraction, (lo[axis] - from[axis]) / length);
    }
    return std::clamp(fraction, 0.0f, 1.0f);
}

// Geometry helper for the third-person camera: where (0..1) does the line from->to ENTER the box [lo, hi]?
// Returns 1 when it misses the box or starts inside it (then the box does not block the camera).
static float segmentEnter(const glm::vec3& from, const glm::vec3& to, const glm::vec3& lo, const glm::vec3& hi) {
    glm::vec3 line = to - from;
    float enter = 0.0f, leave = 1.0f;
    // "Slab" test: on each axis find where the line is between the two box sides.
    for (int axis = 0; axis < 3; ++axis) {
        // Line parallel to this axis' sides: it misses unless it already lies between them.
        if (std::fabs(line[axis]) < 1e-6f) {
            if (from[axis] < lo[axis] || from[axis] > hi[axis]) return 1.0f;
            continue;
        }
        // Where the line crosses the low and the high side on this axis.
        float tLow = (lo[axis] - from[axis]) / line[axis];
        float tHigh = (hi[axis] - from[axis]) / line[axis];
        if (tLow > tHigh) std::swap(tLow, tHigh);
        // Keep the overlap of all axes; no overlap means the line misses the box.
        enter = std::max(enter, tLow);
        leave = std::min(leave, tHigh);
        if (enter > leave) return 1.0f;
    }
    // Started inside the box (enter = 0): ignore it.
    if (enter > 0.0f) return enter;
    return 1.0f;
}

// First-person camera. REQ: the camera is the player's eyes.
// How: the eye is at head height (with a small walking bob) and looks along the player's view direction.
CameraPose firstPersonCamera(const GameState& g) {
    CameraPose pose;
    pose.eye = playerEyePosition(g);
    pose.target = pose.eye + playerLookDirection(g);
    return pose;
}

// Third-person camera. REQ: over the shoulder, the player's upper body visible.
// How: place the camera behind/above/right of the head, then a "spring arm" pulls it closer
// to the shoulder whenever a wall, the ceiling or tall furniture is in the way.
CameraPose thirdPersonCamera(const GameState& g) {
    // Room size: width (x), height (y), depth (z). The room is centred on x/z, floor at y = 0.
    glm::vec3 roomSize = currentScene(g).room.size;
    glm::vec3 right = playerRight(g);
    glm::vec3 head = g.playerPos + glm::vec3(0.0f, 1.8f, 0.0f);

    // Direction from the camera to the head: the player's facing, tilted by looking up/down (limited arc).
    float yaw = glm::radians(g.playerYaw);
    float arc = glm::radians(std::clamp(g.playerPitch, -40.0f, 30.0f));
    glm::vec3 orbitDir(-std::sin(yaw) * std::cos(arc), std::sin(arc), -std::cos(yaw) * std::cos(arc));

    // Wanted camera spot: 2.3 m behind the head, 0.6 m higher, 0.45 m to the right (over the shoulder).
    glm::vec3 eye = head - orbitDir * 2.3f + glm::vec3(0.0f, 0.6f, 0.0f) + right * 0.45f;

    // Look at a point 4 m in front of the player, a bit below head height.
    CameraPose pose;
    pose.target = head + glm::vec3(0.0f, -0.25f, 0.0f) + playerLookDirection(g) * 4.0f + right * 0.2f;

    // Spring arm, part 1: the line from the shoulder to the camera must stay inside the room (20 cm margin).
    glm::vec3 shoulder = g.playerPos + glm::vec3(0.0f, 1.75f, 0.0f) + right * 0.3f;
    glm::vec3 roomLow(-roomSize.x * 0.5f + 0.2f, 0.25f, -roomSize.z * 0.5f + 0.2f);
    glm::vec3 roomHigh(roomSize.x * 0.5f - 0.2f, roomSize.y - 0.2f, roomSize.z * 0.5f - 0.2f);
    float armLength = clipToBox(shoulder, eye, roomLow, roomHigh);

    // Spring arm, part 2: stop before the first solid piece of furniture on that line.
    for (const Box3& box : g.solids3d) {
        float hit = segmentEnter(shoulder, eye, box.min - glm::vec3(0.2f), box.max + glm::vec3(0.2f));
        armLength = std::min(armLength, hit);
    }

    // Shorten the arm and make sure the eye is inside the room.
    eye = shoulder + (eye - shoulder) * armLength;
    pose.eye = glm::clamp(eye, roomLow, roomHigh);
    return pose;
}

// Top view. REQ: the Top button shows the whole room from above.
// How: look straight down from a height where the whole room fits on screen.
CameraPose topViewCamera(const GameState& g) {
    glm::vec3 roomSize = currentScene(g).room.size;
    float tanHalfFov = std::tan(glm::radians(kFovDeg * 0.5f));
    float aspect = std::max(aspectRatio(g), 0.1f);

    // Height needed so the room depth fits vertically and the room width fits horizontally.
    float fitDepth = (roomSize.z * 0.5f) / tanHalfFov;
    float fitWidth = (roomSize.x * 0.5f) / (tanHalfFov * aspect);
    float height = std::max(fitDepth, fitWidth);

    // Camera above the wall tops (+6% margin), looking at the room centre. "Up" on screen is -Z.
    CameraPose pose;
    pose.eye = glm::vec3(0.0f, roomSize.y + height * 1.06f, 0.0f);
    pose.target = glm::vec3(0.0f);
    pose.up = glm::vec3(0.0f, 0.0f, -1.0f);
    return pose;
}

// Front view. REQ: the Front button shows the whole room from the front.
// How: a raised 3/4 view from outside the +Z wall (that wall is not drawn), far enough back
// that the room width and the tilted floor + wall height both fit on screen.
CameraPose frontViewCamera(const GameState& g) {
    glm::vec3 roomSize = currentScene(g).room.size;
    float tanHalfFov = std::tan(glm::radians(kFovDeg * 0.5f));
    float aspect = std::max(aspectRatio(g), 0.1f);
    float tilt = glm::radians(kFixedViewTilt);

    // Distance needed horizontally (room width) and vertically (tilted floor + wall height).
    float fitWidth = (roomSize.x * 0.5f) / (tanHalfFov * aspect) + roomSize.z * 0.5f * std::cos(tilt);
    float fitHeight = (roomSize.z * std::sin(tilt) + roomSize.y * std::cos(tilt)) * 0.5f / tanHalfFov;
    float distance = std::max(fitWidth, fitHeight) * 1.08f;

    // Camera out along +Z and up by the tilt angle, looking at a point 30% up the room's height.
    CameraPose pose;
    pose.target = glm::vec3(0.0f, roomSize.y * 0.3f, 0.0f);
    glm::vec3 backAndUp(0.0f, std::sin(tilt), std::cos(tilt));
    pose.eye = pose.target + backAndUp * distance;
    return pose;
}

// Side view. REQ: the Side button shows the whole room from the side.
// How: exactly like the front view, but from outside the +X wall (width and depth swapped).
CameraPose sideViewCamera(const GameState& g) {
    glm::vec3 roomSize = currentScene(g).room.size;
    float tanHalfFov = std::tan(glm::radians(kFovDeg * 0.5f));
    float aspect = std::max(aspectRatio(g), 0.1f);
    float tilt = glm::radians(kFixedViewTilt);

    // Distance needed horizontally (room depth) and vertically (tilted floor + wall height).
    float fitWidth = (roomSize.z * 0.5f) / (tanHalfFov * aspect) + roomSize.x * 0.5f * std::cos(tilt);
    float fitHeight = (roomSize.x * std::sin(tilt) + roomSize.y * std::cos(tilt)) * 0.5f / tanHalfFov;
    float distance = std::max(fitWidth, fitHeight) * 1.08f;

    // Camera out along +X and up by the tilt angle, looking at a point 30% up the room's height.
    CameraPose pose;
    pose.target = glm::vec3(0.0f, roomSize.y * 0.3f, 0.0f);
    glm::vec3 sideAndUp(std::cos(tilt), std::sin(tilt), 0.0f);
    pose.eye = pose.target + sideAndUp * distance;
    return pose;
}

// Moves the camera every frame. REQ: the camera follows the selected view and glides smoothly between views.
// How: ask the pose function of the current view where the camera should be, then move the
// real camera a fraction of the way there (exponential smoothing, frame-rate independent).
void updateCamera(GameState& g, float dt) {
    // During an object interaction the interaction code moves the camera, not us.
    if (g.phase != InteractPhase::None) return;

    // Where the camera wants to be for the current view.
    CameraPose wanted;
    switch (g.view) {
    case ViewMode::FirstPerson: wanted = firstPersonCamera(g); break;
    case ViewMode::ThirdPerson: wanted = thirdPersonCamera(g); break;
    case ViewMode::Top:         wanted = topViewCamera(g); break;
    case ViewMode::Front:       wanted = frontViewCamera(g); break;
    case ViewMode::Side:        wanted = sideViewCamera(g); break;
    }

    // The view-change glide timer counts down to 0.
    g.viewTransition = std::max(0.0f, g.viewTransition - dt);

    // How fast to follow: slow while switching views, almost rigid in first person.
    float rate = 8.0f;
    if (g.viewTransition > 0.0f) {
        rate = 4.5f;
    } else if (g.view == ViewMode::FirstPerson) {
        rate = 30.0f;
    } else if (g.view == ViewMode::ThirdPerson) {
        rate = 10.0f;
    }

    // Move part of the way toward the wanted pose (the same speed at any frame rate).
    float amount = 1.0f - std::exp(-rate * dt);
    g.camera = lerpPose(g.camera, wanted, amount);
}

// Builds the view matrix. REQ: camera transform (lookAt), plus the horror camera shake and roll.
// How: add the shake offsets to the smoothed camera, pick a safe "up" vector, tilt it by the roll, call lookAt.
glm::mat4 viewMatrix(const GameState& g) {
    // Eye and looking direction, including the horror shake.
    glm::vec3 eye = g.camera.eye + g.shakeEye;
    glm::vec3 forward = g.camera.target + g.shakeTarget - eye;
    if (glm::length(forward) > 1e-5f) {
        forward = glm::normalize(forward);
    } else {
        forward = glm::vec3(0.0f, 0.0f, -1.0f);
    }

    // The "up" direction of the screen.
    glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
    if (glm::length(g.camera.up) > 1e-5f) up = glm::normalize(g.camera.up);

    // lookAt breaks when looking exactly along "up", so pick another one then.
    if (std::fabs(glm::dot(forward, up)) > 0.999f) {
        if (std::fabs(forward.y) > 0.9f) {
            up = glm::vec3(0.0f, 0.0f, -1.0f);
        } else {
            up = glm::vec3(0.0f, 1.0f, 0.0f);
        }
    }

    // Horror roll: rotate "up" around the looking direction so the picture tilts.
    if (g.shakeRoll != 0.0f) {
        glm::mat4 roll = glm::rotate(glm::mat4(1.0f), glm::radians(g.shakeRoll), forward);
        up = glm::vec3(roll * glm::vec4(up, 0.0f));
    }

    return glm::lookAt(eye, eye + forward, up);
}

// Builds the projection matrix. REQ: perspective projection with a 60 degree field of view.
// How: glm::perspective with the window's aspect ratio and near/far planes 0.05 m and 100 m.
glm::mat4 projectionMatrix(const GameState& g) {
    float aspect = std::max(aspectRatio(g), 0.01f);
    return glm::perspective(glm::radians(kFovDeg), aspect, kNearPlane, kFarPlane);
}
