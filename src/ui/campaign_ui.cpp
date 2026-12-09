#include "ui.hpp"
#include "campaign.hpp"
#include "math_utils.hpp"
#include "sim.hpp"
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace yit {

namespace {

constexpr sf::Color kCardTitle = {255, 246, 228, 255};
constexpr sf::Color kCardDesc  = {238, 208, 170, 255};
constexpr sf::Color kCardGain  = {144, 242, 168, 255};

void DrawUiIconCell(sf::RenderTarget& target, const AssetPack& assets, int iconIdx,
                    float x, float y, float size = 20.0f) {
    if (!HasTexture(assets.uiIcons) || iconIdx < 0 || iconIdx >= 16) return;
    const sf::Vector2u sz = assets.uiIcons.getSize();
    const int cw = static_cast<int>(sz.x / 8u);
    const int ch = static_cast<int>(sz.y / 2u);
    if (cw <= 0 || ch <= 0) return;
    sf::Sprite sp(assets.uiIcons, {{(iconIdx % 8) * cw, (iconIdx / 8) * ch}, {cw, ch}});
    sp.setPosition({std::round(x), std::round(y)});
    sp.setScale({size / static_cast<float>(cw), size / static_cast<float>(ch)});
    target.draw(sp);
}

void DrawFxSpriteCell(sf::RenderTarget& target, const AssetPack& assets, int colIdx,
                      float x, float y, float size, sf::Color tint = sf::Color::White) {
    if (!HasTexture(assets.worldFxSprites)) return;
    sf::Sprite sp(assets.worldFxSprites, {{std::clamp(colIdx, 0, 5) * 32, 0}, {32, 32}});
    sp.setPosition({std::round(x), std::round(y)});
    sp.setScale({size / 32.0f, size / 32.0f});
    sp.setColor(tint);
    target.draw(sp);
}

void DrawHeartRow(sf::RenderTarget& target, const AssetPack& assets, float x, float y, int filled, int total = 5, float sz = 18.0f) {
    for (int i = 0; i < total; ++i) {
        const bool lit = (i < filled);
        const sf::Color tint = lit ? sf::Color::White : sf::Color{70, 54, 66, 130};
        DrawFxSpriteCell(target, assets, 0, x + static_cast<float>(i) * (sz + 3.0f), y, sz, tint);
    }
}

void DrawStarRow(sf::RenderTarget& target, const AssetPack& assets, float x, float y, int filled, int total = 5, float sz = 18.0f) {
    for (int i = 0; i < total; ++i) {
        const bool lit = (i < filled);
        const sf::Color tint = lit ? sf::Color{255, 224, 96, 255} : sf::Color{68, 60, 74, 130};
        DrawFxSpriteCell(target, assets, 1, x + static_cast<float>(i) * (sz + 3.0f), y, sz, tint);
    }
}

void DrawWrappedLines(sf::RenderTarget& target, const AssetPack& assets, const std::string& text,
                      float x, float y, float maxW, float fontSize, float lineStep, int maxLines, sf::Color col) {
    std::string cur;
    int rows = 0;
    size_t pos = 0;
    while (pos < text.size() && rows < maxLines) {
        size_t sp = text.find(' ', pos);
        if (sp == std::string::npos) sp = text.size();
        const std::string word = text.substr(pos, sp - pos);
        const std::string cand = cur.empty() ? word : (cur + " " + word);
        if (!cur.empty() && MeasureUiTextW(assets, cand, fontSize) > maxW) {
            DrawUiText(target, assets, cur, x, y + static_cast<float>(rows) * lineStep, fontSize, col);
            ++rows;
            cur = word;
        } else {
            cur = cand;
        }
        pos = (sp < text.size()) ? (sp + 1) : sp;
    }
    if (!cur.empty() && rows < maxLines) {
        DrawUiText(target, assets, cur, x, y + static_cast<float>(rows) * lineStep, fontSize, col);
    }
}

bool DrawTab(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
             const sf::FloatRect& r, const std::string& label, bool selected) {
    const bool interactive = !ctx.ui.blockModalInputThisFrame;
    const bool hov = interactive && math::RectContains(r, ctx.input.mouseScreenPos);
    const bool clk = hov && ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick;
    DrawNineSlice(target, selected ? assets.uiTabSelected : assets.uiTabUnselected, r, 8.0f, 6.0f, 8.0f, 6.0f,
                  (hov && !selected) ? sf::Color{255, 240, 215, 255} : sf::Color::White);
    const float fs = 14.0f;
    const float tw = MeasureUiTextW(assets, label, fs);
    DrawUiText(target, assets, label,
               r.position.x + (r.size.x - tw) * 0.5f,
               r.position.y + (r.size.y - fs) * 0.5f,
               fs, selected ? TextureStyleSpec::UI_INK : sf::Color{96, 62, 48, 255});
    if (clk) ctx.input.uiConsumedClick = true;
    return clk;
}

struct CampaignModalFrame {
    sf::FloatRect box;
    bool closed = false;
};

CampaignModalFrame BeginCampaignHearthModal(sf::RenderTarget& target, GameContext& ctx,
                                            const AssetPack& assets, const AudioBank& audio,
                                            const std::string& title, float maxW, float maxH, bool showClose) {
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const float tPop = EaseOutBack(ctx.ui.modalAnimTimer);
    const uint8_t dimA = static_cast<uint8_t>(std::clamp(190.0f * EaseOutCubic(ctx.ui.modalAnimTimer), 0.0f, 190.0f));
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {12, 9, 18, dimA});

    const float w = std::min(sw - 36.0f, maxW);
    const float h = std::min(sh - 36.0f, maxH);
    const float popOffY = (1.0f - tPop) * 26.0f;
    const sf::FloatRect box{{std::round((sw - w) * 0.5f), std::round((sh - h) * 0.5f + popOffY)}, {w, h}};
    DrawNineSlice(target, assets.uiPanelFrame, box, 12.0f, 12.0f, 12.0f, 12.0f);

    const float plateDrop = (1.0f - EaseOutCubic(std::clamp((ctx.ui.modalAnimTimer - 0.1f) * 1.4f, 0.0f, 1.0f))) * 8.0f;
    const float titleW = std::max(260.0f, MeasureUiTextW(assets, title, 17.5f) + 38.0f);
    const sf::FloatRect plate{{box.position.x + 18.0f, box.position.y - 12.0f - plateDrop}, {titleW, 30.0f}};
    DrawNineSlice(target, assets.uiNameplate, plate, 6.0f, 4.0f, 6.0f, 4.0f);
    DrawUiText(target, assets, title, plate.position.x + 14.0f, plate.position.y + 6.0f, 17.0f, sf::Color::White);

    if (showClose) {
        const sf::FloatRect closeBtn{{box.position.x + box.size.x - 110.0f, box.position.y + 12.0f}, {96.0f, 28.0f}};
        if (DrawHearthButton(target, ctx, assets, closeBtn, "Close [Esc]", true, false)) {
            CloseActiveModal(ctx, audio);
            return {box, true};
        }
        if (!ctx.ui.blockModalInputThisFrame && ctx.ui.modalAnimTimer >= 0.15f &&
            ctx.input.mouseLeftReleased && !ctx.input.uiConsumedClick &&
            !math::RectContains(box, ctx.input.mouseScreenPos)) {
            CloseActiveModal(ctx, audio);
            return {box, true};
        }
    }
    return {box, false};
}

void DrawCatAvatar(sf::RenderTarget& target, const AssetPack& assets, const sf::FloatRect& dst) {
    DrawFilledRect(target, dst, {42, 34, 48, 255});
    DrawRectOutline(target, dst, 2.0f, TextureStyleSpec::UI_AMBER_BTN);
    if (HasTexture(assets.npcCat)) {
        const sf::Vector2u sz = assets.npcCat.getSize();
        const int fw = static_cast<int>(sz.x / 4u);
        const int fh = (sz.y > static_cast<unsigned int>(fw)) ? static_cast<int>(sz.y / 2u) : static_cast<int>(sz.y);
        if (fw > 0 && fh > 0) {
            sf::Sprite sp(assets.npcCat, {{0, 0}, {fw, fh}});
            const float pad = 6.0f;
            sp.setPosition({dst.position.x + pad, dst.position.y + pad});
            sp.setScale({(dst.size.x - pad * 2.0f) / static_cast<float>(fw),
                         (dst.size.y - pad * 2.0f) / static_cast<float>(fh)});
            target.draw(sp);
        }
    }
}

void DrawSunburstRays(sf::RenderTarget& target, float sw, float sh, float tSec) {
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {238, 186, 62, 232});
    const sf::Vector2f c{sw * 0.5f, sh * 0.46f};
    const float rad = std::hypot(sw, sh);
    constexpr int kRays = 20;
    const float rot = tSec * 0.30f;

    sf::VertexArray tris(sf::PrimitiveType::Triangles);
    for (int i = 0; i < kRays; ++i) {
        const float a0 = rot + (static_cast<float>(i) / static_cast<float>(kRays)) * math::TwoPi();
        const float a1 = a0 + (0.48f / static_cast<float>(kRays)) * math::TwoPi();
        const sf::Color col = (i % 2 == 0) ? sf::Color{255, 234, 140, 228} : sf::Color{235, 158, 42, 210};
        tris.append(sf::Vertex{c, {255, 248, 218, 240}});
        tris.append(sf::Vertex{{c.x + std::cos(a0) * rad, c.y + std::sin(a0) * rad}, col});
        tris.append(sf::Vertex{{c.x + std::cos(a1) * rad, c.y + std::sin(a1) * rad}, col});
    }
    target.draw(tris);
}

} // namespace

