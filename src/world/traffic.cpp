#include "world.hpp"
#include "campaign.hpp"
#include "math_utils.hpp"
#include "sim.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace yit {

namespace {

constexpr float WORLD_W_PX = 82.0f * TextureStyleSpec::TILE_SIZE;
constexpr float WORLD_H_PX = 56.0f * TextureStyleSpec::TILE_SIZE;
constexpr float PORTAL_MARGIN = 88.0f;

sf::Vector2f DirUnit(FacingDir dir) {
    switch (dir) {
        case FacingDir::EAST:  return { 1.0f,  0.0f};
        case FacingDir::WEST:  return {-1.0f,  0.0f};
        case FacingDir::SOUTH: return { 0.0f,  1.0f};
        case FacingDir::NORTH: return { 0.0f, -1.0f};
    }
    return {1.0f, 0.0f};
}

sf::FloatRect MakeAheadSensor(const VehicleEntity& v, float reachPx) {
    const sf::FloatRect c = v.GetCollider();
    switch (v.dir) {
        case FacingDir::EAST:
            return {{c.position.x + c.size.x, c.position.y - 2.0f}, {reachPx, c.size.y + 4.0f}};
        case FacingDir::WEST:
            return {{c.position.x - reachPx, c.position.y - 2.0f}, {reachPx, c.size.y + 4.0f}};
        case FacingDir::SOUTH:
            return {{c.position.x - 2.0f, c.position.y + c.size.y}, {c.size.x + 4.0f, reachPx}};
        case FacingDir::NORTH:
            return {{c.position.x - 2.0f, c.position.y - reachPx}, {c.size.x + 4.0f, reachPx}};
    }
    return c;
}

bool SameAxis(FacingDir a, FacingDir b) {
    const bool aHoriz = (a == FacingDir::EAST || a == FacingDir::WEST);
    const bool bHoriz = (b == FacingDir::EAST || b == FacingDir::WEST);
    return aHoriz == bHoriz;
}

uint32_t NextTrafficRand(uint32_t& seed) {
    seed = seed * 1664525u + 1013904223u;
    return seed;
}

FacingDir TurnRightDir(FacingDir d) {
    switch (d) {
        case FacingDir::EAST:  return FacingDir::SOUTH;
        case FacingDir::SOUTH: return FacingDir::WEST;
        case FacingDir::WEST:  return FacingDir::NORTH;
        case FacingDir::NORTH: return FacingDir::EAST;
    }
    return FacingDir::SOUTH;
}

FacingDir TurnLeftDir(FacingDir d) {
    switch (d) {
        case FacingDir::EAST:  return FacingDir::NORTH;
        case FacingDir::NORTH: return FacingDir::WEST;
        case FacingDir::WEST:  return FacingDir::SOUTH;
        case FacingDir::SOUTH: return FacingDir::EAST;
    }
    return FacingDir::NORTH;
}

const char* PickDriverShout(VehicleKind kind, uint32_t roll) {
    switch (kind) {
        case VehicleKind::TAXI: {
            static constexpr const char* kLines[3] = {
                "EY! CROSSWALK, NERD!", "I'M LATE FOR STANDUP!", "METER'S RUNNING, PAL!"
            };
            return kLines[roll % 3];
        }
        case VehicleKind::CITY_BUS: {
            static constexpr const char* kLines[3] = {
                "MIND THE 40-TON BUS!", "NEXT STOP: URGENT CARE!", "WE GOT A SCHEDULE HERE!"
            };
            return kLines[roll % 3];
        }
        case VehicleKind::DELIVERY_VAN: {
            static constexpr const char* kLines[3] = {
                "MY GPU CARGO!! WATCH IT!", "FRAGILE SILICON ON BOARD!", "MOVE IT, TECHIE!"
            };
            return kLines[roll % 3];
        }
        case VehicleKind::POLICE_CAR:
        case VehicleKind::AMBULANCE: {
            static constexpr const char* kLines[2] = {
                "CLEAR THE LANE, CITIZEN!", "SAVE THE JAYWALKING FOR LATER!"
            };
            return kLines[roll % 2];
        }
        default: {
            static constexpr const char* kLines[3] = {
                "LOOK UP FROM YOUR TERMINAL!", "SIDEWALKS ARE FREE, BUDDY!", "MY INSURANCE HATES IT GUYS!"
            };
            return kLines[roll % 3];
        }
    }
}

std::string PickContextualPedBanter(const GameContext& ctx, const PedestrianEntity& ped) {
    const uint32_t h = static_cast<uint32_t>(ped.id * 19 + static_cast<int>(ctx.simTime * 3.0));
    if (ctx.tech.caffeineJitterTimer > 0.0f) {
        static constexpr const char* kJit[4] = {
            "Sir, your eyes are vibrating...",
            "Bro is running on 5G and espresso!",
            "Slow down, you're dropping frames!",
            "That's too much coffee for one zip code."
        };
        return kJit[h % 4];
    }
    if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
        static constexpr const char* kCrate[4] = {
            "Careful, that GPU costs more than my car!",
            "Lift with your knees, chief tech!",
            "Is that an AI blade? Can it do my taxes?",
            "Don't drop that crate on the sidewalk!"
        };
        return kCrate[h % 4];
    }
    if (ctx.server.breakerTripped || ctx.server.currentTempC >= 79.0f) {
        static constexpr const char* kHot[4] = {
            "Why does Maplewood smell like hot silicon?",
            "Did the AI just dim the streetlights?!",
            "My smart toaster just joined a botnet...",
            "Is the datacenter grilling burgers again?"
        };
        return kHot[h % 4];
    }
    if (ctx.world.weather == WorldState::WeatherKind::RAIN ||
        ctx.world.weather == WorldState::WeatherKind::GRID_STORM) {
        static constexpr const char* kRain[3] = {
            "Cloud computing! Literally!",
            "WiFi feels extra damp today.",
            "My umbrella has better uptime than my router."
        };
        return kRain[h % 3];
    }
    return ped.flavorLine;
}

