// Quest: 4 Library clues -> the map appears -> take it -> find the key in the Nursery -> riddle -> win.
// All quest progress is stored in GameState (g.quest, g.cluesDone, g.riddleOrder, ...).
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Audio.h"
#include "Features.h"
#include "Helpers.h"

// ---- quest data
constexpr int kClueCount = 4;
constexpr const char* kClueObjects[kClueCount] = {"lib_globe", "lib_bookshelf", "lib_candelabra", "lib_clock"};
constexpr const char* kMapObject = "lib_map";
constexpr const char* kKeyObject = "bed_key";
constexpr const char* kRiddleLines[5] = {
    "I have hands, but nothing I hold.",
    "I have a face that never grows old.",
    "I stopped the night the child went still;",
    "downstairs I wait, and always will.",
    "What am I?",
};
constexpr int kChoiceCount = 4;
constexpr const char* kChoices[kChoiceCount] = {"The portrait", "The grandfather clock", "The music box",
                                                "The rocking chair"};
constexpr int kCorrectChoice = 1;              // "The grandfather clock"

// ---- timings (seconds)
constexpr float kObjectiveFlashTime = 2.5f;    // objective line glows after it changes
constexpr float kRiddleFadeIn = 0.35f;
constexpr float kWinFadeIn = 1.2f;
constexpr float kMapPulsePeriod = 1.3f;        // red ring around the X

// ---- parchment ink colours
const glm::vec4 kInk(0.22f, 0.13f, 0.07f, 1.0f);
const glm::vec4 kInkSoft(0.22f, 0.13f, 0.07f, 0.6f);
const glm::vec4 kBlood(0.70f, 0.04f, 0.03f, 1.0f);
const glm::vec4 kWindowFill(0.30f, 0.45f, 0.72f, 0.65f);
const glm::vec4 kFurnitureFill(0.45f, 0.29f, 0.13f, 0.22f);
const glm::vec4 kWindowInk(0.10f, 0.22f, 0.45f, 1.0f);

// Runs every frame and advances all quest timers.
// Counts play time (stops at the win), the map's reveal glow, the toast and the panel fade-ins.
// It also notices when the objective text changes and makes that line flash.
void updateQuest(GameState& g, float dt) {
    // Count down the short HUD timers (never below zero).
    g.toastTimer = std::max(0.0f, g.toastTimer - dt);
    g.objectiveFlash = std::max(0.0f, g.objectiveFlash - dt);

    // Play time stops once the player has won.
    if (g.quest != QuestStage::Won) {
        g.playTime += dt;
    }

    // revealTime drives the map's glow while it lies on the desk.
    if (g.quest == QuestStage::TakeMap) {
        g.revealTime += dt;
    }

    // Fade-in timers of the riddle panel and the win screen.
    if (g.riddleOpen) {
        g.riddleTime += dt;
    }
    if (g.winScreen) {
        g.winTime += dt;
    }

    // If the objective text changed, flash it (but not on the very first frame of the game).
    const std::string objective = currentObjective(g);
    if (objective != g.lastObjective) {
        if (!g.lastObjective.empty()) {
            g.objectiveFlash = kObjectiveFlashTime;
        }
        g.lastObjective = objective;
    }
}

// Called by the interaction code when an object's animation has ended (camera still close to it).
// If the object is the map, the player takes it here, so it vanishes before the camera flies back.
void onInteractionAnimated(GameState& g, int index) {
    const SceneObject& object = currentScene(g).objects[size_t(index)];

    // Only the map, and only while it is waiting on the desk.
    if (object.name == kMapObject && g.quest == QuestStage::TakeMap) {
        g.quest = QuestStage::SearchKey;
        Audio::play("pickup");
        showToast(g, "You took a map of the Nursery. Press M to read it.", 5.0f);
    }
}

