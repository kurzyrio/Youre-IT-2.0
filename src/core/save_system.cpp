#include "save_system.hpp"
#include "campaign.hpp"
#include "progression.hpp"
#include "sim.hpp"
#include "world.hpp"
#include <fmt/format.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>

namespace yit {

using json = nlohmann::json;

bool SaveGameToDisk(const GameContext& ctx, const std::string& path) {
    try {
        json j;
        j["version"] = 5;

        j["profile"] = {
            {"characterId", std::clamp(ctx.profile.characterId, 0, 5)},
            {"playerName", ctx.profile.playerName},
            {"datacenterName", ctx.profile.datacenterName},
            {"difficulty", static_cast<int>(ctx.profile.difficulty)},
            {"spouseId", std::clamp(ctx.profile.spouseId, 0, 3)},
            {"spouseName", GetSpouseDisplayName(ctx.profile)}
        };

        j["world"] = {
            {"activeScene", static_cast<int>(ctx.world.activeScene)},
            {"datacenterRoomTier", ctx.world.datacenterRoomTier},
            {"timeOfDay01", ctx.world.timeOfDay01},
            {"weather", static_cast<int>(ctx.world.weather)},
            {"weatherTimer", ctx.world.weatherTimer}
        };

        json invArr = json::array();
        for (const auto& sl : ctx.tech.inventory) {
            invArr.push_back({{"kind", static_cast<int>(sl.kind)}, {"count", sl.count}});
        }
        j["tech"] = {
            {"x", ctx.tech.pos.x},
            {"y", ctx.tech.pos.y},
            {"facing", static_cast<int>(ctx.tech.facing)},
            {"health", ctx.tech.health},
            {"hunger", ctx.tech.hunger},
            {"energy", ctx.tech.energy},
            {"stressNoise", ctx.tech.stressNoise},
            {"mood", ctx.tech.mood},
            {"stamina", ctx.tech.stamina},
            {"totalSprintDistPx", ctx.tech.totalSprintDistPx},
            {"opsStreakCount", ctx.tech.opsStreakCount},
            {"catPetsCount", ctx.tech.catPetsCount},
            {"chronicStrain", ctx.tech.chronicStrain},
            {"ergoClearanceTimer", ctx.tech.ergoClearanceTimer},
            {"heldItem", static_cast<int>(ctx.tech.heldItem)},
            {"selectedInvSlot", ctx.tech.selectedInvSlot},
            {"inventory", invArr},
            {"carriedOrder", {
                {"kind", static_cast<int>(ctx.tech.carriedOrder.kind)},
                {"clusterIdx", ctx.tech.carriedOrder.clusterIdx},
                {"label", ctx.tech.carriedOrder.label},
                {"etaSec", ctx.tech.carriedOrder.etaSec}
            }},
            {"gear", {
                {"runningShoesLv", ctx.tech.gear.runningShoesLv},
                {"electricDriverLv", ctx.tech.gear.electricDriverLv},
                {"ancHeadphones", ctx.tech.gear.ancHeadphones},
                {"ergonomicChair", ctx.tech.gear.ergonomicChair}
            }}
        };

        json msgs = json::array();
        for (const auto& m : ctx.economy.messages) {
            msgs.push_back({{"sender", m.sender}, {"text", m.text}, {"positive", m.positive}});
        }
        j["economy"] = {
            {"companyMoney", ctx.economy.companyMoney},
            {"companyDebt", ctx.economy.companyDebt},
            {"personalMoney", ctx.economy.personalMoney},
            {"salaryRateFraction", ctx.economy.salaryRateFraction},
            {"shiftRevenueAccum", ctx.economy.shiftRevenueAccum},
            {"shiftTimer", ctx.economy.shiftTimer},
            {"shiftActionCount", ctx.economy.shiftActionCount},
            {"shiftPerformanceScore", ctx.economy.shiftPerformanceScore},
            {"lastShiftGrade", static_cast<int>(ctx.economy.lastShiftGrade)},
            {"lastShiftPayout", ctx.economy.lastShiftPayout},
            {"dayNumber", ctx.economy.dayNumber},
            {"bossGrantStage", ctx.economy.bossGrantStage},
            {"lastKioskBoostDay", ctx.economy.lastKioskBoostDay},
            {"familyHappiness", ctx.economy.familyHappiness},
            {"rentDueAmount", ctx.economy.rentDueAmount},
            {"lateRentFees", ctx.economy.lateRentFees},
            {"rentTimerSec", ctx.economy.rentTimerSec},
            {"rentOverdue", ctx.economy.rentOverdue},
            {"homeUpgradeTier", ctx.economy.homeUpgradeTier},
            {"groceriesStock", ctx.economy.groceriesStock},
            {"daysSinceHomeVisit", ctx.economy.daysSinceHomeVisit},
            {"homeHarmonyTimer", ctx.economy.homeHarmonyTimer},
            {"bossStandupPending", ctx.economy.bossStandupPending},
            {"bossStandupBonusTimer", ctx.economy.bossStandupBonusTimer},
            {"lastStandupDay", ctx.economy.lastStandupDay},
            {"marcusShortageBypassUsedToday", ctx.economy.marcusShortageBypassUsedToday},
            {"marcusDailyDealKind", ctx.economy.marcusDailyDealKind},
            {"marcusDailyDealUsedToday", ctx.economy.marcusDailyDealUsedToday},
            {"samDailySpecialIdx", ctx.economy.samDailySpecialIdx},
            {"samCouponClaimedToday", ctx.economy.samCouponClaimedToday},
            {"samDiscountActive", ctx.economy.samDiscountActive},
            {"messages", msgs}
        };

        j["progression"] = {
            {"unlockedAchievementsMask", ctx.progression.unlockedAchievementsMask},
            {"seenTutorialsMask", ctx.progression.seenTutorialsMask},
            {"upgradesBought", ctx.progression.upgradesBought},
            {"cratesInstalled", ctx.progression.cratesInstalled},
            {"maintenanceDone", ctx.progression.maintenanceDone},
            {"contractsCompleted", ctx.progression.contractsCompleted},
            {"rentsPaidOnTime", ctx.progression.rentsPaidOnTime},
            {"minigamesMastered", ctx.progression.minigamesMastered},
            {"maxThroughputTok", ctx.progression.maxThroughputTok},
            {"celebratedMissionStepsMask", ctx.progression.celebratedMissionStepsMask}
        };

        json modsArr = json::array();
        for (int m : ctx.campaign.equippedMods) modsArr.push_back(m);
        json draftArr = json::array();
        for (int d : ctx.campaign.draftPool) draftArr.push_back(d);
        json bondsArr = json::array();
        for (const auto& b : ctx.campaign.bonds) {
            bondsArr.push_back({{"xp", b.xp}, {"heartLevel", b.heartLevel}});
        }
        j["campaign"] = {
            {"chapter", ctx.campaign.chapter},
            {"campaignCompleted", ctx.campaign.campaignCompleted},
            {"endlessModeActive", ctx.campaign.endlessModeActive},
            {"prestigeLevel", ctx.campaign.prestigeLevel},
            {"endlessContractCycle", ctx.campaign.endlessContractCycle},
            {"reputationStars", ctx.campaign.reputationStars},
            {"equippedMods", modsArr},
            {"equippedModCount", ctx.campaign.equippedModCount},
            {"draftPool", draftArr},
            {"modDraftReady", ctx.campaign.modDraftReady},
            {"contractSla01", ctx.campaign.contractSla01},
            {"goldSlaContracts", ctx.campaign.goldSlaContracts},
            {"todayForecast", static_cast<int>(ctx.campaign.todayForecast)},
            {"tomorrowForecast", static_cast<int>(ctx.campaign.tomorrowForecast)},
            {"chapterClimaxDone", ctx.campaign.chapterClimaxDone},
            {"allTimePeakTokPerSec", ctx.campaign.allTimePeakTokPerSec},
            {"dayStreakCount", ctx.campaign.dayStreakCount},
            {"seenDilemmasMask", ctx.campaign.seenDilemmasMask},
            {"epilogueFlagsMask", ctx.campaign.epilogueFlagsMask},
            {"lastDilemmaDay", ctx.campaign.lastDilemmaDay},
            {"mortgagePaidOff", ctx.campaign.mortgagePaidOff},
            {"totalDilemmasResolved", ctx.campaign.totalDilemmasResolved},
            {"bonds", bondsArr}
        };

        json clusters = json::array();
        for (const auto& cl : ctx.server.clusters) {
            clusters.push_back({
                {"id", cl.id},
                {"unlocked", cl.unlocked},
                {"installedCores", cl.installedCores},
                {"damagedCores", cl.damagedCores},
                {"hbmLevel", cl.hbmLevel},
                {"hbmMaxTokPerSec", cl.hbmMaxTokPerSec},
                {"clockLevel", cl.clockLevel},
                {"clockGHz", cl.clockGHz},
                {"queueTokens", cl.queueTokens},
                {"queueCapacity", cl.queueCapacity}
            });
        }
        json inTransit = json::array();
        for (const auto& o : ctx.server.inTransitOrders) {
            inTransit.push_back({{"kind", static_cast<int>(o.kind)}, {"clusterIdx", o.clusterIdx}, {"label", o.label}, {"etaSec", o.etaSec}});
        }
        json delivered = json::array();
        for (const auto& o : ctx.server.deliveredCrates) {
            delivered.push_back({{"kind", static_cast<int>(o.kind)}, {"clusterIdx", o.clusterIdx}, {"label", o.label}, {"etaSec", o.etaSec}});
        }
        j["server"] = {
            {"uplinkLevel", ctx.server.uplinkLevel},
            {"uplinkMaxReqPerSec", ctx.server.uplinkMaxReqPerSec},
            {"bufferTokens", ctx.server.bufferTokens},
            {"bufferCapacity", ctx.server.bufferCapacity},
            {"bufferRefillRate", ctx.server.bufferRefillRate},
            {"tokenizerLevel", ctx.server.tokenizerLevel},
            {"batchSlotLevel", ctx.server.batchSlotLevel},
            {"tokenizerMaxReqPerSec", ctx.server.tokenizerMaxReqPerSec},
            {"psuLevel", ctx.server.psuLevel},
            {"psuMaxKW", ctx.server.psuMaxKW},
            {"breakerTripped", ctx.server.breakerTripped},
            {"coolingFansInstalled", ctx.server.coolingFansInstalled},
            {"burntFans", ctx.server.burntFans},
            {"radiatorLevel", ctx.server.radiatorLevel},
            {"currentTempC", ctx.server.currentTempC},
            {"dustLevel", ctx.server.dustLevel},
            {"spareFuses", ctx.server.spareFuses},
            {"thermalPasteTubes", ctx.server.thermalPasteTubes},
            {"fiberPatchKits", ctx.server.fiberPatchKits},
            {"contractsCancelled", ctx.server.contractsCancelled},
            {"activeShortage", static_cast<int>(ctx.server.activeShortage)},
            {"tomorrowShortage", static_cast<int>(ctx.server.tomorrowShortage)},
            {"unlockedHardwareNoticeMask", ctx.server.unlockedHardwareNoticeMask},
            {"currentJobIndex", ctx.server.currentJobIndex},
            {"jobRequestsCompleted", ctx.server.jobRequestsCompleted},
            {"totalRequestsIn", ctx.server.totalRequestsIn},
            {"pendingDeliveryCrates", ctx.server.pendingDeliveryCrates},
            {"inTransitOrders", inTransit},
            {"deliveredCrates", delivered},
            {"fiberLoose", ctx.server.fiberLoose},
            {"coolTuningBonusTimer", ctx.server.coolTuningBonusTimer},
            {"thermalPasteShieldTimer", ctx.server.thermalPasteShieldTimer},
            {"cableBoostTimer", ctx.server.cableBoostTimer},
            {"luckyClockTimer", ctx.server.luckyClockTimer},
            {"helpdeskCompleted", ctx.server.helpdeskCompleted},
            {"hackerBreachActive", ctx.server.hackerBreachActive},
            {"hackerCooldownTimer", ctx.server.hackerCooldownTimer},
            {"hackerAttacksDefended", ctx.server.hackerAttacksDefended},
            {"clusters", clusters}
        };

        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        ofs << j.dump(2);
        return ofs.good();
    } catch (...) {
        return false;
    }
}

bool LoadGameFromDisk(GameContext& ctx, const std::string& path) {
    try {
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs.is_open()) return false;
        json j;
        ifs >> j;
        if (!j.is_object() || j.value("version", 0) < 1) return false;

        // Reset clean baseline before applying serialized snapshot
        InitWorld(ctx.world, ctx.tech);
        InitTraffic(ctx.world);
        InitServerSim(ctx.server);
        InitLifeSim(ctx.tech, ctx.economy);
        InitProgression(ctx.progression);
        InitCampaign(ctx.campaign);

        if (j.contains("profile")) {
            const auto& p = j["profile"];
            ctx.profile.characterId = std::clamp(p.value("characterId", 0), 0, 5);
            ctx.profile.playerName = p.value("playerName", std::string("Alex"));
            ctx.profile.datacenterName = p.value("datacenterName", std::string("NEXUS LABS"));
            ctx.profile.difficulty = static_cast<DifficultyLevel>(std::clamp(p.value("difficulty", 1), 0, 2));
            ctx.profile.spouseId = std::clamp(p.value("spouseId", 0), 0, 3);
            ctx.profile.spouseName = p.value("spouseName", std::string(GetSpouseArchetype(ctx.profile.spouseId).defaultName));
            if (ctx.profile.playerName.empty()) ctx.profile.playerName = "Alex";
            if (ctx.profile.datacenterName.empty()) ctx.profile.datacenterName = "NEXUS LABS";
            if (ctx.profile.spouseName.empty()) ctx.profile.spouseName = GetSpouseArchetype(ctx.profile.spouseId).defaultName;
        }

        if (j.contains("world")) {
            const auto& w = j["world"];
            const int sc = std::clamp(w.value("activeScene", 0), 0, 5);
            ctx.world.activeScene = static_cast<SceneId>(sc);
            ctx.world.datacenterRoomTier = std::clamp(w.value("datacenterRoomTier", 1), 1, 4);
            ctx.world.timeOfDay01 = std::clamp(w.value("timeOfDay01", 0.34f), 0.0f, 0.999f);
            ctx.world.weather = static_cast<WorldState::WeatherKind>(std::clamp(w.value("weather", 0), 0, 3));
            ctx.world.weatherTimer = std::max(10.0f, w.value("weatherTimer", 135.0f));
        }

        if (j.contains("tech")) {
            const auto& t = j["tech"];
            ctx.tech.pos.x = t.value("x", ctx.tech.pos.x);
            ctx.tech.pos.y = t.value("y", ctx.tech.pos.y);
            ctx.tech.facing = static_cast<FacingDir>(std::clamp(t.value("facing", 2), 0, 3));
            ctx.tech.health = std::clamp(t.value("health", 100.0f), 10.0f, 100.0f);
            ctx.tech.hunger = std::clamp(t.value("hunger", 88.0f), 0.0f, 100.0f);
            ctx.tech.energy = std::clamp(t.value("energy", 92.0f), 0.0f, 100.0f);
            ctx.tech.stressNoise = std::clamp(t.value("stressNoise", 10.0f), 0.0f, 100.0f);
            ctx.tech.mood = std::clamp(t.value("mood", 82.0f), 0.0f, 100.0f);
            ctx.tech.stamina = std::clamp(t.value("stamina", 100.0f), 0.0f, 100.0f);
            ctx.tech.totalSprintDistPx = std::max(0.0f, t.value("totalSprintDistPx", 0.0f));
            ctx.tech.opsStreakCount = std::max(0, t.value("opsStreakCount", 0));
            ctx.tech.catPetsCount = std::max(0, t.value("catPetsCount", 0));
            ctx.tech.chronicStrain = std::clamp(t.value("chronicStrain", 0.0f), 0.0f, 100.0f);
            ctx.tech.ergoClearanceTimer = std::max(0.0f, t.value("ergoClearanceTimer", 0.0f));
            ctx.tech.heldItem = static_cast<HeldItemKind>(std::clamp(t.value("heldItem", 0), 0, 3));
            ctx.tech.selectedInvSlot = std::clamp(t.value("selectedInvSlot", 0), 0, kMaxInventorySlots - 1);
            if (t.contains("inventory") && t["inventory"].is_array()) {
                for (int i = 0; i < kMaxInventorySlots; ++i) {
                    ctx.tech.inventory[static_cast<size_t>(i)] = InventorySlot{};
                }
                const size_t nInv = std::min<size_t>(kMaxInventorySlots, t["inventory"].size());
                for (size_t i = 0; i < nInv; ++i) {
                    const auto& js = t["inventory"][i];
                    const int k = std::clamp(js.value("kind", 0), 0, static_cast<int>(InventoryItemKind::COUNT) - 1);
                    const int c = std::clamp(js.value("count", 0), 0, 1);
                    ctx.tech.inventory[i].kind = (c > 0 && k > 0) ? static_cast<InventoryItemKind>(k) : InventoryItemKind::NONE;
                    ctx.tech.inventory[i].count = (ctx.tech.inventory[i].kind != InventoryItemKind::NONE) ? 1 : 0;
                }
            }
            if (t.contains("carriedOrder") && t["carriedOrder"].is_object()) {
                const auto& co = t["carriedOrder"];
                ctx.tech.carriedOrder.kind = static_cast<PendingUpgradeKind>(std::clamp(co.value("kind", 0), 0, 11));
                ctx.tech.carriedOrder.clusterIdx = std::clamp(co.value("clusterIdx", 0), 0, 2);
                ctx.tech.carriedOrder.label = co.value("label", std::string());
                ctx.tech.carriedOrder.etaSec = std::max(0.0f, co.value("etaSec", 0.0f));
            }
            if (t.contains("gear")) {
                const auto& g = t["gear"];
                ctx.tech.gear.runningShoesLv = std::clamp(g.value("runningShoesLv", 0), 0, 2);
                ctx.tech.gear.electricDriverLv = std::clamp(g.value("electricDriverLv", 0), 0, 2);
                ctx.tech.gear.ancHeadphones = g.value("ancHeadphones", false);
                ctx.tech.gear.ergonomicChair = g.value("ergonomicChair", false);
            }
        }

        if (j.contains("economy")) {
            const auto& e = j["economy"];
            ctx.economy.companyMoney = e.value("companyMoney", 420.0);
            ctx.economy.companyDebt = std::max(0.0, e.value("companyDebt", 0.0));
            ctx.economy.personalMoney = e.value("personalMoney", 180.0);
            ctx.economy.salaryRateFraction = e.value("salaryRateFraction", 0.22f);
            ctx.economy.shiftRevenueAccum = e.value("shiftRevenueAccum", 0.0);
            ctx.economy.shiftTimer = e.value("shiftTimer", 0.0f);
            ctx.economy.shiftActionCount = std::max(0, e.value("shiftActionCount", 0));
            ctx.economy.shiftPerformanceScore = std::clamp(e.value("shiftPerformanceScore", 0.0f), 0.0f, 100.0f);
            ctx.economy.lastShiftGrade = static_cast<char>(e.value("lastShiftGrade", static_cast<int>('-')));
            ctx.economy.lastShiftPayout = std::max(0.0, e.value("lastShiftPayout", 0.0));
            ctx.economy.dayNumber = std::max(1, e.value("dayNumber", 1));
            ctx.economy.bossGrantStage = std::clamp(e.value("bossGrantStage", 0), 0, 3);
            ctx.economy.lastKioskBoostDay = e.value("lastKioskBoostDay", 0);
            ctx.economy.familyHappiness = std::clamp(e.value("familyHappiness", 82.0f), 0.0f, 100.0f);
            ctx.economy.rentDueAmount = e.value("rentDueAmount", 80.0f);
            ctx.economy.lateRentFees = std::max(0.0f, e.value("lateRentFees", 0.0f));
            ctx.economy.rentTimerSec = e.value("rentTimerSec", 270.0f);
            ctx.economy.rentOverdue = e.value("rentOverdue", false);
            ctx.economy.homeUpgradeTier = std::clamp(e.value("homeUpgradeTier", 1), 1, 4);
            ctx.economy.groceriesStock = std::max(0, e.value("groceriesStock", 2));
            ctx.economy.daysSinceHomeVisit = std::max(0, e.value("daysSinceHomeVisit", 0));
            ctx.economy.homeHarmonyTimer = std::max(0.0f, e.value("homeHarmonyTimer", 0.0f));
            ctx.economy.bossStandupPending = e.value("bossStandupPending", false);
            ctx.economy.bossStandupBonusTimer = std::max(0.0f, e.value("bossStandupBonusTimer", 0.0f));
            ctx.economy.lastStandupDay = std::max(0, e.value("lastStandupDay", 0));
            ctx.economy.marcusShortageBypassUsedToday = e.value("marcusShortageBypassUsedToday", false);
            ctx.economy.marcusDailyDealKind = std::clamp(e.value("marcusDailyDealKind", 0), 0, 2);
            ctx.economy.marcusDailyDealUsedToday = e.value("marcusDailyDealUsedToday", false);
            ctx.economy.samDailySpecialIdx = std::clamp(e.value("samDailySpecialIdx", 0), 0, 3);
            ctx.economy.samCouponClaimedToday = e.value("samCouponClaimedToday", false);
            ctx.economy.samDiscountActive = e.value("samDiscountActive", false);
            ctx.ui.displayCorpMoney = ctx.economy.companyMoney;
            ctx.ui.displayPersMoney = ctx.economy.personalMoney;
            if (e.contains("messages") && e["messages"].is_array()) {
                ctx.economy.messages.clear();
                for (const auto& m : e["messages"]) {
                    ctx.economy.messages.push_back({
                        m.value("sender", GetSpouseDisplayName(ctx.profile)),
                        m.value("text", std::string()),
                        m.value("positive", true)
                    });
                }
            }
        }

        if (j.contains("server")) {
            const auto& s = j["server"];
            ctx.server.uplinkLevel = std::max(1, s.value("uplinkLevel", 1));
            ctx.server.uplinkMaxReqPerSec = s.value("uplinkMaxReqPerSec", ctx.server.uplinkMaxReqPerSec);
            ctx.server.bufferTokens = s.value("bufferTokens", ctx.server.bufferTokens);
            ctx.server.bufferCapacity = s.value("bufferCapacity", ctx.server.bufferCapacity);
            ctx.server.bufferRefillRate = s.value("bufferRefillRate", ctx.server.bufferRefillRate);
            ctx.server.tokenizerLevel = std::clamp(s.value("tokenizerLevel", 1), 1, 6);
            ctx.server.batchSlotLevel = std::clamp(s.value("batchSlotLevel", 1), 1, 4);
            ctx.server.tokenizerMaxReqPerSec = s.value("tokenizerMaxReqPerSec", ctx.server.tokenizerMaxReqPerSec);
            ctx.server.psuLevel = std::clamp(s.value("psuLevel", 1), 1, 8);
            ctx.server.psuMaxKW = s.value("psuMaxKW", ctx.server.psuMaxKW);
            ctx.server.breakerTripped = s.value("breakerTripped", false);
            ctx.server.coolingFansInstalled = std::clamp(s.value("coolingFansInstalled", 2), 1, 8);
            ctx.server.burntFans = std::clamp(s.value("burntFans", 0), 0, std::max(0, ctx.server.coolingFansInstalled - 1));
            ctx.server.radiatorLevel = std::max(1, s.value("radiatorLevel", 1));
            ctx.server.currentTempC = s.value("currentTempC", 43.0f);
            ctx.server.dustLevel = std::clamp(s.value("dustLevel", 0.0f), 0.0f, 1.0f);
            ctx.server.spareFuses = std::max(0, s.value("spareFuses", 2));
            ctx.server.thermalPasteTubes = std::max(0, s.value("thermalPasteTubes", 2));
            ctx.server.fiberPatchKits = std::max(0, s.value("fiberPatchKits", 2));
            ctx.server.contractsCancelled = std::max(0, s.value("contractsCancelled", 0));
            ctx.server.activeShortage = static_cast<SupplyShortageKind>(std::clamp(s.value("activeShortage", 0), 0, 4));
            ctx.server.tomorrowShortage = static_cast<SupplyShortageKind>(std::clamp(s.value("tomorrowShortage", 0), 0, 4));
            ctx.server.unlockedHardwareNoticeMask = s.value("unlockedHardwareNoticeMask", 0u);
            ctx.server.totalRequestsIn = s.value("totalRequestsIn", 0.0f);
            ctx.server.pendingDeliveryCrates = std::max(0, s.value("pendingDeliveryCrates", 0));
            ctx.server.inTransitOrders.clear();
            if (s.contains("inTransitOrders") && s["inTransitOrders"].is_array()) {
                for (const auto& jo : s["inTransitOrders"]) {
                    ctx.server.inTransitOrders.push_back({
                        static_cast<PendingUpgradeKind>(std::clamp(jo.value("kind", 0), 0, 11)),
                        std::clamp(jo.value("clusterIdx", 0), 0, 2),
                        jo.value("label", std::string("Hardware Module")),
                        std::max(0.0f, jo.value("etaSec", 1.0f))
                    });
                }
            }
            ctx.server.deliveredCrates.clear();
            if (s.contains("deliveredCrates") && s["deliveredCrates"].is_array()) {
                for (const auto& jo : s["deliveredCrates"]) {
                    ctx.server.deliveredCrates.push_back({
                        static_cast<PendingUpgradeKind>(std::clamp(jo.value("kind", 0), 0, 11)),
                        std::clamp(jo.value("clusterIdx", 0), 0, 2),
                        jo.value("label", std::string("Hardware Module")),
                        0.0f
                    });
                }
            }
            // Legacy save fallback: convert old pendingDeliveryCrates integer into concrete crate orders
            while (static_cast<int>(ctx.server.deliveredCrates.size()) < ctx.server.pendingDeliveryCrates) {
                ctx.server.deliveredCrates.push_back({PendingUpgradeKind::INSTALL_CRATE, 0, "Server Core Crate", 0.0f});
            }
            ctx.server.pendingDeliveryCrates = static_cast<int>(ctx.server.deliveredCrates.size());
            ctx.server.fiberLoose = s.value("fiberLoose", false);
            ctx.server.coolTuningBonusTimer = std::max(0.0f, s.value("coolTuningBonusTimer", 0.0f));
            ctx.server.thermalPasteShieldTimer = std::max(0.0f, s.value("thermalPasteShieldTimer", 0.0f));
            ctx.server.cableBoostTimer = std::max(0.0f, s.value("cableBoostTimer", 0.0f));
            ctx.server.luckyClockTimer = std::max(0.0f, s.value("luckyClockTimer", 0.0f));
            ctx.server.helpdeskCompleted = std::max(0, s.value("helpdeskCompleted", 0));
            ctx.server.hackerBreachActive = s.value("hackerBreachActive", false);
            ctx.server.hackerCooldownTimer = std::max(10.0f, s.value("hackerCooldownTimer", 115.0f));
            ctx.server.hackerAttacksDefended = std::max(0, s.value("hackerAttacksDefended", 0));

            const auto& contracts = GetContracts();
            const int jobIdx = std::clamp(s.value("currentJobIndex", 0), 0, static_cast<int>(contracts.size()) - 1);
            ctx.server.currentJobIndex = jobIdx;
            ctx.server.jobName = contracts[static_cast<size_t>(jobIdx)].name;
            ctx.server.tokensPerReq = contracts[static_cast<size_t>(jobIdx)].tokensPerReq;
            ctx.server.billingRatePerTok = contracts[static_cast<size_t>(jobIdx)].ratePerToken;
            ctx.server.jobRequestsTarget = static_cast<float>(contracts[static_cast<size_t>(jobIdx)].targetRequests);
            ctx.server.jobRequestsCompleted = s.value("jobRequestsCompleted", 0.0f);

            if (s.contains("clusters") && s["clusters"].is_array()) {
                for (size_t i = 0; i < std::min<size_t>(3, s["clusters"].size()); ++i) {
                    const auto& jc = s["clusters"][i];
                    auto& cl = ctx.server.clusters[i];
                    cl.unlocked = jc.value("unlocked", i == 0);
                    cl.installedCores = std::clamp(jc.value("installedCores", i == 0 ? 2 : 0), 0, cl.maxCores);
                    cl.damagedCores = std::clamp(jc.value("damagedCores", 0), 0, std::max(0, cl.installedCores - 1));
                    cl.hbmLevel = std::max(1, jc.value("hbmLevel", 1));
                    cl.hbmMaxTokPerSec = jc.value("hbmMaxTokPerSec", cl.hbmMaxTokPerSec);
                    cl.clockLevel = std::max(1, jc.value("clockLevel", 1));
                    cl.clockGHz = jc.value("clockGHz", cl.clockGHz);
                    cl.queueTokens = jc.value("queueTokens", 0.0f);
                    cl.queueCapacity = jc.value("queueCapacity", cl.queueCapacity);
                }
            }
        }

        if (j.contains("progression")) {
            const auto& pr = j["progression"];
            ctx.progression.unlockedAchievementsMask = pr.value("unlockedAchievementsMask", 0u);
            ctx.progression.seenTutorialsMask = pr.value("seenTutorialsMask", 0u);
            ctx.progression.upgradesBought = std::max(0, pr.value("upgradesBought", 0));
            ctx.progression.cratesInstalled = std::max(0, pr.value("cratesInstalled", 0));
            ctx.progression.maintenanceDone = std::max(0, pr.value("maintenanceDone", 0));
            ctx.progression.contractsCompleted = std::max(0, pr.value("contractsCompleted", 0));
            ctx.progression.rentsPaidOnTime = std::max(0, pr.value("rentsPaidOnTime", 0));
            ctx.progression.minigamesMastered = std::max(0, pr.value("minigamesMastered", 0));
            ctx.progression.maxThroughputTok = std::max(0.0f, pr.value("maxThroughputTok", 0.0f));
            ctx.progression.celebratedMissionStepsMask = pr.value("celebratedMissionStepsMask", 0u);
        }

        if (j.contains("campaign") && j["campaign"].is_object()) {
            const auto& c = j["campaign"];
            ctx.campaign.chapter = std::clamp(c.value("chapter", 1), 1, 6);
            ctx.campaign.campaignCompleted = c.value("campaignCompleted", false);
            ctx.campaign.endlessModeActive = c.value("endlessModeActive", false);
            ctx.campaign.prestigeLevel = std::max(0, c.value("prestigeLevel", 0));
            ctx.campaign.endlessContractCycle = std::max(0, c.value("endlessContractCycle", 0));
            ctx.campaign.reputationStars = std::clamp(c.value("reputationStars", 0), 0, 5);
            ctx.campaign.equippedModCount = std::clamp(c.value("equippedModCount", 0), 0, 4);
            if (c.contains("equippedMods") && c["equippedMods"].is_array()) {
                for (size_t i = 0; i < std::min<size_t>(4, c["equippedMods"].size()); ++i) {
                    ctx.campaign.equippedMods[i] = c["equippedMods"][i].get<int>();
                }
            }
            if (c.contains("draftPool") && c["draftPool"].is_array()) {
                for (size_t i = 0; i < std::min<size_t>(3, c["draftPool"].size()); ++i) {
                    ctx.campaign.draftPool[i] = c["draftPool"][i].get<int>();
                }
            }
            ctx.campaign.modDraftReady = c.value("modDraftReady", false);
            ctx.campaign.contractSla01 = std::clamp(c.value("contractSla01", 1.0f), 0.0f, 1.0f);
            ctx.campaign.goldSlaContracts = std::max(0, c.value("goldSlaContracts", 0));
            ctx.campaign.todayForecast = static_cast<DailyForecastKind>(
                std::clamp(c.value("todayForecast", 0), 0, static_cast<int>(DailyForecastKind::COUNT) - 1));
            ctx.campaign.tomorrowForecast = static_cast<DailyForecastKind>(
                std::clamp(c.value("tomorrowForecast", 1), 0, static_cast<int>(DailyForecastKind::COUNT) - 1));
            ctx.campaign.chapterClimaxDone = c.value("chapterClimaxDone", false);
            ctx.campaign.allTimePeakTokPerSec = std::max(0.0f, c.value("allTimePeakTokPerSec", 0.0f));
            ctx.campaign.dayStreakCount = std::max(0, c.value("dayStreakCount", 0));
            ctx.campaign.seenDilemmasMask = c.value("seenDilemmasMask", 0u);
            ctx.campaign.epilogueFlagsMask = c.value("epilogueFlagsMask", 0u);
            ctx.campaign.lastDilemmaDay = std::max(0, c.value("lastDilemmaDay", 0));
            ctx.campaign.mortgagePaidOff = c.value("mortgagePaidOff", ctx.economy.homeUpgradeTier >= 4);
            ctx.campaign.totalDilemmasResolved = std::max(0, c.value("totalDilemmasResolved", 0));
            if (c.contains("bonds") && c["bonds"].is_array()) {
                const size_t nBonds = std::min<size_t>(static_cast<size_t>(NpcBondId::COUNT), c["bonds"].size());
                for (size_t i = 0; i < nBonds; ++i) {
                    ctx.campaign.bonds[i].xp = std::max(0, c["bonds"][i].value("xp", 0));
                    ctx.campaign.bonds[i].heartLevel = std::clamp(c["bonds"][i].value("heartLevel", 1), 1, 5);
                }
            }
        }
        ResetTodayLedger(ctx);

        // Rebuild datacenter rack props for unlocked clusters C2/C3 & home decor tiers if needed
        RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
        RebuildHomeTier(ctx.world, ctx.economy.homeUpgradeTier);
        for (auto& npc : ctx.world.npcs) {
            if (npc.role == NpcRole::FAMILY_PARTNER) {
                npc.name = fmt::format("{} ({})", GetSpouseDisplayName(ctx.profile), GetSpouseArchetype(ctx.profile.spouseId).title);
                npc.promptText = fmt::format("Spend Time with {} [E]", GetSpouseDisplayName(ctx.profile));
            }
        }
        for (auto& prop : ctx.world.props) {
            if (prop.scene == SceneId::INTERIOR_HOME && prop.action == InteractAction::TALK_FAMILY &&
                prop.promptText.find("Desk") != std::string::npos) {
                prop.promptText = fmt::format("{}'s Desk [E]", GetSpouseDisplayName(ctx.profile));
            }
        }
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
        ctx.ui.activeModal = ActiveModal::NONE;
        return true;
    } catch (...) {
        return false;
    }
}

