#include "ui.hpp"
#include "math_utils.hpp"
#include "render.hpp"
#include "save_system.hpp"
#include "sim.hpp"
#include "world.hpp"
#include <SFML/Graphics/Sprite.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace yit {

namespace {

void DrawDriftingPixelClouds(sf::RenderTarget& target, float sw, float timeSec) {
    struct CloudDef { float xOff; float y; float w; float h; float speed; };
    static constexpr CloudDef kClouds[5] = {
        {120.0f,  34.0f, 128.0f, 26.0f, 14.0f},
        {480.0f,  62.0f,  96.0f, 20.0f, 10.0f},
        {890.0f,  28.0f, 148.0f, 28.0f, 16.0f},
        {1340.0f, 54.0f, 112.0f, 22.0f, 12.0f},
        {1720.0f, 38.0f, 134.0f, 24.0f, 15.0f}
    };
    const float span = sw + 240.0f;
    for (const auto& c : kClouds) {
        const float cx = std::fmod(c.xOff + timeSec * c.speed, span) - 140.0f;
        DrawFilledRect(target, {{std::round(cx), c.y + 8.0f}, {c.w, c.h - 8.0f}}, {255, 250, 238, 135});
        DrawFilledRect(target, {{std::round(cx + 16.0f), c.y}, {c.w - 32.0f, c.h - 6.0f}}, {255, 252, 244, 150});
    }
}

void DrawStepperRow(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                    const AudioBank& audio, const sf::FloatRect& row, const std::string& label,
                    float& value01) {
    DrawUiText(target, assets, label, row.position.x, row.position.y + 9.0f, 16.0f, TextureStyleSpec::UI_INK);

    const float ctrlX = row.position.x + row.size.x - 252.0f;
    const sf::FloatRect minusBtn{{ctrlX, row.position.y + 2.0f}, {34.0f, 32.0f}};
    const sf::FloatRect barRect{{ctrlX + 42.0f, row.position.y + 9.0f}, {116.0f, 18.0f}};
    const sf::FloatRect plusBtn{{ctrlX + 166.0f, row.position.y + 2.0f}, {34.0f, 32.0f}};

    if (DrawHearthButton(target, ctx, assets, minusBtn, "-", true, false)) {
        value01 = std::max(0.0f, std::round((value01 - 0.10f) * 10.0f) / 10.0f);
        audio.PlayClick();
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
    }
    DrawHearthProgress(target, assets, barRect, value01, TextureStyleSpec::SCHEM_AMBER);
    if (DrawHearthButton(target, ctx, assets, plusBtn, "+", true, false)) {
        value01 = std::min(1.0f, std::round((value01 + 0.10f) * 10.0f) / 10.0f);
        audio.PlayClick();
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
    }
    DrawUiText(target, assets, fmt::format("{}%", static_cast<int>(std::round(value01 * 100.0f))),
               ctrlX + 208.0f, row.position.y + 9.0f, 15.0f, TextureStyleSpec::UI_MAHOGANY);
}

void DrawMiniPreviewStage(sf::RenderTarget& target, const GameContext& ctx, const AssetPack& assets,
                          const sf::FloatRect& stage, int charId, float animTime) {
    // Sky, distant horizon, stylized Datacenter facade trim & sunlit sidewalk floor
    DrawFilledRect(target, stage, {146, 206, 240, 255});
    const float floorY = stage.position.y + stage.size.y * 0.62f;

    // Drifting mini cloud inside stage
    const float clx = stage.position.x + 24.0f + std::fmod(animTime * 12.0f, std::max(60.0f, stage.size.x - 80.0f));
    DrawFilledRect(target, {{std::round(clx), stage.position.y + 18.0f}, {54.0f, 12.0f}}, {255, 252, 244, 210});
    DrawFilledRect(target, {{std::round(clx + 10.0f), stage.position.y + 12.0f}, {34.0f, 8.0f}}, {255, 252, 244, 225});

    // Stylized Datacenter facade wall rising behind the characters
    const sf::FloatRect wall{{stage.position.x + 16.0f, stage.position.y + 24.0f},
                             {stage.size.x - 32.0f, floorY - stage.position.y - 24.0f}};
    DrawFilledRect(target, wall, {66, 74, 92, 255});
    DrawFilledRect(target, {{wall.position.x, wall.position.y}, {wall.size.x, 8.0f}}, {136, 148, 168, 255});
    DrawFilledRect(target, {{wall.position.x + 10.0f, wall.position.y + 16.0f}, {wall.size.x - 20.0f, 24.0f}},
                   {30, 38, 52, 255});
    DrawRectOutline(target, {{wall.position.x + 10.0f, wall.position.y + 16.0f}, {wall.size.x - 20.0f, 24.0f}},
                    2.0f, TextureStyleSpec::SCHEM_TAB_CYAN);

    const std::string banner = ctx.profile.datacenterName.empty() ? "NEXUS LABS" : ctx.profile.datacenterName;
    const float bw = MeasureUiTextW(assets, banner, 13.0f);
    DrawUiText(target, assets, banner,
               wall.position.x + (wall.size.x - bw) * 0.5f,
               wall.position.y + 21.0f, 13.0f, TextureStyleSpec::SCHEM_TAB_CYAN);

    // Sidewalk ground strip + warm curb
    DrawFilledRect(target, {{stage.position.x, floorY}, {stage.size.x, stage.position.y + stage.size.y - floorY}},
                   {206, 210, 218, 255});
    DrawFilledRect(target, {{stage.position.x, floorY}, {stage.size.x, 3.0f}}, {148, 154, 166, 255});
    DrawFilledRect(target, {{stage.position.x, stage.position.y + stage.size.y - 10.0f}, {stage.size.x, 10.0f}},
                   {132, 138, 150, 255});

    // Supporting cast standing cheerfully beside your selected rookie (Kairosoft Grand Gourmet touch!)
    const float feetY = floorY + (stage.position.y + stage.size.y - floorY) * 0.62f;
    const int idleFrame = static_cast<int>(animTime * 2.2f) % 4;
    DrawCharacterPreviewSprite(target, assets.npcBoss,
                               {stage.position.x + stage.size.x * 0.22f, feetY - 4.0f},
                               FacingDir::EAST, idleFrame, 2.0f);
    DrawCharacterPreviewSprite(target, assets.npcFamilyIdle,
                               {stage.position.x + stage.size.x * 0.78f, feetY - 4.0f},
                               FacingDir::WEST, (idleFrame + 2) % 4, 2.0f);

    // Selected Technician front-and-center cycling cleanly: Idle South -> Walk East -> Idle South -> Walk West
    const int phase = static_cast<int>(animTime * 0.45f) % 4;
    const bool walking = (phase == 1 || phase == 3);
    const FacingDir dir = (phase == 1) ? FacingDir::EAST
                        : (phase == 3 ? FacingDir::WEST : FacingDir::SOUTH);
    const int animF = walking ? (static_cast<int>(animTime * 7.5f) % 4) : (static_cast<int>(animTime * 2.5f) % 4);
    const float walkOsc = walking ? std::sin(animTime * 3.0f) * 8.0f : 0.0f;

    const int cid = std::clamp(charId, 0, 5);
    const sf::Texture& sheet = walking
                             ? assets.playerWalkVariants[static_cast<size_t>(cid)]
                             : assets.playerIdleVariants[static_cast<size_t>(cid)];
    DrawCharacterPreviewSprite(target, sheet,
                               {stage.position.x + stage.size.x * 0.50f + walkOsc, feetY + 6.0f},
                               dir, animF, 2.35f);

    // Subtle crisp dark outline around stage viewport
    DrawRectOutline(target, stage, 3.0f, TextureStyleSpec::UI_MAHOGANY);
    DrawRectOutline(target, {{stage.position.x + 2.0f, stage.position.y + 2.0f},
                             {stage.size.x - 4.0f, stage.size.y - 4.0f}},
                    1.0f, TextureStyleSpec::UI_AMBER_BTN);
}

} // namespace

