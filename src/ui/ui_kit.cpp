#include "ui.hpp"
#include "math_utils.hpp"
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <algorithm>
#include <cmath>

namespace yit {

namespace {

void AppendNineSliceCell(sf::VertexArray& va,
                         float x0, float y0, float x1, float y1,
                         float u0, float v0, float u1, float v1,
                         sf::Color tint) {
    if (x1 <= x0 || y1 <= y0) return;
    va.append(sf::Vertex{{x0, y0}, tint, {u0, v0}});
    va.append(sf::Vertex{{x1, y0}, tint, {u1, v0}});
    va.append(sf::Vertex{{x1, y1}, tint, {u1, v1}});

    va.append(sf::Vertex{{x0, y0}, tint, {u0, v0}});
    va.append(sf::Vertex{{x1, y1}, tint, {u1, v1}});
    va.append(sf::Vertex{{x0, y1}, tint, {u0, v1}});
}

} // namespace

void DrawFilledRect(sf::RenderTarget& target, const sf::FloatRect& rect, sf::Color col) {
    if (rect.size.x <= 0.0f || rect.size.y <= 0.0f) return;
    sf::RectangleShape shape(rect.size);
    shape.setPosition(rect.position);
    shape.setFillColor(col);
    target.draw(shape);
}

void DrawRectOutline(sf::RenderTarget& target, const sf::FloatRect& rect, float thickness, sf::Color col) {
    if (rect.size.x <= 0.0f || rect.size.y <= 0.0f || thickness <= 0.0f) return;
    sf::RectangleShape shape(rect.size);
    shape.setPosition(rect.position);
    shape.setFillColor(sf::Color::Transparent);
    // Negative outline thickness keeps stroke strictly inside rect bounds (matching Raylib DrawRectangleLinesEx)
    shape.setOutlineThickness(-thickness);
    shape.setOutlineColor(col);
    target.draw(shape);
}

void DrawThickLine(sf::RenderTarget& target, sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color col) {
    const sf::Vector2f diff = b - a;
    const float len = math::Length(diff);
    if (len < 0.01f) return;
    sf::RectangleShape line({len, thickness});
    line.setOrigin({0.0f, thickness * 0.5f});
    line.setPosition(a);
    line.setRotation(diff.angle());
    line.setFillColor(col);
    target.draw(line);
}

float EaseOutCubic(float t01) {
    const float t = std::clamp(t01, 0.0f, 1.0f);
    const float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

float EaseOutBack(float t01) {
    const float t = std::clamp(t01, 0.0f, 1.0f);
    constexpr float c1 = 1.45f;
    constexpr float c3 = c1 + 1.0f;
    const float x = t - 1.0f;
    return 1.0f + c3 * x * x * x + c1 * x * x;
}

void TriggerTabTransition(UiState& ui, int newTab, int oldTab) {
    if (newTab == oldTab) return;
    ui.tabSlideDir = (newTab > oldTab) ? 1 : -1;
    ui.tabAnimTimer = 0.0f;
}

void RequestAppScreenTransition(GameContext& ctx, AppScreen nextScreen, bool startFresh, bool skipIntro) {
    ctx.ui.pendingAppScreen = nextScreen;
    ctx.ui.pendingStartFresh = startFresh;
    ctx.ui.pendingSkipIntro = skipIntro;
    ctx.ui.screenFadeDir = 1;
}

void UpdateAndRenderScreenFade(sf::RenderTarget& target, GameContext& ctx, const AudioBank& audio, float dt) {
    auto& ui = ctx.ui;
    if (ui.screenFadeDir == 1) {
        ui.screenFadeAlpha = std::min(1.0f, ui.screenFadeAlpha + dt * 4.4f);
        if (ui.screenFadeAlpha >= 1.0f) {
            if (ui.pendingStartFresh) {
                StartFreshGameAndIntro(ctx, audio, ui.pendingSkipIntro);
                ui.pendingStartFresh = false;
                ui.pendingSkipIntro = false;
            } else {
                ctx.appScreen = ui.pendingAppScreen;
                ctx.ui.modalAnimTimer = 0.0f;
                ctx.ui.tabAnimTimer = 0.0f;
                if (ctx.appScreen == AppScreen::PLAYING) {
                    ctx.smoothCamTarget = {ctx.tech.pos.x, ctx.tech.pos.y - 14.0f};
                    ctx.smoothZoom = ctx.targetZoom;
                }
            }
            ui.screenFadeDir = -1;
        }
    } else if (ui.screenFadeDir == -1) {
        ui.screenFadeAlpha = std::max(0.0f, ui.screenFadeAlpha - dt * 4.0f);
        if (ui.screenFadeAlpha <= 0.0f) {
            ui.screenFadeDir = 0;
        }
    }
    if (ui.screenFadeAlpha > 0.005f) {
        const float sw = static_cast<float>(ctx.screenWidth);
        const float sh = static_cast<float>(ctx.screenHeight);
        const uint8_t a = static_cast<uint8_t>(std::clamp(EaseOutCubic(ui.screenFadeAlpha) * 255.0f, 0.0f, 255.0f));
        target.setView(ctx.uiView);
        DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {14, 10, 20, a});
    }
}

void DrawNineSlice(sf::RenderTarget& target, const sf::Texture& tex, const sf::FloatRect& dst,
                   float borderL, float borderT, float borderR, float borderB, sf::Color tint) {
    if (!HasTexture(tex) || dst.size.x <= 0.0f || dst.size.y <= 0.0f) return;

    const float dx0 = std::round(dst.position.x);
    const float dy0 = std::round(dst.position.y);
    const float dw = std::max(1.0f, std::round(dst.size.x));
    const float dh = std::max(1.0f, std::round(dst.size.y));

    const sf::Vector2u tsz = tex.getSize();
    const float tw = static_cast<float>(tsz.x);
    const float th = static_cast<float>(tsz.y);

    // Clamp destination borders gracefully when drawing tiny rectangles (e.g. narrow progress fill)
    const float dl = std::min(borderL, dw * 0.5f);
    const float dr = std::min(borderR, dw - dl);
    const float dt = std::min(borderT, dh * 0.5f);
    const float db = std::min(borderB, dh - dt);

    const float sl = std::min(borderL, tw * 0.5f);
    const float sr = std::min(borderR, tw - sl);
    const float st = std::min(borderT, th * 0.5f);
    const float sb = std::min(borderB, th - st);

    const float xs[4] = {dx0, dx0 + dl, dx0 + dw - dr, dx0 + dw};
    const float ys[4] = {dy0, dy0 + dt, dy0 + dh - db, dy0 + dh};
    const float us[4] = {0.0f, sl, tw - sr, tw};
    const float vs[4] = {0.0f, st, th - sb, th};

    sf::VertexArray va(sf::PrimitiveType::Triangles);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            AppendNineSliceCell(va, xs[c], ys[r], xs[c + 1], ys[r + 1],
                                us[c], vs[r], us[c + 1], vs[r + 1], tint);
        }
    }
    if (va.getVertexCount() > 0) {
        target.draw(va, &tex);
    }
}

