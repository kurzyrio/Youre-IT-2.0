#include "sim.hpp"
#include "campaign.hpp"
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
    if (econ.messages.size() > 28) {
        econ.messages.erase(econ.messages.begin());
    }
    econ.unreadPhoneAlert = true;
}

} // namespace

void PushNotification(GameContext& ctx, const std::string& title, const std::string& detail,
                      sf::Color accent, int iconKind, float durationSec) {
    if (title.empty()) return;
    // Deduplicate identical active top headline to avoid spam
    for (auto& n : ctx.ui.notifications) {
        if (n.title == title && n.detail == detail) {
            n.life = std::max(n.life, durationSec);
            n.maxLife = std::max(n.maxLife, durationSec);
            return;
        }
    }
    UiState::NotificationCard card;
    card.title = title;
    card.detail = detail;
    card.accent = accent;
    card.iconKind = iconKind;
    card.life = durationSec;
    card.maxLife = durationSec;
    card.slideAnim01 = 0.0f;
    ctx.ui.notifications.push_back(std::move(card));
    if (ctx.ui.notifications.size() > 4u) {
        ctx.ui.notifications.erase(ctx.ui.notifications.begin());
    }
}

void TriggerCourierDelivery(GameContext& ctx, const std::string& label) {
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
    ctx.world.courierActive = true;
    ctx.world.courierPhase = 0;
    ctx.world.courierTimer = 0.0f;
    ctx.world.courierPos = {28.5f * T, 26.85f * T};
    ctx.world.courierDir = FacingDir::WEST;
    ctx.world.courierCargoLabel = label;
}

void RecomputeMoodAndModifiers(TechnicianState& tech, const EconomyState& econ, int characterId, int spouseId) {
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

    // v3.1 Caffeine Turbo Jitters / Crash + Essential NPC Home Harmony & Dr. Vance Ergonomics
    if (tech.caffeineJitterTimer > 0.0f) {
        tech.walkSpeedMult *= 1.20f;
        tech.workSpeedMult *= 1.20f;
    } else if (tech.caffeineCrashTimer > 0.0f) {
        tech.walkSpeedMult *= 0.90f;
    }
    if (econ.daysSinceHomeVisit >= 2 && econ.homeHarmonyTimer <= 0.0f) {
        tech.workSpeedMult *= 0.88f;
        tech.repairFumbleChance = std::min(0.45f, tech.repairFumbleChance + 0.10f);
    }
    if (tech.chronicStrain >= 60.0f && tech.ergoClearanceTimer <= 0.0f) {
        tech.repairFumbleChance = std::min(0.45f, tech.repairFumbleChance + 0.12f);
    }
    if (tech.ergoClearanceTimer > 0.0f) {
        tech.walkSpeedMult *= 1.15f;
        tech.repairFumbleChance = 0.0f;
    }
    if (econ.homeHarmonyTimer > 0.0f) {
        tech.workSpeedMult *= GetSpouseArchetype(spouseId).workBonusMult;
    }
}

char GetLiveShiftGrade(const GameContext& ctx) {
    char grade = ComputeShiftGrade(ctx.economy.shiftActionCount, ctx.economy.shiftPerformanceScore);
    if (ctx.economy.bossStandupPending && ctx.economy.dayNumber >= 2 && (grade == 'S' || grade == 'A')) {
        grade = 'B';
    }
    return grade;
}

double GetEffectiveClinicCost(const GameContext& ctx, int optionId) {
    const double disc = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 2) ? 0.70 : 1.0;
    if (optionId == 0) return std::round(25.0 * disc);
    if (optionId == 1) return std::round(45.0 * disc);
    if (optionId == 2) {
        if (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 5 && ctx.campaign.freeClinicCooldownDays <= 0) {
            return 0.0;
        }
        return std::round(75.0 * disc);
    }
    return 0.0;
}

double GetEffectiveEspressoCost(const GameContext& ctx, int itemId) {
    static constexpr double kPrices[4] = {7.0, 9.0, 8.0, 13.0};
    if (itemId < 0 || itemId >= 4) return 0.0;
    if (GetNpcHeartLevel(ctx, NpcBondId::MERCHANTS) >= 4 && !ctx.campaign.freeEspressoUsedToday) {
        return 0.0;
    }
    const double base = kPrices[itemId];
    return ctx.economy.samDiscountActive ? std::round(base * 0.80) : base;
}

double GetEffectiveDinerCost(const GameContext& ctx, int itemId) {
    static constexpr double kPrices[4] = {14.0, 11.0, 18.0, 24.0};
    if (itemId < 0 || itemId >= 4) return 0.0;
    const double base = kPrices[itemId];
    return ctx.economy.samDiscountActive ? std::round(base * 0.80) : base;
}

double GetEffectiveRetailCost(const GameContext& ctx, double basePrice) {
    return ctx.economy.samDiscountActive ? std::round(basePrice * 0.80) : basePrice;
}

