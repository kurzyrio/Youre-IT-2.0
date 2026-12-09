#include "world.hpp"
#include "math_utils.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace yit {

namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

constexpr int T_CABLE_H    = 25;
constexpr int T_CABLE_V    = 26;
constexpr int T_CABLE_JUNC = 27;

int gNextEntityId = 1;

template <typename EnumT>
EnumT ParseEnumOr(const std::string& name, EnumT fallback) {
    return magic_enum::enum_cast<EnumT>(name).value_or(fallback);
}

bool LoadJsonFile(const std::string& path, json& out, std::vector<std::string>& outErrors) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        outErrors.push_back("Failed to open JSON map blueprint: " + path);
        return false;
    }
    try {
        in >> out;
    } catch (const json::parse_error& err) {
        outErrors.push_back("Malformed JSON map blueprint (" + path + "): " + err.what());
        return false;
    }
    return true;
}

std::string FindMapsDir() {
    if (fs::is_directory("assets/maps")) return "assets/maps";
    if (fs::is_directory("../assets/maps")) return "../assets/maps";
    if (fs::is_directory("../../assets/maps")) return "../../assets/maps";
    return "assets/maps";
}

bool LoadSceneFromJson(WorldState& w, const json& root, SceneId expectedScene,
                       int tier, const ServerRackState* srv, std::vector<std::string>& outErrors) {
    if (!root.is_object()) {
        outErrors.push_back("Scene JSON entry is not an object.");
        return false;
    }

    SceneMap& m = w.scenes[static_cast<size_t>(expectedScene)];
    m = SceneMap{};
    m.id = ParseEnumOr(root.value("sceneId", std::string{}), expectedScene);
    if (m.id != expectedScene) m.id = expectedScene;
    m.displayName = root.value("displayName", std::string{});
    m.cols = root.value("cols", 0);
    m.rows = root.value("rows", 0);

    if (const auto spIt = root.find("defaultSpawnTile");
        spIt != root.end() && spIt->is_array() && spIt->size() >= 2) {
        m.defaultSpawn = {
            (*spIt)[0].get<float>() * static_cast<float>(TextureStyleSpec::TILE_SIZE),
            (*spIt)[1].get<float>() * static_cast<float>(TextureStyleSpec::TILE_SIZE)
        };
    }

    if (const auto gIt = root.find("ground"); gIt != root.end() && gIt->is_array()) {
        m.groundTiles.reserve(gIt->size());
        for (const auto& v : *gIt) m.groundTiles.push_back(v.get<int>());
    }
    if (const auto dIt = root.find("decal"); dIt != root.end() && dIt->is_array()) {
        m.decalTiles.reserve(dIt->size());
        for (const auto& v : *dIt) m.decalTiles.push_back(v.is_number() ? v.get<int>() : -1);
    }
    if (const auto sIt = root.find("solid"); sIt != root.end() && sIt->is_array()) {
        m.solidMask.reserve(sIt->size());
        for (const auto& v : *sIt) {
            const bool isSol = v.is_boolean() ? v.get<bool>() : (v.get<int>() != 0);
            m.solidMask.push_back(static_cast<uint8_t>(isSol ? 1 : 0));
        }
    }

    const size_t expectedCells = static_cast<size_t>(std::max(1, m.cols) * std::max(1, m.rows));
    if (m.groundTiles.size() != expectedCells ||
        m.decalTiles.size() != expectedCells ||
        m.solidMask.size() != expectedCells) {
        outErrors.push_back("JSON blueprint grid cell count mismatch in: " + m.displayName);
        return false;
    }

    if (const auto bIt = root.find("buildings"); bIt != root.end() && bIt->is_array()) {
        for (const auto& jb : *bIt) {
            BuildingStructure b;
            b.id = gNextEntityId++;
            b.scene = expectedScene;
            b.spriteSlot = jb.value("slot", 0);
            b.tileX = jb.value("tileX", 0);
            b.tileY = jb.value("tileY", 0);
            b.widthTiles = jb.value("widthTiles", 10);
            b.heightTiles = jb.value("heightTiles", 7);
            w.buildings.push_back(b);
        }
    }

    if (const auto drIt = root.find("doors"); drIt != root.end() && drIt->is_array()) {
        for (const auto& jd : *drIt) {
            DoorEntity d;
            d.id = gNextEntityId++;
            d.scene = expectedScene;
            d.tileX = jd.value("tileX", 0);
            d.tileY = jd.value("tileY", 0);
            d.style = ParseEnumOr(jd.value("style", std::string{}), DoorStyle::COMMERCIAL_STEEL);
            d.orientation = ParseEnumOr(jd.value("orientation", std::string{}), DoorOrientation::HORIZONTAL);
            d.isOpen = false;
            d.isScenePortal = jd.value("isScenePortal", false);
            d.destScene = ParseEnumOr(jd.value("destScene", std::string{}), SceneId::EXTERIOR_CITY);
            if (const auto dsIt = jd.find("destSpawnTile");
                dsIt != jd.end() && dsIt->is_array() && dsIt->size() >= 2) {
                d.destSpawnTile = {(*dsIt)[0].get<float>(), (*dsIt)[1].get<float>()};
            }
            d.destFacing = ParseEnumOr(jd.value("destFacing", std::string{}), FacingDir::SOUTH);
            d.label = jd.value("label", std::string{});
            w.doors.push_back(d);
        }
    }

    if (const auto prIt = root.find("props"); prIt != root.end() && prIt->is_array()) {
        for (const auto& jp : *prIt) {
            const int minTier = jp.value("minTier", 1);
            const int reqClusterUnlock = jp.value("reqClusterUnlock", -1);
            const int minC1Cores = jp.value("minC1Cores", 0);

            if (expectedScene == SceneId::INTERIOR_DATACENTER) {
                if (reqClusterUnlock >= 0 && reqClusterUnlock < 3) {
                    if (srv == nullptr || !srv->clusters[static_cast<size_t>(reqClusterUnlock)].unlocked) {
                        continue;
                    }
                }
                if (minC1Cores > 0) {
                    const bool metC1 = (srv != nullptr) ? (srv->clusters[0].installedCores >= minC1Cores)
                                                        : (tier >= minTier);
                    if (!metC1) continue;
                } else if (tier < minTier) {
                    continue;
                }
            }

            PropEntity p;
            p.id = gNextEntityId++;
            p.scene = expectedScene;
            p.kind = ParseEnumOr(jp.value("kind", std::string{}), PropKind::PLANT_POT);
            const int tx = jp.value("tileX", 0);
            const int ty = jp.value("tileY", 0);
            const int wTiles = jp.value("wTiles", 1);

            float fx = 0.0f, fy = 0.0f, fw = 0.0f, fh = 0.0f;
            if (const auto fbIt = jp.find("footBoxLocal");
                fbIt != jp.end() && fbIt->is_array() && fbIt->size() >= 4) {
                fx = (*fbIt)[0].get<float>();
                fy = (*fbIt)[1].get<float>();
                fw = (*fbIt)[2].get<float>();
                fh = (*fbIt)[3].get<float>();
            }

            const bool solid = jp.value("isSolid", true);
            p.action = ParseEnumOr(jp.value("action", std::string{}), InteractAction::NONE);
            p.clusterRef = jp.value("clusterRef", -1);
            p.promptText = jp.value("prompt", std::string{});

            float cellX = (wTiles == 2)
                          ? static_cast<float>(tx * TextureStyleSpec::TILE_SIZE)
                          : static_cast<float>(tx * TextureStyleSpec::TILE_SIZE - 16);
            float cellY = static_cast<float>(ty * TextureStyleSpec::TILE_SIZE - 28);
            p.pos = {cellX, cellY};

            if (p.kind == PropKind::COOLING_RADIATOR_UNIT) {
                p.visualRect = {{cellX, cellY + 14.0f}, {64.0f, 48.0f}};
                p.pos = {cellX, cellY + 14.0f};
            } else if (p.kind == PropKind::OUTDOOR_HVAC_UNIT) {
                cellX = static_cast<float>(tx * TextureStyleSpec::TILE_SIZE);
                cellY = static_cast<float>(ty * TextureStyleSpec::TILE_SIZE);
                p.pos = {cellX, cellY};
                p.visualRect = {{cellX, cellY}, {32.0f, 32.0f}};
            } else {
                p.visualRect = {{cellX, cellY}, {64.0f, 64.0f}};
            }

            p.isSolid = solid;
            if (solid && fw > 0.0f && fh > 0.0f) {
                p.footCollider = {{p.pos.x + fx, p.pos.y + fy}, {fw, fh}};
            } else {
                p.footCollider = {};
            }
            w.props.push_back(p);
        }
    }

    if (const auto npIt = root.find("npcs"); npIt != root.end() && npIt->is_array()) {
        for (const auto& jn : *npIt) {
            NpcEntity n;
            n.id = gNextEntityId++;
            n.scene = expectedScene;
            n.role = ParseEnumOr(jn.value("role", std::string{}), NpcRole::DOCTOR);
            if (const auto tpIt = jn.find("tilePos");
                tpIt != jn.end() && tpIt->is_array() && tpIt->size() >= 2) {
                n.pos = {
                    (*tpIt)[0].get<float>() * static_cast<float>(TextureStyleSpec::TILE_SIZE),
                    (*tpIt)[1].get<float>() * static_cast<float>(TextureStyleSpec::TILE_SIZE)
                };
            }
            n.facing = ParseEnumOr(jn.value("facing", std::string{}), FacingDir::SOUTH);
            n.action = ParseEnumOr(jn.value("action", std::string{}), InteractAction::NONE);
            n.name = jn.value("name", std::string{});
            n.promptText = jn.value("prompt", std::string{});
            n.homePos = n.pos;
            n.phaseOffset = static_cast<float>(n.id) * 1.15f;
            w.npcs.push_back(n);
        }
    }

    if (const auto ovIt = root.find("overheads"); ovIt != root.end() && ovIt->is_array()) {
        for (const auto& jo : *ovIt) {
            OverheadEntity ov;
            ov.scene = expectedScene;
            ov.spriteSlot = jo.value("slot", 0);
            if (const auto rcIt = jo.find("rect");
                rcIt != jo.end() && rcIt->is_array() && rcIt->size() >= 4) {
                ov.worldRect = {
                    {(*rcIt)[0].get<float>(), (*rcIt)[1].get<float>()},
                    {(*rcIt)[2].get<float>(), (*rcIt)[3].get<float>()}
                };
            }
            w.overheads.push_back(ov);
        }
    }

    if (const auto cwIt = root.find("crosswalks"); cwIt != root.end() && cwIt->is_array()) {
        int cwSlotIdx = 0;
        for (const auto& jc : *cwIt) {
            sf::FloatRect r{};
            if (const auto rcIt = jc.find("rect");
                rcIt != jc.end() && rcIt->is_array() && rcIt->size() >= 4) {
                r = {
                    {(*rcIt)[0].get<float>(), (*rcIt)[1].get<float>()},
                    {(*rcIt)[2].get<float>(), (*rcIt)[3].get<float>()}
                };
            }
            const std::string kind = jc.value("kind", std::string{});
            if (kind == "MAIN_BOX") {
                w.intersectionBox = r;
            } else if (kind == "MAIN_CW" && cwSlotIdx < 4) {
                w.crosswalkZones[static_cast<size_t>(cwSlotIdx++)] = r;
            } else {
                w.secondaryCrosswalks.push_back(r);
            }
        }
    }

    return true;
}

