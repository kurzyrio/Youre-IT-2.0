#include "campaign.hpp"
#include "math_utils.hpp"
#include "progression.hpp"
#include "sim.hpp"
#include "world.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace yit {

namespace {

constexpr int kHeartThresholds[5] = {0, 60, 150, 280, 440};

int HeartLevelFromXp(int xp) {
    int lv = 1;
    for (int i = 1; i < 5; ++i) {
        if (xp >= kHeartThresholds[i]) lv = i + 1;
    }
    return lv;
}

DailyForecastKind RollForecast(int seedDay, int chapter) {
    // Deterministic lively rotation so tomorrow always feels fresh and enticing
    const int idx = ((seedDay * 5 + chapter * 3 + 1) % 7) + 1; // 1..7 (always exciting!)
    return static_cast<DailyForecastKind>(std::clamp(idx, 1, static_cast<int>(DailyForecastKind::COUNT) - 1));
}

int CountBondsAtLeast(const GameContext& ctx, int minHeart) {
    int n = 0;
    for (const auto& b : ctx.campaign.bonds) {
        if (b.heartLevel >= minHeart) ++n;
    }
    return n;
}

struct DilemmaTemplate {
    const char* title;
    const char* speaker;
    int portraitId;
    int portraitExpr;
    const char* prompt;
    const char* aLabel;
    const char* aSub;
    const char* bLabel;
    const char* bSub;
};

const std::array<DilemmaTemplate, 8>& GetDilemmaCatalog() {
    static const std::array<DilemmaTemplate, 8> kList = {{
        {
            "Maya's Gallery Night vs. Enterprise Cutover",
            "Maya", 11, 2,
            "My first Maplewood design showcase opens tonight! Mr. Hale just texted about an urgent client cutover at the exact same hour...",
            "Attend Maya's Showcase",
            "+45 Maya Bond, +22 Mood, warm memory (-8% Contract progress)",
            "Pull Emergency Cutover",
            "+$210 Corp, +$65 Pers, +25 Hale Bond (-18 Maya Bond)"
        },
        {
            "Metro Clinic Emergency MRI Compute",
            "Dr. Elena Vance", 12, 2,
            "Our hospital scanner cluster just failed mid-evening! Can you lend free inference bandwidth for 20 minutes to clear patient scans?",
            "Donate Priority Compute",
            "+50 Dr. Vance Bond, +1 Rep Star, Clinic discounts (-$55 Corp)",
            "Decline - Keep SLA Full",
            "+$85 Corp steady billing, +10 Hale Bond (-10 Vance Bond)"
        },
        {
            "Encrypted Message: Zero-Day Vex's Bribe",
            "Zero-Day Vex (Hacker)", 14, 0,
            "Look away for one minute while I scrape OmniCloud's rival weights from your bus. Nobody gets hurt, and I wire $240 straight to your personal account.",
            "Refuse & Lock Down Bus",
            "+35 Hale Bond, +15 Maya Bond, Integrity preserved (+$75 Corp)",
            "Take Vex's $240 Wire",
            "+$240 Personal cash instantly (-25 Hale Bond, -20% Contract SLA)"
        },
        {
            "Marcus's Experimental Cryo-Binned Core",
            "Marcus (Volt & Fin)", 13, 1,
            "Got a rare factory-binned silicon module in the back! Runs way faster than stock, though it runs a bit hot until your cooling catches up.",
            "Install Prototype ($110 Corp)",
            "+1 Bonus Core on active cluster, +30 Merchant Bond (+14C brief heat)",
            "Stick With Certified Spec",
            "+15 Merchant Bond, -12 Stress, +$30 Pers safety bonus"
        },
        {
            "Rainy Night Rescue Beside the Server Alley",
            "Bit (Server Cat)", -1, 1,
            "Bit is pawing urgently at the breakroom door - there's a soaked stray kitten huddled under the warm HVAC vent outside!",
            "Warm & Feed Kitten ($18 Pers)",
            "+55 Bit Bond, +20 Maya Bond, +18 Mood, purring morale boost!",
            "Call Shelter & Keep Shifting",
            "+$45 Corp uninterrupted uptime, +10 Hale Bond"
        },
        {
            "ByteBite Anniversary Ramen vs. Overtime Rush",
            "Cashier Sam", 13, 1,
            "Chef's making limited golden truffle ramen tonight - Maya's favorite! Or I heard a late corporate sprint ticket just hit the wire.",
            "Bring Ramen Home ($26 Pers)",
            "+40 Maya Bond, +25 Merchant Bond, +20 Mood & +35 Hunger",
            "Take Overtime Sprint",
            "+$130 Corp, +$55 Pers, +15 Hale Bond (-12 Energy)"
        },
        {
            "Maplewood High Robotics Club Visit",
            "Mr. Hale (CTO)", 10, 1,
            "Local students asked to tour our AI server hall and learn how token pipelines work. It'll take a short break, but the town will love it!",
            "Host Student Tour",
            "+30 Hale Bond, +20 Maya Bond, +1 Rep Star & +15% Mood!",
            "Send Specs PDF Instead",
            "+$95 Corp uninterrupted focus, +15 Energy saved"
        },
        {
            "OmniCloud Conglomerate Poaching Call",
            "Mr. Hale (CTO)", 10, 2,
            "OmniCloud just called trying to poach you with a huge signing check - and buy out our little datacenter to shut it down.",
            "Stay Loyal to Our Dream",
            "+50 Hale Bond, +35 Maya Bond, +$180 Corp Investor Confidence!",
            "Leverage Offer for Raise",
            "+$140 Personal retention check, +15 Hale Bond (-$75 Corp)"
        }
    }};
    return kList;
}

void PreparePromotionCutscene(GameContext& ctx, int newChapter, bool isGrandFinale) {
    auto& cs = ctx.campaign.cutscene;
    cs = ChapterCutsceneState{};
    cs.active = true;
    cs.isGrandFinale = isGrandFinale;
    cs.promotedToChapter = newChapter;
    cs.animTimer = 0.0f;

    const std::string pName = ctx.profile.playerName.empty() ? "Alex" : ctx.profile.playerName;
    const std::string dcName = ctx.profile.datacenterName.empty() ? "NEXUS LABS" : ctx.profile.datacenterName;
    const std::string spName = GetSpouseDisplayName(ctx.profile);

    if (isGrandFinale) {
        cs.badge = "CAMPAIGN COMPLETE  //  YOU'RE IT!";
        cs.headline = fmt::format("{}: CHIEF AI FOUNDER!", pName);
        cs.subline = fmt::format("{} conquered Frontier AGI, unmasked Zero-Day Vex, and brought home the dream.", dcName);
        cs.quoteSpeaker = spName;
        cs.quotePortraitId = 11;
        cs.quotePortraitExpr = 1;
        cs.quoteText = ctx.campaign.mortgagePaidOff
            ? fmt::format("Remember that late night worrying over rent, {}? Look at our home and look at what you built. I'm so proud of us!", pName)
            : fmt::format("You turned {} into a legend, {}! Now let's finish paying off our dream home in Endless Mode!", dcName, pName);
        return;
    }

    switch (newChapter) {
        case 2:
            cs.badge = "CHAPTER 1 CLEARED  //  PROMOTION!";
            cs.headline = "PROMOTED: SYSTEMS ENGINEER (+10% Retainer)";
            cs.subline = "The Local News surge put your cluster on the map. Next: Unlock C2 & watch for Zero-Day Vex!";
            cs.quoteSpeaker = spName;
            cs.quotePortraitId = 11;
            cs.quotePortraitExpr = 1;
            cs.quoteText = fmt::format("We made it through our first big milestone stretch with room to breathe, {}! I'm so proud of you.", pName);
            break;
        case 3:
            cs.badge = "CHAPTER 2 CLEARED  //  PROMOTION!";
            cs.headline = "PROMOTED: LEAD SRE (+15% Retainer)";
            cs.subline = "Cluster C2 crushed CodePilot's rush - and Vex let slip he works for rival OmniCloud Corp!";
            cs.quoteSpeaker = "Mr. Hale (CTO)";
            cs.quotePortraitId = 10;
            cs.quotePortraitExpr = 1;
            cs.quoteText = "Series-A investors noticed our uptime! Prep your thermals - an Investor Live Audit is coming next.";
            break;
        case 4:
            cs.badge = "CHAPTER 3 CLEARED  //  PROMOTION!";
            cs.headline = "PROMOTED: PRINCIPAL ARCHITECT (+20% Retainer)";
            cs.subline = "You aced the Series-A Audit! Now expand to Cluster C3 and prepare for Vex's Grid Siege.";
            cs.quoteSpeaker = "Dr. Elena Vance";
            cs.quotePortraitId = 12;
            cs.quotePortraitExpr = 1;
            cs.quoteText = fmt::format("The whole Maplewood district is cheering for your team now - and {}'s home corner is thriving!", spName);
            break;
        default:
            cs.badge = "CHAPTER 4 CLEARED  //  FINAL CHAPTER!";
            cs.headline = "PROMOTED: VP OF INFRASTRUCTURE";
            cs.subline = "OmniCloud's siege broke against your firewall. Final goal: Frontier AGI Launch & Mortgage-Free Home!";
            cs.quoteSpeaker = "Zero-Day Vex (Hacker)";
            cs.quotePortraitId = 14;
            cs.quotePortraitExpr = 2;
            cs.quoteText = "Impossible! How is one neighborhood tech out-engineering OmniCloud?! Fine... bring on Frontier AGI!";
            break;
    }
}

} // namespace

