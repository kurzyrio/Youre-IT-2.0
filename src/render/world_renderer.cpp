#include "render.hpp"
#include "math_utils.hpp"
#include "progression.hpp"
#include "sim.hpp"
#include "ui.hpp"
#include "world.hpp"
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/Glsl.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace yit {

namespace {

// Tile ID constants matching world_tileset.png (16 cols x 8 rows)
// Rows 0..1 (0..31) & Rows 5..6 (80..103) are walkable ground/curb/pond tiles.
// Rows 2 (32..46) & Row 4 (64..72) are vertical structural interior walls.
constexpr int TILE_GRASS_PLAIN = 0;

inline bool IsWallTile(int tid) {
    return (tid >= 32 && tid <= 46) || (tid >= 64 && tid <= 72);
}

inline bool IsPondWaterTile(int tid) {
    return tid >= 91 && tid <= 93;
}

inline bool IsSwayingFoliage(PropKind k) {
    return k == PropKind::TREE || k == PropKind::PINE_TREE ||
           k == PropKind::HEDGE || k == PropKind::FLOWER_PLANTER;
}

struct YSortableDraw {
    float footY = 0.0f;
    int tieOrder = 0;
    enum class Kind { WALL_TILE, DOOR, BUILDING, PROP, VEHICLE, COURIER_VAN, NPC, PEDESTRIAN, CRITTER, PLAYER } kind = Kind::PROP;
    int indexA = 0;
    int indexB = 0;
};

sf::FloatRect TileUvRect(int tileId) {
    const int col = tileId % 16;
    const int row = tileId / 16;
    return {
        {static_cast<float>(col * TextureStyleSpec::TILE_SIZE) + 0.02f,
         static_cast<float>(row * TextureStyleSpec::TILE_SIZE) + 0.02f},
        {static_cast<float>(TextureStyleSpec::TILE_SIZE) - 0.04f,
         static_cast<float>(TextureStyleSpec::TILE_SIZE) - 0.04f}
    };
}

void AppendQuad(sf::VertexArray& va, const sf::FloatRect& dst, const sf::FloatRect& uv,
                sf::Color col = sf::Color::White) {
    const float x0 = dst.position.x;
    const float y0 = dst.position.y;
    const float x1 = x0 + dst.size.x;
    const float y1 = y0 + dst.size.y;

    const float u0 = uv.position.x;
    const float v0 = uv.position.y;
    const float u1 = u0 + uv.size.x;
    const float v1 = v0 + uv.size.y;

    va.append(sf::Vertex{{x0, y0}, col, {u0, v0}});
    va.append(sf::Vertex{{x1, y0}, col, {u1, v0}});
    va.append(sf::Vertex{{x1, y1}, col, {u1, v1}});

    va.append(sf::Vertex{{x0, y0}, col, {u0, v0}});
    va.append(sf::Vertex{{x1, y1}, col, {u1, v1}});
    va.append(sf::Vertex{{x0, y1}, col, {u0, v1}});
}

void DrawSubSprite(sf::RenderTarget& target, const sf::Texture& tex,
                   const sf::IntRect& src, const sf::FloatRect& dst,
                   sf::Color tint = sf::Color::White, const sf::RenderStates& states = sf::RenderStates::Default) {
    if (!HasTexture(tex) || src.size.x <= 0 || src.size.y <= 0) return;
    sf::Sprite sp(tex, src);
    sp.setPosition(dst.position);
    sp.setScale({
        dst.size.x / static_cast<float>(src.size.x),
        dst.size.y / static_cast<float>(src.size.y)
    });
    sp.setColor(tint);
    target.draw(sp, states);
}

void DrawTileSingle(sf::RenderTarget& target, const sf::Texture& tileset,
                    int tileId, const sf::FloatRect& dst) {
    if (!HasTexture(tileset)) return;
    sf::VertexArray va(sf::PrimitiveType::Triangles, 0);
    AppendQuad(va, dst, TileUvRect(tileId), sf::Color::White);
    target.draw(va, &tileset);
}

int CharacterSheetRow(FacingDir dir) {
    switch (dir) {
        case FacingDir::WEST:  return 0;
        case FacingDir::EAST:  return 1;
        case FacingDir::SOUTH: return 2;
        case FacingDir::NORTH: return 3;
    }
    return 2;
}

int VehicleSheetCol(FacingDir dir) {
    switch (dir) {
        case FacingDir::EAST:  return 0;
        case FacingDir::WEST:  return 1;
        case FacingDir::SOUTH: return 2;
        case FacingDir::NORTH: return 3;
    }
    return 2;
}

void DrawDoorEntity(sf::RenderTarget& target, const DoorEntity& door,
                    const AssetPack& assets, bool highlighted) {
    const sf::FloatRect dst = door.GetBounds();
    if (!(door.scene == SceneId::EXTERIOR_CITY && door.isScenePortal)) {
        const int baseCol = (door.orientation == DoorOrientation::HORIZONTAL ? 0 : 2);
        const int maxRows = std::max(1, static_cast<int>(assets.doorsSheet.getSize().y) / TextureStyleSpec::TILE_SIZE);
        const int row = std::clamp(static_cast<int>(door.style), 0, maxRows - 1);
        const float open01 = std::clamp(door.openAnim01, 0.0f, 1.0f);
        if (open01 >= 0.88f) {
            const sf::IntRect srcOpen{{(baseCol + 1) * TextureStyleSpec::TILE_SIZE, row * TextureStyleSpec::TILE_SIZE},
                                      {TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE}};
            DrawSubSprite(target, assets.doorsSheet, srcOpen, dst);
        } else {
            // Smoothly slide/glide closed door leaf open along wall axis while revealing open frame behind!
            if (open01 > 0.04f) {
                const sf::IntRect srcOpen{{(baseCol + 1) * TextureStyleSpec::TILE_SIZE, row * TextureStyleSpec::TILE_SIZE},
                                          {TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE}};
                DrawSubSprite(target, assets.doorsSheet, srcOpen, dst);
            }
            const sf::IntRect srcClosed{{baseCol * TextureStyleSpec::TILE_SIZE, row * TextureStyleSpec::TILE_SIZE},
                                        {TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE}};
            const float slide = EaseOutCubic(open01) * 18.0f;
            sf::FloatRect slideDst = dst;
            if (door.orientation == DoorOrientation::HORIZONTAL) {
                slideDst.position.x += std::round(slide);
                slideDst.size.x = std::max(8.0f, dst.size.x - slide * 0.65f);
            } else {
                slideDst.position.y -= std::round(slide * 0.75f);
                slideDst.size.y = std::max(8.0f, dst.size.y - slide * 0.55f);
            }
            DrawSubSprite(target, assets.doorsSheet, srcClosed, slideDst);
        }
    }
    if (highlighted) {
        DrawRectOutline(target,
                        {{dst.position.x + 1.0f, dst.position.y + 1.0f},
                         {dst.size.x - 2.0f, dst.size.y - 2.0f}},
                        1.0f, TextureStyleSpec::SCHEM_AMBER);
    }
}

void DrawPropEntity(sf::RenderTarget& target, const PropEntity& prop,
                    const GameContext& ctx, const AssetPack& assets, bool highlighted) {
    if (prop.kind == PropKind::COOLING_RADIATOR_UNIT) {
        const sf::Vector2u shSz = assets.coolingShroud.getSize();
        const sf::FloatRect shroudDst{math::RoundVec(prop.pos), {64.0f, 48.0f}};
        DrawSubSprite(target, assets.coolingShroud,
                      {{0, 0}, {static_cast<int>(shSz.x), static_cast<int>(shSz.y)}},
                      shroudDst);

        if (HasTexture(assets.coolingBlade)) {
            const sf::Vector2u blSz = assets.coolingBlade.getSize();
            sf::Sprite blade(assets.coolingBlade);
            blade.setOrigin({static_cast<float>(blSz.x) * 0.5f, static_cast<float>(blSz.y) * 0.5f});
            const float cxOffsets[2] = {18.5f, 46.5f};
            for (int i = 0; i < 2; ++i) {
                blade.setPosition({shroudDst.position.x + cxOffsets[i], shroudDst.position.y + 22.5f});
                blade.setRotation(sf::degrees(ctx.world.fanRotationDeg + static_cast<float>(i) * 45.0f));
                target.draw(blade);
            }
        }

        if (ctx.server.dustLevel > 0.25f) {
            const uint8_t dustA = static_cast<uint8_t>(std::min(190.0f, ctx.server.dustLevel * 200.0f));
            DrawFilledRect(target,
                           {{shroudDst.position.x + 6.0f, shroudDst.position.y + 7.0f}, {52.0f, 8.0f}},
                           {168, 152, 134, dustA});
        }
        if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
            IsPropValidForOrder(prop, ctx.tech.carriedOrder)) {
            const bool pulse = (static_cast<int>(ctx.simTime * 5.0) % 2 == 0);
            DrawRectOutline(target, shroudDst, 2.5f,
                            pulse ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_TAB_CYAN);
        } else if (highlighted) {
            DrawRectOutline(target, shroudDst, 1.0f, TextureStyleSpec::SCHEM_AMBER);
        }
        return;
    }

    if (prop.kind == PropKind::OUTDOOR_HVAC_UNIT) {
        const sf::FloatRect shroudDst{math::RoundVec(prop.pos), {32.0f, 32.0f}};
        DrawSubSprite(target, assets.hvacShroud, {{0, 0}, {32, 32}}, shroudDst);

        if (HasTexture(assets.coolingBlade)) {
            const sf::Vector2u blSz = assets.coolingBlade.getSize();
            sf::Sprite blade(assets.coolingBlade);
            blade.setOrigin({static_cast<float>(blSz.x) * 0.5f, static_cast<float>(blSz.y) * 0.5f});
            blade.setPosition({shroudDst.position.x + 16.0f, shroudDst.position.y + 16.0f});
            blade.setRotation(sf::degrees(ctx.world.fanRotationDeg));
            target.draw(blade);
        }
        return;
    }

    if (prop.kind == PropKind::HARDWARE_CRATE &&
        ctx.server.deliveredCrates.empty() && ctx.server.pendingDeliveryCrates <= 0) {
        return;
    }

    sf::FloatRect dst{
        math::RoundVec(prop.pos),
        {static_cast<float>(TextureStyleSpec::PROP_CELL_SIZE),
         static_cast<float>(TextureStyleSpec::PROP_CELL_SIZE)}
    };

    // Elastic drop-in bounce when a courier hardware crate just landed on the Drop Mat!
    if (prop.kind == PropKind::HARDWARE_CRATE && ctx.world.crateDropBounceTimer > 0.0f) {
        const float bt = ctx.world.crateDropBounceTimer;
        dst.position.y -= std::round(std::abs(std::sin(bt * 16.0f)) * bt * 18.0f);
    }

    // v3.1 Haunted NOC Printer rattle + springy squash-and-stretch bounce on interacted props!
    if (prop.kind == PropKind::OFFICE_PRINTER && ctx.world.printerJammed) {
        dst.position.x += std::round(std::sin(static_cast<float>(ctx.simTime) * 58.0f) * 1.5f);
    }
    if (ctx.world.bounceTimer > 0.0f && !ctx.world.bounceIsNpc && ctx.world.bounceEntityId == prop.id) {
        const float bWave = std::sin(ctx.world.bounceTimer * 18.0f) * std::min(1.0f, ctx.world.bounceTimer * 3.0f);
        const float dx = bWave * 3.0f;
        const float dy = -bWave * 3.5f;
        dst.position.x -= dx * 0.5f;
        dst.position.y -= dy;
        dst.size.x += dx;
        dst.size.y += dy;
    }

    // 4-frame Animated Park Fountain water jets & concentric basin ripples!
    if (prop.kind == PropKind::PARK_FOUNTAIN && HasTexture(assets.fountainAnim)) {
        const int fFrame = static_cast<int>(ctx.simTime * 6.5) % 4;
        DrawSubSprite(target, assets.fountainAnim, {{fFrame * 64, 0}, {64, 64}}, dst);
        if (highlighted) {
            DrawRectOutline(target, prop.visualRect, 1.0f, TextureStyleSpec::SCHEM_AMBER);
        }
        return;
    }

    const int slot = static_cast<int>(prop.kind);
    if (slot < 0 || slot >= 47) return;

    // Apply pixel-snapped GLSL breeze sway to outdoor trees, hedges & flower planters!
    sf::RenderStates propStates = sf::RenderStates::Default;
    const bool useSway = assets.shadersLoaded &&
                         ctx.world.activeScene == SceneId::EXTERIOR_CITY &&
                         IsSwayingFoliage(prop.kind) &&
                         HasTexture(assets.props[static_cast<size_t>(slot)]);
    if (useSway) {
        const float wind = (ctx.world.weather == WorldState::WeatherKind::GRID_STORM) ? 2.15f
                         : (ctx.world.weather == WorldState::WeatherKind::RAIN ? 1.55f : 0.92f);
        assets.shaderFoliage.setUniform("texture", sf::Shader::CurrentTexture);
        assets.shaderFoliage.setUniform("uTime", static_cast<float>(ctx.simTime));
        assets.shaderFoliage.setUniform("uWindStrength", wind);
        assets.shaderFoliage.setUniform("uPhaseOffset", (prop.pos.x * 0.019f) + (prop.pos.y * 0.013f));
        assets.shaderFoliage.setUniform("uTexSize", sf::Glsl::Vec2(64.0f, 64.0f));
        propStates.shader = &assets.shaderFoliage;
    }

    if (HasTexture(assets.props[static_cast<size_t>(slot)])) {
        DrawSubSprite(target, assets.props[static_cast<size_t>(slot)],
                      {{0, 0}, {TextureStyleSpec::PROP_CELL_SIZE, TextureStyleSpec::PROP_CELL_SIZE}},
                      dst, sf::Color::White, propStates);
    } else {
        const int col = slot % 8;
        const int row = slot / 8;
        DrawSubSprite(target, assets.propsAtlas,
                      {{col * TextureStyleSpec::PROP_CELL_SIZE, row * TextureStyleSpec::PROP_CELL_SIZE},
                       {TextureStyleSpec::PROP_CELL_SIZE, TextureStyleSpec::PROP_CELL_SIZE}},
                      dst);
    }

    // Dynamic world state overlays on interactive stations
    if (prop.kind == PropKind::SERVER_RACK && prop.clusterRef >= 0 && prop.clusterRef < 3) {
        const auto& cl = ctx.server.clusters[static_cast<size_t>(prop.clusterRef)];
        if (!cl.unlocked) {
            DrawFilledRect(target,
                           {{dst.position.x + 20.0f, dst.position.y + 10.0f}, {24.0f, 42.0f}},
                           {18, 20, 26, 175});
        } else {
            for (int c = 0; c < cl.installedCores; ++c) {
                const float lx = dst.position.x + 22.0f + static_cast<float>((c % 2) * 12);
                const float ly = dst.position.y + 12.0f + static_cast<float>((c / 2) * 6);
                const sf::Color led = ctx.server.breakerTripped ? TextureStyleSpec::SCHEM_RED
                                    : (cl.queueFull ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN);
                DrawFilledRect(target, {{lx, ly}, {6.0f, 3.0f}}, led);
            }
        }
    } else if (prop.kind == PropKind::BREAKER_PANEL) {
        sf::Color statusCol = ctx.server.breakerTripped ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_GREEN;
        if (ctx.server.breakerTripped && (static_cast<int>(ctx.simTime * 8.0) % 2 == 0)) {
            statusCol = TextureStyleSpec::SCHEM_AMBER;
        }
        DrawFilledRect(target, {{dst.position.x + 25.0f, dst.position.y + 22.0f}, {14.0f, 5.0f}}, statusCol);
        if (ctx.server.breakerTripped && (static_cast<int>(ctx.simTime * 14.0) % 3 == 0)) {
            const float spX = dst.position.x + 24.0f + static_cast<float>(static_cast<int>(ctx.simTime * 23.0) % 14);
            DrawFilledRect(target, {{spX, dst.position.y + 18.0f}, {3.0f, 3.0f}}, TextureStyleSpec::SCHEM_TAB_CYAN);
        }
    } else if (prop.kind == PropKind::OFFICE_PRINTER && ctx.world.printerJammed) {
        const sf::Color jamLed = (static_cast<int>(ctx.simTime * 9.0) % 2 == 0)
                                 ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER;
        DrawFilledRect(target, {{dst.position.x + 24.0f, dst.position.y + 22.0f}, {16.0f, 5.0f}}, jamLed);
    } else if (prop.kind == PropKind::FIBER_PATCH_PANEL && ctx.server.fiberLoose) {
        const sf::Color blink = (static_cast<int>(ctx.simTime * 6.0) % 2 == 0)
                                ? TextureStyleSpec::SCHEM_RED : TextureStyleSpec::SCHEM_AMBER;
        DrawFilledRect(target, {{dst.position.x + 22.0f, dst.position.y + 20.0f}, {20.0f, 6.0f}}, blink);
    } else if (prop.kind == PropKind::OUTDOOR_FIBER_BOX &&
               ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 1) {
        const sf::Color blink = (static_cast<int>(ctx.simTime * 6.0) % 2 == 0)
                                ? TextureStyleSpec::SCHEM_TAB_CYAN : TextureStyleSpec::SCHEM_AMBER;
        DrawFilledRect(target, {{dst.position.x + 24.0f, dst.position.y + 22.0f}, {16.0f, 5.0f}}, blink);
    }

    if (prop.kind == PropKind::HARDWARE_CRATE) {
        const bool pulse = (static_cast<int>(ctx.simTime * 5.0) % 2 == 0);
        DrawRectOutline(target, {{dst.position.x + 12.0f, dst.position.y + 18.0f}, {40.0f, 38.0f}}, 1.5f,
                        pulse ? TextureStyleSpec::SCHEM_TAB_CYAN : TextureStyleSpec::SCHEM_AMBER);
        const size_t crateCnt = std::max<size_t>(ctx.server.deliveredCrates.size(),
                                                 static_cast<size_t>(std::max(0, ctx.server.pendingDeliveryCrates)));
        if (crateCnt > 1) {
            const std::string cTag = fmt::format("x{}", crateCnt);
            DrawFilledRect(target, {{dst.position.x + 38.0f, dst.position.y + 14.0f}, {18.0f, 13.0f}}, TextureStyleSpec::OUTLINE_PLUM);
            DrawUiText(target, assets, cTag, dst.position.x + 41.0f, dst.position.y + 15.0f, 11.0f, TextureStyleSpec::SCHEM_TAB_CYAN);
        }
    }

    if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
        ctx.tech.carriedOrder.kind != PendingUpgradeKind::NONE &&
        IsPropValidForOrder(prop, ctx.tech.carriedOrder)) {
        const bool pulse = (static_cast<int>(ctx.simTime * 5.0) % 2 == 0);
        DrawRectOutline(target, prop.visualRect, 2.5f,
                        pulse ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_TAB_CYAN);
    } else if (highlighted) {
        DrawRectOutline(target, prop.visualRect, 1.0f, TextureStyleSpec::SCHEM_AMBER);
    }
}

