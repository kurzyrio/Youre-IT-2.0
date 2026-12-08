#include "render.hpp"
#include "math_utils.hpp"
#include "ui.hpp"
#include <SFML/Window/VideoMode.hpp>
#include <algorithm>
#include <cmath>

namespace yit {

namespace {

constexpr const char* kWindowTitle = "You're IT! 2.0 - Server Tycoon & IT Life-Sim";

sf::Vector2u QueryDesktopSize() {
    const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
    unsigned int mw = desktop.size.x;
    unsigned int mh = desktop.size.y;
    if (mw < 640u || mh < 480u) {
        mw = 1280u;
        mh = 720u;
    }
    return {mw, mh};
}

void SyncViews(GameContext& ctx, sf::Vector2f shakeOffset) {
    ctx.baseDisplayScale = std::clamp(static_cast<float>(ctx.screenHeight) / 1080.0f, 0.75f, 2.0f);
    const float zoom = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);

    // Sub-pixel camera snapping eliminates tile seams and texture shimmering
    const sf::Vector2f snappedCenter = math::RoundVec((ctx.smoothCamTarget + shakeOffset) * zoom) / zoom;
    const float sw = static_cast<float>(std::max(320, ctx.screenWidth));
    const float sh = static_cast<float>(std::max(240, ctx.screenHeight));

    ctx.worldView.setCenter(snappedCenter);
    ctx.worldView.setSize({sw / zoom, sh / zoom});
    ctx.worldView.setRotation(sf::degrees(0.0f));
    ctx.worldView.setViewport(sf::FloatRect({0.0f, 0.0f}, {1.0f, 1.0f}));

    ctx.uiView = sf::View(sf::FloatRect({0.0f, 0.0f}, {sw, sh}));
}

} // namespace

void InitDisplayAndCamera(GameContext& ctx, sf::RenderWindow& window, bool hidden) {
    const sf::Vector2u desk = QueryDesktopSize();

    if (!hidden && !ctx.borderlessFullscreen) {
        const unsigned int winW = std::min(desk.x, std::max(960u, (desk.x * 4u) / 5u));
        const unsigned int winH = std::min(desk.y, std::max(600u, (desk.y * 4u) / 5u));
        window.create(sf::VideoMode({winW, winH}), kWindowTitle, sf::Style::Default, sf::State::Windowed);
        window.setPosition({
            static_cast<int>((desk.x - winW) / 2u),
            static_cast<int>((desk.y - winH) / 2u)
        });
        window.setVerticalSyncEnabled(true);
    } else {
        // Native Borderless Windowed filling 100% of desktop with zero nested box offset & instant Alt+Tab
        window.create(sf::VideoMode({desk.x, desk.y}), kWindowTitle, sf::Style::None, sf::State::Windowed);
        if (hidden) {
            window.setVisible(false);
            window.setVerticalSyncEnabled(false);
        } else {
            window.setPosition({0, 0});
            window.setVerticalSyncEnabled(true);
        }
        ctx.borderlessFullscreen = true;
    }
    window.setKeyRepeatEnabled(false);

    const sf::Vector2u actual = window.getSize();
    ctx.screenWidth = static_cast<int>(actual.x > 0u ? actual.x : desk.x);
    ctx.screenHeight = static_cast<int>(actual.y > 0u ? actual.y : desk.y);
    ctx.baseDisplayScale = std::clamp(static_cast<float>(ctx.screenHeight) / 1080.0f, 0.75f, 2.0f);
    ctx.targetZoom = TextureStyleSpec::DEFAULT_USER_ZOOM;
    ctx.smoothZoom = ctx.targetZoom;

    ctx.smoothCamTarget = ctx.tech.pos;
    SyncViews(ctx, {0.0f, 0.0f});
}

void ApplyWindowCursor(sf::RenderWindow& window, const AssetPack& assets) {
    if (!window.isOpen()) return;
    if (assets.appIcon.getSize().x > 0u && assets.appIcon.getSize().y > 0u) {
        window.setIcon(assets.appIcon.getSize(), assets.appIcon.getPixelsPtr());
    }
    if (assets.hardwareCursor.has_value()) {
        window.setMouseCursor(*assets.hardwareCursor);
    }
    window.setMouseCursorVisible(true);
}