// ============================================================================
// 1. ARCHITECTURE MOD CARDS (12 Build-Crafting Synergies)
// ============================================================================
const std::array<ArchitectureModDef, static_cast<size_t>(ArchitectureModId::COUNT)>& GetArchitectureMods() {
    static const std::array<ArchitectureModDef, static_cast<size_t>(ArchitectureModId::COUNT)> kMods = {{
        {ArchitectureModId::SPECULATIVE_DECODING, "Speculative Decoding", "BILLING",
         "18% chance every second for a Golden Token Crit (2.5x $/TOK burst!)", 0, TextureStyleSpec::SCHEM_AMBER},
        {ArchitectureModId::CRYO_LOOP_OVERCLOCK, "Cryo-Loop Overclock", "THERMAL",
         "+28% free Cluster Clock GHz whenever rack temp stays below 68C.", 13, TextureStyleSpec::SCHEM_TAB_CYAN},
        {ArchitectureModId::THERMAL_SURFING, "Thermal Surfing", "RISK/REWARD",
         "+35% Billing Rate while riding the edge between 72C and 82.9C!", 14, TextureStyleSpec::SCHEM_HEAT},
        {ArchitectureModId::CAPACITOR_BANK, "Super-Capacitor Bank", "SAFETY",
         "Absorbs 1 Breaker Trip per day and turns it into 12s of Overdrive!", 14, TextureStyleSpec::SCHEM_GREEN},
        {ArchitectureModId::ZERO_COPY_RDMA, "Zero-Copy RDMA Bus", "THROUGHPUT",
         "+30% HBM Memory Ceiling on all clusters & -40% ingress packet drops.", 12, TextureStyleSpec::SCHEM_VIOLET},
        {ArchitectureModId::HONEYPOT_TRAP, "Active Honeypot Trap", "SECURITY",
         "Repelling Zero-Day Vex siphons +$180 Corp & grants 20s Overdrive!", 7, TextureStyleSpec::SCHEM_RED},
        {ArchitectureModId::CAFFEINE_OVERCLOCK, "Barista Clock Sync", "LIFE-SIM",
         "Active Coffee/Espresso buff also boosts Server Billing by +20%!", 8, TextureStyleSpec::UI_AMBER_BTN},
        {ArchitectureModId::NEIGHBORHOOD_FAVORITE, "Neighborhood Favorite", "CITY",
         "On-Call IT Tickets pay 2x rewards and grant double NPC Bond XP!", 1, TextureStyleSpec::SCHEM_GREEN},
        {ArchitectureModId::AUTO_BLOWER_DRONE, "Auto-Blower Micro-Drone", "AUTOMATION",
         "-50% Radiator dust buildup & automatically re-crimps loose fiber after 15s.", 13, TextureStyleSpec::SCHEM_BLUE},
        {ArchitectureModId::LEAN_KERNEL, "Lean Tensor Kernel", "POWER",
         "-22% electrical PSU wattage draw across all compute clusters.", 11, TextureStyleSpec::SCHEM_GREEN},
        {ArchitectureModId::BATCH_ARBITRAGE, "Batch Arbitrage", "CONTRACTS",
         "+100% Company & Personal bonus payout on every completed Contract!", 0, TextureStyleSpec::SCHEM_AMBER},
        {ArchitectureModId::FLOW_RESONATOR, "Flow Resonator", "COMBO",
         "Doubles Flow Streak timer (90s) & ignites OVERDRIVE at x4 instead of x5!", 12, TextureStyleSpec::SCHEM_TAB_CYAN}
    }};
    return kMods;
}

bool HasArchitectureMod(const GameContext& ctx, ArchitectureModId id) {
    const int target = static_cast<int>(id);
    for (int i = 0; i < std::min(4, ctx.campaign.equippedModCount); ++i) {
        if (ctx.campaign.equippedMods[static_cast<size_t>(i)] == target) return true;
    }
    return false;
}

bool CanOpenModDraft(const GameContext& ctx) {
    return ctx.campaign.modDraftReady && ctx.campaign.equippedModCount < 4;
}

void PrepareModDraft(GameContext& ctx) {
    if (ctx.campaign.equippedModCount >= 4) {
        ctx.campaign.modDraftReady = false;
        return;
    }
    std::vector<int> candidates;
    for (int i = 0; i < static_cast<int>(ArchitectureModId::COUNT); ++i) {
        if (!HasArchitectureMod(ctx, static_cast<ArchitectureModId>(i))) {
            candidates.push_back(i);
        }
    }
    ctx.campaign.draftPool = {-1, -1, -1};
    const uint32_t seed = static_cast<uint32_t>(ctx.economy.dayNumber * 31 + ctx.campaign.chapter * 17 +
                                                ctx.campaign.equippedModCount * 13 +
                                                static_cast<int>(ctx.simTime * 7.0));
    for (int s = 0; s < 3 && !candidates.empty(); ++s) {
        const size_t pick = static_cast<size_t>((seed + static_cast<uint32_t>(s * 5 + 3)) % candidates.size());
        ctx.campaign.draftPool[static_cast<size_t>(s)] = candidates[pick];
        candidates.erase(candidates.begin() + static_cast<ptrdiff_t>(pick));
    }
    ctx.campaign.modDraftReady = (ctx.campaign.draftPool[0] >= 0);
}

void OpenModDraftModal(GameContext& ctx, const AudioBank& audio) {
    if (!ctx.campaign.modDraftReady) {
        PrepareModDraft(ctx);
    }
    if (ctx.campaign.modDraftReady && ctx.campaign.equippedModCount < 4) {
        ctx.ui.activeModal = ActiveModal::MOD_DRAFT;
        ctx.ui.modalAnimTimer = 0.0f;
        audio.PlayTicketPing();
    }
}

bool SelectDraftMod(GameContext& ctx, int choiceIdx, const AudioBank& audio) {
    if (choiceIdx < 0 || choiceIdx >= 3) return false;
    if (ctx.campaign.equippedModCount >= 4) return false;
    const int modId = ctx.campaign.draftPool[static_cast<size_t>(choiceIdx)];
    if (modId < 0 || modId >= static_cast<int>(ArchitectureModId::COUNT)) return false;
    if (HasArchitectureMod(ctx, static_cast<ArchitectureModId>(modId))) return false;

    ctx.campaign.equippedMods[static_cast<size_t>(ctx.campaign.equippedModCount)] = modId;
    ctx.campaign.equippedModCount += 1;
    ctx.campaign.modDraftReady = false;
    ctx.campaign.draftPool = {-1, -1, -1};
    ctx.ui.activeModal = ActiveModal::NONE;

    const auto& def = GetArchitectureMods()[static_cast<size_t>(modId)];
    audio.PlayFanfare();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                           WorldState::ParticleKind::SPARKLE, 6);
    ctx.ui.toastText = fmt::format("ARCHITECTURE MOD EQUIPPED: {}!", def.name);
    ctx.ui.toastColor = def.accent;
    ctx.ui.toastTimer = 4.2f;
    return true;
}

// ============================================================================
// 2. 5-HEART NPC BONDS & PERKS
// ============================================================================
const std::array<NpcBondDef, static_cast<size_t>(NpcBondId::COUNT)>& GetNpcBondDefs() {
    static const std::array<NpcBondDef, static_cast<size_t>(NpcBondId::COUNT)> kDefs = {{
        {NpcBondId::MAYA, "Maya", "Partner & Designer", 11, {{
            "Lv2: Packed Lunch (+25 Morning Hunger & Stamina)",
            "Lv3: Lucky Charm (+12% S-Rank Minigame Window)",
            "Lv4: Freelance Studio (+$25 Pers every morning!)",
            "Lv5: Unshakable Partner (Mood never drops to Burnout)"
        }}},
        {NpcBondId::MR_HALE, "Mr. Hale", "CTO & Mentor", 10, {{
            "Lv2: Revenue Share raised 22% -> 25%",
            "Lv3: Enterprise Referrals (+10% Billing $/TOK)",
            "Lv4: Night-Tech Assist (-25% dust & crisis buildup)",
            "Lv5: Equity Partner (30% Revenue Share!)"
        }}},
        {NpcBondId::DR_VANCE, "Dr. Elena Vance", "Metro Clinic MD", 12, {{
            "Lv2: Neighbor Care (-30% Clinic Treatment fees)",
            "Lv3: Acoustic Conditioning (-20% Fan Noise Stress)",
            "Lv4: Marathon Stamina (+20 Max Sprint Stamina)",
            "Lv5: Preventive Checkup (Free Recovery every 3 days)"
        }}},
        {NpcBondId::MERCHANTS, "Sam & Marcus", "ByteMart & Volt-Fin", 13, {{
            "Lv2: Bulk Discount (-12% Hardware Crate price)",
            "Lv3: Express Courier (Delivery 3.5s -> 1.5s)",
            "Lv4: Morning Espresso Comp (1st cafe drink free/day)",
            "Lv5: VIP Tech Account (-10% all Admin PC upgrades)"
        }}},
        {NpcBondId::BIT_CAT, "Bit", "Chief Server Cat", -1, {{
            "Lv2: 60Hz Purr Therapy (+5 extra Mood when petted)",
            "Lv3: Early Warning (Heads-up before Vex/Fiber slips)",
            "Lv4: Cozy Airflow (-2C Datacenter ambient temp)",
            "Lv5: Viral Server Mascot (+6% Billing from stream fans!)"
        }}}
    }};
    return kDefs;
}

