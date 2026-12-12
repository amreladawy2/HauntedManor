// The 2D overlay (HUD): room panel, objective, interaction prompt, controls help, messages,
// quest panels, title card and fades. All positions are framebuffer pixels, origin top-left.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "Features.h"
#include "Helpers.h"

constexpr float kPad = 18.0f;               // screen margin at 900p
constexpr float kLetterboxIn = 0.5f;        // letterbox bars slide in (seconds)...
constexpr float kLetterboxOut = 0.6f;       // ...and out
constexpr float kObjectiveFlashTime = 2.5f; // must match updateQuest
constexpr float kTitleHold = 2.6f;          // title card fully visible...
constexpr float kTitleFade = 1.6f;          // ...then fades out
constexpr float kTitleEnd = 4.2f;           // gone after this many seconds
constexpr float kHorrorMessageTime = 7.0f;  // each horror message stays 7 seconds

// Draws the whole HUD for one frame, in back-to-front order.
// While the jump scare plays only the scare is drawn. Otherwise: letterbox during interactions,
// room panel, view buttons, prompt, aiming dot, help, hints, quest panels, toast, title card, fade.
void drawHud(GameState& g) {
    // Jump scare: nothing but the scare while it plays (it begins/ends the HUD itself).
    if (g.scareTime >= 0.0f) {
        drawJumpScare(g);
        g.mouseClicked = false;
        return;
    }

    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);
    const float medText = textScale(3.0f, ui);
    const float bigText = textScale(4.0f, ui);
    const bool modalOpen = g.riddleOpen || g.winScreen;

    g.hud.begin(g.fbW, g.fbH);

    // Interaction: black cinematic bars slide in at the top and bottom, with the object's name.
    if (g.phase != InteractPhase::None && g.activeObject >= 0) {
        // Bar amount 0..1: slides in during CameraIn, out during CameraOut.
        float amount = 1.0f;
        if (g.phase == InteractPhase::CameraIn) {
            amount = smooth01(g.phaseTime / kLetterboxIn);
        }
        if (g.phase == InteractPhase::CameraOut) {
            amount = 1.0f - smooth01(g.phaseTime / kLetterboxOut);
        }

        // The two bars.
        const float barH = screenH * 0.085f * amount;
        g.hud.rect(0, 0, screenW, barH, {0, 0, 0, 0.9f});
        g.hud.rect(0, screenH - barH, screenW, barH, {0, 0, 0, 0.9f});

        // The interaction title, centred in the bottom bar.
        const std::string title = toUpper(currentScene(g).objects[size_t(g.activeObject)].interaction.prompt);
        const float titleW = g.hud.textWidth(title, bigText);
        const float titleY = screenH - barH * 0.5f - 3.5f * bigText;
        g.hud.text((screenW - titleW) * 0.5f, titleY, title, bigText, withAlpha(kParchment, amount));
    }

    // Top-left panel and the top-right view buttons.
    drawRoomPanel(g);
    drawViewButtons(g);

    // Bottom-centre "[E] ..." prompt.
    drawInteractPrompt(g);

    // First person: a small aiming dot in the middle of the screen helps to line up objects.
    if (g.view == ViewMode::FirstPerson && g.phase == InteractPhase::None && !modalOpen && !g.mapOpen) {
        const float dotSize = std::max(2.0f, std::round(3.0f * ui));
        g.hud.rect(screenW * 0.5f - dotSize * 0.5f, screenH * 0.5f - dotSize * 0.5f, dotSize, dotSize,
                   {0.9f, 0.85f, 0.75f, 0.45f});
    }

    // Bottom-left controls list (I key).
    drawControlsHelp(g);

    // F10 evaluation panel (only for the evaluation; EvalOverlay.cpp).
    drawEvaluationPanel(g);

    // Boundary hint: shown for a moment when the player walks into the room's edge, then fades.
    if (g.boundaryHintTimer > 0.0f) {
        const float alpha = std::min(1.0f, g.boundaryHintTimer / 0.5f);
        const std::string message = "You can't go any further.";
        const float textW = g.hud.textWidth(message, medText);
        const float x = (screenW - textW) * 0.5f;
        const float y = screenH * 0.66f;
        g.hud.rect(x - 14.0f * ui, y - 10.0f * ui, textW + 28.0f * ui, 7.0f * medText + 20.0f * ui,
                   withAlpha(kPanel, alpha));
        g.hud.text(x, y, message, medText, withAlpha(glm::vec4(0.95f, 0.75f, 0.65f, 1.0f), alpha));
    }

    // Horror mode: flickering red text.
    drawHorrorMessage(g);

    // Quest panels: map (M), short messages, riddle, win screen.
    if (g.mapOpen) {
        drawNurseryMap(g);
    }
    drawToast(g);
    if (g.riddleOpen) {
        drawRiddle(g);
    }
    if (g.winScreen) {
        drawWinScreen(g);
    }

    // Every button has seen this frame's click now, so forget it.
    g.mouseClicked = false;

    // "HAUNTED MANOR" title at the start of the game.
    drawTitleCard(g);

    // Room switch: black fade over everything.
    if (g.fade > 0.0f) {
        g.hud.rect(0, 0, screenW, screenH, {0.0f, 0.0f, 0.0f, g.fade});
    }

    g.hud.end();
}

