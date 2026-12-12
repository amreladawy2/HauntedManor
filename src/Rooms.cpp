// The two rooms (Library and Nursery): building the walls, entering a room, and switching rooms with a fade.
#include "Features.h"
#include "Helpers.h"

#include "Audio.h"
#include "Paths.h"
#include "Primitives.h"
#include "Texture.h"

#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

constexpr float kFadeOutSeconds = 0.3f;     // room switch: fade to black...
constexpr float kFadeInSeconds = 0.55f;     // ...and back in
constexpr float kSkirtingHeight = 0.16f;    // dark wood board along the bottom of each wall
constexpr float kSkirtingThickness = 0.035f;

// REQ ground surface: builds the room's floor, ceiling, four walls and skirting boards.
// Each piece is a flat quad (or thin box) with a tiled texture and its own model matrix.
// The pieces face INTO the room, so with back-face culling the outside of a wall is invisible.
void buildRoomWalls(Room& room) {
    const RoomShell& shell = room.scene.room;
    const float W = shell.size.x;   // width  (x)
    const float H = shell.size.y;   // height (y)
    const float D = shell.size.z;   // depth  (z)

    // Load the four textures this room uses.
    const GLuint floorTexture = loadTexture(resolvePath("assets/textures/" + shell.floorTex + ".png"));
    const GLuint wallTexture = loadTexture(resolvePath("assets/textures/" + shell.wallTex + ".png"));
    const GLuint ceilingTexture = loadTexture(resolvePath("assets/textures/" + shell.ceilingTex + ".png"));
    const GLuint trimTexture = loadTexture(resolvePath("assets/textures/wood_dark.png"));

    const glm::mat4 identity(1.0f);
    const glm::vec3 xAxis(1, 0, 0);
    const glm::vec3 yAxis(0, 1, 0);

    // makeQuad builds a rectangle facing +Z; each rotation below turns it to face into the room.

    // Floor: lie the quad flat (rotate -90 degrees about X so it faces up).
    WallPiece floor;
    floor.mesh = makeQuad(W, D, W * shell.floorTile, D * shell.floorTile, floorTexture);
    floor.model = glm::rotate(identity, glm::radians(-90.0f), xAxis);
    floor.side = WALL_FLOOR;
    room.walls.push_back(floor);

    // Ceiling: lift to height H and rotate +90 degrees about X so it faces down.
    WallPiece ceiling;
    ceiling.mesh = makeQuad(W, D, W * shell.wallTile, D * shell.wallTile, ceilingTexture);
    ceiling.model = glm::translate(identity, glm::vec3(0, H, 0)) * glm::rotate(identity, glm::radians(90.0f), xAxis);
    ceiling.side = WALL_CEILING;
    room.walls.push_back(ceiling);

    // Back wall (-Z): already faces +Z, just move it back.
    WallPiece back;
    back.mesh = makeQuad(W, H, W * shell.wallTile, H * shell.wallTile, wallTexture);
    back.model = glm::translate(identity, glm::vec3(0, H * 0.5f, -D * 0.5f));
    back.side = WALL_BACK;
    room.walls.push_back(back);

    // Front wall (+Z): move it forward and turn it around (180 degrees) to face -Z.
    WallPiece front;
    front.mesh = makeQuad(W, H, W * shell.wallTile, H * shell.wallTile, wallTexture);
    front.model = glm::translate(identity, glm::vec3(0, H * 0.5f, D * 0.5f)) *
                  glm::rotate(identity, glm::radians(180.0f), yAxis);
    front.side = WALL_FRONT;
    room.walls.push_back(front);

    // Left wall (-X): move left and turn +90 degrees to face +X.
    WallPiece left;
    left.mesh = makeQuad(D, H, D * shell.wallTile, H * shell.wallTile, wallTexture);
    left.model = glm::translate(identity, glm::vec3(-W * 0.5f, H * 0.5f, 0)) *
                 glm::rotate(identity, glm::radians(90.0f), yAxis);
    left.side = WALL_LEFT;
    room.walls.push_back(left);

    // Right wall (+X): move right and turn -90 degrees to face -X.
    WallPiece right;
    right.mesh = makeQuad(D, H, D * shell.wallTile, H * shell.wallTile, wallTexture);
    right.model = glm::translate(identity, glm::vec3(W * 0.5f, H * 0.5f, 0)) *
                  glm::rotate(identity, glm::radians(-90.0f), yAxis);
    right.side = WALL_RIGHT;
    room.walls.push_back(right);

    // Skirting boards: one thin wooden box at the bottom of each wall.
    // Each belongs to its wall's side so it disappears together with a cut-away wall.
    const float sh = kSkirtingHeight;
    const float st = kSkirtingThickness;

    WallPiece skirtBack;
    skirtBack.mesh = makeBox(glm::vec3(W, sh, st), 1.5f, trimTexture);
    skirtBack.model = glm::translate(identity, glm::vec3(0, sh * 0.5f, -D * 0.5f + st * 0.5f));
    skirtBack.side = WALL_BACK;
    room.walls.push_back(skirtBack);

    WallPiece skirtFront;
    skirtFront.mesh = makeBox(glm::vec3(W, sh, st), 1.5f, trimTexture);
    skirtFront.model = glm::translate(identity, glm::vec3(0, sh * 0.5f, D * 0.5f - st * 0.5f));
    skirtFront.side = WALL_FRONT;
    room.walls.push_back(skirtFront);

    WallPiece skirtLeft;
    skirtLeft.mesh = makeBox(glm::vec3(st, sh, D - 2 * st), 1.5f, trimTexture);
    skirtLeft.model = glm::translate(identity, glm::vec3(-W * 0.5f + st * 0.5f, sh * 0.5f, 0));
    skirtLeft.side = WALL_LEFT;
    room.walls.push_back(skirtLeft);

    WallPiece skirtRight;
    skirtRight.mesh = makeBox(glm::vec3(st, sh, D - 2 * st), 1.5f, trimTexture);
    skirtRight.model = glm::translate(identity, glm::vec3(W * 0.5f - st * 0.5f, sh * 0.5f, 0));
    skirtRight.side = WALL_RIGHT;
    room.walls.push_back(skirtRight);
}