int GetNpcHeartLevel(const GameContext& ctx, NpcBondId id) {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= ctx.campaign.bonds.size()) return 1;
    return std::clamp(ctx.campaign.bonds[idx].heartLevel, 1, 5);
}

int GetNpcNextHeartXp(int currentLevel) {
    if (currentLevel >= 5) return kHeartThresholds[4];
    return kHeartThresholds[std::clamp(currentLevel, 1, 4)];
}

void AddNpcBondXp(GameContext& ctx, NpcBondId id, int xpDelta, const AudioBank& audio, bool silent) {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= ctx.campaign.bonds.size() || xpDelta == 0) return;

    int effDelta = xpDelta;
    if (id == NpcBondId::MAYA && effDelta > 0 && ctx.campaign.todayForecast == DailyForecastKind::DATE_NIGHT_BONUS) {
        effDelta *= 2;
    }

    auto& entry = ctx.campaign.bonds[idx];
    const int oldLv = entry.heartLevel;
    entry.xp = std::clamp(entry.xp + effDelta, 0, 520);
    entry.heartLevel = HeartLevelFromXp(entry.xp);

    // Apply immediate dynamic perks (e.g., Hale salary share, Vance max stamina)
    if (id == NpcBondId::MR_HALE) {
        if (entry.heartLevel >= 5) ctx.economy.salaryRateFraction = 0.30f;
        else if (entry.heartLevel >= 2) ctx.economy.salaryRateFraction = std::max(ctx.economy.salaryRateFraction, 0.25f);
    } else if (id == NpcBondId::DR_VANCE) {
        ctx.tech.maxStamina = (entry.heartLevel >= 4) ? 120.0f : 100.0f;
    }

    if (entry.heartLevel > oldLv && !silent) {
        const auto& def = GetNpcBondDefs()[idx];
        const std::string dispName = (id == NpcBondId::MAYA) ? GetSpouseDisplayName(ctx.profile) : std::string(def.name);
        const std::string perkText = FormatSpouseText(ctx.profile, def.perkLines[static_cast<size_t>(std::clamp(entry.heartLevel - 2, 0, 3))]);
        audio.PlayFanfare();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                               WorldState::ParticleKind::HEART, 5);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 54.0f},
                               fmt::format("BOND LV{}: {}!", entry.heartLevel, dispName),
                               {255, 138, 178, 255});

        StoryChatEntry heartMsg;
        heartMsg.badgeTitle = fmt::format("HEART BOND LV{}  //  {}", entry.heartLevel, dispName);
        heartMsg.speaker = dispName;
        heartMsg.portraitId = (def.portraitId >= 0) ? def.portraitId : std::clamp(ctx.profile.characterId, 0, 5);
        heartMsg.portraitExpr = 1;
        heartMsg.isAchievement = true;
        heartMsg.durationSec = 7.5f;
        heartMsg.text = fmt::format("Unlocked Perk: {}", perkText);
        QueueStoryChat(ctx.progression, heartMsg);
    }
}

// ============================================================================
// 3. HOME TIERS 1 -> 4 & MORTGAGE-FREE DREAM
// ============================================================================
const HomeTierSpec& GetHomeTierSpec(int tier) {
    static const std::array<HomeTierSpec, 4> kTiers = {{
        {1, "Starter Studio",           0.0,   "Cozy basics while saving for your future.",                  0.0},
        {2, "Warm Maplewood Flat",    180.0,   "+20% home recovery, cozy plants & free espresso boost!",    0.0},
        {3, "Maya's Sunlit Loft",     420.0,   "Maya opens her home studio (+$15 Pers/day) & decor!",      15.0},
        {4, "Mortgage-Free Dream Home", 800.0, "RENT DROPS TO $0 FOREVER! Unlocks True Golden Finale!",    30.0}
    }};
    return kTiers[static_cast<size_t>(std::clamp(tier - 1, 0, 3))];
}

bool BuyHomeUpgrade(GameContext& ctx, const AudioBank& audio) {
    if (ctx.economy.homeUpgradeTier >= 4) {
        audio.PlayAlert();
        return false;
    }
    const int nextTier = ctx.economy.homeUpgradeTier + 1;
    const auto& spec = GetHomeTierSpec(nextTier);
    if (ctx.economy.personalMoney + 0.001 < spec.costPers) {
        ctx.ui.toastText = fmt::format("Need ${:.0f} Personal Money for {}!", spec.costPers, spec.name);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.8f;
        audio.PlayAlert();
        return false;
    }

    ctx.economy.personalMoney -= spec.costPers;
    ctx.economy.homeUpgradeTier = nextTier;
    ctx.tech.mood = 100.0f;
    ctx.economy.familyHappiness = 100.0f;
    RebuildHomeTier(ctx.world, nextTier);
    ApplySpouseNamesToWorld(ctx);

    if (nextTier >= 4) {
        ctx.campaign.mortgagePaidOff = true;
        ctx.economy.rentDueAmount = 0.0f;
        ctx.economy.rentOverdue = false;
        ctx.campaign.reputationStars = std::min(5, ctx.campaign.reputationStars + 1);
        TryUnlockAchievement(ctx, AchievementId::FAMILY_FIRST, audio);
    }

    AddNpcBondXp(ctx, NpcBondId::MAYA, (nextTier == 4) ? 90 : 45, audio, false);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    audio.PlayFanfare();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                           WorldState::ParticleKind::HEART, 6);

    StoryChatEntry homeCelebrate;
    homeCelebrate.badgeTitle = fmt::format("HOME TIER {}: {}", nextTier, FormatSpouseText(ctx.profile, spec.name));
    homeCelebrate.speaker = GetSpouseDisplayName(ctx.profile);
    homeCelebrate.portraitId = 11;
    homeCelebrate.portraitExpr = 1;
    homeCelebrate.isAchievement = true;
    homeCelebrate.durationSec = 8.5f;
    homeCelebrate.text = (nextTier == 4)
        ? "We did it... zero rent notices ever again! This home is truly ours. Thank you for fighting so hard for us!"
        : (nextTier == 3
            ? "My own sunlit studio corner right here at home! Projects are already rolling in - we're earning together now!"
            : "Look how warm and bright our flat feels now! Coming home after a shift is going to feel like heaven.");
    QueueStoryChat(ctx.progression, homeCelebrate);

    ctx.ui.toastText = fmt::format("HOME UPGRADED -> {}! {}", FormatSpouseText(ctx.profile, spec.name), FormatSpouseText(ctx.profile, spec.perkSummary));
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 4.6f;
    return true;
}

// ============================================================================
// 4. DAILY FORECASTS & END-OF-DAY SETTLEMENT RITUAL ("ONE MORE DAY!")
// ============================================================================
const DailyForecastSpec& GetForecastSpec(DailyForecastKind kind) {
    static const std::array<DailyForecastSpec, static_cast<size_t>(DailyForecastKind::COUNT)> kSpecs = {{
        {DailyForecastKind::CLEAR_NORMAL,
         "Crisp Maplewood Morning", "CLEAR DAY",
         "Balanced traffic & steady thermals. Great day to plan your next upgrade.",
         TextureStyleSpec::SCHEM_BLUE, 1.00f, 1.00f, 1.00f, 0.0f},

        {DailyForecastKind::VIRAL_SURGE_DAY,
         "Citywide AI Hackathon Surge!", "VIRAL +45%",
         "1.45x user demand & +45% $/TOK billing all day! Prep cooling & watch queues.",
         TextureStyleSpec::SCHEM_AMBER, 1.45f, 1.45f, 1.00f, 0.0f},

        {DailyForecastKind::FLASH_HARDWARE_SALE,
         "Volt & Fin Flash Hardware Sale", "SALE -25%",
         "All server upgrades & bulk crates are 25% OFF today - stock up on silicon!",
         TextureStyleSpec::SCHEM_GREEN, 1.05f, 1.00f, 0.75f, 0.0f},

        {DailyForecastKind::HEATWAVE_WARNING,
         "Afternoon Heatwave Advisory", "HOT +6C",
         "+6C ambient heat, but high-priority emergency billing pays +25% $/TOK!",
         TextureStyleSpec::SCHEM_HEAT, 1.15f, 1.25f, 1.00f, 6.0f},

        {DailyForecastKind::INVESTOR_SPOT_CHECK,
         "Series-A Investor Spot Check", "AUDIT +30%",
         "Investors are watching! Billing +30% and high SLA earns extra Hale Bond.",
         TextureStyleSpec::SCHEM_TAB_CYAN, 1.25f, 1.30f, 1.00f, 0.0f},

        {DailyForecastKind::DATE_NIGHT_BONUS,
         "Cozy Maplewood Date Night", "2x MAYA BOND",
         "Cooking at home, gifts & on-time rent grant 2x Maya Heart Bond XP today!",
         {255, 138, 178, 255}, 1.00f, 1.05f, 1.00f, 0.0f},

        {DailyForecastKind::CYBER_CHATTER_DOUBLE_BOUNTY,
         "OmniCloud Cyber Chatter Alert", "2x VEX BOUNTY",
         "Zero-Day Vex is probing the neighborhood - repelling him pays DOUBLE bounty!",
         TextureStyleSpec::SCHEM_RED, 1.10f, 1.15f, 1.00f, 0.0f},

        {DailyForecastKind::COOL_RAIN_BONUS,
         "Cool Rainy Productivity Day", "COOL -4C",
         "-4C natural rack cooling! Ideal for pushing aggressive clocks & Overclock surges.",
         TextureStyleSpec::SCHEM_BLUE, 1.15f, 1.10f, 1.00f, -4.0f}
    }};
    const size_t idx = static_cast<size_t>(std::clamp(static_cast<int>(kind), 0,
                                                      static_cast<int>(DailyForecastKind::COUNT) - 1));
    return kSpecs[idx];
}

