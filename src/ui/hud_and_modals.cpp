#include "ui.hpp"
#include "math_utils.hpp"
#include "minigames.hpp"
#include "progression.hpp"
#include "render.hpp"
#include "save_system.hpp"
#include "sim.hpp"
#include "world.hpp"
#include <SFML/Graphics/Sprite.hpp>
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
    const bool hover = math::RectContains(bounds, ctx.input.mouseScreenPos);
    const bool clicked = hover && ctx.input.mouseLeftReleased;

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

sf::FloatRect BeginCenteredHearthModal(sf::RenderTarget& target, GameContext& ctx,
                                       const AssetPack& assets, const AudioBank& audio,
                                       const std::string& title, float maxW, float maxH) {
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {14, 10, 18, 178});

    const float w = std::min(sw - 36.0f, maxW);
    const float h = std::min(sh - 36.0f, maxH);
    const sf::FloatRect box{{std::round((sw - w) * 0.5f), std::round((sh - h) * 0.5f)}, {w, h}};
    DrawNineSlice(target, assets.uiPanelFrame, box, 12.0f, 12.0f, 12.0f, 12.0f);

    const float titleW = std::max(240.0f, MeasureUiTextW(assets, title, 18.0f) + 38.0f);
    const sf::FloatRect plate{{box.position.x + 18.0f, box.position.y - 12.0f}, {titleW, 30.0f}};
    DrawNineSlice(target, assets.uiNameplate, plate, 6.0f, 4.0f, 6.0f, 4.0f);
    DrawUiText(target, assets, title, plate.position.x + 14.0f, plate.position.y + 6.0f, 17.0f, sf::Color::White);

    const sf::FloatRect closeBtn{{box.position.x + box.size.x - 88.0f, box.position.y + 12.0f}, {72.0f, 28.0f}};
    if (DrawHearthButton(target, ctx, assets, closeBtn, "Close", true, false)) {
        ctx.ui.activeModal = ActiveModal::NONE;
        audio.PlayClick();
    }
    return box;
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "IT Admin PC Terminal  //  NEXUS-OS v2.5", 890.0f, 622.0f);

    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 420.0f, box.position.y + 13.0f, true, ctx.economy.companyMoney);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 252.0f, box.position.y + 13.0f, false, ctx.economy.personalMoney);

    const char* pcTabs[3] = {"1. Hardware Upgrades", "2. AI Contracts", "3. Payroll & Finance"};
    const float tabY = box.position.y + 48.0f;
    for (int t = 0; t < 3; ++t) {
        const sf::FloatRect tb{{box.position.x + 22.0f + static_cast<float>(t) * 204.0f, tabY}, {196.0f, 32.0f}};
        if (DrawHearthTab(target, ctx, assets, tb, pcTabs[t], ctx.ui.pcTab == t)) {
            ctx.ui.pcTab = t;
            audio.PlayClick();
        }
    }

    const sf::FloatRect liveSchemBtn{{box.position.x + box.size.x - 236.0f, tabY}, {214.0f, 32.0f}};
    if (DrawHearthButton(target, ctx, assets, liveSchemBtn, "View Rack Telemetry ->", true, false)) {
        ctx.ui.activeModal = ActiveModal::SERVER_SCHEMATIC;
        audio.PlayClick();
        return;
    }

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
        if (!ctx.server.inTransitOrders.empty() || !ctx.server.deliveredCrates.empty() ||
            ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
            std::string holdStr = (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE)
                                      ? ctx.tech.carriedOrder.label
                                      : std::string("None");
            if (holdStr.size() > 16) holdStr = holdStr.substr(0, 15) + ".";
            hdrLine = fmt::format("Shipping: {} Transit | {} Mat | Hold: {}",
                                  ctx.server.inTransitOrders.size(),
                                  ctx.server.deliveredCrates.size(),
                                  holdStr);
        }
        DrawUiText(target, assets, hdrLine, box.position.x + 22.0f, bodyY + 6.0f, 13.5f,
                   (!ctx.server.deliveredCrates.empty() || !ctx.server.inTransitOrders.empty())
                       ? TextureStyleSpec::UI_MAHOGANY : TextureStyleSpec::UI_INK);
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
        const DifficultyLevel diffLv = ctx.profile.difficulty;

        const std::array<PcUpgradeCardSpec, 9> cards = {{
            {12,
             cl.unlocked ? fmt::format("{} Compute Cores", cl.id) : fmt::format("Unlock Cluster {}", cl.id),
             cl.unlocked ? fmt::format("Installed: {} / 12 Cores", cl.installedCores) : "Cluster Offline / Locked",
             cl.unlocked
                 ? fmt::format("+1 Core -> {:.0f} TOK/s raw",
                               static_cast<float>(cl.installedCores + 1) * ctx.server.baseCoreRateTokPerGHz * cl.clockGHz)
                 : "Adds 2 Starter Cores + Batch Queue",
             cl.unlocked ? (static_cast<float>(cl.installedCores) / 12.0f) : 0.0f,
             GetEffectiveUpgradeCost(cl.unlocked ? GetCoreUpgradeCost(cl.installedCores) : GetClusterUnlockCost(ci), diffLv),
             true, cl.unlocked && cl.installedCores >= cl.maxCores},

            {12,
             fmt::format("{} HBM Bandwidth", cl.id),
             fmt::format("Level {}  ({:.0f} TOK/s)", cl.hbmLevel, cl.hbmMaxTokPerSec),
             fmt::format("Next: {:.0f} TOK/s ceiling", cl.hbmMaxTokPerSec + 88.0f),
             std::clamp(static_cast<float>(cl.hbmLevel) / 8.0f, 0.0f, 1.0f),
             GetEffectiveUpgradeCost(GetHbmUpgradeCost(cl.hbmLevel), diffLv), cl.unlocked, false},

            {14,
             fmt::format("{} Core Clock", cl.id),
             fmt::format("Level {}  ({:.2f} GHz)", cl.clockLevel, cl.clockGHz),
             fmt::format("Next: {:.2f} GHz (PSU ~Clk^1.5)", cl.clockGHz + 0.35f),
             std::clamp(static_cast<float>(cl.clockLevel) / 8.0f, 0.0f, 1.0f),
             GetEffectiveUpgradeCost(GetClockUpgradeCost(cl.clockLevel), diffLv), cl.unlocked, false},

            {7,
             "Fiber Uplink Trunk",
             fmt::format("Level {}  ({:.0f} REQ/s)", ctx.server.uplinkLevel, ctx.server.uplinkMaxReqPerSec),
             fmt::format("Next: {:.0f} REQ/s + Buffer", ctx.server.uplinkMaxReqPerSec + 14.0f),
             std::clamp(static_cast<float>(ctx.server.uplinkLevel) / 8.0f, 0.0f, 1.0f),
             GetEffectiveUpgradeCost(GetUplinkUpgradeCost(ctx.server.uplinkLevel), diffLv), true, false},

            {11,
             "Tokenizer Stage Engine",
             fmt::format("Level {}  ({:.0f} REQ/s)", ctx.server.tokenizerLevel, ctx.server.tokenizerMaxReqPerSec),
             ctx.server.tokenizerLevel >= 6
                 ? std::string("Maximum Tokenizer Throughput")
                 : fmt::format("Next: {:.0f} REQ/s -> Splitter Bus", ctx.server.tokenizerMaxReqPerSec + 18.0f),
             std::clamp(static_cast<float>(ctx.server.tokenizerLevel) / 6.0f, 0.0f, 1.0f),
             GetEffectiveUpgradeCost(GetTokenizerUpgradeCost(ctx.server.tokenizerLevel), diffLv), true, ctx.server.tokenizerLevel >= 6},

            {12,
             "Batch Queue Slots",
             fmt::format("Level {}  ({:.0f} Slots/Cluster)", ctx.server.batchSlotLevel, cl.queueCapacity),
             ctx.server.batchSlotLevel >= 4 ? "Max Queue Matrix Installed" : "Slots: 24 -> 36 -> 48 -> 64 / Cluster",
             std::clamp(static_cast<float>(ctx.server.batchSlotLevel) / 4.0f, 0.0f, 1.0f),
             GetEffectiveUpgradeCost(GetBatchSlotsUpgradeCost(ctx.server.batchSlotLevel), diffLv), true, ctx.server.batchSlotLevel >= 4},

            {14,
             "PSU Power Rail",
             fmt::format("Rails {}/8  ({:.2f} kW)", ctx.server.psuLevel, ctx.server.psuMaxKW),
             fmt::format("Next: {:.2f} kW (Clears Breaker)", ctx.server.psuMaxKW + 1.25f),
             static_cast<float>(ctx.server.psuLevel) / 8.0f,
             GetEffectiveUpgradeCost(GetPsuUpgradeCost(ctx.server.psuLevel), diffLv), true, ctx.server.psuLevel >= 8},

            {13,
             (ctx.server.coolingFansInstalled >= 8) ? "Radiator Coil Bank" : "Cooling Fan Bank",
             (ctx.server.coolingFansInstalled >= 8)
                 ? fmt::format("Radiator Lv{}  ({:.0f}C)", ctx.server.radiatorLevel, ctx.server.currentTempC)
                 : fmt::format("Fans {}/8  ({:.0f}C)", ctx.server.coolingFansInstalled, ctx.server.currentTempC),
             "Lowers load temp away from 83C",
             static_cast<float>(ctx.server.coolingFansInstalled) / 8.0f,
             GetEffectiveUpgradeCost(GetFanUpgradeCost(ctx.server.coolingFansInstalled +
                               (ctx.server.coolingFansInstalled >= 8 ? ctx.server.radiatorLevel : 0)), diffLv),
             true, false},

            {0,
             "Datacenter Expansion",
             fmt::format("Room Tier {} / 4", ctx.world.datacenterRoomTier),
             (ctx.world.datacenterRoomTier >= 4) ? "Flagship Tier Unlocked" : "Adds Rack Bays + Ships Free Crate!",
             static_cast<float>(ctx.world.datacenterRoomTier) / 4.0f,
             GetEffectiveUpgradeCost(GetRoomTierCost(ctx.world.datacenterRoomTier), diffLv), true, ctx.world.datacenterRoomTier >= 4}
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
                {box.position.x + 22.0f + static_cast<float>(c) * (colW + 12.0f),
                 gridY0 + static_cast<float>(r) * (cardH + rowGap)},
                {colW, cardH}
            };
            const auto& sp = cards[static_cast<size_t>(i)];
            DrawNineSlice(target, assets.uiSlotNormal, cr, 6.0f, 6.0f, 6.0f, 6.0f);

            const sf::FloatRect iconBox{{cr.position.x + 10.0f, cr.position.y + 9.0f}, {34.0f, 34.0f}};
            DrawNineSlice(target, assets.uiSlotHover, iconBox, 6.0f, 6.0f, 6.0f, 6.0f);
            DrawUiIcon(target, assets, sp.icon, iconBox.position.x + 5.0f, iconBox.position.y + 5.0f, 24.0f);

            DrawUiText(target, assets, sp.title, cr.position.x + 52.0f, cr.position.y + 9.0f, 14.0f, kCardTitle);
            DrawUiText(target, assets, sp.statLine, cr.position.x + 52.0f, cr.position.y + 27.0f, 12.5f, kCardDesc);
            DrawHearthProgress(target, assets,
                               {{cr.position.x + 10.0f, cr.position.y + 48.0f}, {cr.size.x - 20.0f, 11.0f}},
                               sp.progress01, TextureStyleSpec::SCHEM_BLUE);
            DrawUiText(target, assets, sp.nextLine, cr.position.x + 10.0f, cr.position.y + 64.0f, 11.5f, kCardGain);

            const PendingUpgradeKind upKind = (i == 0 && !cl.unlocked)
                                              ? PendingUpgradeKind::UNLOCK_CLUSTER
                                              : kCardKinds[static_cast<size_t>(i)];
            const int queuedHere = CountQueuedOrdersOfKind(ctx, upKind, (i <= 2) ? ci : -1);
            std::string blockReason;
            const bool canOrder = !sp.maxed && sp.enabled && CanOrderHardwareUpgrade(ctx, upKind, ci, &blockReason);
            const sf::FloatRect fullBtn{{cr.position.x + 10.0f, cr.position.y + cr.size.y - 34.0f},
                                        {cr.size.x - 20.0f, 27.0f}};

            if (sp.maxed || !sp.enabled) {
                DrawHearthButton(target, ctx, assets, fullBtn,
                                 sp.maxed ? "MAXED OUT" : "Unlock Cluster First", false, false);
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
        DrawUiText(target, assets, "Active Inference Workload Contracts (Streaming $/TOK -> Company, Completion Bonus -> Personal):",
                   box.position.x + 22.0f, bodyY + 4.0f, 14.5f, TextureStyleSpec::UI_INK);
        float ry = bodyY + 34.0f;
        const auto& list = GetContracts();
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            const auto& c = list[static_cast<size_t>(i)];
            const bool current = (ctx.server.currentJobIndex == i);
            const sf::FloatRect row{{box.position.x + 22.0f, ry}, {bodyW, 74.0f}};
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
            DrawUiText(target, assets,
                       current ? fmt::format("GOAL {} / {} REQ", static_cast<int>(ctx.server.jobRequestsCompleted), c.targetRequests)
                               : fmt::format("TARGET {} REQ", c.targetRequests),
                       row.position.x + 418.0f, row.position.y + 51.0f, 12.0f, cTitle);

            const sf::FloatRect btn{{row.position.x + row.size.x - 142.0f, row.position.y + 19.0f}, {126.0f, 36.0f}};
            if (DrawHearthButton(target, ctx, assets, btn, current ? "ACTIVE" : "SELECT", !current, current)) {
                SelectContract(ctx, i, audio);
            }
            ry += 84.0f;
        }
    } else {
        const float halfW = (bodyW - 18.0f) * 0.5f;
        const sf::FloatRect corpCard{{box.position.x + 22.0f, bodyY + 10.0f}, {halfW, 180.0f}};
        const sf::FloatRect persCard{{corpCard.position.x + halfW + 18.0f, bodyY + 10.0f}, {halfW, 180.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, corpCard, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawNineSlice(target, assets.uiSlotNormal, persCard, 6.0f, 6.0f, 6.0f, 6.0f);

        DrawUiIcon(target, assets, 0, corpCard.position.x + 16.0f, corpCard.position.y + 16.0f, 30.0f);
        DrawUiText(target, assets, "COMPANY CAPITAL ($ CORP)", corpCard.position.x + 54.0f, corpCard.position.y + 20.0f, 16.0f, {134, 244, 162, 255});
        DrawUiText(target, assets, fmt::format("${:.2f}", ctx.economy.companyMoney), corpCard.position.x + 18.0f, corpCard.position.y + 62.0f, 28.0f, kCardTitle);
        DrawUiText(target, assets, fmt::format("Streaming Income: ${:.2f} / min", ctx.server.incomePerMin), corpCard.position.x + 18.0f, corpCard.position.y + 104.0f, 14.0f, kCardDesc);
        DrawUiText(target, assets, "Spent strictly on Server Hardware & Expansion.", corpCard.position.x + 18.0f, corpCard.position.y + 130.0f, 13.0f, kCardDesc);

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
        const char liveGrade = ComputeShiftGrade(ctx.economy.shiftActionCount, ctx.economy.shiftPerformanceScore);
        const double liveMult = GetShiftGradeMultiplier(liveGrade);
        DrawUiText(target, assets,
                   fmt::format("Shift Pay Cycle  |  Live Grade: {} ({:.0f}% Pay)  |  Actions: {}  |  Score: {:.0f}/100",
                               liveGrade, liveMult * 100.0, ctx.economy.shiftActionCount, ctx.economy.shiftPerformanceScore),
                   payCard.position.x + 18.0f, payCard.position.y + 14.0f, 14.5f,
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Metro Urgent Care  //  Dr. Elena Vance", 790.0f, 545.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 260.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    const sf::FloatRect vitBox{{box.position.x + 22.0f, box.position.y + 48.0f}, {box.size.x - 44.0f, 136.0f}};
    DrawNineSlice(target, assets.uiDialogue, vitBox, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawUiIcon(target, assets, 10, vitBox.position.x + 16.0f, vitBox.position.y + 14.0f, 28.0f);
    DrawUiText(target, assets, "\"Monitor your health & stress between shifts -- burnout halts overclocks!\"",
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

    const char* mState = (ctx.tech.moodBracket == MoodBracket::HAPPY) ? "HAPPY"
                       : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? "NEUTRAL" : "BURNOUT");
    DrawUiText(target, assets, fmt::format("MOOD ({}): {:.0f}%", mState, ctx.tech.mood),
               vitBox.position.x + 16.0f + (barW + 8.0f) * 2.0f, barY, 13.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{vitBox.position.x + 16.0f + (barW + 8.0f) * 2.0f, barY + 20.0f}, {barW - 10.0f, 18.0f}},
                       ctx.tech.mood / 100.0f, TextureStyleSpec::SCHEM_GREEN);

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
         {"+12 Mood", TextureStyleSpec::SCHEM_GREEN},
         {"", sf::Color::White},
         0},
        {2, "Stress & Burnout Therapy",
         "Guided acoustic decompression lowering stress before burnout hits.",
         45.0,
         {"-65 Stress", {128, 224, 198, 255}},
         {"+30 Mood", TextureStyleSpec::SCHEM_GREEN},
         {"+25 Energy", TextureStyleSpec::SCHEM_BLUE},
         1},
        {5, "Full Hospital Recovery & IV Drip",
         "Full restoration: 100% HP & Energy, clears all noise stress.",
         75.0,
         {"100% HP & NRG", {238, 108, 108, 255}},
         {"0% Stress", {128, 224, 198, 255}},
         {"+38 Mood", TextureStyleSpec::SCHEM_GREEN},
         2}
    };

    float cy = vitBox.position.y + vitBox.size.y + 16.0f;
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

        const bool canPay = (ctx.economy.personalMoney + 0.001 >= tc.cost);
        const sf::FloatRect btn{{row.position.x + row.size.x - 158.0f, row.position.y + 26.0f}, {142.0f, 44.0f}};
        if (DrawHearthButton(target, ctx, assets, btn, fmt::format("TREAT (${:.0f} PERS)", tc.cost), canPay, canPay)) {
            ReceiveClinicTreatment(ctx, tc.optId, audio);
        }
        cy += 106.0f;
    }
}

