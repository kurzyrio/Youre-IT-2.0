#include "ui.hpp"
#include "math_utils.hpp"
#include "render.hpp"
#include "save_system.hpp"
#include "sim.hpp"
#include "world.hpp"
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace yit {

namespace {

struct StoryLineDef {
    std::string speaker;
    std::string text;
    std::string bubble;
    int portraitId = 99;   // 99=player, 10=boss, 11=spouse
    int portraitExpr = 0;  // 0=neutral, 1=happy, 2=surprised
    bool bubbleOnPlayer = true;
    bool comicSpotlight = false;
};

int GetBeatLineCount(int beatIdx) {
    if (beatIdx == 0) return 3; // Cozy home flashback: Spouse worry -> Phone offer ping -> Spouse cheer!
    if (beatIdx == 1) return 2; // Tech Ave arrival: Mr. Hale welcome -> Player ready (+ walk into HQ door!)
    if (beatIdx == 2) return 2; // Inside Datacenter tour: Rack C1 briefing -> Handover keys & Bit meow!
    if (beatIdx == 3) return 1; // Golden Comic-Ray Spotlight Finale ("YOU'RE IT!")
    return 0;
}

StoryLineDef GetStoryLine(const GameContext& ctx, int beatIdx, int lineIdx) {
    const std::string pName = ctx.profile.playerName.empty() ? "Alex" : ctx.profile.playerName;
    const std::string dcName = ctx.profile.datacenterName.empty() ? "NEXUS LABS" : ctx.profile.datacenterName;
    const std::string spName = GetSpouseDisplayName(ctx.profile);
    const auto& spArch = GetSpouseArchetype(ctx.profile.spouseId);

    if (beatIdx == 0) {
        if (lineIdx == 0) {
            return {
                spName,
                fmt::format("Rent is due soon, {}... We really need a steady break this month.", pName),
                "Rent notice...",
                11, 2, false, false
            };
        }
        if (lineIdx == 1) {
            return {
                pName,
                fmt::format("Wait - my phone just buzzed! An urgent offer from Mr. Hale to run {}!", dcName),
                "!! NEW OFFER !!",
                99, 1, true, false
            };
        }
        return {
            spName,
            spArch.introCheer,
            "You got this!",
            11, 1, false, false
        };
    }

    if (beatIdx == 1) {
        if (lineIdx == 0) {
            return {
                "Mr. Hale (CTO)",
                fmt::format("Right on time, {}! Welcome to {} - our AI traffic is spiking and the racks need a chief tech.", pName, dcName),
                "Welcome aboard!",
                10, 0, false, false
            };
        }
        return {
            pName,
            "Count on me, Mr. Hale! Let's step inside and inspect the starter cluster.",
            "Ready!",
            99, 1, true, false
        };
    }

    if (beatIdx == 2) {
        if (lineIdx == 0) {
            return {
                "Mr. Hale (CTO)",
                "Cluster C1 is already humming! Keep thermals below 83C, balance PSU rails, and expand via the Admin PC.",
                "Watch 83C!",
                10, 2, false, false
            };
        }
        return {
            "Mr. Hale (CTO)",
            fmt::format("The server hall is all yours, {}. Keep {} online - even Bit the Cat is rooting for you!", pName, dcName),
            "All yours!",
            10, 1, false, false
        };
    }

    // Beat 3: Golden Comic-Ray Spotlight Finale!
    return {
        pName,
        fmt::format("Company cash upgrades {}, my salary keeps {} smiling at home. Time to light up the racks - I'm IT!", dcName, spName),
        "YOU'RE IT!",
        99, 1, true, true
    };
}

void DrawComicSunburstBackdrop(sf::RenderTarget& target, float sw, float sh, float timeSec) {
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {245, 198, 68, 255});
    const sf::Vector2f center{sw * 0.5f, sh * 0.43f};
    const float radius = std::hypot(sw, sh);
    constexpr int kRays = 20;
    const float rot = timeSec * 0.30f;

    sf::VertexArray tris(sf::PrimitiveType::Triangles);
    for (int i = 0; i < kRays; ++i) {
        const float a0 = rot + (static_cast<float>(i) / static_cast<float>(kRays)) * math::TwoPi();
        const float a1 = a0 + (0.48f / static_cast<float>(kRays)) * math::TwoPi();
        const sf::Color col = (i % 2 == 0) ? sf::Color{255, 234, 140, 240}
                                           : sf::Color{242, 168, 48, 220};
        tris.append(sf::Vertex{center, {255, 248, 214, 255}});
        tris.append(sf::Vertex{{center.x + std::cos(a0) * radius, center.y + std::sin(a0) * radius}, col});
        tris.append(sf::Vertex{{center.x + std::cos(a1) * radius, center.y + std::sin(a1) * radius}, col});
    }
    target.draw(tris);

    // Orbiting cyan & cream tech sparkle diamonds around center spotlight
    for (int k = 0; k < 10; ++k) {
        const float ang = timeSec * 0.95f + static_cast<float>(k) * (math::TwoPi() / 10.0f);
        const float dist = 165.0f + 18.0f * std::sin(timeSec * 2.6f + static_cast<float>(k));
        const float sx = std::round(center.x + std::cos(ang) * dist);
        const float sy = std::round(center.y + std::sin(ang) * dist * 0.58f);
        const sf::Color sc = (k % 2 == 0) ? TextureStyleSpec::SCHEM_TAB_CYAN : sf::Color{255, 250, 230, 255};
        DrawFilledRect(target, {{sx - 6.0f, sy - 1.0f}, {13.0f, 3.0f}}, sc);
        DrawFilledRect(target, {{sx - 1.0f, sy - 6.0f}, {3.0f, 13.0f}}, sc);
    }

    // Celebratory fluttering pixel confetti ribbons drifting down softly
    static constexpr sf::Color kConfetti[5] = {
        {127, 231, 242, 245}, {255, 138, 178, 245}, {46, 213, 115, 245},
        {255, 250, 224, 245}, {245, 108, 92, 245}
    };
    for (int i = 0; i < 24; ++i) {
        const float fi = static_cast<float>(i);
        const float cx = std::fmod(fi * 97.3f + std::sin(timeSec * 2.1f + fi) * 26.0f + sw, sw);
        const float cy = std::fmod(fi * 43.7f + timeSec * (52.0f + static_cast<float>(i % 4) * 14.0f), sh * 0.78f);
        const float w = (static_cast<int>(timeSec * 6.0f + fi) % 2 == 0) ? 8.0f : 5.0f;
        const float h = (static_cast<int>(timeSec * 6.0f + fi) % 2 == 0) ? 5.0f : 8.0f;
        DrawFilledRect(target, {{std::round(cx), std::round(cy)}, {w, h}}, kConfetti[i % 5]);
    }
}

void DrawWarmLampDustMotes(sf::RenderTarget& target, float sw, float sh, float timeSec) {
    for (int i = 0; i < 18; ++i) {
        const float fi = static_cast<float>(i);
        const float mx = std::fmod(fi * 113.0f + timeSec * (7.0f + static_cast<float>(i % 3) * 3.0f), sw);
        const float my = 70.0f + std::fmod(fi * 67.0f + std::sin(timeSec * 0.9f + fi) * 24.0f + sh, sh * 0.58f);
        const uint8_t a = static_cast<uint8_t>(65.0f + 55.0f * (0.5f + 0.5f * std::sin(timeSec * 2.2f + fi * 1.3f)));
        DrawFilledRect(target, {{std::round(mx), std::round(my)}, {3.0f, 3.0f}}, {255, 238, 186, a});
    }
}

void BeginBeatTransition(IntroStoryState& intro, int nextBeat, int nextLine = 0) {
    if (intro.beatFadeDir == 1) return;
    intro.pendingBeatIdx = nextBeat;
    intro.pendingLineIdx = nextLine;
    intro.beatFadeDir = 1;
}

void FinishIntroIntoGameplay(GameContext& ctx, const AudioBank& audio) {
    // Restore spouse cleanly to Home starting spot and close Datacenter exterior door
    for (auto& npc : ctx.world.npcs) {
        if (npc.role == NpcRole::FAMILY_PARTNER) {
            npc.pos = {6.2f * 32.0f, 8.2f * 32.0f};
            npc.facing = FacingDir::WEST;
            npc.isMoving = false;
        }
    }
    for (auto& d : ctx.world.doors) {
        if (d.scene == SceneId::EXTERIOR_CITY && d.destScene == SceneId::INTERIOR_DATACENTER) {
            d.isOpen = false;
            d.openAnim01 = 0.0f;
        }
    }

    ctx.world.activeScene = SceneId::EXTERIOR_CITY;
    ctx.tech.pos = {17.5f * TextureStyleSpec::TILE_SIZE, 19.0f * TextureStyleSpec::TILE_SIZE};
    ctx.tech.facing = FacingDir::NORTH;
    ctx.tech.isMoving = false;
    ctx.targetZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
    ctx.smoothZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
    ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    ctx.worldView.setSize({sw / (ctx.baseDisplayScale * ctx.smoothZoom),
                           sh / (ctx.baseDisplayScale * ctx.smoothZoom)});
    ctx.worldView.setCenter(ctx.smoothCamTarget);

    ctx.appScreen = AppScreen::PLAYING;
    ctx.ui.activeModal = ActiveModal::NONE;
    ctx.ui.toastText = fmt::format("Welcome to {}, {}! Enter Datacenter [E] to start your shift!",
                                   ctx.profile.datacenterName, ctx.profile.playerName);
    ctx.ui.toastColor = TextureStyleSpec::SCHEM_TAB_CYAN;
    ctx.ui.toastTimer = 5.5f;
    SaveGameToDisk(ctx);
    RefreshSaveSummary(ctx.saveSummary);
    audio.PlayCoin();
}

} // namespace