bool LoadJsonMapGroup(WorldState& w, const std::string& path, const char* key, SceneId expectedScene,
                      int tier, const ServerRackState* srv, std::vector<std::string>& outErrors) {
    json root;
    if (!LoadJsonFile(path, root, outErrors)) return false;
    if (key == nullptr) {
        return LoadSceneFromJson(w, root, expectedScene, tier, srv, outErrors);
    }
    const auto it = root.find(key);
    if (it == root.end()) {
        outErrors.push_back(std::string("Missing scene key '") + key + "' in " + path);
        return false;
    }
    return LoadSceneFromJson(w, *it, expectedScene, tier, srv, outErrors);
}

bool IsCableDecal(int did) {
    return did == T_CABLE_H || did == T_CABLE_V || did == T_CABLE_JUNC;
}

} // namespace

bool AuditWorldBlueprints(const WorldState& world, std::vector<std::string>& outErrors) {
    if (world.blueprintsLoaded < 6) {
        outErrors.push_back("Not all 6 architectural blueprints loaded from assets/maps/.");
    }

    for (int si = 0; si < 6; ++si) {
        const SceneId sid = static_cast<SceneId>(si);
        const SceneMap& m = world.scenes[static_cast<size_t>(si)];
        const size_t expect = static_cast<size_t>(m.cols * m.rows);
        if (m.cols <= 0 || m.rows <= 0 ||
            m.groundTiles.size() != expect ||
            m.decalTiles.size() != expect ||
            m.solidMask.size() != expect) {
            outErrors.push_back("Invalid grid geometry in scene " + m.displayName);
            continue;
        }

        const sf::FloatRect spawnFoot = GetPlayerFootBox(m.defaultSpawn);
        if (CheckSolidCollision(world, sid, spawnFoot, -1)) {
            outErrors.push_back("Default spawn blocked in scene " + m.displayName);
        }

        for (const auto& d : world.doors) {
            if (d.scene != sid) continue;
            if (m.IsSolidTile(d.tileX, d.tileY)) {
                outErrors.push_back("Door sits on solid tile in " + m.displayName);
            }
            const sf::FloatRect dBounds = d.GetBounds();
            for (const auto& p : world.props) {
                if (p.scene != sid || !p.isSolid || p.footCollider.size.x <= 0.0f) continue;
                if (math::RectIntersects(dBounds, p.footCollider)) {
                    outErrors.push_back("Solid prop overlaps doorway " + d.label);
                }
            }
        }

        for (const auto& p : world.props) {
            if (p.scene != sid || !p.isSolid) continue;
            if (p.footCollider.size.x <= 0.0f || p.footCollider.size.y <= 0.0f) {
                outErrors.push_back("Solid prop missing tight footCollider: " + p.promptText);
            }
        }

        if (sid == SceneId::INTERIOR_DATACENTER) {
            for (int y = 0; y < m.rows; ++y) {
                for (int x = 0; x < m.cols; ++x) {
                    const int did = m.GetDecal(x, y);
                    if (!IsCableDecal(did)) continue;
                    const bool hasNeighbor = IsCableDecal(m.GetDecal(x - 1, y)) ||
                                             IsCableDecal(m.GetDecal(x + 1, y)) ||
                                             IsCableDecal(m.GetDecal(x, y - 1)) ||
                                             IsCableDecal(m.GetDecal(x, y + 1));
                    if (!hasNeighbor) {
                        outErrors.push_back("Disconnected cable tray segment in Datacenter");
                    }
                }
            }
        }
    }

    return outErrors.empty();
}

