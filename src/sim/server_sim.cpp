#include "sim.hpp"
#include "campaign.hpp"
#include "math_utils.hpp"
#include "progression.hpp"
#include "world.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <cmath>

namespace yit {

namespace {

std::vector<ContractDef> BuildContractCatalog() {
    return {
        {"LOCALBOT",      7.5f,  5, 0.012f,  1000, 18.0f},
        {"CODEPILOT",    14.0f,  6, 0.014f,  2600, 20.0f},
        {"FINANCE_LLM",  24.0f,  8, 0.017f,  5500, 22.0f},
        {"VISION_PRO",   38.0f, 10, 0.021f,  9500, 24.0f},
        {"FRONTIER_AGI", 58.0f, 12, 0.026f, 16000, 25.0f}
    };
}

void SpawnPacket(ServerRackState& srv, PacketKind kind, int routeId, float speed) {
    for (auto& p : srv.packets) {
        if (!p.active) {
            p.active = true;
            p.kind = kind;
            p.routeId = routeId;
            p.progress = 0.0f;
            p.speed = speed;
            return;
        }
    }
}

void ApplyJobSpec(ServerRackState& srv, int jobIdx) {
    const auto& list = GetContracts();
    const int clamped = std::clamp(jobIdx, 0, static_cast<int>(list.size()) - 1);
    const ContractDef& def = list[static_cast<size_t>(clamped)];
    srv.currentJobIndex = clamped;
    srv.jobName = def.name;
    srv.tokensPerReq = def.tokensPerReq;
    srv.billingRatePerTok = def.ratePerToken;
    srv.jobRequestsTarget = static_cast<float>(def.targetRequests);
}

} // namespace

const std::vector<ContractDef>& GetContracts() {
    static const std::vector<ContractDef> kContracts = BuildContractCatalog();
    return kContracts;
}

void InitServerSim(ServerRackState& srv) {
    srv = ServerRackState{};
    srv.uplinkLevel = 1;
    srv.tokenizerLevel = 1;
    srv.batchSlotLevel = 1;
    srv.uplinkMaxReqPerSec = 18.0f;
    srv.tokenizerMaxReqPerSec = 18.0f;
    srv.bufferCapacity = 15.0f;
    srv.bufferTokens = 15.0f;
    srv.bufferRefillRate = 24.0f;
    srv.baseCoreRateTokPerGHz = 11.5f;

    // Strict Starter Hardware: 1 active rack (Cluster C1, 2 Cores); C2 & C3 locked until bought on Admin PC
    srv.clusters[0].id = "C1";
    srv.clusters[0].unlocked = true;
    srv.clusters[0].installedCores = 2;
    srv.clusters[0].hbmLevel = 1;
    srv.clusters[0].hbmMaxTokPerSec = 115.0f;
    srv.clusters[0].clockLevel = 1;
    srv.clusters[0].clockGHz = 2.00f;

    srv.clusters[1].id = "C2";
    srv.clusters[1].unlocked = false;
    srv.clusters[1].installedCores = 0;
    srv.clusters[1].hbmLevel = 1;
    srv.clusters[1].hbmMaxTokPerSec = 115.0f;
    srv.clusters[1].clockLevel = 1;
    srv.clusters[1].clockGHz = 2.00f;

    srv.clusters[2].id = "C3";
    srv.clusters[2].unlocked = false;
    srv.clusters[2].installedCores = 0;
    srv.clusters[2].hbmLevel = 1;
    srv.clusters[2].hbmMaxTokPerSec = 115.0f;
    srv.clusters[2].clockLevel = 1;
    srv.clusters[2].clockGHz = 2.00f;

    srv.psuLevel = 1;
    srv.psuMaxKW = 1.70f;
    srv.coolingFansInstalled = 2;
    srv.burntFans = 0;
    srv.radiatorLevel = 1;
    srv.ambientTempC = 28.0f;
    srv.currentTempC = 43.0f;
    srv.throttleLimitTempC = 83.0f;
    srv.overheatDamageTimer = 0.0f;
    srv.dustLevel = 0.22f; // Light initial dust so Radiator Blowout minigame is playable on Day 1
    srv.spareFuses = 2;
    srv.thermalPasteTubes = 2;
    srv.fiberPatchKits = 2;
    srv.shiftPowerKWhAccum = 0.0f;
    srv.estShiftPowerBill = 0.0;
    srv.totalFinesToday = 0.0;
    srv.totalPowerBillsToday = 0.0;
    srv.contractsCancelled = 0;
    srv.activeShortage = SupplyShortageKind::NONE;
    srv.tomorrowShortage = SupplyShortageKind::NONE;
    srv.unlockedHardwareNoticeMask = 0u;
    srv.fiberCrisisTimer = 250.0f;
    srv.coolTuningBonusTimer = 0.0f;
    srv.hackerBreachActive = false;
    srv.hackerCooldownTimer = 240.0f;
    srv.hackerBreachDuration = 0.0f;
    srv.hackerEarningsCutMult = 0.45f;
    srv.hackerTotalSiphoned = 0.0;
    srv.hackerAttacksDefended = 0;
    srv.helpdeskCooldown = 125.0f;

    ApplyJobSpec(srv, 0);
}

void UpdateServerSim(GameContext& ctx, const AudioBank& audio, float dt) {
    ServerRackState& srv = ctx.server;
    const ContractDef& contract = GetContracts()[static_cast<size_t>(srv.currentJobIndex)];
    const DifficultySpec& diff = GetDifficultySpec(ctx.profile.difficulty);

    if (srv.manualOverclockTimer > 0.0f) {
        srv.manualOverclockTimer = std::max(0.0f, srv.manualOverclockTimer - dt);
    }
    if (srv.coolTuningBonusTimer > 0.0f) {
        srv.coolTuningBonusTimer = std::max(0.0f, srv.coolTuningBonusTimer - dt);
    }
    if (srv.thermalPasteShieldTimer > 0.0f) {
        srv.thermalPasteShieldTimer = std::max(0.0f, srv.thermalPasteShieldTimer - dt);
    }
    if (srv.cableBoostTimer > 0.0f) {
        srv.cableBoostTimer = std::max(0.0f, srv.cableBoostTimer - dt);
    }
    if (srv.luckyClockTimer > 0.0f) {
        srv.luckyClockTimer = std::max(0.0f, srv.luckyClockTimer - dt);
    }
    if (srv.felineWeightBoostTimer > 0.0f) {
        srv.felineWeightBoostTimer = std::max(0.0f, srv.felineWeightBoostTimer - dt);
    }

    // Hardware Courier Delivery Pipeline (Admin PC & Volt & Fin orders arrive at Datacenter Drop Mat!)
    for (auto it = srv.inTransitOrders.begin(); it != srv.inTransitOrders.end();) {
        it->etaSec -= dt;
        if (it->etaSec <= 0.0f) {
            HardwareOrder arrived = *it;
            arrived.etaSec = 0.0f;
            srv.deliveredCrates.push_back(arrived);
            srv.pendingDeliveryCrates = static_cast<int>(srv.deliveredCrates.size());
            it = srv.inTransitOrders.erase(it);

            SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_DATACENTER,
                                   {4.0f * 32.0f, 17.0f * 32.0f},
                                   WorldState::ParticleKind::SPARKLE, 7);
            SpawnFloatingTextPopup(ctx.world, SceneId::INTERIOR_DATACENTER,
                                   {4.0f * 32.0f, 16.0f * 32.0f},
                                   fmt::format("DELIVERED: {}", arrived.label),
                                   TextureStyleSpec::SCHEM_GREEN);
            ctx.world.crateDropBounceTimer = 0.85f;
            audio.PlayDeliveryArrive();
            PushNotification(ctx, "Delivery Arrived!",
                             fmt::format("{} on Datacenter Drop Mat [E]", arrived.label),
                             TextureStyleSpec::SCHEM_GREEN, 1, 5.2f);
        } else {
            ++it;
        }
    }
    srv.pendingDeliveryCrates = static_cast<int>(srv.deliveredCrates.size());

    // Live On-Call City IT Helpdesk Ticket dispatch & countdown (cozy pacing, serious on Senior)
    if (!srv.helpdesk.active) {
        const bool emergencyRescue = (ctx.economy.companyMoney < 30.0 && srv.breakerTripped) ||
                                     (ctx.economy.companyDebt >= 300.0);
        if ((srv.totalRequestsIn >= 520.0f || emergencyRescue) && !srv.hackerBreachActive) {
            if (emergencyRescue && srv.helpdeskCooldown > 24.0f) {
                srv.helpdeskCooldown = 24.0f;
            }
            srv.helpdeskCooldown -= dt * std::max(0.70f, diff.crisisRateMult);
            if (srv.helpdeskCooldown <= 0.0f) {
                TriggerHelpdeskTicket(ctx, -1, audio);
            }
        }
    } else {
        srv.helpdesk.timeLeft = std::max(0.0f, srv.helpdesk.timeLeft - dt);
        if (srv.helpdesk.timeLeft <= 0.0f) {
            srv.helpdesk.active = false;
            srv.helpdeskCooldown = 145.0f;
            PushNotification(ctx, "Ticket Expired", srv.helpdesk.title, TextureStyleSpec::SCHEM_AMBER, 3, 3.6f);
            audio.PlayAlert();
        }
    }

    // Cyber-Intrusion / Hacker Threat System ("Zero-Day Vex") — Act 2 Narrative Escalation
    if (!srv.hackerBreachActive) {
        const bool vexEligible = (ctx.economy.dayNumber >= 2 && srv.totalRequestsIn >= 850.0f) ||
                                 (srv.totalRequestsIn >= 1500.0f);
        if (vexEligible) {
            srv.hackerCooldownTimer -= dt * diff.crisisRateMult;
            if (srv.hackerCooldownTimer <= 0.0f) {
                TriggerHackerBreach(ctx, audio);
            }
        }
    } else {
        srv.hackerBreachDuration += dt;
        // Small steady ransom trickle siphoned from Company Cash while breach persists (floored at $0)
        const double siphon = std::min(ctx.economy.companyMoney,
                                       (1.8 / 60.0) * static_cast<double>(diff.crisisRateMult) * static_cast<double>(dt));
        ctx.economy.companyMoney = std::max(0.0, ctx.economy.companyMoney - siphon);
        srv.hackerTotalSiphoned += siphon;
    }

    // Periodic physical fiber cable nudge (cozy cadence on Junior/Mid, snappier on Senior)
    srv.fiberCrisisTimer -= dt * diff.crisisRateMult;
    if (srv.fiberCrisisTimer <= 0.0f) {
        if (!srv.fiberLoose && srv.uplinkLevel >= 1 && srv.totalRequestsIn > 820.0f) {
            srv.fiberLoose = true;
            PushNotification(ctx, "Fiber Cable Loose", "Re-crimp at Datacenter Patch Panel (-55% Uplink)",
                             TextureStyleSpec::SCHEM_AMBER, 5, 4.8f);
            audio.PlayAlert();
            TriggerTutorial(ctx, TutorialId::FIRST_FIBER_LOOSE, audio);
        }
        srv.fiberCrisisTimer = 240.0f;
    }

    // Staged Vendor Tech Unlock Beats: announce when Fans, HBM Memory, Batch Slots or Clock Tuning arrive!
    if (ctx.appScreen == AppScreen::PLAYING) {
        auto checkUnlockBeat = [&](PendingUpgradeKind k, uint32_t bit, const char* title, const char* msg) {
            if ((srv.unlockedHardwareNoticeMask & bit) == 0u && IsHardwareTechUnlocked(ctx, k, nullptr)) {
                srv.unlockedHardwareNoticeMask |= bit;
                ctx.ui.toastText = fmt::format("NEW HARDWARE AVAILABLE: {} (Open Admin PC!)", title);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
                ctx.ui.toastTimer = 4.8f;
                StoryChatEntry beat;
                beat.badgeTitle = fmt::format("SUPPLIER UNLOCK: {}", title);
                beat.speaker = "Marcus (Volt & Fin)";
                beat.portraitId = 13;
                beat.portraitExpr = 1;
                beat.isAchievement = false;
                beat.durationSec = 16.0f;
                beat.text = msg;
                QueueStoryChat(ctx.progression, beat);
            }
        };
        checkUnlockBeat(PendingUpgradeKind::COOLING_FAN, 1u << 0, "Cooling Fan Banks",
                        "Good news! Our supplier cleared your account for Cooling Fan Banks. You can now order extra fans on the Admin PC to tame heavy loads!");
        checkUnlockBeat(PendingUpgradeKind::HBM, 1u << 1, "HBM Memory Modules",
                        "HBM Memory allocation just opened up! Order HBM Modules on the Admin PC whenever your Compute Cores hit a Memory Bound ceiling.");
        checkUnlockBeat(PendingUpgradeKind::BATCH_SLOTS, 1u << 2, "Batch Queue Arrays",
                        "Larger Batch Queue Arrays are now unlocked! Upgrade Batch Slots on the Admin PC to absorb traffic bursts without dropping requests.");
        checkUnlockBeat(PendingUpgradeKind::CLOCK, 1u << 3, "Core Clock Overclocking",
                        "Precision Clock Oscillators are now approved for your lab! Push Core GHz higher - just watch PSU wattage (~Clk^1.5) and 88C silicon heat!");
    }

