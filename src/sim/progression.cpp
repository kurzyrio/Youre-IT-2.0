#include "progression.hpp"
#include "sim.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <cmath>

namespace yit {

namespace {

constexpr size_t kAchCount = static_cast<size_t>(AchievementId::COUNT);

uint32_t AchBit(AchievementId id) {
    return 1u << static_cast<uint32_t>(static_cast<int>(id));
}

uint32_t TutBit(TutorialId id) {
    return 1u << static_cast<uint32_t>(static_cast<int>(id));
}

std::string FormatRewardLabel(double corp, double pers) {
    if (corp > 0.5 && pers > 0.5) {
        return fmt::format("+${:.0f} Corp & +${:.0f} Pers", corp, pers);
    }
    if (corp > 0.5) {
        return fmt::format("+${:.0f} Corp", corp);
    }
    if (pers > 0.5) {
        return fmt::format("+${:.0f} Pers", pers);
    }
    return "Milestone Unlocked";
}

} // namespace

const std::array<AchievementDef, kAchCount>& GetAchievements() {
    static const std::array<AchievementDef, kAchCount> kList = {{
        {AchievementId::FIRST_BOOT,
         "First Boot",
         "Step inside your AI Datacenter HQ",
         25.0, 0.0,
         "We are officially live inside the Server Hall! Time to build an AI powerhouse!"},

        {AchievementId::PIPELINE_INSPECTOR,
         "Circuit Whisperer",
         "Inspect a Server Rack schematic",
         20.0, 0.0,
         "Every packet, queue slot, and thermal sensor laid out crystal clear!"},

        {AchievementId::HARDWARE_SHOPPER,
         "Hardware Tinkerer",
         "Purchase your first server upgrade",
         30.0, 0.0,
         "Fresh silicon installed! Watch that token throughput climb!"},

        {AchievementId::CRATE_RUNNER,
         "Heavy Lifter",
         "Deliver and install a Hardware Crate",
         0.0, 25.0,
         "Nothing beats hands-on rack assembly - plus a nice personal bonus!"},

        {AchievementId::COOL_OPERATOR,
         "Dust Buster",
         "Clean radiator, crimp fiber, or reset breaker",
         0.0, 20.0,
         "Crisis handled! Clean airflow and solid cabling keep uptime green."},

        {AchievementId::CONTRACT_CLOSER,
         "First Delivery",
         "Complete your first AI workload contract",
         40.0, 20.0,
         "Contract delivered ahead of schedule! The clients are thrilled!"},

        {AchievementId::DUAL_CLUSTER,
         "Dual Cluster Ops",
         "Unlock Compute Cluster C2",
         60.0, 0.0,
         "Cluster C2 is humming! We just doubled our parallel compute lanes!"},

        {AchievementId::TRIPLE_THREAT,
         "Full Rack Architect",
         "Unlock Compute Cluster C3",
         100.0, 0.0,
         "All three clusters C1, C2, and C3 online! True datacenter mastery!"},

        {AchievementId::HIGH_THROUGHPUT,
         "Token Storm",
         "Reach 150+ TOK/s live server output",
         50.0, 0.0,
         "Over 150 tokens per second streaming cleanly - this rack is flying!"},

        {AchievementId::FAMILY_FIRST,
         "Home Sweet Home",
         "Pay home rent on time without going overdue",
         0.0, 30.0,
         "Rent settled right on schedule! Maya is smiling and mood is soaring."},

        {AchievementId::GEAR_HEAD,
         "Pro Kit Equipped",
         "Buy any Personal Gear item at ByteMart",
         0.0, 20.0,
         "Upgraded my daily work gear! Shifts are going to feel so much smoother."},

        {AchievementId::SELF_CARE,
         "Healthy Habits",
         "Use the Clinic Vitals Kiosk or sleep in Home Bed",
         0.0, 15.0,
         "Taking care of myself pays off! Rested technicians work way faster."},

        {AchievementId::CTO_FAVORITE,
         "Executive Backing",
         "Claim a capital grant from Mr. Hale (CTO)",
         35.0, 0.0,
         "Mr. Hale signed off on our capital grant! Let's put it straight into hardware."},

        {AchievementId::TYCOON_DAY_5,
         "Seasoned Ops Lead",
         "Reach Day 5 with positive Corp & Personal cash",
         100.0, 50.0,
         "Day 5 and thriving on both ledgers! You really are IT around here!"},

        {AchievementId::FIREWALL_GUARDIAN,
         "Firewall Guardian",
         "Repel Zero-Day Vex in Counter-Hack defense",
         45.0, 30.0,
         "Intrusion purged! Zero-Day Vex won't siphon a cent from our token stream!"},

        {AchievementId::MINIGAME_ACE,
         "Precision Engineer",
         "Earn S-Rank Masterwork on 3 hardware minigames",
         50.0, 35.0,
         "Three S-Rank Masterwork builds! Steady hands build a legendary datacenter!"},

        {AchievementId::SPRINT_RUNNER,
         "Marathon Runner",
         "Sprint 500m across the city and datacenter",
         0.0, 25.0,
         "My sneakers are smoking! Sprinting cuts campus response times in half!"},

        {AchievementId::THERMAL_ARTISAN,
         "Thermal Artisan",
         "Complete a GPU Thermal Paste & Coldplate repaste",
         35.0, 20.0,
         "Mirror-smooth silver paste and diagonal torque! Temps are dropping like ice!"},

        {AchievementId::CABLE_ARCHITECT,
         "Cable Architect",
         "Detangle a 1U Switch Patch Bay cleanly",
         35.0, 20.0,
         "Zero spaghetti racks on my watch! Color-coded Cat8 links humming cleanly!"},

        {AchievementId::HOME_CHEF,
         "Home Chef",
         "Cook a fresh Stir-Fry meal on your Home Stove",
         0.0, 25.0,
         "Sizzling wok magic! Nothing beats a home-cooked dinner with Maya!"},

        {AchievementId::ON_CALL_HERO,
         "On-Call Hero",
         "Resolve 3 live City IT Helpdesk Tickets",
         75.0, 50.0,
         "The whole neighborhood counts on our IT crew now! Fast feet, fast fixes!"},

        {AchievementId::CAT_WHISPERER,
         "Cat Whisperer",
         "Pet Bit the Server Cat 5 times",
         0.0, 20.0,
         "Bit officially promoted me to Chief Scratch Officer! Best datacenter mascot ever!"}
    }};
    return kList;
}

void InitProgression(ProgressionState& prog) {
    prog = ProgressionState{};
}

bool IsAchievementUnlocked(const ProgressionState& prog, AchievementId id) {
    const int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(AchievementId::COUNT)) return false;
    return (prog.unlockedAchievementsMask & AchBit(id)) != 0u;
}

