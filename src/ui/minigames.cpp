#include "minigames.hpp"
#include "campaign.hpp"
#include "math_utils.hpp"
#include "progression.hpp"
#include "sim.hpp"
#include "ui.hpp"
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <fmt/format.h>
#include <glm/common.hpp>
#include <glm/vec2.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <queue>

namespace yit {

namespace {

constexpr float kBoardW = 320.0f;
constexpr float kBoardH = 224.0f;

// Simple deterministic LCG hash from simTime/step so minigame boards feel varied & reproducible
uint32_t NextHash(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

void SpawnMgFx(MinigameState& mg, float bx, float by, int spriteIdx, float life = 0.36f) {
    for (auto& f : mg.fx) {
        if (f.life <= 0.0f) {
            f.x = bx;
            f.y = by;
            f.life = life;
            f.maxLife = life;
            f.spriteIdx = std::clamp(spriteIdx, 0, 3);
            return;
        }
    }
    mg.fx[0] = {bx, by, life, life, std::clamp(spriteIdx, 0, 3)};
}

// ============================================================================
// PCB CIRCUIT CONNECTIVITY & GUARANTEED-SOLVABLE GENERATOR
// Port bitmask: N=1, E=2, S=4, W=8
// Shapes at rot=0: 0=Straight(E|W), 1=Elbow(N|E), 2=Tee(N|E|S), 3=Cross(N|E|S|W)
// ============================================================================
uint8_t RotateMaskCW(uint8_t m, int rot) {
    rot = ((rot % 4) + 4) % 4;
    for (int i = 0; i < rot; ++i) {
        uint8_t n = 0;
        if (m & 1u) n |= 2u; // N -> E
        if (m & 2u) n |= 4u; // E -> S
        if (m & 4u) n |= 8u; // S -> W
        if (m & 8u) n |= 1u; // W -> N
        m = n;
    }
    return m;
}

uint8_t GetCellPortMask(const MinigameState::PcbCell& cell) {
    static constexpr uint8_t kBase[4] = {
        2u | 8u,           // 0: Straight E-W
        1u | 2u,           // 1: Elbow N-E
        1u | 2u | 4u,      // 2: Tee N-E-S
        1u | 2u | 4u | 8u  // 3: Cross
    };
    const int sh = std::clamp(cell.shape, 0, 3);
    return RotateMaskCW(kBase[sh], cell.rot);
}

void RecomputePcbPower(MinigameState& mg) {
    for (auto& c : mg.pcbGrid) c.powered = false;
    mg.pcbPathSolved = false;

    const int startIdx = mg.pcbEntryRow * 4 + 0;
    if ((GetCellPortMask(mg.pcbGrid[static_cast<size_t>(startIdx)]) & 8u) == 0u) {
        return; // Entry cell does not connect to West input lug
    }

    std::queue<int> q;
    mg.pcbGrid[static_cast<size_t>(startIdx)].powered = true;
    q.push(startIdx);

    while (!q.empty()) {
        const int idx = q.front();
        q.pop();
        const int r = idx / 4;
        const int c = idx % 4;
        const uint8_t mask = GetCellPortMask(mg.pcbGrid[static_cast<size_t>(idx)]);

        auto tryStep = [&](int nr, int nc, uint8_t outBit, uint8_t inBit) {
            if (nr < 0 || nr >= 3 || nc < 0 || nc >= 4) return;
            if ((mask & outBit) == 0u) return;
            const int nidx = nr * 4 + nc;
            if (mg.pcbGrid[static_cast<size_t>(nidx)].powered) return;
            if ((GetCellPortMask(mg.pcbGrid[static_cast<size_t>(nidx)]) & inBit) != 0u) {
                mg.pcbGrid[static_cast<size_t>(nidx)].powered = true;
                q.push(nidx);
            }
        };

        tryStep(r - 1, c, 1u, 4u); // N -> S
        tryStep(r, c + 1, 2u, 8u); // E -> W
        tryStep(r + 1, c, 4u, 1u); // S -> N
        tryStep(r, c - 1, 8u, 2u); // W -> E
    }

    const int exitIdx = mg.pcbExitRow * 4 + 3;
    if (mg.pcbGrid[static_cast<size_t>(exitIdx)].powered &&
        (GetCellPortMask(mg.pcbGrid[static_cast<size_t>(exitIdx)]) & 2u) != 0u) {
        mg.pcbPathSolved = true;
    }
}

void BuildGuaranteedSolvablePcb(MinigameState& mg, uint32_t seed) {
    // 4 crisp handcrafted guaranteed-solvable trace layouts (all 4x3 grids, entry->exit)
    struct PresetPath {
        int entryRow;
        int exitRow;
        std::array<std::pair<int, int>, 8> steps; // (c, r) terminated by (-1,-1)
    };
    static constexpr std::array<PresetPath, 4> kPaths = {{
        {0, 2, {{{0, 0}, {1, 0}, {1, 1}, {2, 1}, {2, 2}, {3, 2}, {-1, -1}, {-1, -1}}}},
        {2, 0, {{{0, 2}, {1, 2}, {1, 1}, {2, 1}, {2, 0}, {3, 0}, {-1, -1}, {-1, -1}}}},
        {1, 1, {{{0, 1}, {0, 0}, {1, 0}, {2, 0}, {2, 1}, {2, 2}, {3, 2}, {3, 1}}}},
        {0, 1, {{{0, 0}, {1, 0}, {2, 0}, {2, 1}, {3, 1}, {-1, -1}, {-1, -1}, {-1, -1}}}}
    }};

    const PresetPath& chosen = kPaths[static_cast<size_t>(NextHash(seed) % kPaths.size())];
    mg.pcbEntryRow = chosen.entryRow;
    mg.pcbExitRow = chosen.exitRow;

    // Gather ordered path cells
    std::vector<std::pair<int, int>> path;
    for (const auto& st : chosen.steps) {
        if (st.first >= 0) path.push_back(st);
    }

    std::array<uint8_t, 12> reqMask{};
    for (size_t i = 0; i < path.size(); ++i) {
        const int c = path[i].first;
        const int r = path[i].second;
        const int idx = r * 4 + c;
        if (i == 0) reqMask[static_cast<size_t>(idx)] |= 8u; // West entry lug
        if (i + 1 == path.size()) reqMask[static_cast<size_t>(idx)] |= 2u; // East exit lug
        if (i > 0) {
            const int pc = path[i - 1].first;
            const int pr = path[i - 1].second;
            if (pc == c - 1) reqMask[static_cast<size_t>(idx)] |= 8u;
            else if (pc == c + 1) reqMask[static_cast<size_t>(idx)] |= 2u;
            else if (pr == r - 1) reqMask[static_cast<size_t>(idx)] |= 1u;
            else if (pr == r + 1) reqMask[static_cast<size_t>(idx)] |= 4u;
        }
        if (i + 1 < path.size()) {
            const int nc = path[i + 1].first;
            const int nr = path[i + 1].second;
            if (nc == c - 1) reqMask[static_cast<size_t>(idx)] |= 8u;
            else if (nc == c + 1) reqMask[static_cast<size_t>(idx)] |= 2u;
            else if (nr == r - 1) reqMask[static_cast<size_t>(idx)] |= 1u;
            else if (nr == r + 1) reqMask[static_cast<size_t>(idx)] |= 4u;
        }
    }

    for (int idx = 0; idx < 12; ++idx) {
        auto& cell = mg.pcbGrid[static_cast<size_t>(idx)];
        const uint8_t m = reqMask[static_cast<size_t>(idx)];
        if (m == 0u) {
            // Decorative non-path circuit tile
            cell.shape = static_cast<int>(NextHash(seed) % 3u); // Straight/Elbow/Tee
            cell.rot = static_cast<int>(NextHash(seed) % 4u);
            continue;
        }
        // Match exact shape & solved rotation for required port pair
        int solvedShape = 0;
        int solvedRot = 0;
        if (m == (2u | 8u)) {
            solvedShape = 0; solvedRot = 0;
        } else if (m == (1u | 4u)) {
            solvedShape = 0; solvedRot = 1;
        } else {
            solvedShape = 1; // Elbow
            if (m == (1u | 2u)) solvedRot = 0;
            else if (m == (2u | 4u)) solvedRot = 1;
            else if (m == (4u | 8u)) solvedRot = 2;
            else solvedRot = 3; // 8 | 1
        }
        cell.shape = solvedShape;
        // Scramble rotation so tile requires 1..3 clicks (keep 1-2 cells already aligned for satisfying feedback)
        const int scramble = (idx % 3 == 0) ? 0 : (1 + static_cast<int>(NextHash(seed) % 3u));
        cell.rot = (solvedRot + scramble) % 4;
    }

    RecomputePcbPower(mg);
    // Guarantee puzzle does not start already solved
    if (mg.pcbPathSolved && !path.empty()) {
        const int midIdx = path[path.size() / 2].second * 4 + path[path.size() / 2].first;
        mg.pcbGrid[static_cast<size_t>(midIdx)].rot = (mg.pcbGrid[static_cast<size_t>(midIdx)].rot + 1) % 4;
        RecomputePcbPower(mg);
    }
}

void FinalizeFanClean(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg.completed = true;
    mg.resultRank = std::clamp(rank, 1, 3);
    mg.resultTimer = 1.9f;

    const bool isInstall = (mg.pendingUpgrade != PendingUpgradeKind::NONE &&
                            ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                            ctx.tech.carriedOrder.kind == mg.pendingUpgrade);

    ctx.server.dustLevel = 0.0f;
    const float coolDrop = (mg.resultRank >= 3) ? 16.0f : ((mg.resultRank == 2) ? 12.0f : 8.0f);
    ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 6.0f, ctx.server.currentTempC - coolDrop);
    if (mg.resultRank >= 3) {
        ctx.server.coolTuningBonusTimer = 25.0f;
    }

    if (isInstall) {
        CompleteCarriedHardwareInstall(ctx, mg.resultRank, audio);
        const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
        mg.resultHeadline = fmt::format("{}-RANK COOLING MODULE INSTALLED!", rc);
        mg.resultRewardLine = fmt::format("{} Live  |  Dust Cleared & -{:.0f}C Cooling Surge!", mg.pendingUpgradeLabel, coolDrop);
        return;
    }

    const double tip = (mg.resultRank >= 3) ? 26.0 : ((mg.resultRank == 2) ? 20.0 : 14.0);
    ctx.economy.personalMoney += tip;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
    RecordPlayerAction(ctx, (mg.resultRank >= 3) ? 30.0f : ((mg.resultRank == 2) ? 24.0f : 18.0f));
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    audio.PlayRepair();
    audio.PlayCoin();
    NotifyMaintenanceDone(ctx, audio);
    NotifyMinigameCompleted(ctx, mg.resultRank, audio);

    if (mg.resultRank >= 3) {
        mg.resultHeadline = "S-RANK MASTERWORK AIRFLOW!";
        mg.resultRewardLine = fmt::format("+${:.0f} Pers Tip  |  -12% Heat Bonus (25s)  |  +30 Shift Perf", tip);
    } else if (mg.resultRank == 2) {
        mg.resultHeadline = "A-RANK RADIATOR CLEANSED!";
        mg.resultRewardLine = fmt::format("+${:.0f} Pers Tip  |  100% Cooling Restored  |  +24 Shift Perf", tip);
    } else {
        mg.resultHeadline = "B-RANK DUST CLEARED!";
        mg.resultRewardLine = fmt::format("+${:.0f} Pers Tip  |  Airflow Restored  |  +18 Shift Perf", tip);
    }
    ctx.ui.toastText = fmt::format("Radiator Blowout Complete: +${:.0f} Pers! Cooling at 100%.", tip);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 3.2f;
}

void FinalizeCircuitFix(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg.completed = true;
    mg.resultRank = std::clamp(rank, 1, 3);
    mg.resultTimer = 1.9f;

    const bool isInstall = (mg.pendingUpgrade != PendingUpgradeKind::NONE &&
                            ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                            ctx.tech.carriedOrder.kind == mg.pendingUpgrade);
    if (isInstall) {
        CompleteCarriedHardwareInstall(ctx, mg.resultRank, audio);
        const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
        mg.resultHeadline = fmt::format("{}-RANK {} ENERGIZED!", rc, mg.pendingUpgradeLabel);
        mg.resultRewardLine = (mg.resultRank >= 3)
                              ? "Hardware Installed + 15s Overclock Surge + S-Rank Craft Tip!"
                              : "Power Bus Wired & Hardware Installed Safely!";
        return;
    }

    if (mg.pcbIsFiber) {
        ctx.server.fiberLoose = false;
        ctx.server.fiberCrisisTimer = 125.0f;
        if (ctx.server.fiberPatchKits > 0) ctx.server.fiberPatchKits -= 1;
    } else {
        ctx.server.breakerTripped = false;
        if (ctx.server.spareFuses > 0) ctx.server.spareFuses -= 1;
    }

    // No free Personal profit from tripping your own PSU breaker! Fiber fixes still pay a bonus.
    const double tip = mg.pcbIsFiber
        ? ((mg.resultRank >= 3) ? 28.0 : ((mg.resultRank == 2) ? 22.0 : 16.0))
        : 0.0;
    ctx.economy.personalMoney += tip;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + (mg.pcbIsFiber ? 5.0f : 2.0f));
    RecordPlayerAction(ctx, mg.pcbIsFiber ? ((mg.resultRank >= 3) ? 32.0f : ((mg.resultRank == 2) ? 25.0f : 18.0f)) : 14.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    audio.PlayCircuitSnap();
    if (tip > 0.5) audio.PlayCoin();
    NotifyMaintenanceDone(ctx, audio);
    NotifyMinigameCompleted(ctx, mg.resultRank, audio);

    const std::string what = mg.pcbIsFiber ? "FIBER TRUNK LOCKED!" : "MAIN BREAKER ENERGIZED!";
    const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
    mg.resultHeadline = fmt::format("{}-RANK {}", rc, what);
    mg.resultRewardLine = mg.pcbIsFiber
        ? fmt::format("-1 Patch Kit  |  +${:.0f} Pers Emergency Bonus", tip)
        : fmt::format("-1 Spare Fuse ({} left)  |  SLA Fine Bleeding Stopped!", ctx.server.spareFuses);
    ctx.ui.toastText = mg.pcbIsFiber
        ? fmt::format("{} (-1 Patch Kit, +${:.0f} Pers)!", mg.resultHeadline, tip)
        : fmt::format("{} (-1 Spare Fuse) - Upgrade PSU to prevent trips!", mg.resultHeadline);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.4f;
}

void FinalizeUpgradeTune(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg.completed = true;
    mg.resultRank = std::clamp(rank, 1, 3);
    mg.resultTimer = 2.0f;

    const bool isDeliveredInstall = (mg.pendingUpgrade != PendingUpgradeKind::NONE &&
                                     ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                                     ctx.tech.carriedOrder.kind == mg.pendingUpgrade);
    if (isDeliveredInstall) {
        CompleteCarriedHardwareInstall(ctx, mg.resultRank, audio);
    } else {
        ApplyPendingHardwareUpgrade(ctx, mg.pendingUpgrade, mg.pendingClusterIdx, mg.resultRank, audio);
    }

    if (mg.resultRank >= 3) {
        mg.resultHeadline = "S-RANK MASTERWORK INSTALL!";
        mg.resultRewardLine = "+15s Overclock Surge  |  +$18 Pers Bonus  |  +24 Shift Perf";
        if (!isDeliveredInstall) audio.PlayFanfare();
    } else if (mg.resultRank == 2) {
        mg.resultHeadline = "A-RANK PRECISION TUNE!";
        mg.resultRewardLine = "Hardware Live  |  +$10 Pers Craft Bonus  |  +18 Shift Perf";
        if (!isDeliveredInstall) audio.PlayCoin();
    } else {
        mg.resultHeadline = "B-RANK STANDARD INSTALL!";
        mg.resultRewardLine = "Hardware Installed Safely  |  +$5 Pers Tip  |  +12 Shift Perf";
        if (!isDeliveredInstall) audio.PlayRepair();
    }
}

void FinalizeCounterHack(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg.completed = true;
    mg.resultRank = std::clamp(rank, 1, 3);
    mg.resultTimer = 2.2f;
    mg.hackerExpr = 2; // Shocked cracked-visor Vex!

    ResolveHackerBreach(ctx, mg.resultRank, audio);

    const double bounty = (mg.resultRank >= 3) ? 45.0 : ((mg.resultRank == 2) ? 35.0 : 25.0);
    const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
    mg.resultHeadline = fmt::format("{}-RANK ZERO-DAY VEX REPELLED!", rc);
    mg.resultRewardLine = fmt::format("100% Corp Earnings Restored  |  +${:.0f} Pers Cyber Bounty!", bounty);
}

void FinalizeThermalPaste(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg.completed = true;
    mg.resultRank = std::clamp(rank, 1, 3);
    mg.resultTimer = 2.0f;

    const bool isInstall = (mg.pendingUpgrade != PendingUpgradeKind::NONE &&
                            ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                            ctx.tech.carriedOrder.kind == mg.pendingUpgrade);

    const float coolDrop = (mg.resultRank >= 3) ? 18.0f : ((mg.resultRank == 2) ? 14.0f : 10.0f);
    ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 5.0f, ctx.server.currentTempC - coolDrop);
    ctx.server.thermalPasteShieldTimer = (mg.resultRank >= 3) ? 95.0f : ((mg.resultRank == 2) ? 75.0f : 55.0f);

