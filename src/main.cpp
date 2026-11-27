#include "assets.hpp"
#include "audio.hpp"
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
    if (ctx.input.IsKeyDown(sf::Keyboard::Key::A) || ctx.input.IsKeyDown(sf::Keyboard::Key::Left))  dir.x -= 1.0f;
    if (ctx.input.IsKeyDown(sf::Keyboard::Key::D) || ctx.input.IsKeyDown(sf::Keyboard::Key::Right)) dir.x += 1.0f;
    if (ctx.input.IsKeyDown(sf::Keyboard::Key::W) || ctx.input.IsKeyDown(sf::Keyboard::Key::Up))    dir.y -= 1.0f;
    if (ctx.input.IsKeyDown(sf::Keyboard::Key::S) || ctx.input.IsKeyDown(sf::Keyboard::Key::Down))  dir.y += 1.0f;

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
        audio.PlayClick();
    }

    if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape)) {
        if (ctx.ui.activeModal == yit::ActiveModal::MINIGAME) {
            yit::CancelActiveMinigame(ctx);
            audio.PlayClick();
            return;
        } else if (ctx.ui.activeModal != yit::ActiveModal::NONE) {
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            audio.PlayClick();
        } else if (ctx.tech.isPerformingTask) {
            ctx.tech.isPerformingTask = false;
            ctx.tech.taskProgress = 0.0f;
            ctx.tech.activeTaskAction = yit::InteractAction::NONE;
        } else if (ctx.appScreen == yit::AppScreen::PLAYING) {
            ctx.ui.activeModal = yit::ActiveModal::PAUSE_MENU;
            audio.PlayClick();
        }
    }

    if (ctx.appScreen != yit::AppScreen::PLAYING || ctx.ui.activeModal == yit::ActiveModal::MINIGAME) {
        return;
    }

    if (ctx.transition.inputLocked || ctx.transition.phase != yit::TransitionPhase::NONE) {
        return;
    }

    if (ctx.input.IsKeyPressed(sf::Keyboard::Key::M)) {
        ctx.ui.activeModal = (ctx.ui.activeModal == yit::ActiveModal::FAMILY_PHONE)
                             ? yit::ActiveModal::NONE : yit::ActiveModal::FAMILY_PHONE;
        ctx.economy.unreadPhoneAlert = false;
        audio.PlayClick();
    } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::T)) {
        ctx.ui.activeModal = (ctx.ui.activeModal == yit::ActiveModal::ACHIEVEMENTS)
                             ? yit::ActiveModal::NONE : yit::ActiveModal::ACHIEVEMENTS;
        audio.PlayClick();
    } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::G)) {
        ctx.ui.activeModal = (ctx.ui.activeModal == yit::ActiveModal::GEAR_INVENTORY)
                             ? yit::ActiveModal::NONE : yit::ActiveModal::GEAR_INVENTORY;
        audio.PlayClick();
    } else if (ctx.input.IsKeyPressed(sf::Keyboard::Key::H) || ctx.input.IsKeyPressed(sf::Keyboard::Key::F1)) {
        ctx.ui.activeModal = (ctx.ui.activeModal == yit::ActiveModal::HELP_CONTROLS)
                             ? yit::ActiveModal::NONE : yit::ActiveModal::HELP_CONTROLS;
        audio.PlayClick();
    }

    if (ctx.progression.chatActive &&
        (ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) || ctx.input.enterPressed)) {
        yit::DismissActiveStoryChat(ctx.progression);
        audio.PlayClick();
        return;
    }

    if (ctx.ui.activeModal == yit::ActiveModal::NONE) {
        if (ctx.input.IsKeyPressed(sf::Keyboard::Key::E) || ctx.input.IsKeyPressed(sf::Keyboard::Key::Space)) {
            yit::TriggerInteraction(ctx, audio);
        }
    }
}