bool IsTutorialSeen(const ProgressionState& prog, TutorialId id) {
    const int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(TutorialId::COUNT)) return false;
    return (prog.seenTutorialsMask & TutBit(id)) != 0u;
}

int CountUnlockedAchievements(const ProgressionState& prog) {
    int count = 0;
    for (int i = 0; i < static_cast<int>(AchievementId::COUNT); ++i) {
        if ((prog.unlockedAchievementsMask & (1u << static_cast<uint32_t>(i))) != 0u) {
            ++count;
        }
    }
    return count;
}

void QueueStoryChat(ProgressionState& prog, const StoryChatEntry& entry) {
    if (!prog.chatActive) {
        prog.chatActive = true;
        prog.activeChat = entry;
        prog.activeChatTimer = entry.durationSec;
        return;
    }
    if (prog.chatQueue.size() >= 4) {
        prog.chatQueue.pop_front();
    }
    prog.chatQueue.push_back(entry);
}

void DismissActiveStoryChat(ProgressionState& prog) {
    if (!prog.chatQueue.empty()) {
        prog.activeChat = prog.chatQueue.front();
        prog.chatQueue.pop_front();
        prog.chatActive = true;
        prog.activeChatTimer = prog.activeChat.durationSec;
    } else {
        prog.chatActive = false;
        prog.activeChatTimer = 0.0f;
    }
}