void ResetTodayLedger(GameContext& ctx) {
    auto& d = ctx.campaign.today;
    d = DayLedgerSnapshot{};
    d.dayNumber = ctx.economy.dayNumber;
    d.startCompany = ctx.economy.companyMoney;
    d.startPersonal = ctx.economy.personalMoney;
}

void BeginEndOfDaySettlement(GameContext& ctx, const AudioBank& audio, bool fromLateCurfew, bool earlyIdleSkip) {
    auto& camp = ctx.campaign;
    auto& d = camp.today;
    d.dayNumber = ctx.economy.dayNumber;
    d.earlyIdleSkip = earlyIdleSkip;
    d.netCompany = ctx.economy.companyMoney - d.startCompany;
    d.netPersonal = ctx.economy.personalMoney - d.startPersonal;
    d.finesPaid = ctx.server.totalFinesToday;
    d.powerBillsPaid = ctx.server.totalPowerBillsToday;
    d.debtInterestAdded = 0.0;
    if (ctx.economy.companyDebt > 0.5) {
        d.debtInterestAdded = std::round(ctx.economy.companyDebt * 0.10);
        ctx.economy.companyDebt = std::min(800.0, ctx.economy.companyDebt + d.debtInterestAdded);
    }
    d.cameHomeLate = fromLateCurfew || (!earlyIdleSkip && (ctx.world.timeOfDay01 >= 0.92f || ctx.world.timeOfDay01 <= 0.14f));
    d.rentMissedToday = ctx.economy.rentOverdue;

    if (d.peakTokPerSec > camp.allTimePeakTokPerSec + 0.5f) {
        camp.allTimePeakTokPerSec = d.peakTokPerSec;
        d.beatAllTimePeak = true;
    }

    const float slaRatio = (d.slaTotalSamples > 0)
                         ? (static_cast<float>(d.slaGoodSamples) / static_cast<float>(d.slaTotalSamples))
                         : 1.0f;

    // Score today's overall achievement grade (S / A / B / C)
    float score = 45.0f;
    score += std::min(22.0f, static_cast<float>(d.sRanksEarned) * 9.0f);
    score += std::min(16.0f, static_cast<float>(d.crisesSolved) * 8.0f);
    score += std::min(15.0f, static_cast<float>(d.contractsFinished) * 15.0f);
    if (slaRatio >= 0.90f) score += 12.0f;
    if (d.cookedWithMaya) score += 8.0f;
    if (d.rentMissedToday) score -= 18.0f;
    if (fromLateCurfew) score -= 10.0f;

    if (earlyIdleSkip) {
        d.dailyGrade = 'C';
    } else if (score >= 86.0f) d.dailyGrade = 'S';
    else if (score >= 70.0f) d.dailyGrade = 'A';
    else if (score >= 52.0f) d.dailyGrade = 'B';
    else d.dailyGrade = 'C';

    // Daily Excellence Personal Bonus & Maya Studio Co-Income!
    // Early unworked day-skip still skips straight to next morning cleanly without granting free idle bonuses.
    if (earlyIdleSkip) {
        d.dailyBonusPers = 0.0;
        d.studioIncomePaid = 0.0;
    } else {
        d.dailyBonusPers = (d.dailyGrade == 'S') ? 35.0 : ((d.dailyGrade == 'A') ? 22.0 : ((d.dailyGrade == 'B') ? 12.0 : 5.0));
        if (camp.todayForecast == DailyForecastKind::INVESTOR_SPOT_CHECK && slaRatio >= 0.90f) {
            ctx.economy.companyMoney += 110.0;
            d.dailyBonusPers += 35.0;
            AddNpcBondXp(ctx, NpcBondId::MR_HALE, 25, audio, true);
        }

        const double tierStudio = GetHomeTierSpec(ctx.economy.homeUpgradeTier).dailyStudioIncome;
        const double bondStudio = (GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 4) ? 25.0 : 0.0;
        const double spouseStipend = GetSpouseArchetype(ctx.profile.spouseId).dailyStipendPers;
        d.studioIncomePaid = tierStudio + bondStudio + spouseStipend;
    }

    // Emotional Mirror: Maya reacts directly to how you actually lived today!
    const std::string pName = ctx.profile.playerName.empty() ? "Alex" : ctx.profile.playerName;
    if (earlyIdleSkip) {
        d.mayaExpr = 0;
        d.mayaReaction = fmt::format("Taking a quiet rest day, {}? Sleep tight - tomorrow starts fresh and bright!", pName);
    } else if (camp.mortgagePaidOff && d.dayNumber == ctx.economy.dayNumber && d.dailyGrade == 'S') {
        d.mayaExpr = 1;
        d.mayaReaction = fmt::format("Zero rent, S-Rank uptime, and we're smiling under our own roof. Best day yet, {}!", pName);
    } else if (d.cookedWithMaya) {
        d.mayaExpr = 1;
        d.mayaReaction = fmt::format("Dinner smelled incredible tonight, {}! Cooking together makes the busiest days worth it.", pName);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 14, audio, true);
    } else if (d.rentMissedToday) {
        d.mayaExpr = 2;
        d.mayaReaction = "The landlord left another reminder on the door... Let's settle rent first thing tomorrow, okay?";
    } else if (fromLateCurfew || ctx.tech.moodBracket == MoodBracket::SAD_BURNOUT) {
        d.mayaExpr = 2;
        d.mayaReaction = fmt::format("You walked in completely drained, {}... Please take a breather tomorrow. I care about you more than any rack.", pName);
    } else if (d.beatAllTimePeak || d.contractsFinished > 0) {
        d.mayaExpr = 1;
        d.mayaReaction = fmt::format("Look at those numbers - {:.0f} TOK/s peak! {} is growing into something huge, {}!", d.peakTokPerSec, ctx.profile.datacenterName, pName);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 10, audio, true);
    } else if (d.dailyGrade == 'S' || d.dailyGrade == 'A') {
        d.mayaExpr = 1;
        d.mayaReaction = fmt::format("Smooth shift today, {}! Rest up - tomorrow looks like a big one.", pName);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 8, audio, true);
    } else {
        d.mayaExpr = 0;
        d.mayaReaction = "Quiet day on the books, and you made it home in one piece. Let's recharge for tomorrow!";
    }

    // Ensure tomorrow's exciting forecast & supply chain status are rolled and visible on the settlement card!
    camp.tomorrowForecast = RollForecast(ctx.economy.dayNumber + 1, camp.chapter);
    ctx.server.tomorrowShortage = RollDailySupplyShortage(ctx.economy.dayNumber + 1, camp.chapter);
    camp.lastDaySummary = d;

    ctx.ui.activeModal = ActiveModal::DAY_SUMMARY;
    ctx.ui.modalAnimTimer = 0.0f;
    audio.PlayStampThump();
}