void StartFreshGameAndIntro(GameContext& ctx, const AudioBank& audio, bool skipIntro) {
    if (ctx.profile.playerName.empty()) {
        ctx.profile.playerName = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))].defaultName;
    }
    if (ctx.profile.datacenterName.empty()) {
        ctx.profile.datacenterName = "NEXUS LABS";
    }

    InitWorld(ctx.world, ctx.tech);
    InitTraffic(ctx.world);
    InitServerSim(ctx.server);
    InitLifeSim(ctx.tech, ctx.economy);
    ApplyCharacterStartingPerk(ctx);

    ctx.ui.activeModal = ActiveModal::NONE;
    ctx.ui.activeTextField = -1;
    ctx.transition = TransitionState{};

    if (skipIntro) {
        ctx.world.activeScene = SceneId::EXTERIOR_CITY;
        ctx.tech.pos = {19.5f * TextureStyleSpec::TILE_SIZE, 22.4f * TextureStyleSpec::TILE_SIZE};
        ctx.tech.facing = FacingDir::NORTH;
        ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
        ctx.appScreen = AppScreen::PLAYING;
        ctx.ui.toastText = fmt::format("Welcome to {}, {}! Enter Datacenter [E] to start.",
                                       ctx.profile.datacenterName, ctx.profile.playerName);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
        ctx.ui.toastTimer = 5.0f;
    } else {
        InitIntroStory(ctx);
        ctx.appScreen = AppScreen::INTRO_STORY;
        audio.PlayClick();
    }
}