    if (isInstall) {
        CompleteCarriedHardwareInstall(ctx, mg.resultRank, audio);
        NotifyThermalRepasted(ctx, audio);
        const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
        mg.resultHeadline = fmt::format("{}-RANK {} SEATED!", rc, mg.pendingUpgradeLabel);
        mg.resultRewardLine = fmt::format("Upgrade Live  |  -{:.0f}C Temp & -22% Heat Shield ({:.0f}s)!",
                                          coolDrop, ctx.server.thermalPasteShieldTimer);
        return;
    }

    if (!(ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 3) && ctx.server.thermalPasteTubes > 0) {
        ctx.server.thermalPasteTubes -= 1;
    }
    double streakBonus = 0.0;
    RegisterOpsStreak(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 42.0f}, audio, &streakBonus);
    const double baseTip = (mg.resultRank >= 3) ? 28.0 : ((mg.resultRank == 2) ? 20.0 : 14.0);
    const double tip = std::round(baseTip * (1.0 + streakBonus));
    ctx.economy.personalMoney += tip;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
    RecordPlayerAction(ctx, (mg.resultRank >= 3) ? 28.0f : 20.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    audio.PlayRepair();
    audio.PlayCoin();
    NotifyThermalRepasted(ctx, audio);
    NotifyMinigameCompleted(ctx, mg.resultRank, audio);
    if (ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 3) {
        CompleteHelpdeskTicket(ctx, mg.resultRank, audio);
    }

    const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
    mg.resultHeadline = fmt::format("{}-RANK THERMAL REPASTE!", rc);
    mg.resultRewardLine = fmt::format("-{:.0f}C Temp  |  -22% Heat Shield ({:.0f}s)  |  +${:.0f} Pers Tip",
                                      coolDrop, ctx.server.thermalPasteShieldTimer, tip);
    SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                           fmt::format("-{:.0f}C PASTE SHIELD!", coolDrop), TextureStyleSpec::SCHEM_BLUE);
    ctx.ui.toastText = fmt::format("GPU Thermal Repaste ({}-Rank): -{:.0f}C & 90s Thermal Shield! +${:.0f} Pers",
                                   rc, coolDrop, tip);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 3.4f;
}

void FinalizeCableRouting(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg.completed = true;
    mg.resultRank = std::clamp(rank, 1, 3);
    mg.resultTimer = 2.0f;

    const bool isInstall = (mg.pendingUpgrade != PendingUpgradeKind::NONE &&
                            ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                            ctx.tech.carriedOrder.kind == mg.pendingUpgrade);

    ctx.server.fiberLoose = false;
    ctx.server.cableBoostTimer = (mg.resultRank >= 3) ? 80.0f : ((mg.resultRank == 2) ? 65.0f : 45.0f);

    if (isInstall) {
        CompleteCarriedHardwareInstall(ctx, mg.resultRank, audio);
        NotifyCablesDetangled(ctx, audio);
        const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
        mg.resultHeadline = fmt::format("{}-RANK {} LINKED!", rc, mg.pendingUpgradeLabel);
        mg.resultRewardLine = fmt::format("Uplink Upgraded  |  +18% Output & -35% Drops ({:.0f}s)!",
                                          ctx.server.cableBoostTimer);
        return;
    }

    double streakBonus = 0.0;
    RegisterOpsStreak(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 42.0f}, audio, &streakBonus);
    const double baseTip = (mg.resultRank >= 3) ? 26.0 : ((mg.resultRank == 2) ? 19.0 : 13.0);
    const double tip = std::round(baseTip * (1.0 + streakBonus));
    ctx.economy.personalMoney += tip;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
    RecordPlayerAction(ctx, (mg.resultRank >= 3) ? 28.0f : 20.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    audio.PlayCircuitSnap();
    audio.PlayCoin();
    NotifyCablesDetangled(ctx, audio);
    NotifyMinigameCompleted(ctx, mg.resultRank, audio);
    if (mg.cableForTicket && ctx.server.helpdesk.active && ctx.server.helpdesk.kind <= 2) {
        CompleteHelpdeskTicket(ctx, mg.resultRank, audio);
    }

    const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
    mg.resultHeadline = fmt::format("{}-RANK PATCH BAY CLEAN!", rc);
    mg.resultRewardLine = fmt::format("+18% Throughput & -35% Drops ({:.0f}s)  |  +${:.0f} Pers Tip",
                                      ctx.server.cableBoostTimer, tip);
    SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                           "+18% CABLE BOOST!", TextureStyleSpec::SCHEM_GREEN);
    ctx.ui.toastText = fmt::format("Switch Patch Bay Detangled ({}-Rank): +18% Output! +${:.0f} Pers", rc, tip);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.4f;
}

void FinalizeCookBrew(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg.completed = true;
    mg.resultRank = std::clamp(rank, 1, 3);
    mg.resultTimer = 2.0f;

    const char rc = (mg.resultRank >= 3) ? 'S' : ((mg.resultRank == 2) ? 'A' : 'B');
    if (mg.cookIsEspresso) {
        const float eGain = (mg.resultRank >= 3) ? 46.0f : ((mg.resultRank == 2) ? 34.0f : 24.0f);
        const float mGain = (mg.resultRank >= 3) ? 18.0f : ((mg.resultRank == 2) ? 13.0f : 9.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + eGain);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + mGain);
        ctx.tech.stamina = ctx.tech.maxStamina;
        ctx.tech.coffeeBoostTimer = std::max(ctx.tech.coffeeBoostTimer, (mg.resultRank >= 3) ? 60.0f : 42.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        audio.PlayDrinkSip();
        mg.resultHeadline = fmt::format("{}-RANK GOLDEN CREMA!", rc);
        mg.resultRewardLine = fmt::format("+{:.0f} Energy  |  +{:.0f} Mood  |  Full Stamina & Speed Surge!", eGain, mGain);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 38.0f},
                               "GOLDEN CREMA!", TextureStyleSpec::SCHEM_AMBER);
        ctx.ui.toastText = fmt::format("Artisan Espresso Pull ({}-Rank): +{:.0f} Energy & Turbo Sprint!", rc, eGain);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 3.2f;
    } else {
        if (ctx.economy.groceriesStock > 0) ctx.economy.groceriesStock -= 1;
        const float hGain = (mg.resultRank >= 3) ? 68.0f : ((mg.resultRank == 2) ? 52.0f : 38.0f);
        const float eGain = (mg.resultRank >= 3) ? 35.0f : ((mg.resultRank == 2) ? 24.0f : 16.0f);
        const float mGain = (mg.resultRank >= 3) ? 24.0f : ((mg.resultRank == 2) ? 16.0f : 10.0f);
        const float famGain = (mg.resultRank >= 3) ? 16.0f : ((mg.resultRank == 2) ? 10.0f : 6.0f);
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + hGain);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + eGain);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + mGain);
        ctx.tech.stamina = ctx.tech.maxStamina;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + famGain);
        ctx.campaign.today.cookedWithMaya = true;
        AddNpcBondXp(ctx, NpcBondId::MAYA, (mg.resultRank >= 3) ? 28 : 18, audio);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        audio.PlayEatCrunch();
        audio.PlayCoin();
        bool packedLunch = false;
        if (mg.resultRank >= 2 && HasFreeInventorySlot(ctx)) {
            packedLunch = AddItemToInventory(ctx, InventoryItemKind::HOME_STIR_FRY, audio, true);
        }
        NotifyHomeMealCooked(ctx, audio);
        mg.resultHeadline = fmt::format("{}-RANK HOME STIR-FRY!", rc);
        mg.resultRewardLine = packedLunch
            ? fmt::format("+{:.0f} Food  |  +{:.0f} Family  |  Packed Leftover Lunchbox in Bag!", hGain, famGain)
            : fmt::format("+{:.0f} Food  |  +{:.0f} Energy  |  +{:.0f} Mood  |  +{:.0f} Family!",
                          hGain, eGain, mGain, famGain);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 32.0f},
                               WorldState::ParticleKind::HEART, 5);
        ctx.ui.toastText = fmt::format("Home Feast Cooked ({}-Rank): +{:.0f} Food & +{:.0f} Family Happiness!",
                                       rc, hGain, famGain);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.4f;
    }
    NotifyMinigameCompleted(ctx, mg.resultRank, audio);
}