void StartNextDayFromSummary(GameContext& ctx, const AudioBank& audio) {
    auto& camp = ctx.campaign;
    const auto& sum = camp.lastDaySummary;

    // Pay daily bonus + Maya's Studio income!
    ctx.economy.personalMoney += sum.dailyBonusPers + sum.studioIncomePaid;
    camp.dayStreakCount += 1;

    // Advance morning & restore technician vitals
    ctx.economy.dayNumber += 1;
    ctx.tech.energy = sum.cameHomeLate ? 86.0f : 100.0f;
    ctx.tech.health = std::min(100.0f, ctx.tech.health + 25.0f);
    ctx.tech.stressNoise = 0.0f;
    if (ctx.economy.groceriesStock > 0 && ctx.tech.hunger < 75.0f) {
        ctx.economy.groceriesStock -= 1;
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 35.0f);
    }
    // Maya Lv2 Packed Lunchbox perk!
    if (GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 2) {
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 25.0f);
    }
    const float homeMoodBonus = (ctx.economy.homeUpgradeTier >= 2) ? 26.0f : 20.0f;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + homeMoodBonus);
    ctx.tech.stamina = ctx.tech.maxStamina;
    ctx.world.timeOfDay01 = 0.334f; // Crisp bright 8:00 AM sunrise!
    ctx.world.dailyPropUsedMask = 0u;

    // Flip Tomorrow's Forecast & Supply Chain Shortage -> Today!
    camp.todayForecast = camp.tomorrowForecast;
    camp.tomorrowForecast = RollForecast(ctx.economy.dayNumber + 1, camp.chapter);
    ctx.server.activeShortage = ctx.server.tomorrowShortage;
    ctx.server.tomorrowShortage = RollDailySupplyShortage(ctx.economy.dayNumber + 1, camp.chapter);
    camp.capacitorUsedToday = false;
    camp.freeEspressoUsedToday = false;
    camp.dinnerPingSentToday = false;
    if (camp.freeClinicCooldownDays > 0) camp.freeClinicCooldownDays -= 1;

    // v3.1 Essential NPC daily cycles (Maya Home Harmony, Mr. Hale Standup, Marcus Deals/Bypass, Sam Specials/Coupons)
    if (ctx.world.activeScene == SceneId::INTERIOR_HOME && !sum.cameHomeLate) {
        ctx.economy.daysSinceHomeVisit = 0;
        ctx.economy.homeHarmonyTimer = 180.0f;
    } else if (ctx.economy.homeHarmonyTimer > 0.0f) {
        ctx.economy.daysSinceHomeVisit = 0;
    } else {
        ctx.economy.daysSinceHomeVisit += 1;
        if (ctx.economy.daysSinceHomeVisit >= 2) {
            ctx.economy.messages.push_back({GetSpouseDisplayName(ctx.profile), "Haven't seen you at home in a couple days... drop by when you can!", false});
            if (ctx.economy.messages.size() > 8) ctx.economy.messages.erase(ctx.economy.messages.begin());
            ctx.economy.unreadPhoneAlert = true;
        }
    }
    if (ctx.economy.dayNumber >= 2) {
        ctx.economy.bossStandupPending = true;
    }
    ctx.economy.marcusShortageBypassUsedToday = false;
    ctx.economy.marcusDailyDealUsedToday = false;
    ctx.economy.marcusDailyDealKind = (ctx.economy.dayNumber + camp.chapter) % 3;
    ctx.economy.samCouponClaimedToday = false;
    ctx.economy.samDailySpecialIdx = (ctx.economy.dayNumber * 2 + camp.chapter) % 3;

    if (camp.todayForecast == DailyForecastKind::HEATWAVE_WARNING) {
        ctx.world.weather = WorldState::WeatherKind::HEATWAVE;
        ctx.world.weatherTimer = 140.0f;
    } else if (camp.todayForecast == DailyForecastKind::COOL_RAIN_BONUS) {
        ctx.world.weather = WorldState::WeatherKind::RAIN;
        ctx.world.weatherTimer = 140.0f;
    } else {
        ctx.world.weather = WorldState::WeatherKind::CLEAR;
        ctx.world.weatherTimer = 135.0f;
    }

    ResetTodayLedger(ctx);
    ctx.server.totalFinesToday = 0.0;
    ctx.server.totalPowerBillsToday = 0.0;
    RecordPlayerAction(ctx, 10.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    NotifySelfCareUsed(ctx, audio);

    ctx.ui.activeModal = ActiveModal::NONE;
    audio.PlayCoin();

    const auto& fc = GetForecastSpec(camp.todayForecast);
    const std::string shortTag = (ctx.server.activeShortage != SupplyShortageKind::NONE)
                               ? fmt::format(" | SHORTAGE: {}", GetSupplyShortageLabel(ctx.server.activeShortage))
                               : std::string();
    ctx.ui.toastText = fmt::format("DAY {} MORNING - {}!{}",
                                   ctx.economy.dayNumber, fc.headline, shortTag);
    ctx.ui.toastColor = (ctx.server.activeShortage != SupplyShortageKind::NONE) ? TextureStyleSpec::SCHEM_AMBER : fc.accent;
    ctx.ui.toastTimer = 5.0f;

    // Schedule a calm personal/moral dilemma starting Day 3 (after a 14s morning breather — never frame-0 popup spam!)
    if (ctx.economy.dayNumber >= 3 && (ctx.economy.dayNumber - camp.lastDilemmaDay) >= 2 && !camp.dilemma.active) {
        camp.pendingDilemmaDelaySec = 14.0f;
    }
}

void AdvanceMidnightDayRollover(GameContext& ctx, const AudioBank& audio) {
    auto& camp = ctx.campaign;
    ctx.economy.dayNumber += 1;
    ctx.world.dailyPropUsedMask = 0u;

    camp.todayForecast = camp.tomorrowForecast;
    camp.tomorrowForecast = RollForecast(ctx.economy.dayNumber + 1, camp.chapter);
    ctx.server.activeShortage = ctx.server.tomorrowShortage;
    ctx.server.tomorrowShortage = RollDailySupplyShortage(ctx.economy.dayNumber + 1, camp.chapter);
    camp.capacitorUsedToday = false;
    camp.freeEspressoUsedToday = false;
    camp.dinnerPingSentToday = false;
    if (camp.freeClinicCooldownDays > 0) camp.freeClinicCooldownDays -= 1;

    if (ctx.economy.dayNumber >= 2) {
        ctx.economy.bossStandupPending = true;
    }
    ctx.economy.marcusShortageBypassUsedToday = false;
    ctx.economy.marcusDailyDealUsedToday = false;
    ctx.economy.marcusDailyDealKind = (ctx.economy.dayNumber + camp.chapter) % 3;
    ctx.economy.samCouponClaimedToday = false;
    ctx.economy.samDailySpecialIdx = (ctx.economy.dayNumber * 2 + camp.chapter) % 3;

    if (camp.todayForecast == DailyForecastKind::HEATWAVE_WARNING) {
        ctx.world.weather = WorldState::WeatherKind::HEATWAVE;
        ctx.world.weatherTimer = 120.0f;
    } else if (camp.todayForecast == DailyForecastKind::COOL_RAIN_BONUS) {
        ctx.world.weather = WorldState::WeatherKind::RAIN;
        ctx.world.weatherTimer = 120.0f;
    }

    ctx.server.totalFinesToday = 0.0;
    ctx.server.totalPowerBillsToday = 0.0;
    ResetTodayLedger(ctx);

    if (ctx.appScreen == AppScreen::PLAYING) {
        const auto& fc = GetForecastSpec(camp.todayForecast);
        ctx.ui.toastText = fmt::format("MIDNIGHT -> DAY {} ({}) | Sleep in Home Bed anytime to rest & settle!",
                                       ctx.economy.dayNumber, fc.shortBadge);
        ctx.ui.toastColor = fc.accent;
        ctx.ui.toastTimer = 4.6f;
        audio.PlayTicketPing();
    }
}

// ============================================================================
// 5. 5-CHAPTER DUAL-DREAM CAMPAIGN, SURGES & PROMOTIONS
// ============================================================================
const char* GetCareerTitleForChapter(int chapter) {
    switch (chapter) {
        case 1:  return "Junior Tech";
        case 2:  return "Systems Engineer";
        case 3:  return "Lead SRE";
        case 4:  return "Principal Architect";
        case 5:  return "VP of Infrastructure";
        default: return "Chief AI Founder";
    }
}

ChapterStatusView EvaluateChapterStatus(const GameContext& ctx) {
    ChapterStatusView v{};
    const int ch = std::clamp(ctx.campaign.chapter, 1, 6);
    v.chapter = ch;
    v.careerRank = GetCareerTitleForChapter(ch);
    v.climaxCompleted = ctx.campaign.chapterClimaxDone;

    if (ch == 1) {
        v.title = "Chapter 1: Keeping the Lights On";
        v.climaxName = "Local News Spotlight Surge";
        v.goals[0] = {"Reach Day 3+ & Complete 2 AI Contracts", ctx.economy.dayNumber >= 3 && ctx.progression.contractsCompleted >= 2};
        v.goals[1] = {"Pay Home Rent on time (or own home)", ctx.progression.rentsPaidOnTime >= 1 || ctx.campaign.mortgagePaidOff};
        v.goals[2] = {"Reach 75+ TOK/s peak server output", ctx.progression.maxThroughputTok >= 75.0f};
    } else if (ch == 2) {
        v.title = "Chapter 2: The Midnight Spike";
        v.climaxName = "CodePilot Launch Rush";
        v.goals[0] = {"Unlock Compute Cluster C2 (Day 5+)", ctx.server.clusters[1].unlocked && ctx.economy.dayNumber >= 5};
        v.goals[1] = {"Repel Zero-Day Vex (Counter-Hack)", ctx.server.hackerAttacksDefended >= 1};
        v.goals[2] = {"Upgrade Home Tier 2 OR Maya Heart Lv2",
                      ctx.economy.homeUpgradeTier >= 2 || GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 2};
    } else if (ch == 3) {
        v.title = "Chapter 3: Balance & Burnout";
        v.climaxName = "Series-A Investor Live Audit";
        v.goals[0] = {"Upgrade Home to Tier 3 (Maya's Studio)", ctx.economy.homeUpgradeTier >= 3};
        v.goals[1] = {"Reach 180+ TOK/s peak server output", ctx.progression.maxThroughputTok >= 180.0f};
        v.goals[2] = {"Earn 1 Gold SLA Contract OR Bond Lv3",
                      ctx.campaign.goldSlaContracts >= 1 || CountBondsAtLeast(ctx, 3) >= 1};
    } else if (ch == 4) {
        v.title = "Chapter 4: The Firewall War";
        v.climaxName = "Grid Storm & OmniCloud Siege";
        v.goals[0] = {"Unlock Compute Cluster C3", ctx.server.clusters[2].unlocked};
        v.goals[1] = {"Defend against Zero-Day Vex 2 times", ctx.server.hackerAttacksDefended >= 2};
        v.goals[2] = {"Reach Heart Lv3 with 2+ townspeople", CountBondsAtLeast(ctx, 3) >= 2};
    } else if (ch == 5) {
        v.title = "Chapter 5: You're IT! (Finale)";
        v.climaxName = "Frontier AGI Launch Showdown";
        v.goals[0] = {"Pay Off Dream Home Mortgage (Tier 4)", ctx.campaign.mortgagePaidOff || ctx.economy.homeUpgradeTier >= 4};
        v.goals[1] = {"Reach 320+ TOK/s peak server output", ctx.progression.maxThroughputTok >= 320.0f};
        v.goals[2] = {"Complete 4+ AI Workload Contracts", ctx.progression.contractsCompleted >= 4};
    } else {
        v.title = "Endless Prestige Mode";
        v.climaxName = "Global Sovereign AI Benchmark";
        const float targetTok = 420.0f + static_cast<float>(ctx.campaign.prestigeLevel) * 140.0f;
        v.goals[0] = {fmt::format("Hit {:.0f}+ TOK/s Prestige Benchmark", targetTok), ctx.progression.maxThroughputTok >= targetTok};
        v.goals[1] = {"Max 4 Architecture Mod Synergies", ctx.campaign.equippedModCount >= 4};
        v.goals[2] = {"Reach Heart Lv5 with Maya or Bit",
                      GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 5 || GetNpcHeartLevel(ctx, NpcBondId::BIT_CAT) >= 5};
    }

    v.readyForClimax = v.goals[0].completed && v.goals[1].completed && v.goals[2].completed && !ctx.campaign.surge.active;
    return v;
}

