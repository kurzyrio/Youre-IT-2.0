#include "world.hpp"
#include "campaign.hpp"
#include "math_utils.hpp"
#include "minigames.hpp"
#include "progression.hpp"
#include "sim.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <cmath>

namespace yit {

namespace {

sf::FloatRect ClosedDoorColliderForCheck(const DoorEntity& d) {
    const float wx = static_cast<float>(d.tileX * TextureStyleSpec::TILE_SIZE);
    const float wy = static_cast<float>(d.tileY * TextureStyleSpec::TILE_SIZE);
    if (d.orientation == DoorOrientation::HORIZONTAL) {
        return {{wx, wy + 8.0f}, {32.0f, 22.0f}};
    }
    return {{wx + 10.0f, wy}, {12.0f, 32.0f}};
}

float GetPropPriorityPenalty(InteractAction action) {
    switch (action) {
        case InteractAction::SIT_SEAT:
        case InteractAction::DRINK_WATER:
        case InteractAction::REST_CLINIC_BED:
            return 6.0f;
        case InteractAction::TEND_PLANT:
        case InteractAction::READ_BOOKSHELF:
        case InteractAction::INSPECT_HVAC:
        case InteractAction::INTERACT_FLAVOR_PROP:
            return 14.0f;
        default:
            return 0.0f;
    }
}

bool GetBuildingFrontSpec(const BuildingStructure& b, sf::FloatRect& outTrigger,
                          sf::FloatRect& outClickBox, sf::Vector2f& outPromptPos,
                          std::string& outLabel, float& outPriorityPenalty) {
    if (b.scene != SceneId::EXTERIOR_CITY) return false;
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);
    const float bX = static_cast<float>(b.tileX) * T;
    const float bBot = static_cast<float>(b.tileY + b.heightTiles) * T;

    float doorRelX = 0.0f;
    switch (b.spriteSlot) {
        case 8: // Parisian Bakery Cafe
            doorRelX = 104.0f;
            outLabel = "Order at Parisian Bakery Cafe [E]";
            outPriorityPenalty = 0.0f;
            break;
        case 5: // Maple Cottage (House B)
            doorRelX = 134.0f;
            outLabel = "Knock at Maple Cottage [E]";
            outPriorityPenalty = 10.0f;
            break;
        case 6: // Tudor Cottage (House C)
            doorRelX = 112.0f;
            outLabel = "Knock at Tudor Cottage [E]";
            outPriorityPenalty = 10.0f;
            break;
        case 7: // Warm Brick Apartment Terrace
            doorRelX = 144.0f;
            outLabel = "Check Apartment Bulletin Board [E]";
            outPriorityPenalty = 10.0f;
            break;
        case 11: // Cedar Creative Studio Loft
            doorRelX = 98.0f;
            outLabel = "Visit Cedar Indie Studio Loft [E]";
            outPriorityPenalty = 10.0f;
            break;
        case 10: // Grand Park Gazebo
            doorRelX = 78.0f;
            outLabel = "Sit on Park Gazebo Steps [E]";
            outPriorityPenalty = 6.0f;
            break;
        default:
            return false;
    }

    outTrigger = {{bX + doorRelX - 4.0f, bBot - 16.0f}, {40.0f, 24.0f}};
    outClickBox = {{bX + doorRelX - 10.0f, bBot - 64.0f}, {52.0f, 72.0f}};
    outPromptPos = {bX + doorRelX + 16.0f, bBot - 22.0f};
    return true;
}

} // namespace

sf::FloatRect GetPlayerFootBox(sf::Vector2f footPos) {
    return {{footPos.x - 8.0f, footPos.y - 10.0f}, {16.0f, 10.0f}};
}

bool CheckSolidCollision(const WorldState& world, SceneId scene, const sf::FloatRect& footBox, int ignoreDoorId) {
    const SceneMap& map = world.scenes[static_cast<size_t>(scene)];
    const float T = static_cast<float>(TextureStyleSpec::TILE_SIZE);

    const int minTx = static_cast<int>(std::floor(footBox.position.x / T));
    const int maxTx = static_cast<int>(std::floor((footBox.position.x + footBox.size.x - 0.01f) / T));
    const int minTy = static_cast<int>(std::floor(footBox.position.y / T));
    const int maxTy = static_cast<int>(std::floor((footBox.position.y + footBox.size.y - 0.01f) / T));

    for (int ty = minTy; ty <= maxTy; ++ty) {
        for (int tx = minTx; tx <= maxTx; ++tx) {
            if (map.IsSolidTile(tx, ty)) {
                return true;
            }
        }
    }

    for (const auto& d : world.doors) {
        if (d.scene != scene || d.id == ignoreDoorId || d.isOpen) continue;
        if (math::RectIntersects(footBox, d.GetCollider())) {
            return true;
        }
    }

    for (const auto& p : world.props) {
        if (p.scene != scene || !p.isSolid || p.footCollider.size.x <= 0.0f) continue;
        if (math::RectIntersects(footBox, p.footCollider)) {
            return true;
        }
    }

    for (const auto& n : world.npcs) {
        if (n.scene != scene) continue;
        // Skip foot-collision when Bit the Cat is perched atop a Server Rack or NOC Keyboard!
        if (n.role == NpcRole::SERVER_CAT && world.bitMode != WorldState::BitMischiefMode::LOUNGE) continue;
        if (math::RectIntersects(footBox, n.GetFootCollider())) {
            return true;
        }
    }

    // Stopped vehicles yielding at crosswalks/intersections are solid to walk around (unified <= 15 px/s threshold);
    // moving lane vehicles (> 15 px/s) remain enterable so UpdateTraffic resolves impacts accurately.
    if (scene == SceneId::EXTERIOR_CITY) {
        for (const auto& v : world.vehicles) {
            if (v.currentSpeed <= 15.0f && math::RectIntersects(footBox, v.GetCollider())) {
                return true;
            }
        }
    }

    return false;
}

void SitTechnicianAtSpot(GameContext& ctx, sf::Vector2f seatPos, FacingDir facing,
                         float comfortRate, const std::string& spotName, const AudioBank* audio) {
    if (!ctx.tech.isSeated) {
        ctx.tech.preSitPos = ctx.tech.pos;
    }
    ctx.tech.isSeated = true;
    ctx.tech.sitAnchorPos = seatPos;
    ctx.tech.pos = seatPos;
    ctx.tech.sitFacing = facing;
    ctx.tech.facing = facing;
    ctx.tech.isMoving = false;
    ctx.tech.isSprinting = false;
    ctx.tech.walkAnimFrame = 0;
    ctx.tech.knockbackVel = {0.0f, 0.0f};
    ctx.tech.sitComfortRate = std::clamp(comfortRate, 0.8f, 2.0f);
    ctx.tech.sitParticleTimer = 1.4f;
    ctx.tech.seatedSpotName = spotName;
    if (audio != nullptr) {
        audio->PlaySlotSwitch();
    }
}

