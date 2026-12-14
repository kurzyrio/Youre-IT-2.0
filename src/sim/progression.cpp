#include "progression.hpp"
#include "campaign.hpp"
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
    if (!entry.contextKey.empty()) {
        if (prog.chatActive && prog.activeChat.contextKey == entry.contextKey && prog.activeChat.text == entry.text) {
            return;
        }
        for (const auto& q : prog.chatQueue) {
            if (q.contextKey == entry.contextKey) return;
        }
    }
    if (!prog.chatActive && prog.storyChatCooldown <= 0.0f) {
        prog.chatActive = true;
        prog.activeChat = entry;
        prog.activeChatTimer = entry.durationSec;
        prog.storyTypewriterChars = 0.0f;
        prog.storyOpenGraceTimer = 0.35f;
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
        prog.storyTypewriterChars = 0.0f;
        prog.storyOpenGraceTimer = 0.35f;
        prog.storyChatCooldown = 0.0f;
    } else {
        prog.chatActive = false;
        prog.activeChatTimer = 0.0f;
        prog.storyTypewriterChars = 0.0f;
        prog.storyOpenGraceTimer = 0.0f;
        prog.storyChatCooldown = 3.5f; // Calm breather before next unprompted story popup
    }
}

void PruneStaleStoryQueue(GameContext& ctx) {
    auto isContextStillValid = [&](const std::string& key) -> bool {
        if (key.empty()) return true;
        if (key == "scene:datacenter") return ctx.world.activeScene == SceneId::INTERIOR_DATACENTER;
        if (key == "scene:home")       return ctx.world.activeScene == SceneId::INTERIOR_HOME;
        if (key == "scene:exterior")   return ctx.world.activeScene == SceneId::EXTERIOR_CITY;
        if (key == "crisis:breaker")   return ctx.server.breakerTripped || ctx.server.currentTempC >= 78.0f;
        if (key == "crisis:fiber")     return ctx.server.fiberLoose;
        if (key == "crisis:breach")    return ctx.server.hackerBreachActive;
        if (key == "crisis:ticket")    return ctx.server.helpdesk.active;
        if (key == "modal:schematic")  return ctx.ui.activeModal == ActiveModal::SERVER_SCHEMATIC;
        if (key == "modal:admin")      return ctx.ui.activeModal == ActiveModal::ADMIN_DESK;
        if (key == "modal:hardware")   return ctx.ui.activeModal == ActiveModal::HARDWARE_SHOP;
        if (key == "modal:shop")       return ctx.ui.activeModal == ActiveModal::RETAIL_DINER_SHOP ||
                                              ctx.ui.activeModal == ActiveModal::DINER_MENU ||
                                              ctx.ui.activeModal == ActiveModal::ESPRESSO_CAFE;
        if (key == "modal:clinic")     return ctx.ui.activeModal == ActiveModal::CLINIC_DIALOG ||
                                              ctx.ui.activeModal == ActiveModal::CLINIC_KIOSK;
        if (key == "modal:boss")       return ctx.ui.activeModal == ActiveModal::BOSS_OFFICE;
        return true;
    };

    auto& q = ctx.progression.chatQueue;
    for (auto it = q.begin(); it != q.end();) {
        if (!isContextStillValid(it->contextKey)) {
            it = q.erase(it);
        } else {
            ++it;
        }
    }
}

