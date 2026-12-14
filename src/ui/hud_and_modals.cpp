#include "ui.hpp"
#include "campaign.hpp"
#include "math_utils.hpp"
#include "minigames.hpp"
#include "progression.hpp"
#include "render.hpp"
#include "save_system.hpp"
#include "sim.hpp"
#include "world.hpp"
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

namespace yit {

namespace {

constexpr sf::Color kCardTitle = {255, 246, 228, 255};
constexpr sf::Color kCardDesc  = {238, 208, 170, 255};
constexpr sf::Color kCardGain  = {144, 242, 168, 255};

void DrawWrappedUiLines(sf::RenderTarget& target, const AssetPack& assets, const std::string& text,
                        float x, float y, float maxW, float fontSize, float lineStep, int maxLines, sf::Color col);

// Map InventoryItemKind to bespoke cozy 48x48 pixel art in assets/textures/ui/food_items.png (6x3 grid)
int FoodIconForInventoryKind(InventoryItemKind kind) {
    switch (kind) {
        case InventoryItemKind::WATER_BOTTLE:     return 0;
        case InventoryItemKind::CHIPS_BAG:        return 1;
        case InventoryItemKind::ENERGY_DRINK:     return 2;
        case InventoryItemKind::BENTO_BOX:        return 3;
        case InventoryItemKind::ICED_ESPRESSO:    return 4;
        case InventoryItemKind::MATCHA_LATTE:     return 5;
        case InventoryItemKind::CROISSANT:        return 6;
        case InventoryItemKind::TRAIL_MIX:        return 7;
        case InventoryItemKind::HOME_STIR_FRY:    return 8;
        case InventoryItemKind::TAKEOUT_RAMEN:    return 9;
        case InventoryItemKind::CAT_TREATS:       return 10;
        case InventoryItemKind::PORTABLE_AIR_CAN: return 12;
        case InventoryItemKind::POCKET_FUSE:      return 13;
        case InventoryItemKind::POCKET_PASTE:     return 14;
        default:                                  return 11;
    }
}

// ui_icons.png is 8 cols x 2 rows of icons (indices 0..15)
void DrawUiIcon(sf::RenderTarget& target, const AssetPack& assets, int iconIdx,
                float x, float y, float size = 20.0f) {
    if (!HasTexture(assets.uiIcons) || iconIdx < 0 || iconIdx >= 16) return;
    const sf::Vector2u sz = assets.uiIcons.getSize();
    const int cellW = static_cast<int>(sz.x / 8u);
    const int cellH = static_cast<int>(sz.y / 2u);
    if (cellW <= 0 || cellH <= 0) return;
    const int col = iconIdx % 8;
    const int row = iconIdx / 8;
    sf::Sprite sp(assets.uiIcons, {{col * cellW, row * cellH}, {cellW, cellH}});
    sp.setPosition({std::round(x), std::round(y)});
    sp.setScale({size / static_cast<float>(cellW), size / static_cast<float>(cellH)});
    target.draw(sp);
}

// status_icons.png is 6 cols x 1 row of 32x32 icons (0=Sun, 1=Sunset, 2=Moon, 3=Rain, 4=Heat, 5=SprintBolt)
void DrawStatusIcon(sf::RenderTarget& target, const AssetPack& assets, int iconIdx,
                    float x, float y, float size = 18.0f) {
    if (!HasTexture(assets.uiStatusIcons) || iconIdx < 0 || iconIdx >= 6) return;
    sf::Sprite sp(assets.uiStatusIcons, {{iconIdx * 32, 0}, {32, 32}});
    sp.setPosition({std::round(x), std::round(y)});
    sp.setScale({size / 32.0f, size / 32.0f});
    target.draw(sp);
}

std::string FormatGameClock(float tod01) {
    const int totalMins = static_cast<int>(std::fmod(std::max(0.0f, tod01), 1.0f) * 24.0f * 60.0f);
    const int hr24 = (totalMins / 60) % 24;
    const int mins = (totalMins % 60 / 5) * 5; // Smooth 5-minute clock cadence
    const int hr12 = (hr24 % 12 == 0) ? 12 : (hr24 % 12);
    return fmt::format("{}:{:02d} {}", hr12, mins, hr24 >= 12 ? "PM" : "AM");
}

const char* GetDayPhaseLabel(float tod01) {
    const float t = std::fmod(std::max(0.0f, tod01), 1.0f);
    if (t >= 0.21f && t < 0.31f) return "DAWN";
    if (t >= 0.31f && t < 0.48f) return "MORNING";
    if (t >= 0.48f && t < 0.62f) return "MIDDAY";
    if (t >= 0.62f && t < 0.72f) return "AFTERNOON";
    if (t >= 0.72f && t < 0.835f) return "DUSK";
    return "NIGHT";
}

struct EffectBadge {
    const char* text;
    sf::Color accent;
};

void DrawEffectBadges(sf::RenderTarget& target, const AssetPack& assets, float x, float y,
                      std::initializer_list<EffectBadge> badges) {
    float cx = x;
    for (const auto& b : badges) {
        if (!b.text || b.text[0] == '\0') continue;
        const float tw = MeasureUiTextW(assets, b.text, 12.0f);
        const sf::FloatRect pill{{std::round(cx), std::round(y)}, {tw + 14.0f, 20.0f}};
        DrawFilledRect(target, pill, {28, 22, 34, 228});
        DrawRectOutline(target, pill, 1.0f, b.accent);
        DrawUiText(target, assets, b.text, pill.position.x + 7.0f, pill.position.y + 4.0f, 12.0f, b.accent);
        cx += pill.size.x + 8.0f;
    }
}

void DrawCurrencyBadge(sf::RenderTarget& target, const AssetPack& assets, float x, float y,
                       bool isCorp, double amount) {
    const std::string txt = isCorp ? fmt::format("${:.2f} CORP", amount)
                                   : fmt::format("${:.2f} PERS", amount);
    const float tw = MeasureUiTextW(assets, txt, 14.0f);
    const sf::FloatRect r{{std::round(x), std::round(y)}, {tw + 38.0f, 26.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, r, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiIcon(target, assets, isCorp ? 0 : 1, r.position.x + 6.0f, r.position.y + 4.0f, 18.0f);
    DrawUiText(target, assets, txt, r.position.x + 28.0f, r.position.y + 6.0f, 14.0f,
               isCorp ? sf::Color{134, 244, 162, 255} : sf::Color{255, 214, 118, 255});
}

bool DrawHearthTab(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                   const sf::FloatRect& bounds, const std::string& label, bool selected) {
    const bool interactive = !ctx.ui.blockModalInputThisFrame;
    const bool hover = interactive && math::RectContains(bounds, ctx.input.mouseScreenPos);
    const bool clicked = hover && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick;

    const sf::Texture& tex = selected ? assets.uiTabSelected : assets.uiTabUnselected;
    DrawNineSlice(target, tex, bounds, 8.0f, 6.0f, 8.0f, 6.0f,
                  (hover && !selected) ? sf::Color{255, 240, 215, 255} : sf::Color::White);
    float fs = 14.0f;
    float tw = MeasureUiTextW(assets, label, fs);
    if (tw > bounds.size.x - 14.0f && tw > 1.0f) {
        fs *= (bounds.size.x - 14.0f) / tw;
        tw = MeasureUiTextW(assets, label, fs);
    }
    DrawUiText(target, assets, label,
               bounds.position.x + (bounds.size.x - tw) * 0.5f,
               bounds.position.y + (bounds.size.y - fs) * 0.5f,
               fs, selected ? TextureStyleSpec::UI_INK : sf::Color{96, 62, 48, 255});
    if (clicked) {
        ctx.input.uiConsumedClick = true;
    }
    return clicked;
}

struct HearthModalFrame {
    sf::FloatRect box;
    bool closed = false;
};

HearthModalFrame BeginCenteredHearthModal(sf::RenderTarget& target, GameContext& ctx,
                                          const AssetPack& assets, const AudioBank& audio,
                                          const std::string& title, float maxW, float maxH) {
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const float tPop = EaseOutBack(ctx.ui.modalAnimTimer);
    const uint8_t dimA = static_cast<uint8_t>(std::clamp(178.0f * EaseOutCubic(ctx.ui.modalAnimTimer), 0.0f, 178.0f));
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {14, 10, 18, dimA});

    const float w = std::min(sw - 36.0f, maxW);
    const float h = std::min(sh - 36.0f, maxH);
    const float popOffY = (1.0f - tPop) * 26.0f;
    float shakeX = 0.0f;
    if (ctx.ui.activeModal == ActiveModal::VENDING_MACHINE && ctx.ui.vendingShakeAnimTimer > 0.01f) {
        shakeX = std::sin(ctx.ui.uiAnimTime * 72.0f) * ctx.ui.vendingShakeAnimTimer * 18.0f;
    }
    const sf::FloatRect box{{std::round((sw - w) * 0.5f + shakeX), std::round((sh - h) * 0.5f + popOffY)}, {w, h}};
    DrawNineSlice(target, assets.uiPanelFrame, box, 12.0f, 12.0f, 12.0f, 12.0f);

    const float plateDrop = (1.0f - EaseOutCubic(std::clamp((ctx.ui.modalAnimTimer - 0.08f) * 1.4f, 0.0f, 1.0f))) * 8.0f;
    const float titleW = std::max(240.0f, MeasureUiTextW(assets, title, 18.0f) + 38.0f);
    const sf::FloatRect plate{{box.position.x + 18.0f, box.position.y - 12.0f - plateDrop}, {titleW, 30.0f}};
    DrawNineSlice(target, assets.uiNameplate, plate, 6.0f, 4.0f, 6.0f, 4.0f);
    DrawUiText(target, assets, title, plate.position.x + 14.0f, plate.position.y + 6.0f, 17.0f, sf::Color::White);

    const bool stationModal = IsWorldStationModal(ctx.ui.activeModal);
    const char* closeLbl = stationModal
                         ? "Close [E/Esc]"
                         : (ctx.ui.returnToPauseMenu ? "Back [Esc]" : "Close [Esc]");
    const float closeW = stationModal ? 114.0f : 96.0f;
    const sf::FloatRect closeBtn{{box.position.x + box.size.x - closeW - 14.0f, box.position.y + 12.0f}, {closeW, 28.0f}};
    if (DrawHearthButton(target, ctx, assets, closeBtn, closeLbl, true, false)) {
        CloseActiveModal(ctx, audio);
        return {box, true};
    }

    // Click dimmed backdrop outside the modal frame to close dismissible modals cleanly
    if (!ctx.ui.blockModalInputThisFrame && ctx.ui.modalAnimTimer >= 0.15f &&
        ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick &&
        !math::RectContains(box, ctx.input.mouseScreenPos)) {
        CloseActiveModal(ctx, audio);
        return {box, true};
    }
    return {box, false};
}

// Helper for 1/2/3 & Tab modal tab switching
bool HandleModalTabKeys(GameContext& ctx, int& activeTab, int tabCount, const AudioBank& audio) {
    if (ctx.ui.blockModalInputThisFrame || tabCount <= 1) return false;
    static constexpr sf::Keyboard::Key kTabKeys[3] = {
        sf::Keyboard::Key::Num1, sf::Keyboard::Key::Num2, sf::Keyboard::Key::Num3
    };
    for (int t = 0; t < std::min(3, tabCount); ++t) {
        if (ctx.input.IsKeyPressed(kTabKeys[t])) {
            ctx.input.ConsumeKey(kTabKeys[t]);
            if (activeTab != t) {
                TriggerTabTransition(ctx.ui, t, activeTab);
                activeTab = t;
                audio.PlayClick();
            }
            return true;
        }
    }
    if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Tab)) {
        ctx.input.ConsumeKey(sf::Keyboard::Key::Tab);
        const int nextTab = (activeTab + 1) % tabCount;
        TriggerTabTransition(ctx.ui, nextTab, activeTab);
        activeTab = nextTab;
        audio.PlayClick();
        return true;
    }
    return false;
}

// ============================================================================
// 1. IT ADMIN PC TERMINAL UI (Hardware Upgrades / AI Contracts / Payroll)
// ============================================================================
struct PcUpgradeCardSpec {
    int icon = 12;
    std::string title;
    std::string statLine;
    std::string nextLine;
    float progress01 = 0.0f;
    float costCorp = 0.0f;
    bool enabled = true;
    bool maxed = false;
};

void RenderAdminDeskModal(sf::RenderTarget& target, GameContext& ctx,
                          const AssetPack& assets, const AudioBank& audio) {
    const std::string dcTitle = ctx.profile.datacenterName.empty() ? "NEXUS LABS" : ctx.profile.datacenterName;
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         fmt::format("{}  //  IT Admin PC Terminal", dcTitle),
                                                         890.0f, 622.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 458.0f, box.position.y + 13.0f, true, ctx.economy.companyMoney);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 290.0f, box.position.y + 13.0f, false, ctx.economy.personalMoney);

    HandleModalTabKeys(ctx, ctx.ui.pcTab, 3, audio);
    const char* pcTabs[3] = {"[1] Hardware Upgrades", "[2] AI Contracts", "[3] Payroll & Finance"};
    const float tabY = box.position.y + 48.0f;
    for (int t = 0; t < 3; ++t) {
        const sf::FloatRect tb{{box.position.x + 22.0f + static_cast<float>(t) * 204.0f, tabY}, {196.0f, 32.0f}};
        if (DrawHearthTab(target, ctx, assets, tb, pcTabs[t], ctx.ui.pcTab == t)) {
            TriggerTabTransition(ctx.ui, t, ctx.ui.pcTab);
            ctx.ui.pcTab = t;
            audio.PlayClick();
        }
    }

    const sf::FloatRect liveSchemBtn{{box.position.x + box.size.x - 236.0f, tabY}, {214.0f, 32.0f}};
    if (DrawHearthButton(target, ctx, assets, liveSchemBtn, "View Rack Telemetry ->", true, false)) {
        SwitchActiveModal(ctx, ActiveModal::SERVER_SCHEMATIC, audio);
        return;
    }

    const float pcSlideX = (1.0f - EaseOutCubic(ctx.ui.tabAnimTimer)) * 20.0f * static_cast<float>(ctx.ui.tabSlideDir);
    float bodyY = tabY + 42.0f;
    const float bodyW = box.size.x - 44.0f;

    // Prominent Cyber-Intrusion Breach Alert Strip whenever Zero-Day Vex is attacking
    if (ctx.server.hackerBreachActive) {
        const sf::FloatRect bBar{{box.position.x + 22.0f, bodyY}, {bodyW, 38.0f}};
        const bool pulse = (static_cast<int>(ctx.ui.uiAnimTime * 4.5f) % 2 == 0);
        DrawFilledRect(target, bBar, pulse ? sf::Color{104, 20, 26, 245} : sf::Color{76, 16, 22, 245});
        DrawRectOutline(target, bBar, 2.0f, TextureStyleSpec::SCHEM_RED);
        DrawUiText(target, assets,
                   "CYBER BREACH ACTIVE! Zero-Day Vex cutting Company earnings -55%!",
                   bBar.position.x + 14.0f, bBar.position.y + 10.0f, 14.5f, {255, 226, 226, 255});
        if (DrawHearthButton(target, ctx, assets,
                             {{bBar.position.x + bBar.size.x - 246.0f, bBar.position.y + 4.0f}, {238.0f, 30.0f}},
                             "LAUNCH COUNTER-HACK ->", true, true)) {
            StartCounterHackMinigame(ctx, audio);
            return;
        }
        bodyY += 44.0f;
    }

    if (ctx.ui.pcTab == 0) {
        std::string hdrLine = "Order Parts (Shipped to Drop Mat -> Minigame):";
        sf::Color hdrCol = TextureStyleSpec::UI_INK;
        if (ctx.server.activeShortage != SupplyShortageKind::NONE) {
            hdrLine = fmt::format("SHORTAGE TODAY: {} (Returns Tomorrow)",
                                  GetSupplyShortageLabel(ctx.server.activeShortage));
            hdrCol = TextureStyleSpec::UI_JAM_RED;
        } else if (!ctx.server.inTransitOrders.empty() || !ctx.server.deliveredCrates.empty() ||
                   ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
            std::string holdStr = (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE)
                                      ? ctx.tech.carriedOrder.label
                                      : std::string("None");
            if (holdStr.size() > 16) holdStr = holdStr.substr(0, 15) + ".";
            hdrLine = fmt::format("Shipping: {} Transit | {} Mat | Hold: {}",
                                  ctx.server.inTransitOrders.size(),
                                  ctx.server.deliveredCrates.size(),
                                  holdStr);
            hdrCol = TextureStyleSpec::UI_MAHOGANY;
        } else if (ctx.economy.dayNumber == 1 && !IsHardwareTechUnlocked(ctx, PendingUpgradeKind::COOLING_FAN)) {
            hdrLine = "Day 1 Starter Catalog: Reach 300 REQ or Day 2 for Fans & HBM";
            hdrCol = TextureStyleSpec::UI_MAHOGANY;
        }
        DrawUiText(target, assets, hdrLine, box.position.x + 22.0f, bodyY + 6.0f, 13.0f, hdrCol);
        for (int c = 0; c < 3; ++c) {
            const auto& cl = ctx.server.clusters[static_cast<size_t>(c)];
            const sf::FloatRect cb{{box.position.x + bodyW - 294.0f + static_cast<float>(c) * 102.0f, bodyY},
                                   {96.0f, 28.0f}};
            const bool sel = (ctx.server.selectedClusterIdx == c);
            const std::string cLbl = cl.unlocked ? fmt::format("{} [{}C]", cl.id, cl.installedCores)
                                                 : fmt::format("{} [LOCK]", cl.id);
            if (DrawHearthButton(target, ctx, assets, cb, cLbl, true, sel)) {
                ctx.server.selectedClusterIdx = c;
                audio.PlayClick();
            }
        }

        const int ci = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
        const auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];

        const std::array<PcUpgradeCardSpec, 9> cards = {{
            {12,
             cl.unlocked ? fmt::format("{} Compute Cores", cl.id) : fmt::format("Unlock Cluster {}", cl.id),
             cl.unlocked ? (cl.damagedCores > 0
                                ? fmt::format("Installed: {}/12 (-{} DMG!)", cl.installedCores, cl.damagedCores)
                                : fmt::format("Installed: {} / 12 Cores", cl.installedCores))
                         : "Cluster Offline / Locked",
             cl.unlocked
                 ? fmt::format("+1 Core -> {:.0f} TOK/s raw",
                               static_cast<float>(cl.installedCores + 1) * ctx.server.baseCoreRateTokPerGHz * cl.clockGHz)
                 : "Adds 2 Starter Cores + Batch Queue",
             cl.unlocked ? (static_cast<float>(cl.installedCores) / 12.0f) : 0.0f,
             GetPendingUpgradeCost(ctx, cl.unlocked ? PendingUpgradeKind::CLUSTER_CORE : PendingUpgradeKind::UNLOCK_CLUSTER, ci),
             true, cl.unlocked && cl.installedCores >= cl.maxCores},

            {12,
             fmt::format("{} HBM Bandwidth", cl.id),
             fmt::format("Level {}  ({:.0f} TOK/s)", cl.hbmLevel, cl.hbmMaxTokPerSec),
             fmt::format("Next: {:.0f} TOK/s ceiling", cl.hbmMaxTokPerSec + 88.0f),
             std::clamp(static_cast<float>(cl.hbmLevel) / 8.0f, 0.0f, 1.0f),
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::HBM, ci), cl.unlocked, false},

            {14,
             fmt::format("{} Core Clock", cl.id),
             fmt::format("Level {}  ({:.2f} GHz)", cl.clockLevel, cl.clockGHz),
             fmt::format("Next: {:.2f} GHz (PSU ~Clk^1.5)", cl.clockGHz + 0.35f),
             std::clamp(static_cast<float>(cl.clockLevel) / 8.0f, 0.0f, 1.0f),
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::CLOCK, ci), cl.unlocked, false},

            {7,
             "Fiber Uplink Trunk",
             fmt::format("Level {}  ({:.0f} REQ/s)", ctx.server.uplinkLevel, ctx.server.uplinkMaxReqPerSec),
             fmt::format("Next: {:.0f} REQ/s + Buffer", ctx.server.uplinkMaxReqPerSec + 14.0f),
             std::clamp(static_cast<float>(ctx.server.uplinkLevel) / 8.0f, 0.0f, 1.0f),
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::UPLINK, ci), true, false},

            {11,
             "Tokenizer Stage Engine",
             fmt::format("Level {}  ({:.0f} REQ/s)", ctx.server.tokenizerLevel, ctx.server.tokenizerMaxReqPerSec),
             ctx.server.tokenizerLevel >= 6
                 ? std::string("Maximum Tokenizer Throughput")
                 : fmt::format("Next: {:.0f} REQ/s -> Splitter Bus", ctx.server.tokenizerMaxReqPerSec + 18.0f),
             std::clamp(static_cast<float>(ctx.server.tokenizerLevel) / 6.0f, 0.0f, 1.0f),
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::TOKENIZER, ci), true, ctx.server.tokenizerLevel >= 6},

            {12,
             "Batch Queue Slots",
             fmt::format("Level {}  ({:.0f} Slots/Cluster)", ctx.server.batchSlotLevel, cl.queueCapacity),
             ctx.server.batchSlotLevel >= 4 ? "Max Queue Matrix Installed" : "Slots: 24 -> 36 -> 48 -> 64 / Cluster",
             std::clamp(static_cast<float>(ctx.server.batchSlotLevel) / 4.0f, 0.0f, 1.0f),
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::BATCH_SLOTS, ci), true, ctx.server.batchSlotLevel >= 4},

            {14,
             "PSU Power Rail",
             fmt::format("Rails {}/8  ({:.2f} kW)", ctx.server.psuLevel, ctx.server.psuMaxKW),
             fmt::format("Next: {:.2f} kW (Clears Breaker)", ctx.server.psuMaxKW + 1.25f),
             static_cast<float>(ctx.server.psuLevel) / 8.0f,
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::PSU, ci), true, ctx.server.psuLevel >= 8},

            {13,
             (ctx.server.coolingFansInstalled >= 8) ? "Radiator Coil Bank" : "Cooling Fan Bank",
             (ctx.server.coolingFansInstalled >= 8)
                 ? fmt::format("Radiator Lv{}  ({:.0f}C)", ctx.server.radiatorLevel, ctx.server.currentTempC)
                 : (ctx.server.burntFans > 0
                        ? fmt::format("Fans {}/8 (-{} DMG!)", ctx.server.coolingFansInstalled, ctx.server.burntFans)
                        : fmt::format("Fans {}/8  ({:.0f}C)", ctx.server.coolingFansInstalled, ctx.server.currentTempC)),
             "Lowers load temp away from 83C",
             static_cast<float>(ctx.server.coolingFansInstalled) / 8.0f,
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::COOLING_FAN, ci),
             true, false},

            {0,
             "Datacenter Expansion",
             fmt::format("Room Tier {} / 4", ctx.world.datacenterRoomTier),
             (ctx.world.datacenterRoomTier >= 4) ? "Flagship Tier Unlocked" : "Adds Rack Bays + Ships Free Crate!",
             static_cast<float>(ctx.world.datacenterRoomTier) / 4.0f,
             GetPendingUpgradeCost(ctx, PendingUpgradeKind::ROOM_TIER, ci), true, ctx.world.datacenterRoomTier >= 4}
        }};

        const float gridY0 = bodyY + 36.0f;
        const float colW = (bodyW - 24.0f) / 3.0f;
        const float cardH = ctx.server.hackerBreachActive ? 120.0f : 128.0f;
        const float rowGap = ctx.server.hackerBreachActive ? 8.0f : 10.0f;
        static constexpr std::array<PendingUpgradeKind, 9> kCardKinds = {{
            PendingUpgradeKind::CLUSTER_CORE,
            PendingUpgradeKind::HBM,
            PendingUpgradeKind::CLOCK,
            PendingUpgradeKind::UPLINK,
            PendingUpgradeKind::TOKENIZER,
            PendingUpgradeKind::BATCH_SLOTS,
            PendingUpgradeKind::PSU,
            PendingUpgradeKind::COOLING_FAN,
            PendingUpgradeKind::ROOM_TIER
        }};
        for (int i = 0; i < 9; ++i) {
            const int r = i / 3;
            const int c = i % 3;
            const sf::FloatRect cr{
                {box.position.x + 22.0f + pcSlideX + static_cast<float>(c) * (colW + 12.0f),
                 gridY0 + static_cast<float>(r) * (cardH + rowGap)},
                {colW, cardH}
            };
            const auto& sp = cards[static_cast<size_t>(i)];
            const PendingUpgradeKind upKind = (i == 0 && !cl.unlocked)
                                              ? PendingUpgradeKind::UNLOCK_CLUSTER
                                              : kCardKinds[static_cast<size_t>(i)];
            const int queuedHere = CountQueuedOrdersOfKind(ctx, upKind, (i <= 2) ? ci : -1);
            std::string blockReason;
            const bool canOrder = !sp.maxed && sp.enabled && CanOrderHardwareUpgrade(ctx, upKind, ci, &blockReason);
            const bool isUnavailable = !sp.maxed && sp.enabled && (blockReason.rfind("UNAVAILABLE:", 0) == 0);
            const bool isShortage = !sp.maxed && sp.enabled && (blockReason.rfind("OUT OF STOCK:", 0) == 0);
            const bool prereqBlocked = !sp.maxed && sp.enabled && !blockReason.empty() &&
                                       (blockReason.rfind("LOCKED:", 0) == 0 || blockReason.rfind("DEBT FREEZE", 0) == 0);

            DrawNineSlice(target, assets.uiSlotNormal, cr, 6.0f, 6.0f, 6.0f, 6.0f);
            if (isUnavailable) {
                DrawFilledRect(target, {{cr.position.x + 3.0f, cr.position.y + 3.0f}, {cr.size.x - 6.0f, cr.size.y - 6.0f}},
                               {18, 22, 32, 92});
            } else if (isShortage) {
                DrawRectOutline(target, cr, 2.0f, TextureStyleSpec::SCHEM_AMBER);
            }

            const sf::FloatRect iconBox{{cr.position.x + 10.0f, cr.position.y + 9.0f}, {34.0f, 34.0f}};
            DrawNineSlice(target, assets.uiSlotHover, iconBox, 6.0f, 6.0f, 6.0f, 6.0f);
            DrawUiIcon(target, assets, sp.icon, iconBox.position.x + 5.0f, iconBox.position.y + 5.0f, 24.0f);

            DrawUiText(target, assets, sp.title, cr.position.x + 52.0f, cr.position.y + 9.0f, 14.0f,
                       isUnavailable ? sf::Color{194, 202, 214, 255} : kCardTitle);
            DrawUiText(target, assets, sp.statLine, cr.position.x + 52.0f, cr.position.y + 27.0f, 12.0f, kCardDesc);
            DrawHearthProgress(target, assets,
                               {{cr.position.x + 10.0f, cr.position.y + 47.0f}, {cr.size.x - 20.0f, 10.0f}},
                               sp.progress01, isShortage ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_BLUE);

            // Explicit installation target tag so player knows the exact prop/rack this upgrade goes to!
            const std::string subTxt = isShortage
                                       ? std::string("Backordered Today")
                                       : (isUnavailable
                                          ? std::string("Locked Supplier Tier")
                                          : fmt::format("At: {}  |  {}", GetInstallStationName(upKind, ci), sp.nextLine));
            const sf::Color subCol = isShortage ? TextureStyleSpec::SCHEM_AMBER
                                                : (isUnavailable ? sf::Color{176, 192, 210, 255} : kCardGain);
            std::string trimmedSub = subTxt;
            if (MeasureUiTextW(assets, trimmedSub, 10.5f) > cr.size.x - 20.0f) {
                while (trimmedSub.size() > 6 && MeasureUiTextW(assets, trimmedSub + ".", 10.5f) > cr.size.x - 20.0f) {
                    trimmedSub.pop_back();
                }
                trimmedSub += ".";
            }
            DrawUiText(target, assets, trimmedSub, cr.position.x + 10.0f, cr.position.y + 63.0f, 10.5f, subCol);

            const sf::FloatRect fullBtn{{cr.position.x + 10.0f, cr.position.y + cr.size.y - 34.0f},
                                        {cr.size.x - 20.0f, 27.0f}};
            if (i == 0 && ctx.progression.upgradesBought == 0 && ctx.server.inTransitOrders.empty()) {
                ctx.ui.activeSpotlight.active = true;
                ctx.ui.activeSpotlight.targetScreenRect = fullBtn;
                ctx.ui.activeSpotlight.title = "Order Your First Upgrade";
                ctx.ui.activeSpotlight.hint = "Click ORDER - a courier delivers it right to your Drop Mat!";
                ctx.ui.activeSpotlight.stepKey = "admin_first_order";
            }

            if (sp.maxed || !sp.enabled) {
                DrawHearthButton(target, ctx, assets, fullBtn,
                                 sp.maxed ? "MAXED OUT" : "Unlock Cluster First", false, false);
            } else if (isUnavailable) {
                std::string shortUn = blockReason.substr(13); // Strip "UNAVAILABLE: "
                if (shortUn.size() > 24) shortUn = shortUn.substr(0, 23) + ".";
                DrawHearthButton(target, ctx, assets, fullBtn, fmt::format("UNAVAIL: {}", shortUn), false, false);
            } else if (isShortage) {
                DrawHearthButton(target, ctx, assets, fullBtn, "OUT OF STOCK (TOMORROW)", false, false);
            } else if (prereqBlocked) {
                std::string shortLock = blockReason;
                if (shortLock.rfind("LOCKED: ", 0) == 0) shortLock = shortLock.substr(8);
                if (shortLock.size() > 29) shortLock = shortLock.substr(0, 28) + ".";
                DrawHearthButton(target, ctx, assets, fullBtn, shortLock, false, false);
                if (!ctx.ui.blockModalInputThisFrame && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick &&
                    math::RectContains(fullBtn, ctx.input.mouseScreenPos)) {
                    ctx.input.uiConsumedClick = true;
                    ctx.ui.toastText = blockReason;
                    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                    ctx.ui.toastTimer = 3.2f;
                    audio.PlayErrorBuzz();
                }
            } else if (!canOrder && queuedHere > 0 && ctx.economy.companyMoney + 0.001 >= static_cast<double>(sp.costCorp)) {
                DrawHearthButton(target, ctx, assets, fullBtn, "ORDERED (CHECK DROP MAT)", false, false);
            } else {
                const std::string btnLbl = (queuedHere > 0)
                                           ? fmt::format("ORDER +1  ${:.0f} CORP ({} Q)", sp.costCorp, queuedHere)
                                           : fmt::format("ORDER  ${:.0f} CORP", sp.costCorp);
                if (DrawHearthButton(target, ctx, assets, fullBtn, btnLbl, true, canOrder)) {
                    OrderHardwareUpgrade(ctx, upKind, ci, sp.title, audio);
                }
            }
        }
    } else if (ctx.ui.pcTab == 1) {
        const float slaPct = ctx.campaign.contractSla01 * 100.0f;
        const bool goldSla = (slaPct >= 92.0f);
        DrawUiText(target, assets,
                   fmt::format("AI Contracts  |  Live SLA: {:.0f}% {}  |  Gold SLA Completed: {}",
                               slaPct, goldSla ? "[GOLD 1.5x JACKPOT READY!]" : "(Hold 92%+ for 1.5x Bonus)",
                               ctx.campaign.goldSlaContracts),
                   box.position.x + 22.0f, bodyY + 4.0f, 14.5f,
                   goldSla ? sf::Color{24, 120, 56, 255} : TextureStyleSpec::UI_INK);
        float ry = bodyY + 34.0f;
        const auto& list = GetContracts();
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            const auto& c = list[static_cast<size_t>(i)];
            const bool current = (ctx.server.currentJobIndex == i);
            const sf::FloatRect row{{box.position.x + 22.0f + pcSlideX, ry}, {bodyW, 74.0f}};
            DrawNineSlice(target, current ? assets.uiSlotSelected : assets.uiSlotNormal, row, 6.0f, 6.0f, 6.0f, 6.0f);

            const sf::Color cTitle = current ? TextureStyleSpec::UI_INK : kCardTitle;
            const sf::Color cSub = current ? TextureStyleSpec::UI_MAHOGANY : kCardDesc;
            const sf::FloatRect iconBox{{row.position.x + 12.0f, row.position.y + 15.0f}, {44.0f, 44.0f}};
            DrawNineSlice(target, assets.uiSlotHover, iconBox, 6.0f, 6.0f, 6.0f, 6.0f);
            DrawUiIcon(target, assets, current ? 12 : 7, iconBox.position.x + 8.0f, iconBox.position.y + 8.0f, 28.0f);

            DrawUiText(target, assets, fmt::format("{}. {}", i + 1, c.name),
                       row.position.x + 68.0f, row.position.y + 10.0f, 16.5f, cTitle);
            DrawUiText(target, assets,
                       fmt::format("Demand: {:.0f} REQ/s x {} TOK  |  Rate: ${:.3f}/TOK  |  Completion Bonus: +${:.0f} PERS",
                                   c.incomingReqPerSec, c.tokensPerReq, c.ratePerToken, c.completionBonusPersonal),
                       row.position.x + 68.0f, row.position.y + 32.0f, 13.0f, cSub);

            const float ratio = current
                                ? std::clamp(ctx.server.jobRequestsCompleted / std::max(1.0f, ctx.server.jobRequestsTarget), 0.0f, 1.0f)
                                : 0.0f;
            DrawHearthProgress(target, assets, {{row.position.x + 68.0f, row.position.y + 52.0f}, {340.0f, 12.0f}},
                               ratio, TextureStyleSpec::SCHEM_BLUE);
            std::string lockReason;
            const bool unlockedC = current || CanSelectContract(ctx, i, &lockReason);
            DrawUiText(target, assets,
                       current ? fmt::format("GOAL {} / {} REQ (Cancel < 40% SLA!)", static_cast<int>(ctx.server.jobRequestsCompleted), c.targetRequests)
                               : (unlockedC ? fmt::format("TARGET {} REQ", c.targetRequests)
                                            : fmt::format("LOCKED: {}", lockReason)),
                       row.position.x + 418.0f, row.position.y + 51.0f, 11.5f,
                       unlockedC ? cTitle : sf::Color{255, 184, 112, 255});

            const sf::FloatRect btn{{row.position.x + row.size.x - 142.0f, row.position.y + 19.0f}, {126.0f, 36.0f}};
            const char* cBtnLbl = current ? "ACTIVE" : (unlockedC ? "SELECT" : "LOCKED");
            if (DrawHearthButton(target, ctx, assets, btn, cBtnLbl, !current && unlockedC, current)) {
                SelectContract(ctx, i, audio);
            }
            ry += 84.0f;
        }
    } else {
        const float halfW = (bodyW - 18.0f) * 0.5f;
        const sf::FloatRect corpCard{{box.position.x + 22.0f + pcSlideX, bodyY + 10.0f}, {halfW, 180.0f}};
        const sf::FloatRect persCard{{corpCard.position.x + halfW + 18.0f, bodyY + 10.0f}, {halfW, 180.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, corpCard, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawNineSlice(target, assets.uiSlotNormal, persCard, 6.0f, 6.0f, 6.0f, 6.0f);

        DrawUiIcon(target, assets, 0, corpCard.position.x + 16.0f, corpCard.position.y + 16.0f, 30.0f);
        DrawUiText(target, assets, "COMPANY CAPITAL ($ CORP)", corpCard.position.x + 54.0f, corpCard.position.y + 20.0f, 16.0f, {134, 244, 162, 255});
        DrawUiText(target, assets, fmt::format("${:.2f}", ctx.economy.companyMoney), corpCard.position.x + 18.0f, corpCard.position.y + 58.0f, 26.0f, kCardTitle);
        DrawUiText(target, assets, fmt::format("Income: ${:.1f}/m  |  Power Bill: ~${:.0f}/shift",
                                               ctx.server.incomePerMin, ctx.server.estShiftPowerBill),
                   corpCard.position.x + 18.0f, corpCard.position.y + 98.0f, 13.0f, kCardDesc);
        DrawUiText(target, assets,
                   (ctx.economy.companyDebt > 0.5)
                       ? fmt::format("OVERDRAFT DEBT: ${:.0f} (10%/day! Freeze at $300)", ctx.economy.companyDebt)
                       : fmt::format("Company Debt: $0  |  Fines Today: -${:.0f}", ctx.server.totalFinesToday),
                   corpCard.position.x + 18.0f, corpCard.position.y + 122.0f, 12.5f,
                   (ctx.economy.companyDebt > 0.5) ? sf::Color{255, 130, 130, 255} : kCardGain);
        const sf::FloatRect repayBtn{{corpCard.position.x + 14.0f, corpCard.position.y + 146.0f}, {halfW * 0.48f - 14.0f, 26.0f}};
        if (DrawHearthButton(target, ctx, assets, repayBtn, "REPAY $100 DEBT",
                             ctx.economy.companyDebt > 0.5 && ctx.economy.companyMoney >= 1.0, ctx.economy.companyDebt >= 300.0)) {
            RepayCompanyDebt(ctx, 100.0, audio);
        }
        const sf::FloatRect credBtn{{repayBtn.position.x + repayBtn.size.x + 8.0f, corpCard.position.y + 146.0f}, {halfW * 0.52f - 22.0f, 26.0f}};
        if (DrawHearthButton(target, ctx, assets, credBtn, "CREDIT +$150 CORP", ctx.economy.companyDebt < 350.0, false)) {
            TakeEmergencyCreditLine(ctx, audio);
        }

        DrawUiIcon(target, assets, 1, persCard.position.x + 16.0f, persCard.position.y + 16.0f, 30.0f);
        DrawUiText(target, assets, "PERSONAL WALLET ($ PERS)", persCard.position.x + 54.0f, persCard.position.y + 20.0f, 16.0f, {255, 214, 118, 255});
        DrawUiText(target, assets, fmt::format("${:.2f}", ctx.economy.personalMoney), persCard.position.x + 18.0f, persCard.position.y + 62.0f, 28.0f, kCardTitle);
        const std::string rentSuffix = ctx.economy.rentOverdue ? "OVERDUE!" : fmt::format("in {:.0f}s", ctx.economy.rentTimerSec);
        DrawUiText(target, assets, fmt::format("Home Rent Due: ${:.0f} ({})", ctx.economy.rentDueAmount, rentSuffix),
                   persCard.position.x + 18.0f, persCard.position.y + 104.0f, 14.0f,
                   ctx.economy.rentOverdue ? sf::Color{255, 130, 130, 255} : kCardDesc);
        DrawUiText(target, assets, "Spent on Food, Vending, Clinic, Gear & Family.", persCard.position.x + 18.0f, persCard.position.y + 130.0f, 13.0f, kCardDesc);

        const sf::FloatRect payCard{{box.position.x + 22.0f, bodyY + 196.0f}, {bodyW, 244.0f}};
        DrawNineSlice(target, assets.uiDialogue, payCard, 12.0f, 12.0f, 12.0f, 12.0f);
        const char rawGrade = ComputeShiftGrade(ctx.economy.shiftActionCount, ctx.economy.shiftPerformanceScore);
        const char liveGrade = GetLiveShiftGrade(ctx);
        const bool standupCapped = (rawGrade != liveGrade);
        const double liveMult = GetShiftGradeMultiplier(liveGrade);
        DrawUiText(target, assets,
                   fmt::format("Shift Pay  |  Grade: {}{} ({:.0f}%)  |  Actions: {}  |  Score: {:.0f}/100",
                               liveGrade, standupCapped ? " [Brief Hale!]" : "", liveMult * 100.0,
                               ctx.economy.shiftActionCount, ctx.economy.shiftPerformanceScore),
                   payCard.position.x + 18.0f, payCard.position.y + 14.0f, 14.0f,
                   (ctx.economy.shiftActionCount <= 0) ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK);

        const float shiftRatio = std::clamp(ctx.economy.shiftTimer / std::max(1.0f, ctx.economy.shiftPeriodSec), 0.0f, 1.0f);
        DrawHearthProgress(target, assets,
                           {{payCard.position.x + 18.0f, payCard.position.y + 40.0f}, {payCard.size.x - 36.0f, 16.0f}},
                           shiftRatio, (ctx.economy.shiftActionCount <= 0) ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_GREEN);

        const std::string perfRule = (ctx.economy.lastShiftGrade == '-')
                                     ? "RULE: 0 Actions = $0 Personal Pay! Tune upgrades, clean fans, fix circuits & repel hackers for S-Rank (145%)"
                                     : fmt::format("Last Shift: Grade {} (+${:.0f} Pers)  |  Active S-Rank = 145% Wages, 0 Actions = $0!",
                                                   ctx.economy.lastShiftGrade, ctx.economy.lastShiftPayout);
        DrawUiText(target, assets, perfRule, payCard.position.x + 18.0f, payCard.position.y + 66.0f, 13.0f, TextureStyleSpec::UI_MAHOGANY);

        DrawUiText(target, assets, "Manual Owner Payroll Draw (15% Income Tax - Transfers Corp -> Personal):",
                   payCard.position.x + 18.0f, payCard.position.y + 104.0f, 15.0f, TextureStyleSpec::UI_INK);

        const float drawW = (payCard.size.x - 60.0f) / 3.0f;
        const double drawAmts[3] = {100.0, 250.0, 500.0};
        for (int i = 0; i < 3; ++i) {
            const sf::FloatRect db{{payCard.position.x + 18.0f + static_cast<float>(i) * (drawW + 12.0f),
                                    payCard.position.y + 144.0f},
                                   {drawW, 56.0f}};
            const std::string dl = fmt::format("Draw ${:.0f} Corp -> +${:.0f} Pers", drawAmts[i], drawAmts[i] * 0.85);
            if (DrawHearthButton(target, ctx, assets, db, dl, ctx.economy.companyMoney >= drawAmts[i], true)) {
                TransferSalaryDraw(ctx, drawAmts[i], audio);
            }
        }
    }
}

// ============================================================================
// 2. HOSPITAL / CLINIC CONSULTATION UI
// ============================================================================
void RenderClinicModal(sf::RenderTarget& target, GameContext& ctx,
                       const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Metro Urgent Care  //  Dr. Elena Vance", 790.0f, 608.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    const sf::FloatRect vitBox{{box.position.x + 22.0f, box.position.y + 48.0f}, {box.size.x - 44.0f, 136.0f}};
    DrawNineSlice(target, assets.uiDialogue, vitBox, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawUiIcon(target, assets, 10, vitBox.position.x + 16.0f, vitBox.position.y + 14.0f, 28.0f);
    DrawUiText(target, assets, "\"Clear Chronic Tech Strain before ringing ears cap your sprint stamina!\"",
               vitBox.position.x + 54.0f, vitBox.position.y + 19.0f, 14.0f, TextureStyleSpec::UI_INK);

    const float barW = (vitBox.size.x - 52.0f) / 3.0f;
    const float barY = vitBox.position.y + 62.0f;
    DrawUiText(target, assets, fmt::format("HEALTH (HP): {:.0f}%", ctx.tech.health),
               vitBox.position.x + 16.0f, barY, 13.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vitBox.position.x + 16.0f, barY + 20.0f}, {barW - 10.0f, 18.0f}},
                       ctx.tech.health / 100.0f, {226, 74, 74, 255});

    DrawUiText(target, assets, fmt::format("BURNOUT STRESS: {:.0f}%", ctx.tech.stressNoise),
               vitBox.position.x + 16.0f + barW + 8.0f, barY, 13.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vitBox.position.x + 16.0f + barW + 8.0f, barY + 20.0f}, {barW - 10.0f, 18.0f}},
                       ctx.tech.stressNoise / 100.0f,
                       ctx.tech.stressNoise > 55.0f ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER);

    const bool strainHigh = (ctx.tech.chronicStrain >= 60.0f && ctx.tech.ergoClearanceTimer <= 0.0f);
    DrawUiText(target, assets,
               ctx.tech.ergoClearanceTimer > 0.5f
                   ? fmt::format("PEAK ERGO: {:.0f}s", ctx.tech.ergoClearanceTimer)
                   : fmt::format("TECH STRAIN: {:.0f}%", ctx.tech.chronicStrain),
               vitBox.position.x + 16.0f + (barW + 8.0f) * 2.0f, barY, 13.5f,
               strainHigh ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vitBox.position.x + 16.0f + (barW + 8.0f) * 2.0f, barY + 20.0f}, {barW - 10.0f, 18.0f}},
                       ctx.tech.ergoClearanceTimer > 0.5f ? (ctx.tech.ergoClearanceTimer / 180.0f) : (ctx.tech.chronicStrain / 100.0f),
                       ctx.tech.ergoClearanceTimer > 0.5f ? TextureStyleSpec::SCHEM_GREEN
                                                          : (strainHigh ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER));

    // v3.1 Dr. Vance Essential Ergonomic Clearance Strip ($15 Pers)
    const double ergoDisc = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 2) ? 0.70 : 1.0;
    const double ergoPrice = std::round(15.0 * ergoDisc);
    const sf::FloatRect ergoBar{{box.position.x + 22.0f, vitBox.position.y + vitBox.size.y + 10.0f}, {box.size.x - 44.0f, 56.0f}};
    DrawNineSlice(target, strainHigh ? assets.uiSlotSelected : assets.uiSlotNormal, ergoBar, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiText(target, assets, "Dr. Vance Ergonomic & Acoustic Clearance",
               ergoBar.position.x + 14.0f, ergoBar.position.y + 8.0f, 15.0f, strainHigh ? TextureStyleSpec::SCHEM_AMBER : kCardTitle);
    DrawUiText(target, assets, "Clears Chronic Strain -> 0%, restores full Stamina, +15% Walk Speed & 0% Fumbles (180s)!",
               ergoBar.position.x + 14.0f, ergoBar.position.y + 30.0f, 12.0f, kCardDesc);
    const bool canErgo = (ctx.economy.personalMoney + 0.001 >= ergoPrice);
    if (DrawHearthButton(target, ctx, assets,
                         {{ergoBar.position.x + ergoBar.size.x - 178.0f, ergoBar.position.y + 10.0f}, {164.0f, 36.0f}},
                         fmt::format("CLEARANCE (${:.0f})", ergoPrice), canErgo, strainHigh || canErgo)) {
        ReceiveDoctorErgoClearance(ctx, audio);
    }

    struct TreatCard {
        int icon;
        const char* title;
        const char* desc;
        double cost;
        EffectBadge b1;
        EffectBadge b2;
        EffectBadge b3;
        int optId;
    };
    const TreatCard cards[3] = {
        {10, "Quick First Aid & Triage",
         "Cleans lacerations, bandages sprains & relieves mild shift soreness.",
         25.0,
         {"+45 Health", {238, 108, 108, 255}},
         {"-45 Strain", TextureStyleSpec::SCHEM_TAB_CYAN},
         {"+12 Mood", TextureStyleSpec::SCHEM_GREEN},
         0},
        {2, "Stress & Burnout Therapy",
         "Guided acoustic decompression lowering stress before burnout hits.",
         45.0,
         {"-65 Stress", {128, 224, 198, 255}},
         {"-70 Strain", TextureStyleSpec::SCHEM_TAB_CYAN},
         {"+30 Mood", TextureStyleSpec::SCHEM_GREEN},
         1},
        {5, "Full Hospital Recovery & IV Drip",
         "Full restoration: 100% HP & Energy, clears all noise stress & strain.",
         75.0,
         {"100% HP & NRG", {238, 108, 108, 255}},
         {"0% Stress/Strain", {128, 224, 198, 255}},
         {"+38 Mood", TextureStyleSpec::SCHEM_GREEN},
         2}
    };

    float cy = ergoBar.position.y + ergoBar.size.y + 12.0f;
    for (int i = 0; i < 3; ++i) {
        const auto& tc = cards[i];
        const sf::FloatRect row{{box.position.x + 22.0f, cy}, {box.size.x - 44.0f, 96.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, row, 6.0f, 6.0f, 6.0f, 6.0f);

        const sf::FloatRect iSlot{{row.position.x + 14.0f, row.position.y + 22.0f}, {52.0f, 52.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iSlot, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiIcon(target, assets, tc.icon, iSlot.position.x + 10.0f, iSlot.position.y + 10.0f, 32.0f);

        DrawUiText(target, assets, tc.title, row.position.x + 78.0f, row.position.y + 12.0f, 16.0f, kCardTitle);
        DrawUiText(target, assets, tc.desc, row.position.x + 78.0f, row.position.y + 34.0f, 12.5f, kCardDesc);
        DrawEffectBadges(target, assets, row.position.x + 78.0f, row.position.y + 60.0f, {tc.b1, tc.b2, tc.b3});

        const double effCost = GetEffectiveClinicCost(ctx, tc.optId);
        const bool isFree = (effCost <= 0.01);
        const bool canPay = isFree || (ctx.economy.personalMoney + 0.001 >= effCost);
        const sf::FloatRect btn{{row.position.x + row.size.x - 158.0f, row.position.y + 26.0f}, {142.0f, 44.0f}};
        const std::string btnLbl = isFree ? std::string("FREE! (VANCE LV5)") : fmt::format("TREAT (${:.0f} PERS)", effCost);
        if (DrawHearthButton(target, ctx, assets, btn, btnLbl, canPay, canPay)) {
            ReceiveClinicTreatment(ctx, tc.optId, audio);
        }
        cy += 106.0f;
    }
}

void RenderClinicKioskModal(sf::RenderTarget& target, GameContext& ctx,
                            const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Metro Clinic Vitals Diagnostic Kiosk", 690.0f, 470.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    const float y = box.position.y + 52.0f;
    const int estHr = static_cast<int>(std::round(66.0f + ctx.tech.stressNoise * 0.44f + (100.0f - ctx.tech.energy) * 0.10f));
    const int bpSys = static_cast<int>(std::round(114.0f + ctx.tech.stressNoise * 0.24f));
    const int bpDia = static_cast<int>(std::round(74.0f + ctx.tech.stressNoise * 0.14f));

    const sf::FloatRect scanBox{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 210.0f}};
    DrawNineSlice(target, assets.uiDialogue, scanBox, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawUiIcon(target, assets, 10, scanBox.position.x + 16.0f, scanBox.position.y + 14.0f, 28.0f);
    DrawUiText(target, assets,
               fmt::format("HEART RATE: {} BPM   |   BLOOD PRESSURE: {}/{} mmHg   |   DAY {}",
                           estHr, bpSys, bpDia, ctx.economy.dayNumber),
               scanBox.position.x + 54.0f, scanBox.position.y + 20.0f, 14.5f, TextureStyleSpec::UI_INK);

    float rowY = scanBox.position.y + 58.0f;
    const float barW = scanBox.size.x - 210.0f;
    auto drawVitalRow = [&](const char* lbl, float val, sf::Color col) {
        DrawUiText(target, assets, fmt::format("{}: {:.0f}%", lbl, val),
                   scanBox.position.x + 18.0f, rowY + 2.0f, 13.5f, TextureStyleSpec::UI_INK);
        DrawHearthProgress(target, assets, {{scanBox.position.x + 182.0f, rowY + 2.0f}, {barW, 15.0f}}, val / 100.0f, col);
        rowY += 28.0f;
    };
    drawVitalRow("HEALTH", ctx.tech.health, {226, 74, 74, 255});
    drawVitalRow("HUNGER", ctx.tech.hunger, {236, 168, 62, 255});
    drawVitalRow("ENERGY", ctx.tech.energy, TextureStyleSpec::SCHEM_BLUE);
    drawVitalRow("NOISE STRESS", ctx.tech.stressNoise,
                 ctx.tech.stressNoise > 55.0f ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER);
    drawVitalRow("OVERALL MOOD", ctx.tech.mood, TextureStyleSpec::SCHEM_GREEN);

    const sf::FloatRect recBox{{box.position.x + 22.0f, scanBox.position.y + scanBox.size.y + 14.0f},
                               {box.size.x - 44.0f, 104.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, recBox, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiText(target, assets, "ERGONOMICS & DIAGNOSTIC RECOMMENDATION:",
               recBox.position.x + 14.0f, recBox.position.y + 12.0f, 13.5f, TextureStyleSpec::UI_AMBER_BTN);
    const char* ergoAdvice = (ctx.tech.stressNoise > 45.0f && !ctx.tech.gear.ancHeadphones)
                           ? "Elevated fan noise stress detected. Equip ANC Headphones at ByteMart!"
                           : (!ctx.tech.gear.ergonomicChair
                              ? "Lower-back posture tip: equip Ergonomic Back Brace at ByteMart."
                              : (ctx.tech.hunger < 45.0f
                                 ? "Blood glucose low - refuel with a hot meal at ByteBite Diner."
                                 : "Vitals & workspace ergonomics are well balanced. Keep hydration steady!"));
    DrawUiText(target, assets, ergoAdvice, recBox.position.x + 14.0f, recBox.position.y + 40.0f, 13.5f, kCardTitle);
    DrawUiText(target, assets,
               fmt::format("Current Modifiers: Walk {:.2f}x  |  Work {:.2f}x  |  Overclock: {}",
                           ctx.tech.walkSpeedMult, ctx.tech.workSpeedMult,
                           ctx.tech.canManualOverclock ? "READY" : "LOCKED"),
               recBox.position.x + 14.0f, recBox.position.y + 70.0f, 12.5f, kCardDesc);

    const bool boostReady = (ctx.economy.lastKioskBoostDay < ctx.economy.dayNumber);
    const sf::FloatRect boostBtn{{box.position.x + 22.0f, recBox.position.y + recBox.size.y + 16.0f},
                                 {box.size.x - 44.0f, 44.0f}};
    const char* boostLbl = boostReady
                         ? "RUN FREE DAILY VITALS CALIBRATION (+8 Mood, +6 Energy, -12 Stress)"
                         : "DAILY VITALS CHECKUP COMPLETED (Returns Tomorrow)";
    if (DrawHearthButton(target, ctx, assets, boostBtn, boostLbl, boostReady, boostReady)) {
        InteractClinicKiosk(ctx, audio);
    }
}

// ============================================================================
// 3. MARKET / CONVENIENCE STORE, DINER & ESPRESSO MODALS
// ============================================================================
void RenderRetailDinerModal(sf::RenderTarget& target, GameContext& ctx,
                            const AssetPack& assets, const AudioBank& audio) {
    const bool hasPosTicket = (ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 2);
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "ByteMart Market & Gear", 840.0f,
                                                         hasPosTicket ? 645.0f : 595.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    HandleModalTabKeys(ctx, ctx.ui.marketTab, 3, audio);
    const char* mTabs[3] = {"[1] Groceries & Meals", "[2] Family Care & Home", "[3] Personal Gear"};
    const float tabY = box.position.y + 48.0f;
    const float tabW = (box.size.x - 68.0f) / 3.0f;
    for (int t = 0; t < 3; ++t) {
        const sf::FloatRect tb{{box.position.x + 22.0f + static_cast<float>(t) * (tabW + 12.0f), tabY}, {tabW, 32.0f}};
        if (DrawHearthTab(target, ctx, assets, tb, mTabs[t], ctx.ui.marketTab == t)) {
            TriggerTabTransition(ctx.ui, t, ctx.ui.marketTab);
            ctx.ui.marketTab = t;
            audio.PlayClick();
        }
    }

    const float mSlideX = (1.0f - EaseOutCubic(ctx.ui.tabAnimTimer)) * 20.0f * static_cast<float>(ctx.ui.tabSlideDir);
    DrawUiText(target, assets,
               fmt::format("Vitals: Food {:.0f}% | Energy {:.0f}%  |  Pantry: {}  |  Bag: {}/5{}",
                           ctx.tech.hunger, ctx.tech.energy, ctx.economy.groceriesStock, CountInventoryUsedSlots(ctx),
                           ctx.economy.samDiscountActive ? "  |  -20% COUPON!" : ""),
               box.position.x + 24.0f, tabY + 42.0f, 12.5f,
               ctx.economy.samDiscountActive ? sf::Color{24, 128, 58, 255} : TextureStyleSpec::UI_MAHOGANY);

    // Compact Sam's Daily Town Intel & -20% Coupon button on right of vitals bar!
    const sf::FloatRect samBtn{{box.position.x + box.size.x - 242.0f, tabY + 36.0f}, {220.0f, 26.0f}};
    if (DrawHearthButton(target, ctx, assets, samBtn,
                         ctx.economy.samCouponClaimedToday ? "Sam's Tomorrow Intel" : "Sam's Intel + 20% Coupon!",
                         true, !ctx.economy.samCouponClaimedToday)) {
        ClaimSamTownIntelCoupon(ctx, audio);
    }

    float ry = tabY + 68.0f;
    const float rowW = box.size.x - 44.0f;
    if (hasPosTicket) {
        const sf::FloatRect tkBar{{box.position.x + 22.0f, ry}, {rowW, 44.0f}};
        DrawFilledRect(target, tkBar, {20, 56, 72, 245});
        DrawRectOutline(target, tkBar, 2.0f, TextureStyleSpec::SCHEM_TAB_CYAN);
        DrawUiText(target, assets,
                   fmt::format("ON-CALL TICKET ({:.0f}s): ByteMart POS Outage - +${:.0f} Pers / +${:.0f} Corp!",
                               ctx.server.helpdesk.timeLeft, ctx.server.helpdesk.rewardPers, ctx.server.helpdesk.rewardCorp),
                   tkBar.position.x + 14.0f, tkBar.position.y + 13.0f, 13.5f, {220, 248, 255, 255});
        if (DrawHearthButton(target, ctx, assets,
                             {{tkBar.position.x + tkBar.size.x - 166.0f, tkBar.position.y + 6.0f}, {154.0f, 32.0f}},
                             "FIX POS NOW ->", true, true)) {
            StartCableRoutingMinigame(ctx, true, audio);
            return;
        }
        ry += 50.0f;
    }
    const float cardH = (ctx.ui.marketTab == 0) ? 114.0f : 94.0f;
    const float cardStep = (ctx.ui.marketTab == 0) ? 124.0f : 102.0f;

    auto drawCatalogCard = [&](int icon, const std::string& name, const char* desc, double price,
                               std::initializer_list<EffectBadge> badges,
                               bool alreadyMaxed, const char* customBtnLbl, bool applySamDisc = false) -> bool {
        const sf::FloatRect card{{box.position.x + 22.0f + mSlideX, ry}, {rowW, cardH}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);

        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + (cardH - 50.0f) * 0.5f}, {50.0f, 50.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        if (icon >= 100) {
            DrawFoodIcon(target, assets, icon - 100, iBox.position.x + 5.0f, iBox.position.y + 5.0f, 40.0f);
        } else {
            DrawUiIcon(target, assets, icon, iBox.position.x + 9.0f, iBox.position.y + 9.0f, 32.0f);
        }

        DrawUiText(target, assets, name, card.position.x + 74.0f, card.position.y + 11.0f, 16.0f, kCardTitle);
        DrawUiText(target, assets, desc, card.position.x + 74.0f, card.position.y + 34.0f, 12.5f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 74.0f, card.position.y + cardH - 31.0f, badges);

        const double effPrice = applySamDisc ? GetEffectiveRetailCost(ctx, price) : price;
        const bool canAfford = !alreadyMaxed && (ctx.economy.personalMoney + 0.001 >= effPrice);
        const sf::FloatRect btn{{card.position.x + card.size.x - 156.0f, card.position.y + (cardH - 42.0f) * 0.5f},
                                {140.0f, 42.0f}};
        const std::string lbl = customBtnLbl ? std::string(customBtnLbl) : fmt::format("BUY  ${:.0f} PERS", effPrice);
        const bool hit = DrawHearthButton(target, ctx, assets, btn, lbl, !alreadyMaxed, canAfford);
        ry += cardStep;
        return hit;
    };

    if (ctx.ui.marketTab == 0) {
        if (drawCatalogCard(103, "Hot Diner Bento Meal",
                            "Warm steak bento & miso bowl ready for lunch shifts.", 14.0,
                            {{"+50 Hunger", {236, 168, 62, 255}}, {"+20 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+12 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr, true)) {
            BuyFoodOrDrink(ctx, 1, audio);
        }
        if (drawCatalogCard(104, "Iced Double Espresso",
                            "Chilled artisan brew with an active work & walk haste boost.", 8.0,
                            {{"+24 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+9 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+35s Speed Boost", TextureStyleSpec::SCHEM_TAB_CYAN}},
                            false, nullptr, true)) {
            BuyFoodOrDrink(ctx, 0, audio);
        }
        if (drawCatalogCard(107, "Protein Trail Mix Pack",
                            "Crunchy trail pack built for quick refills between rack repairs.", 10.0,
                            {{"+32 Hunger", {236, 168, 62, 255}}, {"+10 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+8 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr, true)) {
            BuyFoodOrDrink(ctx, 3, audio);
        }
    } else if (ctx.ui.marketTab == 1) {
        const std::string spName = GetSpouseDisplayName(ctx.profile);
        const std::string pantDesc = fmt::format("Stocks the home refrigerator and keeps {}'s kitchen full.", spName);
        if (drawCatalogCard(108, "Weekly Family Pantry Groceries",
                            pantDesc.c_str(), 22.0,
                            {{"+2 Home Pantry", {236, 168, 62, 255}}, {"+10 Family", {238, 108, 152, 255}}, {"+8 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr, true)) {
            BuyFoodOrDrink(ctx, 2, audio);
        }
        if (drawCatalogCard(104, "Artisan Roast Home Coffee Tin",
                            "Fresh house espresso roast for mornings at home.", 16.0,
                            {{"+1 Home Pantry", {236, 168, 62, 255}}, {"+8 Family", {238, 108, 152, 255}}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr, true)) {
            BuyFoodOrDrink(ctx, 4, audio);
        }
        const std::string giftDesc = fmt::format("Delivers a thoughtful surprise dinner home to {}.", spName);
        if (drawCatalogCard(109, "Cozy Dinner & Family Care Gift",
                            giftDesc.c_str(), 30.0,
                            {{"+18 Family", {238, 108, 152, 255}}, {"+15 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr)) {
            PayFamilyBillOrGift(ctx, true, audio);
        }
        if (drawCatalogCard(110, "Salmon Cat Treats (Backpack)",
                            "Pocket treats for Bit the Server Cat inside the Datacenter.", 6.0,
                            {{"+35 Bit Bond", {238, 108, 152, 255}}, {"+15 Mood", TextureStyleSpec::SCHEM_GREEN}, {"Bag Slot", TextureStyleSpec::SCHEM_TAB_CYAN}},
                            false, HasFreeInventorySlot(ctx) ? "BAG  $6 PERS" : "BAG FULL (5/5)")) {
            BuyCatTreats(ctx, audio);
        }
    } else {
        const auto& g = ctx.tech.gear;
        const double shoeCost = (g.runningShoesLv == 0) ? 35.0 : 75.0;
        if (drawCatalogCard(11,
                            g.runningShoesLv >= 2 ? std::string("Speed Sneakers [MAX Lv2]")
                                                  : fmt::format("Speed Sneakers Lv{}", g.runningShoesLv + 1),
                            "Lightweight cushioned footwear for faster neighborhood commutes.",
                            shoeCost,
                            {{"+15% Walk Speed", TextureStyleSpec::SCHEM_BLUE}, {"+Transit Pace", TextureStyleSpec::SCHEM_TAB_CYAN}},
                            g.runningShoesLv >= 2, g.runningShoesLv >= 2 ? "MAX OWNED" : nullptr)) {
            BuyPersonalGear(ctx, 0, audio);
        }
        const double drvCost = (g.electricDriverLv == 0) ? 45.0 : 95.0;
        if (drawCatalogCard(11,
                            g.electricDriverLv >= 2 ? std::string("Precision Electric Screwdriver [MAX Lv2]")
                                                    : fmt::format("Precision Electric Screwdriver Lv{}", g.electricDriverLv + 1),
                            "Cordless torque driver accelerating crate installs & radiator service.",
                            drvCost,
                            {{"+25% Repair Speed", TextureStyleSpec::SCHEM_AMBER}, {"+Crate Handling", TextureStyleSpec::SCHEM_GREEN}},
                            g.electricDriverLv >= 2, g.electricDriverLv >= 2 ? "MAX OWNED" : nullptr)) {
            BuyPersonalGear(ctx, 1, audio);
        }
        if (drawCatalogCard(13,
                            g.ancHeadphones ? "ANC Headphones [Equipped]" : "ANC Headphones",
                            "Active noise cancellation neutralizing high-RPM datacenter fan stress.",
                            85.0,
                            {{"-Fan Noise Stress", {128, 224, 198, 255}}, {"+Mood Shield", TextureStyleSpec::SCHEM_GREEN}},
                            g.ancHeadphones, g.ancHeadphones ? "EQUIPPED" : nullptr)) {
            BuyPersonalGear(ctx, 2, audio);
        }
        if (drawCatalogCard(2,
                            g.ergonomicChair ? "Ergonomic Back Brace [Equipped]" : "Ergonomic Back Brace",
                            "Breathable lumbar support restoring passive Energy on shifts.",
                            120.0,
                            {{"+Passive Energy", TextureStyleSpec::SCHEM_BLUE}, {"+Posture Comfort", TextureStyleSpec::SCHEM_GREEN}},
                            g.ergonomicChair, g.ergonomicChair ? "EQUIPPED" : nullptr)) {
            BuyPersonalGear(ctx, 3, audio);
        }
    }
}

void RenderDinerModal(sf::RenderTarget& target, GameContext& ctx,
                      const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "ByteBite 24h Diner Counter", 780.0f, 574.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    const std::string spName = GetSpouseDisplayName(ctx.profile);
    const std::string spSpecLine = (ctx.economy.samDailySpecialIdx % 3 == 0)
        ? std::string("Truffle Byte Ramen (+65 Food, +22 Energy, +18 Mood)")
        : ((ctx.economy.samDailySpecialIdx % 3 == 1)
           ? std::string("Turbo Cold-Brew Float (+38 Energy, +16 Mood, 40s Boost)")
           : fmt::format("{}'s Favorite Bento (+45 Food, +20 Family, +18 Bond)", spName));
    const double spPrice = ctx.economy.samDiscountActive ? 10.0 : 12.0;
    const sf::FloatRect spBar{{box.position.x + 22.0f, box.position.y + 48.0f}, {box.size.x - 44.0f, 54.0f}};
    DrawNineSlice(target, assets.uiSlotSelected, spBar, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiText(target, assets, "SAM'S DAILY CHEF'S SPECIAL", spBar.position.x + 14.0f, spBar.position.y + 7.0f, 13.5f, TextureStyleSpec::SCHEM_AMBER);
    DrawUiText(target, assets, spSpecLine, spBar.position.x + 14.0f, spBar.position.y + 27.0f, 13.0f, kCardTitle);
    if (DrawHearthButton(target, ctx, assets,
                         {{spBar.position.x + spBar.size.x - 166.0f, spBar.position.y + 9.0f}, {152.0f, 36.0f}},
                         fmt::format("SPECIAL ${:.0f}", spPrice), ctx.economy.personalMoney + 0.001 >= spPrice, true)) {
        BuySamChefSpecial(ctx, audio);
    }

    struct DinerCard { int foodIcon; const char* title; const char* desc; double price; EffectBadge b1; EffectBadge b2; EffectBadge b3; };
    const DinerCard meals[4] = {
        {3, "Hot Diner Bento Plate", "Seared beef bento, steamed rice, and hot miso broth.", 14.0,
         {"+52 Hunger", {236, 168, 62, 255}}, {"+20 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+12 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {6, "Crispy Hash & Omelet", "Golden diner skillet potatoes with herb omelet & toast.", 11.0,
         {"+40 Hunger", {236, 168, 62, 255}}, {"+14 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {8, "Chef's Teriyaki Bowl", "Double portion grilled glaze platter for marathon server runs.", 18.0,
         {"+68 Hunger", {236, 168, 62, 255}}, {"+24 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+16 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {9, "Family Takeout Ramen", "Hot two-bowl ramen bundle shared warmly at home.", 24.0,
         {"+35 Hunger", {236, 168, 62, 255}}, {"+14 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+12 Family", {238, 108, 152, 255}}}
    };

    float y = spBar.position.y + spBar.size.y + 12.0f;
    for (int i = 0; i < 4; ++i) {
        const auto& m = meals[i];
        const sf::FloatRect card{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 96.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);
        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + 23.0f}, {50.0f, 50.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawFoodIcon(target, assets, m.foodIcon, iBox.position.x + 5.0f, iBox.position.y + 5.0f, 40.0f);

        DrawUiText(target, assets, m.title, card.position.x + 74.0f, card.position.y + 11.0f, 16.0f, kCardTitle);
        DrawUiText(target, assets, m.desc, card.position.x + 74.0f, card.position.y + 34.0f, 12.5f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 74.0f, card.position.y + 62.0f, {m.b1, m.b2, m.b3});

        const double effDinerPrice = GetEffectiveDinerCost(ctx, i);
        const bool canPay = (ctx.economy.personalMoney + 0.001 >= effDinerPrice);
        const sf::FloatRect btn{{card.position.x + card.size.x - 154.0f, card.position.y + 27.0f}, {138.0f, 42.0f}};
        if (DrawHearthButton(target, ctx, assets, btn, fmt::format("ORDER ${:.0f} PERS", effDinerPrice), canPay, canPay)) {
            BuyDinerMeal(ctx, i, audio);
        }
        y += 104.0f;
    }
}

void RenderEspressoModal(sf::RenderTarget& target, GameContext& ctx,
                         const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Espresso & Pastry Counter", 780.0f, 578.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    DrawUiText(target, assets, "Freshly pulled espresso, soothing matcha, and warm flaky pastries.",
               box.position.x + 24.0f, box.position.y + 50.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    struct CafeCard { int foodIcon; const char* title; const char* desc; double price; EffectBadge b1; EffectBadge b2; EffectBadge b3; };
    const CafeCard drinks[4] = {
        {4, "Double Shot Espresso", "Rich dark-roast double shot for instant movement & focus haste.", 7.0,
         {"+24 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+9 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+35s Haste", TextureStyleSpec::SCHEM_TAB_CYAN}},
        {5, "Ceremonial Matcha Latte", "Calming stone-ground green tea whisked with steamed milk.", 9.0,
         {"+28 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+14 Mood", TextureStyleSpec::SCHEM_GREEN}, {"-12 Stress", {128, 224, 198, 255}}},
        {6, "Warm Butter Croissant", "Crisp golden pastry straight from the cafe oven.", 8.0,
         {"+30 Hunger", {236, 168, 62, 255}}, {"+14 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {4, "Cold Brew & Muffin Combo", "Smooth iced cold brew paired with a blueberry bran muffin.", 13.0,
         {"+34 Hunger", {236, 168, 62, 255}}, {"+34 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+16 Mood", TextureStyleSpec::SCHEM_GREEN}}
    };

    float y = box.position.y + 78.0f;
    for (int i = 0; i < 4; ++i) {
        const auto& c = drinks[i];
        const sf::FloatRect card{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 96.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);
        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + 23.0f}, {50.0f, 50.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawFoodIcon(target, assets, c.foodIcon, iBox.position.x + 5.0f, iBox.position.y + 5.0f, 40.0f);

        DrawUiText(target, assets, c.title, card.position.x + 74.0f, card.position.y + 11.0f, 16.0f, kCardTitle);
        DrawUiText(target, assets, c.desc, card.position.x + 74.0f, card.position.y + 34.0f, 12.5f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 74.0f, card.position.y + 62.0f, {c.b1, c.b2, c.b3});

        const double effCafePrice = GetEffectiveEspressoCost(ctx, i);
        const bool isFreeCafe = (effCafePrice <= 0.01);
        const bool canPay = isFreeCafe || (ctx.economy.personalMoney + 0.001 >= effCafePrice);
        const sf::FloatRect btn{{card.position.x + card.size.x - 154.0f, card.position.y + 27.0f}, {138.0f, 42.0f}};
        const std::string cafeBtnLbl = isFreeCafe ? std::string("FREE! (VIP PERK)") : fmt::format("BREW ${:.0f} PERS", effCafePrice);
        if (DrawHearthButton(target, ctx, assets, btn, cafeBtnLbl, canPay, canPay)) {
            BuyEspressoItem(ctx, i, audio);
        }
        y += 104.0f;
    }

    const sf::FloatRect pullBtn{{box.position.x + 22.0f, y + 6.0f}, {box.size.x - 44.0f, 44.0f}};
    if (DrawHearthButton(target, ctx, assets, pullBtn,
                         "PULL ARTISAN ESPRESSO ($5 PERS - BARISTA BREW MINIGAME!)",
                         ctx.economy.personalMoney >= 5.0, true)) {
        StartCookBrewMinigame(ctx, true, audio);
    }
}

void RenderWorkbenchHubModal(sf::RenderTarget& target, GameContext& ctx,
                             const AssetPack& assets, const AudioBank& audio) {
    const bool hasDamage = HasDamagedHardware(ctx);
    const bool hasDemoTicket = (ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 3);
    const float baseH = (hasDamage ? 492.0f : 396.0f) + (hasDemoTicket ? 56.0f : 0.0f);
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Hardware Precision Workbench", 760.0f, baseH);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawUiText(target, assets,
               fmt::format("Repairs & Thermal Prep Only (Carry upgrade crates to Server Racks)  |  {} Fuses  {} Paste  {} Fiber",
                           ctx.server.spareFuses, ctx.server.thermalPasteTubes, ctx.server.fiberPatchKits),
               box.position.x + 24.0f, box.position.y + 52.0f, 12.5f, TextureStyleSpec::UI_MAHOGANY);

    float y = box.position.y + 84.0f;
    const float w = box.size.x - 44.0f;

    if (hasDemoTicket) {
        const sf::FloatRect tkBar{{box.position.x + 22.0f, y}, {w, 46.0f}};
        DrawFilledRect(target, tkBar, {20, 56, 72, 245});
        DrawRectOutline(target, tkBar, 2.0f, TextureStyleSpec::SCHEM_TAB_CYAN);
        DrawUiText(target, assets,
                   fmt::format("ON-CALL TICKET ({:.0f}s): CTO Demo Repaste (+${:.0f}P / +${:.0f}C, 0 Paste Cost!)",
                               ctx.server.helpdesk.timeLeft, ctx.server.helpdesk.rewardPers, ctx.server.helpdesk.rewardCorp),
                   tkBar.position.x + 14.0f, tkBar.position.y + 14.0f, 13.0f, {220, 248, 255, 255});
        if (DrawHearthButton(target, ctx, assets,
                             {{tkBar.position.x + tkBar.size.x - 166.0f, tkBar.position.y + 7.0f}, {154.0f, 32.0f}},
                             "REPASTE NOW ->", true, true)) {
            StartThermalPasteMinigame(ctx, ctx.server.selectedClusterIdx, audio);
            return;
        }
        y += 56.0f;
    }

    if (hasDamage) {
        const sf::FloatRect dmgCard{{box.position.x + 22.0f, y}, {w, 90.0f}};
        DrawFilledRect(target, dmgCard, {78, 18, 24, 245});
        DrawRectOutline(target, dmgCard, 2.0f, TextureStyleSpec::SCHEM_RED);
        DrawUiText(target, assets,
                   fmt::format("SILICON BURNOUT DAMAGE ({} Unit Offline!)", CountDamagedHardware(ctx)),
                   dmgCard.position.x + 16.0f, dmgCard.position.y + 14.0f, 16.0f, {255, 220, 220, 255});
        DrawUiText(target, assets, "Replace burnt Core/Fan to restore full rack capacity.",
                   dmgCard.position.x + 16.0f, dmgCard.position.y + 42.0f, 13.0f, kCardDesc);
        const double repCost = GetHardwareRepairCost(ctx);
        const bool canRep = (ctx.server.thermalPasteTubes > 0 && ctx.economy.companyMoney + 0.001 >= repCost);
        if (DrawHearthButton(target, ctx, assets,
                             {{dmgCard.position.x + dmgCard.size.x - 196.0f, dmgCard.position.y + 23.0f}, {180.0f, 44.0f}},
                             fmt::format("REPAIR (${:.0f} + 1 PASTE)", repCost), true, canRep)) {
            RepairDamagedHardware(ctx, audio);
        }
        y += 102.0f;
    }

    // Card 1: GPU Thermal Paste & Vapor-Chamber Repaste
    const sf::FloatRect c1{{box.position.x + 22.0f, y}, {w, 120.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, c1, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiIcon(target, assets, 13, c1.position.x + 16.0f, c1.position.y + 38.0f, 38.0f);
    DrawUiText(target, assets, "GPU Thermal Paste & Coldplate Repaste", c1.position.x + 68.0f, c1.position.y + 14.0f, 16.5f, kCardTitle);
    DrawUiText(target, assets, "Apply silver compound & torque coldplate (-18C & -22% heat).",
               c1.position.x + 68.0f, c1.position.y + 38.0f, 12.5f, kCardDesc);
    const std::string pStat = (ctx.server.thermalPasteTubes <= 0)
                            ? std::string("0 PASTE TUBES!")
                            : ((ctx.server.thermalPasteShieldTimer > 0.5f)
                               ? fmt::format("SHIELD: {:.0f}s", ctx.server.thermalPasteShieldTimer)
                               : fmt::format("{} TUBES READY", ctx.server.thermalPasteTubes));
    DrawEffectBadges(target, assets, c1.position.x + 68.0f, c1.position.y + 72.0f,
                     {{"-22% Heat (95s)", TextureStyleSpec::SCHEM_BLUE}, {"-1 Paste Tube", TextureStyleSpec::SCHEM_AMBER},
                      {pStat.c_str(), ctx.server.thermalPasteTubes > 0 ? TextureStyleSpec::SCHEM_TAB_CYAN : TextureStyleSpec::SCHEM_RED}});
    if (DrawHearthButton(target, ctx, assets,
                         {{c1.position.x + c1.size.x - 166.0f, c1.position.y + 38.0f}, {150.0f, 44.0f}},
                         ctx.server.thermalPasteTubes > 0 ? "REPASTE GPU" : "NEED PASTE!",
                         ctx.server.thermalPasteTubes > 0, ctx.server.thermalPasteTubes > 0)) {
        StartThermalPasteMinigame(ctx, ctx.server.selectedClusterIdx, audio);
        return;
    }

    y += 134.0f;
    // Card 2: 1U Switch Patch Bay Cable Detangler
    const sf::FloatRect c2{{box.position.x + 22.0f, y}, {w, 120.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, c2, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiIcon(target, assets, 7, c2.position.x + 16.0f, c2.position.y + 38.0f, 38.0f);
    DrawUiText(target, assets, "1U Switch Patch Bay Cable Detangler", c2.position.x + 68.0f, c2.position.y + 14.0f, 16.5f, kCardTitle);
    DrawUiText(target, assets, "Route Cat8/SFP+ trunks for +18% speed & -35% packet drops.",
               c2.position.x + 68.0f, c2.position.y + 38.0f, 12.5f, kCardDesc);
    const std::string cStat = (ctx.server.cableBoostTimer > 0.5f)
                            ? fmt::format("ACTIVE BOOST: {:.0f}s", ctx.server.cableBoostTimer)
                            : std::string("READY");
    DrawEffectBadges(target, assets, c2.position.x + 68.0f, c2.position.y + 72.0f,
                     {{"+18% Output (80s)", TextureStyleSpec::SCHEM_GREEN}, {"-35% Drops", TextureStyleSpec::SCHEM_AMBER},
                      {cStat.c_str(), TextureStyleSpec::SCHEM_TAB_CYAN}});
    if (DrawHearthButton(target, ctx, assets,
                         {{c2.position.x + c2.size.x - 160.0f, c2.position.y + 38.0f}, {144.0f, 44.0f}},
                         "ROUTE CABLES", true, true)) {
        StartCableRoutingMinigame(ctx, false, audio);
        return;
    }
}

void RenderBusTransitModal(sf::RenderTarget& target, GameContext& ctx,
                           const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Metro Express City Shuttle ($3 Pers)", 660.0f, 376.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);
    DrawUiText(target, assets, "Hop across any district in seconds with full Stamina restored!",
               box.position.x + 24.0f, box.position.y + 52.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    struct StopRow { const char* name; const char* sub; };
    static constexpr StopRow kStops[4] = {
        {"NW Tech & Hardware Campus",       "AI Datacenter HQ, Volt & Fin Hardware, Outdoor Fiber Box"},
        {"NE Maplewood Family District",    "Family Home, Maya, Stove & Community Orchard"},
        {"SW ByteMart, Cafe & Bus Hub",     "ByteMart Market, 24h Diner, Artisan Cafe & Transit Hub"},
        {"SE Grand Fountain Park & Clinic", "Animated Wishing Fountain, Koi Pond & Metro Urgent Care"}
    };
    static constexpr sf::Keyboard::Key kStopKeys[4] = {
        sf::Keyboard::Key::Num1, sf::Keyboard::Key::Num2, sf::Keyboard::Key::Num3, sf::Keyboard::Key::Num4
    };

    float y = box.position.y + 84.0f;
    const bool canPay = (ctx.economy.personalMoney + 0.001 >= 3.0);
    for (int i = 0; i < 4; ++i) {
        const sf::FloatRect row{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 60.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, row, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiText(target, assets, kStops[i].name, row.position.x + 14.0f, row.position.y + 10.0f, 15.5f, kCardTitle);
        DrawUiText(target, assets, FormatSpouseText(ctx.profile, kStops[i].sub), row.position.x + 14.0f, row.position.y + 34.0f, 12.0f, kCardDesc);
        const bool keyPick = canPay && !ctx.ui.blockModalInputThisFrame && ctx.input.IsKeyPressed(kStopKeys[i]);
        if (DrawHearthButton(target, ctx, assets,
                             {{row.position.x + row.size.x - 142.0f, row.position.y + 12.0f}, {128.0f, 36.0f}},
                             fmt::format("[{}] RIDE $3", i + 1), canPay, canPay) || keyPick) {
            ctx.input.ConsumeKey(kStopKeys[i]);
            RideMetroBus(ctx, i, audio);
            return;
        }
        y += 68.0f;
    }
}

// ============================================================================
// 4. VENDING MACHINE, FAMILY PHONE, GEAR/HELP, HARDWARE SHOP, BOSS OFFICE
// ============================================================================
void RenderVendingModal(sf::RenderTarget& target, GameContext& ctx,
                        const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Snack & Cold Drink Vending", 780.0f, 520.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    float y = box.position.y + 52.0f;
    struct VendItem {
        int icon;
        const char* codeName;
        const char* desc;
        EffectBadge b1;
        EffectBadge b2;
        EffectBadge b3;
        double price;
    };
    const VendItem items[4] = {
        {0, "[A1] Sparkling Spring Water", "Chilled citrus-mint mineral water for crisp hydration.",
         {"+10 Hunger", {236, 168, 62, 255}}, {"+14 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+5 Mood", TextureStyleSpec::SCHEM_GREEN}, 4.0},
        {1, "[B2] Crunchy Sea-Salt Chips", "Kettle-cooked crunchy golden potato crisps.",
         {"+26 Hunger", {236, 168, 62, 255}}, {"+6 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+6 Mood", TextureStyleSpec::SCHEM_GREEN}, 6.0},
        {2, "[C3] VoltCharge Energy Drink", "Frosted electric-cyan can granting a 30s Sprint Rush.",
         {"+32 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+8 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+30s Sprint", TextureStyleSpec::SCHEM_TAB_CYAN}, 7.0},
        {3, "[D4] Chilled Cedar Bento Box", "Lacquered bento with rice, seared salmon & veggies.",
         {"+40 Hunger", {236, 168, 62, 255}}, {"+16 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}, 9.0}
    };

    static constexpr sf::Keyboard::Key kVendKeys[4] = {
        sf::Keyboard::Key::Num1, sf::Keyboard::Key::Num2, sf::Keyboard::Key::Num3, sf::Keyboard::Key::Num4
    };
    for (int i = 0; i < 4; ++i) {
        const auto& it = items[i];
        const sf::FloatRect card{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 78.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);

        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + 13.0f}, {52.0f, 52.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawFoodIcon(target, assets, it.icon, iBox.position.x + 4.0f, iBox.position.y + 4.0f, 44.0f);

        DrawUiText(target, assets, it.codeName, card.position.x + 74.0f, card.position.y + 8.0f, 15.5f, kCardTitle);
        DrawUiText(target, assets, it.desc, card.position.x + 74.0f, card.position.y + 28.0f, 12.0f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 74.0f, card.position.y + 49.0f, {it.b1, it.b2, it.b3});

        const bool canAfford = (ctx.economy.personalMoney + 0.001 >= it.price);
        const sf::FloatRect btn{{card.position.x + card.size.x - 160.0f, card.position.y + 19.0f}, {144.0f, 38.0f}};
        const bool keyPick = canAfford && !ctx.ui.blockModalInputThisFrame && !ctx.ui.vendingItemStuck &&
                             ctx.input.IsKeyPressed(kVendKeys[i]);
        if (DrawHearthButton(target, ctx, assets, btn, fmt::format("[{}] BUY ${:.0f}", i + 1, it.price), canAfford, canAfford) || keyPick) {
            ctx.input.ConsumeKey(kVendKeys[i]);
            BuyVendingItem(ctx, i, audio);
        }
        y += 84.0f;
    }

    const sf::FloatRect chute{{box.position.x + 22.0f, y + 4.0f}, {box.size.x - 44.0f, 42.0f}};
    DrawNineSlice(target, assets.uiDialogue, chute, 8.0f, 8.0f, 8.0f, 8.0f);
    if (ctx.ui.vendingItemStuck) {
        const bool flash = (static_cast<int>(ctx.ui.uiAnimTime * 6.0f) % 2 == 0);
        DrawRectOutline(target, chute, 2.0f, flash ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::UI_JAM_RED);
        DrawUiText(target, assets,
                   fmt::format("COIL JAMMED! {} dangling on spiral B4!", ctx.ui.vendingStuckName),
                   chute.position.x + 14.0f, chute.position.y + 12.0f, 14.0f, TextureStyleSpec::UI_JAM_RED);
        const sf::FloatRect shakeBtn{{chute.position.x + chute.size.x - 216.0f, chute.position.y + 4.0f}, {208.0f, 34.0f}};
        const bool spaceShake = !ctx.ui.blockModalInputThisFrame && ctx.input.IsKeyPressed(sf::Keyboard::Key::Space);
        if (DrawHearthButton(target, ctx, assets, shakeBtn, "SHAKE MACHINE! [Space]", true, true) || spaceShake) {
            ctx.input.ConsumeKey(sf::Keyboard::Key::Space);
            ShakeStuckVendingMachine(ctx, audio);
        }
    } else {
        const std::string chuteMsg = ctx.ui.vendingLastDispensed.empty()
                                   ? "Select an item above to dispense using Personal Money."
                                   : ctx.ui.vendingLastDispensed;
        const sf::Color chuteCol = ctx.ui.vendingLastFailed ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK;
        DrawUiText(target, assets, chuteMsg, chute.position.x + 14.0f, chute.position.y + 12.0f, 13.5f, chuteCol);
    }

    const float vy = chute.position.y + 48.0f;
    DrawUiText(target, assets, fmt::format("FOOD {:.0f}%", ctx.tech.hunger), box.position.x + 24.0f, vy, 12.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{box.position.x + 106.0f, vy}, {128.0f, 14.0f}}, ctx.tech.hunger / 100.0f, {236, 168, 62, 255});
    DrawUiText(target, assets, fmt::format("ENERGY {:.0f}%", ctx.tech.energy), box.position.x + 258.0f, vy, 12.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{box.position.x + 356.0f, vy}, {128.0f, 14.0f}}, ctx.tech.energy / 100.0f, TextureStyleSpec::SCHEM_BLUE);
    DrawUiText(target, assets, fmt::format("MOOD {:.0f}%", ctx.tech.mood), box.position.x + 510.0f, vy, 12.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{box.position.x + 592.0f, vy}, {150.0f, 14.0f}}, ctx.tech.mood / 100.0f, TextureStyleSpec::SCHEM_GREEN);
}

void RenderFamilyPhoneModal(sf::RenderTarget& target, GameContext& ctx,
                            const AssetPack& assets, const AudioBank& audio) {
    ctx.economy.unreadPhoneAlert = false;
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Family Phone & Home Bills", 700.0f, 566.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    const std::string spName = GetSpouseDisplayName(ctx.profile);
    const auto& spArch = GetSpouseArchetype(ctx.profile.spouseId);
    float y = box.position.y + 52.0f;
    DrawUiText(target, assets, fmt::format("{}  Lv{}/5  |  Happy {:.0f}%",
                                           spName, GetNpcHeartLevel(ctx, NpcBondId::MAYA), ctx.economy.familyHappiness),
               box.position.x + 22.0f, y, 14.0f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{box.position.x + 318.0f, y}, {148.0f, 16.0f}},
                       ctx.economy.familyHappiness / 100.0f, TextureStyleSpec::SCHEM_GREEN);
    DrawUiText(target, assets, fmt::format("Pantry: {}", ctx.economy.groceriesStock),
               box.position.x + 482.0f, y, 14.0f, TextureStyleSpec::UI_MAHOGANY);
    y += 24.0f;

    const std::string homeBondLine = (ctx.economy.homeHarmonyTimer > 0.5f)
        ? fmt::format("Harmony Active ({:.0f}s): {}", ctx.economy.homeHarmonyTimer, spArch.perkTag)
        : ((ctx.economy.daysSinceHomeVisit >= 2)
           ? fmt::format("Homesick (-12% Work): Visit {} at Home", spName)
           : fmt::format("Harmony Perk: {}", spArch.perkTag));
    const sf::Color hbCol = (ctx.economy.homeHarmonyTimer > 0.5f)
        ? sf::Color{24, 128, 58, 255}
        : ((ctx.economy.daysSinceHomeVisit >= 2) ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_MAHOGANY);
    DrawUiText(target, assets, homeBondLine, box.position.x + 22.0f, y, 12.5f, hbCol);
    y += 22.0f;

    // v4.0 True Clipped Scrollable Message Feed (Mouse Wheel + Draggable Scrollbar + Arrow Keys!)
    const sf::FloatRect logRect{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 204.0f}};
    DrawNineSlice(target, assets.uiDialogue, logRect, 12.0f, 12.0f, 12.0f, 12.0f);

    const float itemH = 48.0f;
    const float padV = 10.0f;
    const float contentH = std::max(logRect.size.y - 16.0f,
                                    static_cast<float>(ctx.economy.messages.size()) * itemH + padV * 2.0f);
    const float viewH = logRect.size.y - 16.0f;
    ctx.ui.phoneMaxScrollY = std::max(0.0f, contentH - viewH);

    // Handle smooth wheel & keyboard scrolling inside Family Phone
    if (!ctx.ui.blockModalInputThisFrame) {
        if (std::abs(ctx.input.mouseWheelDelta) > 0.01f && math::RectContains(box, ctx.input.mouseScreenPos)) {
            ctx.ui.phoneScrollY -= ctx.input.mouseWheelDelta * 44.0f * ctx.settings.scrollSensitivity;
        }
        if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Down)) {
            ctx.ui.phoneScrollY += itemH;
        } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Up)) {
            ctx.ui.phoneScrollY -= itemH;
        }
    }

    // Scrollbar track & draggable thumb on right inside logRect
    const sf::FloatRect trackRect{{logRect.position.x + logRect.size.x - 20.0f, logRect.position.y + 10.0f},
                                  {10.0f, logRect.size.y - 20.0f}};
    if (ctx.ui.phoneMaxScrollY > 1.0f) {
        const float thumbRatio = std::clamp(viewH / std::max(1.0f, contentH), 0.16f, 1.0f);
        const float thumbH = std::max(26.0f, trackRect.size.y * thumbRatio);
        const float travel = std::max(1.0f, trackRect.size.y - thumbH);

        if (!ctx.ui.blockModalInputThisFrame) {
            const sf::FloatRect grabZone{{trackRect.position.x - 6.0f, trackRect.position.y},
                                         {trackRect.size.x + 12.0f, trackRect.size.y}};
            if (ctx.input.mouseLeftPressed && math::RectContains(grabZone, ctx.input.mouseScreenPos)) {
                ctx.ui.phoneDraggingScroll = true;
                ctx.input.uiConsumedClick = true;
            }
            if (!ctx.input.mouseLeftDown) {
                ctx.ui.phoneDraggingScroll = false;
            }
            if (ctx.ui.phoneDraggingScroll) {
                const float norm = std::clamp((ctx.input.mouseScreenPos.y - trackRect.position.y - thumbH * 0.5f) / travel,
                                              0.0f, 1.0f);
                ctx.ui.phoneScrollY = norm * ctx.ui.phoneMaxScrollY;
            }
        }
        ctx.ui.phoneScrollY = std::clamp(ctx.ui.phoneScrollY, 0.0f, ctx.ui.phoneMaxScrollY);

        DrawFilledRect(target, trackRect, {210, 190, 158, 220});
        DrawRectOutline(target, trackRect, 1.0f, TextureStyleSpec::UI_MAHOGANY);
        const float scrollNorm = ctx.ui.phoneScrollY / ctx.ui.phoneMaxScrollY;
        const sf::FloatRect thumbRect{{trackRect.position.x + 1.0f, trackRect.position.y + scrollNorm * travel},
                                      {trackRect.size.x - 2.0f, thumbH}};
        DrawFilledRect(target, thumbRect,
                       ctx.ui.phoneDraggingScroll ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::UI_MAHOGANY);
    } else {
        ctx.ui.phoneScrollY = 0.0f;
        ctx.ui.phoneDraggingScroll = false;
    }

    // Clipped inner viewport rendering ALL messages cleanly with zero overflow!
    const sf::FloatRect clipArea{{logRect.position.x + 8.0f, logRect.position.y + 8.0f},
                                 {logRect.size.x - (ctx.ui.phoneMaxScrollY > 1.0f ? 32.0f : 16.0f), viewH}};
    BeginUiClipViewport(target, ctx, clipArea);
    float my = clipArea.position.y + padV - ctx.ui.phoneScrollY;
    for (size_t i = 0; i < ctx.economy.messages.size(); ++i) {
        if (my + itemH >= clipArea.position.y - 8.0f && my <= clipArea.position.y + clipArea.size.y + 8.0f) {
            const auto& m = ctx.economy.messages[i];
            const sf::FloatRect msgCard{{clipArea.position.x + 4.0f, my}, {clipArea.size.x - 8.0f, itemH - 6.0f}};
            DrawFilledRect(target, msgCard, m.positive ? sf::Color{252, 244, 226, 220} : sf::Color{254, 232, 226, 235});
            DrawFilledRect(target, {{msgCard.position.x, msgCard.position.y}, {4.0f, msgCard.size.y}},
                           m.positive ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_JAM_RED);
            const sf::Color col = m.positive ? TextureStyleSpec::UI_INK : TextureStyleSpec::UI_JAM_RED;
            DrawWrappedUiLines(target, assets, fmt::format("[{}] {}", m.sender, m.text),
                               msgCard.position.x + 10.0f, msgCard.position.y + 4.0f,
                               msgCard.size.x - 16.0f, 12.5f, 16.5f, 2, col);
        }
        my += itemH;
    }
    EndUiClipViewport(target, ctx);

    y = logRect.position.y + logRect.size.y + 12.0f;
    const std::string rentStatus = ctx.campaign.mortgagePaidOff
                                 ? "Dream Home Paid Off ($0 Rent Forever)"
                                 : (ctx.economy.rentOverdue
                                    ? fmt::format("OVERDUE Rent: ${:.0f} Pers", ctx.economy.rentDueAmount)
                                    : fmt::format("Rent ${:.0f} Pers due in {:.0f}s", ctx.economy.rentDueAmount, ctx.economy.rentTimerSec));
    DrawUiText(target, assets, rentStatus, box.position.x + 22.0f, y, 15.0f,
               ctx.campaign.mortgagePaidOff ? sf::Color{24, 120, 56, 255}
               : (ctx.economy.rentOverdue ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK));
    y += 26.0f;

    const sf::FloatRect payBtn{{box.position.x + 22.0f, y}, {(box.size.x - 54.0f) * 0.5f, 40.0f}};
    if (DrawHearthButton(target, ctx, assets, payBtn,
                         ctx.campaign.mortgagePaidOff ? "MORTGAGE-FREE" : fmt::format("Pay Rent (${:.0f} Pers)", ctx.economy.rentDueAmount),
                         !ctx.campaign.mortgagePaidOff && ctx.economy.personalMoney >= ctx.economy.rentDueAmount,
                         ctx.economy.rentOverdue)) {
        PayFamilyBillOrGift(ctx, false, audio);
    }
    const sf::FloatRect giftBtn{{payBtn.position.x + payBtn.size.x + 10.0f, y}, {payBtn.size.x, 40.0f}};
    if (DrawHearthButton(target, ctx, assets, giftBtn, "Send Dinner Gift ($30 Pers)",
                         ctx.economy.personalMoney >= 30.0)) {
        PayFamilyBillOrGift(ctx, true, audio);
    }

    y += 50.0f;
    const sf::FloatRect homeStrip{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 84.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, homeStrip, 6.0f, 6.0f, 6.0f, 6.0f);
    const auto& curH = GetHomeTierSpec(ctx.economy.homeUpgradeTier);
    DrawUiText(target, assets, fmt::format("Home Tier {}/4: {}", ctx.economy.homeUpgradeTier, FormatSpouseText(ctx.profile, curH.name)),
               homeStrip.position.x + 14.0f, homeStrip.position.y + 9.0f, 14.5f, kCardTitle);
    if (ctx.economy.homeUpgradeTier < 4) {
        const auto& nxtH = GetHomeTierSpec(ctx.economy.homeUpgradeTier + 1);
        DrawUiText(target, assets, fmt::format("Next: {} ({})", FormatSpouseText(ctx.profile, nxtH.name), FormatSpouseText(ctx.profile, nxtH.perkSummary)),
                   homeStrip.position.x + 14.0f, homeStrip.position.y + 30.0f, 11.5f, kCardDesc);
        const bool canUp = (ctx.economy.personalMoney + 0.001 >= nxtH.costPers);
        if (DrawHearthButton(target, ctx, assets,
                             {{homeStrip.position.x + 14.0f, homeStrip.position.y + 48.0f}, {homeStrip.size.x - 28.0f, 28.0f}},
                             (nxtH.tier == 4)
                                 ? fmt::format("PAY OFF DREAM HOME (${:.0f} PERS)", nxtH.costPers)
                                 : fmt::format("UPGRADE HOME TIER {} (${:.0f} PERS)", nxtH.tier, nxtH.costPers),
                             true, canUp)) {
            BuyHomeUpgrade(ctx, audio);
        }
    } else {
        DrawUiText(target, assets, fmt::format("Debt-Free Willowbrook Dream Home  |  +$30/day Studio Income"),
                   homeStrip.position.x + 14.0f, homeStrip.position.y + 42.0f, 13.0f, kCardGain);
    }
}

void RenderTownMapModal(sf::RenderTarget& target, GameContext& ctx,
                        const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Willowbrook Village Map", 920.0f, 610.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    const SceneMap& extMap = ctx.world.scenes[static_cast<size_t>(SceneId::EXTERIOR_CITY)];
    const float mapCols = static_cast<float>(std::max(1, extMap.cols));
    const float mapRows = static_cast<float>(std::max(1, extMap.rows));

    // Left Parchment Map Frame
    const sf::FloatRect mapBox{{box.position.x + 22.0f, box.position.y + 52.0f}, {622.0f, 526.0f}};
    DrawNineSlice(target, assets.uiDialogue, mapBox, 10.0f, 10.0f, 10.0f, 10.0f);

    const float innerPad = 14.0f;
    const float availW = mapBox.size.x - innerPad * 2.0f;
    const float availH = mapBox.size.y - innerPad * 2.0f - 28.0f;
    const float tilePx = std::min(availW / mapCols, availH / mapRows);
    const float drawW = tilePx * mapCols;
    const float drawH = tilePx * mapRows;
    const float mx0 = std::round(mapBox.position.x + (mapBox.size.x - drawW) * 0.5f);
    const float my0 = std::round(mapBox.position.y + innerPad + (availH - drawH) * 0.5f);

    // Batch village tile overview into one crisp VertexArray draw call
    sf::VertexArray mapVa(sf::PrimitiveType::Triangles);
    auto pushQuad = [&](float x, float y, float w, float h, sf::Color col) {
        mapVa.append(sf::Vertex{{x, y}, col});
        mapVa.append(sf::Vertex{{x + w, y}, col});
        mapVa.append(sf::Vertex{{x + w, y + h}, col});
        mapVa.append(sf::Vertex{{x, y}, col});
        mapVa.append(sf::Vertex{{x + w, y + h}, col});
        mapVa.append(sf::Vertex{{x, y + h}, col});
    };

    for (int ty = 0; ty < extMap.rows; ++ty) {
        for (int tx = 0; tx < extMap.cols; ++tx) {
            const int tid = extMap.GetGround(tx, ty);
            sf::Color c{136, 178, 112, 255}; // Meadow grass
            if (tid >= 91 && tid <= 93) c = {68, 166, 206, 255};          // Willowbrook Canal & Koi Lagoon
            else if (tid >= 4 && tid <= 15) c = {72, 76, 86, 255};        // Ring roads & avenues
            else if (tid == 19) c = {174, 124, 78, 255};                  // Wooden Canal Footbridges
            else if ((tid >= 20 && tid <= 24) || tid == 80 || tid == 81) c = {206, 194, 168, 255}; // Plaza & walks
            else if (tid >= 82 && tid <= 90) c = {190, 178, 152, 255};    // Curbs & edges
            else if (extMap.IsSolidTile(tx, ty)) c = {106, 146, 88, 255}; // Foliage border
            pushQuad(mx0 + static_cast<float>(tx) * tilePx, my0 + static_cast<float>(ty) * tilePx,
                     tilePx + 0.4f, tilePx + 0.4f, c);
        }
    }
    // Building roof footprints on map
    for (const auto& b : ctx.world.buildings) {
        if (b.scene != SceneId::EXTERIOR_CITY) continue;
        sf::Color rc{184, 110, 82, 255};
        if (b.spriteSlot == 0) rc = {52, 138, 178, 255};      // Datacenter HQ cyan roof
        else if (b.spriteSlot == 1) rc = {58, 164, 126, 255}; // Metro Hospital emerald
        else if (b.spriteSlot == 4) rc = {112, 128, 154, 255}; // Hardware shop slate
        else if (b.spriteSlot == 3) rc = {216, 136, 78, 255};  // Family Home terracotta
        pushQuad(mx0 + static_cast<float>(b.tileX) * tilePx,
                 my0 + static_cast<float>(b.tileY) * tilePx,
                 static_cast<float>(b.widthTiles) * tilePx,
                 static_cast<float>(b.heightTiles) * tilePx, rc);
    }
    if (mapVa.getVertexCount() > 0) target.draw(mapVa);
    DrawRectOutline(target, {{mx0, my0}, {drawW, drawH}}, 2.0f, TextureStyleSpec::UI_MAHOGANY);

    struct LandmarkDef {
        const char* name;
        sf::Vector2f tilePos;
        sf::Color col;
    };
    static constexpr std::array<LandmarkDef, 9> kLandmarks = {{
        {"AI Datacenter HQ",    {17.0f, 17.5f}, TextureStyleSpec::SCHEM_TAB_CYAN},
        {"Volt & Fin Hardware", {33.0f, 17.5f}, TextureStyleSpec::SCHEM_BLUE},
        {"Family Home",         {61.5f, 15.5f}, TextureStyleSpec::SCHEM_AMBER},
        {"ByteMart & Diner",    {16.0f, 40.5f}, {238, 142, 74, 255}},
        {"Parisian Cafe",       {29.0f, 39.5f}, {228, 118, 110, 255}},
        {"Fountain Square",     {41.0f, 41.5f}, {92, 198, 232, 255}},
        {"Willowbrook Canal",   {52.0f, 39.5f}, {64, 182, 224, 255}},
        {"Metro Hospital",      {66.0f, 41.5f}, TextureStyleSpec::SCHEM_GREEN},
        {"Village Bus Stop",    {36.0f, 29.0f}, TextureStyleSpec::SCHEM_VIOLET}
    }};

    auto tileToMapPx = [&](sf::Vector2f tilePos) -> sf::Vector2f {
        return {mx0 + tilePos.x * tilePx, my0 + tilePos.y * tilePx};
    };

    // Click anywhere directly on map to place custom pin!
    const sf::FloatRect mapArea{{mx0, my0}, {drawW, drawH}};
    if (!ctx.ui.blockModalInputThisFrame && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick &&
        math::RectContains(mapArea, ctx.input.mouseScreenPos)) {
        const float tx = (ctx.input.mouseScreenPos.x - mx0) / tilePx;
        const float ty = (ctx.input.mouseScreenPos.y - my0) / tilePx;
        ctx.ui.mapPinActive = true;
        ctx.ui.mapPinWorldPos = {tx * 32.0f, ty * 32.0f};
        ctx.ui.mapPinLabel = "Custom Pin";
        for (const auto& lm : kLandmarks) {
            if (math::Distance({tx, ty}, lm.tilePos) < 4.5f) {
                ctx.ui.mapPinWorldPos = {lm.tilePos.x * 32.0f, lm.tilePos.y * 32.0f};
                ctx.ui.mapPinLabel = lm.name;
                break;
            }
        }
        ctx.input.uiConsumedClick = true;
        audio.PlayClick();
    }

    // Draw landmark pins directly on map
    for (const auto& lm : kLandmarks) {
        const sf::Vector2f p = tileToMapPx(lm.tilePos);
        DrawFilledRect(target, {{p.x - 5.0f, p.y - 5.0f}, {10.0f, 10.0f}}, TextureStyleSpec::OUTLINE_PLUM);
        DrawFilledRect(target, {{p.x - 3.5f, p.y - 3.5f}, {7.0f, 7.0f}}, lm.col);
    }

    // Draw active custom pin if set
    if (ctx.ui.mapPinActive) {
        const sf::Vector2f pp = tileToMapPx({ctx.ui.mapPinWorldPos.x / 32.0f, ctx.ui.mapPinWorldPos.y / 32.0f});
        const float pr = 8.0f + std::sin(ctx.ui.uiAnimTime * 5.0f) * 2.0f;
        DrawRectOutline(target, {{pp.x - pr, pp.y - pr}, {pr * 2.0f, pr * 2.0f}}, 2.0f, TextureStyleSpec::SCHEM_TAB_CYAN);
    }

    // Draw live pulsing Player Marker (maps interior scenes to their building exterior door!)
    sf::Vector2f playerTile = {ctx.tech.pos.x / 32.0f, ctx.tech.pos.y / 32.0f};
    if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) playerTile = {17.0f, 17.0f};
    else if (ctx.world.activeScene == SceneId::INTERIOR_HARDWARE_SHOP) playerTile = {33.0f, 17.0f};
    else if (ctx.world.activeScene == SceneId::INTERIOR_HOME) playerTile = {61.5f, 15.0f};
    else if (ctx.world.activeScene == SceneId::INTERIOR_RETAIL_DINER) playerTile = {16.0f, 40.0f};
    else if (ctx.world.activeScene == SceneId::INTERIOR_CLINIC) playerTile = {66.0f, 41.0f};
    const sf::Vector2f plPx = tileToMapPx(playerTile);
    const float pPulse = 6.0f + std::sin(ctx.ui.uiAnimTime * 6.0f) * 2.0f;
    DrawFilledRect(target, {{plPx.x - pPulse, plPx.y - pPulse}, {pPulse * 2.0f, pPulse * 2.0f}}, {255, 255, 255, 180});
    DrawFilledRect(target, {{plPx.x - 4.0f, plPx.y - 4.0f}, {8.0f, 8.0f}}, TextureStyleSpec::UI_JAM_RED);
    DrawRectOutline(target, {{plPx.x - 5.0f, plPx.y - 5.0f}, {10.0f, 10.0f}}, 1.5f, sf::Color::White);

    // Legend strip below map canvas
    DrawUiText(target, assets, "Click any landmark or spot on the map to set a compass pin",
               mapBox.position.x + 16.0f, mapBox.position.y + mapBox.size.y - 26.0f, 12.0f, TextureStyleSpec::UI_MAHOGANY);

    // Right Landmark Quick-Pin Sidebar
    const float sideX = mapBox.position.x + mapBox.size.x + 14.0f;
    const float sideW = box.position.x + box.size.x - 22.0f - sideX;
    float sy = box.position.y + 54.0f;
    DrawUiText(target, assets, "LANDMARKS", sideX + 4.0f, sy, 14.0f, TextureStyleSpec::UI_MAHOGANY);
    sy += 26.0f;
    for (const auto& lm : kLandmarks) {
        const bool isPinned = ctx.ui.mapPinActive && (ctx.ui.mapPinLabel == lm.name);
        const sf::FloatRect lb{{sideX, sy}, {sideW, 38.0f}};
        if (DrawHearthButton(target, ctx, assets, lb, lm.name, true, isPinned)) {
            if (isPinned) {
                ctx.ui.mapPinActive = false;
                ctx.ui.mapPinLabel.clear();
            } else {
                ctx.ui.mapPinActive = true;
                ctx.ui.mapPinWorldPos = {lm.tilePos.x * 32.0f, lm.tilePos.y * 32.0f};
                ctx.ui.mapPinLabel = lm.name;
            }
            audio.PlayClick();
        }
        DrawFilledRect(target, {{lb.position.x + 8.0f, lb.position.y + 13.0f}, {10.0f, 10.0f}}, lm.col);
        sy += 44.0f;
    }

    if (ctx.ui.mapPinActive) {
        if (DrawHearthButton(target, ctx, assets, {{sideX, sy + 8.0f}, {sideW, 36.0f}}, "Clear Pin", true, false)) {
            ctx.ui.mapPinActive = false;
            ctx.ui.mapPinLabel.clear();
            audio.PlayClick();
        }
    }
}

void RenderControlSettingsModal(sf::RenderTarget& target, GameContext& ctx,
                                const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Control Settings", 820.0f, 540.0f);
    if (mf.closed) {
        ctx.ui.rebindingActionIdx = -1;
        return;
    }
    const sf::FloatRect box = mf.box;

    struct BindSlot {
        const char* label;
        sf::Keyboard::Key* keyPtr;
    };
    std::array<BindSlot, 12> slots = {{
        {"Move Up",       &ctx.settings.keys.moveUp},
        {"Move Down",     &ctx.settings.keys.moveDown},
        {"Move Left",     &ctx.settings.keys.moveLeft},
        {"Move Right",    &ctx.settings.keys.moveRight},
        {"Interact",      &ctx.settings.keys.interact},
        {"Sprint",        &ctx.settings.keys.sprint},
        {"Town Map",      &ctx.settings.keys.openMap},
        {"Family Phone",  &ctx.settings.keys.openPhone},
        {"Goals",         &ctx.settings.keys.openGoals},
        {"Gear",          &ctx.settings.keys.openGear},
        {"Trophies",      &ctx.settings.keys.openTrophies},
        {"Pause Menu",    &ctx.settings.keys.openPause}
    }};

    // Listen for next key press when actively rebinding a slot
    if (ctx.ui.rebindingActionIdx >= 0 && ctx.ui.rebindingActionIdx < 12) {
        if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape)) {
            ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
            ctx.ui.rebindingActionIdx = -1;
            audio.PlayClick();
        } else {
            for (int k = 0; k < static_cast<int>(sf::Keyboard::KeyCount); ++k) {
                const auto kc = static_cast<sf::Keyboard::Key>(k);
                if (ctx.input.IsKeyPressed(kc)) {
                    ctx.input.ConsumeKey(kc);
                    sf::Keyboard::Key oldKey = *slots[static_cast<size_t>(ctx.ui.rebindingActionIdx)].keyPtr;
                    // Swap cleanly if another action already uses this key
                    for (int other = 0; other < 12; ++other) {
                        if (other != ctx.ui.rebindingActionIdx && *slots[static_cast<size_t>(other)].keyPtr == kc) {
                            *slots[static_cast<size_t>(other)].keyPtr = oldKey;
                        }
                    }
                    *slots[static_cast<size_t>(ctx.ui.rebindingActionIdx)].keyPtr = kc;
                    ctx.ui.rebindingActionIdx = -1;
                    SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
                    audio.PlayCoin();
                    break;
                }
            }
        }
    }

    const float colGap = 20.0f;
    const float colW = (box.size.x - 44.0f - colGap) * 0.5f;
    const float y0 = box.position.y + 58.0f;

    for (int i = 0; i < 12; ++i) {
        const int col = i / 6;
        const int row = i % 6;
        const float rx = box.position.x + 22.0f + static_cast<float>(col) * (colW + colGap);
        const float ry = y0 + static_cast<float>(row) * 52.0f;
        const sf::FloatRect rowRect{{rx, ry}, {colW, 44.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, rowRect, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiText(target, assets, slots[static_cast<size_t>(i)].label,
                   rowRect.position.x + 14.0f, rowRect.position.y + 13.0f, 14.5f, kCardTitle);

        const bool capturing = (ctx.ui.rebindingActionIdx == i);
        const std::string keyLbl = capturing
                                   ? std::string("Press Key...")
                                   : std::string(KeyToShortName(*slots[static_cast<size_t>(i)].keyPtr));
        const sf::FloatRect btn{{rowRect.position.x + rowRect.size.x - 126.0f, rowRect.position.y + 6.0f}, {114.0f, 32.0f}};
        if (DrawHearthButton(target, ctx, assets, btn, keyLbl, true, capturing)) {
            ctx.ui.rebindingActionIdx = capturing ? -1 : i;
            audio.PlayClick();
        }
    }

    // Bottom preferences row: Coach Mark Spotlights toggle, Scroll Speed, Reset Defaults
    const float botY = box.position.y + box.size.y - 124.0f;
    const sf::FloatRect prefCard{{box.position.x + 22.0f, botY}, {box.size.x - 44.0f, 102.0f}};
    DrawNineSlice(target, assets.uiDialogue, prefCard, 10.0f, 10.0f, 10.0f, 10.0f);

    const sf::FloatRect spotBtn{{prefCard.position.x + 16.0f, prefCard.position.y + 16.0f}, {250.0f, 38.0f}};
    if (DrawHearthButton(target, ctx, assets, spotBtn,
                         ctx.settings.tutorialSpotlightsEnabled ? "Spotlight Tutorials: ON" : "Spotlight Tutorials: OFF",
                         true, ctx.settings.tutorialSpotlightsEnabled)) {
        ctx.settings.tutorialSpotlightsEnabled = !ctx.settings.tutorialSpotlightsEnabled;
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }

    const sf::FloatRect scrBtn{{spotBtn.position.x + spotBtn.size.x + 12.0f, prefCard.position.y + 16.0f}, {228.0f, 38.0f}};
    if (DrawHearthButton(target, ctx, assets, scrBtn,
                         fmt::format("Scroll Speed: {:.1f}x", ctx.settings.scrollSensitivity), true, false)) {
        ctx.settings.scrollSensitivity = (ctx.settings.scrollSensitivity < 0.8f) ? 1.0f
                                       : ((ctx.settings.scrollSensitivity < 1.3f) ? 1.5f : 0.6f);
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }

    const sf::FloatRect rstBtn{{prefCard.position.x + prefCard.size.x - 196.0f, prefCard.position.y + 16.0f}, {180.0f, 38.0f}};
    if (DrawHearthButton(target, ctx, assets, rstBtn, "Reset Defaults", true, false)) {
        ctx.settings.keys = KeyBindings{};
        ctx.settings.scrollSensitivity = 1.0f;
        ctx.settings.tutorialSpotlightsEnabled = true;
        ctx.ui.rebindingActionIdx = -1;
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }

    DrawUiText(target, assets, "Click any keybind slot to rebind  |  Press Esc to cancel capture",
               prefCard.position.x + 18.0f, prefCard.position.y + 68.0f, 12.5f, TextureStyleSpec::UI_MAHOGANY);
}

void RenderGearAndHelpModal(sf::RenderTarget& target, GameContext& ctx,
                            const AssetPack& assets, const AudioBank& audio, bool isHelp) {
    if (isHelp) {
        RenderControlSettingsModal(target, ctx, assets, audio);
        return;
    }

    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Technician Gear & Perks", 740.0f, 470.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    // Minimalist Technician Profile & Live Modifiers Header Strip
    const sf::FloatRect hdr{{box.position.x + 22.0f, box.position.y + 50.0f}, {box.size.x - 44.0f, 82.0f}};
    DrawNineSlice(target, assets.uiDialogue, hdr, 10.0f, 10.0f, 10.0f, 10.0f);
    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    DrawPortraitBust(target, assets, cid, cid, ctx.tech.moodBracket == MoodBracket::HAPPY ? 1 : 0,
                     {{hdr.position.x + 12.0f, hdr.position.y + 11.0f}, {60.0f, 60.0f}}, true);
    const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(cid)];
    DrawUiText(target, assets, fmt::format("{}  -  {}", ctx.profile.playerName, arch.title),
               hdr.position.x + 84.0f, hdr.position.y + 14.0f, 16.0f, TextureStyleSpec::UI_INK);
    const char* moodLbl = (ctx.tech.moodBracket == MoodBracket::HAPPY) ? "HAPPY"
                        : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? "NEUTRAL" : "BURNOUT");
    DrawEffectBadges(target, assets, hdr.position.x + 84.0f, hdr.position.y + 44.0f, {
        {moodLbl, ctx.tech.moodBracket == MoodBracket::HAPPY ? TextureStyleSpec::SCHEM_GREEN
                  : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_RED)},
        {arch.perkTag, TextureStyleSpec::SCHEM_TAB_CYAN}
    });
    DrawUiText(target, assets, fmt::format("Walk {:.2f}x  |  Work {:.2f}x", ctx.tech.walkSpeedMult, ctx.tech.workSpeedMult),
               hdr.position.x + hdr.size.x - 210.0f, hdr.position.y + 18.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    // 2x2 Visual Equipment Cards Grid
    struct GearCardSpec {
        int iconIdx;
        const char* title;
        const char* stat;
        int lv;
        int maxLv;
    };
    const auto& g = ctx.tech.gear;
    const std::array<GearCardSpec, 4> cards = {{
        {11, "Speed Sneakers",        "+15% Walk & Sprint per Lv", g.runningShoesLv, 2},
        {13, "Electric Torque Driver","+25% Repair Speed per Lv",  g.electricDriverLv, 2},
        {10, "ANC Headphones",        "Blocks Server Fan Stress",  g.ancHeadphones ? 1 : 0, 1},
        {2,  "Ergonomic Back Brace",  "Passive Energy Recovery",   g.ergonomicChair ? 1 : 0, 1}
    }};

    const float gap = 14.0f;
    const float cw = (box.size.x - 44.0f - gap) * 0.5f;
    const float ch = 136.0f;
    const float gy0 = hdr.position.y + hdr.size.y + 16.0f;
    for (int i = 0; i < 4; ++i) {
        const auto& c = cards[static_cast<size_t>(i)];
        const bool owned = (c.lv > 0);
        const sf::FloatRect cr{{box.position.x + 22.0f + static_cast<float>(i % 2) * (cw + gap),
                                gy0 + static_cast<float>(i / 2) * (ch + gap)},
                               {cw, ch}};
        DrawNineSlice(target, owned ? assets.uiSlotSelected : assets.uiSlotNormal, cr, 6.0f, 6.0f, 6.0f, 6.0f);

        const sf::FloatRect iBox{{cr.position.x + 14.0f, cr.position.y + 18.0f}, {52.0f, 52.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiIcon(target, assets, c.iconIdx, iBox.position.x + 10.0f, iBox.position.y + 10.0f, 32.0f);

        DrawUiText(target, assets, c.title, cr.position.x + 78.0f, cr.position.y + 18.0f, 15.5f, kCardTitle);
        DrawUiText(target, assets, c.stat, cr.position.x + 78.0f, cr.position.y + 42.0f, 12.5f, kCardDesc);

        // Level progress pips + status pill
        for (int p = 0; p < c.maxLv; ++p) {
            const sf::FloatRect pip{{cr.position.x + 78.0f + static_cast<float>(p) * 34.0f, cr.position.y + 72.0f}, {26.0f, 10.0f}};
            DrawFilledRect(target, pip, (p < c.lv) ? TextureStyleSpec::SCHEM_GREEN : sf::Color{44, 36, 46, 200});
            DrawRectOutline(target, pip, 1.0f, TextureStyleSpec::OUTLINE_PLUM);
        }
        const std::string tag = (c.lv >= c.maxLv) ? "EQUIPPED"
                              : (c.lv > 0 ? fmt::format("LV {}/{} (ByteMart)", c.lv, c.maxLv) : "BUY AT BYTEMART");
        DrawUiText(target, assets, tag, cr.position.x + 16.0f, cr.position.y + cr.size.y - 26.0f, 12.0f,
                   (c.lv >= c.maxLv) ? kCardGain : TextureStyleSpec::SCHEM_AMBER);
    }
}

void RenderHardwareShopModal(sf::RenderTarget& target, GameContext& ctx,
                             const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Volt & Fin Server Hardware & Spare Parts", 780.0f, 584.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 294.0f, box.position.y + 12.0f, true, ctx.economy.companyMoney);

    const sf::FloatRect speech{{box.position.x + 22.0f, box.position.y + 48.0f}, {box.size.x - 44.0f, 70.0f}};
    DrawNineSlice(target, assets.uiDialogue, speech, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawUiText(target, assets, "\"Check my Daily Binned Deal & Backroom Shortage Bypass when suppliers run dry!\"",
               speech.position.x + 16.0f, speech.position.y + 12.0f, 13.5f, TextureStyleSpec::UI_INK);
    DrawUiText(target, assets,
               fmt::format("IN STOCK:  {} Breaker Fuses   |   {} Paste Tubes   |   {} Fiber Patch Kits",
                           ctx.server.spareFuses, ctx.server.thermalPasteTubes, ctx.server.fiberPatchKits),
               speech.position.x + 16.0f, speech.position.y + 39.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    // v3.1 Marcus Essential Specials Strip: Daily Binned Deal + Global Chip Shortage Bypass!
    const float specY = speech.position.y + speech.size.y + 10.0f;
    const float halfSpecW = (box.size.x - 54.0f) * 0.5f;
    static constexpr const char* kDealLbls[3] = {
        "Binned Core Crate ($95C)",
        "Spare Bundle: 2F/2P/1K ($32C)",
        "Air Can + 2 Fiber Kits ($18C)"
    };
    const int dKind = std::clamp(ctx.economy.marcusDailyDealKind % 3, 0, 2);
    const std::string dealBtnTxt = ctx.economy.marcusDailyDealUsedToday
        ? std::string("Daily Deal Claimed (Tomorrow)")
        : fmt::format("DEAL: {}", kDealLbls[dKind]);
    if (DrawHearthButton(target, ctx, assets, {{box.position.x + 22.0f, specY}, {halfSpecW, 44.0f}},
                         dealBtnTxt, !ctx.economy.marcusDailyDealUsedToday, !ctx.economy.marcusDailyDealUsedToday)) {
        BuyMarcusDailyDeal(ctx, audio);
    }

    const bool hasShortage = (ctx.server.activeShortage != SupplyShortageKind::NONE);
    const std::string bypassTxt = hasShortage
        ? (ctx.economy.marcusShortageBypassUsedToday
           ? std::string("Backroom Stash Empty Today")
           : std::string("BYPASS SHORTAGE ($25 CORP)!"))
        : std::string("No Active Shortage Today");
    if (DrawHearthButton(target, ctx, assets,
                         {{box.position.x + 22.0f + halfSpecW + 10.0f, specY}, {halfSpecW, 44.0f}},
                         bypassTxt, hasShortage && !ctx.economy.marcusShortageBypassUsedToday,
                         hasShortage && !ctx.economy.marcusShortageBypassUsedToday)) {
        UseMarcusShortageBypass(ctx, audio);
    }

    // 3 Spare Parts Pack Cards side-by-side (Essential survival inventory!)
    const float y0 = specY + 54.0f;
    const float pw = (box.size.x - 64.0f) / 3.0f;
    struct PartCard { int icon; const char* title; const char* sub; double basePrice; int stock; int kind; };
    const PartCard parts[3] = {
        {14, "3x Breaker Fuses",  "Resets tripped PSU panels",     22.0, ctx.server.spareFuses, 0},
        {13, "3x Thermal Paste",  "GPU repaste & burnout repair",  20.0, ctx.server.thermalPasteTubes, 1},
        { 7, "3x Fiber Kits",     "Re-crimps slipped fiber trunk", 18.0, ctx.server.fiberPatchKits, 2}
    };
    const float saleMult = GetFinalUpgradeCostMultiplier(ctx);
    for (int i = 0; i < 3; ++i) {
        const auto& pt = parts[i];
        const double price = std::round(pt.basePrice * static_cast<double>(saleMult));
        const sf::FloatRect pr{{box.position.x + 22.0f + static_cast<float>(i) * (pw + 10.0f), y0}, {pw, 126.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, pr, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiIcon(target, assets, pt.icon, pr.position.x + 12.0f, pr.position.y + 12.0f, 24.0f);
        DrawUiText(target, assets, pt.title, pr.position.x + 42.0f, pr.position.y + 13.0f, 14.5f, kCardTitle);
        DrawUiText(target, assets, pt.sub, pr.position.x + 12.0f, pr.position.y + 42.0f, 11.5f, kCardDesc);
        DrawUiText(target, assets, fmt::format("Stocked: {}", pt.stock), pr.position.x + 12.0f, pr.position.y + 62.0f, 12.5f,
                   pt.stock == 0 ? TextureStyleSpec::SCHEM_RED : kCardGain);
        const bool canBuy = (ctx.economy.companyMoney + 0.001 >= price) || (ctx.economy.companyDebt + price <= 500.0);
        if (DrawHearthButton(target, ctx, assets, {{pr.position.x + 12.0f, pr.position.y + 84.0f}, {pr.size.x - 24.0f, 32.0f}},
                             fmt::format("BUY  ${:.0f} CORP", price), canBuy, pt.stock == 0)) {
            BuySparePartPack(ctx, pt.kind, audio);
        }
    }

    const float y = y0 + 142.0f;
    float crateMult = GetFinalUpgradeCostMultiplier(ctx);
    if (GetNpcHeartLevel(ctx, NpcBondId::MERCHANTS) >= 2) crateMult *= 0.88f;
    const float crateCost = std::round(GetEffectiveUpgradeCost(125.0f, ctx.profile.difficulty) * crateMult);
    const float kitCost = GetEffectiveUpgradeCost(40.0f, ctx.profile.difficulty);
    const sf::FloatRect b0{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 50.0f}};
    if (DrawHearthButton(target, ctx, assets, b0,
                         fmt::format("Dispatch Bulk Hardware Crate (${:.0f} Corp) -> Ships to Datacenter Mat", crateCost),
                         true, ctx.economy.companyMoney + 0.001 >= static_cast<double>(crateCost))) {
        BuyHardwareCrateDelivery(ctx, audio);
    }

    const sf::FloatRect b1{{box.position.x + 22.0f, y + 60.0f}, {(box.size.x - 56.0f) * 0.58f, 50.0f}};
    if (DrawHearthButton(target, ctx, assets, b1,
                         fmt::format("Pro Air & Fiber Kit (${:.0f} Corp) -> -70% Dust", kitCost),
                         true, ctx.economy.companyMoney + 0.001 >= static_cast<double>(kitCost))) {
        BuyDustServiceKit(ctx, audio);
    }
    const sf::FloatRect b2{{b1.position.x + b1.size.x + 12.0f, y + 60.0f}, {(box.size.x - 56.0f) * 0.42f, 50.0f}};
    if (DrawHearthButton(target, ctx, assets, b2,
                         fmt::format("Portable Air Can ($14) -> Bag {}/5", CountInventoryUsedSlots(ctx)),
                         HasFreeInventorySlot(ctx), HasFreeInventorySlot(ctx) && ctx.economy.companyMoney >= 14.0)) {
        BuyPortableAirCan(ctx, audio);
    }

    DrawUiText(target, assets, "Tip: Higher Clusters, Clocks & Contracts require matching Room Tiers, PSU & Cooling!",
               box.position.x + 22.0f, y + 120.0f, 13.0f, TextureStyleSpec::UI_INK);
}

void RenderBossOfficeModal(sf::RenderTarget& target, GameContext& ctx,
                           const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Mr. Hale - Chief Technology Officer", 740.0f, 444.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    const sf::FloatRect speech{{box.position.x + 22.0f, box.position.y + 50.0f}, {box.size.x - 44.0f, 88.0f}};
    DrawNineSlice(target, assets.uiDialogue, speech, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawUiText(target, assets,
               ctx.economy.bossStandupPending
                   ? "\"Morning! Brief me on today's roadmap or payroll caps your shift grade at B!\""
                   : "\"Keep uptime green and tokens flowing. Hit milestones for capital grants!\"",
               speech.position.x + 16.0f, speech.position.y + 14.0f, 14.5f,
               ctx.economy.bossStandupPending ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK);
    DrawUiText(target, assets, fmt::format("Grants: {}/3  |  REQ: {:.0f}  |  Standup: {}",
                                           ctx.economy.bossGrantStage, ctx.server.totalRequestsIn,
                                           ctx.economy.bossStandupPending ? "DUE NOW!" : "LOGGED"),
               speech.position.x + 16.0f, speech.position.y + 48.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    // v3.1 Daily Executive CTO Standup 2-Choice Pitch Strip!
    const float stY = speech.position.y + speech.size.y + 12.0f;
    const bool standupOpen = ctx.economy.bossStandupPending || (ctx.economy.lastStandupDay < ctx.economy.dayNumber);
    const sf::FloatRect stCard{{box.position.x + 22.0f, stY}, {box.size.x - 44.0f, 86.0f}};
    DrawNineSlice(target, standupOpen ? assets.uiSlotSelected : assets.uiSlotNormal, stCard, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiText(target, assets,
               standupOpen ? "DAILY EXECUTIVE STANDUP (+$15 Pers + Choose Bonus):"
                           : "TODAY'S STANDUP COMPLETE (Synergy Pay or Client Rush Active!)",
               stCard.position.x + 14.0f, stCard.position.y + 9.0f, 13.5f,
               standupOpen ? TextureStyleSpec::UI_INK : kCardGain);
    const float hBtnW = (stCard.size.x - 38.0f) * 0.5f;
    if (DrawHearthButton(target, ctx, assets,
                         {{stCard.position.x + 14.0f, stCard.position.y + 36.0f}, {hBtnW, 38.0f}},
                         "Pitch Synergy (+15% Shift Pay)", standupOpen, standupOpen)) {
        ResolveBossStandup(ctx, true, audio);
    }
    if (DrawHearthButton(target, ctx, assets,
                         {{stCard.position.x + 24.0f + hBtnW, stCard.position.y + 36.0f}, {hBtnW, 38.0f}},
                         "Pitch Rush Demo (+25% $/TOK 45s)", standupOpen, standupOpen)) {
        ResolveBossStandup(ctx, false, audio);
    }

    const float y = stCard.position.y + stCard.size.y + 14.0f;
    const char* grantLbl = (ctx.economy.bossGrantStage == 0)
                         ? "Claim Sign-On Grant (+$90 Corp Capital & +$45 Personal Bonus)"
                         : ((ctx.economy.bossGrantStage == 1)
                            ? "Claim 500 REQ Milestone Grant (+$160 Corp & +$70 Personal)"
                            : ((ctx.economy.bossGrantStage == 2)
                               ? "Claim Scale-Up C2/2200 REQ Grant (+$300 Corp & +$110 Pers)"
                               : "All CTO Grants Claimed (Outstanding Service!)"));
    const sf::FloatRect gBtn{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 48.0f}};
    if (DrawHearthButton(target, ctx, assets, gBtn, grantLbl, ctx.economy.bossGrantStage < 3, true)) {
        InteractBossBonus(ctx, 0, audio);
    }

    const std::string pepLbl = (ctx.economy.bossPepCooldown > 0.5f)
                             ? fmt::format("Executive Mentorship Chat (Cooldown {:.0f}s)", ctx.economy.bossPepCooldown)
                             : std::string("Executive Mentorship & Pep Talk -> +16 Mood, +12 Energy, -15 Stress");
    const sf::FloatRect pBtn{{box.position.x + 22.0f, y + 60.0f}, {box.size.x - 44.0f, 48.0f}};
    if (DrawHearthButton(target, ctx, assets, pBtn, pepLbl, true, ctx.economy.bossPepCooldown <= 0.5f)) {
        InteractBossBonus(ctx, 1, audio);
    }
}

void RenderAchievementsModal(sf::RenderTarget& target, GameContext& ctx,
                             const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Trophies & Milestones (22)", 1020.0f, 624.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    const int unlockedCount = CountUnlockedAchievements(ctx.progression);
    const int totalCount = static_cast<int>(AchievementId::COUNT);
    const float ratio = static_cast<float>(unlockedCount) / static_cast<float>(std::max(1, totalCount));

    const std::string progTxt = fmt::format("UNLOCKED {} / {}", unlockedCount, totalCount);
    DrawUiText(target, assets, progTxt, box.position.x + 24.0f, box.position.y + 48.0f, 15.0f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets,
                       {{box.position.x + 178.0f, box.position.y + 48.0f}, {box.size.x - 294.0f, 18.0f}},
                       ratio, TextureStyleSpec::SCHEM_AMBER);
    const std::string pctTxt = fmt::format("{}%", static_cast<int>(std::round(ratio * 100.0f)));
    DrawUiText(target, assets, pctTxt, box.position.x + box.size.x - 102.0f, box.position.y + 48.0f, 15.0f, TextureStyleSpec::UI_MAHOGANY);

    const auto& defs = GetAchievements();
    const float gridX0 = box.position.x + 18.0f;
    const float gridY0 = box.position.y + 76.0f;
    const float colGap = 10.0f;
    const float colW = std::floor((box.size.x - 36.0f - colGap * 2.0f) / 3.0f);
    const float cardH = 58.0f;
    const float rowStep = 65.0f;

    for (int i = 0; i < totalCount; ++i) {
        const auto& def = defs[static_cast<size_t>(i)];
        const bool unlocked = IsAchievementUnlocked(ctx.progression, def.id);
        const int col = i % 3;
        const int row = i / 3;
        const sf::FloatRect card{
            {gridX0 + static_cast<float>(col) * (colW + colGap),
             gridY0 + static_cast<float>(row) * rowStep},
            {colW, cardH}
        };

        DrawNineSlice(target, unlocked ? assets.uiSlotSelected : assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);

        const sf::FloatRect medal{{card.position.x + 8.0f, card.position.y + 12.0f}, {32.0f, 32.0f}};
        DrawFilledRect(target, medal, unlocked ? sf::Color{245, 178, 48, 255} : sf::Color{44, 38, 48, 220});
        DrawRectOutline(target, medal, 2.0f, unlocked ? TextureStyleSpec::OUTLINE_WOOD : TextureStyleSpec::UI_CARAMEL);
        const char* glyph = unlocked ? "OK" : "--";
        const float gw = MeasureUiTextW(assets, glyph, 11.5f);
        DrawUiText(target, assets, glyph, medal.position.x + (medal.size.x - gw) * 0.5f,
                   medal.position.y + 9.0f, 11.5f, unlocked ? TextureStyleSpec::UI_INK : sf::Color{170, 158, 148, 255});

        const sf::Color titleCol = unlocked ? sf::Color{255, 252, 236, 255} : kCardTitle;
        const sf::Color reqCol = unlocked ? sf::Color{251, 234, 198, 255} : kCardDesc;
        DrawUiText(target, assets, def.title, card.position.x + 46.0f, card.position.y + 8.0f, 12.5f, titleCol);
        DrawUiText(target, assets, def.requirement, card.position.x + 46.0f, card.position.y + 31.0f, 10.0f, reqCol);

        std::string badgeStr;
        if (def.rewardCorp > 0.5 && def.rewardPers > 0.5) {
            badgeStr = fmt::format("+${:.0f}/+${:.0f}", def.rewardCorp, def.rewardPers);
        } else if (def.rewardCorp > 0.5) {
            badgeStr = fmt::format("+${:.0f}C", def.rewardCorp);
        } else {
            badgeStr = fmt::format("+${:.0f}P", def.rewardPers);
        }
        const float bw = MeasureUiTextW(assets, badgeStr, 10.5f) + 10.0f;
        const sf::FloatRect pill{{card.position.x + card.size.x - bw - 6.0f, card.position.y + 7.0f}, {bw, 18.0f}};
        DrawFilledRect(target, pill, unlocked ? sf::Color{26, 112, 58, 240} : sf::Color{32, 24, 34, 215});
        DrawRectOutline(target, pill, 1.0f, unlocked ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_AMBER_BTN);
        DrawUiText(target, assets, badgeStr, pill.position.x + 5.0f, pill.position.y + 3.0f, 10.5f,
                   unlocked ? sf::Color::White : TextureStyleSpec::UI_AMBER_BTN);
    }
}

void DrawWrappedUiLines(sf::RenderTarget& target, const AssetPack& assets, const std::string& text,
                        float x, float y, float maxW, float fontSize, float lineStep, int maxLines, sf::Color col) {
    std::string curLine;
    int lineCount = 0;
    size_t pos = 0;
    while (pos < text.size() && lineCount < maxLines) {
        size_t sp = text.find(' ', pos);
        if (sp == std::string::npos) sp = text.size();
        const std::string word = text.substr(pos, sp - pos);
        const std::string cand = curLine.empty() ? word : (curLine + " " + word);
        if (!curLine.empty() && MeasureUiTextW(assets, cand, fontSize) > maxW) {
            DrawUiText(target, assets, curLine, x, y + static_cast<float>(lineCount) * lineStep, fontSize, col);
            ++lineCount;
            curLine = word;
        } else {
            curLine = cand;
        }
        pos = (sp < text.size()) ? (sp + 1) : sp;
    }
    if (!curLine.empty() && lineCount < maxLines) {
        DrawUiText(target, assets, curLine, x, y + static_cast<float>(lineCount) * lineStep, fontSize, col);
    }
}

void RenderAchievementBanner(sf::RenderTarget& target, const GameContext& ctx, const AssetPack& assets) {
    const auto& b = ctx.progression.banner;
    if (!b.active) return;

    const float sw = static_cast<float>(ctx.screenWidth);
    const std::string mainTxt = fmt::format("ACHIEVEMENT UNLOCKED: {}  ({})", b.title, b.rewardText);
    const float w = std::clamp(MeasureUiTextW(assets, mainTxt, 15.0f) + 56.0f, 360.0f, sw - 48.0f);
    const sf::FloatRect r{{std::round((sw - w) * 0.5f), 78.0f}, {w, 42.0f}};

    DrawFilledRect(target, {{r.position.x + 3.0f, r.position.y + 4.0f}, r.size}, {16, 12, 22, 130});
    DrawFilledRect(target, r, {42, 28, 20, 244});
    DrawRectOutline(target, r, 2.5f, TextureStyleSpec::SCHEM_AMBER);
    DrawRectOutline(target, {{r.position.x + 3.0f, r.position.y + 3.0f}, {r.size.x - 6.0f, r.size.y - 6.0f}},
                    1.0f, {255, 228, 146, 200});

    const sf::FloatRect star{{r.position.x + 12.0f, r.position.y + 10.0f}, {22.0f, 22.0f}};
    DrawFilledRect(target, star, TextureStyleSpec::SCHEM_AMBER);
    DrawRectOutline(target, star, 1.5f, TextureStyleSpec::OUTLINE_WOOD);
    DrawUiText(target, assets, "!", star.position.x + 8.0f, star.position.y + 3.0f, 15.0f, TextureStyleSpec::UI_INK);

    DrawUiText(target, assets, mainTxt, r.position.x + 42.0f, r.position.y + 12.0f, 15.0f, {255, 240, 192, 255});
}

void DrawSoftHorizontalFade(sf::RenderTarget& target, const sf::FloatRect& rect, sf::Color leftCol) {
    if (rect.size.x <= 1.0f || rect.size.y <= 1.0f || leftCol.a == 0) return;
    const sf::Color rightCol{leftCol.r, leftCol.g, leftCol.b, 0};
    const float x0 = rect.position.x;
    const float y0 = rect.position.y;
    const float x1 = x0 + rect.size.x;
    const float y1 = y0 + rect.size.y;
    sf::VertexArray va(sf::PrimitiveType::Triangles, 6);
    va[0] = sf::Vertex{{x0, y0}, leftCol};
    va[1] = sf::Vertex{{x1, y0}, rightCol};
    va[2] = sf::Vertex{{x1, y1}, rightCol};
    va[3] = sf::Vertex{{x0, y0}, leftCol};
    va[4] = sf::Vertex{{x1, y1}, rightCol};
    va[5] = sf::Vertex{{x0, y1}, leftCol};
    target.draw(va);
}

void DrawShadowedUiText(sf::RenderTarget& target, const AssetPack& assets, const std::string& text,
                        float x, float y, float fontSize, sf::Color col) {
    if (text.empty()) return;
    const sf::Color shd{24, 15, 18, 218};
    DrawUiText(target, assets, text, x + 1.5f, y + 2.0f, fontSize, shd);
    DrawUiText(target, assets, text, x, y + 1.5f, fontSize, {24, 15, 18, 155});
    DrawUiText(target, assets, text, x, y, fontSize, col);
}

void RenderSideMissionTracker(sf::RenderTarget& target, GameContext& ctx,
                              const AssetPack& assets, const AudioBank& audio) {
    if (ctx.ui.activeModal != ActiveModal::NONE) return;

    const float sh = static_cast<float>(ctx.screenHeight);
    const bool tall = (sh >= 820.0f);
    const float slideEase = EaseOutCubic(ctx.ui.missionTrackerAnim01);
    const float x = 16.0f - (1.0f - slideEase) * 26.0f;
    const float y = 88.0f;

    const float hdrFs = tall ? 18.0f : 15.5f;
    const float hdrH  = tall ? 36.0f : 31.0f;

    if (!ctx.ui.missionTrackerExpanded && ctx.ui.missionTrackerAnim01 <= 0.15f) {
        const std::string cLbl = "Missions  [Tab +]";
        const float cw = MeasureUiTextW(assets, cLbl, hdrFs) + 34.0f;
        const sf::FloatRect pill{{16.0f, y}, {cw, hdrH}};
        ctx.ui.hudExclusionRects.push_back(pill);
        DrawNineSlice(target, assets.uiNameplate, pill, 8.0f, 5.0f, 8.0f, 5.0f);
        DrawUiText(target, assets, cLbl, 32.0f, y + (hdrH - hdrFs) * 0.5f - 1.0f, hdrFs, sf::Color::White);
        if (!IsStoryReadingBlocking(ctx) && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick &&
            math::RectContains(pill, ctx.input.mouseScreenPos)) {
            ctx.ui.missionTrackerExpanded = true;
            ctx.input.uiConsumedClick = true;
            audio.PlayClick();
        }
        return;
    }

    const MissionTrackerView mv = BuildMissionTrackerView(ctx);
    const bool stepFlash = (ctx.progression.missionStepFlashTimer > 0.05f);

    // Cozy Hearth Wooden Nameplate Ribbon for the Active Mission Title (matches game style!)
    const std::string titleTxt = fmt::format("M{}: {}", mv.missionNum, mv.missionTitle);
    const float ribbonW = std::max(244.0f, MeasureUiTextW(assets, titleTxt, hdrFs) + 52.0f);
    const sf::FloatRect ribbon{{x, y}, {ribbonW, hdrH}};
    DrawNineSlice(target, assets.uiNameplate, ribbon, 8.0f, 5.0f, 8.0f, 5.0f,
                  stepFlash ? sf::Color{210, 255, 220, 255} : sf::Color::White);

    // Pixel-art golden quest star icon on left of ribbon (uses game's worldFxSprites!)
    if (HasTexture(assets.worldFxSprites)) {
        const sf::Vector2u fsz = assets.worldFxSprites.getSize();
        const int cw = static_cast<int>(fsz.x / 6u);
        const int ch = static_cast<int>(fsz.y);
        sf::Sprite star(assets.worldFxSprites, sf::IntRect{{cw, 0}, {cw, ch}});
        const float iconSz = tall ? 20.0f : 17.0f;
        star.setScale({iconSz / std::max(1.0f, static_cast<float>(cw)),
                       iconSz / std::max(1.0f, static_cast<float>(ch))});
        star.setPosition({x + 11.0f, y + std::round((hdrH - iconSz) * 0.5f)});
        target.draw(star);
    }
    DrawUiText(target, assets, titleTxt, x + 36.0f, y + (hdrH - hdrFs) * 0.5f - 1.0f, hdrFs, sf::Color::White);

    // Compact Cozy Hearth collapse button right next to the ribbon
    const sf::FloatRect minBtn{{x + ribbonW + 6.0f, y + 3.0f}, {tall ? 66.0f : 58.0f, hdrH - 6.0f}};
    ctx.ui.hudExclusionRects.push_back({{x, y}, {ribbonW + 6.0f + minBtn.size.x, hdrH}});
    const bool prevBlock = ctx.ui.blockModalInputThisFrame;
    if (IsStoryReadingBlocking(ctx)) ctx.ui.blockModalInputThisFrame = true;
    if (DrawHearthButton(target, ctx, assets, minBtn, "Tab -", true, false)) {
        ctx.ui.blockModalInputThisFrame = prevBlock;
        ctx.ui.missionTrackerExpanded = false;
        audio.PlayClick();
        return;
    }

    // GENSHIN-STYLE BORDERLESS FLOATING QUEST LINES (zero heavy box, crisp drop shadow + subtle soft feather!)
    const float activeFs   = tall ? 18.5f : 16.0f;
    const float hintFs     = tall ? 15.5f : 13.5f;
    const float stepFs     = tall ? 15.5f : 13.5f;
    const float taskHeadFs = tall ? 16.5f : 14.5f;
    const float taskSubFs  = tall ? 14.5f : 12.5f;
    const float scrimW     = tall ? 430.0f : 360.0f;

    float cy = y + hdrH + 10.0f;
    for (int i = 0; i < mv.stepCount; ++i) {
        const auto& st = mv.steps[static_cast<size_t>(i)];
        if (st.active) {
            const float blockH = tall ? 50.0f : 43.0f;
            DrawSoftHorizontalFade(target, {{x, cy - 3.0f}, {scrimW, blockH}}, {38, 24, 18, 92});
            DrawFilledRect(target, {{x + 2.0f, cy - 1.0f}, {3.0f, blockH - 4.0f}},
                           stepFlash ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_AMBER);
            DrawShadowedUiText(target, assets, fmt::format("> {}", st.label),
                               x + 12.0f, cy, activeFs, {255, 250, 232, 255});
            DrawShadowedUiText(target, assets, fmt::format("  {}", st.hint),
                               x + 14.0f, cy + (tall ? 24.0f : 20.0f), hintFs, {255, 224, 134, 255});
            cy += blockH + 4.0f;
        } else if (st.completed) {
            const float rowH = tall ? 25.0f : 22.0f;
            DrawSoftHorizontalFade(target, {{x, cy - 2.0f}, {scrimW * 0.78f, rowH}}, {24, 18, 16, 48});
            DrawShadowedUiText(target, assets, fmt::format("[v] {}", st.label),
                               x + 12.0f, cy, stepFs, {178, 242, 186, 235});
            cy += rowH;
        } else {
            const float rowH = tall ? 25.0f : 22.0f;
            DrawSoftHorizontalFade(target, {{x, cy - 2.0f}, {scrimW * 0.78f, rowH}}, {24, 18, 16, 44});
            DrawShadowedUiText(target, assets, fmt::format("[ ] {}", st.label),
                               x + 12.0f, cy, stepFs, {236, 226, 210, 215});
            cy += rowH;
        }
    }

    // Subtle warm hairline + Live Side Tasks floating directly beneath (zero clunky cards!)
    if (mv.sideTaskCount > 0) {
        cy += 6.0f;
        DrawSoftHorizontalFade(target, {{x + 2.0f, cy}, {scrimW * 0.68f, 2.0f}}, {248, 222, 168, 150});
        cy += 10.0f;

        for (int i = 0; i < mv.sideTaskCount; ++i) {
            const auto& tk = mv.sideTasks[static_cast<size_t>(i)];
            const float rowH = tk.isHackerBreach ? (tall ? 54.0f : 48.0f) : (tall ? 44.0f : 38.0f);
            DrawSoftHorizontalFade(target, {{x, cy - 2.0f}, {scrimW * 0.92f, rowH}},
                                   tk.urgent ? sf::Color{68, 20, 22, 86} : sf::Color{30, 22, 18, 62});
            DrawFilledRect(target, {{x + 2.0f, cy}, {3.0f, rowH - 4.0f}}, tk.accent);
            DrawShadowedUiText(target, assets, tk.title, x + 12.0f, cy, taskHeadFs,
                               tk.urgent ? sf::Color{255, 218, 178, 255} : sf::Color{252, 244, 224, 255});
            DrawShadowedUiText(target, assets, tk.detail, x + 12.0f, cy + (tall ? 21.0f : 18.0f), taskSubFs,
                               tk.urgent ? sf::Color{255, 240, 210, 245} : sf::Color{228, 224, 212, 232});
            if (tk.isHackerBreach) {
                const sf::FloatRect defBtn{{x + 264.0f, cy + 8.0f}, {108.0f, 32.0f}};
                if (DrawHearthButton(target, ctx, assets, defBtn, "DEFEND!", true, true)) {
                    StartCounterHackMinigame(ctx, audio);
                }
            }
            cy += rowH + 4.0f;
        }
    }
    ctx.ui.blockModalInputThisFrame = prevBlock;
    ctx.ui.hudExclusionRects.push_back({{x, y}, {scrimW, std::max(hdrH, cy - y)}});
}

void RenderInventoryHotbar(sf::RenderTarget& target, GameContext& ctx,
                           const AssetPack& assets, const AudioBank& audio) {
    if (ctx.ui.activeModal != ActiveModal::NONE) return;

    const float sh = static_cast<float>(ctx.screenHeight);
    const bool tall = (sh >= 820.0f);
    const float slotSz  = tall ? 74.0f : 62.0f;
    const float slotGap = tall ? 8.0f : 6.0f;
    const float padX    = tall ? 12.0f : 10.0f;
    const float padY    = tall ? 10.0f : 8.0f;
    const float barW = static_cast<float>(kMaxInventorySlots) * slotSz +
                       static_cast<float>(kMaxInventorySlots - 1) * slotGap + padX * 2.0f;
    const float barH = slotSz + padY * 2.0f;
    const float barX = 14.0f;
    const float barY = sh - barH - 12.0f;

    // Cozy Hearth 9-Slice Frame matching the Top-Left & Top-Right HUD panels!
    const sf::FloatRect bg{{barX, barY}, {barW, barH}};
    DrawFilledRect(target, {{barX + 4.0f, barY + 5.0f}, {barW, barH}}, {24, 14, 18, 110});
    DrawNineSlice(target, assets.uiPanelFrame, bg, 12.0f, 12.0f, 12.0f, 12.0f);

    // Matching Cozy Hearth Nameplate Tab perched on top-left of the Backpack Frame!
    const int used = CountInventoryUsedSlots(ctx);
    const float tabFs = tall ? 13.5f : 11.5f;
    const std::string bagTitle = fmt::format("Bag {}/5  [1-5]", used);
    const float tabW = MeasureUiTextW(assets, bagTitle, tabFs) + 26.0f;
    const float tabH = tall ? 26.0f : 22.0f;
    const sf::FloatRect tabRect{{barX + 12.0f, barY - tabH + 6.0f}, {tabW, tabH}};
    ctx.ui.hudExclusionRects.push_back(bg);
    ctx.ui.hudExclusionRects.push_back(tabRect);
    DrawNineSlice(target, assets.uiNameplate, tabRect, 7.0f, 4.0f, 7.0f, 4.0f);
    DrawUiText(target, assets, bagTitle, tabRect.position.x + 13.0f, tabRect.position.y + 4.0f, tabFs, sf::Color::White);

    int hoveredIdx = -1;
    const bool bagInteractive = !IsStoryReadingBlocking(ctx);
    const float keyFs  = tall ? 13.5f : 11.5f;
    const float tagFs  = tall ? 12.0f : 10.0f;
    const float iconSz = tall ? 36.0f : 28.0f;

    for (int i = 0; i < kMaxInventorySlots; ++i) {
        const float hopY = -std::sin(ctx.ui.invSlotBounce[static_cast<size_t>(i)] * 3.14159f) * 8.0f;
        const sf::FloatRect sr{{barX + padX + static_cast<float>(i) * (slotSz + slotGap), barY + padY + hopY}, {slotSz, slotSz}};
        const auto& sl = ctx.tech.inventory[static_cast<size_t>(i)];
        const bool filled = (sl.kind != InventoryItemKind::NONE && sl.count > 0);
        const bool hovered = bagInteractive && math::RectContains(sr, ctx.input.mouseScreenPos);
        if (hovered) hoveredIdx = i;

        const bool selected = (ctx.tech.selectedInvSlot == i);
        DrawNineSlice(target, (hovered || selected) ? assets.uiSlotSelected : assets.uiSlotNormal,
                      sr, 6.0f, 6.0f, 6.0f, 6.0f);

        // Keycap number badge (1..5)
        DrawUiText(target, assets, fmt::format("{}", i + 1),
                   sr.position.x + 6.0f, sr.position.y + 4.0f, keyFs,
                   filled ? sf::Color{255, 224, 134, 255} : sf::Color{178, 162, 146, 210});

        if (filled) {
            const auto& sp = GetInventoryItemSpec(sl.kind);
            const int fIdx = FoodIconForInventoryKind(sl.kind);
            DrawFoodIcon(target, assets, fIdx,
                         sr.position.x + std::round((slotSz - (iconSz + 4.0f)) * 0.5f),
                         sr.position.y + (tall ? 12.0f : 10.0f), iconSz + 4.0f);
            const float tagW = MeasureUiTextW(assets, sp.shortTag, tagFs);
            DrawUiText(target, assets, sp.shortTag,
                       sr.position.x + (slotSz - tagW) * 0.5f, sr.position.y + slotSz - (tall ? 18.0f : 15.0f),
                       tagFs, {255, 246, 226, 255});

            if (hovered && !ctx.input.uiConsumedClick) {
                if (ctx.input.mouseLeftReleased) {
                    ctx.input.uiConsumedClick = true;
                    ctx.ui.invSlotBounce[static_cast<size_t>(i)] = 1.0f;
                    UseInventorySlot(ctx, i, audio);
                } else if (ctx.input.mouseRightReleased) {
                    ctx.input.uiConsumedClick = true;
                    ctx.ui.invSlotBounce[static_cast<size_t>(i)] = 1.0f;
                    DropInventorySlot(ctx, i, audio);
                }
            }
        } else if (hovered && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick) {
            ctx.input.uiConsumedClick = true;
            ctx.tech.selectedInvSlot = i;
            ctx.ui.invSlotBounce[static_cast<size_t>(i)] = 0.8f;
            audio.PlaySlotSwitch();
        }
    }

    // Cozy Hearth Parchment Tooltip (matching uiDialogue style!) floating cleanly above the Backpack
    if (hoveredIdx >= 0) {
        const auto& sl = ctx.tech.inventory[static_cast<size_t>(hoveredIdx)];
        if (sl.kind != InventoryItemKind::NONE && sl.count > 0) {
            const auto& sp = GetInventoryItemSpec(sl.kind);
            const float t1Fs = tall ? 16.0f : 14.0f;
            const float t2Fs = tall ? 14.0f : 12.0f;
            const std::string line1 = fmt::format("[{}] {}   (Click Use | R-Click Drop)", hoveredIdx + 1, sp.name);
            const std::string line2 = sp.effectDesc;
            const float tipW = std::max(MeasureUiTextW(assets, line1, t1Fs), MeasureUiTextW(assets, line2, t2Fs)) + 32.0f;
            const float tipH = tall ? 62.0f : 54.0f;
            const sf::FloatRect tip{{barX, tabRect.position.y - tipH - 8.0f}, {std::max(300.0f, tipW), tipH}};
            DrawFilledRect(target, {{tip.position.x + 3.0f, tip.position.y + 4.0f}, tip.size}, {24, 14, 18, 110});
            DrawNineSlice(target, assets.uiDialogue, tip, 12.0f, 12.0f, 12.0f, 12.0f);
            DrawUiText(target, assets, line1, tip.position.x + 15.0f, tip.position.y + 11.0f, t1Fs, TextureStyleSpec::UI_INK);
            DrawUiText(target, assets, line2, tip.position.x + 15.0f, tip.position.y + (tall ? 34.0f : 30.0f), t2Fs, TextureStyleSpec::UI_MAHOGANY);
        }
    }
}

void RenderStoryChatCoachOverlay(sf::RenderTarget& target, GameContext& ctx,
                                 const AssetPack& assets, const AudioBank& audio) {
    if (!ctx.progression.chatActive ||
        ctx.ui.activeModal == ActiveModal::MINIGAME ||
        ctx.ui.activeModal == ActiveModal::DAY_SUMMARY ||
        ctx.ui.activeModal == ActiveModal::MOD_DRAFT ||
        ctx.ui.activeModal == ActiveModal::DILEMMA ||
        ctx.ui.activeModal == ActiveModal::CHAPTER_FINALE) return;

    const auto& chat = ctx.progression.activeChat;
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    const bool tallScreen = (sh >= 820.0f);

    // Subtle calm backdrop vignette when paused on a manual-advance Story Card!
    if (ctx.settings.storyWaitForConfirm && ctx.ui.activeModal == ActiveModal::NONE) {
        DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {8, 10, 16, 86});
    }

    const sf::FloatRect db = GetStoryChatCardRect(ctx);
    const float dh = db.size.y;
    ctx.ui.hudExclusionRects.push_back(db);

    DrawFilledRect(target, {{db.position.x + 6.0f, db.position.y + 7.0f}, db.size}, {16, 12, 22, 165});
    DrawNineSlice(target, assets.uiDialogue, db, 14.0f, 14.0f, 14.0f, 14.0f);

    // Enlarged Expressive Character Bust Portrait (128x128 on 1080p!)
    const float bustSz = tallScreen ? 128.0f : 112.0f;
    DrawPortraitBust(target, assets, chat.portraitId, cid, chat.portraitExpr,
                     {{db.position.x + 20.0f, db.position.y + std::round((dh - bustSz) * 0.5f)}, {bustSz, bustSz}}, true, ctx.profile.spouseId);

    // Enlarged Top-left Hearth Speaker Nameplate
    const float nameFs = tallScreen ? 19.0f : 17.0f;
    const float nw = std::max(176.0f, MeasureUiTextW(assets, chat.speaker, nameFs) + 38.0f);
    const sf::FloatRect np{{db.position.x + bustSz + 34.0f, db.position.y - 19.0f}, {nw, 37.0f}};
    DrawNineSlice(target, assets.uiNameplate, np, 8.0f, 5.0f, 8.0f, 5.0f);
    DrawUiText(target, assets, chat.speaker, np.position.x + 18.0f, np.position.y + 7.0f, nameFs, sf::Color::White);

    // Top-right Category Pill ("TUTORIAL TIP", "SUPPLIER UNLOCK", or crimson "CYBER BREACH")
    const bool isHackerMsg = (chat.portraitId == 14);
    const float pillFs = 14.5f;
    const float bw = MeasureUiTextW(assets, chat.badgeTitle, pillFs) + 26.0f;
    const sf::FloatRect bp{{db.position.x + db.size.x - bw - 18.0f, db.position.y - 15.0f}, {bw, 29.0f}};
    const sf::Color pillFill = isHackerMsg ? sf::Color{76, 16, 22, 248}
                             : (chat.isAchievement ? sf::Color{56, 36, 16, 245} : sf::Color{18, 34, 46, 245});
    const sf::Color pillRim = isHackerMsg ? TextureStyleSpec::SCHEM_RED
                            : (chat.isAchievement ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_TAB_CYAN);
    DrawFilledRect(target, bp, pillFill);
    DrawRectOutline(target, bp, 2.0f, pillRim);
    DrawUiText(target, assets, chat.badgeTitle, bp.position.x + 12.0f, bp.position.y + 6.0f, pillFs, pillRim);

    // Smooth typewriter reveal with generous, effortlessly legible typography (21.5px!)
    const size_t fullLen = chat.text.size();
    const size_t visChars = (ctx.progression.storyTypewriterChars > 0.5f)
                          ? std::min(fullLen, static_cast<size_t>(ctx.progression.storyTypewriterChars))
                          : fullLen;
    const bool fullyTyped = (visChars >= fullLen);
    const std::string visibleText = chat.text.substr(0, visChars);

    const float bodyFs = tallScreen ? 21.5f : 18.5f;
    const float lineStep = tallScreen ? 30.0f : 25.5f;
    const float textX = db.position.x + bustSz + 36.0f;
    const float textMaxW = db.size.x - (textX - db.position.x) - 34.0f;
    DrawWrappedUiLines(target, assets, visibleText,
                       textX, db.position.y + (tallScreen ? 26.0f : 22.0f),
                       textMaxW, bodyFs, lineStep, 4, TextureStyleSpec::UI_INK);

    // Calm bottom-right Continue / Next button + subtle "World Paused" hint
    if (ctx.settings.storyWaitForConfirm && ctx.ui.activeModal == ActiveModal::NONE) {
        DrawUiText(target, assets, "Take your time - world paused while reading",
                   textX, db.position.y + db.size.y - 30.0f, 12.5f, TextureStyleSpec::UI_MAHOGANY);
    }

    const size_t remQ = ctx.progression.chatQueue.size();
    const std::string okLbl = !fullyTyped
                            ? std::string("Reveal [Space]")
                            : ((remQ > 0) ? fmt::format("Next ({}) [Space] ->", remQ) : std::string("Continue [Space] ->"));
    const sf::FloatRect okBtn{{db.position.x + db.size.x - 204.0f, db.position.y + db.size.y - 46.0f}, {186.0f, 36.0f}};
    const bool inCard = math::RectContains(db, ctx.input.mouseScreenPos);
    const bool clickedCard = (ctx.progression.storyOpenGraceTimer <= 0.0f) &&
                             ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick && inCard;
    const bool clickedOk = (ctx.progression.storyOpenGraceTimer <= 0.0f) &&
                           DrawHearthButton(target, ctx, assets, okBtn, okLbl, true, true);
    if (ctx.progression.storyOpenGraceTimer > 0.0f) {
        DrawHearthButton(target, ctx, assets, okBtn, okLbl, false, true);
    }
    if (clickedOk || clickedCard) {
        ctx.input.uiConsumedClick = true;
        if (!fullyTyped) {
            ctx.progression.storyTypewriterChars = static_cast<float>(fullLen);
            audio.PlayClick();
        } else {
            DismissActiveStoryChat(ctx.progression);
            audio.PlayClick();
        }
    } else if (inCard && ctx.input.mouseLeftReleased) {
        ctx.input.uiConsumedClick = true;
    }
}

void RenderHomeBedModal(sf::RenderTarget& target, GameContext& ctx,
                        const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Home Bed  //  Rest & Skip Time", 576.0f, 366.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    const float pad = 22.0f;
    const float w = box.size.x - pad * 2.0f;
    float y = box.position.y + 52.0f;

    // Minimalist live time & vitals strip
    const sf::FloatRect statusBox{{box.position.x + pad, y}, {w, 60.0f}};
    DrawNineSlice(target, assets.uiDialogue, statusBox, 10.0f, 10.0f, 10.0f, 10.0f);
    const float tod = ctx.world.timeOfDay01;
    const int iconIdx = (tod < 0.21f || tod >= 0.835f) ? 2 : ((tod < 0.31f || tod >= 0.72f) ? 1 : 0);
    DrawStatusIcon(target, assets, iconIdx, statusBox.position.x + 14.0f, statusBox.position.y + 18.0f, 24.0f);
    DrawUiText(target, assets,
               fmt::format("Day {}  |  {} ({})", ctx.economy.dayNumber, FormatGameClock(tod), GetDayPhaseLabel(tod)),
               statusBox.position.x + 48.0f, statusBox.position.y + 12.0f, 15.5f, TextureStyleSpec::UI_INK);
    DrawUiText(target, assets,
               fmt::format("Energy {:.0f}%   |   Mood {:.0f}%   |   Stress {:.0f}%",
                           ctx.tech.energy, ctx.tech.mood, ctx.tech.stressNoise),
               statusBox.position.x + 48.0f, statusBox.position.y + 35.0f, 12.5f, TextureStyleSpec::UI_MAHOGANY);

    y += 74.0f;

    // Option 1: Sleep Until Tomorrow (Always skips to Day N+1, 8:00 AM!)
    const bool isEvening = (tod >= 0.70f || tod <= 0.16f);
    const bool isTired = (ctx.tech.energy <= 45.0f);
    const bool workedShift = (ctx.economy.shiftTimer >= 45.0f || ctx.economy.shiftActionCount >= 2);
    const bool fullSettlement = (isEvening || isTired || workedShift);

    const sf::FloatRect card1{{box.position.x + pad, y}, {w, 72.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, card1, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawRectOutline(target, card1, 2.0f, TextureStyleSpec::SCHEM_AMBER);
    DrawUiText(target, assets, fmt::format("Sleep Until Tomorrow -> Day {} (8:00 AM)", ctx.economy.dayNumber + 1),
               card1.position.x + 14.0f, card1.position.y + 12.0f, 15.0f, TextureStyleSpec::SCHEM_AMBER);
    DrawUiText(target, assets,
               fullSettlement
                   ? "Full rest, Day Summary Ledger & Daily Bonus."
                   : "Skips ahead to next morning ($0 idle bonus).",
               card1.position.x + 14.0f, card1.position.y + 37.0f, 12.5f, kCardTitle);
    const bool spaceSleep = !ctx.ui.blockModalInputThisFrame && ctx.ui.modalAnimTimer >= 0.25f &&
                            (ctx.input.enterPressed || ctx.input.IsKeyPressed(sf::Keyboard::Key::Space));
    if (DrawHearthButton(target, ctx, assets,
                         {{card1.position.x + card1.size.x - 156.0f, card1.position.y + 16.0f}, {142.0f, 40.0f}},
                         "SLEEP [Space]", true, true) || spaceSleep) {
        ctx.input.ConsumeConfirmKeys();
        SleepSkipToNextMorning(ctx, audio);
        return;
    }

    y += 82.0f;

    // Option 2: Power Nap (+2 Hours)
    const sf::FloatRect card2{{box.position.x + pad, y}, {w, 64.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, card2, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiText(target, assets, "Power Nap (+2 Hours)", card2.position.x + 14.0f, card2.position.y + 10.0f, 15.0f, kCardTitle);
    DrawUiText(target, assets, "+35 Energy, +10 Mood, -15 Stress & Full Stamina.",
               card2.position.x + 14.0f, card2.position.y + 33.0f, 12.0f, kCardDesc);
    if (DrawHearthButton(target, ctx, assets,
                         {{card2.position.x + card2.size.x - 156.0f, card2.position.y + 12.0f}, {142.0f, 38.0f}},
                         "NAP (+2h)", true, false)) {
        TakePowerNapInBed(ctx, audio);
        return;
    }

    y += 74.0f;

    // Option 3: Wait Until Dusk / Night / Dawn
    const char* waitTitle = (tod >= 0.25f && tod < 0.72f) ? "Rest Until Golden Dusk (6:00 PM)"
                          : ((tod >= 0.72f && tod < 0.87f) ? "Rest Until Starry Night (9:30 PM)"
                                                           : "Rest Until Golden Dawn (6:00 AM)");
    const char* waitBtn   = (tod >= 0.25f && tod < 0.72f) ? "WAIT -> DUSK"
                          : ((tod >= 0.72f && tod < 0.87f) ? "WAIT -> NIGHT" : "WAIT -> DAWN");
    const sf::FloatRect card3{{box.position.x + pad, y}, {w, 64.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, card3, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiText(target, assets, waitTitle, card3.position.x + 14.0f, card3.position.y + 10.0f, 15.0f, kCardTitle);
    DrawUiText(target, assets, "+22 Energy, -16 Stress & jump to the next lighting phase.",
               card3.position.x + 14.0f, card3.position.y + 33.0f, 12.0f, kCardDesc);
    if (DrawHearthButton(target, ctx, assets,
                         {{card3.position.x + card3.size.x - 156.0f, card3.position.y + 12.0f}, {142.0f, 38.0f}},
                         waitBtn, true, false)) {
        WaitUntilNextDayPhaseInBed(ctx, audio);
        return;
    }
}

void RenderPauseMenuModal(sf::RenderTarget& target, GameContext& ctx,
                          const AssetPack& assets, const AudioBank& audio) {
    const HearthModalFrame mf = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                         "Game Paused", 396.0f, 380.0f);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;
    const float bx = box.position.x + 28.0f;
    const float bw = box.size.x - 56.0f;
    float y = box.position.y + 62.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 46.0f}}, "Resume Game", true, true)) {
        CloseActiveModal(ctx, audio);
        return;
    }
    y += 58.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Control Settings", true, false)) {
        SwitchActiveModal(ctx, ActiveModal::CONTROL_SETTINGS, audio, true);
        return;
    }
    y += 56.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Audio & Display", true, false)) {
        SwitchActiveModal(ctx, ActiveModal::SETTINGS_MENU, audio, true);
        return;
    }
    y += 56.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Save Progress", true, false)) {
        const bool ok = SaveGameToDisk(ctx);
        RefreshSaveSummary(ctx.saveSummary);
        PushNotification(ctx, ok ? "Progress Saved" : "Save Failed",
                         ok ? "Saved cleanly to save_slot.json" : "Check disk permissions",
                         ok ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_RED, 0, 3.2f);
        CloseActiveModal(ctx, audio);
        audio.PlayCoin();
        return;
    }
    y += 56.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Save & Quit to Title", true, false)) {
        SaveGameToDisk(ctx);
        RefreshSaveSummary(ctx.saveSummary);
        ctx.ui.returnToPauseMenu = false;
        ctx.ui.activeModal = ActiveModal::NONE;
        RequestAppScreenTransition(ctx, AppScreen::TITLE_MENU, false, false);
        audio.PlayClick();
    }
}

} // namespace

bool IsMandatoryModal(ActiveModal m) {
    return m == ActiveModal::DAY_SUMMARY ||
           m == ActiveModal::MOD_DRAFT ||
           m == ActiveModal::DILEMMA ||
           m == ActiveModal::CHAPTER_FINALE;
}

bool IsWorldStationModal(ActiveModal m) {
    switch (m) {
        case ActiveModal::SERVER_SCHEMATIC:
        case ActiveModal::ADMIN_DESK:
        case ActiveModal::CLINIC_DIALOG:
        case ActiveModal::CLINIC_KIOSK:
        case ActiveModal::RETAIL_DINER_SHOP:
        case ActiveModal::DINER_MENU:
        case ActiveModal::ESPRESSO_CAFE:
        case ActiveModal::VENDING_MACHINE:
        case ActiveModal::HARDWARE_SHOP:
        case ActiveModal::BOSS_OFFICE:
        case ActiveModal::FAMILY_PHONE:
        case ActiveModal::WORKBENCH_HUB:
        case ActiveModal::BUS_TRANSIT:
        case ActiveModal::HOME_BED_REST:
            return true;
        default:
            return false;
    }
}

bool IsDismissibleModal(ActiveModal m) {
    return m != ActiveModal::NONE &&
           m != ActiveModal::MINIGAME &&
           !IsMandatoryModal(m);
}

bool DoesModalPauseSimulation(ActiveModal m) {
    return m != ActiveModal::NONE &&
           m != ActiveModal::SERVER_SCHEMATIC &&
           m != ActiveModal::ADMIN_DESK;
}

bool IsStoryReadingBlocking(const GameContext& ctx) {
    // v4.0: Active NPC talking/story cards strictly freeze world movement & simulation until dismissed!
    return ctx.progression.chatActive &&
           ctx.ui.activeModal == ActiveModal::NONE;
}

sf::FloatRect GetStoryChatCardRect(const GameContext& ctx) {
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const bool tallScreen = (sh >= 820.0f);
    const float dw = std::min(sw - 64.0f, 1040.0f);
    const float dh = tallScreen ? 186.0f : 162.0f;
    const float dy = (ctx.ui.activeModal == ActiveModal::NONE)
                     ? std::round(sh - std::max(274.0f, sh * 0.275f))
                     : std::round(sh - std::max(206.0f, sh * 0.20f));
    return {{std::round((sw - dw) * 0.5f), dy}, {dw, dh}};
}

void CloseActiveModal(GameContext& ctx, const AudioBank& audio) {
    const ActiveModal cur = ctx.ui.activeModal;
    if (cur == ActiveModal::NONE) return;

    if (cur == ActiveModal::MINIGAME) {
        CancelActiveMinigame(ctx);
        ctx.ui.returnToPauseMenu = false;
        audio.PlayClick();
    } else {
        if (cur == ActiveModal::VENDING_MACHINE) {
            FlushStuckVendingItemSafe(ctx, audio);
        } else if (cur == ActiveModal::SETTINGS_MENU || cur == ActiveModal::CONTROL_SETTINGS) {
            ctx.ui.rebindingActionIdx = -1;
            SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        }

        if (ctx.ui.returnToPauseMenu &&
            (cur == ActiveModal::SETTINGS_MENU ||
             cur == ActiveModal::CONTROL_SETTINGS ||
             cur == ActiveModal::ACHIEVEMENTS ||
             cur == ActiveModal::HELP_CONTROLS)) {
            ctx.ui.returnToPauseMenu = false;
            ctx.ui.activeModal = ActiveModal::PAUSE_MENU;
            audio.PlayClick();
        } else {
            ctx.ui.returnToPauseMenu = false;
            ctx.ui.activeModal = ActiveModal::NONE;
            audio.PlayModalWhoosh(false);
        }
    }

    ctx.input.uiConsumedClick = true;
    ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
    ctx.input.ConsumeKey(sf::Keyboard::Key::E);
}

void SwitchActiveModal(GameContext& ctx, ActiveModal nextModal, const AudioBank& audio, bool fromPauseMenu) {
    if (ctx.ui.activeModal == nextModal) {
        CloseActiveModal(ctx, audio);
        return;
    }
    if (ctx.ui.activeModal == ActiveModal::VENDING_MACHINE) {
        FlushStuckVendingItemSafe(ctx, audio);
    } else if (ctx.ui.activeModal == ActiveModal::SETTINGS_MENU) {
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
    }
    ctx.ui.returnToPauseMenu = fromPauseMenu;
    ctx.ui.activeModal = nextModal;
    ctx.ui.rebindingActionIdx = -1;
    if (nextModal == ActiveModal::FAMILY_PHONE) {
        ctx.economy.unreadPhoneAlert = false;
        ctx.ui.phoneScrollY = 99999.0f; // Scroll to latest messages on open!
    }
    audio.PlayModalWhoosh(nextModal != ActiveModal::NONE);
    ctx.input.uiConsumedClick = true;
}

void UpdateAndRenderUI(sf::RenderTarget& target, sf::RenderWindow& window, GameContext& ctx,
                       const AssetPack& assets, const AudioBank& audio, float dt) {
    ctx.ui.uiAnimTime += dt;
    ctx.ui.hudExclusionRects.clear();
    ctx.ui.blockModalInputThisFrame = false;
    ctx.ui.activeSpotlight = UiState::SpotlightOverlay{};

    // Mirror legacy single-line toastText updates cleanly into the readable Stacked Notification Feed!
    static std::string sLastMirroredToast;
    if (ctx.ui.toastTimer > 0.0f && !ctx.ui.toastText.empty() && ctx.ui.toastText != sLastMirroredToast) {
        sLastMirroredToast = ctx.ui.toastText;
        const bool dupSurgeToast = ctx.campaign.surge.active &&
                                   (ctx.ui.toastText.rfind("CLIMAX:", 0) == 0 ||
                                    ctx.ui.toastText.rfind("SURGE", 0) == 0);
        if (!dupSurgeToast) {
            PushNotification(ctx, ctx.ui.toastText, "", ctx.ui.toastColor, 0, std::clamp(ctx.ui.toastTimer, 3.0f, 5.2f));
        }
    } else if (ctx.ui.toastTimer <= 0.0f) {
        sLastMirroredToast.clear();
    }

    // Decay stacked notification cards smoothly
    for (auto it = ctx.ui.notifications.begin(); it != ctx.ui.notifications.end();) {
        it->life -= dt;
        it->slideAnim01 = std::min(1.0f, it->slideAnim01 + dt * 6.5f);
        if (it->life <= 0.0f) it = ctx.ui.notifications.erase(it);
        else ++it;
    }

    // UI transient timers decay cleanly even while modals pause simulation
    ctx.ui.vendingShakeAnimTimer = std::max(0.0f, ctx.ui.vendingShakeAnimTimer - dt);
    ctx.ui.locationBannerTimer = std::max(0.0f, ctx.ui.locationBannerTimer - dt);
    if (ctx.ui.toastTimer > 0.0f) {
        ctx.ui.toastTimer = std::max(0.0f, ctx.ui.toastTimer - dt);
    }
    ctx.ui.dialogueTimer = 0.0f;

    // v3.1 Universal UI Motion Timers (modal spring pop-in, tab slide, hotbar bounce, rolling cash tickers)
    if (ctx.ui.activeModal != ctx.ui.prevRenderedModal) {
        ctx.ui.prevRenderedModal = ctx.ui.activeModal;
        ctx.ui.modalAnimTimer = 0.0f;
    }
    ctx.ui.modalAnimTimer = std::min(1.0f, ctx.ui.modalAnimTimer + dt * 5.2f);
    ctx.ui.tabAnimTimer = std::min(1.0f, ctx.ui.tabAnimTimer + dt * 6.5f);
    const float targetTracker = ctx.ui.missionTrackerExpanded ? 1.0f : 0.0f;
    ctx.ui.missionTrackerAnim01 = math::Lerp(ctx.ui.missionTrackerAnim01, targetTracker, std::min(1.0f, dt * 11.0f));
    for (float& b : ctx.ui.invSlotBounce) {
        if (b > 0.0f) b = std::max(0.0f, b - dt * 4.5f);
    }
    if (ctx.ui.toastTimer > 0.0f) {
        ctx.ui.toastAnimTimer = std::min(1.0f, ctx.ui.toastAnimTimer + dt * 6.5f);
    } else {
        ctx.ui.toastAnimTimer = 0.0f;
    }
    const double cashBlend = static_cast<double>(std::min(1.0f, dt * 9.0f));
    ctx.ui.displayCorpMoney += (ctx.economy.companyMoney - ctx.ui.displayCorpMoney) * cashBlend;
    ctx.ui.displayPersMoney += (ctx.economy.personalMoney - ctx.ui.displayPersMoney) * cashBlend;
    if (std::abs(ctx.economy.companyMoney - ctx.ui.displayCorpMoney) < 0.35) ctx.ui.displayCorpMoney = ctx.economy.companyMoney;
    if (std::abs(ctx.economy.personalMoney - ctx.ui.displayPersMoney) < 0.35) ctx.ui.displayPersMoney = ctx.economy.personalMoney;

    target.setView(ctx.uiView);
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);

    // -------------------------------------------------------------------------
    // TOP-LEFT DUAL-CURRENCY + SERVER STATUS + SHIFT PERFORMANCE / BREACH BAR
    // -------------------------------------------------------------------------
    const float trW = 358.0f;
    const float topLeftW = std::min(776.0f, std::max(460.0f, sw - trW - 38.0f));
    const sf::FloatRect topLeft{{14.0f, 12.0f}, {topLeftW, 62.0f}};
    ctx.ui.hudExclusionRects.push_back(topLeft);
    DrawNineSlice(target, assets.uiPanelFrame, topLeft, 12.0f, 12.0f, 12.0f, 12.0f);

    DrawUiIcon(target, assets, 0, topLeft.position.x + 14.0f, topLeft.position.y + 10.0f, 18.0f);
    const std::string corpStr = (ctx.economy.companyDebt > 0.5)
                              ? fmt::format("${:.0f}C (-${:.0f}D)", ctx.ui.displayCorpMoney, ctx.economy.companyDebt)
                              : fmt::format("${:.0f} CORP", ctx.ui.displayCorpMoney);
    DrawUiText(target, assets, corpStr,
               topLeft.position.x + 36.0f, topLeft.position.y + 11.0f, 16.5f,
               (ctx.economy.companyDebt > 0.5) ? TextureStyleSpec::UI_JAM_RED : sf::Color{24, 120, 56, 255});

    DrawUiIcon(target, assets, 1, topLeft.position.x + 174.0f, topLeft.position.y + 10.0f, 18.0f);
    DrawUiText(target, assets, fmt::format("${:.0f} PERS", ctx.ui.displayPersMoney),
               topLeft.position.x + 196.0f, topLeft.position.y + 11.0f, 17.0f, TextureStyleSpec::UI_MAHOGANY);

    const std::string& zoneName = ctx.world.scenes[static_cast<size_t>(ctx.world.activeScene)].displayName;
    int statusIconIdx = 0; // Sun
    if (ctx.world.weather == WorldState::WeatherKind::RAIN || ctx.world.weather == WorldState::WeatherKind::GRID_STORM) statusIconIdx = 3;
    else if (ctx.world.weather == WorldState::WeatherKind::HEATWAVE) statusIconIdx = 4;
    else if (ctx.world.timeOfDay01 < 0.21f || ctx.world.timeOfDay01 >= 0.835f) statusIconIdx = 2; // Moon
    else if (ctx.world.timeOfDay01 < 0.31f || ctx.world.timeOfDay01 >= 0.72f) statusIconIdx = 1; // Sunset/Dawn
    DrawStatusIcon(target, assets, statusIconIdx, topLeft.position.x + 14.0f, topLeft.position.y + 35.0f, 18.0f);
    const auto& fcToday = GetForecastSpec(ctx.campaign.todayForecast);
    const std::string fcTag = (ctx.campaign.todayForecast == DailyForecastKind::CLEAR_NORMAL)
                            ? "" : fmt::format("  |  {}", fcToday.shortBadge);
    DrawUiText(target, assets,
               fmt::format("{} {}  |  DAY {} CH.{}  |  {}{}",
                           FormatGameClock(ctx.world.timeOfDay01),
                           GetDayPhaseLabel(ctx.world.timeOfDay01),
                           ctx.economy.dayNumber,
                           ctx.campaign.chapter,
                           zoneName,
                           fcTag),
               topLeft.position.x + 36.0f, topLeft.position.y + 37.0f, 11.8f, TextureStyleSpec::UI_INK);

    const std::string srvBadge = ctx.server.breakerTripped
                               ? std::string("BREAKER TRIP!")
                               : (ctx.server.overheatDamageTimer > 0.5f
                                  ? fmt::format("MELTDOWN {:.0f}C!", ctx.server.currentTempC)
                                  : fmt::format("{:.0f} TOK/s {:.0f}C", ctx.server.outputTokPerSec, ctx.server.currentTempC));
    const sf::Color srvCol = (ctx.server.breakerTripped || ctx.server.currentTempC >= 83.0f || ctx.server.overheatDamageTimer > 0.5f)
                           ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK;

    // Live Shift Grade / OVERDRIVE / Breach Pill on Top-Left Bar
    const char curGrade = GetLiveShiftGrade(ctx);
    const bool inOverdrive = (ctx.campaign.overdriveTimer > 0.0f);
    const std::string perfBadge = ctx.server.hackerBreachActive
                                  ? std::string("BREACH -55%!")
                                  : (inOverdrive
                                     ? fmt::format("OVERDRIVE {:.0f}s 1.5x!", ctx.campaign.overdriveTimer)
                                     : (ctx.tech.opsStreakCount >= 2
                                        ? fmt::format("x{} FLOW  |  {}", ctx.tech.opsStreakCount, curGrade)
                                        : (ctx.economy.shiftActionCount <= 0
                                           ? std::string("IDLE ($0 PAY)")
                                           : fmt::format("SHIFT {} {:.0f}%", curGrade, ctx.economy.shiftPerformanceScore))));
    const float pbW = MeasureUiTextW(assets, perfBadge, 13.0f) + 18.0f;
    const sf::FloatRect pbRect{{topLeft.position.x + topLeft.size.x - pbW - 14.0f, topLeft.position.y + 10.0f},
                               {pbW, 24.0f}};
    const float srvW = MeasureUiTextW(assets, srvBadge, 14.0f);
    const float srvX = std::min(topLeft.position.x + 340.0f, pbRect.position.x - srvW - 12.0f);
    if (srvX > topLeft.position.x + 290.0f) {
        DrawUiText(target, assets, srvBadge, srvX, topLeft.position.y + 12.0f, 14.0f, srvCol);
    }
    const bool pulseRed = ctx.server.hackerBreachActive && (static_cast<int>(ctx.ui.uiAnimTime * 5.0f) % 2 == 0);
    const bool pulseGold = inOverdrive && (static_cast<int>(ctx.ui.uiAnimTime * 6.0f) % 2 == 0);
    const sf::Color pbBg = ctx.server.hackerBreachActive
                           ? (pulseRed ? sf::Color{176, 32, 38, 255} : sf::Color{110, 22, 28, 255})
                           : (inOverdrive
                              ? (pulseGold ? sf::Color{24, 96, 118, 250} : sf::Color{82, 58, 16, 250})
                              : (ctx.tech.opsStreakCount >= 2
                                 ? sf::Color{76, 52, 16, 240}
                                 : (ctx.economy.shiftActionCount <= 0
                                    ? sf::Color{86, 34, 28, 235}
                                    : sf::Color{24, 52, 38, 235})));
    const sf::Color pbRim = ctx.server.hackerBreachActive ? TextureStyleSpec::SCHEM_RED
                          : (inOverdrive ? TextureStyleSpec::SCHEM_TAB_CYAN
                             : (ctx.tech.opsStreakCount >= 2 ? TextureStyleSpec::SCHEM_AMBER
                                : (ctx.economy.shiftActionCount <= 0 ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN)));
    DrawFilledRect(target, pbRect, pbBg);
    DrawRectOutline(target, pbRect, 1.5f, pbRim);
    DrawUiText(target, assets, perfBadge, pbRect.position.x + 9.0f, pbRect.position.y + 5.0f, 13.0f, sf::Color::White);

    // Compact active buff/status micro-pills directly beneath top-left bar (ONLY shown when active!)
    if (ctx.ui.activeModal == ActiveModal::NONE) {
        float pillX = topLeft.position.x + 392.0f;
        const float pillY = topLeft.position.y + topLeft.size.y + 5.0f;
        auto drawMicroPill = [&](const std::string& txt, sf::Color accent) {
            const float mw = MeasureUiTextW(assets, txt, 11.0f) + 14.0f;
            if (pillX + mw > sw - 380.0f) return;
            const sf::FloatRect pr{{std::round(pillX), pillY}, {mw, 19.0f}};
            DrawFilledRect(target, pr, {20, 16, 28, 220});
            DrawRectOutline(target, pr, 1.0f, accent);
            DrawUiText(target, assets, txt, pr.position.x + 7.0f, pr.position.y + 3.0f, 11.0f, accent);
            pillX += mw + 6.0f;
        };
        if (ctx.tech.caffeineJitterTimer > 0.5f) drawMicroPill(fmt::format("JITTERS {:.0f}s", ctx.tech.caffeineJitterTimer), TextureStyleSpec::SCHEM_AMBER);
        if (ctx.server.felineWeightBoostTimer > 0.5f) drawMicroPill(fmt::format("CAT +10% {:.0f}s", ctx.server.felineWeightBoostTimer), {255, 168, 206, 255});
        if (ctx.economy.bossRushBillingTimer > 0.5f) drawMicroPill(fmt::format("RUSH +25% {:.0f}s", ctx.economy.bossRushBillingTimer), TextureStyleSpec::SCHEM_TAB_CYAN);
        if (ctx.economy.bossStandupPending && ctx.economy.dayNumber >= 2) drawMicroPill("STANDUP DUE!", TextureStyleSpec::SCHEM_AMBER);
        if (ctx.tech.chronicStrain >= 60.0f && ctx.tech.ergoClearanceTimer <= 0.0f) drawMicroPill("STRAIN! (CLINIC)", TextureStyleSpec::SCHEM_RED);
        if (ctx.economy.daysSinceHomeVisit >= 2 && ctx.economy.homeHarmonyTimer <= 0.0f) drawMicroPill("HOMESICK!", TextureStyleSpec::SCHEM_HEAT);
        if (!ctx.server.inTransitOrders.empty()) {
            const auto& ord = ctx.server.inTransitOrders.front();
            drawMicroPill(fmt::format("COURIER {:.0f}s: {}", std::max(1.0f, std::ceil(ord.etaSec)), ord.label),
                          TextureStyleSpec::SCHEM_BLUE);
        }
    }

    // -------------------------------------------------------------------------
    // TOP-RIGHT TECHNICIAN PORTRAIT + VITALS, MOOD & SPRINT STAMINA PANEL
    // -------------------------------------------------------------------------
    const sf::FloatRect topRight{{sw - trW - 14.0f, 12.0f}, {trW, 108.0f}};
    ctx.ui.hudExclusionRects.push_back(topRight);
    DrawNineSlice(target, assets.uiPanelFrame, topRight, 12.0f, 12.0f, 12.0f, 12.0f);

    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    const int hudExpr = (ctx.tech.moodBracket == MoodBracket::HAPPY) ? 0
                      : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? 0 : 2);
    DrawPortraitBust(target, assets, cid, cid, hudExpr,
                     {{topRight.position.x + 12.0f, topRight.position.y + 14.0f}, {62.0f, 62.0f}}, true);
    const float nameW = MeasureUiTextW(assets, ctx.profile.playerName, 11.5f);
    DrawUiText(target, assets, ctx.profile.playerName,
               topRight.position.x + 12.0f + std::max(0.0f, (62.0f - nameW) * 0.5f),
               topRight.position.y + 82.0f, 11.5f, TextureStyleSpec::UI_INK);

    const float vX = topRight.position.x + 82.0f;
    const int moodIcon = (ctx.tech.moodBracket == MoodBracket::HAPPY) ? 2
                       : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? 3 : 4);
    const char* moodLbl = (ctx.tech.moodBracket == MoodBracket::HAPPY) ? "HAPPY"
                        : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? "NEUTRAL" : "BURNOUT");
    const sf::Color moodFill = (ctx.tech.moodBracket == MoodBracket::HAPPY) ? TextureStyleSpec::SCHEM_GREEN
                             : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_RED);

    DrawUiIcon(target, assets, moodIcon, vX, topRight.position.y + 10.0f, 15.0f);
    DrawUiText(target, assets, moodLbl, vX + 19.0f, topRight.position.y + 11.0f, 12.0f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vX + 98.0f, topRight.position.y + 10.0f}, {160.0f, 13.0f}},
                       ctx.tech.mood / 100.0f, moodFill);

    DrawUiIcon(target, assets, 5, vX, topRight.position.y + 28.0f, 15.0f);
    DrawUiText(target, assets, "HP", vX + 19.0f, topRight.position.y + 29.0f, 12.0f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vX + 98.0f, topRight.position.y + 28.0f}, {160.0f, 13.0f}},
                       ctx.tech.health / 100.0f, {226, 74, 74, 255});

    DrawUiIcon(target, assets, 6, vX, topRight.position.y + 46.0f, 15.0f);
    DrawUiText(target, assets, "FOOD", vX + 19.0f, topRight.position.y + 47.0f, 12.0f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vX + 98.0f, topRight.position.y + 46.0f}, {160.0f, 13.0f}},
                       ctx.tech.hunger / 100.0f, {236, 168, 62, 255});

    DrawUiIcon(target, assets, 14, vX, topRight.position.y + 64.0f, 15.0f);
    DrawUiText(target, assets, "ENERGY", vX + 19.0f, topRight.position.y + 65.0f, 11.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vX + 98.0f, topRight.position.y + 64.0f}, {160.0f, 13.0f}},
                       ctx.tech.energy / 100.0f, TextureStyleSpec::SCHEM_BLUE);

    DrawStatusIcon(target, assets, 5, vX, topRight.position.y + 82.0f, 15.0f);
    DrawUiText(target, assets, ctx.tech.sprintExhaustTimer > 0.0f ? "WINDED" : "SPRINT",
               vX + 19.0f, topRight.position.y + 83.0f, 11.5f,
               ctx.tech.sprintExhaustTimer > 0.0f ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vX + 98.0f, topRight.position.y + 82.0f}, {160.0f, 13.0f}},
                       ctx.tech.stamina / std::max(1.0f, ctx.tech.maxStamina),
                       ctx.tech.sprintExhaustTimer > 0.0f ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_TAB_CYAN);

    // -------------------------------------------------------------------------
    // BOTTOM-RIGHT QUICK-DOCK + CONTEXTUAL [E] INTERACT BUTTON
    // (Strictly inert whenever ANY modal or blocking Story Card is active!)
    // -------------------------------------------------------------------------
    const std::array<std::string, 6> dockLbls = {{
        fmt::format("[{}] Map",      KeyToShortName(ctx.settings.keys.openMap)),
        fmt::format("[{}] Phone",    KeyToShortName(ctx.settings.keys.openPhone)),
        fmt::format("[{}] Goals",    KeyToShortName(ctx.settings.keys.openGoals)),
        fmt::format("[{}] Gear",     KeyToShortName(ctx.settings.keys.openGear)),
        fmt::format("[{}] Trophies", KeyToShortName(ctx.settings.keys.openTrophies)),
        fmt::format("[{}] Menu",     KeyToShortName(ctx.settings.keys.openPause))
    }};
    const ActiveModal dockModals[6] = {
        ActiveModal::TOWN_MAP, ActiveModal::FAMILY_PHONE, ActiveModal::CHAPTER_ROADMAP,
        ActiveModal::GEAR_INVENTORY, ActiveModal::ACHIEVEMENTS, ActiveModal::PAUSE_MENU
    };
    const bool goalsHot = CanOpenModDraft(ctx) || EvaluateChapterStatus(ctx).readyForClimax;
    const float btnW = (sw < 1080.0f) ? 86.0f : 100.0f;
    const float dockGap = (sw < 1080.0f) ? 4.0f : 6.0f;
    const float dockTotalW = 6.0f * btnW + 5.0f * dockGap;
    const float dockX0 = sw - 14.0f - dockTotalW;
    const float dockY = sh - 52.0f;
    ctx.ui.hudExclusionRects.push_back({{dockX0 - 4.0f, dockY - 4.0f}, {dockTotalW + 8.0f, 46.0f}});

    const sf::FloatRect phoneDockRect{{dockX0 + 1.0f * (btnW + dockGap), dockY}, {btnW, 38.0f}};
    const bool dockBlocked = (ctx.ui.activeModal != ActiveModal::NONE) || IsStoryReadingBlocking(ctx);
    ctx.ui.blockModalInputThisFrame = dockBlocked;
    for (int i = 0; i < 6; ++i) {
        const sf::FloatRect br{{dockX0 + static_cast<float>(i) * (btnW + dockGap), dockY}, {btnW, 38.0f}};
        const bool hl = (ctx.ui.activeModal == dockModals[i]) ||
                        (i == 2 && goalsHot) ||
                        (i == 1 && ctx.economy.unreadPhoneAlert);
        if (DrawHearthButton(target, ctx, assets, br, dockLbls[static_cast<size_t>(i)], true, hl)) {
            SwitchActiveModal(ctx, dockModals[i], audio);
        }
    }
    ctx.ui.blockModalInputThisFrame = false;

    if (ctx.ui.activeModal == ActiveModal::NONE && !ctx.transition.inputLocked &&
        !ctx.tech.isPerformingTask && !IsStoryReadingBlocking(ctx)) {
        if (ctx.tech.isSeated) {
            const float restW = 124.0f;
            const float standW = 132.0f;
            const sf::FloatRect restBtn{{dockX0 - restW - 8.0f, dockY - 2.0f}, {restW, 40.0f}};
            const sf::FloatRect standBtn{{restBtn.position.x - standW - 6.0f, dockY - 2.0f}, {standW, 40.0f}};
            ctx.ui.hudExclusionRects.push_back(restBtn);
            ctx.ui.hudExclusionRects.push_back(standBtn);
            if (DrawHearthButton(target, ctx, assets, restBtn, "Rest +1h [F]", true, false)) {
                PassTimeWhileSeated(ctx, audio);
            }
            if (DrawHearthButton(target, ctx, assets, standBtn, "Stand Up [E]", true, true)) {
                StandUpFromSeat(ctx, &audio);
            }
        } else {
            const InteractionCandidate cand = FindNearestInteraction(ctx, 46.0f);
            if (cand.valid) {
                const float actW = std::clamp(MeasureUiTextW(assets, cand.label, 14.5f) + 28.0f, 156.0f, 272.0f);
                const sf::FloatRect actBtn{{dockX0 - actW - 10.0f, dockY - 2.0f}, {actW, 40.0f}};
                ctx.ui.hudExclusionRects.push_back(actBtn);
                if (DrawHearthButton(target, ctx, assets, actBtn, cand.label, true, true)) {
                    TriggerInteraction(ctx, audio);
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // GENSHIN-STYLE MID-LEFT MISSION TRACKER + BOTTOM-LEFT 5-SLOT INVENTORY BAR
    // -------------------------------------------------------------------------
    RenderSideMissionTracker(target, ctx, assets, audio);
    RenderInventoryHotbar(target, ctx, assets, audio);

    // -------------------------------------------------------------------------
    // COZY HEARTH TOP-MIDDLE LIVE EVENT BANNER (SURGE / CLIMAX / AUDIT) & TOASTS
    // -------------------------------------------------------------------------
    float toastAnchorY = 84.0f;

    if (ctx.campaign.surge.active && ctx.ui.activeModal == ActiveModal::NONE) {
        const auto& sg = ctx.campaign.surge;
        const bool tallHud = (sh >= 820.0f);
        const float cardW = std::clamp(sw - 740.0f, 480.0f, 610.0f);
        const float cardH = tallHud ? 88.0f : 78.0f;
        const float cardX = std::round((sw - cardW) * 0.5f);
        const float cardY = tallHud ? 92.0f : 86.0f;
        const sf::FloatRect card{{cardX, cardY}, {cardW, cardH}};
        ctx.ui.hudExclusionRects.push_back(card);

        // Warm Cozy Hearth 9-Slice Frame + Soft Drop Shadow (unmistakable over dark datacenter floor!)
        DrawFilledRect(target, {{cardX + 4.0f, cardY + 5.0f}, {cardW, cardH}}, {20, 12, 16, 138});
        DrawNineSlice(target, assets.uiPanelFrame, card, 12.0f, 12.0f, 12.0f, 12.0f);

        // Pulsing colored top accent rim inside parchment frame to immediately catch the player's eye
        const bool urgentTime = (sg.timeLeft <= 10.0f);
        const bool pulseBeat = (static_cast<int>(ctx.ui.uiAnimTime * (urgentTime ? 6.0f : 3.0f)) % 2 == 0);
        const sf::Color accentCol = urgentTime
                                  ? (pulseBeat ? TextureStyleSpec::UI_JAM_RED : sf::Color{226, 86, 54, 255})
                                  : (sg.isChapterClimax
                                     ? (pulseBeat ? sf::Color{216, 138, 36, 255} : sf::Color{188, 96, 36, 255})
                                     : (sg.isInvestorAudit ? sf::Color{198, 94, 34, 255} : sf::Color{38, 148, 86, 255}));
        DrawFilledRect(target, {{cardX + 10.0f, cardY + 8.0f}, {5.0f, cardH - 16.0f}}, accentCol);

        // Wooden Nameplate Ribbon perched on top edge clearly stating the event type
        const char* badgeTxt = sg.isChapterClimax ? "CHAPTER CLIMAX EVENT"
                             : (sg.isInvestorAudit ? "LIVE INVESTOR AUDIT" : "TRAFFIC SURGE EVENT");
        const float bFs = tallHud ? 13.5f : 12.0f;
        const float bW = MeasureUiTextW(assets, badgeTxt, bFs) + 34.0f;
        const float bH = tallHud ? 26.0f : 22.0f;
        const sf::FloatRect badgeRect{{std::round(cardX + (cardW - bW) * 0.5f), cardY - bH + 7.0f}, {bW, bH}};
        DrawNineSlice(target, assets.uiNameplate, badgeRect, 7.0f, 4.0f, 7.0f, 4.0f);
        DrawUiText(target, assets, badgeTxt,
                   badgeRect.position.x + 17.0f, badgeRect.position.y + (bH - bFs) * 0.5f - 1.0f,
                   bFs, {255, 240, 198, 255});

        // Strip redundant "CLIMAX: " prefix since the wooden badge already announces it
        std::string cleanTitle = sg.title;
        if (cleanTitle.rfind("CLIMAX: ", 0) == 0) {
            cleanTitle = cleanTitle.substr(8);
        }
        const float titleFs = tallHud ? 16.5f : 14.5f;
        const float innerX = cardX + 24.0f;
        const float innerR = cardX + cardW - 18.0f;

        // Countdown timer pill on top-right of the card
        const std::string timeStr = fmt::format("{:.0f}s LEFT", std::max(0.0f, sg.timeLeft));
        const float tFs = tallHud ? 14.0f : 12.5f;
        const float tPillW = MeasureUiTextW(assets, timeStr, tFs) + 20.0f;
        const float tPillH = tallHud ? 25.0f : 22.0f;
        const sf::FloatRect tPill{{innerR - tPillW, cardY + 14.0f}, {tPillW, tPillH}};
        DrawFilledRect(target, tPill, urgentTime ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_MAHOGANY);
        DrawRectOutline(target, tPill, 1.5f, TextureStyleSpec::OUTLINE_PLUM);
        DrawUiText(target, assets, timeStr,
                   tPill.position.x + 10.0f, tPill.position.y + (tPillH - tFs) * 0.5f - 1.0f,
                   tFs, sf::Color::White);

        // Star icon + bold readable dark-ink event title
        float titleStartX = innerX;
        if (HasTexture(assets.worldFxSprites)) {
            const sf::Vector2u fsz = assets.worldFxSprites.getSize();
            const int cw = static_cast<int>(fsz.x / 6u);
            const int ch = static_cast<int>(fsz.y);
            sf::Sprite star(assets.worldFxSprites, sf::IntRect{{cw, 0}, {cw, ch}});
            star.setScale({20.0f / std::max(1.0f, static_cast<float>(cw)),
                           20.0f / std::max(1.0f, static_cast<float>(ch))});
            star.setPosition({innerX - 2.0f, cardY + 14.0f});
            target.draw(star);
            titleStartX += 24.0f;
        }
        DrawUiText(target, assets, cleanTitle, titleStartX, cardY + 16.0f, titleFs, TextureStyleSpec::UI_INK);

        // Wide Cozy Hearth Progress Bar + Clear REQ Goal + Reward Badge
        const float barY = cardY + (tallHud ? 46.0f : 42.0f);
        const float barH = tallHud ? 26.0f : 22.0f;
        const std::string rightTag = sg.isInvestorAudit
            ? std::string("HOLD <83C")
            : fmt::format("+${:.0f}C  +${:.0f}P", sg.rewardCorp, sg.rewardPers);
        const float rFs = tallHud ? 13.5f : 12.0f;
        const float rTagW = MeasureUiTextW(assets, rightTag, rFs) + 18.0f;
        const sf::FloatRect rPill{{innerR - rTagW, barY}, {rTagW, barH}};
        DrawFilledRect(target, rPill, sg.isInvestorAudit ? sf::Color{176, 62, 36, 245} : sf::Color{34, 118, 66, 245});
        DrawRectOutline(target, rPill, 1.5f, TextureStyleSpec::OUTLINE_PLUM);
        DrawUiText(target, assets, rightTag,
                   rPill.position.x + 9.0f, rPill.position.y + (barH - rFs) * 0.5f - 1.0f,
                   rFs, {255, 248, 224, 255});

        const float progW = std::max(140.0f, (rPill.position.x - 10.0f) - innerX);
        const sf::FloatRect progRect{{innerX, barY}, {progW, barH}};
        const float ratio = std::clamp(sg.reqProgress / std::max(1.0f, sg.reqTarget), 0.0f, 1.0f);
        DrawHearthProgress(target, assets, progRect, ratio,
                           sg.isInvestorAudit ? sf::Color{228, 126, 46, 255} : TextureStyleSpec::SCHEM_GREEN);

        const std::string progTxt = fmt::format("{:.0f} / {:.0f} REQ  ({:.0f}%)",
                                                sg.reqProgress, sg.reqTarget, ratio * 100.0f);
        const float pFs = tallHud ? 13.5f : 12.0f;
        const float pTw = MeasureUiTextW(assets, progTxt, pFs);
        DrawShadowedUiText(target, assets, progTxt,
                           progRect.position.x + (progRect.size.x - pTw) * 0.5f,
                           progRect.position.y + (barH - pFs) * 0.5f - 1.0f,
                           pFs, sf::Color::White);

        toastAnchorY = cardY + cardH + 10.0f;
    }

    // Cozy Hearth Location Arrival Banner when entering a new building or district!
    if (ctx.ui.activeModal == ActiveModal::NONE && ctx.ui.locationBannerTimer > 0.0f && !ctx.ui.locationBannerText.empty()) {
        const float fadeIn = std::clamp((2.6f - ctx.ui.locationBannerTimer) * 3.8f, 0.0f, 1.0f);
        const float fadeOut = std::clamp(ctx.ui.locationBannerTimer * 2.2f, 0.0f, 1.0f);
        const float alpha01 = std::min(fadeIn, fadeOut);
        const float slideY = (1.0f - EaseOutCubic(fadeIn)) * -18.0f;
        const float bw = std::max(260.0f, MeasureUiTextW(assets, ctx.ui.locationBannerText, 16.5f) + 52.0f);
        const sf::FloatRect bRect{{std::round((sw - bw) * 0.5f), toastAnchorY + slideY}, {bw, 36.0f}};
        const uint8_t a = static_cast<uint8_t>(alpha01 * 255.0f);
        DrawNineSlice(target, assets.uiNameplate, bRect, 8.0f, 5.0f, 8.0f, 5.0f, {255, 255, 255, a});
        const float tw2 = MeasureUiTextW(assets, ctx.ui.locationBannerText, 16.5f);
        DrawUiText(target, assets, ctx.ui.locationBannerText,
                   bRect.position.x + (bw - tw2) * 0.5f, bRect.position.y + 8.0f, 16.5f, {255, 248, 224, a});
        toastAnchorY += 42.0f;
    }

    // v4.0 Readable Stacked Notification Feed (up to 4 cards, zero overwriting, crisp typography!)
    if (!ctx.progression.banner.active && !ctx.ui.notifications.empty()) {
        float ny = toastAnchorY;
        const float maxCardW = std::min(sw - 120.0f, 540.0f);
        for (const auto& nc : ctx.ui.notifications) {
            const float fadeOut = std::clamp(nc.life * 2.5f, 0.0f, 1.0f);
            const uint8_t a = static_cast<uint8_t>(fadeOut * 255.0f);
            const float slideY = (1.0f - EaseOutBack(nc.slideAnim01)) * -18.0f;
            const bool hasDetail = !nc.detail.empty();
            const float titleFs = 14.5f;
            const float detFs = 12.0f;
            const float textW = std::max(MeasureUiTextW(assets, nc.title, titleFs),
                                         hasDetail ? MeasureUiTextW(assets, nc.detail, detFs) : 0.0f);
            const float iconPad = (nc.iconKind == 1) ? 34.0f : 0.0f;
            const float cw = std::clamp(textW + 46.0f + iconPad, 260.0f, maxCardW);
            const float ch = hasDetail ? 52.0f : 38.0f;
            const sf::FloatRect nr{{std::round((sw - cw) * 0.5f), std::round(ny + slideY)}, {cw, ch}};
            ctx.ui.hudExclusionRects.push_back(nr);

            DrawFilledRect(target, {{nr.position.x + 3.0f, nr.position.y + 4.0f}, nr.size},
                           {20, 14, 22, static_cast<uint8_t>(118.0f * fadeOut)});
            DrawNineSlice(target, assets.uiDialogue, nr, 10.0f, 10.0f, 10.0f, 10.0f, {255, 255, 255, a});
            DrawFilledRect(target, {{nr.position.x + 9.0f, nr.position.y + 7.0f}, {5.0f, ch - 14.0f}},
                           {nc.accent.r, nc.accent.g, nc.accent.b, a});
            if (nc.iconKind == 1) {
                DrawFoodIcon(target, assets, 15, nr.position.x + 19.0f, nr.position.y + (ch - 28.0f) * 0.5f, 28.0f);
            }
            const float tx = nr.position.x + 22.0f + iconPad;
            if (hasDetail) {
                DrawUiText(target, assets, nc.title, tx, nr.position.y + 8.0f, titleFs,
                           {TextureStyleSpec::UI_INK.r, TextureStyleSpec::UI_INK.g, TextureStyleSpec::UI_INK.b, a});
                DrawUiText(target, assets, nc.detail, tx, nr.position.y + 28.0f, detFs,
                           {TextureStyleSpec::UI_MAHOGANY.r, TextureStyleSpec::UI_MAHOGANY.g, TextureStyleSpec::UI_MAHOGANY.b, a});
            } else {
                DrawUiText(target, assets, nc.title, tx, nr.position.y + (ch - titleFs) * 0.5f - 1.0f, titleFs,
                           {TextureStyleSpec::UI_INK.r, TextureStyleSpec::UI_INK.g, TextureStyleSpec::UI_INK.b, a});
            }
            ny += ch + 6.0f;
        }
    }

    // -------------------------------------------------------------------------
    // ACTIVE MODAL WINDOWS (Suppress modal clicks while Story Chat overlays it!)
    // -------------------------------------------------------------------------
    const bool storyOverlaysModal = ctx.progression.chatActive &&
                                    ctx.ui.activeModal != ActiveModal::NONE &&
                                    ctx.ui.activeModal != ActiveModal::MINIGAME &&
                                    !IsMandatoryModal(ctx.ui.activeModal);
    ctx.ui.blockModalInputThisFrame = storyOverlaysModal;
    switch (ctx.ui.activeModal) {
        case ActiveModal::SERVER_SCHEMATIC:
            RenderServerSchematicOverlay(target, ctx, assets, audio);
            break;
        case ActiveModal::ADMIN_DESK:
            RenderAdminDeskModal(target, ctx, assets, audio);
            break;
        case ActiveModal::CLINIC_DIALOG:
            RenderClinicModal(target, ctx, assets, audio);
            break;
        case ActiveModal::CLINIC_KIOSK:
            RenderClinicKioskModal(target, ctx, assets, audio);
            break;
        case ActiveModal::RETAIL_DINER_SHOP:
            RenderRetailDinerModal(target, ctx, assets, audio);
            break;
        case ActiveModal::DINER_MENU:
            RenderDinerModal(target, ctx, assets, audio);
            break;
        case ActiveModal::ESPRESSO_CAFE:
            RenderEspressoModal(target, ctx, assets, audio);
            break;
        case ActiveModal::VENDING_MACHINE:
            RenderVendingModal(target, ctx, assets, audio);
            break;
        case ActiveModal::HARDWARE_SHOP:
            RenderHardwareShopModal(target, ctx, assets, audio);
            break;
        case ActiveModal::BOSS_OFFICE:
            RenderBossOfficeModal(target, ctx, assets, audio);
            break;
        case ActiveModal::FAMILY_PHONE:
            RenderFamilyPhoneModal(target, ctx, assets, audio);
            break;
        case ActiveModal::GEAR_INVENTORY:
            RenderGearAndHelpModal(target, ctx, assets, audio, false);
            break;
        case ActiveModal::HELP_CONTROLS:
            RenderGearAndHelpModal(target, ctx, assets, audio, true);
            break;
        case ActiveModal::SETTINGS_MENU:
            RenderSettingsModal(target, window, ctx, assets, audio);
            break;
        case ActiveModal::PAUSE_MENU:
            RenderPauseMenuModal(target, ctx, assets, audio);
            break;
        case ActiveModal::ACHIEVEMENTS:
            RenderAchievementsModal(target, ctx, assets, audio);
            break;
        case ActiveModal::MINIGAME:
            UpdateAndRenderMinigameModal(target, ctx, assets, audio, dt);
            break;
        case ActiveModal::WORKBENCH_HUB:
            RenderWorkbenchHubModal(target, ctx, assets, audio);
            break;
        case ActiveModal::BUS_TRANSIT:
            RenderBusTransitModal(target, ctx, assets, audio);
            break;
        case ActiveModal::DAY_SUMMARY:
            RenderDaySummaryModal(target, ctx, assets, audio);
            break;
        case ActiveModal::CHAPTER_ROADMAP:
            RenderChapterRoadmapModal(target, ctx, assets, audio);
            break;
        case ActiveModal::MOD_DRAFT:
            RenderModDraftModal(target, ctx, assets, audio);
            break;
        case ActiveModal::DILEMMA:
            RenderDilemmaModal(target, ctx, assets, audio);
            break;
        case ActiveModal::CHAPTER_FINALE:
            RenderChapterFinaleModal(target, ctx, assets, audio);
            break;
        case ActiveModal::HOME_BED_REST:
            RenderHomeBedModal(target, ctx, assets, audio);
            break;
        case ActiveModal::TOWN_MAP:
            RenderTownMapModal(target, ctx, assets, audio);
            break;
        case ActiveModal::CONTROL_SETTINGS:
            RenderControlSettingsModal(target, ctx, assets, audio);
            break;
        case ActiveModal::NONE:
            break;
    }
    ctx.ui.blockModalInputThisFrame = false;

    // -------------------------------------------------------------------------
    // v4.0 INTERACTIVE COACH MARK / SPOTLIGHT TUTORIAL OVERLAY
    // -------------------------------------------------------------------------
    if (ctx.settings.tutorialSpotlightsEnabled && !ctx.progression.chatActive &&
        ctx.transition.phase == TransitionPhase::NONE) {
        if (ctx.ui.activeSpotlight.active && ctx.ui.activeModal == ActiveModal::ADMIN_DESK) {
            DrawCoachMarkSpotlight(target, ctx, assets, audio, ctx.ui.activeSpotlight.targetScreenRect,
                                   ctx.ui.activeSpotlight.title, ctx.ui.activeSpotlight.hint, 3);
        } else if (ctx.ui.activeModal == ActiveModal::NONE) {
            auto worldSpotRect = [&](sf::Vector2f wPos, float halfW, float halfH) -> sf::FloatRect {
                const sf::Vector2f s0 = WorldToScreenExact(ctx, {wPos.x - halfW, wPos.y - halfH});
                const sf::Vector2f s1 = WorldToScreenExact(ctx, {wPos.x + halfW, wPos.y + halfH});
                return {{s0.x, s0.y}, {std::max(36.0f, s1.x - s0.x), std::max(36.0f, s1.y - s0.y)}};
            };
            const ObjectiveWaypoint wp = ResolveActiveObjectiveWaypoint(ctx);
            if (!IsAchievementUnlocked(ctx.progression, AchievementId::FIRST_BOOT) &&
                ctx.world.activeScene == SceneId::EXTERIOR_CITY && wp.valid) {
                DrawCoachMarkSpotlight(target, ctx, assets, audio, worldSpotRect(wp.worldPos, 32.0f, 32.0f),
                                       "Step 1: Enter AI Datacenter HQ",
                                       "Walk to the entrance door and press [E] to begin your first shift.", 0);
            } else if (IsAchievementUnlocked(ctx.progression, AchievementId::FIRST_BOOT) &&
                       !IsAchievementUnlocked(ctx.progression, AchievementId::PIPELINE_INSPECTOR) &&
                       ctx.world.activeScene == SceneId::INTERIOR_DATACENTER && wp.valid) {
                DrawCoachMarkSpotlight(target, ctx, assets, audio, worldSpotRect(wp.worldPos, 34.0f, 38.0f),
                                       "Step 2: Inspect Server Rack C1",
                                       "Approach Cluster C1 Rack and press [E] to inspect live telemetry.", 1);
            } else if (IsAchievementUnlocked(ctx.progression, AchievementId::PIPELINE_INSPECTOR) &&
                       ctx.progression.upgradesBought == 0 && ctx.server.inTransitOrders.empty() &&
                       ctx.server.deliveredCrates.empty() && ctx.tech.heldItem == HeldItemKind::NONE &&
                       ctx.world.activeScene == SceneId::INTERIOR_DATACENTER && wp.valid) {
                DrawCoachMarkSpotlight(target, ctx, assets, audio, worldSpotRect(wp.worldPos, 34.0f, 34.0f),
                                       "Step 3: Open NOC Admin PC",
                                       "Press [E] at the Admin PC to order your first hardware upgrade.", 2);
            } else if (!ctx.server.deliveredCrates.empty() && ctx.tech.heldItem == HeldItemKind::NONE &&
                       ctx.world.activeScene == SceneId::INTERIOR_DATACENTER && wp.valid) {
                DrawCoachMarkSpotlight(target, ctx, assets, audio, worldSpotRect(wp.worldPos, 28.0f, 28.0f),
                                       "Pick Up Delivered Hardware",
                                       "Press [E] at the Drop Mat, then carry it to its exact glowing station.", 4);
            } else if (ctx.economy.rentOverdue) {
                DrawCoachMarkSpotlight(target, ctx, assets, audio, phoneDockRect,
                                       "Family Phone Alert",
                                       "Open Family Phone [P] to read messages & pay rent.", 5);
            }
        }
    }

    // -------------------------------------------------------------------------
    // GOLDEN ACHIEVEMENT BANNER & CONTEXTUAL STORY CHAT COACH (OVER MODALS!)
    // -------------------------------------------------------------------------
    if (ctx.progression.banner.active) {
        ctx.ui.hudExclusionRects.push_back({{0.0f, 74.0f}, {sw, 50.0f}});
    }
    RenderAchievementBanner(target, ctx, assets);
    RenderStoryChatCoachOverlay(target, ctx, assets, audio);

    // -------------------------------------------------------------------------
    // SMOOTH FADE-TO-BLACK SCENE TRANSITION OVERLAY
    // -------------------------------------------------------------------------
    if (ctx.transition.alpha > 0.001f) {
        const uint8_t a = static_cast<uint8_t>(std::clamp(ctx.transition.alpha * 255.0f, 0.0f, 255.0f));
        DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {8, 10, 14, a});
    }
}

} // namespace yit