// ============================================================================
// 1. END-OF-DAY SETTLEMENT LEDGER + MAYA MOMENT + TOMORROW FORECAST
// ============================================================================
void RenderDaySummaryModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                           const AudioBank& audio) {
    const auto& sum = ctx.campaign.lastDaySummary;
    const CampaignModalFrame mf = BeginCampaignHearthModal(
        target, ctx, assets, audio,
        fmt::format("End-of-Day Settlement  //  Day {} Complete", sum.dayNumber),
        920.0f, 566.0f, false);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    const float pad = 22.0f;
    const float topY = box.position.y + 48.0f;
    const float leftW = 432.0f;
    const float rightX = box.position.x + pad + leftW + 16.0f;
    const float rightW = box.position.x + box.size.x - pad - rightX;
    const float cardH = 382.0f;

    // LEFT CARD: Today's Operations & Financial Ledger + Animated Grade Stamp
    const sf::FloatRect opsCard{{box.position.x + pad, topY}, {leftW, cardH}};
    DrawNineSlice(target, assets.uiSlotNormal, opsCard, 6.0f, 6.0f, 6.0f, 6.0f);
    DrawUiText(target, assets, "TODAY'S SHIFT LEDGER", opsCard.position.x + 16.0f, opsCard.position.y + 14.0f,
               15.5f, TextureStyleSpec::SCHEM_AMBER);
    DrawUiText(target, assets, fmt::format("Rank: {}", GetCareerTitleForChapter(ctx.campaign.chapter)),
               opsCard.position.x + 16.0f, opsCard.position.y + 36.0f, 12.5f, kCardDesc);

    // Bold Grade Seal Stamp (top-right of ops card)
    const sf::Color gCol = (sum.dailyGrade == 'S') ? TextureStyleSpec::SCHEM_AMBER
                         : (sum.dailyGrade == 'A' ? TextureStyleSpec::SCHEM_GREEN
                         : (sum.dailyGrade == 'B' ? TextureStyleSpec::SCHEM_BLUE : TextureStyleSpec::SCHEM_HEAT));
    const sf::FloatRect seal{{opsCard.position.x + opsCard.size.x - 86.0f, opsCard.position.y + 12.0f}, {70.0f, 64.0f}};
    DrawFilledRect(target, seal, {22, 18, 28, 245});
    DrawRectOutline(target, seal, 2.5f, gCol);
    DrawUiText(target, assets, "GRADE", seal.position.x + 14.0f, seal.position.y + 6.0f, 10.5f, kCardDesc);
    const std::string gStr(1, sum.dailyGrade);
    const float gw = MeasureUiTextW(assets, gStr, 30.0f);
    DrawUiText(target, assets, gStr, seal.position.x + (seal.size.x - gw) * 0.5f, seal.position.y + 22.0f, 30.0f, gCol);

    const float slaPct = (sum.slaTotalSamples > 0)
                       ? (100.0f * static_cast<float>(sum.slaGoodSamples) / static_cast<float>(sum.slaTotalSamples))
                       : 100.0f;

    auto drawRow = [&](float y, const char* lbl, const std::string& val, sf::Color vCol) {
        DrawUiText(target, assets, lbl, opsCard.position.x + 18.0f, y, 14.0f, kCardDesc);
        const float vw = MeasureUiTextW(assets, val, 14.5f);
        DrawUiText(target, assets, val, opsCard.position.x + opsCard.size.x - vw - 18.0f, y, 14.5f, vCol);
    };

    float ry = opsCard.position.y + 84.0f;
    drawRow(ry, "Tokens Billed Today", fmt::format("{:.0f} TOK", sum.tokensProcessed), kCardTitle); ry += 28.0f;
    drawRow(ry, "Peak Live Throughput",
            sum.beatAllTimePeak ? fmt::format("{:.0f} TOK/s  [NEW BEST!]", sum.peakTokPerSec)
                                : fmt::format("{:.0f} TOK/s", sum.peakTokPerSec),
            sum.beatAllTimePeak ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_TAB_CYAN); ry += 28.0f;
    drawRow(ry, "Uptime SLA Health", fmt::format("{:.0f}%", slaPct),
            slaPct >= 90.0f ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_AMBER); ry += 28.0f;
    drawRow(ry, "Net Company Capital", fmt::format("{}${:.0f} CORP", sum.netCompany >= 0.0 ? "+" : "-", std::abs(sum.netCompany)),
            sum.netCompany >= 0.0 ? kCardGain : TextureStyleSpec::SCHEM_RED); ry += 28.0f;
    drawRow(ry, "Net Personal Wallet", fmt::format("{}${:.0f} PERS", sum.netPersonal >= 0.0 ? "+" : "-", std::abs(sum.netPersonal)),
            sum.netPersonal >= 0.0 ? sf::Color{255, 214, 118, 255} : TextureStyleSpec::SCHEM_RED); ry += 28.0f;
    const double opexTotal = sum.finesPaid + sum.powerBillsPaid;
    drawRow(ry, "Power Bills & SLA Fines",
            opexTotal > 0.5 ? fmt::format("-${:.0f} CORP{}", opexTotal,
                                          sum.debtInterestAdded > 0.5 ? fmt::format(" (+${:.0f} Int)", sum.debtInterestAdded) : "")
                            : std::string("$0 (Clean Ops!)"),
            opexTotal > 0.5 ? TextureStyleSpec::SCHEM_RED : kCardGain); ry += 28.0f;
    drawRow(ry, "S-Ranks / Crises Solved", fmt::format("{} S-Rank  |  {} Crises", sum.sRanksEarned, sum.crisesSolved), kCardTitle);

    // Daily Bonus + Maya Studio Payout Strip
    const sf::FloatRect payBox{{opsCard.position.x + 14.0f, opsCard.position.y + opsCard.size.y - 76.0f},
                               {opsCard.size.x - 28.0f, 62.0f}};
    DrawFilledRect(target, payBox, sum.earlyIdleSkip ? sf::Color{44, 34, 22, 240} : sf::Color{18, 42, 30, 240});
    DrawRectOutline(target, payBox, 1.5f, sum.earlyIdleSkip ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN);
    const std::string spName = GetSpouseDisplayName(ctx.profile);
    if (sum.earlyIdleSkip) {
        DrawUiText(target, assets, "REST DAY SKIP  |  $0 IDLE BONUS",
                   payBox.position.x + 12.0f, payBox.position.y + 10.0f, 14.5f, TextureStyleSpec::SCHEM_AMBER);
        DrawUiText(target, assets, "Skipped ahead to next morning — work a shift for full Daily Grade Bonus!",
                   payBox.position.x + 12.0f, payBox.position.y + 34.0f, 11.5f, kCardTitle);
    } else {
        DrawUiText(target, assets, fmt::format("DAILY GRADE BONUS: +${:.0f} PERS", sum.dailyBonusPers),
                   payBox.position.x + 12.0f, payBox.position.y + 10.0f, 14.5f, TextureStyleSpec::SCHEM_GREEN);
        const std::string stuLine = (sum.studioIncomePaid > 0.5)
            ? fmt::format("{}'s Home & Studio Co-Income: +${:.0f} PERS", spName, sum.studioIncomePaid)
            : fmt::format("Upgrade Home to Tier 3 to unlock {}'s daily studio income!", spName);
        DrawUiText(target, assets, stuLine, payBox.position.x + 12.0f, payBox.position.y + 34.0f, 12.0f, kCardTitle);
    }

    // RIGHT CARD: Spouse Evening Moment & Family Dream Progress
    const sf::FloatRect mayaCard{{rightX, topY}, {rightW, cardH}};
    DrawNineSlice(target, assets.uiDialogue, mayaCard, 12.0f, 12.0f, 12.0f, 12.0f);

    DrawPortraitBust(target, assets, 11, ctx.profile.characterId, sum.mayaExpr,
                     {{mayaCard.position.x + 16.0f, mayaCard.position.y + 16.0f}, {86.0f, 86.0f}}, true, ctx.profile.spouseId);
    DrawUiText(target, assets, "EVENING AT HOME", mayaCard.position.x + 114.0f, mayaCard.position.y + 18.0f,
               13.0f, TextureStyleSpec::UI_MAHOGANY);
    DrawUiText(target, assets, spName, mayaCard.position.x + 114.0f, mayaCard.position.y + 38.0f,
               20.0f, TextureStyleSpec::UI_INK);
    DrawHeartRow(target, assets, mayaCard.position.x + 114.0f, mayaCard.position.y + 70.0f,
                 GetNpcHeartLevel(ctx, NpcBondId::MAYA), 5, 20.0f);

    const sf::FloatRect quoteBox{{mayaCard.position.x + 16.0f, mayaCard.position.y + 118.0f},
                                 {mayaCard.size.x - 32.0f, 134.0f}};
    DrawFilledRect(target, quoteBox, {245, 224, 184, 255});
    DrawRectOutline(target, quoteBox, 1.5f, TextureStyleSpec::UI_CARAMEL);
    DrawWrappedLines(target, assets, fmt::format("\"{}\"", sum.mayaReaction),
                     quoteBox.position.x + 14.0f, quoteBox.position.y + 16.0f,
                     quoteBox.size.x - 28.0f, 15.5f, 24.0f, 4, TextureStyleSpec::UI_INK);

    // Dream Home & Chapter Snapshot
    const auto& homeSpec = GetHomeTierSpec(ctx.economy.homeUpgradeTier);
    DrawUiText(target, assets, fmt::format("Home: {} (Tier {}/4)", FormatSpouseText(ctx.profile, homeSpec.name), ctx.economy.homeUpgradeTier),
               mayaCard.position.x + 18.0f, mayaCard.position.y + 272.0f, 14.0f, TextureStyleSpec::UI_INK);
    DrawHearthProgress(target, assets,
                       {{mayaCard.position.x + 18.0f, mayaCard.position.y + 296.0f}, {mayaCard.size.x - 36.0f, 16.0f}},
                       static_cast<float>(ctx.economy.homeUpgradeTier) / 4.0f,
                       ctx.campaign.mortgagePaidOff ? TextureStyleSpec::SCHEM_AMBER : TextureStyleSpec::SCHEM_GREEN);
    DrawUiText(target, assets,
               ctx.campaign.mortgagePaidOff
                   ? "MORTGAGE PAID OFF! $0 Rent Forever!"
                   : fmt::format("Family Happiness: {:.0f}%  |  Rent: ${:.0f} Pers",
                                 ctx.economy.familyHappiness, ctx.economy.rentDueAmount),
               mayaCard.position.x + 18.0f, mayaCard.position.y + 324.0f, 13.0f, TextureStyleSpec::UI_MAHOGANY);
    DrawUiText(target, assets, fmt::format("Chapter {} Progress  |  Day Streak: {}", ctx.campaign.chapter, ctx.campaign.dayStreakCount + 1),
               mayaCard.position.x + 18.0f, mayaCard.position.y + 348.0f, 12.5f, TextureStyleSpec::UI_INK);

    // BOTTOM STRIP: TOMORROW'S FORECAST TEASER ("One More Day!" Hook!) + Start Next Day CTA
    const auto& nextFc = GetForecastSpec(ctx.campaign.tomorrowForecast);
    const sf::FloatRect fcBox{{box.position.x + pad, topY + cardH + 16.0f}, {box.size.x - pad * 2.0f, 94.0f}};
    DrawFilledRect(target, fcBox, {16, 24, 34, 248});
    DrawRectOutline(target, fcBox, 2.0f, nextFc.accent);

    const float fcTextMaxW = std::max(220.0f, fcBox.size.x - 256.0f);
    DrawWrappedLines(target, assets, fmt::format("TOMORROW (DAY {}): {}", sum.dayNumber + 1, FormatSpouseText(ctx.profile, nextFc.headline)),
                     fcBox.position.x + 18.0f, fcBox.position.y + 10.0f, fcTextMaxW, 15.0f, 18.0f, 1, nextFc.accent);
    DrawWrappedLines(target, assets, FormatSpouseText(ctx.profile, nextFc.tipLine),
                     fcBox.position.x + 18.0f, fcBox.position.y + 34.0f, fcTextMaxW, 12.5f, 16.0f, 2, {226, 238, 246, 255});
    if (ctx.server.tomorrowShortage != SupplyShortageKind::NONE) {
        DrawWrappedLines(target, assets,
                         fmt::format("SUPPLY ALERT: {} tomorrow!", GetSupplyShortageLabel(ctx.server.tomorrowShortage)),
                         fcBox.position.x + 18.0f, fcBox.position.y + 68.0f, fcTextMaxW, 12.0f, 15.0f, 1, TextureStyleSpec::SCHEM_AMBER);
    } else if (sum.dayNumber == 1) {
        DrawWrappedLines(target, assets,
                         "UNLOCK TOMORROW: Cooling Fans, HBM & Batch Queues in stock!",
                         fcBox.position.x + 18.0f, fcBox.position.y + 68.0f, fcTextMaxW, 12.0f, 15.0f, 1, TextureStyleSpec::SCHEM_TAB_CYAN);
    } else if (sum.dayNumber == 2) {
        DrawWrappedLines(target, assets,
                         "UNLOCK TOMORROW: Core Clock Overclocking modules available!",
                         fcBox.position.x + 18.0f, fcBox.position.y + 68.0f, fcTextMaxW, 12.0f, 15.0f, 1, TextureStyleSpec::SCHEM_TAB_CYAN);
    } else {
        DrawWrappedLines(target, assets,
                         "SUPPLY STATUS: All hardware suppliers stocked tomorrow.",
                         fcBox.position.x + 18.0f, fcBox.position.y + 68.0f, fcTextMaxW, 12.0f, 15.0f, 1, kCardGain);
    }

    const sf::FloatRect nextBtn{{fcBox.position.x + fcBox.size.x - 228.0f, fcBox.position.y + 22.0f}, {210.0f, 50.0f}};
    const bool confirmKey = (ctx.ui.modalAnimTimer >= 0.25f) &&
                            (ctx.input.enterPressed || ctx.input.IsKeyPressed(sf::Keyboard::Key::Space));
    if (DrawHearthButton(target, ctx, assets, nextBtn,
                         fmt::format("START DAY {} [Space] ->", sum.dayNumber + 1), true, true) || confirmKey) {
        ctx.input.ConsumeConfirmKeys();
        StartNextDayFromSummary(ctx, audio);
    }
}