bool TryUnlockAchievement(GameContext& ctx, AchievementId id, const AudioBank& audio) {
    const int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(AchievementId::COUNT)) return false;
    if (IsAchievementUnlocked(ctx.progression, id)) return false;

    const auto& def = GetAchievements()[static_cast<size_t>(idx)];
    ctx.progression.unlockedAchievementsMask |= AchBit(id);
    ctx.economy.companyMoney += def.rewardCorp;
    ctx.economy.personalMoney += def.rewardPers;

    const std::string rewardStr = FormatRewardLabel(def.rewardCorp, def.rewardPers);
    ctx.progression.banner.active = true;
    ctx.progression.banner.title = def.title;
    ctx.progression.banner.rewardText = rewardStr;
    ctx.progression.banner.maxTimer = 4.8f;
    ctx.progression.banner.timer = ctx.progression.banner.maxTimer;

    audio.PlayFanfare();

    // Cheerful character reaction Story Chat (Kairosoft Grand Gourmet milestone celebration!)
    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    const std::string speaker = ctx.profile.playerName.empty() ? "Alex" : ctx.profile.playerName;
    StoryChatEntry cheer;
    cheer.badgeTitle = fmt::format("ACHIEVEMENT: {} ({})", def.title, rewardStr);
    cheer.speaker = speaker;
    cheer.text = def.cheerLine;
    cheer.portraitId = cid;
    cheer.portraitExpr = 1; // Happy celebratory expression!
    cheer.isAchievement = true;
    cheer.durationSec = 6.5f;
    QueueStoryChat(ctx.progression, cheer);
    return true;
}

