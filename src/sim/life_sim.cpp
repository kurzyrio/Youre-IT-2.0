#include "sim.hpp"
#include "math_utils.hpp"
#include "progression.hpp"
#include "world.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <cmath>

namespace yit {

namespace {

bool SpendPersonal(GameContext& ctx, double cost, const AudioBank& audio) {
    if (ctx.economy.personalMoney + 0.001 < cost) {
        ctx.ui.toastText = fmt::format("Need ${:.0f} Personal Money! Earn wages or complete contracts.", cost);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        audio.PlayAlert();
        return false;
    }
    ctx.economy.personalMoney -= cost;
    audio.PlayCoin();
    return true;
}

void PushFamilyMsg(EconomyState& econ, const std::string& sender, const std::string& text, bool positive) {
    econ.messages.push_back({sender, text, positive});
    if (econ.messages.size() > 8) {
        econ.messages.erase(econ.messages.begin());
    }
    econ.unreadPhoneAlert = true;
}

} // namespace

void RecomputeMoodAndModifiers(TechnicianState& tech, const EconomyState& econ, int characterId) {
    (void)econ;
    if (tech.mood >= 70.0f) {
        tech.moodBracket = MoodBracket::HAPPY;
        tech.walkSpeedMult = 1.20f;
        tech.workSpeedMult = 1.30f;
        tech.repairFumbleChance = 0.0f;
        tech.canManualOverclock = true;
    } else if (tech.mood >= 35.0f) {
        tech.moodBracket = MoodBracket::NEUTRAL;
        tech.walkSpeedMult = 1.00f;
        tech.workSpeedMult = 1.00f;
        tech.repairFumbleChance = 0.05f;
        tech.canManualOverclock = true;
    } else {
        tech.moodBracket = MoodBracket::SAD_BURNOUT;
        tech.walkSpeedMult = 0.85f;
        tech.workSpeedMult = 0.70f;
        tech.repairFumbleChance = 0.20f;
        tech.canManualOverclock = false;
    }

    // Apply selected Technician archetype flavor perks
    const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(characterId, 0, 5))];
    tech.walkSpeedMult *= arch.walkMult;
    tech.workSpeedMult *= arch.workMult;

    // Apply purchased personal gear multipliers
    tech.walkSpeedMult *= (1.0f + 0.15f * static_cast<float>(tech.gear.runningShoesLv));
    tech.workSpeedMult *= (1.0f + 0.25f * static_cast<float>(tech.gear.electricDriverLv));
    if (tech.coffeeBoostTimer > 0.0f) {
        tech.walkSpeedMult *= 1.15f;
        tech.workSpeedMult *= 1.15f;
    }
}

void RecordPlayerAction(GameContext& ctx, float perfPoints) {
    ctx.economy.shiftActionCount += 1;
    ctx.economy.shiftPerformanceScore = std::clamp(ctx.economy.shiftPerformanceScore + perfPoints, 0.0f, 100.0f);
}

char ComputeShiftGrade(int actionCount, float perfScore) {
    if (actionCount <= 0) return 'F';
    if (perfScore >= 85.0f) return 'S';
    if (perfScore >= 65.0f) return 'A';
    if (perfScore >= 40.0f) return 'B';
    if (perfScore >= 20.0f) return 'C';
    return 'D';
}

double GetShiftGradeMultiplier(char grade) {
    switch (grade) {
        case 'S': return 1.45;
        case 'A': return 1.20;
        case 'B': return 0.95;
        case 'C': return 0.65;
        case 'D': return 0.35;
        default:  return 0.0;
    }
}

void ApplyCharacterStartingPerk(GameContext& ctx) {
    const auto& diff = GetDifficultySpec(ctx.profile.difficulty);
    const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))];
    ctx.economy.companyMoney = diff.startCompany;
    ctx.economy.personalMoney = diff.startPersonal + arch.bonusStartPersonal;
    ctx.economy.rentDueAmount = diff.rentAmount;
    ctx.economy.rentTimerSec = diff.rentPeriodSec;
    ctx.economy.shiftRevenueAccum = 0.0;
    ctx.economy.shiftActionCount = 0;
    ctx.economy.shiftPerformanceScore = 0.0f;
    ctx.economy.lastShiftGrade = '-';
    ctx.economy.lastShiftPayout = 0.0;
    ctx.server.hackerBreachActive = false;
    ctx.server.hackerCooldownTimer = (ctx.profile.difficulty == DifficultyLevel::JUNIOR)
                                     ? 160.0f
                                     : (ctx.profile.difficulty == DifficultyLevel::SENIOR ? 80.0f : 115.0f);
    InitProgression(ctx.progression);

    ctx.economy.messages.clear();
    PushFamilyMsg(ctx.economy, "Maya",
                  fmt::format("Good luck on day one at {}, {}! [{}] Call home [M] anytime.",
                              ctx.profile.datacenterName, ctx.profile.playerName, diff.badge),
                  true);
    ctx.economy.unreadPhoneAlert = false;
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
}

void InitLifeSim(TechnicianState& tech, EconomyState& econ) {
    tech = TechnicianState{};
    tech.pos = {19.5f * TextureStyleSpec::TILE_SIZE, 22.4f * TextureStyleSpec::TILE_SIZE};
    tech.facing = FacingDir::NORTH;

    econ = EconomyState{};
    econ.messages.clear();
    PushFamilyMsg(econ, "Maya", "Have a great first shift at the Datacenter! Call home [M] anytime.", true);
    econ.unreadPhoneAlert = false;

    RecomputeMoodAndModifiers(tech, econ, 0);
}