void DrawVehicleEntity(sf::RenderTarget& target, const VehicleEntity& v,
                       const GameContext& ctx, const AssetPack& assets) {
    const int col = VehicleSheetCol(v.dir);
    const int row = std::clamp(static_cast<int>(v.kind), 0, 5);
    const float idleBob = (v.currentSpeed < 6.0f)
        ? std::round(std::sin(static_cast<float>(ctx.simTime) * 24.0f + static_cast<float>(v.id)) * 0.6f)
        : 0.0f;
    const sf::FloatRect dst{
        {std::round(v.pos.x - 40.0f), std::round(v.pos.y - 44.0f + idleBob)},
        {static_cast<float>(TextureStyleSpec::VEHICLE_CELL_SIZE),
         static_cast<float>(TextureStyleSpec::VEHICLE_CELL_SIZE)}
    };
    if (HasTexture(assets.vehicles[static_cast<size_t>(row)])) {
        DrawSubSprite(target, assets.vehicles[static_cast<size_t>(row)],
                      {{col * TextureStyleSpec::VEHICLE_CELL_SIZE, 0},
                       {TextureStyleSpec::VEHICLE_CELL_SIZE, TextureStyleSpec::VEHICLE_CELL_SIZE}},
                      dst);
    } else {
        DrawSubSprite(target, assets.vehiclesSheet,
                      {{col * TextureStyleSpec::VEHICLE_CELL_SIZE, row * TextureStyleSpec::VEHICLE_CELL_SIZE},
                       {TextureStyleSpec::VEHICLE_CELL_SIZE, TextureStyleSpec::VEHICLE_CELL_SIZE}},
                      dst);
    }

    if (v.braking || v.yieldingCrosswalk) {
        if (v.dir == FacingDir::EAST)  DrawFilledRect(target, {{dst.position.x + 8.0f,  dst.position.y + 34.0f}, {4.0f, 8.0f}},  {255, 60, 60, 210});
        if (v.dir == FacingDir::WEST)  DrawFilledRect(target, {{dst.position.x + 68.0f, dst.position.y + 34.0f}, {4.0f, 8.0f}},  {255, 60, 60, 210});
        if (v.dir == FacingDir::SOUTH) DrawFilledRect(target, {{dst.position.x + 28.0f, dst.position.y + 18.0f}, {24.0f, 3.0f}}, {255, 60, 60, 200});
        if (v.dir == FacingDir::NORTH) DrawFilledRect(target, {{dst.position.x + 28.0f, dst.position.y + 58.0f}, {24.0f, 3.0f}}, {255, 60, 60, 200});
    }
    // v3.1 Animated Amber Turn-Signal Blinkers (4 Hz) before randomized intersection turns!
    if ((v.turnSignalLeft || v.turnSignalRight) && (static_cast<int>(ctx.simTime * 8.0 + v.id) % 2 == 0)) {
        const sf::Color blinkCol{255, 196, 36, 245};
        sf::Vector2f bPos = v.pos;
        if (v.dir == FacingDir::EAST)       bPos = {dst.position.x + 66.0f, dst.position.y + (v.turnSignalLeft ? 30.0f : 44.0f)};
        else if (v.dir == FacingDir::WEST)  bPos = {dst.position.x + 10.0f, dst.position.y + (v.turnSignalLeft ? 44.0f : 30.0f)};
        else if (v.dir == FacingDir::SOUTH) bPos = {dst.position.x + (v.turnSignalLeft ? 48.0f : 26.0f), dst.position.y + 56.0f};
        else if (v.dir == FacingDir::NORTH) bPos = {dst.position.x + (v.turnSignalLeft ? 26.0f : 48.0f), dst.position.y + 18.0f};
        DrawFilledRect(target, {{bPos.x, bPos.y}, {5.0f, 4.0f}}, blinkCol);
    }
    if (v.kind == VehicleKind::AMBULANCE || v.kind == VehicleKind::POLICE_CAR) {
        const bool flashRed = (static_cast<int>(ctx.simTime * 10.0 + v.id) % 2) == 0;
        const sf::Color sirenCol = flashRed ? sf::Color{255, 68, 68, 225} : sf::Color{74, 178, 255, 225};
        DrawFilledRect(target, {{v.pos.x - 5.0f, v.pos.y - 24.0f}, {10.0f, 4.0f}}, sirenCol);
    }
}

void DrawBuildingEntity(sf::RenderTarget& target, const BuildingStructure& b,
                        const GameContext& ctx, const AssetPack& assets) {
    const int T = TextureStyleSpec::TILE_SIZE;
    const float bw = static_cast<float>(b.widthTiles * T);
    const float bh = static_cast<float>(b.heightTiles * T);
    const sf::FloatRect dst{
        {static_cast<float>(b.tileX * T), static_cast<float>(b.tileY * T)},
        {bw, bh}
    };

    DrawFilledRect(target,
                   {{dst.position.x + 10.0f, dst.position.y + bh - 4.0f}, {bw - 20.0f, 6.0f}},
                   {18, 20, 28, 85});

    sf::Color tint = sf::Color::White;
    if (ctx.appScreen != AppScreen::TITLE_MENU &&
        ctx.tech.pos.y < b.footY() &&
        ctx.tech.pos.x > dst.position.x - 10.0f && ctx.tech.pos.x < dst.position.x + bw + 10.0f &&
        ctx.tech.pos.y > dst.position.y - 16.0f) {
        tint = {255, 255, 255, 165};
    }

    const int slot = std::clamp(b.spriteSlot, 0, 11);
    const sf::Texture& tex = assets.buildings[static_cast<size_t>(slot)];
    if (HasTexture(tex)) {
        const sf::Vector2u sz = tex.getSize();
        DrawSubSprite(target, tex, {{0, 0}, {static_cast<int>(sz.x), static_cast<int>(sz.y)}}, dst, tint);
    } else if (HasTexture(assets.buildings25d)) {
        const int cx = (b.spriteSlot % 2) * TextureStyleSpec::BUILDING_CELL_W;
        const int cy = (b.spriteSlot / 2) * TextureStyleSpec::BUILDING_CELL_H;
        const int oy = cy + TextureStyleSpec::BUILDING_CELL_H - static_cast<int>(bh);
        DrawSubSprite(target, assets.buildings25d, {{cx, oy}, {static_cast<int>(bw), static_cast<int>(bh)}}, dst, tint);
    }

    // Living AI Datacenter HQ pulsing cyan facade telemetry LEDs!
    if (slot == 0 && tint.a == 255) {
        const float ledPulse = 0.55f + 0.45f * std::sin(static_cast<float>(ctx.simTime) * 4.2f);
        const sf::Color ledCol = ctx.server.breakerTripped
                                 ? sf::Color{255, 68, 68, static_cast<uint8_t>(180 + 75 * ledPulse)}
                                 : sf::Color{76, 228, 248, static_cast<uint8_t>(160 + 95 * ledPulse)};
        for (int k = 0; k < 4; ++k) {
            DrawFilledRect(target, {{dst.position.x + 42.0f + static_cast<float>(k) * 28.0f, dst.position.y + bh - 86.0f}, {6.0f, 3.0f}}, ledCol);
            DrawFilledRect(target, {{dst.position.x + bw - 134.0f + static_cast<float>(k) * 28.0f, dst.position.y + bh - 86.0f}, {6.0f, 3.0f}}, ledCol);
        }
    }
}