// Top-left panel: room name, how to switch rooms, the light levels with their keys, horror on/off.
// Under it, the objective box, which glows for 2.5 seconds whenever the objective changes.
// It also stores its right edge in g.roomPanelRight, so the map sheet can be placed next to it.
void drawRoomPanel(GameState& g) {
    Hud& hud = g.hud;
    const float ui = uiScale(g);
    const float pad = std::round(kPad * ui);
    const float smallText = textScale(2.0f, ui);
    const float bigText = textScale(4.0f, ui);
    const float lineH = 12.0f * smallText;
    const float columnGap = 14.0f * ui;

    // Light level values as text, e.g. "1.5" and "1.0  ON".
    char moonText[16];
    char lampText[16];
    char flashText[24];
    std::snprintf(moonText, sizeof moonText, "%.1f", g.moonLevel);
    std::snprintf(lampText, sizeof lampText, "%.1f", g.lampLevel);
    std::snprintf(flashText, sizeof flashText, "%.1f  %s", g.flashLevel, g.flashlightOn ? "ON" : "OFF");

    // Colours of the values: dim when the flashlight is off, red when horror is on.
    glm::vec4 flashColor = kParchment;
    if (!g.flashlightOn) {
        flashColor = kDimText;
    }
    glm::vec4 horrorColor = kParchment;
    std::string horrorText = "OFF";
    if (g.horror) {
        horrorColor = glm::vec4(0.95f, 0.15f, 0.1f, 1.0f);
        horrorText = "ON";
    }

    // The 4 rows: label, value, keys, value colour.
    struct Row {
        std::string label, value, keys;
        glm::vec4 color;
    };
    const Row rows[4] = {
        {"Moonlight", moonText, "[Z / X]", kParchment},
        {"Lamps & fire", lampText, "[C / V]", kParchment},
        {"Flashlight", flashText, "[B / N]  [F]", flashColor},
        {"Horror", horrorText, "[H]", horrorColor},
    };

    // Column widths: the widest label / value / keys text.
    float labelW = 0.0f;
    float valueW = 0.0f;
    float keysW = 0.0f;
    for (const Row& row : rows) {
        labelW = std::max(labelW, hud.textWidth(row.label, smallText));
        valueW = std::max(valueW, hud.textWidth(row.value, smallText));
        keysW = std::max(keysW, hud.textWidth(row.keys, smallText));
    }
    const float valueX = pad + labelW + columnGap;
    const float keysX = valueX + valueW + columnGap;

    // Panel size fits the room name, the subtitle and the table.
    const std::string roomName = toUpper(currentScene(g).name);
    const std::string subtitle = "TAB / F1 / F2  change room";
    const float contentW = std::max({hud.textWidth(roomName, bigText), hud.textWidth(subtitle, smallText),
                                     keysX + keysW - pad});
    const float panelW = contentW + pad;
    const float panelH = 9.0f * bigText + 0.25f * pad + 5.3f * lineH + 7.0f * smallText + pad;

    // Dark panel with an orange line at the bottom.
    hud.rect(pad * 0.5f, pad * 0.5f, panelW, panelH, kPanel);
    hud.rect(pad * 0.5f, pad * 0.5f + panelH - 2.0f, panelW, 2.0f, withAlpha(kAccent, 0.6f));

    // Room name and subtitle.
    float y = pad;
    hud.text(pad, y, roomName, bigText, kParchment);
    y += 9.0f * bigText + 0.25f * pad;
    hud.text(pad, y, subtitle, smallText, kDimText);
    y += lineH * 1.3f;

    // The table rows.
    for (const Row& row : rows) {
        hud.text(pad, y, row.label, smallText, kDimText);
        hud.text(valueX, y, row.value, smallText, row.color);
        hud.text(keysX, y, row.keys, smallText, kDimText);
        y += lineH;
    }

    // Objective glow 0..1: fades over 2.5 s after a change and pulses quickly.
    const std::string objective = currentObjective(g);
    float glow = 0.0f;
    if (g.objectiveFlash > 0.0f) {
        glow = (g.objectiveFlash / kObjectiveFlashTime) * (0.6f + 0.4f * std::sin(g.time * 9.0f));
    }

    // Objective box under the panel (wider if the text needs it).
    const float boxY = pad * 0.5f + panelH + std::round(8.0f * ui);
    const float boxW = std::max(panelW, hud.textWidth(objective, smallText) + pad);
    const float boxH = 14.0f * smallText + 0.5f * lineH + pad * 0.5f;
    hud.rect(pad * 0.5f, boxY, boxW, boxH, kPanel);

    // Glowing orange frame while it flashes, and an orange bar on the left side.
    if (glow > 0.0f) {
        panelFrame(hud, pad * 0.5f, boxY, boxW, boxH, std::max(1.0f, std::round(2.0f * ui)), withAlpha(kAccent, glow));
    }
    hud.rect(pad * 0.5f, boxY, std::max(2.0f, std::round(3.0f * ui)), boxH, withAlpha(kAccent, 0.8f));

    // "OBJECTIVE" heading and the objective text (turns orange while it glows).
    hud.text(pad, boxY + pad * 0.3f, "OBJECTIVE", smallText, withAlpha(kAccent, 0.85f));
    hud.text(pad, boxY + pad * 0.3f + 7.0f * smallText + 0.5f * lineH, objective, smallText,
             glm::mix(kParchment, kAccent, glow));

    // Remember the right edge for the map sheet.
    g.roomPanelRight = pad * 0.5f + std::max(panelW, boxW);
}