bool TriggerTutorial(GameContext& ctx, TutorialId id, const AudioBank& audio) {
    if (!ctx.settings.tutorialChatsEnabled) return false;
    const int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(TutorialId::COUNT)) return false;
    if (IsTutorialSeen(ctx.progression, id)) return false;

    ctx.progression.seenTutorialsMask |= TutBit(id);
    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    const std::string playerName = ctx.profile.playerName.empty() ? "Alex" : ctx.profile.playerName;

    StoryChatEntry tip;
    tip.badgeTitle = "TUTORIAL TIP";
    tip.isAchievement = false;
    tip.durationSec = 11.5f;

    switch (id) {
        case TutorialId::ENTER_DATACENTER:
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 1;
            tip.text = "Welcome to the Server Hall! Inspect a Rack [E] for live circuits, use the NOC Admin PC for upgrades, and service Breaker, Fiber & Radiator along the north wall.";
            break;
        case TutorialId::OPEN_SCHEMATIC:
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 0;
            tip.text = "Live 7-stage pipeline! Traffic flows Uplink -> Tokenizer -> Batch Queues -> Compute Clusters -> Billing ($ CORP). Watch out for 83C heat or PSU redlines!";
            break;
        case TutorialId::OPEN_ADMIN_PC:
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 0;
            tip.text = "Order parts with Company Money ($ CORP) on Tab 1 - couriers deliver crates to the Datacenter Drop Mat! Pick up each crate [E] and carry it to its Rack/Breaker/Fiber/Radiator to play its install minigame!";
            break;
        case TutorialId::OPEN_HARDWARE_SHOP:
            tip.speaker = "Sam (Hardware Clerk)";
            tip.portraitId = 13;
            tip.portraitExpr = 1;
            tip.text = "Welcome to Volt & Fin! Order bulk Core Crates with Company Money - they ship straight to your Datacenter Drop Mat so you can carry and bolt them in!";
            break;
        case TutorialId::OPEN_BYTEMART_DINER:
            tip.speaker = "Sam (ByteMart)";
            tip.portraitId = 13;
            tip.portraitExpr = 1;
            tip.text = "Food, coffee, and Personal Gear spend Personal Money ($ PERS). Keeping Mood HAPPY boosts walk speed +20%, repair speed +30%, and unlocks Overclock surges!";
            break;
        case TutorialId::OPEN_CLINIC:
            tip.speaker = "Dr. Elena Vance";
            tip.portraitId = 12;
            tip.portraitExpr = 0;
            tip.text = "Remember our Vitals Kiosk gives a FREE daily checkup once per day! Keep noise stress under 65% or burnout will cause repair fumbles and lock Overclocks.";
            break;
        case TutorialId::OPEN_FAMILY_HOME:
            tip.speaker = "Maya";
            tip.portraitId = 11;
            tip.portraitExpr = 1;
            tip.text = "Welcome home! Sleep in our bed to restore 100% Energy and advance to the next day, or open Family Phone [M] to pay rent on time and keep home happy.";
            break;
        case TutorialId::OPEN_BOSS_OFFICE:
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 1;
            tip.text = "Stop by whenever you hit a major request milestone! I sign off on capital grants for strong uptime, and we can always chat for a free stress-relief boost.";
            break;
        case TutorialId::FIRST_THERMAL_OR_BREAKER:
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 2;
            tip.text = "Hardware alarm! Walk to the Cooling Radiator [E] to blast dust away before 83C throttling hits, or flip the Main Breaker Panel [E] if power tripped!";
            break;
        case TutorialId::FIRST_FIBER_LOOSE:
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 2;
            tip.text = "Fiber uplink slipped -55%! Head to the Fiber Patch Panel on the top utility wall [E] to re-crimp the trunk cable back to full speed.";
            break;
        case TutorialId::FIRST_HACKER_BREACH:
            tip.badgeTitle = "CYBER BREACH ALERT";
            tip.speaker = "Zero-Day Vex (Hacker)";
            tip.portraitId = 14;
            tip.portraitExpr = 0;
            tip.text = "Nice little AI cluster you've got here! I'm slicing your Company earnings by 55% until you stop me at your NOC Admin PC or click [DEFEND BREACH]!";
            tip.durationSec = 10.5f;
            break;
        case TutorialId::FIRST_HELPDESK_TICKET:
            tip.badgeTitle = "ON-CALL IT TICKET";
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 1;
            tip.text = "A local neighbor needs urgent IT help! Hold [Shift] to Sprint (or hop the $3 Metro Bus at the SW Hub) to solve the ticket before the timer expires for big tips & Flow Streaks!";
            tip.durationSec = 10.5f;
            break;
        case TutorialId::SPRINT_INTRO:
            tip.badgeTitle = "SPRINT & STAMINA";
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 1;
            tip.text = "Nice burst! Holding [Shift] boosts sprint speed +55% using your foot Stamina bar. Speed Sneakers and Espresso make your sprint last much longer!";
            tip.durationSec = 7.5f;
            break;
        default:
            return false;
    }

    QueueStoryChat(ctx.progression, tip);
    audio.PlayClick();
    return true;
}

void UpdateProgression(GameContext& ctx, const AudioBank& audio, float dt) {
    auto& prog = ctx.progression;

    if (prog.banner.active) {
        prog.banner.timer = std::max(0.0f, prog.banner.timer - dt);
        if (prog.banner.timer <= 0.0f) {
            prog.banner.active = false;
        }
    }

    if (prog.chatActive) {
        prog.activeChatTimer -= dt;
        if (prog.activeChatTimer <= 0.0f) {
            DismissActiveStoryChat(prog);
        }
    }

    // Evaluate scene-entry and active-modal first-time triggers automatically when in gameplay
    if (ctx.appScreen == AppScreen::PLAYING && ctx.transition.phase == TransitionPhase::NONE) {
        NotifySceneEntered(ctx, ctx.world.activeScene, audio);
        if (ctx.ui.activeModal != ActiveModal::NONE) {
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
        }
    }

    // Track continuous telemetry & milestone checks
    if (ctx.server.outputTokPerSec > prog.maxThroughputTok) {
        prog.maxThroughputTok = ctx.server.outputTokPerSec;
    }
    if (ctx.server.outputTokPerSec >= 150.0f) {
        TryUnlockAchievement(ctx, AchievementId::HIGH_THROUGHPUT, audio);
    }
    if (ctx.server.clusters[1].unlocked) {
        TryUnlockAchievement(ctx, AchievementId::DUAL_CLUSTER, audio);
    }
    if (ctx.server.clusters[2].unlocked) {
        TryUnlockAchievement(ctx, AchievementId::TRIPLE_THREAT, audio);
    }
    if (ctx.economy.dayNumber >= 5 && ctx.economy.companyMoney > 0.0 && ctx.economy.personalMoney > 0.0) {
        TryUnlockAchievement(ctx, AchievementId::TYCOON_DAY_5, audio);
    }

    // First-time crisis tutorials
    if (ctx.server.currentTempC >= 80.0f || ctx.server.breakerTripped) {
        TriggerTutorial(ctx, TutorialId::FIRST_THERMAL_OR_BREAKER, audio);
    }
    if (ctx.server.fiberLoose) {
        TriggerTutorial(ctx, TutorialId::FIRST_FIBER_LOOSE, audio);
    }
    if (ctx.server.hackerBreachActive) {
        TriggerTutorial(ctx, TutorialId::FIRST_HACKER_BREACH, audio);
    }
}

