#pragma once

#include "assets.hpp"
#include "game_types.hpp"
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderWindow.hpp>

namespace yit {

// Module 1: Native Borderless/Fullscreen Window, Aspect-Locked SFML View, Exact Transforms
void InitDisplayAndCamera(GameContext& ctx, sf::RenderWindow& window, bool hidden = false);
void ApplyWindowCursor(sf::RenderWindow& window, const AssetPack& assets);
void ToggleFullscreenMode(GameContext& ctx, sf::RenderWindow& window, const AssetPack& assets);
void SyncWindowSizeIfChanged(GameContext& ctx, const sf::RenderWindow& window);
void UpdateCameraAndViewport(GameContext& ctx, sf::RenderWindow& window, float dt);
void UpdateDioramaCamera(GameContext& ctx, sf::RenderWindow& window, sf::Vector2f desiredCenter, float fixedZoom);
sf::Vector2f ScreenToWorldExact(const GameContext& ctx, sf::Vector2f screenPt);
sf::Vector2f WorldToScreenExact(const GameContext& ctx, sf::Vector2f worldPt);

// Module 1 & 3 & 4: Strict 5-Layer Point-Filtered Batched + Y-Sorted World Renderer
void RenderWorldScene(sf::RenderTarget& target, const GameContext& ctx, const AssetPack& assets);
void ResetWorldRenderTarget();

} // namespace yit