void UpdateAtmosphereAndWeather(GameContext& ctx, const AudioBank& audio, float dt) {
    WorldState& w = ctx.world;

    // Smooth 4.5-minute full Day/Night clock (270s) synchronized with shader lighting
    w.timeOfDay01 = std::fmod(w.timeOfDay01 + dt / 270.0f, 1.0f);
    if (w.timeOfDay01 < 0.0f) w.timeOfDay01 += 1.0f;

    w.weatherTimer -= dt;
    if (w.weatherTimer <= 0.0f) {
        // Organic weather cycle weighted toward Clear & cozy Rain, occasional Heatwave / rare Grid Storm
        const int roll = static_cast<int>(ctx.simTime * 13.0 + ctx.economy.dayNumber * 7) % 10;
        if (w.weather != WorldState::WeatherKind::CLEAR) {
            w.weather = WorldState::WeatherKind::CLEAR;
            w.weatherTimer = 130.0f;
        } else if (roll < 4) {
            w.weather = WorldState::WeatherKind::RAIN;
            w.weatherTimer = 85.0f;
            ctx.ui.toastText = "City Rain Shower: Outdoor ambient cooled -4C (umbrellas out!).";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
            ctx.ui.toastTimer = 3.2f;
        } else if (roll < 7) {
            w.weather = WorldState::WeatherKind::HEATWAVE;
            w.weatherTimer = 75.0f;
            ctx.ui.toastText = "Afternoon Heatwave (+5C ambient): Watch Datacenter thermal headroom!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_HEAT;
            ctx.ui.toastTimer = 3.4f;
        } else if (roll == 8) {
            w.weather = WorldState::WeatherKind::GRID_STORM;
            w.weatherTimer = 55.0f;
            ctx.ui.toastText = "City Grid Storm! Lightning surges active - watch PSU breaker load!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 3.6f;
            audio.PlayAlert();
        } else {
            w.weather = WorldState::WeatherKind::CLEAR;
            w.weatherTimer = 110.0f;
        }
    }

    const float targetRain = (w.weather == WorldState::WeatherKind::RAIN || w.weather == WorldState::WeatherKind::GRID_STORM)
                           ? 1.0f : 0.0f;
    const float targetHeat = (w.weather == WorldState::WeatherKind::HEATWAVE) ? 1.0f : 0.0f;
    w.weatherRainBlend = math::Lerp(w.weatherRainBlend, targetRain, std::min(1.0f, dt * 1.4f));
    w.weatherHeatBlend = math::Lerp(w.weatherHeatBlend, targetHeat, std::min(1.0f, dt * 1.4f));

    if (w.lightningFlash > 0.0f) {
        w.lightningFlash = std::max(0.0f, w.lightningFlash - dt * 2.4f);
    } else if (w.weather == WorldState::WeatherKind::GRID_STORM) {
        if (std::fmod(ctx.simTime * 1.37, 11.0) < dt * 1.4f) {
            w.lightningFlash = 0.95f;
        }
    }
}