void HandleWorldClicks(yit::GameContext& ctx, const yit::AudioBank& audio) {
    if (!ctx.input.windowFocused || ctx.input.uiConsumedClick) return;
    if (ctx.transition.inputLocked || ctx.transition.phase != yit::TransitionPhase::NONE) return;
    if (ctx.ui.activeModal != yit::ActiveModal::NONE) return;
    if (!ctx.input.mouseLeftReleased) return;

    const sf::Vector2f mScreen = ctx.input.mouseScreenPos;
    const bool inTopBar = (mScreen.y < 108.0f);
    const bool inBottomDock = (mScreen.y > static_cast<float>(ctx.screenHeight) - 64.0f &&
                               mScreen.x > static_cast<float>(ctx.screenWidth) - 600.0f);
    if (!inTopBar && !inBottomDock) {
        const sf::Vector2f mWorld = yit::ScreenToWorldExact(ctx, mScreen);
        yit::TriggerInteractionAtPoint(ctx, mWorld, audio, 72.0f);
    }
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
            const bool activeHitTriggers = (ctx.transition.phase != yit::TransitionPhase::NONE) &&
                                           (std::abs((180.0 - ctx.economy.personalMoney) - 35.0) < 0.01);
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
                                 (tctx.smoothCamTarget.x > 1800.0f) && (maxJump < 4.0f);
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

            // Simulate an active 90s Mid shift -> Company & Performance-driven Personal cash grow cleanly!
            const double startCorpMid = mCtx.economy.companyMoney;
            const double startPersMid = mCtx.economy.personalMoney;
            yit::RecordPlayerAction(mCtx, 45.0f);
            yit::RecordPlayerAction(mCtx, 45.0f);
            for (int f = 0; f < 92 * 60; ++f) {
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
        {
            yit::GameContext idleCtx = ctx;
            idleCtx.profile.difficulty = yit::DifficultyLevel::MID;
            yit::ApplyCharacterStartingPerk(idleCtx);
            idleCtx.server.hackerCooldownTimer = 999.0f;
            const double startPersIdle = idleCtx.economy.personalMoney;
            for (int f = 0; f < 92 * 60; ++f) {
                idleCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(idleCtx, audio, FIXED_DT);
                yit::UpdateLifeSim(idleCtx, audio, FIXED_DT);
            }
            const bool idleZeroPay = (std::abs(idleCtx.economy.personalMoney - startPersIdle) < 0.001) &&
                                     (idleCtx.economy.lastShiftGrade == 'F') &&
                                     (idleCtx.economy.lastShiftPayout == 0.0);

            // Now perform S-Rank active shift work -> earns scaled personal payout!
            yit::RecordPlayerAction(idleCtx, 50.0f);
            yit::RecordPlayerAction(idleCtx, 45.0f);
            for (int f = 0; f < 92 * 60; ++f) {
                idleCtx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateServerSim(idleCtx, audio, FIXED_DT);
                yit::UpdateLifeSim(idleCtx, audio, FIXED_DT);
            }
            const bool activePaid = (idleCtx.economy.personalMoney > startPersIdle + 35.0) &&
                                    (idleCtx.economy.lastShiftGrade == 'S');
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
            spCtx.tech.pos = {19.5f * 32.0f, 22.4f * 32.0f};
            spCtx.tech.stamina = 100.0f;
            spCtx.tech.sprintExhaustTimer = 0.0f;
            const float x0 = spCtx.tech.pos.x;
            for (int f = 0; f < 30; ++f) {
                spCtx.simTime += static_cast<double>(FIXED_DT);
                yit::MoveTechnicianWithSlidingAABB(spCtx, {1.0f, 0.0f}, 145.0f, FIXED_DT, &audio, false);
            }
            const float walkDx = spCtx.tech.pos.x - x0;

            spCtx.tech.pos = {19.5f * 32.0f, 22.4f * 32.0f};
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

                // Wait for courier delivery (4.0s) -> lands on Drop Mat!
                for (int f = 0; f < 240; ++f) {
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

        // Verify Coordinate round-trip
        const sf::Vector2f originWorld = {19.5f * 32.0f, 22.4f * 32.0f};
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
            std::fprintf(rf, "SMOKE_V23=perfPayNoIdle:%d hackerBreach:%d minigamesAll4:%d\n",
                         perfPayNoIdlePass ? 1 : 0, hackerBreachPass ? 1 : 0, minigamesAll4Pass ? 1 : 0);
            std::fprintf(rf, "SMOKE_V24=shaders:%d sprint:%d weather:%d newMinigames:%d tickets:%d catFntBus:%d critters:%zu\n",
                         shadersLoadedPass ? 1 : 0, sprintStaminaPass ? 1 : 0, weatherDayNightPass ? 1 : 0,
                         minigamesNew3Pass ? 1 : 0, helpdeskTicketPass ? 1 : 0, catFountainBusPass ? 1 : 0,
                         ctx.world.critters.size());
            std::fprintf(rf, "SMOKE_V25_DELIVERY_MINIGAMES=%d\n", deliveryInstallFlowPass ? 1 : 0);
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
            ctx.saveSummary = {true, 1, "Riley", "NEXUS LABS", yit::DifficultyLevel::MID, 3, 640.0, 225.0};
            ctx.appScreen = yit::AppScreen::TITLE_MENU;
            ctx.ui.activeModal = yit::ActiveModal::NONE;
            yit::UpdateAndRenderTitleMenu(rt, window, ctx, assets, audio, 0.4f);
            saveRt("qa_00a_title_menu.png");

            // 0B. Character Select & Registration Screen (6 Detailed Technicians + Junior/Mid/Senior Difficulty)
            ctx.profile = {1, "Riley", "NEXUS LABS", yit::DifficultyLevel::MID};
            ctx.appScreen = yit::AppScreen::CHAR_SELECT;
            yit::UpdateAndRenderCharSelect(rt, ctx, assets, audio, 0.5f);
            saveRt("qa_00b_char_select.png");

            // 0C. Intro Story Cutscene — Beat 0 (Monochrome Apartment Flashback + Portrait Dialogue)
            yit::InitIntroStory(ctx);
            ctx.appScreen = yit::AppScreen::INTRO_STORY;
            ctx.intro.beatIdx = 0;
            ctx.intro.lineIdx = 0;
            ctx.intro.beatTimer = 1.5f;
            ctx.intro.lineTimer = 1.5f;
            ctx.intro.typewriterChars = 200.0f;
            yit::UpdateAndRenderIntroStory(rt, ctx, assets, audio, FIXED_DT);
            saveRt("qa_00c_intro_flashback.png");

            // 0D. Intro Story Cutscene — Beat 2 Line 1 (Golden Comic-Ray Spotlight Finale!)
            ctx.intro.beatIdx = 2;
            ctx.intro.lineIdx = 1;
            ctx.intro.beatTimer = 1.2f;
            ctx.intro.lineTimer = 1.2f;
            ctx.intro.spotlightTimer = 0.6f;
            ctx.intro.typewriterChars = 250.0f;
            ctx.intro.fanfarePlayed = true;
            yit::UpdateAndRenderIntroStory(rt, ctx, assets, audio, FIXED_DT);
            saveRt("qa_00d_intro_spotlight.png");

            // Restore Playing baseline for world QA shots (using default Alex variant 0)
            ctx.profile = {0, "Alex", "NEXUS LABS", yit::DifficultyLevel::MID};
            yit::InitProgression(ctx.progression);
            ctx.appScreen = yit::AppScreen::PLAYING;
            ctx.targetZoom = yit::TextureStyleSpec::DEFAULT_USER_ZOOM;
            ctx.smoothZoom = ctx.targetZoom;

            // 1. Redesigned NW Tech Campus: AI Datacenter HQ, Volt & Fin Hardware & Outdoor Fiber Box
            ctx.world.activeScene = yit::SceneId::EXTERIOR_CITY;
            ctx.world.timeOfDay01 = 0.42f; // Bright sunlit morning
            ctx.world.weather = yit::WorldState::WeatherKind::CLEAR;
            ctx.world.weatherRainBlend = 0.0f;
            ctx.world.weatherHeatBlend = 0.0f;
            ctx.tech.pos = {22.5f * 32.0f, 22.6f * 32.0f};
            ctx.tech.facing = yit::FacingDir::EAST;
            ctx.smoothCamTarget = {23.0f * 32.0f, 20.5f * 32.0f};
            capture("qa_01_exterior_datacenter_park.png");

            // 2. Redesigned SE Grand Fountain Park, Animated Koi Pond & Metro Urgent Care Hospital
            ctx.tech.pos = {63.5f * 32.0f, 47.5f * 32.0f};
            ctx.tech.facing = yit::FacingDir::WEST;
            ctx.smoothCamTarget = {63.0f * 32.0f, 46.5f * 32.0f};
            capture("qa_02_exterior_intersection_clinic.png");

            // 3. Redesigned NE Maplewood Family Neighborhood & Community Orchard
            ctx.tech.pos = {62.0f * 32.0f, 22.5f * 32.0f};
            ctx.tech.facing = yit::FacingDir::SOUTH;
            ctx.smoothCamTarget = {63.0f * 32.0f, 20.5f * 32.0f};
            capture("qa_03_exterior_residential_yards.png");

            // 3B. Redesigned SW Commercial Square: ByteMart, Artisan Cafe Patio & Metro Bus Stop
            ctx.tech.pos = {26.0f * 32.0f, 46.0f * 32.0f};
            ctx.tech.facing = yit::FacingDir::SOUTH;
            ctx.smoothCamTarget = {25.5f * 32.0f, 44.5f * 32.0f};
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
            ctx.minigame.cyberGrid[2] = {2, 2.4f, 3.3f};
            ctx.minigame.cyberGrid[5] = {1, 2.5f, 3.0f};
            ctx.minigame.cyberGrid[7] = {2, 1.9f, 3.3f};
            ctx.minigame.cyberGrid[9] = {3, 0.4f, 0.42f};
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
                             deliveryInstallFlowPass &&
                             roundTripErr < 0.01f;
        audio.Unload();
        assets.UnloadAll();
        window.close();
        return allPass ? 0 : 3;
    }

    // Interactive Boot: Start cleanly on the animated Title Menu!
    ctx.appScreen = yit::AppScreen::TITLE_MENU;
    ctx.ui.toastTimer = 0.0f;
    ctx.ui.toastText.clear();

    constexpr float FIXED_DT = 1.0f / 60.0f;
    float accum = 0.0f;
    int lastAutosaveDay = ctx.economy.dayNumber;
    sf::Clock frameClock;

    while (window.isOpen()) {
        const float frameDt = std::min(0.05f, frameClock.restart().asSeconds());
        accum += frameDt;

        ctx.input.PollEvents(window);
        if (ctx.input.closeRequested || ctx.quitRequested) {
            window.close();
            break;
        }

        HandleHotkeys(ctx, window, assets, audio);

        // Live music, breach pulse & rain ambiance sync across all AppScreens
        const bool isRainingOut = (ctx.world.activeScene == yit::SceneId::EXTERIOR_CITY) &&
                                  (ctx.world.weather == yit::WorldState::WeatherKind::RAIN ||
                                   ctx.world.weather == yit::WorldState::WeatherKind::GRID_STORM);
        audio.UpdateMusic(ctx.appScreen, ctx.settings.bgmVolume, ctx.settings.sfxVolume, frameDt,
                          ctx.server.hackerBreachActive,
                          ctx.world.activeScene == yit::SceneId::INTERIOR_HOME,
                          isRainingOut);

        if (ctx.appScreen == yit::AppScreen::TITLE_MENU) {
            while (accum >= FIXED_DT) {
                ctx.simTime += static_cast<double>(FIXED_DT);
                yit::UpdateTraffic(ctx, audio, FIXED_DT);
                accum -= FIXED_DT;
            }
            audio.UpdateDatacenterHum(false, false, 0.0f, frameDt);
            yit::UpdateAndRenderTitleMenu(window, window, ctx, assets, audio, frameDt);
            window.display();
            continue;
        }

        if (ctx.appScreen == yit::AppScreen::CHAR_SELECT) {
            accum = 0.0f;
            audio.UpdateDatacenterHum(false, false, 0.0f, frameDt);
            yit::UpdateAndRenderCharSelect(window, ctx, assets, audio, frameDt);
            window.display();
            continue;
        }

        if (ctx.appScreen == yit::AppScreen::INTRO_STORY) {
            while (accum >= FIXED_DT) {
                ctx.simTime += static_cast<double>(FIXED_DT);
                if (ctx.world.activeScene == yit::SceneId::EXTERIOR_CITY) {
                    yit::UpdateTraffic(ctx, audio, FIXED_DT);
                }
                accum -= FIXED_DT;
            }
            audio.UpdateDatacenterHum(ctx.world.activeScene == yit::SceneId::INTERIOR_DATACENTER,
                                      false, 0.45f, frameDt);
            yit::UpdateAndRenderIntroStory(window, ctx, assets, audio, frameDt);
            lastAutosaveDay = ctx.economy.dayNumber;
            window.display();
            continue;
        }

        // PLAYING screen (pause simulation cleanly when Pause, Settings, or interactive Minigame modal is open)
        const bool paused = (ctx.ui.activeModal == yit::ActiveModal::PAUSE_MENU ||
                             ctx.ui.activeModal == yit::ActiveModal::SETTINGS_MENU ||
                             ctx.ui.activeModal == yit::ActiveModal::MINIGAME);
        const sf::Vector2f moveVec = paused ? sf::Vector2f{0.0f, 0.0f} : CollectMovementVector(ctx);
        const bool sprintHeld = !paused && ctx.input.windowFocused &&
                                (ctx.input.IsKeyDown(sf::Keyboard::Key::LShift) ||
                                 ctx.input.IsKeyDown(sf::Keyboard::Key::RShift));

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
            }
            accum -= FIXED_DT;
        }

        if (ctx.economy.dayNumber != lastAutosaveDay) {
            lastAutosaveDay = ctx.economy.dayNumber;
            yit::SaveGameToDisk(ctx);
            yit::RefreshSaveSummary(ctx.saveSummary);
        }

        audio.UpdateDatacenterHum(!paused && ctx.world.activeScene == yit::SceneId::INTERIOR_DATACENTER,
                                  ctx.server.breakerTripped, ctx.server.fanRpmRatio, frameDt);
        yit::UpdateCameraAndViewport(ctx, window, frameDt);

        yit::RenderWorldScene(window, ctx, assets);
        yit::UpdateAndRenderUI(window, window, ctx, assets, audio, frameDt);
        if (!paused) {
            HandleWorldClicks(ctx, audio);
        }
        window.display();
    }

    audio.Unload();
    assets.UnloadAll();
    return 0;
}