void DrawCharacterFrame(sf::RenderTarget& target, const sf::Texture& sheet, sf::Vector2f footPos,
                        FacingDir dir, int frame, sf::Color tint, bool drawShadow,
                        float squashY = 1.0f, float shadowScale = 1.0f) {
    if (drawShadow) {
        const float r = 9.0f * std::clamp(shadowScale, 0.68f, 1.15f);
        sf::CircleShape shadow(r, 20);
        shadow.setOrigin({r, r});
        shadow.setScale({1.0f, 4.0f / 9.0f});
        shadow.setPosition(math::RoundVec(footPos));
        shadow.setFillColor({22, 18, 28, 118});
        target.draw(shadow);
    }
    const int row = CharacterSheetRow(dir);
    const int col = ((frame % 4) + 4) % 4;
    const sf::IntRect src{
        {col * TextureStyleSpec::CHARACTER_FRAME_SIZE, row * TextureStyleSpec::CHARACTER_FRAME_SIZE},
        {TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE}
    };
    const float sy = std::clamp(squashY, 0.90f, 1.10f);
    const float sx = 2.0f - sy; // Volume-preserving squash & stretch!
    const float dw = static_cast<float>(TextureStyleSpec::CHARACTER_FRAME_SIZE) * sx;
    const float dh = static_cast<float>(TextureStyleSpec::CHARACTER_FRAME_SIZE) * sy;
    const sf::FloatRect dst{
        {std::round(footPos.x - dw * 0.5f), std::round(footPos.y - dh + 3.0f)},
        {dw, dh}
    };
    DrawSubSprite(target, sheet, src, dst, tint);
}

