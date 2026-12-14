#pragma once

#include "game_types.hpp"
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Window/Cursor.hpp>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace yit {

inline bool HasTexture(const sf::Texture& tex) {
    const sf::Vector2u sz = tex.getSize();
    return sz.x > 0u && sz.y > 0u;
}

struct AssetPack {
    // Tiles & Sprites (all enforced nearest-neighbor point filtering)
    sf::Texture worldTileset;
    sf::Texture doorsSheet;
    sf::Texture doorClosed;
    sf::Texture doorOpen;
    sf::Texture vehiclesSheet;
    sf::Texture buildings25d;
    sf::Texture propsAtlas;
    sf::Texture overheadsSheet;
    sf::Texture coolingShroud;
    sf::Texture coolingBlade;
    sf::Texture hvacShroud;
    sf::Texture rackBase;
    sf::Texture clusterSlot;
    sf::Texture reqPacket;
    sf::Texture tokPacket;
    sf::Texture outPacket;

    std::array<sf::Texture, 12> buildings;
    std::array<sf::Texture, 6> vehicles;
    std::array<sf::Texture, 47> props;

    // Characters (48x48 frames)
    sf::Texture playerIdle;
    sf::Texture playerWalk;
    sf::Texture playerActions;
    std::array<sf::Texture, 6> playerIdleVariants;
    std::array<sf::Texture, 6> playerWalkVariants;
    std::array<sf::Texture, 6> playerActionVariants;
    sf::Texture npcFamilyIdle;
    sf::Texture npcFamilyWalk;
    std::array<sf::Texture, 4> spouseIdleVariants;
    std::array<sf::Texture, 4> spouseWalkVariants;
    sf::Texture npcDoctor;
    sf::Texture npcDoctorWalk;
    sf::Texture npcClerk;
    sf::Texture npcClerkWalk;
    sf::Texture npcBoss;
    sf::Texture npcBossWalk;
    sf::Texture npcMarcusIdle;
    sf::Texture npcMarcusWalk;
    std::array<sf::Texture, 5> npcPedestrians;

    // Expressive 64x64 Pixel Bust Portraits (192x64 sheets: Neutral / Happy / Surprised)
    std::array<sf::Texture, 6> playerPortraits;
    sf::Texture portraitBoss;
    sf::Texture portraitFamily;
    std::array<sf::Texture, 4> spousePortraits;
    sf::Texture portraitDoctor;
    sf::Texture portraitClerk;
    sf::Texture portraitHacker;

    // 100% Textured Pixel-Art Minigame & Cyber-Defense Boards/Sprites
    sf::Texture mgFanBoard;
    sf::Texture mgFanRotor;
    sf::Texture mgDustClumps;
    sf::Texture mgAirNozzle;
    sf::Texture mgPcbBoard;
    sf::Texture mgPcbTiles;
    sf::Texture mgBreakerLever;
    sf::Texture mgMoboBoard;
    sf::Texture mgSiliconChip;
    sf::Texture mgOscilloscope;
    sf::Texture mgCyberBoard;
    sf::Texture mgCyberNodes;
    sf::Texture mgFxSprites;
    sf::Texture mgPasteBoard;
    sf::Texture mgPasteSyringe;
    sf::Texture mgPasteBlobs;
    sf::Texture mgHeatsinkPlate;
    sf::Texture mgCableBoard;
    sf::Texture mgCablePlugs;
    sf::Texture mgCookBoard;
    sf::Texture mgCookSprites;

    // v2.4 Living Neighborhood Animated Props, Wildlife, Weather & Companion Cat
    sf::Texture fountainAnim;
    sf::Texture ambientCritters;
    sf::Texture umbrellaOverlay;
    sf::Texture worldFxSprites;
    sf::Texture weatherSprites;
    sf::Texture lightHalo;
    sf::Texture npcCat;
    sf::Texture uiStatusIcons;

    // Real GLSL Shaders (HD-2D Dynamic Multi-Light + Foliage Sway)
    mutable sf::Shader shaderWorldPost;
    mutable sf::Shader shaderFoliage;
    bool shadersLoaded = false;

    // UI Kit (GUI-Sample 9-slice + custom icons + Title Logo + Mallowbun pixel font)
    sf::Texture uiTitleLogo;
    sf::Texture uiPanelFrame;
    sf::Texture uiDialogue;
    sf::Texture uiNameplate;
    sf::Texture uiBtnNormal;
    sf::Texture uiBtnHover;
    sf::Texture uiBtnPressed;
    sf::Texture uiBtnDisabled;
    sf::Texture uiTabSelected;
    sf::Texture uiTabUnselected;
    sf::Texture uiProgressBg;
    sf::Texture uiProgressFill;
    sf::Texture uiSlotNormal;
    sf::Texture uiSlotHover;
    sf::Texture uiSlotSelected;
    sf::Texture uiCheckboxChecked;
    sf::Texture uiCheckboxUnchecked;
    sf::Texture uiSliderTrack;
    sf::Texture uiSliderGrabber;
    sf::Texture uiIcons;   // 8x2 x 32x32 UI & item icons
    sf::Texture foodItems; // 6x3 x 48x48 bespoke cozy food & backpack art
    sf::Texture itemCards; // 4x2 x 64x64 item card art
    sf::Texture uiCursor;  // 24x24 pixel-art cursor sprite (hotspot 1,1)

    sf::Font pixelFont;
    bool fontLoaded = false;
    std::optional<sf::Cursor> hardwareCursor;
    sf::Image appIcon;

    bool loaded = false;
    std::vector<std::string> auditErrors;

    bool LoadAll(const std::string& assetRoot = "assets");
    void UnloadAll();
};

} // namespace yit