void UpdateLifeSim(GameContext& ctx, const AudioBank& audio, float dt) {
    TechnicianState& tech = ctx.tech;
    EconomyState& econ = ctx.economy;

    if (tech.coffeeBoostTimer > 0.0f) {
        tech.coffeeBoostTimer = std::max(0.0f, tech.coffeeBoostTimer - dt);
    }
    if (tech.opsStreakTimer > 0.0f) {
        tech.opsStreakTimer = std::max(0.0f, tech.opsStreakTimer - dt);
        if (tech.opsStreakTimer <= 0.0f) tech.opsStreakCount = 0;
    }
    ctx.world.catHappyTimer = std::max(0.0f, ctx.world.catHappyTimer - dt);
    ctx.world.catPetCooldown = std::max(0.0f, ctx.world.catPetCooldown - dt);
    ctx.world.fountainCooldown = std::max(0.0f, ctx.world.fountainCooldown - dt);

    UpdateAtmosphereAndWeather(ctx, audio, dt);

    // UI timers
    if (ctx.ui.toastTimer > 0.0f) {
        ctx.ui.toastTimer = std::max(0.0f, ctx.ui.toastTimer - dt);
    }
    if (ctx.ui.dialogueTimer > 0.0f) {
        ctx.ui.dialogueTimer = std::max(0.0f, ctx.ui.dialogueTimer - dt);
    }
    if (ctx.world.cameraShake > 0.0f) {
        ctx.world.cameraShake = std::max(0.0f, ctx.world.cameraShake - dt * 28.0f);
    }

    // Animate indoor NPCs gently (including cozy home family breathing / living-room stroll)
    for (auto& npc : ctx.world.npcs) {
        if (npc.role == NpcRole::FAMILY_PARTNER && npc.homePos.x > 1.0f) {
            const float cycle = static_cast<float>(ctx.simTime) * 0.72f + npc.phaseOffset;
            const float s = std::sin(cycle);
            const float ds = std::cos(cycle);
            npc.pos = {
                npc.homePos.x + 14.0f * s,
                npc.homePos.y + 1.5f * std::sin(cycle * 2.0f)
            };
            if (std::abs(ds) > 0.28f) {
                npc.facing = (ds >= 0.0f) ? FacingDir::EAST : FacingDir::WEST;
                npc.animTimer += dt * 5.2f;
                npc.animFrame = static_cast<int>(npc.animTimer) % 4;
            } else {
                npc.facing = FacingDir::SOUTH;
                npc.animTimer += dt * 1.8f;
                npc.animFrame = static_cast<int>(npc.animTimer) % 2;
            }
        } else if (npc.role == NpcRole::SERVER_CAT) {
            const float catRate = (ctx.world.catHappyTimer > 0.0f) ? 8.0f : 3.2f;
            npc.animTimer += dt * catRate;
            npc.animFrame = static_cast<int>(npc.animTimer) % 4;
        } else {
            npc.animTimer += dt * 2.2f;
            npc.animFrame = static_cast<int>(npc.animTimer) % 2;
        }
    }

    // Update textured floating world particles (hearts, sparkles, coins, dust, smoke, petals)
    for (size_t pi = 0; pi < ctx.world.particles.size();) {
        auto& pt = ctx.world.particles[pi];
        pt.pos += pt.vel * dt;
        if (pt.kind == WorldState::ParticleKind::SMOKE_A || pt.kind == WorldState::ParticleKind::SMOKE_B) {
            pt.vel.x = 7.0f + 4.0f * std::sin(static_cast<float>(ctx.simTime) * 1.4f + pt.pos.y * 0.05f);
            pt.vel.y = -14.0f;
        } else if (pt.kind == WorldState::ParticleKind::PETAL) {
            pt.vel.x = 12.0f + 8.0f * std::sin(static_cast<float>(ctx.simTime) * 2.6f + pt.pos.x * 0.04f);
            pt.vel.y = 9.0f;
        } else if (pt.kind == WorldState::ParticleKind::DUST_A || pt.kind == WorldState::ParticleKind::DUST_B) {
            pt.vel *= std::exp(-4.5f * dt);
        } else {
            pt.vel.y -= 10.0f * dt;
        }
        pt.life -= dt;
        if (pt.life <= 0.0f) {
            ctx.world.particles.erase(ctx.world.particles.begin() + static_cast<ptrdiff_t>(pi));
        } else {
            ++pi;
        }
    }

    // Update floating world text popups (+$34 PERS, x3 STREAK!, etc.)
    for (size_t ti = 0; ti < ctx.world.textPopups.size();) {
        auto& pop = ctx.world.textPopups[ti];
        pop.pos += pop.vel * dt;
        pop.vel.y *= std::exp(-1.5f * dt);
        pop.life -= dt;
        if (pop.life <= 0.0f) {
            ctx.world.textPopups.erase(ctx.world.textPopups.begin() + static_cast<ptrdiff_t>(ti));
        } else {
            ++ti;
        }
    }

    // Fair survival needs drain scaled cleanly by difficulty & archetype
    const auto& diff = GetDifficultySpec(ctx.profile.difficulty);
    const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))];
    econ.bossPepCooldown = std::max(0.0f, econ.bossPepCooldown - dt);
    const float moveDrain = (tech.isMoving ? 0.34f : 0.14f) * arch.energyDrainMult * diff.needsDrainMult;
    tech.hunger = std::max(0.0f, tech.hunger - 0.18f * diff.needsDrainMult * dt);
    tech.energy = std::max(0.0f, tech.energy - moveDrain * dt);

    // Server noise stress when working inside loud datacenter without ANC headphones
    if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER && !ctx.server.breakerTripped) {
        const float noiseIn = ctx.tech.gear.ancHeadphones
                              ? 0.0f
                              : (0.45f * ctx.server.fanRpmRatio + static_cast<float>(ctx.server.coolingFansInstalled) * 0.08f)
                                * arch.fanStressMult * diff.needsDrainMult;
        tech.stressNoise = std::min(100.0f, tech.stressNoise + noiseIn * dt);
    } else {
        const float recoverRate = (ctx.world.activeScene == SceneId::INTERIOR_HOME) ? 2.6f : 1.1f;
        tech.stressNoise = std::max(0.0f, tech.stressNoise - recoverRate * dt);
    }

    // Ergonomic chair restores slight energy & mood while inside Datacenter NOC or resting
    if (ctx.tech.gear.ergonomicChair && ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) {
        tech.energy = std::min(100.0f, tech.energy + 0.18f * dt);
    }

    // Gentle passive mood pull based on needs, family happiness & noise stress
    float moodDelta = 0.0f;
    if (tech.hunger < 25.0f) moodDelta -= 0.75f;
    if (tech.energy < 20.0f) moodDelta -= 0.75f;
    if (tech.stressNoise > 65.0f) moodDelta -= 0.65f;
    if (econ.rentOverdue) moodDelta -= 0.55f;
    if (econ.familyHappiness > 75.0f && tech.hunger > 55.0f && tech.stressNoise < 40.0f) {
        moodDelta += 0.32f;
    }
    if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
        moodDelta += 0.45f;
    }
    tech.mood = std::clamp(tech.mood + moodDelta * dt, 0.0f, 100.0f);
    RecomputeMoodAndModifiers(tech, econ, ctx.profile.characterId);

    // Performance-Driven Shift Payroll (90s shift): STRICT "No Actions = $0 Personal Pay!"
    econ.shiftTimer += dt;
    if (econ.shiftTimer >= econ.shiftPeriodSec) {
        econ.shiftTimer -= econ.shiftPeriodSec;
        const char grade = ComputeShiftGrade(econ.shiftActionCount, econ.shiftPerformanceScore);
        econ.lastShiftGrade = grade;
        if (econ.shiftActionCount <= 0) {
            econ.lastShiftPayout = 0.0;
            econ.shiftRevenueAccum = 0.0;
            econ.shiftPerformanceScore = 0.0f;
            ctx.ui.toastText = "IDLE SHIFT (Grade F -> $0 Pers): Upgrade racks, clean fans, or defend breaches to earn pay!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
            ctx.ui.toastTimer = 4.2f;
            audio.PlayAlert();
        } else {
            const double gradeMult = GetShiftGradeMultiplier(grade);
            const double retainer = diff.shiftRetainerPersonal;
            const double rawShare = std::round(econ.shiftRevenueAccum * static_cast<double>(econ.salaryRateFraction));
            const double corpShare = std::min(std::max(0.0, ctx.economy.companyMoney - 60.0), rawShare);
            ctx.economy.companyMoney = std::max(0.0, ctx.economy.companyMoney - corpShare);
            const double totalPay = std::round((retainer + corpShare) * gradeMult);
            ctx.economy.personalMoney += totalPay;
            econ.lastShiftPayout = totalPay;
            econ.shiftRevenueAccum = 0.0;
            econ.shiftActionCount = 0;
            econ.shiftPerformanceScore = 0.0f;
            ctx.ui.toastText = fmt::format("Shift Pay [Grade {} - {:.0f}%]: +${:.0f} Pers Wages!",
                                           grade, gradeMult * 100.0, totalPay);
            ctx.ui.toastColor = (grade == 'S' || grade == 'A')
                                ? TextureStyleSpec::SCHEM_GREEN
                                : TextureStyleSpec::UI_AMBER_BTN;
            ctx.ui.toastTimer = 3.8f;
            audio.PlayCoin();
        }
    }

    // Home / Family Rent cycle scaled cleanly by difficulty
    econ.rentTimerSec -= dt;
    if (econ.rentTimerSec <= 0.0f) {
        if (!econ.rentOverdue) {
            econ.rentOverdue = true;
            econ.familyHappiness = std::max(0.0f, econ.familyHappiness - 8.0f);
            PushFamilyMsg(econ, "Maya",
                          fmt::format("Rent & Utilities (${:.0f} Pers) are due! Open Family Panel [M].", econ.rentDueAmount),
                          false);
            audio.PlayAlert();
        }
        econ.rentTimerSec = diff.rentPeriodSec;
    }
}