void ApplySpouseNamesToWorld(GameContext& ctx) {
    const std::string spName = GetSpouseDisplayName(ctx.profile);
    const auto& spArch = GetSpouseArchetype(ctx.profile.spouseId);
    for (auto& npc : ctx.world.npcs) {
        if (npc.role == NpcRole::FAMILY_PARTNER) {
            npc.name = fmt::format("{} ({})", spName, spArch.title);
            npc.promptText = fmt::format("Spend Time with {} [E]", spName);
        }
    }
    for (auto& prop : ctx.world.props) {
        if (prop.scene == SceneId::INTERIOR_HOME && prop.action == InteractAction::TALK_FAMILY &&
            prop.promptText.find("Desk") != std::string::npos) {
            prop.promptText = fmt::format("{}'s Desk [E]", spName);
        }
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
    ctx.economy.companyDebt = 0.0;
    ctx.economy.personalMoney = diff.startPersonal + arch.bonusStartPersonal;
    ctx.economy.rentDueAmount = diff.rentAmount;
    ctx.economy.lateRentFees = 0.0f;
    ctx.economy.rentTimerSec = diff.rentPeriodSec;
    ctx.economy.shiftTimer = 0.0f;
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
    InitCampaign(ctx.campaign);
    ResetTodayLedger(ctx);
    RebuildHomeTier(ctx.world, ctx.economy.homeUpgradeTier);

    ctx.tech.inventory = {};
    ctx.tech.inventory[0] = {InventoryItemKind::ICED_ESPRESSO, 1};
    ctx.tech.selectedInvSlot = 0;

    ctx.economy.messages.clear();
    const std::string spName = GetSpouseDisplayName(ctx.profile);
    ApplySpouseNamesToWorld(ctx);
    PushFamilyMsg(ctx.economy, spName,
                  fmt::format("Good luck on day one at {}, {}! [{}] Packed an Espresso in Slot [1] for you!",
                              ctx.profile.datacenterName, ctx.profile.playerName, diff.badge),
                  true);
    ctx.economy.unreadPhoneAlert = false;
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
}

void InitLifeSim(TechnicianState& tech, EconomyState& econ) {
    tech = TechnicianState{};
    tech.pos = {17.5f * TextureStyleSpec::TILE_SIZE, 19.0f * TextureStyleSpec::TILE_SIZE};
    tech.facing = FacingDir::NORTH;
    tech.inventory[0] = {InventoryItemKind::ICED_ESPRESSO, 1};
    tech.selectedInvSlot = 0;

    econ = EconomyState{};
    econ.messages.clear();
    PushFamilyMsg(econ, "Maya", "Have a cozy first shift at the Datacenter! Open Phone [P] anytime.", true);
    econ.unreadPhoneAlert = false;

    RecomputeMoodAndModifiers(tech, econ, 0);
}

void UpdateAtmosphereAndWeather(GameContext& ctx, const AudioBank& audio, float dt) {
    WorldState& w = ctx.world;

    // Exact 5.0-minute IRL full 24-hour Day/Night cycle (300.0s = 1 full in-game day)
    // Naturally rolls over the calendar day at Midnight (12:00 AM) while keeping play seamless!
    const float nextTod = w.timeOfDay01 + dt / WorldState::DAY_DURATION_SEC;
    if (nextTod >= 1.0f) {
        w.timeOfDay01 = std::fmod(nextTod, 1.0f);
        AdvanceMidnightDayRollover(ctx, audio);
    } else if (nextTod < 0.0f) {
        w.timeOfDay01 = std::fmod(nextTod, 1.0f) + 1.0f;
    } else {
        w.timeOfDay01 = nextTod;
    }

    w.weatherTimer -= dt;
    if (w.weatherTimer <= 0.0f) {
        // Organic weather cycle weighted toward Clear & cozy Rain, occasional Heatwave / rare Grid Storm
        const int roll = static_cast<int>(ctx.simTime * 13.0 + ctx.economy.dayNumber * 7) % 10;
        if (w.weather != WorldState::WeatherKind::CLEAR) {
            w.weather = WorldState::WeatherKind::CLEAR;
            w.weatherTimer = 180.0f;
        } else if (roll < 4) {
            w.weather = WorldState::WeatherKind::RAIN;
            w.weatherTimer = 110.0f;
            ctx.ui.toastText = "City Rain Shower: Outdoor ambient cooled -4C (umbrellas out!).";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
            ctx.ui.toastTimer = 3.2f;
        } else if (roll < 7) {
            w.weather = WorldState::WeatherKind::HEATWAVE;
            w.weatherTimer = 95.0f;
            ctx.ui.toastText = "Afternoon Heatwave (+5C ambient): Watch Datacenter thermal headroom!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_HEAT;
            ctx.ui.toastTimer = 3.4f;
        } else if (roll == 8) {
            w.weather = WorldState::WeatherKind::GRID_STORM;
            w.weatherTimer = 70.0f;
            ctx.ui.toastText = "City Grid Storm! Lightning surges active - watch PSU breaker load!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 3.6f;
            audio.PlayAlert();
        } else {
            w.weather = WorldState::WeatherKind::CLEAR;
            w.weatherTimer = 160.0f;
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
    if (tech.caffeineJitterTimer > 0.0f) {
        const float prevJit = tech.caffeineJitterTimer;
        tech.caffeineJitterTimer = std::max(0.0f, tech.caffeineJitterTimer - dt);
        tech.stressNoise = std::min(100.0f, tech.stressNoise + 0.30f * dt);
        tech.caffeineQuipTimer -= dt;
        if (tech.caffeineQuipTimer <= 0.0f) {
            tech.caffeineQuipTimer = 6.2f;
            static constexpr const char* kJitQuips[5] = {
                "I CAN HEAR THE WIFI!",
                "TIME IS A FLAT CIRCLE!",
                "MY PULSE IS 144Hz!",
                "THE RACKS ARE WHISPERING!",
                "10X ENGINEER MODE ENGAGED!"
            };
            const int qi = static_cast<int>(ctx.simTime * 7.0) % 5;
            SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {tech.pos.x, tech.pos.y - 44.0f},
                                   kJitQuips[qi], 2.5f, {254, 243, 199, 255}, TextureStyleSpec::SCHEM_AMBER);
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {tech.pos.x, tech.pos.y - 26.0f},
                                   WorldState::ParticleKind::SPARKLE, 2);
        }
        if (prevJit > 0.0f && tech.caffeineJitterTimer <= 0.0f) {
            tech.caffeineCrashTimer = 4.0f;
            tech.caffeineStacks = 0;
            tech.energy = std::max(12.0f, tech.energy - 4.0f); // Safe comedy crash, never collapses player!
            SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {tech.pos.x, tech.pos.y - 44.0f},
                                   "CAFFEINE CRASH... zzz", 2.8f, {226, 232, 240, 255}, TextureStyleSpec::OUTLINE_PLUM);
        }
    } else {
        if (tech.coffeeBoostTimer <= 0.0f) tech.caffeineStacks = 0;
        if (tech.caffeineCrashTimer > 0.0f) {
            tech.caffeineCrashTimer = std::max(0.0f, tech.caffeineCrashTimer - dt);
        }
    }

    if (tech.ergoClearanceTimer > 0.0f) {
        tech.ergoClearanceTimer = std::max(0.0f, tech.ergoClearanceTimer - dt);
    }
    if (econ.homeHarmonyTimer > 0.0f) {
        econ.homeHarmonyTimer = std::max(0.0f, econ.homeHarmonyTimer - dt);
    }
    if (econ.bossStandupBonusTimer > 0.0f) {
        econ.bossStandupBonusTimer = std::max(0.0f, econ.bossStandupBonusTimer - dt);
    }
    if (econ.bossRushBillingTimer > 0.0f) {
        econ.bossRushBillingTimer = std::max(0.0f, econ.bossRushBillingTimer - dt);
    }
    if (tech.opsStreakTimer > 0.0f) {
        tech.opsStreakTimer = std::max(0.0f, tech.opsStreakTimer - dt);
        if (tech.opsStreakTimer <= 0.0f) tech.opsStreakCount = 0;
    }
    ctx.world.catHappyTimer = std::max(0.0f, ctx.world.catHappyTimer - dt);
    ctx.world.catPetCooldown = std::max(0.0f, ctx.world.catPetCooldown - dt);
    ctx.world.fountainCooldown = std::max(0.0f, ctx.world.fountainCooldown - dt);
    ctx.world.hvacServiceCooldown = std::max(0.0f, ctx.world.hvacServiceCooldown - dt);
    ctx.world.worldPropFlavorCooldown = std::max(0.0f, ctx.world.worldPropFlavorCooldown - dt);
    ctx.world.bounceTimer = std::max(0.0f, ctx.world.bounceTimer - dt);
    ctx.world.printerMemoCooldown = std::max(0.0f, ctx.world.printerMemoCooldown - dt);

    // Smoothly animate every door slide/swing state (0 = closed -> 1 = open)
    for (auto& d : ctx.world.doors) {
        const float targetOpen = d.isOpen ? 1.0f : 0.0f;
        if (d.openAnim01 < targetOpen) {
            d.openAnim01 = std::min(1.0f, d.openAnim01 + dt * 5.8f);
        } else if (d.openAnim01 > targetOpen) {
            d.openAnim01 = std::max(0.0f, d.openAnim01 - dt * 5.8f);
        }
    }

    UpdateAtmosphereAndWeather(ctx, audio, dt);

    // Update comic world speech bubbles
    for (size_t bi = 0; bi < ctx.world.speechBubbles.size();) {
        auto& b = ctx.world.speechBubbles[bi];
        b.life -= dt;
        if (b.life <= 0.0f) {
            ctx.world.speechBubbles.erase(ctx.world.speechBubbles.begin() + static_cast<ptrdiff_t>(bi));
        } else {
            ++bi;
        }
    }

    // v3.1 Bit the Server Cat Gremlin State Machine (INTERIOR_DATACENTER)
    if (ctx.appScreen == AppScreen::PLAYING && ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) {
        if (ctx.world.bitMode == WorldState::BitMischiefMode::LOUNGE) {
            const float warmAccel = (ctx.server.currentTempC >= 70.0f) ? 1.8f : 1.0f;
            ctx.world.bitMischiefTimer -= dt * warmAccel;
            if (ctx.world.bitMischiefTimer <= 0.0f) {
                const bool preferRack = (ctx.server.currentTempC >= 62.0f) ||
                                        ((static_cast<int>(ctx.simTime * 3.0) + ctx.economy.dayNumber) % 3 != 0);
                TriggerBitMischief(ctx, preferRack ? WorldState::BitMischiefMode::LOAFING_ON_RACK
                                                   : WorldState::BitMischiefMode::TYPING_ON_KEYBOARD, audio);
            }
        } else {
            ctx.world.bitQuipTimer -= dt;
            if (ctx.world.bitQuipTimer <= 0.0f) {
                ctx.world.bitQuipTimer = (ctx.world.bitMode == WorldState::BitMischiefMode::TYPING_ON_KEYBOARD) ? 5.8f : 7.8f;
                for (const auto& npc : ctx.world.npcs) {
                    if (npc.scene == SceneId::INTERIOR_DATACENTER && npc.role == NpcRole::SERVER_CAT) {
                        if (ctx.world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK) {
                            static constexpr const char* kLoafLines[3] = {
                                "*TOASTY LOAF*", "PURR... WARM VENT", "DO NOT DISTURB (+5C)"
                            };
                            SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {npc.pos.x, npc.pos.y - 44.0f},
                                                   kLoafLines[static_cast<int>(ctx.simTime) % 3], 2.8f,
                                                   {255, 241, 214, 255}, TextureStyleSpec::SCHEM_HEAT);
                            SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_DATACENTER, {npc.pos.x, npc.pos.y - 26.0f},
                                                   WorldState::ParticleKind::HEART, 1);
                        } else {
                            static constexpr const char* kTypeLines[4] = {
                                "jjjjjjjjjjj", "rm -rf /catnip", "git push -f meow", "sudo give-salmon"
                            };
                            SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {npc.pos.x, npc.pos.y - 44.0f},
                                                   kTypeLines[static_cast<int>(ctx.simTime) % 4], 2.8f,
                                                   {224, 242, 254, 255}, TextureStyleSpec::SCHEM_BLUE);
                        }
                        break;
                    }
                }
            }
        }

        // v3.1 Haunted NOC Office Printer ("PC LOAD LETTER")
        if (!ctx.world.printerJammed) {
            ctx.world.printerJamTimer -= dt;
            if (ctx.world.printerJamTimer <= 0.0f) {
                ctx.world.printerJammed = true;
                ctx.world.printerJamTimer = 115.0f;
                ctx.world.printerQuipTimer = 5.5f;
                audio.PlayPrinterJam();
                for (const auto& pr : ctx.world.props) {
                    if (pr.scene == SceneId::INTERIOR_DATACENTER && pr.kind == PropKind::OFFICE_PRINTER) {
                        const sf::Vector2f pCenter = {pr.visualRect.position.x + pr.visualRect.size.x * 0.5f,
                                                      pr.visualRect.position.y + 8.0f};
                        SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_DATACENTER, pCenter,
                                               WorldState::ParticleKind::SMOKE_A, 3);
                        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {pCenter.x, pCenter.y - 16.0f},
                                               "PC LOAD LETTER!!", 3.4f, {254, 226, 226, 255}, TextureStyleSpec::SCHEM_RED);
                        break;
                    }
                }
                ctx.ui.toastText = "NOC PRINTER JAMMED ('PC LOAD LETTER')! Give it a percussive smack [E]!";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                ctx.ui.toastTimer = 3.6f;
            }
        } else {
            tech.stressNoise = std::min(100.0f, tech.stressNoise + 0.25f * dt);
            ctx.world.printerQuipTimer -= dt;
            if (ctx.world.printerQuipTimer <= 0.0f) {
                ctx.world.printerQuipTimer = 7.0f;
                static constexpr const char* kJamQuips[4] = {
                    "PC LOAD LETTER!!", "OUT OF CYAN (B&W JOB)!", "PAPER JAM TRAY 9!", "*ANGRY GRINDING*"
                };
                for (const auto& pr : ctx.world.props) {
                    if (pr.scene == SceneId::INTERIOR_DATACENTER && pr.kind == PropKind::OFFICE_PRINTER) {
                        const sf::Vector2f pCenter = {pr.visualRect.position.x + pr.visualRect.size.x * 0.5f,
                                                      pr.visualRect.position.y + 8.0f};
                        SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_DATACENTER, pCenter,
                                               WorldState::ParticleKind::SMOKE_A, 1);
                        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {pCenter.x, pCenter.y - 16.0f},
                                               kJamQuips[static_cast<int>(ctx.simTime) % 4], 2.8f,
                                               {254, 226, 226, 255}, TextureStyleSpec::SCHEM_RED);
                        break;
                    }
                }
            }
        }
    }

    // Lively multi-waypoint indoor NPC room routines, 4-frame idle blinking & reactive facing
    auto runNpcRoutine = [&](NpcEntity& npc, const sf::Vector2f* wps, int wpCount, float speed, float pauseSec) {
        if (wpCount <= 0) return;
        npc.emoteTimer = std::max(0.0f, npc.emoteTimer - dt);
        const bool playerNear = (npc.scene == ctx.world.activeScene &&
                                 math::Distance(npc.pos, tech.pos) < 82.0f);
        if (playerNear && npc.role != NpcRole::SERVER_CAT) {
            npc.isMoving = false;
            const sf::Vector2f toP = tech.pos - npc.pos;
            if (std::abs(toP.x) > std::abs(toP.y)) {
                npc.facing = (toP.x >= 0.0f) ? FacingDir::EAST : FacingDir::WEST;
            } else {
                npc.facing = (toP.y >= 0.0f) ? FacingDir::SOUTH : FacingDir::NORTH;
            }
            npc.animTimer += dt * 2.2f;
            npc.animFrame = static_cast<int>(npc.animTimer) % 4;
            return;
        }
        const sf::Vector2f target = wps[npc.routineStep % wpCount] * static_cast<float>(TextureStyleSpec::TILE_SIZE);
        const sf::Vector2f diff = target - npc.pos;
        const float dist = math::Length(diff);
        if (dist > 3.0f && npc.routineTimer <= 0.0f) {
            const sf::Vector2f dir = diff / dist;
            const float step = std::min(dist, speed * dt);
            const sf::Vector2f nextPos = npc.pos + dir * step;
            const sf::FloatRect nextNpcFoot{{nextPos.x - 8.0f, nextPos.y - 10.0f}, {16.0f, 10.0f}};
            // Never step onto the player's footBox (especially Bit wandering indoors!)
            if (npc.scene == ctx.world.activeScene &&
                math::RectIntersects(nextNpcFoot, GetPlayerFootBox(tech.pos))) {
                npc.isMoving = false;
                npc.animTimer += dt * 2.0f;
                npc.animFrame = static_cast<int>(npc.animTimer) % 4;
                return;
            }
            npc.isMoving = true;
            npc.pos = nextPos;
            if (std::abs(dir.x) > std::abs(dir.y)) {
                npc.facing = (dir.x >= 0.0f) ? FacingDir::EAST : FacingDir::WEST;
            } else {
                npc.facing = (dir.y >= 0.0f) ? FacingDir::SOUTH : FacingDir::NORTH;
            }
            npc.animTimer += dt * 6.2f;
            npc.animFrame = static_cast<int>(npc.animTimer) % 4;
            if (dist - step <= 3.0f) {
                npc.routineStep = (npc.routineStep + 1) % wpCount;
                npc.routineTimer = pauseSec;
                npc.isMoving = false;
                if (npc.role == NpcRole::FAMILY_PARTNER) npc.emoteKind = 1;
                else if (npc.role == NpcRole::BOSS && econ.bossStandupPending) npc.emoteKind = 3;
                else if (npc.role == NpcRole::DOCTOR && tech.chronicStrain >= 60.0f) npc.emoteKind = 3;
                else npc.emoteKind = 2;
                npc.emoteTimer = 1.6f;
            }
        } else {
            npc.isMoving = false;
            npc.routineTimer = std::max(0.0f, npc.routineTimer - dt);
            if (npc.routineTimer <= 0.0f && dist <= 3.0f) {
                npc.routineStep = (npc.routineStep + 1) % wpCount;
            }
            npc.animTimer += dt * 2.0f;
            npc.animFrame = static_cast<int>(npc.animTimer) % 4;
        }
    };

    static constexpr sf::Vector2f kMayaWps[5]   = {{6.2f, 8.2f}, {6.0f, 5.2f}, {3.4f, 4.4f}, {6.0f, 5.2f}, {4.8f, 8.4f}};
    static constexpr sf::Vector2f kHaleWps[5]   = {{29.0f, 4.6f}, {27.2f, 4.6f}, {27.0f, 7.6f}, {28.2f, 7.6f}, {27.2f, 4.6f}};
    static constexpr sf::Vector2f kVanceWps[3]  = {{4.0f, 2.5f}, {2.6f, 2.5f}, {5.2f, 2.5f}};
    static constexpr sf::Vector2f kSamWps[4]    = {{2.0f, 6.4f}, {3.1f, 6.2f}, {3.1f, 4.8f}, {1.8f, 5.2f}};
    static constexpr sf::Vector2f kMarcusWps[4] = {{10.0f, 6.4f}, {11.4f, 5.6f}, {10.0f, 4.3f}, {8.6f, 5.4f}};
    static constexpr sf::Vector2f kBitWps[4]    = {{25.5f, 16.0f}, {21.5f, 15.2f}, {22.5f, 13.4f}, {27.2f, 14.5f}};

    for (auto& npc : ctx.world.npcs) {
        if (npc.role == NpcRole::FAMILY_PARTNER) {
            runNpcRoutine(npc, kMayaWps, 5, 34.0f, 3.4f);
        } else if (npc.role == NpcRole::BOSS) {
            const float haleSpd = econ.bossStandupPending ? 46.0f : 30.0f;
            const float halePause = econ.bossStandupPending ? 1.8f : 4.2f;
            runNpcRoutine(npc, kHaleWps, 5, haleSpd, halePause);
            if (econ.bossStandupPending) {
                npc.emoteKind = 3;
                npc.emoteTimer = 1.0f;
            }
        } else if (npc.role == NpcRole::DOCTOR) {
            runNpcRoutine(npc, kVanceWps, 3, 28.0f, 3.8f);
            if (tech.chronicStrain >= 60.0f) {
                npc.emoteKind = 3;
                npc.emoteTimer = 1.0f;
            }
        } else if (npc.role == NpcRole::CLERK) {
            runNpcRoutine(npc, kSamWps, 4, 30.0f, 3.6f);
        } else if (npc.role == NpcRole::HARDWARE_SUPPLIER) {
            runNpcRoutine(npc, kMarcusWps, 4, 32.0f, 3.4f);
        } else if (npc.role == NpcRole::SERVER_CAT) {
            if (ctx.world.bitMode == WorldState::BitMischiefMode::LOUNGE) {
                runNpcRoutine(npc, kBitWps, 4, 28.0f, 4.0f);
                const float catRate = (ctx.world.catHappyTimer > 0.0f) ? 8.0f : 3.2f;
                npc.animTimer += dt * catRate;
                npc.animFrame = static_cast<int>(npc.animTimer) % 4;
            } else if (ctx.world.bitMode == WorldState::BitMischiefMode::TYPING_ON_KEYBOARD) {
                npc.isMoving = false;
                npc.facing = FacingDir::NORTH;
                npc.animTimer += dt * 11.0f;
                npc.animFrame = static_cast<int>(npc.animTimer) % 4;
            } else {
                npc.isMoving = false;
                npc.facing = FacingDir::SOUTH;
                npc.animTimer += dt * 2.4f;
                npc.animFrame = static_cast<int>(npc.animTimer) % 4;
            }
        } else {
            npc.animTimer += dt * 2.2f;
            npc.animFrame = static_cast<int>(npc.animTimer) % 4;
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

    // Calm, cozy survival needs drain scaled cleanly by difficulty, archetype & spouse perk
    // (Slow & enjoyable on Junior/Mid; genuinely demanding on Senior!)
    const auto& diff = GetDifficultySpec(ctx.profile.difficulty);
    const auto& arch = GetCharacterArchetypes()[static_cast<size_t>(std::clamp(ctx.profile.characterId, 0, 5))];
    const auto& spArch = GetSpouseArchetype(ctx.profile.spouseId);
    econ.bossPepCooldown = std::max(0.0f, econ.bossPepCooldown - dt);
    if (tech.eatEmoteTimer > 0.0f) tech.eatEmoteTimer = std::max(0.0f, tech.eatEmoteTimer - dt);
    if (tech.happyEmoteTimer > 0.0f) tech.happyEmoteTimer = std::max(0.0f, tech.happyEmoteTimer - dt);
    const float moveDrain = tech.isSeated ? 0.0f
                                          : ((tech.isMoving ? 0.19f : 0.07f) * arch.energyDrainMult * diff.needsDrainMult);
    tech.hunger = std::max(0.0f, tech.hunger - 0.095f * diff.needsDrainMult * spArch.hungerDrainMult * dt);
    tech.energy = std::max(0.0f, tech.energy - moveDrain * dt);

    // Interactive Seating Recovery (Benches, Couches, Booths, Chairs, Cafe Patio Tables, Gazebo)
    if (tech.isSeated && ctx.ui.activeModal == ActiveModal::NONE) {
        const float comfort = std::clamp(tech.sitComfortRate, 0.8f, 2.0f);
        tech.energy = std::min(100.0f, tech.energy + 4.5f * comfort * dt);
        tech.stressNoise = std::max(0.0f, tech.stressNoise - 7.5f * comfort * dt);
        tech.chronicStrain = std::max(0.0f, tech.chronicStrain - 1.4f * comfort * dt);
        tech.mood = std::min(100.0f, tech.mood + 3.5f * comfort * dt);
        tech.stamina = std::min(tech.maxStamina, tech.stamina + 55.0f * dt);
        tech.sitParticleTimer -= dt;
        if (tech.sitParticleTimer <= 0.0f) {
            tech.sitParticleTimer = 2.6f;
            const auto pKind = (ctx.world.activeScene == SceneId::INTERIOR_HOME)
                             ? WorldState::ParticleKind::HEART
                             : WorldState::ParticleKind::SPARKLE;
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                   {tech.pos.x, tech.pos.y - 34.0f}, pKind, 2);
        }
    }

    // Exhaustion / Starvation Collapse: Hitting 0% Energy or Hunger for 5s triggers Emergency Clinic Warp!
    if (tech.energy <= 0.1f || tech.hunger <= 0.1f) {
        if (ctx.ui.activeModal == ActiveModal::NONE) {
            const float prevWarn = tech.collapseWarningTimer;
            tech.collapseWarningTimer += dt;
            if (prevWarn < 0.5f && tech.collapseWarningTimer >= 0.5f) {
                audio.PlayAlert();
                ctx.ui.toastText = "CRITICAL EXHAUSTION (0%)! Eat or rest immediately or collapse to Urgent Care!";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
                ctx.ui.toastTimer = 4.2f;
            }
            if (tech.collapseWarningTimer >= 5.0f &&
                ctx.transition.phase == TransitionPhase::NONE) {
                tech.collapseWarningTimer = 0.0f;
                const double erFee = std::min(ctx.economy.personalMoney, diff.erCopay);
                ctx.economy.personalMoney = std::max(0.0, ctx.economy.personalMoney - erFee);
                tech.energy = 45.0f;
                tech.hunger = 45.0f;
                tech.health = std::min(tech.health, 68.0f);
                const float moodFloor = (GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 5) ? 42.0f : 0.0f;
                tech.mood = std::max(std::max(15.0f, moodFloor), tech.mood - 22.0f);
                econ.shiftPerformanceScore *= 0.5f;
                audio.PlayImpact();
                audio.PlaySadTrombone();
                tech.chronicStrain = std::min(100.0f, tech.chronicStrain + 18.0f);
                BeginSceneTransition(ctx, SceneId::INTERIOR_CLINIC, {8.0f, 6.5f}, FacingDir::SOUTH, true,
                                     static_cast<float>(erFee),
                                     fmt::format("Dr. Vance: 'You passed out next to Rack C1 hugging a lukewarm coffee!' ER IV drip cost ${:.0f} Pers.", erFee));
            }
        }
    } else {
        tech.collapseWarningTimer = 0.0f;
    }

    // Server noise stress when working inside loud datacenter without ANC headphones
    if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER && !ctx.server.breakerTripped) {
        const float vanceStressMult = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 3) ? 0.80f : 1.0f;
        const float noiseIn = ctx.tech.gear.ancHeadphones
                              ? 0.0f
                              : (0.45f * ctx.server.fanRpmRatio + static_cast<float>(ctx.server.coolingFansInstalled) * 0.08f)
                                * arch.fanStressMult * diff.needsDrainMult * vanceStressMult;
        tech.stressNoise = std::min(100.0f, tech.stressNoise + noiseIn * dt);
    } else {
        const float homeMult = (ctx.world.activeScene == SceneId::INTERIOR_HOME && ctx.economy.homeUpgradeTier >= 2) ? 1.25f : 1.0f;
        const float spStressRec = (ctx.world.activeScene == SceneId::INTERIOR_HOME) ? spArch.stressRecoverMult : 1.0f;
        const float recoverRate = (ctx.world.activeScene == SceneId::INTERIOR_HOME) ? (2.6f * homeMult * spStressRec) : 1.1f;
        tech.stressNoise = std::max(0.0f, tech.stressNoise - recoverRate * dt);
    }

    // v3.1 Chronic Acoustic & Ergonomic Strain (cleared by Dr. Elena Vance / Clinic Kiosk!)
    if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER && !ctx.server.breakerTripped &&
        tech.ergoClearanceTimer <= 0.0f && (tech.stressNoise > 65.0f || ctx.server.currentTempC > 75.0f)) {
        const float gearMit = (tech.gear.ancHeadphones || tech.gear.ergonomicChair) ? 0.35f : 1.0f;
        tech.chronicStrain = std::min(100.0f, tech.chronicStrain + 0.35f * gearMit * dt);
    } else if (ctx.world.activeScene == SceneId::INTERIOR_HOME || ctx.world.activeScene == SceneId::INTERIOR_CLINIC) {
        const float spStrainRec = (ctx.world.activeScene == SceneId::INTERIOR_HOME) ? spArch.stressRecoverMult : 1.0f;
        tech.chronicStrain = std::max(0.0f, tech.chronicStrain - 0.18f * spStrainRec * dt);
    }
    const float baseMaxStam = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 4) ? 120.0f : 100.0f;
    tech.maxStamina = (tech.chronicStrain >= 60.0f && tech.ergoClearanceTimer <= 0.0f)
                      ? std::min(baseMaxStam, 75.0f)
                      : baseMaxStam;
    tech.stamina = std::min(tech.stamina, tech.maxStamina);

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
        const float spMoodBoost = (ctx.profile.spouseId == 2) ? 1.20f : 1.0f; // Chloe Botanist Sanctuary
        moodDelta += ((ctx.economy.homeUpgradeTier >= 2) ? 0.60f : 0.45f) * spMoodBoost;
    }
    const float moodFloor = (GetNpcHeartLevel(ctx, NpcBondId::MAYA) >= 5) ? 42.0f : 0.0f;
    tech.mood = std::clamp(tech.mood + moodDelta * dt, moodFloor, 100.0f);
    RecomputeMoodAndModifiers(tech, econ, ctx.profile.characterId, ctx.profile.spouseId);

    // Performance-Driven Shift Payroll + REAL Shift Electricity Utility & Lease Bill!
    econ.shiftTimer += dt;
    if (econ.shiftTimer >= econ.shiftPeriodSec) {
        econ.shiftTimer -= econ.shiftPeriodSec;

        // Deduct Shift Electricity Utility Bill & Room Floor Lease from Company Money (or Debt)!
        const float avgKW = ctx.server.shiftPowerKWhAccum / std::max(1.0f, econ.shiftPeriodSec);
        const double leaseCost = static_cast<double>(std::max(0, ctx.world.datacenterRoomTier - 1)) * 14.0;
        const double powerBill = std::round((static_cast<double>(avgKW) * 5.5 + leaseCost) *
                                            static_cast<double>(diff.powerBillMult));
        ctx.server.shiftPowerKWhAccum = 0.0f;
        if (powerBill > 0.5) {
            ChargeCompanyPenaltyOrBill(ctx, powerBill, true);
        }

        const char rawGrade = ComputeShiftGrade(econ.shiftActionCount, econ.shiftPerformanceScore);
        const char grade = GetLiveShiftGrade(ctx);
        const bool missedStandup = (rawGrade != grade);
        econ.lastShiftGrade = grade;
        if (econ.shiftActionCount <= 0) {
            econ.lastShiftPayout = 0.0;
            econ.shiftRevenueAccum = 0.0;
            econ.shiftPerformanceScore = 0.0f;
            ctx.ui.toastText = fmt::format("IDLE SHIFT (Grade F -> $0 Pers): HR noticed the 1000-yard stare! | Power: -${:.0f}C", powerBill);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
            ctx.ui.toastTimer = 4.2f;
            audio.PlaySadTrombone();
        } else {
            const double gradeMult = GetShiftGradeMultiplier(grade);
            const double careerBonus = 1.0 + static_cast<double>(std::max(0, ctx.campaign.chapter - 1)) * 0.10;
            const double standupMult = (econ.bossStandupBonusTimer > 0.0f) ? 1.15 : 1.0;
            const double retainer = diff.shiftRetainerPersonal * careerBonus;
            // Conserve corp->personal transfer: scale share by grade BEFORE deducting from Company Money!
            const double gradedShare = std::round(econ.shiftRevenueAccum * static_cast<double>(econ.salaryRateFraction) * gradeMult);
            const double corpShare = std::min(std::max(0.0, ctx.economy.companyMoney - 60.0), gradedShare);
            ctx.economy.companyMoney = std::max(0.0, ctx.economy.companyMoney - corpShare);
            const double totalPay = std::round((retainer * gradeMult + corpShare) * standupMult);
            ctx.economy.personalMoney += totalPay;
            econ.lastShiftPayout = totalPay;
            econ.shiftRevenueAccum = 0.0;
            econ.shiftActionCount = 0;
            econ.shiftPerformanceScore = 0.0f;
            if (grade == 'S') {
                AddNpcBondXp(ctx, NpcBondId::MR_HALE, 15, audio, true);
            }
            ctx.ui.toastText = fmt::format("Shift Pay [Grade {}{}]: +${:.0f} Pers  |  Utility Bill: -${:.0f} Corp",
                                           grade, missedStandup ? " - Brief Hale!" : "", totalPay, powerBill);
            ctx.ui.toastColor = (grade == 'S' || grade == 'A')
                                ? TextureStyleSpec::SCHEM_GREEN
                                : TextureStyleSpec::UI_AMBER_BTN;
            ctx.ui.toastTimer = 4.0f;
            audio.PlayCoin();
        }
    }

    // Home / Family Rent cycle + Compounding +$25 Late Rent Fee! (Waived forever at Dream Home Tier 4!)
    if (!ctx.campaign.mortgagePaidOff && econ.rentDueAmount > 0.5f) {
        econ.rentTimerSec -= dt;
        if (econ.rentTimerSec <= 0.0f) {
            if (!econ.rentOverdue) {
                econ.rentOverdue = true;
                econ.familyHappiness = std::max(0.0f, econ.familyHappiness - 8.0f);
                PushFamilyMsg(econ, GetSpouseDisplayName(ctx.profile),
                              fmt::format("Rent & Utilities (${:.0f} Pers) are due! Open Family Phone [P].", econ.rentDueAmount),
                              false);
                PushNotification(ctx, "Rent & Utilities Due",
                                 fmt::format("${:.0f} Pers due - open Family Phone [P]", econ.rentDueAmount),
                                 TextureStyleSpec::SCHEM_AMBER, 3, 5.0f);
                audio.PlayAlert();
            } else {
                // Compounding +$25 late fee when overdue rent goes unpaid!
                const float lateAdd = std::round(25.0f * diff.penaltyMult);
                econ.lateRentFees += lateAdd;
                econ.rentDueAmount += lateAdd;
                econ.familyHappiness = std::max(0.0f, econ.familyHappiness - 14.0f);
                AddNpcBondXp(ctx, NpcBondId::MAYA, -15, audio, true);
                PushFamilyMsg(econ, GetSpouseDisplayName(ctx.profile),
                              fmt::format("Landlord slapped a +${:.0f} LATE FEE! Total due: ${:.0f} Pers!", lateAdd, econ.rentDueAmount),
                              false);
                ctx.ui.toastText = fmt::format("OVERDUE RENT LATE FEE (+${:.0f})! Total due: ${:.0f} Pers!", lateAdd, econ.rentDueAmount);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
                ctx.ui.toastTimer = 4.5f;
                audio.PlayHackerAlert();
            }
            econ.rentTimerSec = diff.rentPeriodSec;
        }
    } else {
        econ.rentOverdue = false;
    }
}

