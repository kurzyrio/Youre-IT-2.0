#pragma once

#include "assets.hpp"
#include "audio.hpp"
#include "game_types.hpp"
#include <SFML/Graphics/RenderTarget.hpp>
#include <string>

namespace yit {

// Launchers for all 7 100%-textured pixel-art interactive minigames
void StartFanCleanMinigame(GameContext& ctx, const AudioBank& audio);
void StartCircuitFixMinigame(GameContext& ctx, bool isFiber, const AudioBank& audio);
bool StartUpgradeTuneMinigame(GameContext& ctx, PendingUpgradeKind kind, int clusterIdx,
                              const std::string& label, const AudioBank& audio);
void StartCounterHackMinigame(GameContext& ctx, const AudioBank& audio);
void StartThermalPasteMinigame(GameContext& ctx, int clusterIdx, const AudioBank& audio);
void StartCableRoutingMinigame(GameContext& ctx, bool forTicket, const AudioBank& audio);
void StartCookBrewMinigame(GameContext& ctx, bool isEspresso, const AudioBank& audio);
bool StartInstallMinigameForOrder(GameContext& ctx, const HardwareOrder& order, const AudioBank& audio);

// Per-frame update & 100%-textured renderer when ActiveModal::MINIGAME is open
void UpdateAndRenderMinigameModal(sf::RenderTarget& target, GameContext& ctx,
                                  const AssetPack& assets, const AudioBank& audio, float dt);

// Clean close / abort helper (never deducts Company cash on cancelled Upgrade Tune)
void CancelActiveMinigame(GameContext& ctx);

// Deterministic completion helper for automated --smoke-test verification
bool ForceCompleteMinigameForTest(GameContext& ctx, int rank, const AudioBank& audio);

} // namespace yit