bool BuyFoodOrDrink(GameContext& ctx, int itemId, const AudioBank& audio) {
    if (itemId == 0) {
        if (!SpendPersonal(ctx, 8.0, audio)) return false;
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 22.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 7.0f);
        ctx.tech.coffeeBoostTimer = 35.0f;
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Iced Espresso ($8 Pers): +22 Energy, +7 Mood, 35s Speed Boost!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.6f;
        return true;
    }
    if (itemId == 1) {
        if (!SpendPersonal(ctx, 14.0, audio)) return false;
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 48.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 18.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Hot Diner Bento ($14 Pers): +48 Hunger, +18 Energy, +12 Mood!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
        return true;
    }
    if (itemId == 2) {
        if (!SpendPersonal(ctx, 22.0, audio)) return false;
        ctx.economy.groceriesStock += 2;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 10.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
        PushFamilyMsg(ctx.economy, "Maya", "Thanks for stocking the fridge with fresh groceries!", true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Family Groceries ($22 Pers): +2 Pantry Stock & +10 Family Happiness!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        return true;
    }
    if (itemId == 3) {
        if (!SpendPersonal(ctx, 10.0, audio)) return false;
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 32.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 10.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Protein Trail Mix ($10 Pers): +32 Hunger, +10 Energy, +8 Mood!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.6f;
        return true;
    }
    if (itemId == 4) {
        if (!SpendPersonal(ctx, 16.0, audio)) return false;
        ctx.economy.groceriesStock += 1;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 8.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        PushFamilyMsg(ctx.economy, "Maya", "This artisan coffee roast smells amazing at home!", true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Fresh Roast Coffee Tin ($16 Pers): +1 Pantry, +8 Family, +10 Mood!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
        return true;
    }
    return false;
}

bool BuyDinerMeal(GameContext& ctx, int itemId, const AudioBank& audio) {
    struct DinerSpec { double price; float hunger; float energy; float mood; int fam; const char* name; };
    static constexpr DinerSpec kMeals[4] = {
        {14.0, 52.0f, 20.0f, 12.0f,  0, "Hot Diner Bento Plate"},
        {11.0, 40.0f, 14.0f, 10.0f,  0, "Crispy Hash & Omelet"},
        {18.0, 68.0f, 24.0f, 16.0f,  0, "Chef's Teriyaki Bowl"},
        {24.0, 35.0f, 15.0f, 14.0f, 12, "Family Takeout Ramen"}
    };
    if (itemId < 0 || itemId >= 4) return false;
    const DinerSpec& m = kMeals[itemId];
    if (!SpendPersonal(ctx, m.price, audio)) return false;
    ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + m.hunger);
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + m.energy);
    ctx.tech.mood   = std::min(100.0f, ctx.tech.mood + m.mood);
    if (m.fam > 0) {
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + static_cast<float>(m.fam));
        PushFamilyMsg(ctx.economy, "Maya", "Thanks for bringing home warm diner ramen!", true);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    ctx.ui.toastText = fmt::format("{} (${:.0f} Pers): +{:.0f} Hunger, +{:.0f} Energy, +{:.0f} Mood!",
                                   m.name, m.price, m.hunger, m.energy, m.mood);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 2.8f;
    return true;
}

bool BuyEspressoItem(GameContext& ctx, int itemId, const AudioBank& audio) {
    struct CafeSpec { double price; float hunger; float energy; float mood; float stress; float boost; const char* name; };
    static constexpr CafeSpec kCafe[4] = {
        { 7.0,  0.0f, 24.0f,  9.0f,  0.0f, 35.0f, "Double Shot Espresso"},
        { 9.0,  0.0f, 28.0f, 14.0f, 12.0f, 35.0f, "Ceremonial Matcha Latte"},
        { 8.0, 30.0f, 14.0f, 10.0f,  0.0f,  0.0f, "Warm Butter Croissant"},
        {13.0, 34.0f, 34.0f, 16.0f,  8.0f, 45.0f, "Cold Brew & Muffin Combo"}
    };
    if (itemId < 0 || itemId >= 4) return false;
    const CafeSpec& c = kCafe[itemId];
    if (!SpendPersonal(ctx, c.price, audio)) return false;
    ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + c.hunger);
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + c.energy);
    ctx.tech.mood   = std::min(100.0f, ctx.tech.mood + c.mood);
    if (c.stress > 0.0f) {
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - c.stress);
    }
    if (c.boost > 0.0f) {
        ctx.tech.coffeeBoostTimer = std::max(ctx.tech.coffeeBoostTimer, c.boost);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    ctx.ui.toastText = fmt::format("{} (${:.0f} Pers): +{:.0f} Energy, +{:.0f} Mood!",
                                   c.name, c.price, c.energy, c.mood);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 2.8f;
    return true;
}