void DrawCatenaryCable(sf::RenderTarget& target, sf::Vector2f p0, sf::Vector2f p1, float sagPx,
                       sf::Color cableCol, float thickness) {
    const glm::vec2 a(p0.x, p0.y);
    const glm::vec2 b(p1.x, p1.y);
    const glm::vec2 ctrl((a.x + b.x) * 0.5f, std::max(a.y, b.y) + sagPx);

    constexpr int kSegs = 20;
    auto drawStrip = [&](float halfW, sf::Color col) {
        sf::VertexArray va(sf::PrimitiveType::TriangleStrip);
        for (int i = 0; i <= kSegs; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kSegs);
            const glm::vec2 q0 = glm::mix(a, ctrl, t);
            const glm::vec2 q1 = glm::mix(ctrl, b, t);
            const glm::vec2 pt = glm::mix(q0, q1, t);
            const glm::vec2 tan = (q1 - q0);
            const float len = std::max(0.001f, std::sqrt(tan.x * tan.x + tan.y * tan.y));
            const glm::vec2 n(-tan.y / len, tan.x / len);
            va.append(sf::Vertex{{pt.x + n.x * halfW, pt.y + n.y * halfW}, col});
            va.append(sf::Vertex{{pt.x - n.x * halfW, pt.y - n.y * halfW}, col});
        }
        target.draw(va);
    };
    drawStrip(thickness * 0.5f + 1.5f, TextureStyleSpec::OUTLINE_STEEL);
    drawStrip(thickness * 0.5f, cableCol);
}

void SpawnCounterHackNodes(MinigameState& mg, uint32_t& seed, DifficultyLevel diff) {
    int activeMalware = 0;
    int activeLegit = 0;
    for (const auto& c : mg.cyberGrid) {
        if (c.state == 2) ++activeMalware;
        else if (c.state == 1) ++activeLegit;
    }

    const int maxMalware = std::min(3, 1 + mg.cyberWave);
    const float baseFuse = (diff == DifficultyLevel::JUNIOR)
                           ? 4.4f
                           : (diff == DifficultyLevel::SENIOR ? 2.65f : 3.35f);
    const float waveFuse = std::max(2.1f, baseFuse - static_cast<float>(mg.cyberWave - 1) * 0.35f);

    if (activeMalware < maxMalware) {
        for (int tries = 0; tries < 10; ++tries) {
            const int idx = static_cast<int>(NextHash(seed) % 12u);
            if (mg.cyberGrid[static_cast<size_t>(idx)].state == 0) {
                mg.cyberGrid[static_cast<size_t>(idx)].state = 2; // Red Malware Skull
                mg.cyberGrid[static_cast<size_t>(idx)].fuse = waveFuse;
                mg.cyberGrid[static_cast<size_t>(idx)].maxFuse = waveFuse;
                break;
            }
        }
    }
    if (activeLegit < 2 && (NextHash(seed) % 100u) < 55u) {
        for (int tries = 0; tries < 8; ++tries) {
            const int idx = static_cast<int>(NextHash(seed) % 12u);
            if (mg.cyberGrid[static_cast<size_t>(idx)].state == 0) {
                mg.cyberGrid[static_cast<size_t>(idx)].state = 1; // Legit Cyan Packet
                mg.cyberGrid[static_cast<size_t>(idx)].fuse = 3.0f;
                mg.cyberGrid[static_cast<size_t>(idx)].maxFuse = 3.0f;
                break;
            }
        }
    }
}

void DrawBoardSprite(sf::RenderTarget& target, const sf::Texture& tex, const sf::IntRect& src,
                     float sx, float sy, float sw, float sh, float rotDeg = 0.0f, sf::Color tint = sf::Color::White) {
    if (!HasTexture(tex)) return;
    sf::Sprite sp(tex, src);
    sp.setOrigin({static_cast<float>(src.size.x) * 0.5f, static_cast<float>(src.size.y) * 0.5f});
    sp.setPosition({std::round(sx), std::round(sy)});
    sp.setScale({sw / static_cast<float>(std::max(1, src.size.x)),
                 sh / static_cast<float>(std::max(1, src.size.y))});
    if (std::abs(rotDeg) > 0.01f) {
        sp.setRotation(sf::degrees(rotDeg));
    }
    sp.setColor(tint);
    target.draw(sp);
}

} // namespace

// ============================================================================
// PUBLIC MINIGAME LAUNCHERS
// ============================================================================
void StartFanCleanMinigame(GameContext& ctx, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg = MinigameState{};
    mg.kind = MinigameKind::FAN_CLEAN;
    mg.active = true;
    mg.title = "RADIATOR DUST BLOWOUT";
    mg.subtitle = "Hold Left-Click (or Space) and sweep compressed air over all dust clumps!";

    uint32_t seed = static_cast<uint32_t>(ctx.simTime * 997.0) ^ 0xA51F3u;
    mg.dustTotal = (ctx.server.dustLevel >= 0.55f) ? 12 : 10;
    mg.dustCleared = 0;

    // Distribute clumps organically across the two circular radiator shrouds (96,114) & (224,114)
    for (int i = 0; i < mg.dustTotal; ++i) {
        const bool rightFan = (i % 2 == 1);
        const float cx = rightFan ? 224.0f : 96.0f;
        const float cy = 114.0f;
        const float angle = (static_cast<float>(i / 2) / static_cast<float>(mg.dustTotal / 2)) * 6.28318f
                            + static_cast<float>(NextHash(seed) % 100u) * 0.006f;
        const float rad = 10.0f + static_cast<float>(NextHash(seed) % 30u);
        mg.dustSpots[static_cast<size_t>(i)] = {
            std::clamp(cx + std::cos(angle) * rad, 54.0f, 266.0f),
            std::clamp(cy + std::sin(angle) * rad, 70.0f, 158.0f),
            1.0f,
            static_cast<int>(NextHash(seed) % 4u)
        };
    }

    ctx.ui.activeModal = ActiveModal::MINIGAME;
    audio.PlayRackOpen();
}

void StartCircuitFixMinigame(GameContext& ctx, bool isFiber, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg = MinigameState{};
    mg.kind = MinigameKind::CIRCUIT_FIX;
    mg.active = true;
    mg.pcbIsFiber = isFiber;
    mg.title = isFiber ? "FIBER PATCH CALIBRATION" : "BREAKER PCB CIRCUIT FIX";
    mg.subtitle = isFiber
                  ? "Rotate tiles to link Cyan Fiber IN -> OUT, then pull Lever!"
                  : "Rotate tiles to link Copper Power IN -> OUT, then pull Lever!";

    uint32_t seed = static_cast<uint32_t>(ctx.simTime * 1337.0) ^ (isFiber ? 0xF1BE7u : 0xB4EA9u);
    BuildGuaranteedSolvablePcb(mg, seed);

    ctx.ui.activeModal = ActiveModal::MINIGAME;
    audio.PlayRackOpen();
}

bool StartUpgradeTuneMinigame(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx,
                              const std::string& label, const AudioBank& audio) {
    std::string reason;
    if (!CanAffordPendingUpgrade(ctx, kind, clusterIdx, &reason)) {
        ctx.ui.toastText = reason.empty() ? "Cannot install this upgrade right now." : reason;
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        audio.PlayAlert();
        return false;
    }

    auto& mg = ctx.minigame;
    mg = MinigameState{};
    mg.kind = MinigameKind::UPGRADE_TUNE;
    mg.active = true;
    mg.pendingUpgrade = kind;
    mg.pendingClusterIdx = std::clamp(clusterIdx, 0, 2);
    mg.pendingUpgradeCost = GetPendingUpgradeCost(ctx, kind, mg.pendingClusterIdx);
    mg.pendingUpgradeLabel = label;
    mg.title = fmt::format("INSTALL & TUNE: {}", label);
    mg.subtitle = "Step 1: Click all 4 Corner Socket Latches (or press Space) to seat silicon!";
    mg.tuneStage = 0;
    mg.latchesLocked = {false, false, false, false};
    mg.oscPos = 0.14f;
    mg.oscDir = 1.0f;
    mg.oscSpeed = (ctx.profile.difficulty == DifficultyLevel::JUNIOR)
                  ? 0.88f
                  : (ctx.profile.difficulty == DifficultyLevel::SENIOR ? 1.32f : 1.10f);
    mg.oscLocked = false;

    ctx.ui.activeModal = ActiveModal::MINIGAME;
    audio.PlayRackOpen();
    return true;
}

void StartCounterHackMinigame(GameContext& ctx, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg = MinigameState{};
    mg.kind = MinigameKind::COUNTER_HACK;
    mg.active = true;
    mg.title = "FIREWALL DEFENSE vs ZERO-DAY VEX";
    mg.subtitle = "Click RED Skulls to purge! Avoid CYAN packets! (3 Waves)";
    mg.cyberWave = 1;
    mg.cyberNodesPurged = 0;
    mg.cyberWaveTarget = 4;
    mg.cyberMistakes = 0;
    mg.cyberIntegrity = 100.0f;
    mg.cyberSpawnTimer = 0.0f;
    mg.hackerExpr = 0;

    uint32_t seed = static_cast<uint32_t>(ctx.simTime * 2053.0) ^ 0xDEAD5ECu;
    SpawnCounterHackNodes(mg, seed, ctx.profile.difficulty);
    SpawnCounterHackNodes(mg, seed, ctx.profile.difficulty);

    ctx.ui.activeModal = ActiveModal::MINIGAME;
    audio.PlayHackerAlert();
}

void StartThermalPasteMinigame(GameContext& ctx, int clusterIdx, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg = MinigameState{};
    mg.kind = MinigameKind::THERMAL_PASTE;
    mg.active = true;
    mg.pasteClusterIdx = std::clamp(clusterIdx, 0, 2);
    mg.pasteStage = 0;
    mg.pasteSpots = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    mg.heatsinkScrews = {false, false, false, false};
    mg.nextScrewStep = 0;
    mg.pasteSpills = 0;
    mg.title = fmt::format("GPU THERMAL PASTE - CLUSTER C{}", mg.pasteClusterIdx + 1);
    mg.subtitle = "Step 1: Click/Hold (or Space) on all 5 silicon die dots to apply silver paste!";
    ctx.ui.activeModal = ActiveModal::MINIGAME;
    audio.PlayRackOpen();
}

void StartCableRoutingMinigame(GameContext& ctx, bool forTicket, const AudioBank& audio) {
    auto& mg = ctx.minigame;
    mg = MinigameState{};
    mg.kind = MinigameKind::CABLE_ROUTING;
    mg.active = true;
    mg.cableForTicket = forTicket;
    mg.cablePairCount = 5;
    mg.cableLinked = {false, false, false, false, false, false};
    mg.cableSelectedTop = -1;
    mg.cableMistakes = 0;

    // Guaranteed non-trivial permutation of bottom jacks 0..4
    static constexpr std::array<std::array<int, 5>, 4> kPerms = {{
        {{2, 4, 0, 3, 1}},
        {{3, 0, 4, 1, 2}},
        {{1, 3, 2, 4, 0}},
        {{4, 2, 1, 0, 3}}
    }};
    uint32_t seed = static_cast<uint32_t>(ctx.simTime * 751.0) ^ 0xCA81E5u;
    const auto& p = kPerms[static_cast<size_t>(NextHash(seed) % kPerms.size())];
    for (int i = 0; i < 5; ++i) mg.cableBottomOrder[static_cast<size_t>(i)] = p[static_cast<size_t>(i)];

    mg.title = forTicket ? "ON-CALL SWITCH PATCH BAY FIX" : "1U SWITCH PATCH BAY DETANGLER";
    mg.subtitle = "Match each top colored port to its matching bottom jack (Click or Space)!";
    ctx.ui.activeModal = ActiveModal::MINIGAME;
    audio.PlayRackOpen();
}

