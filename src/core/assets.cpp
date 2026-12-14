#include "assets.hpp"
#include <SFML/Graphics/Image.hpp>
#include <cstdio>
#include <filesystem>

namespace yit {

namespace {

namespace fs = std::filesystem;

bool LoadPointTexture(const std::string& path, int expectedMultW, int expectedMultH,
                      sf::Texture& outTex, std::vector<std::string>& errors) {
    if (!fs::exists(path)) {
        errors.push_back("Missing asset file: " + path);
        return false;
    }
    sf::Texture tex;
    if (!tex.loadFromFile(path)) {
        errors.push_back("Failed to upload GPU texture: " + path);
        return false;
    }
    tex.setSmooth(TextureStyleSpec::SMOOTH_TEXTURES);
    tex.setRepeated(false);

    const sf::Vector2u sz = tex.getSize();
    if (expectedMultW > 0 && (sz.x % static_cast<unsigned int>(expectedMultW)) != 0u) {
        errors.push_back("Texture width violates TextureStyleSpec grid: " + path);
    }
    if (expectedMultH > 0 && (sz.y % static_cast<unsigned int>(expectedMultH)) != 0u) {
        errors.push_back("Texture height violates TextureStyleSpec grid: " + path);
    }

    outTex = std::move(tex);
    return true;
}

} // namespace

bool AssetPack::LoadAll(const std::string& assetRoot) {
    auditErrors.clear();
    fontLoaded = false;
    hardwareCursor.reset();

    std::string base = assetRoot;
    if (!fs::is_directory(base)) {
        if (fs::is_directory("../" + assetRoot)) {
            base = "../" + assetRoot;
        } else if (fs::is_directory("../../" + assetRoot)) {
            base = "../../" + assetRoot;
        }
    }

    bool ok = true;
    ok &= LoadPointTexture(base + "/textures/tiles/world_tileset.png",
                           TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE,
                           worldTileset, auditErrors);

    static const char* kBuildingKeys[12] = {
        "datacenter", "hospital", "market", "hardware_shop",
        "home_player", "house_b", "house_c", "apartment",
        "cafe", "bus_stop", "gazebo", "tech_loft"
    };
    for (int i = 0; i < 12; ++i) {
        ok &= LoadPointTexture(base + "/textures/buildings/" + kBuildingKeys[i] + ".png",
                               TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE,
                               buildings[static_cast<size_t>(i)], auditErrors);
    }

    ok &= LoadPointTexture(base + "/textures/vehicles/vehicles.png",
                           TextureStyleSpec::VEHICLE_CELL_SIZE, TextureStyleSpec::VEHICLE_CELL_SIZE,
                           vehiclesSheet, auditErrors);
    static const char* kVehicleKeys[6] = {
        "sedan", "taxi", "delivery_van", "city_bus", "police_car", "ambulance"
    };
    for (int i = 0; i < 6; ++i) {
        ok &= LoadPointTexture(base + "/textures/vehicles/" + kVehicleKeys[i] + ".png",
                               TextureStyleSpec::VEHICLE_CELL_SIZE, TextureStyleSpec::VEHICLE_CELL_SIZE,
                               vehicles[static_cast<size_t>(i)], auditErrors);
    }

    ok &= LoadPointTexture(base + "/textures/interiors/doors.png", TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE, doorsSheet, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/door_closed.png", TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE, doorClosed, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/door_open.png", TextureStyleSpec::TILE_SIZE, TextureStyleSpec::TILE_SIZE, doorOpen, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/overheads.png", 128, 64, overheadsSheet, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/fan_shroud.png", 64, 48, coolingShroud, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/fan_blades.png", 21, 21, coolingBlade, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/hvac_shroud.png", 32, 32, hvacShroud, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/rack_base.png", 64, 64, rackBase, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/cluster_slot.png", 32, 16, clusterSlot, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/req_packet.png", 16, 16, reqPacket, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/tok_packet.png", 16, 16, tokPacket, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/out_packet.png", 16, 16, outPacket, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/props_atlas.png", TextureStyleSpec::PROP_CELL_SIZE, TextureStyleSpec::PROP_CELL_SIZE, propsAtlas, auditErrors);

    for (int i = 0; i < 47; ++i) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "prop_%02d.png", i);
        ok &= LoadPointTexture(base + "/textures/interiors/props/" + buf,
                               TextureStyleSpec::PROP_CELL_SIZE, TextureStyleSpec::PROP_CELL_SIZE,
                               props[static_cast<size_t>(i)], auditErrors);
    }

    ok &= LoadPointTexture(base + "/textures/characters/player_idle.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, playerIdle, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/player_walking.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, playerWalk, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/player_actions.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, playerActions, auditErrors);
    for (int i = 0; i < 6; ++i) {
        ok &= LoadPointTexture(base + "/textures/characters/player_" + std::to_string(i) + "_idle.png",
                               TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE,
                               playerIdleVariants[static_cast<size_t>(i)], auditErrors);
        ok &= LoadPointTexture(base + "/textures/characters/player_" + std::to_string(i) + "_walking.png",
                               TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE,
                               playerWalkVariants[static_cast<size_t>(i)], auditErrors);
        ok &= LoadPointTexture(base + "/textures/characters/player_" + std::to_string(i) + "_actions.png",
                               TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE,
                               playerActionVariants[static_cast<size_t>(i)], auditErrors);
        ok &= LoadPointTexture(base + "/textures/portraits/portrait_player_" + std::to_string(i) + ".png",
                               64, 64, playerPortraits[static_cast<size_t>(i)], auditErrors);
    }
    ok &= LoadPointTexture(base + "/textures/portraits/portrait_boss.png", 64, 64, portraitBoss, auditErrors);
    ok &= LoadPointTexture(base + "/textures/portraits/portrait_family.png", 64, 64, portraitFamily, auditErrors);
    for (int i = 0; i < 4; ++i) {
        ok &= LoadPointTexture(base + "/textures/portraits/portrait_spouse_" + std::to_string(i) + ".png",
                               64, 64, spousePortraits[static_cast<size_t>(i)], auditErrors);
    }
    ok &= LoadPointTexture(base + "/textures/portraits/portrait_doctor.png", 64, 64, portraitDoctor, auditErrors);
    ok &= LoadPointTexture(base + "/textures/portraits/portrait_clerk.png", 64, 64, portraitClerk, auditErrors);
    ok &= LoadPointTexture(base + "/textures/portraits/portrait_hacker.png", 64, 64, portraitHacker, auditErrors);

    ok &= LoadPointTexture(base + "/textures/minigames/fan_board.png", 320, 224, mgFanBoard, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/fan_rotor.png", 64, 64, mgFanRotor, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/dust_clumps.png", 32, 32, mgDustClumps, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/air_nozzle.png", 48, 48, mgAirNozzle, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/pcb_board.png", 320, 224, mgPcbBoard, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/pcb_tiles.png", 32, 32, mgPcbTiles, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/breaker_lever.png", 48, 48, mgBreakerLever, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/mobo_board.png", 320, 224, mgMoboBoard, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/silicon_chip.png", 96, 96, mgSiliconChip, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/oscilloscope.png", 256, 64, mgOscilloscope, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/cyber_board.png", 320, 224, mgCyberBoard, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/cyber_nodes.png", 48, 48, mgCyberNodes, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/fx_sprites.png", 32, 32, mgFxSprites, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/paste_board.png", 320, 224, mgPasteBoard, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/paste_syringe.png", 48, 48, mgPasteSyringe, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/paste_blobs.png", 32, 32, mgPasteBlobs, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/heatsink_plate.png", 128, 128, mgHeatsinkPlate, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/cable_board.png", 320, 224, mgCableBoard, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/cable_plugs.png", 32, 32, mgCablePlugs, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/cook_board.png", 320, 224, mgCookBoard, auditErrors);
    ok &= LoadPointTexture(base + "/textures/minigames/cook_sprites.png", 48, 48, mgCookSprites, auditErrors);

    ok &= LoadPointTexture(base + "/textures/interiors/fountain_anim.png", 64, 64, fountainAnim, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/ambient_critters.png", 32, 32, ambientCritters, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/umbrella_overlay.png", 32, 32, umbrellaOverlay, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/world_fx_sprites.png", 32, 32, worldFxSprites, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/weather_sprites.png", 32, 32, weatherSprites, auditErrors);
    ok &= LoadPointTexture(base + "/textures/interiors/light_halo.png", 64, 64, lightHalo, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_cat.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcCat, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/status_icons.png", 32, 32, uiStatusIcons, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_family_idle.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcFamilyIdle, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_family_walking.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcFamilyWalk, auditErrors);
    for (int i = 0; i < 4; ++i) {
        ok &= LoadPointTexture(base + "/textures/characters/npc_spouse_" + std::to_string(i) + "_idle.png",
                               TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE,
                               spouseIdleVariants[static_cast<size_t>(i)], auditErrors);
        ok &= LoadPointTexture(base + "/textures/characters/npc_spouse_" + std::to_string(i) + "_walking.png",
                               TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE,
                               spouseWalkVariants[static_cast<size_t>(i)], auditErrors);
    }
    ok &= LoadPointTexture(base + "/textures/characters/npc_doctor.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcDoctor, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_doctor_walking.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcDoctorWalk, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_clerk.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcClerk, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_clerk_walking.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcClerkWalk, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_boss.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcBoss, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_boss_walking.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcBossWalk, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_marcus_idle.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcMarcusIdle, auditErrors);
    ok &= LoadPointTexture(base + "/textures/characters/npc_marcus_walking.png", TextureStyleSpec::CHARACTER_FRAME_SIZE, TextureStyleSpec::CHARACTER_FRAME_SIZE, npcMarcusWalk, auditErrors);
    for (int i = 0; i < 5; ++i) {
        ok &= LoadPointTexture(base + "/textures/characters/npc_ped_" + std::to_string(i) + ".png",
                               TextureStyleSpec::CHARACTER_FRAME_SIZE,
                               TextureStyleSpec::CHARACTER_FRAME_SIZE,
                               npcPedestrians[static_cast<size_t>(i)], auditErrors);
    }

    ok &= LoadPointTexture(base + "/textures/ui/title_logo.png", 360, 120, uiTitleLogo, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/panel_frame.png", 48, 48, uiPanelFrame, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/dialogue.png", 80, 48, uiDialogue, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/nameplate.png", 48, 16, uiNameplate, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/button_normal.png", 64, 28, uiBtnNormal, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/button_hover.png", 64, 28, uiBtnHover, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/button_pressed.png", 64, 28, uiBtnPressed, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/button_disabled.png", 64, 28, uiBtnDisabled, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/tab_selected.png", 56, 22, uiTabSelected, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/tab_unselected.png", 56, 22, uiTabUnselected, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/progress_bg.png", 72, 16, uiProgressBg, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/progress_fill.png", 72, 16, uiProgressFill, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/slot_normal.png", 32, 32, uiSlotNormal, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/slot_hover.png", 32, 32, uiSlotHover, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/slot_selected.png", 32, 32, uiSlotSelected, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/checkbox_checked.png", 16, 16, uiCheckboxChecked, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/checkbox_unchecked.png", 16, 16, uiCheckboxUnchecked, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/slider_track.png", 72, 18, uiSliderTrack, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/slider_grabber.png", 28, 28, uiSliderGrabber, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/ui_icons.png", 32, 32, uiIcons, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/food_items.png", 48, 48, foodItems, auditErrors);
    ok &= LoadPointTexture(base + "/textures/ui/item_cards.png", 64, 64, itemCards, auditErrors);

    const std::string cursorPath = base + "/textures/ui/cursor_pixel.png";
    ok &= LoadPointTexture(cursorPath, 24, 24, uiCursor, auditErrors);
    if (fs::exists(cursorPath)) {
        sf::Image cursorImg;
        if (cursorImg.loadFromFile(cursorPath)) {
            hardwareCursor = sf::Cursor::createFromPixels(cursorImg.getPixelsPtr(), cursorImg.getSize(), {1u, 1u});
        }
    }

    const std::string appIconPath = base + "/textures/ui/app_icon.png";
    if (fs::exists(appIconPath)) {
        if (!appIcon.loadFromFile(appIconPath)) {
            auditErrors.push_back("Failed to load window icon: " + appIconPath);
            ok = false;
        }
    } else {
        auditErrors.push_back("Missing window icon: " + appIconPath);
        ok = false;
    }

    const std::string fontPath = base + "/fonts/Mallowbun.ttf";
    if (fs::exists(fontPath)) {
        if (pixelFont.openFromFile(fontPath)) {
            pixelFont.setSmooth(TextureStyleSpec::SMOOTH_TEXTURES);
            fontLoaded = true;
        } else {
            auditErrors.push_back("Failed to load pixel font Mallowbun.ttf.");
            ok = false;
        }
    } else {
        auditErrors.push_back("Missing font: " + fontPath);
        ok = false;
    }

    shadersLoaded = false;
    if (sf::Shader::isAvailable()) {
        const std::string postPath = base + "/shaders/world_post.frag";
        const std::string folPath = base + "/shaders/foliage_water.frag";
        if (fs::exists(postPath) && fs::exists(folPath)) {
            const bool postOk = shaderWorldPost.loadFromFile(postPath, sf::Shader::Type::Fragment);
            const bool folOk = shaderFoliage.loadFromFile(folPath, sf::Shader::Type::Fragment);
            shadersLoaded = postOk && folOk;
        }
    }

    loaded = ok && auditErrors.empty();
    return loaded;
}

void AssetPack::UnloadAll() {
    worldTileset = sf::Texture{};
    doorsSheet = sf::Texture{};
    doorClosed = sf::Texture{};
    doorOpen = sf::Texture{};
    vehiclesSheet = sf::Texture{};
    buildings25d = sf::Texture{};
    propsAtlas = sf::Texture{};
    overheadsSheet = sf::Texture{};
    coolingShroud = sf::Texture{};
    coolingBlade = sf::Texture{};
    hvacShroud = sf::Texture{};
    rackBase = sf::Texture{};
    clusterSlot = sf::Texture{};
    reqPacket = sf::Texture{};
    tokPacket = sf::Texture{};
    outPacket = sf::Texture{};

    for (auto& b : buildings) b = sf::Texture{};
    for (auto& v : vehicles) v = sf::Texture{};
    for (auto& p : props) p = sf::Texture{};

    playerIdle = sf::Texture{};
    playerWalk = sf::Texture{};
    playerActions = sf::Texture{};
    for (auto& t : playerIdleVariants) t = sf::Texture{};
    for (auto& t : playerWalkVariants) t = sf::Texture{};
    for (auto& t : playerActionVariants) t = sf::Texture{};
    for (auto& t : playerPortraits) t = sf::Texture{};
    portraitBoss = sf::Texture{};
    portraitFamily = sf::Texture{};
    for (auto& t : spousePortraits) t = sf::Texture{};
    portraitDoctor = sf::Texture{};
    portraitClerk = sf::Texture{};
    portraitHacker = sf::Texture{};
    mgFanBoard = sf::Texture{};
    mgFanRotor = sf::Texture{};
    mgDustClumps = sf::Texture{};
    mgAirNozzle = sf::Texture{};
    mgPcbBoard = sf::Texture{};
    mgPcbTiles = sf::Texture{};
    mgBreakerLever = sf::Texture{};
    mgMoboBoard = sf::Texture{};
    mgSiliconChip = sf::Texture{};
    mgOscilloscope = sf::Texture{};
    mgCyberBoard = sf::Texture{};
    mgCyberNodes = sf::Texture{};
    mgFxSprites = sf::Texture{};
    mgPasteBoard = sf::Texture{};
    mgPasteSyringe = sf::Texture{};
    mgPasteBlobs = sf::Texture{};
    mgHeatsinkPlate = sf::Texture{};
    mgCableBoard = sf::Texture{};
    mgCablePlugs = sf::Texture{};
    mgCookBoard = sf::Texture{};
    mgCookSprites = sf::Texture{};
    fountainAnim = sf::Texture{};
    ambientCritters = sf::Texture{};
    umbrellaOverlay = sf::Texture{};
    worldFxSprites = sf::Texture{};
    weatherSprites = sf::Texture{};
    lightHalo = sf::Texture{};
    npcCat = sf::Texture{};
    uiStatusIcons = sf::Texture{};
    shadersLoaded = false;
    npcFamilyIdle = sf::Texture{};
    npcFamilyWalk = sf::Texture{};
    for (auto& t : spouseIdleVariants) t = sf::Texture{};
    for (auto& t : spouseWalkVariants) t = sf::Texture{};
    npcDoctor = sf::Texture{};
    npcDoctorWalk = sf::Texture{};
    npcClerk = sf::Texture{};
    npcClerkWalk = sf::Texture{};
    npcBoss = sf::Texture{};
    npcBossWalk = sf::Texture{};
    npcMarcusIdle = sf::Texture{};
    npcMarcusWalk = sf::Texture{};
    for (auto& ped : npcPedestrians) ped = sf::Texture{};

    uiTitleLogo = sf::Texture{};
    uiPanelFrame = sf::Texture{};
    uiDialogue = sf::Texture{};
    uiNameplate = sf::Texture{};
    uiBtnNormal = sf::Texture{};
    uiBtnHover = sf::Texture{};
    uiBtnPressed = sf::Texture{};
    uiBtnDisabled = sf::Texture{};
    uiTabSelected = sf::Texture{};
    uiTabUnselected = sf::Texture{};
    uiProgressBg = sf::Texture{};
    uiProgressFill = sf::Texture{};
    uiSlotNormal = sf::Texture{};
    uiSlotHover = sf::Texture{};
    uiSlotSelected = sf::Texture{};
    uiCheckboxChecked = sf::Texture{};
    uiCheckboxUnchecked = sf::Texture{};
    uiSliderTrack = sf::Texture{};
    uiSliderGrabber = sf::Texture{};
    uiIcons = sf::Texture{};
    foodItems = sf::Texture{};
    itemCards = sf::Texture{};
    uiCursor = sf::Texture{};

    pixelFont = sf::Font{};
    fontLoaded = false;
    hardwareCursor.reset();
    appIcon = sf::Image{};
    loaded = false;
}

} // namespace yit
