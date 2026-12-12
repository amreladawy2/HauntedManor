// Every key and mouse binding of the game in one place.
#include "Audio.h"
#include "Features.h"
#include "Helpers.h"

// Handles one key event from GLFW. REQ: all keyboard controls (see the README controls table).
// How: first the "modal" screens get the key (jump scare, win screen, riddle), then the light
// dimmers (which repeat while held), then one switch with every normal key.
// Walking keys (W/A/S/D, arrows, Shift) are not here: movePlayer reads them every frame.
void onKeyPressed(GameState& g, int key, int action) {
    // We only care about key presses and auto-repeats, not releases.
    if (action == GLFW_RELEASE) return;

    // The jump scare locks all input while it plays.
    if (g.scareTime >= 0.0f) return;

    // Win screen: only ENTER (or Esc) closes it; every other key is ignored.
    if (g.winScreen) {
        bool closeKey = key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_ESCAPE;
        if (action == GLFW_PRESS && closeKey) {
            g.winScreen = false;
            Audio::play("click");
        }
        return;
    }

    // Light dimmers Z/X (moon), C/V (lamps), B/N (flashlight): they also repeat while the key is held.
    bool dimmerKey = key == GLFW_KEY_Z || key == GLFW_KEY_X || key == GLFW_KEY_C || key == GLFW_KEY_V ||
                     key == GLFW_KEY_B || key == GLFW_KEY_N;
    if (dimmerKey) {
        changeLightLevel(g, key);
        return;
    }

    // Every other key reacts once per press (no auto-repeat).
    if (action != GLFW_PRESS) return;

    // Riddle open: keys 1-4 pick an answer, Esc puts the key down. Only F, H, I and J still work;
    // movement, views, E, M and TAB are locked.
    if (g.riddleOpen) {
        switch (key) {
        case GLFW_KEY_1: case GLFW_KEY_KP_1: answerRiddle(g, 0); return;
        case GLFW_KEY_2: case GLFW_KEY_KP_2: answerRiddle(g, 1); return;
        case GLFW_KEY_3: case GLFW_KEY_KP_3: answerRiddle(g, 2); return;
        case GLFW_KEY_4: case GLFW_KEY_KP_4: answerRiddle(g, 3); return;
        case GLFW_KEY_ESCAPE:
            g.riddleOpen = false;
            Audio::play("click");
            return;
        case GLFW_KEY_F: case GLFW_KEY_H: case GLFW_KEY_I: case GLFW_KEY_J: case GLFW_KEY_F10:
            break;   // allowed: handled by the normal key map below
        default:
            return;  // everything else is locked
        }
    }

    // The normal key map.
    switch (key) {
    // Esc: close the map if it is open, otherwise quit the game.
    case GLFW_KEY_ESCAPE:
        if (g.mapOpen) {
            g.mapOpen = false;
        } else {
            glfwSetWindowShouldClose(g.window, GLFW_TRUE);
        }
        break;

    // M: show / hide the Nursery map.  J: jump scare.
    case GLFW_KEY_M: toggleMap(g); break;
    case GLFW_KEY_J: startJumpScare(g); break;

    // 1-4: the same as clicking the four view buttons.
    case GLFW_KEY_1: case GLFW_KEY_KP_1: pressViewButton(g, 0); break;   // Top
    case GLFW_KEY_2: case GLFW_KEY_KP_2: pressViewButton(g, 1); break;   // Front
    case GLFW_KEY_3: case GLFW_KEY_KP_3: pressViewButton(g, 2); break;   // Side
    case GLFW_KEY_4: case GLFW_KEY_KP_4: pressViewButton(g, 3); break;   // Perspective

    // E: interact with the object that is in range and in view (if there is none, nothing happens).
    case GLFW_KEY_E:
        if (g.phase == InteractPhase::None) {
            int index = findObjectToInteract(g);
            if (index >= 0) startInteraction(g, index);
        }
        break;

    // TAB: go to the other room. If a switch is already fading, "the other room" is relative to that one.
    case GLFW_KEY_TAB: {
        int fromRoom = g.room;
        if (g.pendingRoom >= 0) fromRoom = g.pendingRoom;
        requestRoomSwitch(g, 1 - fromRoom);
        break;
    }

    // F1 / F2: go straight to the Library / the Nursery.
    case GLFW_KEY_F1: requestRoomSwitch(g, 0); break;
    case GLFW_KEY_F2: requestRoomSwitch(g, 1); break;

    // F: flashlight on / off.
    case GLFW_KEY_F:
        g.flashlightOn = !g.flashlightOn;
        Audio::play("flashlight");
        break;

    // H: horror mode on / off.  I: controls help panel.
    case GLFW_KEY_H: toggleHorror(g); break;
    case GLFW_KEY_I: g.helpOpen = !g.helpOpen; break;

    // F10: evaluation panel with live numbers (EvalOverlay.cpp) — only for the evaluation.
    case GLFW_KEY_F10: g.evalPanelOpen = !g.evalPanelOpen; break;

    default: break;
    }
}

// Handles a left mouse click. REQ: the on-screen buttons are clickable with the mouse.
// How: just remember the click; the buttons (view buttons, riddle answers) check g.mouseClicked
// while they are drawn this frame, and the main loop clears it afterwards.
void onMouseClicked(GameState& g) {
    g.mouseClicked = true;
}