void DrawWorldSceneDirect(sf::RenderTarget& target, const GameContext& ctx, const AssetPack& assets) {
    const SceneMap& map = ctx.world.scenes[static_cast<size_t>(ctx.world.activeScene)];
    const int T = TextureStyleSpec::TILE_SIZE;
    const float Tf = static_cast<float>(T);

    const sf::Vector2f topLeftW = ScreenToWorldExact(ctx, {0.0f, 0.0f});
    const sf::Vector2f botRightW = ScreenToWorldExact(ctx, {static_cast<float>(ctx.screenWidth),
                                                            static_cast<float>(ctx.screenHeight)});
    const int minTx = std::max(0, static_cast<int>(std::floor(topLeftW.x / Tf)) - 1);
    const int minTy = std::max(0, static_cast<int>(std::floor(topLeftW.y / Tf)) - 1);
    const int maxTx = std::min(map.cols - 1, static_cast<int>(std::ceil(botRightW.x / Tf)) + 1);
    const int maxTy = std::min(map.rows - 1, static_cast<int>(std::ceil(botRightW.y / Tf)) + 1);

    const InteractionCandidate nearest = (ctx.appScreen == AppScreen::PLAYING)
                                       ? FindNearestInteraction(ctx, 46.0f)
                                       : InteractionCandidate{};
    const bool raining = (ctx.world.weather == WorldState::WeatherKind::RAIN ||
                          ctx.world.weather == WorldState::WeatherKind::GRID_STORM);

    target.setView(ctx.worldView);
    target.clear(ctx.world.activeScene == SceneId::EXTERIOR_CITY
                 ? sf::Color{76, 134, 72, 255}
                 : sf::Color{24, 26, 34, 255});

    // =========================================================================
    // LAYER 1: Walkable Ground, Natural Grass, Rounded Curbs & Animated Pond Water
    // =========================================================================
    sf::VertexArray groundBatch(sf::PrimitiveType::Triangles);
    const int pondAnimStep = static_cast<int>(ctx.simTime * 2.4);
    for (int ty = minTy; ty <= maxTy; ++ty) {
        for (int tx = minTx; tx <= maxTx; ++tx) {
            int tid = map.GetGround(tx, ty);
            if (ctx.world.activeScene != SceneId::EXTERIOR_CITY && tid >= 64 && tid <= 72) {
                const int leftTid = (tx > 0) ? map.GetGround(tx - 1, ty) : -1;
                const int rightTid = (tx + 1 < map.cols) ? map.GetGround(tx + 1, ty) : -1;
                bool drewSide = false;
                if (leftTid >= 0 && !IsWallTile(leftTid)) {
                    sf::FloatRect uvL = TileUvRect(leftTid);
                    uvL.size.x = Tf * 0.5f - 0.02f;
                    const sf::FloatRect dL{{static_cast<float>(tx * T) - 0.02f, static_cast<float>(ty * T) - 0.02f},
                                           {Tf * 0.5f + 0.02f, Tf + 0.04f}};
                    AppendQuad(groundBatch, dL, uvL);
                    drewSide = true;
                }
                if (rightTid >= 0 && !IsWallTile(rightTid)) {
                    sf::FloatRect uvR = TileUvRect(rightTid);
                    uvR.position.x += Tf * 0.5f;
                    uvR.size.x = Tf * 0.5f - 0.02f;
                    const sf::FloatRect dR{{static_cast<float>(tx * T) + Tf * 0.5f, static_cast<float>(ty * T) - 0.02f},
                                           {Tf * 0.5f + 0.02f, Tf + 0.04f}};
                    AppendQuad(groundBatch, dR, uvR);
                    drewSide = true;
                }
                if (drewSide) continue;
            }
            if (IsWallTile(tid)) {
                int fallback = TILE_GRASS_PLAIN;
                if (ctx.world.activeScene != SceneId::EXTERIOR_CITY) {
                    if (ctx.world.activeScene == SceneId::INTERIOR_CLINIC) fallback = 18;
                    else if (ctx.world.activeScene == SceneId::INTERIOR_RETAIL_DINER) fallback = 20;
                    else if (ctx.world.activeScene == SceneId::INTERIOR_HOME) fallback = 19;
                    else if (ctx.world.activeScene == SceneId::INTERIOR_HARDWARE_SHOP) fallback = 31;
                    else fallback = 16;

                    const int leftTid = (tx > 0) ? map.GetGround(tx - 1, ty) : -1;
                    const int rightTid = (tx + 1 < map.cols) ? map.GetGround(tx + 1, ty) : -1;
                    const int downTid = (ty + 1 < map.rows) ? map.GetGround(tx, ty + 1) : -1;
                    if (leftTid >= 0 && !IsWallTile(leftTid)) fallback = leftTid;
                    else if (rightTid >= 0 && !IsWallTile(rightTid)) fallback = rightTid;
                    else if (downTid >= 0 && !IsWallTile(downTid)) fallback = downTid;
                }
                tid = fallback;
            } else if (IsPondWaterTile(tid)) {
                tid = 91 + ((pondAnimStep + (tx + ty)) % 3);
            }
            const sf::FloatRect dst{{static_cast<float>(tx * T) - 0.02f, static_cast<float>(ty * T) - 0.02f},
                                    {Tf + 0.04f, Tf + 0.04f}};
            AppendQuad(groundBatch, dst, TileUvRect(tid));
        }
    }
    if (groundBatch.getVertexCount() > 0 && HasTexture(assets.worldTileset)) {
        target.draw(groundBatch, &assets.worldTileset);
    }

    // =========================================================================
    // LAYER 2: Ground Decals, Crosswalks, Stop-Bars & Pond Koi Fish!
    // =========================================================================
    sf::VertexArray decalBatch(sf::PrimitiveType::Triangles);
    for (int ty = minTy; ty <= maxTy; ++ty) {
        for (int tx = minTx; tx <= maxTx; ++tx) {
            const int did = map.GetDecal(tx, ty);
            if (did < 0) continue;
            const sf::FloatRect dst{{static_cast<float>(tx * T) - 0.02f, static_cast<float>(ty * T) - 0.02f},
                                    {Tf + 0.04f, Tf + 0.04f}};
            AppendQuad(decalBatch, dst, TileUvRect(did));
        }
    }
    if (decalBatch.getVertexCount() > 0 && HasTexture(assets.worldTileset)) {
        target.draw(decalBatch, &assets.worldTileset);
    }

    // Golden Pond Koi swimming gracefully inside the SE Park Pond!
    if (ctx.world.activeScene == SceneId::EXTERIOR_CITY && HasTexture(assets.ambientCritters)) {
        for (const auto& c : ctx.world.critters) {
            if (c.kind != WorldState::CritterKind::KOI_FISH) continue;
            sf::Sprite sp(assets.ambientCritters, {{4 * 32, 0}, {32, 32}});
            sp.setOrigin({16.0f, 16.0f});
            sp.setPosition(math::RoundVec(c.pos));
            sp.setScale({c.facingRight ? 0.85f : -0.85f, 0.85f});
            sp.setColor({255, 255, 255, 225});
            target.draw(sp);
        }
    }

    // =========================================================================
    // LAYER 3: Y-Sorted Walls, Buildings, Doors, Props, Vehicles, Wildlife, NPCs & Player
    // =========================================================================
    std::vector<YSortableDraw> yList;
    yList.reserve(420);

    for (int ty = minTy; ty <= maxTy; ++ty) {
        for (int tx = minTx; tx <= maxTx; ++tx) {
            if (IsWallTile(map.GetGround(tx, ty))) {
                yList.push_back({static_cast<float>((ty + 1) * T), 0, YSortableDraw::Kind::WALL_TILE, tx, ty});
            }
        }
    }

    if (ctx.world.activeScene == SceneId::EXTERIOR_CITY) {
        for (int i = 0; i < static_cast<int>(ctx.world.buildings.size()); ++i) {
            const auto& b = ctx.world.buildings[static_cast<size_t>(i)];
            if (b.scene != ctx.world.activeScene) continue;
            yList.push_back({b.footY(), 0, YSortableDraw::Kind::BUILDING, i, 0});
        }
    }

    for (int i = 0; i < static_cast<int>(ctx.world.doors.size()); ++i) {
        const auto& d = ctx.world.doors[static_cast<size_t>(i)];
        if (d.scene != ctx.world.activeScene) continue;
        const float fy = (d.scene == SceneId::EXTERIOR_CITY)
                         ? static_cast<float>((d.tileY + 1) * T) - 2.0f
                         : static_cast<float>((d.tileY + 1) * T) - (d.isOpen ? 24.0f : 1.0f);
        yList.push_back({fy, 1, YSortableDraw::Kind::DOOR, i, 0});
    }

    for (int i = 0; i < static_cast<int>(ctx.world.props.size()); ++i) {
        const auto& p = ctx.world.props[static_cast<size_t>(i)];
        if (p.scene != ctx.world.activeScene) continue;
        if (p.kind == PropKind::HARDWARE_CRATE &&
            ctx.server.deliveredCrates.empty() && ctx.server.pendingDeliveryCrates <= 0) continue;
        yList.push_back({p.footY(), 2, YSortableDraw::Kind::PROP, i, 0});
    }

    if (ctx.world.activeScene == SceneId::EXTERIOR_CITY) {
        for (int i = 0; i < static_cast<int>(ctx.world.vehicles.size()); ++i) {
            const auto& v = ctx.world.vehicles[static_cast<size_t>(i)];
            yList.push_back({v.footY(), 3, YSortableDraw::Kind::VEHICLE, i, 0});
        }
        if (ctx.world.courierActive) {
            yList.push_back({ctx.world.courierPos.y + 18.0f, 3, YSortableDraw::Kind::COURIER_VAN, 0, 0});
        }
        for (int i = 0; i < static_cast<int>(ctx.world.pedestrians.size()); ++i) {
            const auto& ped = ctx.world.pedestrians[static_cast<size_t>(i)];
            yList.push_back({ped.pos.y, 4, YSortableDraw::Kind::PEDESTRIAN, i, 0});
        }
        for (int i = 0; i < static_cast<int>(ctx.world.critters.size()); ++i) {
            const auto& c = ctx.world.critters[static_cast<size_t>(i)];
            if (c.kind == WorldState::CritterKind::KOI_FISH) continue;
            if (raining && (c.kind == WorldState::CritterKind::BUTTERFLY_MONARCH ||
                            c.kind == WorldState::CritterKind::BUTTERFLY_BLUE)) continue;
            yList.push_back({c.pos.y, 4, YSortableDraw::Kind::CRITTER, i, 0});
        }
    }

    for (int i = 0; i < static_cast<int>(ctx.world.npcs.size()); ++i) {
        const auto& n = ctx.world.npcs[static_cast<size_t>(i)];
        if (n.scene != ctx.world.activeScene) continue;
        const bool bitPerched = (n.role == NpcRole::SERVER_CAT &&
                                 ctx.world.bitMode != WorldState::BitMischiefMode::LOUNGE);
        yList.push_back({n.pos.y + (bitPerched ? 28.0f : 0.0f), 4, YSortableDraw::Kind::NPC, i, 0});
    }

    if (ctx.appScreen != AppScreen::TITLE_MENU) {
        const float playerSortY = ctx.tech.isSeated ? (ctx.tech.pos.y + 14.0f) : ctx.tech.pos.y;
        yList.push_back({playerSortY, 5, YSortableDraw::Kind::PLAYER, 0, 0});
    }

    std::stable_sort(yList.begin(), yList.end(), [](const YSortableDraw& a, const YSortableDraw& b) {
        if (std::abs(a.footY - b.footY) > 0.05f) return a.footY < b.footY;
        return a.tieOrder < b.tieOrder;
    });

    for (const auto& item : yList) {
        switch (item.kind) {
            case YSortableDraw::Kind::WALL_TILE: {
                const int tid = map.GetGround(item.indexA, item.indexB);
                const sf::FloatRect dst{{static_cast<float>(item.indexA * T) - 0.02f,
                                         static_cast<float>(item.indexB * T) - 0.02f},
                                        {Tf + 0.04f, Tf + 0.04f}};
                DrawTileSingle(target, assets.worldTileset, tid, dst);
                break;
            }
            case YSortableDraw::Kind::BUILDING: {
                const auto& bld = ctx.world.buildings[static_cast<size_t>(item.indexA)];
                DrawBuildingEntity(target, bld, ctx, assets);
                if (nearest.valid && nearest.isBuilding && nearest.entityId == bld.id &&
                    nearest.highlightRect.size.x > 1.0f) {
                    DrawRectOutline(target, nearest.highlightRect, 1.5f, TextureStyleSpec::SCHEM_AMBER);
                }
                break;
            }
            case YSortableDraw::Kind::DOOR: {
                const auto& d = ctx.world.doors[static_cast<size_t>(item.indexA)];
                const bool hl = nearest.valid && nearest.isDoor && nearest.entityId == d.id;
                DrawDoorEntity(target, d, assets, hl);
                break;
            }
            case YSortableDraw::Kind::PROP: {
                const auto& p = ctx.world.props[static_cast<size_t>(item.indexA)];
                const bool hl = nearest.valid && !nearest.isDoor && !nearest.isNpc && nearest.entityId == p.id;
                DrawPropEntity(target, p, ctx, assets, hl);
                break;
            }
            case YSortableDraw::Kind::VEHICLE: {
                DrawVehicleEntity(target, ctx.world.vehicles[static_cast<size_t>(item.indexA)], ctx, assets);
                break;
            }
            case YSortableDraw::Kind::COURIER_VAN: {
                const int col = VehicleSheetCol(ctx.world.courierDir);
                const float bob = (ctx.world.courierPhase == 2)
                                  ? std::round(std::sin(static_cast<float>(ctx.simTime) * 20.0f) * 0.6f) : 0.0f;
                const sf::FloatRect dst{
                    {std::round(ctx.world.courierPos.x - 40.0f), std::round(ctx.world.courierPos.y - 44.0f + bob)},
                    {static_cast<float>(TextureStyleSpec::VEHICLE_CELL_SIZE),
                     static_cast<float>(TextureStyleSpec::VEHICLE_CELL_SIZE)}
                };
                if (HasTexture(assets.vehicles[2])) {
                    DrawSubSprite(target, assets.vehicles[2],
                                  {{col * TextureStyleSpec::VEHICLE_CELL_SIZE, 0},
                                   {TextureStyleSpec::VEHICLE_CELL_SIZE, TextureStyleSpec::VEHICLE_CELL_SIZE}},
                                  dst);
                }
                // Amber hazard flashers & subtle delivery parcel icon while unloading at Datacenter Delivery Bay!
                if (ctx.world.courierPhase == 2 && (static_cast<int>(ctx.simTime * 7.0) % 2 == 0)) {
                    DrawFilledRect(target, {{dst.position.x + 12.0f, dst.position.y + 28.0f}, {6.0f, 5.0f}}, {255, 196, 42, 240});
                    DrawFilledRect(target, {{dst.position.x + 62.0f, dst.position.y + 28.0f}, {6.0f, 5.0f}}, {255, 196, 42, 240});
                }
                break;
            }
            case YSortableDraw::Kind::CRITTER: {
                const auto& c = ctx.world.critters[static_cast<size_t>(item.indexA)];
                if (!HasTexture(assets.ambientCritters)) break;
                // Tiny ground shadow
                sf::CircleShape sh(4.5f, 12);
                sh.setOrigin({4.5f, 4.5f});
                sh.setScale({1.0f, 0.45f});
                sh.setPosition(math::RoundVec(c.pos));
                sh.setFillColor({20, 18, 26, 90});
                target.draw(sh);

                int srcCol = 0;
                int srcRow = 0;
                if (c.kind == WorldState::CritterKind::SPARROW) {
                    srcRow = 0;
                    srcCol = (c.state == 2) ? (2 + (static_cast<int>(c.animTimer * 12.0f) % 2))
                                            : (static_cast<int>(c.animTimer * 4.0f) % 2);
                } else {
                    srcRow = 1;
                    const int baseCol = (c.kind == WorldState::CritterKind::BUTTERFLY_BLUE) ? 2 : 0;
                    srcCol = baseCol + (static_cast<int>(c.animTimer * 10.0f) % 2);
                }
                sf::Sprite sp(assets.ambientCritters, {{srcCol * 32, srcRow * 32}, {32, 32}});
                sp.setOrigin({16.0f, 22.0f});
                sp.setPosition({std::round(c.pos.x), std::round(c.pos.y - c.hopHeight)});
                sp.setScale({c.facingRight ? 0.78f : -0.78f, 0.78f});
                target.draw(sp);
                break;
            }
            case YSortableDraw::Kind::PEDESTRIAN: {
                const auto& ped = ctx.world.pedestrians[static_cast<size_t>(item.indexA)];
                const int vIdx = std::clamp(ped.variant, 0, 4);
                const float pedHop = (ped.animFrame % 2 == 1) ? -1.0f : 0.0f;
                const float pedStretch = (ped.animFrame % 2 == 1) ? 1.025f : 0.99f;
                DrawCharacterFrame(target, assets.npcPedestrians[static_cast<size_t>(vIdx)],
                                   {ped.pos.x, ped.pos.y + pedHop}, ped.facing, ped.animFrame, sf::Color::White,
                                   true, pedStretch, pedHop < 0.0f ? 0.90f : 1.0f);
                // Colored Rain Umbrella overlay during Rain & Grid Storms!
                if (raining && HasTexture(assets.umbrellaOverlay)) {
                    const int uCol = std::clamp(ped.umbrellaVariant, 0, 2);
                    DrawSubSprite(target, assets.umbrellaOverlay, {{uCol * 32, 0}, {32, 32}},
                                  {{std::round(ped.pos.x - 16.0f), std::round(ped.pos.y - 52.0f)}, {32.0f, 32.0f}});
                } else if (ped.emoteTimer > 0.0f && ped.emoteKind > 0 && HasTexture(assets.worldFxSprites)) {
                    const int fxCol = (ped.emoteKind == 1) ? 0 : 1; // Heart or Sparkle
                    const float bob = std::sin(static_cast<float>(ctx.simTime) * 6.0f) * 2.0f;
                    DrawSubSprite(target, assets.worldFxSprites, {{fxCol * 32, 0}, {32, 32}},
                                  {{std::round(ped.pos.x - 8.0f), std::round(ped.pos.y - 56.0f + bob)}, {16.0f, 16.0f}});
                }
                break;
            }
            case YSortableDraw::Kind::NPC: {
                const auto& npc = ctx.world.npcs[static_cast<size_t>(item.indexA)];
                const bool bounceNow = (ctx.world.bounceTimer > 0.0f && ctx.world.bounceIsNpc && ctx.world.bounceEntityId == npc.id);
                const float bounceY = bounceNow ? (-std::abs(std::sin(ctx.world.bounceTimer * 18.0f)) * 5.0f) : 0.0f;

                if (npc.role == NpcRole::SERVER_CAT && HasTexture(assets.npcCat)) {
                    const bool perched = (ctx.world.bitMode != WorldState::BitMischiefMode::LOUNGE);
                    const float perchLift = perched ? -18.0f : 0.0f;
                    if (!perched) {
                        sf::CircleShape catSh(7.5f, 16);
                        catSh.setOrigin({7.5f, 7.5f});
                        catSh.setScale({1.0f, 0.48f});
                        catSh.setPosition(math::RoundVec(npc.pos));
                        catSh.setFillColor({22, 18, 28, 110});
                        target.draw(catSh);
                    }

                    const int catRow = (ctx.world.catHappyTimer > 0.0f || perched) ? 1 : 0;
                    const int catCol = npc.animFrame % 4;
                    const sf::FloatRect catDst{{std::round(npc.pos.x - 18.0f), std::round(npc.pos.y - 31.0f + perchLift + bounceY)},
                                               {36.0f, 36.0f}};
                    DrawSubSprite(target, assets.npcCat, {{catCol * 48, catRow * 48}, {48, 48}}, catDst);
                } else {
                    const sf::Texture* tex = &assets.npcDoctor;
                    if (npc.role == NpcRole::DOCTOR) {
                        tex = (npc.isMoving && HasTexture(assets.npcDoctorWalk)) ? &assets.npcDoctorWalk : &assets.npcDoctor;
                    } else if (npc.role == NpcRole::CLERK) {
                        tex = (npc.isMoving && HasTexture(assets.npcClerkWalk)) ? &assets.npcClerkWalk : &assets.npcClerk;
                    } else if (npc.role == NpcRole::FAMILY_PARTNER) {
                        const int sid = std::clamp(ctx.profile.spouseId, 0, 3);
                        const sf::Texture& spWalk = assets.spouseWalkVariants[static_cast<size_t>(sid)];
                        const sf::Texture& spIdle = assets.spouseIdleVariants[static_cast<size_t>(sid)];
                        if (npc.isMoving) {
                            tex = HasTexture(spWalk) ? &spWalk : &assets.npcFamilyWalk;
                        } else {
                            tex = HasTexture(spIdle) ? &spIdle : &assets.npcFamilyIdle;
                        }
                    } else if (npc.role == NpcRole::BOSS) {
                        tex = (npc.isMoving && HasTexture(assets.npcBossWalk)) ? &assets.npcBossWalk : &assets.npcBoss;
                    } else if (npc.role == NpcRole::HARDWARE_SUPPLIER) {
                        if (npc.isMoving && HasTexture(assets.npcMarcusWalk)) tex = &assets.npcMarcusWalk;
                        else if (HasTexture(assets.npcMarcusIdle)) tex = &assets.npcMarcusIdle;
                        else tex = &assets.npcClerk;
                    }
                    const float npcHop = npc.isMoving ? ((npc.animFrame % 2 == 1) ? -1.2f : 0.0f) : 0.0f;
                    const float npcBreath = npc.isMoving
                                          ? ((npc.animFrame % 2 == 1) ? 1.03f : 0.985f)
                                          : (1.0f + std::sin(static_cast<float>(ctx.simTime) * 2.8f + static_cast<float>(npc.id)) * 0.015f);
                    DrawCharacterFrame(target, *tex, {npc.pos.x, npc.pos.y + bounceY + npcHop}, npc.facing, npc.animFrame,
                                       sf::Color::White, true, npcBreath, (bounceY < -0.5f || npcHop < 0.0f) ? 0.88f : 1.0f);
                }

                // Floating NPC status / routine emote bubble icon (Heart / Sparkle / Urgent '!' badge)
                if (npc.emoteTimer > 0.0f && npc.emoteKind > 0) {
                    const float bob = std::sin(static_cast<float>(ctx.simTime) * 6.5f) * 2.0f;
                    if (npc.emoteKind == 3) {
                        const sf::FloatRect eb{{std::round(npc.pos.x - 7.0f), std::round(npc.pos.y - 54.0f + bob)}, {14.0f, 14.0f}};
                        DrawFilledRect(target, eb, TextureStyleSpec::SCHEM_AMBER);
                        DrawRectOutline(target, eb, 1.0f, TextureStyleSpec::OUTLINE_PLUM);
                        DrawUiText(target, assets, "!", eb.position.x + 5.0f, eb.position.y + 1.0f, 11.0f, TextureStyleSpec::UI_INK);
                    } else if (HasTexture(assets.worldFxSprites)) {
                        const int fxCol = (npc.emoteKind == 1) ? 0 : 1;
                        DrawSubSprite(target, assets.worldFxSprites, {{fxCol * 32, 0}, {32, 32}},
                                      {{std::round(npc.pos.x - 8.0f), std::round(npc.pos.y - 55.0f + bob)}, {16.0f, 16.0f}});
                    }
                }
                if (nearest.valid && nearest.isNpc && nearest.entityId == npc.id) {
                    const float ringPulse = 12.0f + std::sin(static_cast<float>(ctx.simTime) * 5.2f) * 1.8f;
                    sf::CircleShape ring(ringPulse, 24);
                    ring.setOrigin({ringPulse, ringPulse});
                    ring.setScale({1.0f, 0.55f});
                    ring.setPosition({npc.pos.x, npc.pos.y - 1.0f});
                    ring.setFillColor(sf::Color::Transparent);
                    ring.setOutlineThickness(1.4f);
                    ring.setOutlineColor(TextureStyleSpec::SCHEM_AMBER);
                    target.draw(ring);
                }
                break;
            }
            case YSortableDraw::Kind::PLAYER: {
                const int cid = std::clamp(ctx.profile.characterId, 0, 5);
                const sf::Texture& actSheet = HasTexture(assets.playerActionVariants[static_cast<size_t>(cid)])
                                            ? assets.playerActionVariants[static_cast<size_t>(cid)]
                                            : assets.playerActions;
                const sf::Texture& varSheet = ctx.tech.isMoving
                                            ? assets.playerWalkVariants[static_cast<size_t>(cid)]
                                            : assets.playerIdleVariants[static_cast<size_t>(cid)];
                const sf::Texture& sheet = HasTexture(varSheet)
                                         ? varSheet
                                         : (ctx.tech.isMoving ? assets.playerWalk : assets.playerIdle);
                sf::Color tint = sf::Color::White;
                if (ctx.tech.hitFlashTimer > 0.0f) {
                    tint = (static_cast<int>(ctx.tech.hitFlashTimer * 18.0f) % 2 == 0)
                           ? sf::Color{255, 100, 100, 255} : sf::Color::White;
                }
                const float jitterX = (ctx.tech.caffeineJitterTimer > 0.0f)
                                    ? std::round(std::sin(static_cast<float>(ctx.simTime) * 65.0f) * 1.1f)
                                    : 0.0f;
                const float strideHop = ctx.tech.isSeated
                                      ? 0.0f
                                      : (ctx.tech.isMoving
                                         ? ((ctx.tech.walkAnimFrame % 2 == 1) ? (ctx.tech.isSprinting ? -2.0f : -1.0f) : 0.0f)
                                         : (ctx.tech.happyEmoteTimer > 0.0f
                                            ? -std::abs(std::sin(static_cast<float>(ctx.simTime) * 12.0f)) * 4.5f : 0.0f));

                // v4.0 Dedicated Character Action Pose Sheet (Front Sit, Profile Sit, Tinker/Work, Eat/Sip & Celebrate!)
                bool drewActionPose = false;
                if (HasTexture(actSheet) && !ctx.tech.isMoving) {
                    int actRow = -1;
                    int actCol = 0;
                    bool flipX = false;
                    if (ctx.tech.isSeated) {
                        if (ctx.tech.facing == FacingDir::WEST || ctx.tech.facing == FacingDir::EAST) {
                            actRow = 1; // Side profile L-sit (faces WEST natively; mirror for EAST)
                            flipX = (ctx.tech.facing == FacingDir::EAST);
                        } else {
                            actRow = 0; // Front-facing cozy sit
                        }
                        actCol = static_cast<int>(ctx.simTime * 2.0) % 4;
                    } else if (ctx.tech.isPerformingTask) {
                        actRow = 2; // Animated tinkering/wrenching pose
                        actCol = static_cast<int>(ctx.simTime * 7.5) % 4;
                    } else if (ctx.tech.eatEmoteTimer > 0.0f) {
                        actRow = 3; // Warm sipping/eating animation
                        actCol = static_cast<int>(ctx.simTime * 5.0) % 2;
                    } else if (ctx.tech.happyEmoteTimer > 0.0f) {
                        actRow = 3; // Celebratory arms-up hop
                        actCol = 2 + (static_cast<int>(ctx.simTime * 6.0) % 2);
                    }

                    if (actRow >= 0) {
                        if (!ctx.tech.isSeated) {
                            sf::CircleShape shadow(9.0f, 20);
                            shadow.setOrigin({9.0f, 9.0f});
                            shadow.setScale({1.0f, 4.0f / 9.0f});
                            shadow.setPosition(math::RoundVec({ctx.tech.pos.x + jitterX, ctx.tech.pos.y}));
                            shadow.setFillColor({22, 18, 28, 118});
                            target.draw(shadow);
                        }
                        sf::Sprite sp(actSheet, {{actCol * 48, actRow * 48}, {48, 48}});
                        sp.setOrigin({24.0f, 45.0f});
                        sp.setPosition(math::RoundVec({ctx.tech.pos.x + jitterX, ctx.tech.pos.y + strideHop}));
                        sp.setScale({flipX ? -1.0f : 1.0f, 1.0f});
                        sp.setColor(tint);
                        target.draw(sp);
                        drewActionPose = true;
                    }
                }

                if (!drewActionPose) {
                    const float pSquash = ctx.tech.isMoving
                                        ? ((ctx.tech.walkAnimFrame % 2 == 1) ? (ctx.tech.isSprinting ? 1.045f : 1.03f) : 0.985f)
                                        : (1.0f + std::sin(static_cast<float>(ctx.simTime) * 3.0f) * 0.016f);
                    DrawCharacterFrame(target, sheet, {ctx.tech.pos.x + jitterX, ctx.tech.pos.y + strideHop},
                                       ctx.tech.facing, ctx.tech.walkAnimFrame, tint,
                                       !ctx.tech.isSeated,
                                       pSquash, strideHop < -0.5f ? 0.86f : 1.0f);
                }

                if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
                    const float crateBob = ctx.tech.isMoving ? (strideHop * 1.15f) : std::sin(static_cast<float>(ctx.simTime) * 3.0f) * 0.8f;
                    const sf::FloatRect crateDst{{std::round(ctx.tech.pos.x - 10.0f + jitterX),
                                                  std::round(ctx.tech.pos.y - 58.0f + crateBob)},
                                                 {20.0f, 18.0f}};
                    if (HasTexture(assets.props[26])) {
                        DrawSubSprite(target, assets.props[26], {{18, 30}, {28, 26}}, crateDst);
                    } else {
                        DrawSubSprite(target, assets.propsAtlas, {{2 * 64 + 18, 3 * 64 + 30}, {28, 26}}, crateDst);
                    }
                }

                // Diegetic slim foot Stamina Pill (visible ONLY while sprinting or recharging!)
                if (ctx.tech.stamina < 99.0f || ctx.tech.sprintExhaustTimer > 0.0f) {
                    const float ratio = std::clamp(ctx.tech.stamina / std::max(1.0f, ctx.tech.maxStamina), 0.0f, 1.0f);
                    const float bx = std::round(ctx.tech.pos.x - 14.0f);
                    const float by = std::round(ctx.tech.pos.y + 4.0f);
                    DrawFilledRect(target, {{bx, by}, {28.0f, 5.0f}}, TextureStyleSpec::OUTLINE_PLUM);
                    const sf::Color sCol = (ctx.tech.sprintExhaustTimer > 0.0f)
                                         ? TextureStyleSpec::SCHEM_RED
                                         : (ratio > 0.35f ? TextureStyleSpec::SCHEM_TAB_CYAN : TextureStyleSpec::SCHEM_AMBER);
                    DrawFilledRect(target, {{bx + 1.0f, by + 1.0f}, {std::round(26.0f * ratio), 3.0f}}, sCol);
                }

                // Electric Cyan-Gold Flow Overdrive aura around player while IN THE ZONE!
                if (ctx.campaign.overdriveTimer > 0.0f && HasTexture(assets.worldFxSprites)) {
                    const float orbAng = static_cast<float>(ctx.simTime) * 5.2f;
                    for (int k = 0; k < 2; ++k) {
                        const float a = orbAng + static_cast<float>(k) * 3.14159f;
                        const float ox = std::round(ctx.tech.pos.x + std::cos(a) * 16.0f);
                        const float oy = std::round(ctx.tech.pos.y - 18.0f + std::sin(a) * 8.0f);
                        DrawSubSprite(target, assets.worldFxSprites, {{32, 0}, {32, 32}},
                                      {{ox - 7.0f, oy - 7.0f}, {14.0f, 14.0f}}, {180, 248, 255, 225});
                    }
                }
                break;
            }
        }
    }

    // =========================================================================
    // LAYER 4: Overhead Overhangs, 100%-Textured World Particles & Weather FX
    // =========================================================================
    for (const auto& ov : ctx.world.overheads) {
        if (ov.scene != ctx.world.activeScene) continue;
        const int row = std::clamp(ov.spriteSlot, 0, 1);
        const bool playerUnder = math::RectContains(ov.worldRect, {ctx.tech.pos.x, ctx.tech.pos.y - 12.0f});
        const sf::Color tint = playerUnder ? sf::Color{255, 255, 255, 145} : sf::Color::White;
        DrawSubSprite(target, assets.overheadsSheet, {{0, row * 32}, {128, 32}}, ov.worldRect, tint);
    }

    // 100%-Textured World FX Particles (Hearts, Sparkles, Coins, Sprint Dust, Sweat, Chimney Smoke, Petals)
    for (const auto& pt : ctx.world.particles) {
        if (pt.scene != ctx.world.activeScene) continue;
        const float alpha01 = std::clamp(pt.life / std::max(0.05f, pt.maxLife), 0.0f, 1.0f);
        const uint8_t a = static_cast<uint8_t>(alpha01 * 255.0f);
        const float px = std::round(pt.pos.x);
        const float py = std::round(pt.pos.y);

        if (pt.kind == WorldState::ParticleKind::SMOKE_A ||
            pt.kind == WorldState::ParticleKind::SMOKE_B ||
            pt.kind == WorldState::ParticleKind::PETAL) {
            if (HasTexture(assets.ambientCritters)) {
                const int col = (pt.kind == WorldState::ParticleKind::PETAL) ? 4 : 5;
                const int row = (pt.kind == WorldState::ParticleKind::SMOKE_A) ? 0 : 1;
                const float sz = (pt.kind == WorldState::ParticleKind::PETAL) ? 14.0f : (18.0f + (1.0f - alpha01) * 10.0f);
                DrawSubSprite(target, assets.ambientCritters, {{col * 32, row * 32}, {32, 32}},
                              {{px - sz * 0.5f, py - sz * 0.5f}, {sz, sz}}, {255, 255, 255, a});
            }
        } else if (HasTexture(assets.worldFxSprites)) {
            const int col = std::clamp(static_cast<int>(pt.kind), 0, 5);
            const float sz = (col == 3 || col == 4) ? 16.0f : 18.0f;
            DrawSubSprite(target, assets.worldFxSprites, {{col * 32, 0}, {32, 32}},
                          {{px - sz * 0.5f, py - sz * 0.5f}, {sz, sz}}, {255, 255, 255, a});
        }
    }

    // Textured Rain Streaks, Puddle Ripples & Heat/Firefly Motes outdoors
    if (ctx.world.activeScene == SceneId::EXTERIOR_CITY && HasTexture(assets.weatherSprites)) {
        const float viewW = botRightW.x - topLeftW.x;
        const float viewH = botRightW.y - topLeftW.y;
        if (ctx.world.weatherRainBlend > 0.05f) {
            const uint8_t ra = static_cast<uint8_t>(std::clamp(ctx.world.weatherRainBlend * 220.0f, 0.0f, 220.0f));
            const int rFrame = static_cast<int>(ctx.simTime * 14.0) % 2;
            for (int i = 0; i < 42; ++i) {
                const float fi = static_cast<float>(i);
                const float rx = topLeftW.x + std::fmod(fi * 97.3f + static_cast<float>(ctx.simTime) * 62.0f, std::max(64.0f, viewW));
                const float ry = topLeftW.y + std::fmod(fi * 61.7f + static_cast<float>(ctx.simTime) * 320.0f, std::max(64.0f, viewH));
                DrawSubSprite(target, assets.weatherSprites, {{rFrame * 32, 0}, {32, 32}},
                              {{std::round(rx), std::round(ry)}, {24.0f, 24.0f}}, {255, 255, 255, ra});
            }
            // World-anchored rain puddle ripples (glued to pavement cells instead of dragging with camera!)
            const int cellStep = 4;
            const int pMinX = (minTx / cellStep) * cellStep;
            const int pMinY = (minTy / cellStep) * cellStep;
            for (int cy = pMinY; cy <= maxTy; cy += cellStep) {
                for (int cx = pMinX; cx <= maxTx; cx += cellStep) {
                    const uint32_t h = static_cast<uint32_t>(cx * 73856093) ^ static_cast<uint32_t>(cy * 19349663);
                    const float phase = std::fmod(static_cast<float>(ctx.simTime) * 1.45f + static_cast<float>(h % 100u) * 0.031f, 2.2f);
                    if (phase > 0.85f) continue;
                    const float px = static_cast<float>(cx * T) + static_cast<float>((h >> 4) % 96u) + 8.0f;
                    const float py = static_cast<float>(cy * T) + static_cast<float>((h >> 11) % 96u) + 8.0f;
                    const float fade = std::sin((phase / 0.85f) * 3.14159f);
                    const uint8_t pa = static_cast<uint8_t>(std::clamp(static_cast<float>(ra) * 0.72f * fade, 0.0f, 220.0f));
                    DrawSubSprite(target, assets.weatherSprites, {{2 * 32, 0}, {32, 32}},
                                  {{std::round(px), std::round(py)}, {18.0f, 18.0f}}, {255, 255, 255, pa});
                }
            }
        }
        // Firefly glow motes at twilight/night or heat motes during Heatwaves!
        const bool showMotes = (ctx.world.weatherHeatBlend > 0.1f) || (ctx.world.timeOfDay01 < 0.24f || ctx.world.timeOfDay01 > 0.78f);
        if (showMotes && !raining) {
            for (int i = 0; i < 16; ++i) {
                const float fi = static_cast<float>(i);
                const float mx = topLeftW.x + std::fmod(fi * 113.0f + std::sin(static_cast<float>(ctx.simTime) * 0.9f + fi) * 44.0f + 960.0f, std::max(64.0f, viewW));
                const float my = topLeftW.y + std::fmod(fi * 73.0f + std::cos(static_cast<float>(ctx.simTime) * 1.1f + fi * 1.4f) * 32.0f + 540.0f, std::max(64.0f, viewH));
                const uint8_t ma = static_cast<uint8_t>(110.0f + 125.0f * (0.5f + 0.5f * std::sin(static_cast<float>(ctx.simTime) * 3.5f + fi * 2.0f)));
                DrawSubSprite(target, assets.weatherSprites, {{3 * 32, 0}, {32, 32}},
                              {{std::round(mx), std::round(my)}, {16.0f, 16.0f}}, {255, 255, 255, ma});
            }
        }
    }

    // Fallback day/night & emergency tint when shaders unavailable
    if (!assets.shadersLoaded) {
        if (ctx.world.activeScene == SceneId::EXTERIOR_CITY) {
            const float tod = ctx.world.timeOfDay01;
            const float dusk = std::max(0.0f, 1.0f - std::abs(tod - 0.76f) / 0.09f);
            const float dawn = std::max(0.0f, 1.0f - std::abs(tod - 0.25f) / 0.07f);
            float night = 0.0f;
            if (tod >= 0.84f || tod <= 0.20f) night = 0.48f;
            else if (tod > 0.74f && tod < 0.84f) night = ((tod - 0.74f) / 0.10f) * 0.48f;
            else if (tod > 0.20f && tod < 0.29f) night = (1.0f - (tod - 0.20f) / 0.09f) * 0.48f;
            if (night > 0.02f) {
                DrawFilledRect(target,
                               {{0.0f, 0.0f}, {static_cast<float>(map.cols * T), static_cast<float>(map.rows * T)}},
                               {18, 28, 68, static_cast<uint8_t>(night * 255.0f)});
            } else if (std::max(dusk, dawn * 0.8f) > 0.05f) {
                DrawFilledRect(target,
                               {{0.0f, 0.0f}, {static_cast<float>(map.cols * T), static_cast<float>(map.rows * T)}},
                               {230, 124, 54, static_cast<uint8_t>(std::max(dusk, dawn * 0.8f) * 58.0f)});
            }
        }
        if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) {
            if (ctx.server.breakerTripped) {
                const float pulse = 0.25f + 0.12f * std::sin(static_cast<float>(ctx.simTime) * 7.0f);
                DrawFilledRect(target,
                               {{0.0f, 0.0f}, {static_cast<float>(map.cols * T), static_cast<float>(map.rows * T)}},
                               {180, 24, 24, static_cast<uint8_t>(pulse * 255.0f)});
            } else if (ctx.server.currentTempC > ctx.server.throttleLimitTempC) {
                DrawFilledRect(target,
                               {{0.0f, 0.0f}, {static_cast<float>(map.cols * T), static_cast<float>(map.rows * T)}},
                               {220, 90, 20, 38});
            }
        }
    }
}