// ============================================================================
// 5-SLOT PLAYER BACKPACK INVENTORY ([1]-[5] HOTBAR)
// ============================================================================
const InventoryItemSpec& GetInventoryItemSpec(InventoryItemKind kind) {
    static constexpr std::array<InventoryItemSpec, static_cast<size_t>(InventoryItemKind::COUNT)> kSpecs = {{
        {InventoryItemKind::NONE,             "Empty Slot",         "",      "Empty backpack slot",                          6,  false, false, false,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f},
        {InventoryItemKind::WATER_BOTTLE,     "Sparkling Water",    "H2O",   "+10 Food, +14 Energy, +5 Mood",                8,  true,  false, false, 10.0f, 14.0f,  5.0f,  0.0f,  0.0f},
        {InventoryItemKind::CHIPS_BAG,        "Sea-Salt Chips",     "CHIPS", "+26 Food, +6 Energy, +6 Mood",                 6,  false, false, false, 26.0f,  6.0f,  6.0f,  0.0f,  0.0f},
        {InventoryItemKind::ENERGY_DRINK,     "VoltCharge Energy",  "VOLT",  "+32 Energy, +8 Mood, 30s Sprint Boost",        8,  true,  false, false,  0.0f, 32.0f,  8.0f,  0.0f, 30.0f},
        {InventoryItemKind::ICED_ESPRESSO,    "Iced Espresso",      "JAVA",  "+24 Energy, +9 Mood, 35s Speed Boost",         8,  true,  false, false,  0.0f, 24.0f,  9.0f,  0.0f, 35.0f},
        {InventoryItemKind::MATCHA_LATTE,     "Matcha Latte",       "TEA",   "+28 Energy, +14 Mood, -12 Stress, 35s Boost",  8,  true,  false, false,  0.0f, 28.0f, 14.0f, 12.0f, 35.0f},
        {InventoryItemKind::CROISSANT,        "Butter Croissant",   "BUN",   "+30 Food, +14 Energy, +10 Mood",               6,  false, false, false, 30.0f, 14.0f, 10.0f,  0.0f,  0.0f},
        {InventoryItemKind::TRAIL_MIX,        "Protein Trail Mix",  "MIX",   "+32 Food, +10 Energy, +8 Mood",                6,  false, false, false, 32.0f, 10.0f,  8.0f,  0.0f,  0.0f},
        {InventoryItemKind::BENTO_BOX,        "Hot Diner Bento",    "BENTO", "+50 Food, +20 Energy, +12 Mood",               9,  false, false, false, 50.0f, 20.0f, 12.0f,  0.0f,  0.0f},
        {InventoryItemKind::HOME_STIR_FRY,    "Home Stir-Fry Box",  "LUNCH", "+58 Food, +24 Energy, +18 Mood",               9,  false, false, false, 58.0f, 24.0f, 18.0f,  0.0f,  0.0f},
        {InventoryItemKind::TAKEOUT_RAMEN,    "Takeout Ramen Gift", "RAMEN", "Use at Home: +22 Maya Bond & +16 Family!",     5,  false, false, true,  35.0f, 15.0f, 14.0f,  0.0f,  0.0f},
        {InventoryItemKind::CAT_TREATS,       "Salmon Cat Treats",  "TREAT", "Feed Bit in Datacenter: +35 Bit Bond & +15 Mood",5,  false, false, true,   0.0f,  0.0f, 15.0f,  6.0f,  0.0f},
        {InventoryItemKind::PORTABLE_AIR_CAN, "Portable Air Can",   "AIR",   "In Datacenter: -45% Dust & -6C Rack Temp!",   13,  false, true,  false,  0.0f,  0.0f,  4.0f,  0.0f,  0.0f},
        {InventoryItemKind::POCKET_FUSE,      "Pocket Fuse",        "FUSE",  "Adds +1 Spare Breaker Fuse immediately!",     14,  false, true,  false,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f},
        {InventoryItemKind::POCKET_PASTE,     "Pocket Paste Tube",  "PASTE", "Adds +1 Thermal Paste & cools rack -8C!",     13,  false, true,  false,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f}
    }};
    const int idx = std::clamp(static_cast<int>(kind), 0, static_cast<int>(InventoryItemKind::COUNT) - 1);
    return kSpecs[static_cast<size_t>(idx)];
}

int CountInventoryUsedSlots(const GameContext& ctx) {
    int n = 0;
    for (const auto& sl : ctx.tech.inventory) {
        if (sl.kind != InventoryItemKind::NONE && sl.count > 0) ++n;
    }
    return n;
}

bool HasFreeInventorySlot(const GameContext& ctx) {
    return CountInventoryUsedSlots(ctx) < kMaxInventorySlots;
}

bool AddItemToInventory(GameContext& ctx, InventoryItemKind kind, const AudioBank& audio, bool silent) {
    if (kind == InventoryItemKind::NONE) return false;
    for (int i = 0; i < kMaxInventorySlots; ++i) {
        auto& sl = ctx.tech.inventory[static_cast<size_t>(i)];
        if (sl.kind == InventoryItemKind::NONE || sl.count <= 0) {
            sl.kind = kind;
            sl.count = 1;
            ctx.tech.selectedInvSlot = i;
            if (!silent) {
                audio.PlayBagPickup();
                const auto& sp = GetInventoryItemSpec(kind);
                ctx.ui.toastText = fmt::format("Pocketed {} in Slot [{}] (Press {} or click to use!)", sp.name, i + 1, i + 1);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
                ctx.ui.toastTimer = 2.8f;
            }
            return true;
        }
    }
    if (!silent) {
        audio.PlayErrorBuzz();
        ctx.ui.toastText = "Backpack Full (5/5)! Press [1]-[5] to use an item or Right-Click to drop.";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 3.0f;
    }
    return false;
}

bool UseInventorySlot(GameContext& ctx, int slotIdx, const AudioBank& audio) {
    if (slotIdx < 0 || slotIdx >= kMaxInventorySlots) return false;
    ctx.tech.selectedInvSlot = slotIdx;
    auto& sl = ctx.tech.inventory[static_cast<size_t>(slotIdx)];
    if (sl.kind == InventoryItemKind::NONE || sl.count <= 0) {
        audio.PlaySlotSwitch();
        return false;
    }

    const InventoryItemKind k = sl.kind;
    const auto& sp = GetInventoryItemSpec(k);

    if (k == InventoryItemKind::PORTABLE_AIR_CAN) {
        if (ctx.world.activeScene != SceneId::INTERIOR_DATACENTER) {
            audio.PlayErrorBuzz();
            ctx.ui.toastText = "Step inside the AI Datacenter to blast rack dust with Portable Air Can!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 2.8f;
            return false;
        }
        ctx.server.dustLevel = std::max(0.0f, ctx.server.dustLevel - 0.45f);
        ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 4.0f, ctx.server.currentTempC - 6.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + sp.mood);
        RecordPlayerAction(ctx, 14.0f);
        audio.PlayAirBlast();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 24.0f},
                               WorldState::ParticleKind::SPARKLE, 4);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 42.0f},
                               "-45% DUST & -6C!", TextureStyleSpec::SCHEM_TAB_CYAN);
        ctx.ui.toastText = "Used Portable Air Can: Blasted -45% Radiator Dust & cooled rack -6C!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
        ctx.ui.toastTimer = 2.8f;
    } else if (k == InventoryItemKind::POCKET_FUSE) {
        ctx.server.spareFuses += 1;
        audio.PlayCircuitSnap();
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 40.0f},
                               "+1 SPARE FUSE!", TextureStyleSpec::SCHEM_AMBER);
        ctx.ui.toastText = fmt::format("Loaded Pocket Fuse -> {} Spare Fuses stocked!", ctx.server.spareFuses);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.6f;
    } else if (k == InventoryItemKind::POCKET_PASTE) {
        ctx.server.thermalPasteTubes += 1;
        if (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) {
            ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 5.0f, ctx.server.currentTempC - 8.0f);
        }
        audio.PlayPasteSquirt();
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 40.0f},
                               "+1 PASTE TUBE!", TextureStyleSpec::SCHEM_BLUE);
        ctx.ui.toastText = fmt::format("Unpacked Pocket Paste -> {} Paste Tubes stocked!", ctx.server.thermalPasteTubes);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.6f;
    } else if (k == InventoryItemKind::CAT_TREATS) {
        if (ctx.world.activeScene != SceneId::INTERIOR_DATACENTER) {
            audio.PlayErrorBuzz();
            ctx.ui.toastText = "Bring Salmon Cat Treats into the Datacenter to feed Bit!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 2.8f;
            return false;
        }
        if (ctx.world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK) {
            ctx.world.bitMode = WorldState::BitMischiefMode::LOUNGE;
            ctx.world.bitMischiefTimer = 85.0f;
            for (auto& npc : ctx.world.npcs) {
                if (npc.scene == SceneId::INTERIOR_DATACENTER && npc.role == NpcRole::SERVER_CAT) {
                    TriggerEntityBounce(ctx.world, npc.id, true, 0.38f);
                    npc.pos = npc.homePos;
                    break;
                }
            }
            ctx.world.catHappyTimer = 9.0f;
            ctx.tech.catPetsCount += 1;
            ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 4.0f, ctx.server.currentTempC - 10.0f);
            ctx.economy.personalMoney += 20.0;
            ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 20.0f);
            ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 10.0f);
            AddNpcBondXp(ctx, NpcBondId::BIT_CAT, 45, audio);
            RecordPlayerAction(ctx, 18.0f);
            NotifyCatPetted(ctx, audio);
            audio.PlayCatMrrp();
            audio.PlayCoin();
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 26.0f},
                                   WorldState::ParticleKind::HEART, 6);
            SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f},
                                   "SALMON BRIBE ACCEPTED!", 3.0f, {255, 228, 230, 255}, TextureStyleSpec::SCHEM_GREEN);
            ctx.ui.toastText = "Salmon Bribe coaxed Bit off the Rack! +$20 Pers, +20 Mood, +45 Bit Bond & -10C!";
            ctx.ui.toastColor = {255, 168, 206, 255};
            ctx.ui.toastTimer = 3.6f;
        } else {
            ctx.world.catHappyTimer = 8.0f;
            ctx.tech.catPetsCount += 1;
            ctx.tech.mood = std::min(100.0f, ctx.tech.mood + sp.mood);
            ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - sp.stressRelief);
            AddNpcBondXp(ctx, NpcBondId::BIT_CAT, 35, audio);
            NotifyCatPetted(ctx, audio);
            audio.PlayCatPurr();
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 26.0f},
                                   WorldState::ParticleKind::HEART, 5);
            SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                                   "BIT LOVED IT! +35 BOND", {255, 168, 206, 255});
            ctx.ui.toastText = "Fed Salmon Cat Treats to Bit! +35 Bit Bond, +15 Mood!";
            ctx.ui.toastColor = {255, 168, 206, 255};
            ctx.ui.toastTimer = 3.2f;
        }
    } else if (k == InventoryItemKind::TAKEOUT_RAMEN) {
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + sp.hunger);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + sp.energy);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + sp.mood);
        const bool atHome = (ctx.world.activeScene == SceneId::INTERIOR_HOME);
        const float famAdd = atHome ? 16.0f : 8.0f;
        const int mayaXp = atHome ? 24 : 10;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + famAdd);
        AddNpcBondXp(ctx, NpcBondId::MAYA, mayaXp, audio);
        audio.PlayEatCrunch();
        const std::string spName = GetSpouseDisplayName(ctx.profile);
        if (atHome) {
            RecordHomeVisitHarmony(ctx, audio, true);
            PushFamilyMsg(ctx.economy, spName, "Warm takeout ramen right at home?! You're the best!", true);
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 28.0f},
                                   WorldState::ParticleKind::HEART, 5);
            ctx.ui.toastText = fmt::format("Shared Takeout Ramen with {} at Home! +24 Bond, +16 Family & Home Harmony!", spName);
        } else {
            ctx.ui.toastText = fmt::format("Ate Takeout Ramen on shift (+35 Food, +15 Energy). Tip: Share with {} at Home for 2x Bond!", spName);
        }
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.2f;
    } else {
        // Food or Drink consumable!
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + sp.hunger);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + sp.energy);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + sp.mood);
        if (sp.stressRelief > 0.0f) {
            ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - sp.stressRelief);
        }
        if (sp.isDrink) audio.PlayDrinkSip();
        else audio.PlayEatCrunch();
        ctx.tech.eatEmoteTimer = 1.6f;
        if (sp.speedBoostSec > 0.0f) {
            RegisterCaffeineIntake(ctx, sp.speedBoostSec, audio);
        }
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 28.0f},
                               WorldState::ParticleKind::SPARKLE, 3);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                               fmt::format("USED {}!", sp.shortTag), TextureStyleSpec::SCHEM_GREEN);
        if (ctx.tech.caffeineJitterTimer <= 21.5f) {
            ctx.ui.toastText = fmt::format("Enjoyed {}: {}!", sp.name, sp.effectDesc);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 2.6f;
        }
    }

    sl.kind = InventoryItemKind::NONE;
    sl.count = 0;
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    return true;
}