bool StandUpFromSeat(GameContext& ctx, const AudioBank* audio) {
    if (!ctx.tech.isSeated) return false;
    ctx.tech.isSeated = false;
    sf::Vector2f restore = ctx.tech.preSitPos;
    if (CheckSolidCollision(ctx.world, ctx.world.activeScene, GetPlayerFootBox(restore))) {
        static constexpr sf::Vector2f kDirs[8] = {
            {0.0f, 1.0f}, {0.0f, -1.0f}, {1.0f, 0.0f}, {-1.0f, 0.0f},
            {0.707f, 0.707f}, {-0.707f, 0.707f}, {0.707f, -0.707f}, {-0.707f, -0.707f}
        };
        static constexpr float kRadii[4] = {10.0f, 18.0f, 28.0f, 40.0f};
        bool found = false;
        for (float rad : kRadii) {
            for (const auto& d : kDirs) {
                const sf::Vector2f cand = ctx.tech.sitAnchorPos + d * rad;
                if (!CheckSolidCollision(ctx.world, ctx.world.activeScene, GetPlayerFootBox(cand))) {
                    restore = cand;
                    found = true;
                    break;
                }
            }
            if (found) break;
        }
    }
    ctx.tech.pos = restore;
    ctx.tech.seatedSpotName.clear();
    if (audio != nullptr) {
        audio->PlaySlotSwitch();
    }
    return true;
}

bool PassTimeWhileSeated(GameContext& ctx, const AudioBank& audio) {
    if (!ctx.tech.isSeated) return false;
    const float nextTod = ctx.world.timeOfDay01 + (1.0f / 24.0f);
    if (nextTod >= 1.0f) {
        ctx.world.timeOfDay01 = std::fmod(nextTod, 1.0f);
        AdvanceMidnightDayRollover(ctx, audio);
    } else {
        ctx.world.timeOfDay01 = nextTod;
    }

    ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 14.0f * ctx.tech.sitComfortRate);
    ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 14.0f * ctx.tech.sitComfortRate);
    ctx.tech.chronicStrain = std::max(0.0f, ctx.tech.chronicStrain - 4.0f * ctx.tech.sitComfortRate);
    ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f * ctx.tech.sitComfortRate);
    ctx.tech.stamina = ctx.tech.maxStamina;
    if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
        RecordHomeVisitHarmony(ctx, audio, true);
    }
    RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
    audio.PlayHeal();
    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                           {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                           WorldState::ParticleKind::SPARKLE, 4);

    const int totalMins = static_cast<int>(std::fmod(std::max(0.0f, ctx.world.timeOfDay01), 1.0f) * 24.0f * 60.0f);
    const int hr24 = (totalMins / 60) % 24;
    const int mins = (totalMins % 60 / 5) * 5;
    const int hr12 = (hr24 % 12 == 0) ? 12 : (hr24 % 12);
    const std::string clockStr = fmt::format("{}:{:02d} {}", hr12, mins, hr24 >= 12 ? "PM" : "AM");
    const std::string spot = ctx.tech.seatedSpotName.empty() ? "Bench" : ctx.tech.seatedSpotName;
    ctx.ui.toastText = fmt::format("Rested +1h on {} (now {}) | +Energy, -Stress & Calm!", spot, clockStr);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 3.0f;
    return true;
}