const std::array<std::array<sf::Vector2f, 4>, 8> kPedLoops = {{
    // Loop 0: Central Avenue North Sidewalk West (clean lane south of benches/lamps/hydrants)
    {{ {7.2f, 25.30f}, {47.5f, 25.30f}, {47.5f, 25.65f}, {7.2f, 25.65f} }},
    // Loop 1: Central Avenue South Sidewalk West (Market & Gazebo frontage)
    {{ {7.2f, 30.75f}, {47.2f, 30.75f}, {47.2f, 31.25f}, {7.2f, 31.25f} }},
    // Loop 2: Tech Courtyard Cobblestone Spine (Datacenter <-> Hardware <-> Loft)
    {{ {16.5f, 19.45f}, {47.5f, 19.45f}, {47.5f, 20.25f}, {16.5f, 20.25f} }},
    // Loop 3: North Wooden Footbridge Scenic Stroll (Canal Promenade <-> Maplewood Home Lane)
    {{ {48.6f, 17.35f}, {62.0f, 17.35f}, {62.0f, 17.65f}, {48.6f, 17.65f} }},
    // Loop 4: South Wooden Footbridge Promenade (Fountain Square <-> Hospital Lagoon Walk)
    {{ {46.5f, 40.15f}, {56.8f, 40.15f}, {56.8f, 40.85f}, {46.5f, 40.85f} }},
    // Loop 5: Crosswalk #1 (Datacenter Plaza <-> ByteMart)
    {{ {17.1f, 24.3f}, {17.1f, 31.3f}, {17.9f, 31.3f}, {17.9f, 24.3f} }},
    // Loop 6: Crosswalk #2 (Hardware Shop <-> Bistro Cafe)
    {{ {33.1f, 24.3f}, {33.1f, 31.3f}, {33.9f, 31.3f}, {33.9f, 24.3f} }},
    // Loop 7: Maplewood East Sidewalk & Hospital Crosswalk #3
    {{ {65.1f, 24.3f}, {65.1f, 31.3f}, {65.9f, 31.3f}, {65.9f, 24.3f} }}
}};

int GetCrosswalkCount(const WorldState& w) {
    return static_cast<int>(w.crosswalkZones.size() + w.secondaryCrosswalks.size());
}

sf::FloatRect GetCrosswalkRect(const WorldState& w, int idx) {
    if (idx < static_cast<int>(w.crosswalkZones.size())) {
        return w.crosswalkZones[static_cast<size_t>(idx)];
    }
    return w.secondaryCrosswalks[static_cast<size_t>(idx - static_cast<int>(w.crosswalkZones.size()))];
}

bool IsCrosswalkYieldActive(const WorldState& w, int idx) {
    if (idx < 0) return false;
    if (idx < static_cast<int>(w.crosswalkYieldActive.size())) {
        return w.crosswalkYieldActive[static_cast<size_t>(idx)];
    }
    const size_t sIdx = static_cast<size_t>(idx - static_cast<int>(w.crosswalkYieldActive.size()));
    if (sIdx < w.secondaryCrosswalkYieldActive.size()) {
        return w.secondaryCrosswalkYieldActive[sIdx];
    }
    return false;
}

void SetCrosswalkYieldActive(WorldState& w, int idx, bool active) {
    if (idx < 0) return;
    if (idx < static_cast<int>(w.crosswalkYieldActive.size())) {
        w.crosswalkYieldActive[static_cast<size_t>(idx)] = active;
        return;
    }
    const size_t sIdx = static_cast<size_t>(idx - static_cast<int>(w.crosswalkYieldActive.size()));
    if (sIdx < w.secondaryCrosswalkYieldActive.size()) {
        w.secondaryCrosswalkYieldActive[sIdx] = active;
    }
}

int FindCrosswalkNearBox(const WorldState& w, const sf::FloatRect& box) {
    const int count = GetCrosswalkCount(w);
    for (int c = 0; c < count; ++c) {
        const sf::FloatRect cw = GetCrosswalkRect(w, c);
        if (cw.size.x <= 0.0f || cw.size.y <= 0.0f) continue;
        const sf::FloatRect detect{{cw.position.x - 10.0f, cw.position.y - 10.0f},
                                   {cw.size.x + 20.0f, cw.size.y + 20.0f}};
        if (math::RectIntersects(box, detect)) return c;
    }
    return -1;
}