bool DropInventorySlot(GameContext& ctx, int slotIdx, const AudioBank& audio) {
    if (slotIdx < 0 || slotIdx >= kMaxInventorySlots) return false;
    auto& sl = ctx.tech.inventory[static_cast<size_t>(slotIdx)];
    if (sl.kind == InventoryItemKind::NONE || sl.count <= 0) return false;
    const std::string name = GetInventoryItemSpec(sl.kind).name;
    sl.kind = InventoryItemKind::NONE;
    sl.count = 0;
    audio.PlaySlotSwitch();
    ctx.ui.toastText = fmt::format("Dropped {} from Slot [{}].", name, slotIdx + 1);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
    ctx.ui.toastTimer = 2.0f;
    return true;
}

bool BuyCatTreats(GameContext& ctx, const AudioBank& audio) {
    if (!HasFreeInventorySlot(ctx)) {
        audio.PlayErrorBuzz();
        ctx.ui.toastText = "Backpack Full (5/5)! Use [1]-[5] or Right-Click a slot before buying Cat Treats.";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.8f;
        return false;
    }
    if (!SpendPersonal(ctx, 6.0, audio)) return false;
    audio.PlayCashRegister();
    AddItemToInventory(ctx, InventoryItemKind::CAT_TREATS, audio, false);
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 6, audio, true);
    return true;
}

bool BuyPortableAirCan(GameContext& ctx, const AudioBank& audio) {
    if (!HasFreeInventorySlot(ctx)) {
        audio.PlayErrorBuzz();
        ctx.ui.toastText = "Backpack Full (5/5)! Free a slot before buying a Portable Air Can.";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.8f;
        return false;
    }
    const double cost = 14.0;
    if (ctx.economy.companyMoney + 0.001 < cost) {
        audio.PlayErrorBuzz();
        ctx.ui.toastText = "Need $14 Company Money for a Portable Air Can!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    ctx.economy.companyMoney -= cost;
    audio.PlayCashRegister();
    AddItemToInventory(ctx, InventoryItemKind::PORTABLE_AIR_CAN, audio, false);
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 6, audio, true);
    return true;
}

bool BuyFoodOrDrink(GameContext& ctx, int itemId, const AudioBank& audio) {
    auto applySamCoupon = [&](double basePrice) -> double {
        return ctx.economy.samDiscountActive ? std::round(basePrice * 0.80) : basePrice;
    };
    if (itemId == 0) {
        const double price = applySamCoupon(8.0);
        if (!SpendPersonal(ctx, price, audio)) return false;
        ctx.economy.samDiscountActive = false;
        audio.PlayCashRegister();
        if (AddItemToInventory(ctx, InventoryItemKind::ICED_ESPRESSO, audio, false)) return true;
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 24.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 9.0f);
        audio.PlayDrinkSip();
        RegisterCaffeineIntake(ctx, 35.0f, audio);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        if (ctx.tech.caffeineJitterTimer <= 21.5f) {
            ctx.ui.toastText = "Bag Full (5/5) -> Drank Iced Espresso now (+24 Energy, 35s Boost)!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 2.6f;
        }
        return true;
    }
    if (itemId == 1) {
        const double price = applySamCoupon(14.0);
        if (!SpendPersonal(ctx, price, audio)) return false;
        ctx.economy.samDiscountActive = false;
        audio.PlayCashRegister();
        if (AddItemToInventory(ctx, InventoryItemKind::BENTO_BOX, audio, false)) return true;
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 50.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 20.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
        audio.PlayEatCrunch();
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Bag Full (5/5) -> Ate Hot Diner Bento now (+50 Food, +20 Energy)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
        return true;
    }
    if (itemId == 2) {
        const double price = applySamCoupon(22.0);
        if (!SpendPersonal(ctx, price, audio)) return false;
        ctx.economy.samDiscountActive = false;
        audio.PlayCashRegister();
        ctx.economy.groceriesStock += 2;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 10.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
        PushFamilyMsg(ctx.economy, GetSpouseDisplayName(ctx.profile), "Thanks for stocking the fridge with fresh groceries!", true);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 12, audio);
        AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 8, audio, true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = fmt::format("Family Groceries (${:.0f} Pers): +2 Pantry Stock & +10 Family Happiness!", price);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        return true;
    }
    if (itemId == 3) {
        const double price = applySamCoupon(10.0);
        if (!SpendPersonal(ctx, price, audio)) return false;
        ctx.economy.samDiscountActive = false;
        audio.PlayCashRegister();
        if (AddItemToInventory(ctx, InventoryItemKind::TRAIL_MIX, audio, false)) return true;
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 32.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 10.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
        audio.PlayEatCrunch();
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = "Bag Full (5/5) -> Ate Protein Trail Mix now (+32 Food)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.6f;
        return true;
    }
    if (itemId == 4) {
        const double price = applySamCoupon(16.0);
        if (!SpendPersonal(ctx, price, audio)) return false;
        ctx.economy.samDiscountActive = false;
        audio.PlayCashRegister();
        ctx.economy.groceriesStock += 1;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 8.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        PushFamilyMsg(ctx.economy, GetSpouseDisplayName(ctx.profile), "This artisan coffee roast smells amazing at home!", true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = fmt::format("Fresh Roast Coffee Tin (${:.0f} Pers): +1 Pantry, +8 Family, +10 Mood!", price);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
        return true;
    }
    return false;
}

bool BuyDinerMeal(GameContext& ctx, int itemId, const AudioBank& audio) {
    struct DinerSpec { double price; float hunger; float energy; float mood; int fam; const char* name; InventoryItemKind bagKind; };
    static constexpr DinerSpec kMeals[4] = {
        {14.0, 52.0f, 20.0f, 12.0f,  0, "Hot Diner Bento Plate", InventoryItemKind::BENTO_BOX},
        {11.0, 40.0f, 14.0f, 10.0f,  0, "Crispy Hash & Omelet",  InventoryItemKind::BENTO_BOX},
        {18.0, 68.0f, 24.0f, 16.0f,  0, "Chef's Teriyaki Bowl",  InventoryItemKind::HOME_STIR_FRY},
        {24.0, 35.0f, 15.0f, 14.0f, 12, "Family Takeout Ramen",  InventoryItemKind::TAKEOUT_RAMEN}
    };
    if (itemId < 0 || itemId >= 4) return false;
    const DinerSpec& m = kMeals[itemId];
    const double effPrice = ctx.economy.samDiscountActive ? std::round(m.price * 0.80) : m.price;
    if (!SpendPersonal(ctx, effPrice, audio)) return false;
    ctx.economy.samDiscountActive = false;
    audio.PlayCashRegister();
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 8, audio, true);
    if (AddItemToInventory(ctx, m.bagKind, audio, false)) {
        return true;
    }
    // Bag full fallback: enjoy fresh at the diner counter!
    ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + m.hunger);
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + m.energy);
    ctx.tech.mood   = std::min(100.0f, ctx.tech.mood + m.mood);
    audio.PlayEatCrunch();
    if (m.fam > 0) {
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + static_cast<float>(m.fam));
        PushFamilyMsg(ctx.economy, GetSpouseDisplayName(ctx.profile), "Thanks for bringing home warm diner ramen!", true);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 16, audio);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    ctx.ui.toastText = fmt::format("Bag Full -> Ate {} at counter (+{:.0f} Food, +{:.0f} Energy)!", m.name, m.hunger, m.energy);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 2.8f;
    return true;
}

bool BuyEspressoItem(GameContext& ctx, int itemId, const AudioBank& audio) {
    struct CafeSpec { double price; float hunger; float energy; float mood; float stress; float boost; const char* name; InventoryItemKind bagKind; };
    static constexpr CafeSpec kCafe[4] = {
        { 7.0,  0.0f, 24.0f,  9.0f,  0.0f, 35.0f, "Double Shot Espresso",     InventoryItemKind::ICED_ESPRESSO},
        { 9.0,  0.0f, 28.0f, 14.0f, 12.0f, 35.0f, "Ceremonial Matcha Latte",  InventoryItemKind::MATCHA_LATTE},
        { 8.0, 30.0f, 14.0f, 10.0f,  0.0f,  0.0f, "Warm Butter Croissant",    InventoryItemKind::CROISSANT},
        {13.0, 34.0f, 34.0f, 16.0f,  8.0f, 45.0f, "Cold Brew & Muffin Combo", InventoryItemKind::MATCHA_LATTE}
    };
    if (itemId < 0 || itemId >= 4) return false;
    const CafeSpec& c = kCafe[itemId];
    const bool freeComp = (GetNpcHeartLevel(ctx, NpcBondId::MERCHANTS) >= 4 && !ctx.campaign.freeEspressoUsedToday);
    const double effPrice = GetEffectiveEspressoCost(ctx, itemId);
    if (effPrice > 0.0) {
        if (!SpendPersonal(ctx, effPrice, audio)) return false;
        ctx.economy.samDiscountActive = false;
    } else if (freeComp) {
        ctx.campaign.freeEspressoUsedToday = true;
    }
    audio.PlayCashRegister();
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 8, audio, true);
    if (itemId == 3) {
        // Combo includes a warm muffin enjoyed immediately (+34 Food, +6 Mood) + chilled drink stowed in Backpack!
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + c.hunger);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
        audio.PlayEatCrunch();
        if (AddItemToInventory(ctx, c.bagKind, audio, false)) {
            RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
            ctx.ui.toastText = fmt::format("{} (+{:.0f} Food from muffin, drink stowed in Backpack!)", c.name, c.hunger);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 3.0f;
            return true;
        }
    } else if (AddItemToInventory(ctx, c.bagKind, audio, false)) {
        return true;
    }
    if (itemId != 3) ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + c.hunger);
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + c.energy);
    ctx.tech.mood   = std::min(100.0f, ctx.tech.mood + ((itemId == 3) ? std::max(0.0f, c.mood - 6.0f) : c.mood));
    if (c.stress > 0.0f) ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - c.stress);
    audio.PlayDrinkSip();
    if (c.boost > 0.0f) RegisterCaffeineIntake(ctx, c.boost, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
    if (ctx.tech.caffeineJitterTimer <= 21.5f) {
        ctx.ui.toastText = fmt::format("Bag Full -> Enjoyed {} at patio (+{:.0f} Energy)!", c.name, c.energy);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
    }
    return true;
}

bool BuyVendingItem(GameContext& ctx, int itemId, const AudioBank& audio) {
    struct VendSpec { double price; float hunger; float energy; float mood; float boost; const char* name; InventoryItemKind bagKind; };
    static constexpr VendSpec kSpecs[4] = {
        {4.0, 10.0f, 14.0f,  5.0f,  0.0f, "Sparkling Water",    InventoryItemKind::WATER_BOTTLE},
        {6.0, 26.0f,  6.0f,  6.0f,  0.0f, "Sea-Salt Chips",     InventoryItemKind::CHIPS_BAG},
        {7.0,  0.0f, 32.0f,  8.0f, 30.0f, "VoltCharge Energy",  InventoryItemKind::ENERGY_DRINK},
        {9.0, 40.0f, 16.0f, 10.0f,  0.0f, "Chilled Bento Pack", InventoryItemKind::BENTO_BOX}
    };
    if (itemId < 0 || itemId >= 4) return false;
    // Never lose a previously stuck item if player buys another item first
    FlushStuckVendingItemSafe(ctx, audio);

    const VendSpec& sp = kSpecs[itemId];
    if (ctx.economy.personalMoney + 0.001 < sp.price) {
        audio.PlayErrorBuzz();
        ctx.ui.vendingLastFailed = true;
        ctx.ui.vendingLastDispensed = fmt::format("Insufficient Personal Funds! Need ${:.0f} Pers for {}.",
                                                  sp.price, sp.name);
        ctx.ui.toastText = ctx.ui.vendingLastDispensed;
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    ctx.economy.personalMoney -= sp.price;
    ctx.ui.vendingPurchaseCount += 1;
    ctx.ui.vendingLastFailed = false;

    // v3.1 Comedic Stuck Vending Coil! (Starts on purchase #2+ so 1st purchase always drops cleanly!)
    if (ctx.ui.vendingPurchaseCount >= 2 && (ctx.ui.vendingPurchaseCount % 3 == 2)) {
        ctx.ui.vendingItemStuck = true;
        ctx.ui.vendingStuckKind = sp.bagKind;
        ctx.ui.vendingStuckName = sp.name;
        ctx.ui.vendingShakeAnimTimer = 0.25f;
        audio.PlayBoing();
        ctx.ui.vendingLastDispensed = fmt::format("STUCK ON COIL B4! {} is dangling (-${:.0f} Pers) - SHAKE MACHINE!",
                                                  sp.name, sp.price);
        ctx.ui.toastText = fmt::format("{} jammed on the vending spiral! Hit SHAKE MACHINE! [SPACE]!", sp.name);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 3.2f;
        return true;
    }

    audio.PlayVending();
    if (AddItemToInventory(ctx, sp.bagKind, audio, true)) {
        ctx.ui.vendingLastDispensed = fmt::format("Dispensed & Pocketed {} in Backpack (-${:.0f} Pers)", sp.name, sp.price);
        ctx.ui.toastText = fmt::format("Pocketed {} (${:.0f} Pers) - Press [1]-[5] to use anytime!", sp.name, sp.price);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
        ctx.ui.toastTimer = 2.8f;
        return true;
    }
    ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + sp.hunger);
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + sp.energy);
    ctx.tech.mood   = std::min(100.0f, ctx.tech.mood + sp.mood);
    if (sp.hunger > 0.0f) audio.PlayEatCrunch();
    else audio.PlayDrinkSip();
    if (sp.boost > 0.0f) RegisterCaffeineIntake(ctx, sp.boost, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    ctx.ui.vendingLastDispensed = fmt::format("Bag Full -> Consumed {} immediately (-${:.0f} Pers)", sp.name, sp.price);
    if (ctx.tech.caffeineJitterTimer <= 21.5f) {
        ctx.ui.toastText = fmt::format("{} (${:.0f} Pers): +{:.0f} Food, +{:.0f} Energy, +{:.0f} Mood!",
                                       sp.name, sp.price, sp.hunger, sp.energy, sp.mood);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.8f;
    }
    return true;
}

bool BuyHardwareCrateDelivery(GameContext& ctx, const AudioBank& audio) {
    float mult = GetFinalUpgradeCostMultiplier(ctx);
    if (GetNpcHeartLevel(ctx, NpcBondId::MERCHANTS) >= 2) mult *= 0.88f; // Bulk Merchant Bond discount!
    const double cratePrice = std::round(static_cast<double>(GetEffectiveUpgradeCost(125.0f, ctx.profile.difficulty)) * mult);
    if (ctx.economy.companyMoney + 0.001 < cratePrice) {
        ctx.ui.toastText = fmt::format("Need ${:.0f} Company Money to dispatch a Server Core Crate!", cratePrice);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        audio.PlayAlert();
        return false;
    }
    ctx.economy.companyMoney -= cratePrice;
    const float eta = (GetNpcHeartLevel(ctx, NpcBondId::MERCHANTS) >= 3) ? 2.8f : 4.5f;
    const int targetCl = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
    ctx.server.inTransitOrders.push_back({
        PendingUpgradeKind::INSTALL_CRATE,
        targetCl,
        "Bulk Server Core Crate",
        eta
    });
    TriggerCourierDelivery(ctx, "Bulk Server Core Crate");
    RecordPlayerAction(ctx, 10.0f);
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 14, audio);
    audio.PlayCoin();
    PushNotification(ctx, "Crate Dispatched",
                     fmt::format("Core Crate (${:.0f} Corp) -> ETA {:.0f}s to Drop Mat", cratePrice, eta),
                     TextureStyleSpec::SCHEM_BLUE, 1, 4.0f);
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
        AddNpcBondXp(ctx, NpcBondId::MR_HALE, 14, audio);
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

