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
bool CanSelectContract(const GameContext& ctx, int contractIdx, std::string* outReason = nullptr);
bool SelectContract(GameContext& ctx, int contractIdx, const AudioBank& audio);

// Hardcore Engineering Challenge: Fines, Overdraft Debt, Burnout Repair & Spare Parts (v2.7)
void ChargeCompanyPenaltyOrBill(GameContext& ctx, double amount, bool isPowerBill);
double GetHardwareRepairCost(const GameContext& ctx);
bool HasDamagedHardware(const GameContext& ctx);
int CountDamagedHardware(const GameContext& ctx);
bool RepairDamagedHardware(GameContext& ctx, const AudioBank& audio);
bool BuySparePartPack(GameContext& ctx, int partKind, const AudioBank& audio); // 0=Fuses, 1=Paste, 2=Fiber Kits
bool RepayCompanyDebt(GameContext& ctx, double amount, const AudioBank& audio);
bool TakeEmergencyCreditLine(GameContext& ctx, const AudioBank& audio);

// Staged Hardware Tech Unlocks & Daily Supply Chain Shortages (v2.8)
bool IsHardwareTechUnlocked(const GameContext& ctx, PendingUpgradeKind kind, std::string* outUnlockHint = nullptr);
bool IsHardwareInSupplyShortage(const GameContext& ctx, PendingUpgradeKind kind);
const char* GetSupplyShortageLabel(SupplyShortageKind kind);
SupplyShortageKind RollDailySupplyShortage(int dayNumber, int chapter);

// Performance-driven personal income, Interactive Upgrades & Cyber-Intrusion Defense (v2.3)
void RecordPlayerAction(GameContext& ctx, float perfPoints);
char ComputeShiftGrade(int actionCount, float perfScore);
char GetLiveShiftGrade(const GameContext& ctx);
double GetShiftGradeMultiplier(char grade);
void TriggerHackerBreach(GameContext& ctx, const AudioBank& audio);
void ResolveHackerBreach(GameContext& ctx, int rank, const AudioBank& audio);
float GetPendingUpgradeCost(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx);
bool CanAffordPendingUpgrade(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, std::string* outReason = nullptr);
bool ApplyPendingHardwareUpgrade(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, int tuneRank, const AudioBank& audio);

// Physical Hardware Ordering, Delivery Drop Mat & Station-Based Minigame Installation (v2.5)
const char* GetInstallStationName(PendingUpgradeKind kind, int clusterIdx = 0);
bool IsStationValidForOrder(InteractAction stationAction, PendingUpgradeKind kind);
bool IsPropValidForOrder(const PropEntity& prop, const HardwareOrder& order);
int CountQueuedOrdersOfKind(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx = -1);
bool CanOrderHardwareUpgrade(const GameContext& ctx, PendingUpgradeKind kind, int clusterIdx, std::string* outReason = nullptr);
bool OrderHardwareUpgrade(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx,
                          const std::string& label, const AudioBank& audio);
bool CompleteCarriedHardwareInstall(GameContext& ctx, int rank, const AudioBank& audio);
void TriggerCourierDelivery(GameContext& ctx, const std::string& label);
void PushNotification(GameContext& ctx, const std::string& title, const std::string& detail = "",
                      sf::Color accent = TextureStyleSpec::SCHEM_GREEN, int iconKind = 0, float durationSec = 4.2f);

// Life-sim & Dual-Currency Economy (Mood state machine + Personal Money purchases)
void InitLifeSim(TechnicianState& tech, EconomyState& econ);
void ApplySpouseNamesToWorld(GameContext& ctx);
void ApplyCharacterStartingPerk(GameContext& ctx);
void UpdateLifeSim(GameContext& ctx, const AudioBank& audio, float dt);
void RecomputeMoodAndModifiers(TechnicianState& tech, const EconomyState& econ, int characterId = 0, int spouseId = 0);