void MoveTechnicianWithSlidingAABB(GameContext& ctx, sf::Vector2f moveDir, float baseSpeed, float dt,
                                   const AudioBank* audio, bool sprintHeld) {
    if (ctx.tech.hitFlashTimer > 0.0f) {
        ctx.tech.hitFlashTimer = std::max(0.0f, ctx.tech.hitFlashTimer - dt);
    }
    if (ctx.tech.sprintExhaustTimer > 0.0f) {
        ctx.tech.sprintExhaustTimer = std::max(0.0f, ctx.tech.sprintExhaustTimer - dt);
    }
    if (ctx.tech.skidDustCooldown > 0.0f) {
        ctx.tech.skidDustCooldown = std::max(0.0f, ctx.tech.skidDustCooldown - dt);
    }

    sf::Vector2f wish{0.0f, 0.0f};
    const bool canVoluntaryMove = !ctx.transition.inputLocked &&
                                  ctx.transition.phase == TransitionPhase::NONE &&
                                  !ctx.tech.isPerformingTask &&
                                  ctx.ui.activeModal == ActiveModal::NONE;

    if (ctx.tech.isSeated) {
        if (canVoluntaryMove && math::Length(moveDir) > 0.10f) {
            StandUpFromSeat(ctx, audio);
        } else {
            ctx.tech.pos = ctx.tech.sitAnchorPos;
            ctx.tech.facing = ctx.tech.sitFacing;
            ctx.tech.isMoving = false;
            ctx.tech.isSprinting = false;
            ctx.tech.walkAnimFrame = 0;
            ctx.tech.knockbackVel = {0.0f, 0.0f};
            ctx.tech.stamina = std::min(ctx.tech.maxStamina, ctx.tech.stamina + 55.0f * dt);
            return;
        }
    }

    const bool wasSprinting = ctx.tech.isSprinting;
    ctx.tech.isSprinting = false;

    if (canVoluntaryMove) {
        const float len = math::Length(moveDir);
        if (len > 0.05f) {
            const float clampedLen = std::min(1.0f, len);
            const sf::Vector2f norm = moveDir / len;

            // Expressive skid-turn dust puff when reversing direction abruptly while running!
            if (ctx.tech.skidDustCooldown <= 0.0f && math::Length(ctx.tech.prevMoveDir) > 0.5f) {
                const float dot = ctx.tech.prevMoveDir.x * norm.x + ctx.tech.prevMoveDir.y * norm.y;
                if (dot < -0.55f) {
                    ctx.tech.skidDustCooldown = 0.35f;
                    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                           {ctx.tech.pos.x, ctx.tech.pos.y - 2.0f},
                                           WorldState::ParticleKind::DUST_B, 2);
                }
            }
            ctx.tech.prevMoveDir = norm;

            const bool canSprintNow = sprintHeld &&
                                      ctx.tech.sprintExhaustTimer <= 0.0f &&
                                      ctx.tech.stamina > (wasSprinting ? 0.5f : 6.0f);
            float sprintBoost = 1.0f;
            if (canSprintNow) {
                ctx.tech.isSprinting = true;
                const bool carryingCrate = (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE);
                sprintBoost = carryingCrate ? 1.25f : 1.55f;

                float drainRate = carryingCrate ? 36.0f : 28.0f;
                drainRate *= std::max(0.55f, 1.0f - 0.15f * static_cast<float>(ctx.tech.gear.runningShoesLv));
                if (ctx.tech.coffeeBoostTimer > 0.0f) drainRate *= 0.72f;
                ctx.tech.stamina = std::max(0.0f, ctx.tech.stamina - drainRate * dt);

                if (!wasSprinting) {
                    if (audio != nullptr) {
                        audio->PlaySprintBurst();
                        TriggerTutorial(ctx, TutorialId::SPRINT_INTRO, *audio);
                    }
                    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                           {ctx.tech.pos.x - norm.x * 8.0f, ctx.tech.pos.y - 2.0f},
                                           WorldState::ParticleKind::DUST_A, 2);
                }

                ctx.tech.sprintDustTimer += dt;
                if (ctx.tech.sprintDustTimer >= 0.15f) {
                    ctx.tech.sprintDustTimer = 0.0f;
                    const auto dustKind = ((static_cast<int>(ctx.simTime * 10.0) % 2) == 0)
                                        ? WorldState::ParticleKind::DUST_A
                                        : WorldState::ParticleKind::DUST_B;
                    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                           {ctx.tech.pos.x - norm.x * 7.0f, ctx.tech.pos.y - 1.0f},
                                           dustKind, 1);
                }

                if (ctx.tech.stamina <= 0.01f) {
                    ctx.tech.stamina = 0.0f;
                    ctx.tech.sprintExhaustTimer = 1.8f;
                    ctx.tech.isSprinting = false;
                    sprintBoost = 1.0f;
                    SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                           {ctx.tech.pos.x, ctx.tech.pos.y - 28.0f},
                                           WorldState::ParticleKind::SWEAT, 2);
                    SpawnFloatingTextPopup(ctx.world, ctx.world.activeScene,
                                           {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                                           "WINDED!", TextureStyleSpec::SCHEM_AMBER);
                }
            }

            const float effSpeed = baseSpeed * ctx.tech.walkSpeedMult * sprintBoost * clampedLen;
            wish = norm * effSpeed;

            if (std::abs(norm.x) > std::abs(norm.y) * 1.05f) {
                ctx.tech.facing = (norm.x >= 0.0f) ? FacingDir::EAST : FacingDir::WEST;
            } else {
                ctx.tech.facing = (norm.y >= 0.0f) ? FacingDir::SOUTH : FacingDir::NORTH;
            }
            ctx.tech.isMoving = true;
            const float animMult = ctx.tech.isSprinting ? 1.58f : 1.0f;
            ctx.tech.walkAnimTimer += dt * (6.5f + 2.5f * ctx.tech.walkSpeedMult) * animMult;
            ctx.tech.walkAnimFrame = static_cast<int>(ctx.tech.walkAnimTimer) % 4;
        } else {
            ctx.tech.isMoving = false;
            ctx.tech.walkAnimTimer += dt * 2.0f;
            ctx.tech.walkAnimFrame = static_cast<int>(ctx.tech.walkAnimTimer) % 2;
        }
    } else {
        ctx.tech.isMoving = false;
        ctx.tech.walkAnimFrame = 0;
    }

    // Smooth Stamina regeneration when not sprinting
    if (!ctx.tech.isSprinting && ctx.tech.stamina < ctx.tech.maxStamina) {
        float regen = ctx.tech.isMoving ? 16.0f : 34.0f;
        if (ctx.tech.energy < 25.0f) regen *= 0.62f;
        if (ctx.tech.coffeeBoostTimer > 0.0f) regen *= 1.25f;
        if (ctx.tech.sprintExhaustTimer > 0.0f) regen *= 0.55f;
        ctx.tech.stamina = std::min(ctx.tech.maxStamina, ctx.tech.stamina + regen * dt);
    }

    const sf::Vector2f totalVel = wish + ctx.tech.knockbackVel;

    const float decay = std::exp(-8.5f * dt);
    ctx.tech.knockbackVel *= decay;
    if (math::Length(ctx.tech.knockbackVel) < 3.0f) {
        ctx.tech.knockbackVel = {0.0f, 0.0f};
    }

    const sf::Vector2f prevPos = ctx.tech.pos;
    // Gentle depenetration fallback if a newly spawned prop or stopping vehicle overlaps player footBox
    if (CheckSolidCollision(ctx.world, ctx.world.activeScene, GetPlayerFootBox(ctx.tech.pos))) {
        static constexpr sf::Vector2f kDirs[8] = {
            {0.0f, 1.0f}, {0.0f, -1.0f}, {1.0f, 0.0f}, {-1.0f, 0.0f},
            {0.707f, 0.707f}, {-0.707f, 0.707f}, {0.707f, -0.707f}, {-0.707f, -0.707f}
        };
        static constexpr float kRadii[5] = {4.0f, 8.0f, 14.0f, 22.0f, 32.0f};
        bool rescued = false;
        for (float rad : kRadii) {
            for (const auto& d : kDirs) {
                const sf::Vector2f candPos = ctx.tech.pos + d * rad;
                if (!CheckSolidCollision(ctx.world, ctx.world.activeScene, GetPlayerFootBox(candPos))) {
                    ctx.tech.pos = candPos;
                    rescued = true;
                    break;
                }
            }
            if (rescued) break;
        }
    }
    if (std::abs(totalVel.x) > 0.001f) {
        const float nextX = ctx.tech.pos.x + totalVel.x * dt;
        const sf::FloatRect testX = GetPlayerFootBox({nextX, ctx.tech.pos.y});
        if (!CheckSolidCollision(ctx.world, ctx.world.activeScene, testX)) {
            ctx.tech.pos.x = nextX;
        } else {
            ctx.tech.knockbackVel.x = 0.0f;
        }
    }

    if (std::abs(totalVel.y) > 0.001f) {
        const float nextY = ctx.tech.pos.y + totalVel.y * dt;
        const sf::FloatRect testY = GetPlayerFootBox({ctx.tech.pos.x, nextY});
        if (!CheckSolidCollision(ctx.world, ctx.world.activeScene, testY)) {
            ctx.tech.pos.y = nextY;
        } else {
            ctx.tech.knockbackVel.y = 0.0f;
        }
    }

    if (ctx.tech.isSprinting) {
        const float movedPx = math::Distance(prevPos, ctx.tech.pos);
        ctx.tech.totalSprintDistPx += movedPx;
        if (audio != nullptr && ctx.tech.totalSprintDistPx >= 16000.0f) {
            NotifySprintDistance(ctx, *audio);
        }
    }

    // Gentle low-volume surface-aware footsteps while walking/sprinting
    if (ctx.tech.isMoving && audio != nullptr) {
        float stepPeriod = std::max(0.16f, 0.30f / std::max(0.75f, ctx.tech.walkSpeedMult));
        if (ctx.tech.isSprinting) stepPeriod *= 0.68f;
        ctx.world.footstepTimer += dt;
        if (ctx.world.footstepTimer >= stepPeriod) {
            ctx.world.footstepTimer = 0.0f;
            int surfaceKind = 2; // Outdoor asphalt / sidewalk / grass
            if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
                surfaceKind = 1; // Warm wood planks / rug
            } else if (ctx.world.activeScene != SceneId::EXTERIOR_CITY) {
                surfaceKind = 0; // Interior tile / server floor
            }
            audio->PlayFootstep(surfaceKind, ctx.tech.isSprinting);
        }
    } else {
        ctx.world.footstepTimer = 0.22f;
    }
}

void BeginSceneTransition(GameContext& ctx, SceneId destScene, sf::Vector2f spawnTile,
                          FacingDir facing, bool medicalWarp,
                          float medicalFee, const std::string& dialogue) {
    if (ctx.transition.phase != TransitionPhase::NONE) return;
    if (ctx.tech.isSeated) {
        StandUpFromSeat(ctx, nullptr);
    }
    ctx.transition.phase = TransitionPhase::FADE_OUT;
    ctx.transition.alpha = 0.0f;
    ctx.transition.targetScene = destScene;
    ctx.transition.targetSpawnPos = spawnTile * static_cast<float>(TextureStyleSpec::TILE_SIZE);
    ctx.transition.targetFacing = facing;
    ctx.transition.inputLocked = true;
    ctx.transition.medicalWarp = medicalWarp;
    ctx.transition.medicalFeeDeducted = medicalFee;
    ctx.transition.arrivalDialogue = dialogue;
    ctx.tech.isPerformingTask = false;
    ctx.tech.taskProgress = 0.0f;
    ctx.tech.activeTaskAction = InteractAction::NONE;
    ctx.ui.activeModal = ActiveModal::NONE;
}