void DrawWorldOverlayUI(sf::RenderTarget& target, const GameContext& ctx, const AssetPack& assets) {
    target.setView(ctx.worldView);

    // v4.0 Location Guide Arrow & Ground Target Beacon for active task / tutorial / upgrade / map pin!
    if (ctx.appScreen == AppScreen::PLAYING && ctx.ui.activeModal == ActiveModal::NONE) {
        const ObjectiveWaypoint wp = ResolveActiveObjectiveWaypoint(ctx);
        if (wp.valid) {
            const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ctx.simTime) * 5.0f);
            const float bob = std::sin(static_cast<float>(ctx.simTime) * 6.0f) * 3.5f;

            // Pulsing ground target ring directly on the exact destination door or hardware prop
            const float ringR = 14.0f + pulse * 4.5f;
            sf::CircleShape ring(ringR, 24);
            ring.setOrigin({ringR, ringR});
            ring.setScale({1.0f, 0.58f});
            ring.setPosition(wp.worldPos);
            ring.setFillColor({wp.accent.r, wp.accent.g, wp.accent.b, 38});
            ring.setOutlineThickness(2.0f);
            ring.setOutlineColor(wp.accent);
            target.draw(ring);

            // Bouncing overhead pixel diamond-chevron right above the exact target prop/door
            const sf::Vector2f chevTip{wp.worldPos.x, wp.worldPos.y - 26.0f + bob};
            sf::VertexArray chev(sf::PrimitiveType::Triangles, 3);
            chev[0] = sf::Vertex{{chevTip.x - 7.0f, chevTip.y - 10.0f}, wp.accent};
            chev[1] = sf::Vertex{{chevTip.x + 7.0f, chevTip.y - 10.0f}, wp.accent};
            chev[2] = sf::Vertex{{chevTip.x,        chevTip.y},         sf::Color::White};
            target.draw(chev);

            // Orbiting directional arrow around the player whenever target is > 82px away
            const sf::Vector2f playerCenter{ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
            const sf::Vector2f delta = wp.worldPos - playerCenter;
            const float distPx = math::Length(delta);
            if (distPx > 82.0f) {
                const sf::Vector2f dir = delta / distPx;
                const sf::Vector2f perp{-dir.y, dir.x};
                const sf::Vector2f tip = playerCenter + dir * (40.0f + pulse * 3.5f);
                const sf::Vector2f baseCenter = playerCenter + dir * (28.0f + pulse * 3.5f);

                sf::VertexArray arrowBg(sf::PrimitiveType::Triangles, 3);
                arrowBg[0] = sf::Vertex{tip + dir * 2.0f, TextureStyleSpec::OUTLINE_PLUM};
                arrowBg[1] = sf::Vertex{baseCenter + perp * 8.0f - dir * 1.5f, TextureStyleSpec::OUTLINE_PLUM};
                arrowBg[2] = sf::Vertex{baseCenter - perp * 8.0f - dir * 1.5f, TextureStyleSpec::OUTLINE_PLUM};
                target.draw(arrowBg);

                sf::VertexArray arrowFg(sf::PrimitiveType::Triangles, 3);
                arrowFg[0] = sf::Vertex{tip, sf::Color::White};
                arrowFg[1] = sf::Vertex{baseCenter + perp * 6.0f, wp.accent};
                arrowFg[2] = sf::Vertex{baseCenter - perp * 6.0f, wp.accent};
                target.draw(arrowFg);

                // Compact crisp 1:1 screen-space waypoint tag beside the arrow
                const int meters = std::max(1, static_cast<int>(std::round(distPx / 24.0f)));
                const std::string tag = fmt::format("{} ({}m)", wp.label, meters);
                const sf::Vector2f scrPos = WorldToScreenExact(ctx, tip + dir * 18.0f);
                const float sw = static_cast<float>(std::max(1, ctx.screenWidth));
                const float sh = static_cast<float>(std::max(1, ctx.screenHeight));
                target.setView(ctx.uiView);
                const float fs = 12.0f;
                const float tw = MeasureUiTextW(assets, tag, fs);
                const float bw = tw + 14.0f;
                const float bh = 21.0f;
                const float bx = std::round(std::clamp(scrPos.x - bw * 0.5f, 14.0f, std::max(14.0f, sw - bw - 14.0f)));
                const float by = std::round(std::clamp(scrPos.y - bh * 0.5f, 64.0f, std::max(64.0f, sh - bh - 78.0f)));
                DrawFilledRect(target, {{bx, by}, {bw, bh}}, {24, 18, 30, 218});
                DrawRectOutline(target, {{bx, by}, {bw, bh}}, 1.5f, wp.accent);
                DrawUiText(target, assets, tag, bx + 7.0f, by + 3.0f, fs, TextureStyleSpec::UI_PARCHMENT);
                target.setView(ctx.worldView);
            }
        }
    }

    // Active physical task progress bar right above player
    if (ctx.tech.isPerformingTask) {
        const float ratio = std::clamp(ctx.tech.taskProgress / std::max(0.1f, ctx.tech.taskDuration), 0.0f, 1.0f);
        const float bx = std::round(ctx.tech.pos.x - 24.0f);
        const float by = std::round(ctx.tech.pos.y - 54.0f);
        DrawFilledRect(target, {{bx, by}, {48.0f, 8.0f}}, TextureStyleSpec::OUTLINE_PLUM);
        DrawFilledRect(target, {{bx + 1.0f, by + 1.0f}, {46.0f * ratio, 6.0f}}, TextureStyleSpec::SCHEM_GREEN);
    }

    // Floating World Text Popups (+$34 PERS, x3 STREAK!, WINDED!)
    for (const auto& pop : ctx.world.textPopups) {
        if (pop.scene != ctx.world.activeScene) continue;
        const float a01 = std::clamp(pop.life / std::max(0.05f, pop.maxLife), 0.0f, 1.0f);
        const uint8_t a = static_cast<uint8_t>(a01 * 255.0f);
        const float tw = MeasureUiTextW(assets, pop.text, 12.0f);
        const float px = std::round(pop.pos.x - tw * 0.5f);
        const float py = std::round(pop.pos.y);
        DrawUiText(target, assets, pop.text, px + 1.0f, py + 1.0f, 12.0f, {16, 12, 20, a});
        DrawUiText(target, assets, pop.text, px, py, 12.0f, {pop.color.r, pop.color.g, pop.color.b, a});
    }

    // v3.1 Comic World Speech Bubbles (Pedestrian banter, car road-rage, Bit, Printer, Caffeine Jitters!)
    for (const auto& b : ctx.world.speechBubbles) {
        if (b.scene != ctx.world.activeScene || b.text.empty()) continue;
        const float elapsed = b.maxLife - b.life;
        const float popIn = EaseOutBack(std::clamp(elapsed * 5.2f, 0.0f, 1.0f));
        const float fadeOut = std::clamp(b.life * 2.4f, 0.0f, 1.0f);
        const uint8_t alpha = static_cast<uint8_t>(std::clamp(fadeOut * 255.0f, 0.0f, 255.0f));
        const float fs = 10.5f;
        const float tw = MeasureUiTextW(assets, b.text, fs);
        const float bw = std::max(32.0f, tw + 12.0f);
        const float bh = 18.0f;
        const float lift = (1.0f - popIn) * 6.0f;
        const float bx = std::round(b.pos.x - bw * 0.5f);
        const float by = std::round(b.pos.y - bh - 4.0f + lift);
        const sf::FloatRect box{{bx, by}, {bw, bh}};

        DrawFilledRect(target, {{bx + 1.0f, by + 1.5f}, {bw, bh}}, {20, 14, 24, static_cast<uint8_t>(alpha * 0.35f)});
        DrawFilledRect(target, box, {b.bgColor.r, b.bgColor.g, b.bgColor.b, alpha});
        DrawRectOutline(target, box, 1.0f, {b.borderColor.r, b.borderColor.g, b.borderColor.b, alpha});
        // Crisp tiny downward pixel tail
        const float tx = std::round(b.pos.x);
        DrawFilledRect(target, {{tx - 2.0f, by + bh - 1.0f}, {4.0f, 3.0f}}, {b.bgColor.r, b.bgColor.g, b.bgColor.b, alpha});
        DrawFilledRect(target, {{tx - 1.0f, by + bh + 2.0f}, {2.0f, 2.0f}}, {b.borderColor.r, b.borderColor.g, b.borderColor.b, alpha});
        DrawUiText(target, assets, b.text, bx + (bw - tw) * 0.5f, by + 3.0f, fs,
                   {b.textColor.r, b.textColor.g, b.textColor.b, alpha});
    }

    // Floating crisp world prompt when seated OR near an interactive entity (1:1 screen space!)
    if (ctx.appScreen == AppScreen::PLAYING && ctx.tech.isSeated &&
        ctx.ui.activeModal == ActiveModal::NONE && !ctx.tech.isPerformingTask) {
        const std::string sitBadge = "[WASD / E] Stand Up   |   [F] Rest +1h";
        const float sw = static_cast<float>(std::max(1, ctx.screenWidth));
        const float sh = static_cast<float>(std::max(1, ctx.screenHeight));
        target.setView(ctx.uiView);
        const float fontSize = 13.0f;
        const float textW = MeasureUiTextW(assets, sitBadge, fontSize);
        const float bw = textW + 18.0f;
        const float bh = 24.0f;
        const sf::Vector2f scrAnchor = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 52.0f});
        const float bx = std::round(std::clamp(scrAnchor.x - bw * 0.5f, 12.0f, std::max(12.0f, sw - bw - 12.0f)));
        const float by = std::round(std::clamp(scrAnchor.y - bh, 62.0f, std::max(62.0f, sh - bh - 76.0f)));
        const sf::FloatRect box{{bx, by}, {bw, bh}};
        DrawFilledRect(target, {{bx + 2.0f, by + 2.0f}, {bw, bh}}, {14, 10, 20, 120});
        DrawFilledRect(target, box, TextureStyleSpec::OUTLINE_PLUM);
        DrawRectOutline(target, box, 1.5f, TextureStyleSpec::SCHEM_TAB_CYAN);
        DrawUiText(target, assets, sitBadge, bx + 9.0f, by + 4.0f, fontSize, TextureStyleSpec::UI_PARCHMENT);
        target.setView(ctx.worldView);
    }

    const InteractionCandidate nearest = (ctx.appScreen == AppScreen::PLAYING)
                                       ? FindNearestInteraction(ctx, 46.0f)
                                       : InteractionCandidate{};
    if (nearest.valid && ctx.ui.activeModal == ActiveModal::NONE && !ctx.tech.isPerformingTask) {
        std::string pText;
        const bool endsWithE = (nearest.label.size() >= 4 &&
                                nearest.label.compare(nearest.label.size() - 4, 4, " [E]") == 0);
        const bool hasEmbeddedKey = (nearest.label.find("[Q]") != std::string::npos ||
                                     nearest.label.find("[X]") != std::string::npos ||
                                     (!endsWithE && nearest.label.find("[E]") != std::string::npos));
        if (hasEmbeddedKey) {
            pText = nearest.label;
        } else {
            std::string cleanLbl = nearest.label;
            if (endsWithE) {
                cleanLbl.resize(cleanLbl.size() - 4);
            }
            pText = fmt::format("[E] {}", cleanLbl);
        }

        const float sw = static_cast<float>(std::max(1, ctx.screenWidth));
        const float sh = static_cast<float>(std::max(1, ctx.screenHeight));
        target.setView(ctx.uiView);

        const float fontSize = 13.0f;
        const float textW = MeasureUiTextW(assets, pText, fontSize);
        const float bw = textW + 16.0f;
        const float bh = 24.0f;

        // Nudge above any nearby speech bubble so Bit's banter and his [E] prompt stay cleanly separated
        float worldYOffset = 34.0f;
        for (const auto& b : ctx.world.speechBubbles) {
            if (b.scene == ctx.world.activeScene && math::Distance(b.pos, nearest.worldPos) < 48.0f) {
                worldYOffset = 54.0f;
                break;
            }
        }
        const sf::Vector2f scrAnchor = WorldToScreenExact(ctx, {nearest.worldPos.x, nearest.worldPos.y - worldYOffset});
        const float bx = std::round(std::clamp(scrAnchor.x - bw * 0.5f, 12.0f, std::max(12.0f, sw - bw - 12.0f)));
        const float by = std::round(std::clamp(scrAnchor.y - bh, 62.0f, std::max(62.0f, sh - bh - 76.0f)));
        const sf::FloatRect box{{bx, by}, {bw, bh}};
        DrawFilledRect(target, {{bx + 2.0f, by + 2.0f}, {bw, bh}}, {14, 10, 20, 120});
        DrawFilledRect(target, box, TextureStyleSpec::OUTLINE_PLUM);
        DrawRectOutline(target, box, 1.5f, TextureStyleSpec::UI_AMBER_BTN);
        DrawUiText(target, assets, pText, bx + 8.0f, by + 4.0f, fontSize, TextureStyleSpec::UI_PARCHMENT);
        target.setView(ctx.worldView);
    }

    // v4.0 Diegetic Overhead Health & Status Warning Pills above player (max 2 stacked, crisp 1:1 screen-space)
    if (ctx.appScreen == AppScreen::PLAYING && ctx.ui.activeModal == ActiveModal::NONE) {
        struct OverheadWarn { std::string label; sf::Color col; };
        std::vector<OverheadWarn> warns;
        if (ctx.tech.collapseWarningTimer > 0.1f) {
            warns.push_back({"COLLAPSE!", TextureStyleSpec::SCHEM_RED});
        } else if (ctx.tech.health < 35.0f) {
            warns.push_back({fmt::format("LOW HP {:.0f}%", ctx.tech.health), TextureStyleSpec::SCHEM_RED});
        }
        if (ctx.tech.hunger < 22.0f && warns.size() < 2) {
            warns.push_back({"HUNGRY", TextureStyleSpec::SCHEM_AMBER});
        }
        if (ctx.tech.energy < 20.0f && warns.size() < 2) {
            warns.push_back({"TIRED", TextureStyleSpec::SCHEM_TAB_CYAN});
        }
        if (ctx.tech.stressNoise > 75.0f && warns.size() < 2) {
            warns.push_back({"STRESS!", TextureStyleSpec::SCHEM_RED});
        }
        if (!warns.empty()) {
            const float sw = static_cast<float>(std::max(1, ctx.screenWidth));
            const float sh = static_cast<float>(std::max(1, ctx.screenHeight));
            const float bob = std::sin(static_cast<float>(ctx.simTime) * 4.5f) * 2.0f;
            const sf::Vector2f headScr = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 54.0f});
            target.setView(ctx.uiView);
            float curY = std::clamp(headScr.y - 26.0f + bob, 60.0f, std::max(60.0f, sh - 110.0f));
            for (const auto& w : warns) {
                const float fs = 11.5f;
                const float tw = MeasureUiTextW(assets, w.label, fs);
                const float pw = tw + 18.0f;
                const float ph = 20.0f;
                const float px = std::round(std::clamp(headScr.x - pw * 0.5f, 12.0f, std::max(12.0f, sw - pw - 12.0f)));
                const float py = std::round(curY);
                DrawFilledRect(target, {{px, py}, {pw, ph}}, {28, 16, 26, 232});
                DrawFilledRect(target, {{px + 2.0f, py + 2.0f}, {4.0f, ph - 4.0f}}, w.col);
                DrawRectOutline(target, {{px, py}, {pw, ph}}, 1.5f, w.col);
                DrawUiText(target, assets, w.label, px + 10.0f, py + 3.0f, fs, sf::Color::White);
                curY -= 23.0f;
            }
            target.setView(ctx.worldView);
        }
    }
}