// Makes room 'index' the current room.
// First visit: the player starts at the room's spawn point; later visits: where they left it.
// Also resets the objects, starts the room's ambient sound and puts the camera straight in place.
void enterRoom(GameState& g, int index) {
    g.room = index;
    Room& room = g.rooms[size_t(index)];

    // Place the player: spawn point the first time, saved spot afterwards.
    if (!room.visited) {
        placePlayer(g, room.scene.spawnPos, room.scene.spawnYawDeg);
        room.visited = true;
    } else {
        placePlayer(g, room.savedPos, room.savedYaw, room.savedPitch);
    }

    // Every object back to its initial pose; one horror-animation slot per object.
    for (SceneObject& object : room.scene.objects) {
        object.resetAnim();
    }
    g.hauntAngle.assign(room.scene.objects.size(), 0.0f);
    g.hauntWeight.assign(room.scene.objects.size(), 1.0f);

    // This room's background sound.
    Audio::loop(room.scene.ambientSound);

    // Furniture boxes first: the third-person camera needs them to avoid furniture.
    collectSolidObjects(g);

    // Put the camera directly at the pose for the current view (no glide after a room switch).
    switch (g.view) {
    case ViewMode::FirstPerson: g.camera = firstPersonCamera(g); break;
    case ViewMode::ThirdPerson: g.camera = thirdPersonCamera(g); break;
    case ViewMode::Top: g.camera = topViewCamera(g); break;
    case ViewMode::Front: g.camera = frontViewCamera(g); break;
    case ViewMode::Side: g.camera = sideViewCamera(g); break;
    }

    // No "[E]" prompt until the next update finds one.
    g.promptObject = -1;
}

// REQ switch scenes at any time (TAB / F1 / F2).
// Does not switch at once: it remembers the wanted room and updateRoomFade() fades to black first.
// Pressing the key again during the fade-out to go back simply cancels the switch.
void requestRoomSwitch(GameState& g, int index) {
    // The room we are already heading to (the pending one, or the current one).
    int heading = g.room;
    if (g.pendingRoom >= 0) {
        heading = g.pendingRoom;
    }
    if (index == heading) {
        return;
    }

    // Changed our mind during the fade-out: stay here and just fade back in.
    if (index == g.room) {
        g.pendingRoom = -1;
        return;
    }

    // Stop any object interaction, play the switch sound and start the fade-out.
    cancelInteraction(g);
    Audio::play("switch");
    g.pendingRoom = index;
}

// The black fade between rooms. While a switch is pending the screen fades to black;
// once fully black we leave the old room (remember the player's spot, reset objects, stop its sound)
// and enter the new one. Otherwise the black fades away again.
void updateRoomFade(GameState& g, float dt) {
    // No switch pending: fade back in (towards no black).
    if (g.pendingRoom < 0) {
        g.fade = std::max(0.0f, g.fade - dt / kFadeInSeconds);
        return;
    }

    // Switch pending: fade out (towards full black).
    g.fade = g.fade + dt / kFadeOutSeconds;
    if (g.fade < 1.0f) {
        return;
    }
    g.fade = 1.0f;

    // Fully black: remember where the player stood in the old room.
    Room& oldRoom = g.rooms[size_t(g.room)];
    oldRoom.savedPos = g.playerPos;
    oldRoom.savedYaw = g.playerYaw;
    oldRoom.savedPitch = g.playerPitch;

    // Reset the old room's objects and stop its sound.
    for (SceneObject& object : oldRoom.scene.objects) {
        object.resetAnim();
    }
    Audio::stop(oldRoom.scene.ambientSound);

    // Go to the new room.
    enterRoom(g, g.pendingRoom);
    g.pendingRoom = -1;
}

// Collects the world-space boxes of the solid furniture in the current room (for collision).
// solids3d keeps the camera out of furniture; solids2d (floor footprints) blocks the player.
// Hidden quest objects (the map before it appears, etc.) are skipped.
void collectSolidObjects(GameState& g) {
    g.solids3d.clear();
    g.solids2d.clear();

    for (const SceneObject& object : currentScene(g).objects) {
        // Skip decorations, objects without a model and hidden quest objects.
        if (!object.solid || !object.model || isObjectHidden(g, object)) {
            continue;
        }

        // The object's box in the world.
        const Box3 box = worldBox(object);
        g.solids3d.push_back(box);

        // Only boxes between ankle and head height block walking (rugs and chandeliers never do).
        const bool reachesAboveAnkle = box.max.y > 0.1f;
        const bool startsBelowHead = box.min.y < 1.9f;
        if (reachesAboveAnkle && startsBelowHead) {
            Box2 footprint;
            footprint.min = glm::vec2(box.min.x, box.min.z);
            footprint.max = glm::vec2(box.max.x, box.max.z);
            g.solids2d.push_back(footprint);
        }
    }
}
