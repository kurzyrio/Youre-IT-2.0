#include "sim.hpp"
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
    srv.radiatorLevel = 1;
    srv.ambientTempC = 28.0f;
    srv.currentTempC = 43.0f;
    srv.throttleLimitTempC = 83.0f;
    srv.dustLevel = 0.22f; // Light initial dust so Radiator Blowout minigame is playable on Day 1
    srv.fiberCrisisTimer = 110.0f;
    srv.coolTuningBonusTimer = 0.0f;
    srv.hackerBreachActive = false;
    srv.hackerCooldownTimer = 115.0f;
    srv.hackerBreachDuration = 0.0f;
    srv.hackerEarningsCutMult = 0.45f;
    srv.hackerTotalSiphoned = 0.0;
    srv.hackerAttacksDefended = 0;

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
                                   WorldState::ParticleKind::SPARKLE, 5);
            SpawnFloatingTextPopup(ctx.world, SceneId::INTERIOR_DATACENTER,
                                   {4.0f * 32.0f, 16.0f * 32.0f},
                                   fmt::format("DELIVERED: {}", arrived.label),
                                   TextureStyleSpec::SCHEM_TAB_CYAN);
            audio.PlayDoor();
            audio.PlayTicketPing();
            ctx.ui.toastText = fmt::format("DELIVERY ARRIVED: {} waiting on Datacenter Drop Mat [E]!", arrived.label);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 4.2f;
        } else {
            ++it;
        }
    }
    srv.pendingDeliveryCrates = static_cast<int>(srv.deliveredCrates.size());

    // Live On-Call City IT Helpdesk Ticket dispatch & countdown
    if (!srv.helpdesk.active) {
        if (srv.totalRequestsIn >= 120.0f && !srv.hackerBreachActive) {
            srv.helpdeskCooldown -= dt;
            if (srv.helpdeskCooldown <= 0.0f) {
                TriggerHelpdeskTicket(ctx, -1, audio);
            }
        }
    } else {
        srv.helpdesk.timeLeft = std::max(0.0f, srv.helpdesk.timeLeft - dt);
        if (srv.helpdesk.timeLeft <= 0.0f) {
            srv.helpdesk.active = false;
            srv.helpdeskCooldown = 82.0f;
            ctx.ui.toastText = fmt::format("Helpdesk Ticket expired: {} (Watch for next city dispatch!)", srv.helpdesk.title);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 3.2f;
            audio.PlayAlert();
        }
    }

    // Cyber-Intrusion / Hacker Threat System ("Zero-Day Vex")
    if (!srv.hackerBreachActive) {
        if (srv.totalRequestsIn >= 250.0f) {
            srv.hackerCooldownTimer -= dt;
            if (srv.hackerCooldownTimer <= 0.0f) {
                TriggerHackerBreach(ctx, audio);
            }
        }
    } else {
        srv.hackerBreachDuration += dt;
        // Small steady ransom trickle siphoned from Company Cash while breach persists (floored at $0)
        const double siphon = std::min(ctx.economy.companyMoney,
                                       (2.4 / 60.0) * static_cast<double>(diff.crisisRateMult) * static_cast<double>(dt));
        ctx.economy.companyMoney = std::max(0.0, ctx.economy.companyMoney - siphon);
        srv.hackerTotalSiphoned += siphon;
    }

    // Periodic physical fiber cable nudge scaled by difficulty crisis rate
    srv.fiberCrisisTimer -= dt * diff.crisisRateMult;
    if (srv.fiberCrisisTimer <= 0.0f) {
        if (!srv.fiberLoose && srv.uplinkLevel >= 1 && srv.totalRequestsIn > 350.0f) {
            srv.fiberLoose = true;
            ctx.ui.toastText = "ALERT: Patch Panel fiber slip (-55% Uplink)! Re-crimp in Server Office.";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 4.0f;
            audio.PlayAlert();
            TriggerTutorial(ctx, TutorialId::FIRST_FIBER_LOOSE, audio);
        }
        srv.fiberCrisisTimer = 110.0f;
    }

    // -------------------------------------------------------------------------
    // STAGE 1: USERS & INGRESS TOKEN BUCKET BUFFER
    // -------------------------------------------------------------------------
    const float wave = 1.0f + 0.11f * std::sin(static_cast<float>(ctx.simTime) * 0.42f)
                            + 0.05f * std::cos(static_cast<float>(ctx.simTime) * 1.15f);
    srv.rawUsersReqPerSec = contract.incomingReqPerSec * wave;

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
        const float absorb = std::min(demandedReqs * 0.25f, std::max(0.0f, srv.bufferCapacity - srv.bufferTokens));
        srv.bufferTokens += absorb;
        droppedReqs = std::max(0.0f, demandedReqs - absorb);
    }

    if (srv.cableBoostTimer > 0.0f) {
        droppedReqs *= 0.65f; // Clean Cat8/SFP+ patch bay routing slashes packet drops -35%!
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
    float totalLoadKW = 0.16f + static_cast<float>(srv.coolingFansInstalled) * 0.024f;
    for (const auto& cl : srv.clusters) {
        if (!cl.unlocked) continue;
        const float busyFactor = (cl.queueTokens > 0.2f) ? 1.0f : 0.35f;
        const float ocWattMult = (srv.manualOverclockTimer > 0.0f) ? 1.28f : 1.0f;
        const float clockScale = std::pow(cl.clockGHz / 2.0f, 1.5f);
        totalLoadKW += 0.07f + static_cast<float>(cl.installedCores) * 0.072f * clockScale * busyFactor * ocWattMult;
    }

    // Weather-coupled Grid Storm PSU surge & Ambient Temperature
    if (ctx.world.weather == WorldState::WeatherKind::GRID_STORM && ctx.world.lightningFlash > 0.65f) {
        totalLoadKW += 0.16f;
    }

    srv.psuUsedKW = srv.breakerTripped ? 0.0f : totalLoadKW;
    if (!srv.breakerTripped && srv.psuUsedKW > srv.psuMaxKW * 1.18f) {
        srv.breakerTripped = true;
        srv.powerThrottleMult = 0.0f;
        ctx.ui.toastText = "MAIN BREAKER TRIPPED! PSU overloaded - flip Breaker Panel in Server Office!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 5.0f;
        audio.PlayBreaker();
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
    float targetAmbient = 28.0f;
    if (ctx.world.weather == WorldState::WeatherKind::RAIN) targetAmbient = 24.0f;
    else if (ctx.world.weather == WorldState::WeatherKind::HEATWAVE) targetAmbient = 33.0f;
    else if (ctx.world.weather == WorldState::WeatherKind::GRID_STORM) targetAmbient = 25.0f;
    srv.ambientTempC = math::Lerp(srv.ambientTempC, targetAmbient, std::min(1.0f, dt * 0.6f));

    const float coolBonusMult = (srv.coolTuningBonusTimer > 0.0f) ? 0.88f : 1.0f;
    const float pasteShieldMult = (srv.thermalPasteShieldTimer > 0.0f) ? 0.78f : 1.0f;
    const float heatInput = srv.breakerTripped ? 0.0f : (srv.psuUsedKW * 24.5f * diff.heatMult * coolBonusMult * pasteShieldMult);
    const float dustEfficiency = std::max(0.42f, 1.0f - srv.dustLevel * 0.58f);
    const float coolingPower = (static_cast<float>(srv.coolingFansInstalled) * 3.7f
                                + static_cast<float>(srv.radiatorLevel) * 6.5f) * dustEfficiency;
    const float targetTemp = srv.ambientTempC + (heatInput / std::max(2.0f, coolingPower)) * 22.0f;
    srv.currentTempC = math::Lerp(srv.currentTempC, targetTemp, std::min(1.0f, dt * 0.55f));

    if (srv.currentTempC > srv.throttleLimitTempC) {
        srv.thermalThrottleMult = std::max(0.32f, 1.0f - (srv.currentTempC - srv.throttleLimitTempC) * 0.055f);
    } else {
        srv.thermalThrottleMult = 1.0f;
    }

    if (!srv.breakerTripped) {
        srv.dustLevel = std::min(1.0f, srv.dustLevel + 0.0024f * diff.crisisRateMult * dt);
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
    const float combinedThrottle = srv.breakerTripped
                                   ? 0.0f
                                   : (srv.powerThrottleMult * srv.thermalThrottleMult * ocSpeedMult * cableMult * luckyMult);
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

        cl.rawCoreTokPerSec = static_cast<float>(cl.installedCores) * srv.baseCoreRateTokPerGHz * cl.clockGHz;
        const float ceiling = std::min(cl.rawCoreTokPerSec, cl.hbmMaxTokPerSec);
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
        } else if (cl.hbmMaxTokPerSec < cl.rawCoreTokPerSec * 0.97f) {
            cl.bottleneck = BottleneckState::MEMORY_BOUND;
        } else if (cl.queueFull) {
            cl.bottleneck = BottleneckState::COMPUTE_BOUND;
        } else {
            cl.bottleneck = BottleneckState::BALANCED;
        }
    }

    const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))];
    const float breachMult = srv.hackerBreachActive ? srv.hackerEarningsCutMult : 1.0f;
    srv.outputTokPerSec = totalOutTok;
    srv.incomePerSec = srv.outputTokPerSec * srv.billingRatePerTok * arch.billingMult * diff.billingMult * breachMult;
    srv.incomePerMin = srv.incomePerSec * 60.0f;

    // Credit server revenue strictly to COMPANY MONEY & track gross shift revenue for balanced payroll
    const double earnedThisStep = static_cast<double>(srv.incomePerSec * dt);
    ctx.economy.companyMoney += earnedThisStep;
    ctx.economy.shiftRevenueAccum += earnedThisStep;

    // Advance contract JOB counter
    const float reqProcessed = srv.outputTokPerSec / static_cast<float>(std::max(1, srv.tokensPerReq));
    srv.jobRequestsCompleted += reqProcessed * dt;
    if (srv.jobRequestsCompleted >= srv.jobRequestsTarget) {
        srv.jobRequestsCompleted = 0.0f;
        const double bonusPersonal = static_cast<double>(contract.completionBonusPersonal);
        ctx.economy.personalMoney += bonusPersonal;
        ctx.economy.companyMoney += 110.0;
        const int nextIdx = (srv.currentJobIndex + 1) % static_cast<int>(GetContracts().size());
        ApplyJobSpec(srv, nextIdx);
        audio.PlayCoin();
        ctx.ui.toastText = fmt::format("CONTRACT COMPLETE! +$110 Corp & +${:.0f} Personal Bonus -> Next: {}",
                                       bonusPersonal, srv.jobName);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 4.5f;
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
    ctx.server.pendingDeliveryCrates += 1;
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

bool SelectContract(GameContext& ctx, int contractIdx, const AudioBank& audio) {
    const auto& list = GetContracts();
    if (contractIdx < 0 || contractIdx >= static_cast<int>(list.size())) return false;
    ApplyJobSpec(ctx.server, contractIdx);
    ctx.server.jobRequestsCompleted = 0.0f;
    RecordPlayerAction(ctx, 8.0f);
    audio.PlayClick();
    ctx.ui.toastText = fmt::format("Switched Contract -> {} (${:.3f} /TOK)",
                                   ctx.server.jobName, ctx.server.billingRatePerTok);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 2.8f;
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
        StoryChatEntry taunt;
        taunt.badgeTitle = "CYBER BREACH ALERT";
        taunt.speaker = "Zero-Day Vex (Hacker)";
        taunt.portraitId = 14;
        taunt.portraitExpr = 1; // Manic hacking grin
        taunt.isAchievement = false;
        taunt.durationSec = 7.5f;
        taunt.text = "Back in your network! Slicing Company earnings by 55% until you stop me at your NOC Admin PC or [DEFEND BREACH]!";
        QueueStoryChat(ctx.progression, taunt);
    }
}