// Called by the interaction code when the camera is back with the player.
// Library objects count as clues; after all 4 the map appears on the desk.
// Using the key (once you have the map) opens the riddle.
void onInteractionFinished(GameState& g, int index) {
    const std::string& name = currentScene(g).objects[size_t(index)].name;

    // Still investigating: tick off this object if it is one of the 4 clue objects.
    if (g.quest == QuestStage::Investigate) {
        for (int i = 0; i < kClueCount; ++i) {
            if (name == kClueObjects[i]) {
                g.cluesDone[size_t(i)] = true;
            }
        }

        // All 4 clues found: the map appears on the desk.
        const int found = int(std::count(g.cluesDone.begin(), g.cluesDone.end(), true));
        if (found == kClueCount) {
            g.quest = QuestStage::TakeMap;
            g.revealTime = 0.0f;
            Audio::play("objective");
            showToast(g, "Something rustles on the desk...", 4.5f);
        }
    }

    // The key can be used after the map is taken (and again after a wrong answer).
    const bool keyAvailable = g.quest == QuestStage::SearchKey || g.quest == QuestStage::Riddle;
    if (name == kKeyObject && keyAvailable) {
        openRiddle(g);
    }
}

// Hidden objects are not drawn and not solid.
// The map is only visible while it lies on the desk; the key disappears after the win.
bool isObjectHidden(const GameState& g, const SceneObject& o) {
    // The map: visible only in the "take the map" stage.
    if (o.name == kMapObject) {
        return g.quest != QuestStage::TakeMap;
    }

    // The key: gone once the riddle is solved.
    if (o.name == kKeyObject) {
        return g.quest == QuestStage::Won;
    }

    // Every other object is always visible.
    return false;
}

// Locked objects are drawn but the [E] prompt ignores them.
// Only the key is locked, until the player has taken the map.
bool isObjectLocked(const GameState& g, const SceneObject& o) {
    const bool keyAvailable = g.quest == QuestStage::SearchKey || g.quest == QuestStage::Riddle;
    return o.name == kKeyObject && !keyAvailable;
}

// Returns the objective text shown under the room panel.
// One sentence per quest stage; the first one also shows how many clues are found.
std::string currentObjective(const GameState& g) {
    switch (g.quest) {
    case QuestStage::Investigate: {
        // Count the clues found so far, e.g. "(2/4)".
        const int found = int(std::count(g.cluesDone.begin(), g.cluesDone.end(), true));
        return "Investigate the Library (" + std::to_string(found) + "/" + std::to_string(kClueCount) + ")";
    }
    case QuestStage::TakeMap:
        return "Take the map from the desk";
    case QuestStage::SearchKey:
        return "Read the map [M] and search the Nursery";
    case QuestStage::Riddle:
        // After a wrong answer the text changes to a hint to try again.
        if (g.triedWrong) {
            return "Try the key again...";
        }
        return "Solve the riddle";
    case QuestStage::Won:
        return "The manor is quiet... for now.";
    }
    return "";
}

// M key: opens or closes the Nursery map.
// Before the map has been taken it only shows "You have no map."
void toggleMap(GameState& g) {
    // No map yet: keep it closed and tell the player.
    const bool hasMap = g.quest >= QuestStage::SearchKey;
    if (!hasMap) {
        g.mapOpen = false;
        showToast(g, "You have no map.", 2.2f);
        return;
    }

    // Flip open/closed with a paper sound or a click.
    g.mapOpen = !g.mapOpen;
    if (g.mapOpen) {
        Audio::play("pickup");
    } else {
        Audio::play("click");
    }
}

// Opens the riddle panel (called when the key is used).
// The 4 answers are shuffled into a new order every time, so guessing by position does not work.
void openRiddle(GameState& g) {
    // The first time the key is found the quest moves to the riddle stage.
    if (g.quest == QuestStage::SearchKey) {
        g.quest = QuestStage::Riddle;
    }

    // Shuffle the answer buttons; shuffle again if the order came out the same as last time.
    const std::array<int, 4> previousOrder = g.riddleOrder;
    do {
        std::shuffle(g.riddleOrder.begin(), g.riddleOrder.end(), g.rng);
    } while (g.riddleOrder == previousOrder);

    // Show the panel (it fades in from riddleTime = 0) and close the map.
    g.riddleOpen = true;
    g.riddleTime = 0.0f;
    g.mapOpen = false;
    Audio::play("riddle");
}