    // -------------------------------------------------------------------------
    // STAGE 1: USERS & INGRESS TOKEN BUCKET BUFFER
    // -------------------------------------------------------------------------
    const auto& fc = GetForecastSpec(ctx.campaign.todayForecast);
    const float surgeDemandMult = ctx.campaign.surge.active ? ctx.campaign.surge.demandMult : 1.0f;
    const float endlessDemandScale = 1.0f + static_cast<float>(ctx.campaign.endlessContractCycle) * 0.25f;
    const float wave = 1.0f + 0.11f * std::sin(static_cast<float>(ctx.simTime) * 0.42f)
                            + 0.05f * std::cos(static_cast<float>(ctx.simTime) * 1.15f);
    srv.rawUsersReqPerSec = contract.incomingReqPerSec * wave * fc.demandMult * surgeDemandMult * endlessDemandScale;

    const float fiberMult = srv.fiberLoose ? 0.45f : 1.0f;
    const float effUplink = srv.uplinkMaxReqPerSec * fiberMult;

    float totalQueueFree = 0.0f;
    for (const auto& cl : srv.clusters) {
        if (cl.unlocked) {
            totalQueueFree += std::max(0.0f, cl.queueCapacity - cl.queueTokens);
        }
    }
    const float refillPerSec = std::min(effUplink, srv.bufferRefillRate);
    srv.bufferTokens = std::min(srv.bufferCapacity, srv.bufferTokens + refillPerSec * dt);

    const float demandedReqs = srv.rawUsersReqPerSec * dt;
    const bool downstreamSaturated = (totalQueueFree < 0.5f);
    const bool tokenizerCapped = (demandedReqs > srv.tokenizerMaxReqPerSec * dt + 0.001f);
    srv.tokenizerStalled = downstreamSaturated || srv.breakerTripped || tokenizerCapped;
    float acceptedReqs = 0.0f;
    float droppedReqs = 0.0f;

    if (!downstreamSaturated && !srv.breakerTripped) {
        const float maxAcceptByQueue = totalQueueFree / static_cast<float>(std::max(1, srv.tokensPerReq));
        const float maxAcceptByTokenizer = srv.tokenizerMaxReqPerSec * dt;
        const float capAccept = std::min({srv.bufferTokens, maxAcceptByQueue, maxAcceptByTokenizer});
        acceptedReqs = std::min(demandedReqs, capAccept);
        srv.bufferTokens -= acceptedReqs;
        droppedReqs = std::max(0.0f, demandedReqs - acceptedReqs);
    } else {
        // Downstream queues are saturated or Main Breaker is tripped: all arriving requests are turned away.
        droppedReqs = demandedReqs;
    }

    if (srv.cableBoostTimer > 0.0f) {
        droppedReqs *= 0.65f; // Clean Cat8/SFP+ patch bay routing slashes packet drops -35%!
    }
    if (HasArchitectureMod(ctx, ArchitectureModId::ZERO_COPY_RDMA)) {
        droppedReqs *= 0.60f; // Zero-Copy RDMA Bus slashes ingress drops -40%!
    }

    srv.acceptedReqPerSec = (dt > 0.0f) ? (acceptedReqs / dt) : 0.0f;
    srv.turnedAwayReqPerSec = (dt > 0.0f) ? (droppedReqs / dt) : 0.0f;
    srv.totalRequestsIn += acceptedReqs;
    srv.totalDropsAccum += droppedReqs;

    // -------------------------------------------------------------------------
    // STAGE 2: TOKENIZER (1 REQ -> N TOK) & DISPATCH TO BATCH QUEUES
    // -------------------------------------------------------------------------
    const float generatedToks = acceptedReqs * static_cast<float>(srv.tokensPerReq);
    srv.tokenizerOutTokPerSec = (dt > 0.0f) ? (generatedToks / dt) : 0.0f;

    std::array<float, 3> toksFedToCluster{};
    if (generatedToks > 0.0f && totalQueueFree > 0.001f) {
        for (int i = 0; i < 3; ++i) {
            auto& cl = srv.clusters[static_cast<size_t>(i)];
            if (!cl.unlocked) continue;
            const float freeSlots = std::max(0.0f, cl.queueCapacity - cl.queueTokens);
            const float share = generatedToks * (freeSlots / totalQueueFree);
            const float added = std::min(freeSlots, share);
            cl.queueTokens += added;
            toksFedToCluster[static_cast<size_t>(i)] = (dt > 0.0f) ? (added / dt) : 0.0f;
        }
    }

    // -------------------------------------------------------------------------
    // STAGES 3, 4 & 5 PRE-PASS: PSU LOAD COMPUTATION (~ Clock^1.5)
    // -------------------------------------------------------------------------
    const int activeFans = std::max(1, srv.coolingFansInstalled - srv.burntFans);
    float totalLoadKW = 0.16f + static_cast<float>(activeFans) * 0.024f;
    for (const auto& cl : srv.clusters) {
        if (!cl.unlocked) continue;
        const int workCores = std::max(0, cl.installedCores - cl.damagedCores);
        const float busyFactor = (cl.queueTokens > 0.2f && workCores > 0) ? 1.0f : 0.35f;
        const float ocWattMult = (srv.manualOverclockTimer > 0.0f) ? 1.28f : 1.0f;
        const float clockScale = std::pow(cl.clockGHz / 2.0f, 1.5f);
        totalLoadKW += 0.07f + static_cast<float>(workCores) * 0.072f * clockScale * busyFactor * ocWattMult;
    }

    // Weather-coupled Grid Storm PSU surge & Lean Tensor Kernel mod
    if (ctx.world.weather == WorldState::WeatherKind::GRID_STORM && ctx.world.lightningFlash > 0.65f) {
        totalLoadKW += 0.16f;
    }
    if (HasArchitectureMod(ctx, ArchitectureModId::LEAN_KERNEL)) {
        totalLoadKW *= 0.78f; // Lean Tensor Kernel cuts PSU draw -22%!
    }