void UpdateTransition(GameContext& ctx, float dt) {
    TransitionState& tr = ctx.transition;
    if (tr.phase == TransitionPhase::NONE) return;

    if (tr.phase == TransitionPhase::FADE_OUT) {
        tr.alpha = std::min(1.0f, tr.alpha + tr.speed * dt);
        if (tr.alpha >= 1.0f) {
            tr.phase = TransitionPhase::SWAP_SCENE;
        }
    } else if (tr.phase == TransitionPhase::SWAP_SCENE) {
        ctx.world.activeScene = tr.targetScene;
        ctx.tech.pos = tr.targetSpawnPos;
        ctx.tech.facing = tr.targetFacing;
        ctx.tech.knockbackVel = {0.0f, 0.0f};
        ctx.tech.isMoving = false;
        ctx.tech.isPerformingTask = false;
        ctx.tech.taskProgress = 0.0f;
        ctx.tech.activeTaskAction = InteractAction::NONE;

        // Clamp camera target cleanly inside destination scene bounds on swap (no single-frame off-edge snap)
        sf::Vector2f camT = {tr.targetSpawnPos.x, tr.targetSpawnPos.y - 14.0f};
        const SceneMap& map = ctx.world.scenes[static_cast<size_t>(tr.targetScene)];
        const float worldW = static_cast<float>(map.cols * TextureStyleSpec::TILE_SIZE);
        const float worldH = static_cast<float>(map.rows * TextureStyleSpec::TILE_SIZE);
        const float curZoom = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);
        const float halfW = static_cast<float>(ctx.screenWidth) / (2.0f * curZoom);
        const float halfH = static_cast<float>(ctx.screenHeight) / (2.0f * curZoom);
        const bool isIndoor = (tr.targetScene != SceneId::EXTERIOR_CITY);
        const float topPad = isIndoor ? (136.0f / curZoom) : 0.0f;
        const float botPad = isIndoor ? (116.0f / curZoom) : 0.0f;
        const float sidePad = isIndoor ? (64.0f / curZoom) : 0.0f;
        if (halfW - sidePad < worldW - halfW + sidePad) {
            camT.x = std::clamp(camT.x, halfW - sidePad, worldW - halfW + sidePad);
        } else {
            camT.x = worldW * 0.5f;
        }
        if (halfH - topPad < worldH - halfH + botPad) {
            camT.y = std::clamp(camT.y, halfH - topPad, worldH - halfH + botPad);
        } else {
            camT.y = worldH * 0.5f - (topPad - botPad) * 0.5f;
        }
        ctx.smoothCamTarget = camT;
        ctx.ui.locationBannerText = map.displayName;
        ctx.ui.locationBannerTimer = 2.6f;

        if (!tr.arrivalDialogue.empty()) {
            ctx.ui.dialogueSpeaker = tr.medicalWarp ? "Dr. Elena Vance" : "Location";
            ctx.ui.dialogueText = tr.arrivalDialogue;
            ctx.ui.dialoguePortraitId = tr.medicalWarp ? 12 : -1;
            ctx.ui.dialoguePortraitExpr = tr.medicalWarp ? 2 : 0;
            ctx.ui.dialogueTimer = tr.medicalWarp ? 6.5f : 3.0f;
        }
        tr.phase = TransitionPhase::FADE_IN;
    } else if (tr.phase == TransitionPhase::FADE_IN) {
        tr.alpha = std::max(0.0f, tr.alpha - tr.speed * dt);
        if (tr.alpha <= 0.0f) {
            tr.alpha = 0.0f;
            tr.phase = TransitionPhase::NONE;
            tr.inputLocked = false;
            tr.medicalWarp = false;
            tr.arrivalDialogue.clear();
        }
    }
}

InteractionCandidate FindNearestInteraction(const GameContext& ctx, float maxDistPx) {
    InteractionCandidate best;
    if (ctx.tech.isSeated) return best;

    float bestScore = maxDistPx + 16.0f;
    const SceneId scene = ctx.world.activeScene;
    const sf::Vector2f probe = {ctx.tech.pos.x, ctx.tech.pos.y - 6.0f};

    for (const auto& d : ctx.world.doors) {
        if (d.scene != scene) continue;
        const sf::FloatRect bounds = d.GetBounds();
        const float dist = math::DistPointToRect(probe, bounds);
        if (dist <= maxDistPx && dist <= bestScore) {
            bestScore = dist;
            best.valid = true;
            best.isDoor = true;
            best.isNpc = false;
            best.isBuilding = false;
            best.entityId = d.id;
            best.action = InteractAction::NONE;
            best.worldPos = {bounds.position.x + bounds.size.x * 0.5f, bounds.position.y + 4.0f};
            best.highlightRect = bounds;
            best.label = d.isScenePortal ? d.label : (d.isOpen ? "Close Door [E]" : "Open Door [E]");
        }
    }

    for (const auto& n : ctx.world.npcs) {
        if (n.scene != scene) continue;
        const bool bitPerched = (n.role == NpcRole::SERVER_CAT &&
                                 ctx.world.bitMode != WorldState::BitMischiefMode::LOUNGE);
        const float dist = math::Distance(probe, {n.pos.x, n.pos.y - 10.0f});
        // Give perched Bit clear priority over the Rack C1 / NOC Desk underneath him!
        // Use a strictly negative score within reach so a 0px-distance prop footCollider can never steal [E].
        const float reachLimit = bitPerched ? (maxDistPx + 14.0f) : maxDistPx;
        const float scoreDist = bitPerched ? (dist - 64.0f) : dist;
        if (dist <= reachLimit && scoreDist <= bestScore) {
            bestScore = scoreDist;
            best.valid = true;
            best.isDoor = false;
            best.isNpc = true;
            best.isBuilding = false;
            best.entityId = n.id;
            best.action = n.action;
            best.worldPos = {n.pos.x, n.pos.y - (bitPerched ? 24.0f : 14.0f)};
            best.highlightRect = {};
            best.label = n.promptText;
            if (n.role == NpcRole::SERVER_CAT) {
                if (ctx.world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK) {
                    best.label = "Shoo Bit Off Rack [E] / Treats [1-5]";
                } else if (ctx.world.bitMode == WorldState::BitMischiefMode::TYPING_ON_KEYBOARD) {
                    best.label = "Scoop Bit Off Keyboard [E]";
                }
            } else if (n.role == NpcRole::BOSS && ctx.economy.bossStandupPending) {
                best.label = "URGENT: Brief Mr. Hale (Standup!) [E]";
            } else if (n.role == NpcRole::DOCTOR && ctx.tech.chronicStrain >= 45.0f) {
                best.label = fmt::format("Dr. Vance: Clear {:.0f}% Tech Strain [E]", ctx.tech.chronicStrain);
            }
        }
    }

    for (const auto& p : ctx.world.props) {
        if (p.scene != scene || p.action == InteractAction::NONE) continue;
        if (p.kind == PropKind::HARDWARE_CRATE &&
            ctx.server.deliveredCrates.empty() && ctx.server.pendingDeliveryCrates <= 0) continue;

        const sf::FloatRect hitRect = (p.isSolid && p.footCollider.size.x > 0.0f)
                                    ? p.footCollider
                                    : sf::FloatRect{{p.visualRect.position.x + 14.0f, p.visualRect.position.y + 24.0f},
                                                    {36.0f, 34.0f}};
        const float dist = math::DistPointToRect(probe, hitRect);
        const float scoreDist = dist + GetPropPriorityPenalty(p.action);
        if (dist <= maxDistPx && scoreDist <= bestScore) {
            bestScore = scoreDist;
            best.valid = true;
            best.isDoor = false;
            best.isNpc = false;
            best.isBuilding = false;
            best.entityId = p.id;
            best.action = p.action;
            best.worldPos = {p.visualRect.position.x + p.visualRect.size.x * 0.5f, p.visualRect.position.y + 6.0f};
            best.highlightRect = p.visualRect;
            best.label = p.promptText;
            if (p.kind == PropKind::HARDWARE_CRATE && !ctx.server.deliveredCrates.empty()) {
                const auto& front = ctx.server.deliveredCrates.front();
                best.label = (ctx.server.deliveredCrates.size() > 1)
                             ? fmt::format("Pick Up: {} (+{}) [E]", front.label, ctx.server.deliveredCrates.size() - 1)
                             : fmt::format("Pick Up: {} [E]", front.label);
            } else if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                       ctx.tech.carriedOrder.kind != PendingUpgradeKind::NONE) {
                if (IsStationValidForOrder(p.action, ctx.tech.carriedOrder.kind)) {
                    best.label = fmt::format("Tune: {} [E] | Quick Bolt [Q]", ctx.tech.carriedOrder.label);
                } else if ((p.action == InteractAction::INSPECT_RACK ||
                            (p.action == InteractAction::RESET_BREAKER && !ctx.server.breakerTripped) ||
                            (p.action == InteractAction::CLEAN_RADIATOR && ctx.server.dustLevel < 0.06f) ||
                            (p.action == InteractAction::CRIMP_FIBER && !ctx.server.fiberLoose) ||
                            p.action == InteractAction::USE_WORKBENCH)) {
                    best.label = fmt::format("Requires {} ([X] Drop Crate)", GetInstallStationName(ctx.tech.carriedOrder.kind));
                }
            } else if (p.kind == PropKind::OFFICE_PRINTER) {
                best.label = ctx.world.printerJammed
                             ? "SMACK Haunted Printer! (PC LOAD LETTER) [E]"
                             : "Check Office Printer [E]";
            }
        }
    }

    // Check interactable exterior building fronts (Cafe, Neighbor Cottages, Apartment Board, Indie Loft, Park Gazebo)
    if (scene == SceneId::EXTERIOR_CITY) {
        for (const auto& b : ctx.world.buildings) {
            sf::FloatRect trig, clickBox;
            sf::Vector2f pPos;
            std::string bLbl;
            float penalty = 0.0f;
            if (!GetBuildingFrontSpec(b, trig, clickBox, pPos, bLbl, penalty)) continue;
            const float dist = math::DistPointToRect(probe, trig);
            const float scoreDist = dist + penalty;
            if (dist <= maxDistPx && scoreDist <= bestScore) {
                bestScore = scoreDist;
                best.valid = true;
                best.isDoor = false;
                best.isNpc = false;
                best.isBuilding = true;
                best.entityId = b.id;
                best.action = InteractAction::INTERACT_BUILDING_FRONT;
                best.worldPos = pPos;
                best.highlightRect = trig;
                best.label = bLbl;
            }
        }
    }

    return best;
}