void InitWorld(WorldState& world, TechnicianState& tech) {
    gNextEntityId = 1;
    world.doors.clear();
    world.props.clear();
    world.buildings.clear();
    world.overheads.clear();
    world.vehicles.clear();
    world.pedestrians.clear();
    world.npcs.clear();
    world.particles.clear();
    world.textPopups.clear();
    world.critters.clear();
    world.secondaryCrosswalks.clear();
    world.crosswalkYieldActive.fill(false);
    world.secondaryCrosswalkYieldActive.clear();
    world.datacenterRoomTier = 1;
    world.cameraShake = 0.0f;
    world.vehicleHitCooldown = 0.0f;
    world.fanRotationDeg = 0.0f;
    world.blueprintsLoaded = 0;
    world.mapAuditErrors.clear();

    const std::string mapsDir = FindMapsDir();
    if (LoadJsonMapGroup(world, mapsDir + "/neighborhood.json", nullptr, SceneId::EXTERIOR_CITY,
                         world.datacenterRoomTier, nullptr, world.mapAuditErrors)) {
        world.blueprintsLoaded += 1;
    }

    json interiorsRoot;
    if (LoadJsonFile(mapsDir + "/interiors.json", interiorsRoot, world.mapAuditErrors)) {
        struct InteriorSpec { SceneId id; const char* key; };
        const InteriorSpec specs[5] = {
            {SceneId::INTERIOR_DATACENTER,    "INTERIOR_DATACENTER"},
            {SceneId::INTERIOR_CLINIC,        "INTERIOR_CLINIC"},
            {SceneId::INTERIOR_RETAIL_DINER,  "INTERIOR_RETAIL_DINER"},
            {SceneId::INTERIOR_HOME,          "INTERIOR_HOME"},
            {SceneId::INTERIOR_HARDWARE_SHOP, "INTERIOR_HARDWARE_SHOP"},
        };
        for (const auto& s : specs) {
            if (const auto it = interiorsRoot.find(s.key); it != interiorsRoot.end()) {
                if (LoadSceneFromJson(world, *it, s.id, world.datacenterRoomTier, nullptr, world.mapAuditErrors)) {
                    world.blueprintsLoaded += 1;
                }
            } else {
                world.mapAuditErrors.push_back(std::string("Missing interior JSON scene: ") + s.key);
            }
        }
    }

    AuditWorldBlueprints(world, world.mapAuditErrors);

    world.activeScene = SceneId::EXTERIOR_CITY;
    tech.pos = world.scenes[static_cast<size_t>(SceneId::EXTERIOR_CITY)].defaultSpawn;
    tech.facing = FacingDir::NORTH;
}

