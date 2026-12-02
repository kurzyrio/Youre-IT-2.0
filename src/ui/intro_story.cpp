#include "ui.hpp"
#include "math_utils.hpp"
#include "render.hpp"
#include "save_system.hpp"
#include "world.hpp"
#include <SFML/Graphics/VertexArray.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace yit {

namespace {

struct StoryLineDef {
    std::string speaker;
    std::string text;
    std::string bubble;
    int portraitId = 99;   // 99=player, 10=boss, 11=family
    int portraitExpr = 0;  // 0=neutral, 1=happy, 2=surprised
    bool bubbleOnPlayer = true;
    bool comicSpotlight = false;
};

StoryLineDef GetStoryLine(const GameContext& ctx, int beatIdx, int lineIdx) {
    const std::string& pName = ctx.profile.playerName;
    const std::string& dcName = ctx.profile.datacenterName;

    if (beatIdx == 0) {
        if (lineIdx == 0) {
            return {
                "Maya",
                fmt::format("Rent is due soon, {}... We really need a steady break this month.", pName),
                "Rent notice...",
                11, 2, false, false
            };
        }
        return {
            pName,
            fmt::format("Wait - my phone just pinged! An urgent offer from Mr. Hale to run {}!", dcName),
            "!! NEW OFFER !!",
            99, 1, true, false
        };
    }

    if (beatIdx == 1) {
        if (lineIdx == 0) {
            return {
                "Mr. Hale (CTO)",
                fmt::format("Right on time, {}! Welcome to {} - our AI traffic is spiking and the racks need a chief tech.", pName, dcName),
                "Welcome aboard!",
                10, 0, false, false
            };
        }
        return {
            pName,
            "Count on me, Mr. Hale! Let's step inside and inspect the starter cluster.",
            "Ready!",
            99, 1, true, false
        };
    }

    // Beat 2: Inside Datacenter + Comic-Ray Spotlight Finale
    if (lineIdx == 0) {
        return {
            "Mr. Hale (CTO)",
            "Cluster C1 is already humming! Keep thermals below 83C, balance PSU rails, and expand via the Admin PC.",
            "Watch 83C!",
            10, 2, false, false
        };
    }
    return {
        pName,
        fmt::format("Company cash upgrades the servers, my salary keeps home smiling. Time to light up {} - I'm IT!", dcName),
        "YOU'RE IT!",
        99, 1, true, true
    };
}

void DrawComicSunburstBackdrop(sf::RenderTarget& target, float sw, float sh, float timeSec) {
    // Energetic diagonal golden-amber & warm-cream comic action rays (Kairosoft / Grand Gourmet homage!)
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {245, 198, 68, 255});
    const sf::Vector2f center{sw * 0.5f, sh * 0.44f};
    const float radius = std::hypot(sw, sh);
    constexpr int kRays = 20;
    const float rot = timeSec * 0.35f;

    sf::VertexArray tris(sf::PrimitiveType::Triangles);
    for (int i = 0; i < kRays; ++i) {
        const float a0 = rot + (static_cast<float>(i) / static_cast<float>(kRays)) * math::TwoPi();
        const float a1 = a0 + (0.48f / static_cast<float>(kRays)) * math::TwoPi();
        const sf::Color col = (i % 2 == 0) ? sf::Color{255, 232, 134, 240}
                                           : sf::Color{242, 168, 48, 220};
        tris.append(sf::Vertex{center, {255, 248, 214, 255}});
        tris.append(sf::Vertex{{center.x + std::cos(a0) * radius, center.y + std::sin(a0) * radius}, col});
        tris.append(sf::Vertex{{center.x + std::cos(a1) * radius, center.y + std::sin(a1) * radius}, col});
    }
    target.draw(tris);

    // Subtle cyan tech sparkle diamonds around center spotlight
    for (int k = 0; k < 8; ++k) {
        const float ang = timeSec * 1.2f + static_cast<float>(k) * (math::TwoPi() / 8.0f);
        const float dist = 138.0f + 16.0f * std::sin(timeSec * 3.0f + static_cast<float>(k));
        const float sx = std::round(center.x + std::cos(ang) * dist);
        const float sy = std::round(center.y + std::sin(ang) * dist * 0.65f);
        const sf::Color sc = (k % 2 == 0) ? TextureStyleSpec::SCHEM_TAB_CYAN : sf::Color{255, 250, 230, 255};
        DrawFilledRect(target, {{sx - 6.0f, sy - 1.0f}, {13.0f, 3.0f}}, sc);
        DrawFilledRect(target, {{sx - 1.0f, sy - 6.0f}, {3.0f, 13.0f}}, sc);
    }
}