// The player picked answer button 0..3 (keys 1-4 or a mouse click).
// Right answer -> win screen. Wrong answer -> jump scare, and the key can be tried again.
void answerRiddle(GameState& g, int button) {
    // Ignore answers when the riddle is not open or the button number is invalid.
    if (!g.riddleOpen || button < 0 || button >= kChoiceCount) {
        return;
    }
    g.riddleOpen = false;

    // Look up which answer is on this button (the buttons are shuffled).
    const int answer = g.riddleOrder[size_t(button)];

    // Correct: the quest is won and the win screen fades in.
    if (answer == kCorrectChoice) {
        g.quest = QuestStage::Won;
        g.winScreen = true;
        g.winTime = 0.0f;
        g.mapOpen = false;
        Audio::play("win");
        return;
    }

    // Wrong: the objective becomes "Try the key again..." and the doll jumps at the player.
    g.triedWrong = true;
    startJumpScare(g);
}

// Draws the parchment map of the Nursery (M key).
// It shows every piece of furniture from above, the door, a pulsing red X on the key,
// the player (when in the Nursery) and a compass. The sheet is placed in the free screen space.
void drawNurseryMap(GameState& g) {
    Hud& hud = g.hud;
    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);
    const float pad = std::round(18.0f * ui);
    const float textSize = textScale(2.0f, ui);
    const float titleSize = textScale(3.0f, ui);

    // Find the Nursery: the room that contains the key.
    int nursery = 1;
    for (size_t i = 0; i < g.rooms.size(); ++i) {
        for (const SceneObject& o : g.rooms[i].scene.objects) {
            if (o.name == kKeyObject) {
                nursery = int(i);
            }
        }
    }
    const Scene& scene = g.rooms[size_t(nursery)].scene;

    // Free screen region: right of the room panel and below the view buttons
    // (the button height and caption match drawViewButtons).
    const float viewButtonsBottom = pad + std::round(36.0f * ui) + 7.0f * ui + 7.0f * textSize;
    const float regionX = g.roomPanelRight + pad;
    const float regionY = viewButtonsBottom + pad * 0.5f;
    const float regionW = screenW - pad - regionX;
    const float regionH = screenH - pad - regionY;

    // Size of the plan: keep the room's proportions and make it as big as the region allows.
    // k = pixels per metre.
    const float roomW = scene.room.size.x;
    const float roomD = scene.room.size.z;
    const float header = std::round(64.0f * ui);
    const float footer = std::round(84.0f * ui);
    const float side = std::round(76.0f * ui);
    const float kByHeight = (regionH - header - footer) / roomD;
    const float kByWidth = (regionW - 2.0f * side) / roomW;
    const float k = std::max(1.0f, std::min(kByHeight, kByWidth));
    const float mapW = roomW * k;
    const float mapH = roomD * k;

    // Centre the sheet in the region; (x0, y0) is the top-left corner of the room drawing.
    const float panelW = mapW + 2.0f * side;
    const float panelH = mapH + header + footer;
    const float px = std::round(regionX + (regionW - panelW) * 0.5f);
    const float py = std::round(regionY + (regionH - panelH) * 0.5f);
    const float x0 = px + side;
    const float y0 = py + header;

    // Converts a world position (x, z) into a pixel position on the map.
    auto toMap = [&](float x, float z) {
        return glm::vec2(x0 + (x + roomW * 0.5f) * k, y0 + (z + roomD * 0.5f) * k);
    };

    // The parchment sheet and its title.
    parchmentPanel(hud, px, py, panelW, panelH, ui, 1.0f);
    centeredText(hud, px + panelW * 0.5f, py + std::round(24.0f * ui), "MAP OF THE NURSERY", titleSize, kInk);

    // Floor colour and a faint 1 metre grid.
    hud.rect(x0, y0, mapW, mapH, {0.76f, 0.66f, 0.47f, 0.55f});
    for (float gx = 1.0f; gx < roomW - 0.01f; gx += 1.0f) {
        hud.rect(x0 + gx * k, y0, 1.0f, mapH, withAlpha(kInk, 0.08f));
    }
    for (float gz = 1.0f; gz < roomD - 0.01f; gz += 1.0f) {
        hud.rect(x0, y0 + gz * k, mapW, 1.0f, withAlpha(kInk, 0.08f));
    }

    // Collect a footprint for every object; the key is only remembered (it gets the red X).
    struct Item {
        std::string label;
        glm::vec2 lo, hi;     // footprint corners in world X/Z
        bool isWindow;
    };
    std::vector<Item> items;
    glm::vec2 keyPosition(0.0f);
    bool keyFound = false;
    for (const SceneObject& o : scene.objects) {
        if (!o.model) {
            continue;
        }

        // The key: remember where it is.
        if (o.name == kKeyObject) {
            const glm::vec3 center = o.worldCenter();
            keyPosition = glm::vec2(center.x, center.z);
            keyFound = true;
            continue;
        }

        // Footprint: transform the 8 corners of the model box and keep the smallest/largest X and Z.
        const glm::mat4 modelMatrix = o.modelMatrix();
        glm::vec2 lo(FLT_MAX);
        glm::vec2 hi(-FLT_MAX);
        for (int i = 0; i < 8; ++i) {
            glm::vec3 corner = o.model->boundsMin;
            if (i & 1) corner.x = o.model->boundsMax.x;
            if (i & 2) corner.y = o.model->boundsMax.y;
            if (i & 4) corner.z = o.model->boundsMax.z;
            const glm::vec4 world = modelMatrix * glm::vec4(corner, 1.0f);
            lo = glm::min(lo, glm::vec2(world.x, world.z));
            hi = glm::max(hi, glm::vec2(world.x, world.z));
        }

        // Label from the object name: "bed_rocking_chair" -> "rocking chair".
        std::string label = o.name;
        const size_t underscore = label.find('_');
        if (underscore != std::string::npos && underscore <= 4) {
            label = label.substr(underscore + 1);
        }
        std::replace(label.begin(), label.end(), '_', ' ');

        const bool isWindow = o.name.find("window") != std::string::npos;
        items.push_back({label, lo, hi, isWindow});
    }

    // Sort biggest first, so small objects are drawn on top of big ones.
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        const float areaA = (a.hi.x - a.lo.x) * (a.hi.y - a.lo.y);
        const float areaB = (b.hi.x - b.lo.x) * (b.hi.y - b.lo.y);
        return areaA > areaB;
    });

    // Draw each footprint: blue for windows, brown for furniture, with an ink outline.
    for (const Item& item : items) {
        const glm::vec2 a = toMap(item.lo.x, item.lo.y);
        const glm::vec2 b = toMap(item.hi.x, item.hi.y);
        glm::vec4 fill = kFurnitureFill;
        if (item.isWindow) {
            fill = kWindowFill;
        }
        hud.rect(a.x, a.y, b.x - a.x, b.y - a.y, fill);
        panelFrame(hud, a.x, a.y, b.x - a.x, b.y - a.y, 1.0f, kInkSoft);
    }

    // Walls: top, left, right, and the bottom (+Z, south) wall with a gap for the door.
    const float wallT = std::max(2.0f, std::round(3.0f * ui));
    const float centerX = x0 + mapW * 0.5f;
    const float doorHalf = 0.6f * k;
    hud.rect(x0 - wallT, y0 - wallT, mapW + 2.0f * wallT, wallT, kInk);
    hud.rect(x0 - wallT, y0, wallT, mapH, kInk);
    hud.rect(x0 + mapW, y0, wallT, mapH, kInk);
    hud.rect(x0 - wallT, y0 + mapH, centerX - doorHalf - (x0 - wallT), wallT, kInk);
    hud.rect(centerX + doorHalf, y0 + mapH, x0 + mapW + wallT - (centerX + doorHalf), wallT, kInk);

    // Door posts and the "door" label.
    hud.rect(centerX - doorHalf - 1.0f, y0 + mapH, 2.0f, wallT + 8.0f * ui, kInk);
    hud.rect(centerX + doorHalf - 1.0f, y0 + mapH, 2.0f, wallT + 8.0f * ui, kInk);
    centeredText(hud, centerX, y0 + mapH + wallT + 10.0f * ui, "door", textSize, kInk);

    // Labels: try the centre of the footprint first, then move down/up (0, +1, -1, +2, -2, +3, -3 lines)
    // until the label no longer overlaps one already placed (the 7th try is used anyway).
    std::vector<glm::vec4> placed;     // x, y, width, height of every label drawn so far
    const float labelH = 7.0f * textSize;
    const float gap = 3.0f * ui;
    const int nudges[7] = {0, 1, -1, 2, -2, 3, -3};
    for (const Item& item : items) {
        const glm::vec2 center = toMap((item.lo.x + item.hi.x) * 0.5f, (item.lo.y + item.hi.y) * 0.5f);
        const float labelW = hud.textWidth(item.label, textSize);
        const float labelX = std::clamp(center.x - labelW * 0.5f, px + 20.0f * ui, px + panelW - 20.0f * ui - labelW);

        for (int attempt = 0; attempt < 7; ++attempt) {
            // Candidate rectangle for this try.
            const float offset = float(nudges[attempt]) * (labelH + gap);
            const glm::vec4 box(labelX, center.y - labelH * 0.5f + offset, labelW, labelH);

            // Does it overlap any label already placed?
            bool overlaps = false;
            for (const glm::vec4& p : placed) {
                const bool overlapX = box.x < p.x + p.z + gap && p.x < box.x + box.z + gap;
                const bool overlapY = box.y < p.y + p.w + gap && p.y < box.y + box.w + gap;
                if (overlapX && overlapY) {
                    overlaps = true;
                }
            }

            // Free spot (or last try): draw it here.
            if (!overlaps || attempt == 6) {
                placed.push_back(box);
                glm::vec4 color = kInk;
                if (item.isWindow) {
                    color = kWindowInk;
                }
                hud.text(box.x, box.y, item.label, textSize, color);
                break;
            }
        }
    }

    // Red X on the key (until the riddle is solved), with a ring that grows and fades every 1.3 s.
    const bool keyStillThere = g.quest != QuestStage::Won;
    if (keyStillThere && keyFound) {
        const glm::vec2 p = toMap(keyPosition.x, keyPosition.y);

        // The expanding ring.
        const float ring = std::fmod(g.time, kMapPulsePeriod) / kMapPulsePeriod;
        const float radius = (8.0f + 26.0f * ring) * ui;
        const float ringT = std::max(1.0f, std::round(2.0f * ui));
        panelFrame(hud, p.x - radius, p.y - radius, 2.0f * radius, 2.0f * radius, ringT,
                   withAlpha(kBlood, 0.85f * (1.0f - ring)));

        // The pulsing X itself.
        const float xSize = textScale(5.0f, ui);
        const float pulse = 0.5f + 0.5f * std::sin(g.time * 5.0f);
        centeredText(hud, p.x, p.y - 3.5f * xSize, "X", xSize, withAlpha(kBlood, 0.6f + 0.4f * pulse));
    }

    // The player (only when standing in the Nursery): a blue square, dotted facing line and "you".
    if (g.room == nursery) {
        const glm::vec2 p = toMap(g.playerPos.x, g.playerPos.z);
        const glm::vec4 blue(0.08f, 0.22f, 0.55f, 1.0f);

        // Facing direction on the map (yaw 0 = facing -Z = up on the map).
        const float yaw = glm::radians(g.playerYaw);
        const glm::vec2 forward(-std::sin(yaw), -std::cos(yaw));

        // 6 dots in front of the player, fading out.
        const float dotSize = std::max(2.0f, std::round(4.0f * ui));
        for (int i = 1; i <= 6; ++i) {
            const glm::vec2 q = p + forward * (float(i) * 0.14f * k);
            hud.rect(q.x - dotSize * 0.5f, q.y - dotSize * 0.5f, dotSize, dotSize,
                     withAlpha(blue, 1.0f - 0.12f * float(i)));
        }

        // The marker square with an ink border and the word "you".
        const float d = std::round(12.0f * ui);
        hud.rect(p.x - d * 0.5f, p.y - d * 0.5f, d, d, blue);
        panelFrame(hud, p.x - d * 0.5f - 2.0f, p.y - d * 0.5f - 2.0f, d + 4.0f, d + 4.0f, 1.0f, kInk);
        hud.text(p.x + d, p.y - d - labelH * 0.5f, "you", textSize, blue);
    }

    // Compass in the right margin: "N" and an arrow pointing up (north = -Z = top of the plan).
    const float compassX = px + panelW - side * 0.55f;
    const float compassTop = y0 + 6.0f * ui;
    const float arrowLength = 46.0f * ui;
    const float lineT = std::max(2.0f, std::round(2.0f * ui));
    centeredText(hud, compassX, compassTop, "N", textSize, kInk);
    hud.rect(compassX - lineT * 0.5f, compassTop + labelH + 6.0f * ui, lineT, arrowLength, kInk);

    // Arrow head: 4 rows getting wider.
    for (int i = 0; i < 4; ++i) {
        const float rowW = float(2 * i + 1) * lineT;
        hud.rect(compassX - rowW * 0.5f, compassTop + labelH + 6.0f * ui + float(i) * lineT, rowW, lineT, kInk);
    }

    // Footer hint.
    centeredText(hud, px + panelW * 0.5f, py + panelH - std::round(30.0f * ui) - labelH,
                 "X marks what the child hid.   [M] close map", textSize, kInkSoft);
}

