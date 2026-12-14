#pragma once

#include "assets.hpp"
#include "audio.hpp"
#include "game_types.hpp"
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <string>

namespace yit {

// Lightweight SFML 3 primitive helpers (inside-stroke outline, thick lines, single-draw-call 9-slice)
void DrawFilledRect(sf::RenderTarget& target, const sf::FloatRect& rect, sf::Color col);
void DrawRectOutline(sf::RenderTarget& target, const sf::FloatRect& rect, float thickness, sf::Color col);
void DrawThickLine(sf::RenderTarget& target, sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color col);

// v3.1 Motion & Transition Easing Helpers (modals, tabs, pages, screen wipes)
float EaseOutCubic(float t01);
float EaseOutBack(float t01);
void TriggerTabTransition(UiState& ui, int newTab, int oldTab);
void RequestAppScreenTransition(GameContext& ctx, AppScreen nextScreen, bool startFresh = false, bool skipIntro = false);
void UpdateAndRenderScreenFade(sf::RenderTarget& target, GameContext& ctx, const AudioBank& audio, float dt);

// 9-slice Hearth UI primitives matching GUI-Sample + Mallowbun font
void DrawNineSlice(sf::RenderTarget& target, const sf::Texture& tex, const sf::FloatRect& dst,
                   float borderL, float borderT, float borderR, float borderB,
                   sf::Color tint = sf::Color::White);
void DrawUiText(sf::RenderTarget& target, const AssetPack& assets, const std::string& text,
                float x, float y, float fontSize, sf::Color col);
float MeasureUiTextW(const AssetPack& assets, const std::string& text, float fontSize);
bool DrawHearthButton(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                      const sf::FloatRect& bounds, const std::string& label,
                      bool enabled = true, bool highlighted = false);
void DrawHearthProgress(sf::RenderTarget& target, const AssetPack& assets,
                        const sf::FloatRect& bounds, float ratio,
                        sf::Color fillTint = sf::Color::White);
void BeginUiClipViewport(sf::RenderTarget& target, const GameContext& ctx, const sf::FloatRect& clipRect);
void EndUiClipViewport(sf::RenderTarget& target, const GameContext& ctx);
void DrawFoodIcon(sf::RenderTarget& target, const AssetPack& assets, int foodIdx, float x, float y, float size);
void DrawCoachMarkSpotlight(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                            const AudioBank& audio, const sf::FloatRect& holeRect,
                            const std::string& title, const std::string& hint, int spotlightBit = -1);
const char* KeyToShortName(sf::Keyboard::Key key);

// Onboarding, Portrait & Story UI primitives
void DrawCheckerboardBackdrop(sf::RenderTarget& target, float width, float height, float animTime);
const sf::Texture* ResolvePortraitTexture(const AssetPack& assets, int portraitId, int playerCharId, int spouseId = 0);
void DrawPortraitBust(sf::RenderTarget& target, const AssetPack& assets, int portraitId,
                      int playerCharId, int exprIdx, const sf::FloatRect& dst, bool framed = true, int spouseId = 0);
void DrawCharacterPreviewSprite(sf::RenderTarget& target, const sf::Texture& sheet,
                                sf::Vector2f footPos, FacingDir dir, int frame, float scale = 2.0f);
void DrawWorldSpeechBubble(sf::RenderTarget& target, const AssetPack& assets,
                           sf::Vector2f anchorScreenPos, const std::string& text,
                           sf::Color accent = TextureStyleSpec::OUTLINE_PLUM);
void DrawPixelTextInput(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                        const AudioBank& audio, const sf::FloatRect& bounds,
                        std::string& value, size_t maxLen, int fieldId, const std::string& placeholder);

// Start/Title Menu, Character Select & Shared Settings / Pause Overlays
void StartFreshGameAndIntro(GameContext& ctx, const AudioBank& audio, bool skipIntro = false);
void UpdateAndRenderTitleMenu(sf::RenderTarget& target, sf::RenderWindow& window, GameContext& ctx,
                              const AssetPack& assets, const AudioBank& audio, float dt);
void UpdateAndRenderCharSelect(sf::RenderTarget& target, GameContext& ctx,
                               const AssetPack& assets, const AudioBank& audio, float dt);
void RenderSettingsModal(sf::RenderTarget& target, sf::RenderWindow& window, GameContext& ctx,
                         const AssetPack& assets, const AudioBank& audio);

// 4-Beat Starter Story Intro Animation (Theater Cutscene)
void InitIntroStory(GameContext& ctx);
void UpdateAndRenderIntroStory(sf::RenderTarget& target, GameContext& ctx,
                               const AssetPack& assets, const AudioBank& audio, float dt);

// v3.3 Unified Modal Lifecycle, Pause Classification & Story Overlay Helpers
bool IsMandatoryModal(ActiveModal m);
bool IsWorldStationModal(ActiveModal m);
bool IsDismissibleModal(ActiveModal m);
bool DoesModalPauseSimulation(ActiveModal m);
bool IsStoryReadingBlocking(const GameContext& ctx);
sf::FloatRect GetStoryChatCardRect(const GameContext& ctx);
void CloseActiveModal(GameContext& ctx, const AudioBank& audio);
void SwitchActiveModal(GameContext& ctx, ActiveModal nextModal, const AudioBank& audio, bool fromPauseMenu = false);

// Full Screen-Space HUD, Modals, Dialogues, Shops & Reference Server Schematic UI
void UpdateAndRenderUI(sf::RenderTarget& target, sf::RenderWindow& window, GameContext& ctx,
                       const AssetPack& assets, const AudioBank& audio, float dt);

// Server Schematic Drawer (reference_server_ui.jpg circuit layout & interactive upgrades)
void RenderServerSchematicOverlay(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                                  const AudioBank& audio);

// Emotional & Addictive Campaign Modals (Day Summary, Roadmap/Bonds/Mods, Mod Draft, Dilemmas, Finale)
void RenderDaySummaryModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                           const AudioBank& audio);
void RenderChapterRoadmapModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                               const AudioBank& audio);
void RenderModDraftModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                         const AudioBank& audio);
void RenderDilemmaModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                        const AudioBank& audio);
void RenderChapterFinaleModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                              const AudioBank& audio);

} // namespace yit