void ComputeAtmosphereFactors(const GameContext& ctx, float& outNight, float& outSunset) {
    const float tod = ctx.world.timeOfDay01; // 0=midnight, 0.25=6AM, 0.50=noon, 0.75=6PM
    // Golden dawn (5:00 AM..7:30 AM -> 0.21..0.31) & golden sunset (4:30 PM..7:45 PM -> 0.69..0.82)
    const float dawn = std::max(0.0f, 1.0f - std::abs(tod - 0.26f) / 0.08f);
    const float dusk = std::max(0.0f, 1.0f - std::abs(tod - 0.755f) / 0.095f);
    const float extSunset = std::clamp(std::max(dawn * 0.82f, dusk), 0.0f, 1.0f);

    // Night peaks smoothly between 8:00 PM (0.835) and 5:00 AM (0.205)
    float extNight = 0.0f;
    if (tod >= 0.835f || tod <= 0.205f) {
        extNight = 0.94f;
    } else if (tod > 0.725f && tod < 0.835f) {
        extNight = ((tod - 0.725f) / 0.11f) * 0.94f;
    } else if (tod > 0.205f && tod < 0.305f) {
        extNight = (1.0f - (tod - 0.205f) / 0.10f) * 0.94f;
    }

    if (ctx.world.activeScene != SceneId::EXTERIOR_CITY) {
        // Subtle window-linked indoor day/night mood so sunset & night are felt indoors while keeping 100% clarity!
        const float baseNight = (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) ? 0.14f : 0.05f;
        const float baseSunset = (ctx.world.activeScene == SceneId::INTERIOR_HOME) ? 0.10f : 0.0f;
        outNight = std::clamp(baseNight + extNight * 0.22f, 0.0f, 0.40f);
        outSunset = std::clamp(baseSunset + extSunset * 0.26f, 0.0f, 0.45f);
        return;
    }

    outSunset = extSunset;
    outNight = extNight;
}