void TriggerTrafficSurge(GameContext& ctx, bool isChapterClimax, const AudioBank& audio) {
    auto& s = ctx.campaign.surge;
    if (s.active) return;

    s = TrafficSurgeState{};
    s.active = true;
    s.isChapterClimax = isChapterClimax;
    s.chapterTarget = isChapterClimax ? ctx.campaign.chapter : 0;

    if (isChapterClimax) {
        const int ch = std::clamp(ctx.campaign.chapter, 1, 6);
        switch (ch) {
            case 1:
                s.title = "CLIMAX: LOCAL NEWS SPOTLIGHT!";
                s.subtitle = "1.65x Traffic & 1.5x $/TOK - Keep racks humming!";
                s.demandMult = 1.65f; s.billingMult = 1.50f;
                s.maxTime = 35.0f; s.reqTarget = 240.0f;
                s.rewardCorp = 150.0; s.rewardPers = 55.0;
                break;
            case 2:
                s.title = "CLIMAX: CODEPILOT LAUNCH RUSH!";
                s.subtitle = "1.85x Demand & 1.6x $/TOK - Outpace the spike!";
                s.demandMult = 1.85f; s.billingMult = 1.60f;
                s.maxTime = 45.0f; s.reqTarget = 480.0f;
                s.rewardCorp = 240.0; s.rewardPers = 80.0;
                break;
            case 3:
                s.title = "CLIMAX: SERIES-A LIVE INVESTOR AUDIT!";
                s.subtitle = "Hold < 83C & Zero Breaker Trips while serving 780 REQ!";
                s.isInvestorAudit = true;
                s.demandMult = 2.00f; s.billingMult = 1.75f;
                s.maxTime = 55.0f; s.reqTarget = 780.0f;
                s.maxAllowedTempC = 83.5f;
                s.forbidBreakerTrip = true;
                s.rewardCorp = 360.0; s.rewardPers = 115.0;
                break;
            case 4:
                s.title = "CLIMAX: GRID STORM & OMNICLOUD SIEGE!";
                s.subtitle = "2.2x Traffic wave - survive storm surges & serve 1150 REQ!";
                s.demandMult = 2.20f; s.billingMult = 1.85f;
                s.maxTime = 60.0f; s.reqTarget = 1150.0f;
                s.rewardCorp = 500.0; s.rewardPers = 150.0;
                ctx.world.weather = WorldState::WeatherKind::GRID_STORM;
                ctx.world.weatherTimer = 65.0f;
                break;
            default:
                s.title = "GRAND FINALE: FRONTIER AGI LAUNCH!";
                s.subtitle = "2.45x Viral Tsunami & 2.0x $/TOK - Show the world YOU'RE IT!";
                s.demandMult = 2.45f; s.billingMult = 2.00f;
                s.maxTime = 70.0f; s.reqTarget = 1650.0f;
                s.rewardCorp = 850.0; s.rewardPers = 260.0;
                break;
        }
    } else {
        // Exciting mid-day Viral Flash Surge!
        s.title = "VIRAL TRAFFIC SURGE!";
        s.subtitle = "1.75x Demand & 1.55x $/TOK - Complete rush target for jackpot!";
        s.demandMult = 1.75f;
        s.billingMult = 1.55f;
        s.maxTime = 38.0f;
        const float baseReq = std::max(180.0f, ctx.server.rawUsersReqPerSec * 24.0f);
        s.reqTarget = std::round(baseReq / 10.0f) * 10.0f;
        s.rewardCorp = 125.0 + static_cast<double>(ctx.campaign.chapter) * 35.0;
        s.rewardPers = 42.0 + static_cast<double>(ctx.campaign.chapter) * 12.0;
    }

    s.timeLeft = s.maxTime;
    s.reqProgress = 0.0f;
    s.failedConstraint = false;

    audio.PlayTicketPing();
    ctx.world.cameraShake = std::max(ctx.world.cameraShake, 4.0f);
    ctx.ui.toastText = fmt::format("{} ({:.0f}s) - Target {:.0f} REQ!", s.title, s.maxTime, s.reqTarget);
    ctx.ui.toastColor = isChapterClimax ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 4.6f;
}

bool TriggerChapterClimax(GameContext& ctx, const AudioBank& audio) {
    const ChapterStatusView st = EvaluateChapterStatus(ctx);
    if (!st.readyForClimax) {
        audio.PlayAlert();
        ctx.ui.toastText = "Complete all 3 Chapter Goals first to launch the Climax Event!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.8f;
        return false;
    }
    ctx.ui.activeModal = ActiveModal::NONE;
    TriggerTrafficSurge(ctx, true, audio);
    return true;
}

void UpdateTrafficSurge(GameContext& ctx, const AudioBank& audio, float dt) {
    auto& s = ctx.campaign.surge;
    if (!s.active) return;

    s.timeLeft = std::max(0.0f, s.timeLeft - dt);
    const float reqPerSec = ctx.server.outputTokPerSec / static_cast<float>(std::max(1, ctx.server.tokensPerReq));
    s.reqProgress += reqPerSec * dt;

    if (s.forbidBreakerTrip && ctx.server.breakerTripped) {
        s.failedConstraint = true;
    }
    if (s.maxAllowedTempC < 150.0f && ctx.server.currentTempC > s.maxAllowedTempC) {
        s.failedConstraint = true;
    }

    const bool hitTarget = (s.reqProgress >= s.reqTarget) && !s.failedConstraint;
    if (hitTarget) {
        const bool wasClimax = s.isChapterClimax;
        const int targetCh = s.chapterTarget;
        const double rCorp = s.rewardCorp;
        const double rPers = s.rewardPers;
        const std::string doneTitle = s.title;

        s.active = false;
        ctx.economy.companyMoney += rCorp;
        ctx.economy.personalMoney += rPers;
        ctx.campaign.today.crisesSolved += 1;
        ctx.campaign.reputationStars = std::min(5, ctx.campaign.reputationStars + 1);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 14.0f);
        RecordPlayerAction(ctx, 35.0f);
        AddNpcBondXp(ctx, NpcBondId::MR_HALE, wasClimax ? 40 : 20, audio, false);
        AddNpcBondXp(ctx, NpcBondId::MAYA, wasClimax ? 30 : 12, audio, true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

        audio.PlayFanfare();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                               WorldState::ParticleKind::COIN, 6);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 54.0f},
                               fmt::format("SURGE CLEARED! +${:.0f}C / +${:.0f}P", rCorp, rPers),
                               TextureStyleSpec::SCHEM_GREEN);

        if (wasClimax && targetCh == ctx.campaign.chapter) {
            if (ctx.campaign.chapter < 5) {
                ctx.campaign.chapter += 1;
                ctx.campaign.chapterClimaxDone = false;
                PrepareModDraft(ctx);
                PreparePromotionCutscene(ctx, ctx.campaign.chapter, false);
                ctx.ui.activeModal = ActiveModal::CHAPTER_FINALE;
                ctx.ui.modalAnimTimer = 0.0f;
            } else if (ctx.campaign.chapter == 5) {
                ctx.campaign.chapter = 6;
                ctx.campaign.campaignCompleted = true;
                ctx.campaign.endlessModeActive = true;
                ctx.campaign.prestigeLevel += 1;
                ctx.campaign.reputationStars = 5;
                PreparePromotionCutscene(ctx, 6, true);
                ctx.ui.activeModal = ActiveModal::CHAPTER_FINALE;
                ctx.ui.modalAnimTimer = 0.0f;
            } else {
                // Endless Prestige Milestone!
                ctx.campaign.prestigeLevel += 1;
                ctx.ui.toastText = fmt::format("PRESTIGE TIER {} CLEARED! +${:.0f} Corp & +${:.0f} Pers!",
                                               ctx.campaign.prestigeLevel, rCorp, rPers);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                ctx.ui.toastTimer = 4.8f;
            }
        } else {
            ctx.ui.toastText = fmt::format("{} CLEARED! +${:.0f} Corp & +${:.0f} Pers!", doneTitle, rCorp, rPers);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 4.4f;
        }
        return;
    }

    if (s.timeLeft <= 0.0f || s.failedConstraint) {
        const std::string failTitle = s.title;
        const bool constraintFail = s.failedConstraint;
        s.active = false;
        audio.PlayAlert();
        ctx.ui.toastText = constraintFail
            ? fmt::format("{} FAILED (Thermal/Breaker Limit)! Upgrade cooling/PSU and retry in [J] Goals!", failTitle)
            : fmt::format("{} timed out ({:.0f}/{:.0f} REQ). Tune hardware & retry anytime!", failTitle, s.reqProgress, s.reqTarget);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 4.5f;
    }
}