void UpdatePedestrians(GameContext& ctx, const AudioBank& /*audio*/, float dt) {
    WorldState& world = ctx.world;
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
    const bool raining = (world.weather == WorldState::WeatherKind::RAIN ||
                          world.weather == WorldState::WeatherKind::GRID_STORM);
    const bool playerOut = (ctx.appScreen == AppScreen::PLAYING &&
                            world.activeScene == SceneId::EXTERIOR_CITY &&
                            ctx.ui.activeModal == ActiveModal::NONE);

    if (world.pedBanterCooldown > 0.0f) {
        world.pedBanterCooldown = std::max(0.0f, world.pedBanterCooldown - dt);
    }

    for (auto& ped : world.pedestrians) {
        if (ped.banterCooldown > 0.0f) {
            ped.banterCooldown = std::max(0.0f, ped.banterCooldown - dt);
        }
        if (ped.emoteTimer > 0.0f) {
            ped.emoteTimer = std::max(0.0f, ped.emoteTimer - dt);
            if (ped.emoteTimer <= 0.0f) ped.emoteKind = 0;
        }

        // Context-reactive overheard neighborhood IT banter bubble when passing near player!
        if (playerOut && world.pedBanterCooldown <= 0.0f && ped.banterCooldown <= 0.0f &&
            math::Distance(ctx.tech.pos, ped.pos) < 118.0f) {
            const std::string line = PickContextualPedBanter(ctx, ped);
            if (!line.empty()) {
                SpawnWorldSpeechBubble(world, SceneId::EXTERIOR_CITY,
                                       {ped.pos.x, ped.pos.y - 46.0f}, line, 3.3f);
                ped.emoteKind = 2;
                ped.emoteTimer = 1.6f;
                ped.banterCooldown = 26.0f;
                world.pedBanterCooldown = 6.8f;
            }
        }
        if (ped.pauseTimer > 0.0f) {
            ped.pauseTimer = std::max(0.0f, ped.pauseTimer - dt);
            ped.animFrame = 0;
            continue;
        }
        if (ped.waitTimer > 0.0f) {
            ped.waitTimer = std::max(0.0f, ped.waitTimer - dt);
            ped.animFrame = 0;
            continue;
        }

        const auto& loop = kPedLoops[static_cast<size_t>(std::clamp(ped.loopIdx, 0, 7))];
        const sf::Vector2f targetPx = loop[static_cast<size_t>(ped.wpIdx)] * T;
        const sf::Vector2f delta = targetPx - ped.pos;
        const float dist = math::Length(delta);

        if (dist < 4.0f) {
            ped.wpIdx = (ped.wpIdx + 1) % 4;
            // Occasional lively window-shop / fountain-gaze pause on park, cafe, and garden loops
            if (!raining && (ped.loopIdx >= 5) && ((ped.id + ped.wpIdx) % 3 == 0)) {
                ped.pauseTimer = 1.6f + 0.35f * static_cast<float>(ped.id % 4);
                ped.emoteKind = (ped.loopIdx == 5) ? 1 : 2; // Heart by park fountain, Sparkle by cafe/garden
                ped.emoteTimer = ped.pauseTimer;
            }
            continue;
        }

        const sf::Vector2f dir = delta / dist;
        if (std::abs(dir.x) >= std::abs(dir.y)) {
            ped.facing = (dir.x >= 0.0f) ? FacingDir::EAST : FacingDir::WEST;
        } else {
            ped.facing = (dir.y >= 0.0f) ? FacingDir::SOUTH : FacingDir::NORTH;
        }

        const float weatherMult = raining ? 1.24f : 1.0f;
        const float speedMult = (ped.isCrossing ? 1.38f : 1.0f) * weatherMult;
        const sf::Vector2f nextPos = ped.pos + dir * (ped.walkSpeed * speedMult * dt);
        const sf::FloatRect probeBox{{nextPos.x - 12.0f, nextPos.y - 12.0f}, {24.0f, 16.0f}};
        const int cwIdx = FindCrosswalkNearBox(world, probeBox);

        if (cwIdx >= 0) {
            const bool yielded = IsCrosswalkYieldActive(world, cwIdx);
            const sf::FloatRect cwRect = GetCrosswalkRect(world, cwIdx);

            if (yielded) {
                ped.isCrossing = true;
                ped.activeCrosswalkIdx = cwIdx;
            } else if (!ped.isCrossing) {
                bool fastThreat = false;
                for (const auto& v : world.vehicles) {
                    if (v.yieldingCrosswalk || v.currentSpeed <= 15.0f) continue;
                    const sf::FloatRect vBox = v.GetCollider();
                    const sf::FloatRect vDanger = MakeAheadSensor(v, 54.0f);
                    if (math::RectIntersects(vBox, cwRect) || math::RectIntersects(vDanger, cwRect)) {
                        fastThreat = true;
                        break;
                    }
                }
                if (fastThreat) {
                    ped.waitTimer = 0.18f;
                    ped.animFrame = 0;
                    continue;
                }
                ped.isCrossing = true;
                ped.activeCrosswalkIdx = cwIdx;
            }
        } else {
            ped.isCrossing = false;
            ped.activeCrosswalkIdx = -1;
        }

        ped.pos += dir * (ped.walkSpeed * speedMult * dt);
        ped.animTimer += dt * (ped.isCrossing ? 1.25f : 1.0f) * weatherMult;
        if (ped.animTimer >= 0.14f) {
            ped.animTimer = 0.0f;
            ped.animFrame = (ped.animFrame + 1) % 4;
        }
    }
}