// Bottom-centre prompt "[E]  Spin the globe" for the object the player can use right now.
// Hidden during interactions, the riddle, the win screen and while the map is open.
void drawInteractPrompt(GameState& g) {
    // Only when an object is in range and nothing else is going on.
    const bool modalOpen = g.riddleOpen || g.winScreen || g.scareTime >= 0.0f;
    if (g.promptObject < 0 || g.phase != InteractPhase::None || modalOpen || g.mapOpen) {
        return;
    }

    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);
    const float medText = textScale(3.0f, ui);

    // Text and position (centred, 120 px above the bottom at 900p).
    const std::string key = "[E]  ";
    const std::string prompt = currentScene(g).objects[size_t(g.promptObject)].interaction.prompt;
    const float textW = g.hud.textWidth(key + prompt, medText);
    const float x = (screenW - textW) * 0.5f;
    const float y = screenH - std::round(120.0f * ui);

    // Dark box with an orange underline.
    g.hud.rect(x - 18.0f * ui, y - 12.0f * ui, textW + 36.0f * ui, 7.0f * medText + 24.0f * ui, kPanel);
    g.hud.rect(x - 18.0f * ui, y + 7.0f * medText + 12.0f * ui - 2.0f, textW + 36.0f * ui, 2.0f,
               withAlpha(kAccent, 0.7f));

    // "[E]" in orange, then the prompt.
    const float keyW = g.hud.text(x, y, key, medText, kAccent);
    g.hud.text(x + keyW, y, prompt, medText, kParchment);
}