void DrawUiText(sf::RenderTarget& target, const AssetPack& assets, const std::string& text,
                float x, float y, float fontSize, sf::Color col) {
    if (text.empty() || !assets.fontLoaded) return;
    const unsigned int charSz = std::max(8u, static_cast<unsigned int>(std::round(fontSize)));
    sf::Text t(assets.pixelFont, text, charSz);
    t.setFillColor(col);
    t.setPosition({std::round(x), std::round(y)});
    target.draw(t);
}

float MeasureUiTextW(const AssetPack& assets, const std::string& text, float fontSize) {
    if (text.empty() || !assets.fontLoaded) return 0.0f;
    const unsigned int charSz = std::max(8u, static_cast<unsigned int>(std::round(fontSize)));
    sf::Text t(assets.pixelFont, text, charSz);
    const sf::FloatRect b = t.getLocalBounds();
    return b.position.x + b.size.x;
}

bool DrawHearthButton(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                      const sf::FloatRect& bounds, const std::string& label,
                      bool enabled, bool highlighted) {
    const sf::Vector2f mouse = ctx.input.mouseScreenPos;
    const bool interactive = enabled && !ctx.ui.blockModalInputThisFrame;
    const bool hovered = interactive && math::RectContains(bounds, mouse);
    const bool down = hovered && ctx.input.mouseLeftDown;
    const bool clicked = hovered && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick;

    const sf::Texture* tex = &assets.uiBtnNormal;
    sf::Color textCol = TextureStyleSpec::UI_INK;
    float yBtnOffset = 0.0f;
    float yTextOffset = 0.0f;

    if (!enabled) {
        tex = &assets.uiBtnDisabled;
        textCol = {112, 92, 86, 255};
    } else if (down) {
        tex = &assets.uiBtnPressed;
        yBtnOffset = 1.5f;
        yTextOffset = 1.0f;
    } else if (hovered) {
        tex = &assets.uiBtnHover;
        yBtnOffset = -1.5f;
    } else if (highlighted) {
        tex = &assets.uiBtnHover;
    }

    const sf::FloatRect drawRect{{bounds.position.x, bounds.position.y + yBtnOffset}, bounds.size};
    const sf::Color texTint = highlighted ? sf::Color{255, 240, 200, 255} : sf::Color::White;
    DrawNineSlice(target, *tex, drawRect, 10.0f, 6.0f, 10.0f, 6.0f, texTint);

    // Subtle animated highlight sheen sweep across highlighted CTA buttons
    if (enabled && highlighted && !down && bounds.size.x >= 48.0f) {
        const float phase = std::fmod(ctx.ui.uiAnimTime * 0.72f, 1.8f);
        if (phase < 1.0f) {
            const float sheenW = std::min(34.0f, bounds.size.x * 0.28f);
            const float sx = drawRect.position.x + 6.0f + phase * (drawRect.size.x - sheenW - 12.0f);
            DrawFilledRect(target, {{std::round(sx), drawRect.position.y + 4.0f},
                                    {sheenW, std::max(4.0f, drawRect.size.y - 8.0f)}},
                           {255, 252, 232, 34});
        }
    }

    if (!label.empty()) {
        float fs = std::clamp(bounds.size.y * 0.48f, 12.0f, 18.0f);
        float tw = MeasureUiTextW(assets, label, fs);
        if (tw > bounds.size.x - 14.0f && tw > 1.0f) {
            fs *= (bounds.size.x - 14.0f) / tw;
            fs = std::max(10.0f, fs);
            tw = MeasureUiTextW(assets, label, fs);
        }
        const float tx = drawRect.position.x + (drawRect.size.x - tw) * 0.5f;
        const float ty = drawRect.position.y + (drawRect.size.y - fs) * 0.5f + yTextOffset;
        DrawUiText(target, assets, label, tx, ty, fs, textCol);
    }

    if (clicked) {
        ctx.input.uiConsumedClick = true;
    }
    return clicked;
}