bool BuyVendingItem(GameContext& ctx, int itemId, const AudioBank& audio) {
    struct VendSpec { double price; float hunger; float energy; float mood; float boost; const char* name; };
    static constexpr VendSpec kSpecs[4] = {
        {4.0, 10.0f, 14.0f,  5.0f,  0.0f, "Sparkling Water"},
        {6.0, 26.0f,  6.0f,  6.0f,  0.0f, "Sea-Salt Chips"},
        {7.0,  0.0f, 32.0f,  8.0f, 30.0f, "VoltCharge Energy"},
        {9.0, 40.0f, 16.0f, 10.0f,  0.0f, "Chilled Bento Pack"}
    };
    if (itemId < 0 || itemId >= 4) return false;
    const VendSpec& sp = kSpecs[itemId];
    if (ctx.economy.personalMoney + 0.001 < sp.price) {
        audio.PlayAlert();
        ctx.ui.vendingLastFailed = true;
        ctx.ui.vendingLastDispensed = fmt::format("Insufficient Personal Funds! Need ${:.0f} Pers for {}.",
                                                  sp.price, sp.name);
        ctx.ui.toastText = ctx.ui.vendingLastDispensed;
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    ctx.economy.personalMoney -= sp.price;
    audio.PlayVending();
    ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + sp.hunger);
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + sp.energy);
    ctx.tech.mood   = std::min(100.0f, ctx.tech.mood + sp.mood);
    if (sp.boost > 0.0f) {
        ctx.tech.coffeeBoostTimer = std::max(ctx.tech.coffeeBoostTimer, sp.boost);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    ctx.ui.vendingLastFailed = false;
    ctx.ui.vendingLastDispensed = fmt::format("Chute Ready: Dispensed {} (-${:.0f} Pers)", sp.name, sp.price);
    ctx.ui.toastText = fmt::format("{} (${:.0f} Pers): +{:.0f} Food, +{:.0f} Energy, +{:.0f} Mood!",
                                   sp.name, sp.price, sp.hunger, sp.energy, sp.mood);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 2.8f;
    return true;
}

bool BuyHardwareCrateDelivery(GameContext& ctx, const AudioBank& audio) {
    const double cratePrice = static_cast<double>(GetEffectiveUpgradeCost(125.0f, ctx.profile.difficulty));
    if (ctx.economy.companyMoney + 0.001 < cratePrice) {
        ctx.ui.toastText = fmt::format("Need ${:.0f} Company Money to dispatch a Server Core Crate!", cratePrice);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        audio.PlayAlert();
        return false;
    }
    ctx.economy.companyMoney -= cratePrice;
    ctx.server.inTransitOrders.push_back({
        PendingUpgradeKind::INSTALL_CRATE,
        std::clamp(ctx.server.selectedClusterIdx, 0, 2),
        "Bulk Server Core Crate",
        3.0f
    });
    RecordPlayerAction(ctx, 10.0f);
    audio.PlayCoin();
    ctx.ui.toastText = fmt::format("Dispatched Core Crate (${:.0f} Corp) -> Arriving at Datacenter Drop Mat in 3s!", cratePrice);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 3.4f;
    return true;
}

bool BuyDustServiceKit(GameContext& ctx, const AudioBank& audio) {
    const double kitPrice = static_cast<double>(GetEffectiveUpgradeCost(40.0f, ctx.profile.difficulty));
    if (ctx.economy.companyMoney + 0.001 < kitPrice) {
        ctx.ui.toastText = fmt::format("Need ${:.0f} Company Money for Pro Air-Blaster Service Kit!", kitPrice);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        audio.PlayAlert();
        return false;
    }
    ctx.economy.companyMoney -= kitPrice;
    ctx.server.dustLevel = std::max(0.0f, ctx.server.dustLevel - 0.70f);
    ctx.server.fiberLoose = false;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 4.0f);
    RecordPlayerAction(ctx, 10.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    audio.PlayCoin();
    ctx.ui.toastText = fmt::format("Remote Maintenance Kit (${:.0f} Corp): Radiator Dust Cleared & Fiber Sealed!", kitPrice);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.0f;
    return true;
}

bool InteractBossBonus(GameContext& ctx, int optionId, const AudioBank& audio) {
    if (optionId == 0) {
        if (ctx.economy.bossGrantStage == 0) {
            ctx.economy.bossGrantStage = 1;
            ctx.economy.companyMoney += 90.0;
            ctx.economy.personalMoney += 45.0;
            audio.PlayCoin();
            ctx.ui.toastText = "CTO Sign-On Grant: +$90 Corp Capital & +$45 Personal Bonus!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 3.2f;
            NotifyBossGrantClaimed(ctx, audio);
            return true;
        }
        if (ctx.economy.bossGrantStage == 1 && ctx.server.totalRequestsIn >= 500.0f) {
            ctx.economy.bossGrantStage = 2;
            ctx.economy.companyMoney += 160.0;
            ctx.economy.personalMoney += 70.0;
            audio.PlayCoin();
            ctx.ui.toastText = "500 REQ Milestone Bonus: +$160 Corp & +$70 Personal!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 3.2f;
            NotifyBossGrantClaimed(ctx, audio);
            return true;
        }
        if (ctx.economy.bossGrantStage == 2 && (ctx.server.clusters[1].unlocked || ctx.server.totalRequestsIn >= 2200.0f)) {
            ctx.economy.bossGrantStage = 3;
            ctx.economy.companyMoney += 300.0;
            ctx.economy.personalMoney += 110.0;
            audio.PlayCoin();
            ctx.ui.toastText = "Scale-Up CTO Award: +$300 Corp & +$110 Personal!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 3.2f;
            NotifyBossGrantClaimed(ctx, audio);
            return true;
        }
        audio.PlayAlert();
        ctx.ui.toastText = "Hit the next request milestone or unlock C2 to claim the next CTO grant!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    if (optionId == 1) {
        if (ctx.economy.bossPepCooldown > 0.0f) {
            audio.PlayAlert();
            ctx.ui.toastText = fmt::format("Mr. Hale is on a board call (Available in {:.0f}s).", ctx.economy.bossPepCooldown);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 2.2f;
            return false;
        }
        ctx.economy.bossPepCooldown = 45.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 16.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 12.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 15.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        audio.PlayCoin();
        ctx.ui.toastText = "CTO Mentorship Chat: +16 Mood, +12 Energy, -15 Noise Stress!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        return true;
    }
    return false;
}