void RenderSettingsModal(sf::RenderTarget& target, sf::RenderWindow& window, GameContext& ctx,
                         const AssetPack& assets, const AudioBank& audio) {
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const float tPop = EaseOutBack(ctx.ui.modalAnimTimer);
    const uint8_t dimA = static_cast<uint8_t>(std::clamp(178.0f * EaseOutCubic(ctx.ui.modalAnimTimer), 0.0f, 178.0f));
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {14, 10, 18, dimA});

    const float w = std::min(sw - 36.0f, 540.0f);
    const float h = std::min(sh - 36.0f, 446.0f);
    const float popOffY = (1.0f - tPop) * 24.0f;
    const sf::FloatRect box{{std::round((sw - w) * 0.5f), std::round((sh - h) * 0.5f + popOffY)}, {w, h}};
    DrawNineSlice(target, assets.uiPanelFrame, box, 12.0f, 12.0f, 12.0f, 12.0f);

    const sf::FloatRect plate{{box.position.x + 18.0f, box.position.y - 12.0f}, {180.0f, 30.0f}};
    DrawNineSlice(target, assets.uiNameplate, plate, 6.0f, 4.0f, 6.0f, 4.0f);
    DrawUiText(target, assets, "Settings", plate.position.x + 16.0f, plate.position.y + 6.0f, 17.0f, sf::Color::White);

    const sf::FloatRect closeBtn{{box.position.x + box.size.x - 86.0f, box.position.y + 12.0f}, {70.0f, 28.0f}};
    if (DrawHearthButton(target, ctx, assets, closeBtn, "Done", true, false)) {
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        ctx.ui.activeModal = ActiveModal::NONE;
        audio.PlayClick();
    }

    const float x0 = box.position.x + 26.0f;
    const float rw = box.size.x - 52.0f;
    float y = box.position.y + 62.0f;

    DrawStepperRow(target, ctx, assets, audio, {{x0, y}, {rw, 38.0f}}, "Music Volume", ctx.settings.bgmVolume);
    y += 54.0f;
    DrawStepperRow(target, ctx, assets, audio, {{x0, y}, {rw, 38.0f}}, "SFX Volume", ctx.settings.sfxVolume);
    y += 58.0f;

    // Display Mode Toggle
    DrawUiText(target, assets, "Display Mode", x0, y + 9.0f, 16.0f, TextureStyleSpec::UI_INK);
    const sf::FloatRect fsBtn{{x0 + rw - 196.0f, y + 2.0f}, {196.0f, 34.0f}};
    if (DrawHearthButton(target, ctx, assets, fsBtn,
                         ctx.borderlessFullscreen ? "Borderless Fullscreen" : "Windowed Mode",
                         true, ctx.borderlessFullscreen)) {
        ToggleFullscreenMode(ctx, window, assets);
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }
    y += 52.0f;

    // Story Auto-Advance Toggle
    DrawUiText(target, assets, "Intro Story Auto-Play", x0, y + 9.0f, 16.0f, TextureStyleSpec::UI_INK);
    const sf::FloatRect autoBtn{{x0 + rw - 196.0f, y + 2.0f}, {196.0f, 34.0f}};
    if (DrawHearthButton(target, ctx, assets, autoBtn,
                         ctx.settings.autoAdvanceStory ? "AUTO: ON" : "AUTO: OFF",
                         true, ctx.settings.autoAdvanceStory)) {
        ctx.settings.autoAdvanceStory = !ctx.settings.autoAdvanceStory;
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }
    y += 52.0f;

    // Tutorial Story Chats Toggle
    DrawUiText(target, assets, "Tutorial Story Chats", x0, y + 9.0f, 16.0f, TextureStyleSpec::UI_INK);
    const sf::FloatRect tutBtn{{x0 + rw - 196.0f, y + 2.0f}, {196.0f, 34.0f}};
    if (DrawHearthButton(target, ctx, assets, tutBtn,
                         ctx.settings.tutorialChatsEnabled ? "TUTORIALS: ON" : "TUTORIALS: OFF",
                         true, ctx.settings.tutorialChatsEnabled)) {
        ctx.settings.tutorialChatsEnabled = !ctx.settings.tutorialChatsEnabled;
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }
    y += 52.0f;

    // Pause & Wait on Story Cards Toggle
    DrawUiText(target, assets, "Story Card Manual Pace", x0, y + 9.0f, 16.0f, TextureStyleSpec::UI_INK);
    const sf::FloatRect waitBtn{{x0 + rw - 196.0f, y + 2.0f}, {196.0f, 34.0f}};
    if (DrawHearthButton(target, ctx, assets, waitBtn,
                         ctx.settings.storyWaitForConfirm ? "WAIT [SPACE]: ON" : "AUTO-HIDE: ON",
                         true, ctx.settings.storyWaitForConfirm)) {
        ctx.settings.storyWaitForConfirm = !ctx.settings.storyWaitForConfirm;
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }
}