// ============================================================================
// 2. CAMPAIGN ROADMAP, ARCHITECTURE MODS & TOWN HEART BONDS ([J])
// ============================================================================
void RenderChapterRoadmapModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                               const AudioBank& audio) {
    const CampaignModalFrame mf = BeginCampaignHearthModal(
        target, ctx, assets, audio,
        fmt::format("Career & Life Roadmap  //  {}", GetCareerTitleForChapter(ctx.campaign.chapter)),
        948.0f, 610.0f, true);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    if (!ctx.ui.blockModalInputThisFrame) {
        static constexpr sf::Keyboard::Key kTabKeys[3] = {
            sf::Keyboard::Key::Num1, sf::Keyboard::Key::Num2, sf::Keyboard::Key::Num3
        };
        for (int t = 0; t < 3; ++t) {
            if (ctx.input.IsKeyPressed(kTabKeys[t])) {
                ctx.input.ConsumeKey(kTabKeys[t]);
                if (ctx.ui.roadmapTab != t) {
                    TriggerTabTransition(ctx.ui, t, ctx.ui.roadmapTab);
                    ctx.ui.roadmapTab = t;
                    audio.PlayClick();
                }
            }
        }
        if (ctx.input.IsKeyPressed(sf::Keyboard::Key::Tab)) {
            ctx.input.ConsumeKey(sf::Keyboard::Key::Tab);
            const int nt = (ctx.ui.roadmapTab + 1) % 3;
            TriggerTabTransition(ctx.ui, nt, ctx.ui.roadmapTab);
            ctx.ui.roadmapTab = nt;
            audio.PlayClick();
        }
    }

    const float pad = 22.0f;
    const float tabY = box.position.y + 46.0f;
    const char* tabs[3] = {"[1] Campaign & Dream Home", "[2] Architecture Mods", "[3] Town Heart Bonds"};
    for (int t = 0; t < 3; ++t) {
        const sf::FloatRect tb{{box.position.x + pad + static_cast<float>(t) * 238.0f, tabY}, {228.0f, 32.0f}};
        if (DrawTab(target, ctx, assets, tb, tabs[t], ctx.ui.roadmapTab == t)) {
            TriggerTabTransition(ctx.ui, t, ctx.ui.roadmapTab);
            ctx.ui.roadmapTab = t;
            audio.PlayClick();
        }
    }

    // Reputation Stars badge on right of tabs
    DrawUiText(target, assets, "REP:", box.position.x + box.size.x - 178.0f, tabY + 8.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);
    DrawStarRow(target, assets, box.position.x + box.size.x - 134.0f, tabY + 6.0f, ctx.campaign.reputationStars, 5, 19.0f);

    const float tabSlideX = (1.0f - EaseOutCubic(ctx.ui.tabAnimTimer)) * 22.0f * static_cast<float>(ctx.ui.tabSlideDir);
    const float bodyX = box.position.x + pad + tabSlideX;
    const float bodyY = tabY + 42.0f;
    const float bodyW = box.size.x - pad * 2.0f;

    if (ctx.ui.roadmapTab == 0) {
        // 5-Chapter Progression Stepper Bar
        const float stepW = (bodyW - 40.0f) / 5.0f;
        for (int c = 1; c <= 5; ++c) {
            const sf::FloatRect sr{{bodyX + static_cast<float>(c - 1) * (stepW + 10.0f), bodyY}, {stepW, 50.0f}};
            const bool done = (ctx.campaign.chapter > c);
            const bool cur = (ctx.campaign.chapter == c);
            DrawFilledRect(target, sr, done ? sf::Color{24, 68, 44, 240} : (cur ? sf::Color{22, 42, 58, 245} : sf::Color{34, 28, 36, 210}));
            DrawRectOutline(target, sr, cur ? 2.0f : 1.0f,
                            done ? TextureStyleSpec::SCHEM_GREEN : (cur ? TextureStyleSpec::SCHEM_TAB_CYAN : TextureStyleSpec::UI_CARAMEL));
            DrawUiText(target, assets, fmt::format("CH.{} {}", c, done ? "[OK]" : (cur ? "[NOW]" : "")),
                       sr.position.x + 10.0f, sr.position.y + 7.0f, 12.5f,
                       done ? TextureStyleSpec::SCHEM_GREEN : (cur ? TextureStyleSpec::SCHEM_TAB_CYAN : kCardDesc));
            DrawUiText(target, assets, GetCareerTitleForChapter(c),
                       sr.position.x + 10.0f, sr.position.y + 26.0f, 11.5f, kCardTitle);
        }

        // Current Chapter Goals + Climax Launch Card
        const ChapterStatusView ch = EvaluateChapterStatus(ctx);
        const sf::FloatRect chCard{{bodyX, bodyY + 62.0f}, {bodyW, 224.0f}};
        DrawNineSlice(target, assets.uiSlotNormal, chCard, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiText(target, assets, ch.title, chCard.position.x + 16.0f, chCard.position.y + 12.0f,
                   18.0f, TextureStyleSpec::SCHEM_AMBER);
        const auto& todayFc = GetForecastSpec(ctx.campaign.todayForecast);
        DrawUiText(target, assets, fmt::format("Today's Event: {} ({})", todayFc.headline, todayFc.shortBadge),
                   chCard.position.x + 16.0f, chCard.position.y + 38.0f, 12.5f, todayFc.accent);

        float gy = chCard.position.y + 66.0f;
        for (int i = 0; i < ch.goalCount; ++i) {
            const auto& g = ch.goals[static_cast<size_t>(i)];
            const sf::FloatRect chk{{chCard.position.x + 18.0f, gy}, {28.0f, 22.0f}};
            DrawFilledRect(target, chk, g.completed ? sf::Color{26, 118, 60, 240} : sf::Color{30, 24, 34, 220});
            DrawRectOutline(target, chk, 1.5f, g.completed ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::UI_CARAMEL);
            DrawUiText(target, assets, g.completed ? "OK" : "..", chk.position.x + 6.0f, chk.position.y + 4.0f,
                       11.5f, g.completed ? sf::Color::White : kCardDesc);
            DrawUiText(target, assets, g.text, chCard.position.x + 56.0f, gy + 3.0f, 15.0f,
                       g.completed ? kCardGain : kCardTitle);
            gy += 32.0f;
        }

        // Climax Launch + Pending Mod Draft CTA row
        const float btnY = chCard.position.y + chCard.size.y - 52.0f;
        const bool draftAvail = CanOpenModDraft(ctx);
        const float climaxW = draftAvail ? (bodyW - 310.0f) : (bodyW - 36.0f);
        const std::string cLbl = ctx.campaign.surge.active
                               ? fmt::format("CLIMAX ACTIVE: {} ({:.0f}s)", ctx.campaign.surge.title, ctx.campaign.surge.timeLeft)
                               : (ch.readyForClimax
                                  ? fmt::format("LAUNCH CHAPTER {} CLIMAX: {} ->", ch.chapter, ch.climaxName)
                                  : fmt::format("Complete all 3 goals to unlock '{}'", ch.climaxName));
        if (DrawHearthButton(target, ctx, assets, {{chCard.position.x + 18.0f, btnY}, {climaxW, 40.0f}},
                             cLbl, ch.readyForClimax, ch.readyForClimax)) {
            TriggerChapterClimax(ctx, audio);
            return;
        }
        if (draftAvail) {
            if (DrawHearthButton(target, ctx, assets, {{chCard.position.x + climaxW + 28.0f, btnY}, {264.0f, 40.0f}},
                                 "DRAFT ARCHITECTURE MOD! ->", true, true)) {
                OpenModDraftModal(ctx, audio);
                return;
            }
        }

        // Bottom Card: Family Dream Home Progression (Tier 1 -> 4 Mortgage-Free!)
        const sf::FloatRect homeCard{{bodyX, chCard.position.y + chCard.size.y + 14.0f}, {bodyW, 174.0f}};
        DrawNineSlice(target, assets.uiDialogue, homeCard, 12.0f, 12.0f, 12.0f, 12.0f);
        DrawPortraitBust(target, assets, 11, ctx.profile.characterId, 1,
                         {{homeCard.position.x + 16.0f, homeCard.position.y + 18.0f}, {82.0f, 82.0f}}, true, ctx.profile.spouseId);
        const auto& curHome = GetHomeTierSpec(ctx.economy.homeUpgradeTier);
        DrawUiText(target, assets, fmt::format("PERSONAL DREAM: {} (Tier {}/4)", FormatSpouseText(ctx.profile, curHome.name), ctx.economy.homeUpgradeTier),
                   homeCard.position.x + 114.0f, homeCard.position.y + 16.0f, 16.5f, TextureStyleSpec::UI_INK);
        DrawUiText(target, assets, FormatSpouseText(ctx.profile, curHome.perkSummary),
                   homeCard.position.x + 114.0f, homeCard.position.y + 42.0f, 13.5f, TextureStyleSpec::UI_MAHOGANY);
        DrawHearthProgress(target, assets,
                           {{homeCard.position.x + 114.0f, homeCard.position.y + 70.0f}, {bodyW - 134.0f, 16.0f}},
                           static_cast<float>(ctx.economy.homeUpgradeTier) / 4.0f, TextureStyleSpec::SCHEM_GREEN);

        if (ctx.economy.homeUpgradeTier < 4) {
            const auto& nxt = GetHomeTierSpec(ctx.economy.homeUpgradeTier + 1);
            const bool canBuy = (ctx.economy.personalMoney + 0.001 >= nxt.costPers);
            DrawWrappedLines(target, assets,
                             fmt::format("Next Tier: {} - {}", FormatSpouseText(ctx.profile, nxt.name), FormatSpouseText(ctx.profile, nxt.perkSummary)),
                             homeCard.position.x + 18.0f, homeCard.position.y + 114.0f,
                             std::max(200.0f, homeCard.size.x - 310.0f), 12.5f, 18.0f, 2, TextureStyleSpec::UI_INK);
            if (DrawHearthButton(target, ctx, assets,
                                 {{homeCard.position.x + homeCard.size.x - 278.0f, homeCard.position.y + 112.0f}, {260.0f, 44.0f}},
                                 fmt::format("UPGRADE HOME  (${:.0f} PERS)", nxt.costPers), true, canBuy)) {
                BuyHomeUpgrade(ctx, audio);
            }
        } else {
            DrawUiText(target, assets, "DREAM ACHIEVED! Your Maplewood Home is 100% Mortgage-Free ($0 Rent Forever)!",
                       homeCard.position.x + 18.0f, homeCard.position.y + 122.0f, 15.0f, {24, 118, 56, 255});
        }
    } else if (ctx.ui.roadmapTab == 1) {
        // Tab 2: Equipped Architecture Mod Cards (2x2 Blueprint Grid)
        DrawUiText(target, assets,
                   fmt::format("Active Build Synergies ({} / 4 Slots) - Draft 1 of 3 Mods after every Chapter Climax!",
                               ctx.campaign.equippedModCount),
                   bodyX, bodyY + 2.0f, 14.5f, TextureStyleSpec::UI_INK);

        if (CanOpenModDraft(ctx)) {
            if (DrawHearthButton(target, ctx, assets,
                                 {{box.position.x + box.size.x - pad - 246.0f, bodyY - 4.0f}, {246.0f, 34.0f}},
                                 "OPEN MOD DRAFT NOW! ->", true, true)) {
                OpenModDraftModal(ctx, audio);
                return;
            }
        }

        const auto& mods = GetArchitectureMods();
        const float cw = (bodyW - 18.0f) * 0.5f;
        const float ch = 190.0f;
        for (int i = 0; i < 4; ++i) {
            const int r = i / 2;
            const int c = i % 2;
            const sf::FloatRect cr{
                {bodyX + static_cast<float>(c) * (cw + 18.0f),
                 bodyY + 42.0f + static_cast<float>(r) * (ch + 16.0f)},
                {cw, ch}
            };
            const int mid = ctx.campaign.equippedMods[static_cast<size_t>(i)];
            const bool filled = (i < ctx.campaign.equippedModCount && mid >= 0 &&
                                 mid < static_cast<int>(ArchitectureModId::COUNT));
            DrawFilledRect(target, cr, filled ? TextureStyleSpec::SCHEM_CARD : sf::Color{24, 22, 30, 220});
            DrawRectOutline(target, cr, filled ? 2.0f : 1.0f,
                            filled ? mods[static_cast<size_t>(mid)].accent : TextureStyleSpec::SCHEM_BORDER);

            if (filled) {
                const auto& m = mods[static_cast<size_t>(mid)];
                const sf::FloatRect tag{{cr.position.x + 14.0f, cr.position.y + 14.0f}, {112.0f, 22.0f}};
                DrawFilledRect(target, tag, {14, 24, 32, 245});
                DrawRectOutline(target, tag, 1.0f, m.accent);
                DrawUiText(target, assets, m.tag, tag.position.x + 8.0f, tag.position.y + 4.0f, 11.5f, m.accent);
                DrawUiIconCell(target, assets, m.iconIdx, cr.position.x + cr.size.x - 46.0f, cr.position.y + 14.0f, 30.0f);

                DrawUiText(target, assets, m.name, cr.position.x + 16.0f, cr.position.y + 48.0f, 18.0f, sf::Color::White);
                DrawWrappedLines(target, assets, m.summary, cr.position.x + 16.0f, cr.position.y + 82.0f,
                                 cr.size.x - 32.0f, 14.5f, 22.0f, 4, {204, 224, 236, 255});
            } else {
                DrawUiText(target, assets, fmt::format("MOD SLOT #{}  (LOCKED)", i + 1),
                           cr.position.x + 18.0f, cr.position.y + 62.0f, 16.0f, {140, 152, 168, 255});
                DrawUiText(target, assets, fmt::format("Clear Chapter {} Climax to draft 1 of 3 synergies!", i + 1),
                           cr.position.x + 18.0f, cr.position.y + 96.0f, 13.5f, {118, 132, 148, 255});
            }
        }
    } else {
        // Tab 3: 5-Heart Town Bonds & Unlocked Perks
        const auto& defs = GetNpcBondDefs();
        float y = bodyY + 2.0f;
        for (int i = 0; i < static_cast<int>(NpcBondId::COUNT); ++i) {
            const auto& def = defs[static_cast<size_t>(i)];
            const auto& st = ctx.campaign.bonds[static_cast<size_t>(i)];
            const sf::FloatRect row{{bodyX, y}, {bodyW, 88.0f}};
            DrawNineSlice(target, assets.uiSlotNormal, row, 6.0f, 6.0f, 6.0f, 6.0f);

            const sf::FloatRect av{{row.position.x + 12.0f, row.position.y + 11.0f}, {66.0f, 66.0f}};
            if (def.portraitId >= 0) {
                DrawPortraitBust(target, assets, def.portraitId, ctx.profile.characterId,
                                 st.heartLevel >= 3 ? 1 : 0, av, true, ctx.profile.spouseId);
            } else {
                DrawCatAvatar(target, assets, av);
            }

            const bool isSpouseRow = (i == static_cast<int>(NpcBondId::MAYA));
            const std::string bondName = isSpouseRow ? GetSpouseDisplayName(ctx.profile) : std::string(def.name);
            const std::string bondRole = isSpouseRow ? std::string(GetSpouseArchetype(ctx.profile.spouseId).title) : std::string(def.role);
            DrawUiText(target, assets, fmt::format("{}  ({})", bondName, bondRole),
                       row.position.x + 92.0f, row.position.y + 10.0f, 15.5f, kCardTitle);
            DrawHeartRow(target, assets, row.position.x + row.size.x - 128.0f, row.position.y + 10.0f, st.heartLevel, 5, 19.0f);

            const int nextXp = GetNpcNextHeartXp(st.heartLevel);
            const float xpRatio = (st.heartLevel >= 5) ? 1.0f : std::clamp(static_cast<float>(st.xp) / static_cast<float>(std::max(1, nextXp)), 0.0f, 1.0f);
            DrawHearthProgress(target, assets, {{row.position.x + 92.0f, row.position.y + 34.0f}, {220.0f, 12.0f}},
                               xpRatio, {245, 118, 158, 255});
            DrawUiText(target, assets, (st.heartLevel >= 5) ? "MAX HEART BOND!" : fmt::format("{} / {} XP", st.xp, nextXp),
                       row.position.x + 322.0f, row.position.y + 33.0f, 12.0f, kCardDesc);

            const std::string rawPerk = (st.heartLevel < 5)
                ? fmt::format("Next -> {}", def.perkLines[static_cast<size_t>(st.heartLevel - 1)])
                : fmt::format("Active Max -> {}", def.perkLines[3]);
            DrawUiText(target, assets, FormatSpouseText(ctx.profile, rawPerk), row.position.x + 92.0f, row.position.y + 56.0f, 13.0f, kCardGain);
            y += 95.0f;
        }
    }
}

// ============================================================================
// 3. 1-OF-3 ARCHITECTURE MOD CARD DRAFT (Build-Crafting Synergy Picker!)
// ============================================================================
void RenderModDraftModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                         const AudioBank& audio) {
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    const float tPop = EaseOutBack(ctx.ui.modalAnimTimer);
    const uint8_t dimA = static_cast<uint8_t>(std::clamp(224.0f * EaseOutCubic(ctx.ui.modalAnimTimer), 0.0f, 224.0f));
    DrawFilledRect(target, {{0.0f, 0.0f}, {sw, sh}}, {6, 10, 16, dimA});

    const float pw = std::min(sw - 40.0f, 960.0f);
    const float ph = std::min(sh - 40.0f, 520.0f);
    const sf::FloatRect panel{{std::round((sw - pw) * 0.5f), std::round((sh - ph) * 0.5f + (1.0f - tPop) * 26.0f)}, {pw, ph}};
    DrawFilledRect(target, panel, TextureStyleSpec::SCHEM_BG);
    DrawRectOutline(target, panel, 2.5f, TextureStyleSpec::SCHEM_TAB_CYAN);

    const std::string hdr = "ARCHITECTURE MOD DRAFT  //  CHOOSE 1 SYNERGY CARD";
    const float hw = MeasureUiTextW(assets, hdr, 20.0f);
    DrawUiText(target, assets, hdr, panel.position.x + (pw - hw) * 0.5f, panel.position.y + 20.0f,
               20.0f, TextureStyleSpec::SCHEM_TAB_CYAN);
    const std::string sub = "Permanent passive module for your AI Datacenter build. Pick the synergy that fits your playstyle!";
    const float sw2 = MeasureUiTextW(assets, sub, 13.5f);
    DrawUiText(target, assets, sub, panel.position.x + (pw - sw2) * 0.5f, panel.position.y + 50.0f,
               13.5f, {180, 204, 218, 255});

    const auto& mods = GetArchitectureMods();
    const float gap = 18.0f;
    const float cardW = (pw - 56.0f - gap * 2.0f) / 3.0f;
    const float cardH = ph - 122.0f;
    const float cardY = panel.position.y + 84.0f;

    for (int i = 0; i < 3; ++i) {
        const int mid = ctx.campaign.draftPool[static_cast<size_t>(i)];
        if (mid < 0 || mid >= static_cast<int>(ArchitectureModId::COUNT)) continue;
        const auto& m = mods[static_cast<size_t>(mid)];
        const sf::FloatRect cr{{panel.position.x + 28.0f + static_cast<float>(i) * (cardW + gap), cardY}, {cardW, cardH}};
        const bool hov = math::RectContains(cr, ctx.input.mouseScreenPos);

        DrawFilledRect(target, cr, hov ? sf::Color{24, 42, 54, 255} : TextureStyleSpec::SCHEM_CARD);
        DrawRectOutline(target, cr, hov ? 3.0f : 1.5f, hov ? m.accent : TextureStyleSpec::SCHEM_BORDER);

        const sf::FloatRect tag{{cr.position.x + 16.0f, cr.position.y + 16.0f}, {116.0f, 24.0f}};
        DrawFilledRect(target, tag, {10, 18, 24, 245});
        DrawRectOutline(target, tag, 1.5f, m.accent);
        DrawUiText(target, assets, m.tag, tag.position.x + 10.0f, tag.position.y + 5.0f, 12.0f, m.accent);

        const sf::FloatRect iconBg{{cr.position.x + (cardW - 64.0f) * 0.5f, cr.position.y + 58.0f}, {64.0f, 64.0f}};
        DrawFilledRect(target, iconBg, {14, 22, 30, 255});
        DrawRectOutline(target, iconBg, 2.0f, m.accent);
        DrawUiIconCell(target, assets, m.iconIdx, iconBg.position.x + 12.0f, iconBg.position.y + 12.0f, 40.0f);

        const float tw = MeasureUiTextW(assets, m.name, 17.5f);
        DrawUiText(target, assets, m.name, cr.position.x + std::max(12.0f, (cardW - tw) * 0.5f),
                   cr.position.y + 142.0f, 17.5f, sf::Color::White);

        DrawWrappedLines(target, assets, m.summary, cr.position.x + 18.0f, cr.position.y + 180.0f,
                         cardW - 36.0f, 14.5f, 23.0f, 5, {206, 226, 238, 255});

        const sf::FloatRect pickBtn{{cr.position.x + 18.0f, cr.position.y + cardH - 56.0f}, {cardW - 36.0f, 40.0f}};
        static constexpr sf::Keyboard::Key kDraftKeys[3] = {
            sf::Keyboard::Key::Num1, sf::Keyboard::Key::Num2, sf::Keyboard::Key::Num3
        };
        const bool keyPick = (ctx.ui.modalAnimTimer >= 0.20f) && ctx.input.IsKeyPressed(kDraftKeys[i]);
        if (DrawHearthButton(target, ctx, assets, pickBtn, fmt::format("[{}] EQUIP SYNERGY", i + 1), true, hov) || keyPick) {
            ctx.input.ConsumeKey(kDraftKeys[i]);
            SelectDraftMod(ctx, i, audio);
            return;
        }
    }
}