void NotifySceneEntered(GameContext& ctx, SceneId scene, const AudioBank& audio) {
    if (scene == SceneId::INTERIOR_DATACENTER) {
        TryUnlockAchievement(ctx, AchievementId::FIRST_BOOT, audio);
        TriggerTutorial(ctx, TutorialId::ENTER_DATACENTER, audio);
    } else if (scene == SceneId::INTERIOR_HOME) {
        TriggerTutorial(ctx, TutorialId::OPEN_FAMILY_HOME, audio);
    }
}

void NotifyModalOpened(GameContext& ctx, ActiveModal modal, const AudioBank& audio) {
    switch (modal) {
        case ActiveModal::SERVER_SCHEMATIC:
            TryUnlockAchievement(ctx, AchievementId::PIPELINE_INSPECTOR, audio);
            TriggerTutorial(ctx, TutorialId::OPEN_SCHEMATIC, audio);
            break;
        case ActiveModal::ADMIN_DESK:
            TriggerTutorial(ctx, TutorialId::OPEN_ADMIN_PC, audio);
            break;
        case ActiveModal::HARDWARE_SHOP:
            TriggerTutorial(ctx, TutorialId::OPEN_HARDWARE_SHOP, audio);
            break;
        case ActiveModal::RETAIL_DINER_SHOP:
        case ActiveModal::DINER_MENU:
        case ActiveModal::ESPRESSO_CAFE:
            TriggerTutorial(ctx, TutorialId::OPEN_BYTEMART_DINER, audio);
            break;
        case ActiveModal::CLINIC_DIALOG:
        case ActiveModal::CLINIC_KIOSK:
            TriggerTutorial(ctx, TutorialId::OPEN_CLINIC, audio);
            break;
        case ActiveModal::FAMILY_PHONE:
            TriggerTutorial(ctx, TutorialId::OPEN_FAMILY_HOME, audio);
            break;
        case ActiveModal::BOSS_OFFICE:
            TriggerTutorial(ctx, TutorialId::OPEN_BOSS_OFFICE, audio);
            break;
        default:
            break;
    }
}

void NotifyUpgradeBought(GameContext& ctx, const AudioBank& audio) {
    ctx.progression.upgradesBought += 1;
    TryUnlockAchievement(ctx, AchievementId::HARDWARE_SHOPPER, audio);
    if (ctx.server.clusters[1].unlocked) {
        TryUnlockAchievement(ctx, AchievementId::DUAL_CLUSTER, audio);
    }
    if (ctx.server.clusters[2].unlocked) {
        TryUnlockAchievement(ctx, AchievementId::TRIPLE_THREAT, audio);
    }
}

void NotifyCrateInstalled(GameContext& ctx, const AudioBank& audio) {
    ctx.progression.cratesInstalled += 1;
    TryUnlockAchievement(ctx, AchievementId::CRATE_RUNNER, audio);
}

