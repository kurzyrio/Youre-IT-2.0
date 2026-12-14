#pragma once

#include "audio.hpp"
#include "game_types.hpp"
#include <array>
#include <string>

namespace yit {

struct AchievementDef {
    AchievementId id = AchievementId::FIRST_BOOT;
    const char* title = "";
    const char* requirement = "";
    double rewardCorp = 0.0;
    double rewardPers = 0.0;
    const char* cheerLine = "";
};

const std::array<AchievementDef, static_cast<size_t>(AchievementId::COUNT)>& GetAchievements();

void InitProgression(ProgressionState& prog);
bool IsAchievementUnlocked(const ProgressionState& prog, AchievementId id);
bool IsTutorialSeen(const ProgressionState& prog, TutorialId id);
int CountUnlockedAchievements(const ProgressionState& prog);

bool TryUnlockAchievement(GameContext& ctx, AchievementId id, const AudioBank& audio);
bool TriggerTutorial(GameContext& ctx, TutorialId id, const AudioBank& audio);
void QueueStoryChat(ProgressionState& prog, const StoryChatEntry& entry);
void DismissActiveStoryChat(ProgressionState& prog);
void PruneStaleStoryQueue(GameContext& ctx);
void ShowSyncedNpcDialogue(GameContext& ctx, const std::string& speaker, const std::string& text,
                           int portraitId, int expr = 0, const std::string& badgeTitle = "CONVERSATION",
                           const std::string& contextKey = "");

void UpdateProgression(GameContext& ctx, const AudioBank& audio, float dt);

// Gameplay event notification hooks (evaluate achievements + fire first-time tutorials)
void NotifySceneEntered(GameContext& ctx, SceneId scene, const AudioBank& audio);
void NotifyModalOpened(GameContext& ctx, ActiveModal modal, const AudioBank& audio);
void NotifyUpgradeBought(GameContext& ctx, const AudioBank& audio);
void NotifyCrateInstalled(GameContext& ctx, const AudioBank& audio);
void NotifyMaintenanceDone(GameContext& ctx, const AudioBank& audio);
void NotifyContractCompleted(GameContext& ctx, const AudioBank& audio);
void NotifyRentPaid(GameContext& ctx, bool wasOverdue, const AudioBank& audio);
void NotifySelfCareUsed(GameContext& ctx, const AudioBank& audio);
void NotifyPersonalGearBought(GameContext& ctx, const AudioBank& audio);
void NotifyBossGrantClaimed(GameContext& ctx, const AudioBank& audio);
void NotifyHackerDefended(GameContext& ctx, const AudioBank& audio);
void NotifyMinigameCompleted(GameContext& ctx, int rank, const AudioBank& audio);
void NotifySprintDistance(GameContext& ctx, const AudioBank& audio);
void NotifyThermalRepasted(GameContext& ctx, const AudioBank& audio);
void NotifyCablesDetangled(GameContext& ctx, const AudioBank& audio);
void NotifyHomeMealCooked(GameContext& ctx, const AudioBank& audio);
void NotifyHelpdeskCompleted(GameContext& ctx, const AudioBank& audio);
void NotifyCatPetted(GameContext& ctx, const AudioBank& audio);

// Minimalist live active gameplay flow directive for the HUD
struct FlowObjective {
    std::string text;
    sf::Color accent = TextureStyleSpec::SCHEM_BLUE;
    bool urgent = false;
    bool isHackerBreach = false;
};
FlowObjective GetActiveFlowObjective(const GameContext& ctx);

// Genshin-style Floating Side Mission & Live Task Tracker (v2.9)
struct MissionStepView {
    std::string label;
    std::string hint;
    bool completed = false;
    bool active = false;
};

struct SideTaskView {
    std::string title;
    std::string detail;
    sf::Color accent = TextureStyleSpec::SCHEM_BLUE;
    bool urgent = false;
    bool isHackerBreach = false;
};

struct MissionTrackerView {
    int missionNum = 1;
    std::string missionTitle;
    std::array<MissionStepView, 4> steps{};
    int stepCount = 0;
    int completedCount = 0;
    std::array<SideTaskView, 3> sideTasks{};
    int sideTaskCount = 0;
};
MissionTrackerView BuildMissionTrackerView(const GameContext& ctx);

// Dynamic World Waypoint & Cross-Scene Location Guide Resolver (v4.0)
struct ObjectiveWaypoint {
    bool valid = false;
    SceneId targetScene = SceneId::EXTERIOR_CITY;
    sf::Vector2f worldPos = {0.0f, 0.0f};
    std::string label;
    int targetPropId = -1;
    bool isCrossSceneDoor = false;
    sf::Color accent = TextureStyleSpec::SCHEM_AMBER;
};
ObjectiveWaypoint ResolveActiveObjectiveWaypoint(const GameContext& ctx);

} // namespace yit