void ResolveHackerBreach(GameContext& ctx, int rank, const AudioBank& audio) {
    ServerRackState& srv = ctx.server;
    srv.hackerBreachActive = false;
    srv.hackerBreachDuration = 0.0f;
    srv.hackerAttacksDefended += 1;

    float baseCooldown = (ctx.profile.difficulty == DifficultyLevel::JUNIOR)
                         ? 160.0f
                         : (ctx.profile.difficulty == DifficultyLevel::SENIOR ? 80.0f : 115.0f);
    srv.hackerCooldownTimer = std::max(55.0f, baseCooldown - std::min(20.0f, static_cast<float>(srv.currentJobIndex) * 4.0f));

    const double bounty = (rank >= 3) ? 45.0 : ((rank == 2) ? 35.0 : 25.0);
    const char rankChar = (rank >= 3) ? 'S' : ((rank == 2) ? 'A' : 'B');
    ctx.economy.personalMoney += bounty;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
    RecordPlayerAction(ctx, (rank >= 3) ? 38.0f : ((rank == 2) ? 32.0f : 26.0f));
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    audio.PlayFanfare();
    ctx.ui.toastText = fmt::format("BREACH REPELLED ({}-Rank)! 100% Earnings Restored +${:.0f} Pers Bounty!",
                                   rankChar, bounty);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 4.5f;

    StoryChatEntry defeat;
    defeat.badgeTitle = "FIREWALL RESTORED";
    defeat.speaker = "Zero-Day Vex (Hacker)";
    defeat.portraitId = 14;
    defeat.portraitExpr = 2; // Shocked cracked visor!
    defeat.isAchievement = false;
    defeat.durationSec = 6.0f;
    defeat.text = "Gah! My rootkit got wiped?! You're faster on that firewall than I thought... I'll be back!";
    QueueStoryChat(ctx.progression, defeat);

    NotifyHackerDefended(ctx, audio);
    NotifyMinigameCompleted(ctx, rank, audio);
}