void RebuildDatacenterTier(WorldState& world, int newTier, const ServerRackState* server) {
    world.datacenterRoomTier = std::clamp(newTier, 1, 4);

    // Preserve open interior doors across tier rebuilds
    std::vector<std::pair<int, int>> openDoors;
    for (const auto& d : world.doors) {
        if (d.scene == SceneId::INTERIOR_DATACENTER && d.isOpen && !d.isScenePortal) {
            openDoors.push_back({d.tileX, d.tileY});
        }
    }

    auto removeScene = [](auto& vec, SceneId sid) {
        vec.erase(std::remove_if(vec.begin(), vec.end(), [sid](const auto& item) {
            return item.scene == sid;
        }), vec.end());
    };
    removeScene(world.doors, SceneId::INTERIOR_DATACENTER);
    removeScene(world.props, SceneId::INTERIOR_DATACENTER);
    removeScene(world.overheads, SceneId::INTERIOR_DATACENTER);
    removeScene(world.npcs, SceneId::INTERIOR_DATACENTER);

    const std::string mapsDir = FindMapsDir();
    LoadJsonMapGroup(world, mapsDir + "/interiors.json", "INTERIOR_DATACENTER",
                     SceneId::INTERIOR_DATACENTER, world.datacenterRoomTier, server, world.mapAuditErrors);

    for (auto& d : world.doors) {
        if (d.scene != SceneId::INTERIOR_DATACENTER || d.isScenePortal) continue;
        for (const auto& od : openDoors) {
            if (d.tileX == od.first && d.tileY == od.second) {
                d.isOpen = true;
                d.openAnim01 = 1.0f;
                break;
            }
        }
    }

    // Keep Bit perched on his mischief station if a tier/rack rebuild happens while he's loafing/typing!
    if (world.bitMode != WorldState::BitMischiefMode::LOUNGE) {
        sf::Vector2f perchPos{};
        bool foundPerch = false;
        const PropKind wantKind = (world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK)
                                ? PropKind::SERVER_RACK
                                : PropKind::NOC_DESK;
        for (const auto& pr : world.props) {
            if (pr.scene == SceneId::INTERIOR_DATACENTER && pr.kind == wantKind) {
                perchPos = {pr.visualRect.position.x + pr.visualRect.size.x * 0.5f,
                            pr.visualRect.position.y + pr.visualRect.size.y *
                            (wantKind == PropKind::SERVER_RACK ? 0.65f : 0.55f)};
                foundPerch = true;
                break;
            }
        }
        if (foundPerch) {
            for (auto& npc : world.npcs) {
                if (npc.scene == SceneId::INTERIOR_DATACENTER && npc.role == NpcRole::SERVER_CAT) {
                    npc.pos = perchPos;
                    npc.isMoving = false;
                    break;
                }
            }
        }
    }
}