void UpdateAmbientCrittersAndFx(GameContext& ctx, float dt) {
    WorldState& w = ctx.world;
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
    const bool playerOut = (ctx.appScreen == AppScreen::PLAYING && w.activeScene == SceneId::EXTERIOR_CITY);
    const bool raining = (w.weather == WorldState::WeatherKind::RAIN || w.weather == WorldState::WeatherKind::GRID_STORM);

    for (size_t i = 0; i < w.critters.size(); ++i) {
        auto& c = w.critters[i];
        c.animTimer += dt;
        const float phase = static_cast<float>(i) * 1.73f;

        if (c.kind == WorldState::CritterKind::KOI_FISH) {
            // Peaceful golden koi gliding inside the Willowbrook Koi Lagoon (tiles x=50.5..54.5, y=32.5..37.5 & 42.5..47.0)
            const float baseY = (i % 2 == 0) ? 35.2f : 44.8f;
            const float pondCx = (52.4f + 1.45f * std::sin(c.animTimer * 0.45f + phase)) * T;
            const float pondCy = (baseY + 1.85f * std::sin(c.animTimer * 0.62f + phase * 1.5f)) * T;
            c.facingRight = (pondCx >= c.pos.x);
            c.pos = {pondCx, pondCy};
            continue;
        }

        if (c.kind == WorldState::CritterKind::BUTTERFLY_MONARCH ||
            c.kind == WorldState::CritterKind::BUTTERFLY_BLUE) {
            const float ampX = 28.0f + 10.0f * static_cast<float>(i % 3);
            const float ampY = 18.0f + 6.0f * static_cast<float>((i + 1) % 3);
            const float nextX = c.homePos.x + std::sin(c.animTimer * 1.1f + phase) * ampX;
            const float nextY = c.homePos.y + std::sin(c.animTimer * 2.0f + phase * 1.3f) * ampY;
            c.facingRight = (nextX >= c.pos.x);
            c.pos = {nextX, nextY};
            c.hopHeight = 8.0f + 4.0f * std::sin(c.animTimer * 4.5f + phase);
            continue;
        }

        // Sparrow behavior: peck -> hop -> startled flush if player gets close!
        c.stateTimer -= dt;
        if (playerOut && c.state != 2) {
            const float pDist = math::Distance(ctx.tech.pos, c.pos);
            if (pDist < (ctx.tech.isSprinting ? 86.0f : 56.0f)) {
                c.state = 2;
                c.stateTimer = 1.45f;
                sf::Vector2f away = c.pos - ctx.tech.pos;
                const float d = std::max(1.0f, math::Length(away));
                c.vel = (away / d) * 115.0f;
                c.facingRight = (c.vel.x >= 0.0f);
            }
        }

        if (c.state == 2) {
            c.pos += c.vel * dt;
            c.hopHeight = std::max(0.0f, std::sin((1.45f - c.stateTimer) / 1.45f * 3.14159f) * 34.0f);
            if (c.stateTimer <= 0.0f) {
                c.state = 0;
                c.stateTimer = 2.0f;
                c.hopHeight = 0.0f;
                c.vel = {0.0f, 0.0f};
            }
        } else if (c.state == 1) {
            c.pos += c.vel * dt;
            c.hopHeight = std::abs(std::sin(c.animTimer * 14.0f)) * 5.0f;
            if (c.stateTimer <= 0.0f) {
                c.state = 0;
                c.stateTimer = 1.4f + 0.45f * static_cast<float>(i % 4);
                c.hopHeight = 0.0f;
            }
        } else {
            c.hopHeight = 0.0f;
            if (c.stateTimer <= 0.0f) {
                c.state = 1;
                c.stateTimer = 0.75f;
                sf::Vector2f toHome = c.homePos - c.pos;
                const float homeDist = math::Length(toHome);
                if (homeDist > 75.0f) {
                    c.vel = (toHome / homeDist) * 32.0f;
                } else {
                    const float ang = c.animTimer * 2.7f + phase * 3.1f;
                    c.vel = {std::cos(ang) * 24.0f, std::sin(ang) * 18.0f};
                }
                c.facingRight = (c.vel.x >= 0.0f);
            }
        }
    }

    // Gentle chimney smoke wisps above Family Home (60.2, 8.8) and Parisian Bistro Cafe (28.4, 33.6)
    w.chimneyEmitTimer += dt;
    if (w.chimneyEmitTimer >= 0.85f) {
        w.chimneyEmitTimer = 0.0f;
        const auto kindA = ((static_cast<int>(ctx.simTime * 2.0) % 2) == 0)
                         ? WorldState::ParticleKind::SMOKE_A
                         : WorldState::ParticleKind::SMOKE_B;
        SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY, {60.2f * T, 8.8f * T}, kindA, 1);
        SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY, {28.4f * T, 33.6f * T}, kindA, 1);
    }

    // Drifting spring blossom petals across Maplewood Lane & Grand Canal Fountain Square
    if (!raining) {
        w.petalEmitTimer += dt;
        if (w.petalEmitTimer >= 1.15f) {
            w.petalEmitTimer = 0.0f;
            const float r = std::sin(static_cast<float>(ctx.simTime) * 3.7f);
            SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY,
                                   {(61.0f + r * 6.0f) * T, 19.0f * T},
                                   WorldState::ParticleKind::PETAL, 1);
            SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY,
                                   {(41.5f - r * 5.0f) * T, 39.5f * T},
                                   WorldState::ParticleKind::PETAL, 1);
        }
    }

    // Animated Courier Delivery Van pulling into the Datacenter Outdoor Delivery Bay (x=11.5, y=23.0)!
    if (w.crateDropBounceTimer > 0.0f) {
        w.crateDropBounceTimer = std::max(0.0f, w.crateDropBounceTimer - dt);
    }
    if (w.courierActive) {
        const sf::Vector2f bayCorner = {11.8f * T, 26.85f * T};
        const sf::Vector2f baySpot   = {11.8f * T, 23.15f * T};
        if (w.courierPhase == 0) {
            // Phase 0: Drive West down Central Village Ave to Bay entrance, then turn North into Bay
            if (w.courierPos.x > bayCorner.x + 3.0f) {
                w.courierDir = FacingDir::WEST;
                w.courierPos.x = std::max(bayCorner.x, w.courierPos.x - 165.0f * dt);
            } else if (w.courierPos.y > baySpot.y + 2.0f) {
                w.courierDir = FacingDir::NORTH;
                w.courierPos.y = std::max(baySpot.y, w.courierPos.y - 98.0f * dt);
            } else {
                w.courierPos = baySpot;
                w.courierDir = FacingDir::NORTH;
                w.courierPhase = 1;
                w.courierTimer = 2.2f;
                SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY, {baySpot.x, baySpot.y - 24.0f},
                                       WorldState::ParticleKind::SPARKLE, 5);
                SpawnWorldSpeechBubble(w, SceneId::EXTERIOR_CITY, {baySpot.x, baySpot.y - 44.0f},
                                       "EXPRESS SILICON DELIVERY!", 2.4f,
                                       {224, 242, 254, 255}, TextureStyleSpec::SCHEM_TAB_CYAN);
            }
        } else if (w.courierPhase == 1) {
            w.courierTimer -= dt;
            if (w.courierTimer <= 0.0f) {
                w.courierPhase = 2;
            }
        } else {
            // Phase 2: Back out onto Central Ave Eastbound & cruise smoothly off-screen
            const float exitY = 28.85f * T;
            if (w.courierPos.y < exitY - 2.0f) {
                w.courierDir = FacingDir::SOUTH;
                w.courierPos.y = std::min(exitY, w.courierPos.y + 92.0f * dt);
            } else {
                w.courierDir = FacingDir::EAST;
                w.courierPos.x += 175.0f * dt;
                if (w.courierPos.x > WORLD_W_PX + 96.0f) {
                    w.courierActive = false;
                }
            }
        }
    }
}

} // namespace