// Bottom-left list of all controls (I key toggles it).
// When closed, only the hint "Press I for controls" is shown.
void drawControlsHelp(GameState& g) {
    const float ui = uiScale(g);
    const float pad = std::round(kPad * ui);
    const float screenH = float(g.fbH);
    const float smallText = textScale(2.0f, ui);
    const float lineH = 12.0f * smallText;

    // Closed: just the hint.
    if (!g.helpOpen) {
        g.hud.text(pad, screenH - pad - 7.0f * smallText, "Press I for controls", smallText, kDimText);
        return;
    }

    // Every key and what it does.
    const char* help[][2] = {
        {"W A S D", "Move / strafe"},          {"Shift", "Run"},
        {"Arrow keys", "Turn, look up/down"},  {"E", "Interact (face the object)"},
        {"1  2  3", "Top / Front / Side view"}, {"4", "1st / 3rd person"},
        {"Mouse", "Click the view buttons"},   {"TAB  F1  F2", "Switch room"},
        {"F", "Flashlight on / off"},          {"Z / X", "Moonlight - / +"},
        {"C / V", "Lamps & fire - / +"},       {"B / N", "Flashlight - / +"},
        {"H", "Horror mode"},                  {"M", "Map (once you find it)"},
        {"J", "Jump scare"},                   {"I", "Hide controls"},
        {"Esc", "Close map / riddle, or quit"},
    };
    const int lineCount = int(sizeof help / sizeof help[0]);

    // Column widths: widest key text and widest description.
    float keyW = 0.0f;
    float descW = 0.0f;
    for (const auto& line : help) {
        keyW = std::max(keyW, g.hud.textWidth(line[0], smallText));
        descW = std::max(descW, g.hud.textWidth(line[1], smallText));
    }
    const float keyX = pad;
    const float descX = pad + keyW + 18.0f * ui;

    // Panel in the bottom-left corner with an orange line on top.
    const float panelW = descX - keyX + descW + 1.5f * pad;
    const float panelH = lineH * float(lineCount + 1) + 1.5f * pad;
    const float panelY = screenH - pad * 0.5f - panelH;
    g.hud.rect(pad * 0.5f, panelY, panelW, panelH, kPanel);
    g.hud.rect(pad * 0.5f, panelY, panelW, 2.0f, withAlpha(kAccent, 0.6f));

    // Heading, then one line per control.
    float y = panelY + pad * 0.75f;
    g.hud.text(keyX, y, "CONTROLS", smallText, kAccent);
    y += lineH;
    for (const auto& line : help) {
        g.hud.text(keyX, y, line[0], smallText, kParchment);
        g.hud.text(descX, y, line[1], smallText, kDimText);
        y += lineH;
    }
}

// Horror mode: a big red message that flickers, jitters and has a dark smeared copy behind it.
// The message changes every 7 seconds. It fades in and out with the horror blend.
void drawHorrorMessage(GameState& g) {
    // Only while horror is (fading) on.
    if (g.horrorBlend <= 0.02f) {
        return;
    }
    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);

    // Pick one of the 3 messages, changing every 7 seconds.
    const char* messages[3] = {"IT KNOWS YOU ARE HERE", "DON'T LOOK BEHIND YOU", "SHE NEVER LEFT"};
    const int messageIndex = int(g.time / kHorrorMessageTime) % 3;
    const std::string message = messages[messageIndex];

    // Flicker: noisy brightness, and almost invisible on some random 1/10 s steps.
    float alpha = g.horrorBlend * (0.55f + 0.45f * noise1(g.time * 13.0f));
    if (hash1(std::floor(g.time * 10.0f)) < 0.18f) {
        alpha *= 0.15f;
    }

    // Position: centred near the top, jittering by a few pixels.
    const float textSize = textScale(5.0f, ui);
    const float textW = g.hud.textWidth(message, textSize);
    const float x = (screenW - textW) * 0.5f + noise1(g.time * 23.0f) * 3.0f * ui;
    const float y = screenH * 0.2f + noise1(g.time * 19.0f + 7.0f) * 2.0f * ui;

    // Dark red smeared copy, then the bright red text.
    g.hud.text(x + 3.0f * ui, y + 1.0f * ui, message, textSize, {0.35f, 0.0f, 0.0f, alpha * 0.5f});
    g.hud.text(x, y, message, textSize, {0.88f, 0.05f, 0.03f, alpha});
}