void SpawnWorldSpeechBubble(WorldState& world, SceneId scene, sf::Vector2f worldPos,
                            const std::string& text, float durationSec,
                            sf::Color bg, sf::Color border) {
    if (text.empty()) return;
    if (world.speechBubbles.size() >= 4) {
        world.speechBubbles.erase(world.speechBubbles.begin());
    }
    WorldState::WorldSpeechBubble b;
    b.scene = scene;
    b.pos = worldPos;
    b.text = text;
    b.bgColor = bg;
    b.borderColor = border;
    b.textColor = TextureStyleSpec::UI_INK;
    b.maxLife = std::max(1.2f, durationSec);
    b.life = b.maxLife;
    world.speechBubbles.push_back(b);
}

void TriggerEntityBounce(WorldState& world, int entityId, bool isNpc, float durationSec) {
    world.bounceEntityId = entityId;
    world.bounceIsNpc = isNpc;
    world.bounceTimer = std::max(0.12f, durationSec);
}

void RegisterCaffeineIntake(GameContext& ctx, float boostSec, const AudioBank& audio) {
    ctx.tech.caffeineStacks = std::min(4, ctx.tech.caffeineStacks + 1);
    ctx.tech.coffeeBoostTimer = std::max(ctx.tech.coffeeBoostTimer, boostSec);
    ctx.tech.caffeineCrashTimer = 0.0f;
    if (ctx.tech.caffeineStacks >= 2) {
        ctx.tech.caffeineJitterTimer = 22.0f;
        ctx.tech.caffeineQuipTimer = 1.6f;
        ctx.tech.stamina = ctx.tech.maxStamina;
        audio.PlayFlowChime(4);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 28.0f},
                               WorldState::ParticleKind::SPARKLE, 6);
        SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f},
                               "TURBO JITTERS!! +20% SPD!", 3.0f,
                               {254, 243, 199, 255}, TextureStyleSpec::SCHEM_AMBER);
        ctx.ui.toastText = "OVER-CAFFEINATED TURBO JITTERS! +20% Walk & Work Speed + Full Stamina (22s)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 3.6f;
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
}

void FlushStuckVendingItemSafe(GameContext& ctx, const AudioBank& audio) {
    if (!ctx.ui.vendingItemStuck || ctx.ui.vendingStuckKind == InventoryItemKind::NONE) return;
    const InventoryItemKind kind = ctx.ui.vendingStuckKind;
    const std::string name = ctx.ui.vendingStuckName;
    ctx.ui.vendingItemStuck = false;
    ctx.ui.vendingStuckKind = InventoryItemKind::NONE;
    ctx.ui.vendingStuckName.clear();
    if (!AddItemToInventory(ctx, kind, audio, true)) {
        const auto& sp = GetInventoryItemSpec(kind);
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + sp.hunger);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + sp.energy);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + sp.mood);
    }
    ctx.ui.vendingLastDispensed = fmt::format("{} finally dropped loose into your hands!", name);
}

bool ShakeStuckVendingMachine(GameContext& ctx, const AudioBank& audio) {
    if (!ctx.ui.vendingItemStuck || ctx.ui.vendingStuckKind == InventoryItemKind::NONE) return false;
    const InventoryItemKind stuckKind = ctx.ui.vendingStuckKind;
    const std::string stuckName = ctx.ui.vendingStuckName;
    ctx.ui.vendingItemStuck = false;
    ctx.ui.vendingStuckKind = InventoryItemKind::NONE;
    ctx.ui.vendingStuckName.clear();
    ctx.ui.vendingShakeAnimTimer = 0.48f;
    ctx.world.cameraShake = std::max(ctx.world.cameraShake, 4.5f);
    audio.PlayPercussiveBonk();

    // Always deliver the item the player paid for!
    const bool pocketedPaid = AddItemToInventory(ctx, stuckKind, audio, true);
    if (!pocketedPaid) {
        const auto& sp = GetInventoryItemSpec(stuckKind);
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + sp.hunger);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + sp.energy);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + sp.mood);
    }

    // 75% Bonus Snack Jackpot vs 25% goofy tilt alarm!
    const bool jackpot = ((ctx.ui.vendingPurchaseCount + ctx.economy.dayNumber) % 4 != 0);
    if (jackpot) {
        const InventoryItemKind bonusKind = (ctx.ui.vendingPurchaseCount % 2 == 0)
                                          ? InventoryItemKind::CHIPS_BAG
                                          : InventoryItemKind::WATER_BOTTLE;
        const auto& bSpec = GetInventoryItemSpec(bonusKind);
        const bool pocketedBonus = AddItemToInventory(ctx, bonusKind, audio, true);
        if (!pocketedBonus) {
            ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + bSpec.hunger);
            ctx.tech.energy = std::min(100.0f, ctx.tech.energy + bSpec.energy);
            ctx.tech.mood = std::min(100.0f, ctx.tech.mood + bSpec.mood);
        }
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        audio.PlayFanfare();
        SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                               "JACKPOT! FREE BONUS SNACK!", 3.0f,
                               {220, 252, 231, 255}, TextureStyleSpec::SCHEM_GREEN);
        ctx.ui.vendingLastDispensed = pocketedBonus
            ? fmt::format("JACKPOT! Shook loose {} + FREE {}!", stuckName, bSpec.name)
            : fmt::format("JACKPOT! Shook loose {} + ate FREE {} on the spot!", stuckName, bSpec.name);
        ctx.ui.toastText = fmt::format("VENDING JACKPOT! Got {} + FREE {} (+10 Mood)!", stuckName, bSpec.name);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    } else {
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 5.0f);
        audio.PlayBoing();
        SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                               "BEEP! DO NOT TILT!", 2.8f,
                               {254, 243, 199, 255}, TextureStyleSpec::SCHEM_AMBER);
        ctx.ui.vendingLastDispensed = fmt::format("TILT ALARM! Got {}, machine indignantly beeped at you (+5 Mood).", stuckName);
        ctx.ui.toastText = fmt::format("Machine yelled 'TILT!' - still got your {} (+5 Mood)!", stuckName);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
    }
    ctx.ui.toastTimer = 3.2f;
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    return true;
}

bool InteractOfficePrinter(GameContext& ctx, const AudioBank& audio) {
    sf::Vector2f printerPos = {ctx.tech.pos.x, ctx.tech.pos.y - 28.0f};
    int printerPropId = -1;
    for (const auto& pr : ctx.world.props) {
        if (pr.scene == SceneId::INTERIOR_DATACENTER && pr.kind == PropKind::OFFICE_PRINTER) {
            printerPropId = pr.id;
            printerPos = {pr.visualRect.position.x + pr.visualRect.size.x * 0.5f, pr.visualRect.position.y + 6.0f};
            break;
        }
    }
    if (printerPropId >= 0) TriggerEntityBounce(ctx.world, printerPropId, false, 0.36f);

    if (ctx.world.printerJammed) {
        ctx.world.printerJammed = false;
        ctx.world.printerJamTimer = 115.0f;
        ctx.world.cameraShake = std::max(ctx.world.cameraShake, 4.0f);
        const double tip = (ctx.economy.homeHarmonyTimer > 0.0f) ? 18.0 : 16.0;
        ctx.economy.personalMoney += tip;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 10.0f);
        RecordPlayerAction(ctx, 10.0f);
        AddNpcBondXp(ctx, NpcBondId::MR_HALE, 8, audio, true);
        audio.PlayPercussiveBonk();
        audio.PlayCoin();
        SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_DATACENTER, printerPos, WorldState::ParticleKind::SPARKLE, 5);
        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {printerPos.x, printerPos.y - 18.0f},
                               "*WHACK* FIXED IT!", 2.8f, {220, 252, 231, 255}, TextureStyleSpec::SCHEM_GREEN);
        ctx.ui.toastText = fmt::format("Percussive Maintenance cured 'PC LOAD LETTER'! +${:.0f} Pers, +12 Mood, -10 Stress!", tip);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.4f;
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        return true;
    }

    if (ctx.world.printerMemoCooldown > 0.0f) {
        audio.PlayClick();
        ctx.ui.toastText = fmt::format("Office Printer is humming peacefully (next IT memo in {:.0f}s).", ctx.world.printerMemoCooldown);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 2.0f;
        return false;
    }
    ctx.world.printerMemoCooldown = 10.0f;
    static constexpr const char* kMemos[5] = {
        "HR MEMO: Please stop naming GPU clusters after snacks.",
        "IT POLICY #42: 'Have you tried turning it off and on again?'",
        "HALE MEMO: Synergy KPIs up 400%. Still nobody knows what synergy is.",
        "FACILITIES: Whoever fed Bit espresso, he is vibrating through drywall.",
        "SECURITY ALERT: 'Password123' is no longer compliant. Try 'Password124'."
    };
    const int mi = (static_cast<int>(ctx.simTime * 5.0) + ctx.economy.dayNumber) % 5;
    audio.PlayTicketPing();
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 3.0f);
    SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {printerPos.x, printerPos.y - 18.0f},
                           "*BZZZT* MEMO PRINTED!", 2.4f, TextureStyleSpec::UI_PARCHMENT, TextureStyleSpec::OUTLINE_PLUM);
    ctx.ui.toastText = kMemos[mi];
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 3.8f;
    return true;
}

void TriggerBitMischief(GameContext& ctx, WorldState::BitMischiefMode forceMode, const AudioBank& audio) {
    WorldState::BitMischiefMode mode = forceMode;
    if (mode == WorldState::BitMischiefMode::LOUNGE) {
        mode = WorldState::BitMischiefMode::LOAFING_ON_RACK;
    }
    ctx.world.bitMode = mode;
    ctx.world.bitMischiefTimer = 80.0f;
    ctx.world.bitQuipTimer = 5.0f;

    sf::Vector2f targetPos = {4.5f * 32.0f, 6.0f * 32.0f};
    if (mode == WorldState::BitMischiefMode::LOAFING_ON_RACK) {
        ctx.world.bitTargetCluster = 0;
        for (const auto& pr : ctx.world.props) {
            if (pr.scene == SceneId::INTERIOR_DATACENTER && pr.kind == PropKind::SERVER_RACK) {
                targetPos = {pr.visualRect.position.x + pr.visualRect.size.x * 0.5f,
                             pr.visualRect.position.y + pr.visualRect.size.y * 0.65f};
                ctx.world.bitTargetCluster = std::max(0, pr.clusterRef);
                break;
            }
        }
    } else {
        for (const auto& pr : ctx.world.props) {
            if (pr.scene == SceneId::INTERIOR_DATACENTER && pr.kind == PropKind::NOC_DESK) {
                targetPos = {pr.visualRect.position.x + pr.visualRect.size.x * 0.5f,
                             pr.visualRect.position.y + pr.visualRect.size.y * 0.55f};
                break;
            }
        }
    }

    for (auto& npc : ctx.world.npcs) {
        if (npc.scene == SceneId::INTERIOR_DATACENTER && npc.role == NpcRole::SERVER_CAT) {
            npc.pos = targetPos;
            npc.isMoving = false;
            TriggerEntityBounce(ctx.world, npc.id, true, 0.36f);
            break;
        }
    }
    audio.PlayCatMrrp();
    if (mode == WorldState::BitMischiefMode::LOAFING_ON_RACK) {
        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {targetPos.x, targetPos.y - 44.0f},
                               "*TOASTY LOAF* (+5.5C!)", 3.2f, {255, 241, 214, 255}, TextureStyleSpec::SCHEM_HEAT);
        ctx.ui.toastText = "BIT GREMLIN ALERT: Bit is loafing on the warm Server Rack (+5.5C)! Pet [E] or bribe with Cat Treats!";
    } else {
        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {targetPos.x, targetPos.y - 44.0f},
                               "jjjjjjjjjjj *TYPE*", 3.2f, {224, 242, 254, 255}, TextureStyleSpec::SCHEM_BLUE);
        ctx.ui.toastText = "BIT GREMLIN ALERT: Bit is typing on your NOC Keyboard! Scoop him up [E] at Admin Desk!";
    }
    ctx.ui.toastColor = {255, 168, 206, 255};
    ctx.ui.toastTimer = 4.0f;
}

bool ResolveBitKeyboardMischief(GameContext& ctx, const AudioBank& audio) {
    if (ctx.world.bitMode != WorldState::BitMischiefMode::TYPING_ON_KEYBOARD) return false;
    ctx.world.bitMode = WorldState::BitMischiefMode::LOUNGE;
    ctx.world.bitMischiefTimer = 85.0f;
    sf::Vector2f deskPos = {ctx.tech.pos.x, ctx.tech.pos.y - 26.0f};
    for (auto& npc : ctx.world.npcs) {
        if (npc.scene == SceneId::INTERIOR_DATACENTER && npc.role == NpcRole::SERVER_CAT) {
            deskPos = {npc.pos.x, npc.pos.y - 28.0f};
            TriggerEntityBounce(ctx.world, npc.id, true, 0.36f);
            npc.pos = npc.homePos;
            break;
        }
    }
    ctx.world.catHappyTimer = 5.0f;
    ctx.tech.catPetsCount += 1;
    audio.PlayCatMrrp();
    RecordPlayerAction(ctx, 12.0f);

    const bool neuralWeight = (ctx.tech.catPetsCount % 2 == 1);
    if (neuralWeight) {
        ctx.server.felineWeightBoostTimer = 30.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        AddNpcBondXp(ctx, NpcBondId::BIT_CAT, 18, audio);
        audio.PlayFanfare();
        SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_DATACENTER, deskPos, WorldState::ParticleKind::SPARKLE, 5);
        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {deskPos.x, deskPos.y - 16.0f},
                               "PAW OPTIMIZED! +10% $/TOK!", 3.2f, {220, 252, 231, 255}, TextureStyleSpec::SCHEM_GREEN);
        ctx.ui.toastText = "BIT ACCIDENTALLY OPTIMIZED NEURAL WEIGHTS! +10% Server $/TOK for 30s!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    } else {
        ctx.economy.personalMoney += 10.0;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
        AddNpcBondXp(ctx, NpcBondId::BIT_CAT, 16, audio);
        audio.PlayCoin();
        SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_DATACENTER, deskPos, WorldState::ParticleKind::HEART, 5);
        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, {deskPos.x, deskPos.y - 16.0f},
                               "EMAILED HALE: 'MEOW'!", 3.2f, {255, 228, 230, 255}, TextureStyleSpec::SCHEM_AMBER);
        ctx.ui.toastText = "Bit emailed 'meow' to Mr. Hale - Hale replied 'Bold Q3 vision!' (+$10 Pers, +12 Mood)!";
        ctx.ui.toastColor = {255, 168, 206, 255};
    }
    ctx.ui.toastTimer = 4.0f;
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    return true;
}

void RecordHomeVisitHarmony(GameContext& ctx, const AudioBank& audio, bool silent) {
    const bool curedHomesick = (ctx.economy.daysSinceHomeVisit >= 2);
    ctx.economy.daysSinceHomeVisit = 0;
    ctx.economy.homeHarmonyTimer = 180.0f;
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    if (!silent) {
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 28.0f},
                               WorldState::ParticleKind::HEART, 4);
        SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f},
                               curedHomesick ? "HOMESICK CURED! +15% TIPS!" : "HOME HARMONY! +15% TIPS!",
                               3.0f, {255, 228, 230, 255}, TextureStyleSpec::SCHEM_GREEN);
        if (curedHomesick) {
            audio.PlayHeal();
            ctx.ui.toastText = fmt::format("Visited {} at Home! Homesick Distraction cleared + 180s Home Harmony!", GetSpouseDisplayName(ctx.profile));
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 3.4f;
        }
    }
}