void InitTraffic(WorldState& world) {
    world.vehicles.clear();
    world.pedestrians.clear();
    int nextId = 1;

    auto spawnCar = [&](VehicleKind kind, FacingDir dir, float tileX, float tileY, float speed) {
        VehicleEntity v;
        v.id = nextId++;
        v.kind = kind;
        v.dir = dir;
        v.plannedTurnDir = dir;
        v.pos = {tileX * TextureStyleSpec::TILE_SIZE, tileY * TextureStyleSpec::TILE_SIZE};
        v.targetSpeed = speed;
        v.currentSpeed = speed;
        v.vel = DirUnit(dir) * speed;
        v.rngSeed = static_cast<uint32_t>(v.id * 2654435761u ^ 0xA5A51337u);
        world.vehicles.push_back(v);
    };

    // Central Village Avenue (rows 26..29: WB=26.85, EB=28.85) — calm village speeds!
    spawnCar(VehicleKind::SEDAN,        FacingDir::WEST, 24.0f, 26.85f, 124.0f);
    spawnCar(VehicleKind::DELIVERY_VAN, FacingDir::WEST, 58.0f, 26.85f, 112.0f);
    spawnCar(VehicleKind::CITY_BUS,     FacingDir::EAST, 18.0f, 28.85f, 106.0f);
    spawnCar(VehicleKind::TAXI,         FacingDir::EAST, 52.0f, 28.85f, 128.0f);

    // North & South Ring Boulevards (rows 2..5 and 50..53)
    spawnCar(VehicleKind::AMBULANCE,    FacingDir::WEST, 64.0f,  2.85f, 142.0f);
    spawnCar(VehicleKind::SEDAN,        FacingDir::EAST, 26.0f,  4.85f, 126.0f);
    spawnCar(VehicleKind::TAXI,         FacingDir::WEST, 48.0f, 50.85f, 130.0f);
    spawnCar(VehicleKind::DELIVERY_VAN, FacingDir::EAST, 22.0f, 52.85f, 114.0f);

    // West & East Ring Avenues (cols 2..5 and 76..79)
    spawnCar(VehicleKind::POLICE_CAR,   FacingDir::SOUTH,  2.85f, 18.0f, 138.0f);
    spawnCar(VehicleKind::SEDAN,        FacingDir::NORTH,  4.85f, 38.0f, 124.0f);
    spawnCar(VehicleKind::SEDAN,        FacingDir::SOUTH, 76.85f, 14.0f, 122.0f);
    spawnCar(VehicleKind::CITY_BUS,     FacingDir::NORTH, 78.85f, 40.0f, 106.0f);

    // 22 Lively Animated Sidewalk Pedestrians walking all 4 redesigned districts, park fountain & cafe plaza
    struct PedSeed { int loop; int wp; float frac; int variant; float speed; };
    const PedSeed seeds[] = {
        {0, 0, 0.25f, 0, 50.0f},
        {0, 2, 0.40f, 2, 54.0f},
        {0, 3, 0.65f, 1, 46.0f},
        {1, 1, 0.30f, 3, 52.0f},
        {1, 2, 0.55f, 4, 48.0f},
        {1, 3, 0.20f, 2, 56.0f},
        {2, 0, 0.35f, 1, 50.0f},
        {2, 1, 0.70f, 3, 47.0f},
        {2, 2, 0.45f, 0, 53.0f},
        {3, 0, 0.50f, 2, 48.0f},
        {3, 1, 0.25f, 4, 52.0f},
        {3, 3, 0.60f, 1, 46.0f},
        {4, 0, 0.30f, 0, 49.0f},
        {4, 2, 0.45f, 3, 51.0f},
        {5, 0, 0.25f, 4, 44.0f},
        {5, 1, 0.55f, 1, 46.0f},
        {5, 2, 0.75f, 2, 45.0f},
        {6, 0, 0.20f, 0, 47.0f},
        {6, 0, 0.70f, 3, 49.0f},
        {6, 2, 0.40f, 4, 45.0f},
        {7, 0, 0.35f, 2, 44.0f},
        {7, 2, 0.60f, 1, 46.0f}
    };
    static constexpr const char* kPedGossip[12] = {
        "I told my AI to file taxes, now I own a boat.",
        "Have you tried turning Maplewood off and on?",
        "Waiting for my chatbot prompt since Tuesday...",
        "Pivoting my sourdough bakery to blockchain!",
        "That datacenter cat runs this whole company.",
        "ByteBite ramen fixes 99% of production bugs.",
        "My smart fridge locked me out of oat milk!",
        "Is '404' a good credit score?",
        "Free WiFi at the fountain is elite today!",
        "My nephew says we can download more RAM.",
        "Finally got 60 FPS on my morning jog!",
        "Never deploy on Friday... or Monday..."
    };
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
    int pedId = 1;
    for (const auto& s : seeds) {
        PedestrianEntity ped;
        ped.id = pedId++;
        ped.loopIdx = s.loop;
        ped.wpIdx = (s.wp + 1) % 4;
        ped.variant = s.variant;
        ped.walkSpeed = s.speed;
        ped.umbrellaVariant = ped.id % 3;
        ped.banterCooldown = static_cast<float>(ped.id % 5) * 1.4f;
        ped.flavorLine = kPedGossip[static_cast<size_t>(ped.id % 12)];
        const sf::Vector2f p0 = kPedLoops[static_cast<size_t>(s.loop)][static_cast<size_t>(s.wp)];
        const sf::Vector2f p1 = kPedLoops[static_cast<size_t>(s.loop)][static_cast<size_t>(ped.wpIdx)];
        ped.pos = math::Lerp(p0, p1, s.frac) * T;
        world.pedestrians.push_back(ped);
    }

    // Lively Wildlife: 8 Park/Plaza Sparrows, 7 Garden/Park Butterflies, 3 Golden Pond Koi
    world.critters.clear();
    auto addCritter = [&](WorldState::CritterKind k, float tx, float ty, float phase) {
        WorldState::AmbientCritter c;
        c.kind = k;
        c.homePos = {tx * T, ty * T};
        c.pos = c.homePos;
        c.animTimer = phase;
        c.stateTimer = 0.8f + std::fmod(phase, 1.5f);
        world.critters.push_back(c);
    };
    // Sparrows around Market Fountain Square, Cafe Patio & Maplewood Garden
    addCritter(WorldState::CritterKind::SPARROW, 38.0f, 43.0f, 0.2f);
    addCritter(WorldState::CritterKind::SPARROW, 44.0f, 43.5f, 1.1f);
    addCritter(WorldState::CritterKind::SPARROW, 41.5f, 38.5f, 2.4f);
    addCritter(WorldState::CritterKind::SPARROW, 27.5f, 45.2f, 0.7f);
    addCritter(WorldState::CritterKind::SPARROW, 32.5f, 44.8f, 1.9f);
    addCritter(WorldState::CritterKind::SPARROW, 59.5f, 19.5f, 2.8f);
    addCritter(WorldState::CritterKind::SPARROW, 63.0f, 20.0f, 3.6f);
    addCritter(WorldState::CritterKind::SPARROW, 60.5f, 45.5f, 1.5f);
    // Butterflies over Maplewood Garden, Canal Towpaths & Wellness Blossom Park
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 59.0f, 18.5f, 0.4f);
    addCritter(WorldState::CritterKind::BUTTERFLY_BLUE,    68.5f, 19.5f, 1.5f);
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 48.8f, 13.5f, 2.2f);
    addCritter(WorldState::CritterKind::BUTTERFLY_BLUE,    48.0f, 35.5f, 0.9f);
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 57.5f, 45.5f, 1.8f);
    addCritter(WorldState::CritterKind::BUTTERFLY_BLUE,    69.5f, 45.5f, 2.9f);
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 37.5f, 38.0f, 3.7f);
    // Golden Koi swimming in Willowbrook Koi Lagoon (tiles x=50..54, y=32..47)
    addCritter(WorldState::CritterKind::KOI_FISH, 51.5f, 34.5f, 0.0f);
    addCritter(WorldState::CritterKind::KOI_FISH, 53.0f, 36.2f, 2.1f);
    addCritter(WorldState::CritterKind::KOI_FISH, 52.0f, 44.5f, 4.2f);
    addCritter(WorldState::CritterKind::KOI_FISH, 53.4f, 46.0f, 1.3f);
}