// ============================================================================
// 6. MORAL & LIFE DILEMMAS (2-Choice Human Trade-Offs)
// ============================================================================
void TriggerDilemma(GameContext& ctx, int forceIdx, const AudioBank& audio) {
    if (ctx.campaign.dilemma.active) return;
    const auto& cat = GetDilemmaCatalog();
    int pick = forceIdx;
    if (pick < 0 || pick >= static_cast<int>(cat.size())) {
        for (int i = 0; i < static_cast<int>(cat.size()); ++i) {
            if ((ctx.campaign.seenDilemmasMask & (1u << static_cast<uint32_t>(i))) == 0u) {
                pick = i;
                break;
            }
        }
    }
    if (pick < 0 || pick >= static_cast<int>(cat.size())) return;

    const auto& tpl = cat[static_cast<size_t>(pick)];
    auto& d = ctx.campaign.dilemma;
    d.active = true;
    d.dilemmaId = pick;
    d.title = FormatSpouseText(ctx.profile, tpl.title);
    d.speaker = FormatSpouseText(ctx.profile, tpl.speaker);
    d.portraitId = tpl.portraitId;
    d.portraitExpr = tpl.portraitExpr;
    d.prompt = FormatSpouseText(ctx.profile, tpl.prompt);
    d.choiceALabel = FormatSpouseText(ctx.profile, tpl.aLabel);
    d.choiceASub = FormatSpouseText(ctx.profile, tpl.aSub);
    d.choiceBLabel = FormatSpouseText(ctx.profile, tpl.bLabel);
    d.choiceBSub = FormatSpouseText(ctx.profile, tpl.bSub);

    ctx.campaign.seenDilemmasMask |= (1u << static_cast<uint32_t>(pick));
    ctx.campaign.lastDilemmaDay = ctx.economy.dayNumber;
    ctx.ui.activeModal = ActiveModal::DILEMMA;
    ctx.ui.modalAnimTimer = 0.0f;
    audio.PlayTicketPing();
}

bool CanAffordDilemmaChoice(const GameContext& ctx, int dilemmaId, bool choseA, std::string* outReason) {
    if (dilemmaId == 1 && choseA && ctx.economy.companyMoney + 0.001 < 55.0) {
        if (outReason) *outReason = "Need $55 Corp";
        return false;
    }
    if (dilemmaId == 3 && choseA && ctx.economy.companyMoney + 0.001 < 110.0) {
        if (outReason) *outReason = "Need $110 Corp";
        return false;
    }
    if (dilemmaId == 4 && choseA && ctx.economy.personalMoney + 0.001 < 18.0) {
        if (outReason) *outReason = "Need $18 Pers";
        return false;
    }
    if (dilemmaId == 5 && choseA && ctx.economy.personalMoney + 0.001 < 26.0) {
        if (outReason) *outReason = "Need $26 Pers";
        return false;
    }
    if (dilemmaId == 7 && !choseA && ctx.economy.companyMoney + 0.001 < 75.0) {
        if (outReason) *outReason = "Need $75 Corp";
        return false;
    }
    return true;
}

void ResolveDilemmaChoice(GameContext& ctx, bool choseA, const AudioBank& audio) {
    if (!ctx.campaign.dilemma.active) return;
    const int id = ctx.campaign.dilemma.dilemmaId;
    std::string why;
    if (!CanAffordDilemmaChoice(ctx, id, choseA, &why)) {
        audio.PlayErrorBuzz();
        ctx.ui.toastText = fmt::format("Cannot choose this option ({}) - pick the other option!", why);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.8f;
        return;
    }
    ctx.campaign.dilemma.active = false;
    ctx.campaign.totalDilemmasResolved += 1;
    ctx.ui.activeModal = ActiveModal::NONE;

    std::string outcomeMsg;
    switch (id) {
        case 0: // Maya's Gallery Night vs Enterprise Cutover
            if (choseA) {
                ctx.campaign.epilogueFlagsMask |= (1u << 0);
                AddNpcBondXp(ctx, NpcBondId::MAYA, 45, audio);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 22.0f);
                ctx.server.jobRequestsCompleted *= 0.92f;
                outcomeMsg = "Maya beamed seeing you in the front row! (+45 Maya Bond, +22 Mood)";
            } else {
                ctx.economy.companyMoney += 210.0;
                ctx.economy.personalMoney += 65.0;
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 25, audio);
                AddNpcBondXp(ctx, NpcBondId::MAYA, -18, audio, true);
                outcomeMsg = "Cutover succeeded (+$210 Corp, +$65 Pers), though Maya texted she missed you...";
            }
            break;
        case 1: // Metro Clinic Emergency MRI Compute
            if (choseA) {
                ctx.campaign.epilogueFlagsMask |= (1u << 1);
                ctx.economy.companyMoney = std::max(0.0, ctx.economy.companyMoney - 55.0);
                AddNpcBondXp(ctx, NpcBondId::DR_VANCE, 50, audio);
                ctx.campaign.reputationStars = std::min(5, ctx.campaign.reputationStars + 1);
                outcomeMsg = "Dr. Vance cleared all patient scans in time! (+50 Vance Bond, +1 Rep Star)";
            } else {
                ctx.economy.companyMoney += 85.0;
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 10, audio);
                AddNpcBondXp(ctx, NpcBondId::DR_VANCE, -10, audio, true);
                outcomeMsg = "Kept commercial SLA locked (+$85 Corp, +10 Hale Bond).";
            }
            break;
        case 2: // Zero-Day Vex's Bribe
            if (choseA) {
                ctx.campaign.epilogueFlagsMask |= (1u << 2);
                ctx.economy.companyMoney += 75.0;
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 35, audio);
                AddNpcBondXp(ctx, NpcBondId::MAYA, 15, audio);
                outcomeMsg = "Integrity held! Mr. Hale rewarded your firewall report (+$75 Corp, +35 Hale Bond).";
            } else {
                ctx.economy.personalMoney += 240.0;
                ctx.campaign.contractSla01 = std::max(0.45f, ctx.campaign.contractSla01 - 0.20f);
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, -25, audio, true);
                outcomeMsg = "Wired +$240 Personal cash... though Hale noticed an unexplained SLA dip.";
            }
            break;
        case 3: // Marcus's Experimental Prototype
            if (choseA) {
                ctx.campaign.epilogueFlagsMask |= (1u << 3);
                ctx.economy.companyMoney = std::max(0.0, ctx.economy.companyMoney - 110.0);
                auto& cl = ctx.server.clusters[static_cast<size_t>(std::clamp(ctx.server.selectedClusterIdx, 0, 2))];
                if (cl.unlocked && cl.installedCores < cl.maxCores) {
                    cl.installedCores += 1;
                    if (cl.installedCores == 6) {
                        RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
                    }
                } else {
                    ctx.server.clusters[0].hbmMaxTokPerSec += 60.0f;
                }
                ctx.server.currentTempC = std::min(82.0f, ctx.server.currentTempC + 14.0f);
                AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 30, audio);
                outcomeMsg = "Prototype silicon screaming fast! (+1 Bonus Core, +30 Merchant Bond!)";
            } else {
                ctx.economy.personalMoney += 30.0;
                ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 12.0f);
                AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 15, audio);
                outcomeMsg = "Played it safe with certified parts (+$30 Pers bonus, -12 Stress).";
            }
            break;
        case 4: // Rainy Night Kitten Rescue
            if (choseA) {
                ctx.campaign.epilogueFlagsMask |= (1u << 4);
                ctx.economy.personalMoney = std::max(0.0, ctx.economy.personalMoney - 18.0);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 18.0f);
                AddNpcBondXp(ctx, NpcBondId::BIT_CAT, 55, audio);
                AddNpcBondXp(ctx, NpcBondId::MAYA, 20, audio);
                outcomeMsg = "Bit curled right beside the rescued kitten! (+55 Bit Bond, +20 Maya Bond, +18 Mood)";
            } else {
                ctx.economy.companyMoney += 45.0;
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 10, audio);
                outcomeMsg = "Shelter picked up the kitten safely while you kept racks green (+$45 Corp).";
            }
            break;
        case 5: // Anniversary Ramen vs Overtime Sprint
            if (choseA) {
                ctx.economy.personalMoney = std::max(0.0, ctx.economy.personalMoney - 26.0);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 20.0f);
                ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 35.0f);
                ctx.campaign.today.cookedWithMaya = true;
                AddNpcBondXp(ctx, NpcBondId::MAYA, 40, audio);
                AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 25, audio);
                outcomeMsg = "Golden truffle ramen made Maya's whole week! (+40 Maya Bond, +20 Mood)";
            } else {
                ctx.economy.companyMoney += 130.0;
                ctx.economy.personalMoney += 55.0;
                ctx.tech.energy = std::max(10.0f, ctx.tech.energy - 12.0f);
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 15, audio);
                outcomeMsg = "Overtime sprint banked +$130 Corp & +$55 Pers!";
            }
            break;
        case 6: // High School Robotics Tour
            if (choseA) {
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 15.0f);
                ctx.campaign.reputationStars = std::min(5, ctx.campaign.reputationStars + 1);
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 30, audio);
                AddNpcBondXp(ctx, NpcBondId::MAYA, 20, audio);
                outcomeMsg = "The kids loved watching live packets flow! (+30 Hale Bond, +1 Rep Star)";
            } else {
                ctx.economy.companyMoney += 95.0;
                ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 15.0f);
                outcomeMsg = "Sent detailed architecture diagrams (+$95 Corp, +15 Energy).";
            }
            break;
        default: // OmniCloud Headhunter Call
            if (choseA) {
                ctx.economy.companyMoney += 180.0;
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 50, audio);
                AddNpcBondXp(ctx, NpcBondId::MAYA, 35, audio);
                outcomeMsg = "Turned OmniCloud down cold! Investors doubled down (+$180 Corp, +50 Hale Bond)!";
            } else {
                ctx.economy.personalMoney += 140.0;
                ctx.economy.companyMoney = std::max(0.0, ctx.economy.companyMoney - 75.0);
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 15, audio);
                outcomeMsg = "Negotiated a +$140 Personal retention package!";
            }
            break;
    }

    RecordPlayerAction(ctx, 14.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    audio.PlayCoin();
    ctx.ui.toastText = FormatSpouseText(ctx.profile, outcomeMsg);
    ctx.ui.toastColor = choseA ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_AMBER;
    ctx.ui.toastTimer = 4.6f;
}