namespace {

void ExecuteInteractionCandidate(GameContext& ctx, const InteractionCandidate& cand, const AudioBank& audio) {
    if (!cand.valid) return;

    if (cand.isDoor) {
        for (auto& d : ctx.world.doors) {
            if (d.id != cand.entityId) continue;
            if (d.isScenePortal) {
                audio.PlayDoor();
                BeginSceneTransition(ctx, d.destScene, d.destSpawnTile, d.destFacing);
                return;
            }
            if (d.isOpen) {
                const sf::FloatRect closedBox = ClosedDoorColliderForCheck(d);
                if (math::RectIntersects(GetPlayerFootBox(ctx.tech.pos), closedBox)) {
                    ctx.ui.toastText = "Step clear of the doorway before closing it.";
                    ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                    ctx.ui.toastTimer = 2.0f;
                    audio.PlayAlert();
                    return;
                }
            }
            d.isOpen = !d.isOpen;
            audio.PlayDoor();
            return;
        }
        return;
    }

    if (cand.isBuilding) {
        for (const auto& b : ctx.world.buildings) {
            if (b.id == cand.entityId) {
                InteractWithBuildingFront(ctx, b, audio);
                return;
            }
        }
        return;
    }

    // Track which cluster was clicked if interacting directly with a physical rack
    if (!cand.isNpc) {
        for (const auto& p : ctx.world.props) {
            if (p.id == cand.entityId && p.clusterRef >= 0 && p.clusterRef < 3) {
                ctx.server.selectedClusterIdx = p.clusterRef;
                break;
            }
        }
    }

    auto tryInstallCarriedHere = [&](InteractAction stationAct) -> bool {
        if (ctx.tech.heldItem != HeldItemKind::HARDWARE_CRATE) return false;
        if (ctx.tech.carriedOrder.kind == PendingUpgradeKind::NONE) {
            ctx.tech.carriedOrder = {PendingUpgradeKind::INSTALL_CRATE, ctx.server.selectedClusterIdx, "Server Core Crate", 0.0f};
        }
        if (IsStationValidForOrder(stationAct, ctx.tech.carriedOrder.kind)) {
            if (ctx.tech.carriedOrder.kind == PendingUpgradeKind::INSTALL_CRATE) {
                ctx.tech.carriedOrder.clusterIdx = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
            }
            StartInstallMinigameForOrder(ctx, ctx.tech.carriedOrder, audio);
            return true;
        }
        audio.PlayAlert();
        ctx.ui.toastText = fmt::format("Carry [{}] to {} [E] (or press [X] to return crate to Drop Mat)!",
                                       ctx.tech.carriedOrder.label,
                                       GetInstallStationName(ctx.tech.carriedOrder.kind));
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 3.2f;
        return true;
    };

    switch (cand.action) {
        case InteractAction::INSPECT_RACK:
            if (tryInstallCarriedHere(InteractAction::INSPECT_RACK)) break;
            ctx.ui.activeModal = ActiveModal::SERVER_SCHEMATIC;
            {
                static double sLastRackInspectSimTime = -100.0;
                if (ctx.simTime < sLastRackInspectSimTime || (ctx.simTime - sLastRackInspectSimTime) >= 15.0) {
                    RecordPlayerAction(ctx, 5.0f);
                    sLastRackInspectSimTime = ctx.simTime;
                }
            }
            audio.PlayRackOpen();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::OPEN_SERVER_UI:
        case InteractAction::OPEN_ADMIN_DESK:
            if (ctx.world.bitMode == WorldState::BitMischiefMode::TYPING_ON_KEYBOARD) {
                ResolveBitKeyboardMischief(ctx, audio);
            }
            ctx.ui.activeModal = ActiveModal::ADMIN_DESK;
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::EXORCISE_PRINTER:
            InteractOfficePrinter(ctx, audio);
            break;

        case InteractAction::INSTALL_CRATE:
            if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
                audio.PlayAlert();
                ctx.ui.toastText = fmt::format("Already carrying [{}] - install it at {} [E] first!",
                                               ctx.tech.carriedOrder.label,
                                               GetInstallStationName(ctx.tech.carriedOrder.kind));
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                ctx.ui.toastTimer = 3.0f;
            } else if (!ctx.server.deliveredCrates.empty() || ctx.server.pendingDeliveryCrates > 0) {
                HardwareOrder picked;
                if (!ctx.server.deliveredCrates.empty()) {
                    picked = ctx.server.deliveredCrates.front();
                    ctx.server.deliveredCrates.pop_front();
                    ctx.server.pendingDeliveryCrates = static_cast<int>(ctx.server.deliveredCrates.size());
                } else {
                    ctx.server.pendingDeliveryCrates = std::max(0, ctx.server.pendingDeliveryCrates - 1);
                    picked = {PendingUpgradeKind::INSTALL_CRATE, ctx.server.selectedClusterIdx, "Server Core Crate", 0.0f};
                }
                ctx.tech.heldItem = HeldItemKind::HARDWARE_CRATE;
                ctx.tech.carriedOrder = picked;
                ctx.ui.toastText = fmt::format("Picked up {}! Carry to {} [E] to start install minigame.",
                                               picked.label, GetInstallStationName(picked.kind));
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
                ctx.ui.toastTimer = 3.8f;
                audio.PlayCoin();
            }
            break;

        case InteractAction::RESET_BREAKER:
            // Allow emergency Breaker Reset even while carrying an unrelated hardware crate!
            if (!(ctx.server.breakerTripped && ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                  !IsStationValidForOrder(InteractAction::RESET_BREAKER, ctx.tech.carriedOrder.kind))) {
                if (tryInstallCarriedHere(InteractAction::RESET_BREAKER)) break;
            }
            if (ctx.server.breakerTripped) {
                if (ctx.server.spareFuses <= 0) {
                    audio.PlayAlert();
                    ctx.ui.toastText = "OUT OF SPARE FUSES! Sprint to Volt & Fin Hardware ($22 Corp) while SLA bleeds!";
                    ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
                    ctx.ui.toastTimer = 4.2f;
                    break;
                }
                StartCircuitFixMinigame(ctx, false, audio);
            } else {
                audio.PlayClick();
                ctx.ui.toastText = fmt::format("Main Breaker Online ({:.2f}/{:.2f} kW) | Spare Fuses: {}",
                                               ctx.server.psuUsedKW, ctx.server.psuMaxKW, ctx.server.spareFuses);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
                ctx.ui.toastTimer = 2.6f;
            }
            break;

        case InteractAction::CLEAN_RADIATOR:
            if (!(ctx.server.dustLevel >= 0.06f && ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                  !IsStationValidForOrder(InteractAction::CLEAN_RADIATOR, ctx.tech.carriedOrder.kind))) {
                if (tryInstallCarriedHere(InteractAction::CLEAN_RADIATOR)) break;
            }
            if (ctx.server.dustLevel >= 0.06f) {
                StartFanCleanMinigame(ctx, audio);
            } else {
                audio.PlayClick();
                ctx.ui.toastText = "Radiator cooling fins are spotless! Carry Cooling Fan crates here to install.";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
                ctx.ui.toastTimer = 2.4f;
            }
            break;

        case InteractAction::CRIMP_FIBER:
            if (!(ctx.server.fiberLoose && ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                  !IsStationValidForOrder(InteractAction::CRIMP_FIBER, ctx.tech.carriedOrder.kind))) {
                if (tryInstallCarriedHere(InteractAction::CRIMP_FIBER)) break;
            }
            if (ctx.server.fiberLoose) {
                if (ctx.server.fiberPatchKits <= 0) {
                    audio.PlayAlert();
                    ctx.ui.toastText = "OUT OF FIBER PATCH KITS! Buy a 3-Pack at Volt & Fin Hardware ($18 Corp)!";
                    ctx.ui.toastColor = TextureStyleSpec::SCHEM_RED;
                    ctx.ui.toastTimer = 4.0f;
                    break;
                }
                StartCircuitFixMinigame(ctx, true, audio);
            } else {
                audio.PlayClick();
                ctx.ui.toastText = fmt::format("Fiber Trunk 100% Locked | Patch Kits Stocked: {}", ctx.server.fiberPatchKits);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
                ctx.ui.toastTimer = 2.4f;
            }
            break;

        case InteractAction::USE_COFFEE_BREAK: {
            bool isWaterCooler = false;
            if (!cand.isNpc) {
                for (const auto& p : ctx.world.props) {
                    if (p.id == cand.entityId && p.kind == PropKind::WATER_COOLER) {
                        isWaterCooler = true;
                        break;
                    }
                }
            }
            if (isWaterCooler) {
                // Tier-3 Home Water Cooler hydrates calmly WITHOUT triggering caffeine stacks/jitters!
                ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 16.0f);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
                ctx.tech.stressNoise = std::max(0.0f, ctx.tech.stressNoise - 14.0f);
                ctx.tech.stamina = ctx.tech.maxStamina;
                RecordHomeVisitHarmony(ctx, audio, true);
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
                ctx.ui.toastText = "Fresh Infused Water! +16 Energy, -14 Stress & Full Stamina (zero jitters).";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
                ctx.ui.toastTimer = 2.8f;
                SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                       {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                                       WorldState::ParticleKind::SPARKLE, 4);
                audio.PlayDrinkSip();
            } else if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
                ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 20.0f);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
                RegisterCaffeineIntake(ctx, 30.0f, audio);
                RecordHomeVisitHarmony(ctx, audio, true);
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId, ctx.profile.spouseId);
                ctx.ui.toastText = (ctx.tech.caffeineStacks >= 2)
                    ? "HOME DOUBLE ESPRESSO! TURBO JITTERS ACTIVATED (+20% Speed)!"
                    : "Home brewed espresso! +20 Energy & Work Speed Boost.";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_GREEN;
                ctx.ui.toastTimer = 2.8f;
                SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                       {ctx.tech.pos.x, ctx.tech.pos.y - 34.0f},
                                       WorldState::ParticleKind::SPARKLE, 4);
                audio.PlayHeal();
            } else {
                ctx.ui.activeModal = ActiveModal::ESPRESSO_CAFE;
                audio.PlayClick();
                NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            }
            break;
        }

        case InteractAction::BUY_VENDING_DRINK:
            ctx.ui.activeModal = ActiveModal::VENDING_MACHINE;
            audio.PlayClick();
            break;

        case InteractAction::TALK_BOSS:
            ctx.ui.activeModal = ActiveModal::BOSS_OFFICE;
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::SHOP_HARDWARE:
            ctx.ui.activeModal = ActiveModal::HARDWARE_SHOP;
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::TALK_DOCTOR:
            ctx.ui.activeModal = ActiveModal::CLINIC_DIALOG;
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::USE_CLINIC_KIOSK:
            ctx.ui.activeModal = ActiveModal::CLINIC_KIOSK;
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::BUY_FOOD_STORE:
            // Always open ByteMart normally; active Ticket #2 appears as an in-modal banner button!
            ctx.ui.activeModal = ActiveModal::RETAIL_DINER_SHOP;
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::EAT_DINER:
            ctx.ui.activeModal = ActiveModal::DINER_MENU;
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::SLEEP_HOME_BED:
            RestInHomeBed(ctx, audio);
            break;

        case InteractAction::TALK_FAMILY:
            RecordHomeVisitHarmony(ctx, audio, false);
            ctx.ui.activeModal = ActiveModal::FAMILY_PHONE;
            ctx.economy.unreadPhoneAlert = false;
            SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                   {cand.worldPos.x, cand.worldPos.y - 34.0f},
                                   WorldState::ParticleKind::HEART, 3);
            audio.PlayClick();
            NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            break;

        case InteractAction::READ_MAILBOX:
            ctx.ui.dialogueSpeaker = "Home Mailbox";
            ctx.ui.dialogueText = fmt::format("Home Rent Due: ${:.0f} Personal (Due in {:.0f}s). Pay via Family Panel [M].",
                                              ctx.economy.rentDueAmount, ctx.economy.rentTimerSec);
            ctx.ui.dialogueTimer = 4.5f;
            audio.PlayClick();
            break;

        case InteractAction::USE_WORKBENCH:
            if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE) {
                audio.PlayErrorBuzz();
                const char* destName = GetInstallStationName(ctx.tech.carriedOrder.kind);
                ctx.ui.toastText = fmt::format("Workbench is for Repairs & Prep! Carry [{}] to {} [E] or press [X] to drop.",
                                               ctx.tech.carriedOrder.label, destName);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                ctx.ui.toastTimer = 3.4f;
                break;
            }
            // Always open Workbench Hub; active Ticket #3 appears as an in-modal banner button!
            ctx.ui.activeModal = ActiveModal::WORKBENCH_HUB;
            audio.PlayModalWhoosh(true);
            break;

        case InteractAction::SERVICE_OUTDOOR_FIBER:
            if (tryInstallCarriedHere(InteractAction::SERVICE_OUTDOOR_FIBER)) break;
            StartCableRoutingMinigame(ctx, ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 1, audio);
            break;

        case InteractAction::WISH_FOUNTAIN:
            TryUseWishingFountain(ctx, audio);
            break;

        case InteractAction::USE_BUS_TRANSIT:
            ctx.ui.activeModal = ActiveModal::BUS_TRANSIT;
            audio.PlayClick();
            break;

        case InteractAction::PET_CAT:
            PetServerCat(ctx, audio);
            break;

        case InteractAction::COOK_HOME_MEAL:
            if (ctx.economy.groceriesStock > 0) {
                StartCookBrewMinigame(ctx, false, audio);
            } else {
                audio.PlayAlert();
                ctx.ui.toastText = "Pantry empty! Pick up Fresh Groceries at ByteMart ($22 Pers) to cook.";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                ctx.ui.toastTimer = 3.2f;
            }
            break;

        case InteractAction::SERVICE_HELPDESK_NODE:
            if (ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 0) {
                StartCableRoutingMinigame(ctx, true, audio);
            } else {
                audio.PlayClick();
                ctx.ui.toastText = "Clinic Diagnostic Server nominal (99.98% uptime). Check here on Clinic IT Tickets!";
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_BLUE;
                ctx.ui.toastTimer = 2.8f;
            }
            break;

        case InteractAction::SIT_SEAT: {
            const PropEntity* seatProp = nullptr;
            for (const auto& p : ctx.world.props) {
                if (p.id == cand.entityId) {
                    seatProp = &p;
                    break;
                }
            }
            if (seatProp != nullptr) {
                const sf::FloatRect& fc = seatProp->footCollider;
                const float baseY = (fc.size.y > 0.0f) ? (fc.position.y + fc.size.y * 0.55f + 2.0f)
                                                       : (seatProp->visualRect.position.y + 48.0f);
                sf::Vector2f anchor = {seatProp->visualRect.position.x + 32.0f, baseY};
                FacingDir face = FacingDir::SOUTH;
                float comfort = 1.25f;
                std::string spotName = "Bench";
                if (seatProp->kind == PropKind::HOME_COUCH) {
                    comfort = 1.45f;
                    spotName = "Home Couch";
                } else if (seatProp->kind == PropKind::WAITING_CHAIRS) {
                    face = FacingDir::EAST;
                    comfort = 1.15f;
                    spotName = "Clinic Waiting Chairs";
                } else if (seatProp->kind == PropKind::CAFE_UMBRELLA_TABLE) {
                    anchor.x = seatProp->visualRect.position.x + 17.0f;
                    face = FacingDir::EAST;
                    comfort = 1.30f;
                    spotName = "Cafe Patio Table";
                } else if (seatProp->kind == PropKind::DINER_BOOTH) {
                    comfort = 1.25f;
                    spotName = (ctx.world.activeScene == SceneId::INTERIOR_DATACENTER) ? "Breakroom Booth" : "Diner Booth";
                } else if (seatProp->kind == PropKind::LEATHER_CHAIR) {
                    comfort = 1.35f;
                    spotName = (ctx.world.activeScene == SceneId::INTERIOR_HOME) ? "Reading Chair" : "CTO Leather Chair";
                } else if (seatProp->kind == PropKind::OUTDOOR_BENCH) {
                    comfort = 1.30f;
                    spotName = "Park Bench";
                }
                TriggerEntityBounce(ctx.world, seatProp->id, false, 0.28f);
                SitTechnicianAtSpot(ctx, anchor, face, comfort, spotName, &audio);
                if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
                    RecordHomeVisitHarmony(ctx, audio, true);
                }
                SpawnFloatingParticles(ctx.world, ctx.world.activeScene,
                                       {anchor.x, anchor.y - 34.0f},
                                       WorldState::ParticleKind::SPARKLE, 3);
                ctx.ui.toastText = fmt::format("Resting on {} — Recovering Energy & Stress! [F] Pass +1h | [WASD/E] Stand Up", spotName);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
                ctx.ui.toastTimer = 3.2f;
            }
            break;
        }

        case InteractAction::DRINK_WATER:
        case InteractAction::READ_BOOKSHELF:
        case InteractAction::TEND_PLANT:
        case InteractAction::REST_CLINIC_BED:
        case InteractAction::INSPECT_HVAC:
        case InteractAction::INTERACT_FLAVOR_PROP: {
            for (const auto& p : ctx.world.props) {
                if (p.id == cand.entityId) {
                    InteractWithWorldProp(ctx, p, audio);
                    break;
                }
            }
            break;
        }

        default:
            break;
    }
}

} // namespace