void UpdateTraffic(GameContext& ctx, const AudioBank& audio, float dt) {
    if (ctx.world.vehicleHitCooldown > 0.0f) {
        ctx.world.vehicleHitCooldown = std::max(0.0f, ctx.world.vehicleHitCooldown - dt);
    }

    ctx.world.crosswalkYieldActive.fill(false);
    ctx.world.secondaryCrosswalkYieldActive.assign(ctx.world.secondaryCrosswalks.size(), false);

    const sf::FloatRect playerFoot = GetPlayerFootBox(ctx.tech.pos);
    const bool playerOutdoors = (ctx.appScreen == AppScreen::PLAYING && ctx.world.activeScene == SceneId::EXTERIOR_CITY);

    const int hRoads[] = {2, 26, 50};
    const int vRoads[] = {2, 76};
    constexpr int kNumHRoads = 3;
    constexpr int kNumVRoads = 2;
    const int totalCrosswalks = GetCrosswalkCount(ctx.world);

    auto checkCrosswalkNeedsYield = [&](int cwIdx, bool& outPlayerOnCw) -> bool {
        outPlayerOnCw = false;
        const sf::FloatRect cw = GetCrosswalkRect(ctx.world, cwIdx);
        if (cw.size.x <= 0.0f || cw.size.y <= 0.0f) return false;
        const sf::FloatRect cwDetect{{cw.position.x - 14.0f, cw.position.y - 14.0f},
                                     {cw.size.x + 28.0f, cw.size.y + 28.0f}};
        if (playerOutdoors && math::RectIntersects(playerFoot, cwDetect)) {
            outPlayerOnCw = true;
            return true;
        }
        for (const auto& ped : ctx.world.pedestrians) {
            if ((ped.isCrossing && ped.activeCrosswalkIdx == cwIdx) ||
                math::RectIntersects(ped.GetFootCollider(), cwDetect)) {
                return true;
            }
        }
        for (const auto& npc : ctx.world.npcs) {
            if (npc.scene == SceneId::EXTERIOR_CITY && math::RectIntersects(npc.GetFootCollider(), cwDetect)) {
                return true;
            }
        }
        return false;
    };

    for (size_t i = 0; i < ctx.world.vehicles.size(); ++i) {
        VehicleEntity& v = ctx.world.vehicles[i];
        v.sirenTimer += dt;
        v.yieldCooldown = std::max(0.0f, v.yieldCooldown - dt);
        v.hornCooldown = std::max(0.0f, v.hornCooldown - dt);
        v.braking = false;
        v.yieldingCrosswalk = false;

        const sf::FloatRect myBox = v.GetCollider();
        const sf::FloatRect lookAhead = MakeAheadSensor(v, 76.0f);
        const sf::FloatRect bumperAhead = MakeAheadSensor(v, 68.0f);
        const sf::FloatRect closeLead = MakeAheadSensor(v, 58.0f);
        bool mustStop = false;
        bool playerBlocking = false;

        // 1. Strict minGap following behind vehicles in the same lane
        for (size_t j = 0; j < ctx.world.vehicles.size(); ++j) {
            if (i == j) continue;
            const VehicleEntity& other = ctx.world.vehicles[j];
            if (other.dir != v.dir) continue;
            const bool sameLane = (v.dir == FacingDir::EAST || v.dir == FacingDir::WEST)
                                ? (std::abs(other.pos.y - v.pos.y) < 18.0f)
                                : (std::abs(other.pos.x - v.pos.x) < 18.0f);
            if (sameLane && math::RectIntersects(closeLead, other.GetCollider())) {
                mustStop = true;
                break;
            }
        }

        int curInterId = -1;
        int curVc = 2;
        int curHr = 26;
        bool insideAnyIntersection = false;
        for (int vi = 0; vi < kNumVRoads; ++vi) {
            for (int hi = 0; hi < kNumHRoads; ++hi) {
                const sf::FloatRect ib{{static_cast<float>(vRoads[vi] * 32), static_cast<float>(hRoads[hi] * 32)},
                                       {128.0f, 128.0f}};
                if (math::RectIntersects(myBox, ib)) {
                    insideAnyIntersection = true;
                    curInterId = hi * kNumVRoads + vi;
                    curVc = vRoads[vi];
                    curHr = hRoads[hi];
                    break;
                }
            }
            if (insideAnyIntersection) break;
        }

        // 2A. GUARANTEED BUMPER STOP for ANY standing/walking Player, Pedestrian, or Outdoor NPC directly ahead!
        // (Only triggers ahead of the bumper so instant high-speed side impacts remain fair!)
        if (!mustStop) {
            if (playerOutdoors) {
                const sf::FloatRect pExpanded{{playerFoot.position.x - 6.0f, playerFoot.position.y - 6.0f},
                                              {playerFoot.size.x + 12.0f, playerFoot.size.y + 12.0f}};
                // Keep yielding if already braking/stopped even on a bumper graze (no stop/go flip-flop!),
                // while still permitting high-speed unbraked collisions when walking directly into fast traffic.
                if (math::RectIntersects(bumperAhead, pExpanded) &&
                    (!math::RectIntersects(myBox, playerFoot) || v.braking || v.currentSpeed <= 20.0f)) {
                    mustStop = true;
                    v.yieldingCrosswalk = true;
                    playerBlocking = true;
                }
            }
            if (!mustStop) {
                for (const auto& ped : ctx.world.pedestrians) {
                    const sf::FloatRect pf = ped.GetFootCollider();
                    const sf::FloatRect pedPad{{pf.position.x - 4.0f, pf.position.y - 4.0f},
                                               {pf.size.x + 8.0f, pf.size.y + 8.0f}};
                    if (math::RectIntersects(bumperAhead, pedPad)) {
                        mustStop = true;
                        v.yieldingCrosswalk = true;
                        break;
                    }
                }
            }
            if (!mustStop) {
                for (const auto& npc : ctx.world.npcs) {
                    if (npc.scene == SceneId::EXTERIOR_CITY &&
                        math::RectIntersects(bumperAhead, npc.GetFootCollider())) {
                        mustStop = true;
                        v.yieldingCrosswalk = true;
                        break;
                    }
                }
            }
        }

        // 2B. Guaranteed Crosswalk Yielding (ZERO timeout run-over while anyone stands on crosswalk!)
        if (!mustStop && !insideAnyIntersection) {
            for (int c = 0; c < totalCrosswalks; ++c) {
                const sf::FloatRect cw = GetCrosswalkRect(ctx.world, c);
                if (!math::RectIntersects(lookAhead, cw)) continue;
                if (math::RectIntersects(myBox, cw)) continue; // Already clearing crosswalk
                bool playerOnCw = false;
                if (checkCrosswalkNeedsYield(c, playerOnCw)) {
                    mustStop = true;
                    v.yieldingCrosswalk = true;
                    if (playerOnCw) playerBlocking = true;
                    SetCrosswalkYieldActive(ctx.world, c, true);
                    break;
                }
            }
        }

        // Comedic car horn & angry driver speech bubble when the player blocks traffic!
        if (playerBlocking && playerOutdoors) {
            v.blockedWaitTimer += dt;
            if (v.blockedWaitTimer >= 1.35f && v.hornCooldown <= 0.0f &&
                ctx.ui.activeModal == ActiveModal::NONE) {
                v.hornCooldown = 5.8f;
                audio.PlayCarHorn(static_cast<int>(v.kind));
                const uint32_t shoutRoll = NextTrafficRand(v.rngSeed);
                SpawnWorldSpeechBubble(ctx.world, SceneId::EXTERIOR_CITY,
                                       {v.pos.x, v.pos.y - 34.0f},
                                       PickDriverShout(v.kind, shoutRoll),
                                       2.9f, {255, 242, 206, 255}, TextureStyleSpec::UI_JAM_RED);
            }
        } else {
            v.blockedWaitTimer = std::max(0.0f, v.blockedWaitTimer - dt * 2.0f);
        }

        // 3. Randomized 6-Intersection Ring Turn Planning & Right-of-Way
        bool approachingAnyInter = false;
        if (!insideAnyIntersection) {
            for (int vi = 0; vi < kNumVRoads; ++vi) {
                for (int hi = 0; hi < kNumHRoads; ++hi) {
                    const sf::FloatRect ib{{static_cast<float>(vRoads[vi] * 32), static_cast<float>(hRoads[hi] * 32)},
                                           {128.0f, 128.0f}};
                    if (!math::RectIntersects(lookAhead, ib)) continue;
                    approachingAnyInter = true;
                    const int interId = hi * kNumVRoads + vi;
                    if (v.activeIntersectionId != interId) {
                        v.activeIntersectionId = interId;
                        const uint32_t roll = NextTrafficRand(v.rngSeed) % 100u;
                        v.turnSignalLeft = false;
                        v.turnSignalRight = false;
                        if (roll < 52u) {
                            v.plannedTurnDir = v.dir;
                        } else if (roll < 78u) {
                            v.plannedTurnDir = TurnRightDir(v.dir);
                            v.turnSignalRight = true;
                        } else {
                            v.plannedTurnDir = TurnLeftDir(v.dir);
                            v.turnSignalLeft = true;
                        }
                    }

                    if (!mustStop) {
                        const sf::FloatRect expanded{{ib.position.x - 16.0f, ib.position.y - 16.0f},
                                                     {ib.size.x + 32.0f, ib.size.y + 32.0f}};
                        for (size_t j = 0; j < ctx.world.vehicles.size(); ++j) {
                            if (i == j) continue;
                            const VehicleEntity& other = ctx.world.vehicles[j];
                            const bool isOncoming = SameAxis(v.dir, other.dir) && (other.dir != v.dir);
                            if (SameAxis(v.dir, other.dir) && !(v.turnSignalLeft && isOncoming)) continue;

                            if (math::RectIntersects(other.GetCollider(), expanded) &&
                                (other.currentSpeed > 12.0f || math::RectIntersects(other.GetCollider(), ib))) {
                                mustStop = true;
                                break;
                            }
                            const sf::FloatRect otherAhead = MakeAheadSensor(other, 70.0f);
                            if (math::RectIntersects(otherAhead, ib) && !other.braking) {
                                const bool vEmerg = (v.kind == VehicleKind::AMBULANCE || v.kind == VehicleKind::POLICE_CAR);
                                const bool oEmerg = (other.kind == VehicleKind::AMBULANCE || other.kind == VehicleKind::POLICE_CAR);
                                if ((oEmerg && !vEmerg) || ((oEmerg == vEmerg) && other.id < v.id)) {
                                    mustStop = true;
                                    break;
                                }
                            }
                        }
                    }
                    break;
                }
                if (approachingAnyInter) break;
            }
            if (!approachingAnyInter) {
                v.activeIntersectionId = -1;
                v.plannedTurnDir = v.dir;
                v.turnSignalLeft = false;
                v.turnSignalRight = false;
            }
        } else if (v.plannedTurnDir != v.dir && curInterId >= 0) {
            // Execute smooth lane-aligned turn once centered with the chosen exit lane!
            const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
            bool readyToTurn = false;
            sf::Vector2f snappedPos = v.pos;
            if (v.plannedTurnDir == FacingDir::WEST) {
                const float ty = (static_cast<float>(curHr) + 0.85f) * T;
                if (std::abs(v.pos.y - ty) <= 8.5f) { readyToTurn = true; snappedPos.y = ty; }
            } else if (v.plannedTurnDir == FacingDir::EAST) {
                const float ty = (static_cast<float>(curHr) + 2.85f) * T;
                if (std::abs(v.pos.y - ty) <= 8.5f) { readyToTurn = true; snappedPos.y = ty; }
            } else if (v.plannedTurnDir == FacingDir::SOUTH) {
                const float tx = (static_cast<float>(curVc) + 0.85f) * T;
                if (std::abs(v.pos.x - tx) <= 8.5f) { readyToTurn = true; snappedPos.x = tx; }
            } else if (v.plannedTurnDir == FacingDir::NORTH) {
                const float tx = (static_cast<float>(curVc) + 2.85f) * T;
                if (std::abs(v.pos.x - tx) <= 8.5f) { readyToTurn = true; snappedPos.x = tx; }
            }

            if (readyToTurn) {
                bool turnLaneClear = true;
                for (size_t j = 0; j < ctx.world.vehicles.size(); ++j) {
                    if (i == j) continue;
                    const VehicleEntity& other = ctx.world.vehicles[j];
                    if (math::Distance(snappedPos, other.pos) < 58.0f) {
                        turnLaneClear = false;
                        break;
                    }
                }
                if (turnLaneClear) {
                    v.pos = snappedPos;
                    v.dir = v.plannedTurnDir;
                    v.turnSignalLeft = false;
                    v.turnSignalRight = false;
                } else {
                    // Abort turn and continue straight rather than gridlocking intersection
                    v.plannedTurnDir = v.dir;
                    v.turnSignalLeft = false;
                    v.turnSignalRight = false;
                }
            }
        }

        v.braking = mustStop;
        const float desired = mustStop ? 0.0f : v.targetSpeed;
        const float accel = mustStop ? 520.0f : 215.0f;
        if (v.currentSpeed < desired) {
            v.currentSpeed = std::min(desired, v.currentSpeed + accel * dt);
        } else if (v.currentSpeed > desired) {
            v.currentSpeed = std::max(desired, v.currentSpeed - accel * dt);
        }

        const sf::Vector2f u = DirUnit(v.dir);
        v.vel = u * v.currentSpeed;
        v.pos += v.vel * dt;

        bool wrapped = false;
        if (v.dir == FacingDir::EAST && v.pos.x > WORLD_W_PX + PORTAL_MARGIN) { v.pos.x = -PORTAL_MARGIN; wrapped = true; }
        if (v.dir == FacingDir::WEST && v.pos.x < -PORTAL_MARGIN)             { v.pos.x = WORLD_W_PX + PORTAL_MARGIN; wrapped = true; }
        if (v.dir == FacingDir::SOUTH && v.pos.y > WORLD_H_PX + PORTAL_MARGIN){ v.pos.y = -PORTAL_MARGIN; wrapped = true; }
        if (v.dir == FacingDir::NORTH && v.pos.y < -PORTAL_MARGIN)            { v.pos.y = WORLD_H_PX + PORTAL_MARGIN; wrapped = true; }

        if (wrapped) {
            // Prevent portal-wrapped vehicles from spawning fused atop another vehicle in the same lane
            for (int tries = 0; tries < 4; ++tries) {
                bool occupied = false;
                for (size_t j = 0; j < ctx.world.vehicles.size(); ++j) {
                    if (i == j) continue;
                    if (ctx.world.vehicles[j].dir == v.dir && math::Distance(v.pos, ctx.world.vehicles[j].pos) < 92.0f) {
                        occupied = true;
                        break;
                    }
                }
                if (!occupied) break;
                v.pos -= u * 96.0f;
            }
            v.activeIntersectionId = -1;
            v.plannedTurnDir = v.dir;
            v.turnSignalLeft = false;
            v.turnSignalRight = false;
            // Randomize speed & occasional non-emergency car kind for lively varied streets!
            const uint32_t r = NextTrafficRand(v.rngSeed);
            if (v.kind == VehicleKind::SEDAN || v.kind == VehicleKind::TAXI || v.kind == VehicleKind::DELIVERY_VAN) {
                static constexpr VehicleKind kCiv[3] = {VehicleKind::SEDAN, VehicleKind::TAXI, VehicleKind::DELIVERY_VAN};
                v.kind = kCiv[r % 3u];
                v.targetSpeed = (v.kind == VehicleKind::DELIVERY_VAN) ? (122.0f + static_cast<float>(r % 18u))
                                                                      : (136.0f + static_cast<float>(r % 26u));
            }
        }

        // Player vs Active Moving Vehicle collision event -> Emergency Clinic Exam Bed Warp
        if (playerOutdoors &&
            ctx.transition.phase == TransitionPhase::NONE &&
            !ctx.transition.inputLocked &&
            ctx.world.vehicleHitCooldown <= 0.0f &&
            v.currentSpeed > 15.0f &&
            !v.yieldingCrosswalk) {

            if (math::RectIntersects(playerFoot, v.GetCollider())) {
                const sf::Vector2f perp = u.perpendicular();
                ctx.tech.knockbackVel = u * 260.0f + perp * 165.0f;
                ctx.world.cameraShake = 14.0f;
                ctx.tech.hitFlashTimer = 0.70f;
                ctx.world.vehicleHitCooldown = 2.5f;
                v.currentSpeed = 0.0f;
                v.braking = true;
                audio.PlayImpact();
                audio.PlayCarHorn(static_cast<int>(v.kind));
                audio.PlaySadTrombone();

                ctx.tech.health = std::max(15.0f, ctx.tech.health - 35.0f);
                const float moodFloor = (GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 5) ? 42.0f : 0.0f;
                ctx.tech.mood = std::max(moodFloor, ctx.tech.mood - 18.0f);
                ctx.tech.energy = std::max(5.0f, ctx.tech.energy - 12.0f);
                ctx.tech.chronicStrain = std::min(100.0f, ctx.tech.chronicStrain + 22.0f);
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);

                const double baseCopay = GetDifficultySpec(ctx.profile.difficulty).erCopay;
                const double clampedFee = std::min(ctx.economy.personalMoney, baseCopay);
                ctx.economy.personalMoney = std::max(0.0, ctx.economy.personalMoney - clampedFee);

                ctx.tech.isPerformingTask = false;
                ctx.ui.activeModal = ActiveModal::NONE;

                static constexpr const char* kErQuips[4] = {
                    "ER Discharge: Acute Jaywalking + 400mg Caffeine Toxicity. Crosswalks exist!",
                    "Diagnosis: Tried to outrun a sedan on 4% battery. Prescribing 1x Common Sense.",
                    "Exam Bed #1 again! I'm putting your name on a brass plaque at this point.",
                    "Bumper vs. SysAdmin: Bumper won. Watch traffic & clear your Strain before sprinting!"
                };
                const char* quip = kErQuips[static_cast<size_t>(static_cast<int>(ctx.simTime * 7.0) % 4)];
                BeginSceneTransition(
                    ctx,
                    SceneId::INTERIOR_CLINIC,
                    {8.5f, 4.8f},
                    FacingDir::SOUTH,
                    true,
                    static_cast<float>(clampedFee),
                    clampedFee > 0.5
                        ? fmt::format("{} (ER Co-Pay: -${:.0f} Pers)", quip, clampedFee)
                        : fmt::format("{} (Emergency Aid waived - $0 Pers)", quip)
                );
                continue;
            }
        }
    }

    UpdatePedestrians(ctx, audio, dt);
    UpdateAmbientCrittersAndFx(ctx, dt);
}

} // namespace yit