void InitIntroStory(GameContext& ctx) {
    ctx.intro = IntroStoryState{};
    ctx.intro.beatIdx = 0;
    ctx.intro.lineIdx = 0;
    ctx.intro.beatTimer = 0.0f;
    ctx.intro.lineTimer = 0.0f;
    ctx.intro.typewriterChars = 0.0f;
    ctx.intro.typewriterPauseTimer = 0.0f;
    ctx.intro.autoWaitTimer = 0.0f;
    ctx.intro.curtainOpen01 = 0.0f;
    ctx.intro.spotlightTimer = 0.0f;
    ctx.intro.fanfarePlayed = false;
    ctx.intro.beatFadeAlpha = 0.0f;
    ctx.intro.beatFadeDir = 0;
    ctx.intro.dialoguePop01 = 0.0f;
    ctx.intro.portraitPop01 = 1.0f;
    ctx.intro.bubblePop01 = 0.0f;
    ctx.intro.phonePingTimer = 0.0f;
    ctx.intro.phonePingPlayed = false;
    ctx.intro.beat1WalkIntoDoor = false;
    ctx.intro.doorWalkT = 0.0f;
    ctx.intro.lastPortraitSpeaker = -999;

    // Position your chosen Spouse cleanly in Beat 0 apartment so they never drift off-camera!
    for (auto& npc : ctx.world.npcs) {
        if (npc.role == NpcRole::FAMILY_PARTNER) {
            npc.scene = SceneId::INTERIOR_HOME;
            npc.pos = {6.8f * 32.0f, 8.2f * 32.0f};
            npc.facing = FacingDir::WEST;
            npc.isMoving = false;
            npc.emoteKind = 0;
            npc.emoteTimer = 0.0f;
        }
    }
}