// ============================================================================
// 7. LIFECYCLE & CONTINUOUS CAMPAIGN TICK
// ============================================================================
void InitCampaign(CampaignState& camp) {
    camp = CampaignState{};
    camp.chapter = 1;
    camp.equippedMods.fill(-1);
    camp.draftPool.fill(-1);
    camp.todayForecast = DailyForecastKind::CLEAR_NORMAL;
    camp.tomorrowForecast = DailyForecastKind::VIRAL_SURGE_DAY;
    for (auto& b : camp.bonds) {
        b.xp = 0;
        b.heartLevel = 1;
    }
}

float GetFinalUpgradeCostMultiplier(const GameContext& ctx) {
    float m = GetForecastSpec(ctx.campaign.todayForecast).upgradeCostMult;
    if (GetNpcHeartLevel(ctx, NpcBondId::MERCHANTS) >= 5) {
        m *= 0.90f; // VIP Tech Account (-10%)
    }
    return m;
}

void UpdateCampaign(GameContext& ctx, const AudioBank& audio, float dt) {
    auto& camp = ctx.campaign;

    if (camp.overdriveTimer > 0.0f) {
        camp.overdriveTimer = std::max(0.0f, camp.overdriveTimer - dt);
        if (camp.overdriveTimer > 0.0f) {
            ctx.tech.stamina = ctx.tech.maxStamina; // Infinite sprint energy while IN THE ZONE!
        }
    }
    if (camp.critFlashTimer > 0.0f) {
        camp.critFlashTimer = std::max(0.0f, camp.critFlashTimer - dt);
    }

    // Track daily metrics (Tokens, Peak TOK/s, SLA Uptime samples)
    camp.today.tokensProcessed += static_cast<double>(ctx.server.outputTokPerSec * dt);
    if (ctx.server.outputTokPerSec > camp.today.peakTokPerSec) {
        camp.today.peakTokPerSec = ctx.server.outputTokPerSec;
    }
    const bool slaHealthyNow = !ctx.server.breakerTripped && !ctx.server.hackerBreachActive &&
                               (ctx.server.turnedAwayReqPerSec < 1.2f);
    camp.today.slaTotalSamples += 1;
    if (slaHealthyNow) {
        camp.today.slaGoodSamples += 1;
        camp.contractSla01 = std::min(1.0f, camp.contractSla01 + 0.006f * dt);
    } else {
        const float dropRate = ctx.server.breakerTripped ? 0.032f : (ctx.server.hackerBreachActive ? 0.018f : 0.012f);
        camp.contractSla01 = std::max(0.0f, camp.contractSla01 - dropRate * dt);
    }

    // Auto-Blower Micro-Drone auto-crimps loose fiber after 15s!
    if (ctx.server.fiberLoose && HasArchitectureMod(ctx, ArchitectureModId::AUTO_BLOWER_DRONE)) {
        camp.autoFiberTimer += dt;
        if (camp.autoFiberTimer >= 15.0f) {
            camp.autoFiberTimer = 0.0f;
            ctx.server.fiberLoose = false;
            ctx.ui.toastText = "Auto-Blower Drone re-seated the Fiber Trunk automatically!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 3.2f;
            audio.PlayRepair();
        }
    } else {
        camp.autoFiberTimer = 0.0f;
    }

    // Bit the Server Cat Lv3 Early Warning (10s heads-up before Vex breach!)
    const bool vexEligible = (ctx.economy.dayNumber >= 2 && ctx.server.totalRequestsIn >= 700.0f) ||
                             (ctx.server.totalRequestsIn >= 1250.0f);
    if (GetNpcHeartLevel(ctx, NpcBondId::BIT_CAT) >= 3 && !ctx.server.hackerBreachActive &&
        vexEligible && ctx.server.hackerCooldownTimer <= 10.0f &&
        ctx.server.hackerCooldownTimer > 1.0f && !camp.bitWarningSent) {
        camp.bitWarningSent = true;
        audio.PlayCatPurr();
        ctx.ui.toastText = "BIT'S EARLY WARNING! Bit hissed at the router - Zero-Day Vex inbound in 10s!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 4.2f;
    }
    if (ctx.server.hackerBreachActive) {
        camp.bitWarningSent = false;
    }

    // Cozy evening dinner ping from Spouse at 9:00 PM (0.875)
    if (!camp.dinnerPingSentToday && ctx.world.timeOfDay01 >= 0.875f && ctx.world.timeOfDay01 < 0.96f) {
        camp.dinnerPingSentToday = true;
        const std::string spName = GetSpouseDisplayName(ctx.profile);
        ctx.economy.messages.push_back({
            spName,
            "Dinner's warm whenever you're ready to head home, sleep & review today's ledger!",
            true
        });
        if (ctx.economy.messages.size() > 8) ctx.economy.messages.erase(ctx.economy.messages.begin());
        ctx.economy.unreadPhoneAlert = true;
        ctx.ui.toastText = fmt::format("{}: Dinner's warm whenever you're ready to sleep & review today's ledger!", spName);
        ctx.ui.toastColor = {255, 168, 198, 255};
        ctx.ui.toastTimer = 4.2f;
        audio.PlayTicketPing();
    }

    // Update active Traffic Surge / Climax Benchmark
    UpdateTrafficSurge(ctx, audio, dt);

    // Calm delayed Dilemma delivery (waits until morning breather finishes & player isn't in another modal!)
    if (camp.pendingDilemmaDelaySec > 0.0f && !camp.dilemma.active && !camp.surge.active) {
        if (ctx.ui.activeModal == ActiveModal::NONE) {
            camp.pendingDilemmaDelaySec = std::max(0.0f, camp.pendingDilemmaDelaySec - dt);
            if (camp.pendingDilemmaDelaySec <= 0.0f) {
                TriggerDilemma(ctx, -1, audio);
            }
        }
    }

    // Periodic exciting Viral Flash Surge (Act 2+ only — keeps Day 1 calm & structured!)
    if (!camp.surge.active && !ctx.server.hackerBreachActive &&
        ctx.economy.dayNumber >= 2 && ctx.server.totalRequestsIn >= 600.0f) {
        const float pace = (camp.todayForecast == DailyForecastKind::VIRAL_SURGE_DAY) ? 1.55f : 1.0f;
        camp.randomSurgeCooldown -= dt * pace;
        if (camp.randomSurgeCooldown <= 0.0f) {
            if (ctx.ui.activeModal == ActiveModal::NONE) {
                camp.randomSurgeCooldown = 220.0f;
                TriggerTrafficSurge(ctx, false, audio);
            } else {
                // Defer gently instead of discarding the entire 220s cooldown while player is in a menu!
                camp.randomSurgeCooldown = 5.0f;
            }
        }
    }
}

} // namespace yit
