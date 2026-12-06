#include "world.hpp"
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

    // Stopped vehicles yielding at crosswalks/intersections are solid to walk around;
    // moving lane vehicles remain enterable so UpdateTraffic resolves impacts accurately.
    if (scene == SceneId::EXTERIOR_CITY) {
        for (const auto& v : world.vehicles) {
            if (v.currentSpeed <= 28.0f && math::RectIntersects(footBox, v.GetCollider())) {
                return true;
            }
        }
    }

    return false;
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
    ctx.transition.phase = TransitionPhase::FADE_OUT;
    ctx.transition.alpha = 0.0f;
    ctx.transition.targetScene = destScene;
    ctx.transition.targetSpawnPos = spawnTile * static_cast<float>(TextureStyleSpec::TILE_SIZE);
    ctx.transition.targetFacing = facing;
    ctx.transition.inputLocked = true;
    ctx.transition.medicalWarp = medicalWarp;
    ctx.transition.medicalFeeDeducted = medicalFee;
    ctx.transition.arrivalDialogue = dialogue;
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
    }

    if (tr.phase == TransitionPhase::SWAP_SCENE) {
        ctx.world.activeScene = tr.targetScene;
        ctx.tech.pos = tr.targetSpawnPos;
        ctx.tech.facing = tr.targetFacing;
        ctx.tech.knockbackVel = {0.0f, 0.0f};
        ctx.tech.isMoving = false;
        ctx.smoothCamTarget = {tr.targetSpawnPos.x, tr.targetSpawnPos.y - 14.0f};
        ctx.ui.locationBannerText = ctx.world.scenes[static_cast<size_t>(tr.targetScene)].displayName;
        ctx.ui.locationBannerTimer = 2.6f;

        if (!tr.arrivalDialogue.empty()) {
            ctx.ui.dialogueSpeaker = tr.medicalWarp ? "Dr. Elena Vance" : "Location";
            ctx.ui.dialogueText = tr.arrivalDialogue;
            ctx.ui.dialoguePortraitId = tr.medicalWarp ? 12 : -1;
            ctx.ui.dialoguePortraitExpr = tr.medicalWarp ? 2 : 0;
            ctx.ui.dialogueTimer = tr.medicalWarp ? 6.5f : 3.0f;
        }
        tr.phase = TransitionPhase::FADE_IN;
    }

    if (tr.phase == TransitionPhase::FADE_IN) {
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
    float bestDist = maxDistPx;
    const SceneId scene = ctx.world.activeScene;
    const sf::Vector2f probe = {ctx.tech.pos.x, ctx.tech.pos.y - 6.0f};

    for (const auto& d : ctx.world.doors) {
        if (d.scene != scene) continue;
        const sf::FloatRect bounds = d.GetBounds();
        const float dist = math::DistPointToRect(probe, bounds);
        if (dist <= bestDist) {
            bestDist = dist;
            best.valid = true;
            best.isDoor = true;
            best.isNpc = false;
            best.entityId = d.id;
            best.action = InteractAction::NONE;
            best.worldPos = {bounds.position.x + bounds.size.x * 0.5f, bounds.position.y + 4.0f};
            best.label = d.isScenePortal ? d.label : (d.isOpen ? "Close Door [E]" : "Open Door [E]");
        }
    }

    for (const auto& n : ctx.world.npcs) {
        if (n.scene != scene) continue;
        const float dist = math::Distance(probe, {n.pos.x, n.pos.y - 10.0f});
        if (dist <= bestDist) {
            bestDist = dist;
            best.valid = true;
            best.isDoor = false;
            best.isNpc = true;
            best.entityId = n.id;
            best.action = n.action;
            best.worldPos = {n.pos.x, n.pos.y - 42.0f};
            best.label = n.promptText;
            if (n.role == NpcRole::SERVER_CAT) {
                if (ctx.world.bitMode == WorldState::BitMischiefMode::LOAFING_ON_RACK) {
                    best.label = "Shoo Bit Off Hot Rack [E] (Or Treats [1-5])";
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
        if (dist <= bestDist) {
            bestDist = dist;
            best.valid = true;
            best.isDoor = false;
            best.isNpc = false;
            best.entityId = p.id;
            best.action = p.action;
            best.worldPos = {p.visualRect.position.x + p.visualRect.size.x * 0.5f, p.visualRect.position.y + 6.0f};
            best.label = p.promptText;
            if (p.kind == PropKind::HARDWARE_CRATE && !ctx.server.deliveredCrates.empty()) {
                const auto& front = ctx.server.deliveredCrates.front();
                best.label = (ctx.server.deliveredCrates.size() > 1)
                             ? fmt::format("Pick Up: {} (+{}) [E]", front.label, ctx.server.deliveredCrates.size() - 1)
                             : fmt::format("Pick Up: {} [E]", front.label);
            } else if (ctx.tech.heldItem == HeldItemKind::HARDWARE_CRATE &&
                       ctx.tech.carriedOrder.kind != PendingUpgradeKind::NONE &&
                       IsStationValidForOrder(p.action, ctx.tech.carriedOrder.kind)) {
                best.label = fmt::format("Tune: {} [E] | Quick Bolt [Q]", ctx.tech.carriedOrder.label);
            } else if (p.kind == PropKind::OFFICE_PRINTER) {
                best.label = ctx.world.printerJammed
                             ? "SMACK Haunted Printer! (PC LOAD LETTER) [E]"
                             : "Check Office Printer [E]";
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
        ctx.ui.toastText = fmt::format("Carry [{}] to the {} [E] to install!",
                                       ctx.tech.carriedOrder.label,
                                       GetInstallStationName(ctx.tech.carriedOrder.kind));
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 3.0f;
        return true;
    };

    switch (cand.action) {
        case InteractAction::INSPECT_RACK:
            if (tryInstallCarriedHere(InteractAction::INSPECT_RACK)) break;
            ctx.ui.activeModal = ActiveModal::SERVER_SCHEMATIC;
            RecordPlayerAction(ctx, 5.0f);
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
            if (tryInstallCarriedHere(InteractAction::RESET_BREAKER)) break;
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
            if (tryInstallCarriedHere(InteractAction::CLEAN_RADIATOR)) break;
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
            if (tryInstallCarriedHere(InteractAction::CRIMP_FIBER)) break;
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

        case InteractAction::USE_COFFEE_BREAK:
            if (ctx.world.activeScene == SceneId::INTERIOR_HOME) {
                ctx.tech.energy = std::min(100.0f, ctx.tech.energy + 20.0f);
                ctx.tech.mood = std::min(100.0f, ctx.tech.mood + 8.0f);
                RegisterCaffeineIntake(ctx, 30.0f, audio);
                RecordHomeVisitHarmony(ctx, audio, true);
                RecomputeMoodAndModifiers(ctx.tech, ctx.economy, ctx.profile.characterId);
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
            if (ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 2) {
                StartCableRoutingMinigame(ctx, true, audio);
            } else {
                ctx.ui.activeModal = ActiveModal::RETAIL_DINER_SHOP;
                audio.PlayClick();
                NotifyModalOpened(ctx, ctx.ui.activeModal, audio);
            }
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
                ctx.ui.toastText = fmt::format("Workbench is for Repairs & Thermal Prep! Carry [{}] to {} [E].",
                                               ctx.tech.carriedOrder.label, destName);
                ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
                ctx.ui.toastTimer = 3.4f;
                break;
            }
            if (ctx.server.helpdesk.active && ctx.server.helpdesk.kind == 3) {
                StartThermalPasteMinigame(ctx, ctx.server.selectedClusterIdx, audio);
            } else {
                ctx.ui.activeModal = ActiveModal::WORKBENCH_HUB;
                audio.PlayModalWhoosh(true);
            }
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
                ctx.ui.toastText = "Pantry empty! Pick up Fresh Groceries at ByteMart ($18 Pers) to cook.";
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

        default:
            break;
    }
}

} // namespace

void TriggerInteraction(GameContext& ctx, const AudioBank& audio) {
    if (ctx.transition.phase != TransitionPhase::NONE || ctx.transition.inputLocked) return;
    if (ctx.tech.isPerformingTask) return;

    const InteractionCandidate cand = FindNearestInteraction(ctx, 46.0f);
    ExecuteInteractionCandidate(ctx, cand, audio);
}

bool TriggerQuickBoltInstall(GameContext& ctx, const AudioBank& audio) {
    if (ctx.transition.phase != TransitionPhase::NONE || ctx.transition.inputLocked) return false;
    if (ctx.tech.isPerformingTask) return false;
    if (ctx.tech.heldItem != HeldItemKind::HARDWARE_CRATE) return false;

    const InteractionCandidate cand = FindNearestInteraction(ctx, 46.0f);
    if (!cand.valid || cand.isDoor || cand.isNpc) return false;
    if (ctx.tech.carriedOrder.kind == PendingUpgradeKind::NONE) {
        ctx.tech.carriedOrder = {PendingUpgradeKind::INSTALL_CRATE, ctx.server.selectedClusterIdx, "Server Core Crate", 0.0f};
    }

    // Track cluster ref if bolting directly onto a rack prop
    for (const auto& p : ctx.world.props) {
        if (p.id == cand.entityId && p.clusterRef >= 0 && p.clusterRef < 3) {
            ctx.server.selectedClusterIdx = p.clusterRef;
            break;
        }
    }

    if (!IsStationValidForOrder(cand.action, ctx.tech.carriedOrder.kind)) {
        audio.PlayAlert();
        ctx.ui.toastText = fmt::format("Carry [{}] to {} to Quick Bolt [Q] or Tune [E]!",
                                       ctx.tech.carriedOrder.label,
                                       GetInstallStationName(ctx.tech.carriedOrder.kind));
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.8f;
        return false;
    }

    if (ctx.tech.carriedOrder.kind == PendingUpgradeKind::INSTALL_CRATE) {
        ctx.tech.carriedOrder.clusterIdx = std::clamp(ctx.server.selectedClusterIdx, 0, 2);
    }
    StartPhysicalTask(ctx, InteractAction::QUICK_INSTALL_CRATE, cand.entityId, 0.95f);
    audio.PlayRepair();
    return true;
}

bool TriggerInteractionAtPoint(GameContext& ctx, sf::Vector2f worldPt, const AudioBank& audio, float maxReachPx) {
    if (ctx.transition.phase != TransitionPhase::NONE || ctx.transition.inputLocked) return false;
    if (ctx.tech.isPerformingTask) return false;

    const SceneId scene = ctx.world.activeScene;
    const sf::Vector2f probe = {ctx.tech.pos.x, ctx.tech.pos.y - 6.0f};
    InteractionCandidate clicked;
    float reachDist = 1e6f;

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
            clicked.label = d.label;
            reachDist = math::DistPointToRect(probe, b);
            break;
        }
    }

    if (!clicked.valid) {
        for (const auto& n : ctx.world.npcs) {
            if (n.scene != scene) continue;
            const sf::FloatRect npcBox{{n.pos.x - 16.0f, n.pos.y - 44.0f}, {32.0f, 46.0f}};
            if (math::RectContains(npcBox, worldPt)) {
                clicked.valid = true;
                clicked.isNpc = true;
                clicked.entityId = n.id;
                clicked.action = n.action;
                clicked.label = n.name;
                reachDist = math::Distance(probe, {n.pos.x, n.pos.y - 10.0f});
                break;
            }
        }
    }

    if (!clicked.valid) {
        for (const auto& p : ctx.world.props) {
            if (p.scene != scene || p.action == InteractAction::NONE) continue;
            if (p.kind == PropKind::HARDWARE_CRATE &&
                ctx.server.deliveredCrates.empty() && ctx.server.pendingDeliveryCrates <= 0) continue;
            if (math::RectContains(p.visualRect, worldPt)) {
                const sf::FloatRect hitRect = (p.isSolid && p.footCollider.size.x > 0.0f)
                                            ? p.footCollider
                                            : sf::FloatRect{{p.visualRect.position.x + 12.0f, p.visualRect.position.y + 20.0f},
                                                            {40.0f, 38.0f}};
                clicked.valid = true;
                clicked.entityId = p.id;
                clicked.action = p.action;
                clicked.label = p.promptText;
                reachDist = math::DistPointToRect(probe, hitRect);
                break;
            }
        }
    }

    if (clicked.valid) {
        if (reachDist <= maxReachPx) {
            ExecuteInteractionCandidate(ctx, clicked, audio);
            return true;
        }
        ctx.ui.toastText = fmt::format("Walk closer to interact with {}!", clicked.label);
        ctx.ui.toastColor = TextureStyleSpec::SCHEM_AMBER;
        ctx.ui.toastTimer = 2.0f;
        return false;
    }

    return false;
}

} // namespace yit