void TriggerInteraction(GameContext& ctx, const AudioBank& audio) {
    if (ctx.transition.phase != TransitionPhase::NONE || ctx.transition.inputLocked) return;
    if (ctx.tech.isPerformingTask) return;
    if (ctx.tech.isSeated) {
        StandUpFromSeat(ctx, &audio);
        return;
    }

    const InteractionCandidate cand = FindNearestInteraction(ctx, 46.0f);
    ExecuteInteractionCandidate(ctx, cand, audio);
}

bool TriggerQuickBoltInstall(GameContext& ctx, const AudioBank& audio) {
    if (ctx.transition.phase != TransitionPhase::NONE || ctx.transition.inputLocked) return false;
    if (ctx.tech.isPerformingTask) return false;
    if (ctx.tech.heldItem != HeldItemKind::HARDWARE_CRATE) return false;

    if (ctx.tech.carriedOrder.kind == PendingUpgradeKind::NONE) {
        ctx.tech.carriedOrder = {PendingUpgradeKind::INSTALL_CRATE, ctx.server.selectedClusterIdx, "Server Core Crate", 0.0f};
    }

    // Search station props directly so nearby doors or Bit the Cat never steal Quick Bolt [Q]!
    const SceneId scene = ctx.world.activeScene;
    const sf::Vector2f probe = {ctx.tech.pos.x, ctx.tech.pos.y - 6.0f};
    const PropEntity* bestProp = nullptr;
    float bestDist = 52.0f;
    for (const auto& p : ctx.world.props) {
        if (p.scene != scene || p.action == InteractAction::NONE) continue;
        if (p.kind == PropKind::HARDWARE_CRATE) continue;
        const sf::FloatRect hitRect = (p.isSolid && p.footCollider.size.x > 0.0f)
                                    ? p.footCollider
                                    : sf::FloatRect{{p.visualRect.position.x + 14.0f, p.visualRect.position.y + 24.0f},
                                                    {36.0f, 34.0f}};
        const float dist = math::DistPointToRect(probe, hitRect);
        const bool isMatch = IsStationValidForOrder(p.action, ctx.tech.carriedOrder.kind);
        const float effDist = isMatch ? std::max(0.0f, dist - 14.0f) : dist;
        if (dist <= 52.0f && effDist <= bestDist) {
            bestDist = effDist;
            bestProp = &p;
        }
    }
    if (!bestProp) return false;

    if (bestProp->clusterRef >= 0 && bestProp->clusterRef < 3) {
        ctx.server.selectedClusterIdx = bestProp->clusterRef;
    }

    if (!IsStationValidForOrder(bestProp->action, ctx.tech.carriedOrder.kind)) {
        audio.PlayAlert();
        ctx.ui.toastText = fmt::format("Carry [{}] to {} to Quick Bolt [Q] or Tune [E] (or [X] Drop)!",
                                       ctx.tech.carriedOrder.label,
                                       GetInstallStationName(ctx.tech.carriedOrder.kind));
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.8f;
        return false;
    }

    if (ctx.tech.carriedOrder.kind == PendingUpgradeKind::INSTALL_CRATE) {
        ctx.tech.carriedOrder.clusterIdx = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
    }
    StartPhysicalTask(ctx, InteractAction::QUICK_INSTALL_CRATE, bestProp->id, 0.95f);
    audio.PlayRepair();
    return true;
}