bool ResolveBossStandup(GameContext& ctx, bool choseSynergyPitch, const AudioBank& audio) {
    if (!ctx.economy.bossStandupPending && ctx.economy.lastStandupDay >= ctx.economy.dayNumber) {
        audio.PlayClick();
        ctx.ui.toastText = "Today's Executive CTO Standup is already logged with Mr. Hale!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.4f;
        return false;
    }
    ctx.economy.bossStandupPending = false;
    ctx.economy.lastStandupDay = ctx.economy.dayNumber;
    ctx.economy.personalMoney += 15.0;
    RecordPlayerAction(ctx, 14.0f);
    AddNpcBondXp(ctx, NpcBondId::MR_HALE, 15, audio);
    audio.PlayCoin();

    sf::Vector2f halePos = {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f};
    for (const auto& npc : ctx.world.npcs) {
        if (npc.scene == SceneId::INTERIOR_DATACENTER && npc.role == NpcRole::BOSS) {
            halePos = {npc.pos.x, npc.pos.y - 40.0f};
            TriggerEntityBounce(ctx.world, npc.id, true, 0.34f);
            break;
        }
    }

    if (choseSynergyPitch) {
        ctx.economy.bossStandupBonusTimer = 180.0f;
        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, halePos,
                               "LOVE THE SYNERGY! +15% PAY!", 3.2f,
                               {254, 243, 199, 255}, TextureStyleSpec::SCHEM_AMBER);
        ctx.ui.toastText = "CTO Standup Cleared: Buzzword Synergy approved! +$15 Pers & +15% Shift Pay (180s)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    } else {
        ctx.economy.bossRushBillingTimer = 45.0f;
        audio.PlayFlowChime(3);
        SpawnWorldSpeechBubble(ctx.world, SceneId::INTERIOR_DATACENTER, halePos,
                               "SHIP THE DEMO! +25% $/TOK!", 3.2f,
                               {224, 242, 254, 255}, TextureStyleSpec::SCHEM_TAB_CYAN);
        ctx.ui.toastText = "CTO Standup Cleared: Client Rush Demo live! +$15 Pers & +25% Server $/TOK (45s)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    }
    ctx.ui.toastTimer = 3.8f;
    return true;
}

bool ReceiveDoctorErgoClearance(GameContext& ctx, const AudioBank& audio) {
    const double disc = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 2) ? 0.70 : 1.0;
    const double price = std::round(15.0 * disc);
    if (!SpendPersonal(ctx, price, audio)) return false;
    ctx.tech.chronicStrain = 0.0f;
    ctx.tech.ergoClearanceTimer = 180.0f;
    ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 25.0f);
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
    const float baseMaxStam = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 4) ? 120.0f : 100.0f;
    ctx.tech.maxStamina = baseMaxStam;
    ctx.tech.stamina = ctx.tech.maxStamina;
    AddNpcBondXp(ctx, NpcBondId::DR_VANCE, 18, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    audio.PlayHeal();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 30.0f},
                           WorldState::ParticleKind::SPARKLE, 5);
    SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f},
                           "CLEARED! PEAK ERGONOMICS!", 3.2f,
                           {220, 252, 231, 255}, TextureStyleSpec::SCHEM_GREEN);
    ctx.ui.toastText = fmt::format("Dr. Vance Ergonomic Clearance (${:.0f} Pers): 0% Strain, +15% Walk Speed & 0% Fumble (180s)!", price);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.8f;
    NotifySelfCareUsed(ctx, audio);
    return true;
}

bool BuyMarcusDailyDeal(GameContext& ctx, const AudioBank& audio) {
    if (ctx.economy.marcusDailyDealUsedToday) {
        audio.PlayClick();
        ctx.ui.toastText = "Marcus's Daily Binned Deal already claimed today (new drop tomorrow)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    const int kind = std::clamp(ctx.economy.marcusDailyDealKind % 3, 0, 2);
    const double cost = (kind == 0) ? 95.0 : ((kind == 1) ? 32.0 : 18.0);
    if (ctx.economy.companyMoney + 0.001 < cost) {
        audio.PlayErrorBuzz();
        ctx.ui.toastText = fmt::format("Need ${:.0f} Company Money for Marcus's Daily Binned Deal!", cost);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    ctx.economy.companyMoney -= cost;
    ctx.economy.marcusDailyDealUsedToday = true;
    audio.PlayCashRegister();
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 14, audio);
    RecordPlayerAction(ctx, 10.0f);

    if (kind == 0) {
        ctx.server.inTransitOrders.push_back({
            PendingUpgradeKind::INSTALL_CRATE,
            std::clamp(ctx.server.selectedClusterIdx, 0, 2),
            "Marcus Binned Core Crate",
            1.5f
        });
        ctx.ui.toastText = "Marcus Daily Deal ($95 Corp): Binned Core Crate arriving in 1.5s!";
    } else if (kind == 1) {
        ctx.server.spareFuses += 2;
        ctx.server.thermalPasteTubes += 2;
        ctx.server.fiberPatchKits += 1;
        ctx.ui.toastText = "Marcus Daily Deal ($32 Corp): +2 Fuses, +2 Paste Tubes & +1 Fiber Kit!";
    } else {
        ctx.server.fiberPatchKits += 2;
        if (AddItemToInventory(ctx, InventoryItemKind::PORTABLE_AIR_CAN, audio, true)) {
            ctx.ui.toastText = "Marcus Daily Deal ($18 Corp): +1 Portable Air Can & +2 Fiber Patch Kits!";
        } else {
            ctx.server.dustLevel = std::max(0.0f, ctx.server.dustLevel - 0.45f);
            ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 4.0f, ctx.server.currentTempC - 6.0f);
            ctx.ui.toastText = "Marcus Daily Deal ($18 Corp): +2 Fiber Kits & Bag Full -> Sprayed Air Can (-45% Dust, -6C)!";
        }
    }
    SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                           "GOLDEN SILICON DEAL!", 2.8f, {224, 242, 254, 255}, TextureStyleSpec::SCHEM_TAB_CYAN);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 3.6f;
    return true;
}

bool UseMarcusShortageBypass(GameContext& ctx, const AudioBank& audio) {
    if (ctx.server.activeShortage == SupplyShortageKind::NONE) {
        audio.PlayClick();
        ctx.ui.toastText = "No active chip shortage today - all suppliers are fully stocked!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.4f;
        return false;
    }
    if (ctx.economy.marcusShortageBypassUsedToday) {
        audio.PlayAlert();
        ctx.ui.toastText = "Marcus already emptied his backroom stash today!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    const double cost = 25.0;
    if (ctx.economy.companyMoney + 0.001 < cost) {
        audio.PlayErrorBuzz();
        ctx.ui.toastText = "Need $25 Company Money for Marcus's Backroom Shortage Bypass!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
        ctx.ui.toastTimer = 2.6f;
        return false;
    }
    ctx.economy.companyMoney -= cost;
    ctx.economy.marcusShortageBypassUsedToday = true;
    const std::string clearedLabel = GetSupplyShortageLabel(ctx.server.activeShortage);
    ctx.server.activeShortage = SupplyShortageKind::NONE;
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 18, audio);
    RecordPlayerAction(ctx, 12.0f);
    audio.PlayFanfare();
    SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                           "FELL OFF THE TRUCK!", 3.0f, {254, 243, 199, 255}, TextureStyleSpec::SCHEM_AMBER);
    ctx.ui.toastText = fmt::format("MARCUS SHORTAGE BYPASS ($25 Corp): Cleared '{}' - Admin PC restocked!", clearedLabel);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 4.0f;
    return true;
}

bool ClaimSamTownIntelCoupon(GameContext& ctx, const AudioBank& audio) {
    if (ctx.economy.samCouponClaimedToday) {
        audio.PlayClick();
        const auto& tFc = GetForecastSpec(ctx.campaign.tomorrowForecast);
        ctx.ui.toastText = fmt::format("Sam's Intel: Tomorrow = {} | Supply = {}",
                                       tFc.shortBadge, GetSupplyShortageLabel(ctx.server.tomorrowShortage));
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
        ctx.ui.toastTimer = 3.6f;
        return false;
    }
    ctx.economy.samCouponClaimedToday = true;
    ctx.economy.samDiscountActive = true;
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 10, audio);
    audio.PlayTicketPing();
    const auto& tFc = GetForecastSpec(ctx.campaign.tomorrowForecast);
    SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                           "HOT GOSSIP + 20% COUPON!", 3.0f, {220, 252, 231, 255}, TextureStyleSpec::SCHEM_GREEN);
    ctx.ui.toastText = fmt::format("Sam's Intel (-20% Next Buy!): Tomorrow -> {} | {}",
                                   tFc.shortBadge, GetSupplyShortageLabel(ctx.server.tomorrowShortage));
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 4.4f;
    return true;
}

bool BuySamChefSpecial(GameContext& ctx, const AudioBank& audio) {
    const double basePrice = 12.0;
    const double effPrice = ctx.economy.samDiscountActive ? std::round(basePrice * 0.80) : basePrice;
    if (!SpendPersonal(ctx, effPrice, audio)) return false;
    ctx.economy.samDiscountActive = false;
    audio.PlayCashRegister();
    AddNpcBondXp(ctx, NpcBondId::MERCHANTS, 12, audio);

    const int idx = std::clamp(ctx.economy.samDailySpecialIdx % 3, 0, 2);
    if (idx == 0) {
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 65.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 22.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 18.0f);
        audio.PlayEatCrunch();
        ctx.ui.toastText = fmt::format("Sam's Chef Special (${:.0f}): Truffle Byte Ramen (+65 Food, +22 Energy, +18 Mood)!", effPrice);
    } else if (idx == 1) {
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 38.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 16.0f);
        audio.PlayDrinkSip();
        RegisterCaffeineIntake(ctx, 40.0f, audio);
        if (ctx.tech.caffeineJitterTimer <= 21.5f) {
            ctx.ui.toastText = fmt::format("Sam's Chef Special (${:.0f}): Turbo Cold-Brew Float (+38 Energy, 40s Boost)!", effPrice);
        }
    } else {
        ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 45.0f);
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 20.0f);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 18, audio);
        audio.PlayEatCrunch();
        ctx.ui.toastText = fmt::format("Sam's Chef Special (${:.0f}): {}'s Favorite Bento (+45 Food, +20 Family, +18 Bond)!",
                                       effPrice, GetSpouseDisplayName(ctx.profile));
    }
    SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                           "CHEF'S SPECIAL! *YUM*", 2.6f, {254, 243, 199, 255}, TextureStyleSpec::SCHEM_AMBER);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.4f;
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    return true;
}

void RegisterOpsStreak(GameContext& ctx, sf::Vector2f popupPos, const AudioBank& audio, double* outTipBonus) {
    const bool hasResonator = HasArchitectureMod(ctx, ArchitectureModId::FLOW_RESONATOR);
    const int overdriveThreshold = hasResonator ? 4 : 5;
    ctx.tech.opsStreakCount = std::min(6, ctx.tech.opsStreakCount + 1);
    ctx.tech.opsStreakTimer = hasResonator ? 90.0f : 45.0f;
    double bonusFrac = 0.0;
    if (ctx.tech.opsStreakCount == 2) bonusFrac = 0.10;
    else if (ctx.tech.opsStreakCount == 3) bonusFrac = 0.20;
    else if (ctx.tech.opsStreakCount >= 4) bonusFrac = 0.35;
    if (outTipBonus != nullptr) *outTipBonus = bonusFrac;

    audio.PlayFlowChime(ctx.tech.opsStreakCount);

    if (ctx.tech.opsStreakCount >= overdriveThreshold) {
        const bool newlyIgnited = (ctx.campaign.overdriveTimer <= 0.1f);
        ctx.campaign.overdriveTimer = std::max(ctx.campaign.overdriveTimer, 25.0f);
        ctx.tech.stamina = ctx.tech.maxStamina;
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, popupPos, WorldState::ParticleKind::SPARKLE, 6);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, popupPos, WorldState::ParticleKind::COIN, 3);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {popupPos.x, popupPos.y - 16.0f},
                               "OVERDRIVE! +30% CLK & 1.5x $/TOK!", TextureStyleSpec::SCHEM_TAB_CYAN);
        if (newlyIgnited) {
            ctx.ui.toastText = fmt::format("x{} FLOW OVERDRIVE! +30% Clock, 1.5x $/TOK & Infinite Sprint (25s)!",
                                           ctx.tech.opsStreakCount);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 4.0f;
        }
    } else if (ctx.tech.opsStreakCount >= 2) {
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
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {41.0f * 32.0f, 41.5f * 32.0f},
                           WorldState::ParticleKind::COIN, 2);
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {41.0f * 32.0f, 41.0f * 32.0f},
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
        {"NW Tech Courtyard & Hardware",     {23.5f, 24.4f}},
        {"NE Maplewood Family Home",         {64.5f, 24.4f}},
        {"SW Market Square & Bistro Cafe",   {15.5f, 47.4f}},
        {"SE Wellness Park & Urgent Care",   {66.5f, 43.2f}}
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
    if (ctx.world.bitMode == WorldState::BitMischiefMode::TYPING_ON_KEYBOARD) {
        return ResolveBitKeyboardMischief(ctx, audio);
    }
    sf::Vector2f catPos = {ctx.tech.pos.x, ctx.tech.pos.y - 24.0f};
    NpcEntity* bitPtr = nullptr;
    for (auto& npc : ctx.world.npcs) {
        if (npc.scene == ctx.world.activeScene && npc.role == NpcRole::SERVER_CAT) {
            catPos = {npc.pos.x, npc.pos.y - 26.0f};
            bitPtr = &npc;
            break;
        }
    }
    if (bitPtr) TriggerEntityBounce(ctx.world, bitPtr->id, true, 0.36f);

    if (ctx.world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK) {
        ctx.world.bitMode = WorldState::BitMischiefMode::LOUNGE;
        ctx.world.bitMischiefTimer = 85.0f;
        if (bitPtr) bitPtr->pos = bitPtr->homePos;
        ctx.world.catHappyTimer = 5.0f;
        ctx.tech.catPetsCount += 1;
        const double tip = (ctx.economy.homeHarmonyTimer > 0.0f) ? 14.0 : 12.0;
        ctx.economy.personalMoney += tip;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
        ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 4.0f, ctx.server.currentTempC - 4.0f);
        AddNpcBondXp(ctx, NpcBondId::BIT_CAT, 14, audio);
        RecordPlayerAction(ctx, 12.0f);
        audio.PlayCatMrrp();
        audio.PlayCoin();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, catPos, WorldState::ParticleKind::HEART, 5);
        SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {catPos.x, catPos.y - 16.0f},
                               "MRRP! FINE, GOING BACK!", 2.8f, {255, 228, 230, 255}, TextureStyleSpec::SCHEM_GREEN);
        ctx.ui.toastText = fmt::format("Scooped Bit off the warm Server Rack! +${:.0f} Pers, +12 Mood, +14 Bit Bond & -4C!", tip);
        ctx.ui.toastColor = {255, 168, 206, 255};
        ctx.ui.toastTimer = 3.6f;
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        NotifyCatPetted(ctx, audio);
        return true;
    }

    ctx.world.catHappyTimer = 3.6f;
    ctx.tech.catPetsCount += 1;
    audio.PlayCatPurr();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, catPos, WorldState::ParticleKind::HEART, 4);

    if (ctx.world.catPetCooldown <= 0.0f) {
        ctx.world.catPetCooldown = 20.0f;
        const float purrMood = (GetNpcHeartLevel(ctx, NpcBondId::BIT_CAT) >= 2) ? 15.0f : 10.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + purrMood);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 6.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 12.0f);
        AddNpcBondXp(ctx, NpcBondId::BIT_CAT, 18, audio);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {catPos.x, catPos.y - 12.0f},
                               fmt::format("PURR! +{:.0f} MOOD -12 STRESS", purrMood), TextureStyleSpec::SCHEM_GREEN);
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
    SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {catPos.x, catPos.y - 18.0f},
                           "PURRR... *HAPPY BLINK*", 2.8f, {255, 244, 232, 255}, TextureStyleSpec::SCHEM_AMBER);
    PushNotification(ctx, "Bit the Server Cat", kCatLines[ctx.tech.catPetsCount % 4],
                     {255, 168, 206, 255}, 4, 4.0f);
    ctx.tech.happyEmoteTimer = 1.2f;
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
        if (ctx.campaign.mortgagePaidOff || ctx.economy.rentDueAmount <= 0.5f) {
            ctx.ui.toastText = "Your Dream Home is Mortgage-Free! Zero rent forever!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 2.6f;
            audio.PlayCoin();
            return false;
        }
        const bool wasOverdue = ctx.economy.rentOverdue;
        const float paidAmt = ctx.economy.rentDueAmount;
        if (!SpendPersonal(ctx, paidAmt, audio)) return false;
        ctx.economy.rentOverdue = false;
        ctx.economy.lateRentFees = 0.0f;
        ctx.economy.rentDueAmount = GetDifficultySpec(ctx.profile.difficulty).rentAmount;
        ctx.economy.rentTimerSec = GetDifficultySpec(ctx.profile.difficulty).rentPeriodSec;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 12.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
        RecordPlayerAction(ctx, 8.0f);
        AddNpcBondXp(ctx, NpcBondId::MAYA, wasOverdue ? 12 : 24, audio);
        PushFamilyMsg(ctx.economy, GetSpouseDisplayName(ctx.profile), "Rent is settled! Thank you for taking care of home.", true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, fxPos, WorldState::ParticleKind::SPARKLE, 5);
        ctx.ui.toastText = fmt::format("Paid Home Rent (${:.0f} Pers)! +12 Family Happiness & +10 Mood.", paidAmt);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        NotifyRentPaid(ctx, wasOverdue, audio);
        return true;
    } else {
        if (!SpendPersonal(ctx, 30.0, audio)) return false;
        ctx.economy.familyHappiness = std::min(100.0f, ctx.economy.familyHappiness + 18.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 15.0f);
        AddNpcBondXp(ctx, NpcBondId::MAYA, 28, audio);
        PushFamilyMsg(ctx.economy, GetSpouseDisplayName(ctx.profile), "Loved the dinner surprise gift! You mean the world to us.", true);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, fxPos, WorldState::ParticleKind::HEART, 5);
        ctx.ui.toastText = "Sent Family Care Package ($30 Pers): +18 Family Happiness, +15 Mood!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        return true;
    }
}

