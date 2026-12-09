#pragma once

#include "audio.hpp"
#include "game_types.hpp"
#include <array>
#include <string>

namespace yit {

// ============================================================================
// ARCHITECTURE MOD CARDS (12 Build-Crafting Synergies)
// ============================================================================
struct ArchitectureModDef {
    ArchitectureModId id = ArchitectureModId::SPECULATIVE_DECODING;
    const char* name = "";
    const char* tag = "";       // Short category pill (e.g., "BILLING", "THERMAL", "OPS")
    const char* summary = "";   // Concise 1-line effect description
    int iconIdx = 12;           // Index inside ui_icons.png (0..15)
    sf::Color accent = TextureStyleSpec::SCHEM_TAB_CYAN;
};

const std::array<ArchitectureModDef, static_cast<size_t>(ArchitectureModId::COUNT)>& GetArchitectureMods();
bool HasArchitectureMod(const GameContext& ctx, ArchitectureModId id);
bool CanOpenModDraft(const GameContext& ctx);
void PrepareModDraft(GameContext& ctx);
void OpenModDraftModal(GameContext& ctx, const AudioBank& audio);
bool SelectDraftMod(GameContext& ctx, int choiceIdx, const AudioBank& audio);

// ============================================================================
// 5-HEART NPC BONDS & REAL GAMEPLAY PERKS
// ============================================================================
struct NpcBondDef {
    NpcBondId id = NpcBondId::MAYA;
    const char* name = "";
    const char* role = "";
    int portraitId = 11; // 10=Boss, 11=Maya, 12=Vance, 13=Sam/Marcus, -1=Bit
    std::array<const char*, 4> perkLines{}; // Perks unlocked at Lv2, Lv3, Lv4, Lv5
};

const std::array<NpcBondDef, static_cast<size_t>(NpcBondId::COUNT)>& GetNpcBondDefs();
int GetNpcHeartLevel(const GameContext& ctx, NpcBondId id);
int GetNpcNextHeartXp(int currentLevel);
void AddNpcBondXp(GameContext& ctx, NpcBondId id, int xpDelta, const AudioBank& audio, bool silent = false);

// ============================================================================
// HOME TIER 1 -> 4 LIFE PROGRESSION & MORTGAGE-FREE DREAM
// ============================================================================
struct HomeTierSpec {
    int tier = 1;
    const char* name = "";
    double costPers = 0.0;
    const char* perkSummary = "";
    double dailyStudioIncome = 0.0;
};

const HomeTierSpec& GetHomeTierSpec(int tier);
bool BuyHomeUpgrade(GameContext& ctx, const AudioBank& audio);

// ============================================================================
// DAILY FORECASTS & END-OF-DAY SETTLEMENT RITUAL ("ONE MORE DAY!")
// ============================================================================
struct DailyForecastSpec {
    DailyForecastKind kind = DailyForecastKind::CLEAR_NORMAL;
    const char* headline = "";
    const char* shortBadge = "";
    const char* tipLine = "";
    sf::Color accent = TextureStyleSpec::SCHEM_BLUE;
    float demandMult = 1.0f;
    float billingMult = 1.0f;
    float upgradeCostMult = 1.0f;
    float ambientOffsetC = 0.0f;
};

const DailyForecastSpec& GetForecastSpec(DailyForecastKind kind);
void BeginEndOfDaySettlement(GameContext& ctx, const AudioBank& audio, bool fromLateCurfew = false, bool earlyIdleSkip = false);
void StartNextDayFromSummary(GameContext& ctx, const AudioBank& audio);
void AdvanceMidnightDayRollover(GameContext& ctx, const AudioBank& audio);

// ============================================================================
// 5-CHAPTER DUAL-DREAM CAMPAIGN, LIVE SURGES & MORAL DILEMMAS
// ============================================================================
struct ChapterGoalLine {
    std::string text;
    bool completed = false;
};

struct ChapterStatusView {
    int chapter = 1;
    const char* title = "";
    const char* careerRank = "";
    const char* climaxName = "";
    std::array<ChapterGoalLine, 3> goals{};
    int goalCount = 3;
    bool readyForClimax = false;
    bool climaxCompleted = false;
};

const char* GetCareerTitleForChapter(int chapter);
ChapterStatusView EvaluateChapterStatus(const GameContext& ctx);
bool TriggerChapterClimax(GameContext& ctx, const AudioBank& audio);
void TriggerTrafficSurge(GameContext& ctx, bool isChapterClimax, const AudioBank& audio);
void UpdateTrafficSurge(GameContext& ctx, const AudioBank& audio, float dt);

void TriggerDilemma(GameContext& ctx, int forceIdx, const AudioBank& audio);
bool CanAffordDilemmaChoice(const GameContext& ctx, int dilemmaId, bool choseA, std::string* outReason = nullptr);
void ResolveDilemmaChoice(GameContext& ctx, bool choseA, const AudioBank& audio);

// Core lifecycle & per-tick update
void InitCampaign(CampaignState& camp);
void ResetTodayLedger(GameContext& ctx);
void UpdateCampaign(GameContext& ctx, const AudioBank& audio, float dt);
float GetFinalUpgradeCostMultiplier(const GameContext& ctx);

} // namespace yit