void NotifyMaintenanceDone(GameContext& ctx, const AudioBank& audio) {
    ctx.progression.maintenanceDone += 1;
    TryUnlockAchievement(ctx, AchievementId::COOL_OPERATOR, audio);
}

void NotifyContractCompleted(GameContext& ctx, const AudioBank& audio) {
    ctx.progression.contractsCompleted += 1;
    TryUnlockAchievement(ctx, AchievementId::CONTRACT_CLOSER, audio);
}

void NotifyRentPaid(GameContext& ctx, bool wasOverdue, const AudioBank& audio) {
    if (!wasOverdue) {
        ctx.progression.rentsPaidOnTime += 1;
        TryUnlockAchievement(ctx, AchievementId::FAMILY_FIRST, audio);
    }
}

void NotifySelfCareUsed(GameContext& ctx, const AudioBank& audio) {
    TryUnlockAchievement(ctx, AchievementId::SELF_CARE, audio);
}

void NotifyPersonalGearBought(GameContext& ctx, const AudioBank& audio) {
    TryUnlockAchievement(ctx, AchievementId::GEAR_HEAD, audio);
}

void NotifyBossGrantClaimed(GameContext& ctx, const AudioBank& audio) {
    TryUnlockAchievement(ctx, AchievementId::CTO_FAVORITE, audio);
}

void NotifyHackerDefended(GameContext& ctx, const AudioBank& audio) {
    TryUnlockAchievement(ctx, AchievementId::FIREWALL_GUARDIAN, audio);
}

void NotifyMinigameCompleted(GameContext& ctx, int rank, const AudioBank& audio) {
    if (rank >= 3) {
        ctx.progression.minigamesMastered += 1;
        if (ctx.progression.minigamesMastered >= 3) {
            TryUnlockAchievement(ctx, AchievementId::MINIGAME_ACE, audio);
        }
    }
}

void NotifySprintDistance(GameContext& ctx, const AudioBank& audio) {
    if (ctx.tech.totalSprintDistPx >= 16000.0f) {
        TryUnlockAchievement(ctx, AchievementId::SPRINT_RUNNER, audio);
    }
}

void NotifyThermalRepasted(GameContext& ctx, const AudioBank& audio) {
    TryUnlockAchievement(ctx, AchievementId::THERMAL_ARTISAN, audio);
}

void NotifyCablesDetangled(GameContext& ctx, const AudioBank& audio) {
    TryUnlockAchievement(ctx, AchievementId::CABLE_ARCHITECT, audio);
}

void NotifyHomeMealCooked(GameContext& ctx, const AudioBank& audio) {
    TryUnlockAchievement(ctx, AchievementId::HOME_CHEF, audio);
}

void NotifyHelpdeskCompleted(GameContext& ctx, const AudioBank& audio) {
    if (ctx.server.helpdeskCompleted >= 3) {
        TryUnlockAchievement(ctx, AchievementId::ON_CALL_HERO, audio);
    }
}

void NotifyCatPetted(GameContext& ctx, const AudioBank& audio) {
    if (ctx.tech.catPetsCount >= 5) {
        TryUnlockAchievement(ctx, AchievementId::CAT_WHISPERER, audio);
    }
}