    srv.psuUsedKW = srv.breakerTripped ? 0.0f : totalLoadKW;
    if (!srv.breakerTripped && srv.psuUsedKW > srv.psuMaxKW * 1.18f) {
        if (HasArchitectureMod(ctx, ArchitectureModId::CAPACITOR_BANK) && !ctx.campaign.capacitorUsedToday) {
            ctx.campaign.capacitorUsedToday = true;
            ctx.campaign.overdriveTimer = std::max(ctx.campaign.overdriveTimer, 12.0f);
            srv.powerThrottleMult = 1.0f;
            audio.PlayFlowChime(5);
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                                   WorldState::ParticleKind::SPARKLE, 6);
            SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 54.0f},
                                   "CAPACITOR SAVED BREAKER! +12s OVERDRIVE!", TextureStyleSpec::SCHEM_GREEN);
            ctx.ui.toastText = "SUPER-CAPACITOR BANK absorbed a Breaker Trip -> +12s OVERDRIVE Surge!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 4.2f;
        } else {
            srv.breakerTripped = true;
            srv.powerThrottleMult = 0.0f;
            ctx.ui.toastText = "MAIN BREAKER TRIPPED! PSU overloaded - flip Breaker Panel in Server Office!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
            ctx.ui.toastTimer = 5.0f;
            audio.PlayBreaker();
        }
    } else if (srv.breakerTripped) {
        srv.powerThrottleMult = 0.0f;
    } else if (srv.psuUsedKW > srv.psuMaxKW) {
        srv.powerThrottleMult = std::clamp(srv.psuMaxKW / srv.psuUsedKW, 0.35f, 1.0f);
    } else {
        srv.powerThrottleMult = 1.0f;
    }

    // -------------------------------------------------------------------------
    // STAGE 6: THERMAL PHYSICS (83C THROTTLE), WEATHER, PASTE SHIELD & DUST
    // -------------------------------------------------------------------------
    float targetAmbient = 28.0f + fc.ambientOffsetC;
    if (ctx.world.weather == WorldState::WeatherKind::RAIN) targetAmbient = 24.0f;
    else if (ctx.world.weather == WorldState::WeatherKind::HEATWAVE) targetAmbient = 33.0f;
    else if (ctx.world.weather == WorldState::WeatherKind::GRID_STORM) targetAmbient = 25.0f;
    if (GetNpcHeartLevel(ctx, NpcBondId::BIT_CAT) >= 4) {
        targetAmbient -= 2.0f; // Bit Lv4 Cozy Airflow perk!
    }
    srv.ambientTempC = math::Lerp(srv.ambientTempC, targetAmbient, std::min(1.0f, dt * 0.6f));

    const float coolBonusMult = (srv.coolTuningBonusTimer > 0.0f) ? 0.88f : 1.0f;
    const float pasteShieldMult = (srv.thermalPasteShieldTimer > 0.0f) ? 0.78f : 1.0f;
    const float heatInput = srv.breakerTripped ? 0.0f : (srv.psuUsedKW * 22.8f * diff.heatMult * coolBonusMult * pasteShieldMult);
    const float dustEfficiency = std::max(0.42f, 1.0f - srv.dustLevel * 0.58f);
    const float coolingPower = (static_cast<float>(activeFans) * 3.7f
                                + static_cast<float>(srv.radiatorLevel) * 6.5f) * dustEfficiency;
    const float bitLoafHeat = (ctx.world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK) ? 5.0f : 0.0f;
    const float targetTemp = srv.ambientTempC + (heatInput / std::max(2.0f, coolingPower)) * 22.0f + bitLoafHeat;
    srv.currentTempC = math::Lerp(srv.currentTempC, targetTemp, std::min(1.0f, dt * 0.50f));

    if (srv.currentTempC > srv.throttleLimitTempC) {
        srv.thermalThrottleMult = std::max(0.32f, 1.0f - (srv.currentTempC - srv.throttleLimitTempC) * 0.055f);
    } else {
        srv.thermalThrottleMult = 1.0f;
    }

    // Thermal Silicon Burnout (> 88C sustained for 13s scorches a Core or Cooling Fan!)
    if (!srv.breakerTripped && srv.currentTempC >= 88.0f) {
        srv.overheatDamageTimer += dt;
        if (srv.overheatDamageTimer >= 13.0f) {
            srv.overheatDamageTimer = 0.0f;
            bool damagedCore = false;
            bool burntFan = false;
            const double repCost = GetHardwareRepairCost(ctx);
            for (auto& cl : srv.clusters) {
                if (cl.unlocked && (cl.installedCores - cl.damagedCores) > 1) {
                    cl.damagedCores += 1;
                    damagedCore = true;
                    ctx.ui.toastText = fmt::format("SILICON BURNOUT (>88C)! Core damaged on {} - Repair at Workbench (${:.0f} Corp + 1 Paste)!", cl.id, repCost);
                    break;
                }
            }
            if (!damagedCore && (srv.coolingFansInstalled - srv.burntFans) > 1) {
                srv.burntFans += 1;
                burntFan = true;
                ctx.ui.toastText = fmt::format("THERMAL SEIZURE (>88C)! Cooling Fan burnt out - Repair at Workbench (${:.0f} Corp + 1 Paste)!", repCost);
            }
            if (!damagedCore && !burntFan) {
                ctx.ui.toastText = "CRITICAL THERMAL OVERLOAD (>88C)! Clean Radiator or Repaste GPU immediately!";
            }
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
            ctx.ui.toastTimer = 5.2f;
            ctx.world.cameraShake = std::max(ctx.world.cameraShake, 8.0f);
            audio.PlayBreaker();
        }
    } else if (srv.currentTempC < 85.0f && srv.overheatDamageTimer > 0.0f) {
        srv.overheatDamageTimer = std::max(0.0f, srv.overheatDamageTimer - dt * 1.4f);
    }

    // Track Shift Electricity Utility Consumption (billed at end of each 90s shift!)
    srv.shiftPowerKWhAccum += srv.psuUsedKW * dt;
    const float elapsedShift = std::max(1.0f, ctx.economy.shiftTimer);
    const float avgShiftKW = srv.shiftPowerKWhAccum / elapsedShift;
    const double leaseCost = static_cast<double>(std::max(0, ctx.world.datacenterRoomTier - 1)) * 14.0;
    srv.estShiftPowerBill = std::round((static_cast<double>(avgShiftKW) * 5.5 + leaseCost) * static_cast<double>(diff.powerBillMult));

    if (!srv.breakerTripped) {
        float dustMult = 1.0f;
        if (HasArchitectureMod(ctx, ArchitectureModId::AUTO_BLOWER_DRONE)) dustMult *= 0.50f;
        if (GetNpcHeartLevel(ctx, NpcBondId::MR_HALE) >= 4) dustMult *= 0.75f;
        srv.dustLevel = std::min(1.0f, srv.dustLevel + 0.00125f * diff.crisisRateMult * dustMult * dt);
    }

    srv.fanRpmRatio = srv.breakerTripped
                      ? 0.0f
                      : std::clamp(0.35f + (srv.currentTempC - srv.ambientTempC) / 62.0f, 0.35f, 1.0f);
    ctx.world.fanRotationDeg = std::fmod(ctx.world.fanRotationDeg + 380.0f * srv.fanRpmRatio * dt, 360.0f);

    // -------------------------------------------------------------------------
    // STAGES 3, 4 & 7: CLUSTER EXECUTION & OUTPUT BILLING ($/TOK)
    // -------------------------------------------------------------------------
    const float ocSpeedMult = (srv.manualOverclockTimer > 0.0f) ? 1.25f : 1.0f;
    const float cableMult = (srv.cableBoostTimer > 0.0f) ? 1.18f : 1.0f;
    const float luckyMult = (srv.luckyClockTimer > 0.0f) ? 1.08f : 1.0f;
    const float cryoMult = (HasArchitectureMod(ctx, ArchitectureModId::CRYO_LOOP_OVERCLOCK) && srv.currentTempC < 68.0f)
                         ? 1.28f : 1.0f;
    const float overdriveClkMult = (ctx.campaign.overdriveTimer > 0.0f) ? 1.30f : 1.0f;
    const float rdmaHbmMult = HasArchitectureMod(ctx, ArchitectureModId::ZERO_COPY_RDMA) ? 1.30f : 1.0f;
    const float combinedThrottle = srv.breakerTripped
                                   ? 0.0f
                                   : (srv.powerThrottleMult * srv.thermalThrottleMult * ocSpeedMult *
                                      cableMult * luckyMult * cryoMult * overdriveClkMult);
    float totalOutTok = 0.0f;

    for (int i = 0; i < 3; ++i) {
        ComputeClusterState& cl = srv.clusters[static_cast<size_t>(i)];
        if (!cl.unlocked) {
            cl.rawCoreTokPerSec = 0.0f;
            cl.effectiveCapTokPerSec = 0.0f;
            cl.activeOutputTokPerSec = 0.0f;
            cl.queueFull = false;
            cl.bottleneck = BottleneckState::BALANCED;
            continue;
        }

        const int workCores = std::max(0, cl.installedCores - cl.damagedCores);
        cl.rawCoreTokPerSec = static_cast<float>(workCores) * srv.baseCoreRateTokPerGHz * cl.clockGHz;
        const float effHbm = cl.hbmMaxTokPerSec * rdmaHbmMult;
        const float ceiling = std::min(cl.rawCoreTokPerSec, effHbm);
        cl.effectiveCapTokPerSec = ceiling * combinedThrottle;

        const float consumed = std::min(cl.queueTokens, cl.effectiveCapTokPerSec * dt);
        cl.queueTokens = std::max(0.0f, cl.queueTokens - consumed);
        cl.activeOutputTokPerSec = (dt > 0.0f) ? (consumed / dt) : 0.0f;
        cl.queueFull = (cl.queueTokens >= cl.queueCapacity - 0.6f);
        totalOutTok += cl.activeOutputTokPerSec;

        if (srv.breakerTripped) {
            cl.bottleneck = BottleneckState::BREAKER_TRIPPED;
        } else if (srv.thermalThrottleMult < 0.99f) {
            cl.bottleneck = BottleneckState::THERMAL_THROTTLED;
        } else if (srv.powerThrottleMult < 0.99f) {
            cl.bottleneck = BottleneckState::POWER_THROTTLED;
        } else if (effHbm < cl.rawCoreTokPerSec * 0.97f) {
            cl.bottleneck = BottleneckState::MEMORY_BOUND;
        } else if (cl.queueFull) {
            cl.bottleneck = BottleneckState::COMPUTE_BOUND;
        } else {
            cl.bottleneck = BottleneckState::BALANCED;
        }
    }

    const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))];
    const float breachMult = srv.hackerBreachActive ? srv.hackerEarningsCutMult : 1.0f;
    const float surgeBillMult = ctx.campaign.surge.active ? ctx.campaign.surge.billingMult : 1.0f;
    const float overdriveBillMult = (ctx.campaign.overdriveTimer > 0.0f) ? 1.50f : 1.0f;
    const float thermalSurfMult = (HasArchitectureMod(ctx, ArchitectureModId::THERMAL_SURFING) &&
                                   srv.currentTempC >= 72.0f && srv.currentTempC < srv.throttleLimitTempC)
                                ? 1.35f : 1.0f;
    const float caffeineBillMult = (HasArchitectureMod(ctx, ArchitectureModId::CAFFEINE_OVERCLOCK) &&
                                    ctx.tech.coffeeBoostTimer > 0.0f) ? 1.20f : 1.0f;
    const float haleRefMult = (GetNpcHeartLevel(ctx, NpcBondId::MR_HALE) >= 3) ? 1.10f : 1.0f;
    const float bitFameMult = (GetNpcHeartLevel(ctx, NpcBondId::BIT_CAT) >= 5) ? 1.06f : 1.0f;
    const float felineWeightMult = (srv.felineWeightBoostTimer > 0.0f) ? 1.10f : 1.0f;
    const float bossRushMult = (ctx.economy.bossRushBillingTimer > 0.0f) ? 1.25f : 1.0f;
    const float spouseBillMult = (ctx.economy.homeHarmonyTimer > 0.0f)
                               ? GetSpouseArchetype(ctx.profile.spouseId).billingBonusMult
                               : 1.0f;
    const float endlessPayMult = 1.0f + static_cast<float>(ctx.campaign.endlessContractCycle) * 0.25f;

    srv.outputTokPerSec = totalOutTok;
    srv.incomePerSec = srv.outputTokPerSec * srv.billingRatePerTok * arch.billingMult * diff.billingMult *
                       breachMult * fc.billingMult * surgeBillMult * overdriveBillMult *
                       thermalSurfMult * caffeineBillMult * haleRefMult * bitFameMult *
                       felineWeightMult * bossRushMult * spouseBillMult * endlessPayMult;
    srv.incomePerMin = srv.incomePerSec * 60.0f;

    // Credit server revenue strictly to COMPANY MONEY & track gross shift revenue for balanced payroll
    const double earnedThisStep = static_cast<double>(srv.incomePerSec * dt);
    ctx.economy.companyMoney += earnedThisStep;
    ctx.economy.shiftRevenueAccum += earnedThisStep;

    // REAL FINANCIAL PENALTIES: Live SLA Breach Fines during Breaker Trips or Heavy Packet Drops
    double liveFinePerSec = 0.0;
    if (srv.breakerTripped) {
        liveFinePerSec += (0.35 + static_cast<double>(srv.currentJobIndex) * 0.22) * static_cast<double>(diff.penaltyMult);
    }
    if (srv.turnedAwayReqPerSec > 3.5f) {
        liveFinePerSec += static_cast<double>(srv.turnedAwayReqPerSec - 3.0f) * 0.05 * static_cast<double>(diff.penaltyMult);
    }
    if (liveFinePerSec > 0.0001) {
        ChargeCompanyPenaltyOrBill(ctx, liveFinePerSec * static_cast<double>(dt), false);
    }

    // REAL CLIENT CANCELLATION: Letting SLA crash below 40% terminates the contract with a Breach Penalty!
    if (ctx.campaign.contractSla01 < 0.40f && srv.jobRequestsCompleted > 20.0f) {
        const double cancelFine = std::round((75.0 + static_cast<double>(srv.currentJobIndex) * 45.0) *
                                             static_cast<double>(diff.penaltyMult));
        const std::string lostName = srv.jobName;
        ChargeCompanyPenaltyOrBill(ctx, cancelFine, false);
        srv.contractsCancelled += 1;
        srv.jobRequestsCompleted = 0.0f;
        ctx.campaign.contractSla01 = 1.0f;
        ctx.campaign.reputationStars = std::max(0, ctx.campaign.reputationStars - 1);
        AddNpcBondXp(ctx, NpcBondId::MR_HALE, -25, audio, true);
        if (srv.currentJobIndex > 0) {
            ApplyJobSpec(srv, srv.currentJobIndex - 1);
        }
        audio.PlayHackerAlert();
        ctx.world.cameraShake = std::max(ctx.world.cameraShake, 7.0f);
        ctx.ui.toastText = fmt::format("CONTRACT CANCELLED ({} SLA < 40%)! -${:.0f} Corp Breach Fine & -1 Rep Star!",
                                       lostName, cancelFine);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 5.4f;

        StoryChatEntry scold;
        scold.badgeTitle = "SLA BREACH TERMINATION";
        scold.speaker = "Mr. Hale (CTO)";
        scold.portraitId = 10;
        scold.portraitExpr = 2;
        scold.isAchievement = false;
        scold.durationSec = 7.5f;
        scold.text = fmt::format("{} pulled their contract after our SLA collapsed below 40%! Fix bottlenecks, keep fuses stocked, and rebuild trust!", lostName);
        QueueStoryChat(ctx.progression, scold);
    }

    // Speculative Decoding Mod: 18% Golden Token Crit (2.5x $/TOK burst every second!)
    if (HasArchitectureMod(ctx, ArchitectureModId::SPECULATIVE_DECODING) && srv.incomePerSec > 0.05f) {
        ctx.campaign.critRollAccum += dt;
        if (ctx.campaign.critRollAccum >= 1.0f) {
            ctx.campaign.critRollAccum -= 1.0f;
            const int roll = static_cast<int>(ctx.simTime * 37.0 + srv.totalRequestsIn * 3.0) % 100;
            if (roll < 18) {
                const double critBonus = static_cast<double>(srv.incomePerSec * 1.5f);
                ctx.economy.companyMoney += critBonus;
                ctx.economy.shiftRevenueAccum += critBonus;
                ctx.campaign.critFlashTimer = 0.70f;
                audio.PlayGoldenCrit();
                if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) {
                    SpawnFloatingTextPopup(ctx.world, SceneId::INTERIOR_DATACENTER,
                                           {ctx.tech.pos.x, ctx.tech.pos.y - 48.0f},
                                           fmt::format("GOLDEN TOK +${:.1f}C!", critBonus),
                                           TextureStyleSpec::SCHEM_AMBER);
                }
            }
        }
    }

    // Advance contract JOB counter with Live SLA Gold Jackpot & Endless Scaling!
    const float reqProcessed = srv.outputTokPerSec / static_cast<float>(std::max(1, srv.tokensPerReq));
    srv.jobRequestsCompleted += reqProcessed * dt;
    if (srv.jobRequestsCompleted >= srv.jobRequestsTarget) {
        srv.jobRequestsCompleted = 0.0f;
        const bool goldSla = (ctx.campaign.contractSla01 >= 0.92f);
        const double slaMult = goldSla ? 1.50 : 1.0;
        const double arbMult = HasArchitectureMod(ctx, ArchitectureModId::BATCH_ARBITRAGE) ? 2.0 : 1.0;
        const double corpBase = 110.0 + static_cast<double>(srv.currentJobIndex) * 55.0
                              + static_cast<double>(ctx.campaign.endlessContractCycle) * 120.0;
        const double persBase = static_cast<double>(contract.completionBonusPersonal)
                              * (1.0 + static_cast<double>(srv.currentJobIndex) * 0.35);
        const double bonusCompany = std::round(corpBase * slaMult * arbMult);
        const double bonusPersonal = std::round(persBase * slaMult * arbMult);
        ctx.economy.personalMoney += bonusPersonal;
        ctx.economy.companyMoney += bonusCompany;

        ctx.campaign.today.contractsFinished += 1;
        if (goldSla) {
            ctx.campaign.goldSlaContracts += 1;
            audio.PlayStampThump();
        }
        ctx.campaign.contractSla01 = 1.0f;
        AddNpcBondXp(ctx, NpcBondId::MR_HALE, goldSla ? 35 : 18, audio);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 12, audio, true);

        const int nextIdx = (srv.currentJobIndex + 1) % static_cast<int>(GetContracts().size());
        std::string nextLockReason;
        const bool canAdvance = (nextIdx == 0) || CanSelectContract(ctx, nextIdx, &nextLockReason);
        if (canAdvance) {
            if (nextIdx == 0) {
                ctx.campaign.endlessContractCycle += 1;
            }
            ApplyJobSpec(srv, nextIdx);
            ctx.ui.toastText = fmt::format("{}CONTRACT COMPLETE! +${:.0f} Corp & +${:.0f} Pers -> Next: {}",
                                           goldSla ? "GOLD SLA (1.5x)! " : "",
                                           bonusCompany, bonusPersonal, srv.jobName);
        } else {
            // Stay on current contract until prerequisites for the next tier are satisfied
            ctx.ui.toastText = fmt::format("{}CONTRACT COMPLETE! +${:.0f} Corp & +${:.0f} Pers (Next locked: {})",
                                           goldSla ? "GOLD SLA (1.5x)! " : "",
                                           bonusCompany, bonusPersonal, nextLockReason);
        }
        audio.PlayCoin();
        ctx.ui.toastColor = goldSla ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 4.8f;
        NotifyContractCompleted(ctx, audio);
    }

    // Live system benchmark score
    float capSum = 0.0f;
    for (const auto& cl : srv.clusters) {
        if (cl.unlocked) capSum += cl.effectiveCapTokPerSec;
    }
    srv.benchmarkScore = static_cast<int>(std::round(capSum * 2.4f + effUplink * 3.0f));

    // -------------------------------------------------------------------------
    // SYNCHRONIZED BUS TELEMETRY PACKETS (matched to live flow rates)
    // -------------------------------------------------------------------------
    if (srv.acceptedReqPerSec > 0.2f) {
        srv.spawnAccumReq += std::min(5.0f, srv.acceptedReqPerSec * 0.22f) * dt;
        if (srv.spawnAccumReq >= 1.0f) {
            srv.spawnAccumReq -= 1.0f;
            SpawnPacket(srv, PacketKind::REQ_BLUE, 0, 1.35f);
        }
    }

    for (int i = 0; i < 3; ++i) {
        if (toksFedToCluster[static_cast<size_t>(i)] > 0.5f) {
            srv.spawnAccumTok[static_cast<size_t>(i)] += std::min(4.5f, toksFedToCluster[static_cast<size_t>(i)] * 0.045f) * dt;
            if (srv.spawnAccumTok[static_cast<size_t>(i)] >= 1.0f) {
                srv.spawnAccumTok[static_cast<size_t>(i)] -= 1.0f;
                SpawnPacket(srv, PacketKind::TOK_YELLOW, 1 + i, 1.25f);
            }
        }
        const float outTok = srv.clusters[static_cast<size_t>(i)].activeOutputTokPerSec;
        if (outTok > 0.5f) {
            srv.spawnAccumOut[static_cast<size_t>(i)] += std::min(4.5f, outTok * 0.045f) * dt;
            if (srv.spawnAccumOut[static_cast<size_t>(i)] >= 1.0f) {
                srv.spawnAccumOut[static_cast<size_t>(i)] -= 1.0f;
                SpawnPacket(srv, PacketKind::OUT_GREEN, 4 + i, 1.45f);
            }
        }
    }

    for (auto& p : srv.packets) {
        if (!p.active) continue;
        p.progress += p.speed * dt;
        if (p.progress >= 1.0f) {
            p.active = false;
        }
    }
}

