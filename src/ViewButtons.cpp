// The four on-screen view buttons: Top, Front, Side, Perspective.
#include <algorithm>
#include <cmath>

#include "Audio.h"
#include "Features.h"
#include "Helpers.h"

constexpr float kViewTransitionTime = 1.4f;   // seconds of slow camera glide after a view change

// Changes the camera view. REQ: button 0 = Top, 1 = Front, 2 = Side, 3 = Perspective.
// Perspective switches first <-> third person; from Top/Front/Side it goes back to the last walking view.
// How: choose the new view, start a slow camera glide (updateCamera does the gliding), play a click.
void pressViewButton(GameState& g, int button) {
    // Choose the new view.
    ViewMode next = g.view;
    if (button == 0) {
        next = ViewMode::Top;
    } else if (button == 1) {
        next = ViewMode::Front;
    } else if (button == 2) {
        next = ViewMode::Side;
    } else if (isFixedView(g.view)) {
        // Perspective from Top/Front/Side: back to the last first/third person view.
        next = g.navView;
    } else if (g.view == ViewMode::FirstPerson) {
        next = ViewMode::ThirdPerson;
    } else {
        next = ViewMode::FirstPerson;
    }

    // Switch only if it is a different view.
    if (next != g.view) {
        // Remember the last walking view (first or third person) for the Perspective button.
        if (next == ViewMode::FirstPerson || next == ViewMode::ThirdPerson) g.navView = next;
        g.view = next;
        // Start the slow glide from the old camera position to the new one.
        g.viewTransition = kViewTransitionTime;
    }

    // Button sound.
    Audio::play("click");
}

// Draws the four view buttons in the top-right corner and handles mouse clicks on them.
// REQ: four on-screen buttons (Top, Front, Side, Perspective), clickable with the mouse.
// How: measure the labels, draw the buttons right to left from the screen edge, and if one was
// clicked this frame call pressViewButton. A small label under Perspective names the walking view.
void drawViewButtons(GameState& g) {
    static const char* kLabels[4] = {"Top [1]", "Front [2]", "Side [3]", "Perspective [4]"};

    // Sizes scale with the window height so the buttons look the same on every screen.
    float ui = uiScale(g);
    float pad = std::round(18.0f * ui);
    float smallText = textScale(2.0f, ui);
    float buttonHeight = std::round(36.0f * ui);
    float gap = std::round(8.0f * ui);

    // Width of each button = its label width + some padding (same text size that Hud::button uses).
    float labelScale = std::clamp(std::floor(buttonHeight / 18.0f), 1.0f, 4.0f);
    float widths[4];
    float totalWidth = gap * 3.0f;
    for (int i = 0; i < 4; ++i) {
        widths[i] = std::round(g.hud.textWidth(kLabels[i], labelScale) + 30.0f * ui);
        totalWidth += widths[i];
    }

    // Which button is highlighted: the current fixed view, or Perspective while walking.
    bool fixedView = isFixedView(g.view);
    bool highlighted[4] = {g.view == ViewMode::Top, g.view == ViewMode::Front, g.view == ViewMode::Side, !fixedView};

    // Clicks count only if there was a click this frame and no riddle / win screen / jump scare is showing.
    bool canClick = g.mouseClicked;
    if (g.riddleOpen || g.winScreen || g.scareTime >= 0.0f) canClick = false;

    // Mouse position in framebuffer pixels.
    double mouseX = 0.0, mouseY = 0.0;
    cursorPosition(g, mouseX, mouseY);

    // Draw the buttons left to right, starting so the row ends at the right edge.
    float x = float(g.fbW) - pad - totalWidth;
    int pressed = -1;
    for (int i = 0; i < 4; ++i) {
        bool clicked = g.hud.button(x, pad, widths[i], buttonHeight, kLabels[i], highlighted[i], mouseX, mouseY, canClick);
        if (clicked) pressed = i;
        x += widths[i] + gap;
    }

    // React to the clicked button (if any).
    if (pressed >= 0) pressViewButton(g, pressed);

    // Label under the Perspective button: the walking view now, or the one Perspective goes back to.
    std::string walkingView = "3rd person";
    if (g.navView == ViewMode::FirstPerson) walkingView = "1st person";
    std::string label = walkingView;
    glm::vec4 labelColor = kAccent;
    if (isFixedView(g.view)) {
        label = "back to " + walkingView;
        labelColor = kDimText;
    }

    // Centre the label under the Perspective button (the last one).
    float labelWidth = g.hud.textWidth(label, smallText);
    float labelX = float(g.fbW) - pad - widths[3] * 0.5f - labelWidth * 0.5f;
    float labelY = pad + buttonHeight + 7.0f * ui;
    g.hud.text(labelX, labelY, label, smallText, labelColor);
}