void ToggleFullscreenMode(GameContext& ctx, sf::RenderWindow& window, const AssetPack& assets) {
    const sf::Vector2u desk = QueryDesktopSize();
    if (ctx.borderlessFullscreen) {
        const unsigned int winW = std::min(desk.x, std::max(960u, (desk.x * 4u) / 5u));
        const unsigned int winH = std::min(desk.y, std::max(600u, (desk.y * 4u) / 5u));
        window.create(sf::VideoMode({winW, winH}), kWindowTitle, sf::Style::Default, sf::State::Windowed);
        window.setPosition({
            static_cast<int>((desk.x - winW) / 2u),
            static_cast<int>((desk.y - winH) / 2u)
        });
        ctx.borderlessFullscreen = false;
    } else {
        window.create(sf::VideoMode({desk.x, desk.y}), kWindowTitle, sf::Style::None, sf::State::Windowed);
        window.setPosition({0, 0});
        ctx.borderlessFullscreen = true;
    }

    window.setVerticalSyncEnabled(true);
    window.setKeyRepeatEnabled(false);
    ApplyWindowCursor(window, assets);

    const sf::Vector2u actual = window.getSize();
    ctx.screenWidth = static_cast<int>(std::max(320u, actual.x));
    ctx.screenHeight = static_cast<int>(std::max(240u, actual.y));
    ctx.baseDisplayScale = std::clamp(static_cast<float>(ctx.screenHeight) / 1080.0f, 0.75f, 2.0f);
    SyncViews(ctx, {0.0f, 0.0f});
}

void SyncWindowSizeIfChanged(GameContext& ctx, const sf::RenderWindow& window) {
    if (!window.isOpen()) return;
    const sf::Vector2u sz = window.getSize();
    if (sz.x > 0u && sz.y > 0u &&
        (ctx.input.windowResized ||
         static_cast<int>(sz.x) != ctx.screenWidth ||
         static_cast<int>(sz.y) != ctx.screenHeight)) {
        ctx.screenWidth = static_cast<int>(std::max(320u, sz.x));
        ctx.screenHeight = static_cast<int>(std::max(240u, sz.y));
        ctx.baseDisplayScale = std::clamp(static_cast<float>(ctx.screenHeight) / 1080.0f, 0.75f, 2.0f);
        SyncViews(ctx, {0.0f, 0.0f});
    }
}

void UpdateCameraAndViewport(GameContext& ctx, sf::RenderWindow& window, float dt) {
    SyncWindowSizeIfChanged(ctx, window);

    // Smooth clamped mouse wheel zoom when no modal, story pause, or transition is active
    if (ctx.ui.activeModal == ActiveModal::NONE &&
        !IsStoryReadingBlocking(ctx) &&
        !ctx.transition.inputLocked &&
        ctx.transition.phase == TransitionPhase::NONE &&
        ctx.input.windowFocused) {
        if (std::abs(ctx.input.mouseWheelDelta) > 0.01f) {
            ctx.targetZoom = std::clamp(ctx.targetZoom + ctx.input.mouseWheelDelta * 0.16f,
                                        TextureStyleSpec::MIN_USER_ZOOM,
                                        TextureStyleSpec::MAX_USER_ZOOM);
        }
    }

    const float damp = math::ExpDampFactor(12.0f, dt);
    ctx.smoothZoom = math::Lerp(ctx.smoothZoom, ctx.targetZoom, damp);
    ctx.smoothZoom = std::clamp(ctx.smoothZoom, TextureStyleSpec::MIN_USER_ZOOM, TextureStyleSpec::MAX_USER_ZOOM);

    // Smoothly follow player center (chest level = foot.y - 14)
    sf::Vector2f desiredTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
    const SceneMap& map = ctx.world.scenes[static_cast<size_t>(ctx.world.activeScene)];
    const float worldW = static_cast<float>(map.cols * TextureStyleSpec::TILE_SIZE);
    const float worldH = static_cast<float>(map.rows * TextureStyleSpec::TILE_SIZE);

    const float currentZoom = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);
    const float halfViewW = static_cast<float>(ctx.screenWidth) / (2.0f * currentZoom);
    const float halfViewH = static_cast<float>(ctx.screenHeight) / (2.0f * currentZoom);

    // Indoor rooms allow generous HUD-safe overscroll so top-wall utility panels (Breaker,
    // Fiber, Cooling Radiator) and bottom stations are never hidden behind Top/Bottom HUD bars!
    const bool isIndoor = (ctx.world.activeScene != SceneId::EXTERIOR_CITY);
    const float topPadWorld  = isIndoor ? (136.0f / currentZoom) : 0.0f;
    const float botPadWorld  = isIndoor ? (116.0f / currentZoom) : 0.0f;
    const float sidePadWorld = isIndoor ? (64.0f  / currentZoom) : 0.0f;

    const float minCamX = halfViewW - sidePadWorld;
    const float maxCamX = worldW - halfViewW + sidePadWorld;
    if (minCamX < maxCamX) {
        desiredTarget.x = std::clamp(desiredTarget.x, minCamX, maxCamX);
    } else {
        desiredTarget.x = worldW * 0.5f;
    }

    const float minCamY = halfViewH - topPadWorld;
    const float maxCamY = worldH - halfViewH + botPadWorld;
    if (minCamY < maxCamY) {
        desiredTarget.y = std::clamp(desiredTarget.y, minCamY, maxCamY);
    } else {
        // Entire interior fits vertically: center inside the HUD-safe band below the Top HUD!
        desiredTarget.y = worldH * 0.5f - (topPadWorld - botPadWorld) * 0.5f;
    }

    ctx.smoothCamTarget = math::Lerp(ctx.smoothCamTarget, desiredTarget, damp);

    // Camera shake: freeze cleanly while simulation is paused, scale safely, and clamp exterior edges!
    sf::Vector2f shakeOffset{0.0f, 0.0f};
    const bool simPaused = IsStoryReadingBlocking(ctx) || DoesModalPauseSimulation(ctx.ui.activeModal);
    if (!simPaused && ctx.world.cameraShake > 0.01f) {
        const float s = std::min(16.0f, ctx.world.cameraShake * 2.5f);
        shakeOffset.x = std::sin(static_cast<float>(ctx.simTime) * 63.0f) * s;
        shakeOffset.y = std::cos(static_cast<float>(ctx.simTime) * 79.0f) * s;
        ctx.world.cameraShake = std::max(0.0f, ctx.world.cameraShake - dt * 2.8f);
        if (!isIndoor) {
            if (minCamX < maxCamX) {
                shakeOffset.x = std::clamp(ctx.smoothCamTarget.x + shakeOffset.x, minCamX, maxCamX) - ctx.smoothCamTarget.x;
            }
            if (minCamY < maxCamY) {
                shakeOffset.y = std::clamp(ctx.smoothCamTarget.y + shakeOffset.y, minCamY, maxCamY) - ctx.smoothCamTarget.y;
            }
        }
    }

    SyncViews(ctx, shakeOffset);
}