void CollectDynamicLights(const GameContext& ctx, float nightF, float sunsetF,
                          std::array<sf::Glsl::Vec4, 24>& posRad,
                          std::array<sf::Glsl::Vec3, 24>& colArr,
                          int& lightCount) {
    lightCount = 0;
    const float sw = static_cast<float>(std::max(1, ctx.screenWidth));
    const float sh = static_cast<float>(std::max(1, ctx.screenHeight));
    const float zoomScale = std::clamp((ctx.baseDisplayScale * ctx.smoothZoom) / 2.0f, 0.55f, 1.85f);

    struct LightCand {
        sf::Glsl::Vec4 pr;
        sf::Glsl::Vec3 rgb;
        float distSq;
    };
    std::vector<LightCand> cands;
    cands.reserve(48);

    auto addLight = [&](sf::Vector2f worldPos, float baseRadNorm, float intensity, sf::Glsl::Vec3 rgb) {
        if (intensity <= 0.01f) return;
        const float radNorm = baseRadNorm * zoomScale;
        const sf::Vector2f scr = WorldToScreenExact(ctx, worldPos);
        const float u = scr.x / sw;
        const float v = 1.0f - (scr.y / sh); // RenderTexture flips V via gl_TextureMatrix
        if (u < -radNorm || u > 1.0f + radNorm || v < -radNorm || v > 1.0f + radNorm) return;
        const float du = u - 0.5f;
        const float dv = v - 0.5f;
        cands.push_back({sf::Glsl::Vec4(u, v, radNorm, intensity), rgb, du * du + dv * dv});
    };

    const float lampStrength = std::clamp(nightF * 1.15f + sunsetF * 0.55f + ctx.world.weatherRainBlend * 0.30f, 0.0f, 1.25f);
    if (ctx.world.activeScene == SceneId::EXTERIOR_CITY) {
        // 1. Grand Market Fountain & Willowbrook Canal / Koi Lagoon cool cerulean water shimmer
        addLight({41.0f * 32.0f, 41.5f * 32.0f}, 0.22f, 0.35f + nightF * 0.55f, {0.35f, 0.85f, 1.0f});
        addLight({52.0f * 32.0f, 16.5f * 32.0f}, 0.20f, 0.22f + nightF * 0.42f, {0.30f, 0.78f, 0.98f});
        addLight({52.0f * 32.0f, 40.0f * 32.0f}, 0.24f, 0.24f + nightF * 0.48f, {0.30f, 0.82f, 0.98f});

        // 2. Willowbrook Village 82x56 building landmark glows
        if (lampStrength > 0.15f) {
            addLight({17.0f * 32.0f, 14.5f * 32.0f}, 0.30f, lampStrength * 0.76f, {0.32f, 0.88f, 1.0f});  // AI Datacenter HQ
            addLight({33.0f * 32.0f, 15.0f * 32.0f}, 0.24f, lampStrength * 0.62f, {0.48f, 0.86f, 1.0f});  // Volt & Fin Hardware
            addLight({44.0f * 32.0f, 15.0f * 32.0f}, 0.22f, lampStrength * 0.60f, {0.72f, 0.82f, 1.0f});  // Indie Studio Loft
            addLight({61.5f * 32.0f, 13.5f * 32.0f}, 0.25f, lampStrength * 0.72f, {1.0f, 0.78f, 0.44f});  // Player Family Home
            addLight({70.0f * 32.0f, 13.5f * 32.0f}, 0.22f, lampStrength * 0.58f, {1.0f, 0.78f, 0.46f});  // Maple Cottage
            addLight({16.0f * 32.0f, 37.5f * 32.0f}, 0.26f, lampStrength * 0.66f, {1.0f, 0.82f, 0.48f});  // ByteMart & Diner
            addLight({29.0f * 32.0f, 38.0f * 32.0f}, 0.25f, lampStrength * 0.70f, {1.0f, 0.74f, 0.40f});  // Parisian Bistro Cafe
            addLight({41.0f * 32.0f, 35.5f * 32.0f}, 0.22f, lampStrength * 0.66f, {1.0f, 0.84f, 0.52f});  // Village Gazebo
            addLight({66.0f * 32.0f, 38.0f * 32.0f}, 0.28f, lampStrength * 0.68f, {0.42f, 0.96f, 0.78f}); // Metro Hospital
        }
        if (ctx.world.courierActive) {
            addLight(ctx.world.courierPos, 0.18f, 0.55f + lampStrength * 0.45f, {1.0f, 0.82f, 0.38f});
        }

        // 3. Streetlights casting warm golden pools onto sidewalks & crosswalks
        if (lampStrength > 0.15f) {
            for (const auto& p : ctx.world.props) {
                if (p.scene != SceneId::EXTERIOR_CITY || p.kind != PropKind::STREETLIGHT) continue;
                addLight({p.pos.x + 32.0f, p.pos.y + 20.0f}, 0.20f, lampStrength * 0.78f, {1.0f, 0.80f, 0.46f});
            }
        }

        // 4. Vehicle headlight beams at dusk/night/rain!
        if (lampStrength > 0.22f) {
            for (const auto& v : ctx.world.vehicles) {
                sf::Vector2f fwd{0.0f, 0.0f};
                if (v.dir == FacingDir::EAST)  fwd = { 34.0f, 0.0f};
                if (v.dir == FacingDir::WEST)  fwd = {-34.0f, 0.0f};
                if (v.dir == FacingDir::SOUTH) fwd = { 0.0f, 34.0f};
                if (v.dir == FacingDir::NORTH) fwd = { 0.0f,-34.0f};
                addLight(v.pos + fwd, 0.16f, lampStrength * 0.62f, {1.0f, 0.94f, 0.72f});
            }
        }
    } else if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) {
        const sf::Glsl::Vec3 rackCol = ctx.server.breakerTripped
                                       ? sf::Glsl::Vec3(1.0f, 0.22f, 0.22f)
                                       : sf::Glsl::Vec3(0.28f, 0.88f, 0.96f);
        for (const auto& p : ctx.world.props) {
            if (p.scene != SceneId::INTERIOR_DATACENTER) continue;
            if (p.kind == PropKind::SERVER_RACK) {
                addLight({p.pos.x + 32.0f, p.pos.y + 32.0f}, 0.24f, 0.52f, rackCol);
            } else if (p.kind == PropKind::NOC_DESK) {
                addLight({p.pos.x + 32.0f, p.pos.y + 26.0f}, 0.22f, 0.45f, {0.42f, 0.82f, 1.0f});
            } else if (p.kind == PropKind::BREAK_FRIDGE_ESPRESSO) {
                addLight({p.pos.x + 32.0f, p.pos.y + 28.0f}, 0.20f, 0.36f, {1.0f, 0.80f, 0.48f});
            }
        }
    } else if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
        const float tierGlow = 0.45f + static_cast<float>(std::max(0, ctx.economy.homeUpgradeTier - 1)) * 0.14f + nightF * 0.45f;
        addLight({6.5f * 32.0f, 5.5f * 32.0f}, 0.36f, tierGlow, {1.0f, 0.84f, 0.54f});
        addLight({11.5f * 32.0f, 5.5f * 32.0f}, 0.30f, tierGlow * 0.85f, {1.0f, 0.74f, 0.44f});
        if (ctx.economy.homeUpgradeTier >= 3) {
            addLight({2.5f * 32.0f, 9.5f * 32.0f}, 0.28f, 0.48f, {1.0f, 0.88f, 0.62f}); // Maya's Sunlit Studio Glow!
        }
    } else if (ctx.world.activeScene == SceneId::INTERIOR_CLINIC) {
        addLight({4.5f * 32.0f, 5.0f * 32.0f}, 0.38f, 0.38f + nightF * 0.45f, {0.82f, 0.96f, 1.0f});
        addLight({11.5f * 32.0f, 5.5f * 32.0f}, 0.38f, 0.38f + nightF * 0.45f, {0.78f, 0.98f, 0.92f});
    } else if (ctx.world.activeScene == SceneId::INTERIOR_RETAIL_DINER) {
        addLight({4.0f * 32.0f, 5.5f * 32.0f}, 0.38f, 0.38f + nightF * 0.45f, {1.0f, 0.90f, 0.68f});
        addLight({10.5f * 32.0f, 5.5f * 32.0f}, 0.36f, 0.42f + nightF * 0.48f, {1.0f, 0.80f, 0.48f});
    } else if (ctx.world.activeScene == SceneId::INTERIOR_HARDWARE_SHOP) {
        addLight({6.5f * 32.0f, 5.5f * 32.0f}, 0.40f, 0.36f + nightF * 0.45f, {0.72f, 0.90f, 1.0f});
    }

    // Prioritize the 24 closest dynamic lights to camera center so nearby street/headlights never drop out!
    if (cands.size() > 24u) {
        std::nth_element(cands.begin(), cands.begin() + 24, cands.end(),
                         [](const LightCand& a, const LightCand& b) { return a.distSq < b.distSq; });
        cands.resize(24u);
    }
    for (const auto& c : cands) {
        posRad[static_cast<size_t>(lightCount)] = c.pr;
        colArr[static_cast<size_t>(lightCount)] = c.rgb;
        ++lightCount;
    }
}