void UpdateAndRenderIntroStory(sf::RenderTarget& target, GameContext& ctx,
                               const AssetPack& assets, const AudioBank& audio, float dt) {
    ctx.ui.uiAnimTime += dt;
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const int cid = std::clamp(ctx.profile.characterId, 0, 5);
    const int sid = std::clamp(ctx.profile.spouseId, 0, 3);

    // Pause intro choreography cleanly while the outer AppScreen fade-in is still revealing Beat 0!
    const bool outerFadeBlocking = (ctx.ui.screenFadeDir != 0 && ctx.ui.screenFadeAlpha > 0.25f);
    const float storyDt = outerFadeBlocking ? 0.0f : dt;

    // Handle smooth internal cinematic cross-fade between story beats!
    if (ctx.intro.beatFadeDir == 1) {
        ctx.intro.beatFadeAlpha = std::min(1.0f, ctx.intro.beatFadeAlpha + dt * 2.4f);
        if (ctx.intro.beatFadeAlpha >= 1.0f) {
            ctx.intro.beatIdx = ctx.intro.pendingBeatIdx;
            ctx.intro.lineIdx = ctx.intro.pendingLineIdx;
            ctx.intro.beatTimer = 0.0f;
            ctx.intro.lineTimer = 0.0f;
            ctx.intro.typewriterChars = 0.0f;
            ctx.intro.typewriterPauseTimer = 0.0f;
            ctx.intro.autoWaitTimer = 0.0f;
            ctx.intro.dialoguePop01 = 0.0f;
            ctx.intro.bubblePop01 = 0.0f;
            ctx.intro.beat1WalkIntoDoor = false;
            ctx.intro.doorWalkT = 0.0f;
            ctx.intro.lastPortraitSpeaker = -999;
            ctx.intro.beatFadeDir = -1;
        }
    } else if (ctx.intro.beatFadeDir == -1) {
        ctx.intro.beatFadeAlpha = std::max(0.0f, ctx.intro.beatFadeAlpha - dt * 2.2f);
        if (ctx.intro.beatFadeAlpha <= 0.0f) {
            ctx.intro.beatFadeDir = 0;
        }
    }

    // -------------------------------------------------------------------------
    // BEAT 4: SMOOTH VELVET CURTAIN OPEN HANDOFF INTO LIVE EXTERIOR_CITY!
    // (Fixed camera snap bug: updates worldView continuously every frame!)
    // -------------------------------------------------------------------------
    if (ctx.intro.beatIdx >= 4) {
        ctx.world.activeScene = SceneId::EXTERIOR_CITY;
        ctx.tech.pos = {17.5f * TextureStyleSpec::TILE_SIZE, 19.0f * TextureStyleSpec::TILE_SIZE};
        ctx.tech.facing = FacingDir::NORTH;
        ctx.tech.isMoving = false;
        ctx.tech.walkAnimFrame = static_cast<int>(ctx.ui.uiAnimTime * 2.2f) % 4;
        ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};

        ctx.intro.curtainOpen01 = std::min(1.0f, ctx.intro.curtainOpen01 + dt * 0.78f);
        const float ease = EaseOutCubic(ctx.intro.curtainOpen01);
        ctx.targetZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
        ctx.smoothZoom = math::Lerp(2.05f, TextureStyleSpec::DEFAULT_USER_ZOOM, ease);
        const float zoom4 = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);
        ctx.worldView.setSize({sw / zoom4, sh / zoom4});
        ctx.worldView.setCenter(math::RoundVec(ctx.smoothCamTarget * zoom4) / zoom4);

        RenderWorldScene(target, ctx, assets);
        target.setView(ctx.uiView);

        const float topH = 54.0f * (1.0f - ease);
        const float botH = 156.0f * (1.0f - ease);
        const float sideW = 28.0f * (1.0f - ease);
        if (topH > 1.0f) {
            DrawFilledRect(target, {{0.0f, 0.0f}, {sw, topH}}, {54, 28, 30, 255});
            DrawFilledRect(target, {{0.0f, topH - 3.0f}, {sw, 3.0f}}, TextureStyleSpec::UI_AMBER_BTN);
        }
        if (botH > 1.0f) {
            DrawFilledRect(target, {{0.0f, sh - botH}, {sw, botH}}, {54, 28, 30, 255});
            DrawFilledRect(target, {{0.0f, sh - botH}, {sw, 3.0f}}, TextureStyleSpec::UI_AMBER_BTN);
        }
        if (sideW > 1.0f) {
            DrawFilledRect(target, {{0.0f, 0.0f}, {sideW, sh}}, {126, 36, 42, 255});
            DrawFilledRect(target, {{sw - sideW, 0.0f}, {sideW, sh}}, {126, 36, 42, 255});
        }

        if (ctx.intro.beatFadeAlpha > 0.01f) {
            const uint8_t fa = static_cast<uint8_t>(std::clamp(ctx.intro.beatFadeAlpha * 255.0f, 0.0f, 255.0f));
            DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {14, 10, 20, fa});
        }

        if (ctx.intro.curtainOpen01 >= 1.0f) {
            FinishIntroIntoGameplay(ctx, audio);
        }
        return;
    }

    ctx.intro.beatTimer += storyDt;

    // Give each beat a calm 0.55s establishing-shot breath before dialogue springs up & types!
    const bool establishingShot = (ctx.intro.lineIdx == 0 && ctx.intro.beatTimer < 0.55f);
    if (!establishingShot && ctx.intro.beatFadeDir == 0 && !ctx.intro.beat1WalkIntoDoor) {
        ctx.intro.lineTimer += storyDt;
        ctx.intro.dialoguePop01 = std::min(1.0f, ctx.intro.dialoguePop01 + storyDt * 4.2f);
        ctx.intro.bubblePop01 = std::min(1.0f, ctx.intro.bubblePop01 + storyDt * 5.2f);
    }
    ctx.intro.portraitPop01 = std::min(1.0f, ctx.intro.portraitPop01 + storyDt * 6.0f);

    const StoryLineDef line = GetStoryLine(ctx, ctx.intro.beatIdx, ctx.intro.lineIdx);
    const int curSpeakerKey = line.portraitId;
    if (curSpeakerKey != ctx.intro.lastPortraitSpeaker) {
        ctx.intro.lastPortraitSpeaker = curSpeakerKey;
        ctx.intro.portraitPop01 = 0.0f;
    }

    // Natural RPG typewriter pacing (18.5 chars/s + gentle micro-pauses on punctuation!)
    const float prevChars = ctx.intro.typewriterChars;
    const float fullLen = static_cast<float>(line.text.size());
    if (!establishingShot && ctx.intro.beatFadeDir == 0 && !ctx.intro.beat1WalkIntoDoor) {
        if (ctx.intro.typewriterPauseTimer > 0.0f) {
            ctx.intro.typewriterPauseTimer = std::max(0.0f, ctx.intro.typewriterPauseTimer - storyDt);
        } else if (ctx.intro.typewriterChars < fullLen) {
            ctx.intro.typewriterChars = std::min(fullLen, ctx.intro.typewriterChars + storyDt * 18.5f);
            const int prevI = static_cast<int>(prevChars);
            const int curI = static_cast<int>(ctx.intro.typewriterChars);
            if (curI > prevI && curI > 0 && curI < static_cast<int>(fullLen)) {
                const char ch = line.text[static_cast<size_t>(curI - 1)];
                if (ch == '.' || ch == '!' || ch == '?') {
                    ctx.intro.typewriterPauseTimer = 0.14f;
                } else if (ch == ',' || ch == '-') {
                    ctx.intro.typewriterPauseTimer = 0.07f;
                }
                if (curI % 3 == 0 && ch != ' ') {
                    audio.PlayVoiceBlip(line.portraitId == 99 ? cid : line.portraitId, sid);
                }
            }
        }
    }
    const int curInt = static_cast<int>(ctx.intro.typewriterChars);

    if (line.comicSpotlight && !ctx.intro.fanfarePlayed && ctx.intro.beatFadeDir == 0) {
        ctx.intro.fanfarePlayed = true;
        audio.PlayFanfare();
    }

    // -------------------------------------------------------------------------
    // STAGE RENDERING & CHOREOGRAPHY PER STORY BEAT
    // -------------------------------------------------------------------------
    sf::Vector2f playerScreenAnchor{sw * 0.44f, sh * 0.46f};
    sf::Vector2f partnerScreenAnchor{sw * 0.58f, sh * 0.46f};
    std::string sceneBanner;

    if (ctx.intro.beatIdx == 3 || line.comicSpotlight) {
        // BEAT 3: GOLDEN COMIC-RAY SPOTLIGHT FINALE (Hero + Chosen Spouse Cheering Side-by-Side!)
        ctx.intro.spotlightTimer += storyDt;
        target.setView(ctx.uiView);
        DrawComicSunburstBackdrop(target, sw, sh, ctx.intro.spotlightTimer);

        const float jumpArc = std::abs(std::sin(ctx.intro.spotlightTimer * 4.2f)) * 18.0f;
        const float spJumpArc = std::abs(std::sin(ctx.intro.spotlightTimer * 4.2f + 0.9f)) * 13.0f;
        const int animF = static_cast<int>(ctx.intro.spotlightTimer * 6.5f) % 4;
        const sf::Vector2f heroPos{sw * 0.44f, sh * 0.45f - jumpArc};
        const sf::Vector2f spousePos{sw * 0.57f, sh * 0.45f - spJumpArc};

        const sf::Texture& spSheet = HasTexture(assets.spouseWalkVariants[static_cast<size_t>(sid)])
                                   ? assets.spouseWalkVariants[static_cast<size_t>(sid)]
                                   : assets.npcFamilyWalk;

        DrawCharacterPreviewSprite(target, assets.playerWalkVariants[static_cast<size_t>(cid)],
                                   heroPos, FacingDir::SOUTH, animF, 3.25f);
        DrawCharacterPreviewSprite(target, spSheet,
                                   spousePos, FacingDir::SOUTH, (animF + 2) % 4, 3.05f);

        // Floating celebratory heart between Technician & Spouse!
        if (HasTexture(assets.worldFxSprites)) {
            const float hb = std::sin(ctx.intro.spotlightTimer * 4.5f) * 6.0f;
            sf::Sprite hSp(assets.worldFxSprites, {{0, 0}, {32, 32}});
            hSp.setPosition({std::round(sw * 0.505f - 16.0f), std::round(sh * 0.30f + hb)});
            hSp.setScale({1.1f, 1.1f});
            target.draw(hSp);
        }

        // Animated slam-in "YOU'RE IT!" comic ribbon above them
        const float stampPop = EaseOutBack(std::min(1.0f, ctx.intro.spotlightTimer * 2.4f));
        const std::string bangTxt = fmt::format("SHIFT ONE AT {}!", ctx.profile.datacenterName);
        const float bw = MeasureUiTextW(assets, bangTxt, 20.0f) + 46.0f;
        const sf::FloatRect bRect{{std::round((sw - bw) * 0.5f), std::round(76.0f - (1.0f - stampPop) * 28.0f)}, {bw, 40.0f}};
        DrawFilledRect(target, bRect, {184, 58, 59, 248});
        DrawRectOutline(target, bRect, 2.5f, {255, 244, 202, 255});
        DrawUiText(target, assets, bangTxt, bRect.position.x + 23.0f, bRect.position.y + 9.0f,
                   20.0f, {255, 250, 230, 255});

        playerScreenAnchor = {heroPos.x, heroPos.y - 122.0f};
        partnerScreenAnchor = {spousePos.x, spousePos.y - 116.0f};
    } else if (ctx.intro.beatIdx == 0) {
        // BEAT 0: Cozy Nostalgic Apartment Flashback w/ Real Selected Spouse Sprite + Phone Ping FX!
        sceneBanner = "FLASHBACK  -  LATE NIGHT AT HOME";
        ctx.world.activeScene = SceneId::INTERIOR_HOME;

        // Player excites & hops on Line 1 ("!! NEW OFFER !!"), Spouse hops happily on Line 2!
        const float playerHop = (ctx.intro.lineIdx == 1 && ctx.intro.lineTimer < 0.85f)
                              ? (-std::abs(std::sin(ctx.intro.lineTimer * 9.0f)) * 7.0f)
                              : 0.0f;
        const float spouseHop = (ctx.intro.lineIdx == 2 && ctx.intro.lineTimer < 0.85f)
                              ? (-std::abs(std::sin(ctx.intro.lineTimer * 8.0f)) * 6.0f)
                              : 0.0f;

        ctx.tech.pos = {5.0f * 32.0f, 8.2f * 32.0f + playerHop};
        ctx.tech.facing = FacingDir::EAST;
        ctx.tech.isMoving = false;
        ctx.tech.walkAnimFrame = static_cast<int>(ctx.intro.beatTimer * 2.2f) % 4;

        sf::Vector2f spouseWorldPos{6.8f * 32.0f, 8.2f * 32.0f};
        for (auto& npc : ctx.world.npcs) {
            if (npc.role == NpcRole::FAMILY_PARTNER) {
                npc.scene = SceneId::INTERIOR_HOME;
                npc.pos = {6.8f * 32.0f, 8.2f * 32.0f + spouseHop};
                npc.facing = FacingDir::WEST;
                npc.isMoving = false;
                npc.animFrame = static_cast<int>(ctx.intro.beatTimer * 2.4f) % 4;
                npc.emoteKind = (ctx.intro.lineIdx == 2) ? 1 : 0;
                npc.emoteTimer = (ctx.intro.lineIdx == 2) ? 1.0f : 0.0f;
                spouseWorldPos = npc.pos;
            }
        }

        // Trigger animated Phone Ping FX + SFX right when Line 1 begins!
        if (ctx.intro.lineIdx == 1) {
            ctx.intro.phonePingTimer += storyDt;
            if (!ctx.intro.phonePingPlayed) {
                ctx.intro.phonePingPlayed = true;
                audio.PlayTicketPing();
                SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_HOME,
                                       {ctx.tech.pos.x, ctx.tech.pos.y - 36.0f},
                                       WorldState::ParticleKind::SPARKLE, 5);
            }
        } else if (ctx.intro.lineIdx == 2 && ctx.intro.lineTimer < 0.08f && storyDt > 0.0f) {
            SpawnFloatingParticles(ctx.world, SceneId::INTERIOR_HOME,
                                   {spouseWorldPos.x, spouseWorldPos.y - 36.0f},
                                   WorldState::ParticleKind::HEART, 5);
        }

        // Gentle slow cinematic push-in toward the couple
        const float pushT = EaseOutCubic(std::min(1.0f, ctx.intro.beatTimer / 6.0f));
        ctx.smoothZoom = math::Lerp(1.94f, 2.10f, pushT);
        ctx.targetZoom = ctx.smoothZoom;
        ctx.smoothCamTarget = {math::Lerp(5.8f, 5.95f, pushT) * 32.0f, 7.25f * 32.0f};
        const float zoom0 = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);
        ctx.worldView.setSize({sw / zoom0, sh / zoom0});
        ctx.worldView.setCenter(math::RoundVec(ctx.smoothCamTarget * zoom0) / zoom0);
        RenderWorldScene(target, ctx, assets);

        target.setView(ctx.uiView);
        // Nostalgic warm-sepia cinema tint + softly drifting golden lamp motes
        DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {46, 38, 34, 114});
        DrawWarmLampDustMotes(target, sw, sh, ctx.ui.uiAnimTime);

        playerScreenAnchor = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f});
        partnerScreenAnchor = WorldToScreenExact(ctx, {spouseWorldPos.x, spouseWorldPos.y - 46.0f});

        // Expanding cyan Phone Buzz signal rings above player during Line 1!
        if (ctx.intro.lineIdx == 1 && ctx.intro.phonePingTimer < 2.2f) {
            for (int r = 0; r < 2; ++r) {
                const float rt = std::fmod(ctx.intro.phonePingTimer * 1.15f + static_cast<float>(r) * 0.5f, 1.0f);
                const float rad = 10.0f + rt * 52.0f;
                const uint8_t ra = static_cast<uint8_t>((1.0f - rt) * 215.0f);
                sf::CircleShape ring(rad, 28);
                ring.setOrigin({rad, rad});
                ring.setPosition({playerScreenAnchor.x, playerScreenAnchor.y + 22.0f});
                ring.setFillColor(sf::Color::Transparent);
                ring.setOutlineThickness(2.5f);
                ring.setOutlineColor({127, 231, 242, ra});
                target.draw(ring);
            }
        }
    } else if (ctx.intro.beatIdx == 1) {
        // BEAT 1: Next Morning — Unhurried walk along Tech Ave up to Datacenter HQ + real door walk-in!
        sceneBanner = "THE NEXT MORNING  -  TECH AVENUE";
        ctx.world.activeScene = SceneId::EXTERIOR_CITY;
        ctx.world.timeOfDay01 = 0.36f; // Crisp bright golden morning

        const float walkT = EaseOutCubic(std::clamp(ctx.intro.beatTimer / 3.2f, 0.0f, 1.0f));
        const float startX = 12.2f * 32.0f;
        const float stopX = 16.8f * 32.0f;
        float px = math::Lerp(startX, stopX, walkT);
        float py = 19.2f * 32.0f;
        FacingDir pFace = FacingDir::EAST;
        bool pMoving = (walkT < 0.985f);

        // End-of-Beat-1 choreographed walk north into the Datacenter doors!
        if (ctx.intro.beat1WalkIntoDoor) {
            ctx.intro.doorWalkT = std::min(1.0f, ctx.intro.doorWalkT + storyDt * 1.05f);
            const float wt = EaseOutCubic(ctx.intro.doorWalkT);
            px = math::Lerp(stopX, 17.5f * 32.0f, std::min(1.0f, wt * 1.4f));
            py = math::Lerp(19.2f * 32.0f, 18.0f * 32.0f, wt);
            pFace = FacingDir::NORTH;
            pMoving = (ctx.intro.doorWalkT < 0.96f);
            for (auto& d : ctx.world.doors) {
                if (d.scene == SceneId::EXTERIOR_CITY && d.destScene == SceneId::INTERIOR_DATACENTER) {
                    if (!d.isOpen) {
                        d.isOpen = true;
                        audio.PlayDoor();
                    }
                }
            }
            if (ctx.intro.doorWalkT >= 1.0f) {
                BeginBeatTransition(ctx.intro, 2, 0);
            }
        } else if (pMoving && std::fmod(ctx.intro.beatTimer, 0.42f) < storyDt) {
            SpawnFloatingParticles(ctx.world, SceneId::EXTERIOR_CITY, {px - 6.0f, py - 2.0f},
                                   WorldState::ParticleKind::DUST_A, 1);
        }

        ctx.tech.pos = {px, py};
        ctx.tech.facing = pFace;
        ctx.tech.isMoving = pMoving;
        ctx.tech.walkAnimFrame = pMoving ? (static_cast<int>(ctx.ui.uiAnimTime * 7.5f) % 4)
                                         : (static_cast<int>(ctx.ui.uiAnimTime * 2.2f) % 4);

        // Smooth camera glides gently along Tech Courtyard to frame both player and Datacenter HQ!
        ctx.smoothCamTarget = {math::Lerp(15.2f, 17.5f, walkT) * 32.0f, 17.6f * 32.0f};
        ctx.smoothZoom = math::Lerp(1.82f, 1.92f, walkT);
        ctx.targetZoom = ctx.smoothZoom;
        const float zoom1 = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);
        ctx.worldView.setSize({sw / zoom1, sh / zoom1});
        ctx.worldView.setCenter(math::RoundVec(ctx.smoothCamTarget * zoom1) / zoom1);
        RenderWorldScene(target, ctx, assets);

        // Draw Mr. Hale welcoming you cleanly outside the Datacenter front doors (with subtle step-in!)
        target.setView(ctx.uiView);
        const float haleStepX = math::Lerp(19.4f, 18.6f, std::min(1.0f, ctx.intro.beatTimer / 2.2f));
        const bool haleStepping = (ctx.intro.beatTimer < 2.15f);
        const sf::Vector2f bossScr = WorldToScreenExact(ctx, {haleStepX * 32.0f, 19.2f * 32.0f});
        const float spriteScale = ctx.baseDisplayScale * ctx.smoothZoom;
        const sf::Texture& haleTex = (haleStepping && HasTexture(assets.npcBossWalk)) ? assets.npcBossWalk : assets.npcBoss;
        const int haleFrame = haleStepping ? (static_cast<int>(ctx.ui.uiAnimTime * 7.0f) % 4)
                                           : (static_cast<int>(ctx.ui.uiAnimTime * 2.1f) % 4);
        DrawCharacterPreviewSprite(target, haleTex, bossScr, FacingDir::WEST, haleFrame, spriteScale);

        playerScreenAnchor = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f});
        partnerScreenAnchor = {bossScr.x, bossScr.y - 46.0f * spriteScale};
    } else {
        // BEAT 2: Inside the 32x22 AI Datacenter beside humming Rack C1 + spinning cooling fans + Bit!
        sceneBanner = fmt::format("INSIDE {} HQ  -  SERVER HALL", ctx.profile.datacenterName);
        ctx.world.activeScene = SceneId::INTERIOR_DATACENTER;

        const float panT = EaseOutCubic(std::min(1.0f, ctx.intro.beatTimer / 4.5f));
        ctx.tech.pos = {7.0f * 32.0f, 8.2f * 32.0f};
        ctx.tech.facing = FacingDir::EAST;
        ctx.tech.isMoving = false;
        ctx.tech.walkAnimFrame = static_cast<int>(ctx.ui.uiAnimTime * 2.4f) % 4;
        ctx.smoothCamTarget = {math::Lerp(8.2f, 9.6f, panT) * 32.0f, 8.1f * 32.0f};
        ctx.smoothZoom = math::Lerp(1.86f, 1.98f, panT);
        ctx.targetZoom = ctx.smoothZoom;
        const float zoom2 = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);
        ctx.worldView.setSize({sw / zoom2, sh / zoom2});
        ctx.worldView.setCenter(math::RoundVec(ctx.smoothCamTarget * zoom2) / zoom2);
        RenderWorldScene(target, ctx, assets);

        target.setView(ctx.uiView);
        const sf::Vector2f bossScr = WorldToScreenExact(ctx, {9.2f * 32.0f, 8.2f * 32.0f});
        const float spriteScale = ctx.baseDisplayScale * ctx.smoothZoom;
        DrawCharacterPreviewSprite(target, assets.npcBoss, bossScr, FacingDir::WEST,
                                   static_cast<int>(ctx.ui.uiAnimTime * 2.2f) % 4, spriteScale);

        playerScreenAnchor = WorldToScreenExact(ctx, {ctx.tech.pos.x, ctx.tech.pos.y - 46.0f});
        partnerScreenAnchor = {bossScr.x, bossScr.y - 46.0f * spriteScale};
    }

    // -------------------------------------------------------------------------
    // IN-WORLD SPRING-POPPED PIXEL SPEECH BUBBLE OVER ACTIVE SPEAKER
    // -------------------------------------------------------------------------
    if (!establishingShot && !ctx.intro.beat1WalkIntoDoor && !line.bubble.empty() && ctx.intro.lineTimer > 0.14f) {
        const float popT = EaseOutBack(ctx.intro.bubblePop01);
        const float popBob = std::sin(ctx.intro.lineTimer * 4.5f) * 3.0f - (1.0f - popT) * 14.0f;
        const sf::Vector2f anchor = line.bubbleOnPlayer ? playerScreenAnchor : partnerScreenAnchor;
        const sf::Color bAccent = line.comicSpotlight ? TextureStyleSpec::UI_JAM_RED : TextureStyleSpec::OUTLINE_PLUM;
        DrawWorldSpeechBubble(target, assets, {anchor.x, anchor.y + popBob}, line.bubble, bAccent);
    }

    // -------------------------------------------------------------------------
    // COZY THEATER FRAME (Mahogany Top/Bottom Bars + Crimson Side Curtains + Progress Dots)
    // -------------------------------------------------------------------------
    constexpr float kTopH = 54.0f;
    constexpr float kBotH = 92.0f;
    constexpr float kSideW = 24.0f;

    DrawFilledRect(target, {{0.0f, kTopH}, {kSideW, sh - kTopH - kBotH}}, {126, 36, 42, 255});
    DrawFilledRect(target, {{kSideW - 4.0f, kTopH}, {4.0f, sh - kTopH - kBotH}}, TextureStyleSpec::UI_AMBER_BTN);
    DrawFilledRect(target, {{sw - kSideW, kTopH}, {kSideW, sh - kTopH - kBotH}}, {126, 36, 42, 255});
    DrawFilledRect(target, {{sw - kSideW, kTopH}, {4.0f, sh - kTopH - kBotH}}, TextureStyleSpec::UI_AMBER_BTN);

    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, kTopH}}, {54, 28, 30, 255});
    DrawFilledRect(target, {{0.0f, kTopH - 3.0f}, {sw, 3.0f}}, TextureStyleSpec::UI_AMBER_BTN);
    DrawFilledRect(target, {{0.0f, sh - kBotH}, {sw, kBotH}}, {54, 28, 30, 255});
    DrawFilledRect(target, {{0.0f, sh - kBotH}, {sw, 3.0f}}, TextureStyleSpec::UI_AMBER_BTN);

    // Centered top theater plaque + 4 Scene Progress Dots
    const std::string plaqueText = fmt::format("YOU'RE IT! 2.0  //  {}", ctx.profile.datacenterName);
    const float pw = std::max(276.0f, MeasureUiTextW(assets, plaqueText, 15.0f) + 96.0f);
    const sf::FloatRect plaque{{std::round((sw - pw) * 0.5f), 10.0f}, {pw, 32.0f}};
    DrawFilledRect(target, plaque, {24, 30, 42, 255});
    DrawRectOutline(target, plaque, 2.0f, TextureStyleSpec::UI_AMBER_BTN);
    DrawUiText(target, assets, plaqueText, plaque.position.x + 18.0f, plaque.position.y + 7.0f,
               15.0f, TextureStyleSpec::UI_PARCHMENT);
    for (int d = 0; d < 4; ++d) {
        const float dx = plaque.position.x + plaque.size.x - 66.0f + static_cast<float>(d) * 14.0f;
        const float dy = plaque.position.y + 12.0f;
        const sf::Color dc = (d == ctx.intro.beatIdx)
                           ? TextureStyleSpec::SCHEM_AMBER
                           : ((d < ctx.intro.beatIdx) ? TextureStyleSpec::SCHEM_GREEN : sf::Color{86, 98, 118, 255});
        DrawFilledRect(target, {{dx, dy}, {8.0f, 8.0f}}, dc);
    }

    // Animated Scene Location Title Banner sliding cleanly below top theater bar!
    if (!sceneBanner.empty()) {
        const float banEase = EaseOutCubic(std::min(1.0f, ctx.intro.beatTimer / 0.55f));
        const float nw = MeasureUiTextW(assets, sceneBanner, 14.5f) + 38.0f;
        const sf::FloatRect nb{{std::round((sw - nw) * 0.5f), kTopH + 14.0f - (1.0f - banEase) * 20.0f}, {nw, 30.0f}};
        DrawFilledRect(target, nb, (ctx.intro.beatIdx == 0) ? sf::Color{236, 178, 66, 245} : sf::Color{24, 34, 48, 232});
        DrawRectOutline(target, nb, 2.0f, (ctx.intro.beatIdx == 0) ? TextureStyleSpec::OUTLINE_WOOD : TextureStyleSpec::SCHEM_TAB_CYAN);
        DrawUiText(target, assets, sceneBanner, nb.position.x + 19.0f, nb.position.y + 6.5f, 14.5f,
                   (ctx.intro.beatIdx == 0) ? TextureStyleSpec::UI_INK : TextureStyleSpec::UI_PARCHMENT);
    }

    // Top-Left [AUTO] Toggle + Top-Right [Skip Esc >>] Button
    const sf::FloatRect autoBtn{{18.0f, 10.0f}, {122.0f, 32.0f}};
    if (DrawHearthButton(target, ctx, assets, autoBtn,
                         ctx.settings.autoAdvanceStory ? "AUTO: ON" : "AUTO: OFF",
                         true, ctx.settings.autoAdvanceStory)) {
        ctx.settings.autoAdvanceStory = !ctx.settings.autoAdvanceStory;
        SaveSettingsToDisk(ctx.settings, ctx.borderlessFullscreen);
        audio.PlayClick();
    }

    const sf::FloatRect skipBtn{{sw - 146.0f, 10.0f}, {128.0f, 32.0f}};
    if (DrawHearthButton(target, ctx, assets, skipBtn, "Skip [Esc] >>", true, false) ||
        ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape)) {
        ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
        ctx.intro.beatFadeDir = 0;
        ctx.intro.beatFadeAlpha = 0.0f;
        ctx.intro.beatIdx = 4;
        ctx.intro.curtainOpen01 = 0.0f;
        audio.PlayClick();
        return;
    }

    // -------------------------------------------------------------------------
    // ENLARGED, SPRING-ANIMATED PORTRAIT-ANCHORED COZY HEARTH DIALOGUE BOX
    // -------------------------------------------------------------------------
    if (!establishingShot && !ctx.intro.beat1WalkIntoDoor) {
        const bool tallScreen = (sh >= 820.0f);
        const float dlgW = std::min(sw - 64.0f, 1040.0f);
        const float dlgH = tallScreen ? 186.0f : 162.0f;
        const float boxPop = EaseOutBack(ctx.intro.dialoguePop01);
        const float dlgY = std::round(sh - std::max(244.0f, sh * 0.255f) + (1.0f - boxPop) * 32.0f);
        const sf::FloatRect dlgBox{{std::round((sw - dlgW) * 0.5f), dlgY}, {dlgW, dlgH}};
        DrawFilledRect(target, {{dlgBox.position.x + 5.0f, dlgBox.position.y + 6.0f}, dlgBox.size}, {16, 10, 18, 155});
        DrawNineSlice(target, assets.uiDialogue, dlgBox, 14.0f, 14.0f, 14.0f, 14.0f);

        // Expressive 64x64 Pixel Bust Portrait with spring bounce on speaker swap!
        const float bustSz = tallScreen ? 128.0f : 112.0f;
        const float portBounce = (1.0f - EaseOutBack(ctx.intro.portraitPop01)) * 10.0f;
        const sf::FloatRect bustDst{
            {dlgBox.position.x + 20.0f, dlgBox.position.y + std::round((dlgH - bustSz) * 0.5f) - portBounce},
            {bustSz, bustSz}
        };
        DrawPortraitBust(target, assets, line.portraitId, cid, line.portraitExpr, bustDst, true, sid);

        // Speaker Nameplate tucked cleanly above dialogue box
        const float nameFs = tallScreen ? 19.5f : 17.5f;
        const float spW = std::max(180.0f, MeasureUiTextW(assets, line.speaker, nameFs) + 40.0f);
        const sf::FloatRect np{{bustDst.position.x + bustDst.size.x + 20.0f, dlgBox.position.y - 19.0f}, {spW, 38.0f}};
        DrawNineSlice(target, assets.uiNameplate, np, 8.0f, 5.0f, 8.0f, 5.0f);
        DrawUiText(target, assets, line.speaker, np.position.x + 19.0f, np.position.y + 8.0f, nameFs, sf::Color::White);

        // Calm, effortlessly legible word-wrapped typewriter text
        const float bodyFs = tallScreen ? 22.0f : 19.0f;
        const float lineStep = tallScreen ? 32.0f : 28.0f;
        const std::string visibleText = line.text.substr(0, static_cast<size_t>(std::max(0, curInt)));
        const float textX = bustDst.position.x + bustDst.size.x + 24.0f;
        const float maxLineW = dlgBox.size.x - (textX - dlgBox.position.x) - 40.0f;
        float ty = dlgBox.position.y + (tallScreen ? 32.0f : 26.0f);

        std::string curRow;
        size_t pos = 0;
        while (pos < visibleText.size()) {
            size_t sp = visibleText.find(' ', pos);
            if (sp == std::string::npos) sp = visibleText.size();
            const std::string word = visibleText.substr(pos, sp - pos);
            const std::string cand = curRow.empty() ? word : (curRow + " " + word);
            if (!curRow.empty() && MeasureUiTextW(assets, cand, bodyFs) > maxLineW) {
                DrawUiText(target, assets, curRow, textX, ty, bodyFs, TextureStyleSpec::UI_INK);
                ty += lineStep;
                curRow = word;
            } else {
                curRow = cand;
            }
            pos = (sp < visibleText.size()) ? (sp + 1) : sp;
        }
        if (!curRow.empty()) {
            DrawUiText(target, assets, curRow, textX, ty, bodyFs, TextureStyleSpec::UI_INK);
        }

        // Bouncing Advance Indicator + calm Auto-Advance countdown progress strip
        const bool fullyTyped = (curInt >= static_cast<int>(fullLen));
        if (fullyTyped) {
            const float nextFs = tallScreen ? 15.0f : 13.5f;
            const std::string nextStr = "Next [Space / E / Click] v";
            const float nextW = MeasureUiTextW(assets, nextStr, nextFs);
            const float bounce = std::sin(ctx.ui.uiAnimTime * 5.2f) * 3.0f;
            const float nx = dlgBox.position.x + dlgBox.size.x - nextW - 22.0f;
            const float ny = dlgBox.position.y + dlgBox.size.y - 30.0f;
            DrawUiText(target, assets, nextStr, nx, ny + bounce, nextFs, TextureStyleSpec::UI_MAHOGANY);

            if (ctx.settings.autoAdvanceStory) {
                const float autoFrac = std::clamp(ctx.intro.autoWaitTimer / 6.5f, 0.0f, 1.0f);
                DrawFilledRect(target, {{nx, ny + 20.0f}, {nextW, 3.0f}}, {185, 111, 60, 110});
                DrawFilledRect(target, {{nx, ny + 20.0f}, {nextW * autoFrac, 3.0f}}, TextureStyleSpec::UI_AMBER_BTN);
            }
        }

        // Advance logic (Click, Space, Enter, or Auto-Advance — with 0.55s anti-double-tap grace!)
        bool wantAdvance = false;
        if (ctx.intro.beatFadeDir == 0 && !outerFadeBlocking &&
            !ctx.input.uiConsumedClick && ctx.intro.lineTimer >= 0.55f &&
            (ctx.input.mouseLeftReleased ||
             ctx.input.IsKeyPressed(sf::Keyboard::Key::Space) ||
             ctx.input.IsKeyPressed(sf::Keyboard::Key::E) ||
             ctx.input.enterPressed)) {
            wantAdvance = true;
        }

        if (fullyTyped && ctx.settings.autoAdvanceStory && ctx.intro.beatFadeDir == 0 && !outerFadeBlocking) {
            ctx.intro.autoWaitTimer += storyDt;
            if (ctx.intro.autoWaitTimer >= 6.5f) {
                wantAdvance = true;
            }
        }

        if (wantAdvance) {
            if (!fullyTyped) {
                ctx.intro.typewriterChars = fullLen;
                ctx.intro.typewriterPauseTimer = 0.0f;
                audio.PlayClick();
            } else {
                audio.PlayClick();
                const int maxLines = GetBeatLineCount(ctx.intro.beatIdx);
                if (ctx.intro.lineIdx + 1 < maxLines) {
                    ctx.intro.lineIdx += 1;
                    ctx.intro.lineTimer = 0.0f;
                    ctx.intro.typewriterChars = 0.0f;
                    ctx.intro.typewriterPauseTimer = 0.0f;
                    ctx.intro.autoWaitTimer = 0.0f;
                    ctx.intro.bubblePop01 = 0.0f;
                } else if (ctx.intro.beatIdx == 1) {
                    // Choreographed walk into the Datacenter doors before cross-fading inside!
                    ctx.intro.beat1WalkIntoDoor = true;
                    ctx.intro.doorWalkT = 0.0f;
                } else if (ctx.intro.beatIdx < 3) {
                    BeginBeatTransition(ctx.intro, ctx.intro.beatIdx + 1, 0);
                } else {
                    // Transition from Spotlight -> Velvet Curtain Reveal into live gameplay!
                    BeginBeatTransition(ctx.intro, 4, 0);
                    ctx.intro.curtainOpen01 = 0.0f;
                }
            }
        }
    }

    // Internal smooth scene cross-fade overlay between story beats!
    if (ctx.intro.beatFadeAlpha > 0.01f) {
        const uint8_t fa = static_cast<uint8_t>(std::clamp(ctx.intro.beatFadeAlpha * 255.0f, 0.0f, 255.0f));
        DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {14, 10, 20, fa});
    }
}

} // namespace yit