bool BuyPersonalGear(GameContext& ctx, int gearSlot, const AudioBank& audio) {
    auto& g = ctx.tech.gear;
    if (gearSlot == 0) {
        if (g.runningShoesLv >= 2) { audio.PlayAlert(); return false; }
        const double cost = (g.runningShoesLv == 0) ? 35.0 : 75.0;
        if (!SpendPersonal(ctx, cost, audio)) return false;
        g.runningShoesLv += 1;
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = fmt::format("Equipped Speed Sneakers Lv{} (+{}% Walk Speed)!", g.runningShoesLv, g.runningShoesLv * 15);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
        NotifyPersonalGearBought(ctx, audio);
        return true;
    }
    if (gearSlot == 1) {
        if (g.electricDriverLv >= 2) { audio.PlayAlert(); return false; }
        const double cost = (g.electricDriverLv == 0) ? 45.0 : 95.0;
        if (!SpendPersonal(ctx, cost, audio)) return false;
        g.electricDriverLv += 1;
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = fmt::format("Equipped Precision Electric Screwdriver Lv{} (+{}% Work Speed)!",
                                       g.electricDriverLv, g.electricDriverLv * 25);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
        NotifyPersonalGearBought(ctx, audio);
        return true;
    }
    if (gearSlot == 2) {
        if (g.ancHeadphones) { audio.PlayAlert(); return false; }
        if (!SpendPersonal(ctx, 85.0, audio)) return false;
        g.ancHeadphones = true;
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 40.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Equipped ANC Headphones - Datacenter fan noise stress negated!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        NotifyPersonalGearBought(ctx, audio);
        return true;
    }
    if (gearSlot == 3) {
        if (g.ergonomicChair) { audio.PlayAlert(); return false; }
        if (!SpendPersonal(ctx, 120.0, audio)) return false;
        g.ergonomicChair = true;
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Equipped Ergonomic Back Brace - Posture support & passive Energy recovery!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        NotifyPersonalGearBought(ctx, audio);
        return true;
    }
    return false;
}

void SpawnFloatingParticles(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            WorldState::ParticleKind kind, int count) {
    if (world.particles.size() > 140) return;
    for (int i = 0; i < count; ++i) {
        WorldState::FloatingParticle pt;
        pt.scene = scene;
        const float spread = static_cast<float>(i - count / 2) * 8.5f;
        pt.pos = {worldPos.x + spread, worldPos.y - static_cast<float>((i % 2) * 5)};
        if (kind == WorldState::ParticleKind::DUST_A || kind == WorldState::ParticleKind::DUST_B) {
            pt.vel = {spread * 1.1f, -6.0f - static_cast<float>(i % 2) * 4.0f};
            pt.maxLife = 0.42f;
        } else if (kind == WorldState::ParticleKind::SMOKE_A || kind == WorldState::ParticleKind::SMOKE_B) {
            pt.vel = {6.0f, -14.0f};
            pt.maxLife = 2.4f;
        } else if (kind == WorldState::ParticleKind::PETAL) {
            pt.vel = {11.0f, 8.0f};
            pt.maxLife = 3.2f;
        } else {
            pt.vel = {spread * 0.45f, -24.0f - static_cast<float>(i % 3) * 6.0f};
            pt.maxLife = 1.25f + static_cast<float>(i % 2) * 0.25f;
        }
        pt.life = pt.maxLife;
        pt.kind = kind;
        world.particles.push_back(pt);
    }
}

void SpawnFloatingTextPopup(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            const std::string& text, sf::Color color) {
    if (world.textPopups.size() > 24) {
        world.textPopups.erase(world.textPopups.begin());
    }
    WorldState::FloatingTextPopup pop;
    pop.scene = scene;
    pop.pos = worldPos;
    pop.vel = {0.0f, -24.0f};
    pop.text = text;
    pop.color = color;
    pop.maxLife = 1.75f;
    pop.life = pop.maxLife;
    world.textPopups.push_back(pop);
}

void RegisterOpsStreak(GameContext& ctx, sf::Vector2f popupPos, const AudioBank& /*audio*/, double* outTipBonus) {
    ctx.tech.opsStreakCount = std::min(6, ctx.tech.opsStreakCount + 1);
    ctx.tech.opsStreakTimer = 45.0f;
    double bonusFrac = 0.0;
    if (ctx.tech.opsStreakCount == 2) bonusFrac = 0.10;
    else if (ctx.tech.opsStreakCount == 3) bonusFrac = 0.20;
    else if (ctx.tech.opsStreakCount >= 4) bonusFrac = 0.35;
    if (outTipBonus != nullptr) *outTipBonus = bonusFrac;
    if (ctx.tech.opsStreakCount >= 2) {
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, popupPos,
                               fmt::format("x{} FLOW STREAK (+{:.0f}%)!", ctx.tech.opsStreakCount, bonusFrac * 100.0),
                               TextureStyleSpec::SCHEM_AMBER);
    }
}

bool TryUseWishingFountain(GameContext& ctx, const AudioBank& audio) {
    if (ctx.world.fountainCooldown > 0.0f) {
        audio.PlayClick();
        ctx.ui.toastText = fmt::format("The fountain ripples glow softly... Toss again in {:.0f}s!", ctx.world.fountainCooldown);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 2.2f;
        return false;
    }
    if (!SpendPersonal(ctx, 1.0, audio)) return false;
    ctx.world.fountainCooldown = 35.0f;
    audio.PlayWaterSplash();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {58.0f * 32.0f, 47.0f * 32.0f},
                           WorldState::ParticleKind::COIN, 2);
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {58.0f * 32.0f, 46.5f * 32.0f},
                           WorldState::ParticleKind::SPARKLE, 5);

    const int roll = static_cast<int>(ctx.simTime * 19.0 + ctx.economy.dayNumber * 5) % 3;
    if (roll == 0) {
        ctx.server.luckyClockTimer = 75.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                               "LUCKY CLOCK +8% (75s)!", TextureStyleSpec::SCHEM_TAB_CYAN);
        ctx.ui.toastText = "Wishing Fountain ($1 Pers): Lucky Silicon Blessing! +8% Clock Boost for 75s!";
    } else if (roll == 1) {
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 18.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 20.0f);
        ctx.tech.stamina = ctx.tech.maxStamina;
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                               "+18 MOOD & CALM!", TextureStyleSpec::SCHEM_GREEN);
        ctx.ui.toastText = "Wishing Fountain ($1 Pers): Peaceful Breeze! +18 Mood, -20 Stress, Full Stamina!";
    } else {
        ctx.economy.personalMoney += 6.0;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                               "LUCKY FIND +$6 PERS!", TextureStyleSpec::SCHEM_AMBER);
        ctx.ui.toastText = "Wishing Fountain ($1 Pers): Spied a gleaming vintage coin near the bench (+$6 Pers)!";
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 3.4f;
    return true;
}

