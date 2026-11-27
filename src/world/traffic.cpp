#include "world.hpp"
#include "math_utils.hpp"
#include "sim.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace yit {

namespace {

constexpr float WORLD_W_PX = 96.0f * TextureStyleSpec::TILE_SIZE;
constexpr float WORLD_H_PX = 64.0f * TextureStyleSpec::TILE_SIZE;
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

const std::array<std::array<sf::Vector2f, 4>, 8> kPedLoops = {{
    // Loop 0: NW Tech & Hardware Campus Perimeter
    {{ {9.0f, 8.6f}, {42.5f, 8.6f}, {42.5f, 28.5f}, {9.0f, 28.5f} }},
    // Loop 1: NE Maplewood Residential Perimeter
    {{ {49.0f, 8.6f}, {86.8f, 8.6f}, {86.8f, 28.5f}, {49.0f, 28.5f} }},
    // Loop 2: SE Fountain Park & Hospital Perimeter
    {{ {49.0f, 35.5f}, {86.8f, 35.5f}, {86.8f, 56.5f}, {49.0f, 56.5f} }},
    // Loop 3: SW ByteMart, Cafe & Transit Perimeter
    {{ {9.0f, 35.5f}, {42.5f, 35.5f}, {42.5f, 56.5f}, {9.0f, 56.5f} }},
    // Loop 4: Central Avenue Crosswalk Plaza
    {{ {42.5f, 28.5f}, {49.0f, 28.5f}, {49.0f, 35.5f}, {42.5f, 35.5f} }},
    // Loop 5: SE Grand Fountain & Koi Pond Promenade
    {{ {50.8f, 45.6f}, {64.2f, 45.6f}, {64.2f, 55.6f}, {50.8f, 55.6f} }},
    // Loop 6: SW Cafe Patio & Market Stroll
    {{ {10.5f, 45.4f}, {39.5f, 45.4f}, {39.5f, 46.6f}, {10.5f, 46.6f} }},
    // Loop 7: NE Maplewood Community Garden Walk
    {{ {51.0f, 20.6f}, {83.5f, 20.6f}, {83.5f, 27.6f}, {51.0f, 27.6f} }}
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

void UpdatePedestrians(WorldState& world, const AudioBank& /*audio*/, float dt) {
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
    const bool raining = (world.weather == WorldState::WeatherKind::RAIN ||
                          world.weather == WorldState::WeatherKind::GRID_STORM);

    for (auto& ped : world.pedestrians) {
        if (ped.emoteTimer > 0.0f) {
            ped.emoteTimer = std::max(0.0f, ped.emoteTimer - dt);
            if (ped.emoteTimer <= 0.0f) ped.emoteKind = 0;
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
            // Peaceful golden koi gliding inside the SE Park Pond (tiles x=54..61, y=51.0..53.5)
            const float pondCx = (57.6f + 2.4f * std::sin(c.animTimer * 0.42f + phase)) * T;
            const float pondCy = (52.2f + 0.95f * std::sin(c.animTimer * 0.78f + phase * 1.6f)) * T;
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

    // Gentle chimney smoke wisps above Home (54.2, 11.4) and Artisan Cafe (28.6, 38.4)
    w.chimneyEmitTimer += dt;
    if (w.chimneyEmitTimer >= 0.85f) {
        w.chimneyEmitTimer = 0.0f;
        const auto kindA = ((static_cast<int>(ctx.simTime * 2.0) % 2) == 0)
                         ? WorldState::ParticleKind::SMOKE_A
                         : WorldState::ParticleKind::SMOKE_B;
        SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY, {54.2f * T, 11.3f * T}, kindA, 1);
        SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY, {28.6f * T, 38.3f * T}, kindA, 1);
    }

    // Drifting spring blossom petals across Maplewood Orchard & Central Fountain Park
    if (!raining) {
        w.petalEmitTimer += dt;
        if (w.petalEmitTimer >= 1.15f) {
            w.petalEmitTimer = 0.0f;
            const float r = std::sin(static_cast<float>(ctx.simTime) * 3.7f);
            SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY,
                                   {(64.0f + r * 9.0f) * T, 23.5f * T},
                                   WorldState::ParticleKind::PETAL, 1);
            SpawnFloatingParticles(w, SceneId::EXTERIOR_CITY,
                                   {(57.5f - r * 7.0f) * T, 44.0f * T},
                                   WorldState::ParticleKind::PETAL, 1);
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
        v.pos = {tileX * TextureStyleSpec::TILE_SIZE, tileY * TextureStyleSpec::TILE_SIZE};
        v.targetSpeed = speed;
        v.currentSpeed = speed;
        v.vel = DirUnit(dir) * speed;
        world.vehicles.push_back(v);
    };

    // Primary East-West Avenue (rows 30..33: WB=30.85, EB=32.85)
    spawnCar(VehicleKind::SEDAN,        FacingDir::WEST, 24.0f, 30.85f, 148.0f);
    spawnCar(VehicleKind::DELIVERY_VAN, FacingDir::WEST, 62.0f, 30.85f, 128.0f);
    spawnCar(VehicleKind::TAXI,         FacingDir::WEST, 84.0f, 30.85f, 152.0f);
    spawnCar(VehicleKind::CITY_BUS,     FacingDir::EAST, 16.0f, 32.85f, 118.0f);
    spawnCar(VehicleKind::POLICE_CAR,   FacingDir::EAST, 56.0f, 32.85f, 164.0f);

    // North & South Perimeter Streets (rows 4..7 and 58..61)
    spawnCar(VehicleKind::AMBULANCE,    FacingDir::WEST, 72.0f,  4.85f, 166.0f);
    spawnCar(VehicleKind::SEDAN,        FacingDir::EAST, 30.0f,  6.85f, 144.0f);
    spawnCar(VehicleKind::TAXI,         FacingDir::WEST, 52.0f, 58.85f, 148.0f);
    spawnCar(VehicleKind::DELIVERY_VAN, FacingDir::EAST, 22.0f, 60.85f, 126.0f);

    // Primary North-South Boulevard (cols 44..47: SB=44.85, NB=46.85)
    spawnCar(VehicleKind::DELIVERY_VAN, FacingDir::SOUTH, 44.85f, 14.0f, 126.0f);
    spawnCar(VehicleKind::SEDAN,        FacingDir::SOUTH, 44.85f, 44.0f, 142.0f);
    spawnCar(VehicleKind::AMBULANCE,    FacingDir::NORTH, 46.85f, 18.0f, 162.0f);
    spawnCar(VehicleKind::TAXI,         FacingDir::NORTH, 46.85f, 50.0f, 148.0f);

    // West & East Perimeter Collector Streets (cols 4..7 and 88..91)
    spawnCar(VehicleKind::POLICE_CAR,   FacingDir::SOUTH,  4.85f, 22.0f, 156.0f);
    spawnCar(VehicleKind::CITY_BUS,     FacingDir::NORTH, 90.85f, 42.0f, 118.0f);
    spawnCar(VehicleKind::SEDAN,        FacingDir::SOUTH, 88.85f, 16.0f, 140.0f);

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
    // Sparrows around SE Grand Fountain, SW Cafe Patio, NE Orchard
    addCritter(WorldState::CritterKind::SPARROW, 54.0f, 48.0f, 0.2f);
    addCritter(WorldState::CritterKind::SPARROW, 61.0f, 48.2f, 1.1f);
    addCritter(WorldState::CritterKind::SPARROW, 57.5f, 44.5f, 2.4f);
    addCritter(WorldState::CritterKind::SPARROW, 52.0f, 43.0f, 3.0f);
    addCritter(WorldState::CritterKind::SPARROW, 25.0f, 45.2f, 0.7f);
    addCritter(WorldState::CritterKind::SPARROW, 34.0f, 45.0f, 1.9f);
    addCritter(WorldState::CritterKind::SPARROW, 60.0f, 24.5f, 2.8f);
    addCritter(WorldState::CritterKind::SPARROW, 73.0f, 24.5f, 3.6f);
    // Butterflies over Maplewood Community Orchard & SE Park planters
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 58.0f, 23.5f, 0.4f);
    addCritter(WorldState::CritterKind::BUTTERFLY_BLUE,    66.5f, 25.0f, 1.5f);
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 76.0f, 24.0f, 2.2f);
    addCritter(WorldState::CritterKind::BUTTERFLY_BLUE,    54.5f, 49.0f, 0.9f);
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 62.5f, 50.5f, 1.8f);
    addCritter(WorldState::CritterKind::BUTTERFLY_BLUE,    51.5f, 41.5f, 2.9f);
    addCritter(WorldState::CritterKind::BUTTERFLY_MONARCH, 64.5f, 41.5f, 3.7f);
    // Golden Koi swimming in the SE Park Pond (tiles x=53..62, y=50..54)
    addCritter(WorldState::CritterKind::KOI_FISH, 56.0f, 52.0f, 0.0f);
    addCritter(WorldState::CritterKind::KOI_FISH, 58.5f, 52.4f, 2.1f);
    addCritter(WorldState::CritterKind::KOI_FISH, 60.0f, 51.8f, 4.2f);
}