void RefreshSaveSummary(SaveSummary& out, const std::string& path) {
    out = SaveSummary{};
    try {
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs.is_open()) return;
        json j;
        ifs >> j;
        if (!j.is_object() || !j.contains("profile") || !j.contains("economy")) return;
        out.exists = true;
        out.characterId = std::clamp(j["profile"].value("characterId", 0), 0, 5);
        out.playerName = j["profile"].value("playerName", std::string("Alex"));
        out.datacenterName = j["profile"].value("datacenterName", std::string("NEXUS LABS"));
        out.difficulty = static_cast<DifficultyLevel>(std::clamp(j["profile"].value("difficulty", 1), 0, 2));
        out.spouseId = std::clamp(j["profile"].value("spouseId", 0), 0, 3);
        out.spouseName = j["profile"].value("spouseName", std::string(GetSpouseArchetype(out.spouseId).defaultName));
        out.dayNumber = std::max(1, j["economy"].value("dayNumber", 1));
        out.companyMoney = j["economy"].value("companyMoney", 0.0);
        out.personalMoney = j["economy"].value("personalMoney", 0.0);
    } catch (...) {
        out = SaveSummary{};
    }
}

bool SaveSettingsToDisk(const SettingsState& settings, bool borderlessFullscreen, const std::string& path) {
    try {
        json j = {
            {"bgmVolume", std::clamp(settings.bgmVolume, 0.0f, 1.0f)},
            {"sfxVolume", std::clamp(settings.sfxVolume, 0.0f, 1.0f)},
            {"autoAdvanceStory", settings.autoAdvanceStory},
            {"tutorialChatsEnabled", settings.tutorialChatsEnabled},
            {"storyWaitForConfirm", settings.storyWaitForConfirm},
            {"borderlessFullscreen", borderlessFullscreen}
        };
        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        ofs << j.dump(2);
        return ofs.good();
    } catch (...) {
        return false;
    }
}

bool LoadSettingsFromDisk(SettingsState& settings, bool& borderlessFullscreen, const std::string& path) {
    try {
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs.is_open()) return false;
        json j;
        ifs >> j;
        if (!j.is_object()) return false;
        settings.bgmVolume = std::clamp(j.value("bgmVolume", 0.65f), 0.0f, 1.0f);
        settings.sfxVolume = std::clamp(j.value("sfxVolume", 0.85f), 0.0f, 1.0f);
        settings.autoAdvanceStory = j.value("autoAdvanceStory", false);
        settings.tutorialChatsEnabled = j.value("tutorialChatsEnabled", true);
        settings.storyWaitForConfirm = j.value("storyWaitForConfirm", true);
        borderlessFullscreen = j.value("borderlessFullscreen", borderlessFullscreen);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace yit