// Draws the riddle panel: a heading, the 5-line poem and 4 answer buttons (shuffled order).
// Clicking a button answers the riddle (keys 1-4 are handled in Input.cpp).
// The panel fades in and slides up slightly when it opens.
void drawRiddle(GameState& g) {
    Hud& hud = g.hud;
    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);
    const float textSize = textScale(3.0f, ui);
    const float smallText = textScale(2.0f, ui);

    // Fade-in amount 0..1 since the riddle opened.
    const float fadeIn = smooth01(g.riddleTime / kRiddleFadeIn);

    // Mouse position, for hover and click on the buttons.
    double mouseX = 0.0;
    double mouseY = 0.0;
    cursorPosition(g, mouseX, mouseY);

    // Darken the room behind the panel.
    hud.rect(0, 0, screenW, screenH, {0.0f, 0.0f, 0.0f, 0.6f * fadeIn});

    // Panel width: fits the widest poem line (at least 760 px at 900p).
    float poemW = 0.0f;
    for (const char* line : kRiddleLines) {
        poemW = std::max(poemW, hud.textWidth(line, textSize));
    }
    const float lineH = 12.0f * textSize;
    const float buttonH = std::round(40.0f * ui);
    const float gap = std::round(12.0f * ui);
    const float margin = std::round(46.0f * ui);
    const float panelW = std::round(std::max(poemW + 2.0f * margin + 40.0f * ui, 760.0f * ui));

    // Panel height: heading + poem + 2 rows of buttons + hint line.
    const float panelH = std::round(margin + 7.0f * textSize + 28.0f * ui + 5.0f * lineH + 22.0f * ui +
                                    2.0f * buttonH + gap + 26.0f * ui + 7.0f * smallText + margin);

    // Centre it; it starts 24 px lower and slides up while fading in.
    const float px = std::round((screenW - panelW) * 0.5f);
    const float py = std::round((screenH - panelH) * 0.5f + (1.0f - fadeIn) * 24.0f * ui);
    const float centerX = px + panelW * 0.5f;
    parchmentPanel(hud, px, py, panelW, panelH, ui, 1.0f);

    // Heading.
    float y = py + margin;
    centeredText(hud, centerX, y, "WORDS ARE SCRATCHED INTO THE KEY", textSize, {0.45f, 0.06f, 0.04f, 1.0f});
    y += 7.0f * textSize + 28.0f * ui;

    // The poem; the last line ("What am I?") is red.
    for (int i = 0; i < 5; ++i) {
        glm::vec4 color = kInk;
        if (i == 4) {
            color = kBlood;
        }
        centeredText(hud, centerX, y, kRiddleLines[i], textSize, color);
        y += lineH;
    }

    // A thin line under the poem.
    hud.rect(centerX - panelW * 0.3f, y + 4.0f * ui, panelW * 0.6f, 1.0f, kInkSoft);
    y += 22.0f * ui;

    // Four answer buttons in a 2x2 grid. Button i shows answer riddleOrder[i].
    int clickedButton = -1;
    const float buttonW = std::round((panelW - 2.0f * margin - gap) * 0.5f);
    for (int button = 0; button < kChoiceCount; ++button) {
        const int column = button % 2;
        const int row = button / 2;
        const float bx = px + margin + float(column) * (buttonW + gap);
        const float by = y + float(row) * (buttonH + gap);

        // Label like "2   The music box".
        char label[64];
        std::snprintf(label, sizeof label, "%d   %s", button + 1, kChoices[g.riddleOrder[size_t(button)]]);

        // Hud::button draws it and returns true when it was clicked this frame.
        if (hud.button(bx, by, buttonW, buttonH, label, false, mouseX, mouseY, g.mouseClicked)) {
            clickedButton = button;
        }
    }
    y += 2.0f * buttonH + gap + 26.0f * ui;

    // Hint line at the bottom.
    centeredText(hud, centerX, y, "Press 1-4 or click an answer.     Esc: put the key down", smallText, kInkSoft);

    // Answer after all buttons are drawn.
    if (clickedButton >= 0) {
        answerRiddle(g, clickedButton);
    }
}