// ============================================================================
// COST FORMULAS & COMPANY-MONEY UPGRADES
// ============================================================================
float GetUplinkUpgradeCost(int level)      { return std::round(80.0f  * std::pow(1.40f, static_cast<float>(std::max(0, level - 1)))); }
float GetTokenizerUpgradeCost(int level)   { return std::round(75.0f  * std::pow(1.38f, static_cast<float>(std::max(0, level - 1)))); }
float GetBatchSlotsUpgradeCost(int level)  { return std::round(85.0f  * std::pow(1.45f, static_cast<float>(std::max(0, level - 1)))); }
float GetCoreUpgradeCost(int installed)    { return std::round(65.0f  * std::pow(1.24f, static_cast<float>(std::max(0, installed)))); }
float GetClusterUnlockCost(int clusterIdx) { return (clusterIdx == 1) ? 290.0f : (clusterIdx == 2 ? 680.0f : 0.0f); }
float GetHbmUpgradeCost(int hbmLevel)      { return std::round(95.0f  * std::pow(1.36f, static_cast<float>(std::max(0, hbmLevel - 1)))); }
float GetClockUpgradeCost(int clockLevel)  { return std::round(90.0f  * std::pow(1.34f, static_cast<float>(std::max(0, clockLevel - 1)))); }
float GetPsuUpgradeCost(int psuLevel)      { return std::round(110.0f * std::pow(1.42f, static_cast<float>(std::max(0, psuLevel - 1)))); }
float GetFanUpgradeCost(int fansInstalled) { return std::round(55.0f  * std::pow(1.28f, static_cast<float>(std::max(0, fansInstalled - 2)))); }
float GetRoomTierCost(int currentTier)     { return (currentTier == 1) ? 390.0f : ((currentTier == 2) ? 950.0f : 1950.0f); }

namespace {

bool SpendCompany(GameContext& ctx, float cost, const AudioBank& audio) {
    if (ctx.economy.companyMoney + 0.001 < static_cast<double>(cost)) {
        ctx.ui.toastText = fmt::format("Insufficient Company Money! Need ${:.0f} Corp.", cost);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.4f;
        audio.PlayAlert();
        return false;
    }
    ctx.economy.companyMoney -= static_cast<double>(cost);
    audio.PlayCoin();
    return true;
}

} // namespace