bool RideMetroBus(GameContext& ctx, int stopIdx, const AudioBank& audio) {
    struct StopSpec { const char* name; sf::Vector2f tilePos; };
    static constexpr StopSpec kStops[4] = {
        {"NW Tech & Hardware Campus",       {19.5f, 22.4f}},
        {"NE Maplewood Family Home",        {56.5f, 20.4f}},
        {"SW ByteMart, Cafe & Bus Hub",     {37.5f, 39.4f}},
        {"SE Grand Fountain Park & Clinic", {65.5f, 48.0f}}
    };
    if (stopIdx < 0 || stopIdx >= 4) return false;
    if (!SpendPersonal(ctx, 3.0, audio)) return false;

    const auto& st = kStops[stopIdx];
    ctx.ui.activeModal = ActiveModal::NONE;
    ctx.tech.stamina = ctx.tech.maxStamina;
    audio.PlayDoor();
    BeginSceneTransition(ctx, SceneId::EXTERIOR_CITY, st.tilePos, FacingDir::SOUTH, false, 0.0f,
                         fmt::format("Metro Express arrived at {} (-$3 Pers).", st.name));
    return true;
}

bool PetServerCat(GameContext& ctx, const AudioBank& audio) {
    sf::Vector2f catPos = {ctx.tech.pos.x, ctx.tech.pos.y - 24.0f};
    for (const auto& npc : ctx.world.npcs) {
        if (npc.scene == ctx.world.activeScene && npc.role == NpcRole::SERVER_CAT) {
            catPos = {npc.pos.x, npc.pos.y - 26.0f};
            break;
        }
    }
    ctx.world.catHappyTimer = 3.6f;
    ctx.tech.catPetsCount += 1;
    audio.PlayCatPurr();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, catPos, WorldState::ParticleKind::HEART, 4);

    if (ctx.world.catPetCooldown <= 0.0f) {
        ctx.world.catPetCooldown = 20.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 6.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 12.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {catPos.x, catPos.y - 12.0f},
                               "PURR! +10 MOOD -12 STRESS", TextureStyleSpec::SCHEM_GREEN);
    } else {
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {catPos.x, catPos.y - 12.0f},
                               "PRRRRT!", TextureStyleSpec::SCHEM_TAB_CYAN);
    }

    static const char* kCatLines[4] = {
        "Mrrrow! Bit curls happily around your boots, purring at a steady 60 Hz.",
        "Bit paw-taps a warm server exhaust grate and gives you slow affectionate blinks.",
        "Bit inspects your lanyard, approves your uptime, and demands extra chin scratches.",
        "Mew! Bit chased a stray dust bunny away from the breakroom espresso bar."
    };
    ctx.ui.dialogueSpeaker = "Bit (Server Cat)";
    ctx.ui.dialogueText = kCatLines[ctx.tech.catPetsCount % 4];
    ctx.ui.dialoguePortraitId = -1;
    ctx.ui.dialogueTimer = 3.8f;
    NotifyCatPetted(ctx, audio);
    return true;
}

bool PayFamilyBillOrGift(GameContext& ctx, bool isGift, const AudioBank& audio) {
    sf::Vector2f fxPos = {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f};
    for (const auto& npc : ctx.world.npcs) {
        if (npc.scene == ctx.world.activeScene && npc.role == NpcRole::FAMILY_PARTNER) {
            fxPos = {npc.pos.x, npc.pos.y - 38.0f};
            break;
        }
    }
    if (!isGift) {
        const bool wasOverdue = ctx.economy.rentOverdue;
        if (!SpendPersonal(ctx, ctx.economy.rentDueAmount, audio)) return false;
        ctx.economy.rentOverdue = false;
        ctx.economy.rentTimerSec = GetDifficultySpec(ctx.profile.difficulty).rentPeriodSec;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 12.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        RecordPlayerAction(ctx, 8.0f);
        PushFamilyMsg(ctx.economy, "Maya", "Rent is settled! Thank you for taking care of home.", true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, fxPos, WorldState::ParticleKind::SPARKLE, 5);
        ctx.ui.toastText = fmt::format("Paid Home Rent (${:.0f} Pers)! +12 Family Happiness & +10 Mood.",
                                       ctx.economy.rentDueAmount);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        NotifyRentPaid(ctx, wasOverdue, audio);
        return true;
    } else {
        if (!SpendPersonal(ctx, 30.0, audio)) return false;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 18.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 15.0f);
        PushFamilyMsg(ctx.economy, "Maya", "Loved the dinner surprise gift! You mean the world to us.", true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, fxPos, WorldState::ParticleKind::HEART, 5);
        ctx.ui.toastText = "Sent Family Care Package ($30 Pers): +18 Family Happiness, +15 Mood!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        return true;
    }
}