void DrawHearthProgress(sf::RenderTarget& target, const AssetPack& assets,
                        const sf::FloatRect& bounds, float ratio, sf::Color fillTint) {
    const float clamped = std::clamp(ratio, 0.0f, 1.0f);
    DrawNineSlice(target, assets.uiProgressBg, bounds, 4.0f, 4.0f, 4.0f, 4.0f, sf::Color::White);

    const float innerMaxW = std::max(0.0f, bounds.size.x - 4.0f);
    const float fillW = innerMaxW * clamped;
    if (fillW >= 5.0f) {
        const sf::FloatRect fillRect{
            {bounds.position.x + 2.0f, bounds.position.y + 2.0f},
            {fillW, std::max(4.0f, bounds.size.y - 4.0f)}
        };
        DrawNineSlice(target, assets.uiProgressFill, fillRect, 2.0f, 2.0f, 2.0f, 2.0f, fillTint);
    } else if (fillW > 0.5f) {
        DrawFilledRect(target,
                       {{bounds.position.x + 2.0f, bounds.position.y + 2.0f},
                        {std::round(fillW), std::max(2.0f, bounds.size.y - 4.0f)}},
                       fillTint);
    }
}

void DrawCheckerboardBackdrop(sf::RenderTarget& target, float width, float height, float animTime) {
    constexpr float kTile = 44.0f;
    const sf::Color cA = {246, 232, 202, 255};
    const sf::Color cB = {237, 220, 186, 255};
    const sf::Color cWatermark = {225, 205, 168, 120};
    DrawFilledRect(target, {{0.0f, 0.0f}, {width, height}}, cA);

    const float ox = std::fmod(animTime * 10.0f, kTile * 2.0f);
    const float oy = std::fmod(animTime * 6.0f, kTile * 2.0f);
    const int cols = static_cast<int>(width / kTile) + 4;
    const int rows = static_cast<int>(height / kTile) + 4;
    sf::VertexArray quads(sf::PrimitiveType::Triangles);
    for (int r = -2; r < rows; ++r) {
        for (int c = -2; c < cols; ++c) {
            if (((r + c) & 1) == 0) continue;
            const float x0 = static_cast<float>(c) * kTile + ox;
            const float y0 = static_cast<float>(r) * kTile + oy;
            const float x1 = x0 + kTile;
            const float y1 = y0 + kTile;
            quads.append(sf::Vertex{{x0, y0}, cB});
            quads.append(sf::Vertex{{x1, y0}, cB});
            quads.append(sf::Vertex{{x1, y1}, cB});
            quads.append(sf::Vertex{{x0, y0}, cB});
            quads.append(sf::Vertex{{x1, y1}, cB});
            quads.append(sf::Vertex{{x0, y1}, cB});

            // Subtle server-chip motif watermark inside every 4th checker tile
            if (((r & 3) == 1) && ((c & 3) == 1)) {
                const float mx = x0 + 13.0f;
                const float my = y0 + 13.0f;
                const float mw = 18.0f;
                const float mh = 18.0f;
                quads.append(sf::Vertex{{mx, my}, cWatermark});
                quads.append(sf::Vertex{{mx + mw, my}, cWatermark});
                quads.append(sf::Vertex{{mx + mw, my + mh}, cWatermark});
                quads.append(sf::Vertex{{mx, my}, cWatermark});
                quads.append(sf::Vertex{{mx + mw, my + mh}, cWatermark});
                quads.append(sf::Vertex{{mx, my + mh}, cWatermark});
            }
        }
    }
    if (quads.getVertexCount() > 0) {
        target.draw(quads);
    }
    // Gentle warm top & bottom vignette bands
    DrawFilledRect(target, {{0.0f, 0.0f}, {width, 16.0f}}, {139, 74, 47, 52});
    DrawFilledRect(target, {{0.0f, height - 16.0f}, {width, 16.0f}}, {139, 74, 47, 52});
}