// Draws the victory screen after the right answer: "YOU ESCAPED THE MANOR",
// the time taken (mm:ss), a closing line and a blinking "Press ENTER" hint.
// Everything fades in over 1.2 seconds.
void drawWinScreen(GameState& g) {
    Hud& hud = g.hud;
    const float ui = uiScale(g);
    const float screenW = float(g.fbW);
    const float screenH = float(g.fbH);
    const float shown = g.winTime;
    const float fadeIn = smooth01(shown / kWinFadeIn);

    // Dark backdrop.
    hud.rect(0, 0, screenW, screenH, {0.0f, 0.0f, 0.0f, 0.82f * fadeIn});

    // Soft orange "dawn" glow: 6 stacked transparent bands behind the title.
    for (int i = 0; i < 6; ++i) {
        const float bandH = screenH * (0.08f + 0.06f * float(i));
        hud.rect(0, screenH * 0.42f - bandH * 0.5f, screenW, bandH, {0.45f, 0.28f, 0.08f, 0.05f * fadeIn});
    }

    // Text sizes and colours (all fade in together).
    const float titleSize = textScale(7.0f, ui);
    const float textSize = textScale(3.0f, ui);
    const float smallText = textScale(2.0f, ui);
    const glm::vec4 gold(0.98f, 0.82f, 0.45f, fadeIn);
    const glm::vec4 parchmentColor(0.93f, 0.87f, 0.75f, fadeIn);
    const glm::vec4 dim(0.78f, 0.72f, 0.62f, 0.9f * fadeIn);
    const float centerX = screenW * 0.5f;

    // Title.
    float y = screenH * 0.33f;
    centeredText(hud, centerX, y, "YOU ESCAPED THE MANOR", titleSize, gold);
    y += 7.0f * titleSize + 22.0f * ui;

    // Orange rule under the title (70% of the title width).
    const float ruleW = hud.textWidth("YOU ESCAPED THE MANOR", titleSize) * 0.7f;
    const float ruleT = std::max(1.0f, std::round(2.0f * ui));
    hud.rect(centerX - ruleW * 0.5f, y, ruleW, ruleT, {0.96f, 0.63f, 0.22f, 0.8f * fadeIn});
    y += 30.0f * ui;

    // Time taken as minutes:seconds.
    const int seconds = int(g.playTime);
    char line[64];
    std::snprintf(line, sizeof line, "Time taken   %02d:%02d", seconds / 60, seconds % 60);
    centeredText(hud, centerX, y, line, textSize, parchmentColor);
    y += 7.0f * textSize + 22.0f * ui;

    // Closing line.
    centeredText(hud, centerX, y, "The grandfather clock ticks once more. Somewhere, a child laughs.", smallText, dim);
    y += 7.0f * smallText + 46.0f * ui;

    // After 1 second: blinking "Press ENTER" hint.
    if (shown > 1.0f) {
        const float blink = 0.6f + 0.4f * std::sin(shown * 3.0f);
        centeredText(hud, centerX, y, "Press ENTER to keep exploring", textSize, {0.96f, 0.63f, 0.22f, blink * fadeIn});
    }
}