// Effective discount/perk-aware pricing helpers (shared by UI modals and sim)
double GetEffectiveClinicCost(const GameContext& ctx, int optionId);
double GetEffectiveEspressoCost(const GameContext& ctx, int itemId);
double GetEffectiveDinerCost(const GameContext& ctx, int itemId);
double GetEffectiveRetailCost(const GameContext& ctx, double basePrice);

// 5-Slot Player Backpack Inventory ([1]-[5] Hotbar)
struct InventoryItemSpec {
    InventoryItemKind kind = InventoryItemKind::NONE;
    const char* name = "";
    const char* shortTag = "";
    const char* effectDesc = "";
    int iconIdx = 6;
    bool isDrink = false;
    bool isTool = false;
    bool isGift = false;
    float hunger = 0.0f;
    float energy = 0.0f;
    float mood = 0.0f;
    float stressRelief = 0.0f;
    float speedBoostSec = 0.0f;
};
const InventoryItemSpec& GetInventoryItemSpec(InventoryItemKind kind);
int CountInventoryUsedSlots(const GameContext& ctx);
bool HasFreeInventorySlot(const GameContext& ctx);
bool AddItemToInventory(GameContext& ctx, InventoryItemKind kind, const AudioBank& audio, bool silent = false);
bool UseInventorySlot(GameContext& ctx, int slotIdx, const AudioBank& audio);
bool DropInventorySlot(GameContext& ctx, int slotIdx, const AudioBank& audio);
bool BuyCatTreats(GameContext& ctx, const AudioBank& audio);
bool BuyPortableAirCan(GameContext& ctx, const AudioBank& audio);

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
void SleepSkipToNextMorning(GameContext& ctx, const AudioBank& audio);
void TakePowerNapInBed(GameContext& ctx, const AudioBank& audio);
void WaitUntilNextDayPhaseInBed(GameContext& ctx, const AudioBank& audio);
void InteractWithWorldProp(GameContext& ctx, const PropEntity& prop, const AudioBank& audio);
void InteractWithBuildingFront(GameContext& ctx, const BuildingStructure& bld, const AudioBank& audio);
void SpawnFloatingParticles(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            WorldState::ParticleKind kind, int count);
void SpawnFloatingTextPopup(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            const std::string& text, sf::Color color = TextureStyleSpec::SCHEM_GREEN);
void SpawnWorldSpeechBubble(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            const std::string& text, float durationSec = 3.2f,
                            sf::Color bg = TextureStyleSpec::UI_PARCHMENT,
                            sf::Color border = TextureStyleSpec::OUTLINE_PLUM);
void TriggerEntityBounce(WorldState& world, int entityId, bool isNpc, float durationSec = 0.34f);

// v3.1 Comedy Toys, Caffeine Jitters & Essential NPC Mechanics
void RegisterCaffeineIntake(GameContext& ctx, float boostSec, const AudioBank& audio);
bool ShakeStuckVendingMachine(GameContext& ctx, const AudioBank& audio);
void FlushStuckVendingItemSafe(GameContext& ctx, const AudioBank& audio);
bool InteractOfficePrinter(GameContext& ctx, const AudioBank& audio);
void TriggerBitMischief(GameContext& ctx, WorldState::BitMischiefMode forceMode, const AudioBank& audio);
bool ResolveBitKeyboardMischief(GameContext& ctx, const AudioBank& audio);
void RecordHomeVisitHarmony(GameContext& ctx, const AudioBank& audio, bool silent = false);
bool ResolveBossStandup(GameContext& ctx, bool choseSynergyPitch, const AudioBank& audio);
bool ReceiveDoctorErgoClearance(GameContext& ctx, const AudioBank& audio);
bool BuyMarcusDailyDeal(GameContext& ctx, const AudioBank& audio);
bool UseMarcusShortageBypass(GameContext& ctx, const AudioBank& audio);
bool ClaimSamTownIntelCoupon(GameContext& ctx, const AudioBank& audio);
bool BuySamChefSpecial(GameContext& ctx, const AudioBank& audio);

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