void FinishIntroIntoGameplay(GameContext& ctx, const AudioBank& audio) {
    ctx.world.activeScene = SceneId::EXTERIOR_CITY;
    ctx.tech.pos = {19.5f * TextureStyleSpec::TILE_SIZE, 22.4f * TextureStyleSpec::TILE_SIZE};
    ctx.tech.facing = FacingDir::NORTH;
    ctx.tech.isMoving = false;
    ctx.targetZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
    ctx.smoothZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
    ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
    ctx.appScreen = AppScreen::PLAYING;
    ctx.ui.activeModal = ActiveModal::NONE;
    ctx.ui.toastText = fmt::format("Welcome to {}, {}! Enter Datacenter [E] to start your shift!",
                                   ctx.profile.datacenterName, ctx.profile.playerName);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 5.5f;
    SaveGameToDisk(ctx);
    RefreshSaveSummary(ctx.saveSummary);
    audio.PlayCoin();
}

} // namespace

void InitIntroStory(GameContext& ctx) {
    ctx.intro = IntroStoryState{};
    ctx.intro.beatIdx = 0;
    ctx.intro.lineIdx = 0;
    ctx.intro.beatTimer = 0.0f;
    ctx.intro.lineTimer = 0.0f;
    ctx.intro.typewriterChars = 0.0f;
    ctx.intro.autoWaitTimer = 0.0f;
    ctx.intro.curtainOpen01 = 0.0f;
    ctx.intro.spotlightTimer = 0.0f;
    ctx.intro.fanfarePlayed = false;
}

