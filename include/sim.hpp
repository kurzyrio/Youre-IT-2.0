#pragma once

#include "audio.hpp"
#include "game_types.hpp"
#include <cmath>
#include <vector>

namespace yit {

// Difficulty-adjusted upgrade cost helper (Junior 0.85x / Mid 1.00x / Senior 1.18x)
inline float GetEffectiveUpgradeCost(float baseCost, DifficultyLevel diff) {
    return std::round(baseCost * GetDifficultySpec(diff).upgradeCostMult);
}

// Contract catalog
const std::vector<ContractDef>& GetContracts();

// Server simulation (7 coupled hardware stages, REQ vs TOK, thermal 83C, PSU^1.5, packets)
void InitServerSim(ServerRackState& srv);
void UpdateServerSim(GameContext& ctx, const AudioBank& audio, float dt);

// Company-money upgrades (strictly from Company Money via IT Admin PC Terminal)
float GetUplinkUpgradeCost(int level);
float GetTokenizerUpgradeCost(int level);
float GetBatchSlotsUpgradeCost(int level);
float GetCoreUpgradeCost(int installedCores);
float GetClusterUnlockCost(int clusterIdx);
float GetHbmUpgradeCost(int hbmLevel);
float GetClockUpgradeCost(int clockLevel);
float GetPsuUpgradeCost(int psuLevel);
float GetFanUpgradeCost(int fansInstalled);
float GetRoomTierCost(int currentTier);

bool BuyUplinkUpgrade(GameContext& ctx, const AudioBank& audio);
bool BuyTokenizerUpgrade(GameContext& ctx, const AudioBank& audio);
bool BuyBatchSlotsUpgrade(GameContext& ctx, const AudioBank& audio);
bool BuyClusterCore(GameContext& ctx, int clusterIdx, const AudioBank& audio);
bool UnlockCluster(GameContext& ctx, int clusterIdx, const AudioBank& audio);
bool BuyHbmUpgrade(GameContext& ctx, int clusterIdx, const AudioBank& audio);
bool BuyClockUpgrade(GameContext& ctx, int clusterIdx, const AudioBank& audio);
bool BuyPsuUpgrade(GameContext& ctx, const AudioBank& audio);
bool BuyCoolingFan(GameContext& ctx, const AudioBank& audio);
bool BuyRoomTierUpgrade(GameContext& ctx, const AudioBank& audio);
bool TransferSalaryDraw(GameContext& ctx, double companyAmount, const AudioBank& audio);
bool SelectContract(GameContext& ctx, int contractIdx, const AudioBank& audio);

// Performance-driven personal income, Interactive Upgrades & Cyber-Intrusion Defense (v2.3)
void RecordPlayerAction(GameContext& ctx, float perfPoints);
char ComputeShiftGrade(int actionCount, float perfScore);
double GetShiftGradeMultiplier(char grade);
void TriggerHackerBreach(GameContext& ctx, const AudioBank& audio);
void ResolveHackerBreach(GameContext& ctx, int rank, const AudioBank& audio);
float GetPendingUpgradeCost(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx);
bool CanAffordPendingUpgrade(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, std::string* outReason = nullptr);
bool ApplyPendingHardwareUpgrade(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, int tuneRank, const AudioBank& audio);

// Physical Hardware Ordering, Delivery Drop Mat & Station-Based Minigame Installation (v2.5)
const char* GetInstallStationName(PendingUpgradeKind kind);
bool IsStationValidForOrder(InteractAction stationAction, PendingUpgradeKind kind);
int CountQueuedOrdersOfKind(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx = -1);
bool CanOrderHardwareUpgrade(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, std::string* outReason = nullptr);
bool OrderHardwareUpgrade(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx,
                          const std::string& label, const AudioBank& audio);
bool CompleteCarriedHardwareInstall(GameContext& ctx, int rank, const AudioBank& audio);

// Life-sim & Dual-Currency Economy (Mood state machine + Personal Money purchases)
void InitLifeSim(TechnicianState& tech, EconomyState& econ);
void ApplyCharacterStartingPerk(GameContext& ctx);
void UpdateLifeSim(GameContext& ctx, const AudioBank& audio, float dt);
void RecomputeMoodAndModifiers(TechnicianState& tech, const EconomyState& econ, int characterId = 0);

// Personal-money & Shop interactions (strictly Personal Money vs Corp shop kits)
bool BuyFoodOrDrink(GameContext& ctx, int itemId, const AudioBank& audio);
bool BuyDinerMeal(GameContext& ctx, int itemId, const AudioBank& audio);
bool BuyEspressoItem(GameContext& ctx, int itemId, const AudioBank& audio);
bool BuyVendingItem(GameContext& ctx, int itemId, const AudioBank& audio);
bool BuyPersonalGear(GameContext& ctx, int gearSlot, const AudioBank& audio);
bool BuyHardwareCrateDelivery(GameContext& ctx, const AudioBank& audio);
bool BuyDustServiceKit(GameContext& ctx, const AudioBank& audio);
bool InteractBossBonus(GameContext& ctx, int optionId, const AudioBank& audio);
bool PayFamilyBillOrGift(GameContext& ctx, bool isGift, const AudioBank& audio);
bool ReceiveClinicTreatment(GameContext& ctx, int optionId, const AudioBank& audio);
bool InteractClinicKiosk(GameContext& ctx, const AudioBank& audio);
void RestInHomeBed(GameContext& ctx, const AudioBank& audio);
void SpawnFloatingParticles(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            WorldState::ParticleKind kind, int count);
void SpawnFloatingTextPopup(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            const std::string& text, sf::Color color = TextureStyleSpec::SCHEM_GREEN);

// Living city atmosphere, On-Call Helpdesk Tickets, Ops Flow Streaks & Interactive Fun (v2.4)
void UpdateAtmosphereAndWeather(GameContext& ctx, const AudioBank& audio, float dt);
void RegisterOpsStreak(GameContext& ctx, sf::Vector2f popupPos, const AudioBank& audio, double* outTipBonus = nullptr);
void TriggerHelpdeskTicket(GameContext& ctx, int forceKind, const AudioBank& audio);
void CompleteHelpdeskTicket(GameContext& ctx, int rank, const AudioBank& audio);
bool TryUseWishingFountain(GameContext& ctx, const AudioBank& audio);
bool RideMetroBus(GameContext& ctx, int stopIdx, const AudioBank& audio);
bool PetServerCat(GameContext& ctx, const AudioBank& audio);

// Physical 2D maintenance task progression (clean dust, install crate, reset breaker, crimp fiber)
void StartPhysicalTask(GameContext& ctx, InteractAction action, int targetId, float baseDuration);
void UpdatePhysicalTask(GameContext& ctx, const AudioBank& audio, float dt);

} // namespace yit