// ============================================================================
// 4. MORAL & LIFE DILEMMA MODAL (2-Choice Emotional Trade-Offs)
// ============================================================================
void RenderDilemmaModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                        const AudioBank& audio) {
    const auto& d = ctx.campaign.dilemma;
    if (!d.active) {
        ctx.ui.activeModal = ActiveModal::NONE;
        return;
    }

    const CampaignModalFrame mf = BeginCampaignHearthModal(
        target, ctx, assets, audio,
        fmt::format("Life & Career Decision  //  Day {}", ctx.economy.dayNumber),
        790.0f, 468.0f, false);
    if (mf.closed) return;
    const sf::FloatRect box = mf.box;

    const float pad = 22.0f;
    const sf::FloatRect storyBox{{box.position.x + pad, box.position.y + 48.0f}, {box.size.x - pad * 2.0f, 172.0f}};
    DrawNineSlice(target, assets.uiDialogue, storyBox, 12.0f, 12.0f, 12.0f, 12.0f);

    const sf::FloatRect av{{storyBox.position.x + 18.0f, storyBox.position.y + 24.0f}, {94.0f, 94.0f}};
    if (d.portraitId >= 0) {
        DrawPortraitBust(target, assets, d.portraitId, ctx.profile.characterId, d.portraitExpr, av, true, ctx.profile.spouseId);
    } else {
        DrawCatAvatar(target, assets, av);
    }

    DrawUiText(target, assets, d.speaker, storyBox.position.x + 128.0f, storyBox.position.y + 16.0f,
               13.5f, TextureStyleSpec::UI_MAHOGANY);
    DrawUiText(target, assets, d.title, storyBox.position.x + 128.0f, storyBox.position.y + 38.0f,
               17.5f, TextureStyleSpec::UI_INK);
    DrawWrappedLines(target, assets, fmt::format("\"{}\"", d.prompt),
                     storyBox.position.x + 128.0f, storyBox.position.y + 72.0f,
                     storyBox.size.x - 146.0f, 15.0f, 23.0f, 4, TextureStyleSpec::UI_INK);

    const float halfW = (box.size.x - pad * 2.0f - 16.0f) * 0.5f;
    const float chY = storyBox.position.y + storyBox.size.y + 18.0f;
    const float chH = 204.0f;

    auto drawChoice = [&](float x, const std::string& label, const std::string& sub, bool isA) {
        const sf::FloatRect cr{{x, chY}, {halfW, chH}};
        DrawNineSlice(target, assets.uiSlotNormal, cr, 6.0f, 6.0f, 6.0f, 6.0f);
        DrawUiText(target, assets, isA ? "OPTION A" : "OPTION B", cr.position.x + 16.0f, cr.position.y + 14.0f,
                   12.0f, isA ? TextureStyleSpec::SCHEM_GREEN : TextureStyleSpec::SCHEM_AMBER);
        DrawUiText(target, assets, label, cr.position.x + 16.0f, cr.position.y + 36.0f, 16.5f, kCardTitle);
        DrawWrappedLines(target, assets, sub, cr.position.x + 16.0f, cr.position.y + 70.0f,
                         cr.size.x - 32.0f, 13.5f, 21.0f, 4, kCardDesc);
        std::string costWhy;
        const bool canPick = CanAffordDilemmaChoice(ctx, d.dilemmaId, isA, &costWhy);
        const bool keyPick = canPick && (ctx.ui.modalAnimTimer >= 0.25f) &&
                             (isA ? (ctx.input.IsKeyPressed(sf::Keyboard::Key::A) || ctx.input.IsKeyPressed(sf::Keyboard::Key::Num1))
                                  : (ctx.input.IsKeyPressed(sf::Keyboard::Key::B) || ctx.input.IsKeyPressed(sf::Keyboard::Key::Num2)));
        const std::string btnLbl = canPick
            ? (isA ? std::string("CHOOSE OPTION A [A]") : std::string("CHOOSE OPTION B [B]"))
            : fmt::format("LOCKED ({})", costWhy);
        if (DrawHearthButton(target, ctx, assets,
                             {{cr.position.x + 16.0f, cr.position.y + cr.size.y - 52.0f}, {cr.size.x - 32.0f, 38.0f}},
                             btnLbl, canPick, canPick && isA) || keyPick) {
            ctx.input.ConsumeKey(isA ? sf::Keyboard::Key::A : sf::Keyboard::Key::B);
            ctx.input.ConsumeKey(isA ? sf::Keyboard::Key::Num1 : sf::Keyboard::Key::Num2);
            ResolveDilemmaChoice(ctx, isA, audio);
        }
    };

    drawChoice(box.position.x + pad, d.choiceALabel, d.choiceASub, true);
    drawChoice(box.position.x + pad + halfW + 16.0f, d.choiceBLabel, d.choiceBSub, false);
}

