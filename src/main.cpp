#include "assets.hpp"
#include "audio.hpp"
#include "campaign.hpp"
#include "game_types.hpp"
#include "math_utils.hpp"
#include "minigames.hpp"
#include "progression.hpp"
#include "render.hpp"
#include "save_system.hpp"
#include "sim.hpp"
#include "ui.hpp"
#include "world.hpp"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Clock.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

sf::Vector2f CollectMovementVector(const yit::GameContext& ctx) {
    if (!ctx.input.windowFocused) {
        return {0.0f, 0.0f};
    }

    sf::Vector2f dir = {0.0f, 0.0f};
    const auto& kb = ctx.settings.keys;
    if (ctx.input.IsKeyDown(kb.moveLeft)  || ctx.input.IsKeyDown(sf::Keyboard::Key::Left))  dir.x -= 1.0f;
    if (ctx.input.IsKeyDown(kb.moveRight) || ctx.input.IsKeyDown(sf::Keyboard::Key::Right)) dir.x += 1.0f;
    if (ctx.input.IsKeyDown(kb.moveUp)    || ctx.input.IsKeyDown(sf::Keyboard::Key::Up))    dir.y -= 1.0f;
    if (ctx.input.IsKeyDown(kb.moveDown)  || ctx.input.IsKeyDown(sf::Keyboard::Key::Down))  dir.y += 1.0f;

    const float len = yit::math::Length(dir);
    if (len > 1.0f) {
        dir /= len;
    }
    return dir;
}

void HandleHotkeys(yit::GameContext& ctx, sf::RenderWindow& window,
                   const yit::AssetPack& assets, const yit::AudioBank& audio) {
    if (!ctx.input.windowFocused) {
        return;
    }

    if (ctx.input.IsKeyPressed(sf::Keyboard::Key::F11)) {
        yit::ToggleFullscreenMode(ctx, window, assets);
        yit::SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }

    // 1. Story Chat Overlay Priority (prevents Esc from opening Pause Menu underneath,
    //    and blocks world/hotbar/modal leaks while a paused Story Card is open!)
    const bool storyVisibleOverPlay = (ctx.appScreen == yit::AppScreen::PLAYING &&
                                       ctx.progression.chatActive &&
                                       ctx.ui.activeModal != yit::ActiveModal::MINIGAME &&
                                       !yit::IsMandatoryModal(ctx.ui.activeModal));
    if (storyVisibleOverPlay) {
        const bool wantAdvance = (ctx.progression.storyOpenGraceTimer <= 0.0f) &&
                                 (ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed);
        const bool wantEsc = ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape);
        if (wantAdvance || wantEsc) {
            ctx.input.ConsumeConfirmKeys();
            ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
            const float fullLen = static_cast<float>(ctx.progression.activeChat.text.size());
            if (ctx.progression.storyTypewriterChars + 0.5f < fullLen) {
                ctx.progression.storyTypewriterChars = fullLen;
                audio.PlayClick();
            } else {
                yit::DismissActiveStoryChat(ctx.progression);
                audio.PlayClick();
            }
            return;
        }
        // When Story Card is actively pausing the world, block all world/hotkey inputs cleanly
        if (yit::IsStoryReadingBlocking(ctx)) {
            return;
        }
    }

    // While capturing a custom keybind inside Control Settings, let the modal consume every key!
    if (ctx.ui.activeModal == yit::ActiveModal::CONTROL_SETTINGS && ctx.ui.rebindingActionIdx >= 0) {
        return;
    }

    const auto& kb = ctx.settings.keys;

    // 2. Universal Pause/Escape: Cancel Minigame -> Close Dismissible Modal -> Cancel Task -> Pause
    if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape) || ctx.input.IsKeyPressed(kb.openPause)) {
        if (ctx.appScreen == yit::AppScreen::CHAR_SELECT || ctx.appScreen == yit::AppScreen::INTRO_STORY) {
            // Let CHAR_SELECT (blur text field / back) and INTRO_STORY (skip) handle Escape cleanly
        } else if (ctx.ui.activeModal == yit::ActiveModal::MINIGAME) {
            yit::CloseActiveModal(ctx, audio);
            return;
        } else if (yit::IsMandatoryModal(ctx.ui.activeModal)) {
            ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
            ctx.input.ConsumeKey(kb.openPause);
            return;
        } else if (ctx.ui.activeModal != yit::ActiveModal::NONE) {
            yit::CloseActiveModal(ctx, audio);
            return;
        } else if (ctx.tech.isPerformingTask) {
            ctx.tech.isPerformingTask = false;
            ctx.tech.taskProgress = 0.0f;
            ctx.tech.activeTaskAction = yit::InteractAction::NONE;
            ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
            ctx.input.ConsumeKey(kb.openPause);
            return;
        } else if (ctx.tech.isSeated) {
            yit::StandUpFromSeat(ctx, &audio);
            ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
            ctx.input.ConsumeKey(kb.openPause);
            return;
        } else if (ctx.appScreen == yit::AppScreen::PLAYING) {
            yit::SwitchActiveModal(ctx, yit::ActiveModal::PAUSE_MENU, audio, false);
            ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
            ctx.input.ConsumeKey(kb.openPause);
            return;
        }
    }

    if (ctx.appScreen != yit::AppScreen::PLAYING ||
        ctx.ui.activeModal == yit::ActiveModal::MINIGAME ||
        ctx.ui.activeModal == yit::ActiveModal::PAUSE_MENU ||
        ctx.ui.activeModal == yit::ActiveModal::SETTINGS_MENU ||
        ctx.ui.activeModal == yit::ActiveModal::CONTROL_SETTINGS ||
        yit::IsMandatoryModal(ctx.ui.activeModal)) {
        return;
    }

    if (ctx.transition.inputLocked || ctx.transition.phase != yit::TransitionPhase::NONE) {
        return;
    }

    // 3. [Interact] Toggle-Close for all World-Station Modals opened via Interact
    if (yit::IsWorldStationModal(ctx.ui.activeModal) && ctx.input.IsKeyPressed(kb.interact)) {
        yit::CloseActiveModal(ctx, audio);
        return;
    }

    // 4. Rebindable HUD Panel Toggle Hotkeys (Map [M], Phone [P], Goals [J], Gear [G], Trophies [T])
    if (ctx.input.IsKeyPressed(kb.openMap)) {
        yit::SwitchActiveModal(ctx, yit::ActiveModal::TOWN_MAP, audio, false);
        return;
    } else if (ctx.input.IsKeyPressed(kb.openPhone)) {
        yit::SwitchActiveModal(ctx, yit::ActiveModal::FAMILY_PHONE, audio, false);
        return;
    } else if (ctx.input.IsKeyPressed(kb.openGoals)) {
        yit::SwitchActiveModal(ctx, yit::ActiveModal::CHAPTER_ROADMAP, audio, false);
        return;
    } else if (ctx.input.IsKeyPressed(kb.openTrophies)) {
        yit::SwitchActiveModal(ctx, yit::ActiveModal::ACHIEVEMENTS, audio, false);
        return;
    } else if (ctx.input.IsKeyPressed(kb.openGear)) {
        yit::SwitchActiveModal(ctx, yit::ActiveModal::GEAR_INVENTORY, audio, false);
        return;
    } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::H) || ctx.input.IsKeyPressed(sf::Keyboard::Key::F1)) {
        yit::SwitchActiveModal(ctx, yit::ActiveModal::CONTROL_SETTINGS, audio, false);
        return;
    } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Tab) && ctx.ui.activeModal == yit::ActiveModal::NONE) {
        ctx.ui.missionTrackerExpanded = !ctx.ui.missionTrackerExpanded;
        audio.PlayClick();
        return;
    }

    // 5. Free-Roam World & Backpack Hotkeys (Quick Bolt [Q] easy button removed in v4.0!)
    if (ctx.ui.activeModal == yit::ActiveModal::NONE) {
        static constexpr sf::Keyboard::Key kInvKeys[5] = {
            sf::Keyboard::Key::Num1, sf::Keyboard::Key::Num2, sf::Keyboard::Key::Num3,
            sf::Keyboard::Key::Num4, sf::Keyboard::Key::Num5
        };
        for (int s = 0; s < yit::kMaxInventorySlots; ++s) {
            if (ctx.input.IsKeyPressed(kInvKeys[s])) {
                ctx.ui.invSlotBounce[static_cast<size_t>(s)] = 1.0f;
                yit::UseInventorySlot(ctx, s, audio);
                return;
            }
        }
        if (ctx.input.IsKeyPressed(kb.interact) || ctx.input.IsKeyPressed(sf::Keyboard::Key::Space)) {
            yit::TriggerInteraction(ctx, audio);
        } else if (ctx.tech.isSeated && ctx.input.IsKeyPressed(sf::Keyboard::Key::F)) {
            yit::PassTimeWhileSeated(ctx, audio);
        } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::X)) {
            yit::DropCarriedHardwareCrate(ctx, audio);
        }
    }
}

void HandleWorldClicks(yit::GameContext& ctx, const yit::AudioBank& audio) {
    if (!ctx.input.windowFocused || ctx.input.uiConsumedClick) return;
    if (ctx.transition.inputLocked || ctx.transition.phase != yit::TransitionPhase::NONE) return;
    if (ctx.ui.activeModal != yit::ActiveModal::NONE) return;
    if (yit::IsStoryReadingBlocking(ctx)) return;
    if (!ctx.input.mouseLeftReleased) return;

    const sf::Vector2f mScreen = ctx.input.mouseScreenPos;
    for (const auto& r : ctx.ui.hudExclusionRects) {
        if (yit::math::RectContains(r, mScreen)) {
            return;
        }
    }
    const sf::Vector2f mWorld = yit::ScreenToWorldExact(ctx, mScreen);
    yit::TriggerInteractionAtPoint(ctx, mWorld, audio, 72.0f);
}

} // namespace