bool DropCarriedHardwareCrate(GameContext& ctx, const AudioBank& audio) {
    if (ctx.transition.phase != TransitionPhase::NONE || ctx.transition.inputLocked) return false;
    if (ctx.tech.isPerformingTask) return false;
    if (ctx.tech.heldItem != HeldItemKind::HARDWARE_CRATE) return false;

    HardwareOrder ord = ctx.tech.carriedOrder;
    if (ord.kind == PendingUpgradeKind::NONE) {
        ord = {PendingUpgradeKind::INSTALL_CRATE, std::clamp(ctx.server.selectedClusterIdx, 0, 2), "Server Core Crate", 0.0f};
    }
    ord.etaSec = 0.0f;
    ctx.server.deliveredCrates.push_front(ord);
    ctx.server.pendingDeliveryCrates = static_cast<int>(ctx.server.deliveredCrates.size());
    ctx.tech.heldItem = HeldItemKind::NONE;
    ctx.tech.carriedOrder = HardwareOrder{};
    audio.PlaySlotSwitch();
    ctx.ui.toastText = fmt::format("Returned [{}] to the Datacenter Drop Mat!", ord.label);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 2.8f;
    return true;
}

bool TriggerInteractionAtPoint(GameContext& ctx, sf::Vector2f worldPt, const AudioBank& audio, float maxReachPx) {
    if (ctx.transition.phase != TransitionPhase::NONE || ctx.transition.inputLocked) return false;
    if (ctx.tech.isPerformingTask) return false;
    if (ctx.tech.isSeated) {
        StandUpFromSeat(ctx, &audio);
        return true;
    }

    const SceneId scene = ctx.world.activeScene;
    const sf::Vector2f probe = {ctx.tech.pos.x, ctx.tech.pos.y - 6.0f};
    InteractionCandidate clicked;
    float reachDist = 1e6f;

    // 1. Check perched Bit first so clicking Bit atop a Server Rack / NOC Desk always hits Bit!
    for (const auto& n : ctx.world.npcs) {
        if (n.scene != scene) continue;
        const bool bitPerched = (n.role == NpcRole::SERVER_CAT &&
                                 ctx.world.bitMode != WorldState::BitMischiefMode::LOUNGE);
        const sf::FloatRect npcBox = bitPerched
            ? sf::FloatRect{{n.pos.x - 18.0f, n.pos.y - 62.0f}, {36.0f, 50.0f}}
            : sf::FloatRect{{n.pos.x - 16.0f, n.pos.y - 44.0f}, {32.0f, 46.0f}};
        if (math::RectContains(npcBox, worldPt)) {
            clicked.valid = true;
            clicked.isNpc = true;
            clicked.entityId = n.id;
            clicked.action = n.action;
            clicked.worldPos = {n.pos.x, n.pos.y - (bitPerched ? 24.0f : 14.0f)};
            clicked.label = n.name;
            if (bitPerched) {
                clicked.label = (ctx.world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK)
                    ? "Bit on Server Rack"
                    : "Bit on NOC Keyboard";
            }
            reachDist = math::Distance(probe, {n.pos.x, n.pos.y - 10.0f});
            if (bitPerched) reachDist = std::max(0.0f, reachDist - 12.0f);
            break;
        }
    }

    if (!clicked.valid) {
        for (const auto& d : ctx.world.doors) {
            if (d.scene != scene) continue;
            const sf::FloatRect b = d.GetBounds();
            const sf::FloatRect clickPad{{b.position.x - 4.0f, b.position.y - 6.0f},
                                         {b.size.x + 8.0f, b.size.y + 10.0f}};
            if (math::RectContains(clickPad, worldPt)) {
                clicked.valid = true;
                clicked.isDoor = true;
                clicked.isNpc = false;
                clicked.entityId = d.id;
                clicked.worldPos = {b.position.x + b.size.x * 0.5f, b.position.y + 4.0f};
                clicked.label = d.label;
                reachDist = math::DistPointToRect(probe, b);
                break;
            }
        }
    }

    if (!clicked.valid) {
        // Pick frontmost (highest footY) overlapping prop so foreground props never get stolen by background ones
        float bestFootY = -1e6f;
        for (const auto& p : ctx.world.props) {
            if (p.scene != scene || p.action == InteractAction::NONE) continue;
            if (p.kind == PropKind::HARDWARE_CRATE &&
                ctx.server.deliveredCrates.empty() && ctx.server.pendingDeliveryCrates <= 0) continue;
            if (math::RectContains(p.visualRect, worldPt) && p.footY() >= bestFootY) {
                bestFootY = p.footY();
                const sf::FloatRect hitRect = (p.isSolid && p.footCollider.size.x > 0.0f)
                                            ? p.footCollider
                                            : sf::FloatRect{{p.visualRect.position.x + 14.0f, p.visualRect.position.y + 24.0f},
                                                            {36.0f, 34.0f}};
                clicked.valid = true;
                clicked.entityId = p.id;
                clicked.action = p.action;
                clicked.worldPos = {p.visualRect.position.x + p.visualRect.size.x * 0.5f, p.visualRect.position.y + 6.0f};
                clicked.label = p.promptText;
                if (p.kind == PropKind::HARDWARE_CRATE && !ctx.server.deliveredCrates.empty()) {
                    clicked.label = ctx.server.deliveredCrates.front().label;
                } else if (p.kind == PropKind::OFFICE_PRINTER) {
                    clicked.label = ctx.world.printerJammed ? "Jammed Office Printer" : "Office Printer";
                }
                reachDist = math::DistPointToRect(probe, hitRect);
            }
        }
    }

    if (!clicked.valid && scene == SceneId::EXTERIOR_CITY) {
        for (const auto& b : ctx.world.buildings) {
            sf::FloatRect trig, clickBox;
            sf::Vector2f pPos;
            std::string bLbl;
            float penalty = 0.0f;
            if (!GetBuildingFrontSpec(b, trig, clickBox, pPos, bLbl, penalty)) continue;
            if (math::RectContains(clickBox, worldPt)) {
                clicked.valid = true;
                clicked.isBuilding = true;
                clicked.entityId = b.id;
                clicked.action = InteractAction::INTERACT_BUILDING_FRONT;
                clicked.worldPos = pPos;
                clicked.highlightRect = trig;
                clicked.label = bLbl;
                reachDist = math::DistPointToRect(probe, trig);
                break;
            }
        }
    }

    if (clicked.valid) {
        if (reachDist <= maxReachPx) {
            ExecuteInteractionCandidate(ctx, clicked, audio);
            return true;
        }
        std::string cleanLbl = clicked.label;
        if (cleanLbl.size() >= 4 && cleanLbl.compare(cleanLbl.size() - 4, 4, " [E]") == 0) {
            cleanLbl.resize(cleanLbl.size() - 4);
        }
        ctx.ui.toastText = fmt::format("Walk closer to interact with {}!", cleanLbl);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.0f;
        return false;
    }

    return false;
}

} // namespace yit