// ============================================================================
// 5. CHAPTER PROMOTION CELEBRATION & GRAND FINALE PERSONALIZED EPILOGUE!
// ============================================================================
void RenderChapterFinaleModal(sf::RenderTarget& target, GameContext& ctx, const AssetPack& assets,
                              const AudioBank& audio) {
    auto& cs = ctx.campaign.cutscene;
    cs.animTimer += 1.0f / 60.0f;
    const float sw = static_cast<float>(ctx.screenWidth);
    const float sh = static_cast<float>(ctx.screenHeight);
    DrawSunburstRays(target, sw, sh, cs.animTimer);

    const float pw = std::min(sw - 48.0f, cs.isGrandFinale ? 960.0f : 800.0f);
    const float ph = std::min(sh - 48.0f, cs.isGrandFinale ? 610.0f : 430.0f);
    const sf::FloatRect box{{std::round((sw - pw) * 0.5f), std::round((sh - ph) * 0.5f)}, {pw, ph}};
    DrawNineSlice(target, assets.uiPanelFrame, box, 12.0f, 12.0f, 12.0f, 12.0f);

    const float bw = std::max(280.0f, MeasureUiTextW(assets, cs.badge, 16.0f) + 38.0f);
    const sf::FloatRect plate{{box.position.x + (pw - bw) * 0.5f, box.position.y - 14.0f}, {bw, 32.0f}};
    DrawNineSlice(target, assets.uiNameplate, plate, 6.0f, 4.0f, 6.0f, 4.0f);
    DrawUiText(target, assets, cs.badge, plate.position.x + 19.0f, plate.position.y + 7.0f, 15.5f, sf::Color::White);

    const float hw = MeasureUiTextW(assets, cs.headline, 24.0f);
    DrawUiText(target, assets, cs.headline, box.position.x + std::max(20.0f, (pw - hw) * 0.5f),
               box.position.y + 34.0f, 24.0f, TextureStyleSpec::UI_INK);
    DrawWrappedLines(target, assets, cs.subline, box.position.x + 32.0f, box.position.y + 72.0f,
                     pw - 64.0f, 14.5f, 21.0f, 2, TextureStyleSpec::UI_MAHOGANY);

    // Character Reaction Quote Box
    const sf::FloatRect qBox{{box.position.x + 26.0f, box.position.y + 122.0f}, {pw - 52.0f, 124.0f}};
    DrawNineSlice(target, assets.uiDialogue, qBox, 12.0f, 12.0f, 12.0f, 12.0f);
    DrawPortraitBust(target, assets, cs.quotePortraitId, ctx.profile.characterId, cs.quotePortraitExpr,
                     {{qBox.position.x + 16.0f, qBox.position.y + 18.0f}, {88.0f, 88.0f}}, true, ctx.profile.spouseId);
    DrawUiText(target, assets, cs.quoteSpeaker, qBox.position.x + 120.0f, qBox.position.y + 14.0f,
               15.5f, TextureStyleSpec::UI_MAHOGANY);
    DrawWrappedLines(target, assets, fmt::format("\"{}\"", cs.quoteText),
                     qBox.position.x + 120.0f, qBox.position.y + 42.0f,
                     qBox.size.x - 138.0f, 15.5f, 23.0f, 3, TextureStyleSpec::UI_INK);

    if (cs.isGrandFinale) {
        // 4 Personalized Epilogue Cards built from your actual choices & Heart Bonds!
        const int mayaLv = GetNpcHeartLevel(ctx, NpcBondId::MAYA);
        const int bitLv = GetNpcHeartLevel(ctx, NpcBondId::BIT_CAT);
        const bool wentShowcase = (ctx.campaign.epilogueFlagsMask & (1u << 0)) != 0u;
        const bool helpedClinic = (ctx.campaign.epilogueFlagsMask & (1u << 1)) != 0u;
        const bool refusedBribe = (ctx.campaign.epilogueFlagsMask & (1u << 2)) != 0u;

        const std::string spName = GetSpouseDisplayName(ctx.profile);
        struct EpCard { const char* title; std::string body; sf::Color accent; };
        const std::array<EpCard, 4> cards = {{
            {"HOME & FAMILY",
             ctx.campaign.mortgagePaidOff
                 ? (wentShowcase
                    ? fmt::format("Mortgage-free dream home! {}'s keepsakes hang proudly above the hearth.", spName)
                    : fmt::format("Mortgage paid in full - you and {} celebrate a debt-free future together.", spName))
                 : fmt::format("{} Heart Lv{} - thriving together as you save for the final mortgage milestone.", spName, mayaLv),
             {255, 138, 178, 255}},
            {"AI DATACENTER LEGACY",
             fmt::format("{} reached {:.0f} TOK/s peak across {} Gold SLA contracts!",
                         ctx.profile.datacenterName, std::max(ctx.campaign.allTimePeakTokPerSec, ctx.progression.maxThroughputTok),
                         ctx.campaign.goldSlaContracts),
             TextureStyleSpec::SCHEM_TAB_CYAN},
            {"ZERO-DAY VEX & INTEGRITY",
             refusedBribe
                 ? "You refused Vex's bribe, broke OmniCloud's siege, and earned industry-wide respect!"
                 : fmt::format("Repelled {} breaches and out-engineered OmniCloud in the Frontier Launch!",
                               ctx.server.hackerAttacksDefended),
             TextureStyleSpec::SCHEM_AMBER},
            {"MAPLEWOOD NEIGHBORHOOD",
             helpedClinic
                 ? fmt::format("Dr. Vance praised your MRI compute rescue - and Bit (Lv{}) became a viral mascot!", bitLv)
                 : fmt::format("Bit the Server Cat (Lv{}) purrs at 60Hz atop the warmest rack in town!", bitLv),
             TextureStyleSpec::SCHEM_GREEN}
        }};

        const float ew = (pw - 68.0f) * 0.5f;
        const float eh = 118.0f;
        for (int i = 0; i < 4; ++i) {
            const int r = i / 2;
            const int c = i % 2;
            const sf::FloatRect er{{box.position.x + 26.0f + static_cast<float>(c) * (ew + 16.0f),
                                    qBox.position.y + qBox.size.y + 16.0f + static_cast<float>(r) * (eh + 12.0f)},
                                   {ew, eh}};
            DrawNineSlice(target, assets.uiSlotNormal, er, 6.0f, 6.0f, 6.0f, 6.0f);
            DrawUiText(target, assets, cards[static_cast<size_t>(i)].title,
                       er.position.x + 14.0f, er.position.y + 12.0f, 13.5f, cards[static_cast<size_t>(i)].accent);
            DrawWrappedLines(target, assets, cards[static_cast<size_t>(i)].body,
                             er.position.x + 14.0f, er.position.y + 38.0f,
                             er.size.x - 28.0f, 13.0f, 20.0f, 3, kCardTitle);
        }
    }

    const bool hasDraft = CanOpenModDraft(ctx);
    const std::string cta = cs.isGrandFinale
                          ? "ENDLESS PRESTIGE [Space] ->"
                          : (hasDraft ? "DRAFT MOD (1 OF 3) [Space] ->" : "NEXT CHAPTER [Space] ->");
    const sf::FloatRect ctaBtn{{box.position.x + (pw - 336.0f) * 0.5f, box.position.y + ph - 66.0f}, {336.0f, 46.0f}};
    const bool confirmKey = (cs.animTimer >= 0.35f) &&
                            (ctx.input.enterPressed || ctx.input.IsKeyPressed(sf::Keyboard::Key::Space));
    if (DrawHearthButton(target, ctx, assets, ctaBtn, cta, true, true) || confirmKey) {
        ctx.input.ConsumeConfirmKeys();
        cs.active = false;
        audio.PlayFanfare();
        if (!cs.isGrandFinale && hasDraft) {
            OpenModDraftModal(ctx, audio);
        } else {
            ctx.ui.activeModal = ActiveModal::NONE;
        }
    }
}

} // namespace yit