// Title card at the start of the game: "HAUNTED MANOR" in red over a dark screen with a subtitle.
// Fully visible for 2.6 seconds, then fades out over 1.6 seconds.
void drawTitleCard(GameState& g) {
    // Gone after 4.2 seconds.
    if (g.titleTimer >= kTitleEnd) {
        return;
    }
    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);
    const float smallText = textScale(2.0f, ui);

    // Visibility 0..1: 1 at first, then fading.
    float alpha = 1.0f;
    if (g.titleTimer >= kTitleHold) {
        alpha = 1.0f - smooth01((g.titleTimer - kTitleHold) / kTitleFade);
    }

    // Dark background.
    g.hud.rect(0, 0, screenW, screenH, {0.0f, 0.0f, 0.0f, 0.88f * alpha});

    // Big red title.
    const std::string title = "HAUNTED MANOR";
    const float titleSize = textScale(9.0f, ui);
    const float titleW = g.hud.textWidth(title, titleSize);
    const float y = screenH * 0.36f;
    g.hud.text((screenW - titleW) * 0.5f, y, title, titleSize, {0.80f, 0.07f, 0.05f, alpha});

    // Orange rule under it.
    const float ruleW = titleW * 0.8f;
    const float ruleT = std::max(1.0f, std::round(2.0f * ui));
    g.hud.rect((screenW - ruleW) * 0.5f, y + 9.0f * titleSize, ruleW, ruleT, withAlpha(kAccent, 0.7f * alpha));

    // Subtitle (one size bigger than small text).
    const std::string subtitle = "An abandoned Victorian manor. Something never left.";
    const float subtitleSize = smallText + 1.0f;
    const float subtitleW = g.hud.textWidth(subtitle, subtitleSize);
    g.hud.text((screenW - subtitleW) * 0.5f, y + 9.0f * titleSize + 18.0f * ui, subtitle, subtitleSize,
               withAlpha(kParchment, alpha));

    // Controls hint.
    const std::string hint = "Press I for controls";
    const float hintW = g.hud.textWidth(hint, smallText);
    g.hud.text((screenW - hintW) * 0.5f, y + 9.0f * titleSize + 60.0f * ui, hint, smallText,
               withAlpha(kDimText, alpha));
}

// Short message in the upper middle of the screen (e.g. "You have no map.").
// It fades in over 0.25 s and out over the last 0.6 s; the timer is counted down in updateQuest.
void drawToast(GameState& g) {
    // Nothing to show.
    if (g.toastTimer <= 0.0f || g.toast.empty()) {
        return;
    }
    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);
    const float medText = textScale(3.0f, ui);

    // Visibility 0..1: the smallest of "fading in", "fully shown" and "fading out".
    const float fadingIn = (g.toastLength - g.toastTimer) / 0.25f;
    const float fadingOut = g.toastTimer / 0.6f;
    const float alpha = std::min({1.0f, fadingIn, fadingOut});

    // Centred box at 42% of the screen height (below the objective panel and the red horror text),
    // orange line on top, then the text.
    const float textW = g.hud.textWidth(g.toast, medText);
    const float x = (screenW - textW) * 0.5f;
    const float y = std::round(screenH * 0.42f);
    g.hud.rect(x - 20.0f * ui, y - 13.0f * ui, textW + 40.0f * ui, 7.0f * medText + 26.0f * ui,
               withAlpha(kPanel, 1.2f * alpha));
    g.hud.rect(x - 20.0f * ui, y - 13.0f * ui, textW + 40.0f * ui, 2.0f, withAlpha(kAccent, 0.7f * alpha));
    g.hud.text(x, y, g.toast, medText, withAlpha(kParchment, alpha));
}

// Shows a short message for a few seconds (default 3.5 s). The newest message replaces the old one.
void showToast(GameState& g, const std::string& text, float seconds) {
    g.toast = text;
    g.toastTimer = seconds;
    g.toastLength = seconds;
}