void UpdateDioramaCamera(GameContext& ctx, sf::RenderWindow& window, sf::Vector2f desiredCenter, float fixedZoom) {
    SyncWindowSizeIfChanged(ctx, window);

    const float clampedZoom = std::clamp(fixedZoom, TextureStyleSpec::MIN_USER_ZOOM, TextureStyleSpec::MAX_USER_ZOOM);
    ctx.smoothZoom = clampedZoom;

    const SceneMap& map = ctx.world.scenes[static_cast<size_t>(ctx.world.activeScene)];
    const float worldW = static_cast<float>(map.cols * TextureStyleSpec::TILE_SIZE);
    const float worldH = static_cast<float>(map.rows * TextureStyleSpec::TILE_SIZE);

    const float currentZoom = std::max(0.5f, ctx.baseDisplayScale * ctx.smoothZoom);
    const float halfViewW = static_cast<float>(ctx.screenWidth) / (2.0f * currentZoom);
    const float halfViewH = static_cast<float>(ctx.screenHeight) / (2.0f * currentZoom);

    sf::Vector2f clampedTarget = desiredCenter;
    if (worldW > halfViewW * 2.0f) {
        clampedTarget.x = std::clamp(clampedTarget.x, halfViewW, worldW - halfViewW);
    } else {
        clampedTarget.x = worldW * 0.5f;
    }
    if (worldH > halfViewH * 2.0f) {
        clampedTarget.y = std::clamp(clampedTarget.y, halfViewH, worldH - halfViewH);
    } else {
        clampedTarget.y = worldH * 0.5f;
    }

    // Lock directly to the diorama sweep coordinate with zero tug-of-war toward ctx.tech.pos
    ctx.smoothCamTarget = clampedTarget;
    SyncViews(ctx, {0.0f, 0.0f});
}

sf::Vector2f ScreenToWorldExact(const GameContext& ctx, sf::Vector2f screenPt) {
    const sf::Vector2f viewCenter = ctx.worldView.getCenter();
    const sf::Vector2f viewSize = ctx.worldView.getSize();
    const float sw = std::max(1.0f, static_cast<float>(ctx.screenWidth));
    const float sh = std::max(1.0f, static_cast<float>(ctx.screenHeight));
    const float nx = (screenPt.x / sw) - 0.5f;
    const float ny = (screenPt.y / sh) - 0.5f;
    return {viewCenter.x + nx * viewSize.x, viewCenter.y + ny * viewSize.y};
}

sf::Vector2f WorldToScreenExact(const GameContext& ctx, sf::Vector2f worldPt) {
    const sf::Vector2f viewCenter = ctx.worldView.getCenter();
    const sf::Vector2f viewSize = ctx.worldView.getSize();
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const float nx = (worldPt.x - viewCenter.x) / std::max(1e-5f, viewSize.x) + 0.5f;
    const float ny = (worldPt.y - viewCenter.y) / std::max(1e-5f, viewSize.y) + 0.5f;
    return {nx * sw, ny * sh};
}

} // namespace yit