FlowObjective GetActiveFlowObjective(const GameContext& ctx) {
    if (ctx.server.hackerBreachActive) {
        return {
            "BREACH! Zero-Day Vex cutting Corp earnings -55% - Counter-Hack now!",
            TextureStyleSpec::SCHEM_RED,
            true,
            true
        };
    }
    if (ctx.server.breakerTripped) {
        return {
            "CRITICAL: Main Breaker tripped - Fix PCB Circuit Panel in Datacenter",
            TextureStyleSpec::SCHEM_RED,
            true,
            false
        };
    }
    if (ctx.server.currentTempC >= 80.0f || ctx.server.dustLevel >= 0.55f) {
        return {
            "HEAT ALERT: Radiator clogged - Blow out Dust at Cooling Fan Unit [E]",
            TextureStyleSpec::SCHEM_HEAT,
            true,
            false
        };
    }
    if (ctx.server.fiberLoose) {
        return {
            "UPLINK SLIP: Patch Fiber loose (-55%) - Re-crimp Fiber Panel [E]",
            TextureStyleSpec::SCHEM_AMBER,
            true,
            false
        };
    }
    if (ctx.server.helpdesk.active) {
        return {
            fmt::format("TICKET ({:.0f}s): {} - {}",
                        ctx.server.helpdesk.timeLeft, ctx.server.helpdesk.title, ctx.server.helpdesk.detail),
            TextureStyleSpec::SCHEM_TAB_CYAN,
            true,
            false
        };
    }
    if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
        const std::string pLbl = ctx.tech.carriedOrder.label.empty() ? "Hardware Crate" : ctx.tech.carriedOrder.label;
        return {
            fmt::format("INSTALL [{}]: Carry to {} [E] for install minigame",
                        pLbl, GetInstallStationName(ctx.tech.carriedOrder.kind)),
            TextureStyleSpec::SCHEM_GREEN,
            true,
            false
        };
    }
    if (!ctx.server.deliveredCrates.empty() || ctx.server.pendingDeliveryCrates > 0) {
        const std::string dLbl = ctx.server.deliveredCrates.empty()
                                 ? std::string("Hardware Crate")
                                 : ctx.server.deliveredCrates.front().label;
        const size_t cnt = std::max<size_t>(ctx.server.deliveredCrates.size(),
                                            static_cast<size_t>(std::max(0, ctx.server.pendingDeliveryCrates)));
        return {
            fmt::format("DELIVERED ({}): Pick up [{}] on Datacenter Drop Mat [E]", cnt, dLbl),
            TextureStyleSpec::SCHEM_TAB_CYAN,
            true,
            false
        };
    }
    if (!ctx.server.inTransitOrders.empty()) {
        const auto& nextOrd = ctx.server.inTransitOrders.front();
        return {
            fmt::format("COURIER EN ROUTE: [{}] arriving at Drop Mat in {:.0f}s",
                        nextOrd.label, std::max(1.0f, std::ceil(nextOrd.etaSec))),
            TextureStyleSpec::SCHEM_BLUE,
            false,
            false
        };
    }
    if (ctx.economy.rentOverdue) {
        return {
            fmt::format("RENT OVERDUE: Pay ${:.0f} Pers via Family Phone [M]", ctx.economy.rentDueAmount),
            TextureStyleSpec::SCHEM_AMBER,
            true,
            false
        };
    }
    if (ctx.economy.shiftActionCount <= 0) {
        return {
            "SHIFT IDLE ($0 Pay!): Upgrade Hardware, Service Fans/Circuits, or Inspect Racks",
            TextureStyleSpec::UI_AMBER_BTN,
            false,
            false
        };
    }
    if (ctx.world.activeScene != SceneId::INTERIOR_DATACENTER && ctx.progression.upgradesBought == 0) {
        return {
            "START OPS: Enter AI Datacenter HQ and tune your first hardware upgrade",
            TextureStyleSpec::SCHEM_BLUE,
            false,
            false
        };
    }
    if (ctx.tech.hunger < 28.0f || ctx.tech.energy < 24.0f) {
        return {
            "LOW VITALS: Grab a meal at ByteMart/Diner or sleep in Home Bed",
            TextureStyleSpec::SCHEM_AMBER,
            false,
            false
        };
    }
    if (!ctx.server.clusters[1].unlocked) {
        return {
            "FLOW: Tune upgrades at NOC Admin PC & unlock Cluster C2 for 2x throughput",
            TextureStyleSpec::SCHEM_BLUE,
            false,
            false
        };
    }
    if (!ctx.server.clusters[2].unlocked) {
        return {
            "FLOW: Scale Contracts & unlock Cluster C3 to complete your AI Rack Hall",
            TextureStyleSpec::SCHEM_VIOLET,
            false,
            false
        };
    }
    return {
        "OPS FLOW: Keep S-Rank Shifts active, upgrade Racks & repel Zero-Day Vex",
        TextureStyleSpec::SCHEM_GREEN,
        false,
        false
    };
}

} // namespace yit