std::unique_ptr<sf::RenderTexture> gWorldRt;
sf::Vector2u gWorldRtSize{0u, 0u};

} // namespace

void ResetWorldRenderTarget() {
    gWorldRt.reset();
    gWorldRtSize = {0u, 0u};
}

void RenderWorldScene(sf::RenderTarget& target, const GameContext& ctx, const AssetPack& assets) {
    const sf::Vector2u targetSz = target.getSize();
    const sf::Vector2u desiredSize{
        targetSz.x > 0u ? targetSz.x : static_cast<unsigned int>(std::max(1, ctx.screenWidth)),
        targetSz.y > 0u ? targetSz.y : static_cast<unsigned int>(std::max(1, ctx.screenHeight))
    };

    bool usePostShader = assets.shadersLoaded;
    if (usePostShader) {
        if (!gWorldRt || gWorldRtSize != desiredSize) {
            auto rt = std::make_unique<sf::RenderTexture>();
            if (rt->resize(desiredSize)) {
                rt->setSmooth(false);
                gWorldRt = std::move(rt);
                gWorldRtSize = desiredSize;
            } else {
                usePostShader = false;
            }
        }
    }

    if (!usePostShader || !gWorldRt) {
        DrawWorldSceneDirect(target, ctx, assets);
        DrawWorldOverlayUI(target, ctx, assets);
        target.setView(ctx.uiView);
        return;
    }

    // Pass 1: Render full crisp nearest-neighbor world scene into offscreen RenderTexture
    DrawWorldSceneDirect(*gWorldRt, ctx, assets);
    gWorldRt->display();

    // Pass 2: Composite onto target via HD-2D Multi-Light, Time-of-Day, Bloom & Weather GLSL Shader!
    float nightF = 0.0f;
    float sunsetF = 0.0f;
    ComputeAtmosphereFactors(ctx, nightF, sunsetF);

    std::array<sf::Glsl::Vec4, 24> lightPosRad{};
    std::array<sf::Glsl::Vec3, 24> lightCol{};
    int lightCount = 0;
    CollectDynamicLights(ctx, nightF, sunsetF, lightPosRad, lightCol, lightCount);

    const float rainF = (ctx.world.activeScene == SceneId::EXTERIOR_CITY) ? ctx.world.weatherRainBlend : 0.0f;
    float heatShim = 0.0f;
    if (ctx.world.activeScene == SceneId::EXTERIOR_CITY) {
        heatShim = ctx.world.weatherHeatBlend * 0.72f;
    } else if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER && ctx.server.currentTempC > ctx.server.throttleLimitTempC) {
        heatShim = std::clamp((ctx.server.currentTempC - ctx.server.throttleLimitTempC) / 14.0f, 0.2f, 1.0f);
    }

    float emStrength = 0.0f;
    sf::Glsl::Vec3 emTint(0.0f, 0.0f, 0.0f);
    if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) {
        if (ctx.server.breakerTripped) {
            emStrength = 0.30f + 0.14f * std::sin(static_cast<float>(ctx.simTime) * 7.0f);
            emTint = {0.82f, 0.12f, 0.12f};
        } else if (ctx.server.currentTempC > ctx.server.throttleLimitTempC) {
            emStrength = 0.22f;
            emTint = {0.92f, 0.38f, 0.12f};
        }
    }

    assets.shaderWorldPost.setUniform("texture", sf::Shader::CurrentTexture);
    assets.shaderWorldPost.setUniform("uResolution", sf::Glsl::Vec2(static_cast<float>(desiredSize.x),
                                                                    static_cast<float>(desiredSize.y)));
    assets.shaderWorldPost.setUniform("uTime", static_cast<float>(ctx.simTime));
    assets.shaderWorldPost.setUniform("uNightFactor", nightF);
    assets.shaderWorldPost.setUniform("uSunsetFactor", sunsetF);
    assets.shaderWorldPost.setUniform("uRainFactor", rainF);
    assets.shaderWorldPost.setUniform("uHeatShimmer", heatShim);
    assets.shaderWorldPost.setUniform("uFlashAmount",
                                      (ctx.world.activeScene == SceneId::EXTERIOR_CITY) ? ctx.world.lightningFlash : 0.0f);
    assets.shaderWorldPost.setUniform("uEmergencyTint", emTint);
    assets.shaderWorldPost.setUniform("uEmergencyStrength", emStrength);
    assets.shaderWorldPost.setUniform("uLightCount", lightCount);
    assets.shaderWorldPost.setUniformArray("uLightPosRad", lightPosRad.data(), 24);
    assets.shaderWorldPost.setUniformArray("uLightColor", lightCol.data(), 24);

    const sf::View pass2View(sf::FloatRect({0.0f, 0.0f}, {static_cast<float>(desiredSize.x), static_cast<float>(desiredSize.y)}));
    target.setView(pass2View);
    sf::Sprite screenSp(gWorldRt->getTexture());
    screenSp.setPosition({0.0f, 0.0f});
    target.draw(screenSp, &assets.shaderWorldPost);

    // Pass 3: Crisp world-space prompts, task bars, popups & speech bubbles rendered AFTER shader!
    DrawWorldOverlayUI(target, ctx, assets);
    target.setView(ctx.uiView);
}

} // namespace yit