bool ReceiveClinicTreatment(GameContext& ctx, int optionId, const AudioBank& audio) {
    const double disc = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 2) ? 0.70 : 1.0;
    if (optionId == 0) {
        const double price = std::round(25.0 * disc);
        if (!SpendPersonal(ctx, price, audio)) return false;
        audio.PlayHeal();
        ctx.tech.health = std::min(100.0f, ctx.tech.health + 45.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 12.0f);
        ctx.tech.chronicStrain = std::max(0.0f, ctx.tech.chronicStrain - 45.0f);
        AddNpcBondXp(ctx, NpcBondId::DR_VANCE, 14, audio);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = fmt::format("Quick First Aid & Triage (${:.0f} Pers): +45 Health, -45 Strain, +12 Mood!", price);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        return true;
    }
    if (optionId == 1) {
        const double price = std::round(45.0 * disc);
        if (!SpendPersonal(ctx, price, audio)) return false;
        audio.PlayHeal();
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 65.0f);
        ctx.tech.chronicStrain = std::max(0.0f, ctx.tech.chronicStrain - 70.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 30.0f);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 25.0f);
        AddNpcBondXp(ctx, NpcBondId::DR_VANCE, 18, audio);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = fmt::format("Stress & Burnout Therapy (${:.0f} Pers): -65 Stress, -70 Strain, +30 Mood!", price);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.2f;
        return true;
    }
    if (optionId == 2) {
        const bool freePreventive = (GetNpcHeartLevel(ctx, NpcBondId::DR_VANCE) >= 5 && ctx.campaign.freeClinicCooldownDays <= 0);
        const double price = freePreventive ? 0.0 : std::round(75.0 * disc);
        if (price > 0.0 && !SpendPersonal(ctx, price, audio)) return false;
        if (freePreventive) ctx.campaign.freeClinicCooldownDays = 3;
        audio.PlayHeal();
        ctx.tech.health = 100.0f;
        ctx.tech.energy = 100.0f;
        ctx.tech.stressNoise = 0.0f;
        ctx.tech.chronicStrain = 0.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 38.0f);
        AddNpcBondXp(ctx, NpcBondId::DR_VANCE, 24, audio);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
        ctx.ui.toastText = freePreventive
            ? "Preventive Executive Recovery (FREE - Vance Lv5 Perk!): Vitals 100% & 0% Strain!"
            : fmt::format("Full Hospital Recovery & IV Drip (${:.0f} Pers): Vitals 100% & 0% Strain!", price);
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
    ctx.tech.chronicStrain = std::max(0.0f, ctx.tech.chronicStrain - 35.0f);
    AddNpcBondXp(ctx, NpcBondId::DR_VANCE, 12, audio);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
    audio.PlayHeal();
    ctx.ui.toastText = "Vitals Kiosk Calibration: +8 Mood, +6 Energy, -12 Stress & -35% Tech Strain!";
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
    ctx.ui.toastTimer = 3.0f;
    NotifySelfCareUsed(ctx, audio);
    return true;
}

void RestInHomeBed(GameContext& ctx, const AudioBank& audio) {
    if (ctx.tech.isSeated) {
        StandUpFromSeat(ctx, nullptr);
    }
    ctx.ui.activeModal = ActiveModal::HOME_BED_REST;
    ctx.ui.modalAnimTimer = 0.0f;
    audio.PlayModalWhoosh(true);
}

void SleepSkipToNextMorning(GameContext& ctx, const AudioBank& audio) {
    const bool isEvening = (ctx.world.timeOfDay01 >= 0.70f || ctx.world.timeOfDay01 <= 0.16f);
    const bool isTired = (ctx.tech.energy <= 45.0f);
    const bool workedShift = (ctx.economy.shiftTimer >= 45.0f || ctx.economy.shiftActionCount >= 2);
    const bool earlyIdleSkip = !(isEvening || isTired || workedShift);
    ctx.ui.activeModal = ActiveModal::NONE;
    BeginEndOfDaySettlement(ctx, audio, false, earlyIdleSkip);
}

void TakePowerNapInBed(GameContext& ctx, const AudioBank& audio) {
    ctx.ui.activeModal = ActiveModal::NONE;
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 35.0f);
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
    ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 15.0f);
    ctx.tech.stamina = ctx.tech.maxStamina;
    const float nextTod = ctx.world.timeOfDay01 + (2.0f / 24.0f);
    if (nextTod >= 1.0f) {
        ctx.world.timeOfDay01 = std::fmod(nextTod, 1.0f);
        AdvanceMidnightDayRollover(ctx, audio);
    } else {
        ctx.world.timeOfDay01 = nextTod;
    }
    RecordHomeVisitHarmony(ctx, audio, true);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
    audio.PlayHeal();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 32.0f},
                           WorldState::ParticleKind::SPARKLE, 5);
    ctx.ui.toastText = "Cozy Power Nap (+2 Hours): +35 Energy, +10 Mood, -15 Stress!";
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
    ctx.ui.toastTimer = 3.2f;
}

void WaitUntilNextDayPhaseInBed(GameContext& ctx, const AudioBank& audio) {
    ctx.ui.activeModal = ActiveModal::NONE;
    const float tod = ctx.world.timeOfDay01;
    const char* phaseLabel = "Dusk (6:00 PM)";
    if (tod >= 0.25f && tod < 0.72f) {
        ctx.world.timeOfDay01 = 0.75f; // 6:00 PM Golden Sunset
        phaseLabel = "Golden Dusk (6:00 PM)";
    } else if (tod >= 0.72f && tod < 0.87f) {
        ctx.world.timeOfDay01 = 0.896f; // 9:30 PM Cozy Night
        phaseLabel = "Starry Night (9:30 PM)";
    } else {
        const bool crossedMidnight = (tod >= 0.87f);
        ctx.world.timeOfDay01 = 0.25f; // 6:00 AM Sunrise Dawn
        phaseLabel = "Golden Dawn (6:00 AM)";
        if (crossedMidnight) {
            AdvanceMidnightDayRollover(ctx, audio);
        }
    }
    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 22.0f);
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
    ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 16.0f);
    ctx.tech.stamina = ctx.tech.maxStamina;
    RecordHomeVisitHarmony(ctx, audio, true);
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
    audio.PlayHeal();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 32.0f},
                           WorldState::ParticleKind::SPARKLE, 5);
    ctx.ui.toastText = fmt::format("Rested until {} (+22 Energy, -16 Stress)!", phaseLabel);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 3.2f;
}

void InteractWithWorldProp(GameContext& ctx, const PropEntity& prop, const AudioBank& audio) {
    const sf::Vector2f pCenter = {prop.visualRect.position.x + prop.visualRect.size.x * 0.5f,
                                  prop.visualRect.position.y + 12.0f};
    TriggerEntityBounce(ctx.world, prop.id, false, 0.30f);

    if (prop.action == InteractAction::DRINK_WATER) {
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 16.0f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 6.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 14.0f);
        ctx.tech.stamina = ctx.tech.maxStamina;
        ctx.tech.eatEmoteTimer = 1.25f;
        if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
            RecordHomeVisitHarmony(ctx, audio, true);
        }
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
        audio.PlayDrinkSip();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 32.0f},
                               WorldState::ParticleKind::SPARKLE, 4);
        ctx.ui.toastText = "Chilled Water Cooler: +16 Energy, -14 Stress & Full Stamina (zero caffeine jitters)!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
        ctx.ui.toastTimer = 2.8f;
        return;
    }

    if (prop.action == InteractAction::TEND_PLANT) {
        const bool firstToday = ((ctx.world.dailyPropUsedMask & (1u << 7)) == 0u);
        ctx.world.dailyPropUsedMask |= (1u << 7);
        const float moodAdd = firstToday ? 8.0f : 2.0f;
        const float stressCut = firstToday ? 10.0f : 3.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + moodAdd);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - stressCut);
        if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
            RecordHomeVisitHarmony(ctx, audio, true);
        }
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
        audio.PlayWaterSplash();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter,
                               firstToday ? WorldState::ParticleKind::HEART : WorldState::ParticleKind::SPARKLE,
                               firstToday ? 4 : 2);
        ctx.ui.toastText = firstToday
            ? "Watered & tended the greenery! Daily Plant Care: +8 Mood, -10 Stress."
            : "Misted the leaves gently (+2 Mood, -3 Stress). Looking lush!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 2.6f;
        return;
    }

    if (prop.action == InteractAction::READ_BOOKSHELF) {
        audio.PlayClick();
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 5.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 7.0f);
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter, WorldState::ParticleKind::SPARKLE, 3);

        const int seed = static_cast<int>(ctx.simTime * 3.0) + ctx.economy.dayNumber + prop.id;
        if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
            if (prop.pos.x > 7.5f * 32.0f) {
                // Bedroom Bedside Journal -> live career reflection & tomorrow preview!
                const auto& nextFc = GetForecastSpec(ctx.campaign.tomorrowForecast);
                ShowSyncedNpcDialogue(
                    ctx, "Bedside Journal",
                    fmt::format(
                        "Day {} (Streak {}) | All-Time Peak: {:.0f} TOK/s | Contracts: {}. Tomorrow's forecast looks like '{}'!",
                        ctx.economy.dayNumber, ctx.campaign.dayStreakCount + 1,
                        std::max(ctx.campaign.allTimePeakTokPerSec, ctx.campaign.today.peakTokPerSec),
                        ctx.progression.contractsCompleted, nextFc.headline),
                    std::clamp(ctx.profile.characterId, 0, 5), 1, "JOURNAL", "scene:home");
            } else {
                const std::string spName = GetSpouseDisplayName(ctx.profile);
                static constexpr const char* kSpouseBooks[4] = {
                    "Watercolor Maplewood Sketchbook - full of warm portraits of the datacenter and canal!",
                    "Wok & Ramen Mastery - sticky notes on every recipe for late-night shift dinners!",
                    "Maplewood Herb & Sourdough Almanac - pressed cherry blossoms tucked between the pages!",
                    "Home-Lab Linux & Retro Shader Zines - dog-eared margins full of overclock diagrams!"
                };
                ShowSyncedNpcDialogue(ctx, fmt::format("{}'s Bookshelf", spName),
                                      kSpouseBooks[std::clamp(ctx.profile.spouseId, 0, 3)],
                                      11, 1, "BOOKSHELF", "scene:home");
                RecordHomeVisitHarmony(ctx, audio, true);
            }
        } else if (prop.pos.x > 25.0f * 32.0f) {
            static constexpr const char* kCtoBooks[4] = {
                "\"Synergy at Scale: How to Say 'Pivot' in 12 Languages\" (signed by Mr. Hale).",
                "\"Five-Nines Uptime or Bust\" - Chapter 1: Never deploy on Friday at 4:59 PM.",
                "\"Venture Capital Buzzword Bingo\" - every square is already circled in gold ink.",
                "\"Leadership Lessons from a Server Cat\" - foreword by Bit."
            };
            ShowSyncedNpcDialogue(ctx, "CTO Executive Shelf", kCtoBooks[seed % 4],
                                  10, 0, "BOOKSHELF", "scene:datacenter");
        } else if (prop.pos.y > 14.0f * 32.0f) {
            static constexpr const char* kBreakZines[4] = {
                "Flipped through a cozy pixel-art indie game magazine (-7 Stress, +5 Mood!).",
                "Read a Maplewood Coffee Club zine: 'Try the Parisian Bakery Cafe patio at golden hour!'",
                "Found a crumpled comic strip titled 'PC LOAD LETTER: The Musical' (+5 Mood!).",
                "Browsed a retro hardware catalog from 1998 - 64 MB RAM for only $499!"
            };
            ctx.ui.toastText = kBreakZines[seed % 4];
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 3.6f;
        } else {
            static constexpr const char* kOpsTips[4] = {
                "OPS MANUAL: Core Clock draws power ~Clock^1.5 - upgrade PSU rails before aggressive overclocks!",
                "OPS MANUAL: Thermal throttling begins at 83C; clean radiator dust & repaste at Workbench!",
                "OPS MANUAL: Chain 5 tasks quickly (or 4 with Flow Resonator) to ignite 1.5x OVERDRIVE!",
                "OPS MANUAL: Watch HBM Bandwidth vs Core TOK/s in the Server Schematic to spot true bottlenecks!"
            };
            ctx.ui.toastText = kOpsTips[seed % 4];
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
            ctx.ui.toastTimer = 4.2f;
        }
        return;
    }

    if (prop.action == InteractAction::REST_CLINIC_BED) {
        if ((ctx.world.dailyPropUsedMask & (1u << 3)) != 0u) {
            audio.PlayClick();
            ctx.ui.toastText = "Already took your free Exam Bed breather today - consult Dr. Vance for full care!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 2.8f;
            return;
        }
        ctx.world.dailyPropUsedMask |= (1u << 3);
        ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 24.0f);
        ctx.tech.health = std::min(100.0f, ctx.tech.health + 12.0f);
        ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 18.0f);
        ctx.tech.chronicStrain = std::max(0.0f, ctx.tech.chronicStrain - 18.0f);
        ctx.tech.stamina = ctx.tech.maxStamina;
        RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
        audio.PlayHeal();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 32.0f},
                               WorldState::ParticleKind::SPARKLE, 5);
        ctx.ui.toastText = "Clinic Exam Bed #2 Rest: +24 Energy, +12 HP, -18 Stress & -18% Tech Strain!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.4f;
        return;
    }

    if (prop.action == InteractAction::INSPECT_HVAC) {
        if (ctx.world.hvacServiceCooldown > 0.0f) {
            audio.PlayClick();
            ctx.ui.toastText = fmt::format("Outdoor HVAC chiller intake is spotless! (Next check in {:.0f}s)",
                                           ctx.world.hvacServiceCooldown);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
            ctx.ui.toastTimer = 2.4f;
            return;
        }
        ctx.world.hvacServiceCooldown = 45.0f;
        ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 3.0f, ctx.server.currentTempC - 4.5f);
        ctx.server.dustLevel = std::max(0.0f, ctx.server.dustLevel - 0.12f);
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 5.0f);
        RecordPlayerAction(ctx, 6.0f);
        audio.PlayAirBlast();
        SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter, WorldState::ParticleKind::SPARKLE, 4);
        SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {pCenter.x, pCenter.y - 12.0f},
                               "-4.5C CHILLER BOOST!", TextureStyleSpec::SCHEM_TAB_CYAN);
        ctx.ui.toastText = "Cleared leaves from Outdoor HVAC Chiller! Datacenter cooled -4.5C & -12% Dust!";
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
        ctx.ui.toastTimer = 3.2f;
        return;
    }

    // INTERACT_FLAVOR_PROP: Rich contextual interactions for Clinic, Hardware Shop & City Street props!
    switch (prop.kind) {
        case PropKind::BIKE_RACK: {
            ctx.tech.stamina = std::min(ctx.tech.maxStamina, ctx.tech.stamina + 30.0f);
            audio.PlayClick();
            static constexpr const char* kBikeLines[3] = {
                "Checked the commuter bikes - someone triple-locked a unicycle! (+30 Stamina stretch)",
                "Neat row of e-bikes charging along Tech Ave. Good stretch before your next sprint! (+30 Stamina)",
                "A shiny courier bike with a '99.99% Uptime' bumper sticker! (+30 Stamina)"
            };
            ctx.ui.toastText = kBikeLines[(static_cast<int>(ctx.simTime) + prop.id) % 3];
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 2.8f;
            break;
        }
        case PropKind::TRASH_BIN: {
            if ((ctx.world.dailyPropUsedMask & (1u << 6)) == 0u) {
                ctx.world.dailyPropUsedMask |= (1u << 6);
                const double credit = 3.0 + static_cast<double>(ctx.economy.dayNumber % 3);
                ctx.economy.personalMoney += credit;
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 5.0f);
                audio.PlayCoin();
                SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter, WorldState::ParticleKind::COIN, 3);
                SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene, {pCenter.x, pCenter.y - 10.0f},
                                       fmt::format("+${:.0f} RECYCLE!", credit), TextureStyleSpec::SCHEM_GREEN);
                ctx.ui.toastText = fmt::format("Sorted stray cans & e-waste into recycling: +${:.0f} Pers deposit & +5 Mood!", credit);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            } else {
                audio.PlayClick();
                ctx.ui.toastText = "Maplewood recycling bin is neat and tidy. Clean streets, happy neighborhood!";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
            }
            ctx.ui.toastTimer = 2.8f;
            break;
        }
        case PropKind::FIRE_HYDRANT: {
            const bool hot = (ctx.world.weather == WorldState::WeatherKind::HEATWAVE);
            ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - (hot ? 14.0f : 6.0f));
            ctx.tech.mood = std::min(100.0f, ctx.tech.mood + (hot ? 8.0f : 3.0f));
            audio.PlayWaterSplash();
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter, WorldState::ParticleKind::SPARKLE, 4);
            ctx.ui.toastText = hot
                ? "Cool hydrant mist during the Heatwave! Instantly refreshed (-14 Stress, +8 Mood)!"
                : "City Fire Hydrant pressure verified green (80 PSI). Maplewood fire safety ready!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 2.8f;
            break;
        }
        case PropKind::MEDICAL_CABINET: {
            if ((ctx.world.dailyPropUsedMask & (1u << 4)) == 0u) {
                ctx.world.dailyPropUsedMask |= (1u << 4);
                ctx.tech.health = std::min(100.0f, ctx.tech.health + 12.0f);
                ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 8.0f);
                audio.PlayHeal();
                SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter, WorldState::ParticleKind::SPARKLE, 4);
                ctx.ui.toastText = "First-Aid Cabinet: Grabbed antiseptic patch & throat lozenge (+12 HP, -8 Stress)!";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            } else {
                audio.PlayClick();
                ctx.ui.toastText = "Medical Supply Cabinet is neatly stocked with bandages & sterile gauze.";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
            }
            ctx.ui.toastTimer = 2.8f;
            break;
        }
        case PropKind::PHARMACY_CABINET: {
            if ((ctx.world.dailyPropUsedMask & (1u << 5)) == 0u) {
                ctx.world.dailyPropUsedMask |= (1u << 5);
                ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 14.0f);
                ctx.tech.chronicStrain = std::max(0.0f, ctx.tech.chronicStrain - 12.0f);
                audio.PlayHeal();
                SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter, WorldState::ParticleKind::SPARKLE, 4);
                ctx.ui.toastText = "Daily B-Complex & Electrolyte sample: +14 Energy & -12% Tech Strain!";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            } else {
                audio.PlayClick();
                ctx.ui.toastText = "Clinic Pharmacy Dispenser: Daily vitamin sample already claimed today.";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
            }
            ctx.ui.toastTimer = 2.8f;
            break;
        }
        case PropKind::ECG_CART: {
            const int bpm = static_cast<int>(std::round(
                64.0f + ctx.tech.stressNoise * 0.45f +
                static_cast<float>(ctx.tech.caffeineStacks) * 24.0f +
                (ctx.tech.caffeineJitterTimer > 0.0f ? 28.0f : 0.0f)));
            const char* note = (bpm >= 120) ? "WARNING: Espresso Overclock Detected!"
                             : (bpm >= 92)  ? "Elevated - take a breather on a park bench!"
                                            : "Steady 60Hz Sinus Rhythm!";
            audio.PlayTicketPing();
            ctx.ui.toastText = fmt::format("LIVE ECG MONITOR: {} BPM - {}", bpm, note);
            ctx.ui.toastColor = (bpm >= 120) ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 3.4f;
            break;
        }
        case PropKind::ULTRASOUND_UNIT: {
            audio.PlayClick();
            ctx.ui.toastText = "Ultrasound Acoustic Unit calibrated & running on Nexus Labs low-latency inference!";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 2.8f;
            break;
        }
        case PropKind::SURGICAL_MONITOR: {
            audio.PlayTicketPing();
            ctx.ui.toastText = fmt::format("VITALS TELEMETRY: HP {:.0f}% | NRG {:.0f}% | FOOD {:.0f}% | STRESS {:.0f}% | STRAIN {:.0f}%",
                                           ctx.tech.health, ctx.tech.energy, ctx.tech.hunger,
                                           ctx.tech.stressNoise, ctx.tech.chronicStrain);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
            ctx.ui.toastTimer = 3.8f;
            break;
        }
        case PropKind::WORKBENCH: {
            // Hardware Shop Calibration Bench -> live bottleneck advisor + daily tool tune!
            const bool firstToday = ((ctx.world.dailyPropUsedMask & (1u << 8)) == 0u);
            ctx.world.dailyPropUsedMask |= (1u << 8);
            if (firstToday) {
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
                ctx.tech.stamina = ctx.tech.maxStamina;
                audio.PlayRepair();
                SpawnFloatingParticles(ctx.world, ctx.world.activeScene, pCenter, WorldState::ParticleKind::SPARKLE, 4);
            } else {
                audio.PlayClick();
            }
            const char* advice = "Pipeline balanced! Keep scaling Cores & Contracts.";
            if (ctx.server.breakerTripped || ctx.server.psuUsedKW > ctx.server.psuMaxKW * 0.85f) {
                advice = "BOTTLENECK: PSU Power Rail near limit - upgrade PSU before adding cores/clocks!";
            } else if (ctx.server.currentTempC > 75.0f) {
                advice = "BOTTLENECK: Rack running hot - add Cooling Fans or apply Thermal Paste!";
            } else if (ctx.server.turnedAwayReqPerSec > 1.5f) {
                advice = "BOTTLENECK: Dropping ingress requests - upgrade Fiber Uplink or Tokenizer!";
            } else if (ctx.server.clusters[0].bottleneck == BottleneckState::MEMORY_BOUND) {
                advice = "BOTTLENECK: Cluster C1 Memory-Bound - upgrade HBM Bandwidth!";
            }
            ctx.ui.toastText = fmt::format("Marcus's Test Bench{}: {}", firstToday ? " (+10 Mood)" : "", advice);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 4.0f;
            break;
        }
        default:
            audio.PlayClick();
            break;
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
}