void UpdateAndRenderTitleMenu(sf::RenderTarget& target, sf::RenderWindow& window, GameContext& ctx,
                              const AssetPack& assets, const AudioBank& audio, float dt) {
    ctx.ui.uiAnimTime += dt;
    ctx.titleCamPhase += dt;
    if (ctx.ui.activeModal != ctx.ui.prevRenderedModal) {
        ctx.ui.prevRenderedModal = ctx.ui.activeModal;
        ctx.ui.modalAnimTimer = 0.0f;
    }
    ctx.ui.modalAnimTimer = std::min(1.0f, ctx.ui.modalAnimTimer + dt * 5.0f);

    // Live animated exterior city diorama camera gently sweeping past SE Grand Fountain Park & Koi Pond!
    const SceneId savedScene = ctx.world.activeScene;
    ctx.world.activeScene = SceneId::EXTERIOR_CITY;
    const float panX = 62.5f * 32.0f + std::sin(ctx.titleCamPhase * 0.20f) * 160.0f;
    const float panY = 47.5f * 32.0f + std::cos(ctx.titleCamPhase * 0.14f) * 32.0f;
    UpdateDioramaCamera(ctx, window, {panX, panY}, 1.65f);

    RenderWorldScene(target, ctx, assets);
    ctx.world.activeScene = savedScene;

    target.setView(ctx.uiView);
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);

    // Subtle sunlit top atmosphere band + drifting pixel clouds + warm bottom vignette
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, 96.0f}}, {64, 144, 212, 74});
    DrawDriftingPixelClouds(target, sw, ctx.ui.uiAnimTime);
    DrawFilledRect(target, {{0.0f, sh - 84.0f}, {sw, 84.0f}}, {18, 14, 24, 96});

    // Centered floating pixel-art Title Signboard Logo ("YOU'RE IT! 2.0")
    const float logoScale = std::clamp(sw / 920.0f, 1.35f, 2.0f);
    const float logoW = 360.0f * logoScale;
    const float logoH = 120.0f * logoScale;
    const float logoBob = std::sin(ctx.ui.uiAnimTime * 2.1f) * 4.0f;
    const float logoX = std::round((sw - logoW) * 0.5f);
    const float logoY = std::round(std::max(34.0f, sh * 0.11f) + logoBob);
    if (HasTexture(assets.uiTitleLogo)) {
        sf::Sprite logoSp(assets.uiTitleLogo);
        logoSp.setPosition({logoX, logoY});
        logoSp.setScale({logoScale, logoScale});
        target.draw(logoSp);
    }

    // Minimalist Centered Hearth Menu Card
    const bool hasSave = ctx.saveSummary.exists;
    const float cardW = hasSave ? 372.0f : 316.0f;
    const float cardH = hasSave ? 316.0f : 236.0f;
    const float cardX = std::round((sw - cardW) * 0.5f);
    const float cardY = std::round(std::min(sh - cardH - 58.0f, logoY + logoH + 28.0f));
    const sf::FloatRect card{{cardX, cardY}, {cardW, cardH}};

    DrawFilledRect(target, {{cardX + 5.0f, cardY + 6.0f}, {cardW, cardH}}, {18, 12, 24, 118});
    DrawNineSlice(target, assets.uiPanelFrame, card, 12.0f, 12.0f, 12.0f, 12.0f);

    const bool modalOpen = (ctx.ui.activeModal == ActiveModal::SETTINGS_MENU);
    float by = cardY + 22.0f;
    const float bx = cardX + 24.0f;
    const float bw = cardW - 48.0f;

    if (hasSave) {
        // Compact saved-shift identity strip above Continue button
        const sf::FloatRect saveStrip{{bx, by}, {bw, 56.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, saveStrip, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawPortraitBust(target, assets, ctx.saveSummary.characterId, ctx.saveSummary.characterId, 0,
                         {{saveStrip.position.x + 8.0f, saveStrip.position.y + 6.0f}, {44.0f, 44.0f}}, true);
        DrawUiText(target, assets,
                   fmt::format("{} - {}", ctx.saveSummary.playerName, ctx.saveSummary.datacenterName),
                   saveStrip.position.x + 60.0f, saveStrip.position.y + 10.0f, 14.5f, {255, 246, 228, 255});
        DrawUiText(target, assets,
                   fmt::format("Day {} [{}] | ${:.0f} Corp | ${:.0f} Pers",
                               ctx.saveSummary.dayNumber,
                               GetDifficultySpec(ctx.saveSummary.difficulty).badge,
                               ctx.saveSummary.companyMoney, ctx.saveSummary.personalMoney),
                   saveStrip.position.x + 60.0f, saveStrip.position.y + 30.0f, 12.0f, {238, 208, 170, 255});
        by += 66.0f;

        if (!modalOpen && DrawHearthButton(target, ctx, assets, {{bx, by}, {bw, 46.0f}}, "Continue Shift", true, true)) {
            if (LoadGameFromDisk(ctx)) {
                ctx.ui.toastText = fmt::format("Welcome back, {}! Shift resumed at {}.",
                                               ctx.profile.playerName, ctx.profile.datacenterName);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
                ctx.ui.toastTimer = 4.0f;
                RequestAppScreenTransition(ctx, AppScreen::PLAYING, false, false);
                audio.PlayCoin();
                return;
            }
        }
        by += 56.0f;
    }

    if (!modalOpen && DrawHearthButton(target, ctx, assets, {{bx, by}, {bw, 46.0f}}, "New Game", true, !hasSave)) {
        const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))];
        if (ctx.profile.playerName.empty()) ctx.profile.playerName = arch.defaultName;
        if (ctx.profile.datacenterName.empty()) ctx.profile.datacenterName = "NEXUS LABS";
        ctx.ui.activeTextField = -1;
        RequestAppScreenTransition(ctx, AppScreen::CHAR_SELECT, false, false);
        audio.PlayClick();
        return;
    }
    by += 56.0f;

    if (!modalOpen && DrawHearthButton(target, ctx, assets, {{bx, by}, {bw, 42.0f}}, "Settings", true, false)) {
        ctx.ui.activeModal = ActiveModal::SETTINGS_MENU;
        ctx.ui.modalAnimTimer = 0.0f;
        audio.PlayModalWhoosh(true);
    }
    by += 52.0f;

    if (!modalOpen && DrawHearthButton(target, ctx, assets, {{bx, by}, {bw, 40.0f}}, "Quit", true, false)) {
        ctx.quitRequested = true;
        audio.PlayClick();
    }

    // Keyboard shortcut on Title Menu (Enter starts default action)
    if (!modalOpen && ctx.input.enterPressed) {
        if (hasSave && LoadGameFromDisk(ctx)) {
            RequestAppScreenTransition(ctx, AppScreen::PLAYING, false, false);
            audio.PlayCoin();
            return;
        }
        RequestAppScreenTransition(ctx, AppScreen::CHAR_SELECT, false, false);
        audio.PlayClick();
        return;
    }

    // Clean footer bar
    const std::string foot = "Click or Press [Enter] to Play";
    const float fw = MeasureUiTextW(assets, foot, 14.0f);
    DrawUiText(target, assets, foot, (sw - fw) * 0.5f, sh - 34.0f, 14.0f, {251, 236, 203, 235});
    DrawUiText(target, assets, "v3.1", sw - 52.0f, sh - 32.0f, 13.0f, {220, 210, 194, 210});

    if (ctx.ui.activeModal == ActiveModal::SETTINGS_MENU) {
        RenderSettingsModal(target, window, ctx, assets, audio);
    }
}