float GetPendingUpgradeCost(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx) {
    const int ci = std::clamp(clusterIdx, 0, 2);
    const auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
    const auto diff = ctx.profile.difficulty;
    switch (kind) {
        case PendingUpgradeKind::UPLINK:         return GetEffectiveUpgradeCost(GetUplinkUpgradeCost(ctx.server.uplinkLevel), diff);
        case PendingUpgradeKind::TOKENIZER:      return GetEffectiveUpgradeCost(GetTokenizerUpgradeCost(ctx.server.tokenizerLevel), diff);
        case PendingUpgradeKind::BATCH_SLOTS:    return GetEffectiveUpgradeCost(GetBatchSlotsUpgradeCost(ctx.server.batchSlotLevel), diff);
        case PendingUpgradeKind::UNLOCK_CLUSTER: return GetEffectiveUpgradeCost(GetClusterUnlockCost(ci), diff);
        case PendingUpgradeKind::CLUSTER_CORE:
            return cl.unlocked
                   ? GetEffectiveUpgradeCost(GetCoreUpgradeCost(cl.installedCores), diff)
                   : GetEffectiveUpgradeCost(GetClusterUnlockCost(ci), diff);
        case PendingUpgradeKind::HBM:            return GetEffectiveUpgradeCost(GetHbmUpgradeCost(cl.hbmLevel), diff);
        case PendingUpgradeKind::CLOCK:          return GetEffectiveUpgradeCost(GetClockUpgradeCost(cl.clockLevel), diff);
        case PendingUpgradeKind::PSU:            return GetEffectiveUpgradeCost(GetPsuUpgradeCost(ctx.server.psuLevel), diff);
        case PendingUpgradeKind::COOLING_FAN:
            return (ctx.server.coolingFansInstalled >= 8)
                   ? GetEffectiveUpgradeCost(GetFanUpgradeCost(ctx.server.coolingFansInstalled + ctx.server.radiatorLevel), diff)
                   : GetEffectiveUpgradeCost(GetFanUpgradeCost(ctx.server.coolingFansInstalled), diff);
        case PendingUpgradeKind::ROOM_TIER:      return GetEffectiveUpgradeCost(GetRoomTierCost(ctx.world.datacenterRoomTier), diff);
        case PendingUpgradeKind::INSTALL_CRATE:  return 0.0f;
        default:                                 return 0.0f;
    }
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
        auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];
        bool rackTopologyChanged = false;
        if (!cl.unlocked) {
            cl.unlocked = true;
            cl.installedCores = 2;
            rackTopologyChanged = true;
        } else if (cl.installedCores < cl.maxCores) {
            cl.installedCores += 1;
            if (cl.installedCores == 6) rackTopologyChanged = true;
        } else {
            cl.hbmMaxTokPerSec += 55.0f;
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
const char* GetInstallStationName(PendingUpgradeKind kind) {
    switch (kind) {
        case PendingUpgradeKind::UPLINK:         return "Fiber Patch Panel";
        case PendingUpgradeKind::PSU:            return "Main Breaker Panel";
        case PendingUpgradeKind::COOLING_FAN:    return "Cooling Radiator Unit";
        case PendingUpgradeKind::ROOM_TIER:      return "Hardware Workbench";
        case PendingUpgradeKind::HBM:
        case PendingUpgradeKind::CLOCK:          return "Server Rack or Workbench";
        case PendingUpgradeKind::TOKENIZER:
        case PendingUpgradeKind::BATCH_SLOTS:
        case PendingUpgradeKind::CLUSTER_CORE:
        case PendingUpgradeKind::UNLOCK_CLUSTER:
        case PendingUpgradeKind::INSTALL_CRATE:  return "Server Rack";
        default:                                 return "Server Rack";
    }
}

bool IsStationValidForOrder(InteractAction stationAction, PendingUpgradeKind kind) {
    switch (kind) {
        case PendingUpgradeKind::UPLINK:
            return stationAction == InteractAction::CRIMP_FIBER ||
                   stationAction == InteractAction::SERVICE_OUTDOOR_FIBER;
        case PendingUpgradeKind::PSU:
            return stationAction == InteractAction::RESET_BREAKER;
        case PendingUpgradeKind::COOLING_FAN:
            return stationAction == InteractAction::CLEAN_RADIATOR;
        case PendingUpgradeKind::ROOM_TIER:
            return stationAction == InteractAction::USE_WORKBENCH ||
                   stationAction == InteractAction::INSPECT_RACK ||
                   stationAction == InteractAction::RESET_BREAKER;
        case PendingUpgradeKind::HBM:
        case PendingUpgradeKind::CLOCK:
        case PendingUpgradeKind::TOKENIZER:
        case PendingUpgradeKind::BATCH_SLOTS:
        case PendingUpgradeKind::CLUSTER_CORE:
        case PendingUpgradeKind::UNLOCK_CLUSTER:
        case PendingUpgradeKind::INSTALL_CRATE:
            return stationAction == InteractAction::INSPECT_RACK ||
                   stationAction == InteractAction::USE_WORKBENCH;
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

bool CanOrderHardwareUpgrade(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, std::string* outReason) {
    if (!CanAffordPendingUpgrade(ctx, kind, clusterIdx, outReason)) return false;

    const int ci = std::clamp(clusterIdx, 0, 2);
    const auto& cl = ctx.server.clusters[static_cast<size_t>(ci)];

    if (kind == PendingUpgradeKind::UNLOCK_CLUSTER && CountQueuedOrdersOfKind(ctx, kind, ci) > 0) {
        if (outReason) *outReason = fmt::format("Cluster {} Unlock Crate is already ordered / waiting!", cl.id);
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
        audio.PlayAlert();
        return false;
    }

    const int ci = std::clamp(clusterIdx, 0, 2);
    const float cost = GetPendingUpgradeCost(ctx, kind, ci);
    if (!SpendCompany(ctx, cost, audio)) return false;

    HardwareOrder order;
    order.kind = kind;
    order.clusterIdx = ci;
    order.label = label.empty() ? "Hardware Module" : label;
    order.etaSec = 3.5f;
    ctx.server.inTransitOrders.push_back(order);

    RecordPlayerAction(ctx, 6.0f);
    ctx.ui.toastText = fmt::format("ORDERED: {} (${:.0f} Corp) -> Arriving at Datacenter Drop Mat in 3.5s!",
                                   order.label, cost);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 3.6f;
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
            const int targetCi = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
            auto& cl = ctx.server.clusters[static_cast<size_t>(targetCi)];
            bool topoChanged = false;
            if (!cl.unlocked) {
                cl.unlocked = true;
                cl.installedCores = 2;
                topoChanged = true;
            } else if (cl.installedCores < cl.maxCores) {
                cl.installedCores += 1;
                if (cl.installedCores == 6) topoChanged = true;
            } else {
                cl.hbmMaxTokPerSec += 55.0f;
            }
            if (topoChanged) RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
            ctx.economy.personalMoney += 25.0;
            appliedMsg = fmt::format("Core Crate -> {}", cl.id);
            notifyCrate = true;
            break;
        }
        default:
            return false;
    }

    // Craftsmanship rank bonuses + Flow Streak + Shift Performance
    double streakBonus = 0.0;
    RegisterOpsStreak(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f}, audio, &streakBonus);
    const double baseTip = (rank >= 3) ? 18.0 : ((rank == 2) ? 10.0 : 5.0);
    const double tip = std::round(baseTip * (1.0 + streakBonus));
    ctx.economy.personalMoney += tip;
    if (rank >= 3) {
        ctx.server.manualOverclockTimer = std::max(ctx.server.manualOverclockTimer, 15.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
        RecordPlayerAction(ctx, 24.0f);
        audio.PlayFanfare();
    } else if (rank == 2) {
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 3.0f);
        RecordPlayerAction(ctx, 18.0f);
        audio.PlayCoin();
    } else {
        RecordPlayerAction(ctx, 12.0f);
        audio.PlayRepair();
    }

    if (notifyCrate) NotifyCrateInstalled(ctx, audio);
    else NotifyUpgradeBought(ctx, audio);
    NotifyMinigameCompleted(ctx, rank, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                           {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                           WorldState::ParticleKind::SPARKLE, 5);
    SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene,
                           {ctx.tech.pos.x, ctx.tech.pos.y - 54.0f},
                           fmt::format("INSTALLED: {} (+${:.0f} PERS)", appliedMsg, tip),
                           TextureStyleSpec::SCHEM_GREEN);
    ctx.ui.toastText = fmt::format("INSTALLED {}! (+${:.0f} Pers Craft Tip)", appliedMsg, tip);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.6f;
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
    double streakBonus = 0.0;
    RegisterOpsStreak(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 42.0f}, audio, &streakBonus);

    const double persPay = std::round(tk.rewardPers * rankMult * (1.0 + streakBonus));
    const double corpPay = std::round(tk.rewardCorp * rankMult);
    ctx.economy.personalMoney += persPay;
    ctx.economy.companyMoney += corpPay;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
    RecordPlayerAction(ctx, 28.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

    const std::string solvedTitle = tk.title;
    tk.active = false;
    tk.timeLeft = 0.0f;
    ctx.server.helpdeskCompleted += 1;
    ctx.server.helpdeskCooldown = 86.0f;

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