const sf::Texture* ResolvePortraitTexture(const AssetPack& assets, int portraitId, int playerCharId, int spouseId) {
    if (portraitId >= 0 && portraitId < 6) {
        return &assets.playerPortraits[static_cast<size_t>(portraitId)];
    }
    if (portraitId == 10) return &assets.portraitBoss;
    if (portraitId == 11) {
        const int sid = std::clamp(spouseId, 0, 3);
        if (HasTexture(assets.spousePortraits[static_cast<size_t>(sid)])) {
            return &assets.spousePortraits[static_cast<size_t>(sid)];
        }
        return &assets.portraitFamily;
    }
    if (portraitId == 12) return &assets.portraitDoctor;
    if (portraitId == 13) return &assets.portraitClerk;
    if (portraitId == 14) return &assets.portraitHacker;
    if (portraitId == 99) {
        return &assets.playerPortraits[static_cast<size_t>(std::clamp(playerCharId, 0, 5))];
    }
    return nullptr;
}

void DrawPortraitBust(sf::RenderTarget& target, const AssetPack& assets, int portraitId,
                      int playerCharId, int exprIdx, const sf::FloatRect& dst, bool framed, int spouseId) {
    if (framed) {
        DrawNineSlice(target, assets.uiSlotHover, dst, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawFilledRect(target,
                       {{dst.position.x + 5.0f, dst.position.y + 5.0f},
                        {dst.size.x - 10.0f, dst.size.y - 10.0f}},
                       {248, 236, 208, 255});
    }
    const sf::Texture* tex = ResolvePortraitTexture(assets, portraitId, playerCharId, spouseId);
    if (!tex || !HasTexture(*tex)) return;
    const int frame = std::clamp(exprIdx, 0, 2);
    sf::Sprite sp(*tex, {{frame * 64, 0}, {64, 64}});
    const float pad = framed ? 6.0f : 0.0f;
    const float iw = std::max(8.0f, dst.size.x - pad * 2.0f);
    const float ih = std::max(8.0f, dst.size.y - pad * 2.0f);
    sp.setPosition({std::round(dst.position.x + pad), std::round(dst.position.y + pad)});
    sp.setScale({iw / 64.0f, ih / 64.0f});
    target.draw(sp);
}

void DrawCharacterPreviewSprite(sf::RenderTarget& target, const sf::Texture& sheet,
                                sf::Vector2f footPos, FacingDir dir, int frame, float scale) {
    if (!HasTexture(sheet)) return;
    int row = 2;
    if (dir == FacingDir::WEST) row = 0;
    else if (dir == FacingDir::EAST) row = 1;
    else if (dir == FacingDir::NORTH) row = 3;
    const int col = ((frame % 4) + 4) % 4;

    sf::CircleShape shadow(9.0f * scale, 20);
    shadow.setOrigin({9.0f * scale, 9.0f * scale});
    shadow.setScale({1.0f, 0.42f});
    shadow.setPosition({std::round(footPos.x), std::round(footPos.y)});
    shadow.setFillColor({26, 20, 32, 110});
    target.draw(shadow);

    sf::Sprite sp(sheet, {{col * 48, row * 48}, {48, 48}});
    sp.setScale({scale, scale});
    sp.setPosition({std::round(footPos.x - 24.0f * scale), std::round(footPos.y - 45.0f * scale)});
    target.draw(sp);
}

void DrawWorldSpeechBubble(sf::RenderTarget& target, const AssetPack& assets,
                           sf::Vector2f anchorScreenPos, const std::string& text, sf::Color accent) {
    if (text.empty()) return;
    const float fs = 14.0f;
    const float tw = MeasureUiTextW(assets, text, fs);
    const float bw = std::max(38.0f, tw + 22.0f);
    const float bh = 30.0f;
    const float bx = std::round(anchorScreenPos.x - bw * 0.5f);
    const float by = std::round(anchorScreenPos.y - bh - 10.0f);

    const sf::FloatRect box{{bx, by}, {bw, bh}};
    DrawFilledRect(target, {{bx + 2.0f, by + 2.0f}, {bw, bh}}, {24, 18, 28, 95});
    DrawFilledRect(target, box, {254, 249, 236, 255});
    DrawRectOutline(target, box, 2.0f, accent);
    // Crisp little pixel speech tail pointing down
    const float tx = std::round(anchorScreenPos.x);
    DrawFilledRect(target, {{tx - 5.0f, by + bh - 2.0f}, {10.0f, 4.0f}}, {254, 249, 236, 255});
    DrawFilledRect(target, {{tx - 5.0f, by + bh}, {2.0f, 5.0f}}, accent);
    DrawFilledRect(target, {{tx + 3.0f, by + bh}, {2.0f, 5.0f}}, accent);
    DrawFilledRect(target, {{tx - 3.0f, by + bh + 4.0f}, {6.0f, 2.0f}}, accent);
    DrawFilledRect(target, {{tx - 3.0f, by + bh}, {6.0f, 4.0f}}, {254, 249, 236, 255});

    DrawUiText(target, assets, text, bx + (bw - tw) * 0.5f, by + 6.0f, fs, TextureStyleSpec::UI_INK);
}

void DrawPixelTextInput(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                        const AudioBank& audio, const sf::FloatRect& bounds,
                        std::string& value, size_t maxLen, int fieldId, const std::string& placeholder) {
    const bool hovered = !ctx.ui.blockModalInputThisFrame && math::RectContains(bounds, ctx.input.mouseScreenPos);
    if (hovered && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick) {
        ctx.ui.activeTextField = fieldId;
        ctx.input.uiConsumedClick = true;
        audio.PlayClick();
    }
    const bool focused = (ctx.ui.activeTextField == fieldId);
    if (focused) {
        if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Escape)) {
            ctx.ui.activeTextField = -1;
            ctx.input.ConsumeKey(sf::Keyboard::Key::Escape);
            audio.PlayClick();
        } else {
            if (ctx.input.backspacePressed && !value.empty()) {
                value.pop_back();
                audio.PlayTypeBlip();
            }
            for (char ch : ctx.input.textEntered) {
                if (value.size() < maxLen) {
                    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                        (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-' || ch == '_' || ch == '.' || ch == '!') {
                        value.push_back(ch);
                        audio.PlayTypeBlip();
                    }
                }
            }
            if (ctx.input.enterPressed) {
                ctx.ui.activeTextField = -1;
                ctx.input.ConsumeKey(sf::Keyboard::Key::Enter);
                audio.PlayClick();
            }
        }
    }

    DrawFilledRect(target, bounds, focused ? sf::Color{255, 251, 240, 255} : sf::Color{247, 235, 208, 255});
    DrawRectOutline(target, bounds, 2.0f,
                    focused ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::UI_MAHOGANY);

    const float maxTextW = std::max(20.0f, bounds.size.x - 24.0f);
    std::string display = value.empty() ? placeholder : value;
    if (!value.empty() && MeasureUiTextW(assets, display, 16.0f) > maxTextW) {
        // Trim left characters while focused (scroll tail) or right characters with "..." when unfocused
        if (focused) {
            size_t start = 1;
            while (start < display.size() && MeasureUiTextW(assets, display.substr(start), 16.0f) > maxTextW) {
                ++start;
            }
            display = display.substr(start);
        } else {
            while (display.size() > 1 && MeasureUiTextW(assets, display + ".", 16.0f) > maxTextW) {
                display.pop_back();
            }
            display += ".";
        }
    }
    const sf::Color textCol = value.empty() ? sf::Color{156, 128, 104, 255} : TextureStyleSpec::UI_INK;
    DrawUiText(target, assets, display, bounds.position.x + 12.0f,
               bounds.position.y + (bounds.size.y - 16.0f) * 0.5f, 16.0f, textCol);

    if (focused && (static_cast<int>(ctx.ui.uiAnimTime * 2.4f) % 2 == 0)) {
        const float cx = bounds.position.x + 13.0f + (value.empty() ? 0.0f : MeasureUiTextW(assets, display, 16.0f));
        DrawFilledRect(target,
                       {{std::min(bounds.position.x + bounds.size.x - 10.0f, cx), bounds.position.y + 8.0f},
                        {2.0f, bounds.size.y - 16.0f}},
                       TextureStyleSpec::UI_INK);
    }
}

} // namespace yit