void StartCookBrewMinigame(GameContext& ctx, bool isEspresso, const AudioBank& audio) {
    if (isEspresso) {
        if (ctx.economy.personalMoney + 0.001 < 5.0) {
            ctx.ui.toastText = "Need $5 Personal Money for Artisan Espresso Beans!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
            ctx.ui.toastTimer = 2.4f;
            audio.PlayAlert();
            return;
        }
        ctx.economy.personalMoney -= 5.0;
        audio.PlayCoin();
    }
    auto& mg = ctx.minigame;
    mg = MinigameState{};
    mg.kind = MinigameKind::COOK_BREW;
    mg.active = true;
    mg.cookIsEspresso = isEspresso;
    mg.cookGauge = 0.25f;
    mg.cookVel = 0.0f;
    mg.cookProgress = 0.0f;
    mg.cookSweetTime = 0.0f;
    mg.cookTotalTime = 0.0f;
    mg.cookSfxCooldown = 0.0f;
    mg.title = isEspresso ? "ARTISAN BARISTA ESPRESSO PULL" : "HOME STOVE WOK STIR-FRY";
    mg.subtitle = isEspresso
                  ? "Hold Left-Click or [Space] to hold 9-bar pressure inside the GREEN zone!"
                  : "Hold Left-Click or [Space] to keep skillet heat inside the GREEN zone!";
    ctx.ui.activeModal = ActiveModal::MINIGAME;
    audio.PlaySizzle();
}

bool StartInstallMinigameForOrder(GameContext& ctx, const HardwareOrder& order, const AudioBank& audio) {
    if (order.kind == PendingUpgradeKind::NONE) return false;
    const std::string lbl = order.label.empty() ? "Hardware Part" : order.label;

    switch (order.kind) {
        case PendingUpgradeKind::UPLINK:
            StartCableRoutingMinigame(ctx, false, audio);
            ctx.minigame.title = fmt::format("INSTALL: {}", lbl);
            ctx.minigame.subtitle = "Route all 5 shielded Cat8/SFP+ links to bring the new Fiber Uplink online!";
            ctx.minigame.pendingUpgrade = order.kind;
            ctx.minigame.pendingClusterIdx = order.clusterIdx;
            ctx.minigame.pendingUpgradeLabel = lbl;
            return true;

        case PendingUpgradeKind::PSU:
        case PendingUpgradeKind::ROOM_TIER:
            StartCircuitFixMinigame(ctx, false, audio);
            ctx.minigame.title = fmt::format("INSTALL: {}", lbl);
            ctx.minigame.subtitle = "Route power bus traces from IN -> OUT, then pull the Heavy Breaker Lever!";
            ctx.minigame.pendingUpgrade = order.kind;
            ctx.minigame.pendingClusterIdx = order.clusterIdx;
            ctx.minigame.pendingUpgradeLabel = lbl;
            return true;

        case PendingUpgradeKind::COOLING_FAN:
            StartFanCleanMinigame(ctx, audio);
            ctx.minigame.title = fmt::format("INSTALL: {}", lbl);
            ctx.minigame.subtitle = "Blast shipping packing & dust from dual rotors to seat & spin-test cooler!";
            ctx.minigame.pendingUpgrade = order.kind;
            ctx.minigame.pendingClusterIdx = order.clusterIdx;
            ctx.minigame.pendingUpgradeLabel = lbl;
            return true;

        case PendingUpgradeKind::HBM:
        case PendingUpgradeKind::CLOCK:
            StartThermalPasteMinigame(ctx, order.clusterIdx, audio);
            ctx.minigame.title = fmt::format("INSTALL: {}", lbl);
            ctx.minigame.subtitle = "Step 1: Apply 5 silver paste dots on upgraded silicon, then torque coldplate!";
            ctx.minigame.pendingUpgrade = order.kind;
            ctx.minigame.pendingClusterIdx = order.clusterIdx;
            ctx.minigame.pendingUpgradeLabel = lbl;
            return true;

        case PendingUpgradeKind::CLUSTER_CORE:
        case PendingUpgradeKind::UNLOCK_CLUSTER:
        case PendingUpgradeKind::TOKENIZER:
        case PendingUpgradeKind::BATCH_SLOTS:
        case PendingUpgradeKind::INSTALL_CRATE: {
            auto& mg = ctx.minigame;
            mg = MinigameState{};
            mg.kind = MinigameKind::UPGRADE_TUNE;
            mg.active = true;
            mg.pendingUpgrade = order.kind;
            mg.pendingClusterIdx = std::clamp(order.clusterIdx, 0, 2);
            mg.pendingUpgradeCost = 0.0f; // Already paid when delivered!
            mg.pendingUpgradeLabel = lbl;
            mg.title = fmt::format("INSTALL & TUNE: {}", lbl);
            mg.subtitle = "Step 1: Click all 4 Corner Socket Latches (or Space) to seat delivered part!";
            mg.tuneStage = 0;
            mg.latchesLocked = {false, false, false, false};
            mg.oscPos = 0.14f;
            mg.oscDir = 1.0f;
            mg.oscSpeed = (ctx.profile.difficulty == DifficultyLevel::JUNIOR)
                          ? 0.88f
                          : (ctx.profile.difficulty == DifficultyLevel::SENIOR ? 1.32f : 1.10f);
            mg.oscLocked = false;
            ctx.ui.activeModal = ActiveModal::MINIGAME;
            audio.PlayRackOpen();
            return true;
        }
        default:
            return false;
    }
}

void CancelActiveMinigame(GameContext& ctx) {
    ctx.minigame.active = false;
    ctx.minigame.kind = MinigameKind::NONE;
    if (ctx.ui.activeModal == ActiveModal::MINIGAME) {
        ctx.ui.activeModal = ActiveModal::NONE;
    }
}

bool ForceCompleteMinigameForTest(GameContext& ctx, int rank, const AudioBank& audio) {
    if (!ctx.minigame.active || ctx.minigame.completed) return false;
    switch (ctx.minigame.kind) {
        case MinigameKind::FAN_CLEAN:     FinalizeFanClean(ctx, rank, audio); break;
        case MinigameKind::CIRCUIT_FIX:   FinalizeCircuitFix(ctx, rank, audio); break;
        case MinigameKind::UPGRADE_TUNE:  FinalizeUpgradeTune(ctx, rank, audio); break;
        case MinigameKind::COUNTER_HACK:  FinalizeCounterHack(ctx, rank, audio); break;
        case MinigameKind::THERMAL_PASTE: FinalizeThermalPaste(ctx, rank, audio); break;
        case MinigameKind::CABLE_ROUTING: FinalizeCableRouting(ctx, rank, audio); break;
        case MinigameKind::COOK_BREW:     FinalizeCookBrew(ctx, rank, audio); break;
        default: return false;
    }
    CancelActiveMinigame(ctx);
    return true;
}

