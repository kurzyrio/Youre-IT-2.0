#include "ui.hpp"
#include "math_utils.hpp"
#include "minigames.hpp"
#include "sim.hpp"
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace yit {

namespace {

sf::Vector2f LerpManhattan3(sf::Vector2f p0, sf::Vector2f p1, sf::Vector2f p2, sf::Vector2f p3, float t) {
    const float seg = std::clamp(t, 0.0f, 1.0f) * 3.0f;
    if (seg < 1.0f) return math::Lerp(p0, p1, seg);
    if (seg < 2.0f) return math::Lerp(p1, p2, seg - 1.0f);
    return math::Lerp(p2, p3, seg - 2.0f);
}

void DrawTrace4(sf::RenderTarget& target, sf::Vector2f a, sf::Vector2f b, sf::Vector2f c, sf::Vector2f d,
                sf::Color lineCol) {
    DrawThickLine(target, a, b, 2.0f, lineCol);
    DrawThickLine(target, b, c, 2.0f, lineCol);
    DrawThickLine(target, c, d, 2.0f, lineCol);
}

void DrawSchemPanelBox(sf::RenderTarget& target, const sf::FloatRect& r, const std::string& title,
                       sf::Color borderCol, sf::Color titleCol, const AssetPack& assets) {
    DrawFilledRect(target, r, TextureStyleSpec::SCHEM_CARD);
    DrawRectOutline(target, r, 1.0f, borderCol);
    if (!title.empty()) {
        DrawUiText(target, assets, title, r.position.x + 8.0f, r.position.y + 6.0f, 13.0f, titleCol);
    }
}

bool DrawSchemBtn(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                  const sf::FloatRect& r, const std::string& title, const std::string& sub,
                  bool enabled, sf::Color accent, bool highlighted = false) {
    const sf::Vector2f mouse = ctx.input.mouseScreenPos;
    const bool interactive = enabled && !ctx.ui.blockModalInputThisFrame;
    const bool hover = interactive && math::RectContains(r, mouse);
    const bool down = hover && ctx.input.mouseLeftDown;
    const bool clicked = hover && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick;

    const sf::Color bg = !enabled ? sf::Color{18, 22, 26, 255}
                       : (down ? sf::Color{34, 54, 64, 255}
                       : (hover || highlighted ? sf::Color{26, 44, 54, 255} : sf::Color{14, 22, 28, 255}));
    const sf::Color border = enabled ? (hover || highlighted ? accent : TextureStyleSpec::SCHEM_BORDER)
                                     : sf::Color{42, 48, 56, 255};

    DrawFilledRect(target, r, bg);
    DrawRectOutline(target, r, (hover || highlighted) ? 2.0f : 1.0f, border);

    if (sub.empty()) {
        float fs = 14.0f;
        float tw = MeasureUiTextW(assets, title, fs);
        if (tw > r.size.x - 14.0f && tw > 1.0f) {
            fs = std::max(10.0f, fs * (r.size.x - 14.0f) / tw);
            tw = MeasureUiTextW(assets, title, fs);
        }
        DrawUiText(target, assets, title,
                   r.position.x + (r.size.x - tw) * 0.5f,
                   r.position.y + (r.size.y - fs) * 0.5f,
                   fs, enabled ? sf::Color::White : sf::Color{120, 132, 144, 255});
    } else {
        DrawUiText(target, assets, title, r.position.x + 10.0f, r.position.y + 8.0f, 14.5f,
                   enabled ? sf::Color::White : sf::Color{125, 138, 150, 255});
        DrawUiText(target, assets, sub, r.position.x + 10.0f, r.position.y + 29.0f, 12.5f,
                   {165, 185, 198, 255});
    }

    if (clicked) {
        ctx.input.uiConsumedClick = true;
    }
    return clicked;
}

const char* BottleneckLabel(BottleneckState b) {
    switch (b) {
        case BottleneckState::BALANCED:          return "BALANCED";
        case BottleneckState::COMPUTE_BOUND:     return "COMPUTE BOUND";
        case BottleneckState::MEMORY_BOUND:      return "MEMORY BOUND";
        case BottleneckState::POWER_THROTTLED:   return "PSU THROTTLED";
        case BottleneckState::THERMAL_THROTTLED: return "83C THERMAL";
        case BottleneckState::BREAKER_TRIPPED:   return "BREAKER TRIP";
    }
    return "";
}

sf::Color BottleneckColor(BottleneckState b) {
    switch (b) {
        case BottleneckState::BALANCED:          return TextureStyleSpec::SCHEM_GREEN;
        case BottleneckState::COMPUTE_BOUND:     return TextureStyleSpec::SCHEM_AMBER;
        case BottleneckState::MEMORY_BOUND:      return TextureStyleSpec::SCHEM_VIOLET;
        case BottleneckState::POWER_THROTTLED:   return TextureStyleSpec::SCHEM_AMBER;
        case BottleneckState::THERMAL_THROTTLED: return TextureStyleSpec::SCHEM_HEAT;
        case BottleneckState::BREAKER_TRIPPED:   return TextureStyleSpec::SCHEM_RED;
    }
    return sf::Color::White;
}

const char* AdvisoryForCluster(const ServerRackState& srv, int clusterIdx) {
    const auto& cl = srv.clusters[static_cast<size_t>(std::clamp(clusterIdx, 0, 2))];
    if (srv.hackerBreachActive) return "CYBER BREACH ACTIVE (-55% CORP EARNINGS): Repel Zero-Day Vex at NOC Admin PC or [DEFEND!]!";
    if (srv.breakerTripped) return "BREAKER TRIPPED: Walk to Main Breaker Panel [E] in Datacenter to fix PCB circuit.";
    if (srv.currentTempC >= srv.throttleLimitTempC) return "THERMAL THROTTLE (>83C): Blow out Cooling Radiator [E] or install Fans at IT Admin PC.";
    if (srv.fiberLoose) return "FIBER SLIP (-55% Uplink): Walk to Fiber Patch Panel [E] to calibrate trunk cable.";
    if (srv.powerThrottleMult < 0.99f) return "PSU BROWNOUT: Upgrade PSU Rails at IT Admin PC Terminal.";
    if (!cl.unlocked) return "Cluster locked: Unlock C2/C3 with Company Money inside IT Admin PC Terminal.";
    if (cl.bottleneck == BottleneckState::MEMORY_BOUND) return "MEMORY BOUND (Cores*Clk > HBM): Upgrade HBM Bandwidth at IT Admin PC.";
    if (cl.bottleneck == BottleneckState::COMPUTE_BOUND) return "COMPUTE BOUND (Queue Full): Add Cores / Clock or expand Batch Slots at IT Admin PC.";
    if (srv.tokenizerStalled || srv.turnedAwayReqPerSec > 0.3f) return "INGRESS/TOKENIZER DROPS: Upgrade Fiber Uplink & Tokenizer at IT Admin PC.";
    return "Pipeline Nominal: All 7 hardware stages balanced & streaming billable tokens.";
}

void DrawTexRect(sf::RenderTarget& target, const sf::Texture& tex,
                 const sf::FloatRect& dst, sf::Color tint = sf::Color::White) {
    if (!HasTexture(tex)) return;
    const sf::Vector2u sz = tex.getSize();
    sf::Sprite sp(tex);
    sp.setPosition(dst.position);
    sp.setScale({dst.size.x / static_cast<float>(sz.x), dst.size.y / static_cast<float>(sz.y)});
    sp.setColor(tint);
    target.draw(sp);
}

} // namespace

void RenderServerSchematicOverlay(sf::RenderTarget& target, GameContext& ctx,
                                  const AssetPack& assets, const AudioBank& audio) {
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const float tEase = EaseOutCubic(ctx.ui.modalAnimTimer);
    const uint8_t dimA = static_cast<uint8_t>(std::clamp(218.0f * tEase, 0.0f, 218.0f));
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {4, 7, 10, dimA});

    const float pw = std::min(sw - 24.0f, std::clamp(sw * 0.94f, 920.0f, 1340.0f));
    const float ph = std::min(sh - 24.0f, std::clamp(sh * 0.88f, 560.0f, 720.0f));
    const float slideOffY = (1.0f - tEase) * 24.0f;
    const sf::FloatRect panel{{std::round((sw - pw) * 0.5f), std::round((sh - ph) * 0.5f + slideOffY)}, {pw, ph}};

    if (!ctx.ui.blockModalInputThisFrame && ctx.ui.modalAnimTimer >= 0.15f &&
        ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick &&
        !math::RectContains(panel, ctx.input.mouseScreenPos)) {
        CloseActiveModal(ctx, audio);
        return;
    }

    DrawFilledRect(target, panel, TextureStyleSpec::SCHEM_BG);

    // Batch background grid into a single sf::VertexArray(Lines) draw call
    sf::VertexArray grid(sf::PrimitiveType::Lines);
    for (float gx = panel.position.x + 24.0f; gx < panel.position.x + pw; gx += 24.0f) {
        grid.append(sf::Vertex{{gx, panel.position.y}, TextureStyleSpec::SCHEM_GRID});
        grid.append(sf::Vertex{{gx, panel.position.y + ph}, TextureStyleSpec::SCHEM_GRID});
    }
    for (float gy = panel.position.y + 24.0f; gy < panel.position.y + ph; gy += 24.0f) {
        grid.append(sf::Vertex{{panel.position.x, gy}, TextureStyleSpec::SCHEM_GRID});
        grid.append(sf::Vertex{{panel.position.x + pw, gy}, TextureStyleSpec::SCHEM_GRID});
    }
    if (grid.getVertexCount() > 0) {
        target.draw(grid);
    }
    DrawRectOutline(target, panel, 2.0f, TextureStyleSpec::SCHEM_TAB_CYAN);

    // -------------------------------------------------------------------------
    // TOP TELEMETRY STRIP (BENCH, INCOME/MIN, $ CORP, JOB X/5, CLOSE)
    // -------------------------------------------------------------------------
    const sf::FloatRect topBar{{panel.position.x + 12.0f, panel.position.y + 10.0f}, {pw - 24.0f, 44.0f}};
    DrawFilledRect(target, topBar, {12, 18, 23, 255});
    DrawRectOutline(target, topBar, 1.0f, TextureStyleSpec::SCHEM_BORDER);

    DrawUiText(target, assets, fmt::format("BENCH: {}", ctx.server.benchmarkScore),
               topBar.position.x + 14.0f, topBar.position.y + 13.0f, 17.0f, sf::Color::White);
    DrawUiText(target, assets,
               ctx.server.hackerBreachActive
                   ? fmt::format("INCOME: ${:.1f}/m [-55%!]", ctx.server.incomePerMin)
                   : fmt::format("INCOME: ${:.1f}/m", ctx.server.incomePerMin),
               topBar.position.x + 144.0f, topBar.position.y + 13.0f, 16.5f,
               ctx.server.hackerBreachActive ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_GREEN);

    const sf::FloatRect corpPill{{topBar.position.x + 340.0f, topBar.position.y + 7.0f}, {176.0f, 30.0f}};
    DrawFilledRect(target, corpPill, {16, 48, 30, 255});
    DrawRectOutline(target, corpPill, 1.0f, TextureStyleSpec::SCHEM_GREEN);
    DrawUiText(target, assets, fmt::format("${:.2f} CORP", ctx.economy.companyMoney),
               corpPill.position.x + 10.0f, corpPill.position.y + 7.0f, 15.5f, TextureStyleSpec::SCHEM_GREEN);

    DrawUiText(target, assets, fmt::format("JOB {}/5: {}", ctx.server.currentJobIndex + 1, ctx.server.jobName),
               topBar.position.x + 538.0f, topBar.position.y + 13.0f, 16.0f, TextureStyleSpec::SCHEM_BLUE);

    const sf::FloatRect closeBtn{{topBar.position.x + topBar.size.x - 138.0f, topBar.position.y + 6.0f}, {128.0f, 32.0f}};
    if (DrawSchemBtn(target, ctx, assets, closeBtn, "CLOSE [E/Esc]", "", true, TextureStyleSpec::SCHEM_RED)) {
        CloseActiveModal(ctx, audio);
        return;
    }

    // -------------------------------------------------------------------------
    // 7-STAGE HARDWARE CIRCUIT PIPELINE DIAGRAM
    // -------------------------------------------------------------------------
    const float bodyY = topBar.position.y + topBar.size.y + 12.0f;
    const float colW = (pw - 56.0f) * 0.245f;

    // LEFT COLUMN: STAGE 7 (OUTPUT & BILLING) + STAGE 5 (PSU POWER RAIL)
    const sf::FloatRect outBox{{panel.position.x + 14.0f, bodyY}, {colW, 180.0f}};
    DrawSchemPanelBox(target, outBox, "7. OUTPUT & BILLING ($/TOK)",
                      TextureStyleSpec::SCHEM_GREEN, TextureStyleSpec::SCHEM_GREEN, assets);
    DrawUiText(target, assets, fmt::format("{:.1f} TOK/S", ctx.server.outputTokPerSec),
               outBox.position.x + 12.0f, outBox.position.y + 32.0f, 22.0f, sf::Color::White);
    DrawUiText(target, assets, fmt::format("Rate: ${:.3f}/TOK  (${:.2f}/s -> CORP)",
                                           ctx.server.billingRatePerTok, ctx.server.incomePerSec),
               outBox.position.x + 12.0f, outBox.position.y + 64.0f, 13.0f, TextureStyleSpec::SCHEM_GREEN);

    const float jobRatio = std::clamp(ctx.server.jobRequestsCompleted / std::max(1.0f, ctx.server.jobRequestsTarget), 0.0f, 1.0f);
    DrawUiText(target, assets, fmt::format("CONTRACT JOB {}/5: {} / {} REQ",
                                           ctx.server.currentJobIndex + 1,
                                           static_cast<int>(ctx.server.jobRequestsCompleted),
                                           static_cast<int>(ctx.server.jobRequestsTarget)),
               outBox.position.x + 12.0f, outBox.position.y + 94.0f, 12.5f, {186, 206, 218, 255});
    for (int b = 0; b < 12; ++b) {
        const bool lit = (static_cast<float>(b + 1) / 12.0f) <= jobRatio;
        const float bw = (outBox.size.x - 28.0f) / 12.0f;
        const sf::FloatRect blk{{outBox.position.x + 12.0f + static_cast<float>(b) * bw, outBox.position.y + 114.0f},
                                {bw - 3.0f, 15.0f}};
        DrawFilledRect(target, blk, lit ? TextureStyleSpec::SCHEM_BLUE : sf::Color{25, 34, 42, 255});
    }
    DrawUiText(target, assets, fmt::format("Total Requests Served: {}", static_cast<int>(ctx.server.totalRequestsIn)),
               outBox.position.x + 12.0f, outBox.position.y + 144.0f, 12.5f, {150, 174, 188, 255});

    const sf::FloatRect psuBox{{outBox.position.x, outBox.position.y + 194.0f}, {colW, 194.0f}};
    const bool psuDanger = ctx.server.breakerTripped || (ctx.server.psuUsedKW > ctx.server.psuMaxKW);
    DrawSchemPanelBox(target, psuBox, "5. PSU POWER RAIL (kW)",
                      psuDanger ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER,
                      psuDanger ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER, assets);
    DrawUiText(target, assets, fmt::format("{:.2f} / {:.2f} kW", ctx.server.psuUsedKW, ctx.server.psuMaxKW),
               psuBox.position.x + 12.0f, psuBox.position.y + 32.0f, 19.0f,
               psuDanger ? TextureStyleSpec::SCHEM_RED : sf::Color::White);

    const float psuLoadRatio = std::clamp(ctx.server.psuUsedKW / std::max(0.1f, ctx.server.psuMaxKW), 0.0f, 1.25f);
    const sf::FloatRect pRailBg{{psuBox.position.x + 12.0f, psuBox.position.y + 60.0f}, {colW - 24.0f, 12.0f}};
    DrawFilledRect(target, pRailBg, {22, 28, 34, 255});
    DrawFilledRect(target, {pRailBg.position, {pRailBg.size.x * std::min(1.0f, psuLoadRatio), 12.0f}},
                   psuDanger ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER);
    DrawRectOutline(target, pRailBg, 1.0f, TextureStyleSpec::SCHEM_BORDER);

    DrawUiText(target, assets, fmt::format("PSU Modules ({}/8 Rails)", ctx.server.psuLevel),
               psuBox.position.x + 12.0f, psuBox.position.y + 82.0f, 12.0f, {168, 186, 198, 255});
    for (int s = 0; s < 8; ++s) {
        const float sx = psuBox.position.x + 12.0f + static_cast<float>((s % 4) * 36);
        const float sy = psuBox.position.y + 100.0f + static_cast<float>((s / 4) * 16);
        const bool active = s < ctx.server.psuLevel;
        DrawFilledRect(target, {{sx, sy}, {30.0f, 11.0f}},
                       active ? (ctx.server.breakerTripped ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER)
                              : sf::Color{30, 36, 44, 255});
    }
    const sf::FloatRect brkBadge{{psuBox.position.x + 12.0f, psuBox.position.y + 144.0f}, {colW - 24.0f, 32.0f}};
    DrawFilledRect(target, brkBadge, ctx.server.breakerTripped ? sf::Color{68, 18, 22, 255} : sf::Color{16, 44, 28, 255});
    DrawRectOutline(target, brkBadge, 1.0f, ctx.server.breakerTripped ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_GREEN);
    DrawUiText(target, assets,
               ctx.server.breakerTripped ? "BREAKER TRIPPED! Reset Panel [E]" : "BREAKER STATUS: ONLINE (NOMINAL)",
               brkBadge.position.x + 10.0f, brkBadge.position.y + 9.0f, 12.5f,
               ctx.server.breakerTripped ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_GREEN);

    // CENTER COLUMN: STAGES 3 & 4 (BATCH QUEUES + COMPUTE CLUSTERS C1/C2/C3 + CLOCK + HBM)
    const float midX = outBox.position.x + colW + 18.0f;
    const float midW = colW * 1.98f;
    std::array<sf::FloatRect, 3> clRects{};
    for (int i = 0; i < 3; ++i) {
        const auto& cl = ctx.server.clusters[static_cast<size_t>(i)];
        const sf::FloatRect cr{{midX, bodyY + static_cast<float>(i) * 132.0f}, {midW, 122.0f}};
        clRects[static_cast<size_t>(i)] = cr;

        const bool selected = (ctx.server.selectedClusterIdx == i);
        const sf::Color bCol = selected ? TextureStyleSpec::SCHEM_TAB_CYAN
                                        : (cl.unlocked ? TextureStyleSpec::SCHEM_BORDER : sf::Color{38, 44, 52, 255});
        DrawFilledRect(target, cr, cl.unlocked ? TextureStyleSpec::SCHEM_CARD : sf::Color{13, 17, 22, 255});
        DrawRectOutline(target, cr, selected ? 2.0f : 1.0f, bCol);

        if (!ctx.ui.blockModalInputThisFrame && !ctx.input.uiConsumedClick &&
            math::RectContains(cr, ctx.input.mouseScreenPos) && ctx.input.mouseLeftReleased) {
            ctx.server.selectedClusterIdx = i;
            ctx.input.uiConsumedClick = true;
            audio.PlayClick();
        }

        DrawUiText(target, assets, cl.id, cr.position.x + 10.0f, cr.position.y + 8.0f, 18.0f,
                   cl.unlocked ? TextureStyleSpec::SCHEM_TAB_CYAN : sf::Color{102, 118, 130, 255});
        if (HasTexture(assets.rackBase)) {
            DrawTexRect(target, assets.rackBase,
                        {{std::round(cr.position.x + 6.0f), std::round(cr.position.y + 34.0f)}, {36.0f, 36.0f}},
                        cl.unlocked ? sf::Color::White : sf::Color{120, 130, 140, 180});
        }

        if (!cl.unlocked) {
            const sf::FloatRect lockTag{{cr.position.x + 56.0f, cr.position.y + 34.0f}, {cr.size.x - 78.0f, 44.0f}};
            DrawFilledRect(target, lockTag, {22, 26, 32, 255});
            DrawRectOutline(target, lockTag, 1.0f, {58, 68, 80, 255});
            DrawUiText(target, assets,
                       fmt::format("LOCKED CLUSTER ({})  -  Unlock at IT Admin PC (${:.0f} Corp)",
                                   cl.id, GetEffectiveUpgradeCost(GetClusterUnlockCost(i), ctx.profile.difficulty)),
                       lockTag.position.x + 12.0f, lockTag.position.y + 14.0f, 14.0f, {154, 170, 184, 255});
            continue;
        }

        // Core formula header + cores LED grid (2x6)
        DrawUiText(target, assets,
                   fmt::format("4. COMPUTE {}/12 Cores @ {:.2f}GHz  |  Cap: min({:.0f}, HBM {:.0f})",
                               cl.installedCores, cl.clockGHz, cl.rawCoreTokPerSec, cl.hbmMaxTokPerSec),
                   cr.position.x + 48.0f, cr.position.y + 9.0f, 12.5f, {202, 220, 232, 255});
        for (int c = 0; c < 12; ++c) {
            const float cx = cr.position.x + 48.0f + static_cast<float>((c % 6) * 24);
            const float cy = cr.position.y + 32.0f + static_cast<float>((c / 6) * 20);
            const bool installed = c < cl.installedCores;
            const sf::Color led = !installed ? sf::Color{28, 34, 42, 255}
                                : (ctx.server.breakerTripped ? TextureStyleSpec::SCHEM_RED
                                : (cl.activeOutputTokPerSec > 0.5f ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_AMBER));
            if (HasTexture(assets.clusterSlot) && installed) {
                DrawTexRect(target, assets.clusterSlot, {{cx, cy}, {19.0f, 14.0f}});
                DrawFilledRect(target, {{cx + 13.0f, cy + 4.0f}, {4.0f, 4.0f}}, led);
            } else {
                DrawFilledRect(target, {{cx, cy}, {19.0f, 14.0f}}, led);
                DrawRectOutline(target, {{cx, cy}, {19.0f, 14.0f}}, 1.0f, TextureStyleSpec::OUTLINE_STEEL);
            }
        }

        // Stage 3: Batch Queue Slot Matrix + Compute vs HBM dual bars (responsive widths for 960..1920)
        const float statW = std::min(160.0f, std::max(122.0f, cr.size.x * 0.27f));
        const float statX = cr.position.x + cr.size.x - statW - 14.0f;
        const float qx0 = cr.position.x + std::min(206.0f, std::max(176.0f, cr.size.x * 0.34f));
        DrawUiText(target, assets, fmt::format("3. BATCH ({:.0f}/{:.0f})", cl.queueTokens, cl.queueCapacity),
                   qx0, cr.position.y + 30.0f, 11.5f,
                   cl.queueFull ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER);
        if (cl.queueFull) {
            const float fullX = std::min(qx0 + 114.0f, statX - 46.0f);
            DrawFilledRect(target, {{fullX, cr.position.y + 28.0f}, {40.0f, 16.0f}}, TextureStyleSpec::SCHEM_RED);
            DrawUiText(target, assets, "FULL", fullX + 4.0f, cr.position.y + 30.0f, 11.0f, sf::Color::White);
        }
        const float qCellStep = std::min(14.0f, std::max(10.0f, (statX - qx0 - 8.0f) / 8.0f));
        const int filledSlots = static_cast<int>(std::round((cl.queueTokens / std::max(1.0f, cl.queueCapacity)) * 24.0f));
        for (int q = 0; q < 24; ++q) {
            const float qx = qx0 + static_cast<float>(q % 8) * qCellStep;
            const float qy = cr.position.y + 49.0f + static_cast<float>((q / 8) * 11);
            const sf::Color qCol = (q < filledSlots)
                                   ? (cl.queueFull ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER)
                                   : sf::Color{32, 42, 56, 255};
            DrawFilledRect(target, {{qx, qy}, {std::max(7.0f, qCellStep - 3.0f), 8.0f}}, qCol);
            DrawRectOutline(target, {{qx, qy}, {std::max(7.0f, qCellStep - 3.0f), 8.0f}}, 1.0f,
                            (q < filledSlots) ? sf::Color{220, 240, 230, 180} : sf::Color{54, 70, 92, 255});
        }

        // Compute vs HBM dual bars + bottleneck pill
        DrawUiText(target, assets, fmt::format("{:.0f} / {:.0f} TOK/s", cl.activeOutputTokPerSec, cl.effectiveCapTokPerSec),
                   statX, cr.position.y + 32.0f, 13.5f, sf::Color::White);
        const float maxScale = std::max({cl.rawCoreTokPerSec, cl.hbmMaxTokPerSec, 120.0f});
        DrawFilledRect(target, {{statX, cr.position.y + 52.0f}, {statW, 7.0f}}, {22, 28, 36, 255});
        DrawFilledRect(target, {{statX, cr.position.y + 52.0f},
                                {statW * std::clamp(cl.rawCoreTokPerSec / maxScale, 0.0f, 1.0f), 7.0f}},
                       TextureStyleSpec::SCHEM_GREEN);
        DrawFilledRect(target, {{statX, cr.position.y + 62.0f}, {statW, 7.0f}}, {22, 28, 36, 255});
        DrawFilledRect(target, {{statX, cr.position.y + 62.0f},
                                {statW * std::clamp(cl.hbmMaxTokPerSec / maxScale, 0.0f, 1.0f), 7.0f}},
                       TextureStyleSpec::SCHEM_VIOLET);
        DrawUiText(target, assets, BottleneckLabel(cl.bottleneck), statX, cr.position.y + 76.0f, 12.5f, BottleneckColor(cl.bottleneck));
        DrawUiText(target, assets, "GRN:Compute  VIO:HBM", statX, cr.position.y + 96.0f, 10.5f, {140, 160, 174, 255});
    }

    // RIGHT COLUMN: STAGE 1 (USERS/UPLINK/BUFFER/DROPS) + STAGE 2 (TOKENIZER) + STAGE 6 (COOLING & SPLIT FANS)
    const float rightX = midX + midW + 18.0f;
    const float rightW = panel.position.x + pw - 14.0f - rightX;

    const sf::FloatRect usrBox{{rightX, bodyY}, {rightW, 134.0f}};
    DrawSchemPanelBox(target, usrBox, "1. USERS, UPLINK & BUFFER",
                      TextureStyleSpec::SCHEM_BLUE, TextureStyleSpec::SCHEM_BLUE, assets);
    DrawUiText(target, assets, fmt::format("{:.1f} REQ/s IN", ctx.server.rawUsersReqPerSec),
               usrBox.position.x + 12.0f, usrBox.position.y + 28.0f, 17.0f, sf::Color::White);
    DrawUiText(target, assets, fmt::format("UPLINK Lv{}: {:.0f} REQ/s{}",
                                           ctx.server.uplinkLevel, ctx.server.uplinkMaxReqPerSec,
                                           ctx.server.fiberLoose ? " [LOOSE!]" : ""),
               usrBox.position.x + 12.0f, usrBox.position.y + 52.0f, 12.5f,
               ctx.server.fiberLoose ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_BLUE);
    const float bufRatio = ctx.server.bufferTokens / std::max(1.0f, ctx.server.bufferCapacity);
    DrawFilledRect(target, {{usrBox.position.x + 12.0f, usrBox.position.y + 74.0f}, {rightW - 24.0f, 13.0f}}, {22, 30, 38, 255});
    DrawFilledRect(target, {{usrBox.position.x + 12.0f, usrBox.position.y + 74.0f},
                            {(rightW - 24.0f) * std::clamp(bufRatio, 0.0f, 1.0f), 13.0f}},
                   TextureStyleSpec::SCHEM_BLUE);
    DrawUiText(target, assets, fmt::format("BUCKET {:.0f}/{:.0f}", ctx.server.bufferTokens, ctx.server.bufferCapacity),
               usrBox.position.x + 12.0f, usrBox.position.y + 94.0f, 12.0f, {180, 200, 215, 255});
    DrawUiText(target, assets, fmt::format("DROPS: {:.1f}/s", ctx.server.turnedAwayReqPerSec),
               usrBox.position.x + rightW - 96.0f, usrBox.position.y + 94.0f, 12.5f,
               ctx.server.turnedAwayReqPerSec > 0.2f ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_GREEN);

    const sf::FloatRect tokBox{{rightX, bodyY + 146.0f}, {rightW, 98.0f}};
    DrawSchemPanelBox(target, tokBox, "2. TOKENIZER STAGE",
                      ctx.server.tokenizerStalled ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER,
                      ctx.server.tokenizerStalled ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER, assets);
    DrawUiText(target, assets, fmt::format("1 REQ -> {} TOK | Lv{} ({:.0f} REQ/s)",
                                           ctx.server.tokensPerReq, ctx.server.tokenizerLevel, ctx.server.tokenizerMaxReqPerSec),
               tokBox.position.x + 12.0f, tokBox.position.y + 30.0f, 13.5f, sf::Color::White);
    const float tokLoad = std::clamp(ctx.server.acceptedReqPerSec / std::max(1.0f, ctx.server.tokenizerMaxReqPerSec), 0.0f, 1.0f);
    DrawFilledRect(target, {{tokBox.position.x + 12.0f, tokBox.position.y + 52.0f}, {rightW - 24.0f, 10.0f}}, {22, 28, 36, 255});
    DrawFilledRect(target, {{tokBox.position.x + 12.0f, tokBox.position.y + 52.0f},
                            {(rightW - 24.0f) * tokLoad, 10.0f}},
                   ctx.server.tokenizerStalled ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER);
    DrawUiText(target, assets,
               ctx.server.tokenizerStalled
                   ? std::string("BACKPRESSURE / CAPPED!")
                   : fmt::format("{:.0f} TOK/s -> Splitter Bus", ctx.server.tokenizerOutTokPerSec),
               tokBox.position.x + 12.0f, tokBox.position.y + 70.0f, 13.5f,
               ctx.server.tokenizerStalled ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER);

    const sf::FloatRect heatBox{{rightX, bodyY + 256.0f}, {rightW, 132.0f}};
    const bool hot = ctx.server.currentTempC >= ctx.server.throttleLimitTempC;
    DrawSchemPanelBox(target, heatBox, "6. COOLING (83C THROTTLE)",
                      hot ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_HEAT,
                      hot ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_HEAT, assets);
    DrawUiText(target, assets, fmt::format("{:.0f}C / 83C", ctx.server.currentTempC),
               heatBox.position.x + 12.0f, heatBox.position.y + 30.0f, 18.0f,
               hot ? TextureStyleSpec::SCHEM_RED : sf::Color::White);
    DrawUiText(target, assets, fmt::format("FANS {}/8 | DUST {:.0f}%",
                                           ctx.server.coolingFansInstalled, ctx.server.dustLevel * 100.0f),
               heatBox.position.x + 12.0f, heatBox.position.y + 56.0f, 12.5f,
               ctx.server.dustLevel > 0.35f ? TextureStyleSpec::SCHEM_AMBER : sf::Color{168, 186, 198, 255});

    // Thermal bar with 83C threshold tick
    DrawFilledRect(target, {{heatBox.position.x + 12.0f, heatBox.position.y + 82.0f}, {116.0f, 11.0f}}, {22, 28, 36, 255});
    const float tempRatio = std::clamp((ctx.server.currentTempC - 20.0f) / 80.0f, 0.0f, 1.0f);
    DrawFilledRect(target, {{heatBox.position.x + 12.0f, heatBox.position.y + 82.0f}, {116.0f * tempRatio, 11.0f}},
                   hot ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_HEAT);
    const float markX = heatBox.position.x + 12.0f + 116.0f * ((83.0f - 20.0f) / 80.0f);
    DrawThickLine(target, {markX, heatBox.position.y + 79.0f}, {markX, heatBox.position.y + 96.0f}, 1.5f, TextureStyleSpec::SCHEM_RED);

    // Split Outer Fan Shroud + Dual Center-Pivoted Rotating Blades
    if (HasTexture(assets.coolingShroud)) {
        const float scale = 1.65f;
        const sf::FloatRect shDst{
            {std::round(heatBox.position.x + rightW - 120.0f), std::round(heatBox.position.y + 34.0f)},
            {64.0f * scale, 48.0f * scale}
        };
        DrawTexRect(target, assets.coolingShroud, shDst);

        if (HasTexture(assets.coolingBlade)) {
            const sf::Vector2u blSz = assets.coolingBlade.getSize();
            sf::Sprite blade(assets.coolingBlade);
            blade.setOrigin({static_cast<float>(blSz.x) * 0.5f, static_cast<float>(blSz.y) * 0.5f});
            blade.setScale({scale, scale});
            const float cxOffsets[2] = {18.5f, 46.5f};
            for (int f = 0; f < 2; ++f) {
                blade.setPosition({shDst.position.x + cxOffsets[f] * scale, shDst.position.y + 22.5f * scale});
                blade.setRotation(sf::degrees(ctx.world.fanRotationDeg + static_cast<float>(f) * 45.0f));
                target.draw(blade);
            }
        }
    }

    // -------------------------------------------------------------------------
    // ORTHOGONAL CIRCUIT TRACES & SYNCHRONIZED ANIMATED PACKETS (REQ / TOK / OUT)
    // -------------------------------------------------------------------------
    const sf::Vector2f usrBottom = {usrBox.position.x + rightW * 0.5f, usrBox.position.y + usrBox.size.y};
    const sf::Vector2f tokTop    = {tokBox.position.x + rightW * 0.5f, tokBox.position.y};
    const sf::Vector2f tokLeft   = {tokBox.position.x, tokBox.position.y + tokBox.size.y * 0.5f};
    const sf::Vector2f outRight  = {outBox.position.x + colW, outBox.position.y + outBox.size.y * 0.5f};

    DrawThickLine(target, usrBottom, tokTop, 2.0f, TextureStyleSpec::SCHEM_BLUE);

    for (int i = 0; i < 3; ++i) {
        const bool act = ctx.server.clusters[static_cast<size_t>(i)].unlocked;
        const sf::Color inCol  = act ? sf::Color{95, 75, 25, 255} : sf::Color{30, 34, 40, 255};
        const sf::Color outCol = act ? sf::Color{22, 85, 52, 255} : sf::Color{30, 34, 40, 255};
        const sf::Vector2f cRight = {clRects[static_cast<size_t>(i)].position.x + midW,
                                     clRects[static_cast<size_t>(i)].position.y + 61.0f};
        const sf::Vector2f cLeft  = {clRects[static_cast<size_t>(i)].position.x,
                                     clRects[static_cast<size_t>(i)].position.y + 61.0f};
        const float joinXIn  = tokLeft.x - 10.0f;
        const float joinXOut = outRight.x + 10.0f;

        DrawTrace4(target, tokLeft, {joinXIn, tokLeft.y}, {joinXIn, cRight.y}, cRight, inCol);
        DrawTrace4(target, cLeft, {joinXOut, cLeft.y}, {joinXOut, outRight.y}, outRight, outCol);
    }

    for (const auto& pkt : ctx.server.packets) {
        if (!pkt.active) continue;
        sf::Vector2f pPos = usrBottom;
        sf::Color pCol = TextureStyleSpec::SCHEM_BLUE;
        const sf::Texture* pTex = &assets.reqPacket;
        if (pkt.routeId == 0) {
            pPos = math::Lerp(usrBottom, tokTop, pkt.progress);
            pCol = TextureStyleSpec::SCHEM_BLUE;
            pTex = &assets.reqPacket;
        } else if (pkt.routeId >= 1 && pkt.routeId <= 3) {
            const int ci = pkt.routeId - 1;
            const sf::Vector2f cRight = {clRects[static_cast<size_t>(ci)].position.x + midW,
                                         clRects[static_cast<size_t>(ci)].position.y + 61.0f};
            pPos = LerpManhattan3(tokLeft, {tokLeft.x - 10.0f, tokLeft.y}, {tokLeft.x - 10.0f, cRight.y}, cRight, pkt.progress);
            pCol = TextureStyleSpec::SCHEM_AMBER;
            pTex = &assets.tokPacket;
        } else if (pkt.routeId >= 4 && pkt.routeId <= 6) {
            const int ci = pkt.routeId - 4;
            const sf::Vector2f cLeft = {clRects[static_cast<size_t>(ci)].position.x,
                                        clRects[static_cast<size_t>(ci)].position.y + 61.0f};
            pPos = LerpManhattan3(cLeft, {outRight.x + 10.0f, cLeft.y}, {outRight.x + 10.0f, outRight.y}, outRight, pkt.progress);
            pCol = TextureStyleSpec::SCHEM_GREEN;
            pTex = &assets.outPacket;
        }
        if (HasTexture(*pTex)) {
            DrawTexRect(target, *pTex, {{std::round(pPos.x - 6.0f), std::round(pPos.y - 6.0f)}, {12.0f, 12.0f}});
        } else {
            DrawFilledRect(target, {{pPos.x - 3.0f, pPos.y - 3.0f}, {7.0f, 7.0f}}, pCol);
        }
    }

    // -------------------------------------------------------------------------
    // LOWER RACK DIAGNOSTICS & TACTICAL SURGE STRIP (Upgrades strictly PC-only!)
    // -------------------------------------------------------------------------
    const float diagY = bodyY + 402.0f;
    const float diagH = panel.position.y + ph - diagY - 12.0f;
    const sf::FloatRect diagFrame{{panel.position.x + 14.0f, diagY}, {pw - 28.0f, diagH}};
    DrawFilledRect(target, diagFrame, {12, 19, 24, 255});
    DrawRectOutline(target, diagFrame, 1.0f, TextureStyleSpec::SCHEM_BORDER);

    const float cBtnW = std::min(108.0f, std::max(84.0f, (diagFrame.size.x - 24.0f) * 0.105f));
    const float cStep = cBtnW + 6.0f;
    for (int c = 0; c < 3; ++c) {
        const sf::FloatRect cb{{diagFrame.position.x + 12.0f + static_cast<float>(c) * cStep, diagFrame.position.y + 10.0f},
                               {cBtnW, 34.0f}};
        const bool sel = (ctx.server.selectedClusterIdx == c);
        if (DrawSchemBtn(target, ctx, assets, cb, fmt::format("INSPECT C{}", c + 1), "", true,
                         sel ? TextureStyleSpec::SCHEM_TAB_CYAN : TextureStyleSpec::SCHEM_BORDER, sel)) {
            ctx.server.selectedClusterIdx = c;
            audio.PlayClick();
        }
    }

    const float ocX = diagFrame.position.x + 18.0f + 3.0f * cStep;
    const float ocW = std::min(222.0f, std::max(176.0f, (diagFrame.size.x - (ocX - diagFrame.position.x) - 18.0f) * 0.36f));
    const std::string ocLbl = !ctx.tech.canManualOverclock ? "OVERCLOCK LOCKED (BURNOUT)"
                            : (ctx.server.manualOverclockTimer > 0.0f
                               ? fmt::format("OVERCLOCK: {:.0f}s (+25%)", ctx.server.manualOverclockTimer)
                               : std::string("OVERCLOCK (+25% / 20s)"));
    const sf::FloatRect ocBtn{{ocX, diagFrame.position.y + 10.0f}, {ocW, 34.0f}};
    if (DrawSchemBtn(target, ctx, assets, ocBtn, ocLbl, "",
                     ctx.tech.canManualOverclock && ctx.server.manualOverclockTimer <= 0.5f,
                     TextureStyleSpec::SCHEM_TAB_CYAN, ctx.server.manualOverclockTimer > 0.5f)) {
        ctx.server.manualOverclockTimer = 20.0f;
        RecordPlayerAction(ctx, 12.0f);
        audio.PlayCoin();
        ctx.ui.toastText = "Manual Overclock Surge (+25% compute speed for 20s)! +12 Shift Perf";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
        ctx.ui.toastTimer = 2.5f;
    }

    const int selCl = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
    const bool selUnlocked = ctx.server.clusters[static_cast<size_t>(selCl)].unlocked;
    const bool canRepaste = selUnlocked && (ctx.server.thermalPasteTubes > 0);
    const std::string pasteLbl = !selUnlocked ? "CLUSTER LOCKED"
                               : (ctx.server.thermalPasteTubes <= 0
                                  ? "NEED PASTE TUBES!"
                                  : ((ctx.server.thermalPasteShieldTimer > 0.5f)
                                     ? fmt::format("PASTE: {:.0f}s ({} LEFT)", ctx.server.thermalPasteShieldTimer, ctx.server.thermalPasteTubes)
                                     : fmt::format("REPASTE GPU ({} TUBES)", ctx.server.thermalPasteTubes)));
    const float pasteX = ocX + ocW + 8.0f;
    const float pasteW = std::min(226.0f, std::max(166.0f, (diagFrame.size.x - (ocX - diagFrame.position.x) - 18.0f) * 0.36f));
    const sf::FloatRect pasteBtn{{pasteX, diagFrame.position.y + 10.0f}, {pasteW, 34.0f}};
    if (DrawSchemBtn(target, ctx, assets, pasteBtn, pasteLbl, "", canRepaste,
                     TextureStyleSpec::SCHEM_BLUE, canRepaste && ctx.server.thermalPasteShieldTimer <= 0.5f)) {
        StartThermalPasteMinigame(ctx, selCl, audio);
        return;
    }

    const float noteX = pasteX + pasteW + 8.0f;
    const float noteW = (diagFrame.position.x + diagFrame.size.x - 12.0f) - noteX;
    if (noteW >= 96.0f) {
        const sf::FloatRect pcNote{{noteX, diagFrame.position.y + 10.0f}, {noteW, 34.0f}};
        DrawFilledRect(target, pcNote, {20, 32, 40, 255});
        DrawRectOutline(target, pcNote, 1.0f, TextureStyleSpec::SCHEM_AMBER);
        DrawUiText(target, assets, (noteW < 155.0f) ? "ADMIN PC ->" : "UPGRADES -> ADMIN PC",
                   pcNote.position.x + 8.0f, pcNote.position.y + 10.0f, 12.0f, TextureStyleSpec::SCHEM_AMBER);
    }

    // Live Advisor Bar
    const sf::FloatRect advBox{{diagFrame.position.x + 12.0f, diagFrame.position.y + 54.0f},
                               {diagFrame.size.x - 24.0f, diagH - 64.0f}};
    DrawFilledRect(target, advBox, {16, 26, 33, 255});
    DrawRectOutline(target, advBox, 1.0f, TextureStyleSpec::SCHEM_BORDER);
    const char* adv = AdvisoryForCluster(ctx.server, ctx.server.selectedClusterIdx);
    DrawUiText(target, assets, fmt::format("PIPELINE ADVISOR [C{}]: {}", ctx.server.selectedClusterIdx + 1, adv),
               advBox.position.x + 12.0f,
               advBox.position.y + std::max(6.0f, (advBox.size.y - 15.0f) * 0.5f),
               14.5f, sf::Color::White);
}

} // namespace yit
