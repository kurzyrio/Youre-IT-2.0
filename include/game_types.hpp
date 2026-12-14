#pragma once

#include "input.hpp"
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace yit {

// ============================================================================
// PHASE 0 LOCKED SPECIFICATION: TextureStyleSpec
// Derived strictly from the 5 audited sample packs + reference UI assets.
// ============================================================================
struct TextureStyleSpec {
    static constexpr int TILE_SIZE = 32;
    static constexpr int CHARACTER_FRAME_SIZE = 48;
    static constexpr int VEHICLE_CELL_SIZE = 80;
    static constexpr int BUILDING_CELL_W = 512;
    static constexpr int BUILDING_CELL_H = 288;
    static constexpr int PROP_CELL_SIZE = 64;
    static constexpr int OUTLINE_THICKNESS_PX = 1;
    static constexpr bool REQUIRE_BINARY_ALPHA = true;
    static constexpr bool SMOOTH_TEXTURES = false; // Nearest-neighbor point filtering
    static constexpr float MIN_USER_ZOOM = 1.35f;
    static constexpr float MAX_USER_ZOOM = 2.40f;
    static constexpr float DEFAULT_USER_ZOOM = 1.75f;

    // Canonical surface palettes measured from Phase 0 sample assets
    static constexpr sf::Color OUTLINE_PLUM   = {43, 26, 36, 255};   // #2B1A24 GUI-Sample
    static constexpr sf::Color OUTLINE_MAROON = {94, 34, 38, 255};   // #5E2226 TextureStyleSample
    static constexpr sf::Color OUTLINE_WOOD   = {62, 14, 14, 255};   // #3E0E0E anotherreference
    static constexpr sf::Color OUTLINE_STEEL  = {26, 28, 34, 255};   // #1A1C22 thirdangle

    static constexpr sf::Color UI_PARCHMENT   = {251, 236, 203, 255};// #FBECCB
    static constexpr sf::Color UI_PARCHMENT_HI= {252, 241, 216, 255};// #FCF1D8
    static constexpr sf::Color UI_MAHOGANY    = {139, 74, 47, 255};  // #8B4A2F
    static constexpr sf::Color UI_CARAMEL     = {185, 111, 60, 255}; // #B96F3C
    static constexpr sf::Color UI_AMBER_BTN   = {221, 154, 85, 255}; // #DD9A55
    static constexpr sf::Color UI_CORAL_HOVER = {245, 155, 130, 255};
    static constexpr sf::Color UI_JAM_RED     = {184, 58, 59, 255};  // #B83A3B
    static constexpr sf::Color UI_INK         = {43, 26, 36, 255};   // #2B1A24

    // Server schematic palette (reference_server_ui.jpg)
    static constexpr sf::Color SCHEM_BG       = {7, 11, 14, 255};
    static constexpr sf::Color SCHEM_GRID     = {17, 27, 33, 255};
    static constexpr sf::Color SCHEM_CARD     = {20, 30, 36, 255};
    static constexpr sf::Color SCHEM_BORDER   = {41, 58, 68, 255};
    static constexpr sf::Color SCHEM_GREEN    = {46, 213, 115, 255};
    static constexpr sf::Color SCHEM_BLUE     = {56, 189, 248, 255};
    static constexpr sf::Color SCHEM_AMBER    = {245, 158, 11, 255};
    static constexpr sf::Color SCHEM_VIOLET   = {167, 139, 250, 255};
    static constexpr sf::Color SCHEM_HEAT     = {251, 146, 60, 255};
    static constexpr sf::Color SCHEM_RED      = {239, 68, 68, 255};
    static constexpr sf::Color SCHEM_TAB_CYAN = {127, 231, 242, 255};
};

// ============================================================================
// SCENE & ZONE DEFINITIONS
// ============================================================================
enum class SceneId : int {
    EXTERIOR_CITY = 0,
    INTERIOR_DATACENTER = 1,
    INTERIOR_CLINIC = 2,
    INTERIOR_RETAIL_DINER = 3,
    INTERIOR_HOME = 4,
    INTERIOR_HARDWARE_SHOP = 5
};

enum class FacingDir : int {
    EAST = 0,
    WEST = 1,
    SOUTH = 2,
    NORTH = 3
};

enum class TransitionPhase : int {
    NONE = 0,
    FADE_OUT = 1,
    SWAP_SCENE = 2,
    FADE_IN = 3
};

struct TransitionState {
    TransitionPhase phase = TransitionPhase::NONE;
    float alpha = 0.0f;
    float speed = 3.2f; // ~0.31s fade-out and ~0.31s fade-in
    SceneId targetScene = SceneId::EXTERIOR_CITY;
    sf::Vector2f targetSpawnPos = {0.0f, 0.0f};
    FacingDir targetFacing = FacingDir::SOUTH;
    bool inputLocked = false;
    bool medicalWarp = false;
    float medicalFeeDeducted = 0.0f;
    std::string arrivalDialogue;
};

// ============================================================================
// WORLD ENTITIES: DOORS, PROPS, VEHICLES, NPCS
// ============================================================================
enum class DoorStyle : int {
    COMMERCIAL_STEEL = 0,
    CLINIC_GLASS = 1,
    RETAIL_WOOD = 2,
    RESIDENTIAL_OAK = 3
};

enum class DoorOrientation : int {
    HORIZONTAL = 0, // Sits inside an E-W wall
    VERTICAL = 1    // Sits inside an N-S wall
};

struct DoorEntity {
    int id = 0;
    SceneId scene = SceneId::EXTERIOR_CITY;
    int tileX = 0;
    int tileY = 0;
    DoorStyle style = DoorStyle::COMMERCIAL_STEEL;
    DoorOrientation orientation = DoorOrientation::HORIZONTAL;
    bool isOpen = false;
    float openAnim01 = 0.0f; // Smooth 0 (closed) -> 1 (open) door animation
    bool isScenePortal = false;
    SceneId destScene = SceneId::EXTERIOR_CITY;
    sf::Vector2f destSpawnTile = {0.0f, 0.0f};
    FacingDir destFacing = FacingDir::SOUTH;
    std::string label;

    sf::FloatRect GetBounds() const {
        return {
            {static_cast<float>(tileX * TextureStyleSpec::TILE_SIZE),
             static_cast<float>(tileY * TextureStyleSpec::TILE_SIZE)},
            {static_cast<float>(TextureStyleSpec::TILE_SIZE),
             static_cast<float>(TextureStyleSpec::TILE_SIZE)}
        };
    }

    sf::FloatRect GetCollider() const {
        if (isOpen) return {};
        const float wx = static_cast<float>(tileX * TextureStyleSpec::TILE_SIZE);
        const float wy = static_cast<float>(tileY * TextureStyleSpec::TILE_SIZE);
        if (orientation == DoorOrientation::HORIZONTAL) {
            return {{wx, wy + 8.0f}, {32.0f, 22.0f}};
        }
        return {{wx + 10.0f, wy}, {12.0f, 32.0f}};
    }
};

enum class PropKind : int {
    SERVER_RACK = 0,
    BREAKER_PANEL = 1,
    WORKBENCH = 2,
    NOC_DESK = 3,
    FIBER_PATCH_PANEL = 4,
    BREAK_FRIDGE_ESPRESSO = 5,
    CLINIC_RECEPTION = 6,
    HOSPITAL_BED = 7,
    MEDICAL_CABINET = 8,
    WAITING_CHAIRS = 9,
    BLOOD_PRESSURE_KIOSK = 10,
    RETAIL_SHELF = 11,
    DINER_BOOTH = 12,
    HOME_BED = 13,
    HOME_COUCH = 14,
    KITCHEN_STOVE_COUNTER = 15,
    OUTDOOR_FIBER_BOX = 16,
    OUTDOOR_BENCH = 17,
    VENDING_MACHINE = 18,
    BIKE_RACK = 19,
    STREETLIGHT = 20,
    TREE = 21,
    HEDGE = 22,
    MAILBOX = 23,
    FENCE_H = 24,
    FENCE_V = 25,
    HARDWARE_CRATE = 26,
    PRIVACY_DIVIDER = 27,
    BOOKSHELF = 28,
    CAFE_UMBRELLA_TABLE = 29,
    WATER_COOLER = 30,
    PLANT_POT = 31,
    BOSS_DESK = 32,
    LEATHER_CHAIR = 33,
    OFFICE_PRINTER = 34,
    HARDWARE_RACK = 35,
    HARDWARE_COUNTER = 36,
    FIRE_HYDRANT = 37,
    TRASH_BIN = 38,
    FLOWER_PLANTER = 39,
    PARK_FOUNTAIN = 40,
    PINE_TREE = 41,
    ECG_CART = 42,
    ULTRASOUND_UNIT = 43,
    SURGICAL_MONITOR = 44,
    DIAGNOSTIC_CONSOLE = 45,
    PHARMACY_CABINET = 46,
    COOLING_RADIATOR_UNIT = 100, // Uses split shroud + rotating blades
    OUTDOOR_HVAC_UNIT = 101      // Uses hvac_shroud + rotating blade
};

enum class InteractAction : int {
    NONE = 0,
    OPEN_SERVER_UI,
    INSPECT_RACK,
    RESET_BREAKER,
    CLEAN_RADIATOR,
    INSTALL_CRATE,
    CRIMP_FIBER,
    OPEN_ADMIN_DESK,
    USE_COFFEE_BREAK,
    TALK_DOCTOR,
    TALK_BOSS,
    SHOP_HARDWARE,
    USE_CLINIC_KIOSK,
    BUY_FOOD_STORE,
    EAT_DINER,
    SLEEP_HOME_BED,
    TALK_FAMILY,
    READ_MAILBOX,
    BUY_VENDING_DRINK,
    USE_WORKBENCH,
    SERVICE_OUTDOOR_FIBER,
    WISH_FOUNTAIN,
    USE_BUS_TRANSIT,
    PET_CAT,
    COOK_HOME_MEAL,
    SERVICE_HELPDESK_NODE,
    QUICK_INSTALL_CRATE,
    EXORCISE_PRINTER,
    SIT_SEAT,
    DRINK_WATER,
    READ_BOOKSHELF,
    TEND_PLANT,
    REST_CLINIC_BED,
    INSPECT_HVAC,
    INTERACT_FLAVOR_PROP,
    INTERACT_BUILDING_FRONT
};

struct PropEntity {
    int id = 0;
    SceneId scene = SceneId::EXTERIOR_CITY;
    PropKind kind = PropKind::TREE;
    sf::Vector2f pos = {0.0f, 0.0f}; // Top-left anchor of 64x64 cell (or custom sprite rect)
    sf::FloatRect visualRect = {{0.0f, 0.0f}, {64.0f, 64.0f}};
    sf::FloatRect footCollider = {};
    bool isSolid = true;
    InteractAction action = InteractAction::NONE;
    int clusterRef = -1; // 0=C1, 1=C2, 2=C3 for Server Racks
    std::string promptText;

    float footY() const {
        if (isSolid && footCollider.size.y > 0.0f) {
            return footCollider.position.y + footCollider.size.y;
        }
        return visualRect.position.y + visualRect.size.y;
    }
};

struct OverheadEntity {
    SceneId scene = SceneId::EXTERIOR_CITY;
    int spriteSlot = 0; // 0..4 in overheads.png (128x64 cells)
    sf::FloatRect worldRect = {{0.0f, 0.0f}, {128.0f, 64.0f}};
};

enum class VehicleKind : int {
    SEDAN = 0,
    TAXI = 1,
    DELIVERY_VAN = 2,
    CITY_BUS = 3,
    POLICE_CAR = 4,
    AMBULANCE = 5
};

struct VehicleEntity {
    int id = 0;
    VehicleKind kind = VehicleKind::SEDAN;
    FacingDir dir = FacingDir::EAST;
    sf::Vector2f pos = {0.0f, 0.0f}; // Center position in world pixels
    sf::Vector2f vel = {0.0f, 0.0f};
    float targetSpeed = 135.0f;
    float currentSpeed = 135.0f;
    bool braking = false;
    bool yieldingCrosswalk = false;
    float yieldTimer = 0.0f;
    float yieldCooldown = 0.0f;
    float sirenTimer = 0.0f;
    // v3.1 Randomized intersection turning, blinkers & guaranteed pedestrian stopping
    FacingDir plannedTurnDir = FacingDir::EAST;
    int activeIntersectionId = -1;
    bool turnSignalLeft = false;
    bool turnSignalRight = false;
    float hornCooldown = 0.0f;
    float blockedWaitTimer = 0.0f;
    uint32_t rngSeed = 1u;

    sf::FloatRect GetCollider() const {
        const bool isBus = (kind == VehicleKind::CITY_BUS);
        if (dir == FacingDir::EAST || dir == FacingDir::WEST) {
            const float halfW = isBus ? 34.0f : 26.0f;
            return {{pos.x - halfW, pos.y - 10.0f}, {halfW * 2.0f, 22.0f}};
        }
        const float halfH = isBus ? 32.0f : 24.0f;
        return {{pos.x - 16.0f, pos.y - halfH}, {32.0f, halfH * 2.0f}};
    }

    float footY() const {
        const sf::FloatRect r = GetCollider();
        return r.position.y + r.size.y;
    }
};

enum class NpcRole : int {
    DOCTOR = 0,
    CLERK = 1,
    FAMILY_PARTNER = 2,
    BOSS = 3,
    SERVER_CAT = 4,
    HARDWARE_SUPPLIER = 5
};

struct PedestrianEntity {
    int id = 0;
    int variant = 0; // 0..4 sprite palette
    sf::Vector2f pos = {0.0f, 0.0f};
    FacingDir facing = FacingDir::EAST;
    int loopIdx = 0;
    int wpIdx = 0;
    float walkSpeed = 52.0f;
    float waitTimer = 0.0f;
    float pauseTimer = 0.0f;
    float animTimer = 0.0f;
    int animFrame = 0;
    bool isCrossing = false;
    int activeCrosswalkIdx = -1;
    int umbrellaVariant = 0; // 0..2 colored rain umbrella
    int emoteKind = 0;       // 0=none, 1=heart, 2=sparkle, 3=coffee/sweat
    float emoteTimer = 0.0f;
    float banterCooldown = 0.0f;
    std::string flavorLine;

    sf::FloatRect GetFootCollider() const {
        return {{pos.x - 7.0f, pos.y - 8.0f}, {14.0f, 8.0f}};
    }
};

struct BuildingStructure {
    int id = 0;
    SceneId scene = SceneId::EXTERIOR_CITY;
    int spriteSlot = 0; // 0..11 in buildings
    int tileX = 0;
    int tileY = 0;
    int widthTiles = 10;
    int heightTiles = 7;

    float footY() const {
        return static_cast<float>((tileY + heightTiles) * TextureStyleSpec::TILE_SIZE) - 6.0f;
    }
};

struct NpcEntity {
    int id = 0;
    SceneId scene = SceneId::INTERIOR_CLINIC;
    NpcRole role = NpcRole::DOCTOR;
    sf::Vector2f pos = {0.0f, 0.0f}; // Center foot point
    sf::Vector2f homePos = {0.0f, 0.0f};
    sf::Vector2f targetPos = {0.0f, 0.0f};
    sf::Vector2f wanderOffset = {0.0f, 0.0f};
    float phaseOffset = 0.0f;
    FacingDir facing = FacingDir::SOUTH;
    float animTimer = 0.0f;
    int animFrame = 0;
    bool isWorking = true;
    bool isMoving = false;
    float routineTimer = 2.0f;
    int routineStep = 0;
    int emoteKind = 0; // 0=none, 1=heart, 2=sparkle, 3=sweat/urgent
    float emoteTimer = 0.0f;
    InteractAction action = InteractAction::TALK_DOCTOR;
    std::string name;
    std::string promptText;

    sf::FloatRect GetFootCollider() const {
        return {{pos.x - 8.0f, pos.y - 10.0f}, {16.0f, 10.0f}};
    }
};

// ============================================================================
// TILEMAP & WORLD STATE
// ============================================================================
struct SceneMap {
    SceneId id = SceneId::EXTERIOR_CITY;
    int cols = 64;
    int rows = 48;
    std::vector<int> groundTiles;   // Layer 1
    std::vector<int> decalTiles;    // Layer 2 (-1 if none)
    std::vector<uint8_t> solidMask; // 1 = solid wall/tile
    std::string displayName;
    sf::Vector2f defaultSpawn = {0.0f, 0.0f};

    int GetGround(int x, int y) const {
        if (x < 0 || y < 0 || x >= cols || y >= rows) return 0;
        return groundTiles[static_cast<size_t>(y * cols + x)];
    }
    int GetDecal(int x, int y) const {
        if (x < 0 || y < 0 || x >= cols || y >= rows) return -1;
        return decalTiles[static_cast<size_t>(y * cols + x)];
    }
    bool IsSolidTile(int x, int y) const {
        if (x < 0 || y < 0 || x >= cols || y >= rows) return true;
        return solidMask[static_cast<size_t>(y * cols + x)] != 0;
    }
};

struct WorldState {
    SceneId activeScene = SceneId::EXTERIOR_CITY;
    std::array<SceneMap, 6> scenes{};
    std::vector<DoorEntity> doors;
    std::vector<PropEntity> props;
    std::vector<BuildingStructure> buildings;
    std::vector<OverheadEntity> overheads;
    std::vector<VehicleEntity> vehicles;
    std::vector<PedestrianEntity> pedestrians;
    std::vector<NpcEntity> npcs;

    // Crosswalk & Intersection zones on exterior map (for traffic yielding)
    sf::FloatRect intersectionBox = {{44.0f * 32.0f, 30.0f * 32.0f}, {4.0f * 32.0f, 4.0f * 32.0f}};
    std::array<sf::FloatRect, 4> crosswalkZones{};
    std::array<bool, 4> crosswalkYieldActive{};
    std::vector<sf::FloatRect> secondaryCrosswalks;
    std::vector<bool> secondaryCrosswalkYieldActive;

    // Textured floating world FX particles (100% pixel-art sprites!)
    enum class ParticleKind : int {
        HEART = 0,
        SPARKLE = 1,
        COIN = 2,
        DUST_A = 3,
        DUST_B = 4,
        SWEAT = 5,
        SMOKE_A = 6,
        SMOKE_B = 7,
        PETAL = 8
    };
    struct FloatingParticle {
        SceneId scene = SceneId::EXTERIOR_CITY;
        sf::Vector2f pos = {0.0f, 0.0f};
        sf::Vector2f vel = {0.0f, -24.0f};
        float life = 1.2f;
        float maxLife = 1.2f;
        ParticleKind kind = ParticleKind::SPARKLE;
    };
    std::vector<FloatingParticle> particles;

    // Floating crisp world text popups (+$34 PERS, -14C COOL, x3 STREAK!)
    struct FloatingTextPopup {
        SceneId scene = SceneId::EXTERIOR_CITY;
        sf::Vector2f pos = {0.0f, 0.0f};
        sf::Vector2f vel = {0.0f, -26.0f};
        std::string text;
        sf::Color color = TextureStyleSpec::SCHEM_GREEN;
        float life = 1.6f;
        float maxLife = 1.6f;
    };
    std::vector<FloatingTextPopup> textPopups;

    // v3.1 Comic World Speech Bubbles (pedestrian banter, car road-rage, Bit, haunted printer, caffeine thoughts)
    struct WorldSpeechBubble {
        SceneId scene = SceneId::EXTERIOR_CITY;
        sf::Vector2f pos = {0.0f, 0.0f};
        std::string text;
        sf::Color bgColor = TextureStyleSpec::UI_PARCHMENT;
        sf::Color borderColor = TextureStyleSpec::OUTLINE_PLUM;
        sf::Color textColor = TextureStyleSpec::UI_INK;
        float life = 3.2f;
        float maxLife = 3.2f;
    };
    std::vector<WorldSpeechBubble> speechBubbles;
    float pedBanterCooldown = 3.5f;

    // v3.1 Bit the Server Cat Gremlin State Machine (INTERIOR_DATACENTER)
    enum class BitMischiefMode : int {
        LOUNGE = 0,
        LOAFING_ON_RACK = 1,
        TYPING_ON_KEYBOARD = 2
    };
    BitMischiefMode bitMode = BitMischiefMode::LOUNGE;
    int bitTargetCluster = 0;
    float bitMischiefTimer = 52.0f;
    float bitQuipTimer = 3.5f;

    // v3.1 Haunted NOC Office Printer ("PC LOAD LETTER")
    bool printerJammed = false;
    float printerJamTimer = 70.0f;
    float printerMemoCooldown = 0.0f;
    float printerQuipTimer = 3.0f;

    // v3.1 Springy squash-and-stretch bounce feedback on props & NPCs
    int bounceEntityId = -1;
    bool bounceIsNpc = false;
    float bounceTimer = 0.0f;

    // Lively park wildlife & pond critters (Sparrows, Butterflies, Koi)
    enum class CritterKind : int { SPARROW = 0, BUTTERFLY_MONARCH = 1, BUTTERFLY_BLUE = 2, KOI_FISH = 3 };
    struct AmbientCritter {
        CritterKind kind = CritterKind::SPARROW;
        sf::Vector2f pos = {0.0f, 0.0f};
        sf::Vector2f homePos = {0.0f, 0.0f};
        sf::Vector2f vel = {0.0f, 0.0f};
        float stateTimer = 1.5f;
        float animTimer = 0.0f;
        float hopHeight = 0.0f;
        int state = 0; // 0=idle/peck, 1=hop/flutter, 2=startled flush
        bool facingRight = true;
    };
    std::vector<AmbientCritter> critters;

    // Dynamic Day/Night Cycle & Weather Atmosphere (coupled to Server Thermal/PSU & Shaders)
    // Exact 5 IRL minutes (300s) for a full 16-hour waking workday (07:00 AM -> 11:00 PM @ 18.75s/hr -> 450s/24h)!
    static constexpr float WAKING_DAY_SEC = 300.0f;
    static constexpr float DAY_DURATION_SEC = 450.0f;
    enum class WeatherKind : int { CLEAR = 0, RAIN = 1, HEATWAVE = 2, GRID_STORM = 3 };
    float timeOfDay01 = 7.0f / 24.0f; // Starts at peaceful 07:00 AM morning!
    WeatherKind weather = WeatherKind::CLEAR;
    float weatherTimer = 190.0f;
    float weatherRainBlend = 0.0f;
    float weatherHeatBlend = 0.0f;
    float lightningFlash = 0.0f;
    float chimneyEmitTimer = 0.0f;
    float petalEmitTimer = 0.0f;
    float catHappyTimer = 0.0f;
    float catPetCooldown = 0.0f;
    float fountainCooldown = 0.0f;
    float hvacServiceCooldown = 0.0f;
    float worldPropFlavorCooldown = 0.0f;
    // Daily one-time bonuses for interactive world props & buildings (reset each new day / midnight)
    // bit0=HouseB, bit1=HouseC, bit2=TechLoft, bit3=ClinicBed2, bit4=MedCab, bit5=PharmCab, bit6=RecycleBin, bit7=PlantCare, bit8=ShopBench
    uint32_t dailyPropUsedMask = 0u;

    // Animated Courier Delivery Van & Drop-Mat Arrival Juice
    bool courierActive = false;
    int courierPhase = 0; // 0=arriving to bay, 1=parked unloading, 2=departing
    float courierTimer = 0.0f;
    sf::Vector2f courierPos = {0.0f, 0.0f};
    FacingDir courierDir = FacingDir::WEST;
    std::string courierCargoLabel;
    float crateDropBounceTimer = 0.0f;

    // World events / feedback
    float cameraShake = 0.0f;
    float vehicleHitCooldown = 0.0f;
    float footstepTimer = 0.0f;
    float fanRotationDeg = 0.0f;
    int datacenterRoomTier = 1; // 1..4
    int blueprintsLoaded = 0;
    std::vector<std::string> mapAuditErrors;
};

// ============================================================================
// SERVER PIPELINE SIMULATION STATE (7 Coupled Stages)
// ============================================================================
enum class PendingUpgradeKind : int {
    NONE = 0,
    UPLINK,
    TOKENIZER,
    BATCH_SLOTS,
    CLUSTER_CORE,
    UNLOCK_CLUSTER,
    HBM,
    CLOCK,
    PSU,
    COOLING_FAN,
    ROOM_TIER,
    INSTALL_CRATE
};

struct HardwareOrder {
    PendingUpgradeKind kind = PendingUpgradeKind::NONE;
    int clusterIdx = 0;
    std::string label;
    float etaSec = 0.0f;
};

enum class BottleneckState : int {
    BALANCED = 0,
    COMPUTE_BOUND = 1,
    MEMORY_BOUND = 2,
    POWER_THROTTLED = 3,
    THERMAL_THROTTLED = 4,
    BREAKER_TRIPPED = 5
};

struct ComputeClusterState {
    std::string id = "C1";
    bool unlocked = false;
    int installedCores = 0; // max 12 (2x6)
    int damagedCores = 0;   // Scorched cores offline until repaired at Workbench!
    int maxCores = 12;
    int hbmLevel = 1;
    float hbmMaxTokPerSec = 182.0f;
    int clockLevel = 1;
    float clockGHz = 2.13f;

    float queueTokens = 0.0f;
    float queueCapacity = 24.0f; // 3x8 grid slots
    bool queueFull = false;

    float rawCoreTokPerSec = 0.0f;
    float effectiveCapTokPerSec = 0.0f;
    float activeOutputTokPerSec = 0.0f;
    BottleneckState bottleneck = BottleneckState::BALANCED;
};

struct ContractDef {
    std::string name;
    float incomingReqPerSec = 16.0f;
    int tokensPerReq = 5;
    float ratePerToken = 0.072f;
    int targetRequests = 5000;
    float completionBonusPersonal = 45.0f;
};

enum class PacketKind : int {
    REQ_BLUE = 0,
    TOK_YELLOW = 1,
    OUT_GREEN = 2
};

struct PacketParticle {
    bool active = false;
    PacketKind kind = PacketKind::REQ_BLUE;
    int routeId = 0; // 0=Uplink->Tok, 1..3=Tok->Q[0..2], 4..6=Cluster[0..2]->Billing
    float progress = 0.0f; // 0.0 -> 1.0 along deterministic bus waypoints
    float speed = 0.7f;
};

enum class SupplyShortageKind : int {
    NONE = 0,
    COOLING_FANS = 1,
    HBM_MEMORY = 2,
    COMPUTE_CORES = 3,
    CLOCK_MODULES = 4
};

struct ServerRackState {
    // Stage 1: Traffic & Uplink + Token Bucket Buffer
    int uplinkLevel = 1;
    float rawUsersReqPerSec = 18.0f;
    float uplinkMaxReqPerSec = 26.0f;
    float bufferTokens = 15.0f;
    float bufferCapacity = 15.0f;
    float bufferRefillRate = 32.0f;
    float acceptedReqPerSec = 0.0f;
    float turnedAwayReqPerSec = 0.0f; // DROPS
    float totalRequestsIn = 0.0f;
    float totalDropsAccum = 0.0f;

    // Stage 2: Tokenizer & Batch Slots
    int tokenizerLevel = 1;
    int batchSlotLevel = 1;
    int tokensPerReq = 5;
    float tokenizerMaxReqPerSec = 18.0f;
    float tokenizerOutTokPerSec = 0.0f;
    bool tokenizerStalled = false;

    // Stage 3 & 4: Compute Clusters C1, C2, C3
    std::array<ComputeClusterState, 3> clusters{};
    float baseCoreRateTokPerGHz = 6.0f;

    // Stage 5: PSU & Breaker
    int psuLevel = 1; // 2x4 module slots (up to 8)
    float psuUsedKW = 0.45f;
    float psuMaxKW = 1.70f;
    float powerThrottleMult = 1.0f;
    bool breakerTripped = false;

    // Stage 6: Cooling & Thermals (83C Throttle Limit, 88C Silicon Burnout!)
    int coolingFansInstalled = 4; // up to 8 (2x4 bank)
    int burntFans = 0;            // Burnt cooling fans offline until repaired!
    int radiatorLevel = 1;
    float ambientTempC = 28.0f;
    float currentTempC = 44.0f;
    float throttleLimitTempC = 83.0f;
    float thermalThrottleMult = 1.0f;
    float overheatDamageTimer = 0.0f; // Reaches 10s above 88C -> scorches a core or fan!
    float dustLevel = 0.0f; // 0.0 -> 1.0 reduces dissipation
    float fanRpmRatio = 0.6f;

    // Physical Spare Parts Stock (Bought at Volt & Fin Hardware Shop!)
    int spareFuses = 2;        // Required to reset a tripped Main Breaker
    int thermalPasteTubes = 2; // Required for GPU Repaste & repairing scorched cores
    int fiberPatchKits = 2;    // Required to re-crimp a slipped Fiber Trunk

    // Operating Burn Rate, Real SLA Penalties & Supply Chain Availability (v2.7–v2.8)
    float shiftPowerKWhAccum = 0.0f;
    double estShiftPowerBill = 0.0;
    double totalFinesToday = 0.0;
    double totalPowerBillsToday = 0.0;
    int contractsCancelled = 0;
    SupplyShortageKind activeShortage = SupplyShortageKind::NONE;
    SupplyShortageKind tomorrowShortage = SupplyShortageKind::NONE;
    uint32_t unlockedHardwareNoticeMask = 0u; // bit0=Fans, bit1=HBM, bit2=Batch, bit3=Clock

    // Stage 7: Output & Billing & Contract
    float outputTokPerSec = 0.0f;
    float billingRatePerTok = 0.072f;
    float incomePerSec = 0.0f;
    float incomePerMin = 0.0f;
    int currentJobIndex = 0; // 0..4 (JOB X/5)
    float jobRequestsCompleted = 0.0f;
    float jobRequestsTarget = 5000.0f;
    std::string jobName = "LOCALBOT";
    int benchmarkScore = 412;

    // Physical room crisis / interaction & Hardware Delivery Queue state
    int pendingDeliveryCrates = 0; // Synced automatically to deliveredCrates.size()
    int pendingCoreClusterTarget = 0; // 0..2
    std::deque<HardwareOrder> inTransitOrders;
    std::deque<HardwareOrder> deliveredCrates;
    bool fiberLoose = false;
    float fiberCrisisTimer = 45.0f;
    float manualOverclockTimer = 0.0f;
    float coolTuningBonusTimer = 0.0f;    // -12% thermal bonus after S-Rank Fan Blowout
    float thermalPasteShieldTimer = 0.0f; // -22% heat generation for 90s after Thermal Repaste!
    float cableBoostTimer = 0.0f;         // +18% throughput & -35% drops for 75s after Patch Bay!
    float luckyClockTimer = 0.0f;         // +8% clock fortune boost from Park Wishing Fountain
    float felineWeightBoostTimer = 0.0f;  // +10% $/TOK from Bit's accidental keyboard optimization!

    // Live On-Call City IT Helpdesk Tickets (Sprint Missions!)
    struct HelpdeskTicket {
        bool active = false;
        int kind = 0; // 0=Clinic Console, 1=Outdoor Fiber, 2=ByteMart POS, 3=CTO Investor Demo
        SceneId targetScene = SceneId::EXTERIOR_CITY;
        std::string title;
        std::string detail;
        float timeLeft = 0.0f;
        float maxTime = 75.0f;
        double rewardPers = 35.0;
        double rewardCorp = 45.0;
    };
    HelpdeskTicket helpdesk{};
    float helpdeskCooldown = 58.0f;
    int helpdeskCompleted = 0;

    // Cyber-Intrusion / Hacker Threat System ("Zero-Day Vex")
    bool hackerBreachActive = false;
    float hackerCooldownTimer = 115.0f;
    float hackerBreachDuration = 0.0f;
    float hackerEarningsCutMult = 0.45f; // -55% Company earnings while active
    double hackerTotalSiphoned = 0.0;
    int hackerAttacksDefended = 0;

    // Animated telemetry particles synchronized to live throughput
    std::array<PacketParticle, 64> packets{};
    float spawnAccumReq = 0.0f;
    std::array<float, 3> spawnAccumTok{};
    std::array<float, 3> spawnAccumOut{};

    // Telemetry UI state
    int selectedClusterIdx = 0; // 0..2
    int selectedSubTab = 0;     // 0=COMPUTE, 1=THERMAL, 2=INGRESS
    int selectedBottomNav = 2;  // 0=Shop, 1=Goals, 2=Schematic, 3=Gear, 4=Map/Phone
    int goalStep = 1;
};

// ============================================================================
// TECHNICIAN & DUAL-CURRENCY ECONOMY STATE
// ============================================================================
enum class MoodBracket : int {
    HAPPY = 0,
    NEUTRAL = 1,
    SAD_BURNOUT = 2
};

enum class HeldItemKind : int {
    NONE = 0,
    HARDWARE_CRATE = 1,
    COFFEE = 2,
    BENTO_MEAL = 3
};

enum class InventoryItemKind : int {
    NONE = 0,
    WATER_BOTTLE = 1,
    CHIPS_BAG = 2,
    ENERGY_DRINK = 3,
    ICED_ESPRESSO = 4,
    MATCHA_LATTE = 5,
    CROISSANT = 6,
    TRAIL_MIX = 7,
    BENTO_BOX = 8,
    HOME_STIR_FRY = 9,
    TAKEOUT_RAMEN = 10,
    CAT_TREATS = 11,
    PORTABLE_AIR_CAN = 12,
    POCKET_FUSE = 13,
    POCKET_PASTE = 14,
    COUNT = 15
};

static constexpr int kMaxInventorySlots = 5;

struct InventorySlot {
    InventoryItemKind kind = InventoryItemKind::NONE;
    int count = 0;
};

struct PersonalGearState {
    int runningShoesLv = 0;    // +15% walk speed per lv (max 2)
    int electricDriverLv = 0;  // faster install/repair
    bool ancHeadphones = false; // negates fan noise stress
    bool ergonomicChair = false; // restores energy/mood at desk
};

struct TechnicianState {
    sf::Vector2f pos = {30.0f * 32.0f, 18.0f * 32.0f}; // Foot center
    FacingDir facing = FacingDir::SOUTH;
    bool isMoving = false;
    float walkAnimTimer = 0.0f;
    int walkAnimFrame = 0;

    // Core survival & mood meters (0..100)
    float health = 100.0f;
    float hunger = 88.0f;
    float energy = 92.0f;
    float stressNoise = 10.0f;
    float mood = 82.0f;
    MoodBracket moodBracket = MoodBracket::HAPPY;

    // Tactile Character Sprint & Stamina (Shift key) + Ops Flow Streak
    float stamina = 100.0f;
    float maxStamina = 100.0f;
    bool isSprinting = false;
    float sprintExhaustTimer = 0.0f;
    float sprintDustTimer = 0.0f;
    float totalSprintDistPx = 0.0f;
    int opsStreakCount = 0;
    float opsStreakTimer = 0.0f;
    int catPetsCount = 0;

    // Gameplay modifiers derived strictly from mood + gear
    float walkSpeedMult = 1.20f;
    float workSpeedMult = 1.30f;
    float repairFumbleChance = 0.0f;
    bool canManualOverclock = true;

    // Temporary buffs & feedback
    float coffeeBoostTimer = 0.0f;
    int caffeineStacks = 0;          // 0=none, 1=normal coffee boost, 2+=TURBO JITTERS!
    float caffeineJitterTimer = 0.0f;
    float caffeineQuipTimer = 0.0f;
    float caffeineCrashTimer = 0.0f;
    float chronicStrain = 0.0f;      // 0..100% Acoustic/Ergonomic strain cleared by Dr. Vance / Clinic Kiosk!
    float ergoClearanceTimer = 0.0f; // 180s Peak Ergonomics buff from Dr. Vance!
    sf::Vector2f prevMoveDir = {0.0f, 0.0f};
    float skidDustCooldown = 0.0f;
    float collapseWarningTimer = 0.0f; // 5s at 0% Energy/Hunger -> Exhaustion Collapse ER warp!
    float hitFlashTimer = 0.0f;
    sf::Vector2f knockbackVel = {0.0f, 0.0f};
    HeldItemKind heldItem = HeldItemKind::NONE;
    HardwareOrder carriedOrder{};
    std::array<InventorySlot, kMaxInventorySlots> inventory{};
    int selectedInvSlot = 0;
    PersonalGearState gear{};

    // Active timed physical task bar (e.g., cleaning dust, installing crate)
    bool isPerformingTask = false;
    float taskProgress = 0.0f;
    float taskDuration = 1.5f;
    InteractAction activeTaskAction = InteractAction::NONE;
    int activeTaskTargetId = -1;

    // Interactive Seating & Expressive Character Animation State
    bool isSeated = false;
    sf::Vector2f preSitPos = {0.0f, 0.0f};
    sf::Vector2f sitAnchorPos = {0.0f, 0.0f};
    FacingDir sitFacing = FacingDir::SOUTH;
    float sitParticleTimer = 0.0f;
    float sitComfortRate = 1.0f;
    std::string seatedSpotName;
    float eatEmoteTimer = 0.0f;   // Cozy sipping/eating animation on Row 3 cols 0-1
    float happyEmoteTimer = 0.0f; // Joyful hop animation on Row 3 cols 2-3
};

struct FamilyMessage {
    std::string sender;
    std::string text;
    bool positive = true;
};

struct EconomyState {
    // STRICT DUAL-CURRENCY SEPARATION + REAL OVERDRAFT DEBT
    double companyMoney = 420.00;  // Earned via token billing & contracts; spent ONLY on hardware/rooms/payroll
    double companyDebt = 0.00;     // Unpaid SLA fines, power bills & emergency credit (10% daily interest!)
    double personalMoney = 180.00; // Earned via wages, bonuses, manual tips; spent ONLY on food, family, clinic, gear

    float salaryRateFraction = 0.22f; // 22% owner revenue share draw on shift cycle
    double shiftRevenueAccum = 0.0;   // Tracks gross Company revenue earned during current shift
    float shiftTimer = 0.0f;
    float shiftPeriodSec = 150.0f;    // 2 calm shifts per 5-minute IRL waking day!
    int shiftActionCount = 0;         // Performance pay gate: 0 actions = $0 shift paycheck!
    float shiftPerformanceScore = 0.0f; // 0..100 live performance meter (F/D/C/B/A/S)
    char lastShiftGrade = '-';
    double lastShiftPayout = 0.0;
    int dayNumber = 1;
    int bossGrantStage = 0;       // Milestone stipends claimed from Boss CTO
    float bossPepCooldown = 0.0f; // Cooldown for motivational coaching
    int lastKioskBoostDay = 0;    // Daily free Clinic Vitals Kiosk boost day tracker

    // Family life-sim tracking
    float familyHappiness = 82.0f;
    float rentDueAmount = 80.0f;
    float lateRentFees = 0.0f;     // Compounding +$25 penalty when rent goes overdue!
    float rentTimerSec = 780.0f;
    bool rentOverdue = false;
    int homeUpgradeTier = 1; // 1..4
    int groceriesStock = 2;
    std::vector<FamilyMessage> messages;
    bool unreadPhoneAlert = false;

    // v3.1 Essential NPC Gameplay Coupling (Maya, Mr. Hale, Marcus, Sam)
    int daysSinceHomeVisit = 0;
    float homeHarmonyTimer = 0.0f;      // Visiting/cooking at Home grants +15% personal tips & calm!
    bool bossStandupPending = false;    // Mr. Hale daily Executive Standup (Day 2+)
    float bossStandupBonusTimer = 0.0f; // +15% shift pay or rush bonus after briefing Hale
    float bossRushBillingTimer = 0.0f;  // +25% $/TOK 45s client rush triggered via Hale briefing
    int lastStandupDay = 0;
    bool marcusShortageBypassUsedToday = false;
    int marcusDailyDealKind = 0;        // 0=Core Crate -20%, 1=Fuse+Paste Bundle, 2=Air Can + Fiber Pack
    bool marcusDailyDealUsedToday = false;
    int samDailySpecialIdx = 0;         // Rotating daily ByteBite Chef's Special
    bool samCouponClaimedToday = false;
    bool samDiscountActive = false;     // -20% off next ByteMart / Diner / Espresso purchase!
};

// ============================================================================
// APP FLOW, CHARACTER ARCHETYPES, PROFILE, SETTINGS & INTRO STORY STATE
// ============================================================================
enum class AppScreen : int {
    TITLE_MENU = 0,
    CHAR_SELECT = 1,
    INTRO_STORY = 2,
    PLAYING = 3
};

struct CharacterArchetypeDef {
    int id = 0;
    const char* defaultName = "Alex";
    const char* title = "Classic Ops";
    const char* perkTag = "+8% Walk Speed";
    const char* flavor = "Nimble runner between server racks and town.";
    float walkMult = 1.0f;
    float workMult = 1.0f;
    float fanStressMult = 1.0f;
    float energyDrainMult = 1.0f;
    float billingMult = 1.0f;
    double bonusStartPersonal = 0.0;
};

inline const std::array<CharacterArchetypeDef, 6>& GetCharacterArchetypes() {
    static const std::array<CharacterArchetypeDef, 6> kList = {{
        {0, "Alex",  "Classic Ops",      "+8% Walk Speed",   "Nimble runner between server racks and town.",   1.08f, 1.00f, 1.00f, 1.00f, 1.00f,  0.0},
        {1, "Riley", "SysAdmin",         "-15% Fan Stress",  "Studio headset blocks loud datacenter roar.",    1.00f, 1.00f, 0.85f, 1.00f, 1.00f,  0.0},
        {2, "Kai",   "Hardware Tuner",   "+12% Work Speed",  "Fast hands on crates, dust filters & breakers.", 1.00f, 1.12f, 1.00f, 1.00f, 1.00f,  0.0},
        {3, "Priya", "AI Architect",     "+6% Billing Rate", "Smart prompt batching boosts $/TOK yield.",      1.00f, 1.00f, 1.00f, 1.00f, 1.06f,  0.0},
        {4, "Devon", "Night-Shift SRE",  "-15% Energy Drain","Veteran stamina for marathon uptime shifts.",    1.00f, 1.00f, 1.00f, 0.85f, 1.00f,  0.0},
        {5, "Sora",  "Cloud Specialist", "+$40 Start Pers.", "Freelance savings cushion your day-one rent.",   1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 40.0}
    }};
    return kList;
}

enum class DifficultyLevel : int {
    JUNIOR = 0,
    MID = 1,
    SENIOR = 2
};

struct DifficultySpec {
    DifficultyLevel level = DifficultyLevel::MID;
    const char* name = "Mid";
    const char* badge = "MID";
    const char* tagline = "Balanced IT operations & bills";
    double startCompany = 420.0;
    double startPersonal = 180.0;
    float billingMult = 1.00f;
    float upgradeCostMult = 1.00f;
    float rentAmount = 80.0f;
    float rentPeriodSec = 270.0f;
    float needsDrainMult = 1.00f;
    float crisisRateMult = 1.00f;
    float heatMult = 1.00f;
    double erCopay = 35.0;
    double shiftRetainerPersonal = 24.0;
    float penaltyMult = 1.00f;    // Scales SLA fines, power bills & cancellation penalties
    float powerBillMult = 1.00f;  // Scales per-kW shift electricity bill
};

inline const DifficultySpec& GetDifficultySpec(DifficultyLevel diff) {
    static constexpr std::array<DifficultySpec, 3> kSpecs = {{
        {DifficultyLevel::JUNIOR, "Junior", "JUNIOR", "Cozy slow pace & forgiving bills",
         540.0, 260.0, 1.22f, 0.85f,  60.0f, 900.0f, 0.48f, 0.45f, 0.84f, 18.0, 34.0, 0.45f, 0.55f},
        {DifficultyLevel::MID,    "Mid",    "MID",    "Calm cozy career & steady bills",
         440.0, 200.0, 1.02f, 1.00f,  80.0f, 780.0f, 0.68f, 0.72f, 0.95f, 30.0, 28.0, 0.80f, 0.82f},
        {DifficultyLevel::SENIOR, "Senior", "SENIOR", "Serious Ops, heat & strict SLA",
         330.0, 145.0, 0.92f, 1.18f, 110.0f, 540.0f, 1.15f, 1.35f, 1.14f, 55.0, 20.0, 1.45f, 1.35f}
    }};
    const int idx = (diff == DifficultyLevel::JUNIOR) ? 0 : (diff == DifficultyLevel::SENIOR ? 2 : 1);
    return kSpecs[static_cast<size_t>(idx)];
}

struct SpouseArchetypeDef {
    int id = 0;
    const char* defaultName = "Maya";
    const char* title = "Cozy Illustrator";
    const char* perkTag = "+15% Tips & +$10/d Art";
    const char* flavor = "Sketches warm book covers at home and cheers every shift.";
    const char* introCheer = "Go show them what you can do! I'll sketch a celebratory banner for tonight!";
    const char* homeGreeting = "Dinner's warm and my sketchbook is open whenever you need a breather.";
    float voicePitch = 1.22f;
    float tipBonusMult = 1.15f;
    float cookBonusMult = 1.00f;
    float hungerDrainMult = 1.00f;
    float stressRecoverMult = 1.00f;
    float workBonusMult = 1.00f;
    float billingBonusMult = 1.00f;
    double dailyStipendPers = 10.0;
};

inline const std::array<SpouseArchetypeDef, 4>& GetSpouseArchetypes() {
    static const std::array<SpouseArchetypeDef, 4> kList = {{
        {0, "Maya",  "Cozy Illustrator",   "+15% Tips & +$10/d Art",
         "Sketches warm book covers at home and keeps morale glowing.",
         "Go show them what you can do! I'll paint a welcome banner for tonight!",
         "Welcome home! Dinner's warm and my sketchbook is open if you need a breather.",
         1.22f, 1.15f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 10.0},
        {1, "Leo",   "Home Chef",          "+25% Meals & -15% Hunger",
         "Whips up hearty bento lunches so you never crash mid-shift.",
         "Take the job! I'll fire up the wok and pack you the best lunch on Tech Ave!",
         "Hey chef's favorite! Come grab a hot plate before those racks miss you.",
         0.94f, 1.00f, 1.25f, 0.85f, 1.00f, 1.00f, 1.00f, 0.0},
        {2, "Chloe", "Botanist & Baker",   "-25% Stress & +20% Mood",
         "Fills the apartment with fresh herbs, sourdough, and calm zen.",
         "Deep breath, you've totally got this! Fresh sourdough will be waiting at home!",
         "Welcome back to our quiet garden! Let those loud server fans melt right away.",
         1.30f, 1.05f, 1.05f, 1.00f, 1.35f, 1.00f, 1.00f, 0.0},
        {3, "Ethan", "Indie Dev & Tinkerer", "+10% Work & +5% Billing",
         "Optimizes your home scripts and swaps server tips over coffee.",
         "A whole AI datacenter?! Awesome - ping me anytime if you need script tweaks!",
         "Back from prod? Grab a seat - I already debugged your morning shift macros.",
         1.04f, 1.00f, 1.00f, 1.00f, 1.00f, 1.10f, 1.05f, 0.0}
    }};
    return kList;
}

inline const SpouseArchetypeDef& GetSpouseArchetype(int spouseId) {
    return GetSpouseArchetypes()[static_cast<size_t>(std::clamp(spouseId, 0, 3))];
}

struct PlayerProfile {
    int characterId = 0; // 0..5
    std::string playerName = "Alex";
    std::string datacenterName = "NEXUS LABS";
    DifficultyLevel difficulty = DifficultyLevel::MID;
    int spouseId = 0; // 0=Maya (Illustrator), 1=Leo (Chef), 2=Chloe (Botanist), 3=Ethan (Indie Dev)
    std::string spouseName = "Maya";
};

inline std::string GetSpouseDisplayName(const PlayerProfile& profile) {
    if (!profile.spouseName.empty()) return profile.spouseName;
    return GetSpouseArchetype(profile.spouseId).defaultName;
}

inline std::string FormatSpouseText(const PlayerProfile& profile, std::string text) {
    const std::string name = GetSpouseDisplayName(profile);
    if (name == "Maya") return text;
    size_t pos = 0;
    while ((pos = text.find("Maya", pos)) != std::string::npos) {
        text.replace(pos, 4, name);
        pos += name.size();
    }
    return text;
}

struct KeyBindings {
    sf::Keyboard::Key moveUp = sf::Keyboard::Key::W;
    sf::Keyboard::Key moveDown = sf::Keyboard::Key::S;
    sf::Keyboard::Key moveLeft = sf::Keyboard::Key::A;
    sf::Keyboard::Key moveRight = sf::Keyboard::Key::D;
    sf::Keyboard::Key interact = sf::Keyboard::Key::E;
    sf::Keyboard::Key sprint = sf::Keyboard::Key::LShift;
    sf::Keyboard::Key openMap = sf::Keyboard::Key::M;
    sf::Keyboard::Key openPhone = sf::Keyboard::Key::P;
    sf::Keyboard::Key openGoals = sf::Keyboard::Key::J;
    sf::Keyboard::Key openGear = sf::Keyboard::Key::G;
    sf::Keyboard::Key openTrophies = sf::Keyboard::Key::T;
    sf::Keyboard::Key openPause = sf::Keyboard::Key::Escape;
};

struct SettingsState {
    float bgmVolume = 0.55f;
    float sfxVolume = 0.85f;
    bool autoAdvanceStory = false;
    bool tutorialChatsEnabled = true;
    bool tutorialSpotlightsEnabled = true;
    bool storyWaitForConfirm = true; // Strictly enforced on NPC story cards!
    float scrollSensitivity = 1.0f;
    KeyBindings keys{};
};

struct SaveSummary {
    bool exists = false;
    int characterId = 0;
    std::string playerName;
    std::string datacenterName;
    DifficultyLevel difficulty = DifficultyLevel::MID;
    int spouseId = 0;
    std::string spouseName;
    int dayNumber = 1;
    double companyMoney = 0.0;
    double personalMoney = 0.0;
};

struct IntroStoryState {
    int beatIdx = 0;          // 0=Home Flashback, 1=Tech Ave Arrival, 2=Datacenter Tour, 3=Comic Spotlight, 4=Curtain Handoff
    int lineIdx = 0;          // Dialogue line within current beat
    float beatTimer = 0.0f;
    float lineTimer = 0.0f;
    float typewriterChars = 0.0f;
    float typewriterPauseTimer = 0.0f;
    float autoWaitTimer = 0.0f;
    float curtainOpen01 = 0.0f; // 0=closed theater bars, 1=fully open into gameplay
    float spotlightTimer = 0.0f;
    bool fanfarePlayed = false;

    // v3.2 Smooth beat cross-fades, spring reveals & choreographed animations
    float beatFadeAlpha = 0.0f;
    int beatFadeDir = 0;       // 0=none, 1=fade out to pendingBeatIdx, -1=fade in
    int pendingBeatIdx = 0;
    int pendingLineIdx = 0;
    float dialoguePop01 = 0.0f;
    float portraitPop01 = 1.0f;
    float bubblePop01 = 0.0f;
    float phonePingTimer = 0.0f;
    bool phonePingPlayed = false;
    bool beat1WalkIntoDoor = false;
    float doorWalkT = 0.0f;
    int lastPortraitSpeaker = -999;
};

// ============================================================================
// UI MODAL & NOTIFICATION STATE
// ============================================================================
enum class ActiveModal : int {
    NONE = 0,
    SERVER_SCHEMATIC,
    ADMIN_DESK,
    CLINIC_DIALOG,
    CLINIC_KIOSK,
    RETAIL_DINER_SHOP,
    DINER_MENU,
    ESPRESSO_CAFE,
    VENDING_MACHINE,
    HARDWARE_SHOP,
    BOSS_OFFICE,
    FAMILY_PHONE,
    GEAR_INVENTORY,
    HELP_CONTROLS,
    SETTINGS_MENU,
    PAUSE_MENU,
    ACHIEVEMENTS,
    MINIGAME,
    WORKBENCH_HUB,
    BUS_TRANSIT,
    DAY_SUMMARY,
    CHAPTER_ROADMAP,
    MOD_DRAFT,
    DILEMMA,
    CHAPTER_FINALE,
    HOME_BED_REST,
    TOWN_MAP,
    CONTROL_SETTINGS
};

// ============================================================================
// INTERACTIVE 100%-TEXTURED MINIGAMES STATE (7 MINIGAMES!)
// ============================================================================
enum class MinigameKind : int {
    NONE = 0,
    FAN_CLEAN = 1,
    CIRCUIT_FIX = 2,
    UPGRADE_TUNE = 3,
    COUNTER_HACK = 4,
    THERMAL_PASTE = 5,
    CABLE_ROUTING = 6,
    COOK_BREW = 7
};

struct MinigameState {
    MinigameKind kind = MinigameKind::NONE;
    bool active = false;
    bool completed = false;
    int resultRank = 0; // 1=B (OK), 2=A (GREAT), 3=S (MASTERWORK)
    float elapsed = 0.0f;
    float resultTimer = 0.0f;
    std::string title;
    std::string subtitle;
    std::string resultHeadline;
    std::string resultRewardLine;

    // 1. Fan Dust Blowout (12 textured dust clumps over dual rotors + wind physics & Golden Bunny!)
    struct DustSpot {
        float x = 0.0f; // 0..320 board space
        float y = 0.0f; // 0..224 board space
        float vx = 0.0f;
        float vy = 0.0f;
        float hp = 1.0f;
        int variant = 0;
        bool isGolden = false;
    };
    std::array<DustSpot, 12> dustSpots{};
    int dustTotal = 10;
    int dustCleared = 0;
    float fanSpinDeg = 0.0f;
    float airSfxCooldown = 0.0f;
    float fanTimeBonusSec = 0.0f;

    // 2. PCB Circuit / Fiber Calibration (4x3 rotatable trace grid + smooth anim + Bonus Capacitor + lever)
    struct PcbCell {
        int shape = 0;    // 0=Straight(E-W), 1=Elbow(N-E), 2=Tee(N-E-S), 3=Cross
        int rot = 0;      // 0..3 clockwise 90deg steps
        float visualAngleDeg = 0.0f;
        bool powered = false;
        bool isBonusCap = false;
    };
    std::array<PcbCell, 12> pcbGrid{};
    int pcbEntryRow = 1;
    int pcbExitRow = 1;
    bool pcbPathSolved = false;
    bool pcbBonusPowered = false;
    bool pcbLeverPulled = false;
    bool pcbIsFiber = false;
    int pcbRotations = 0;
    int pcbCursorIdx = 0;

    // 3. Silicon Socket & Oscilloscope Clock Tuning (+ Double-Tap Overclock Gamble!)
    PendingUpgradeKind pendingUpgrade = PendingUpgradeKind::NONE;
    int pendingClusterIdx = 0;
    float pendingUpgradeCost = 0.0f;
    std::string pendingUpgradeLabel;
    int tuneStage = 0; // 0=Seat 4 Corner Latches, 1=Oscilloscope Clock Sweet-Spot, 2=Optional Overclock Gamble
    std::array<bool, 4> latchesLocked{};
    std::array<float, 4> latchAnim{};
    float oscPos = 0.0f; // 0..1 ping-pong needle
    float oscDir = 1.0f;
    float oscSpeed = 1.15f;
    bool oscLocked = false;
    bool oscGambleWon = false;
    float oscGambleTimer = 0.0f;

    // 4. Counter-Hack Firewall Defense (4x3 Matrix, 3 Waves, 3 Threat Types + EMP Nuke vs Zero-Day Vex)
    struct CyberCell {
        int state = 0; // 0=Idle, 1=Legit Cyan, 2=Malware Red, 3=Shielded, 4=Fast Worm Amber, 5=Armored Rootkit Purple
        int hp = 1;
        float fuse = 0.0f;
        float maxFuse = 3.2f;
    };
    std::array<CyberCell, 12> cyberGrid{};
    int cyberWave = 1;
    int cyberNodesPurged = 0;
    int cyberWaveTarget = 4;
    int cyberMistakes = 0;
    float cyberIntegrity = 100.0f;
    float cyberSpawnTimer = 0.0f;
    int cyberCursorIdx = 0;
    int hackerExpr = 0; // 0=smug, 1=intense, 2=shocked
    int cyberEmpCharge = 0; // 0..5 -> 5 unlocks [Q] FIREWALL EMP NUKE!
    float cyberEmpFlash = 0.0f;

    // 5. GPU / Tensor Thermal Paste & Copper Coldplate Repaste (v2.4 + spread/spin juice)
    std::array<float, 5> pasteSpots{}; // 0.0..1.0 fill across center + 4 die corners
    int pasteStage = 0;                // 0=Apply 5 compound dots, 1=Cross-torque 4 corner screws
    int pasteClusterIdx = 0;
    std::array<bool, 4> heatsinkScrews{};
    std::array<float, 4> screwSpinAnim{};
    int nextScrewStep = 0; // Diagonal order: 0(TL) -> 3(BR) -> 1(TR) -> 2(BL)
    int pasteSpills = 0;

    // 6. 1U Switch Patch Bay Cable Detangler (v2.4 + drag + spring physics!)
    int cablePairCount = 5;            // 4..6 color-coded shielded Cat8/SFP+ links
    std::array<int, 6> cableBottomOrder{}; // Permutation mapping bottom jack idx -> logical color id
    std::array<bool, 6> cableLinked{};
    std::array<float, 6> cableBounce{}; // Spring sag wobble after snapping in!
    int cableSelectedTop = -1;
    bool cableDragging = false;
    int cableMistakes = 0;
    bool cableForTicket = false;

    // 7. Home Stove Stir-Fry & Barista Espresso Pull (v2.4 + interactive Wok Toss / Crema Tamp!)
    bool cookIsEspresso = false;
    float cookGauge = 0.22f;     // 0.0 (cold) .. 1.0 (scorch); sweet spot 0.42..0.72
    float cookVel = 0.0f;
    float cookProgress = 0.0f;   // 0.0 -> 1.0 completion
    float cookSweetTime = 0.0f;
    float cookTotalTime = 0.0f;
    float cookSfxCooldown = 0.0f;
    bool cookFlipPromptActive = false;
    float cookFlipPromptTimer = 0.0f;
    int cookFlipsTriggered = 0;
    int cookFlipsHit = 0;
    float cookDishBounce = 0.0f;

    // v3.1 Shared Minigame Arcade Juice (open spring, shake, combos, live quips, floating popups, rank stamp!)
    float openAnimTimer = 0.0f;
    float boardShake = 0.0f;
    int comboCount = 0;
    float comboTimer = 0.0f;
    float rankStampAnim = 0.0f;
    std::string liveQuipText;
    float liveQuipTimer = 0.0f;
    struct BoardPopup {
        float x = 0.0f;
        float y = 0.0f;
        float life = 0.0f;
        float maxLife = 0.75f;
        std::string text;
        sf::Color color = TextureStyleSpec::SCHEM_AMBER;
    };
    std::array<BoardPopup, 12> boardPopups{};

    // Textured FX burst pool (board space 320x224)
    struct MgFx {
        float x = 0.0f;
        float y = 0.0f;
        float life = 0.0f;
        float maxLife = 0.35f;
        int spriteIdx = 0; // 0=Air Puff, 1=Spark, 2=Star, 3=Cyber Zap
    };
    std::array<MgFx, 24> fx{};
};

// ============================================================================
// ACHIEVEMENTS & CONTEXTUAL STORY CHAT TUTORIAL PROGRESSION
// ============================================================================
enum class AchievementId : int {
    FIRST_BOOT = 0,
    PIPELINE_INSPECTOR = 1,
    HARDWARE_SHOPPER = 2,
    CRATE_RUNNER = 3,
    COOL_OPERATOR = 4,
    CONTRACT_CLOSER = 5,
    DUAL_CLUSTER = 6,
    TRIPLE_THREAT = 7,
    HIGH_THROUGHPUT = 8,
    FAMILY_FIRST = 9,
    GEAR_HEAD = 10,
    SELF_CARE = 11,
    CTO_FAVORITE = 12,
    TYCOON_DAY_5 = 13,
    FIREWALL_GUARDIAN = 14,
    MINIGAME_ACE = 15,
    SPRINT_RUNNER = 16,
    THERMAL_ARTISAN = 17,
    CABLE_ARCHITECT = 18,
    HOME_CHEF = 19,
    ON_CALL_HERO = 20,
    CAT_WHISPERER = 21,
    COUNT = 22
};

enum class TutorialId : int {
    ENTER_DATACENTER = 0,
    OPEN_SCHEMATIC = 1,
    OPEN_ADMIN_PC = 2,
    OPEN_HARDWARE_SHOP = 3,
    OPEN_BYTEMART_DINER = 4,
    OPEN_CLINIC = 5,
    OPEN_FAMILY_HOME = 6,
    OPEN_BOSS_OFFICE = 7,
    FIRST_THERMAL_OR_BREAKER = 8,
    FIRST_FIBER_LOOSE = 9,
    FIRST_HACKER_BREACH = 10,
    FIRST_HELPDESK_TICKET = 11,
    SPRINT_INTRO = 12,
    COUNT = 13
};

struct StoryChatEntry {
    std::string badgeTitle;   // e.g. "TUTORIAL TIP" or "ACHIEVEMENT!"
    std::string speaker;
    std::string text;
    int portraitId = 0;       // 0..5 = player char, 10=Boss, 11=Maya, 12=Dr.Vance, 13=Sam, 14=Vex, -2=Bit
    int portraitExpr = 0;     // 0=neutral, 1=happy, 2=surprised
    bool isAchievement = false;
    float durationSec = 10.5f;
    std::string contextKey;   // Validates relevance before showing (auto-prunes stale/out-of-sync cards!)
};

struct AchievementBannerState {
    bool active = false;
    std::string title;
    std::string rewardText;
    float timer = 0.0f;
    float maxTimer = 4.6f;
};

struct ProgressionState {
    uint32_t unlockedAchievementsMask = 0u;
    uint32_t seenTutorialsMask = 0u;
    int upgradesBought = 0;
    int cratesInstalled = 0;
    int maintenanceDone = 0;
    int contractsCompleted = 0;
    int rentsPaidOnTime = 0;
    int minigamesMastered = 0;
    float maxThroughputTok = 0.0f;

    std::deque<StoryChatEntry> chatQueue;
    bool chatActive = false;
    StoryChatEntry activeChat{};
    float activeChatTimer = 0.0f;
    float storyChatCooldown = 0.0f; // Calm breathing gap between queued story beats!
    float storyTypewriterChars = 0.0f;
    float storyOpenGraceTimer = 0.0f;
    uint32_t celebratedMissionStepsMask = 0u;
    float missionStepFlashTimer = 0.0f;

    AchievementBannerState banner{};
};

struct UiState {
    ActiveModal activeModal = ActiveModal::NONE;
    bool missionTrackerExpanded = true; // Collapsible Genshin-style left side Mission Tracker ([Tab])
    int pcTab = 0;      // 0=Hardware Upgrades, 1=AI Contracts, 2=Payroll & Finance
    int marketTab = 0;  // 0=Groceries & Meals, 1=Family Care & Home, 2=Personal Gear
    int roadmapTab = 0; // 0=Campaign & Home, 1=Architecture Mods, 2=Town Bonds
    int charSelectTab = 0; // 0=Technician & Shift, 1=Spouse & Home
    int activeTextField = -1; // -1=none, 0=playerName, 1=datacenterName, 2=spouseName
    float uiAnimTime = 0.0f;
    float modalAnimTimer = 0.0f; // Smooth reveal / stamp animation timer for modals
    ActiveModal prevRenderedModal = ActiveModal::NONE;
    float tabAnimTimer = 1.0f;   // Directional slide transition when switching tabs/pages
    int tabSlideDir = 1;
    float screenFadeAlpha = 0.0f; // Smooth AppScreen transition wipe (Title <-> CharSelect <-> Intro <-> Play)
    int screenFadeDir = 0;        // 0=idle, 1=fading out, -1=fading in
    AppScreen pendingAppScreen = AppScreen::TITLE_MENU;
    bool pendingSkipIntro = false;
    bool pendingStartFresh = false;
    float missionTrackerAnim01 = 1.0f; // Smooth horizontal slide for [Tab] Mission Tracker
    std::array<float, kMaxInventorySlots> invSlotBounce{};
    double displayCorpMoney = 420.0;
    double displayPersMoney = 180.0;
    float toastAnimTimer = 0.0f;
    std::string locationBannerText;
    float locationBannerTimer = 0.0f;

    // Stuck Vending Machine Snack Toy State
    int vendingPurchaseCount = 0;
    bool vendingItemStuck = false;
    InventoryItemKind vendingStuckKind = InventoryItemKind::NONE;
    std::string vendingStuckName;
    float vendingShakeAnimTimer = 0.0f;
    std::string vendingLastDispensed;
    bool vendingLastFailed = false;
    std::string dialogueSpeaker;
    std::string dialogueText;
    int dialoguePortraitId = -1; // -1=auto/none, 0..5=player, 10=boss, 11=family, 12=doctor, 13=clerk
    int dialoguePortraitExpr = 0; // 0=neutral, 1=happy, 2=surprised
    float dialogueTimer = 0.0f;
    std::string toastText;
    float toastTimer = 0.0f;
    sf::Color toastColor = TextureStyleSpec::SCHEM_GREEN;

    // v3.3 Unified modal routing & live HUD hitboxes
    bool returnToPauseMenu = false;
    bool blockModalInputThisFrame = false;
    std::vector<sf::FloatRect> hudExclusionRects;

    // v4.0 Readable Stacked Notification Feed (never overwrites concurrent alerts/deliveries!)
    struct NotificationCard {
        std::string title;
        std::string detail;
        sf::Color accent = TextureStyleSpec::SCHEM_GREEN;
        int iconKind = 0; // 0=info, 1=delivery, 2=coin, 3=warning, 4=heart, 5=alert
        float life = 4.2f;
        float maxLife = 4.2f;
        float slideAnim01 = 0.0f;
    };
    std::vector<NotificationCard> notifications;

    // v4.0 Family Phone Scrollable Viewport State
    float phoneScrollY = 0.0f;
    float phoneMaxScrollY = 0.0f;
    bool phoneDraggingScroll = false;

    // v4.0 Interactive Town Map Custom Pin State
    bool mapPinActive = false;
    sf::Vector2f mapPinWorldPos = {0.0f, 0.0f};
    std::string mapPinLabel;

    // v4.0 Rebindable Control Settings Capture State (-1 = none, 0..11 = action slot)
    int rebindingActionIdx = -1;

    // v4.0 Interactive Coach Mark / Spotlight Tutorial Overlay
    struct SpotlightOverlay {
        bool active = false;
        sf::FloatRect targetScreenRect{};
        std::string title;
        std::string hint;
        std::string stepKey;
    };
    SpotlightOverlay activeSpotlight{};
    uint32_t dismissedSpotlightsMask = 0u;
};

// ============================================================================
// EMOTIONAL CAMPAIGN, ARCHITECTURE MODS, BONDS, SURGES, DILEMMAS & DAY RITUAL
// ============================================================================
enum class ArchitectureModId : int {
    SPECULATIVE_DECODING = 0,  // 18% Golden Token Crit (2.5x $/TOK)
    CRYO_LOOP_OVERCLOCK = 1,   // +28% Clock GHz while Temp < 68C
    THERMAL_SURFING = 2,       // +35% Billing while Temp 72..82.9C
    CAPACITOR_BANK = 3,        // Absorbs 1 Breaker Trip/day -> 12s Overdrive
    ZERO_COPY_RDMA = 4,        // +30% HBM ceiling & -40% packet drops
    HONEYPOT_TRAP = 5,         // Repelling Vex siphons +$180 Corp + 20s Overdrive
    CAFFEINE_OVERCLOCK = 6,    // Coffee boost also adds +20% Server Billing
    NEIGHBORHOOD_FAVORITE = 7, // Helpdesk tickets pay 2x & double Bond XP
    AUTO_BLOWER_DRONE = 8,     // -50% dust buildup & auto-crimps fiber after 15s
    LEAN_KERNEL = 9,           // -22% PSU wattage load across all clusters
    BATCH_ARBITRAGE = 10,      // +100% Contract completion bonus (Corp & Pers)
    FLOW_RESONATOR = 11,       // Flow timer 90s & Overdrive triggers at x4
    COUNT = 12
};

enum class DailyForecastKind : int {
    CLEAR_NORMAL = 0,
    VIRAL_SURGE_DAY = 1,
    FLASH_HARDWARE_SALE = 2,
    HEATWAVE_WARNING = 3,
    INVESTOR_SPOT_CHECK = 4,
    DATE_NIGHT_BONUS = 5,
    CYBER_CHATTER_DOUBLE_BOUNTY = 6,
    COOL_RAIN_BONUS = 7,
    COUNT = 8
};

enum class NpcBondId : int {
    MAYA = 0,
    MR_HALE = 1,
    DR_VANCE = 2,
    MERCHANTS = 3,
    BIT_CAT = 4,
    COUNT = 5
};

struct NpcBondEntry {
    int xp = 0;        // Thresholds: Lv1=0, Lv2=60, Lv3=150, Lv4=280, Lv5=440
    int heartLevel = 1; // 1..5
};

struct TrafficSurgeState {
    bool active = false;
    bool isChapterClimax = false;
    bool isInvestorAudit = false;
    int chapterTarget = 0; // 1..5 when climax
    std::string title;
    std::string subtitle;
    float demandMult = 1.6f;
    float billingMult = 1.5f;
    float timeLeft = 0.0f;
    float maxTime = 45.0f;
    float reqProgress = 0.0f;
    float reqTarget = 350.0f;
    float maxAllowedTempC = 999.0f; // < 90 when thermal constraint active
    bool forbidBreakerTrip = false;
    bool failedConstraint = false;
    double rewardCorp = 150.0;
    double rewardPers = 50.0;
};

struct DayLedgerSnapshot {
    int dayNumber = 1;
    double startCompany = 420.0;
    double startPersonal = 180.0;
    double netCompany = 0.0;
    double netPersonal = 0.0;
    double finesPaid = 0.0;
    double powerBillsPaid = 0.0;
    double debtInterestAdded = 0.0;
    double tokensProcessed = 0.0;
    float peakTokPerSec = 0.0f;
    bool beatAllTimePeak = false;
    int slaGoodSamples = 0;
    int slaTotalSamples = 0;
    int sRanksEarned = 0;
    int crisesSolved = 0;
    int contractsFinished = 0;
    bool cookedWithMaya = false;
    bool cameHomeLate = false;
    bool rentMissedToday = false;
    bool earlyIdleSkip = false;
    double studioIncomePaid = 0.0;
    double dailyBonusPers = 0.0;
    char dailyGrade = 'B';
    std::string mayaReaction;
    int mayaExpr = 1; // 0=neutral, 1=happy, 2=surprised/worried
};

struct DilemmaState {
    bool active = false;
    int dilemmaId = -1;
    std::string title;
    std::string speaker;
    int portraitId = 11;
    int portraitExpr = 2;
    std::string prompt;
    std::string choiceALabel;
    std::string choiceASub;
    std::string choiceBLabel;
    std::string choiceBSub;
};

struct ChapterCutsceneState {
    bool active = false;
    bool isGrandFinale = false;
    int promotedToChapter = 2; // 2..6
    std::string badge;
    std::string headline;
    std::string subline;
    std::string quoteSpeaker;
    std::string quoteText;
    int quotePortraitId = 11;
    int quotePortraitExpr = 1;
    float animTimer = 0.0f;
};

struct CampaignState {
    int chapter = 1;                   // 1..5 Campaign Chapters; 6 = Endless Prestige
    bool campaignCompleted = false;
    bool endlessModeActive = false;
    int prestigeLevel = 0;
    int endlessContractCycle = 0;      // Scales demand & pay cleanly past Frontier AGI!
    int reputationStars = 0;           // 0..5 City/Industry Reputation Stars

    // Build-Crafting: Up to 4 Architecture Mods drafted 1-of-3 per milestone
    std::array<int, 4> equippedMods = {-1, -1, -1, -1};
    int equippedModCount = 0;
    std::array<int, 3> draftPool = {-1, -1, -1};
    bool modDraftReady = false;

    // Live Contract SLA & Flow Overdrive ("IN THE ZONE")
    float contractSla01 = 1.0f;
    int goldSlaContracts = 0;
    float overdriveTimer = 0.0f;
    float critRollAccum = 0.0f;
    float critFlashTimer = 0.0f;
    float autoFiberTimer = 0.0f;
    bool capacitorUsedToday = false;
    bool freeEspressoUsedToday = false;
    int freeClinicCooldownDays = 0;
    bool dinnerPingSentToday = false;
    bool bitWarningSent = false;

    // Climax / Surge / Forecast / Day-End / Bonds / Dilemmas
    DailyForecastKind todayForecast = DailyForecastKind::CLEAR_NORMAL;
    DailyForecastKind tomorrowForecast = DailyForecastKind::VIRAL_SURGE_DAY;
    bool chapterClimaxDone = false;
    float randomSurgeCooldown = 140.0f;
    TrafficSurgeState surge{};
    float allTimePeakTokPerSec = 0.0f;
    int dayStreakCount = 0;
    DayLedgerSnapshot today{};
    DayLedgerSnapshot lastDaySummary{};
    std::array<NpcBondEntry, static_cast<size_t>(NpcBondId::COUNT)> bonds{};
    DilemmaState dilemma{};
    ChapterCutsceneState cutscene{};
    uint32_t seenDilemmasMask = 0u;
    uint32_t epilogueFlagsMask = 0u; // bit0=MayaShowcase, bit1=ClinicMRI, bit2=RefusedVexBribe, bit3=PrototypedChip, bit4=SavedKitten
    int lastDilemmaDay = 0;
    float pendingDilemmaDelaySec = 0.0f; // Calm morning grace period before Dilemma triggers!
    bool mortgagePaidOff = false;        // Home Tier 4 emotional milestone!
    int totalDilemmasResolved = 0;
};

// ============================================================================
// TOP-LEVEL GAME CONTEXT
// ============================================================================
struct GameContext {
    AppScreen appScreen = AppScreen::TITLE_MENU;
    PlayerProfile profile;
    SettingsState settings;
    SaveSummary saveSummary;
    IntroStoryState intro;
    bool quitRequested = false;
    float titleCamPhase = 0.0f;

    WorldState world;
    ServerRackState server;
    TechnicianState tech;
    EconomyState economy;
    ProgressionState progression;
    CampaignState campaign;
    MinigameState minigame;
    TransitionState transition;
    UiState ui;
    InputState input;

    // Camera / viewport metrics (Module 1)
    int screenWidth = 1920;
    int screenHeight = 1080;
    int integerScale = 2;
    float baseDisplayScale = 1.0f;
    float targetZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
    float smoothZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
    bool borderlessFullscreen = true;
    sf::View worldView{};
    sf::View uiView{};
    sf::Vector2f smoothCamTarget = {0.0f, 0.0f};
    double simTime = 0.0;
    int lastAutosaveDay = 1;
};

} // namespace yit