void UpdateAndRenderIntroStory(sf::RenderTarget& target, GameContext& ctx,
                               const AssetPack& assets, const AudioBank& audio, float dt) {
    ctx.ui.uiAnimTime += dt;
    ctx.intro.beatTimer += dt;
    ctx.intro.lineTimer += dt;

    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const int cid = std::clamp(ctx.profile.characterId, 0, 5);

    // Beat 3: Seamless Curtain Open handoff directly into live EXTERIOR_CITY gameplay!
    if (ctx.intro.beatIdx >= 3) {
        ctx.world.activeScene = SceneId::EXTERIOR_CITY;
        ctx.tech.pos = {19.5f * TextureStyleSpec::TILE_SIZE, 22.4f * TextureStyleSpec::TILE_SIZE};
        ctx.tech.facing = FacingDir::NORTH;
        ctx.tech.isMoving = false;
        ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
        ctx.targetZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
        ctx.smoothZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;

        ctx.intro.curtainOpen01 = std::min(1.0f, ctx.intro.curtainOpen01 + dt * 1.45f);
        RenderWorldScene(target, ctx, assets);
        target.setView(ctx.uiView);

        const float ease = 1.0f - (1.0f - ctx.intro.curtainOpen01) * (1.0f - ctx.intro.curtainOpen01);
        const float topH = 54.0f * (1.0f - ease);
        const float botH = 156.0f * (1.0f - ease);
        const float sideW = 24.0f * (1.0f - ease);
        if (topH > 1.0f) DrawFilledRect(target, {{0.0f, 0.0f}, {sw, topH}}, {54, 28, 30, 255});
        if (botH > 1.0f) DrawFilledRect(target, {{0.0f, sh - botH}, {sw, botH}}, {54, 28, 30, 255});
        if (sideW > 1.0f) {
            DrawFilledRect(target, {{0.0f, 0.0f}, {sideW, sh}}, {118, 36, 40, 255});
            DrawFilledRect(target, {{sw - sideW, 0.0f}, {sideW, sh}}, {118, 36, 40, 255});
        }

        if (ctx.intro.curtainOpen01 >= 1.0f) {
            FinishIntroIntoGameplay(ctx, audio);
        }
        return;
    }

    const StoryLineDef line = GetStoryLine(ctx, ctx.intro.beatIdx, ctx.intro.lineIdx);
    const float prevChars = ctx.intro.typewriterChars;
    const float fullLen = static_cast<float>(line.text.size());
    ctx.intro.typewriterChars = std::min(fullLen, ctx.intro.typewriterChars + dt * 24.0f);
    const int prevInt = static_cast<int>(prevChars);
    const int curInt = static_cast<int>(ctx.intro.typewriterChars);
    if (curInt > prevInt && (curInt % 3 == 0) && curInt < static_cast<int>(fullLen)) {
        audio.PlayVoiceBlip(line.portraitId == 99 ? cid : line.portraitId);
    }

    if (line.comicSpotlight && !ctx.intro.fanfarePlayed) {
        ctx.intro.fanfarePlayed = true;
        audio.PlayFanfare();
    }

    // -------------------------------------------------------------------------
    // STAGE RENDERING PER STORY BEAT
    // -------------------------------------------------------------------------
    sf::Vector2f playerScreenAnchor{sw * 0.44f, sh * 0.46f};
    sf::Vector2f partnerScreenAnchor{sw * 0.58f, sh * 0.46f};

    if (line.comicSpotlight) {
        ctx.intro.spotlightTimer += dt;
        target.setView(ctx.uiView);
        DrawComicSunburstBackdrop(target, sw, sh, ctx.intro.spotlightTimer);

        // Excited celebratory Technician jumping center-stage!
        const float jumpArc = std::abs(std::sin(ctx.intro.spotlightTimer * 5.2f)) * 18.0f;
        const int animF = static_cast<int>(ctx.intro.spotlightTimer * 7.0f) % 4;
        const sf::Vector2f heroPos{sw * 0.50f, sh * 0.43f - jumpArc};
        DrawCharacterPreviewSprite(target, assets.playerWalkVariants[static_cast<size_t>(cid)],
                                   heroPos, FacingDir::SOUTH, animF, 3.2f);
        playerScreenAnchor = {heroPos.x, heroPos.y - 120.0f};
    } else if (ctx.intro.beatIdx == 0) {
        // BEAT 0: Monochrome Nostalgic Flashback inside cozy apartment
        ctx.world.activeScene = SceneId::INTERIOR_HOME;
        ctx.tech.pos = {5.2f * 32.0f, 8.2f * 32.0f};
        ctx.tech.facing = FacingDir::EAST;
        ctx.tech.isMoving = false;
        ctx.tech.walkAnimFrame = static_cast<int>(ctx.intro.beatTimer * 2.2f) % 4;
        ctx.smoothCamTarget = {6.0f * 32.0f, 7.2f * 32.0f};
        ctx.smoothZoom = 2.05f;
        ctx.targetZoom = 2.05f;
        // Build worldView manually for consistent camera framing inside RenderTarget (works in headless QA too!)
        ctx.worldView.setSize({sw / (ctx.baseDisplayScale * ctx.smoothZoom),
                               sh / (ctx.baseDisplayScale * ctx.smoothZoom)});
        ctx.worldView.setCenter(ctx.smoothCamTarget);
        RenderWorldScene(target, ctx, assets);

        target.setView(ctx.uiView);
        // Nostalgic warm-sepia monochrome tint wash over flashback scene
        DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {46, 40, 38, 128});

        playerScreenAnchor = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f});
        partnerScreenAnchor = WorldToScreenExact(ctx, {6.8f * 32.0f, 7.8f * 32.0f - 44.0f});
    } else if (ctx.intro.beatIdx == 1) {
        // BEAT 1: Sunlit NW Tech Campus — Player walks east up to AI Datacenter HQ to greet Mr. Hale!
        ctx.world.activeScene = SceneId::EXTERIOR_CITY;
        const float walkT = std::clamp(ctx.intro.beatTimer / 2.2f, 0.0f, 1.0f);
        const float startX = 14.5f * 32.0f;
        const float stopX = 18.6f * 32.0f;
        ctx.tech.pos = {math::Lerp(startX, stopX, walkT), 22.4f * 32.0f};
        ctx.tech.facing = FacingDir::EAST;
        ctx.tech.isMoving = (walkT < 0.98f);
        ctx.tech.walkAnimFrame = ctx.tech.isMoving ? (static_cast<int>(ctx.intro.beatTimer * 8.0f) % 4)
                                                   : (static_cast<int>(ctx.intro.beatTimer * 2.0f) % 4);
        ctx.smoothCamTarget = {19.5f * 32.0f, 20.6f * 32.0f};
        ctx.smoothZoom = 1.90f;
        ctx.targetZoom = 1.90f;
        ctx.worldView.setSize({sw / (ctx.baseDisplayScale * ctx.smoothZoom),
                               sh / (ctx.baseDisplayScale * ctx.smoothZoom)});
        ctx.worldView.setCenter(ctx.smoothCamTarget);
        RenderWorldScene(target, ctx, assets);

        // Draw Mr. Hale welcoming you right outside the Datacenter front doors!
        target.setView(ctx.uiView);
        const sf::Vector2f bossScr = WorldToScreenExact(ctx, {20.8f * 32.0f, 22.4f * 32.0f});
        const float spriteScale = ctx.baseDisplayScale * ctx.smoothZoom;
        DrawCharacterPreviewSprite(target, assets.npcBoss, bossScr, FacingDir::WEST,
                                   static_cast<int>(ctx.intro.beatTimer * 2.0f) % 4, spriteScale);

        playerScreenAnchor = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f});
        partnerScreenAnchor = {bossScr.x, bossScr.y - 44.0f * spriteScale};
    } else {
        // BEAT 2 (Line 0): Inside the 32x22 AI Datacenter beside humming Rack C1
        ctx.world.activeScene = SceneId::INTERIOR_DATACENTER;
        ctx.tech.pos = {7.0f * 32.0f, 8.2f * 32.0f};
        ctx.tech.facing = FacingDir::EAST;
        ctx.tech.isMoving = false;
        ctx.tech.walkAnimFrame = static_cast<int>(ctx.intro.beatTimer * 2.4f) % 4;
        ctx.smoothCamTarget = {9.5f * 32.0f, 8.2f * 32.0f};
        ctx.smoothZoom = 1.95f;
        ctx.targetZoom = 1.95f;
        ctx.worldView.setSize({sw / (ctx.baseDisplayScale * ctx.smoothZoom),
                               sh / (ctx.baseDisplayScale * ctx.smoothZoom)});
        ctx.worldView.setCenter(ctx.smoothCamTarget);
        RenderWorldScene(target, ctx, assets);

        target.setView(ctx.uiView);
        const sf::Vector2f bossScr = WorldToScreenExact(ctx, {9.2f * 32.0f, 8.2f * 32.0f});
        const float spriteScale = ctx.baseDisplayScale * ctx.smoothZoom;
        DrawCharacterPreviewSprite(target, assets.npcBoss, bossScr, FacingDir::WEST,
                                   static_cast<int>(ctx.intro.beatTimer * 2.2f) % 4, spriteScale);

        playerScreenAnchor = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f});
        partnerScreenAnchor = {bossScr.x, bossScr.y - 44.0f * spriteScale};
    }

    // -------------------------------------------------------------------------
    // IN-WORLD BOUNCY PIXEL SPEECH BUBBLE OVER ACTIVE CHARACTER
    // -------------------------------------------------------------------------
    if (!line.bubble.empty() && ctx.intro.lineTimer > 0.12f) {
        const float popBob = std::sin(ctx.intro.lineTimer * 5.0f) * 3.0f;
        const sf::Vector2f anchor = line.bubbleOnPlayer ? playerScreenAnchor : partnerScreenAnchor;
        const sf::Color bAccent = line.comicSpotlight ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::OUTLINE_PLUM;
        DrawWorldSpeechBubble(target, assets, {anchor.x, anchor.y + popBob}, line.bubble, bAccent);
    }

    // -------------------------------------------------------------------------
    // COZY THEATER FRAME (Mahogany Top/Bottom Bars + Crimson Side Curtains + Plaque)
    // -------------------------------------------------------------------------
    constexpr float kTopH = 54.0f;
    constexpr float kBotH = 92.0f;
    constexpr float kSideW = 24.0f;

    // Crimson side curtains w/ gold trim
    DrawFilledRect(target, {{0.0f, kTopH}, {kSideW, sh - kTopH - kBotH}}, {126, 36, 42, 255});
    DrawFilledRect(target, {{kSideW - 4.0f, kTopH}, {4.0f, sh - kTopH - kBotH}}, TextureStyleSpec::UI_AMBER_BTN);
    DrawFilledRect(target, {{sw - kSideW, kTopH}, {kSideW, sh - kTopH - kBotH}}, {126, 36, 42, 255});
    DrawFilledRect(target, {{sw - kSideW, kTopH}, {4.0f, sh - kTopH - kBotH}}, TextureStyleSpec::UI_AMBER_BTN);

    // Top & Bottom mahogany framing bars
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, kTopH}}, {54, 28, 30, 255});
    DrawFilledRect(target, {{0.0f, kTopH - 3.0f}, {sw, 3.0f}}, TextureStyleSpec::UI_AMBER_BTN);
    DrawFilledRect(target, {{0.0f, sh - kBotH}, {sw, kBotH}}, {54, 28, 30, 255});
    DrawFilledRect(target, {{0.0f, sh - kBotH}, {sw, 3.0f}}, TextureStyleSpec::UI_AMBER_BTN);

    // Centered top theater title plaque
    const std::string plaqueText = fmt::format("YOU'RE IT! 2.0  //  {}", ctx.profile.datacenterName);
    const float pw = std::max(260.0f, MeasureUiTextW(assets, plaqueText, 15.0f) + 38.0f);
    const sf::FloatRect plaque{{std::round((sw - pw) * 0.5f), 10.0f}, {pw, 32.0f}};
    DrawFilledRect(target, plaque, {24, 30, 42, 255});
    DrawRectOutline(target, plaque, 2.0f, TextureStyleSpec::UI_AMBER_BTN);
    DrawUiText(target, assets, plaqueText, plaque.position.x + 19.0f, plaque.position.y + 7.0f,
               15.0f, TextureStyleSpec::UI_PARCHMENT);

    // Beat 0 Flashback Amber Scroll Narrator Banner (just below top bar!)
    if (ctx.intro.beatIdx == 0) {
        const std::string nar = "FLASHBACK  -  LATE NIGHT AT HOME";
        const float nw = MeasureUiTextW(assets, nar, 15.0f) + 40.0f;
        const sf::FloatRect nb{{std::round((sw - nw) * 0.5f), kTopH + 14.0f}, {nw, 32.0f}};
        DrawFilledRect(target, nb, {236, 178, 66, 245});
        DrawRectOutline(target, nb, 2.0f, TextureStyleSpec::OUTLINE_WOOD);
        DrawUiText(target, assets, nar, nb.position.x + 20.0f, nb.position.y + 7.0f, 15.0f, TextureStyleSpec::UI_INK);
    }

    // Top-Left [AUTO] Toggle + Top-Right [SKIP] Button (mirroring Grand Gourmet!)
    const sf::FloatRect autoBtn{{18.0f, 10.0f}, {122.0f, 32.0f}};
    if (DrawHearthButton(target, ctx, assets, autoBtn,
                         ctx.settings.autoAdvanceStory ? "AUTO: ON" : "AUTO: OFF",
                         true, ctx.settings.autoAdvanceStory)) {
        ctx.settings.autoAdvanceStory = !ctx.settings.autoAdvanceStory;
        audio.PlayClick();
    }

    const sf::FloatRect skipBtn{{sw - 122.0f, 10.0f}, {104.0f, 32.0f}};
    if (DrawHearthButton(target, ctx, assets, skipBtn, "Skip >>", true, false) ||
        ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape)) {
        ctx.intro.beatIdx = 3;
        ctx.intro.curtainOpen01 = 0.0f;
        audio.PlayClick();
        return;
    }

    // -------------------------------------------------------------------------
    // ENLARGED, CALM PORTRAIT-ANCHORED COZY HEARTH DIALOGUE BOX
    // -------------------------------------------------------------------------
    const bool tallScreen = (sh >= 820.0f);
    const float dlgW = std::min(sw - 64.0f, 1040.0f);
    const float dlgH = tallScreen ? 186.0f : 162.0f;
    const float dlgY = std::round(sh - std::max(244.0f, sh * 0.255f));
    const sf::FloatRect dlgBox{{std::round((sw - dlgW) * 0.5f), dlgY}, {dlgW, dlgH}};
    DrawFilledRect(target, {{dlgBox.position.x + 5.0f, dlgBox.position.y + 6.0f}, dlgBox.size}, {16, 10, 18, 155});
    DrawNineSlice(target, assets.uiDialogue, dlgBox, 14.0f, 14.0f, 14.0f, 14.0f);

    // Enlarged Expressive 64x64 Pixel Bust Portrait perched generously on left edge
    const float bustSz = tallScreen ? 128.0f : 112.0f;
    const sf::FloatRect bustDst{
        {dlgBox.position.x + 20.0f, dlgBox.position.y + std::round((dlgH - bustSz) * 0.5f)},
        {bustSz, bustSz}
    };
    DrawPortraitBust(target, assets, line.portraitId, cid, line.portraitExpr, bustDst, true);

    // Enlarged Speaker Nameplate tucked neatly above dialogue box
    const float nameFs = tallScreen ? 19.5f : 17.5f;
    const float spW = std::max(180.0f, MeasureUiTextW(assets, line.speaker, nameFs) + 40.0f);
    const sf::FloatRect np{{bustDst.position.x + bustDst.size.x + 20.0f, dlgBox.position.y - 19.0f}, {spW, 38.0f}};
    DrawNineSlice(target, assets.uiNameplate, np, 8.0f, 5.0f, 8.0f, 5.0f);
    DrawUiText(target, assets, line.speaker, np.position.x + 19.0f, np.position.y + 8.0f, nameFs, sf::Color::White);

    // Large, effortlessly legible word-wrapped typewriter text
    const float bodyFs = tallScreen ? 22.5f : 19.5f;
    const float lineStep = tallScreen ? 33.0f : 28.5f;
    const std::string visibleText = line.text.substr(0, static_cast<size_t>(std::max(0, curInt)));
    const float textX = bustDst.position.x + bustDst.size.x + 24.0f;
    const float maxLineW = dlgBox.size.x - (textX - dlgBox.position.x) - 40.0f;
    float ty = dlgBox.position.y + (tallScreen ? 32.0f : 26.0f);

    std::string curRow;
    size_t pos = 0;
    while (pos < visibleText.size()) {
        size_t sp = visibleText.find(' ', pos);
        if (sp == std::string::npos) sp = visibleText.size();
        const std::string word = visibleText.substr(pos, sp - pos);
        const std::string cand = curRow.empty() ? word : (curRow + " " + word);
        if (!curRow.empty() && MeasureUiTextW(assets, cand, bodyFs) > maxLineW) {
            DrawUiText(target, assets, curRow, textX, ty, bodyFs, TextureStyleSpec::UI_INK);
            ty += lineStep;
            curRow = word;
        } else {
            curRow = cand;
        }
        pos = (sp < visibleText.size()) ? (sp + 1) : sp;
    }
    if (!curRow.empty()) {
        DrawUiText(target, assets, curRow, textX, ty, bodyFs, TextureStyleSpec::UI_INK);
    }

    // Crisp bouncing Advance Indicator bottom-right when line finished typing
    const bool fullyTyped = (curInt >= static_cast<int>(fullLen));
    if (fullyTyped) {
        const float nextFs = tallScreen ? 15.0f : 13.5f;
        const std::string nextStr = "Next [Space / Click] v";
        const float nextW = MeasureUiTextW(assets, nextStr, nextFs);
        const float bounce = std::sin(ctx.ui.uiAnimTime * 6.0f) * 3.0f;
        DrawUiText(target, assets, nextStr,
                   dlgBox.position.x + dlgBox.size.x - nextW - 22.0f,
                   dlgBox.position.y + dlgBox.size.y - 28.0f + bounce,
                   nextFs, TextureStyleSpec::UI_MAHOGANY);
    }

    // Advance logic (Click, Space, Enter, or Auto-Advance — with 0.45s anti-double-tap grace!)
    bool wantAdvance = false;
    if (!ctx.input.uiConsumedClick && ctx.intro.lineTimer >= 0.45f &&
        (ctx.input.mouseLeftReleased ||
         ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) ||
         ctx.input.IsKeyPressed(sf::Keyboard::Key::E) ||
         ctx.input.enterPressed)) {
        wantAdvance = true;
    }

    if (fullyTyped && ctx.settings.autoAdvanceStory) {
        ctx.intro.autoWaitTimer += dt;
        if (ctx.intro.autoWaitTimer >= 5.5f) {
            wantAdvance = true;
        }
    }

    if (wantAdvance) {
        if (!fullyTyped) {
            ctx.intro.typewriterChars = fullLen;
            audio.PlayClick();
        } else {
            audio.PlayClick();
            ctx.intro.lineTimer = 0.0f;
            ctx.intro.typewriterChars = 0.0f;
            ctx.intro.autoWaitTimer = 0.0f;
            if (ctx.intro.lineIdx == 0) {
                ctx.intro.lineIdx = 1;
            } else {
                ctx.intro.beatIdx += 1;
                ctx.intro.lineIdx = 0;
                ctx.intro.beatTimer = 0.0f;
            }
        }
    }
}

} // namespace yit
