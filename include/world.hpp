#pragma once

#include "audio.hpp"
#include "game_types.hpp"

namespace yit {

// World construction (data-driven blueprints from assets/maps/ + strict spatial audit)
void InitWorld(WorldState& world, TechnicianState& tech);
void RebuildDatacenterTier(WorldState& world, int newTier, const ServerRackState* server = nullptr);
void RebuildHomeTier(WorldState& world, int homeTier);
bool AuditWorldBlueprints(const WorldState& world, std::vector<std::string>& outErrors);

// Transition machine (NONE -> FADE_OUT -> SWAP_SCENE -> FADE_IN)
void BeginSceneTransition(GameContext& ctx, SceneId destScene, sf::Vector2f spawnTile,
                          FacingDir facing, bool medicalWarp = false,
                          float medicalFee = 0.0f, const std::string& dialogue = "");
void UpdateTransition(GameContext& ctx, float dt);

// Traffic simulation & crosswalk/intersection right-of-way + vehicle hit event
void InitTraffic(WorldState& world);
void UpdateTraffic(GameContext& ctx, const AudioBank& audio, float dt);

// Foot-level AABB sliding physics & dynamic door/prop interaction
sf::FloatRect GetPlayerFootBox(sf::Vector2f footPos);
bool CheckSolidCollision(const WorldState& world, SceneId scene, const sf::FloatRect& footBox, int ignoreDoorId = -1);
void MoveTechnicianWithSlidingAABB(GameContext& ctx, sf::Vector2f moveDir, float baseSpeed, float dt,
                                   const AudioBank* audio = nullptr, bool sprintHeld = false);

// Interaction queries (nearest door, prop, building front, or NPC in active scene)
struct InteractionCandidate {
    bool valid = false;
    bool isDoor = false;
    bool isNpc = false;
    bool isBuilding = false;
    int entityId = -1;
    InteractAction action = InteractAction::NONE;
    sf::Vector2f worldPos = {0.0f, 0.0f};
    sf::FloatRect highlightRect{};
    std::string label;
};

InteractionCandidate FindNearestInteraction(const GameContext& ctx, float maxDistPx = 46.0f);
void TriggerInteraction(GameContext& ctx, const AudioBank& audio);
bool TriggerQuickBoltInstall(GameContext& ctx, const AudioBank& audio);
bool DropCarriedHardwareCrate(GameContext& ctx, const AudioBank& audio);
bool TriggerInteractionAtPoint(GameContext& ctx, sf::Vector2f worldPt, const AudioBank& audio, float maxReachPx = 68.0f);

// Interactive Seating helpers (Benches, Couches, Booths, Chairs, Patio Tables, Park Gazebo)
void SitTechnicianAtSpot(GameContext& ctx, sf::Vector2f seatPos, FacingDir facing,
                         float comfortRate, const std::string& spotName, const AudioBank* audio = nullptr);
bool StandUpFromSeat(GameContext& ctx, const AudioBank* audio = nullptr);
bool PassTimeWhileSeated(GameContext& ctx, const AudioBank& audio);

} // namespace yit