int main(int argc, char** argv) {
    bool smokeTest = false;
    std::string qaDir;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--smoke-test") == 0) {
            smokeTest = true;
        } else if (std::strcmp(argv[i], "--qa-render") == 0 && i + 1 < argc) {
            smokeTest = true;
            qaDir = argv[++i];
        }
    }

    yit::GameContext ctx{};
    if (!smokeTest) {
        yit::LoadSettingsFromDisk(ctx.settings, ctx.borderlessFullscreen);
        yit::RefreshSaveSummary(ctx.saveSummary);
    }
    sf::RenderWindow window;
    yit::InitDisplayAndCamera(ctx, window, smokeTest);

    yit::AssetPack assets{};
    if (!assets.LoadAll("assets")) {
        if (!assets.LoadAll("../assets")) {
            window.close();
            return 2;
        }
    }
    if (!smokeTest) {
        yit::ApplyWindowCursor(window, assets);
    }

    yit::AudioBank audio{};
    audio.Init();

    yit::InitWorld(ctx.world, ctx.tech);
    yit::InitTraffic(ctx.world);
    yit::InitServerSim(ctx.server);
    yit::InitLifeSim(ctx.tech, ctx.economy);
    yit::InitCampaign(ctx.campaign);
    yit::ResetTodayLedger(ctx);
    ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
    yit::UpdateCameraAndViewport(ctx, window, 0.0f);

    ctx.ui.toastText = "Welcome to You're IT! 2.0 - Enter Datacenter [E], inspect Racks, visit Hardware & Boss!";
    ctx.ui.toastColor = yit::TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 5.0f;

    if (smokeTest) {
        constexpr float FIXED_DT = 1.0f / 60.0f;
        ctx.appScreen = yit::AppScreen::PLAYING;
        // 1. Walk East (+X) for 30 frames to verify +X faces EAST
        for (int f = 0; f < 30; ++f) {
            ctx.simTime += static_cast<double>(FIXED_DT);
            yit::UpdateServerSim(ctx, audio, FIXED_DT);
            yit::UpdateLifeSim(ctx, audio, FIXED_DT);
            yit::UpdateTraffic(ctx, audio, FIXED_DT);
            yit::MoveTechnicianWithSlidingAABB(ctx, {1.0f, 0.0f}, 145.0f, FIXED_DT);
            yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
        }
        const bool facingEastPass = (ctx.tech.facing == yit::FacingDir::EAST);
        for (int f = 0; f < 15; ++f) {
            ctx.simTime += static_cast<double>(FIXED_DT);
            yit::MoveTechnicianWithSlidingAABB(ctx, {0.0f, 0.0f}, 145.0f, FIXED_DT);
        }
        const bool idlePreservePass = (ctx.tech.facing == yit::FacingDir::EAST);

        // Advance simulation + check zoom clamping
        ctx.targetZoom = 9.0f;
        yit::UpdateCameraAndViewport(ctx, window, 1.0f);
        const bool zoomMaxClampPass = (std::abs(ctx.smoothZoom - yit::TextureStyleSpec::MAX_USER_ZOOM) < 0.05f);
        ctx.targetZoom = 0.2f;
        yit::UpdateCameraAndViewport(ctx, window, 1.0f);
        const bool zoomMinClampPass = (std::abs(ctx.smoothZoom - yit::TextureStyleSpec::MIN_USER_ZOOM) < 0.05f);
        ctx.targetZoom = yit::TextureStyleSpec::DEFAULT_USER_ZOOM;
        ctx.smoothZoom = ctx.targetZoom;

        // Step traffic for 300 frames (5s) and verify zero crosswalk gridlock
        const sf::Vector2f ped0Start = ctx.world.pedestrians.empty() ? sf::Vector2f{} : ctx.world.pedestrians[0].pos;
        for (int f = 0; f < 300; ++f) {
            ctx.simTime += static_cast<double>(FIXED_DT);
            yit::UpdateServerSim(ctx, audio, FIXED_DT);
            yit::UpdateLifeSim(ctx, audio, FIXED_DT);
            yit::UpdateTraffic(ctx, audio, FIXED_DT);
            yit::UpdateTransition(ctx, FIXED_DT);
            yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
        }
        const bool pedsMovedPass = !ctx.world.pedestrians.empty() &&
                                   yit::math::Distance(ctx.world.pedestrians[0].pos, ped0Start) > 4.0f;
        int movingVehCount = 0;
        for (const auto& v : ctx.world.vehicles) {
            if (v.currentSpeed > 15.0f) ++movingVehCount;
        }
        const bool trafficFlowingPass = (movingVehCount >= 4);

        // Verify data-driven architectural blueprints, 32x22 Datacenter size & audit rules
        const auto& dcMap = ctx.world.scenes[static_cast<size_t>(yit::SceneId::INTERIOR_DATACENTER)];
        const bool dcSizePass = (dcMap.cols >= 28 && dcMap.rows >= 20);
        const bool blueprintsPass = (ctx.world.blueprintsLoaded == 6) && ctx.world.mapAuditErrors.empty() && dcSizePass;

        // Verify fair active traffic collision
        bool trafficHitFairPass = false;
        if (!ctx.world.vehicles.empty()) {
            const sf::Vector2f savedTechPos = ctx.tech.pos;
            const double savedPersHit = ctx.economy.personalMoney;
            const float savedHp = ctx.tech.health;
            const float savedMood = ctx.tech.mood;
            const float savedNrg = ctx.tech.energy;
            const yit::VehicleEntity savedVeh = ctx.world.vehicles[0];
            ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            ctx.world.vehicleHitCooldown = 0.0f;
            ctx.economy.personalMoney = 180.0;
            ctx.world.vehicles[0].pos = ctx.tech.pos;
            ctx.world.vehicles[0].currentSpeed = 8.0f;
            ctx.world.vehicles[0].targetSpeed = 8.0f;
            ctx.world.vehicles[0].yieldingCrosswalk = false;
            yit::UpdateTraffic(ctx, audio, FIXED_DT);
            const bool noFalseHit = (ctx.transition.phase == yit::TransitionPhase::NONE);

            ctx.transition = yit::TransitionState{};
            ctx.world.vehicleHitCooldown = 0.0f;
            ctx.world.vehicles[0].pos = ctx.tech.pos;
            ctx.world.vehicles[0].dir = yit::FacingDir::EAST;
            ctx.world.vehicles[0].currentSpeed = 80.0f;
            ctx.world.vehicles[0].targetSpeed = 80.0f;
            ctx.world.vehicles[0].yieldingCrosswalk = false;
            yit::UpdateTraffic(ctx, audio, FIXED_DT);
            const double expCopay = yit::GetDifficultySpec(ctx.profile.difficulty).erCopay;
            const bool activeHitTriggers = (ctx.transition.phase != yit::TransitionPhase::NONE) &&
                                           (std::abs((180.0 - ctx.economy.personalMoney) - expCopay) < 0.01);
            trafficHitFairPass = noFalseHit && activeHitTriggers;

            ctx.transition = yit::TransitionState{};
            ctx.world.vehicles[0] = savedVeh;
            ctx.tech.pos = savedTechPos;
            ctx.tech.knockbackVel = {0.0f, 0.0f};
            ctx.tech.hitFlashTimer = 0.0f;
            ctx.world.cameraShake = 0.0f;
            ctx.economy.personalMoney = savedPersHit;
            ctx.tech.health = savedHp;
            ctx.tech.mood = savedMood;
            ctx.tech.energy = savedNrg;
            ctx.ui.dialogueTimer = 0.0f;
            ctx.ui.dialogueText.clear();
        }

        // Verify starter hardware rule
        int starterRacks = 0;
        bool rackPcOnlyPass = true;
        sf::Vector2f starterRackPos{};
        for (const auto& p : ctx.world.props) {
            if (p.scene == yit::SceneId::INTERIOR_DATACENTER && p.kind == yit::PropKind::SERVER_RACK) {
                ++starterRacks;
                starterRackPos = p.pos;
                if (p.action != yit::InteractAction::INSPECT_RACK) rackPcOnlyPass = false;
            }
        }
        const bool starterClusterPass = (starterRacks == 1) &&
                                        ctx.server.clusters[0].unlocked &&
                                        !ctx.server.clusters[1].unlocked &&
                                        !ctx.server.clusters[2].unlocked;

        bool rackOpensSchematicPass = false;
        if (starterRacks >= 1) {
            const yit::SceneId savedScene = ctx.world.activeScene;
            const sf::Vector2f savedPos = ctx.tech.pos;
            const yit::ActiveModal savedModal = ctx.ui.activeModal;
            const yit::HeldItemKind savedHeld = ctx.tech.heldItem;
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.tech.pos = {starterRackPos.x, starterRackPos.y + 42.0f};
            ctx.tech.heldItem = yit::HeldItemKind::NONE;
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            yit::TriggerInteraction(ctx, audio);
            rackOpensSchematicPass = (ctx.ui.activeModal == yit::ActiveModal::SERVER_SCHEMATIC);
            ctx.world.activeScene = savedScene;
            ctx.tech.pos = savedPos;
            ctx.tech.heldItem = savedHeld;
            ctx.ui.activeModal = savedModal;
        }

        // Verify PC-only Tokenizer & Batch Slots upgrades
        bool tokUpPass = false;
        bool batchUpPass = false;
        {
            const double savedCorp = ctx.economy.companyMoney;
            const int savedTokLv = ctx.server.tokenizerLevel;
            const float savedTokCap = ctx.server.tokenizerMaxReqPerSec;
            const int savedBatchLv = ctx.server.batchSlotLevel;
            const float savedBatchCap = ctx.server.clusters[0].queueCapacity;
            ctx.economy.companyMoney = 5000.0;
            tokUpPass = yit::BuyTokenizerUpgrade(ctx, audio) &&
                        (ctx.server.tokenizerLevel == savedTokLv + 1) &&
                        (ctx.server.tokenizerMaxReqPerSec > savedTokCap);
            batchUpPass = yit::BuyBatchSlotsUpgrade(ctx, audio) &&
                          (ctx.server.batchSlotLevel == savedBatchLv + 1) &&
                          (ctx.server.clusters[0].queueCapacity > savedBatchCap);
            ctx.economy.companyMoney = savedCorp;
            ctx.server.tokenizerLevel = savedTokLv;
            ctx.server.tokenizerMaxReqPerSec = savedTokCap;
            ctx.server.batchSlotLevel = savedBatchLv;
            for (auto& cl : ctx.server.clusters) {
                cl.queueCapacity = savedBatchCap;
            }
        }

        // Verify Vending Machine purchase & insufficient funds handling
        const double beforePers = ctx.economy.personalMoney;
        const bool vendOk = yit::BuyVendingItem(ctx, 2, audio);
        const bool vendDeductPass = vendOk &&
                                    (std::abs((beforePers - ctx.economy.personalMoney) - 7.0) < 0.01) &&
                                    !ctx.ui.vendingLastFailed &&
                                    !ctx.ui.vendingLastDispensed.empty();
        const double savedPers = ctx.economy.personalMoney;
        ctx.economy.personalMoney = 1.0;
        const bool vendBrokeReject = !yit::BuyVendingItem(ctx, 2, audio) &&
                                     (std::abs(ctx.economy.personalMoney - 1.0) < 0.01) &&
                                     ctx.ui.vendingLastFailed;
        ctx.economy.personalMoney = savedPers;
        ctx.ui.vendingLastDispensed.clear();
        ctx.ui.vendingLastFailed = false;

        // Verify Balanced Starter Income, PSU, Rent & Clinic
        const bool economyBalancePass = (ctx.server.incomePerMin >= 18.0f && ctx.server.incomePerMin <= 35.0f) &&
                                        (std::abs(ctx.server.psuMaxKW - 1.70f) < 0.02f) &&
                                        (std::abs(ctx.economy.rentDueAmount - 80.0f) < 0.02f);

        bool clinicTherapyPass = false;
        bool kioskBoostPass = false;
        bool gearDinerCafePass = false;
        {
            const double savedPers2 = ctx.economy.personalMoney;
            const float savedStress = ctx.tech.stressNoise;
            const float savedMood = ctx.tech.mood;
            const float savedEnergy = ctx.tech.energy;
            const float savedHp = ctx.tech.health;
            const float savedHunger = ctx.tech.hunger;
            const yit::PersonalGearState savedGear = ctx.tech.gear;
            const int savedKioskDay = ctx.economy.lastKioskBoostDay;

            ctx.economy.personalMoney = 400.0;
            ctx.tech.stressNoise = 80.0f;
            ctx.tech.mood = 50.0f;
            ctx.tech.energy = 50.0f;
            ctx.tech.health = 50.0f;
            const bool c0 = yit::ReceiveClinicTreatment(ctx, 0, audio) && (std::abs((400.0 - ctx.economy.personalMoney) - 25.0) < 0.01);
            const bool c1 = yit::ReceiveClinicTreatment(ctx, 1, audio) && (std::abs((375.0 - ctx.economy.personalMoney) - 45.0) < 0.01);
            const bool c2 = yit::ReceiveClinicTreatment(ctx, 2, audio) && (std::abs((330.0 - ctx.economy.personalMoney) - 75.0) < 0.01);
            clinicTherapyPass = c0 && c1 && c2 && (ctx.tech.health >= 99.9f) && (ctx.tech.stressNoise <= 0.1f);

            ctx.economy.lastKioskBoostDay = 0;
            ctx.tech.mood = 60.0f;
            ctx.tech.stressNoise = 30.0f;
            kioskBoostPass = yit::InteractClinicKiosk(ctx, audio) &&
                             !yit::InteractClinicKiosk(ctx, audio) &&
                             (ctx.tech.mood > 60.0f);

            ctx.economy.personalMoney = 400.0;
            ctx.tech.gear = yit::PersonalGearState{};
            ctx.tech.hunger = 40.0f;
            const bool gOk = yit::BuyPersonalGear(ctx, 0, audio) &&
                             yit::BuyPersonalGear(ctx, 1, audio) &&
                             yit::BuyPersonalGear(ctx, 2, audio) &&
                             yit::BuyPersonalGear(ctx, 3, audio);
            const bool dOk = yit::BuyDinerMeal(ctx, 0, audio);
            const bool eOk = yit::BuyEspressoItem(ctx, 1, audio);
            const bool pOk = yit::PayFamilyBillOrGift(ctx, true, audio) && !ctx.world.particles.empty();
            gearDinerCafePass = gOk && dOk && eOk && pOk;

            ctx.world.particles.clear();
            ctx.economy.personalMoney = savedPers2;
            ctx.tech.stressNoise = savedStress;
            ctx.tech.mood = savedMood;
            ctx.tech.energy = savedEnergy;
            ctx.tech.health = savedHp;
            ctx.tech.hunger = savedHunger;
            ctx.tech.gear = savedGear;
            ctx.economy.lastKioskBoostDay = savedKioskDay;
            yit::RecomputeMoodAndModifiers(ctx.tech, ctx.economy);
        }

        // Verify Boss CTO check-in & Hardware crate purchase
        const double beforeCorp = ctx.economy.companyMoney;
        const double beforeBossPers = ctx.economy.personalMoney;
        const int savedBossStage = ctx.economy.bossGrantStage;
        const int savedPendingCrates = ctx.server.pendingDeliveryCrates;
        const size_t savedInTransit = ctx.server.inTransitOrders.size();
        const bool bossOk = yit::InteractBossBonus(ctx, 0, audio);
        const double afterBossCorp = ctx.economy.companyMoney;
        const bool bossPass = bossOk && (afterBossCorp > beforeCorp) && (ctx.economy.personalMoney > beforeBossPers);
        const bool hwOk = yit::BuyHardwareCrateDelivery(ctx, audio);
        const bool hwPass = hwOk && (ctx.economy.companyMoney < afterBossCorp) &&
                            (ctx.server.inTransitOrders.size() == savedInTransit + 1);
        ctx.economy.companyMoney = beforeCorp;
        ctx.economy.personalMoney = beforeBossPers;
        ctx.economy.bossGrantStage = savedBossStage;
        ctx.server.inTransitOrders.clear();
        ctx.server.deliveredCrates.clear();
        ctx.server.pendingDeliveryCrates = savedPendingCrates;

        if (!qaDir.empty()) {
            std::filesystem::create_directories(qaDir);
        }

        // Verify Start Menu Diorama Camera Stability (zero tug-of-war toward tech.pos, zoom locked, scene restored)
        bool titleCamStablePass = false;
        {
            sf::RenderTexture camRt({static_cast<unsigned int>(ctx.screenWidth),
                                     static_cast<unsigned int>(ctx.screenHeight)});
            yit::GameContext tctx = ctx;
            tctx.appScreen = yit::AppScreen::TITLE_MENU;
            tctx.world.activeScene = yit::SceneId::INTERIOR_HOME;
            tctx.tech.pos = {10.0f * 32.0f, 10.0f * 32.0f}; // Far NW from diorama center
            tctx.titleCamPhase = 0.0f;
            tctx.input.mouseWheelDelta = 4.0f; // Simulated scroll wheel must NOT drift zoom on title
            yit::UpdateAndRenderTitleMenu(camRt, window, tctx, assets, audio, FIXED_DT);
            const sf::Vector2f c0 = tctx.smoothCamTarget;
            const bool sceneRestored = (tctx.world.activeScene == yit::SceneId::INTERIOR_HOME);
            const bool zoomLocked = (std::abs(tctx.smoothZoom - 1.65f) < 0.01f);
            float maxJump = 0.0f;
            sf::Vector2f prevC = c0;
            for (int f = 0; f < 60; ++f) {
                yit::UpdateAndRenderTitleMenu(camRt, window, tctx, assets, audio, FIXED_DT);
                maxJump = std::max(maxJump, yit::math::Distance(prevC, tctx.smoothCamTarget));
                prevC = tctx.smoothCamTarget;
            }
            // Camera must stay near diorama SE campus (> 1800px X) with smooth < 4px per-frame pan steps
            // Also verify active vehicles do NOT collide with hidden player on TITLE_MENU
            bool noTitleTrafficHit = true;
            if (!tctx.world.vehicles.empty()) {
                tctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
                tctx.transition = yit::TransitionState{};
                tctx.world.vehicleHitCooldown = 0.0f;
                tctx.world.vehicles[0].pos = tctx.tech.pos;
                tctx.world.vehicles[0].currentSpeed = 90.0f;
                tctx.world.vehicles[0].targetSpeed = 90.0f;
                tctx.world.vehicles[0].yieldingCrosswalk = false;
                yit::UpdateTraffic(tctx, audio, FIXED_DT);
                noTitleTrafficHit = (tctx.transition.phase == yit::TransitionPhase::NONE);
            }
            titleCamStablePass = sceneRestored && zoomLocked && noTitleTrafficHit &&
                                 (tctx.smoothCamTarget.x > 1100.0f) && (maxJump < 4.0f);
        }

        // Verify Junior / Mid / Senior Difficulties & Strictly Positive Day-1 Balanced Cashflow
        bool difficultiesPass = false;
        {
            yit::GameContext jCtx = ctx;
            jCtx.profile.difficulty = yit::DifficultyLevel::JUNIOR;
            yit::ApplyCharacterStartingPerk(jCtx);

            yit::GameContext mCtx = ctx;
            mCtx.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(mCtx);

            yit::GameContext sCtx = ctx;
            sCtx.profile.difficulty = yit::DifficultyLevel::SENIOR;
            yit::ApplyCharacterStartingPerk(sCtx);

            const bool startCashOrdered = (jCtx.economy.companyMoney > mCtx.economy.companyMoney) &&
                                          (mCtx.economy.companyMoney > sCtx.economy.companyMoney) &&
                                          (jCtx.economy.rentDueAmount < mCtx.economy.rentDueAmount) &&
                                          (mCtx.economy.rentDueAmount < sCtx.economy.rentDueAmount);
            const float cJ = yit::GetEffectiveUpgradeCost(100.0f, yit::DifficultyLevel::JUNIOR);
            const float cM = yit::GetEffectiveUpgradeCost(100.0f, yit::DifficultyLevel::MID);
            const float cS = yit::GetEffectiveUpgradeCost(100.0f, yit::DifficultyLevel::SENIOR);
            const bool costOrdered = (std::abs(cJ - 85.0f) < 0.1f) && (std::abs(cM - 100.0f) < 0.1f) && (std::abs(cS - 118.0f) < 0.1f);

            // Simulate an active 150s Mid shift -> Company & Performance-driven Personal cash grow cleanly!
            const double startCorpMid = mCtx.economy.companyMoney;
            const double startPersMid = mCtx.economy.personalMoney;
            yit::RecordPlayerAction(mCtx, 45.0f);
            yit::RecordPlayerAction(mCtx, 45.0f);
            for (int f = 0; f < 152 * 60; ++f) {
                mCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(mCtx, audio, FIXED_DT);
                yit::UpdateLifeSim(mCtx, audio, FIXED_DT);
            }
            const bool netPositiveShift = (mCtx.economy.companyMoney > startCorpMid + 15.0) &&
                                          (mCtx.economy.personalMoney > startPersMid + 20.0);
            difficultiesPass = startCashOrdered && costOrdered && netPositiveShift;
        }

        // Verify v2.3 Performance-Driven Personal Income ("No Actions = $0 Personal Pay!")
        bool perfPayNoIdlePass = false;
        std::string v23PerfDiag;
        {
            yit::GameContext idleCtx = ctx;
            idleCtx.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(idleCtx);
            idleCtx.server.hackerCooldownTimer = 999.0f;
            idleCtx.server.jobRequestsTarget = 999999.0f; // Isolate shift payroll from contract completion bonus
            const double startPersIdle = idleCtx.economy.personalMoney;
            for (int f = 0; f < 152 * 60; ++f) {
                idleCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(idleCtx, audio, FIXED_DT);
                yit::UpdateLifeSim(idleCtx, audio, FIXED_DT);
            }
            const bool idleZeroPay = (std::abs(idleCtx.economy.personalMoney - startPersIdle) < 0.001) &&
                                     (idleCtx.economy.lastShiftGrade == 'F') &&
                                     (idleCtx.economy.lastShiftPayout == 0.0);
            const double midPers = idleCtx.economy.personalMoney;
            const char midGrade = idleCtx.economy.lastShiftGrade;

            // Now perform S-Rank active shift work -> earns scaled personal payout!
            yit::RecordPlayerAction(idleCtx, 50.0f);
            yit::RecordPlayerAction(idleCtx, 45.0f);
            for (int f = 0; f < 152 * 60; ++f) {
                idleCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(idleCtx, audio, FIXED_DT);
                yit::UpdateLifeSim(idleCtx, audio, FIXED_DT);
            }
            const bool activePaid = (idleCtx.economy.personalMoney > startPersIdle + 35.0) &&
                                    (idleCtx.economy.lastShiftGrade == 'S');
            v23PerfDiag = fmt::format("idle:{}(g={} p={:.0f}/{:.0f}) act:{}(g={} p={:.0f} pay={:.0f})",
                                      idleZeroPay ? 1 : 0, midGrade, midPers, startPersIdle,
                                      activePaid ? 1 : 0, idleCtx.economy.lastShiftGrade,
                                      idleCtx.economy.personalMoney, idleCtx.economy.lastShiftPayout);
            perfPayNoIdlePass = idleZeroPay && activePaid;
        }

        // Verify v2.3 Hacker Cyber-Breach (-55% Company Earnings Cut) + Counter-Hack Defense Bounty
        bool hackerBreachPass = false;
        {
            yit::GameContext hCtx = ctx;
            hCtx.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(hCtx);
            for (int f = 0; f < 180; ++f) {
                hCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(hCtx, audio, FIXED_DT);
            }
            const float baseInc = hCtx.server.incomePerSec;
            yit::TriggerHackerBreach(hCtx, audio);
            yit::UpdateServerSim(hCtx, audio, FIXED_DT);
            const float cutRatio = (baseInc > 0.001f) ? (hCtx.server.incomePerSec / baseInc) : 0.0f;
            const bool breachCutOk = hCtx.server.hackerBreachActive && (cutRatio > 0.38f && cutRatio < 0.52f);

            const double persBefore = hCtx.economy.personalMoney;
            yit::StartCounterHackMinigame(hCtx, audio);
            const bool mgOpened = (hCtx.ui.activeModal == yit::ActiveModal::MINIGAME &&
                                   hCtx.minigame.kind == yit::MinigameKind::COUNTER_HACK);
            const bool mgDone = yit::ForceCompleteMinigameForTest(hCtx, 3, audio);
            yit::UpdateServerSim(hCtx, audio, FIXED_DT);
            const bool restoredOk = !hCtx.server.hackerBreachActive &&
                                    (hCtx.server.incomePerSec > baseInc * 0.85f) &&
                                    (hCtx.economy.personalMoney >= persBefore + 45.0) &&
                                    yit::IsAchievementUnlocked(hCtx.progression, yit::AchievementId::FIREWALL_GUARDIAN);
            hackerBreachPass = breachCutOk && mgOpened && mgDone && restoredOk;
        }

        // Verify all 4 100%-textured Interactive Minigames + S-Rank Overclock & MINIGAME_ACE Achievement
        bool minigamesAll4Pass = false;
        {
            yit::GameContext gCtx = ctx;
            gCtx.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(gCtx);
            gCtx.economy.companyMoney = 800.0;
            gCtx.server.dustLevel = 0.70f;
            gCtx.server.breakerTripped = true;
            gCtx.server.fiberLoose = true;

            yit::StartFanCleanMinigame(gCtx, audio);
            const bool m1 = yit::ForceCompleteMinigameForTest(gCtx, 3, audio) &&
                            (gCtx.server.dustLevel <= 0.01f) &&
                            (gCtx.server.coolTuningBonusTimer >= 20.0f);

            yit::StartCircuitFixMinigame(gCtx, false, audio);
            const bool m2 = yit::ForceCompleteMinigameForTest(gCtx, 3, audio) && !gCtx.server.breakerTripped;

            yit::StartCircuitFixMinigame(gCtx, true, audio);
            const bool m2b = yit::ForceCompleteMinigameForTest(gCtx, 2, audio) && !gCtx.server.fiberLoose;

            const int prevUplink = gCtx.server.uplinkLevel;
            const bool m3Start = yit::StartUpgradeTuneMinigame(gCtx, yit::PendingUpgradeKind::UPLINK, 0, "Fiber Uplink", audio);
            const bool m3 = m3Start && yit::ForceCompleteMinigameForTest(gCtx, 3, audio) &&
                            (gCtx.server.uplinkLevel == prevUplink + 1) &&
                            (gCtx.server.manualOverclockTimer >= 14.0f) &&
                            yit::IsAchievementUnlocked(gCtx.progression, yit::AchievementId::MINIGAME_ACE);

            minigamesAll4Pass = m1 && m2 && m2b && m3;
        }

        // Verify 14 Achievements & 10 Contextual Story Chat Tutorials (one-shot + toggle respect)
        bool achievementsTutorialsPass = false;
        {
            yit::GameContext pCtx = ctx;
            yit::InitProgression(pCtx.progression);
            pCtx.settings.tutorialChatsEnabled = true;
            const double corp0 = pCtx.economy.companyMoney;
            const bool ach1 = yit::TryUnlockAchievement(pCtx, yit::AchievementId::FIRST_BOOT, audio);
            const bool achDup = !yit::TryUnlockAchievement(pCtx, yit::AchievementId::FIRST_BOOT, audio);
            const bool rewardGranted = (std::abs((pCtx.economy.companyMoney - corp0) - 25.0) < 0.01) &&
                                       pCtx.progression.banner.active &&
                                       pCtx.progression.chatActive;
            const bool tut1 = yit::TriggerTutorial(pCtx, yit::TutorialId::OPEN_ADMIN_PC, audio);
            const bool tutDup = !yit::TriggerTutorial(pCtx, yit::TutorialId::OPEN_ADMIN_PC, audio);
            pCtx.settings.tutorialChatsEnabled = false;
            const bool tutBlockedOff = !yit::TriggerTutorial(pCtx, yit::TutorialId::OPEN_CLINIC, audio);
            achievementsTutorialsPass = ach1 && achDup && rewardGranted && tut1 && tutDup && tutBlockedOff &&
                                        (yit::CountUnlockedAchievements(pCtx.progression) == 1);
        }

        // Verify Save / Load JSON round-trip (profile + difficulty + progression + economy + hardware clusters)
        bool saveRoundTripPass = false;
        {
            const std::string tmpSave = qaDir.empty() ? "smoke_save_tmp.json" : (qaDir + "/smoke_save_tmp.json");
            yit::GameContext snap = ctx;
            snap.profile.characterId = 3;
            snap.profile.playerName = "Priya";
            snap.profile.datacenterName = "VECTOR CORE";
            snap.profile.difficulty = yit::DifficultyLevel::SENIOR;
            snap.economy.dayNumber = 4;
            snap.economy.personalMoney = 312.50;
            snap.progression.unlockedAchievementsMask = 0x15u;
            snap.progression.seenTutorialsMask = 0x07u;
            const bool saved = yit::SaveGameToDisk(snap, tmpSave);
            yit::SaveSummary sum{};
            yit::RefreshSaveSummary(sum, tmpSave);
            yit::GameContext loaded{};
            const bool okLoad = saved && sum.exists && (sum.characterId == 3) &&
                                (sum.difficulty == yit::DifficultyLevel::SENIOR) &&
                                yit::LoadGameFromDisk(loaded, tmpSave) &&
                                (loaded.profile.characterId == 3) &&
                                (loaded.profile.playerName == "Priya") &&
                                (loaded.profile.datacenterName == "VECTOR CORE") &&
                                (loaded.profile.difficulty == yit::DifficultyLevel::SENIOR) &&
                                (loaded.progression.unlockedAchievementsMask == 0x15u) &&
                                (loaded.progression.seenTutorialsMask == 0x07u) &&
                                (loaded.economy.dayNumber == 4) &&
                                (std::abs(loaded.economy.personalMoney - 312.50) < 0.01);
            saveRoundTripPass = okLoad;
            std::error_code ec;
            std::filesystem::remove(tmpSave, ec);
        }

        // Verify v2.4 Sprint + Stamina, Weather/Day-Night, 3 New Minigames, Helpdesk Tickets, Cat/Fountain/Bus & GLSL Shaders
        const bool shadersLoadedPass = (!sf::Shader::isAvailable()) || assets.shadersLoaded;

        bool sprintStaminaPass = false;
        {
            yit::GameContext spCtx = ctx;
            spCtx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            spCtx.tech.pos = {20.0f * 32.0f, 19.5f * 32.0f};
            spCtx.tech.stamina = 100.0f;
            spCtx.tech.sprintExhaustTimer = 0.0f;
            const float x0 = spCtx.tech.pos.x;
            for (int f = 0; f < 30; ++f) {
                spCtx.simTime += static_cast<double>(FIXED_DT);
                yit::MoveTechnicianWithSlidingAABB(spCtx, {1.0f, 0.0f}, 145.0f, FIXED_DT, &audio, false);
            }
            const float walkDx = spCtx.tech.pos.x - x0;

            spCtx.tech.pos = {20.0f * 32.0f, 19.5f * 32.0f};
            spCtx.tech.stamina = 100.0f;
            for (int f = 0; f < 30; ++f) {
                spCtx.simTime += static_cast<double>(FIXED_DT);
                yit::MoveTechnicianWithSlidingAABB(spCtx, {1.0f, 0.0f}, 145.0f, FIXED_DT, &audio, true);
            }
            const float sprintDx = spCtx.tech.pos.x - x0;
            const bool drained = (spCtx.tech.stamina < 92.0f && spCtx.tech.totalSprintDistPx > 40.0f);
            const float stamAfterSprint = spCtx.tech.stamina;
            for (int f = 0; f < 30; ++f) {
                yit::MoveTechnicianWithSlidingAABB(spCtx, {0.0f, 0.0f}, 145.0f, FIXED_DT, &audio, false);
            }
            const bool recovered = (spCtx.tech.stamina > stamAfterSprint + 5.0f);
            sprintStaminaPass = (sprintDx > walkDx * 1.35f) && drained && recovered;
        }

        bool weatherDayNightPass = false;
        {
            yit::GameContext wCtx = ctx;
            const float tod0 = wCtx.world.timeOfDay01;
            wCtx.world.weather = yit::WorldState::WeatherKind::RAIN;
            wCtx.world.weatherTimer = 100.0f;
            for (int f = 0; f < 180; ++f) {
                wCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateLifeSim(wCtx, audio, FIXED_DT);
                yit::UpdateServerSim(wCtx, audio, FIXED_DT);
            }
            const float rainAmb = wCtx.server.ambientTempC;
            wCtx.world.weather = yit::WorldState::WeatherKind::HEATWAVE;
            wCtx.world.weatherTimer = 100.0f;
            for (int f = 0; f < 240; ++f) {
                wCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateLifeSim(wCtx, audio, FIXED_DT);
                yit::UpdateServerSim(wCtx, audio, FIXED_DT);
            }
            const float heatAmb = wCtx.server.ambientTempC;
            weatherDayNightPass = (wCtx.world.timeOfDay01 != tod0) && (rainAmb < 26.5f) && (heatAmb > 30.5f);
        }

        bool minigamesNew3Pass = false;
        {
            yit::GameContext mCtx = ctx;
            yit::ApplyCharacterStartingPerk(mCtx);
            mCtx.economy.groceriesStock = 2;
            yit::StartThermalPasteMinigame(mCtx, 0, audio);
            const bool mp = yit::ForceCompleteMinigameForTest(mCtx, 3, audio) &&
                            (mCtx.server.thermalPasteShieldTimer >= 80.0f) &&
                            yit::IsAchievementUnlocked(mCtx.progression, yit::AchievementId::THERMAL_ARTISAN);

            yit::StartCableRoutingMinigame(mCtx, false, audio);
            const bool mc = yit::ForceCompleteMinigameForTest(mCtx, 3, audio) &&
                            (mCtx.server.cableBoostTimer >= 70.0f) &&
                            yit::IsAchievementUnlocked(mCtx.progression, yit::AchievementId::CABLE_ARCHITECT);

            mCtx.tech.hunger = 25.0f;
            yit::StartCookBrewMinigame(mCtx, false, audio);
            const bool mk = yit::ForceCompleteMinigameForTest(mCtx, 3, audio) &&
                            (mCtx.tech.hunger > 75.0f) &&
                            (mCtx.economy.groceriesStock == 1) &&
                            yit::IsAchievementUnlocked(mCtx.progression, yit::AchievementId::HOME_CHEF);
            minigamesNew3Pass = mp && mc && mk;
        }

        bool helpdeskTicketPass = false;
        {
            yit::GameContext tCtx = ctx;
            yit::ApplyCharacterStartingPerk(tCtx);
            const double p0 = tCtx.economy.personalMoney;
            yit::TriggerHelpdeskTicket(tCtx, 0, audio);
            const bool activeOk = tCtx.server.helpdesk.active && (tCtx.server.helpdesk.kind == 0);
            yit::CompleteHelpdeskTicket(tCtx, 3, audio);
            helpdeskTicketPass = activeOk && !tCtx.server.helpdesk.active &&
                                 (tCtx.server.helpdeskCompleted == 1) &&
                                 (tCtx.economy.personalMoney > p0 + 30.0);
        }

        bool catFountainBusPass = false;
        {
            yit::GameContext fCtx = ctx;
            yit::ApplyCharacterStartingPerk(fCtx);
            for (int k = 0; k < 5; ++k) {
                yit::PetServerCat(fCtx, audio);
            }
            const bool catOk = (fCtx.tech.catPetsCount == 5) &&
                               yit::IsAchievementUnlocked(fCtx.progression, yit::AchievementId::CAT_WHISPERER);
            fCtx.world.fountainCooldown = 0.0f;
            const bool fntOk = yit::TryUseWishingFountain(fCtx, audio);
            const bool busOk = yit::RideMetroBus(fCtx, 3, audio) &&
                               (fCtx.transition.phase != yit::TransitionPhase::NONE);
            catFountainBusPass = catOk && fntOk && busOk;
        }

        // Verify v2.5 Physical Hardware Delivery -> Pickup -> Per-Part Tailored Installation Minigame Pipeline!
        bool deliveryInstallFlowPass = false;
        {
            yit::GameContext dCtx = ctx;
            yit::ApplyCharacterStartingPerk(dCtx);
            dCtx.economy.dayNumber = 2; // Day 2 vendor catalog open (tests all 5 crate types end-to-end)
            dCtx.economy.companyMoney = 2500.0;
            dCtx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;

            auto runDeliveryCase = [&](yit::PendingUpgradeKind kind, int ci, const char* lbl,
                                       yit::MinigameKind expectedMg, auto checkStat) -> bool {
                const double corpBeforeOrder = dCtx.economy.companyMoney;
                if (!yit::OrderHardwareUpgrade(dCtx, kind, ci, lbl, audio)) return false;
                const double corpAfterOrder = dCtx.economy.companyMoney;
                // Must deduct cost immediately AND NOT apply upgrade before delivery & installation!
                if (corpAfterOrder >= corpBeforeOrder) return false;
                if (checkStat()) return false;
                if (dCtx.server.inTransitOrders.empty()) return false;

                // Wait for courier delivery (5.5s covers 5.0s van ETA) -> lands on Drop Mat!
                for (int f = 0; f < 330; ++f) {
                    dCtx.simTime += static_cast<double>(FIXED_DT);
                    yit::UpdateServerSim(dCtx, audio, FIXED_DT);
                }
                if (dCtx.server.deliveredCrates.empty() || checkStat()) return false;

                // Pick up crate from Drop Mat & start tailored install minigame!
                dCtx.tech.carriedOrder = dCtx.server.deliveredCrates.front();
                dCtx.server.deliveredCrates.pop_front();
                dCtx.server.pendingDeliveryCrates = static_cast<int>(dCtx.server.deliveredCrates.size());
                dCtx.tech.heldItem = yit::HeldItemKind::HARDWARE_CRATE;

                if (!yit::StartInstallMinigameForOrder(dCtx, dCtx.tech.carriedOrder, audio)) return false;
                if (dCtx.minigame.kind != expectedMg) return false;
                if (!yit::ForceCompleteMinigameForTest(dCtx, 3, audio)) return false;

                // Verify upgrade applied, crate consumed, and NO double charge on Company Money!
                const bool noDoubleCharge = (dCtx.economy.companyMoney >= corpAfterOrder - 0.01);
                return checkStat() && (dCtx.tech.heldItem == yit::HeldItemKind::NONE) && noDoubleCharge;
            };

            const int u0 = dCtx.server.uplinkLevel;
            const int p0 = dCtx.server.psuLevel;
            const int f0 = dCtx.server.coolingFansInstalled;
            const int h0 = dCtx.server.clusters[0].hbmLevel;
            const int c0 = dCtx.server.clusters[0].installedCores;

            const bool okUplink = runDeliveryCase(yit::PendingUpgradeKind::UPLINK, 0, "Fiber Uplink",
                                                  yit::MinigameKind::CABLE_ROUTING,
                                                  [&]() { return dCtx.server.uplinkLevel == u0 + 1; });
            const bool okPsu    = runDeliveryCase(yit::PendingUpgradeKind::PSU, 0, "PSU Rail",
                                                  yit::MinigameKind::CIRCUIT_FIX,
                                                  [&]() { return dCtx.server.psuLevel == p0 + 1; });
            const bool okFan    = runDeliveryCase(yit::PendingUpgradeKind::COOLING_FAN, 0, "Cooling Fan",
                                                  yit::MinigameKind::FAN_CLEAN,
                                                  [&]() { return dCtx.server.coolingFansInstalled == f0 + 1; });
            const bool okHbm    = runDeliveryCase(yit::PendingUpgradeKind::HBM, 0, "C1 HBM",
                                                  yit::MinigameKind::THERMAL_PASTE,
                                                  [&]() { return dCtx.server.clusters[0].hbmLevel == h0 + 1; });
            const bool okCore   = runDeliveryCase(yit::PendingUpgradeKind::CLUSTER_CORE, 0, "C1 Core",
                                                  yit::MinigameKind::UPGRADE_TUNE,
                                                  [&]() { return dCtx.server.clusters[0].installedCores == c0 + 1; });
            deliveryInstallFlowPass = okUplink && okPsu && okFan && okHbm && okCore;
        }

        // Verify v2.6 Emotional & Addictive Loop: Campaign Chapters, Mods, Bonds, Home Tiers 1-4,
        // End-of-Day Settlement, Surges, Flow Overdrive, Dilemmas, Quick Bolt-In & Save v4 Round-Trip!
        bool campaignEngagementPass = false;
        {
            yit::GameContext cCtx = ctx;
            yit::ApplyCharacterStartingPerk(cCtx);
            cCtx.economy.personalMoney = 2000.0;
            cCtx.economy.companyMoney = 3000.0;

            // 1. Home Tiers 1 -> 4 + Mortgage Payoff + Zero Blueprint Audit Errors!
            const bool h2 = yit::BuyHomeUpgrade(cCtx, audio) && (cCtx.economy.homeUpgradeTier == 2);
            const bool h3 = yit::BuyHomeUpgrade(cCtx, audio) && (cCtx.economy.homeUpgradeTier == 3);
            const bool h4 = yit::BuyHomeUpgrade(cCtx, audio) && (cCtx.economy.homeUpgradeTier == 4) &&
                            cCtx.campaign.mortgagePaidOff && (cCtx.economy.rentDueAmount <= 0.01f);
            std::vector<std::string> homeAuditErrs;
            const bool homeAuditOk = yit::AuditWorldBlueprints(cCtx.world, homeAuditErrs);

            // 2. 5-Heart NPC Bonds + Perks
            yit::AddNpcBondXp(cCtx, yit::NpcBondId::MAYA, 450, audio, true);
            yit::AddNpcBondXp(cCtx, yit::NpcBondId::MR_HALE, 450, audio, true);
            const bool bondsOk = (yit::GetNpcHeartLevel(cCtx, yit::NpcBondId::MAYA) == 5) &&
                                 (yit::GetNpcHeartLevel(cCtx, yit::NpcBondId::MR_HALE) == 5) &&
                                 (cCtx.economy.salaryRateFraction >= 0.29f);

            // 3. Architecture Mod Draft + Synergy Effects (Lean Kernel + Capacitor Bank + Overdrive!)
            yit::PrepareModDraft(cCtx);
            const bool draftOk = cCtx.campaign.modDraftReady && yit::SelectDraftMod(cCtx, 0, audio) &&
                                 (cCtx.campaign.equippedModCount == 1);
            // Force Capacitor Bank & test real PSU overload (> 1.18 * psuMaxKW)
            cCtx.campaign.equippedMods[1] = static_cast<int>(yit::ArchitectureModId::CAPACITOR_BANK);
            cCtx.campaign.equippedModCount = 2;
            cCtx.server.psuMaxKW = 0.20f;
            cCtx.server.breakerTripped = false;
            cCtx.campaign.capacitorUsedToday = false;
            yit::UpdateServerSim(cCtx, audio, FIXED_DT);
            const bool capacitorSaved = !cCtx.server.breakerTripped && cCtx.campaign.capacitorUsedToday &&
                                        (cCtx.campaign.overdriveTimer >= 10.0f);
            cCtx.server.psuMaxKW = 4.0f; // Restore healthy headroom for remaining checks!

            // 4. Flow Overdrive Ignition at x5 Streak!
            cCtx.campaign.overdriveTimer = 0.0f;
            cCtx.tech.opsStreakCount = 0;
            for (int k = 0; k < 5; ++k) {
                yit::RegisterOpsStreak(cCtx, {100.0f, 100.0f}, audio, nullptr);
            }
            const bool overdriveOk = (cCtx.campaign.overdriveTimer >= 24.0f);

            // 5. Chapter 1 Goals (v4.0 requires Day 3+ & 2 contracts so Day 1 never celebrates early!) -> Climax Surge -> Ch.2!
            cCtx.economy.dayNumber = 1;
            cCtx.progression.contractsCompleted = 1;
            cCtx.progression.rentsPaidOnTime = 1;
            cCtx.progression.maxThroughputTok = 85.0f;
            const bool day1BlockedCh1 = !yit::EvaluateChapterStatus(cCtx).readyForClimax;
            cCtx.economy.dayNumber = 3;
            cCtx.progression.contractsCompleted = 2;
            const auto ch1 = yit::EvaluateChapterStatus(cCtx);
            const bool climaxStarted = day1BlockedCh1 && ch1.readyForClimax && yit::TriggerChapterClimax(cCtx, audio) &&
                                       cCtx.campaign.surge.active;
            cCtx.campaign.surge.reqProgress = cCtx.campaign.surge.reqTarget + 5.0f;
            yit::UpdateTrafficSurge(cCtx, audio, FIXED_DT);
            const bool promotedCh2 = !cCtx.campaign.surge.active && (cCtx.campaign.chapter == 2) &&
                                     (cCtx.ui.activeModal == yit::ActiveModal::CHAPTER_FINALE);

            // 6. End-of-Day Settlement -> Tomorrow Forecast -> Start Next Day!
            const int dayBefore = cCtx.economy.dayNumber;
            yit::BeginEndOfDaySettlement(cCtx, audio, false);
            const bool daySumOpened = (cCtx.ui.activeModal == yit::ActiveModal::DAY_SUMMARY) &&
                                      !cCtx.campaign.lastDaySummary.mayaReaction.empty();
            const auto nextFc = cCtx.campaign.tomorrowForecast;
            yit::StartNextDayFromSummary(cCtx, audio);
            const bool nextDayOk = (cCtx.economy.dayNumber == dayBefore + 1) &&
                                   (cCtx.campaign.todayForecast == nextFc);

            // 7. Moral Dilemma Choice + Save v4 Round-Trip!
            if (!cCtx.campaign.dilemma.active) {
                yit::TriggerDilemma(cCtx, 0, audio);
            }
            yit::ResolveDilemmaChoice(cCtx, true, audio);
            const bool dilemmaOk = !cCtx.campaign.dilemma.active && (cCtx.campaign.totalDilemmasResolved >= 1);

            const std::string v4Save = qaDir.empty() ? "smoke_v4_tmp.json" : (qaDir + "/smoke_v4_tmp.json");
            yit::GameContext loadedV4{};
            const bool v4RoundTrip = yit::SaveGameToDisk(cCtx, v4Save) &&
                                     yit::LoadGameFromDisk(loadedV4, v4Save) &&
                                     (loadedV4.campaign.chapter == 2) &&
                                     (loadedV4.campaign.equippedModCount == 2) &&
                                     (loadedV4.economy.homeUpgradeTier == 4) &&
                                     loadedV4.campaign.mortgagePaidOff &&
                                     (yit::GetNpcHeartLevel(loadedV4, yit::NpcBondId::MAYA) == 5);
            std::error_code ec4;
            std::filesystem::remove(v4Save, ec4);

            // 8. Quick Bolt-In ([Q] fast install with rank=0 -> no double charge, consumes crate!)
            cCtx.tech.heldItem = yit::HeldItemKind::HARDWARE_CRATE;
            cCtx.tech.carriedOrder = {yit::PendingUpgradeKind::COOLING_FAN, 0, "Cooling Fan", 0.0f};
            const int fPrev = cCtx.server.coolingFansInstalled;
            const bool quickBoltOk = yit::CompleteCarriedHardwareInstall(cCtx, 0, audio) &&
                                     (cCtx.server.coolingFansInstalled == fPrev + 1) &&
                                     (cCtx.tech.heldItem == yit::HeldItemKind::NONE);

            campaignEngagementPass = h2 && h3 && h4 && homeAuditOk && bondsOk && draftOk &&
                                     capacitorSaved && overdriveOk && climaxStarted && promotedCh2 &&
                                     daySumOpened && nextDayOk && dilemmaOk && v4RoundTrip && quickBoltOk;
        }

        // Verify v2.7 Hardcore Engineering & Challenge Systems:
        // Strict Upgrade/Contract Prerequisites, Live SLA Fines & Contract Cancellation,
        // Thermal Silicon Burnout & Workbench Repair, Spare Parts + Emergency Credit + Debt Freeze,
        // Shift Electricity Bill, Late Rent Compounding Fee, Exhaustion ER Collapse & Save Round-Trip!
        bool hardcoreChallengePass = false;
        std::string hcDiag;
        {
            yit::GameContext hc = ctx;
            hc.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(hc);
            hc.ui.activeModal = yit::ActiveModal::NONE;
            hc.economy.companyMoney = 1200.0;
            hc.economy.personalMoney = 200.0;
            hc.economy.companyDebt = 0.0;

            // 1. Strict Upgrade & Contract Prerequisites
            std::string reason;
            const bool c2BlockedT1 = !yit::CanOrderHardwareUpgrade(hc, yit::PendingUpgradeKind::UNLOCK_CLUSTER, 1, &reason);
            const bool roomT2Blocked = !yit::CanOrderHardwareUpgrade(hc, yit::PendingUpgradeKind::ROOM_TIER, 0, &reason);
            const bool agiContractBlocked = !yit::CanSelectContract(hc, 4, &reason);
            const bool codepilotBlocked = !yit::CanSelectContract(hc, 1, &reason);

            // Unlock Room Tier 2 + PSU Lv2 + 4 C1 cores -> C2 unlocks cleanly!
            hc.world.datacenterRoomTier = 2;
            hc.server.psuLevel = 2;
            hc.server.clusters[0].installedCores = 4;
            const bool c2UnlockedT2 = yit::CanOrderHardwareUpgrade(hc, yit::PendingUpgradeKind::UNLOCK_CLUSTER, 1, &reason);

            // Clock Lv3 requires 4+ Fans & PSU Lv2
            hc.server.clusters[0].clockLevel = 2;
            hc.server.coolingFansInstalled = 2;
            const bool clk3Blocked = !yit::CanOrderHardwareUpgrade(hc, yit::PendingUpgradeKind::CLOCK, 0, &reason);
            hc.server.coolingFansInstalled = 4;
            const bool clk3Allowed = yit::CanOrderHardwareUpgrade(hc, yit::PendingUpgradeKind::CLOCK, 0, &reason);
            const bool prereqsOk = c2BlockedT1 && roomT2Blocked && agiContractBlocked && codepilotBlocked &&
                                   c2UnlockedT2 && clk3Blocked && clk3Allowed;

            // 2. Live SLA Breach Fines & Client Contract Cancellation (<40% SLA)
            hc.economy.companyMoney = 250.0;
            hc.server.totalFinesToday = 0.0;
            hc.server.breakerTripped = true;
            for (int f = 0; f < 240; ++f) {
                hc.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(hc, audio, FIXED_DT);
            }
            const bool liveFineOk = (hc.economy.companyMoney < 249.0) && (hc.server.totalFinesToday > 1.0);

            hc.server.breakerTripped = false;
            hc.server.currentJobIndex = 1;
            hc.server.jobRequestsCompleted = 40.0f;
            hc.campaign.contractSla01 = 0.34f;
            hc.campaign.reputationStars = 3;
            hc.server.contractsCancelled = 0;
            const double corpPreCancel = hc.economy.companyMoney;
            yit::UpdateServerSim(hc, audio, FIXED_DT);
            const bool cancelOk = (hc.server.contractsCancelled == 1) &&
                                  (hc.server.currentJobIndex == 0) &&
                                  (hc.campaign.reputationStars == 2) &&
                                  (hc.economy.companyMoney < corpPreCancel - 50.0);

            // 3. Thermal Silicon Burnout (>88C for 13s) & Workbench Repair ($45 + 1 Paste)
            hc.server.clusters[0].installedCores = 3;
            hc.server.clusters[0].damagedCores = 0;
            hc.server.burntFans = 0;
            hc.server.coolingFansInstalled = 1;
            hc.server.ambientTempC = 86.0f;
            hc.server.currentTempC = 92.5f;
            hc.server.overheatDamageTimer = 12.95f;
            hc.server.thermalPasteTubes = 2;
            hc.economy.companyMoney = 250.0;
            for (int f = 0; f < 10; ++f) {
                hc.server.currentTempC = 92.5f;
                hc.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(hc, audio, FIXED_DT);
            }
            const bool burnoutTriggered = yit::HasDamagedHardware(hc);
            const double corpPreRep = hc.economy.companyMoney;
            const bool repairOk = burnoutTriggered &&
                                  yit::RepairDamagedHardware(hc, audio) &&
                                  !yit::HasDamagedHardware(hc) &&
                                  (hc.server.thermalPasteTubes == 1) &&
                                  (std::abs((corpPreRep - hc.economy.companyMoney) - 45.0) < 0.01);

            // 4. Spare Parts Emergency Credit + $300 Debt Freeze + Repay & Credit Line
            hc.server.spareFuses = 0;
            hc.economy.companyMoney = 0.0;
            hc.economy.companyDebt = 0.0;
            const bool emergPartOk = yit::BuySparePartPack(hc, 0, audio) &&
                                     (hc.server.spareFuses == 3) &&
                                     (hc.economy.companyDebt >= 15.0);
            hc.economy.companyDebt = 310.0;
            hc.economy.companyMoney = 500.0;
            const bool debtFreezeBlocks = !yit::CanOrderHardwareUpgrade(hc, yit::PendingUpgradeKind::UPLINK, 0, &reason);
            const bool repayUnlocks = yit::RepayCompanyDebt(hc, 100.0, audio) &&
                                      (hc.economy.companyDebt < 215.0) &&
                                      yit::CanOrderHardwareUpgrade(hc, yit::PendingUpgradeKind::UPLINK, 0, &reason);
            const double debtPreLoan = hc.economy.companyDebt;
            const double corpPreLoan = hc.economy.companyMoney;
            const bool creditLineOk = yit::TakeEmergencyCreditLine(hc, audio) &&
                                      (hc.economy.companyMoney >= corpPreLoan + 149.0) &&
                                      (hc.economy.companyDebt >= debtPreLoan + 170.0);

            // 5. Shift Electricity Bill, Late Rent Compounding Fee & Exhaustion ER Collapse
            hc.economy.companyMoney = 300.0;
            hc.economy.companyDebt = 0.0;
            hc.server.totalPowerBillsToday = 0.0;
            hc.server.shiftPowerKWhAccum = 48.0f;
            hc.economy.shiftTimer = hc.economy.shiftPeriodSec - 0.005f;
            hc.economy.shiftActionCount = 2;
            hc.economy.shiftPerformanceScore = 60.0f;
            yit::UpdateLifeSim(hc, audio, FIXED_DT);
            const bool powerBillOk = (hc.server.totalPowerBillsToday > 1.0);

            hc.campaign.mortgagePaidOff = false;
            hc.economy.rentOverdue = true;
            hc.economy.rentDueAmount = 80.0f;
            hc.economy.lateRentFees = 0.0f;
            hc.economy.rentTimerSec = 0.005f;
            yit::UpdateLifeSim(hc, audio, FIXED_DT);
            const bool lateRentOk = (hc.economy.lateRentFees >= 20.0f) && (hc.economy.rentDueAmount >= 100.0f);

            hc.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            hc.transition.phase = yit::TransitionPhase::NONE;
            hc.transition.medicalWarp = false;
            hc.economy.personalMoney = 100.0;
            hc.tech.energy = 0.0f;
            hc.tech.collapseWarningTimer = 4.95f;
            for (int f = 0; f < 10; ++f) {
                yit::UpdateLifeSim(hc, audio, FIXED_DT);
            }
            const bool collapseOk = hc.transition.medicalWarp && (hc.tech.energy >= 40.0f) &&
                                    (hc.economy.personalMoney < 100.0);

            // 6. Save/Load Round-Trip for v2.7 Hardcore Fields
            hc.economy.companyDebt = 123.5;
            hc.economy.lateRentFees = 25.0f;
            hc.server.clusters[0].installedCores = 3;
            hc.server.clusters[0].damagedCores = 1;
            hc.server.coolingFansInstalled = 3;
            hc.server.burntFans = 1;
            hc.server.spareFuses = 5;
            hc.server.thermalPasteTubes = 4;
            hc.server.fiberPatchKits = 3;
            hc.server.contractsCancelled = 2;
            const std::string v27Save = qaDir.empty() ? "smoke_v27_tmp.json" : (qaDir + "/smoke_v27_tmp.json");
            yit::GameContext loaded27{};
            const bool save27Ok = yit::SaveGameToDisk(hc, v27Save) &&
                                  yit::LoadGameFromDisk(loaded27, v27Save) &&
                                  (std::abs(loaded27.economy.companyDebt - 123.5) < 0.01) &&
                                  (std::abs(loaded27.economy.lateRentFees - 25.0f) < 0.01f) &&
                                  (loaded27.server.clusters[0].damagedCores == 1) &&
                                  (loaded27.server.burntFans == 1) &&
                                  (loaded27.server.spareFuses == 5) &&
                                  (loaded27.server.thermalPasteTubes == 4) &&
                                  (loaded27.server.fiberPatchKits == 3) &&
                                  (loaded27.server.contractsCancelled == 2);
            std::error_code ec27;
            std::filesystem::remove(v27Save, ec27);

            hcDiag = fmt::format("pre:{} fine:{} canc:{} rep:{} part:{} frz:{} rpay:{} cred:{} pwr:{} rent:{} col:{} sav:{}",
                                 prereqsOk ? 1 : 0, liveFineOk ? 1 : 0, cancelOk ? 1 : 0, repairOk ? 1 : 0,
                                 emergPartOk ? 1 : 0, debtFreezeBlocks ? 1 : 0, repayUnlocks ? 1 : 0,
                                 creditLineOk ? 1 : 0, powerBillOk ? 1 : 0, lateRentOk ? 1 : 0,
                                 collapseOk ? 1 : 0, save27Ok ? 1 : 0);
            hardcoreChallengePass = prereqsOk && liveFineOk && cancelOk && repairOk &&
                                    emergPartOk && debtFreezeBlocks && repayUnlocks && creditLineOk &&
                                    powerBillOk && lateRentOk && collapseOk && save27Ok;
        }

        // Verify v2.8 Staged Hardware Availability ("Not Available Yet"), Global Chip Shortages & Calm Story Flow!
        bool techGatesFlowPass = false;
        std::string v28Diag;
        {
            yit::GameContext f = ctx;
            f.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(f);
            yit::InitProgression(f.progression);
            yit::InitCampaign(f.campaign);
            f.economy.dayNumber = 1;
            f.economy.companyMoney = 1200.0;
            f.economy.companyDebt = 0.0;
            f.server.totalRequestsIn = 40.0f;
            f.server.clusters[0].installedCores = 2;
            f.server.activeShortage = yit::SupplyShortageKind::NONE;

            // 1. Day 1 Starter Availability: Fans, HBM, Batch Slots & Clock are NOT AVAILABLE YET!
            std::string r;
            const bool fanLockedD1   = !yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::COOLING_FAN, 0, &r) && (r.rfind("UNAVAILABLE:", 0) == 0);
            const bool hbmLockedD1   = !yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::HBM, 0, &r) && (r.rfind("UNAVAILABLE:", 0) == 0);
            const bool batchLockedD1 = !yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::BATCH_SLOTS, 0, &r) && (r.rfind("UNAVAILABLE:", 0) == 0);
            const bool clkLockedD1   = !yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::CLOCK, 0, &r) && (r.rfind("UNAVAILABLE:", 0) == 0);
            const bool coreOkD1      = yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::CLUSTER_CORE, 0, &r);
            const bool psuOkD1       = yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::PSU, 0, &r);
            const bool day1GatesOk   = fanLockedD1 && hbmLockedD1 && batchLockedD1 && clkLockedD1 && coreOkD1 && psuOkD1;

            // 2. Milestone Unlock: 310 REQ + 3 C1 Cores unlocks Fans, HBM & Batch Slots; Clock unlocks Day 3!
            f.server.totalRequestsIn = 310.0f;
            f.server.clusters[0].installedCores = 3;
            const bool fanUnlocked   = yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::COOLING_FAN, 0, &r);
            const bool hbmUnlocked   = yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::HBM, 0, &r);
            const bool batchUnlocked = yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::BATCH_SLOTS, 0, &r);
            const bool clkStillLock  = !yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::CLOCK, 0, &r);
            f.economy.dayNumber = 3;
            const bool clkUnlockedD3 = yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::CLOCK, 0, &r);
            const bool unlocksOk     = fanUnlocked && hbmUnlocked && batchUnlocked && clkStillLock && clkUnlockedD3;

            // 3. Global Chip Supply Shortage blocks ONLY backordered category, never PSU!
            f.server.activeShortage = yit::SupplyShortageKind::HBM_MEMORY;
            const bool hbmBackordered = !yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::HBM, 0, &r) && (r.rfind("OUT OF STOCK:", 0) == 0);
            const bool psuNeverBlocked = yit::CanOrderHardwareUpgrade(f, yit::PendingUpgradeKind::PSU, 0, &r);
            const bool shortageOk = hbmBackordered && psuNeverBlocked;

            // 4. Calm Story Flow: No tutorial+achievement double-stack, Vex stays off on Day 1, Dilemma delays calmly!
            yit::InitProgression(f.progression);
            f.settings.tutorialChatsEnabled = true;
            yit::NotifySceneEntered(f, yit::SceneId::INTERIOR_DATACENTER, audio);
            const bool noDoubleStack = f.progression.chatActive && f.progression.chatQueue.empty() &&
                                       f.progression.banner.active &&
                                       yit::IsAchievementUnlocked(f.progression, yit::AchievementId::FIRST_BOOT);

            f.economy.dayNumber = 1;
            f.server.totalRequestsIn = 400.0f;
            f.server.hackerBreachActive = false;
            f.server.hackerCooldownTimer = 0.01f;
            yit::UpdateServerSim(f, audio, FIXED_DT);
            const bool vexWaitsForAct2 = !f.server.hackerBreachActive;

            f.economy.dayNumber = 2;
            f.campaign.lastDilemmaDay = 0;
            f.campaign.dilemma.active = false;
            yit::BeginEndOfDaySettlement(f, audio, false);
            yit::StartNextDayFromSummary(f, audio); // Advances to Day 3!
            const bool calmDilemmaDelay = !f.campaign.dilemma.active && (f.campaign.pendingDilemmaDelaySec >= 10.0f);

            // 5. Save Round-Trip for v2.8 Supply Shortage & Notice Mask
            f.server.activeShortage = yit::SupplyShortageKind::COOLING_FANS;
            f.server.tomorrowShortage = yit::SupplyShortageKind::HBM_MEMORY;
            f.server.unlockedHardwareNoticeMask = 0x05u;
            const std::string v28Save = qaDir.empty() ? "smoke_v28_tmp.json" : (qaDir + "/smoke_v28_tmp.json");
            yit::GameContext loaded28{};
            const bool save28Ok = yit::SaveGameToDisk(f, v28Save) &&
                                  yit::LoadGameFromDisk(loaded28, v28Save) &&
                                  (loaded28.server.activeShortage == yit::SupplyShortageKind::COOLING_FANS) &&
                                  (loaded28.server.tomorrowShortage == yit::SupplyShortageKind::HBM_MEMORY) &&
                                  (loaded28.server.unlockedHardwareNoticeMask == 0x05u);
            std::error_code ec28;
            std::filesystem::remove(v28Save, ec28);

            v28Diag = fmt::format("d1:{} unl:{} sht:{} nostk:{} vex2:{} dil:{} sav:{}",
                                  day1GatesOk ? 1 : 0, unlocksOk ? 1 : 0, shortageOk ? 1 : 0,
                                  noDoubleStack ? 1 : 0, vexWaitsForAct2 ? 1 : 0,
                                  calmDilemmaDelay ? 1 : 0, save28Ok ? 1 : 0);
            techGatesFlowPass = day1GatesOk && unlocksOk && shortageOk && noDoubleStack &&
                                vexWaitsForAct2 && calmDilemmaDelay && save28Ok;
        }

        // Verify v2.9 Genshin-Style Side Mission Tracker, Manual Story Cards, 5-Slot Inventory & +10 New SFX!
        bool v29MissionsInvAudioPass = false;
        std::string v29Diag;
        {
            yit::GameContext g = ctx;
            g.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(g);
            yit::InitProgression(g.progression);
            g.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;

            // 1. 5-Slot Inventory Cap, Use, Drop & Portable Air Can
            g.tech.inventory = {};
            const bool add5 = yit::AddItemToInventory(g, yit::InventoryItemKind::ICED_ESPRESSO, audio, true) &&
                              yit::AddItemToInventory(g, yit::InventoryItemKind::BENTO_BOX, audio, true) &&
                              yit::AddItemToInventory(g, yit::InventoryItemKind::CAT_TREATS, audio, true) &&
                              yit::AddItemToInventory(g, yit::InventoryItemKind::PORTABLE_AIR_CAN, audio, true) &&
                              yit::AddItemToInventory(g, yit::InventoryItemKind::TAKEOUT_RAMEN, audio, true) &&
                              (yit::CountInventoryUsedSlots(g) == 5);
            const bool capReject6th = !yit::AddItemToInventory(g, yit::InventoryItemKind::WATER_BOTTLE, audio, true) &&
                                      (yit::CountInventoryUsedSlots(g) == 5);
            g.tech.energy = 40.0f;
            const bool useDrinkOk = yit::UseInventorySlot(g, 0, audio) && (g.tech.energy > 60.0f) &&
                                    (yit::CountInventoryUsedSlots(g) == 4);
            g.server.dustLevel = 0.70f;
            const bool useAirOk = yit::UseInventorySlot(g, 3, audio) && (g.server.dustLevel < 0.35f) &&
                                  (yit::CountInventoryUsedSlots(g) == 3);
            const bool dropOk = yit::DropInventorySlot(g, 1, audio) && (yit::CountInventoryUsedSlots(g) == 2);
            const bool invOk = add5 && capReject6th && useDrinkOk && useAirOk && dropOk;

            // 2. Genshin-Style Side Mission Tracker Steps & Live Alerts
            const auto mv0 = yit::BuildMissionTrackerView(g);
            const bool m1Start = (mv0.missionNum == 1) && (mv0.stepCount == 4) && mv0.steps[0].active && !mv0.steps[0].completed;
            yit::TryUnlockAchievement(g, yit::AchievementId::FIRST_BOOT, audio);
            yit::TryUnlockAchievement(g, yit::AchievementId::PIPELINE_INSPECTOR, audio);
            g.server.deliveredCrates.push_back({yit::PendingUpgradeKind::UPLINK, 0, "Fiber Uplink", 0.0f});
            const auto mv1 = yit::BuildMissionTrackerView(g);
            const bool m1Advance = mv1.steps[0].completed && mv1.steps[1].completed && mv1.steps[2].active &&
                                   (mv1.sideTaskCount >= 1);
            const bool missionOk = m1Start && m1Advance;

            // 3. Manual-Advance Story Card never auto-vanishes while storyWaitForConfirm=true!
            yit::InitProgression(g.progression);
            g.settings.storyWaitForConfirm = true;
            g.settings.tutorialChatsEnabled = true;
            yit::TriggerTutorial(g, yit::TutorialId::ENTER_DATACENTER, audio);
            for (int f = 0; f < 30 * 60; ++f) {
                yit::UpdateProgression(g, audio, FIXED_DT);
            }
            const bool stayedOpen = g.progression.chatActive;
            yit::DismissActiveStoryChat(g.progression);
            const bool dismissedClean = !g.progression.chatActive;
            const bool storyPaceOk = stayedOpen && dismissedClean;

            // 4. All sfx-skill Exported WAV Variant Pools Initialized
            const bool sfxOk = !audio.sfxQuestStep.empty() &&
                               !audio.sfxQuestComplete.empty() &&
                               !audio.sfxBagPickup.empty() &&
                               !audio.sfxSlot.empty() &&
                               !audio.sfxEatCrunch.empty() &&
                               !audio.sfxDrinkSip.empty() &&
                               !audio.sfxCashRegister.empty() &&
                               !audio.sfxError.empty() &&
                               !audio.sfxModalOpen.empty() &&
                               !audio.sfxModalClose.empty() &&
                               !audio.sfxDelivery.empty() &&
                               !audio.sfxSit.empty();

            // 5. Save/Load Round-Trip for 5-Slot Inventory
            const std::string v29Save = qaDir.empty() ? "smoke_v29_tmp.json" : (qaDir + "/smoke_v29_tmp.json");
            yit::GameContext loaded29{};
            const bool save29Ok = yit::SaveGameToDisk(g, v29Save) &&
                                  yit::LoadGameFromDisk(loaded29, v29Save) &&
                                  (yit::CountInventoryUsedSlots(loaded29) == 2) &&
                                  (loaded29.tech.inventory[2].kind == yit::InventoryItemKind::CAT_TREATS) &&
                                  (loaded29.tech.inventory[4].kind == yit::InventoryItemKind::TAKEOUT_RAMEN);
            std::error_code ec29;
            std::filesystem::remove(v29Save, ec29);

            v29Diag = fmt::format("inv:{} mis:{} sty:{} sfx:{} sav:{}",
                                  invOk ? 1 : 0, missionOk ? 1 : 0, storyPaceOk ? 1 : 0,
                                  sfxOk ? 1 : 0, save29Ok ? 1 : 0);
            v29MissionsInvAudioPass = invOk && missionOk && storyPaceOk && sfxOk && save29Ok;
        }

        // Verify v3.0 Workbench Cheat Removal & Indoor Camera Top-Wall HUD-Safe Overscroll!
        bool v30WorkbenchCameraPass = false;
        std::string v30Diag;
        {
            const yit::PendingUpgradeKind allKinds[] = {
                yit::PendingUpgradeKind::UPLINK, yit::PendingUpgradeKind::PSU,
                yit::PendingUpgradeKind::COOLING_FAN, yit::PendingUpgradeKind::ROOM_TIER,
                yit::PendingUpgradeKind::HBM, yit::PendingUpgradeKind::CLOCK,
                yit::PendingUpgradeKind::TOKENIZER, yit::PendingUpgradeKind::BATCH_SLOTS,
                yit::PendingUpgradeKind::CLUSTER_CORE, yit::PendingUpgradeKind::UNLOCK_CLUSTER,
                yit::PendingUpgradeKind::INSTALL_CRATE
            };
            bool workbenchRejectsAllCrates = true;
            for (const auto k : allKinds) {
                if (yit::IsStationValidForOrder(yit::InteractAction::USE_WORKBENCH, k)) {
                    workbenchRejectsAllCrates = false;
                }
            }
            const bool rackAcceptsCoreHbm =
                yit::IsStationValidForOrder(yit::InteractAction::INSPECT_RACK, yit::PendingUpgradeKind::CLUSTER_CORE) &&
                yit::IsStationValidForOrder(yit::InteractAction::INSPECT_RACK, yit::PendingUpgradeKind::HBM) &&
                yit::IsStationValidForOrder(yit::InteractAction::INSPECT_RACK, yit::PendingUpgradeKind::CLOCK);

            // Check indoor camera pans high enough to keep Datacenter top-wall utility row (y=2) below Top-Left HUD (y>=86px)!
            yit::GameContext camCtx = ctx;
            camCtx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            camCtx.targetZoom = yit::TextureStyleSpec::DEFAULT_USER_ZOOM;
            camCtx.smoothZoom = camCtx.targetZoom;
            camCtx.tech.pos = {9.5f * 32.0f, 3.2f * 32.0f};
            camCtx.smoothCamTarget = camCtx.tech.pos;
            for (int f = 0; f < 90; ++f) {
                yit::UpdateCameraAndViewport(camCtx, window, FIXED_DT);
            }
            const sf::Vector2f topWallScr = yit::WorldToScreenExact(camCtx, {9.5f * 32.0f, 1.5f * 32.0f});
            const bool topWallClearOfHud = (topWallScr.y >= 92.0f);

            v30Diag = fmt::format("wbNoCheat:{} rackOk:{} topWallY:{:.0f}",
                                  workbenchRejectsAllCrates ? 1 : 0,
                                  rackAcceptsCoreHbm ? 1 : 0,
                                  topWallScr.y);
            v30WorkbenchCameraPass = workbenchRejectsAllCrates && rackAcceptsCoreHbm && topWallClearOfHud;
        }

        // Verify Coordinate round-trip
        const sf::Vector2f originWorld = {17.5f * 32.0f, 19.0f * 32.0f};
        const sf::Vector2f scr = yit::WorldToScreenExact(ctx, originWorld);
        const sf::Vector2f backWorld = yit::ScreenToWorldExact(ctx, scr);
        const float roundTripErr = yit::math::Distance(backWorld, originWorld);

        const std::string reportPath = qaDir.empty() ? "smoke_report.txt" : (qaDir + "/smoke_report.txt");
        if (FILE* rf = std::fopen(reportPath.c_str(), "w")) {
            std::fprintf(rf, "SMOKE_SCREEN=%dx%d BASE_SCALE=%.2f SMOOTH_ZOOM=%.2f\n",
                         ctx.screenWidth, ctx.screenHeight, ctx.baseDisplayScale, ctx.smoothZoom);
            std::fprintf(rf, "SMOKE_ASSETS_LOADED=%d AUDIT_ERRORS=%zu\n",
                         assets.loaded ? 1 : 0, assets.auditErrors.size());
            for (const auto& e : assets.auditErrors) {
                std::fprintf(rf, "  AUDIT_ERR: %s\n", e.c_str());
            }
            std::fprintf(rf, "SMOKE_BLUEPRINTS_PASS=%d (loaded=%d mapErrors=%zu)\n",
                         blueprintsPass ? 1 : 0, ctx.world.blueprintsLoaded, ctx.world.mapAuditErrors.size());
            for (const auto& me : ctx.world.mapAuditErrors) {
                std::fprintf(rf, "  MAP_AUDIT_ERR: %s\n", me.c_str());
            }
            std::fprintf(rf, "SMOKE_FACING_EAST=%d IDLE_PRESERVE=%d\n", facingEastPass ? 1 : 0, idlePreservePass ? 1 : 0);
            std::fprintf(rf, "SMOKE_ZOOM_CLAMP=min:%d max:%d\n", zoomMinClampPass ? 1 : 0, zoomMaxClampPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_STARTER_RACK=%d (count=%d pcOnly=%d opensSchematic=%d)\n",
                         starterClusterPass ? 1 : 0, starterRacks, rackPcOnlyPass ? 1 : 0,
                         rackOpensSchematicPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_PC_UPGRADES=tok:%d batch:%d\n", tokUpPass ? 1 : 0, batchUpPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_VENDING=deduct:%d brokeReject:%d\n",
                         vendDeductPass ? 1 : 0, vendBrokeReject ? 1 : 0);
            std::fprintf(rf, "SMOKE_CLINIC_PRICING=%d KIOSK_DAILY=%d GEAR_DINER_CAFE=%d\n",
                         clinicTherapyPass ? 1 : 0, kioskBoostPass ? 1 : 0, gearDinerCafePass ? 1 : 0);
            std::fprintf(rf, "SMOKE_TRAFFIC_FLOW=pedsMoved:%d vehFlow:%d hitFair:%d\n",
                         pedsMovedPass ? 1 : 0, trafficFlowingPass ? 1 : 0, trafficHitFairPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_ECONOMY_BALANCED=%d (dcCols=%d dcRows=%d incomeMin=%.2f psuMax=%.2f rent=%.0f)\n",
                         economyBalancePass ? 1 : 0, dcMap.cols, dcMap.rows,
                         ctx.server.incomePerMin, ctx.server.psuMaxKW, ctx.economy.rentDueAmount);
            std::fprintf(rf, "SMOKE_BOSS_HW=boss:%d hw:%d SAVE_ROUNDTRIP=%d\n",
                         bossPass ? 1 : 0, hwPass ? 1 : 0, saveRoundTripPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_V22=titleCam:%d difficulties:%d achTut:%d\n",
                         titleCamStablePass ? 1 : 0, difficultiesPass ? 1 : 0, achievementsTutorialsPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_V23=perfPayNoIdle:%d(%s) hackerBreach:%d minigamesAll4:%d\n",
                         perfPayNoIdlePass ? 1 : 0, v23PerfDiag.c_str(), hackerBreachPass ? 1 : 0, minigamesAll4Pass ? 1 : 0);
            std::fprintf(rf, "SMOKE_V24=shaders:%d sprint:%d weather:%d newMinigames:%d tickets:%d catFntBus:%d critters:%zu\n",
                         shadersLoadedPass ? 1 : 0, sprintStaminaPass ? 1 : 0, weatherDayNightPass ? 1 : 0,
                         minigamesNew3Pass ? 1 : 0, helpdeskTicketPass ? 1 : 0, catFountainBusPass ? 1 : 0,
                         ctx.world.critters.size());
            std::fprintf(rf, "SMOKE_V25_DELIVERY_MINIGAMES=%d\n", deliveryInstallFlowPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_V26_CAMPAIGN_ENGAGEMENT=%d\n", campaignEngagementPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_V27_HARDCORE_CHALLENGE=%d (%s)\n", hardcoreChallengePass ? 1 : 0, hcDiag.c_str());
            std::fprintf(rf, "SMOKE_V28_TECH_GATES_FLOW=%d (%s)\n", techGatesFlowPass ? 1 : 0, v28Diag.c_str());
            std::fprintf(rf, "SMOKE_V29_MISSIONS_INVENTORY_AUDIO=%d (%s)\n", v29MissionsInvAudioPass ? 1 : 0, v29Diag.c_str());
            std::fprintf(rf, "SMOKE_V30_MAKEOVER_CAMERA_WORKBENCH=%d (%s)\n", v30WorkbenchCameraPass ? 1 : 0, v30Diag.c_str());
            std::fprintf(rf, "SMOKE_WORLD_COUNTS=buildings:%zu vehicles:%zu pedestrians:%zu doors:%zu\n",
                         ctx.world.buildings.size(), ctx.world.vehicles.size(),
                         ctx.world.pedestrians.size(), ctx.world.doors.size());
            std::fprintf(rf, "SMOKE_ROUNDTRIP_ERR=%.5f OUT_TOK_S=%.2f CORP=%.2f PERS=%.2f\n",
                         roundTripErr, ctx.server.outputTokPerSec,
                         ctx.economy.companyMoney, ctx.economy.personalMoney);
            std::fclose(rf);
        }

        if (!qaDir.empty()) {
            ctx.ui.toastTimer = 0.0f;
            ctx.ui.toastText.clear();
            sf::RenderTexture rt({static_cast<unsigned int>(ctx.screenWidth),
                                  static_cast<unsigned int>(ctx.screenHeight)});
            auto saveRt = [&](const char* name) {
                rt.display();
                const sf::Image shot = rt.getTexture().copyToImage();
                (void)shot.saveToFile(fmt::format("{}/{}", qaDir, name));
            };
            auto capture = [&](const char* name) {
                yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
                yit::RenderWorldScene(rt, ctx, assets);
                yit::UpdateAndRenderUI(rt, window, ctx, assets, audio, FIXED_DT);
                saveRt(name);
            };

            // 0A. Start / Title Menu Page (with live City Diorama + Logo + Continue Strip preview)
            ctx.saveSummary = {true, 1, "Riley", "NEXUS LABS", yit::DifficultyLevel::MID, 1, "Leo", 3, 640.0, 225.0};
            ctx.appScreen = yit::AppScreen::TITLE_MENU;
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            yit::UpdateAndRenderTitleMenu(rt, window, ctx, assets, audio, 0.4f);
            saveRt("qa_00a_title_menu.png");

            // 0B. Character Select & Registration Screen (Tab 1 Technician + Tab 2 Spouse Type & Custom Name!)
            ctx.profile = {1, "Riley", "NEXUS LABS", yit::DifficultyLevel::MID, 1, "Leo"};
            ctx.ui.charSelectTab = 0;
            ctx.appScreen = yit::AppScreen::CHAR_SELECT;
            ctx.ui.modalAnimTimer = 1.0f;
            ctx.ui.tabAnimTimer = 1.0f;
            yit::UpdateAndRenderCharSelect(rt, ctx, assets, audio, 0.5f);
            saveRt("qa_00b_char_select.png");

            ctx.ui.charSelectTab = 1;
            ctx.profile.spouseId = 2;
            ctx.profile.spouseName = "Luna";
            ctx.ui.tabAnimTimer = 1.0f;
            yit::UpdateAndRenderCharSelect(rt, ctx, assets, audio, 0.5f);
            saveRt("qa_00b2_spouse_select.png");

            // 0C. Intro Story Cutscene — Beat 0 (Apartment Flashback w/ Selected Custom Spouse + Portrait Dialogue)
            yit::InitIntroStory(ctx);
            ctx.appScreen = yit::AppScreen::INTRO_STORY;
            ctx.intro.beatIdx = 0;
            ctx.intro.lineIdx = 0;
            ctx.intro.beatTimer = 1.5f;
            ctx.intro.lineTimer = 1.5f;
            ctx.intro.dialoguePop01 = 1.0f;
            ctx.intro.bubblePop01 = 1.0f;
            ctx.intro.typewriterChars = 200.0f;
            yit::UpdateAndRenderIntroStory(rt, ctx, assets, audio, FIXED_DT);
            saveRt("qa_00c_intro_flashback.png");

            // 0D. Intro Story Cutscene — Beat 3 (Golden Comic-Ray Spotlight Finale w/ Hero + Custom Spouse!)
            ctx.intro.beatIdx = 3;
            ctx.intro.lineIdx = 0;
            ctx.intro.beatTimer = 1.5f;
            ctx.intro.lineTimer = 1.5f;
            ctx.intro.dialoguePop01 = 1.0f;
            ctx.intro.bubblePop01 = 1.0f;
            ctx.intro.spotlightTimer = 0.8f;
            ctx.intro.typewriterChars = 250.0f;
            ctx.intro.fanfarePlayed = true;
            yit::UpdateAndRenderIntroStory(rt, ctx, assets, audio, FIXED_DT);
            saveRt("qa_00d_intro_spotlight.png");

            // Restore Playing baseline for world QA shots (using default Alex variant 0 + Maya spouse 0)
            ctx.profile = {0, "Alex", "NEXUS LABS", yit::DifficultyLevel::MID, 0, "Maya"};
            yit::InitProgression(ctx.progression);
            ctx.appScreen = yit::AppScreen::PLAYING;
            ctx.targetZoom = yit::TextureStyleSpec::DEFAULT_USER_ZOOM;
            ctx.smoothZoom = ctx.targetZoom;

            // 1. Brand-new Willowbrook Canal Village — NW Tech Courtyard, Delivery Bay & Courier Van!
            ctx.world.textPopups.clear();
            ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            ctx.world.timeOfDay01 = 0.42f; // Bright sunlit morning
            ctx.world.weather = yit::WorldState::WeatherKind::CLEAR;
            ctx.world.weatherRainBlend = 0.0f;
            ctx.world.weatherHeatBlend = 0.0f;
            ctx.world.courierActive = true;
            ctx.world.courierPhase = 2;
            ctx.world.courierPos = {11.8f * 32.0f, 23.15f * 32.0f};
            ctx.world.courierDir = yit::FacingDir::EAST;
            ctx.tech.pos = {17.5f * 32.0f, 19.8f * 32.0f};
            ctx.tech.facing = yit::FacingDir::SOUTH;
            ctx.smoothCamTarget = {18.5f * 32.0f, 19.0f * 32.0f};
            ctx.ui.notifications.clear();
            yit::PushNotification(ctx, "Delivery Arrived!", "C1 Compute Core waiting on Drop Mat [E]",
                                  yit::TextureStyleSpec::SCHEM_GREEN, 1, 5.0f);
            ctx.tech.hunger = 18.0f; // Trigger diegetic HUNGRY overhead warning pill!
            capture("qa_v4_01_village_tech_delivery.png");
            ctx.tech.hunger = 88.0f;
            ctx.ui.notifications.clear();
            ctx.world.courierActive = false;

            // 2. Willowbrook Canal, Twin Footbridges, Koi Lagoon, Fountain Square & Market!
            ctx.tech.pos = {46.5f * 32.0f, 40.0f * 32.0f};
            ctx.tech.facing = yit::FacingDir::EAST;
            ctx.smoothCamTarget = {45.5f * 32.0f, 38.5f * 32.0f};
            ctx.targetZoom = 1.45f;
            ctx.smoothZoom = 1.45f;
            ctx.settings.tutorialSpotlightsEnabled = false;
            capture("qa_v4_02_village_canal_square.png");
            ctx.targetZoom = yit::TextureStyleSpec::DEFAULT_USER_ZOOM;
            ctx.smoothZoom = ctx.targetZoom;

            // 3. Hospital Waiting Chair Front-Facing Sit Pose (verifies fixed chair orientation + new seated pose!)
            ctx.world.activeScene = yit::SceneId::INTERIOR_CLINIC;
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            for (const auto& p : ctx.world.props) {
                if (p.scene == yit::SceneId::INTERIOR_CLINIC && p.kind == yit::PropKind::WAITING_CHAIRS) {
                    ctx.tech.pos = {p.visualRect.position.x + 20.0f, p.visualRect.position.y + 52.0f};
                    yit::TriggerInteraction(ctx, audio);
                    ctx.smoothCamTarget = {p.visualRect.position.x + 32.0f, p.visualRect.position.y + 24.0f};
                    break;
                }
            }
            capture("qa_v4_03_hospital_chair_sit.png");
            yit::StandUpFromSeat(ctx, nullptr);
            ctx.ui.notifications.clear();

            // 4. Vending Machine with bespoke cozy 48x48 illustrated food sprites!
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.tech.pos = {16.0f * 32.0f, 11.0f * 32.0f};
            ctx.smoothCamTarget = ctx.tech.pos;
            ctx.ui.activeModal = yit::ActiveModal::VENDING_MACHINE;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_v4_04_vending_cozy_food.png");

            // 5. Interactive Town Map Modal [M]
            ctx.ui.mapPinActive = true;
            ctx.ui.mapPinWorldPos = {61.5f * 32.0f, 15.5f * 32.0f};
            ctx.ui.mapPinLabel = "Family Home";
            ctx.ui.activeModal = yit::ActiveModal::TOWN_MAP;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_v4_05_town_map.png");
            ctx.ui.mapPinActive = false;

            // 6. Scrollable Family Phone Modal [P]
            for (int mi = 0; mi < 6; ++mi) {
                ctx.economy.messages.push_back({"Maya", fmt::format("Message #{}: Hope the server fans stay cool today!", mi + 1), true});
            }
            ctx.ui.activeModal = yit::ActiveModal::FAMILY_PHONE;
            ctx.ui.modalAnimTimer = 1.0f;
            ctx.ui.phoneScrollY = 60.0f;
            capture("qa_v4_06_family_phone_scroll.png");

            // 7. Upgraded Gear Cards + Rebindable Control Settings + Pause Menu
            ctx.tech.gear.runningShoesLv = 1;
            ctx.tech.gear.ancHeadphones = true;
            ctx.ui.activeModal = yit::ActiveModal::GEAR_INVENTORY;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_v4_07_gear_cards.png");

            ctx.ui.activeModal = yit::ActiveModal::CONTROL_SETTINGS;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_v4_08_control_settings.png");

            ctx.ui.activeModal = yit::ActiveModal::PAUSE_MENU;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_v4_09_pause_menu.png");

            // 8. Pure Server Rack Schematic (zero Admin PC shortcuts!)
            ctx.ui.activeModal = yit::ActiveModal::SERVER_SCHEMATIC;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_v4_10_rack_gui_clean.png");

            // 9. Coach Mark Spotlight Tutorial over Datacenter Entrance!
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            ctx.settings.tutorialSpotlightsEnabled = true;
            ctx.ui.dismissedSpotlightsMask = 0u;
            yit::InitProgression(ctx.progression);
            ctx.tech.pos = {17.5f * 32.0f, 21.5f * 32.0f};
            ctx.smoothCamTarget = {17.5f * 32.0f, 19.0f * 32.0f};
            capture("qa_v4_11_spotlight_tutorial.png");
            ctx.settings.tutorialSpotlightsEnabled = false;

            // Legacy core overview captures updated for Willowbrook 82x56
            ctx.tech.pos = {17.5f * 32.0f, 19.5f * 32.0f};
            ctx.tech.facing = yit::FacingDir::EAST;
            ctx.smoothCamTarget = {18.0f * 32.0f, 18.5f * 32.0f};
            capture("qa_01_exterior_datacenter_park.png");

            ctx.tech.pos = {60.0f * 32.0f, 43.0f * 32.0f};
            ctx.tech.facing = yit::FacingDir::WEST;
            ctx.smoothCamTarget = {60.0f * 32.0f, 41.0f * 32.0f};
            capture("qa_02_exterior_intersection_clinic.png");

            ctx.tech.pos = {61.5f * 32.0f, 17.5f * 32.0f};
            ctx.tech.facing = yit::FacingDir::SOUTH;
            ctx.smoothCamTarget = {63.5f * 32.0f, 15.5f * 32.0f};
            capture("qa_03_exterior_residential_yards.png");

            ctx.tech.pos = {22.0f * 32.0f, 42.5f * 32.0f};
            ctx.tech.facing = yit::FacingDir::SOUTH;
            ctx.smoothCamTarget = {22.5f * 32.0f, 40.5f * 32.0f};
            capture("qa_03b_exterior_market_cafe.png");

            // 4. Expanded 32x22 AI Datacenter Overview
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.targetZoom = 1.40f;
            ctx.smoothZoom = 1.40f;
            ctx.tech.pos = {18.5f * 32.0f, 11.5f * 32.0f};
            ctx.tech.facing = yit::FacingDir::EAST;
            ctx.smoothCamTarget = {16.0f * 32.0f, 11.0f * 32.0f};
            capture("qa_04_datacenter_expanded_32x22.png");
            ctx.targetZoom = yit::TextureStyleSpec::DEFAULT_USER_ZOOM;
            ctx.smoothZoom = ctx.targetZoom;

            // 5. Full Visual 7-Stage AI Server Circuit Schematic Modal
            ctx.tech.pos = {6.0f * 32.0f, 7.5f * 32.0f};
            ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
            ctx.ui.activeModal = yit::ActiveModal::SERVER_SCHEMATIC;
            capture("qa_05_server_schematic.png");

            // 6. ByteMart Tab 3: Personal Gear
            ctx.world.activeScene = yit::SceneId::INTERIOR_RETAIL_DINER;
            ctx.tech.pos = {4.0f * 32.0f, 6.0f * 32.0f};
            ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
            ctx.ui.marketTab = 2;
            ctx.ui.activeModal = yit::ActiveModal::RETAIL_DINER_SHOP;
            capture("qa_06_bytemart_personal_gear.png");

            // 7. Dedicated ByteBite 24h Diner Menu Modal
            ctx.ui.activeModal = yit::ActiveModal::DINER_MENU;
            capture("qa_07_diner_menu_modal.png");

            // 8. Dedicated Espresso & Pastry Counter Modal
            ctx.ui.activeModal = yit::ActiveModal::ESPRESSO_CAFE;
            capture("qa_08_espresso_cafe_modal.png");

            // 9. Urgent Care Clinic Modal
            ctx.world.activeScene = yit::SceneId::INTERIOR_CLINIC;
            ctx.tech.pos = {8.0f * 32.0f, 6.0f * 32.0f};
            ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
            ctx.ui.activeModal = yit::ActiveModal::CLINIC_DIALOG;
            capture("qa_09_clinic_modal.png");

            // 10. Urgent Care Vitals Diagnostic Kiosk Modal
            ctx.ui.activeModal = yit::ActiveModal::CLINIC_KIOSK;
            capture("qa_10_clinic_kiosk_modal.png");

            // 11. Cozy Family Home + Maya + Floating Heart & Sparkle Particles + Portrait Dialogue
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            ctx.world.activeScene = yit::SceneId::INTERIOR_HOME;
            ctx.tech.pos = {5.5f * 32.0f, 8.2f * 32.0f};
            ctx.tech.facing = yit::FacingDir::EAST;
            ctx.smoothCamTarget = {6.0f * 32.0f, 7.2f * 32.0f};
            ctx.ui.dialogueSpeaker = "Maya";
            ctx.ui.dialogueText = "Welcome home, Alex! Dinner's warm whenever you need a breather.";
            ctx.ui.dialoguePortraitId = 11;
            ctx.ui.dialoguePortraitExpr = 1;
            ctx.ui.dialogueTimer = 3.0f;
            yit::SpawnFloatingParticles(ctx.world, yit::SceneId::INTERIOR_HOME,
                                        {6.2f * 32.0f, 7.0f * 32.0f}, yit::WorldState::ParticleKind::HEART, 4);
            yit::SpawnFloatingParticles(ctx.world, yit::SceneId::INTERIOR_HOME,
                                        {6.2f * 32.0f, 7.4f * 32.0f}, yit::WorldState::ParticleKind::SPARKLE, 4);
            capture("qa_11_home_family_sparkles.png");
            ctx.world.particles.clear();

            // 12. Trophies & Milestones Modal (Sample Unlocked + Locked Cards)
            ctx.ui.dialogueTimer = 0.0f;
            ctx.ui.dialogueText.clear();
            yit::InitProgression(ctx.progression);
            ctx.progression.unlockedAchievementsMask = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 4) | (1u << 9);
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.tech.pos = {16.0f * 32.0f, 11.0f * 32.0f};
            ctx.smoothCamTarget = {16.0f * 32.0f, 11.0f * 32.0f};
            ctx.ui.activeModal = yit::ActiveModal::ACHIEVEMENTS;
            capture("qa_12_achievements_modal.png");

            // 13. Contextual Elevated Tutorial Story Chat Coach over Admin PC (with Tune/Fast Upgrade Buttons)
            yit::InitProgression(ctx.progression);
            ctx.settings.tutorialChatsEnabled = true;
            ctx.ui.activeModal = yit::ActiveModal::ADMIN_DESK;
            yit::TriggerTutorial(ctx, yit::TutorialId::OPEN_ADMIN_PC, audio);
            ctx.progression.banner = {true, "First Boot", "+$25 Corp", 4.0f, 4.8f};
            capture("qa_13_tutorial_story_chat.png");
            yit::InitProgression(ctx.progression);

            // 14. 100% Textured Minigame 1: Radiator Dust Blowout
            ctx.server.dustLevel = 0.65f;
            yit::StartFanCleanMinigame(ctx, audio);
            ctx.minigame.fanSpinDeg = 32.0f;
            capture("qa_14_mg_fan_clean.png");
            yit::CancelActiveMinigame(ctx);

            // 15. 100% Textured Minigame 2: PCB Circuit & Lever Calibration
            yit::StartCircuitFixMinigame(ctx, false, audio);
            capture("qa_15_mg_circuit_pcb.png");
            yit::CancelActiveMinigame(ctx);

            // 16. 100% Textured Minigame 3: Silicon Socket & Oscilloscope Clock Tuning (Delivered Part Install)
            ctx.economy.companyMoney = 600.0;
            ctx.tech.heldItem = yit::HeldItemKind::HARDWARE_CRATE;
            ctx.tech.carriedOrder = {yit::PendingUpgradeKind::CLUSTER_CORE, 0, "C1 Compute Core", 0.0f};
            yit::StartInstallMinigameForOrder(ctx, ctx.tech.carriedOrder, audio);
            ctx.minigame.latchesLocked = {true, true, true, true};
            ctx.minigame.tuneStage = 1;
            ctx.minigame.subtitle = "Step 2: Lock needle in GOLD center band for S-Rank Overclock!";
            ctx.minigame.oscPos = 0.50f;
            capture("qa_16_mg_upgrade_tune.png");
            yit::CancelActiveMinigame(ctx);
            ctx.tech.heldItem = yit::HeldItemKind::NONE;
            ctx.tech.carriedOrder = yit::HardwareOrder{};

            // 17. 100% Textured Minigame 4: Counter-Hack Firewall Defense vs Zero-Day Vex
            ctx.server.hackerBreachActive = true;
            yit::StartCounterHackMinigame(ctx, audio);
            ctx.minigame.cyberGrid[2] = {2, 1, 2.4f, 3.3f};
            ctx.minigame.cyberGrid[5] = {1, 1, 2.5f, 3.0f};
            ctx.minigame.cyberGrid[7] = {2, 1, 1.9f, 3.3f};
            ctx.minigame.cyberGrid[9] = {3, 1, 0.4f, 0.42f};
            capture("qa_17_mg_counter_hack.png");
            yit::CancelActiveMinigame(ctx);
            ctx.server.hackerBreachActive = false;

            // 18. HD-2D Nighttime GLSL Multi-Light Shader: SE Grand Fountain, Streetlamps & Headlights!
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            ctx.world.timeOfDay01 = 0.92f; // Deep starlit night!
            ctx.world.weather = yit::WorldState::WeatherKind::CLEAR;
            ctx.world.weatherRainBlend = 0.0f;
            ctx.tech.pos = {56.5f * 32.0f, 48.5f * 32.0f};
            ctx.tech.stamina = 62.0f; // Showcase diegetic foot Stamina pill too!
            ctx.smoothCamTarget = {58.0f * 32.0f, 47.0f * 32.0f};
            capture("qa_18_night_hd2d_shader.png");

            // 19. Rainstorm Shader + Pedestrian Umbrellas + Falling Rain Streaks (SW Market & Cafe Square)
            ctx.world.timeOfDay01 = 0.62f;
            ctx.world.weather = yit::WorldState::WeatherKind::RAIN;
            ctx.world.weatherRainBlend = 1.0f;
            ctx.tech.pos = {26.0f * 32.0f, 46.2f * 32.0f};
            ctx.tech.stamina = 100.0f;
            ctx.smoothCamTarget = {26.0f * 32.0f, 45.0f * 32.0f};
            capture("qa_19_rainstorm_umbrellas.png");

            // 20. Datacenter Breakroom: Bit the Server Cat + Hearts + Sprint Stamina Pill!
            ctx.world.weather = yit::WorldState::WeatherKind::CLEAR;
            ctx.world.weatherRainBlend = 0.0f;
            ctx.world.timeOfDay01 = 0.42f;
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.tech.pos = {24.2f * 32.0f, 16.2f * 32.0f};
            ctx.tech.facing = yit::FacingDir::EAST;
            ctx.tech.stamina = 54.0f;
            ctx.world.catHappyTimer = 3.0f;
            yit::SpawnFloatingParticles(ctx.world, yit::SceneId::INTERIOR_DATACENTER,
                                        {25.5f * 32.0f, 15.2f * 32.0f}, yit::WorldState::ParticleKind::HEART, 4);
            yit::SpawnFloatingTextPopup(ctx.world, yit::SceneId::INTERIOR_DATACENTER,
                                        {25.5f * 32.0f, 14.5f * 32.0f}, "PURR! +10 MOOD", yit::TextureStyleSpec::SCHEM_GREEN);
            ctx.smoothCamTarget = {24.5f * 32.0f, 15.8f * 32.0f};
            capture("qa_20_datacenter_bit_cat_sprint.png");
            ctx.world.particles.clear();
            ctx.world.textPopups.clear();

            // 21. 100% Textured Minigame 5: GPU Thermal Paste & Copper Vapor-Chamber Coldplate
            yit::StartThermalPasteMinigame(ctx, 0, audio);
            ctx.minigame.pasteSpots = {0.92f, 0.88f, 0.85f, 0.40f, 0.0f};
            capture("qa_21_mg_thermal_paste.png");
            yit::CancelActiveMinigame(ctx);

            // 22. 100% Textured Minigame 6: 1U Switch Patch Bay Cable Detangler (GLM Catenary Curves)
            yit::StartCableRoutingMinigame(ctx, false, audio);
            ctx.minigame.cableLinked = {true, true, true, false, false, false};
            capture("qa_22_mg_cable_routing.png");
            yit::CancelActiveMinigame(ctx);

            // 23. 100% Textured Minigame 7: Home Stove Wok Stir-Fry & Heat Barometer
            ctx.world.activeScene = yit::SceneId::INTERIOR_HOME;
            ctx.economy.groceriesStock = 2;
            yit::StartCookBrewMinigame(ctx, false, audio);
            ctx.minigame.cookGauge = 0.56f;
            ctx.minigame.cookProgress = 0.62f;
            capture("qa_23_mg_cook_brew.png");
            yit::CancelActiveMinigame(ctx);

            // 24. v2.5 Delivered Hardware Crates on Drop Mat + Carrying Beacon Highlight inside Datacenter!
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            ctx.server.dustLevel = 0.0f;
            ctx.server.currentTempC = 45.0f;
            ctx.server.breakerTripped = false;
            ctx.server.fiberLoose = false;
            ctx.server.hackerBreachActive = false;
            ctx.server.deliveredCrates.clear();
            ctx.server.deliveredCrates.push_back({yit::PendingUpgradeKind::UPLINK, 0, "Fiber Uplink Trunk", 0.0f});
            ctx.server.deliveredCrates.push_back({yit::PendingUpgradeKind::PSU, 0, "PSU Power Rail", 0.0f});
            ctx.server.pendingDeliveryCrates = 2;
            ctx.tech.heldItem = yit::HeldItemKind::HARDWARE_CRATE;
            ctx.tech.carriedOrder = {yit::PendingUpgradeKind::CLUSTER_CORE, 0, "C1 Compute Core", 0.0f};
            ctx.tech.pos = {5.8f * 32.0f, 6.8f * 32.0f};
            ctx.tech.facing = yit::FacingDir::WEST;
            const float prevZoom = ctx.smoothZoom;
            ctx.targetZoom = 1.65f;
            ctx.smoothZoom = 1.65f;
            ctx.smoothCamTarget = {7.0f * 32.0f, 11.0f * 32.0f};
            capture("qa_24_delivery_crate_beacon.png");
            ctx.targetZoom = prevZoom;
            ctx.smoothZoom = prevZoom;
            ctx.server.deliveredCrates.clear();
            ctx.server.pendingDeliveryCrates = 0;
            ctx.tech.heldItem = yit::HeldItemKind::NONE;
            ctx.tech.carriedOrder = yit::HardwareOrder{};

            // 25. v2.6 End-of-Day Settlement Ledger + Maya Evening Reaction + Tomorrow Forecast!
            yit::InitCampaign(ctx.campaign);
            yit::AddNpcBondXp(ctx, yit::NpcBondId::MAYA, 165, audio, true);
            yit::AddNpcBondXp(ctx, yit::NpcBondId::MR_HALE, 95, audio, true);
            yit::AddNpcBondXp(ctx, yit::NpcBondId::BIT_CAT, 290, audio, true);
            ctx.economy.homeUpgradeTier = 2;
            yit::RebuildHomeTier(ctx.world, 2);
            ctx.campaign.today.tokensProcessed = 14820.0;
            ctx.campaign.today.peakTokPerSec = 142.0f;
            ctx.campaign.today.sRanksEarned = 3;
            ctx.campaign.today.crisesSolved = 2;
            ctx.campaign.today.cookedWithMaya = true;
            ctx.campaign.today.slaGoodSamples = 95;
            ctx.campaign.today.slaTotalSamples = 100;
            ctx.world.activeScene = yit::SceneId::INTERIOR_HOME;
            ctx.tech.pos = {5.5f * 32.0f, 8.2f * 32.0f};
            ctx.smoothCamTarget = {6.0f * 32.0f, 7.2f * 32.0f};
            yit::BeginEndOfDaySettlement(ctx, audio, false);
            capture("qa_25_day_summary_ledger.png");

            // 26. v2.6 Campaign Roadmap & Dream Home ([J] Tab 0)
            ctx.progression.contractsCompleted = 1;
            ctx.progression.rentsPaidOnTime = 1;
            ctx.progression.maxThroughputTok = 82.0f;
            ctx.campaign.reputationStars = 3;
            yit::PrepareModDraft(ctx);
            ctx.ui.roadmapTab = 0;
            ctx.ui.activeModal = yit::ActiveModal::CHAPTER_ROADMAP;
            capture("qa_26_campaign_roadmap.png");

            // 27. v2.6 Town Heart Bonds ([J] Tab 2)
            ctx.ui.roadmapTab = 2;
            capture("qa_27_town_heart_bonds.png");

            // 28. v2.6 1-of-3 Architecture Mod Card Draft!
            yit::OpenModDraftModal(ctx, audio);
            capture("qa_28_mod_draft_cards.png");

            // 29. v2.6 Moral & Family Dilemma Modal!
            ctx.campaign.dilemma.active = false;
            yit::TriggerDilemma(ctx, 0, audio);
            capture("qa_29_moral_dilemma.png");

            // 30. v2.6 Grand Finale Sunburst & Personalized Epilogue!
            ctx.campaign.chapter = 5;
            ctx.campaign.mortgagePaidOff = true;
            ctx.campaign.epilogueFlagsMask = 0x07u;
            ctx.campaign.goldSlaContracts = 4;
            ctx.server.hackerAttacksDefended = 3;
            ctx.campaign.surge = yit::TrafficSurgeState{};
            ctx.campaign.surge.active = true;
            ctx.campaign.surge.isChapterClimax = true;
            ctx.campaign.surge.chapterTarget = 5;
            ctx.campaign.surge.reqTarget = 10.0f;
            ctx.campaign.surge.reqProgress = 20.0f;
            ctx.campaign.surge.timeLeft = 10.0f;
            yit::UpdateTrafficSurge(ctx, audio, FIXED_DT);
            capture("qa_30_grand_finale_epilogue.png");
            ctx.ui.activeModal = yit::ActiveModal::NONE;

            // 31. v2.7 Volt & Fin Spare Parts Survival Shop (Low Fuse Warning + 3-Pack Cards)
            ctx.campaign.chapter = 1;
            ctx.world.activeScene = yit::SceneId::INTERIOR_HARDWARE_SHOP;
            ctx.tech.pos = {6.0f * 32.0f, 6.0f * 32.0f};
            ctx.smoothCamTarget = {6.0f * 32.0f, 6.0f * 32.0f};
            ctx.server.spareFuses = 0;
            ctx.server.thermalPasteTubes = 2;
            ctx.server.fiberPatchKits = 1;
            ctx.economy.companyMoney = 42.0;
            ctx.economy.companyDebt = 85.0;
            ctx.ui.activeModal = yit::ActiveModal::HARDWARE_SHOP;
            capture("qa_31_volt_fin_spare_parts.png");

            // 32. v2.7 Admin PC Tab 1: Strict Upgrade Prerequisites & Damaged Core Flag
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.tech.pos = {16.0f * 32.0f, 11.0f * 32.0f};
            ctx.smoothCamTarget = {16.0f * 32.0f, 11.0f * 32.0f};
            ctx.world.datacenterRoomTier = 1;
            ctx.server.psuLevel = 1;
            ctx.server.coolingFansInstalled = 2;
            ctx.server.clusters[0].installedCores = 2;
            ctx.server.clusters[0].damagedCores = 1;
            ctx.server.clusters[0].clockLevel = 2;
            ctx.server.clusters[1].unlocked = false;
            ctx.server.selectedClusterIdx = 1;
            ctx.ui.pcTab = 0;
            ctx.ui.activeModal = yit::ActiveModal::ADMIN_DESK;
            capture("qa_32_admin_locked_prereqs.png");

            // 33. v2.7 Admin PC Tab 2 & 3: Locked Contract Ladder + Overdraft Debt & Power Bill Ledger
            ctx.progression.contractsCompleted = 0;
            ctx.server.currentJobIndex = 0;
            ctx.ui.pcTab = 1;
            capture("qa_33_admin_locked_contracts.png");

            ctx.server.estShiftPowerBill = 24.0f;
            ctx.server.totalFinesToday = 42.0;
            ctx.economy.companyDebt = 185.0;
            ctx.economy.rentOverdue = true;
            ctx.economy.rentDueAmount = 105.0f;
            ctx.ui.pcTab = 2;
            capture("qa_34_admin_debt_power_finance.png");

            // 35. v2.7 Precision Workbench: Crimson Silicon Burnout Damage Repair Banner!
            ctx.server.clusters[0].damagedCores = 1;
            ctx.server.thermalPasteTubes = 2;
            ctx.economy.companyMoney = 120.0;
            ctx.ui.activeModal = yit::ActiveModal::WORKBENCH_HUB;
            capture("qa_35_workbench_burnout_repair.png");

            // 36. v2.8 Admin PC Day 1 Startup Catalog (Fans, HBM, Batch & Clock clearly NOT AVAILABLE YET!)
            ctx.economy.dayNumber = 1;
            ctx.economy.companyMoney = 420.0;
            ctx.economy.companyDebt = 0.0;
            ctx.server.totalRequestsIn = 45.0f;
            ctx.server.clusters[0].installedCores = 2;
            ctx.server.clusters[0].damagedCores = 0;
            ctx.server.clusters[0].clockLevel = 1;
            ctx.server.selectedClusterIdx = 0;
            ctx.server.activeShortage = yit::SupplyShortageKind::NONE;
            ctx.ui.pcTab = 0;
            ctx.ui.activeModal = yit::ActiveModal::ADMIN_DESK;
            capture("qa_36_admin_day1_unavailable_tech.png");

            // 37. v2.8 Admin PC Day 3 Global Chip Shortage (HBM Memory OUT OF STOCK / Backordered!)
            ctx.economy.dayNumber = 3;
            ctx.server.totalRequestsIn = 900.0f;
            ctx.server.clusters[0].installedCores = 4;
            ctx.server.activeShortage = yit::SupplyShortageKind::HBM_MEMORY;
            ctx.ui.pcTab = 0;
            ctx.ui.activeModal = yit::ActiveModal::ADMIN_DESK;
            capture("qa_37_admin_day3_chip_shortage.png");
            ctx.server.activeShortage = yit::SupplyShortageKind::NONE;

            // 38. v2.9 Live Datacenter: Genshin-Style Mid-Left Side Mission Tracker + Bottom-Left 5-Slot Inventory Hotbar!
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            ctx.ui.missionTrackerExpanded = true;
            ctx.economy.dayNumber = 1;
            ctx.campaign.chapter = 1;
            yit::InitProgression(ctx.progression);
            ctx.progression.unlockedAchievementsMask = (1u << static_cast<uint32_t>(yit::AchievementId::FIRST_BOOT)) |
                                                       (1u << static_cast<uint32_t>(yit::AchievementId::PIPELINE_INSPECTOR));
            ctx.progression.upgradesBought = 0;
            ctx.progression.maintenanceDone = 0;
            ctx.server.deliveredCrates.clear();
            ctx.server.deliveredCrates.push_back({yit::PendingUpgradeKind::CLUSTER_CORE, 0, "C1 Compute Core", 0.0f});
            ctx.server.pendingDeliveryCrates = 1;
            ctx.tech.inventory = {{
                {yit::InventoryItemKind::ICED_ESPRESSO, 1},
                {yit::InventoryItemKind::BENTO_BOX, 1},
                {yit::InventoryItemKind::CAT_TREATS, 1},
                {yit::InventoryItemKind::PORTABLE_AIR_CAN, 1},
                {yit::InventoryItemKind::TAKEOUT_RAMEN, 1}
            }};
            ctx.tech.selectedInvSlot = 0;
            ctx.input.mouseScreenPos = {60.0f, static_cast<float>(ctx.screenHeight) - 56.0f}; // Hover Slot 1 Hearth tooltip!
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.tech.pos = {15.5f * 32.0f, 11.0f * 32.0f};
            ctx.smoothCamTarget = {15.5f * 32.0f, 11.0f * 32.0f};
            capture("qa_38_side_mission_tracker_and_hotbar.png");
            ctx.input.mouseScreenPos = {0.0f, 0.0f};
            ctx.server.deliveredCrates.clear();
            ctx.server.pendingDeliveryCrates = 0;

            // 39. v2.9 Enlarged Manual-Advance Story Dialogue Card (1040x186px, 128px Bust, Calm Paused Dim)
            ctx.settings.tutorialChatsEnabled = true;
            ctx.settings.storyWaitForConfirm = true;
            yit::InitProgression(ctx.progression);
            yit::TriggerTutorial(ctx, yit::TutorialId::ENTER_DATACENTER, audio);
            ctx.progression.storyTypewriterChars = 500.0f;
            capture("qa_39_enlarged_story_card.png");
            yit::InitProgression(ctx.progression);

            // 40. v2.9 ByteMart Family Care Tab with Backpack Counter (5/5) & Salmon Cat Treats!
            ctx.world.activeScene = yit::SceneId::INTERIOR_RETAIL_DINER;
            ctx.tech.pos = {4.0f * 32.0f, 6.0f * 32.0f};
            ctx.smoothCamTarget = {4.0f * 32.0f, 6.0f * 32.0f};
            ctx.tech.inventory[4] = {}; // 4/5 slots used -> Cat Treats buyable!
            ctx.ui.marketTab = 1;
            ctx.ui.activeModal = yit::ActiveModal::RETAIL_DINER_SHOP;
            capture("qa_40_bytemart_bag_purchase.png");
            ctx.ui.activeModal = yit::ActiveModal::NONE;

            // 41. v3.0 Cozy Hearth Top-Middle Climax/Surge Event Banner + Toast Ribbon + Sleek Datacenter Cables!
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.targetZoom = yit::TextureStyleSpec::DEFAULT_USER_ZOOM;
            ctx.smoothZoom = ctx.targetZoom;
            ctx.tech.pos = {9.5f * 32.0f, 5.2f * 32.0f};
            ctx.tech.facing = yit::FacingDir::NORTH;
            ctx.smoothCamTarget = {9.5f * 32.0f, 4.5f * 32.0f};
            ctx.campaign.surge = {};
            ctx.campaign.surge.active = true;
            ctx.campaign.surge.isChapterClimax = true;
            ctx.campaign.surge.title = "CLIMAX: LOCAL NEWS SPOTLIGHT!";
            ctx.campaign.surge.reqProgress = 96.0f;
            ctx.campaign.surge.reqTarget = 240.0f;
            ctx.campaign.surge.timeLeft = 28.0f;
            ctx.campaign.surge.maxTime = 35.0f;
            ctx.campaign.surge.rewardCorp = 150.0;
            ctx.campaign.surge.rewardPers = 55.0;
            ctx.ui.toastText = "Workbench is for Repairs & Thermal Prep! Carry [C1 Core] to Server Rack [E].";
            ctx.ui.toastColor = yit::TextureStyleSpec::SCHEM_AMBER;
            ctx.ui.toastTimer = 3.0f;
            for (int f = 0; f < 45; ++f) yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
            capture("qa_41_cozy_surge_banner.png");
            ctx.campaign.surge.active = false;
            ctx.ui.toastTimer = 0.0f;
            ctx.ui.toastText.clear();

            // 42. v3.0 Datacenter Upper Utility Bay & Top-Wall Visibility (Camera HUD Overscroll Clear of Top Bar!)
            ctx.tech.pos = {9.5f * 32.0f, 3.6f * 32.0f};
            ctx.tech.facing = yit::FacingDir::NORTH;
            for (int f = 0; f < 60; ++f) yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
            capture("qa_42_datacenter_top_wall_clear.png");

            // 43. v3.1 Upgraded Exterior Crosswalk, Clean Vehicles/Pedestrians & Overheard Comic Speech Bubbles!
            ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            ctx.tech.pos = {46.0f * 32.0f, 29.5f * 32.0f};
            ctx.tech.facing = yit::FacingDir::SOUTH;
            ctx.smoothCamTarget = {46.0f * 32.0f, 31.5f * 32.0f};
            ctx.world.speechBubbles.clear();
            yit::SpawnWorldSpeechBubble(ctx.world, yit::SceneId::EXTERIOR_CITY,
                                        {45.5f * 32.0f, 28.0f * 32.0f}, "BEEP! NICE SHOES, TECH!", 4.0f,
                                        {254, 243, 199, 255}, yit::TextureStyleSpec::SCHEM_AMBER);
            yit::SpawnWorldSpeechBubble(ctx.world, yit::SceneId::EXTERIOR_CITY,
                                        {49.5f * 32.0f, 30.2f * 32.0f}, "My prompt just wrote a sonnet.", 4.0f);
            for (int f = 0; f < 25; ++f) yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
            capture("qa_43_v31_crosswalk_banter.png");
            ctx.world.speechBubbles.clear();

            // 44. v3.1 Datacenter Bit Perched on Rack + Haunted Printer Jam + Mr. Hale Standup Emote!
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            yit::TriggerBitMischief(ctx, yit::WorldState::BitMischiefMode::LOAFING_ON_RACK, audio);
            ctx.world.printerJammed = true;
            ctx.economy.bossStandupPending = true;
            ctx.tech.pos = {6.0f * 32.0f, 7.2f * 32.0f};
            ctx.smoothCamTarget = {7.0f * 32.0f, 6.2f * 32.0f};
            for (int f = 0; f < 25; ++f) yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
            capture("qa_44_v31_bit_rack_comedy.png");
            ctx.world.bitMode = yit::WorldState::BitMischiefMode::LOUNGE;
            ctx.world.printerJammed = false;
            ctx.world.speechBubbles.clear();

            // 45. v3.1 Upgraded Counter-Hack Minigame (3 Threat Types + EMP Nuke [Q] + Live Vex Trash-Talk!)
            yit::StartCounterHackMinigame(ctx, audio);
            ctx.minigame.cyberWave = 2;
            ctx.minigame.cyberEmpCharge = 5;
            ctx.minigame.comboCount = 4;
            ctx.minigame.comboTimer = 2.5f;
            ctx.minigame.openAnimTimer = 1.0f;
            ctx.minigame.cyberGrid[1] = {4, 1, 1.8f, 2.2f}; // Fast Amber Worm
            ctx.minigame.cyberGrid[6] = {5, 2, 3.1f, 3.6f}; // Armored 2-HP Purple Rootkit
            capture("qa_45_v31_counterhack_emp.png");
            yit::CancelActiveMinigame(ctx);

            // 46. v3.3 Unified Controls & Keybinds Guide (2-column modal)
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.ui.activeModal = yit::ActiveModal::HELP_CONTROLS;
            ctx.ui.modalAnimTimer = 1.0f;
            ctx.ui.returnToPauseMenu = false;
            capture("qa_46_v33_controls_guide.png");

            // 47. v3.3 Pause Menu (with Controls & Keybinds [H] + Resume [Esc])
            ctx.ui.activeModal = yit::ActiveModal::PAUSE_MENU;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_47_v33_pause_menu.png");

            // 48. v3.3 ByteMart Shop unblocked during active Helpdesk Ticket #2 (with Quick-Fix Banner + [E/Esc])
            ctx.world.activeScene = yit::SceneId::INTERIOR_RETAIL_DINER;
            ctx.tech.pos = {4.0f * 32.0f, 6.0f * 32.0f};
            ctx.smoothCamTarget = {4.0f * 32.0f, 6.0f * 32.0f};
            yit::TriggerHelpdeskTicket(ctx, 2, audio);
            yit::DismissActiveStoryChat(ctx.progression);
            ctx.progression.chatQueue.clear();
            ctx.ui.marketTab = 0;
            ctx.ui.activeModal = yit::ActiveModal::RETAIL_DINER_SHOP;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_48_v33_bytemart_helpdesk_banner.png");

            // 49. v3.3 Precision Workbench unblocked during active Helpdesk Ticket #3 (with Quick-Fix Banner + [E/Esc])
            ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ctx.tech.pos = {16.0f * 32.0f, 11.0f * 32.0f};
            ctx.smoothCamTarget = {16.0f * 32.0f, 11.0f * 32.0f};
            yit::TriggerHelpdeskTicket(ctx, 3, audio);
            yit::DismissActiveStoryChat(ctx.progression);
            ctx.progression.chatQueue.clear();
            ctx.server.thermalPasteTubes = 2;
            ctx.ui.activeModal = yit::ActiveModal::WORKBENCH_HUB;
            ctx.ui.modalAnimTimer = 1.0f;
            capture("qa_49_v33_workbench_helpdesk_banner.png");
            ctx.server.helpdesk.active = false;
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            ctx.ui.toastTimer = 0.0f;
            ctx.ui.toastText.clear();

            // 50-51. v3.3 Compact 960x600 HUD & Responsive Server Schematic Verification
            {
                const int savedW = ctx.screenWidth;
                const int savedH = ctx.screenHeight;
                const sf::View savedUiView = ctx.uiView;
                ctx.screenWidth = 960;
                ctx.screenHeight = 600;
                ctx.uiView = sf::View(sf::FloatRect({0.0f, 0.0f}, {960.0f, 600.0f}));
                sf::RenderTexture rt960({960u, 600u});
                auto capture960 = [&](const char* name) {
                    yit::UpdateCameraAndViewport(ctx, window, FIXED_DT);
                    ctx.worldView.setSize({960.0f / ctx.smoothZoom, 600.0f / ctx.smoothZoom});
                    yit::RenderWorldScene(rt960, ctx, assets);
                    yit::UpdateAndRenderUI(rt960, window, ctx, assets, audio, FIXED_DT);
                    rt960.display();
                    (void)rt960.getTexture().copyToImage().saveToFile(fmt::format("{}/{}", qaDir, name));
                };
                ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
                ctx.tech.pos = {6.0f * 32.0f, 7.2f * 32.0f};
                ctx.smoothCamTarget = {6.0f * 32.0f, 7.0f * 32.0f};
                ctx.tech.heldItem = yit::HeldItemKind::HARDWARE_CRATE;
                ctx.tech.carriedOrder = {yit::PendingUpgradeKind::CLUSTER_CORE, 0, "C1 Compute Core", 0.0f};
                ctx.ui.activeModal = yit::ActiveModal::NONE;
                capture960("qa_50_v33_hud_960x600.png");

                ctx.tech.heldItem = yit::HeldItemKind::NONE;
                ctx.tech.carriedOrder = yit::HardwareOrder{};
                ctx.ui.activeModal = yit::ActiveModal::SERVER_SCHEMATIC;
                ctx.ui.modalAnimTimer = 1.0f;
                capture960("qa_51_v33_schematic_960x600.png");

                ctx.ui.activeModal = yit::ActiveModal::NONE;
                ctx.screenWidth = savedW;
                ctx.screenHeight = savedH;
                ctx.uiView = savedUiView;
            }

            // 52-54. v3.4 Interactive Bench Seating (Golden Dusk), Night Lighting & Home Bed Skip-Day Modal
            {
                const yit::SceneId svScene = ctx.world.activeScene;
                const sf::Vector2f svPos = ctx.tech.pos;
                const float svTod = ctx.world.timeOfDay01;

                // 52. Sitting on Park Fountain Bench at Golden Dusk (6:15 PM)
                ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
                ctx.world.weather = yit::WorldState::WeatherKind::CLEAR;
                ctx.world.weatherRainBlend = 0.0f;
                ctx.world.weatherHeatBlend = 0.0f;
                ctx.world.timeOfDay01 = 0.76f;
                ctx.ui.activeModal = yit::ActiveModal::NONE;
                for (const auto& p : ctx.world.props) {
                    if (p.scene == yit::SceneId::EXTERIOR_CITY && p.kind == yit::PropKind::OUTDOOR_BENCH &&
                        p.action == yit::InteractAction::SIT_SEAT && p.pos.x > 50.0f * 32.0f) {
                        ctx.tech.pos = {p.visualRect.position.x + 32.0f, p.footCollider.position.y + p.footCollider.size.y + 8.0f};
                        yit::TriggerInteraction(ctx, audio);
                        break;
                    }
                }
                ctx.smoothCamTarget = {ctx.tech.pos.x + 48.0f, ctx.tech.pos.y};
                ctx.ui.toastTimer = 0.0f;
                capture("qa_52_v34_bench_dusk.png");
                yit::StandUpFromSeat(ctx, nullptr);

                // 53. Nighttime Parisian Cafe & Plaza (9:30 PM — warm streetlamps + building window glows)
                ctx.world.timeOfDay01 = 0.896f;
                ctx.tech.pos = {984.0f, 1456.0f};
                ctx.tech.facing = yit::FacingDir::NORTH;
                ctx.smoothCamTarget = {984.0f, 1440.0f};
                ctx.ui.toastTimer = 0.0f;
                capture("qa_53_v34_night_cafe.png");

                // 54. Home Bed Rest / Skip-Day Modal inside Cozy Family Home
                ctx.world.activeScene = yit::SceneId::INTERIOR_HOME;
                ctx.world.timeOfDay01 = 0.36f;
                ctx.tech.pos = {11.0f * 32.0f, 4.4f * 32.0f};
                ctx.smoothCamTarget = {7.0f * 32.0f, 6.0f * 32.0f};
                yit::RestInHomeBed(ctx, audio);
                ctx.ui.modalAnimTimer = 1.0f;
                capture("qa_54_v34_home_bed_modal.png");

                ctx.ui.activeModal = yit::ActiveModal::NONE;
                ctx.world.activeScene = svScene;
                ctx.tech.pos = svPos;
                ctx.world.timeOfDay01 = svTod;
            }
        }

        // Verify v3.1 Comedy, Traffic Stopping, New NPC Sheets, Toy Props & Essential NPC Mechanics
        bool v31ComedyWorldToysPass = false;
        {
            const bool newSheetsOk = yit::HasTexture(assets.npcDoctorWalk) &&
                                     yit::HasTexture(assets.npcClerkWalk) &&
                                     yit::HasTexture(assets.npcBossWalk) &&
                                     yit::HasTexture(assets.npcMarcusIdle) &&
                                     yit::HasTexture(assets.npcMarcusWalk);

            // 1. Traffic strictly brakes to 0 px/s for standing player ahead (never runs over!)
            yit::GameContext trCtx = ctx;
            trCtx.appScreen = yit::AppScreen::PLAYING;
            trCtx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            trCtx.transition = yit::TransitionState{};
            trCtx.world.speechBubbles.clear();
            bool stoppedCleanly = false;
            if (!trCtx.world.vehicles.empty()) {
                auto& v = trCtx.world.vehicles[0];
                v.dir = yit::FacingDir::EAST;
                v.pos = {20.0f * 32.0f, 28.85f * 32.0f};
                v.currentSpeed = 90.0f;
                v.targetSpeed = 120.0f;
                v.hornCooldown = 0.0f;
                trCtx.tech.pos = {23.0f * 32.0f, 28.85f * 32.0f}; // Standing directly in eastbound lane ahead
                for (int f = 0; f < 120; ++f) {
                    trCtx.simTime += static_cast<double>(FIXED_DT);
                    yit::UpdateTraffic(trCtx, audio, FIXED_DT);
                }
                stoppedCleanly = (v.currentSpeed <= 0.5f) &&
                                 (trCtx.transition.phase == yit::TransitionPhase::NONE) &&
                                 !trCtx.world.speechBubbles.empty();
            }

            // 2. Bit Gremlin Mode (Rack loafing + shoo + Keyboard Feline Neural Weight buff)
            yit::GameContext toyCtx = ctx;
            yit::ApplyCharacterStartingPerk(toyCtx);
            toyCtx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            yit::TriggerBitMischief(toyCtx, yit::WorldState::BitMischiefMode::LOAFING_ON_RACK, audio);
            const bool bitLoafSet = (toyCtx.world.bitMode == yit::WorldState::BitMischiefMode::LOAFING_ON_RACK);
            const bool bitShooOk = yit::PetServerCat(toyCtx, audio) &&
                                   (toyCtx.world.bitMode == yit::WorldState::BitMischiefMode::LOUNGE);
            yit::TriggerBitMischief(toyCtx, yit::WorldState::BitMischiefMode::TYPING_ON_KEYBOARD, audio);
            toyCtx.tech.catPetsCount = 0; // Next increment -> odd -> Feline Neural Weight!
            const bool bitKeyOk = yit::ResolveBitKeyboardMischief(toyCtx, audio) &&
                                  (toyCtx.server.felineWeightBoostTimer >= 25.0f);

            // 3. Haunted Printer ("PC LOAD LETTER") + Fonzie smack
            toyCtx.world.printerJammed = true;
            const double pBeforePrint = toyCtx.economy.personalMoney;
            const bool printerOk = yit::InteractOfficePrinter(toyCtx, audio) &&
                                   !toyCtx.world.printerJammed &&
                                   (toyCtx.economy.personalMoney >= pBeforePrint + 15.0);

            // 4. Stuck Vending Machine coil jam + Shake reward
            toyCtx.economy.personalMoney = 200.0;
            toyCtx.ui.vendingPurchaseCount = 1; // Next purchase #2 triggers stuck coil!
            const bool vStuck = yit::BuyVendingItem(toyCtx, 0, audio) && toyCtx.ui.vendingItemStuck;
            const bool vShook = yit::ShakeStuckVendingMachine(toyCtx, audio) && !toyCtx.ui.vendingItemStuck;

            // 5. Caffeine Turbo Jitters stack 2+
            toyCtx.tech.caffeineStacks = 0;
            yit::RegisterCaffeineIntake(toyCtx, 30.0f, audio);
            yit::RegisterCaffeineIntake(toyCtx, 30.0f, audio);
            const bool jitterOk = (toyCtx.tech.caffeineJitterTimer >= 20.0f);

            // 6. All 5 Essential NPC mechanics (Maya, Hale, Dr. Vance, Marcus, Sam)
            toyCtx.economy.daysSinceHomeVisit = 3;
            yit::RecordHomeVisitHarmony(toyCtx, audio, true);
            const bool mayaOk = (toyCtx.economy.daysSinceHomeVisit == 0) && (toyCtx.economy.homeHarmonyTimer >= 170.0f);

            toyCtx.economy.dayNumber = 2;
            toyCtx.economy.bossStandupPending = true;
            const bool haleOk = yit::ResolveBossStandup(toyCtx, false, audio) &&
                                !toyCtx.economy.bossStandupPending &&
                                (toyCtx.economy.bossRushBillingTimer >= 40.0f);

            toyCtx.tech.chronicStrain = 80.0f;
            const bool vanceOk = yit::ReceiveDoctorErgoClearance(toyCtx, audio) &&
                                 (toyCtx.tech.chronicStrain <= 0.1f) &&
                                 (toyCtx.tech.ergoClearanceTimer >= 170.0f);

            toyCtx.economy.companyMoney = 500.0;
            toyCtx.server.activeShortage = yit::SupplyShortageKind::HBM_MEMORY;
            toyCtx.economy.marcusDailyDealUsedToday = false;
            toyCtx.economy.marcusShortageBypassUsedToday = false;
            const bool marcusOk = yit::BuyMarcusDailyDeal(toyCtx, audio) &&
                                  yit::UseMarcusShortageBypass(toyCtx, audio) &&
                                  (toyCtx.server.activeShortage == yit::SupplyShortageKind::NONE);

            toyCtx.economy.samCouponClaimedToday = false;
            const bool samOk = yit::ClaimSamTownIntelCoupon(toyCtx, audio) &&
                               toyCtx.economy.samDiscountActive &&
                               yit::BuySamChefSpecial(toyCtx, audio) &&
                               !toyCtx.economy.samDiscountActive;

            // 7. Save/Load v3.1 fields round-trip
            const std::string tmpV31 = qaDir.empty() ? "smoke_v31_tmp.json" : (qaDir + "/smoke_v31_tmp.json");
            toyCtx.tech.chronicStrain = 42.5f;
            toyCtx.economy.daysSinceHomeVisit = 2;
            toyCtx.economy.bossStandupPending = true;
            toyCtx.economy.samDiscountActive = true;
            yit::GameContext loadedV31{};
            const bool saveV31Ok = yit::SaveGameToDisk(toyCtx, tmpV31) &&
                                   yit::LoadGameFromDisk(loadedV31, tmpV31) &&
                                   (std::abs(loadedV31.tech.chronicStrain - 42.5f) < 0.1f) &&
                                   (loadedV31.economy.daysSinceHomeVisit == 2) &&
                                   loadedV31.economy.bossStandupPending &&
                                   loadedV31.economy.samDiscountActive;
            std::error_code ec31;
            std::filesystem::remove(tmpV31, ec31);

            v31ComedyWorldToysPass = newSheetsOk && stoppedCleanly && bitLoafSet && bitShooOk && bitKeyOk &&
                                     printerOk && vStuck && vShook && jitterOk &&
                                     mayaOk && haleOk && vanceOk && marcusOk && samOk && saveV31Ok;
            std::printf("SMOKE_V31_COMEDY_TOYS: %s (sheets=%d stop=%d bit=%d/%d/%d print=%d vend=%d/%d jit=%d npcs=%d/%d/%d/%d/%d save=%d)\n",
                        v31ComedyWorldToysPass ? "PASS" : "FAIL",
                        newSheetsOk ? 1 : 0, stoppedCleanly ? 1 : 0,
                        bitLoafSet ? 1 : 0, bitShooOk ? 1 : 0, bitKeyOk ? 1 : 0,
                        printerOk ? 1 : 0, vStuck ? 1 : 0, vShook ? 1 : 0, jitterOk ? 1 : 0,
                        mayaOk ? 1 : 0, haleOk ? 1 : 0, vanceOk ? 1 : 0, marcusOk ? 1 : 0, samOk ? 1 : 0,
                        saveV31Ok ? 1 : 0);

            // v3.2 Verification: 4 Spouse Types, Custom Spouse Naming, Save Round-Trip & Intro Beat 4 Camera Fix!
            bool spouseAssetsOk = true;
            for (int si = 0; si < 4; ++si) {
                spouseAssetsOk &= yit::HasTexture(assets.spouseIdleVariants[static_cast<size_t>(si)]);
                spouseAssetsOk &= yit::HasTexture(assets.spouseWalkVariants[static_cast<size_t>(si)]);
                spouseAssetsOk &= yit::HasTexture(assets.spousePortraits[static_cast<size_t>(si)]);
            }
            yit::GameContext spCtx = ctx;
            spCtx.profile.spouseId = 1; // Leo (Home Chef)
            spCtx.profile.spouseName = "Jordan";
            yit::ApplyCharacterStartingPerk(spCtx);
            const bool spTextOk = (yit::FormatSpouseText(spCtx.profile, "Dinner with Maya!").find("Jordan") != std::string::npos);
            const std::string tmpV32 = qaDir.empty() ? "smoke_v32_tmp.json" : (qaDir + "/smoke_v32_tmp.json");
            yit::GameContext spLoaded{};
            const bool spSaveOk = yit::SaveGameToDisk(spCtx, tmpV32) &&
                                  yit::LoadGameFromDisk(spLoaded, tmpV32) &&
                                  (spLoaded.profile.spouseId == 1) &&
                                  (spLoaded.profile.spouseName == "Jordan");
            std::error_code ec32;
            std::filesystem::remove(tmpV32, ec32);
            // Verify Beat 4 curtain-open sets worldView accurately onto exterior player spawn (no teleport snap!)
            yit::InitIntroStory(spCtx);
            spCtx.appScreen = yit::AppScreen::INTRO_STORY;
            spCtx.intro.beatIdx = 4;
            spCtx.intro.curtainOpen01 = 0.5f;
            sf::RenderTexture introRt({640u, 360u});
            yit::UpdateAndRenderIntroStory(introRt, spCtx, assets, audio, FIXED_DT);
            const bool introCamFixed = (spCtx.world.activeScene == yit::SceneId::EXTERIOR_CITY) &&
                                       (std::abs(spCtx.worldView.getCenter().x - 17.5f * 32.0f) < 4.0f);
            const bool v32SpouseIntroPass = spouseAssetsOk && spTextOk && spSaveOk && introCamFixed;
            v31ComedyWorldToysPass = v31ComedyWorldToysPass && v32SpouseIntroPass;
            std::printf("SMOKE_V32_SPOUSE_INTRO: %s (assets=%d text=%d save=%d introCam=%d)\n",
                        v32SpouseIntroPass ? "PASS" : "FAIL",
                        spouseAssetsOk ? 1 : 0, spTextOk ? 1 : 0, spSaveOk ? 1 : 0, introCamFixed ? 1 : 0);
        }

        // Verify v3.3 Comprehensive Polish across all 5 workstreams
        bool v33PolishPass = false;
        std::string v33Diag;
        {
            // WS1: Unified Modal Lifecycle, Pause Classification & Focus-Gated Input Hygiene
            const bool stationModalsOk =
                yit::IsWorldStationModal(yit::ActiveModal::ADMIN_DESK) &&
                yit::IsWorldStationModal(yit::ActiveModal::SERVER_SCHEMATIC) &&
                yit::IsWorldStationModal(yit::ActiveModal::HARDWARE_SHOP) &&
                yit::IsWorldStationModal(yit::ActiveModal::RETAIL_DINER_SHOP) &&
                yit::IsWorldStationModal(yit::ActiveModal::DINER_MENU) &&
                yit::IsWorldStationModal(yit::ActiveModal::ESPRESSO_CAFE) &&
                yit::IsWorldStationModal(yit::ActiveModal::VENDING_MACHINE) &&
                yit::IsWorldStationModal(yit::ActiveModal::CLINIC_DIALOG) &&
                yit::IsWorldStationModal(yit::ActiveModal::CLINIC_KIOSK) &&
                yit::IsWorldStationModal(yit::ActiveModal::WORKBENCH_HUB) &&
                yit::IsWorldStationModal(yit::ActiveModal::BOSS_OFFICE) &&
                yit::IsWorldStationModal(yit::ActiveModal::BUS_TRANSIT) &&
                yit::IsWorldStationModal(yit::ActiveModal::FAMILY_PHONE) &&
                !yit::IsWorldStationModal(yit::ActiveModal::PAUSE_MENU) &&
                !yit::IsWorldStationModal(yit::ActiveModal::SETTINGS_MENU) &&
                !yit::IsWorldStationModal(yit::ActiveModal::HELP_CONTROLS) &&
                !yit::IsWorldStationModal(yit::ActiveModal::DAY_SUMMARY) &&
                !yit::IsWorldStationModal(yit::ActiveModal::NONE);

            const bool pausePolicyOk =
                !yit::DoesModalPauseSimulation(yit::ActiveModal::NONE) &&
                !yit::DoesModalPauseSimulation(yit::ActiveModal::ADMIN_DESK) &&
                !yit::DoesModalPauseSimulation(yit::ActiveModal::SERVER_SCHEMATIC) &&
                yit::DoesModalPauseSimulation(yit::ActiveModal::RETAIL_DINER_SHOP) &&
                yit::DoesModalPauseSimulation(yit::ActiveModal::WORKBENCH_HUB) &&
                yit::DoesModalPauseSimulation(yit::ActiveModal::HELP_CONTROLS) &&
                yit::DoesModalPauseSimulation(yit::ActiveModal::PAUSE_MENU) &&
                yit::DoesModalPauseSimulation(yit::ActiveModal::MINIGAME) &&
                yit::DoesModalPauseSimulation(yit::ActiveModal::DAY_SUMMARY) &&
                yit::IsMandatoryModal(yit::ActiveModal::DAY_SUMMARY) &&
                yit::IsMandatoryModal(yit::ActiveModal::MOD_DRAFT) &&
                yit::IsMandatoryModal(yit::ActiveModal::DILEMMA) &&
                yit::IsMandatoryModal(yit::ActiveModal::CHAPTER_FINALE) &&
                !yit::IsMandatoryModal(yit::ActiveModal::ADMIN_DESK);

            yit::GameContext ws1Ctx = ctx;
            ws1Ctx.ui.activeModal = yit::ActiveModal::RETAIL_DINER_SHOP;
            ws1Ctx.ui.returnToPauseMenu = false;
            yit::CloseActiveModal(ws1Ctx, audio);
            const bool closeStationOk = (ws1Ctx.ui.activeModal == yit::ActiveModal::NONE);
            yit::SwitchActiveModal(ws1Ctx, yit::ActiveModal::SETTINGS_MENU, audio, true);
            const bool openedFromPause = (ws1Ctx.ui.activeModal == yit::ActiveModal::SETTINGS_MENU) && ws1Ctx.ui.returnToPauseMenu;
            yit::CloseActiveModal(ws1Ctx, audio);
            const bool returnToPauseOk = openedFromPause && (ws1Ctx.ui.activeModal == yit::ActiveModal::PAUSE_MENU);

            yit::InputState inTest{};
            inTest.keysPressed[static_cast<size_t>(sf::Keyboard::Key::E)] = true;
            inTest.windowFocused = false;
            const bool unfocusedGateOk = !inTest.IsKeyPressed(sf::Keyboard::Key::E);
            inTest.windowFocused = true;
            const bool focusedReadOk = inTest.IsKeyPressed(sf::Keyboard::Key::E);
            inTest.ConsumeKey(sf::Keyboard::Key::E);
            const bool consumeKeyOk = !inTest.IsKeyPressed(sf::Keyboard::Key::E);
            const bool ws1Ok = stationModalsOk && pausePolicyOk && closeStationOk && returnToPauseOk &&
                               unfocusedGateOk && focusedReadOk && consumeKeyOk;

            // WS2: Minigame Espresso Refund & Thermal Paste Tube Gate
            yit::GameContext ws2Ctx = ctx;
            ws2Ctx.ui.activeModal = yit::ActiveModal::NONE;
            ws2Ctx.economy.personalMoney = 20.0;
            yit::StartCookBrewMinigame(ws2Ctx, true, audio);
            const bool espCharged = (std::abs(ws2Ctx.economy.personalMoney - 15.0) < 0.01);
            yit::CancelActiveMinigame(ws2Ctx);
            const bool espRefunded = espCharged && (std::abs(ws2Ctx.economy.personalMoney - 20.0) < 0.01);

            ws2Ctx.server.helpdesk.active = false;
            ws2Ctx.server.clusters[0].unlocked = true;
            ws2Ctx.server.thermalPasteTubes = 0;
            ws2Ctx.ui.activeModal = yit::ActiveModal::NONE;
            yit::StartThermalPasteMinigame(ws2Ctx, 0, audio);
            const bool pasteRejectZero = (ws2Ctx.ui.activeModal == yit::ActiveModal::NONE);
            ws2Ctx.server.thermalPasteTubes = 1;
            yit::StartThermalPasteMinigame(ws2Ctx, 0, audio);
            const bool pasteOpened = (ws2Ctx.ui.activeModal == yit::ActiveModal::MINIGAME) &&
                                     (ws2Ctx.server.thermalPasteTubes == 1);
            const bool pasteCompleted = pasteOpened && yit::ForceCompleteMinigameForTest(ws2Ctx, 3, audio);
            const bool pasteAcceptOne = pasteCompleted && (ws2Ctx.server.thermalPasteTubes == 0);
            const bool ws2Ok = espRefunded && pasteRejectZero && pasteAcceptOne;

            // WS3: Save/Load v6 Complete State Preservation, Sanitization & Display Settings Round-Trip
            yit::GameContext ws3Ctx = ctx;
            ws3Ctx.economy.dayNumber = 5;
            ws3Ctx.economy.bossRushBillingTimer = 27.0f;
            ws3Ctx.campaign.today.tokensProcessed = 7777.0;
            ws3Ctx.campaign.today.sRanksEarned = 4;
            ws3Ctx.campaign.pendingDilemmaDelaySec = 12.5f;
            ws3Ctx.campaign.overdriveTimer = 18.0f;
            ws3Ctx.campaign.bonds[static_cast<size_t>(yit::NpcBondId::DR_VANCE)].xp = 300; // Lv4 -> 120 maxStamina
            ws3Ctx.tech.chronicStrain = 0.0f;
            ws3Ctx.tech.maxStamina = 120.0f;
            ws3Ctx.tech.stamina = 115.0f;
            ws3Ctx.tech.caffeineStacks = 2;
            ws3Ctx.server.shiftPowerKWhAccum = 4.25f;
            ws3Ctx.server.helpdesk.active = true;
            ws3Ctx.server.helpdesk.kind = 2;
            ws3Ctx.server.helpdesk.timeLeft = 41.0f;
            ws3Ctx.server.deliveredCrates.clear();
            ws3Ctx.server.deliveredCrates.push_back({yit::PendingUpgradeKind::NONE, 0, "Corrupt", 0.0f});
            ws3Ctx.server.deliveredCrates.push_back({yit::PendingUpgradeKind::PSU, 0, "PSU Rail", 0.0f});
            ws3Ctx.world.bitMode = yit::WorldState::BitMischiefMode::LOAFING_ON_RACK;
            ws3Ctx.world.printerJammed = true;

            const std::string tmpV33 = qaDir.empty() ? "smoke_v33_tmp.json" : (qaDir + "/smoke_v33_tmp.json");
            const std::string tmpSet = qaDir.empty() ? "smoke_v33_set.json" : (qaDir + "/smoke_v33_set.json");
            yit::GameContext ws3Loaded{};
            yit::InitWorld(ws3Loaded.world, ws3Loaded.tech);
            const bool v6Saved = yit::SaveGameToDisk(ws3Ctx, tmpV33) && yit::LoadGameFromDisk(ws3Loaded, tmpV33);
            const bool v6FieldsOk = v6Saved &&
                                    (std::abs(ws3Loaded.campaign.today.tokensProcessed - 7777.0) < 0.1) &&
                                    (ws3Loaded.campaign.today.sRanksEarned == 4) &&
                                    (std::abs(ws3Loaded.campaign.pendingDilemmaDelaySec - 12.5f) < 0.1f) &&
                                    (std::abs(ws3Loaded.campaign.overdriveTimer - 18.0f) < 0.1f) &&
                                    (std::abs(ws3Loaded.server.shiftPowerKWhAccum - 4.25f) < 0.05f) &&
                                    ws3Loaded.server.helpdesk.active &&
                                    (ws3Loaded.server.helpdesk.kind == 2) &&
                                    (ws3Loaded.world.bitMode == yit::WorldState::BitMischiefMode::LOAFING_ON_RACK) &&
                                    ws3Loaded.world.printerJammed &&
                                    (ws3Loaded.tech.caffeineStacks == 2) &&
                                    (std::abs(ws3Loaded.economy.bossRushBillingTimer - 27.0f) < 0.1f) &&
                                    (ws3Loaded.tech.maxStamina >= 119.5f) &&
                                    (ws3Loaded.tech.stamina >= 114.5f) &&
                                    (ws3Loaded.server.deliveredCrates.size() == 1) &&
                                    (ws3Loaded.lastAutosaveDay == 5);
            yit::SettingsState setOut{};
            bool fsOut = true;
            const bool setRoundTripOk = yit::SaveSettingsToDisk(ws3Ctx.settings, false, tmpSet) &&
                                        yit::LoadSettingsFromDisk(setOut, fsOut, tmpSet) &&
                                        (!fsOut);
            std::error_code ec33;
            std::filesystem::remove(tmpV33, ec33);
            std::filesystem::remove(tmpSet, ec33);
            const bool ws3Ok = v6FieldsOk && setRoundTripOk;

            // WS4: Economy Anti-Soft-Lock, Bed Exploit Guard, Free Perks, Home Tier 4 & Grade Cap
            yit::GameContext ws4Ctx = ctx;
            ws4Ctx.economy.companyDebt = 600.0;
            ws4Ctx.economy.companyMoney = 0.0;
            ws4Ctx.server.breakerTripped = true;
            ws4Ctx.server.spareFuses = 0;
            const bool bailoutFuseOk = yit::BuySparePartPack(ws4Ctx, 0, audio) && (ws4Ctx.server.spareFuses == 1);

            ws4Ctx.economy.companyDebt = 350.0;
            ws4Ctx.economy.companyMoney = 400.0;
            ws4Ctx.economy.dayNumber = 3;
            ws4Ctx.server.totalRequestsIn = 600.0f;
            ws4Ctx.server.psuLevel = 1;
            ws4Ctx.server.uplinkLevel = 1;
            ws4Ctx.server.inTransitOrders.clear();
            ws4Ctx.server.deliveredCrates.clear();
            const bool debtExemptOk = yit::CanOrderHardwareUpgrade(ws4Ctx, yit::PendingUpgradeKind::PSU, 0) &&
                                      !yit::CanOrderHardwareUpgrade(ws4Ctx, yit::PendingUpgradeKind::UPLINK, 0);

            ws4Ctx.economy.companyDebt = 0.0;
            ws4Ctx.economy.companyMoney = 1500.0;
            ws4Ctx.world.datacenterRoomTier = 1;
            ws4Ctx.server.deliveredCrates.clear();
            const bool tierCrateOk = yit::BuyRoomTierUpgrade(ws4Ctx, audio) &&
                                     (ws4Ctx.server.deliveredCrates.size() == 1) &&
                                     (ws4Ctx.server.deliveredCrates[0].kind == yit::PendingUpgradeKind::INSTALL_CRATE);

            ws4Ctx.world.timeOfDay01 = 0.35f;
            ws4Ctx.tech.energy = 90.0f;
            ws4Ctx.economy.shiftTimer = 5.0f;
            ws4Ctx.economy.shiftActionCount = 0;
            ws4Ctx.ui.activeModal = yit::ActiveModal::NONE;
            yit::RestInHomeBed(ws4Ctx, audio);
            const bool bedModalOpened = (ws4Ctx.ui.activeModal == yit::ActiveModal::HOME_BED_REST);
            yit::TakePowerNapInBed(ws4Ctx, audio);
            const bool bedNapOk = bedModalOpened && (ws4Ctx.ui.activeModal == yit::ActiveModal::NONE) && (ws4Ctx.world.timeOfDay01 > 0.42f);
            ws4Ctx.world.timeOfDay01 = 0.35f;
            yit::SleepSkipToNextMorning(ws4Ctx, audio);
            const bool bedEarlySkipNoExploit = (ws4Ctx.ui.activeModal == yit::ActiveModal::DAY_SUMMARY) &&
                                               (ws4Ctx.campaign.lastDaySummary.dailyBonusPers <= 0.01);
            ws4Ctx.ui.activeModal = yit::ActiveModal::NONE;
            ws4Ctx.world.timeOfDay01 = 0.85f;
            yit::SleepSkipToNextMorning(ws4Ctx, audio);
            const bool bedSleepOk = bedEarlySkipNoExploit &&
                                    (ws4Ctx.ui.activeModal == yit::ActiveModal::DAY_SUMMARY) &&
                                    (ws4Ctx.campaign.lastDaySummary.dailyBonusPers > 0.0);
            ws4Ctx.ui.activeModal = yit::ActiveModal::NONE;

            ws4Ctx.campaign.bonds[static_cast<size_t>(yit::NpcBondId::DR_VANCE)].xp = 500;
            ws4Ctx.campaign.bonds[static_cast<size_t>(yit::NpcBondId::DR_VANCE)].heartLevel = 5;
            ws4Ctx.campaign.freeClinicCooldownDays = 0;
            ws4Ctx.campaign.bonds[static_cast<size_t>(yit::NpcBondId::MERCHANTS)].xp = 320;
            ws4Ctx.campaign.bonds[static_cast<size_t>(yit::NpcBondId::MERCHANTS)].heartLevel = 4;
            ws4Ctx.campaign.freeEspressoUsedToday = false;
            const bool freePerksOk = (yit::GetEffectiveClinicCost(ws4Ctx, 2) <= 0.001) &&
                                     (yit::GetEffectiveEspressoCost(ws4Ctx, 0) <= 0.001);

            ws4Ctx.profile.spouseId = 1;
            ws4Ctx.profile.spouseName = "Jordan";
            yit::ApplySpouseNamesToWorld(ws4Ctx);
            ws4Ctx.economy.homeUpgradeTier = 3;
            ws4Ctx.economy.personalMoney = 5000.0;
            ws4Ctx.progression.unlockedAchievementsMask = 0u;
            const bool homeT4Bought = yit::BuyHomeUpgrade(ws4Ctx, audio);
            bool spouseNamePreserved = false;
            for (const auto& n : ws4Ctx.world.npcs) {
                if (n.scene == yit::SceneId::INTERIOR_HOME && n.role == yit::NpcRole::FAMILY_PARTNER) {
                    spouseNamePreserved = (n.name.find("Jordan") != std::string::npos);
                }
            }
            const bool homeT4Ok = homeT4Bought &&
                                  yit::IsAchievementUnlocked(ws4Ctx.progression, yit::AchievementId::FAMILY_FIRST) &&
                                  spouseNamePreserved;

            ws4Ctx.economy.companyMoney = 10.0;
            const bool dilemmaGateOk = !yit::CanAffordDilemmaChoice(ws4Ctx, 1, true);
            ws4Ctx.economy.dayNumber = 2;
            ws4Ctx.economy.bossStandupPending = true;
            ws4Ctx.economy.shiftActionCount = 8;
            ws4Ctx.economy.shiftPerformanceScore = 100.0f;
            const bool liveGradeCapOk = (yit::GetLiveShiftGrade(ws4Ctx) == 'B');
            const bool ws4Ok = bailoutFuseOk && debtExemptOk && tierCrateOk && bedNapOk && bedSleepOk &&
                               freePerksOk && homeT4Ok && dilemmaGateOk && liveGradeCapOk;

            // WS5: Perched Bit Priority, Crate Drop [X], Vehicle Solid Threshold & 0-Collision Pedestrians
            yit::GameContext ws5Ctx = ctx;
            ws5Ctx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            ws5Ctx.tech.heldItem = yit::HeldItemKind::NONE;
            yit::TriggerBitMischief(ws5Ctx, yit::WorldState::BitMischiefMode::LOAFING_ON_RACK, audio);
            // Position player directly beside perched Bit & Rack C1
            for (const auto& n : ws5Ctx.world.npcs) {
                if (n.scene == yit::SceneId::INTERIOR_DATACENTER && n.role == yit::NpcRole::SERVER_CAT) {
                    ws5Ctx.tech.pos = {n.pos.x, n.pos.y + 18.0f};
                    break;
                }
            }
            const auto nearestBit = yit::FindNearestInteraction(ws5Ctx);
            const bool perchedBitOk = nearestBit.valid && (nearestBit.action == yit::InteractAction::PET_CAT);

            ws5Ctx.tech.heldItem = yit::HeldItemKind::HARDWARE_CRATE;
            ws5Ctx.tech.carriedOrder = {yit::PendingUpgradeKind::PSU, 0, "PSU Rail", 0.0f};
            ws5Ctx.server.deliveredCrates.clear();
            const bool dropCrateOk = yit::DropCarriedHardwareCrate(ws5Ctx, audio) &&
                                     (ws5Ctx.tech.heldItem == yit::HeldItemKind::NONE) &&
                                     (ws5Ctx.server.deliveredCrates.size() == 1);

            ws5Ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            bool vehThreshOk = false;
            if (!ws5Ctx.world.vehicles.empty()) {
                auto& v = ws5Ctx.world.vehicles[0];
                v.pos = {22.0f * 32.0f, 28.85f * 32.0f};
                v.dir = yit::FacingDir::EAST;
                const sf::FloatRect probeBox({v.pos.x - 4.0f, v.pos.y - 4.0f}, {8.0f, 8.0f});
                v.currentSpeed = 10.0f;
                const bool solidWhenSlow = yit::CheckSolidCollision(ws5Ctx.world, yit::SceneId::EXTERIOR_CITY, probeBox);
                v.currentSpeed = 20.0f;
                const bool passWhenMoving = !yit::CheckSolidCollision(ws5Ctx.world, yit::SceneId::EXTERIOR_CITY, probeBox);
                vehThreshOk = solidWhenSlow && passWhenMoving;
            }

            yit::GameContext pedCtx{};
            yit::InitWorld(pedCtx.world, pedCtx.tech);
            yit::InitTraffic(pedCtx.world);
            pedCtx.appScreen = yit::AppScreen::PLAYING;
            pedCtx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            bool pedZeroCol = !pedCtx.world.pedestrians.empty();
            const auto& extScene = pedCtx.world.scenes[static_cast<size_t>(yit::SceneId::EXTERIOR_CITY)];
            auto pedHitsStatic = [&](const sf::FloatRect& fb) -> bool {
                const int minTx = static_cast<int>(std::floor(fb.position.x / 32.0f));
                const int maxTx = static_cast<int>(std::floor((fb.position.x + fb.size.x - 0.01f) / 32.0f));
                const int minTy = static_cast<int>(std::floor(fb.position.y / 32.0f));
                const int maxTy = static_cast<int>(std::floor((fb.position.y + fb.size.y - 0.01f) / 32.0f));
                for (int ty = minTy; ty <= maxTy; ++ty) {
                    for (int tx = minTx; tx <= maxTx; ++tx) {
                        if (extScene.IsSolidTile(tx, ty)) return true;
                    }
                }
                for (const auto& pr : pedCtx.world.props) {
                    if (pr.scene == yit::SceneId::EXTERIOR_CITY && pr.isSolid &&
                        fb.findIntersection(pr.footCollider).has_value()) {
                        return true;
                    }
                }
                return false;
            };
            std::string pedColInfo = "ok";
            for (size_t pi = 0; pi < pedCtx.world.pedestrians.size(); ++pi) {
                const auto& p = pedCtx.world.pedestrians[pi];
                if (pedHitsStatic(p.GetFootCollider())) {
                    pedZeroCol = false;
                    pedColInfo = fmt::format("init_p{}_l{}_({:.1f},{:.1f})", pi, p.loopIdx, p.pos.x / 32.0f, p.pos.y / 32.0f);
                    break;
                }
            }
            for (int f = 0; f < 300 && pedZeroCol; ++f) {
                pedCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateTraffic(pedCtx, audio, FIXED_DT);
                for (size_t pi = 0; pi < pedCtx.world.pedestrians.size(); ++pi) {
                    const auto& p = pedCtx.world.pedestrians[pi];
                    if (pedHitsStatic(p.GetFootCollider())) {
                        pedZeroCol = false;
                        pedColInfo = fmt::format("f{}_p{}_l{}_({:.1f},{:.1f})", f, pi, p.loopIdx, p.pos.x / 32.0f, p.pos.y / 32.0f);
                        break;
                    }
                }
            }
            const bool ws5Ok = perchedBitOk && dropCrateOk && vehThreshOk && pedZeroCol;

            v33PolishPass = ws1Ok && ws2Ok && ws3Ok && ws4Ok && ws5Ok;
            v33Diag = fmt::format("ws1={} ws2={} ws3={}/{} ws4={}[{}{}{}{}{}{}{}{}{}] ws5={}[{}{}{}{}:{}]",
                                  ws1Ok ? 1 : 0, ws2Ok ? 1 : 0,
                                  v6FieldsOk ? 1 : 0, setRoundTripOk ? 1 : 0,
                                  ws4Ok ? 1 : 0,
                                  bailoutFuseOk ? 1 : 0, debtExemptOk ? 1 : 0, tierCrateOk ? 1 : 0,
                                  bedNapOk ? 1 : 0, bedSleepOk ? 1 : 0, freePerksOk ? 1 : 0,
                                  homeT4Ok ? 1 : 0, dilemmaGateOk ? 1 : 0, liveGradeCapOk ? 1 : 0,
                                  ws5Ok ? 1 : 0,
                                  perchedBitOk ? 1 : 0, dropCrateOk ? 1 : 0, vehThreshOk ? 1 : 0, pedZeroCol ? 1 : 0,
                                  pedColInfo);
            std::printf("SMOKE_V33_POLISH: %s (%s)\n", v33PolishPass ? "PASS" : "FAIL", v33Diag.c_str());
        }

        // Verify v3.4 Interactive World Props, Seating, Building Fronts, Bed Day-Skip & Exact 5-Min Day/Night Cycle
        bool v34InteractiveDayNightPass = false;
        std::string v34Diag;
        {
            yit::GameContext dCtx = ctx;
            dCtx.appScreen = yit::AppScreen::PLAYING;
            dCtx.ui.activeModal = yit::ActiveModal::NONE;
            // 1. Exact 5-minute IRL waking day (7:00 AM -> 11:00 PM = 16h in 300.0s, DAY_DURATION_SEC = 450.0s)
            dCtx.world.timeOfDay01 = 7.0f / 24.0f;
            dCtx.economy.dayNumber = 1;
            for (int f = 0; f < 300 * 60; ++f) {
                yit::UpdateAtmosphereAndWeather(dCtx, audio, FIXED_DT);
            }
            const bool fiveMinPaceOk = (std::abs(dCtx.world.timeOfDay01 - (23.0f / 24.0f)) < 0.005f) &&
                                       (dCtx.economy.dayNumber == 1);

            // 2. Real Midnight calendar rollover across 1.0 -> increments dayNumber & clears dailyPropUsedMask
            dCtx.world.timeOfDay01 = 0.995f;
            dCtx.world.dailyPropUsedMask = 0x1FFu;
            for (int f = 0; f < 240; ++f) { // 4s crosses midnight
                yit::UpdateAtmosphereAndWeather(dCtx, audio, FIXED_DT);
            }
            const bool midnightRolloverOk = (dCtx.economy.dayNumber == 2) &&
                                            (dCtx.world.timeOfDay01 < 0.05f) &&
                                            (dCtx.world.dailyPropUsedMask == 0u);

            // 3. Bed Skip Day anytime -> advances dayNumber to Day 3 at 7:00-8:00 AM crisp sunrise
            const int dayBeforeBed = dCtx.economy.dayNumber;
            dCtx.world.timeOfDay01 = 0.35f;
            yit::SleepSkipToNextMorning(dCtx, audio);
            const bool bedSummaryOpen = (dCtx.ui.activeModal == yit::ActiveModal::DAY_SUMMARY);
            yit::StartNextDayFromSummary(dCtx, audio);
            const bool bedSkipDayOk = bedSummaryOpen &&
                                      (dCtx.economy.dayNumber == dayBeforeBed + 1) &&
                                      (dCtx.world.timeOfDay01 >= 0.28f && dCtx.world.timeOfDay01 <= 0.36f);

            // 4. Sitting on an Outdoor Bench -> recovers Energy & Stress, [F] Pass +1h, stands up safely
            dCtx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            sf::Vector2f benchStandPos{};
            bool foundBench = false;
            for (const auto& p : dCtx.world.props) {
                if (p.scene == yit::SceneId::EXTERIOR_CITY && p.kind == yit::PropKind::OUTDOOR_BENCH &&
                    p.action == yit::InteractAction::SIT_SEAT) {
                    benchStandPos = {p.visualRect.position.x + 32.0f, p.footCollider.position.y + p.footCollider.size.y + 10.0f};
                    foundBench = true;
                    break;
                }
            }
            bool benchSitOk = false;
            if (foundBench) {
                dCtx.tech.pos = benchStandPos;
                dCtx.tech.energy = 60.0f;
                dCtx.tech.stressNoise = 50.0f;
                const float todBeforePass = dCtx.world.timeOfDay01;
                yit::TriggerInteraction(dCtx, audio);
                const bool seatedNow = dCtx.tech.isSeated;
                for (int f = 0; f < 60; ++f) {
                    yit::UpdateLifeSim(dCtx, audio, FIXED_DT);
                }
                const bool sitRecovered = (dCtx.tech.energy > 64.0f) && (dCtx.tech.stressNoise < 44.0f);
                const bool passHourOk = yit::PassTimeWhileSeated(dCtx, audio) &&
                                        (dCtx.world.timeOfDay01 > todBeforePass + 0.03f);
                const bool stoodUpOk = yit::StandUpFromSeat(dCtx, &audio) && !dCtx.tech.isSeated &&
                                       (yit::math::Distance(dCtx.tech.pos, benchStandPos) < 1.0f);
                benchSitOk = seatedNow && sitRecovered && passHourOk && stoodUpOk;
            }

            // 5. Exterior Building Fronts (locate Parisian Bistro Cafe & Maple Cottage dynamically from blueprint!)
            dCtx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            dCtx.ui.activeModal = yit::ActiveModal::NONE;
            bool cafeFrontOk = false;
            bool houseBFrontOk = false;
            for (const auto& b : dCtx.world.buildings) {
                if (b.scene != yit::SceneId::EXTERIOR_CITY) continue;
                const float bX = static_cast<float>(b.tileX) * 32.0f;
                const float bBot = static_cast<float>(b.tileY + b.heightTiles) * 32.0f;
                if (b.spriteSlot == 8) {
                    dCtx.tech.pos = {bX + 120.0f, bBot + 8.0f};
                    yit::TriggerInteraction(dCtx, audio);
                    cafeFrontOk = (dCtx.ui.activeModal == yit::ActiveModal::ESPRESSO_CAFE);
                    dCtx.ui.activeModal = yit::ActiveModal::NONE;
                } else if (b.spriteSlot == 5) {
                    dCtx.tech.hunger = 50.0f;
                    dCtx.tech.pos = {bX + 150.0f, bBot + 8.0f};
                    yit::TriggerInteraction(dCtx, audio);
                    houseBFrontOk = (dCtx.tech.hunger > 60.0f);
                }
            }

            // 6. Newly interactable Room & Map Props (Datacenter Water Cooler & Outdoor HVAC Chiller)
            dCtx.world.activeScene = yit::SceneId::INTERIOR_DATACENTER;
            dCtx.tech.energy = 60.0f;
            dCtx.tech.stressNoise = 40.0f;
            bool waterCoolerOk = false;
            for (const auto& p : dCtx.world.props) {
                if (p.scene == yit::SceneId::INTERIOR_DATACENTER && p.kind == yit::PropKind::WATER_COOLER &&
                    p.action == yit::InteractAction::DRINK_WATER) {
                    yit::InteractWithWorldProp(dCtx, p, audio);
                    waterCoolerOk = (dCtx.tech.energy > 72.0f) && (dCtx.tech.stressNoise < 30.0f);
                    break;
                }
            }
            dCtx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            dCtx.world.hvacServiceCooldown = 0.0f;
            dCtx.server.currentTempC = 70.0f;
            bool hvacPropOk = false;
            for (const auto& p : dCtx.world.props) {
                if (p.scene == yit::SceneId::EXTERIOR_CITY && p.kind == yit::PropKind::OUTDOOR_HVAC_UNIT &&
                    p.action == yit::InteractAction::INSPECT_HVAC) {
                    yit::InteractWithWorldProp(dCtx, p, audio);
                    hvacPropOk = (dCtx.server.currentTempC < 67.0f);
                    break;
                }
            }

            v34InteractiveDayNightPass = fiveMinPaceOk && midnightRolloverOk && bedSkipDayOk &&
                                         benchSitOk && cafeFrontOk && houseBFrontOk &&
                                         waterCoolerOk && hvacPropOk;
            v34Diag = fmt::format("5min={} midnight={} bedSkip={} bench={} cafe={} houseB={} water={} hvac={}",
                                  fiveMinPaceOk ? 1 : 0, midnightRolloverOk ? 1 : 0, bedSkipDayOk ? 1 : 0,
                                  benchSitOk ? 1 : 0, cafeFrontOk ? 1 : 0, houseBFrontOk ? 1 : 0,
                                  waterCoolerOk ? 1 : 0, hvacPropOk ? 1 : 0);
            std::printf("SMOKE_V34_INTERACTIVE_DAYNIGHT: %s (%s)\n",
                        v34InteractiveDayNightPass ? "PASS" : "FAIL", v34Diag.c_str());
        }

        if (FILE* rf = std::fopen(reportPath.c_str(), "a")) {
            std::fprintf(rf, "SMOKE_V31_V32_COMEDY_SPOUSE=%d\n", v31ComedyWorldToysPass ? 1 : 0);
            std::fprintf(rf, "SMOKE_V33_POLISH=%d (%s)\n", v33PolishPass ? 1 : 0, v33Diag.c_str());
            std::fprintf(rf, "SMOKE_V34_INTERACTIVE_DAYNIGHT=%d (%s)\n", v34InteractiveDayNightPass ? 1 : 0, v34Diag.c_str());
            std::fclose(rf);
        }
        const bool allPass = assets.loaded && assets.auditErrors.empty() &&
                             blueprintsPass &&
                             facingEastPass && idlePreservePass &&
                             zoomMinClampPass && zoomMaxClampPass &&
                             starterClusterPass && rackPcOnlyPass && rackOpensSchematicPass &&
                             tokUpPass && batchUpPass &&
                             vendDeductPass && vendBrokeReject && clinicTherapyPass &&
                             kioskBoostPass && gearDinerCafePass &&
                             pedsMovedPass && trafficFlowingPass && trafficHitFairPass &&
                             economyBalancePass && bossPass && hwPass && saveRoundTripPass &&
                             titleCamStablePass && difficultiesPass && achievementsTutorialsPass &&
                             perfPayNoIdlePass && hackerBreachPass && minigamesAll4Pass &&
                             shadersLoadedPass && sprintStaminaPass && weatherDayNightPass &&
                             minigamesNew3Pass && helpdeskTicketPass && catFountainBusPass &&
                             deliveryInstallFlowPass && campaignEngagementPass &&
                             hardcoreChallengePass && techGatesFlowPass &&
                             v29MissionsInvAudioPass &&
                             v30WorkbenchCameraPass &&
                             v31ComedyWorldToysPass &&
                             v33PolishPass &&
                             v34InteractiveDayNightPass &&
                             roundTripErr < 0.01f;
        audio.Unload();
        assets.UnloadAll();
        yit::ResetWorldRenderTarget();
        window.close();
        return allPass ? 0 : 3;
    }

    // Interactive Boot: Start cleanly on the animated Title Menu!
    ctx.appScreen = yit::AppScreen::TITLE_MENU;
    ctx.ui.toastTimer = 0.0f;
    ctx.ui.toastText.clear();

    constexpr float FIXED_DT = 1.0f / 60.0f;
    float accum = 0.0f;
    ctx.lastAutosaveDay = ctx.economy.dayNumber;
    sf::Clock frameClock;

    while (window.isOpen()) {
        const float frameDt = std::min(0.05f, frameClock.restart().asSeconds());
        accum += frameDt;

        ctx.input.PollEvents(window);
        ctx.input.UpdateTextKeyRepeat(frameDt);
        yit::SyncWindowSizeIfChanged(ctx, window);
        if (ctx.input.closeRequested || ctx.quitRequested) {
            window.close();
            break;
        }

        HandleHotkeys(ctx, window, assets, audio);

        // Live music, breach pulse & rain ambiance sync across all AppScreens (silences rain on pause & mutes on unfocus)
        const bool isRainingOut = (ctx.world.activeScene == yit::SceneId::EXTERIOR_CITY) &&
                                  (ctx.world.weather == yit::WorldState::WeatherKind::RAIN ||
                                   ctx.world.weather == yit::WorldState::WeatherKind::GRID_STORM);
        const bool isPlayPaused = (ctx.appScreen == yit::AppScreen::PLAYING) &&
                                  (yit::IsStoryReadingBlocking(ctx) || yit::DoesModalPauseSimulation(ctx.ui.activeModal));
        audio.UpdateMusic(ctx.appScreen, ctx.settings.bgmVolume, ctx.settings.sfxVolume, frameDt,
                          ctx.server.hackerBreachActive,
                          ctx.world.activeScene == yit::SceneId::INTERIOR_DATACENTER,
                          isRainingOut,
                          isPlayPaused,
                          ctx.input.windowFocused);

        if (ctx.appScreen == yit::AppScreen::TITLE_MENU) {
            while (accum >= FIXED_DT) {
                ctx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateTraffic(ctx, audio, FIXED_DT);
                accum -= FIXED_DT;
            }
            audio.UpdateDatacenterHum(false, false, 0.0f, frameDt);
            yit::UpdateAndRenderTitleMenu(window, window, ctx, assets, audio, frameDt);
            yit::UpdateAndRenderScreenFade(window, ctx, audio, frameDt);
            window.display();
            continue;
        }

        if (ctx.appScreen == yit::AppScreen::CHAR_SELECT) {
            accum = 0.0f;
            audio.UpdateDatacenterHum(false, false, 0.0f, frameDt);
            yit::UpdateAndRenderCharSelect(window, ctx, assets, audio, frameDt);
            yit::UpdateAndRenderScreenFade(window, ctx, audio, frameDt);
            window.display();
            continue;
        }

        if (ctx.appScreen == yit::AppScreen::INTRO_STORY) {
            while (accum >= FIXED_DT) {
                ctx.simTime += static_cast<double>(FIXED_DT);
                // Keep living world ambiance (fans, doors, particles, speech bubbles, wildlife, traffic) alive!
                ctx.world.fanRotationDeg = std::fmod(ctx.world.fanRotationDeg + 290.0f * FIXED_DT, 360.0f);
                ctx.world.bounceTimer = std::max(0.0f, ctx.world.bounceTimer - FIXED_DT);
                for (auto& d : ctx.world.doors) {
                    const float targetOpen = d.isOpen ? 1.0f : 0.0f;
                    const float step = FIXED_DT * 4.5f;
                    if (d.openAnim01 < targetOpen) d.openAnim01 = std::min(targetOpen, d.openAnim01 + step);
                    else if (d.openAnim01 > targetOpen) d.openAnim01 = std::max(targetOpen, d.openAnim01 - step);
                }
                for (size_t pi = 0; pi < ctx.world.particles.size();) {
                    auto& pt = ctx.world.particles[pi];
                    pt.pos += pt.vel * FIXED_DT;
                    pt.vel.y -= 10.0f * FIXED_DT;
                    pt.life -= FIXED_DT;
                    if (pt.life <= 0.0f) ctx.world.particles.erase(ctx.world.particles.begin() + static_cast<ptrdiff_t>(pi));
                    else ++pi;
                }
                for (auto& c : ctx.world.critters) {
                    c.animTimer += FIXED_DT;
                }
                if (ctx.world.activeScene == yit::SceneId::EXTERIOR_CITY) {
                    yit::UpdateTraffic(ctx, audio, FIXED_DT);
                }
                accum -= FIXED_DT;
            }
            audio.UpdateDatacenterHum(ctx.world.activeScene == yit::SceneId::INTERIOR_DATACENTER,
                                      false, 0.45f, frameDt);
            yit::UpdateAndRenderIntroStory(window, ctx, assets, audio, frameDt);
            yit::UpdateAndRenderScreenFade(window, ctx, audio, frameDt);
            ctx.lastAutosaveDay = ctx.economy.dayNumber;
            window.display();
            continue;
        }

        // PLAYING screen (Admin PC & Server Schematic stay live; shops, reading menus & pause modals pause sim!)
        const bool storyReadingPause = yit::IsStoryReadingBlocking(ctx);
        const bool paused = storyReadingPause || yit::DoesModalPauseSimulation(ctx.ui.activeModal);
        const bool canMove = !paused && (ctx.ui.activeModal == yit::ActiveModal::NONE);
        const sf::Vector2f moveVec = canMove ? CollectMovementVector(ctx) : sf::Vector2f{0.0f, 0.0f};
        const bool sprintHeld = canMove && ctx.input.windowFocused &&
                                (ctx.input.IsKeyDown(ctx.settings.keys.sprint) ||
                                 ctx.input.IsKeyDown(sf::Keyboard::Key::RShift));
        const bool tickStoryOverlay = (ctx.ui.activeModal != yit::ActiveModal::PAUSE_MENU &&
                                       ctx.ui.activeModal != yit::ActiveModal::SETTINGS_MENU &&
                                       ctx.ui.activeModal != yit::ActiveModal::CONTROL_SETTINGS &&
                                       ctx.ui.activeModal != yit::ActiveModal::MINIGAME &&
                                       !yit::IsMandatoryModal(ctx.ui.activeModal));

        while (accum >= FIXED_DT) {
            if (!paused) {
                ctx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(ctx, audio, FIXED_DT);
                yit::UpdateLifeSim(ctx, audio, FIXED_DT);
                yit::UpdatePhysicalTask(ctx, audio, FIXED_DT);
                yit::UpdateTraffic(ctx, audio, FIXED_DT);
                yit::UpdateTransition(ctx, FIXED_DT);
                yit::MoveTechnicianWithSlidingAABB(ctx, moveVec, 145.0f, FIXED_DT, &audio, sprintHeld);
                yit::UpdateProgression(ctx, audio, FIXED_DT);
                yit::UpdateCampaign(ctx, audio, FIXED_DT);
            } else if (tickStoryOverlay) {
                // Keep tutorial/story typewriter & grace timer alive even over paused shops/menus!
                yit::UpdateProgression(ctx, audio, FIXED_DT);
            }
            accum -= FIXED_DT;
        }

        if (ctx.economy.dayNumber != ctx.lastAutosaveDay) {
            ctx.lastAutosaveDay = ctx.economy.dayNumber;
            yit::SaveGameToDisk(ctx);
            yit::RefreshSaveSummary(ctx.saveSummary);
        }

        audio.UpdateDatacenterHum(ctx.world.activeScene == yit::SceneId::INTERIOR_DATACENTER,
                                  ctx.server.breakerTripped, ctx.server.fanRpmRatio, frameDt, paused);
        yit::UpdateCameraAndViewport(ctx, window, frameDt);

        yit::RenderWorldScene(window, ctx, assets);
        yit::UpdateAndRenderUI(window, window, ctx, assets, audio, frameDt);
        yit::UpdateAndRenderScreenFade(window, ctx, audio, frameDt);
        if (!paused) {
            HandleWorldClicks(ctx, audio);
        }
        window.display();
    }

    audio.Unload();
    assets.UnloadAll();
    yit::ResetWorldRenderTarget();
    return 0;
}