void UpdateTraffic(GameContext& ctx, const AudioBank& audio, float dt) {
    if (ctx.world.vehicleHitCooldown > 0.0f) {
        ctx.world.vehicleHitCooldown = std::max(0.0f, ctx.world.vehicleHitCooldown - dt);
    }

    ctx.world.crosswalkYieldActive.fill(false);
    ctx.world.secondaryCrosswalkYieldActive.assign(ctx.world.secondaryCrosswalks.size(), false);

    const sf::FloatRect playerFoot = GetPlayerFootBox(ctx.tech.pos);
    const bool playerOutdoors = (ctx.appScreen == AppScreen::PLAYING && ctx.world.activeScene == SceneId::EXTERIOR_CITY);

    const int hRoads[] = {4, 30, 58};
    const int vRoads[] = {4, 44, 88};
    const int totalCrosswalks = GetCrosswalkCount(ctx.world);

    auto checkCrosswalkNeedsYield = [&](int cwIdx) -> bool {
        const sf::FloatRect cw = GetCrosswalkRect(ctx.world, cwIdx);
        if (cw.size.x <= 0.0f || cw.size.y <= 0.0f) return false;
        const sf::FloatRect cwDetect{{cw.position.x - 12.0f, cw.position.y - 12.0f},
                                     {cw.size.x + 24.0f, cw.size.y + 24.0f}};
        if (playerOutdoors && math::RectIntersects(playerFoot, cwDetect)) return true;
        for (const auto& ped : ctx.world.pedestrians) {
            if ((ped.isCrossing && ped.activeCrosswalkIdx == cwIdx) ||
                math::RectIntersects(ped.GetFootCollider(), cwDetect)) {
                return true;
            }
        }
        return false;
    };

    for (size_t i = 0; i < ctx.world.vehicles.size(); ++i) {
        VehicleEntity& v = ctx.world.vehicles[i];
        v.sirenTimer += dt;
        v.yieldCooldown = std::max(0.0f, v.yieldCooldown - dt);
        v.braking = false;
        v.yieldingCrosswalk = false;

        const sf::FloatRect myBox = v.GetCollider();
        const sf::FloatRect lookAhead = MakeAheadSensor(v, 76.0f);
        const sf::FloatRect closeLead = MakeAheadSensor(v, 58.0f);
        bool mustStop = false;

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

        bool insideAnyIntersection = false;
        for (int vc : vRoads) {
            for (int hr : hRoads) {
                const sf::FloatRect ib{{static_cast<float>(vc * 32), static_cast<float>(hr * 32)},
                                       {128.0f, 128.0f}};
                if (math::RectIntersects(myBox, ib)) {
                    insideAnyIntersection = true;
                    break;
                }
            }
            if (insideAnyIntersection) break;
        }

        // 2. Asymmetric Crosswalk Yielding with 4.0s Safety Timeout (zero deadlock)
        if (!mustStop && !insideAnyIntersection && v.yieldCooldown <= 0.0f) {
            for (int c = 0; c < totalCrosswalks; ++c) {
                const sf::FloatRect cw = GetCrosswalkRect(ctx.world, c);
                if (!math::RectIntersects(lookAhead, cw)) continue;
                if (math::RectIntersects(myBox, cw)) continue; // Already on crosswalk: finish clearing it
                if (checkCrosswalkNeedsYield(c)) {
                    if (v.yieldTimer < 4.0f) {
                        mustStop = true;
                        v.yieldingCrosswalk = true;
                        v.yieldTimer += dt;
                        SetCrosswalkYieldActive(ctx.world, c, true);
                    } else {
                        v.yieldTimer = 0.0f;
                        v.yieldCooldown = 2.6f;
                    }
                    break;
                }
            }
        }
        if (!v.yieldingCrosswalk && v.yieldTimer > 0.0f) {
            v.yieldTimer = 0.0f;
        }

        // 3. Right-of-way across all 9 street intersections
        if (!mustStop && !insideAnyIntersection) {
            for (int vc : vRoads) {
                for (int hr : hRoads) {
                    const sf::FloatRect ib{{static_cast<float>(vc * 32), static_cast<float>(hr * 32)},
                                           {128.0f, 128.0f}};
                    if (!math::RectIntersects(lookAhead, ib)) continue;
                    const sf::FloatRect expanded{{ib.position.x - 16.0f, ib.position.y - 16.0f},
                                                 {ib.size.x + 32.0f, ib.size.y + 32.0f}};
                    for (size_t j = 0; j < ctx.world.vehicles.size(); ++j) {
                        if (i == j) continue;
                        const VehicleEntity& other = ctx.world.vehicles[j];
                        if (SameAxis(v.dir, other.dir)) continue;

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
                    if (mustStop) break;
                }
                if (mustStop) break;
            }
        }

        v.braking = mustStop;
        const float desired = mustStop ? 0.0f : v.targetSpeed;
        const float accel = mustStop ? 440.0f : 210.0f;
        if (v.currentSpeed < desired) {
            v.currentSpeed = std::min(desired, v.currentSpeed + accel * dt);
        } else if (v.currentSpeed > desired) {
            v.currentSpeed = std::max(desired, v.currentSpeed - accel * dt);
        }

        const sf::Vector2f u = DirUnit(v.dir);
        v.vel = u * v.currentSpeed;
        v.pos += v.vel * dt;

        if (v.dir == FacingDir::EAST && v.pos.x > WORLD_W_PX + PORTAL_MARGIN) v.pos.x = -PORTAL_MARGIN;
        if (v.dir == FacingDir::WEST && v.pos.x < -PORTAL_MARGIN)             v.pos.x = WORLD_W_PX + PORTAL_MARGIN;
        if (v.dir == FacingDir::SOUTH && v.pos.y > WORLD_H_PX + PORTAL_MARGIN) v.pos.y = -PORTAL_MARGIN;
        if (v.dir == FacingDir::NORTH && v.pos.y < -PORTAL_MARGIN)             v.pos.y = WORLD_H_PX + PORTAL_MARGIN;

        // Player vs Active Moving Vehicle collision event -> Emergency Clinic Exam Bed Warp ($35 PERS co-pay)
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

                ctx.tech.health = std::max(15.0f, ctx.tech.health - 35.0f);
                ctx.tech.mood = std::max(0.0f, ctx.tech.mood - 18.0f);
                ctx.tech.energy = std::max(5.0f, ctx.tech.energy - 12.0f);
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);

                const double baseCopay = GetDifficultySpec(ctx.profile.difficulty).erCopay;
                const double clampedFee = std::min(ctx.economy.personalMoney, baseCopay);
                ctx.economy.personalMoney = std::max(0.0, ctx.economy.personalMoney - clampedFee);

                ctx.tech.isPerformingTask = false;
                ctx.ui.activeModal = ActiveModal::NONE;

                BeginSceneTransition(
                    ctx,
                    SceneId::INTERIOR_CLINIC,
                    {8.5f, 4.8f},
                    FacingDir::SOUTH,
                    true,
                    static_cast<float>(clampedFee),
                    clampedFee > 0.5
                        ? fmt::format("Traffic collision! Dr. Vance treated you on Exam Bed #1 (ER Co-Pay: -${:.0f} Pers).", clampedFee)
                        : "Traffic collision! Dr. Vance treated you on Exam Bed #1 (Emergency Aid waived - $0 Personal)."
                );
                break;
            }
        }
    }

    UpdatePedestrians(ctx.world, audio, dt);
    UpdateAmbientCrittersAndFx(ctx, dt);
}

} // namespace yit