void ShowSyncedNpcDialogue(GameContext& ctx, const std::string& speaker, const std::string& text,
                           int portraitId, int expr, const std::string& badgeTitle,
                           const std::string& contextKey) {
    if (text.empty()) return;
    StoryChatEntry entry;
    entry.badgeTitle = badgeTitle.empty() ? "CONVERSATION" : badgeTitle;
    entry.speaker = speaker;
    entry.text = text;
    entry.portraitId = portraitId;
    entry.portraitExpr = expr;
    entry.isAchievement = false;
    entry.durationSec = 18.0f;
    entry.contextKey = contextKey;

    // Immediate interactive dialogue replaces cooldown so talking to an NPC responds right away!
    if (!ctx.progression.chatActive) {
        ctx.progression.storyChatCooldown = 0.0f;
    }
    QueueStoryChat(ctx.progression, entry);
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

    // Cheerful character reaction Story Chat ONLY when story feed is quiet (prevents double-stacking over tutorials!)
    if (!ctx.progression.chatActive && ctx.progression.chatQueue.empty()) {
        const int cid = std::clamp(ctx.profile.characterId, 0, 5);
        const std::string speaker = ctx.profile.playerName.empty() ? "Alex" : ctx.profile.playerName;
        StoryChatEntry cheer;
        cheer.badgeTitle = fmt::format("ACHIEVEMENT: {} ({})", def.title, rewardStr);
        cheer.speaker = speaker;
        cheer.text = FormatSpouseText(ctx.profile, def.cheerLine);
        cheer.portraitId = cid;
        cheer.portraitExpr = 1; // Happy celebratory expression!
        cheer.isAchievement = true;
        cheer.durationSec = 9.0f;
        QueueStoryChat(ctx.progression, cheer);
    }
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
    tip.durationSec = 18.0f;

    switch (id) {
        case TutorialId::ENTER_DATACENTER:
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 1;
            tip.contextKey = "scene:datacenter";
            tip.text = "Welcome to the Server Hall! Inspect Rack C1 [E] for live circuits, use the NOC Admin PC to order upgrades, and tend the Breaker, Fiber & Radiator along the north wall.";
            break;
        case TutorialId::OPEN_SCHEMATIC:
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 0;
            tip.contextKey = "modal:schematic";
            tip.text = "Live 7-stage telemetry! Traffic flows Uplink -> Tokenizer -> Batch Queues -> Compute Clusters -> Billing ($ CORP). Keep thermals under 83C and PSU out of the red.";
            break;
        case TutorialId::OPEN_ADMIN_PC:
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 0;
            tip.contextKey = "modal:admin";
            tip.text = "Order parts with Company Money ($ CORP) on Tab 1 - our courier drops crates on the Datacenter Drop Mat! Pick up each crate [E] and carry it to its exact glowing station to install it.";
            break;
        case TutorialId::OPEN_HARDWARE_SHOP:
            tip.speaker = "Sam (Hardware Clerk)";
            tip.portraitId = 13;
            tip.portraitExpr = 1;
            tip.contextKey = "modal:hardware";
            tip.text = "Welcome to Volt & Fin! Order bulk Core Crates and spare Fuses, Paste, or Fiber Kits with Company Money - couriers rush crates right to your Datacenter Drop Mat.";
            break;
        case TutorialId::OPEN_BYTEMART_DINER:
            tip.speaker = "Sam (ByteMart)";
            tip.portraitId = 13;
            tip.portraitExpr = 1;
            tip.contextKey = "modal:shop";
            tip.text = "Food, coffee, and Personal Gear spend Personal Money ($ PERS). Keeping Mood HAPPY boosts walk speed +20%, repair speed +30%, and unlocks Overclock surges!";
            break;
        case TutorialId::OPEN_CLINIC:
            tip.speaker = "Dr. Elena Vance";
            tip.portraitId = 12;
            tip.portraitExpr = 0;
            tip.contextKey = "modal:clinic";
            tip.text = "Our Vitals Kiosk offers a FREE daily checkup once per day! Keep noise stress under 65% so burnout never causes repair fumbles.";
            break;
        case TutorialId::OPEN_FAMILY_HOME:
            tip.speaker = GetSpouseDisplayName(ctx.profile);
            tip.portraitId = 11;
            tip.portraitExpr = 1;
            tip.contextKey = "scene:home";
            tip.text = fmt::format("{} Sleep in our bed to restore 100% Energy & wrap up the day, or open Family Phone [P] for messages and rent.",
                                   GetSpouseArchetype(ctx.profile.spouseId).homeGreeting);
            break;
        case TutorialId::OPEN_BOSS_OFFICE:
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 1;
            tip.contextKey = "modal:boss";
            tip.text = "Stop by whenever you hit a request milestone! I sign off on capital grants for strong uptime, and we can always chat for a free stress-relief boost.";
            break;
        case TutorialId::FIRST_THERMAL_OR_BREAKER:
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 2;
            tip.contextKey = "crisis:breaker";
            tip.text = "Hardware alarm! Walk to the Cooling Radiator [E] to blast dust away before 83C throttling hits, or flip the Main Breaker Panel [E] if power tripped!";
            break;
        case TutorialId::FIRST_FIBER_LOOSE:
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 2;
            tip.contextKey = "crisis:fiber";
            tip.text = "Fiber uplink slipped -55%! Head to the Fiber Patch Panel on the top utility wall [E] to re-crimp the trunk cable back to full speed.";
            break;
        case TutorialId::FIRST_HACKER_BREACH:
            tip.badgeTitle = "CYBER BREACH ALERT";
            tip.speaker = "Zero-Day Vex (Hacker)";
            tip.portraitId = 14;
            tip.portraitExpr = 0;
            tip.contextKey = "crisis:breach";
            tip.text = "Nice little AI cluster you've got here! I'm slicing your Company earnings by 55% until you stop me at your NOC Admin PC or click [DEFEND BREACH]!";
            tip.durationSec = 10.5f;
            break;
        case TutorialId::FIRST_HELPDESK_TICKET:
            tip.badgeTitle = "ON-CALL IT TICKET";
            tip.speaker = "Mr. Hale (CTO)";
            tip.portraitId = 10;
            tip.portraitExpr = 1;
            tip.contextKey = "crisis:ticket";
            tip.text = "A local neighbor needs urgent IT help! Hold [Shift] to Sprint (or hop the $3 Village Shuttle at the Bus Stop) to solve the ticket before the timer expires!";
            tip.durationSec = 10.5f;
            break;
        case TutorialId::SPRINT_INTRO:
            tip.badgeTitle = "SPRINT & STAMINA";
            tip.speaker = playerName;
            tip.portraitId = cid;
            tip.portraitExpr = 1;
            tip.text = "Nice burst! Holding [Shift] boosts sprint speed +55% using your Stamina bar. Sprint Runners and Espresso make your sprint last much longer!";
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

    if (prog.missionStepFlashTimer > 0.0f) {
        prog.missionStepFlashTimer = std::max(0.0f, prog.missionStepFlashTimer - dt);
    }

    if (prog.chatActive) {
        prog.storyOpenGraceTimer = std::max(0.0f, prog.storyOpenGraceTimer - dt);
        const float fullLen = static_cast<float>(prog.activeChat.text.size());
        const int prevChars = static_cast<int>(prog.storyTypewriterChars);
        prog.storyTypewriterChars = std::min(fullLen, prog.storyTypewriterChars + dt * 26.0f);
        const int curChars = static_cast<int>(prog.storyTypewriterChars);
        if (curChars > prevChars && (curChars % 3 == 0) && curChars < static_cast<int>(fullLen)) {
            audio.PlayVoiceBlip(prog.activeChat.portraitId, ctx.profile.spouseId);
        }

        // v4.0: Active NPC story/talking cards strictly wait for explicit user confirm (never drift out of sync!)
    } else {
        if (prog.storyChatCooldown > 0.0f) {
            prog.storyChatCooldown = std::max(0.0f, prog.storyChatCooldown - dt);
        }
        PruneStaleStoryQueue(ctx);
        if (prog.storyChatCooldown <= 0.0f && !prog.chatQueue.empty()) {
            prog.activeChat = prog.chatQueue.front();
            prog.chatQueue.pop_front();
            prog.chatActive = true;
            prog.activeChatTimer = prog.activeChat.durationSec;
            prog.storyTypewriterChars = 0.0f;
            prog.storyOpenGraceTimer = 0.35f;
        }
    }

    // Check Genshin-style Mission step completions -> play crisp harp chime once per step!
    if (ctx.appScreen == AppScreen::PLAYING) {
        const MissionTrackerView mv = BuildMissionTrackerView(ctx);
        bool anyNewStep = false;
        for (int i = 0; i < mv.stepCount; ++i) {
            if (mv.steps[static_cast<size_t>(i)].completed) {
                const uint32_t bit = 1u << static_cast<uint32_t>(std::min(30, (mv.missionNum - 1) * 4 + i));
                if ((prog.celebratedMissionStepsMask & bit) == 0u) {
                    prog.celebratedMissionStepsMask |= bit;
                    anyNewStep = true;
                }
            }
        }
        if (anyNewStep) {
            prog.missionStepFlashTimer = 1.8f;
            if (mv.completedCount >= mv.stepCount) {
                audio.PlayQuestComplete();
            } else {
                audio.PlayQuestStep();
            }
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
        TriggerTutorial(ctx, TutorialId::ENTER_DATACENTER, audio);
        TryUnlockAchievement(ctx, AchievementId::FIRST_BOOT, audio);
    } else if (scene == SceneId::INTERIOR_HOME) {
        TriggerTutorial(ctx, TutorialId::OPEN_FAMILY_HOME, audio);
    }
}

void NotifyModalOpened(GameContext& ctx, ActiveModal modal, const AudioBank& audio) {
    switch (modal) {
        case ActiveModal::SERVER_SCHEMATIC:
            TriggerTutorial(ctx, TutorialId::OPEN_SCHEMATIC, audio);
            TryUnlockAchievement(ctx, AchievementId::PIPELINE_INSPECTOR, audio);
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
    ctx.campaign.today.crisesSolved += 1;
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
        ctx.campaign.today.sRanksEarned += 1;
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
    if (ctx.server.overheatDamageTimer > 0.5f) {
        return {
            fmt::format("MELTDOWN ({:.0f}s)! Temp {:.0f}C > 88C - Clean Radiator or Repaste NOW!",
                        std::max(1.0f, 10.0f - ctx.server.overheatDamageTimer), ctx.server.currentTempC),
            TextureStyleSpec::SCHEM_RED,
            true,
            false
        };
    }
    if (ctx.server.hackerBreachActive) {
        return {
            "BREACH! Zero-Day Vex cutting Corp earnings -55% - Counter-Hack now!",
            TextureStyleSpec::SCHEM_RED,
            true,
            true
        };
    }
    if (ctx.server.breakerTripped) {
        if (ctx.server.spareFuses <= 0) {
            return {
                "BREAKER OUT & 0 FUSES! Bleeding SLA fines - Sprint to Volt & Fin ($22 Corp)!",
                TextureStyleSpec::SCHEM_RED,
                true,
                false
            };
        }
        return {
            fmt::format("BREAKER TRIPPED (SLA Bleeding!): Reset Panel [E] ({} Fuses left)", ctx.server.spareFuses),
            TextureStyleSpec::SCHEM_RED,
            true,
            false
        };
    }
    if (HasDamagedHardware(ctx)) {
        return {
            fmt::format("DAMAGED HARDWARE ({} offline): Repair at Datacenter Workbench (${:.0f} Corp + 1 Paste)!",
                        CountDamagedHardware(ctx), GetHardwareRepairCost(ctx)),
            TextureStyleSpec::SCHEM_RED,
            true,
            false
        };
    }
    if (ctx.economy.companyDebt >= 300.0) {
        return {
            fmt::format("DEBT FREEZE (${:.0f} Debt): Repay Debt on Admin PC Tab 3 to unlock upgrades!", ctx.economy.companyDebt),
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
            fmt::format("INSTALL [{}]: Carry to {} [E]",
                        pLbl, GetInstallStationName(ctx.tech.carriedOrder.kind, ctx.tech.carriedOrder.clusterIdx)),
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
    if (ctx.campaign.modDraftReady && ctx.campaign.equippedModCount < 4) {
        return {
            "BUILD UPGRADE READY! Press [J] Goals to draft 1 of 3 Architecture Mods!",
            TextureStyleSpec::SCHEM_AMBER,
            true,
            false
        };
    }
    if (ctx.campaign.surge.active) {
        return {
            fmt::format("{} ({:.0f}s) - {:.0f}/{:.0f} REQ  |  {:.1f}x $/TOK!",
                        ctx.campaign.surge.title, ctx.campaign.surge.timeLeft,
                        ctx.campaign.surge.reqProgress, ctx.campaign.surge.reqTarget,
                        ctx.campaign.surge.billingMult),
            TextureStyleSpec::SCHEM_AMBER,
            true,
            false
        };
    }
    const ChapterStatusView ch = EvaluateChapterStatus(ctx);
    if (ch.readyForClimax && ctx.campaign.chapter <= 5) {
        return {
            fmt::format("CHAPTER {} READY! Open [J] Goals -> Launch '{}'!", ch.chapter, ch.climaxName),
            TextureStyleSpec::SCHEM_GREEN,
            true,
            false
        };
    }
    if (ctx.economy.rentOverdue) {
        return {
            fmt::format("RENT OVERDUE: Pay ${:.0f} Pers via Family Phone [P]", ctx.economy.rentDueAmount),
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
    if (ctx.economy.dayNumber == 1 && !IsAchievementUnlocked(ctx.progression, AchievementId::FIRST_BOOT)) {
        return {
            "DAY 1 FLOW: Step inside AI Datacenter HQ [E] to start your first shift",
            TextureStyleSpec::SCHEM_TAB_CYAN,
            false,
            false
        };
    }
    if (ctx.economy.dayNumber == 1 && !IsAchievementUnlocked(ctx.progression, AchievementId::PIPELINE_INSPECTOR)) {
        return {
            "DAY 1 FLOW: Inspect Cluster C1 Rack [E] to see live packets & thermals",
            TextureStyleSpec::SCHEM_TAB_CYAN,
            false,
            false
        };
    }
    if (ctx.economy.dayNumber == 1 && ctx.progression.upgradesBought == 0) {
        return {
            "DAY 1 FLOW: Open NOC Admin PC [E] -> Order your 1st Core, Uplink or PSU upgrade",
            TextureStyleSpec::SCHEM_BLUE,
            false,
            false
        };
    }
    if (ctx.economy.dayNumber == 1 && ctx.server.totalRequestsIn < 300.0f) {
        return {
            fmt::format("DAY 1 FLOW: Serve {:.0f}/300 REQ (or sleep to Day 2) to unlock Cooling Fans & HBM!",
                        ctx.server.totalRequestsIn),
            TextureStyleSpec::SCHEM_BLUE,
            false,
            false
        };
    }
    if (ctx.tech.hunger < 28.0f || ctx.tech.energy < 24.0f) {
        return {
            "LOW VITALS: Grab a meal at ByteMart/Diner or sleep in Home Bed for Day Summary",
            TextureStyleSpec::SCHEM_AMBER,
            false,
            false
        };
    }
    // Surface the first uncompleted Chapter Goal directly on the HUD!
    for (int i = 0; i < ch.goalCount; ++i) {
        if (!ch.goals[static_cast<size_t>(i)].completed) {
            return {
                fmt::format("CH.{} ({}): {}  |  Press [J] Roadmap", ch.chapter, ch.careerRank,
                            ch.goals[static_cast<size_t>(i)].text),
                TextureStyleSpec::SCHEM_BLUE,
                false,
                false
            };
        }
    }
    return {
        fmt::format("CH.{} ({}): Keep S-Rank Flow active & check [J] Goals!", ch.chapter, ch.careerRank),
        TextureStyleSpec::SCHEM_GREEN,
        false,
        false
    };
}

MissionTrackerView BuildMissionTrackerView(const GameContext& ctx) {
    MissionTrackerView mv{};

    auto pushStep = [&](const std::string& label, const std::string& hint, bool done) {
        if (mv.stepCount >= 4) return;
        mv.steps[static_cast<size_t>(mv.stepCount)] = {label, hint, done, false};
        if (done) ++mv.completedCount;
        ++mv.stepCount;
    };

    const bool enteredDc = IsAchievementUnlocked(ctx.progression, AchievementId::FIRST_BOOT);
    const bool inspectedRack = IsAchievementUnlocked(ctx.progression, AchievementId::PIPELINE_INSPECTOR);
    const bool boughtUp = (ctx.progression.upgradesBought >= 1);
    const bool didMaint = (ctx.progression.maintenanceDone >= 1);
    const bool onboardingDone = enteredDc && inspectedRack && boughtUp && didMaint;

    if (ctx.campaign.chapter == 1 && !onboardingDone) {
        mv.missionNum = 1;
        mv.missionTitle = "First Shift at HQ";
        pushStep("Enter AI Datacenter HQ",      "Walk North to Datacenter Door [E]", enteredDc);
        pushStep("Inspect Cluster C1 Rack",     "Stand at Server Rack C1 -> [E]",    inspectedRack);
        pushStep("Order & Install 1st Upgrade", "Admin PC [E] -> Drop Mat -> Rack",  boughtUp);
        pushStep("Clean Radiator / Service",    "Cooling Radiator Unit [E]",         didMaint);
    } else if (ctx.campaign.chapter == 1) {
        mv.missionNum = 2;
        mv.missionTitle = "Unlock Suppliers & Ch.1";
        const bool fansUnlocked = IsHardwareTechUnlocked(ctx, PendingUpgradeKind::COOLING_FAN);
        const auto ch1 = EvaluateChapterStatus(ctx);
        pushStep("Unlock Fans & HBM",
                 fmt::format("Hit {:.0f}/300 REQ or Sleep Day 2", std::min(300.0f, ctx.server.totalRequestsIn)),
                 fansUnlocked);
        pushStep("Complete LOCALBOT Contract",
                 fmt::format("{:.0f} / {:.0f} REQ (SLA {:.0f}%)",
                             ctx.server.jobRequestsCompleted, ctx.server.jobRequestsTarget,
                             ctx.campaign.contractSla01 * 100.0f),
                 ch1.goals[0].completed);
        pushStep("Pay Home Rent On Time",
                 fmt::format("Press [P] Phone -> Pay ${:.0f} Pers", ctx.economy.rentDueAmount),
                 ch1.goals[1].completed);
        pushStep("Launch Spotlight Surge",
                 ch1.readyForClimax ? "Press [J] Goals -> Launch Climax!" : "Reach 65+ TOK/s peak & unlock!",
                 ch1.climaxCompleted || ctx.campaign.chapter > 1);
    } else {
        const auto ch = EvaluateChapterStatus(ctx);
        mv.missionNum = std::min(7, ch.chapter + 1);
        mv.missionTitle = fmt::format("Ch.{}: {}", ch.chapter, ch.careerRank);
        for (int i = 0; i < ch.goalCount && i < 3; ++i) {
            pushStep(ch.goals[static_cast<size_t>(i)].text,
                     "Check [J] Goals for perks & mods",
                     ch.goals[static_cast<size_t>(i)].completed);
        }
        pushStep(fmt::format("Climax: {}", ch.climaxName),
                 ch.readyForClimax ? "READY! Press [J] -> Launch!" : "Finish steps above to unlock",
                 ch.climaxCompleted);
    }

    // Highlight the first incomplete step as active!
    for (int i = 0; i < mv.stepCount; ++i) {
        if (!mv.steps[static_cast<size_t>(i)].completed) {
            mv.steps[static_cast<size_t>(i)].active = true;
            break;
        }
    }

    // Populate up to 3 Live Pinned Side Tasks / Crises underneath the main mission
    auto pushTask = [&](const std::string& title, const std::string& detail,
                        sf::Color col, bool urgent, bool isBreach = false) {
        if (mv.sideTaskCount >= 3) return;
        mv.sideTasks[static_cast<size_t>(mv.sideTaskCount++)] = {title, detail, col, urgent, isBreach};
    };

    if (ctx.server.hackerBreachActive) {
        pushTask("CYBER BREACH (-55% PAY)", "Click DEFEND or open Admin PC!", TextureStyleSpec::SCHEM_RED, true, true);
    }
    if (ctx.server.overheatDamageTimer > 0.5f) {
        pushTask(fmt::format("MELTDOWN {:.0f}C!", ctx.server.currentTempC),
                 "Clean Radiator [E] or use Air Can!", TextureStyleSpec::SCHEM_RED, true);
    }
    if (ctx.server.breakerTripped) {
        pushTask("BREAKER TRIPPED!",
                 ctx.server.spareFuses > 0
                     ? fmt::format("Reset Panel [E] ({} Fuses left)", ctx.server.spareFuses)
                     : "0 FUSES! Buy 3-Pack at Volt & Fin!",
                 TextureStyleSpec::SCHEM_RED, true);
    }
    if (HasDamagedHardware(ctx)) {
        pushTask(fmt::format("BURNT HARDWARE ({})", CountDamagedHardware(ctx)),
                 fmt::format("Workbench [E] -> Repair (${:.0f}+Paste)", GetHardwareRepairCost(ctx)),
                 TextureStyleSpec::SCHEM_RED, true);
    }
    if (ctx.economy.companyDebt >= 300.0) {
        pushTask(fmt::format("DEBT FREEZE (${:.0f})", ctx.economy.companyDebt),
                 "Admin PC Tab 3 -> Repay Debt", TextureStyleSpec::SCHEM_RED, true);
    }
    if (ctx.server.fiberLoose) {
        pushTask("FIBER LOOSE (-55%)",
                 fmt::format("Re-crimp Panel [E] ({} Kits)", ctx.server.fiberPatchKits),
                 TextureStyleSpec::SCHEM_AMBER, true);
    }
    if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
        pushTask("CARRYING CRATE",
                 fmt::format("Install at {} [E]", GetInstallStationName(ctx.tech.carriedOrder.kind, ctx.tech.carriedOrder.clusterIdx)),
                 TextureStyleSpec::SCHEM_GREEN, true);
    } else if (!ctx.server.deliveredCrates.empty() || ctx.server.pendingDeliveryCrates > 0) {
        pushTask("CRATE DELIVERED!", "Pick up at Datacenter Drop Mat [E]", TextureStyleSpec::SCHEM_TAB_CYAN, true);
    } else if (!ctx.server.inTransitOrders.empty()) {
        pushTask("COURIER EN ROUTE",
                 fmt::format("{} ({:.0f}s)", ctx.server.inTransitOrders.front().label,
                             std::max(1.0f, std::ceil(ctx.server.inTransitOrders.front().etaSec))),
                 TextureStyleSpec::SCHEM_BLUE, false);
    }
    if (ctx.server.helpdesk.active) {
        pushTask(fmt::format("TICKET ({:.0f}s)", ctx.server.helpdesk.timeLeft),
                 ctx.server.helpdesk.title, TextureStyleSpec::SCHEM_TAB_CYAN, true);
    }
    if (ctx.campaign.modDraftReady && ctx.campaign.equippedModCount < 4) {
        pushTask("MOD CARD READY!", "Press [J] Goals -> Draft 1 of 3!", TextureStyleSpec::SCHEM_AMBER, true);
    }
    if (ctx.economy.rentOverdue) {
        pushTask("RENT OVERDUE!", fmt::format("Pay ${:.0f} Pers in Phone [P]", ctx.economy.rentDueAmount),
                 TextureStyleSpec::SCHEM_RED, true);
    }
    if (mv.sideTaskCount < 3 && (ctx.tech.hunger < 32.0f || ctx.tech.energy < 28.0f)) {
        pushTask("LOW VITALS",
                 CountInventoryUsedSlots(ctx) > 0
                     ? "Press [1]-[5] to Eat/Drink from Bag!"
                     : "Visit ByteMart/Diner or Home Bed",
                 TextureStyleSpec::SCHEM_AMBER, false);
    }
    if (mv.sideTaskCount < 3) {
        pushTask(fmt::format("JOB: {}", ctx.server.jobName),
                 fmt::format("{:.0f}/{:.0f} REQ  |  SLA {:.0f}%",
                             ctx.server.jobRequestsCompleted, ctx.server.jobRequestsTarget,
                             ctx.campaign.contractSla01 * 100.0f),
                 TextureStyleSpec::SCHEM_BLUE, false);
    }

    return mv;
}

ObjectiveWaypoint ResolveActiveObjectiveWaypoint(const GameContext& ctx) {
    ObjectiveWaypoint wp{};
    const SceneId curScene = ctx.world.activeScene;

    auto routeToScene = [&](SceneId destScene, const std::string& label, sf::Color accent) -> ObjectiveWaypoint {
        ObjectiveWaypoint out{};
        out.targetScene = destScene;
        out.accent = accent;
        if (curScene == SceneId::EXTERIOR_CITY) {
            for (const auto& d : ctx.world.doors) {
                if (d.scene == SceneId::EXTERIOR_CITY && d.isScenePortal && d.destScene == destScene) {
                    const sf::FloatRect b = d.GetBounds();
                    out.valid = true;
                    out.worldPos = {b.position.x + b.size.x * 0.5f, b.position.y + b.size.y * 0.5f};
                    out.label = label;
                    out.isCrossSceneDoor = true;
                    return out;
                }
            }
        } else {
            for (const auto& d : ctx.world.doors) {
                if (d.scene == curScene && d.isScenePortal && d.destScene == SceneId::EXTERIOR_CITY) {
                    const sf::FloatRect b = d.GetBounds();
                    out.valid = true;
                    out.worldPos = {b.position.x + b.size.x * 0.5f, b.position.y + b.size.y * 0.5f};
                    out.label = fmt::format("Exit -> {}", label);
                    out.isCrossSceneDoor = true;
                    return out;
                }
            }
        }
        return out;
    };

    auto targetPropInScene = [&](SceneId targetScene, auto pred, const std::string& label, sf::Color accent) -> ObjectiveWaypoint {
        if (curScene != targetScene) {
            return routeToScene(targetScene, label, accent);
        }
        for (const auto& p : ctx.world.props) {
            if (p.scene == targetScene && pred(p)) {
                ObjectiveWaypoint out{};
                out.valid = true;
                out.targetScene = targetScene;
                out.worldPos = {p.visualRect.position.x + p.visualRect.size.x * 0.5f,
                                p.visualRect.position.y + p.visualRect.size.y * 0.55f};
                out.label = label;
                out.targetPropId = p.id;
                out.accent = accent;
                return out;
            }
        }
        return ObjectiveWaypoint{};
    };

    // 1. Carrying a hardware crate -> guide ONLY to its exact matching target station/rack!
    if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
        ctx.tech.carriedOrder.kind != PendingUpgradeKind::NONE) {
        const std::string stName = GetInstallStationName(ctx.tech.carriedOrder.kind, ctx.tech.carriedOrder.clusterIdx);
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [&](const PropEntity& p) { return IsPropValidForOrder(p, ctx.tech.carriedOrder); },
                               stName, TextureStyleSpec::SCHEM_GREEN);
        if (wp.valid) return wp;
    }

    // 2. Delivered crate waiting on Drop Mat -> guide directly to the Drop Mat crate
    if (!ctx.server.deliveredCrates.empty() || ctx.server.pendingDeliveryCrates > 0) {
        if (curScene != SceneId::INTERIOR_DATACENTER) {
            return routeToScene(SceneId::INTERIOR_DATACENTER, "Datacenter Drop Mat", TextureStyleSpec::SCHEM_TAB_CYAN);
        }
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::INSTALL_CRATE; },
                               "Drop Mat Crate", TextureStyleSpec::SCHEM_TAB_CYAN);
        if (wp.valid) return wp;
        ObjectiveWaypoint fallback{};
        fallback.valid = true;
        fallback.targetScene = SceneId::INTERIOR_DATACENTER;
        fallback.worldPos = {4.0f * 32.0f, 17.0f * 32.0f};
        fallback.label = "Drop Mat Crate";
        fallback.accent = TextureStyleSpec::SCHEM_TAB_CYAN;
        return fallback;
    }

    // 3. Urgent Operations Crises
    if (ctx.server.hackerBreachActive) {
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::OPEN_ADMIN_DESK; },
                               "Counter-Hack PC", TextureStyleSpec::SCHEM_RED);
        if (wp.valid) return wp;
    }
    if (ctx.server.breakerTripped) {
        if (ctx.server.spareFuses <= 0) {
            return routeToScene(SceneId::INTERIOR_HARDWARE_SHOP, "Volt & Fin (Fuses)", TextureStyleSpec::SCHEM_RED);
        }
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::RESET_BREAKER; },
                               "Main Breaker", TextureStyleSpec::SCHEM_RED);
        if (wp.valid) return wp;
    }
    if (ctx.server.overheatDamageTimer > 0.5f || ctx.server.currentTempC >= 80.0f || ctx.server.dustLevel >= 0.65f) {
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::CLEAN_RADIATOR; },
                               "Cooling Radiator", TextureStyleSpec::SCHEM_HEAT);
        if (wp.valid) return wp;
    }
    if (ctx.server.fiberLoose) {
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::CRIMP_FIBER; },
                               "Fiber Patch Panel", TextureStyleSpec::SCHEM_AMBER);
        if (wp.valid) return wp;
    }

    // 4. Active On-Call Helpdesk Ticket
    if (ctx.server.helpdesk.active) {
        const int hk = ctx.server.helpdesk.kind;
        if (hk == 0) {
            wp = targetPropInScene(SceneId::INTERIOR_CLINIC,
                                   [](const PropEntity& p) { return p.action == InteractAction::SERVICE_HELPDESK_NODE; },
                                   "Clinic Diagnostic", TextureStyleSpec::SCHEM_TAB_CYAN);
        } else if (hk == 1) {
            wp = targetPropInScene(SceneId::EXTERIOR_CITY,
                                   [](const PropEntity& p) { return p.action == InteractAction::SERVICE_OUTDOOR_FIBER; },
                                   "Outdoor Fiber Box", TextureStyleSpec::SCHEM_TAB_CYAN);
        } else if (hk == 2) {
            wp = targetPropInScene(SceneId::INTERIOR_RETAIL_DINER,
                                   [](const PropEntity& p) { return p.action == InteractAction::BUY_FOOD_STORE; },
                                   "ByteMart Counter", TextureStyleSpec::SCHEM_TAB_CYAN);
        } else {
            wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                                   [](const PropEntity& p) { return p.action == InteractAction::USE_WORKBENCH; },
                                   "Repair Workbench", TextureStyleSpec::SCHEM_TAB_CYAN);
        }
        if (wp.valid) return wp;
    }

    // 5. Custom Town Map Waypoint Pin
    if (ctx.ui.mapPinActive) {
        if (curScene == SceneId::EXTERIOR_CITY) {
            ObjectiveWaypoint pin{};
            pin.valid = true;
            pin.targetScene = SceneId::EXTERIOR_CITY;
            pin.worldPos = ctx.ui.mapPinWorldPos;
            pin.label = ctx.ui.mapPinLabel.empty() ? "Map Pin" : ctx.ui.mapPinLabel;
            pin.accent = TextureStyleSpec::SCHEM_TAB_CYAN;
            return pin;
        }
        return routeToScene(SceneId::EXTERIOR_CITY,
                            ctx.ui.mapPinLabel.empty() ? "Map Pin" : ctx.ui.mapPinLabel,
                            TextureStyleSpec::SCHEM_TAB_CYAN);
    }

    // 6. First-Time Shift / Tutorial Onboarding Steps (crystal-clear step-by-step guidance!)
    if (!IsAchievementUnlocked(ctx.progression, AchievementId::FIRST_BOOT)) {
        return routeToScene(SceneId::INTERIOR_DATACENTER, "AI Datacenter HQ", TextureStyleSpec::SCHEM_AMBER);
    }
    if (!IsAchievementUnlocked(ctx.progression, AchievementId::PIPELINE_INSPECTOR)) {
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::INSPECT_RACK && p.clusterRef == 0; },
                               "Cluster C1 Rack", TextureStyleSpec::SCHEM_AMBER);
        if (wp.valid) return wp;
    }
    if (ctx.progression.upgradesBought == 0 && ctx.server.inTransitOrders.empty()) {
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::OPEN_ADMIN_DESK; },
                               "NOC Admin PC", TextureStyleSpec::SCHEM_BLUE);
        if (wp.valid) return wp;
    }
    if (ctx.progression.maintenanceDone == 0 && ctx.campaign.chapter == 1) {
        wp = targetPropInScene(SceneId::INTERIOR_DATACENTER,
                               [](const PropEntity& p) { return p.action == InteractAction::CLEAN_RADIATOR; },
                               "Cooling Radiator", TextureStyleSpec::SCHEM_AMBER);
        if (wp.valid) return wp;
    }

    // 7. Gentle Late-Night / Low-Vitals Cozy Reminder
    if (ctx.world.timeOfDay01 >= (21.5f / 24.0f) || ctx.tech.energy < 22.0f) {
        wp = targetPropInScene(SceneId::INTERIOR_HOME,
                               [](const PropEntity& p) { return p.action == InteractAction::SLEEP_HOME_BED; },
                               "Home Bed", TextureStyleSpec::SCHEM_TAB_CYAN);
        if (wp.valid) return wp;
    }
    if (ctx.tech.hunger < 24.0f && CountInventoryUsedSlots(ctx) == 0) {
        return routeToScene(SceneId::INTERIOR_RETAIL_DINER, "ByteMart Diner", TextureStyleSpec::SCHEM_AMBER);
    }

    return wp;
}

} // namespace yit