void RenderClinicKioskModal(sf::RenderTarget& target, GameContext& ctx,
                            const AssetPack& assets, const AudioBank& audio) {
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Metro Clinic Vitals Diagnostic Kiosk", 690.0f, 470.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 260.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "ByteMart Market & Gear", 840.0f, 595.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 260.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    const char* mTabs[3] = {"1. Groceries & Meals", "2. Family Care & Home", "3. Personal Gear"};
    const float tabY = box.position.y + 48.0f;
    const float tabW = (box.size.x - 68.0f) / 3.0f;
    for (int t = 0; t < 3; ++t) {
        const sf::FloatRect tb{{box.position.x + 22.0f + static_cast<float>(t) * (tabW + 12.0f), tabY}, {tabW, 32.0f}};
        if (DrawHearthTab(target, ctx, assets, tb, mTabs[t], ctx.ui.marketTab == t)) {
            ctx.ui.marketTab = t;
            audio.PlayClick();
        }
    }

    DrawUiText(target, assets,
               fmt::format("Player Vitals:  Hunger {:.0f}%   |   Energy {:.0f}%   |   Home Pantry Stock: {} Meals",
                           ctx.tech.hunger, ctx.tech.energy, ctx.economy.groceriesStock),
               box.position.x + 24.0f, tabY + 40.0f, 13.0f, TextureStyleSpec::UI_MAHOGANY);

    float ry = tabY + 64.0f;
    const float rowW = box.size.x - 44.0f;
    const float cardH = (ctx.ui.marketTab == 2) ? 94.0f : 114.0f;
    const float cardStep = (ctx.ui.marketTab == 2) ? 102.0f : 126.0f;

    auto drawCatalogCard = [&](int icon, const std::string& name, const char* desc, double price,
                               std::initializer_list<EffectBadge> badges,
                               bool alreadyMaxed, const char* customBtnLbl) -> bool {
        const sf::FloatRect card{{box.position.x + 22.0f, ry}, {rowW, cardH}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);

        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + (cardH - 50.0f) * 0.5f}, {50.0f, 50.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiIcon(target, assets, icon, iBox.position.x + 9.0f, iBox.position.y + 9.0f, 32.0f);

        DrawUiText(target, assets, name, card.position.x + 74.0f, card.position.y + 11.0f, 16.0f, kCardTitle);
        DrawUiText(target, assets, desc, card.position.x + 74.0f, card.position.y + 34.0f, 12.5f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 74.0f, card.position.y + cardH - 31.0f, badges);

        const bool canAfford = !alreadyMaxed && (ctx.economy.personalMoney + 0.001 >= price);
        const sf::FloatRect btn{{card.position.x + card.size.x - 156.0f, card.position.y + (cardH - 42.0f) * 0.5f},
                                {140.0f, 42.0f}};
        const std::string lbl = customBtnLbl ? std::string(customBtnLbl) : fmt::format("BUY  ${:.0f} PERS", price);
        const bool hit = DrawHearthButton(target, ctx, assets, btn, lbl, !alreadyMaxed, canAfford);
        ry += cardStep;
        return hit;
    };

    if (ctx.ui.marketTab == 0) {
        if (drawCatalogCard(9, "Hot Diner Bento Meal",
                            "Warm steak bento & miso bowl ready for lunch shifts.", 14.0,
                            {{"+48 Hunger", {236, 168, 62, 255}}, {"+18 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+12 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr)) {
            BuyFoodOrDrink(ctx, 1, audio);
        }
        if (drawCatalogCard(8, "Iced Double Espresso",
                            "Chilled artisan brew with an active work & walk haste boost.", 8.0,
                            {{"+22 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+7 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+35s Speed Boost", TextureStyleSpec::SCHEM_TAB_CYAN}},
                            false, nullptr)) {
            BuyFoodOrDrink(ctx, 0, audio);
        }
        if (drawCatalogCard(6, "Protein Trail Mix Pack",
                            "Crunchy trail pack built for quick refills between rack repairs.", 10.0,
                            {{"+32 Hunger", {236, 168, 62, 255}}, {"+10 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+8 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr)) {
            BuyFoodOrDrink(ctx, 3, audio);
        }
    } else if (ctx.ui.marketTab == 1) {
        if (drawCatalogCard(15, "Weekly Family Pantry Groceries",
                            "Stocks the home refrigerator and keeps Maya's kitchen full.", 22.0,
                            {{"+2 Home Pantry", {236, 168, 62, 255}}, {"+10 Family", {238, 108, 152, 255}}, {"+8 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr)) {
            BuyFoodOrDrink(ctx, 2, audio);
        }
        if (drawCatalogCard(8, "Artisan Roast Home Coffee Tin",
                            "Fresh house espresso roast for mornings at home.", 16.0,
                            {{"+1 Home Pantry", {236, 168, 62, 255}}, {"+8 Family", {238, 108, 152, 255}}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr)) {
            BuyFoodOrDrink(ctx, 4, audio);
        }
        if (drawCatalogCard(5, "Cozy Dinner & Family Care Gift",
                            "Delivers a thoughtful surprise dinner home to Maya.", 30.0,
                            {{"+18 Family", {238, 108, 152, 255}}, {"+15 Mood", TextureStyleSpec::SCHEM_GREEN}},
                            false, nullptr)) {
            PayFamilyBillOrGift(ctx, true, audio);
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "ByteBite 24h Diner Counter", 780.0f, 520.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 260.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    DrawUiText(target, assets, "\"Hot plates off the flattop! Pick a hearty meal or bring home dinner.\"",
               box.position.x + 24.0f, box.position.y + 50.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    struct DinerCard { int icon; const char* title; const char* desc; double price; EffectBadge b1; EffectBadge b2; EffectBadge b3; };
    const DinerCard meals[4] = {
        {9, "Hot Diner Bento Plate", "Seared beef bento, steamed rice, and hot miso broth.", 14.0,
         {"+52 Hunger", {236, 168, 62, 255}}, {"+20 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+12 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {6, "Crispy Hash & Omelet", "Golden diner skillet potatoes with herb omelet & toast.", 11.0,
         {"+40 Hunger", {236, 168, 62, 255}}, {"+14 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {9, "Chef's Teriyaki Bowl", "Double portion grilled glaze platter for marathon server runs.", 18.0,
         {"+68 Hunger", {236, 168, 62, 255}}, {"+24 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+16 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {15, "Family Takeout Ramen", "Hot two-bowl ramen bundle shared warmly with Maya at home.", 24.0,
         {"+35 Hunger", {236, 168, 62, 255}}, {"+14 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+12 Family", {238, 108, 152, 255}}}
    };

    float y = box.position.y + 78.0f;
    for (int i = 0; i < 4; ++i) {
        const auto& m = meals[i];
        const sf::FloatRect card{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 96.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);
        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + 23.0f}, {50.0f, 50.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiIcon(target, assets, m.icon, iBox.position.x + 9.0f, iBox.position.y + 9.0f, 32.0f);

        DrawUiText(target, assets, m.title, card.position.x + 74.0f, card.position.y + 11.0f, 16.0f, kCardTitle);
        DrawUiText(target, assets, m.desc, card.position.x + 74.0f, card.position.y + 34.0f, 12.5f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 74.0f, card.position.y + 62.0f, {m.b1, m.b2, m.b3});

        const bool canPay = (ctx.economy.personalMoney + 0.001 >= m.price);
        const sf::FloatRect btn{{card.position.x + card.size.x - 154.0f, card.position.y + 27.0f}, {138.0f, 42.0f}};
        if (DrawHearthButton(target, ctx, assets, btn, fmt::format("ORDER ${:.0f} PERS", m.price), canPay, canPay)) {
            BuyDinerMeal(ctx, i, audio);
        }
        y += 104.0f;
    }
}

void RenderEspressoModal(sf::RenderTarget& target, GameContext& ctx,
                         const AssetPack& assets, const AudioBank& audio) {
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Espresso & Pastry Counter", 780.0f, 578.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 260.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    DrawUiText(target, assets, "Freshly pulled espresso, soothing matcha, and warm flaky pastries.",
               box.position.x + 24.0f, box.position.y + 50.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    struct CafeCard { int icon; const char* title; const char* desc; double price; EffectBadge b1; EffectBadge b2; EffectBadge b3; };
    const CafeCard drinks[4] = {
        {8, "Double Shot Espresso", "Rich dark-roast double shot for instant movement & focus haste.", 7.0,
         {"+24 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+9 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+35s Haste", TextureStyleSpec::SCHEM_TAB_CYAN}},
        {8, "Ceremonial Matcha Latte", "Calming stone-ground green tea whisked with steamed milk.", 9.0,
         {"+28 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+14 Mood", TextureStyleSpec::SCHEM_GREEN}, {"-12 Stress", {128, 224, 198, 255}}},
        {6, "Warm Butter Croissant", "Crisp golden pastry straight from the cafe oven.", 8.0,
         {"+30 Hunger", {236, 168, 62, 255}}, {"+14 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}},
        {9, "Cold Brew & Muffin Combo", "Smooth iced cold brew paired with a blueberry bran muffin.", 13.0,
         {"+34 Hunger", {236, 168, 62, 255}}, {"+34 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+16 Mood", TextureStyleSpec::SCHEM_GREEN}}
    };

    float y = box.position.y + 78.0f;
    for (int i = 0; i < 4; ++i) {
        const auto& c = drinks[i];
        const sf::FloatRect card{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 96.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);
        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + 23.0f}, {50.0f, 50.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiIcon(target, assets, c.icon, iBox.position.x + 9.0f, iBox.position.y + 9.0f, 32.0f);

        DrawUiText(target, assets, c.title, card.position.x + 74.0f, card.position.y + 11.0f, 16.0f, kCardTitle);
        DrawUiText(target, assets, c.desc, card.position.x + 74.0f, card.position.y + 34.0f, 12.5f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 74.0f, card.position.y + 62.0f, {c.b1, c.b2, c.b3});

        const bool canPay = (ctx.economy.personalMoney + 0.001 >= c.price);
        const sf::FloatRect btn{{card.position.x + card.size.x - 154.0f, card.position.y + 27.0f}, {138.0f, 42.0f}};
        if (DrawHearthButton(target, ctx, assets, btn, fmt::format("BREW ${:.0f} PERS", c.price), canPay, canPay)) {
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Hardware Precision Workbench", 740.0f, 386.0f);
    DrawUiText(target, assets,
               "Hands-on server servicing: earn Personal tips, Flow Streaks & long hardware boosts!",
               box.position.x + 24.0f, box.position.y + 52.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    float y = box.position.y + 84.0f;
    const float w = box.size.x - 44.0f;

    // Card 1: GPU Thermal Paste & Vapor-Chamber Repaste
    const sf::FloatRect c1{{box.position.x + 22.0f, y}, {w, 120.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, c1, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiIcon(target, assets, 13, c1.position.x + 16.0f, c1.position.y + 38.0f, 38.0f);
    DrawUiText(target, assets, "GPU Thermal Paste & Coldplate Repaste", c1.position.x + 68.0f, c1.position.y + 14.0f, 16.5f, kCardTitle);
    DrawUiText(target, assets, "Apply 5 compound dots & diagonal-torque screws for -18C drop & -22% heat.",
               c1.position.x + 68.0f, c1.position.y + 38.0f, 12.5f, kCardDesc);
    const std::string pStat = (ctx.server.thermalPasteShieldTimer > 0.5f)
                            ? fmt::format("ACTIVE SHIELD: {:.0f}s", ctx.server.thermalPasteShieldTimer)
                            : std::string("READY");
    DrawEffectBadges(target, assets, c1.position.x + 68.0f, c1.position.y + 72.0f,
                     {{"-22% Heat (95s)", TextureStyleSpec::SCHEM_BLUE}, {"+$28 Pers Tip", TextureStyleSpec::SCHEM_GREEN},
                      {pStat.c_str(), TextureStyleSpec::SCHEM_TAB_CYAN}});
    if (DrawHearthButton(target, ctx, assets,
                         {{c1.position.x + c1.size.x - 160.0f, c1.position.y + 38.0f}, {144.0f, 44.0f}},
                         "REPASTE GPU", true, true)) {
        StartThermalPasteMinigame(ctx, ctx.server.selectedClusterIdx, audio);
        return;
    }

    y += 134.0f;
    // Card 2: 1U Switch Patch Bay Cable Detangler
    const sf::FloatRect c2{{box.position.x + 22.0f, y}, {w, 120.0f}};
    DrawNineSlice(target, assets.uiSlotNormal, c2, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiIcon(target, assets, 7, c2.position.x + 16.0f, c2.position.y + 38.0f, 38.0f);
    DrawUiText(target, assets, "1U Switch Patch Bay Cable Detangler", c2.position.x + 68.0f, c2.position.y + 14.0f, 16.5f, kCardTitle);
    DrawUiText(target, assets, "Route color-coded Cat8/SFP+ trunks cleanly for +18% cluster speed & -35% drops.",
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Metro Express City Shuttle ($3 Pers)", 660.0f, 376.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 256.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);
    DrawUiText(target, assets, "Hop across any district in seconds with full Stamina restored!",
               box.position.x + 24.0f, box.position.y + 52.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    struct StopRow { const char* name; const char* sub; };
    static constexpr StopRow kStops[4] = {
        {"NW Tech & Hardware Campus",       "AI Datacenter HQ, Volt & Fin Hardware, Outdoor Fiber Box"},
        {"NE Maplewood Family District",    "Family Home, Maya, Stove & Community Orchard"},
        {"SW ByteMart, Cafe & Bus Hub",     "ByteMart Market, 24h Diner, Artisan Cafe & Transit Hub"},
        {"SE Grand Fountain Park & Clinic", "Animated Wishing Fountain, Koi Pond & Metro Urgent Care"}
    };

    float y = box.position.y + 84.0f;
    const bool canPay = (ctx.economy.personalMoney + 0.001 >= 3.0);
    for (int i = 0; i < 4; ++i) {
        const sf::FloatRect row{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 60.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, row, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiText(target, assets, kStops[i].name, row.position.x + 14.0f, row.position.y + 10.0f, 15.5f, kCardTitle);
        DrawUiText(target, assets, kStops[i].sub, row.position.x + 14.0f, row.position.y + 34.0f, 12.0f, kCardDesc);
        if (DrawHearthButton(target, ctx, assets,
                             {{row.position.x + row.size.x - 134.0f, row.position.y + 12.0f}, {120.0f, 36.0f}},
                             "RIDE  $3", canPay, canPay)) {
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Snack & Cold Drink Vending", 780.0f, 520.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 260.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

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
        {8, "[A1] Sparkling Spring Water", "Crisp mineral refreshment for quick hydration between shifts.",
         {"+10 Hunger", {236, 168, 62, 255}}, {"+14 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+5 Mood", TextureStyleSpec::SCHEM_GREEN}, 4.0},
        {6, "[B2] Crunchy Sea-Salt Chips", "Kettle-cooked crunchy snack bag.",
         {"+26 Hunger", {236, 168, 62, 255}}, {"+6 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+6 Mood", TextureStyleSpec::SCHEM_GREEN}, 6.0},
        {8, "[C3] VoltCharge Energy Drink", "Chilled taurine boost granting a 30s Sprint Rush.",
         {"+32 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+8 Mood", TextureStyleSpec::SCHEM_GREEN}, {"+30s Sprint", TextureStyleSpec::SCHEM_TAB_CYAN}, 7.0},
        {9, "[D4] Chilled Bento Box", "Grab-and-go chilled bento box from the refrigerated aisle.",
         {"+40 Hunger", {236, 168, 62, 255}}, {"+16 Energy", TextureStyleSpec::SCHEM_BLUE}, {"+10 Mood", TextureStyleSpec::SCHEM_GREEN}, 9.0}
    };

    for (int i = 0; i < 4; ++i) {
        const auto& it = items[i];
        const sf::FloatRect card{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 78.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, card, 6.0f, 6.0f, 6.0f, 6.0f);

        const sf::FloatRect iBox{{card.position.x + 12.0f, card.position.y + 17.0f}, {44.0f, 44.0f}};
        DrawNineSlice(target, assets.uiSlotHover, iBox, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiIcon(target, assets, it.icon, iBox.position.x + 8.0f, iBox.position.y + 8.0f, 28.0f);

        DrawUiText(target, assets, it.codeName, card.position.x + 68.0f, card.position.y + 8.0f, 15.5f, kCardTitle);
        DrawUiText(target, assets, it.desc, card.position.x + 68.0f, card.position.y + 28.0f, 12.0f, kCardDesc);
        DrawEffectBadges(target, assets, card.position.x + 68.0f, card.position.y + 49.0f, {it.b1, it.b2, it.b3});

        const bool canAfford = (ctx.economy.personalMoney + 0.001 >= it.price);
        const sf::FloatRect btn{{card.position.x + card.size.x - 154.0f, card.position.y + 19.0f}, {138.0f, 38.0f}};
        if (DrawHearthButton(target, ctx, assets, btn, fmt::format("DISPENSE (${:.0f})", it.price), canAfford, canAfford)) {
            BuyVendingItem(ctx, i, audio);
        }
        y += 84.0f;
    }

    const sf::FloatRect chute{{box.position.x + 22.0f, y + 4.0f}, {box.size.x - 44.0f, 34.0f}};
    DrawNineSlice(target, assets.uiDialogue, chute, 8.0f, 8.0f, 8.0f, 8.0f);
    const std::string chuteMsg = ctx.ui.vendingLastDispensed.empty()
                               ? "Select an item above to dispense using Personal Money."
                               : ctx.ui.vendingLastDispensed;
    const sf::Color chuteCol = ctx.ui.vendingLastFailed ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK;
    DrawUiText(target, assets, chuteMsg, chute.position.x + 14.0f, chute.position.y + 9.0f, 13.5f, chuteCol);

    const float vy = chute.position.y + 44.0f;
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Family Phone & Home Bills", 620.0f, 468.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 256.0f, box.position.y + 12.0f, false, ctx.economy.personalMoney);

    float y = box.position.y + 52.0f;
    DrawUiText(target, assets, fmt::format("Family Happiness: {:.0f}%", ctx.economy.familyHappiness),
               box.position.x + 22.0f, y, 15.5f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets, {{box.position.x + 206.0f, y}, {180.0f, 18.0f}},
                       ctx.economy.familyHappiness / 100.0f, TextureStyleSpec::SCHEM_GREEN);
    DrawUiText(target, assets, fmt::format("Pantry: {} Meals", ctx.economy.groceriesStock),
               box.position.x + 410.0f, y, 15.0f, TextureStyleSpec::UI_MAHOGANY);
    y += 32.0f;

    const sf::FloatRect logRect{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 196.0f}};
    DrawNineSlice(target, assets.uiDialogue, logRect, 12.0f, 12.0f, 12.0f, 12.0f);
    float my = logRect.position.y + 14.0f;
    const int startIdx = std::max(0, static_cast<int>(ctx.economy.messages.size()) - 4);
    for (int i = startIdx; i < static_cast<int>(ctx.economy.messages.size()); ++i) {
        const auto& m = ctx.economy.messages[static_cast<size_t>(i)];
        const sf::Color col = m.positive ? TextureStyleSpec::UI_INK : TextureStyleSpec::UI_JAM_RED;
        DrawUiText(target, assets, fmt::format("[{}] {}", m.sender, m.text),
                   logRect.position.x + 14.0f, my, 13.5f, col);
        my += 40.0f;
    }

    y = logRect.position.y + logRect.size.y + 16.0f;
    const std::string rentStatus = ctx.economy.rentOverdue
                                 ? fmt::format("OVERDUE! Rent Due: ${:.0f} Pers", ctx.economy.rentDueAmount)
                                 : fmt::format("Rent ${:.0f} Pers due in {:.0f}s", ctx.economy.rentDueAmount, ctx.economy.rentTimerSec);
    DrawUiText(target, assets, rentStatus, box.position.x + 22.0f, y, 16.0f,
               ctx.economy.rentOverdue ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK);
    y += 28.0f;

    const sf::FloatRect payBtn{{box.position.x + 22.0f, y}, {(box.size.x - 54.0f) * 0.5f, 42.0f}};
    if (DrawHearthButton(target, ctx, assets, payBtn,
                         fmt::format("Pay Home Rent (${:.0f} Pers)", ctx.economy.rentDueAmount),
                         ctx.economy.personalMoney >= ctx.economy.rentDueAmount, ctx.economy.rentOverdue)) {
        PayFamilyBillOrGift(ctx, false, audio);
    }
    const sf::FloatRect giftBtn{{payBtn.position.x + payBtn.size.x + 10.0f, y}, {payBtn.size.x, 42.0f}};
    if (DrawHearthButton(target, ctx, assets, giftBtn, "Send Dinner Gift ($30 Pers)",
                         ctx.economy.personalMoney >= 30.0)) {
        PayFamilyBillOrGift(ctx, true, audio);
    }
}

void RenderGearAndHelpModal(sf::RenderTarget& target, GameContext& ctx,
                            const AssetPack& assets, const AudioBank& audio, bool isHelp) {
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       isHelp ? "Controls & Gameplay Guide" : "Technician Gear & Mood Perks",
                                                       650.0f, isHelp ? 445.0f : 395.0f);
    float y = box.position.y + 52.0f;
    if (isHelp) {
        const char* lines[] = {
            "Move: WASD / Arrows   |   Sprint (+55% Speed): Hold [Shift] (Uses Stamina)",
            "Interact (Doors, Drop Mat, Racks, Cat, Fountain, Bus): [E] / [Space] / Click",
            "Hardware Upgrades: Order at Admin PC -> Pick Up Crate on Drop Mat -> Install Minigame!",
            "   Cores/Tok -> Rack | HBM/Clk -> Paste | Uplink -> Fiber | PSU -> Breaker | Fan -> Radiator",
            "City Fun: On-Call IT Tickets, $1 Park Wishing Fountain, $3 Metro Bus & Bit the Cat!",
            "Dynamic Weather: Rain cools -4C | Heatwave +5C | Grid Storms surge PSU load!",
            "Camera Zoom: Mouse Wheel   |   Family [M]  Trophies [T]  Gear [G]  Fullscreen [F11]"
        };
        for (const char* l : lines) {
            DrawUiText(target, assets, l, box.position.x + 22.0f, y, 13.5f, TextureStyleSpec::UI_INK);
            y += 46.0f;
        }
    } else {
        const char* moodName = (ctx.tech.moodBracket == MoodBracket::HAPPY) ? "HAPPY (+20% Walk, +30% Work, Overclock OK)"
                             : (ctx.tech.moodBracket == MoodBracket::NEUTRAL ? "NEUTRAL (Standard Speed, 5% Fumble)"
                                                                             : "BURNOUT (-15% Walk, -30% Work, No Overclock)");
        const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))];
        DrawUiText(target, assets, fmt::format("Technician: {} ({})  |  Perk: {}",
                                               ctx.profile.playerName, arch.title, arch.perkTag),
                   box.position.x + 24.0f, y, 14.5f, TextureStyleSpec::UI_MAHOGANY); y += 30.0f;
        DrawUiText(target, assets, fmt::format("Mood State: {}", moodName), box.position.x + 24.0f, y, 14.5f, TextureStyleSpec::UI_INK); y += 30.0f;
        DrawUiText(target, assets, fmt::format("Total Walk Multiplier: {:.2f}x  |  Work Multiplier: {:.2f}x",
                                               ctx.tech.walkSpeedMult, ctx.tech.workSpeedMult),
                   box.position.x + 24.0f, y, 14.5f, TextureStyleSpec::UI_MAHOGANY); y += 34.0f;
        DrawUiText(target, assets, fmt::format("Speed Sneakers: Lv {} / 2", ctx.tech.gear.runningShoesLv),
                   box.position.x + 24.0f, y, 15.0f, TextureStyleSpec::UI_INK); y += 30.0f;
        DrawUiText(target, assets, fmt::format("Precision Electric Screwdriver: Lv {} / 2", ctx.tech.gear.electricDriverLv),
                   box.position.x + 24.0f, y, 15.0f, TextureStyleSpec::UI_INK); y += 30.0f;
        DrawUiText(target, assets, fmt::format("ANC Headphones: {}", ctx.tech.gear.ancHeadphones ? "Equipped (Zero Fan Stress)" : "None (Buy at ByteMart)"),
                   box.position.x + 24.0f, y, 15.0f, TextureStyleSpec::UI_INK); y += 30.0f;
        DrawUiText(target, assets, fmt::format("Ergonomic Back Brace: {}", ctx.tech.gear.ergonomicChair ? "Equipped (Passive Energy)" : "None (Buy at ByteMart)"),
                   box.position.x + 24.0f, y, 15.0f, TextureStyleSpec::UI_INK);
    }
}

void RenderHardwareShopModal(sf::RenderTarget& target, GameContext& ctx,
                             const AssetPack& assets, const AudioBank& audio) {
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Volt & Fin Server Hardware Shop", 740.0f, 410.0f);
    DrawCurrencyBadge(target, assets, box.position.x + box.size.x - 260.0f, box.position.y + 12.0f, true, ctx.economy.companyMoney);

    const sf::FloatRect speech{{box.position.x + 22.0f, box.position.y + 52.0f}, {box.size.x - 44.0f, 84.0f}};
    DrawNineSlice(target, assets.uiDialogue, speech, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawUiText(target, assets, "\"Need bulk core crates or radiator service kits? Direct billing to Company!\"",
               speech.position.x + 16.0f, speech.position.y + 16.0f, 15.0f, TextureStyleSpec::UI_INK);
    DrawUiText(target, assets, fmt::format("Company Balance: ${:.2f} Corp  |  Crates Waiting on Drop Mat: {}",
                                           ctx.economy.companyMoney, ctx.server.pendingDeliveryCrates),
               speech.position.x + 16.0f, speech.position.y + 46.0f, 14.0f, TextureStyleSpec::UI_MAHOGANY);

    const float y = speech.position.y + 102.0f;
    const float crateCost = GetEffectiveUpgradeCost(125.0f, ctx.profile.difficulty);
    const float kitCost = GetEffectiveUpgradeCost(40.0f, ctx.profile.difficulty);
    const sf::FloatRect b0{{box.position.x + 22.0f, y}, {box.size.x - 44.0f, 52.0f}};
    if (DrawHearthButton(target, ctx, assets, b0,
                         fmt::format("Dispatch Bulk Hardware Crate (${:.0f} Corp) -> Ships to Datacenter Mat", crateCost),
                         true, ctx.economy.companyMoney + 0.001 >= static_cast<double>(crateCost))) {
        BuyHardwareCrateDelivery(ctx, audio);
    }

    const sf::FloatRect b1{{box.position.x + 22.0f, y + 64.0f}, {box.size.x - 44.0f, 52.0f}};
    if (DrawHearthButton(target, ctx, assets, b1,
                         fmt::format("Pro Air-Blaster & Fiber Patch Kit (${:.0f} Corp) -> -70% Dust & Seal Fiber", kitCost),
                         true, ctx.economy.companyMoney + 0.001 >= static_cast<double>(kitCost))) {
        BuyDustServiceKit(ctx, audio);
    }

    DrawUiText(target, assets, "Tip: Cluster C2/C3 unlocks, Tokenizer, HBM & PSU upgrades install via Datacenter Admin PC!",
               box.position.x + 22.0f, y + 132.0f, 13.5f, TextureStyleSpec::UI_INK);
}

void RenderBossOfficeModal(sf::RenderTarget& target, GameContext& ctx,
                           const AssetPack& assets, const AudioBank& audio) {
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Mr. Hale - Chief Technology Officer", 740.0f, 355.0f);
    const sf::FloatRect speech{{box.position.x + 22.0f, box.position.y + 52.0f}, {box.size.x - 44.0f, 96.0f}};
    DrawNineSlice(target, assets.uiDialogue, speech, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawUiText(target, assets, "\"Keep uptime green and tokens flowing. Hit milestones for capital grants!\"",
               speech.position.x + 16.0f, speech.position.y + 16.0f, 15.0f, TextureStyleSpec::UI_INK);
    DrawUiText(target, assets, fmt::format("Grants Claimed: {} / 3  |  Requests Served: {:.0f}  |  C2 Active: {}",
                                           ctx.economy.bossGrantStage, ctx.server.totalRequestsIn,
                                           ctx.server.clusters[1].unlocked ? "YES" : "NO"),
               speech.position.x + 16.0f, speech.position.y + 54.0f, 14.0f, TextureStyleSpec::UI_MAHOGANY);

    const float y = speech.position.y + 114.0f;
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
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Trophies & Milestones (22)", 1020.0f, 624.0f);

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

void RenderStoryChatCoachOverlay(sf::RenderTarget& target, GameContext& ctx,
                                 const AssetPack& assets, const AudioBank& audio) {
    if (!ctx.progression.chatActive || ctx.ui.activeModal == ActiveModal::MINIGAME) return;

    const auto& chat = ctx.progression.activeChat;
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    const bool tallScreen = (sh >= 820.0f);

    const float dw = std::min(sw - 64.0f, 880.0f);
    const float dh = tallScreen ? 140.0f : 124.0f;
    const float dy = (ctx.ui.activeModal == ActiveModal::NONE)
                     ? std::round(sh - std::max(232.0f, sh * 0.235f))
                     : std::round(sh - std::max(182.0f, sh * 0.175f));
    const sf::FloatRect db{{std::round((sw - dw) * 0.5f), dy}, {dw, dh}};

    DrawFilledRect(target, {{db.position.x + 5.0f, db.position.y + 6.0f}, db.size}, {16, 12, 22, 150});
    DrawNineSlice(target, assets.uiDialogue, db, 14.0f, 14.0f, 14.0f, 14.0f);

    // Enlarged Expressive Character Bust Portrait
    const float bustSz = tallScreen ? 98.0f : 86.0f;
    DrawPortraitBust(target, assets, chat.portraitId, cid, chat.portraitExpr,
                     {{db.position.x + 16.0f, db.position.y + std::round((dh - bustSz) * 0.5f)}, {bustSz, bustSz}}, true);

    // Top-left Hearth Speaker Nameplate
    const float nameFs = tallScreen ? 16.5f : 15.0f;
    const float nw = std::max(150.0f, MeasureUiTextW(assets, chat.speaker, nameFs) + 32.0f);
    const sf::FloatRect np{{db.position.x + bustSz + 28.0f, db.position.y - 16.0f}, {nw, 31.0f}};
    DrawNineSlice(target, assets.uiNameplate, np, 7.0f, 4.0f, 7.0f, 4.0f);
    DrawUiText(target, assets, chat.speaker, np.position.x + 15.0f, np.position.y + 6.0f, nameFs, sf::Color::White);

    // Top-right Category Pill ("TUTORIAL TIP", "ACHIEVEMENT", or crimson "CYBER BREACH ALERT")
    const bool isHackerMsg = (chat.portraitId == 14);
    const float pillFs = 13.5f;
    const float bw = MeasureUiTextW(assets, chat.badgeTitle, pillFs) + 22.0f;
    const sf::FloatRect bp{{db.position.x + db.size.x - bw - 16.0f, db.position.y - 13.0f}, {bw, 26.0f}};
    const sf::Color pillFill = isHackerMsg ? sf::Color{76, 16, 22, 248}
                             : (chat.isAchievement ? sf::Color{56, 36, 16, 245} : sf::Color{18, 34, 46, 245});
    const sf::Color pillRim = isHackerMsg ? TextureStyleSpec::SCHEM_RED
                            : (chat.isAchievement ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_TAB_CYAN);
    DrawFilledRect(target, bp, pillFill);
    DrawRectOutline(target, bp, 2.0f, pillRim);
    DrawUiText(target, assets, chat.badgeTitle, bp.position.x + 11.0f, bp.position.y + 5.0f, pillFs, pillRim);

    // Large, comfortable wrapped Story Chat text
    const float bodyFs = tallScreen ? 17.5f : 15.5f;
    const float lineStep = tallScreen ? 25.0f : 22.0f;
    const float textX = db.position.x + bustSz + 30.0f;
    const float textMaxW = db.size.x - (textX - db.position.x) - 136.0f;
    DrawWrappedUiLines(target, assets, chat.text,
                       textX, db.position.y + (tallScreen ? 24.0f : 20.0f),
                       textMaxW, bodyFs, lineStep, 4, TextureStyleSpec::UI_INK);

    // Bottom-right "Got it!" button
    const sf::FloatRect okBtn{{db.position.x + db.size.x - 124.0f, db.position.y + db.size.y - 46.0f}, {108.0f, 34.0f}};
    if (DrawHearthButton(target, ctx, assets, okBtn, "Got it!", true, true)) {
        DismissActiveStoryChat(ctx.progression);
        audio.PlayClick();
    }
}

void RenderPauseMenuModal(sf::RenderTarget& target, GameContext& ctx,
                          const AssetPack& assets, const AudioBank& audio) {
    const sf::FloatRect box = BeginCenteredHearthModal(target, ctx, assets, audio,
                                                       "Shift Paused", 400.0f, 392.0f);
    const float bx = box.position.x + 28.0f;
    const float bw = box.size.x - 56.0f;
    float y = box.position.y + 62.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Resume Shift", true, true)) {
        ctx.ui.activeModal = ActiveModal::NONE;
        audio.PlayClick();
        return;
    }
    y += 54.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Save Progress", true, false)) {
        const bool ok = SaveGameToDisk(ctx);
        RefreshSaveSummary(ctx.saveSummary);
        ctx.ui.toastText = ok ? "Shift progress saved to save_slot.json!" : "Failed to save progress.";
        ctx.ui.toastColor = ok ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 3.0f;
        ctx.ui.activeModal = ActiveModal::NONE;
        audio.PlayCoin();
        return;
    }
    y += 54.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}},
                         fmt::format("Trophies ({}/{})", CountUnlockedAchievements(ctx.progression), static_cast<int>(AchievementId::COUNT)),
                         true, false)) {
        ctx.ui.activeModal = ActiveModal::ACHIEVEMENTS;
        audio.PlayClick();
        return;
    }
    y += 54.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Settings", true, false)) {
        ctx.ui.activeModal = ActiveModal::SETTINGS_MENU;
        audio.PlayClick();
        return;
    }
    y += 54.0f;

    if (DrawHearthButton(target, ctx, assets, {{bx, y}, {bw, 44.0f}}, "Save & Return to Title", true, false)) {
        SaveGameToDisk(ctx);
        RefreshSaveSummary(ctx.saveSummary);
        ctx.ui.activeModal = ActiveModal::NONE;
        ctx.appScreen = AppScreen::TITLE_MENU;
        audio.PlayClick();
    }
}

int GuessSpeakerPortraitId(const std::string& speaker, int explicitId) {
    if (explicitId >= 0) return explicitId;
    if (speaker.find("Hale") != std::string::npos || speaker.find("CTO") != std::string::npos || speaker.find("Boss") != std::string::npos) return 10;
    if (speaker.find("Maya") != std::string::npos || speaker.find("Family") != std::string::npos) return 11;
    if (speaker.find("Dr.") != std::string::npos || speaker.find("Vance") != std::string::npos || speaker.find("Clinic") != std::string::npos) return 12;
    if (speaker.find("Sam") != std::string::npos || speaker.find("Clerk") != std::string::npos || speaker.find("Hardware") != std::string::npos) return 13;
    if (speaker.find("Vex") != std::string::npos || speaker.find("Hacker") != std::string::npos) return 14;
    return 99;
}

} // namespace

void UpdateAndRenderUI(sf::RenderTarget& target, sf::RenderWindow& window, GameContext& ctx,
                       const AssetPack& assets, const AudioBank& audio, float dt) {
    ctx.ui.uiAnimTime += dt;
    target.setView(ctx.uiView);
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);

    // -------------------------------------------------------------------------
    // TOP-LEFT DUAL-CURRENCY + SERVER STATUS + SHIFT PERFORMANCE / BREACH BAR
    // -------------------------------------------------------------------------
    const sf::FloatRect topLeft{{14.0f, 12.0f}, {std::min(776.0f, sw * 0.62f), 62.0f}};
    DrawNineSlice(target, assets.uiPanelFrame, topLeft, 12.0f, 12.0f, 12.0f, 12.0f);

    DrawUiIcon(target, assets, 0, topLeft.position.x + 14.0f, topLeft.position.y + 10.0f, 18.0f);
    DrawUiText(target, assets, fmt::format("${:.0f} CORP", ctx.economy.companyMoney),
               topLeft.position.x + 36.0f, topLeft.position.y + 11.0f, 17.0f, {24, 120, 56, 255});

    DrawUiIcon(target, assets, 1, topLeft.position.x + 174.0f, topLeft.position.y + 10.0f, 18.0f);
    DrawUiText(target, assets, fmt::format("${:.0f} PERS", ctx.economy.personalMoney),
               topLeft.position.x + 196.0f, topLeft.position.y + 11.0f, 17.0f, TextureStyleSpec::UI_MAHOGANY);

    const std::string& zoneName = ctx.world.scenes[static_cast<size_t>(ctx.world.activeScene)].displayName;
    int statusIconIdx = 0; // Sun
    if (ctx.world.weather == WorldState::WeatherKind::RAIN || ctx.world.weather == WorldState::WeatherKind::GRID_STORM) statusIconIdx = 3;
    else if (ctx.world.weather == WorldState::WeatherKind::HEATWAVE) statusIconIdx = 4;
    else if (ctx.world.timeOfDay01 < 0.22f || ctx.world.timeOfDay01 > 0.82f) statusIconIdx = 2; // Moon
    else if (ctx.world.timeOfDay01 < 0.30f || ctx.world.timeOfDay01 > 0.70f) statusIconIdx = 1; // Sunset/Dawn
    DrawStatusIcon(target, assets, statusIconIdx, topLeft.position.x + 14.0f, topLeft.position.y + 35.0f, 18.0f);
    DrawUiText(target, assets,
               fmt::format("{}  |  DAY {} [{}]  |  {}",
                           FormatGameClock(ctx.world.timeOfDay01),
                           ctx.economy.dayNumber,
                           GetDifficultySpec(ctx.profile.difficulty).badge,
                           zoneName),
               topLeft.position.x + 36.0f, topLeft.position.y + 37.0f, 12.5f, TextureStyleSpec::UI_INK);

    const std::string srvBadge = ctx.server.breakerTripped
                               ? std::string("BREAKER TRIP!")
                               : fmt::format("{:.0f} TOK/s {:.0f}C", ctx.server.outputTokPerSec, ctx.server.currentTempC);
    const sf::Color srvCol = (ctx.server.breakerTripped || ctx.server.currentTempC >= 83.0f)
                           ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK;
    DrawUiText(target, assets, srvBadge, topLeft.position.x + 340.0f, topLeft.position.y + 12.0f, 14.5f, srvCol);

    // Live Shift Grade / Idle Pay Warning or Flashing Cyber Breach Pill on Top-Left Bar
    const char curGrade = ComputeShiftGrade(ctx.economy.shiftActionCount, ctx.economy.shiftPerformanceScore);
    const std::string perfBadge = ctx.server.hackerBreachActive
                                  ? std::string("BREACH -55%!")
                                  : (ctx.tech.opsStreakCount >= 2
                                     ? fmt::format("x{} FLOW  |  {}", ctx.tech.opsStreakCount, curGrade)
                                     : (ctx.economy.shiftActionCount <= 0
                                        ? std::string("IDLE ($0 PAY)")
                                        : fmt::format("SHIFT {} {:.0f}%", curGrade, ctx.economy.shiftPerformanceScore)));
    const float pbW = MeasureUiTextW(assets, perfBadge, 13.0f) + 18.0f;
    const sf::FloatRect pbRect{{topLeft.position.x + topLeft.size.x - pbW - 14.0f, topLeft.position.y + 10.0f},
                               {pbW, 24.0f}};
    const bool pulseRed = ctx.server.hackerBreachActive && (static_cast<int>(ctx.ui.uiAnimTime * 5.0f) % 2 == 0);
    const sf::Color pbBg = ctx.server.hackerBreachActive
                           ? (pulseRed ? sf::Color{176, 32, 38, 255} : sf::Color{110, 22, 28, 255})
                           : (ctx.tech.opsStreakCount >= 2
                              ? sf::Color{76, 52, 16, 240}
                              : (ctx.economy.shiftActionCount <= 0
                                 ? sf::Color{86, 34, 28, 235}
                                 : sf::Color{24, 52, 38, 235}));
    const sf::Color pbRim = ctx.server.hackerBreachActive ? TextureStyleSpec::SCHEM_RED
                          : (ctx.tech.opsStreakCount >= 2 ? TextureStyleSpec::SCHEM_AMBER
                             : (ctx.economy.shiftActionCount <= 0 ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN));
    DrawFilledRect(target, pbRect, pbBg);
    DrawRectOutline(target, pbRect, 1.5f, pbRim);
    DrawUiText(target, assets, perfBadge, pbRect.position.x + 9.0f, pbRect.position.y + 5.0f, 13.0f, sf::Color::White);

    // -------------------------------------------------------------------------
    // TOP-RIGHT TECHNICIAN PORTRAIT + VITALS, MOOD & SPRINT STAMINA PANEL
    // -------------------------------------------------------------------------
    const float trW = 358.0f;
    const sf::FloatRect topRight{{sw - trW - 14.0f, 12.0f}, {trW, 108.0f}};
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
    // -------------------------------------------------------------------------
    const char* dockLbls[5] = {"[M] Family", "[T] Trophies", "[G] Gear", "[H] Help", "[Esc] Menu"};
    const ActiveModal dockModals[5] = {
        ActiveModal::FAMILY_PHONE, ActiveModal::ACHIEVEMENTS, ActiveModal::GEAR_INVENTORY,
        ActiveModal::HELP_CONTROLS, ActiveModal::PAUSE_MENU
    };
    const float btnW = 106.0f;
    const float dockX0 = sw - 14.0f - 5.0f * (btnW + 7.0f);
    const float dockY = sh - 52.0f;

    for (int i = 0; i < 5; ++i) {
        const sf::FloatRect br{{dockX0 + static_cast<float>(i) * (btnW + 7.0f), dockY}, {btnW, 38.0f}};
        const bool hl = (ctx.ui.activeModal == dockModals[i]) || (i == 0 && ctx.economy.unreadPhoneAlert);
        if (DrawHearthButton(target, ctx, assets, br, dockLbls[i], true, hl)) {
            ctx.ui.activeModal = (ctx.ui.activeModal == dockModals[i]) ? ActiveModal::NONE : dockModals[i];
            audio.PlayClick();
        }
    }

    if (ctx.ui.activeModal == ActiveModal::NONE && !ctx.transition.inputLocked) {
        const InteractionCandidate cand = FindNearestInteraction(ctx, 46.0f);
        if (cand.valid) {
            const sf::FloatRect actBtn{{dockX0 - 188.0f, dockY - 2.0f}, {178.0f, 40.0f}};
            if (DrawHearthButton(target, ctx, assets, actBtn, cand.label, true, true)) {
                TriggerInteraction(ctx, audio);
            }
        }
    }

    // -------------------------------------------------------------------------
    // TOAST, LIVE FLOW OBJECTIVE STRIP & ELEVATED PORTRAIT DIALOGUE BANNERS
    // -------------------------------------------------------------------------
    if (!ctx.progression.banner.active && ctx.ui.toastTimer > 0.0f && !ctx.ui.toastText.empty()) {
        const float tw = std::min(sw - 80.0f, MeasureUiTextW(assets, ctx.ui.toastText, 15.0f) + 34.0f);
        const sf::FloatRect tr{{(sw - tw) * 0.5f, 82.0f}, {tw, 34.0f}};
        DrawFilledRect(target, tr, {18, 22, 28, 232});
        DrawRectOutline(target, tr, 2.0f, ctx.ui.toastColor);
        DrawUiText(target, assets, ctx.ui.toastText, tr.position.x + 16.0f, tr.position.y + 9.0f, 15.0f, sf::Color::White);
    } else if (ctx.ui.activeModal == ActiveModal::NONE && !ctx.progression.banner.active) {
        const FlowObjective obj = GetActiveFlowObjective(ctx);
        const float defBtnW = obj.isHackerBreach ? 172.0f : 0.0f;
        const float txtW = MeasureUiTextW(assets, obj.text, 14.0f);
        const float stripW = std::min(sw - 64.0f, txtW + 38.0f + (obj.isHackerBreach ? (defBtnW + 14.0f) : 0.0f));
        const sf::FloatRect sr{{std::round((sw - stripW) * 0.5f), 82.0f}, {stripW, obj.isHackerBreach ? 38.0f : 32.0f}};
        DrawFilledRect(target, sr, obj.isHackerBreach ? sf::Color{76, 16, 22, 240} : sf::Color{18, 24, 32, 212});
        DrawRectOutline(target, sr, obj.urgent ? 2.0f : 1.5f, obj.accent);
        DrawUiText(target, assets, obj.text, sr.position.x + 14.0f,
                   sr.position.y + (sr.size.y - 14.0f) * 0.5f, 14.0f,
                   obj.urgent ? sf::Color{255, 240, 226, 255} : sf::Color{228, 238, 244, 255});
        if (obj.isHackerBreach) {
            if (DrawHearthButton(target, ctx, assets,
                                 {{sr.position.x + sr.size.x - defBtnW - 6.0f, sr.position.y + 4.0f}, {defBtnW, 30.0f}},
                                 "DEFEND BREACH!", true, true)) {
                StartCounterHackMinigame(ctx, audio);
            }
        }
    }

    if (!ctx.progression.chatActive && ctx.ui.dialogueTimer > 0.0f && !ctx.ui.dialogueText.empty() && ctx.ui.activeModal == ActiveModal::NONE) {
        const float dw = std::min(sw - 140.0f, 800.0f);
        const float dh = 114.0f;
        const float dy = std::round(sh - std::max(216.0f, sh * 0.21f));
        const sf::FloatRect db{{std::round((sw - dw) * 0.5f), dy}, {dw, dh}};
        DrawFilledRect(target, {{db.position.x + 4.0f, db.position.y + 5.0f}, db.size}, {16, 12, 22, 138});
        DrawNineSlice(target, assets.uiDialogue, db, 14.0f, 14.0f, 14.0f, 14.0f);
        const int pid = GuessSpeakerPortraitId(ctx.ui.dialogueSpeaker, ctx.ui.dialoguePortraitId);
        DrawPortraitBust(target, assets, pid, cid, ctx.ui.dialoguePortraitExpr,
                         {{db.position.x + 15.0f, db.position.y + 14.0f}, {86.0f, 86.0f}}, true);
        if (!ctx.ui.dialogueSpeaker.empty()) {
            const float nw = MeasureUiTextW(assets, ctx.ui.dialogueSpeaker, 16.0f) + 28.0f;
            const sf::FloatRect np{{db.position.x + 112.0f, db.position.y - 15.0f}, {std::max(134.0f, nw), 29.0f}};
            DrawNineSlice(target, assets.uiNameplate, np, 7.0f, 4.0f, 7.0f, 4.0f);
            DrawUiText(target, assets, ctx.ui.dialogueSpeaker, np.position.x + 13.0f, np.position.y + 5.0f, 16.0f, sf::Color::White);
        }
        DrawWrappedUiLines(target, assets, ctx.ui.dialogueText,
                           db.position.x + 114.0f, db.position.y + 26.0f,
                           db.size.x - 138.0f, 17.5f, 25.0f, 3, TextureStyleSpec::UI_INK);
    }

    // -------------------------------------------------------------------------
    // ACTIVE MODAL WINDOWS
    // -------------------------------------------------------------------------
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
        case ActiveModal::NONE:
            break;
    }

    // -------------------------------------------------------------------------
    // GOLDEN ACHIEVEMENT BANNER & CONTEXTUAL STORY CHAT COACH (OVER MODALS!)
    // -------------------------------------------------------------------------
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