// ============================================================================
// MAIN UPDATE & 100%-TEXTURED PIXEL-ART RENDERER
// ============================================================================
void UpdateAndRenderMinigameModal(sf::RenderTarget& target, GameContext& ctx,
                                  const AssetPack& assets, const AudioBank& audio, float dt) {
    auto& mg = ctx.minigame;
    if (!mg.active || mg.kind == MinigameKind::NONE) {
        if (ctx.ui.activeModal == ActiveModal::MINIGAME) {
            ctx.ui.activeModal = ActiveModal::NONE;
        }
        return;
    }

    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);

    // Dimmed warm-dark backdrop
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {16, 12, 22, 186});

    // Responsive integer-friendly modal scale (2.0x board on 1080p, 1.75x on 720p)
    const float boardScale = (sh >= 740.0f && sw >= 820.0f) ? 2.0f : 1.65f;
    const float boardW = std::round(kBoardW * boardScale);
    const float boardH = std::round(kBoardH * boardScale);
    const float headerH = 74.0f;
    const float footerH = 68.0f;
    const float padX = 28.0f;
    const float modalW = boardW + padX * 2.0f;
    const float modalH = headerH + boardH + footerH;
    const float mx = std::round((sw - modalW) * 0.5f);
    const float my = std::round((sh - modalH) * 0.5f);
    const sf::FloatRect modalRect{{mx, my}, {modalW, modalH}};
    const sf::FloatRect boardRect{{mx + padX, my + headerH}, {boardW, boardH}};

    // Cozy Hearth textured 9-slice modal frame
    DrawNineSlice(target, assets.uiPanelFrame, modalRect, 14.0f, 14.0f, 14.0f, 14.0f);

    // Header bar (title, hacker bust for Counter-Hack, close button)
    const bool isCyber = (mg.kind == MinigameKind::COUNTER_HACK);
    const sf::Color titleCol = isCyber ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::UI_INK;
    DrawUiText(target, assets, mg.title, mx + 26.0f, my + 16.0f, 20.0f, titleCol);
    DrawUiText(target, assets, mg.subtitle, mx + 26.0f, my + 42.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);

    if (DrawHearthButton(target, ctx, assets, {{mx + modalW - 96.0f, my + 16.0f}, {74.0f, 34.0f}},
                         mg.completed ? "Done" : "Close")) {
        audio.PlayClick();
        CancelActiveMinigame(ctx);
        return;
    }

    // Update FX particles
    for (auto& f : mg.fx) {
        if (f.life > 0.0f) f.life = std::max(0.0f, f.life - dt);
    }

    const sf::Vector2f mouse = ctx.input.mouseScreenPos;
    const bool inBoard = math::RectContains(boardRect, mouse);
    const sf::Vector2f boardMouse{
        (mouse.x - boardRect.position.x) / boardScale,
        (mouse.y - boardRect.position.y) / boardScale
    };

    if (!mg.completed) {
        mg.elapsed += dt;
    }

    // =========================================================================
    // 1. FAN DUST BLOWOUT (100% TEXTURED)
    // =========================================================================
    if (mg.kind == MinigameKind::FAN_CLEAN) {
        const float cleanRatio = static_cast<float>(mg.dustCleared) / static_cast<float>(std::max(1, mg.dustTotal));
        mg.fanSpinDeg = std::fmod(mg.fanSpinDeg + (120.0f + 460.0f * cleanRatio) * dt, 360.0f);
        mg.airSfxCooldown = std::max(0.0f, mg.airSfxCooldown - dt);

        // Draw 100% textured brushed-steel fan shroud board
        DrawBoardSprite(target, assets.mgFanBoard, {{0, 0}, {320, 224}},
                        boardRect.position.x + boardW * 0.5f, boardRect.position.y + boardH * 0.5f,
                        boardW, boardH);

        // Draw twin spinning pixel-art fan rotors inside the circular cavities
        const float rotorSz = 82.0f * boardScale;
        DrawBoardSprite(target, assets.mgFanRotor, {{0, 0}, {64, 64}},
                        boardRect.position.x + 96.0f * boardScale, boardRect.position.y + 114.0f * boardScale,
                        rotorSz, rotorSz, mg.fanSpinDeg);
        DrawBoardSprite(target, assets.mgFanRotor, {{0, 0}, {64, 64}},
                        boardRect.position.x + 224.0f * boardScale, boardRect.position.y + 114.0f * boardScale,
                        rotorSz, rotorSz, -mg.fanSpinDeg * 1.04f);

        // Interactive blast input (Mouse sweep OR Spacebar auto-target)
        const bool spaceHeld = ctx.input.IsKeyDown(sf::Keyboard::Key::Space);
        const bool spaceTap = ctx.input.IsKeyPressed(sf::Keyboard::Key::Space);
        const bool blasting = !mg.completed && ((inBoard && ctx.input.mouseLeftDown) || spaceHeld || spaceTap);
        sf::Vector2f blastPos = inBoard ? boardMouse : sf::Vector2f{160.0f, 114.0f};
        if ((spaceHeld || spaceTap) && !inBoard) {
            for (int i = 0; i < mg.dustTotal; ++i) {
                if (mg.dustSpots[static_cast<size_t>(i)].hp > 0.0f) {
                    blastPos = {mg.dustSpots[static_cast<size_t>(i)].x, mg.dustSpots[static_cast<size_t>(i)].y};
                    break;
                }
            }
        }

        if (blasting) {
            if (mg.airSfxCooldown <= 0.0f) {
                audio.PlayAirBlast();
                mg.airSfxCooldown = 0.14f;
                SpawnMgFx(mg, blastPos.x, blastPos.y, 0, 0.30f);
            }
            int newlyCleared = 0;
            for (int i = 0; i < mg.dustTotal; ++i) {
                auto& d = mg.dustSpots[static_cast<size_t>(i)];
                if (d.hp <= 0.0f) continue;
                const float dist = math::Distance(blastPos, {d.x, d.y});
                if (dist <= 30.0f) {
                    const float dmg = spaceTap ? 1.05f : (3.6f * dt * (1.25f - dist / 45.0f));
                    d.hp -= dmg;
                    if (d.hp <= 0.0f) {
                        d.hp = 0.0f;
                        ++newlyCleared;
                        SpawnMgFx(mg, d.x, d.y, 2, 0.42f);
                    }
                }
            }
            if (newlyCleared > 0) {
                mg.dustCleared = 0;
                for (int i = 0; i < mg.dustTotal; ++i) {
                    if (mg.dustSpots[static_cast<size_t>(i)].hp <= 0.0f) ++mg.dustCleared;
                }
                if (mg.dustCleared >= mg.dustTotal && !mg.completed) {
                    const int rank = (mg.elapsed <= 6.5f) ? 3 : ((mg.elapsed <= 11.5f) ? 2 : 1);
                    FinalizeFanClean(ctx, rank, audio);
                }
            }
        }

        // Render remaining textured pixel-art dust clumps
        for (int i = 0; i < mg.dustTotal; ++i) {
            const auto& d = mg.dustSpots[static_cast<size_t>(i)];
            if (d.hp <= 0.0f) continue;
            const float sz = (26.0f + 8.0f * d.hp) * boardScale;
            const uint8_t alpha = static_cast<uint8_t>(std::clamp(120.0f + 135.0f * d.hp, 120.0f, 255.0f));
            DrawBoardSprite(target, assets.mgDustClumps, {{d.variant * 32, 0}, {32, 32}},
                            boardRect.position.x + d.x * boardScale, boardRect.position.y + d.y * boardScale,
                            sz, sz, 0.0f, {255, 255, 255, alpha});
        }

        // Render compressed air nozzle sprite at cursor
        if (!mg.completed) {
            const sf::Vector2f nozPos = inBoard ? boardMouse : sf::Vector2f{256.0f, 168.0f};
            DrawBoardSprite(target, assets.mgAirNozzle, {{0, 0}, {48, 48}},
                            boardRect.position.x + (nozPos.x + 14.0f) * boardScale,
                            boardRect.position.y + (nozPos.y + 14.0f) * boardScale,
                            46.0f * boardScale, 46.0f * boardScale, blasting ? -14.0f : 0.0f);
        }

        // Footer progress bar + clean counter
        const float fy = boardRect.position.y + boardH + 16.0f;
        DrawUiText(target, assets,
                   fmt::format("DUST CLEARED: {} / {}   |   TIME: {:.1f}s   (Under 6.5s = S-Rank!)",
                               mg.dustCleared, mg.dustTotal, mg.elapsed),
                   boardRect.position.x, fy, 15.0f, TextureStyleSpec::UI_INK);
        DrawHearthProgress(target, assets, {{boardRect.position.x, fy + 24.0f}, {boardW, 18.0f}},
                           cleanRatio, TextureStyleSpec::SCHEM_BLUE);
    }

    // =========================================================================
    // 2. PCB POWER CIRCUIT & FIBER CALIBRATION (100% TEXTURED)
    // =========================================================================
    else if (mg.kind == MinigameKind::CIRCUIT_FIX) {
        DrawBoardSprite(target, assets.mgPcbBoard, {{0, 0}, {320, 224}},
                        boardRect.position.x + boardW * 0.5f, boardRect.position.y + boardH * 0.5f,
                        boardW, boardH);

        // Input / Output lug markers aligned with entryRow & exitRow
        const sf::Color sigCol = mg.pcbIsFiber ? TextureStyleSpec::SCHEM_BLUE : TextureStyleSpec::SCHEM_AMBER;
        const float inY = boardRect.position.y + (28.0f + static_cast<float>(mg.pcbEntryRow) * 56.0f + 28.0f) * boardScale;
        const float outY = boardRect.position.y + (28.0f + static_cast<float>(mg.pcbExitRow) * 56.0f + 28.0f) * boardScale;
        DrawUiText(target, assets, "IN>", boardRect.position.x + 6.0f * boardScale, inY - 9.0f, 15.0f, sigCol);
        DrawUiText(target, assets, ">OUT", boardRect.position.x + 276.0f * boardScale, outY - 9.0f, 14.0f,
                   mg.pcbPathSolved ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_PARCHMENT);

        // Keyboard cursor support for PCB tiles (Arrow/WASD + Space/E to rotate)
        const bool pcbSpace = ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) ||
                              ctx.input.IsKeyPressed(sf::Keyboard::Key::E);
        if (!mg.completed && !mg.pcbLeverPulled) {
            int cr = mg.pcbCursorIdx / 4;
            int cc = mg.pcbCursorIdx % 4;
            if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Right) || ctx.input.IsKeyPressed(sf::Keyboard::Key::D)) cc = (cc + 1) % 4;
            if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Left)  || ctx.input.IsKeyPressed(sf::Keyboard::Key::A)) cc = (cc + 3) % 4;
            if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Down)  || ctx.input.IsKeyPressed(sf::Keyboard::Key::S)) cr = (cr + 1) % 3;
            if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Up)    || ctx.input.IsKeyPressed(sf::Keyboard::Key::W)) cr = (cr + 2) % 3;
            mg.pcbCursorIdx = cr * 4 + cc;
            if (!mg.pcbPathSolved && pcbSpace) {
                auto& cell = mg.pcbGrid[static_cast<size_t>(mg.pcbCursorIdx)];
                cell.rot = (cell.rot + 1) % 4;
                mg.pcbRotations += 1;
                audio.PlayCircuitSnap();
                RecomputePcbPower(mg);
                SpawnMgFx(mg, 48.0f + static_cast<float>(cc) * 56.0f + 28.0f,
                          28.0f + static_cast<float>(cr) * 56.0f + 28.0f, cell.powered ? 1 : 0, 0.30f);
            }
        }

        // Render & handle 4x3 textured PCB/Fiber tiles
        const int rowSrcY = mg.pcbIsFiber ? 32 : 0;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                const int idx = r * 4 + c;
                auto& cell = mg.pcbGrid[static_cast<size_t>(idx)];
                const float cellBX = 48.0f + static_cast<float>(c) * 56.0f;
                const float cellBY = 28.0f + static_cast<float>(r) * 56.0f;
                const sf::FloatRect cellRect{
                    {boardRect.position.x + cellBX * boardScale, boardRect.position.y + cellBY * boardScale},
                    {56.0f * boardScale, 56.0f * boardScale}
                };
                const bool hov = !mg.completed && math::RectContains(cellRect, mouse);

                if (hov && ctx.input.mouseLeftReleased && !mg.pcbLeverPulled) {
                    cell.rot = (cell.rot + 1) % 4;
                    mg.pcbRotations += 1;
                    ctx.input.uiConsumedClick = true;
                    audio.PlayCircuitSnap();
                    RecomputePcbPower(mg);
                    SpawnMgFx(mg, cellBX + 28.0f, cellBY + 28.0f, cell.powered ? 1 : 0, 0.30f);
                }

                const int colSrcX = (cell.powered ? 4 : 0) + std::clamp(cell.shape, 0, 3);
                DrawBoardSprite(target, assets.mgPcbTiles, {{colSrcX * 32, rowSrcY}, {32, 32}},
                                cellRect.position.x + cellRect.size.x * 0.5f,
                                cellRect.position.y + cellRect.size.y * 0.5f,
                                54.0f * boardScale, 54.0f * boardScale,
                                static_cast<float>(cell.rot) * 90.0f);

                if (hov) {
                    DrawRectOutline(target, cellRect, 2.0f, TextureStyleSpec::SCHEM_TAB_CYAN);
                }
            }
        }

        // Textured mechanical Breaker/Fiber Lever mounted on right side of board
        const sf::FloatRect leverRect{
            {boardRect.position.x + 274.0f * boardScale, boardRect.position.y + 74.0f * boardScale},
            {44.0f * boardScale, 60.0f * boardScale}
        };
        const int leverFrame = mg.pcbLeverPulled ? 1 : 0;
        DrawBoardSprite(target, assets.mgBreakerLever, {{leverFrame * 48, 0}, {48, 64}},
                        leverRect.position.x + leverRect.size.x * 0.5f,
                        leverRect.position.y + leverRect.size.y * 0.5f,
                        leverRect.size.x, leverRect.size.y);

        if (mg.pcbPathSolved && !mg.pcbLeverPulled && !mg.completed) {
            const bool pulse = (static_cast<int>(ctx.ui.uiAnimTime * 5.0f) % 2 == 0);
            DrawRectOutline(target, leverRect, 3.0f,
                            pulse ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_AMBER);
            if ((math::RectContains(leverRect, mouse) && ctx.input.mouseLeftReleased) ||
                pcbSpace || ctx.input.enterPressed) {
                mg.pcbLeverPulled = true;
                ctx.input.uiConsumedClick = true;
                SpawnMgFx(mg, 296.0f, 104.0f, 1, 0.45f);
                SpawnMgFx(mg, 296.0f, 88.0f, 2, 0.55f);
                const int rank = (mg.pcbRotations <= 12 && mg.elapsed <= 14.0f) ? 3
                                 : ((mg.elapsed <= 24.0f) ? 2 : 1);
                FinalizeCircuitFix(ctx, rank, audio);
            }
        }

        // Footer bar + clickable Lever shortcut button when solved
        const float fy = boardRect.position.y + boardH + 14.0f;
        const std::string statusLine = mg.pcbPathSolved
                                       ? "SIGNAL LOCKED! Pull the Mechanical Lever ->"
                                       : fmt::format("ROTATIONS: {}   |   Connect IN (Row {}) -> OUT (Row {})",
                                                     mg.pcbRotations, mg.pcbEntryRow + 1, mg.pcbExitRow + 1);
        DrawUiText(target, assets, statusLine, boardRect.position.x, fy + 10.0f, 15.0f,
                   mg.pcbPathSolved ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_INK);

        if (mg.pcbPathSolved && !mg.completed) {
            if (DrawHearthButton(target, ctx, assets,
                                 {{boardRect.position.x + boardW - 196.0f, fy + 2.0f}, {196.0f, 38.0f}},
                                 "PULL LEVER [Space]", true, true)) {
                mg.pcbLeverPulled = true;
                const int rank = (mg.pcbRotations <= 12 && mg.elapsed <= 14.0f) ? 3
                                 : ((mg.elapsed <= 24.0f) ? 2 : 1);
                FinalizeCircuitFix(ctx, rank, audio);
            }
        }
    }

    // =========================================================================
    // 3. SILICON SOCKET & OSCILLOSCOPE CLOCK TUNING (100% TEXTURED)
    // =========================================================================
    else if (mg.kind == MinigameKind::UPGRADE_TUNE) {
        DrawBoardSprite(target, assets.mgMoboBoard, {{0, 0}, {320, 224}},
                        boardRect.position.x + boardW * 0.5f, boardRect.position.y + boardH * 0.5f,
                        boardW, boardH);

        // Seat silicon chip onto central LGA socket (snugs down as latches lock)
        int lockedCount = 0;
        for (bool b : mg.latchesLocked) {
            if (b) ++lockedCount;
        }
        const float hoverLift = (1.0f - static_cast<float>(lockedCount) * 0.25f) * 8.0f;
        DrawBoardSprite(target, assets.mgSiliconChip, {{0, 0}, {96, 96}},
                        boardRect.position.x + 160.0f * boardScale,
                        boardRect.position.y + (86.0f - hoverLift) * boardScale,
                        96.0f * boardScale, 96.0f * boardScale);

        // 4 corner retention latches around LGA socket
        static constexpr std::array<sf::Vector2f, 4> kLatches = {{
            {106.0f, 32.0f}, {214.0f, 32.0f}, {106.0f, 140.0f}, {214.0f, 140.0f}
        }};

        if (!mg.completed && mg.tuneStage == 0) {
            if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed) {
                for (int i = 0; i < 4; ++i) {
                    if (!mg.latchesLocked[static_cast<size_t>(i)]) {
                        mg.latchesLocked[static_cast<size_t>(i)] = true;
                        audio.PlayCircuitSnap();
                        SpawnMgFx(mg, kLatches[static_cast<size_t>(i)].x, kLatches[static_cast<size_t>(i)].y, 2, 0.45f);
                        break;
                    }
                }
            }
        }

        for (int i = 0; i < 4; ++i) {
            const float lx = boardRect.position.x + kLatches[static_cast<size_t>(i)].x * boardScale;
            const float ly = boardRect.position.y + kLatches[static_cast<size_t>(i)].y * boardScale;
            const sf::FloatRect lRect{{lx - 18.0f * boardScale, ly - 18.0f * boardScale},
                                      {36.0f * boardScale, 36.0f * boardScale}};
            const bool locked = mg.latchesLocked[static_cast<size_t>(i)];
            const bool hov = !mg.completed && !locked && math::RectContains(lRect, mouse);

            if (hov && ctx.input.mouseLeftReleased) {
                mg.latchesLocked[static_cast<size_t>(i)] = true;
                ctx.input.uiConsumedClick = true;
                audio.PlayCircuitSnap();
                SpawnMgFx(mg, kLatches[static_cast<size_t>(i)].x, kLatches[static_cast<size_t>(i)].y, 2, 0.45f);
            }

            if (locked) {
                DrawBoardSprite(target, assets.mgFxSprites, {{64, 0}, {32, 32}},
                                lx, ly, 28.0f * boardScale, 28.0f * boardScale);
            } else {
                const bool pulse = (static_cast<int>(ctx.ui.uiAnimTime * 5.0f + static_cast<float>(i)) % 2 == 0);
                DrawRectOutline(target, lRect, 2.5f,
                                hov ? TextureStyleSpec::SCHEM_GREEN
                                    : (pulse ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_TAB_CYAN));
                DrawUiText(target, assets, fmt::format("L{}", i + 1), lx - 9.0f, ly - 9.0f, 15.0f,
                           TextureStyleSpec::UI_PARCHMENT_HI);
            }
        }

        // Advance from Stage 0 -> Stage 1 once all 4 latches are locked
        lockedCount = 0;
        for (bool b : mg.latchesLocked) {
            if (b) ++lockedCount;
        }
        if (mg.tuneStage == 0 && lockedCount == 4) {
            mg.tuneStage = 1;
            mg.subtitle = "Step 2: Lock needle in GOLD center band for S-Rank Overclock!";
            audio.PlayClick();
        }

        // Oscilloscope timing bay (textured 256x64 CRT display)
        const sf::FloatRect oscRect{
            {boardRect.position.x + 54.0f * boardScale, boardRect.position.y + 158.0f * boardScale},
            {212.0f * boardScale, 50.0f * boardScale}
        };
        DrawBoardSprite(target, assets.mgOscilloscope, {{0, 0}, {256, 64}},
                        oscRect.position.x + oscRect.size.x * 0.5f,
                        oscRect.position.y + oscRect.size.y * 0.5f,
                        oscRect.size.x, oscRect.size.y);

        if (!mg.completed && mg.tuneStage == 1 && !mg.oscLocked) {
            mg.oscPos += mg.oscDir * mg.oscSpeed * dt;
            if (mg.oscPos >= 0.94f) { mg.oscPos = 0.94f; mg.oscDir = -1.0f; }
            if (mg.oscPos <= 0.06f) { mg.oscPos = 0.06f; mg.oscDir = 1.0f; }
        }

        // Draw crisp oscilloscope tuning needle & glowing spark tip (Maya Lv3 Lucky Charm widens Gold band!)
        const float luckyPad = (GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 3) ? 0.035f : 0.0f;
        const float needleX = oscRect.position.x + 12.0f + (oscRect.size.x - 24.0f) * mg.oscPos;
        const bool inGold = (mg.oscPos >= (0.435f - luckyPad) && mg.oscPos <= (0.565f + luckyPad));
        const bool inCyan = (mg.oscPos >= (0.315f - luckyPad) && mg.oscPos <= (0.685f + luckyPad));
        const sf::Color needleCol = inGold ? TextureStyleSpec::SCHEM_AMBER
                                           : (inCyan ? TextureStyleSpec::SCHEM_TAB_CYAN : sf::Color{255, 250, 240, 255});
        DrawFilledRect(target, {{std::round(needleX - 2.0f), oscRect.position.y + 5.0f},
                                {4.0f, oscRect.size.y - 10.0f}}, needleCol);
        if (mg.tuneStage == 1) {
            DrawBoardSprite(target, assets.mgFxSprites, {{inGold ? 64 : 32, 0}, {32, 32}},
                            needleX, oscRect.position.y + oscRect.size.y * 0.5f,
                            24.0f * boardScale, 24.0f * boardScale);
        }

        // Trigger clock lock
        bool lockTriggered = false;
        if (!mg.completed && mg.tuneStage == 1 && !mg.oscLocked) {
            if ((math::RectContains(oscRect, mouse) && ctx.input.mouseLeftReleased) ||
                ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed) {
                lockTriggered = true;
                ctx.input.uiConsumedClick = true;
            }
        }

        const float fy = boardRect.position.y + boardH + 14.0f;
        const std::string costTxt = (mg.pendingUpgradeCost > 0.5f)
                                    ? fmt::format("${:.0f} Corp | ", mg.pendingUpgradeCost)
                                    : "PRE-PAID CRATE | ";
        DrawUiText(target, assets,
                   (mg.tuneStage == 0)
                   ? fmt::format("{}Latches Locked: {} / 4", costTxt, lockedCount)
                   : fmt::format("{}GOLD = S-Rank (+15s OC) | CYAN = A-Rank", costTxt),
                   boardRect.position.x, fy + 11.0f, 13.5f, TextureStyleSpec::UI_INK);

        if (!mg.completed && mg.tuneStage == 1) {
            if (DrawHearthButton(target, ctx, assets,
                                 {{boardRect.position.x + boardW - 186.0f, fy + 2.0f}, {186.0f, 38.0f}},
                                 "LOCK CLOCK [Space]", true, inGold || inCyan)) {
                lockTriggered = true;
            }
        }

        if (lockTriggered) {
            mg.oscLocked = true;
            const int rank = inGold ? 3 : (inCyan ? 2 : 1);
            SpawnMgFx(mg, 54.0f + 212.0f * mg.oscPos, 183.0f, rank >= 3 ? 2 : 1, 0.55f);
            FinalizeUpgradeTune(ctx, rank, audio);
        }
    }

    // =========================================================================
    // 4. COUNTER-HACK FIREWALL DEFENSE vs ZERO-DAY VEX (100% TEXTURED)
    // =========================================================================
    else if (mg.kind == MinigameKind::COUNTER_HACK) {
        DrawBoardSprite(target, assets.mgCyberBoard, {{0, 0}, {320, 224}},
                        boardRect.position.x + boardW * 0.5f, boardRect.position.y + boardH * 0.5f,
                        boardW, boardH);

        // Draw Zero-Day Vex live reaction portrait badge in top-right header
        DrawPortraitBust(target, assets, 14, ctx.profile.characterId, mg.hackerExpr,
                         {{mx + modalW - 166.0f, my + 8.0f}, {58.0f, 58.0f}}, true);

        const bool failedFirewall = (!mg.completed && mg.cyberIntegrity <= 0.0f);

        if (!mg.completed && !failedFirewall) {
            uint32_t seed = static_cast<uint32_t>(ctx.simTime * 4099.0 + mg.elapsed * 911.0) ^ 0x9E3779B9u;
            mg.cyberSpawnTimer -= dt;
            if (mg.cyberSpawnTimer <= 0.0f) {
                SpawnCounterHackNodes(mg, seed, ctx.profile.difficulty);
                mg.cyberSpawnTimer = (ctx.profile.difficulty == DifficultyLevel::SENIOR) ? 0.55f : 0.72f;
            }

            // Tick node fuses
            for (auto& cell : mg.cyberGrid) {
                if (cell.state == 0) continue;
                cell.fuse -= dt;
                if (cell.fuse <= 0.0f) {
                    if (cell.state == 2) {
                        // Malware payload slipped past firewall!
                        mg.cyberIntegrity = std::max(0.0f, mg.cyberIntegrity - 12.0f);
                        mg.cyberMistakes += 1;
                        mg.hackerExpr = 1; // Manic Vex laugh
                        audio.PlayAlert();
                    }
                    cell.state = 0;
                    cell.fuse = 0.0f;
                }
            }
        }

        // Render & handle 4x3 textured cyber nodes
        bool cyberSpaceAvail = ctx.input.IsKeyPressed(sf::Keyboard::Key::Space);
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                const int idx = r * 4 + c;
                auto& cell = mg.cyberGrid[static_cast<size_t>(idx)];
                const float cellBX = 32.0f + static_cast<float>(c) * 64.0f + 32.0f;
                const float cellBY = 26.0f + static_cast<float>(r) * 57.0f + 28.5f;
                const float nodeSz = 48.0f * boardScale;
                const sf::FloatRect nodeRect{
                    {boardRect.position.x + cellBX * boardScale - nodeSz * 0.5f,
                     boardRect.position.y + cellBY * boardScale - nodeSz * 0.5f},
                    {nodeSz, nodeSz}
                };

                const bool hov = !mg.completed && !failedFirewall && math::RectContains(nodeRect, mouse);
                if (hov && ctx.input.mouseLeftReleased) {
                    ctx.input.uiConsumedClick = true;
                    if (cell.state == 2) {
                        // Purged Red Malware Skull!
                        cell.state = 3; // Brief Gold Shield feedback
                        cell.fuse = 0.42f;
                        cell.maxFuse = 0.42f;
                        mg.cyberNodesPurged += 1;
                        audio.PlayCyberZap();
                        SpawnMgFx(mg, cellBX, cellBY, 3, 0.38f);

                        if (mg.cyberNodesPurged >= mg.cyberWaveTarget) {
                            if (mg.cyberWave < 3) {
                                mg.cyberWave += 1;
                                mg.cyberNodesPurged = 0;
                                mg.cyberWaveTarget = 3 + mg.cyberWave; // 4, 5, 6
                                mg.hackerExpr = 1;
                                audio.PlayCoin();
                                SpawnMgFx(mg, 160.0f, 112.0f, 2, 0.55f);
                            } else {
                                const int rank = (mg.cyberMistakes == 0) ? 3
                                                 : ((mg.cyberMistakes <= 2) ? 2 : 1);
                                FinalizeCounterHack(ctx, rank, audio);
                            }
                        }
                    } else if (cell.state == 1) {
                        // Accidentally zapped Legit Cyan Customer Packet!
                        cell.state = 0;
                        cell.fuse = 0.0f;
                        mg.cyberIntegrity = std::max(0.0f, mg.cyberIntegrity - 12.0f);
                        mg.cyberMistakes += 1;
                        audio.PlayAlert();
                    }
                }

                // Keyboard Spacebar quick-purge helper (zaps nearest active red malware node)
                if (!mg.completed && !failedFirewall && cyberSpaceAvail && cell.state == 2) {
                    cyberSpaceAvail = false;
                    cell.state = 3;
                    cell.fuse = 0.42f;
                    cell.maxFuse = 0.42f;
                    mg.cyberNodesPurged += 1;
                    audio.PlayCyberZap();
                    SpawnMgFx(mg, cellBX, cellBY, 3, 0.38f);
                    if (mg.cyberNodesPurged >= mg.cyberWaveTarget) {
                        if (mg.cyberWave < 3) {
                            mg.cyberWave += 1;
                            mg.cyberNodesPurged = 0;
                            mg.cyberWaveTarget = 3 + mg.cyberWave;
                            mg.hackerExpr = 1;
                            audio.PlayCoin();
                        } else {
                            const int rank = (mg.cyberMistakes == 0) ? 3
                                             : ((mg.cyberMistakes <= 2) ? 2 : 1);
                            FinalizeCounterHack(ctx, rank, audio);
                        }
                    }
                }

                const int spriteCol = std::clamp(cell.state, 0, 3);
                DrawBoardSprite(target, assets.mgCyberNodes, {{spriteCol * 48, 0}, {48, 48}},
                                nodeRect.position.x + nodeSz * 0.5f,
                                nodeRect.position.y + nodeSz * 0.5f,
                                nodeSz, nodeSz);

                // Fuse bar below active malware skull
                if (cell.state == 2 && cell.maxFuse > 0.01f) {
                    const float ratio = std::clamp(cell.fuse / cell.maxFuse, 0.0f, 1.0f);
                    DrawFilledRect(target,
                                   {{nodeRect.position.x + 6.0f, nodeRect.position.y + nodeSz - 6.0f},
                                    {(nodeSz - 12.0f) * ratio, 4.0f}},
                                   TextureStyleSpec::SCHEM_RED);
                }
                if (hov && cell.state == 2) {
                    DrawRectOutline(target, nodeRect, 2.5f, TextureStyleSpec::SCHEM_AMBER);
                }
            }
        }

        // Retry overlay if firewall integrity hits 0%
        if (failedFirewall) {
            const sf::FloatRect retryBox{{boardRect.position.x + 90.0f, boardRect.position.y + 130.0f},
                                         {boardW - 180.0f, 180.0f}};
            DrawNineSlice(target, assets.uiDialogue, retryBox, 12.0f, 12.0f, 12.0f, 12.0f);
            DrawUiText(target, assets, "FIREWALL OVERRUN!", retryBox.position.x + 32.0f, retryBox.position.y + 24.0f,
                       22.0f, TextureStyleSpec::UI_JAM_RED);
            DrawUiText(target, assets, "Zero-Day Vex slipped past! Reboot firewall to try again.",
                       retryBox.position.x + 32.0f, retryBox.position.y + 62.0f, 14.5f, TextureStyleSpec::UI_INK);
            if (DrawHearthButton(target, ctx, assets,
                                 {{retryBox.position.x + 90.0f, retryBox.position.y + 112.0f},
                                  {retryBox.size.x - 180.0f, 44.0f}},
                                 "RETRY FIREWALL DEFENSE", true, true)) {
                StartCounterHackMinigame(ctx, audio);
                return;
            }
        }

        // Footer wave & integrity telemetry
        const float fy = boardRect.position.y + boardH + 14.0f;
        DrawUiText(target, assets,
                   fmt::format("WAVE {} / 3  (Purged {}/{})   |   FIREWALL INTEGRITY: {:.0f}%   |   MISTAKES: {}",
                               mg.cyberWave, mg.cyberNodesPurged, mg.cyberWaveTarget,
                               mg.cyberIntegrity, mg.cyberMistakes),
                   boardRect.position.x, fy, 14.5f, TextureStyleSpec::UI_INK);
        DrawHearthProgress(target, assets, {{boardRect.position.x, fy + 24.0f}, {boardW, 18.0f}},
                           mg.cyberIntegrity / 100.0f,
                           (mg.cyberIntegrity > 45.0f) ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_RED);
    }

    // =========================================================================
    // 5. GPU / TENSOR THERMAL PASTE & VAPOR-CHAMBER COLDPLATE (100% TEXTURED)
    // =========================================================================
    else if (mg.kind == MinigameKind::THERMAL_PASTE) {
        DrawBoardSprite(target, assets.mgPasteBoard, {{0, 0}, {320, 224}},
                        boardRect.position.x + boardW * 0.5f, boardRect.position.y + boardH * 0.5f,
                        boardW, boardH);

        static constexpr std::array<sf::Vector2f, 5> kDieDots = {{
            {160.0f, 112.0f}, {138.0f, 90.0f}, {182.0f, 90.0f}, {138.0f, 134.0f}, {182.0f, 134.0f}
        }};
        static constexpr std::array<sf::Vector2f, 4> kScrews = {{
            {106.0f, 58.0f}, {214.0f, 58.0f}, {106.0f, 166.0f}, {214.0f, 166.0f}
        }};
        static constexpr std::array<int, 4> kTorqueOrder = {0, 3, 1, 2}; // Diagonal cross-torque!

        int filledDots = 0;
        if (mg.pasteStage == 0) {
            const bool spaceTap = ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed;
            if (!mg.completed && spaceTap) {
                for (int i = 0; i < 5; ++i) {
                    if (mg.pasteSpots[static_cast<size_t>(i)] < 0.72f) {
                        mg.pasteSpots[static_cast<size_t>(i)] = 0.88f;
                        audio.PlayPasteSquirt();
                        SpawnMgFx(mg, kDieDots[static_cast<size_t>(i)].x, kDieDots[static_cast<size_t>(i)].y, 2, 0.35f);
                        break;
                    }
                }
            }
            for (int i = 0; i < 5; ++i) {
                const float dx = boardRect.position.x + kDieDots[static_cast<size_t>(i)].x * boardScale;
                const float dy = boardRect.position.y + kDieDots[static_cast<size_t>(i)].y * boardScale;
                const sf::FloatRect padRect{{dx - 16.0f * boardScale, dy - 16.0f * boardScale},
                                            {32.0f * boardScale, 32.0f * boardScale}};
                float& fill = mg.pasteSpots[static_cast<size_t>(i)];
                const bool hov = !mg.completed && math::RectContains(padRect, mouse);
                if (hov && (ctx.input.mouseLeftDown || ctx.input.mouseLeftReleased)) {
                    const float prev = fill;
                    fill = std::min(1.25f, fill + (ctx.input.mouseLeftReleased ? 0.45f : 1.75f * dt));
                    if (prev < 0.1f && fill >= 0.1f) audio.PlayPasteSquirt();
                    if (fill > 1.15f && prev <= 1.15f) {
                        mg.pasteSpills += 1;
                        audio.PlayAlert();
                    }
                }
                if (fill >= 0.72f) ++filledDots;

                if (fill < 0.72f) {
                    const bool pulse = (static_cast<int>(ctx.ui.uiAnimTime * 5.0f + i) % 2 == 0);
                    DrawRectOutline(target, padRect, 2.0f,
                                    hov ? TextureStyleSpec::SCHEM_GREEN
                                        : (pulse ? TextureStyleSpec::SCHEM_TAB_CYAN : TextureStyleSpec::SCHEM_AMBER));
                }
                if (fill > 0.05f) {
                    const int blobFrame = (fill > 1.12f) ? 3 : ((fill >= 0.72f) ? 2 : ((fill >= 0.35f) ? 1 : 0));
                    DrawBoardSprite(target, assets.mgPasteBlobs, {{blobFrame * 32, 0}, {32, 32}},
                                    dx, dy, 28.0f * boardScale, 28.0f * boardScale);
                }
            }
            if (filledDots >= 5) {
                mg.pasteStage = 1;
                mg.subtitle = "Step 2: Torque the 4 Coldplate Screws in DIAGONAL order (1 -> 2 -> 3 -> 4)!";
                audio.PlayCircuitSnap();
            }
            // Syringe sprite follows cursor
            if (!mg.completed) {
                const sf::Vector2f sPos = inBoard ? boardMouse : sf::Vector2f{240.0f, 150.0f};
                DrawBoardSprite(target, assets.mgPasteSyringe, {{0, 0}, {48, 48}},
                                boardRect.position.x + (sPos.x + 14.0f) * boardScale,
                                boardRect.position.y + (sPos.y - 12.0f) * boardScale,
                                46.0f * boardScale, 46.0f * boardScale,
                                ctx.input.mouseLeftDown ? -12.0f : 0.0f);
            }
        } else {
            // Stage 1: Lower Copper Vapor-Chamber Coldplate + diagonal cross-torque 4 screws
            const float dropLift = std::max(0.0f, (4 - mg.nextScrewStep) * 2.0f);
            DrawBoardSprite(target, assets.mgHeatsinkPlate, {{0, 0}, {128, 128}},
                            boardRect.position.x + 160.0f * boardScale,
                            boardRect.position.y + (112.0f - dropLift) * boardScale,
                            128.0f * boardScale, 128.0f * boardScale);

            const int targetScrew = (mg.nextScrewStep < 4) ? kTorqueOrder[static_cast<size_t>(mg.nextScrewStep)] : -1;
            if (!mg.completed && targetScrew >= 0 &&
                (ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed)) {
                mg.heatsinkScrews[static_cast<size_t>(targetScrew)] = true;
                mg.nextScrewStep += 1;
                audio.PlayCircuitSnap();
                SpawnMgFx(mg, kScrews[static_cast<size_t>(targetScrew)].x,
                          kScrews[static_cast<size_t>(targetScrew)].y, 2, 0.40f);
            }

            for (int step = 0; step < 4; ++step) {
                const int si = kTorqueOrder[static_cast<size_t>(step)];
                const float sx = boardRect.position.x + kScrews[static_cast<size_t>(si)].x * boardScale;
                const float sy = boardRect.position.y + kScrews[static_cast<size_t>(si)].y * boardScale;
                const sf::FloatRect sRect{{sx - 18.0f * boardScale, sy - 18.0f * boardScale},
                                          {36.0f * boardScale, 36.0f * boardScale}};
                const bool done = mg.heatsinkScrews[static_cast<size_t>(si)];
                const bool isNext = (step == mg.nextScrewStep);
                const bool hov = !mg.completed && !done && math::RectContains(sRect, mouse);

                if (hov && ctx.input.mouseLeftReleased) {
                    ctx.input.uiConsumedClick = true;
                    if (isNext) {
                        mg.heatsinkScrews[static_cast<size_t>(si)] = true;
                        mg.nextScrewStep += 1;
                        audio.PlayCircuitSnap();
                        SpawnMgFx(mg, kScrews[static_cast<size_t>(si)].x, kScrews[static_cast<size_t>(si)].y, 2, 0.42f);
                    } else {
                        mg.pasteSpills += 1;
                        audio.PlayAlert();
                    }
                }

                if (done) {
                    DrawBoardSprite(target, assets.mgFxSprites, {{64, 0}, {32, 32}},
                                    sx, sy, 26.0f * boardScale, 26.0f * boardScale);
                } else {
                    DrawRectOutline(target, sRect, isNext ? 3.0f : 1.5f,
                                    isNext ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_BORDER);
                    DrawUiText(target, assets, fmt::format("{}", step + 1), sx - 6.0f, sy - 9.0f, 16.0f,
                               isNext ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_PARCHMENT);
                }
            }

            if (mg.nextScrewStep >= 4 && !mg.completed) {
                const int rank = (mg.pasteSpills == 0 && mg.elapsed <= 14.0f) ? 3
                                 : ((mg.pasteSpills <= 1) ? 2 : 1);
                FinalizeThermalPaste(ctx, rank, audio);
            }
        }

        const float fy = boardRect.position.y + boardH + 14.0f;
        const float prog = (mg.pasteStage == 0)
                           ? (static_cast<float>(filledDots) / 9.0f)
                           : (static_cast<float>(5 + mg.nextScrewStep) / 9.0f);
        DrawUiText(target, assets,
                   (mg.pasteStage == 0)
                   ? fmt::format("STAGE 1: PASTE DOTS {} / 5   |   SPILLS: {}", filledDots, mg.pasteSpills)
                   : fmt::format("STAGE 2: DIAGONAL TORQUE {} / 4   |   SPILLS: {}", mg.nextScrewStep, mg.pasteSpills),
                   boardRect.position.x, fy, 14.5f, TextureStyleSpec::UI_INK);
        DrawHearthProgress(target, assets, {{boardRect.position.x, fy + 24.0f}, {boardW, 18.0f}},
                           prog, TextureStyleSpec::SCHEM_BLUE);
    }

    // =========================================================================
    // 6. 1U SWITCH PATCH BAY CABLE DETANGLER (100% TEXTURED + GLM CATENARY)
    // =========================================================================
    else if (mg.kind == MinigameKind::CABLE_ROUTING) {
        DrawBoardSprite(target, assets.mgCableBoard, {{0, 0}, {320, 224}},
                        boardRect.position.x + boardW * 0.5f, boardRect.position.y + boardH * 0.5f,
                        boardW, boardH);

        static constexpr std::array<float, 5> kPortX = {68.0f, 114.0f, 160.0f, 206.0f, 252.0f};
        static constexpr std::array<sf::Color, 5> kCableCols = {{
            {56, 189, 248, 255},  // 0: Cyan Cat8
            {245, 158, 11, 255},  // 1: Amber
            {46, 213, 115, 255},  // 2: Emerald
            {167, 139, 250, 255}, // 3: Violet
            {244, 114, 96, 255}   // 4: Coral
        }};
        const float topY = 54.0f;
        const float botY = 170.0f;

        // Keyboard quick-pair helper (Space auto-links next unlinked color)
        if (!mg.completed && (ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed)) {
            for (int i = 0; i < mg.cablePairCount; ++i) {
                if (!mg.cableLinked[static_cast<size_t>(i)]) {
                    mg.cableLinked[static_cast<size_t>(i)] = true;
                    mg.cableSelectedTop = -1;
                    audio.PlayCircuitSnap();
                    SpawnMgFx(mg, kPortX[static_cast<size_t>(i)], 112.0f, 2, 0.40f);
                    break;
                }
            }
        }

        // Draw already-linked smooth draped GLM catenary cables
        int linkedCount = 0;
        for (int i = 0; i < mg.cablePairCount; ++i) {
            if (!mg.cableLinked[static_cast<size_t>(i)]) continue;
            ++linkedCount;
            int botSlot = i;
            for (int b = 0; b < mg.cablePairCount; ++b) {
                if (mg.cableBottomOrder[static_cast<size_t>(b)] == i) { botSlot = b; break; }
            }
            const sf::Vector2f p0{boardRect.position.x + kPortX[static_cast<size_t>(i)] * boardScale,
                                  boardRect.position.y + (topY + 12.0f) * boardScale};
            const sf::Vector2f p1{boardRect.position.x + kPortX[static_cast<size_t>(botSlot)] * boardScale,
                                  boardRect.position.y + (botY - 12.0f) * boardScale};
            DrawCatenaryCable(target, p0, p1, 18.0f * boardScale, kCableCols[static_cast<size_t>(i)], 4.5f * boardScale);
        }

        // Draw live drag cable if a top port is selected
        if (!mg.completed && mg.cableSelectedTop >= 0 && mg.cableSelectedTop < mg.cablePairCount) {
            const int ti = mg.cableSelectedTop;
            const sf::Vector2f p0{boardRect.position.x + kPortX[static_cast<size_t>(ti)] * boardScale,
                                  boardRect.position.y + (topY + 12.0f) * boardScale};
            DrawCatenaryCable(target, p0, mouse, 14.0f * boardScale, kCableCols[static_cast<size_t>(ti)], 4.0f * boardScale);
        }

        // Top 1U Switch Ports (colors 0..4)
        for (int i = 0; i < mg.cablePairCount; ++i) {
            const float px = boardRect.position.x + kPortX[static_cast<size_t>(i)] * boardScale;
            const float py = boardRect.position.y + topY * boardScale;
            const sf::FloatRect r{{px - 18.0f * boardScale, py - 18.0f * boardScale},
                                  {36.0f * boardScale, 36.0f * boardScale}};
            const bool linked = mg.cableLinked[static_cast<size_t>(i)];
            const bool sel = (mg.cableSelectedTop == i);
            const bool hov = !mg.completed && !linked && math::RectContains(r, mouse);

            if (hov && ctx.input.mouseLeftReleased) {
                ctx.input.uiConsumedClick = true;
                mg.cableSelectedTop = i;
                audio.PlayClick();
            }
            DrawBoardSprite(target, assets.mgCablePlugs, {{i * 32, 0}, {32, 32}},
                            px, py, 32.0f * boardScale, 32.0f * boardScale);
            if (sel || hov) {
                DrawRectOutline(target, r, 2.5f, sel ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_TAB_CYAN);
            }
            DrawUiText(target, assets, fmt::format("P{}", i + 1), px - 9.0f, py - 28.0f * boardScale, 13.0f,
                       linked ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_PARCHMENT);
        }

        // Bottom Blade Backplane Jacks (shuffled colors)
        for (int b = 0; b < mg.cablePairCount; ++b) {
            const int colorId = mg.cableBottomOrder[static_cast<size_t>(b)];
            const float px = boardRect.position.x + kPortX[static_cast<size_t>(b)] * boardScale;
            const float py = boardRect.position.y + botY * boardScale;
            const sf::FloatRect r{{px - 18.0f * boardScale, py - 18.0f * boardScale},
                                  {36.0f * boardScale, 36.0f * boardScale}};
            const bool linked = mg.cableLinked[static_cast<size_t>(colorId)];
            const bool hov = !mg.completed && !linked && math::RectContains(r, mouse);

            if (hov && ctx.input.mouseLeftReleased && mg.cableSelectedTop >= 0) {
                ctx.input.uiConsumedClick = true;
                if (mg.cableSelectedTop == colorId) {
                    mg.cableLinked[static_cast<size_t>(colorId)] = true;
                    mg.cableSelectedTop = -1;
                    audio.PlayCircuitSnap();
                    SpawnMgFx(mg, kPortX[static_cast<size_t>(b)], botY, 2, 0.40f);
                } else {
                    mg.cableMistakes += 1;
                    mg.cableSelectedTop = -1;
                    audio.PlayAlert();
                    SpawnMgFx(mg, kPortX[static_cast<size_t>(b)], botY, 1, 0.30f);
                }
            }
            DrawBoardSprite(target, assets.mgCablePlugs, {{colorId * 32, 0}, {32, 32}},
                            px, py, 32.0f * boardScale, 32.0f * boardScale);
            if (hov && mg.cableSelectedTop >= 0) {
                DrawRectOutline(target, r, 2.5f, TextureStyleSpec::SCHEM_AMBER);
            }
        }

        linkedCount = 0;
        for (int i = 0; i < mg.cablePairCount; ++i) {
            if (mg.cableLinked[static_cast<size_t>(i)]) ++linkedCount;
        }
        if (linkedCount >= mg.cablePairCount && !mg.completed) {
            const int rank = (mg.cableMistakes == 0 && mg.elapsed <= 12.0f) ? 3
                             : ((mg.cableMistakes <= 1) ? 2 : 1);
            FinalizeCableRouting(ctx, rank, audio);
        }

        const float fy = boardRect.position.y + boardH + 14.0f;
        DrawUiText(target, assets,
                   fmt::format("LINKS ROUTED: {} / {}   |   MISTAKES: {}   |   TIME: {:.1f}s",
                               linkedCount, mg.cablePairCount, mg.cableMistakes, mg.elapsed),
                   boardRect.position.x, fy, 14.5f, TextureStyleSpec::UI_INK);
        DrawHearthProgress(target, assets, {{boardRect.position.x, fy + 24.0f}, {boardW, 18.0f}},
                           static_cast<float>(linkedCount) / static_cast<float>(mg.cablePairCount),
                           TextureStyleSpec::SCHEM_GREEN);
    }

    // =========================================================================
    // 7. HOME STOVE STIR-FRY & BARISTA ESPRESSO PULL (100% TEXTURED)
    // =========================================================================
    else if (mg.kind == MinigameKind::COOK_BREW) {
        DrawBoardSprite(target, assets.mgCookBoard, {{0, 0}, {320, 224}},
                        boardRect.position.x + boardW * 0.5f, boardRect.position.y + boardH * 0.5f,
                        boardW, boardH);

        const bool holdingHeat = !mg.completed &&
                                 ((inBoard && ctx.input.mouseLeftDown) ||
                                  ctx.input.IsKeyDown(sf::Keyboard::Key::Space) ||
                                  ctx.input.IsKeyDown(sf::Keyboard::Key::W));

        const bool inSweet = (mg.cookGauge >= 0.40f && mg.cookGauge <= 0.72f);
        if (!mg.completed) {
            mg.cookTotalTime += dt;
            mg.cookSfxCooldown = std::max(0.0f, mg.cookSfxCooldown - dt);
            const float accel = holdingHeat ? 1.75f : -1.45f;
            mg.cookVel = std::clamp(mg.cookVel + accel * dt, -0.78f, 0.85f);
            mg.cookGauge = std::clamp(mg.cookGauge + mg.cookVel * dt, 0.04f, 0.96f);
            if (mg.cookGauge <= 0.045f || mg.cookGauge >= 0.955f) mg.cookVel *= -0.25f;

            if (inSweet) {
                mg.cookSweetTime += dt;
                mg.cookProgress = std::min(1.0f, mg.cookProgress + 0.25f * dt);
                if (mg.cookSfxCooldown <= 0.0f) {
                    mg.cookSfxCooldown = 0.42f;
                    audio.PlaySizzle();
                    SpawnMgFx(mg, 124.0f + std::sin(mg.elapsed * 9.0f) * 14.0f, 88.0f, 0, 0.36f);
                }
            }
            if (mg.cookProgress >= 1.0f) {
                const float sweetRatio = mg.cookSweetTime / std::max(0.1f, mg.cookTotalTime);
                const int rank = (sweetRatio >= 0.72f) ? 3 : ((sweetRatio >= 0.50f) ? 2 : 1);
                FinalizeCookBrew(ctx, rank, audio);
            }
        }

        // Animated textured Dish / Espresso Portafilter on stove stage
        const float wobble = inSweet ? std::sin(mg.elapsed * 18.0f) * 2.5f : 0.0f;
        const int dishCol = mg.cookIsEspresso ? 2 : ((mg.cookProgress >= 0.65f) ? 1 : 0);
        DrawBoardSprite(target, assets.mgCookSprites, {{dishCol * 48, 0}, {48, 48}},
                        boardRect.position.x + (124.0f + wobble) * boardScale,
                        boardRect.position.y + 114.0f * boardScale,
                        84.0f * boardScale, 84.0f * boardScale);

        // Flame / Steam plume beneath/above dish when heat applied
        if (holdingHeat || inSweet) {
            const float pulseSz = (42.0f + 6.0f * std::sin(mg.elapsed * 22.0f)) * boardScale;
            DrawBoardSprite(target, assets.mgCookSprites, {{3 * 48, 0}, {48, 48}},
                            boardRect.position.x + 124.0f * boardScale,
                            boardRect.position.y + (mg.cookIsEspresso ? 72.0f : 156.0f) * boardScale,
                            pulseSz, pulseSz);
        }

        // Right-side Heat / Pressure Barometer Gauge
        const sf::FloatRect barRect{
            {boardRect.position.x + 252.0f * boardScale, boardRect.position.y + 36.0f * boardScale},
            {26.0f * boardScale, 152.0f * boardScale}
        };
        const float sweetTopY = barRect.position.y + barRect.size.y * (1.0f - 0.72f);
        const float sweetH = barRect.size.y * (0.72f - 0.40f);
        DrawFilledRect(target, {{barRect.position.x + 3.0f, sweetTopY}, {barRect.size.x - 6.0f, sweetH}},
                       {46, 213, 115, 115});
        DrawRectOutline(target, {{barRect.position.x + 2.0f, sweetTopY}, {barRect.size.x - 4.0f, sweetH}},
                        2.0f, TextureStyleSpec::SCHEM_GREEN);

        const float needleY = barRect.position.y + barRect.size.y * (1.0f - mg.cookGauge);
        DrawFilledRect(target, {{barRect.position.x - 6.0f, needleY - 3.0f}, {barRect.size.x + 12.0f, 6.0f}},
                       inSweet ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_AMBER);
        DrawRectOutline(target, {{barRect.position.x - 6.0f, needleY - 3.0f}, {barRect.size.x + 12.0f, 6.0f}},
                        1.5f, TextureStyleSpec::OUTLINE_PLUM);

        const float fy = boardRect.position.y + boardH + 14.0f;
        DrawUiText(target, assets,
                   fmt::format("{} PROGRESS: {:.0f}%   |   ZONE: {}   (Hold Click / Space)",
                               mg.cookIsEspresso ? "BREW" : "SEAR",
                               mg.cookProgress * 100.0f,
                               inSweet ? "PERFECT!" : (mg.cookGauge > 0.72f ? "TOO HOT!" : "WARM UP")),
                   boardRect.position.x, fy, 14.5f,
                   inSweet ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_INK);
        DrawHearthProgress(target, assets, {{boardRect.position.x, fy + 24.0f}, {boardW, 18.0f}},
                           mg.cookProgress,
                           inSweet ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_AMBER_BTN);
    }

    // =========================================================================
    // RENDER TEXTURED FX SPRITE BURSTS OVER BOARD
    // =========================================================================
    for (const auto& f : mg.fx) {
        if (f.life <= 0.0f) continue;
        const float t = 1.0f - (f.life / std::max(0.01f, f.maxLife));
        const float sz = (24.0f + 18.0f * t) * boardScale;
        const uint8_t alpha = static_cast<uint8_t>(std::clamp((1.0f - t) * 255.0f, 0.0f, 255.0f));
        DrawBoardSprite(target, assets.mgFxSprites, {{f.spriteIdx * 32, 0}, {32, 32}},
                        boardRect.position.x + f.x * boardScale,
                        boardRect.position.y + (f.y - t * 14.0f) * boardScale,
                        sz, sz, 0.0f, {255, 255, 255, alpha});
    }

    // =========================================================================
    // COMPLETION RANK BANNER OVERLAY
    // =========================================================================
    if (mg.completed) {
        mg.resultTimer -= dt;
        const sf::FloatRect resBox{{boardRect.position.x + 56.0f, boardRect.position.y + 128.0f},
                                   {boardW - 112.0f, 184.0f}};
        DrawNineSlice(target, assets.uiDialogue, resBox, 14.0f, 14.0f, 14.0f, 14.0f);

        const sf::Color rankCol = (mg.resultRank >= 3) ? TextureStyleSpec::SCHEM_GREEN
                                  : ((mg.resultRank == 2) ? TextureStyleSpec::SCHEM_BLUE : TextureStyleSpec::UI_MAHOGANY);
        // Textured gold star emblems flanking the victory headline
        DrawBoardSprite(target, assets.mgFxSprites, {{64, 0}, {32, 32}},
                        resBox.position.x + 36.0f, resBox.position.y + 42.0f, 38.0f, 38.0f);
        DrawBoardSprite(target, assets.mgFxSprites, {{64, 0}, {32, 32}},
                        resBox.position.x + resBox.size.x - 36.0f, resBox.position.y + 42.0f, 38.0f, 38.0f);

        const float hw = MeasureUiTextW(assets, mg.resultHeadline, 22.0f);
        DrawUiText(target, assets, mg.resultHeadline,
                   resBox.position.x + (resBox.size.x - hw) * 0.5f, resBox.position.y + 28.0f, 22.0f, rankCol);

        const float rw = MeasureUiTextW(assets, mg.resultRewardLine, 15.0f);
        DrawUiText(target, assets, mg.resultRewardLine,
                   resBox.position.x + (resBox.size.x - rw) * 0.5f, resBox.position.y + 72.0f, 15.0f,
                   TextureStyleSpec::UI_INK);

        if (DrawHearthButton(target, ctx, assets,
                             {{resBox.position.x + (resBox.size.x - 210.0f) * 0.5f, resBox.position.y + 118.0f},
                              {210.0f, 44.0f}},
                             "CONTINUE [Space]", true, true) ||
            ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed || mg.resultTimer <= -2.5f) {
            audio.PlayClick();
            CancelActiveMinigame(ctx);
            return;
        }
    }
}

} // namespace yit