bool BuyUplinkUpgrade(GameContext& ctx, const AudioBank& audio) {
    const float cost = GetEffectiveUpgradeCost(GetUplinkUpgradeCost(ctx.server.uplinkLevel), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    ctx.server.uplinkLevel += 1;
    ctx.server.uplinkMaxReqPerSec += 14.0f;
    ctx.server.bufferCapacity += 5.0f;
    ctx.server.bufferRefillRate += 14.0f;
    ctx.ui.toastText = fmt::format("Upgraded Fiber Uplink to Lv{} ({:.0f} REQ/s)!",
                                   ctx.server.uplinkLevel, ctx.server.uplinkMaxReqPerSec);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 2.6f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyTokenizerUpgrade(GameContext& ctx, const AudioBank& audio) {
    if (ctx.server.tokenizerLevel >= 6) {
        audio.PlayAlert();
        return false;
    }
    const float cost = GetEffectiveUpgradeCost(GetTokenizerUpgradeCost(ctx.server.tokenizerLevel), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    ctx.server.tokenizerLevel += 1;
    ctx.server.tokenizerMaxReqPerSec += 18.0f;
    ctx.ui.toastText = fmt::format("Upgraded Tokenizer Engine to Lv{} ({:.0f} REQ/s)!",
                                   ctx.server.tokenizerLevel, ctx.server.tokenizerMaxReqPerSec);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
    ctx.ui.toastTimer = 2.6f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyBatchSlotsUpgrade(GameContext& ctx, const AudioBank& audio) {
    if (ctx.server.batchSlotLevel >= 4) {
        audio.PlayAlert();
        return false;
    }
    const float cost = GetEffectiveUpgradeCost(GetBatchSlotsUpgradeCost(ctx.server.batchSlotLevel), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    ctx.server.batchSlotLevel += 1;
    static constexpr float kBatchCaps[4] = {24.0f, 36.0f, 48.0f, 64.0f};
    const float nextCap = kBatchCaps[std::clamp(ctx.server.batchSlotLevel - 1, 0, 3)];
    for (auto& cl : ctx.server.clusters) {
        cl.queueCapacity = nextCap;
    }
    ctx.ui.toastText = fmt::format("Expanded Batch Queue Array to Lv{} ({:.0f} TOK slots/cluster)!",
                                   ctx.server.batchSlotLevel, nextCap);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
    ctx.ui.toastTimer = 2.6f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool UnlockCluster(GameContext& ctx, int clusterIdx, const AudioBank& audio) {
    if (clusterIdx < 0 || clusterIdx >= 3) return false;
    auto& cl = ctx.server.clusters[static_cast<size_t>(clusterIdx)];
    if (cl.unlocked) return false;
    const float cost = GetEffectiveUpgradeCost(GetClusterUnlockCost(clusterIdx), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    cl.unlocked = true;
    cl.installedCores = 2;
    RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
    ctx.ui.toastText = fmt::format("Commissioned Rack Cluster {} with 2 Starter Cores!", cl.id);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.0f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyClusterCore(GameContext& ctx, int clusterIdx, const AudioBank& audio) {
    if (clusterIdx < 0 || clusterIdx >= 3) return false;
    auto& cl = ctx.server.clusters[static_cast<size_t>(clusterIdx)];
    if (!cl.unlocked) return UnlockCluster(ctx, clusterIdx, audio);
    if (cl.installedCores >= cl.maxCores) {
        audio.PlayAlert();
        return false;
    }
    const float cost = GetEffectiveUpgradeCost(GetCoreUpgradeCost(cl.installedCores), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    cl.installedCores += 1;
    if (cl.installedCores == 6) {
        RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
    }
    ctx.ui.toastText = fmt::format("Installed Core #{} in Cluster {}!", cl.installedCores, cl.id);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 2.4f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyHbmUpgrade(GameContext& ctx, int clusterIdx, const AudioBank& audio) {
    if (clusterIdx < 0 || clusterIdx >= 3) return false;
    auto& cl = ctx.server.clusters[static_cast<size_t>(clusterIdx)];
    if (!cl.unlocked) { audio.PlayAlert(); return false; }
    const float cost = GetEffectiveUpgradeCost(GetHbmUpgradeCost(cl.hbmLevel), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    cl.hbmLevel += 1;
    cl.hbmMaxTokPerSec += 88.0f;
    ctx.ui.toastText = fmt::format("{} HBM Bandwidth -> {:.0f} TOK/s!", cl.id, cl.hbmMaxTokPerSec);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_VIOLET;
    ctx.ui.toastTimer = 2.4f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyClockUpgrade(GameContext& ctx, int clusterIdx, const AudioBank& audio) {
    if (clusterIdx < 0 || clusterIdx >= 3) return false;
    auto& cl = ctx.server.clusters[static_cast<size_t>(clusterIdx)];
    if (!cl.unlocked) { audio.PlayAlert(); return false; }
    const float cost = GetEffectiveUpgradeCost(GetClockUpgradeCost(cl.clockLevel), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    cl.clockLevel += 1;
    cl.clockGHz += 0.35f;
    ctx.ui.toastText = fmt::format("{} Clock Boosted -> {:.2f} GHz (Watch PSU Load)!", cl.id, cl.clockGHz);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
    ctx.ui.toastTimer = 2.6f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyPsuUpgrade(GameContext& ctx, const AudioBank& audio) {
    if (ctx.server.psuLevel >= 8) { audio.PlayAlert(); return false; }
    const float cost = GetEffectiveUpgradeCost(GetPsuUpgradeCost(ctx.server.psuLevel), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    ctx.server.psuLevel += 1;
    ctx.server.psuMaxKW += 1.25f;
    ctx.server.breakerTripped = false;
    ctx.ui.toastText = fmt::format("Installed PSU Module #{} -> {:.2f} kW Capacity!",
                                   ctx.server.psuLevel, ctx.server.psuMaxKW);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 2.6f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyCoolingFan(GameContext& ctx, const AudioBank& audio) {
    if (ctx.server.coolingFansInstalled >= 8) {
        const float cost = GetEffectiveUpgradeCost(GetFanUpgradeCost(ctx.server.coolingFansInstalled + ctx.server.radiatorLevel), ctx.profile.difficulty);
        if (!SpendCompany(ctx, cost, audio)) return false;
        ctx.server.radiatorLevel += 1;
        ctx.ui.toastText = fmt::format("Upgraded Liquid Radiator Coil to Lv{}!", ctx.server.radiatorLevel);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 2.5f;
        NotifyUpgradeBought(ctx, audio);
        return true;
    }
    const float cost = GetEffectiveUpgradeCost(GetFanUpgradeCost(ctx.server.coolingFansInstalled), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    ctx.server.coolingFansInstalled += 1;
    ctx.ui.toastText = fmt::format("Mounted High-CFM Fan ({}/8 Bank)!", ctx.server.coolingFansInstalled);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 2.5f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool BuyRoomTierUpgrade(GameContext& ctx, const AudioBank& audio) {
    if (ctx.world.datacenterRoomTier >= 4) {
        audio.PlayAlert();
        return false;
    }
    const float cost = GetEffectiveUpgradeCost(GetRoomTierCost(ctx.world.datacenterRoomTier), ctx.profile.difficulty);
    if (!SpendCompany(ctx, cost, audio)) return false;
    const int nextTier = ctx.world.datacenterRoomTier + 1;
    RebuildDatacenterTier(ctx.world, nextTier, &ctx.server);
    ctx.server.deliveredCrates.push_back({
        PendingUpgradeKind::INSTALL_CRATE, 0, "Bonus Tier Expansion Core Crate", 0.0f
    });
    ctx.server.pendingDeliveryCrates = static_cast<int>(ctx.server.deliveredCrates.size());
    ctx.ui.toastText = fmt::format("Datacenter Expanded to Tier {}! Hardware Crate delivered on mat.", nextTier);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.5f;
    NotifyUpgradeBought(ctx, audio);
    return true;
}

bool TransferSalaryDraw(GameContext& ctx, double companyAmount, const AudioBank& audio) {
    if (companyAmount <= 0.0 || ctx.economy.companyMoney < companyAmount) {
        ctx.ui.toastText = "Not enough Company funds for payroll draw.";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.2f;
        audio.PlayAlert();
        return false;
    }
    ctx.economy.companyMoney -= companyAmount;
    ctx.economy.personalMoney += companyAmount * 0.85; // 15% payroll tax
    audio.PlayCoin();
    ctx.ui.toastText = fmt::format("Payroll Draw: -${:.0f} Corp -> +${:.0f} Personal (after 15% tax)",
                                   companyAmount, companyAmount * 0.85);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
    ctx.ui.toastTimer = 3.2f;
    return true;
}

bool CanSelectContract(const GameContext& ctx, int contractIdx, std::string* outReason) {
    const auto& list = GetContracts();
    if (contractIdx < 0 || contractIdx >= static_cast<int>(list.size())) return false;
    if (contractIdx == 0) return true; // LOCALBOT always available
    if (contractIdx == 1) {
        if (ctx.progression.contractsCompleted >= 1 || ctx.server.benchmarkScore >= 300) return true;
        if (outReason) *outReason = "Complete LOCALBOT or hit Bench 300";
        return false;
    }
    if (contractIdx == 2) {
        if (ctx.server.clusters[1].unlocked && ctx.server.benchmarkScore >= 550) return true;
        if (outReason) *outReason = "Need Cluster C2 & Bench 550";
        return false;
    }
    if (contractIdx == 3) {
        if (ctx.server.clusters[1].unlocked && ctx.world.datacenterRoomTier >= 3 && ctx.server.benchmarkScore >= 900) return true;
        if (outReason) *outReason = "Need Room Tier 3, C2 & Bench 900";
        return false;
    }
    if (ctx.server.clusters[2].unlocked && ctx.server.benchmarkScore >= 1400) return true;
    if (outReason) *outReason = "Need Cluster C3 & Bench 1400";
    return false;
}

bool SelectContract(GameContext& ctx, int contractIdx, const AudioBank& audio) {
    std::string reason;
    if (!CanSelectContract(ctx, contractIdx, &reason)) {
        audio.PlayAlert();
        ctx.ui.toastText = fmt::format("Contract Locked: {}!", reason);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 3.2f;
        return false;
    }
    const int prevIdx = ctx.server.currentJobIndex;
    ApplyJobSpec(ctx.server, contractIdx);
    ctx.server.jobRequestsCompleted = 0.0f;
    ctx.campaign.contractSla01 = 1.0f;
    static double sLastContractActionSimTime = -100.0;
    if (contractIdx != prevIdx &&
        (ctx.simTime < sLastContractActionSimTime || (ctx.simTime - sLastContractActionSimTime) >= 15.0)) {
        RecordPlayerAction(ctx, 8.0f);
        sLastContractActionSimTime = ctx.simTime;
    }
    audio.PlayClick();
    ctx.ui.toastText = fmt::format("Switched Contract -> {} (${:.3f} /TOK)",
                                   ctx.server.jobName, ctx.server.billingRatePerTok);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 2.8f;
    return true;
}

void ChargeCompanyPenaltyOrBill(GameContext& ctx, double amount, bool isPowerBill) {
    if (amount <= 0.0) return;
    if (isPowerBill) ctx.server.totalPowerBillsToday += amount;
    else ctx.server.totalFinesToday += amount;

    if (ctx.economy.companyMoney >= amount) {
        ctx.economy.companyMoney -= amount;
    } else {
        const double shortfall = amount - ctx.economy.companyMoney;
        ctx.economy.companyMoney = 0.0;
        ctx.economy.companyDebt = std::min(800.0, ctx.economy.companyDebt + shortfall);
    }
}

double GetHardwareRepairCost(const GameContext& ctx) {
    return std::round(45.0 * static_cast<double>(GetDifficultySpec(ctx.profile.difficulty).upgradeCostMult));
}

bool HasDamagedHardware(const GameContext& ctx) {
    return CountDamagedHardware(ctx) > 0;
}

int CountDamagedHardware(const GameContext& ctx) {
    int n = ctx.server.burntFans;
    for (const auto& cl : ctx.server.clusters) {
        n += cl.damagedCores;
    }
    return n;
}

bool RepairDamagedHardware(GameContext& ctx, const AudioBank& audio) {
    if (!HasDamagedHardware(ctx)) {
        audio.PlayClick();
        ctx.ui.toastText = "All server cores and fans are healthy!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.4f;
        return false;
    }
    if (ctx.server.thermalPasteTubes <= 0) {
        audio.PlayAlert();
        ctx.ui.toastText = "OUT OF THERMAL PASTE! Buy a Paste 3-Pack at Volt & Fin Hardware ($20 Corp)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 3.8f;
        return false;
    }
    const double repairCost = GetHardwareRepairCost(ctx);
    if (ctx.economy.companyMoney + 0.001 < repairCost) {
        audio.PlayAlert();
        ctx.ui.toastText = fmt::format("Need ${:.0f} Corp to replace burnt silicon/fan (or take Emergency Credit on Admin PC)!", repairCost);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 3.6f;
        return false;
    }

    ctx.economy.companyMoney -= repairCost;
    ctx.server.thermalPasteTubes -= 1;
    std::string what;
    for (auto& cl : ctx.server.clusters) {
        if (cl.damagedCores > 0) {
            cl.damagedCores -= 1;
            what = fmt::format("Scorched Core on {}", cl.id);
            break;
        }
    }
    if (what.empty() && ctx.server.burntFans > 0) {
        ctx.server.burntFans -= 1;
        what = "Burnt Cooling Fan";
    }
    ctx.server.overheatDamageTimer = 0.0f;
    RecordPlayerAction(ctx, 16.0f);
    audio.PlayRepair();
    audio.PlayCoin();
    ctx.ui.toastText = fmt::format("REPAIRED {} (-${:.0f} Corp, -1 Paste Tube)!", what, repairCost);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.4f;
    return true;
}

bool BuySparePartPack(GameContext& ctx, int partKind, const AudioBank& audio) {
    static constexpr double kBasePrices[3] = {22.0, 20.0, 18.0};
    static constexpr const char* kNames[3] = {"3x Breaker Fuses", "3x Thermal Paste Tubes", "3x Fiber Patch Kits"};
    if (partKind < 0 || partKind > 2) return false;

    const double price = std::round(kBasePrices[partKind] * static_cast<double>(GetFinalUpgradeCostMultiplier(ctx)));
    bool onCredit = false;
    if (ctx.economy.companyMoney + 0.001 >= price) {
        ctx.economy.companyMoney -= price;
    } else if (ctx.economy.companyDebt + price <= 500.0) {
        // Emergency Credit guardrail: Spare parts can ALWAYS be bought on credit up to $500 debt (zero soft-lock!)
        const double shortAmt = price - ctx.economy.companyMoney;
        ctx.economy.companyMoney = 0.0;
        ctx.economy.companyDebt += shortAmt;
        onCredit = true;
    } else if (partKind == 0 && ctx.server.breakerTripped && ctx.server.spareFuses == 0) {
        // Last-resort soft-lock bailout: Marcus fronts 1 single emergency fuse so the player can always restart the breaker!
        ctx.server.spareFuses += 1;
        ctx.economy.companyDebt = std::min(800.0, ctx.economy.companyDebt + 10.0);
        audio.PlayCashRegister();
        ctx.ui.toastText = "EMERGENCY BAILOUT: Marcus fronted +1 Breaker Fuse (+$10 Debt) so you can reboot!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 4.2f;
        return true;
    } else {
        audio.PlayAlert();
        ctx.ui.toastText = fmt::format("Need ${:.0f} Corp (Credit Limit $500 reached)!", price);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 3.0f;
        return false;
    }

    if (partKind == 0) ctx.server.spareFuses += 3;
    else if (partKind == 1) ctx.server.thermalPasteTubes += 3;
    else ctx.server.fiberPatchKits += 3;

    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 8, audio, true);
    audio.PlayCashRegister();
    ctx.ui.toastText = onCredit
        ? fmt::format("STOCKED {} (${:.0f} on Emergency Debt)!", kNames[partKind], price)
        : fmt::format("STOCKED {} (-${:.0f} Corp)!", kNames[partKind], price);
    ctx.ui.toastColor = onCredit ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.0f;
    return true;
}

bool RepayCompanyDebt(GameContext& ctx, double amount, const AudioBank& audio) {
    if (ctx.economy.companyDebt <= 0.01) {
        audio.PlayClick();
        ctx.ui.toastText = "Zero Company Debt! Balance sheet is spotless.";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.4f;
        return false;
    }
    const double pay = std::min({amount, ctx.economy.companyDebt, ctx.economy.companyMoney});
    if (pay < 1.0) {
        audio.PlayAlert();
        ctx.ui.toastText = "Not enough Company Money to pay down debt yet.";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.4f;
        return false;
    }
    ctx.economy.companyMoney -= pay;
    ctx.economy.companyDebt = std::max(0.0, ctx.economy.companyDebt - pay);
    audio.PlayCoin();
    ctx.ui.toastText = fmt::format("REPAID ${:.0f} Company Debt! Remaining Debt: ${:.0f}", pay, ctx.economy.companyDebt);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.0f;
    return true;
}

bool TakeEmergencyCreditLine(GameContext& ctx, const AudioBank& audio) {
    if (ctx.economy.companyDebt >= 350.0) {
        audio.PlayAlert();
        ctx.ui.toastText = "Credit Line Maxed ($350+ Debt)! Earn revenue or clear Helpdesk Tickets to repay!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 3.4f;
        return false;
    }
    ctx.economy.companyMoney += 150.0;
    ctx.economy.companyDebt += 172.5; // 15% emergency financing fee
    audio.PlayCoin();
    ctx.ui.toastText = "EMERGENCY CREDIT: +$150 Corp Cash (+$172.50 added to Company Debt @ 10%/day)!";
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
    ctx.ui.toastTimer = 4.0f;
    return true;
}

// ============================================================================
// CYBER-INTRUSION HACKER SYSTEM ("ZERO-DAY VEX") & INTERACTIVE UPGRADE TUNING
// ============================================================================
void TriggerHackerBreach(GameContext& ctx, const AudioBank& audio) {
    ServerRackState& srv = ctx.server;
    if (srv.hackerBreachActive) return;
    srv.hackerBreachActive = true;
    srv.hackerBreachDuration = 0.0f;
    srv.hackerEarningsCutMult = 0.45f; // -55% Company earnings cut!

    audio.PlayHackerAlert();
    ctx.world.cameraShake = std::max(ctx.world.cameraShake, 6.0f);
    ctx.ui.toastText = "CYBER BREACH! Zero-Day Vex cutting Company earnings -55%! Counter-Hack now!";
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
    ctx.ui.toastTimer = 5.5f;

    if (!TriggerTutorial(ctx, TutorialId::FIRST_HACKER_BREACH, audio)) {
        static const char* kVexTaunts[4] = {
            "Back in your network! Slicing Company earnings -55% until you stop me at the NOC PC!",
            "OmniCloud pays me triple to shut down indie labs like yours. Catch my rootkit if you can!",
            "Still standing? Let's see your precious clusters survive my multi-vector firewall siege!",
            "Final round, chief tech! If you break this trace, OmniCloud's contract is toast!"
        };
        StoryChatEntry taunt;
        taunt.badgeTitle = fmt::format("CYBER BREACH // ACT {}", std::min(4, srv.hackerAttacksDefended + 1));
        taunt.speaker = "Zero-Day Vex (Hacker)";
        taunt.portraitId = 14;
        taunt.portraitExpr = 1; // Manic hacking grin
        taunt.isAchievement = false;
        taunt.durationSec = 7.5f;
        taunt.text = kVexTaunts[std::clamp(srv.hackerAttacksDefended, 0, 3)];
        QueueStoryChat(ctx.progression, taunt);
    }
}

void ResolveHackerBreach(GameContext& ctx, int rank, const AudioBank& audio) {
    ServerRackState& srv = ctx.server;
    srv.hackerBreachActive = false;
    srv.hackerBreachDuration = 0.0f;
    srv.hackerAttacksDefended += 1;

    float baseCooldown = (ctx.profile.difficulty == DifficultyLevel::JUNIOR)
                         ? 260.0f
                         : (ctx.profile.difficulty == DifficultyLevel::SENIOR ? 120.0f : 195.0f);
    srv.hackerCooldownTimer = std::max(90.0f, baseCooldown - std::min(20.0f, static_cast<float>(srv.currentJobIndex) * 4.0f));

    double bounty = (rank >= 3) ? 45.0 : ((rank == 2) ? 35.0 : 25.0);
    if (ctx.campaign.todayForecast == DailyForecastKind::CYBER_CHATTER_DOUBLE_BOUNTY) {
        bounty *= 2.0; // Double Firewall Bounty Day!
    }
    const char rankChar = (rank >= 3) ? 'S' : ((rank == 2) ? 'A' : 'B');
    ctx.economy.personalMoney += bounty;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
    ctx.campaign.today.crisesSolved += 1;
    RecordPlayerAction(ctx, (rank >= 3) ? 38.0f : ((rank == 2) ? 32.0f : 26.0f));
    AddNpcBondXp(ctx, NpcBondId::MR_HALE, 25, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    std::string extraMsg;
    if (HasArchitectureMod(ctx, ArchitectureModId::HONEYPOT_TRAP)) {
        ctx.economy.companyMoney += 180.0;
        ctx.campaign.overdriveTimer = std::max(ctx.campaign.overdriveTimer, 20.0f);
        extraMsg = " + HONEYPOT +$180 Corp & 20s OVERDRIVE!";
    }

    audio.PlayFanfare();
    ctx.ui.toastText = fmt::format("BREACH REPELLED ({}-Rank)! 100% Earnings Restored +${:.0f} Pers!{}",
                                   rankChar, bounty, extraMsg);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 4.8f;

    static const char* kVexDefeats[4] = {
        "Gah! My rootkit got wiped?! You're faster on that firewall than OmniCloud's dossier said... I'll be back!",
        "Wait - you traced my proxy hops?! Fine... tell Mr. Hale that OmniCloud's VP isn't done with your little datacenter!",
        "No way! My siege shell collapsed in seconds! How are you keeping thermals green while fighting me?!",
        "Alright, alright - I'm out! Trace complete, contract burned. Respect, chief tech... you really ARE IT."
    };
    StoryChatEntry defeat;
    defeat.badgeTitle = "FIREWALL RESTORED";
    defeat.speaker = "Zero-Day Vex (Hacker)";
    defeat.portraitId = 14;
    defeat.portraitExpr = 2; // Shocked cracked visor!
    defeat.isAchievement = false;
    defeat.durationSec = 6.5f;
    defeat.text = kVexDefeats[std::clamp(srv.hackerAttacksDefended - 1, 0, 3)];
    QueueStoryChat(ctx.progression, defeat);

    NotifyHackerDefended(ctx, audio);
    NotifyMinigameCompleted(ctx, rank, audio);
}

float GetPendingUpgradeCost(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx) {
    const int ci = std::clamp(clusterIdx, 0, 2);
    const auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
    const auto diff = ctx.profile.difficulty;
    const float saleMult = GetFinalUpgradeCostMultiplier(ctx);
    const int qAll = CountQueuedOrdersOfKind(ctx, kind);
    const int qCl = CountQueuedOrdersOfKind(ctx, kind, ci);
    float base = 0.0f;
    switch (kind) {
        case PendingUpgradeKind::UPLINK:         base = GetEffectiveUpgradeCost(GetUplinkUpgradeCost(ctx.server.uplinkLevel + qAll), diff); break;
        case PendingUpgradeKind::TOKENIZER:      base = GetEffectiveUpgradeCost(GetTokenizerUpgradeCost(ctx.server.tokenizerLevel + qAll), diff); break;
        case PendingUpgradeKind::BATCH_SLOTS:    base = GetEffectiveUpgradeCost(GetBatchSlotsUpgradeCost(ctx.server.batchSlotLevel + qAll), diff); break;
        case PendingUpgradeKind::UNLOCK_CLUSTER: base = GetEffectiveUpgradeCost(GetClusterUnlockCost(ci), diff); break;
        case PendingUpgradeKind::CLUSTER_CORE:
            base = cl.unlocked
                   ? GetEffectiveUpgradeCost(GetCoreUpgradeCost(cl.installedCores + qCl), diff)
                   : GetEffectiveUpgradeCost(GetClusterUnlockCost(ci), diff);
            break;
        case PendingUpgradeKind::HBM:            base = GetEffectiveUpgradeCost(GetHbmUpgradeCost(cl.hbmLevel + qCl), diff); break;
        case PendingUpgradeKind::CLOCK:          base = GetEffectiveUpgradeCost(GetClockUpgradeCost(cl.clockLevel + qCl), diff); break;
        case PendingUpgradeKind::PSU:            base = GetEffectiveUpgradeCost(GetPsuUpgradeCost(ctx.server.psuLevel + qAll), diff); break;
        case PendingUpgradeKind::COOLING_FAN: {
            const int effFans = ctx.server.coolingFansInstalled + qAll;
            base = (effFans >= 8)
                   ? GetEffectiveUpgradeCost(GetFanUpgradeCost(effFans + ctx.server.radiatorLevel), diff)
                   : GetEffectiveUpgradeCost(GetFanUpgradeCost(effFans), diff);
            break;
        }
        case PendingUpgradeKind::ROOM_TIER:      base = GetEffectiveUpgradeCost(GetRoomTierCost(ctx.world.datacenterRoomTier + qAll), diff); break;
        case PendingUpgradeKind::INSTALL_CRATE:  return 0.0f;
        default:                                 return 0.0f;
    }
    return std::round(base * saleMult);
}

bool CanAffordPendingUpgrade(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, std::string* outReason) {
    const int ci = std::clamp(clusterIdx, 0, 2);
    const auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
    if (kind == PendingUpgradeKind::INSTALL_CRATE) {
        if (ctx.tech.heldItem != HeldItemKind::HARDWARE_CRATE) {
            if (outReason) *outReason = "Pick up a Hardware Crate first!";
            return false;
        }
        return true;
    }
    if (kind == PendingUpgradeKind::TOKENIZER && ctx.server.tokenizerLevel >= 6) {
        if (outReason) *outReason = "Tokenizer already at Max Lv6!";
        return false;
    }
    if (kind == PendingUpgradeKind::BATCH_SLOTS && ctx.server.batchSlotLevel >= 4) {
        if (outReason) *outReason = "Batch Queue Array already at Max Lv4!";
        return false;
    }
    if (kind == PendingUpgradeKind::CLUSTER_CORE && cl.unlocked && cl.installedCores >= cl.maxCores) {
        if (outReason) *outReason = fmt::format("Cluster {} already at Max {} Cores!", cl.id, cl.maxCores);
        return false;
    }
    if ((kind == PendingUpgradeKind::HBM || kind == PendingUpgradeKind::CLOCK) && !cl.unlocked) {
        if (outReason) *outReason = fmt::format("Unlock Cluster {} first!", cl.id);
        return false;
    }
    if (kind == PendingUpgradeKind::PSU && ctx.server.psuLevel >= 8) {
        if (outReason) *outReason = "PSU Rack already at Max 8 Modules!";
        return false;
    }
    if (kind == PendingUpgradeKind::ROOM_TIER && ctx.world.datacenterRoomTier >= 4) {
        if (outReason) *outReason = "Datacenter already at Max Tier 4!";
        return false;
    }
    const float cost = GetPendingUpgradeCost(ctx, kind, ci);
    if (ctx.economy.companyMoney + 0.001 < static_cast<double>(cost)) {
        if (outReason) *outReason = fmt::format("Insufficient Company Money! Need ${:.0f} Corp.", cost);
        return false;
    }
    return true;
}

bool ApplyPendingHardwareUpgrade(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, int tuneRank, const AudioBank& audio) {
    const int ci = std::clamp(clusterIdx, 0, 2);
    bool ok = false;
    if (kind == PendingUpgradeKind::INSTALL_CRATE) {
        if (ctx.tech.heldItem != HeldItemKind::HARDWARE_CRATE) return false;
        ctx.tech.heldItem = HeldItemKind::NONE;
        int targetCi = ci;
        if (!ctx.server.clusters[static_cast<size_t>(targetCi)].unlocked) {
            targetCi = 0;
        }
        auto& cl = ctx.server.clusters[static_cast<size_t>(targetCi)];
        const int tierCoreCap = (ctx.world.datacenterRoomTier >= 4) ? 12 : (ctx.world.datacenterRoomTier >= 3 ? 9 : 6);
        const int maxAllowed = std::min(cl.maxCores, tierCoreCap);
        bool rackTopologyChanged = false;
        if (cl.unlocked && cl.installedCores < maxAllowed) {
            cl.installedCores += 1;
            if (cl.installedCores == 6) rackTopologyChanged = true;
        } else {
            cl.hbmMaxTokPerSec += 55.0f;
            ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 4.0f, ctx.server.currentTempC - 5.0f);
        }
        if (rackTopologyChanged) {
            RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
        }
        ctx.economy.personalMoney += 25.0;
        audio.PlayRepair();
        audio.PlayCoin();
        NotifyCrateInstalled(ctx, audio);
        ok = true;
    } else {
        switch (kind) {
            case PendingUpgradeKind::UPLINK:         ok = BuyUplinkUpgrade(ctx, audio); break;
            case PendingUpgradeKind::TOKENIZER:      ok = BuyTokenizerUpgrade(ctx, audio); break;
            case PendingUpgradeKind::BATCH_SLOTS:    ok = BuyBatchSlotsUpgrade(ctx, audio); break;
            case PendingUpgradeKind::UNLOCK_CLUSTER: ok = UnlockCluster(ctx, ci, audio); break;
            case PendingUpgradeKind::CLUSTER_CORE:   ok = BuyClusterCore(ctx, ci, audio); break;
            case PendingUpgradeKind::HBM:            ok = BuyHbmUpgrade(ctx, ci, audio); break;
            case PendingUpgradeKind::CLOCK:          ok = BuyClockUpgrade(ctx, ci, audio); break;
            case PendingUpgradeKind::PSU:            ok = BuyPsuUpgrade(ctx, audio); break;
            case PendingUpgradeKind::COOLING_FAN:    ok = BuyCoolingFan(ctx, audio); break;
            case PendingUpgradeKind::ROOM_TIER:      ok = BuyRoomTierUpgrade(ctx, audio); break;
            default:                                 ok = false; break;
        }
    }
    if (!ok) return false;

    // Craftsmanship rank bonuses & Performance Pay score
    if (tuneRank >= 3) {
        ctx.server.manualOverclockTimer = std::max(ctx.server.manualOverclockTimer, 15.0f);
        ctx.economy.personalMoney += 18.0;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
        RecordPlayerAction(ctx, 24.0f);
        ctx.ui.toastText = "S-RANK MASTERWORK! Installed + 15s Overclock Surge +$18 Pers Tip!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.6f;
        NotifyMinigameCompleted(ctx, 3, audio);
    } else if (tuneRank == 2) {
        ctx.economy.personalMoney += 10.0;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 3.0f);
        RecordPlayerAction(ctx, 18.0f);
        ctx.ui.toastText = "A-RANK PRECISION TUNE! Installed cleanly +$10 Pers Tip!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 3.2f;
        NotifyMinigameCompleted(ctx, 2, audio);
    } else if (tuneRank == 1) {
        ctx.economy.personalMoney += 5.0;
        RecordPlayerAction(ctx, 12.0f);
        NotifyMinigameCompleted(ctx, 1, audio);
    } else {
        // Quick Install (tuneRank == 0)
        RecordPlayerAction(ctx, 8.0f);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    return true;
}

// ============================================================================
// PHYSICAL HARDWARE DELIVERY & PER-PART STATION INSTALLATION PIPELINE
// ============================================================================
const char* GetInstallStationName(PendingUpgradeKind kind, int clusterIdx) {
    switch (kind) {
        case PendingUpgradeKind::UPLINK:         return "Fiber Patch Panel";
        case PendingUpgradeKind::PSU:            return "Main Breaker Panel";
        case PendingUpgradeKind::COOLING_FAN:    return "Cooling Radiator Unit";
        case PendingUpgradeKind::ROOM_TIER:
        case PendingUpgradeKind::TOKENIZER:
        case PendingUpgradeKind::BATCH_SLOTS:
        case PendingUpgradeKind::UNLOCK_CLUSTER: return "Cluster C1 Rack";
        case PendingUpgradeKind::HBM:
        case PendingUpgradeKind::CLOCK:
        case PendingUpgradeKind::CLUSTER_CORE:
        case PendingUpgradeKind::INSTALL_CRATE:
            if (clusterIdx == 1) return "Cluster C2 Rack";
            if (clusterIdx == 2) return "Cluster C3 Rack";
            return "Cluster C1 Rack";
        default:                                 return "Cluster C1 Rack";
    }
}

bool IsStationValidForOrder(InteractAction stationAction, PendingUpgradeKind kind) {
    switch (kind) {
        case PendingUpgradeKind::UPLINK:
            return stationAction == InteractAction::CRIMP_FIBER;
        case PendingUpgradeKind::PSU:
            return stationAction == InteractAction::RESET_BREAKER;
        case PendingUpgradeKind::COOLING_FAN:
            return stationAction == InteractAction::CLEAN_RADIATOR;
        case PendingUpgradeKind::ROOM_TIER:
        case PendingUpgradeKind::HBM:
        case PendingUpgradeKind::CLOCK:
        case PendingUpgradeKind::TOKENIZER:
        case PendingUpgradeKind::BATCH_SLOTS:
        case PendingUpgradeKind::CLUSTER_CORE:
        case PendingUpgradeKind::UNLOCK_CLUSTER:
        case PendingUpgradeKind::INSTALL_CRATE:
            return stationAction == InteractAction::INSPECT_RACK;
        default:
            return false;
    }
}

bool IsPropValidForOrder(const PropEntity& prop, const HardwareOrder& order) {
    if (prop.scene != SceneId::INTERIOR_DATACENTER) return false;
    switch (order.kind) {
        case PendingUpgradeKind::UPLINK:
            return prop.action == InteractAction::CRIMP_FIBER;
        case PendingUpgradeKind::PSU:
            return prop.action == InteractAction::RESET_BREAKER;
        case PendingUpgradeKind::COOLING_FAN:
            return prop.action == InteractAction::CLEAN_RADIATOR;
        case PendingUpgradeKind::ROOM_TIER:
        case PendingUpgradeKind::TOKENIZER:
        case PendingUpgradeKind::BATCH_SLOTS:
        case PendingUpgradeKind::UNLOCK_CLUSTER:
            return prop.action == InteractAction::INSPECT_RACK && prop.clusterRef == 0;
        case PendingUpgradeKind::CLUSTER_CORE:
        case PendingUpgradeKind::HBM:
        case PendingUpgradeKind::CLOCK:
        case PendingUpgradeKind::INSTALL_CRATE: {
            const int targetCluster = std::clamp(order.clusterIdx, 0, 2);
            return prop.action == InteractAction::INSPECT_RACK && prop.clusterRef == targetCluster;
        }
        default:
            return false;
    }
}

int CountQueuedOrdersOfKind(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx) {
    int count = 0;
    auto match = [&](const HardwareOrder& o) {
        if (o.kind != kind) return false;
        if (clusterIdx >= 0 && o.clusterIdx != clusterIdx) return false;
        return true;
    };
    for (const auto& o : ctx.server.inTransitOrders) {
        if (match(o)) ++count;
    }
    for (const auto& o : ctx.server.deliveredCrates) {
        if (match(o)) ++count;
    }
    if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE && match(ctx.tech.carriedOrder)) {
        ++count;
    }
    return count;
}

bool IsHardwareTechUnlocked(const GameContext& ctx, PendingUpgradeKind kind, std::string* outUnlockHint) {
    switch (kind) {
        case PendingUpgradeKind::COOLING_FAN:
            if (ctx.economy.dayNumber >= 2 || ctx.server.totalRequestsIn >= 300.0f || ctx.campaign.chapter >= 2) {
                return true;
            }
            if (outUnlockHint) *outUnlockHint = "UNAVAILABLE: Day 2 or 300 REQ";
            return false;
        case PendingUpgradeKind::HBM:
            if (ctx.economy.dayNumber >= 2 || ctx.server.clusters[0].installedCores >= 3 || ctx.campaign.chapter >= 2) {
                return true;
            }
            if (outUnlockHint) *outUnlockHint = "UNAVAILABLE: Day 2 or 3+ C1 Cores";
            return false;
        case PendingUpgradeKind::BATCH_SLOTS:
            if (ctx.economy.dayNumber >= 2 || ctx.server.totalRequestsIn >= 250.0f || ctx.campaign.chapter >= 2) {
                return true;
            }
            if (outUnlockHint) *outUnlockHint = "UNAVAILABLE: Day 2 or 250 REQ";
            return false;
        case PendingUpgradeKind::CLOCK:
            if (ctx.economy.dayNumber >= 3 || ctx.campaign.chapter >= 2 ||
                (ctx.world.datacenterRoomTier >= 2 && ctx.server.psuLevel >= 2 && ctx.server.coolingFansInstalled >= 4)) {
                return true;
            }
            if (outUnlockHint) *outUnlockHint = "UNAVAILABLE: Day 3 or Ch.2";
            return false;
        default:
            return true;
    }
}

bool IsHardwareInSupplyShortage(const GameContext& ctx, PendingUpgradeKind kind) {
    switch (ctx.server.activeShortage) {
        case SupplyShortageKind::COOLING_FANS:  return kind == PendingUpgradeKind::COOLING_FAN;
        case SupplyShortageKind::HBM_MEMORY:    return kind == PendingUpgradeKind::HBM;
        case SupplyShortageKind::COMPUTE_CORES: return kind == PendingUpgradeKind::CLUSTER_CORE;
        case SupplyShortageKind::CLOCK_MODULES: return kind == PendingUpgradeKind::CLOCK;
        default:                                return false;
    }
}

const char* GetSupplyShortageLabel(SupplyShortageKind kind) {
    switch (kind) {
        case SupplyShortageKind::COOLING_FANS:  return "Cooling Fan Bank Backordered";
        case SupplyShortageKind::HBM_MEMORY:    return "HBM Memory Chips Out of Stock";
        case SupplyShortageKind::COMPUTE_CORES: return "Compute Core Silicon Backordered";
        case SupplyShortageKind::CLOCK_MODULES: return "Clock Oscillators Out of Stock";
        default:                                return "All Suppliers Fully Stocked";
    }
}

SupplyShortageKind RollDailySupplyShortage(int dayNumber, int chapter) {
    if (dayNumber < 3) return SupplyShortageKind::NONE; // Clean Days 1-2 onboarding before shortages begin!
    const int roll = (dayNumber * 7 + chapter * 5 + 1) % 7;
    if (roll == 1) return SupplyShortageKind::COOLING_FANS;
    if (roll == 2) return SupplyShortageKind::HBM_MEMORY;
    if (roll == 4) return SupplyShortageKind::COMPUTE_CORES;
    if (roll == 6) return SupplyShortageKind::CLOCK_MODULES;
    return SupplyShortageKind::NONE;
}

bool CanOrderHardwareUpgrade(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, std::string* outReason) {
    const int ci = std::clamp(clusterIdx, 0, 2);
    const auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];

    // 1. Overdraft Debt Freeze: Heavy unpaid debt blocks expansion until paid down (PSU & Cooling exempt so you can stabilize!)
    const bool exemptSafety = (kind == PendingUpgradeKind::PSU || kind == PendingUpgradeKind::COOLING_FAN);
    if (ctx.economy.companyDebt >= 300.0 && !exemptSafety) {
        if (outReason) *outReason = "DEBT FREEZE ($300+): Repay Debt on Tab 3 first!";
        return false;
    }

    // 1B. Staged Vendor Tech Unlocks ("Not available yet!" until supplier clears your startup!)
    if (!IsHardwareTechUnlocked(ctx, kind, outReason)) {
        return false;
    }

    // 1C. Daily Global Chip Supply Chain Shortage ("Out of Stock — returns tomorrow!")
    if (IsHardwareInSupplyShortage(ctx, kind)) {
        if (outReason) *outReason = "OUT OF STOCK: Backordered Today!";
        return false;
    }

    // 2. STRICT HARDWARE & INFRASTRUCTURE PREREQUISITES ("Can't upgrade without enough stuff!")
    if (kind == PendingUpgradeKind::UNLOCK_CLUSTER ||
        (kind == PendingUpgradeKind::CLUSTER_CORE && !cl.unlocked)) {
        if (ci == 1 && (ctx.world.datacenterRoomTier < 2 || ctx.server.psuLevel < 2)) {
            if (outReason) *outReason = "LOCKED: Need Room Tier 2 & PSU Lv2!";
            return false;
        }
        if (ci == 2 && (ctx.world.datacenterRoomTier < 3 || ctx.server.psuLevel < 4 || !ctx.server.clusters[1].unlocked)) {
            if (outReason) *outReason = "LOCKED: Need Room Tier 3, PSU Lv4 & C2!";
            return false;
        }
    }
    if (kind == PendingUpgradeKind::CLUSTER_CORE && cl.unlocked) {
        const int nextCores = cl.installedCores + CountQueuedOrdersOfKind(ctx, kind, ci) + 1;
        if (nextCores >= 7 && ctx.world.datacenterRoomTier < 3) {
            if (outReason) *outReason = "LOCKED: Need Room Tier 3 for 7+ Cores!";
            return false;
        }
        if (nextCores >= 10 && ctx.world.datacenterRoomTier < 4) {
            if (outReason) *outReason = "LOCKED: Need Room Tier 4 for 10+ Cores!";
            return false;
        }
    }
    if (kind == PendingUpgradeKind::CLOCK && cl.unlocked) {
        const int nextClk = cl.clockLevel + CountQueuedOrdersOfKind(ctx, kind, ci) + 1;
        if (nextClk >= 3 && (ctx.server.coolingFansInstalled < 4 || ctx.server.psuLevel < 2)) {
            if (outReason) *outReason = "LOCKED: Need 4+ Fans & PSU Lv2 for Clk Lv3+!";
            return false;
        }
        if (nextClk >= 5 && (ctx.server.coolingFansInstalled < 6 || ctx.server.psuLevel < 4)) {
            if (outReason) *outReason = "LOCKED: Need 6+ Fans & PSU Lv4 for Clk Lv5+!";
            return false;
        }
    }
    if (kind == PendingUpgradeKind::HBM && cl.unlocked) {
        const int nextHbm = cl.hbmLevel + CountQueuedOrdersOfKind(ctx, kind, ci) + 1;
        if (nextHbm >= 4 && ctx.server.tokenizerLevel < 3) {
            if (outReason) *outReason = "LOCKED: Need Tokenizer Lv3+ for HBM Lv4+!";
            return false;
        }
    }
    if (kind == PendingUpgradeKind::TOKENIZER) {
        const int nextTok = ctx.server.tokenizerLevel + CountQueuedOrdersOfKind(ctx, kind) + 1;
        if (nextTok >= 4 && ctx.server.uplinkLevel < 3) {
            if (outReason) *outReason = "LOCKED: Need Uplink Lv3+ for Tokenizer Lv4+!";
            return false;
        }
    }
    if (kind == PendingUpgradeKind::ROOM_TIER) {
        const int nextTier = ctx.world.datacenterRoomTier + CountQueuedOrdersOfKind(ctx, kind) + 1;
        if (nextTier == 2 && ctx.server.clusters[0].installedCores < 4) {
            if (outReason) *outReason = "LOCKED: Need 4+ C1 Cores for Tier 2!";
            return false;
        }
        if (nextTier == 3 && (!ctx.server.clusters[1].unlocked || ctx.progression.contractsCompleted < 1)) {
            if (outReason) *outReason = "LOCKED: Need C2 & 1 Contract for Tier 3!";
            return false;
        }
        if (nextTier == 4 && (!ctx.server.clusters[2].unlocked || ctx.progression.contractsCompleted < 2)) {
            if (outReason) *outReason = "LOCKED: Need C3 & 2 Contracts for Tier 4!";
            return false;
        }
    }

    if (!CanAffordPendingUpgrade(ctx, kind, clusterIdx, outReason)) return false;

    if (kind == PendingUpgradeKind::UNLOCK_CLUSTER &&
        (cl.unlocked || CountQueuedOrdersOfKind(ctx, PendingUpgradeKind::UNLOCK_CLUSTER, ci) > 0 ||
         CountQueuedOrdersOfKind(ctx, PendingUpgradeKind::CLUSTER_CORE, ci) > 0)) {
        if (outReason) *outReason = cl.unlocked
            ? fmt::format("Cluster {} is already unlocked!", cl.id)
            : fmt::format("Cluster {} Unlock Crate is already ordered / waiting!", cl.id);
        return false;
    }
    if (kind == PendingUpgradeKind::CLUSTER_CORE && !cl.unlocked &&
        (CountQueuedOrdersOfKind(ctx, PendingUpgradeKind::UNLOCK_CLUSTER, ci) > 0 ||
         CountQueuedOrdersOfKind(ctx, PendingUpgradeKind::CLUSTER_CORE, ci) > 0)) {
        if (outReason) *outReason = fmt::format("Cluster {} Unlock Crate is already ordered / waiting!", cl.id);
        return false;
    }
    if (kind == PendingUpgradeKind::COOLING_FAN &&
        (ctx.server.coolingFansInstalled + std::max(0, ctx.server.radiatorLevel - 1) + CountQueuedOrdersOfKind(ctx, kind) >= 14)) {
        if (outReason) *outReason = "Cooling Fan & Liquid Radiator bank already queued to Max!";
        return false;
    }
    if (kind == PendingUpgradeKind::TOKENIZER &&
        (ctx.server.tokenizerLevel + CountQueuedOrdersOfKind(ctx, kind) >= 6)) {
        if (outReason) *outReason = "Tokenizer upgrades already reach Max Lv6!";
        return false;
    }
    if (kind == PendingUpgradeKind::BATCH_SLOTS &&
        (ctx.server.batchSlotLevel + CountQueuedOrdersOfKind(ctx, kind) >= 4)) {
        if (outReason) *outReason = "Batch Queue upgrades already reach Max Lv4!";
        return false;
    }
    if (kind == PendingUpgradeKind::CLUSTER_CORE && cl.unlocked &&
        (cl.installedCores + CountQueuedOrdersOfKind(ctx, kind, ci) >= cl.maxCores)) {
        if (outReason) *outReason = fmt::format("Cluster {} cores already queued to Max {}!", cl.id, cl.maxCores);
        return false;
    }
    if (kind == PendingUpgradeKind::PSU &&
        (ctx.server.psuLevel + CountQueuedOrdersOfKind(ctx, kind) >= 8)) {
        if (outReason) *outReason = "PSU modules already queued to Max 8 Rails!";
        return false;
    }
    if (kind == PendingUpgradeKind::ROOM_TIER &&
        (ctx.world.datacenterRoomTier + CountQueuedOrdersOfKind(ctx, kind) >= 4)) {
        if (outReason) *outReason = "Datacenter expansion already queued to Max Tier 4!";
        return false;
    }
    return true;
}

bool OrderHardwareUpgrade(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx,
                          const std::string& label, const AudioBank& audio) {
    std::string reason;
    if (!CanOrderHardwareUpgrade(ctx, kind, clusterIdx, &reason)) {
        ctx.ui.toastText = reason.empty() ? "Cannot order this hardware right now." : reason;
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        audio.PlayErrorBuzz();
        return false;
    }

    const int ci = std::clamp(clusterIdx, 0, 2);
    const float cost = GetPendingUpgradeCost(ctx, kind, ci);
    if (!SpendCompany(ctx, cost, audio)) return false;

    // Normalize CLUSTER_CORE targeting a locked cluster into UNLOCK_CLUSTER so target rack guidance points cleanly to Rack C1
    PendingUpgradeKind resolvedKind = kind;
    if (resolvedKind == PendingUpgradeKind::CLUSTER_CORE && !ctx.server.clusters[static_cast<size_t>(ci)].unlocked) {
        resolvedKind = PendingUpgradeKind::UNLOCK_CLUSTER;
    }

    HardwareOrder order;
    order.kind = resolvedKind;
    order.clusterIdx = ci;
    order.label = label.empty() ? "Hardware Module" : label;
    order.etaSec = (GetNpcHeartLevel(ctx, NpcBondId::MERCHANTS) >= 3) ? 2.8f : 5.0f;
    ctx.server.inTransitOrders.push_back(order);

    TriggerCourierDelivery(ctx, order.label);
    RecordPlayerAction(ctx, 6.0f);
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 6, audio, true);
    PushNotification(ctx, "Hardware Ordered",
                     fmt::format("{} - Courier ETA {:.0f}s -> {}", order.label, order.etaSec,
                                 GetInstallStationName(order.kind, order.clusterIdx)),
                     TextureStyleSpec::SCHEM_BLUE, 1, 4.2f);
    return true;
}

bool CompleteCarriedHardwareInstall(GameContext& ctx, int rank, const AudioBank& audio) {
    if (ctx.tech.heldItem != HeldItemKind::HARDWARE_CRATE ||
        ctx.tech.carriedOrder.kind == PendingUpgradeKind::NONE) {
        return false;
    }

    const HardwareOrder ord = ctx.tech.carriedOrder;
    const int ci = std::clamp(ord.clusterIdx, 0, 2);
    ctx.tech.heldItem = HeldItemKind::NONE;
    ctx.tech.carriedOrder = HardwareOrder{};

    // Apply the pre-paid delivered hardware upgrade WITHOUT charging Company Money a second time!
    std::string appliedMsg;
    bool notifyCrate = false;
    switch (ord.kind) {
        case PendingUpgradeKind::UPLINK:
            ctx.server.uplinkLevel += 1;
            ctx.server.uplinkMaxReqPerSec += 14.0f;
            ctx.server.bufferCapacity += 5.0f;
            ctx.server.bufferRefillRate += 14.0f;
            ctx.server.fiberLoose = false;
            appliedMsg = fmt::format("Fiber Uplink Lv{} ({:.0f} REQ/s)", ctx.server.uplinkLevel, ctx.server.uplinkMaxReqPerSec);
            break;
        case PendingUpgradeKind::TOKENIZER:
            if (ctx.server.tokenizerLevel < 6) {
                ctx.server.tokenizerLevel += 1;
                ctx.server.tokenizerMaxReqPerSec += 18.0f;
            }
            appliedMsg = fmt::format("Tokenizer Lv{} ({:.0f} REQ/s)", ctx.server.tokenizerLevel, ctx.server.tokenizerMaxReqPerSec);
            break;
        case PendingUpgradeKind::BATCH_SLOTS:
            if (ctx.server.batchSlotLevel < 4) {
                ctx.server.batchSlotLevel += 1;
                static constexpr float kBatchCaps[4] = {24.0f, 36.0f, 48.0f, 64.0f};
                const float nextCap = kBatchCaps[std::clamp(ctx.server.batchSlotLevel - 1, 0, 3)];
                for (auto& cl : ctx.server.clusters) cl.queueCapacity = nextCap;
            }
            appliedMsg = fmt::format("Batch Queue Lv{}", ctx.server.batchSlotLevel);
            break;
        case PendingUpgradeKind::UNLOCK_CLUSTER: {
            auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
            if (!cl.unlocked) {
                cl.unlocked = true;
                cl.installedCores = 2;
                RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
            }
            appliedMsg = fmt::format("Cluster {} Online (2 Cores)", cl.id);
            break;
        }
        case PendingUpgradeKind::CLUSTER_CORE: {
            auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
            if (!cl.unlocked) {
                cl.unlocked = true;
                cl.installedCores = 2;
                RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
            } else if (cl.installedCores < cl.maxCores) {
                cl.installedCores += 1;
                if (cl.installedCores == 6) {
                    RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
                }
            }
            appliedMsg = fmt::format("{} Core #{}", cl.id, cl.installedCores);
            break;
        }
        case PendingUpgradeKind::HBM: {
            auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
            cl.hbmLevel += 1;
            cl.hbmMaxTokPerSec += 88.0f;
            appliedMsg = fmt::format("{} HBM Lv{} ({:.0f} TOK/s)", cl.id, cl.hbmLevel, cl.hbmMaxTokPerSec);
            break;
        }
        case PendingUpgradeKind::CLOCK: {
            auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
            cl.clockLevel += 1;
            cl.clockGHz += 0.35f;
            appliedMsg = fmt::format("{} Clock {:.2f} GHz", cl.id, cl.clockGHz);
            break;
        }
        case PendingUpgradeKind::PSU:
            if (ctx.server.psuLevel < 8) {
                ctx.server.psuLevel += 1;
                ctx.server.psuMaxKW += 1.25f;
            }
            ctx.server.breakerTripped = false;
            appliedMsg = fmt::format("PSU Rail #{} ({:.2f} kW)", ctx.server.psuLevel, ctx.server.psuMaxKW);
            break;
        case PendingUpgradeKind::COOLING_FAN:
            if (ctx.server.coolingFansInstalled < 8) {
                ctx.server.coolingFansInstalled += 1;
                appliedMsg = fmt::format("Cooling Fan {}/8", ctx.server.coolingFansInstalled);
            } else {
                ctx.server.radiatorLevel += 1;
                appliedMsg = fmt::format("Liquid Radiator Lv{}", ctx.server.radiatorLevel);
            }
            ctx.server.dustLevel = std::max(0.0f, ctx.server.dustLevel - 0.35f);
            break;
        case PendingUpgradeKind::ROOM_TIER:
            if (ctx.world.datacenterRoomTier < 4) {
                RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier + 1, &ctx.server);
                ctx.server.deliveredCrates.push_back({
                    PendingUpgradeKind::INSTALL_CRATE, ci, "Bonus Tier Expansion Core Crate", 0.0f
                });
                ctx.server.pendingDeliveryCrates = static_cast<int>(ctx.server.deliveredCrates.size());
            }
            appliedMsg = fmt::format("Datacenter Tier {}", ctx.world.datacenterRoomTier);
            break;
        case PendingUpgradeKind::INSTALL_CRATE: {
            // Respect order target cluster, fall back to unlocked C1 if locked, and enforce Room Tier core cap!
            int targetCi = std::clamp(ord.clusterIdx, 0, 2);
            if (!ctx.server.clusters[static_cast<size_t>(targetCi)].unlocked) {
                targetCi = 0;
            }
            auto& cl = ctx.server.clusters[static_cast<size_t>(targetCi)];
            const int tierCoreCap = (ctx.world.datacenterRoomTier >= 4) ? 12 : (ctx.world.datacenterRoomTier >= 3 ? 9 : 6);
            const int maxAllowed = std::min(cl.maxCores, tierCoreCap);
            bool topoChanged = false;
            if (cl.unlocked && cl.installedCores < maxAllowed) {
                cl.installedCores += 1;
                if (cl.installedCores == 6) topoChanged = true;
                appliedMsg = fmt::format("Core Crate -> {} ({}/{} Cores)", cl.id, cl.installedCores, cl.maxCores);
            } else {
                cl.hbmMaxTokPerSec += 55.0f;
                ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 4.0f, ctx.server.currentTempC - 5.0f);
                appliedMsg = fmt::format("{} Cap Full -> +55 TOK/s HBM Module", cl.id);
            }
            if (topoChanged) RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
            ctx.economy.personalMoney += 25.0;
            notifyCrate = true;
            break;
        }
        default:
            return false;
    }

    // v4.0 Hands-On Craftsmanship Rewards (Quick Bolt easy button removed)
    double streakBonus = 0.0;
    RegisterOpsStreak(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f}, audio, &streakBonus);
    const int effRank = std::max(1, rank);
    const double baseTip = (effRank >= 3) ? 18.0 : ((effRank == 2) ? 10.0 : 5.0);
    const double spTipMult = static_cast<double>(GetSpouseArchetype(ctx.profile.spouseId).tipBonusMult);
    const double homeHarmMult = (ctx.economy.homeHarmonyTimer > 0.0f) ? (1.15 * spTipMult) : spTipMult;
    const double tip = std::round(baseTip * (1.0 + streakBonus) * homeHarmMult);
    ctx.economy.personalMoney += tip;
    ctx.tech.happyEmoteTimer = 1.6f;
    if (effRank >= 3) {
        ctx.server.manualOverclockTimer = std::max(ctx.server.manualOverclockTimer, 15.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
        RecordPlayerAction(ctx, 24.0f);
        audio.PlayFanfare();
    } else if (effRank == 2) {
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 3.0f);
        RecordPlayerAction(ctx, 18.0f);
        audio.PlayCoin();
    } else {
        RecordPlayerAction(ctx, 12.0f);
        audio.PlayRepair();
    }
    NotifyMinigameCompleted(ctx, effRank, audio);

    if (notifyCrate) NotifyCrateInstalled(ctx, audio);
    else NotifyUpgradeBought(ctx, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);

    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                           {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                           WorldState::ParticleKind::SPARKLE, 6);
    SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene,
                           {ctx.tech.pos.x, ctx.tech.pos.y - 54.0f},
                           fmt::format("INSTALLED: {} (+${:.0f} PERS)", appliedMsg, tip),
                           TextureStyleSpec::SCHEM_GREEN);
    PushNotification(ctx, "Upgrade Installed",
                     fmt::format("{} (+${:.0f} Pers Craft Tip)", appliedMsg, tip),
                     TextureStyleSpec::SCHEM_GREEN, 2, 4.0f);
    return true;
}

// ============================================================================
// ON-CALL CITY IT HELPDESK TICKETS (SPRINT MISSIONS)
// ============================================================================
void TriggerHelpdeskTicket(GameContext& ctx, int forceKind, const AudioBank& audio) {
    auto& tk = ctx.server.helpdesk;
    const int kind = (forceKind >= 0 && forceKind <= 3)
                     ? forceKind
                     : (static_cast<int>(ctx.simTime * 17.0 + ctx.server.helpdeskCompleted * 3) % 4);
    tk.active = true;
    tk.kind = kind;
    switch (kind) {
        case 0:
            tk.targetScene = SceneId::INTERIOR_CLINIC;
            tk.title = "Clinic Diagnostic Node";
            tk.detail = "Sprint to SE Metro Hospital -> Diagnostic Console [E]";
            tk.maxTime = 80.0f;
            tk.rewardPers = 38.0;
            tk.rewardCorp = 48.0;
            break;
        case 1:
            tk.targetScene = SceneId::EXTERIOR_CITY;
            tk.title = "Campus Fiber Junction";
            tk.detail = "Check NW Outdoor Fiber Box beside Datacenter [E]";
            tk.maxTime = 65.0f;
            tk.rewardPers = 34.0;
            tk.rewardCorp = 42.0;
            break;
        case 2:
            tk.targetScene = SceneId::INTERIOR_RETAIL_DINER;
            tk.title = "ByteMart POS Outage";
            tk.detail = "Sprint to SW ByteMart -> Store Counter [E]";
            tk.maxTime = 80.0f;
            tk.rewardPers = 36.0;
            tk.rewardCorp = 45.0;
            break;
        default:
            tk.targetScene = SceneId::INTERIOR_DATACENTER;
            tk.title = "CTO Demo Thermal Repaste";
            tk.detail = "Repaste GPU at Datacenter Workbench [E]";
            tk.maxTime = 75.0f;
            tk.rewardPers = 42.0;
            tk.rewardCorp = 60.0;
            break;
    }
    tk.timeLeft = tk.maxTime;
    audio.PlayTicketPing();
    ctx.ui.toastText = fmt::format("ON-CALL TICKET: {} ({:.0f}s) -> +${:.0f} Pers!", tk.title, tk.timeLeft, tk.rewardPers);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 4.6f;
    TriggerTutorial(ctx, TutorialId::FIRST_HELPDESK_TICKET, audio);
}

void CompleteHelpdeskTicket(GameContext& ctx, int rank, const AudioBank& audio) {
    auto& tk = ctx.server.helpdesk;
    if (!tk.active) return;

    const double rankMult = (rank >= 3) ? 1.25 : ((rank == 2) ? 1.10 : 1.0);
    const double favMult = HasArchitectureMod(ctx, ArchitectureModId::NEIGHBORHOOD_FAVORITE) ? 2.0 : 1.0;
    double streakBonus = 0.0;
    RegisterOpsStreak(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 42.0f}, audio, &streakBonus);

    const double persPay = std::round(tk.rewardPers * rankMult * favMult * (1.0 + streakBonus));
    const double corpPay = std::round(tk.rewardCorp * rankMult * favMult);
    ctx.economy.personalMoney += persPay;
    ctx.economy.companyMoney += corpPay;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
    ctx.campaign.today.crisesSolved += 1;
    RecordPlayerAction(ctx, 28.0f);

    const int bondXp = static_cast<int>(std::round(24.0 * favMult));
    if (tk.kind == 0) AddNpcBondXp(ctx, NpcBondId::DR_VANCE, bondXp, audio);
    else if (tk.kind == 2) AddNpcBondXp(ctx, NpcBondId::MERCHANTS, bondXp, audio);
    else AddNpcBondXp(ctx, NpcBondId::MR_HALE, bondXp, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    const std::string solvedTitle = tk.title;
    tk.active = false;
    tk.timeLeft = 0.0f;
    ctx.server.helpdeskCompleted += 1;
    ctx.server.helpdeskCooldown = 120.0f;

    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                           {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                           WorldState::ParticleKind::COIN, 5);
    SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene,
                           {ctx.tech.pos.x, ctx.tech.pos.y - 52.0f},
                           fmt::format("TICKET SOLVED +${:.0f} PERS!", persPay),
                           TextureStyleSpec::SCHEM_GREEN);
    audio.PlayFanfare();
    ctx.ui.toastText = fmt::format("TICKET CLOSED: {} -> +${:.0f} Pers & +${:.0f} Corp!",
                                   solvedTitle, persPay, corpPay);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 4.2f;
    NotifyHelpdeskCompleted(ctx, audio);
}

} // namespace yit