void RebuildHomeTier(WorldState& world, int homeTier) {
    const int clampedTier = std::clamp(homeTier, 1, 4);

    std::vector<std::pair<int, int>> openDoors;
    for (const auto& d : world.doors) {
        if (d.scene == SceneId::INTERIOR_HOME && d.isOpen && !d.isScenePortal) {
            openDoors.push_back({d.tileX, d.tileY});
        }
    }

    auto removeScene = [](auto& vec, SceneId sid) {
        vec.erase(std::remove_if(vec.begin(), vec.end(), [sid](const auto& item) {
            return item.scene == sid;
        }), vec.end());
    };
    removeScene(world.doors, SceneId::INTERIOR_HOME);
    removeScene(world.props, SceneId::INTERIOR_HOME);
    removeScene(world.overheads, SceneId::INTERIOR_HOME);
    removeScene(world.npcs, SceneId::INTERIOR_HOME);

    const std::string mapsDir = FindMapsDir();
    LoadJsonMapGroup(world, mapsDir + "/interiors.json", "INTERIOR_HOME",
                     SceneId::INTERIOR_HOME, 1, nullptr, world.mapAuditErrors);

    for (auto& d : world.doors) {
        if (d.scene != SceneId::INTERIOR_HOME || d.isScenePortal) continue;
        for (const auto& od : openDoors) {
            if (d.tileX == od.first && d.tileY == od.second) {
                d.isOpen = true;
                d.openAnim01 = 1.0f;
                break;
            }
        }
    }

    // Dynamically enrich INTERIOR_HOME with cozy unlocked furniture on verified open floor tiles
    auto addHomeProp = [&](PropKind kind, int tx, int ty, float fx, float fy, float fw, float fh,
                           InteractAction action, const char* prompt) {
        PropEntity p;
        p.id = gNextEntityId++;
        p.scene = SceneId::INTERIOR_HOME;
        p.kind = kind;
        const float cellX = static_cast<float>(tx * TextureStyleSpec::TILE_SIZE - 16);
        const float cellY = static_cast<float>(ty * TextureStyleSpec::TILE_SIZE - 28);
        p.pos = {cellX, cellY};
        p.visualRect = {{cellX, cellY}, {64.0f, 64.0f}};
        p.isSolid = true;
        p.footCollider = {{cellX + fx, cellY + fy}, {fw, fh}};
        p.action = action;
        p.promptText = prompt;
        world.props.push_back(p);
    };

    if (clampedTier >= 2) {
        // Tier 2: Warm Maplewood Flat — lush corner greenery & sunlit flower planter
        addHomeProp(PropKind::PLANT_POT, 1, 9, 20.0f, 38.0f, 24.0f, 18.0f, InteractAction::TEND_PLANT, "Water Home Plant [E]");
        addHomeProp(PropKind::FLOWER_PLANTER, 9, 9, 18.0f, 38.0f, 28.0f, 18.0f, InteractAction::TEND_PLANT, "Tend Sunlit Flowers [E]");
    }
    if (clampedTier >= 3) {
        // Tier 3: Maya's Sunlit Loft — Maya's creative studio desk & chilled water cooler
        addHomeProp(PropKind::NOC_DESK, 2, 10, 14.0f, 36.0f, 36.0f, 20.0f, InteractAction::TALK_FAMILY, "Maya's Design Desk [E]");
        addHomeProp(PropKind::WATER_COOLER, 7, 6, 20.0f, 38.0f, 24.0f, 18.0f, InteractAction::DRINK_WATER, "Drink Fresh Infused Water [E]");
    }
    if (clampedTier >= 4) {
        // Tier 4: Mortgage-Free Dream Home — luxury leather reading lounge & studio study greenery!
        addHomeProp(PropKind::LEATHER_CHAIR, 11, 9, 18.0f, 36.0f, 28.0f, 20.0f, InteractAction::SIT_SEAT, "Relax in Reading Chair [E]");
        addHomeProp(PropKind::FLOWER_PLANTER, 12, 6, 18.0f, 38.0f, 28.0f, 18.0f, InteractAction::TEND_PLANT, "Tend Studio Flowers [E]");
    }
}

} // namespace yit