void InteractWithBuildingFront(GameContext& ctx, const BuildingStructure& bld, const AudioBank& audio) {
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
    const float bX = static_cast<float>(bld.tileX) * T;
    const float bBot = static_cast<float>(bld.tileY + bld.heightTiles) * T;

    switch (bld.spriteSlot) {
        case 8: // Parisian Bakery Cafe
            ctx.ui.activeModal = ActiveModal::ESPRESSO_CAFE;
            audio.PlayDoor();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case 5: { // Maple Cottage (House B — friendly neighbor Mrs. Alvarez)
            const bool firstToday = ((ctx.world.dailyPropUsedMask & (1u << 0)) == 0u);
            ctx.world.dailyPropUsedMask |= (1u << 0);
            if (firstToday) {
                ctx.tech.hunger = std::min(100.0f, ctx.tech.hunger + 14.0f);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
                ctx.tech.eatEmoteTimer = 1.4f;
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
                audio.PlayEatCrunch();
                SpawnFloatingParticles(ctx.world, SceneId::EXTERIOR_CITY, {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                                       WorldState::ParticleKind::HEART, 4);
                ShowSyncedNpcDialogue(
                    ctx, "Mrs. Alvarez (Maple Cottage)",
                    fmt::format("Oh, hello {}! Take a warm maple-cinnamon cookie for your shift! (+14 Food, +10 Mood) Tell {} I said hi!",
                                ctx.profile.playerName, GetSpouseDisplayName(ctx.profile)),
                    13, 1, "NEIGHBOR", "scene:exterior");
            } else {
                audio.PlayDoor();
                ShowSyncedNpcDialogue(
                    ctx, "Mrs. Alvarez (Maple Cottage)",
                    "The whole village is rooting for your little AI datacenter! Stop by tomorrow for fresh biscuits.",
                    13, 1, "NEIGHBOR", "scene:exterior");
            }
            break;
        }

        case 6: { // Tudor Cottage (House C — retired systems engineer Grandpa Arthur)
            const bool firstToday = ((ctx.world.dailyPropUsedMask & (1u << 1)) == 0u);
            ctx.world.dailyPropUsedMask |= (1u << 1);
            if (firstToday) {
                ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 12.0f);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
                std::string bonusLine;
                if (ctx.server.spareFuses <= 0) {
                    ctx.server.spareFuses += 1;
                    bonusLine = " Here - take one of my vintage ceramic breaker fuses (+1 Spare Fuse)!";
                    audio.PlayCoin();
                } else {
                    audio.PlayHeal();
                }
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
                SpawnFloatingParticles(ctx.world, SceneId::EXTERIOR_CITY, {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                                       WorldState::ParticleKind::SPARKLE, 4);
                ShowSyncedNpcDialogue(
                    ctx, "Arthur (Retired Engineer)",
                    fmt::format("Back in '79 we cooled mainframes with box fans and sheer willpower! Keep your thermals under 83C, kid. (-12 Stress, +10 Mood){}",
                                bonusLine),
                    10, 1, "NEIGHBOR", "scene:exterior");
            } else {
                audio.PlayDoor();
                ShowSyncedNpcDialogue(
                    ctx, "Arthur (Retired Engineer)",
                    "Nothing beats a quiet evening stroll across Willowbrook Bridge when the lanterns come on!",
                    10, 0, "NEIGHBOR", "scene:exterior");
            }
            break;
        }

        case 7: { // Warm Brick Apartment Terrace -> Village Community Bulletin Board
            const auto& curFc = GetForecastSpec(ctx.campaign.todayForecast);
            const auto& nxtFc = GetForecastSpec(ctx.campaign.tomorrowForecast);
            audio.PlayClick();
            ShowSyncedNpcDialogue(
                ctx, "Willowbrook Bulletin Board",
                fmt::format("DAY {} NOTICE: Today = {} | Tomorrow = {} | Supply Alert: {}. Classified: 'Lost 10mm socket near Canal Footbridge.'",
                            ctx.economy.dayNumber, curFc.shortBadge, nxtFc.shortBadge,
                            GetSupplyShortageLabel(ctx.server.activeShortage)),
                -1, 0, "COMMUNITY BOARD", "scene:exterior");
            break;
        }

        case 11: { // Cedar Creative Studio Loft -> Indie Dev Neighbors
            const bool firstToday = ((ctx.world.dailyPropUsedMask & (1u << 2)) == 0u);
            ctx.world.dailyPropUsedMask |= (1u << 2);
            if (firstToday) {
                ctx.economy.personalMoney += 10.0;
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 10.0f);
                ctx.tech.happyEmoteTimer = 1.4f;
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
                audio.PlayCoin();
                SpawnFloatingParticles(ctx.world, SceneId::EXTERIOR_CITY, {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                                       WorldState::ParticleKind::COIN, 3);
                SpawnFloatingTextPopup(ctx.world, SceneId::EXTERIOR_CITY, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f},
                                       "+$10 CODE REVIEW!", TextureStyleSpec::SCHEM_GREEN);
                ShowSyncedNpcDialogue(
                    ctx, "Cedar Indie Studio",
                    "Hey! Thanks for spotting that shader typo in our pixel-art build - here's $10 Personal for lunch! (+10 Mood)",
                    13, 1, "NEIGHBOR", "scene:exterior");
            } else {
                audio.PlayDoor();
                ShowSyncedNpcDialogue(
                    ctx, "Cedar Indie Studio",
                    "We're rendering sprites on your AI cluster right now - smooth 60 FPS! Catch you tomorrow!",
                    13, 1, "NEIGHBOR", "scene:exterior");
            }
            break;
        }

        case 10: { // Grand Park Gazebo -> Sit cleanly on the shaded stone steps!
            const sf::Vector2f seatPos = {bX + 96.0f, bBot + 2.0f};
            SitTechnicianAtSpot(ctx, seatPos, FacingDir::SOUTH, 1.45f, "Grand Park Gazebo", &audio);
            SpawnFloatingParticles(ctx.world, SceneId::EXTERIOR_CITY, {seatPos.x, seatPos.y - 34.0f},
                                   WorldState::ParticleKind::PETAL, 5);
            ctx.ui.toastText = "Relaxing on Grand Park Gazebo Steps - Rapid Calm & Energy! [F] Pass +1h | [WASD/E] Stand Up";
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
            ctx.ui.toastTimer = 3.4f;
            break;
        }

        default:
            break;
    }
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

    // Burnout / Strain / Homesick fumble chance check with comedic IT quips!
    if (ctx.tech.repairFumbleChance > 0.0f) {
        const int roll = static_cast<int>(ctx.simTime * 1000.0) % 100;
        if (roll < static_cast<int>(ctx.tech.repairFumbleChance * 100.0f)) {
            const char* retryHint = (act == InteractAction::QUICK_INSTALL_CRATE) ? "[Q] or [E]" : "[E]";
            static constexpr const char* kFumbles[5] = {
                "Burnout Fumble! Dropped the 10mm socket into the abyss - press {} to retry!",
                "Oops! Plugged USB-A in upside down... THREE times! Press {} to retry!",
                "Fumble! Zapped yourself with static electricity - press {} to retry!",
                "Wait... why are there 3 leftover screws?! Press {} to retry!",
                "Tool slipped! Bit judged you silently from the corner - press {} to retry!"
            };
            const int fi = (static_cast<int>(ctx.simTime * 17.0) + ctx.economy.dayNumber) % 5;
            audio.PlayBoing();
            ctx.world.cameraShake = std::max(ctx.world.cameraShake, 3.0f);
            SpawnWorldSpeechBubble(ctx.world, ctx.world.activeScene, {ctx.tech.pos.x, ctx.tech.pos.y - 44.0f},
                                   "*BOING* FUMBLED!", 2.4f, {254, 243, 199, 255}, TextureStyleSpec::SCHEM_AMBER);
            ctx.ui.toastText = fmt::format(fmt::runtime(kFumbles[fi]), retryHint);
            ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 3.2f;
            return;
        }
    }

    const double spTipMult = static_cast<double>(GetSpouseArchetype(ctx.profile.spouseId).tipBonusMult);
    const double harmonyMult = (ctx.economy.homeHarmonyTimer > 0.0f) ? (1.15 * spTipMult) : spTipMult;

    if (act == InteractAction::CLEAN_RADIATOR) {
        ctx.server.dustLevel = 0.0f;
        ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 4.0f);
        const double bonus = std::round(18.0 * harmonyMult);
        ctx.economy.personalMoney += bonus;
        RecordPlayerAction(ctx, 20.0f);
        audio.PlayRepair();
        audio.PlayCoin();
        ctx.ui.toastText = fmt::format("Cleaned Radiator Mesh (+${:.0f} Pers Service Bonus) - 100% Cooling Restored!", bonus);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 2.8f;
        NotifyMaintenanceDone(ctx, audio);
    } else if (act == InteractAction::RESET_BREAKER) {
        if (ctx.server.breakerTripped) {
            ctx.server.breakerTripped = false;
            if (ctx.server.spareFuses > 0) ctx.server.spareFuses -= 1;
            RecordPlayerAction(ctx, 10.0f);
            audio.PlayRepair();
            ctx.ui.toastText = "Main Breaker Reset (-1 Spare Fuse) - SLA fine bleeding stopped!";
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
        const double bonus = std::round(16.0 * harmonyMult);
        ctx.economy.personalMoney += bonus;
        RecordPlayerAction(ctx, 18.0f);
        audio.PlayRepair();
        audio.PlayCoin();
        ctx.ui.toastText = fmt::format("Fiber Patch Terminated Cleanly (+${:.0f} Pers Bonus) - 100% Uplink!", bonus);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
        ctx.ui.toastTimer = 2.8f;
        NotifyMaintenanceDone(ctx, audio);
    } else if (act == InteractAction::QUICK_INSTALL_CRATE) {
        CompleteCarriedHardwareInstall(ctx, 0, audio);
    } else if (act == InteractAction::INSTALL_CRATE) {
        ctx.tech.heldItem = HeldItemKind::NONE;
        int targetIdx = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
        if (!ctx.server.clusters[static_cast<size_t>(targetIdx)].unlocked) {
            targetIdx = 0;
        }
        auto& cl = ctx.server.clusters[static_cast<size_t>(targetIdx)];
        const int tierCoreCap = (ctx.world.datacenterRoomTier >= 4) ? 12 : (ctx.world.datacenterRoomTier >= 3 ? 9 : 6);
        const int maxAllowed = std::min(cl.maxCores, tierCoreCap);
        bool rackTopologyChanged = false;
        if (cl.unlocked && cl.installedCores < maxAllowed) {
            cl.installedCores += 1;
            if (cl.installedCores == 6) rackTopologyChanged = true;
        } else {
            cl.hbmMaxTokPerSec += 55.0f;
            ctx.server.currentTempC = std::max(ctx.server.ambientTempC + 4.0f, ctx.server.currentTempC - 5.0f);
        }
        if (rackTopologyChanged) {
            RebuildDatacenterTier(ctx.world, ctx.world.datacenterRoomTier, &ctx.server);
        }
        const double bonus = std::round(25.0 * harmonyMult);
        ctx.economy.personalMoney += bonus;
        RecordPlayerAction(ctx, 24.0f);
        audio.PlayRepair();
        audio.PlayCoin();
        ctx.ui.toastText = fmt::format("Installed Server Hardware Crate into Cluster {} (+${:.0f} Pers Bonus)!", cl.id, bonus);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
        ctx.ui.toastTimer = 3.0f;
        NotifyCrateInstalled(ctx, audio);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
}

} // namespace yit