void UpdateAndRenderCharSelect(sf::RenderTarget& target, GameContext& ctx,
                               const AssetPack& assets, const AudioBank& audio, float dt) {
    ctx.ui.uiAnimTime += dt;
    ctx.ui.modalAnimTimer = std::min(1.0f, ctx.ui.modalAnimTimer + dt * 4.5f);
    ctx.ui.tabAnimTimer = std::min(1.0f, ctx.ui.tabAnimTimer + dt * 6.5f);
    static float sCelebrateTimer = 0.0f;
    sCelebrateTimer = std::max(0.0f, sCelebrateTimer - dt);

    target.setView(ctx.uiView);
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);

    DrawCheckerboardBackdrop(target, sw, sh, ctx.ui.uiAnimTime);

    const float panelW = std::min(sw - 48.0f, 880.0f);
    const float panelH = std::min(sh - 32.0f, 678.0f);
    const float entryOffY = (1.0f - EaseOutBack(ctx.ui.modalAnimTimer)) * 22.0f;
    const sf::FloatRect panel{{std::round((sw - panelW) * 0.5f), std::round((sh - panelH) * 0.5f + entryOffY)},
                              {panelW, panelH}};

    DrawFilledRect(target, {{panel.position.x + 6.0f, panel.position.y + 7.0f}, panel.size}, {43, 26, 36, 85});
    DrawNineSlice(target, assets.uiPanelFrame, panel, 12.0f, 12.0f, 12.0f, 12.0f);

    // Top-left Hearth Nameplate + top-right Look counter pill
    const sf::FloatRect plate{{panel.position.x + 22.0f, panel.position.y - 14.0f}, {296.0f, 32.0f}};
    DrawNineSlice(target, assets.uiNameplate, plate, 6.0f, 4.0f, 6.0f, 4.0f);
    DrawUiText(target, assets, "Technician Registration", plate.position.x + 16.0f, plate.position.y + 7.0f,
               17.5f, sf::Color::White);

    const auto& archetypes = GetCharacterArchetypes();
    auto selectCharacter = [&](int newId) {
        const int prevId = std::clamp(ctx.profile.characterId, 0, 5);
        const int nextId = ((newId % 6) + 6) % 6;
        // If player hasn't typed a custom name yet (still matches previous archetype default), update automatically
        if (ctx.profile.playerName.empty() || ctx.profile.playerName == archetypes[static_cast<size_t>(prevId)].defaultName) {
            ctx.profile.playerName = archetypes[static_cast<size_t>(nextId)].defaultName;
        }
        ctx.profile.characterId = nextId;
        TriggerTabTransition(ctx.ui, newId, prevId);
        sCelebrateTimer = 0.75f;
        audio.PlaySwitchChar();
    };

    // Keyboard Left/Right stepping when not typing in a text box
    if (ctx.ui.activeTextField == -1) {
        if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Left) || ctx.input.IsKeyPressed(sf::Keyboard::Key::A)) {
            selectCharacter(ctx.profile.characterId - 1);
        } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Right) || ctx.input.IsKeyPressed(sf::Keyboard::Key::D)) {
            selectCharacter(ctx.profile.characterId + 1);
        } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape)) {
            RequestAppScreenTransition(ctx, AppScreen::TITLE_MENU, false, false);
            audio.PlayClick();
            return;
        }
    }

    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    const auto& cur = archetypes[static_cast<size_t>(cid)];

    const std::string lookBadge = fmt::format("LOOK  {} / 6", cid + 1);
    const float lbw = MeasureUiTextW(assets, lookBadge, 14.0f) + 26.0f;
    const sf::FloatRect lookPill{{panel.position.x + panel.size.x - lbw - 22.0f, panel.position.y + 14.0f},
                                 {lbw, 28.0f}};
    DrawFilledRect(target, lookPill, TextureStyleSpec::UI_MAHOGANY);
    DrawRectOutline(target, lookPill, 2.0f, TextureStyleSpec::UI_AMBER_BTN);
    DrawUiText(target, assets, lookBadge, lookPill.position.x + 13.0f, lookPill.position.y + 6.0f,
               14.0f, TextureStyleSpec::UI_PARCHMENT);

    // -------------------------------------------------------------------------
    // ROW 1: LIVE ANIMATED STAGE (LEFT) + ARCHETYPE DOSSIER & PORTRAIT (RIGHT)
    // -------------------------------------------------------------------------
    const float bodyX = panel.position.x + 26.0f;
    const float bodyW = panel.size.x - 52.0f;
    const float row1Y = panel.position.y + 54.0f;
    const float row1H = 228.0f;

    const float arrowW = 44.0f;
    const float stageW = std::round(bodyW * 0.56f) - arrowW * 2.0f - 16.0f;
    const sf::FloatRect leftArrow{{bodyX, row1Y + (row1H - 56.0f) * 0.5f}, {arrowW, 56.0f}};
    const sf::FloatRect stageRect{{bodyX + arrowW + 8.0f, row1Y}, {stageW, row1H}};
    const sf::FloatRect rightArrow{{stageRect.position.x + stageRect.size.x + 8.0f, leftArrow.position.y},
                                   {arrowW, 56.0f}};

    if (DrawHearthButton(target, ctx, assets, leftArrow, "<", true, false)) {
        selectCharacter(cid - 1);
    }
    DrawMiniPreviewStage(target, ctx, assets, stageRect, cid, ctx.ui.uiAnimTime);
    if (DrawHearthButton(target, ctx, assets, rightArrow, ">", true, false)) {
        selectCharacter(cid + 1);
    }

    // Right Dossier Card (Portrait Bust + Role + Flavor Perk with smooth directional slide!)
    const float dossierSlideX = (1.0f - EaseOutCubic(ctx.ui.tabAnimTimer)) * 18.0f * static_cast<float>(ctx.ui.tabSlideDir);
    const float cardX = rightArrow.position.x + arrowW + 18.0f + dossierSlideX;
    const float cardW = (bodyX + bodyW) - (rightArrow.position.x + arrowW + 18.0f);
    const sf::FloatRect dossier{{cardX, row1Y}, {cardW, row1H}};
    DrawNineSlice(target, assets.uiSlotNormal, dossier, 6.0f, 6.0f, 6.0f, 6.0f);

    const int expr = (sCelebrateTimer > 0.05f) ? 1 : 0;
    const sf::FloatRect bustRect{{dossier.position.x + 16.0f, dossier.position.y + 16.0f}, {108.0f, 108.0f}};
    DrawPortraitBust(target, assets, cid, cid, expr, bustRect, true);

    const float infoX = bustRect.position.x + bustRect.size.x + 14.0f;
    DrawUiText(target, assets, cur.defaultName, infoX, dossier.position.y + 22.0f, 22.0f, {255, 246, 228, 255});
    DrawUiText(target, assets, cur.title, infoX, dossier.position.y + 52.0f, 15.0f, {238, 208, 170, 255});

    // Starter Perk Pill
    const float pw = MeasureUiTextW(assets, cur.perkTag, 13.5f) + 20.0f;
    const sf::FloatRect perkPill{{infoX, dossier.position.y + 82.0f}, {std::min(cardW - 144.0f, pw), 26.0f}};
    DrawFilledRect(target, perkPill, {22, 34, 42, 236});
    DrawRectOutline(target, perkPill, 1.5f, TextureStyleSpec::SCHEM_GREEN);
    DrawUiText(target, assets, cur.perkTag, perkPill.position.x + 10.0f, perkPill.position.y + 5.0f,
               13.5f, TextureStyleSpec::SCHEM_GREEN);

    // Clean word-wrapped flavor note below bust
    const sf::FloatRect flavBox{{dossier.position.x + 16.0f, dossier.position.y + 136.0f}, {cardW - 32.0f, 76.0f}};
    DrawFilledRect(target, flavBox, {36, 24, 34, 150});
    DrawRectOutline(target, flavBox, 1.0f, TextureStyleSpec::UI_CARAMEL);
    DrawUiText(target, assets, "STARTER SPECIALTY", flavBox.position.x + 10.0f, flavBox.position.y + 9.0f,
               12.0f, TextureStyleSpec::UI_AMBER_BTN);
    {
        const std::string flav = cur.flavor;
        const float maxW = flavBox.size.x - 20.0f;
        float fy = flavBox.position.y + 29.0f;
        std::string curLine;
        size_t pos = 0;
        while (pos < flav.size()) {
            size_t sp = flav.find(' ', pos);
            if (sp == std::string::npos) sp = flav.size();
            const std::string w = flav.substr(pos, sp - pos);
            const std::string cand = curLine.empty() ? w : (curLine + " " + w);
            if (!curLine.empty() && MeasureUiTextW(assets, cand, 13.0f) > maxW) {
                DrawUiText(target, assets, curLine, flavBox.position.x + 10.0f, fy, 13.0f, {251, 236, 203, 255});
                fy += 19.0f;
                curLine = w;
            } else {
                curLine = cand;
            }
            pos = (sp < flav.size()) ? (sp + 1) : sp;
        }
        if (!curLine.empty()) {
            DrawUiText(target, assets, curLine, flavBox.position.x + 10.0f, fy, 13.0f, {251, 236, 203, 255});
        }
    }

    // -------------------------------------------------------------------------
    // ROW 2: QUICK-PICK 6-PORTRAIT THUMBNAIL STRIP
    // -------------------------------------------------------------------------
    const float stripY = row1Y + row1H + 18.0f;
    const float gap = 12.0f;
    const float slotW = std::floor((bodyW - gap * 5.0f) / 6.0f);
    const float slotH = 96.0f;
    for (int i = 0; i < 6; ++i) {
        const sf::FloatRect sr{{bodyX + static_cast<float>(i) * (slotW + gap), stripY}, {slotW, slotH}};
        const bool isSel = (i == cid);
        const bool isHov = math::RectContains(sr, ctx.input.mouseScreenPos);
        const sf::Texture& bgTex = isSel ? assets.uiSlotSelected : (isHov ? assets.uiSlotHover : assets.uiSlotNormal);
        DrawNineSlice(target, bgTex, sr, 6.0f, 6.0f, 6.0f, 6.0f);

        const float pb = 60.0f;
        DrawPortraitBust(target, assets, i, i, isSel ? expr : 0,
                         {{sr.position.x + (slotW - pb) * 0.5f, sr.position.y + 6.0f}, {pb, pb}}, false);
        const std::string lbl = archetypes[static_cast<size_t>(i)].defaultName;
        const float lw = MeasureUiTextW(assets, lbl, 13.0f);
        DrawUiText(target, assets, lbl, sr.position.x + (slotW - lw) * 0.5f, sr.position.y + 72.0f, 13.0f,
                   isSel ? TextureStyleSpec::UI_INK : sf::Color{251, 236, 203, 255});

        if (isHov && ctx.input.mouseLeftReleased) {
            ctx.input.uiConsumedClick = true;
            ctx.ui.activeTextField = -1;
            selectCharacter(i);
        }
    }

    // -------------------------------------------------------------------------
    // ROW 3: TECHNICIAN NAME & DATACENTER NAME TEXT INPUTS
    // -------------------------------------------------------------------------
    const float inputY = stripY + slotH + 14.0f;
    const float fieldW = (bodyW - 22.0f) * 0.5f;

    DrawUiText(target, assets, "Technician Name", bodyX, inputY, 14.0f, TextureStyleSpec::UI_INK);
    DrawPixelTextInput(target, ctx, assets, audio,
                       {{bodyX, inputY + 20.0f}, {fieldW, 38.0f}},
                       ctx.profile.playerName, 16, 0, "Enter name...");

    const float dcX = bodyX + fieldW + 22.0f;
    DrawUiText(target, assets, "Datacenter Name", dcX, inputY, 14.0f, TextureStyleSpec::UI_INK);
    DrawPixelTextInput(target, ctx, assets, audio,
                       {{dcX, inputY + 20.0f}, {fieldW, 38.0f}},
                       ctx.profile.datacenterName, 20, 1, "NEXUS LABS");

    // -------------------------------------------------------------------------
    // ROW 4: DIFFICULTY SELECTOR (Junior / Mid / Senior - Locked per Playthrough)
    // -------------------------------------------------------------------------
    const float diffY = inputY + 70.0f;
    const DifficultySpec& curDiff = GetDifficultySpec(ctx.profile.difficulty);
    DrawUiText(target, assets, "Difficulty", bodyX, diffY, 14.0f, TextureStyleSpec::UI_INK);
    const std::string diffSummary = fmt::format(
        "Start ${:.0f}/${:.0f}  |  {:.0f}% Billing  |  {:.0f}% Upgrades  |  ${:.0f} Rent",
        curDiff.startCompany, curDiff.startPersonal,
        curDiff.billingMult * 100.0f, curDiff.upgradeCostMult * 100.0f, curDiff.rentAmount);
    const float dsW = MeasureUiTextW(assets, diffSummary, 12.5f);
    DrawUiText(target, assets, diffSummary, bodyX + bodyW - dsW, diffY + 1.0f, 12.5f, TextureStyleSpec::UI_MAHOGANY);

    const float dBtnGap = 12.0f;
    const float dBtnW = std::floor((bodyW - dBtnGap * 2.0f) / 3.0f);
    static constexpr DifficultyLevel kDiffs[3] = {
        DifficultyLevel::JUNIOR, DifficultyLevel::MID, DifficultyLevel::SENIOR
    };
    static constexpr const char* kDiffLabels[3] = {
        "Junior (Relaxed)", "Mid (Balanced)", "Senior (Hardcore)"
    };
    for (int di = 0; di < 3; ++di) {
        const sf::FloatRect db{{bodyX + static_cast<float>(di) * (dBtnW + dBtnGap), diffY + 21.0f}, {dBtnW, 36.0f}};
        const bool isSel = (ctx.profile.difficulty == kDiffs[di]);
        if (DrawHearthButton(target, ctx, assets, db, kDiffLabels[di], true, isSel)) {
            ctx.profile.difficulty = kDiffs[di];
            ctx.ui.activeTextField = -1;
            audio.PlayClick();
        }
    }

    // Clicking empty card space unfocuses text inputs
    if (ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick) {
        ctx.ui.activeTextField = -1;
    }

    // -------------------------------------------------------------------------
    // ROW 5: ACTION FOOTER ([Randomize]   ...   [Back] [Start Shift ->])
    // -------------------------------------------------------------------------
    const float footY = panel.position.y + panel.size.y - 56.0f;
    if (DrawHearthButton(target, ctx, assets, {{bodyX, footY}, {154.0f, 42.0f}}, "Randomize", true, false)) {
        static std::mt19937 rng{0x42C0FFEEu};
        static constexpr const char* kDcNames[6] = {
            "NEXUS LABS", "HYPERNODE HQ", "PIXELCLOUD", "VECTOR CORE", "SPARK STACK", "LUMINA AI"
        };
        std::uniform_int_distribution<int> dChar(0, 5);
        int pick = dChar(rng);
        if (pick == cid) pick = (pick + 1) % 6;
        ctx.profile.characterId = pick;
        ctx.profile.playerName = archetypes[static_cast<size_t>(pick)].defaultName;
        ctx.profile.datacenterName = kDcNames[dChar(rng)];
        ctx.ui.activeTextField = -1;
        sCelebrateTimer = 0.85f;
        audio.PlaySwitchChar();
    }

    if (DrawHearthButton(target, ctx, assets, {{bodyX + bodyW - 354.0f, footY}, {120.0f, 42.0f}}, "Back", true, false)) {
        ctx.ui.activeTextField = -1;
        RequestAppScreenTransition(ctx, AppScreen::TITLE_MENU, false, false);
        audio.PlayClick();
        return;
    }

    if (DrawHearthButton(target, ctx, assets, {{bodyX + bodyW - 222.0f, footY}, {222.0f, 42.0f}}, "Start Shift ->", true, true)) {
        RequestAppScreenTransition(ctx, AppScreen::INTRO_STORY, true, false);
        audio.PlayClick();
        return;
    }
}

} // namespace yit