bool ReceiveClinicTreatment(GameContext& ctx, int optionId, const AudioBank& audio) {
    if (optionId == 0) {
        if (!SpendPersonal(ctx, 25.0, audio)) return false;
        audio.PlayHeal();
        ctx.tech.health = std::min(100.0f, ctx.tech.health + 45.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Quick First Aid & Triage ($25 Pers): +45 Health, +12 Mood!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        return true;
    }
    if (optionId == 1) {
        if (!SpendPersonal(ctx, 45.0, audio)) return false;
        audio.PlayHeal();
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 65.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 30.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 25.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Stress & Burnout Therapy ($45 Pers): -65 Burnout Stress, +30 Mood!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.2f;
        return true;
    }
    if (optionId == 2) {
        if (!SpendPersonal(ctx, 75.0, audio)) return false;
        audio.PlayHeal();
        ctx.tech.health = 100.0f;
        ctx.tech.energy = 100.0f;
        ctx.tech.stressNoise = 0.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 38.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Full Hospital Recovery & IV Drip ($75 Pers): Vitals Restored!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.2f;
        return true;
    }
    return false;
}

bool InteractClinicKiosk(GameContext& ctx, const AudioBank& audio) {
    if (ctx.economy.lastKioskBoostDay >= ctx.economy.dayNumber) {
        audio.PlayAlert();
        ctx.ui.toastText = "Daily Vitals Checkup already claimed today (returns tomorrow)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    ctx.economy.lastKioskBoostDay = ctx.economy.dayNumber;
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 6.0f);
    ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 12.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    audio.PlayHeal();
    ctx.ui.toastText = "Vitals Kiosk Calibration Complete: +8 Mood, +6 Energy, -12 Noise Stress!";
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.0f;
    NotifySelfCareUsed(ctx, audio);
    return true;
}

void RestInHomeBed(GameContext& ctx, const AudioBank& audio) {
    ctx.tech.energy = 100.0f;
    ctx.tech.health = std::min(100.0f, ctx.tech.health + 25.0f);
    ctx.tech.stressNoise = 0.0f;
    if (ctx.economy.groceriesStock > 0 && ctx.tech.hunger < 75.0f) {
        ctx.economy.groceriesStock -= 1;
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 35.0f);
    }
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 20.0f);
    ctx.tech.stamina = ctx.tech.maxStamina;
    ctx.world.timeOfDay01 = 0.34f; // Crisp bright morning sunrise!
    ctx.economy.dayNumber += 1;
    RecordPlayerAction(ctx, 10.0f);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    audio.PlayCoin();
    ctx.ui.toastText = fmt::format("Slept Well! Day {} started - Full Energy, +25 Health, +20 Mood!", ctx.economy.dayNumber);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.5f;
    NotifySelfCareUsed(ctx, audio);
}

void StartPhysicalTask(GameContext& ctx, InteractAction action, int targetId, float baseDuration) {
    if (ctx.tech.isPerformingTask) return;
    ctx.tech.isPerformingTask = true;
    ctx.tech.taskProgress = 0.0f;
    ctx.tech.taskDuration = std::max(0.45f, baseDuration / std::max(0.5f, ctx.tech.workSpeedMult));
    ctx.tech.activeTaskAction = action;
    ctx.tech.activeTaskTargetId = targetId;
}

void UpdatePhysicalTask(GameContext& ctx, const AudioBank& audio, float dt) {
    if (!ctx.tech.isPerformingTask) return;
    ctx.tech.taskProgress += dt;
    if (ctx.tech.taskProgress < ctx.tech.taskDuration) return;

    const InteractAction act = ctx.tech.activeTaskAction;
    ctx.tech.isPerformingTask = false;
    ctx.tech.taskProgress = 0.0f;
    ctx.tech.activeTaskAction = InteractAction::NONE;

    // Burnout fumble chance check (Mood mechanical effect)
    if (ctx.tech.repairFumbleChance > 0.0f) {
        const int roll = static_cast<int>(ctx.simTime * 1000.0) % 100;
        if (roll < static_cast<int>(ctx.tech.repairFumbleChance * 100.0f)) {
            audio.PlayAlert();
            ctx.ui.toastText = "Burnout Fumble! Tool slipped - press [E] to retry.";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 2.8f;
            return;
        }
    }

    if (act == InteractAction::CLEAN_RADIATOR) {
        ctx.server.dustLevel = 0.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 4.0f);
        ctx.economy.personalMoney += 18.0;
        RecordPlayerAction(ctx, 20.0f);
        audio.PlayRepair();
        audio.PlayCoin();
        ctx.ui.toastText = "Cleaned Radiator Mesh (+$18 Pers Service Bonus) - 100% Cooling Restored!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 2.8f;
        NotifyMaintenanceDone(ctx, audio);
    } else if (act == InteractAction::RESET_BREAKER) {
        if (ctx.server.breakerTripped) {
            ctx.server.breakerTripped = false;
            ctx.economy.personalMoney += 22.0;
            RecordPlayerAction(ctx, 22.0f);
            audio.PlayRepair();
            audio.PlayCoin();
            ctx.ui.toastText = "Main Breaker Reset (+$22 Pers Emergency Bonus)! Clusters online.";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 2.8f;
            NotifyMaintenanceDone(ctx, audio);
        } else {
            audio.PlayClick();
            ctx.ui.toastText = fmt::format("PSU Load Nominal: {:.2f} / {:.2f} kW", ctx.server.psuUsedKW, ctx.server.psuMaxKW);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 2.4f;
        }
    } else if (act == InteractAction::CRIMP_FIBER) {
        ctx.server.fiberLoose = false;
        ctx.economy.personalMoney += 16.0;
        RecordPlayerAction(ctx, 18.0f);
        audio.PlayRepair();
        audio.PlayCoin();
        ctx.ui.toastText = "Fiber Patch Terminated Cleanly (+$16 Pers Bonus) - 100% Uplink!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 2.8f;
        NotifyMaintenanceDone(ctx, audio);
    } else if (act == InteractAction::INSTALL_CRATE) {
        ctx.tech.heldItem = HeldItemKind::NONE;
        const int targetIdx = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
        auto& cl = ctx.server.clusters[static_cast<size_t>(targetIdx)];
        bool rackTopologyChanged = false;
        if (!cl.unlocked) {
            cl.unlocked = true;
            cl.installedCores = 2;
            rackTopologyChanged = true;
        } else if (cl.installedCores < cl.maxCores) {
            cl.installedCores += 1;
            if (cl.installedCores == 6) rackTopologyChanged = true;
        } else {
            cl.hbmMaxTokPerSec += 55.0f;
        }
        if (rackTopologyChanged) {
            RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
        }
        ctx.economy.personalMoney += 25.0;
        RecordPlayerAction(ctx, 24.0f);
        audio.PlayRepair();
        audio.PlayCoin();
        ctx.ui.toastText = fmt::format("Installed Server Hardware Crate into Cluster {} (+$25 Pers Bonus)!", cl.id);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        NotifyCrateInstalled(ctx, audio);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
}

} // namespace yit
