// Drawing the 3D world: per-frame shader setup, the room, the furniture, the player and the ghost light.
#include "Features.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

constexpr float kMapGrowSeconds = 1.6f;          // the map grows out of a glow when it appears
constexpr float kPlayerHideDistance = 0.45f;     // camera closer than this to the body: hide the player model
constexpr float kPlayerBlockDistance = 0.55f;    // player this close to the interaction camera's sight line: hide

// Sets everything the shader needs once per frame: clears the screen, then sends the camera
// matrices, ambient light, fog, time, horror amount, screen size and all lights to the shader.
// The clear colour copies the fog + horror colour grade of scene.frag, so the background
// looks exactly like fully fogged walls.
void setupFrameUniforms(GameState& g) {
    const Scene& scene = currentScene(g);
    const float horror = g.horrorBlend;

    // Background colour, step 1: fog colour to linear light, blended to near-black red under horror.
    const glm::vec3 fogLinear = glm::pow(glm::max(scene.fogColor, glm::vec3(0.0f)), glm::vec3(2.2f));
    glm::vec3 background = glm::mix(fogLinear, glm::vec3(0.025f, 0.0f, 0.002f), horror);

    // Step 2: horror drains some colour (mix towards grey)...
    const float grey = glm::dot(background, glm::vec3(0.2126f, 0.7152f, 0.0722f));
    background = glm::mix(background, glm::vec3(grey), 0.4f * horror);

    // Step 3: ...pushes it towards red and darkens it slightly.
    const glm::vec3 redGrade = glm::mix(glm::vec3(1.0f), glm::vec3(1.35f, 0.72f, 0.68f), horror);
    background = background * redGrade * (1.0f - 0.08f * horror);

    // Step 4: back to display colours (gamma), then clear colour and depth.
    background = glm::pow(glm::clamp(background, 0.0f, 1.0f), glm::vec3(1.0f / 2.2f));
    glViewport(0, 0, g.fbW, g.fbH);
    glClearColor(background.r, background.g, background.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Camera: view and projection matrices, and the eye position (with horror shake) for specular light.
    g.shader.use();
    g.shader.setMat4("uView", viewMatrix(g));
    g.shader.setMat4("uProj", projectionMatrix(g));
    g.shader.setVec3("uViewPos", g.camera.eye + g.shakeEye);

    // Room look: ambient light (a bit darker under horror), time, horror amount, fog, screen size.
    g.shader.setVec3("uAmbient", scene.ambient * glm::mix(1.0f, 0.9f, horror));
    g.shader.setFloat("uTime", g.time);
    g.shader.setFloat("uHorror", horror);
    g.shader.setVec3("uFogColor", scene.fogColor);
    g.shader.setFloat("uFogDensity", scene.fogDensity);   // the shader thickens the fog under horror itself
    g.shader.setVec2("uScreenSize", glm::vec2(float(g.fbW), float(g.fbH)));

    // This frame's lights (moon, lamps, flashlight), already updated by updateLights.
    uploadLights(g.shader, g.lights);
}

// Draws the floor, ceiling and walls of the current room.
// In the fixed views the piece between the camera and the room is cut away so we can see inside:
// the ceiling in Top view, the front wall (+Z) in Front view, the right wall (+X) in Side view.
void drawRoom(GameState& g) {
    for (const WallPiece& piece : g.rooms[size_t(g.room)].walls) {
        // Is this piece in front of the fixed-view camera?
        bool cutAway = false;
        if (g.view == ViewMode::Top && piece.side == WALL_CEILING) cutAway = true;
        if (g.view == ViewMode::Front && piece.side == WALL_FRONT) cutAway = true;
        if (g.view == ViewMode::Side && piece.side == WALL_RIGHT) cutAway = true;
        if (cutAway) {
            continue;
        }

        // Plain white tint, no glow: the texture shows as it is.
        setObjectUniforms(g, piece.model, glm::vec3(1.0f), glm::vec3(0.0f));
        piece.mesh.draw(g.shader);
    }
}

// REQ each model drawn with its own model matrix (position, rotation, scale, plus animation).
// Skips hidden quest objects and thin things hanging on a cut-away wall (portrait, window).
// Adds the quest glows: the map grows out of a warm glow, the key glints once you can pick it up.
void drawObjects(GameState& g) {
    const Scene& scene = currentScene(g);
    const glm::vec3 halfRoom = scene.room.size * 0.5f;

    for (const SceneObject& object : scene.objects) {
        // Nothing to draw, or hidden by the quest.
        if (!object.model || isObjectHidden(g, object)) {
            continue;
        }

        // Objects hanging on the cut-away wall vanish with it (Front view: +Z wall, Side view: +X wall).
        const glm::vec3 center = object.worldCenter();
        if (g.view == ViewMode::Front && center.z > halfRoom.z - 0.15f) continue;
        if (g.view == ViewMode::Side && center.x > halfRoom.x - 0.15f) continue;

        // The object's own model matrix, and its glow (base + interaction/horror animation).
        glm::mat4 model = object.modelMatrix();
        glm::vec3 emissive = object.emissive + object.animEmissive;

        // Quest: the map materialises on the desk. It grows around its centre from 5% to full size,
        // glows brightly at first, then keeps a faint shimmer so the player notices it.
        if (object.name == "lib_map") {
            const float age = g.revealTime;
            const float grow = glm::mix(0.05f, 1.0f, smooth01(age / kMapGrowSeconds));
            const glm::mat4 moveToOrigin = glm::translate(glm::mat4(1.0f), -center);
            const glm::mat4 scaleUp = glm::scale(glm::mat4(1.0f), glm::vec3(grow));
            const glm::mat4 moveBack = glm::translate(glm::mat4(1.0f), center);
            model = moveBack * scaleUp * moveToOrigin * model;

            const float startGlow = 0.8f * (1.0f - smooth01((age - 1.0f) / 2.0f));
            const float shimmer = 0.1f * (0.5f + 0.5f * std::sin(g.time * 3.0f));
            emissive += glm::vec3(1.0f, 0.72f, 0.38f) * (startGlow + shimmer);
        }

        // Quest: the key glints now and then once you have the map (not while you are using it).
        const bool keyAvailable = g.quest == QuestStage::SearchKey || g.quest == QuestStage::Riddle;
        if (object.name == "bed_key" && keyAvailable && g.phase == InteractPhase::None) {
            const float glint = std::pow(0.5f + 0.5f * std::sin(g.time * 2.3f), 6.0f);
            emissive += glm::vec3(0.35f, 0.25f, 0.08f) * glint;
        }

        // Colour = the object's tint times the animation tint (colour-change animation, horror pulse).
        setObjectUniforms(g, model, object.tint * object.animTint, emissive);
        object.model->draw(g.shader);
    }
}

// REQ the player model, seen in third person and in the fixed views.
// It is hidden in first person, whenever the camera is inside the body,
// and during an interaction if it stands between the camera and the object.
void drawPlayerModel(GameState& g) {
    // First person: we are the player, so we do not see the body.
    if (g.view == ViewMode::FirstPerson) {
        return;
    }

    // Camera inside the body (close horizontally and below head height): hide it.
    const glm::vec3 eye = g.camera.eye + g.shakeEye;
    const glm::vec2 eyeFlat(eye.x, eye.z);
    const glm::vec2 playerFlat(g.playerPos.x, g.playerPos.z);
    const bool eyeInsideBody = glm::length(eyeFlat - playerFlat) < kPlayerHideDistance && eye.y < g.playerPos.y + 2.0f;
    if (eyeInsideBody) {
        return;
    }

    // During an interaction the object must fill the view: hide the player if it is near
    // the camera's line of sight (closest point on the eye->target segment, seen from above).
    if (g.phase != InteractPhase::None) {
        const glm::vec2 targetFlat(g.camera.target.x, g.camera.target.z);
        const glm::vec2 sight = targetFlat - eyeFlat;
        const float sightLength2 = glm::dot(sight, sight);
        float along = 0.0f;
        if (sightLength2 > 1e-6f) {
            along = std::clamp(glm::dot(playerFlat - eyeFlat, sight) / sightLength2, 0.0f, 1.0f);
        }
        const glm::vec2 closest = eyeFlat + sight * along;
        if (glm::length(playerFlat - closest) < kPlayerBlockDistance) {
            return;
        }
    }

    // Draw the character with its walking animation matrix.
    setObjectUniforms(g, playerModelMatrix(g), glm::vec3(1.0f), glm::vec3(0.0f));
    g.models.get("player")->draw(g.shader);
}

// Horror mode: the wandering ghost light is visible as a small glowing shard.
// Two tumbling boxes (one stretched and turned 45 degrees) drawn with only glow, no lit colour.
void drawHorrorWisp(GameState& g) {
    const float horror = g.horrorBlend;
    if (horror <= 0.01f) {
        return;
    }

    // Green-white glow that pulses slightly and fades with the horror amount.
    const glm::vec3 glow = glm::vec3(0.7f, 1.5f, 1.1f) * horror * (0.8f + 0.2f * std::sin(g.time * 5.0f));

    // First box: at the wisp position, tumbling about a tilted axis.
    glm::mat4 model = glm::translate(glm::mat4(1.0f), g.wispPos);
    model = glm::rotate(model, g.time * 1.7f, glm::normalize(glm::vec3(1.0f, 1.0f, 0.3f)));
    setObjectUniforms(g, model, glm::vec3(0.0f), glow);
    g.wispMesh.draw(g.shader);

    // Second box: turned 45 degrees and stretched tall, so together they look like a crystal shard.
    const glm::mat4 turned = glm::rotate(model, glm::radians(45.0f), glm::vec3(0, 1, 0));
    const glm::mat4 stretched = turned * glm::scale(glm::mat4(1.0f), glm::vec3(0.7f, 1.6f, 0.7f));
    setObjectUniforms(g, stretched, glm::vec3(0.0f), glow);
    g.wispMesh.draw(g.shader);
}
