/// @file FinalVictoryOverlay.cpp
/// @brief 暗緑色のプレートに作戦成功を表示し、クリア画面の背景色へフェードする。

#include "FinalVictoryOverlay.h"
#include "FinalVictorySequence.h"
#include "GameUIFont.h"
#include "imgui.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {
    constexpr auto Title = u8"作戦成功";
    constexpr auto Detail = u8"ゴーストロード撃破　／　全エリア制圧";

    const char* Text(const char8_t* value) {
        return reinterpret_cast<const char*>(value);
    }

    float Ease(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    ImU32 Color(int r, int g, int b, float opacity) {
        return IM_COL32(r, g, b, static_cast<int>(std::round(255.0f * opacity)));
    }

    void CenterText(ImDrawList& draw, const char* text, float size, ImVec2 topCenter, ImU32 color) {
        auto* font = GameUIFont::ForSize(size);
        const float width = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
        draw.AddText(font, size, {std::round(topCenter.x - width * 0.5f), std::round(topCenter.y)}, color,
                     text);
    }
} // namespace

void AddFinalVictoryGlyphs(ImFontGlyphRangesBuilder& glyphs) {
    glyphs.AddText(Text(Title));
    glyphs.AddText(Text(Detail));
}

void DrawFinalVictoryOverlay(float elapsedSeconds) {
    const ImGuiViewport& viewport = *ImGui::GetMainViewport();
    const ImVec2 screen = viewport.Size;
    if (screen.x <= 0 || screen.y <= 0) {
        return;
    }
    auto& draw = *ImGui::GetForegroundDrawList();
    const float enter = Ease(elapsedSeconds / 0.20f);
    const float remaining = FinalVictorySequence::BannerSeconds - elapsedSeconds;

    // 開始時は戦場を見せ、最後の0.45秒でクリア画面と同じ深緑へ移る。
    const float fade = 1.0f - Ease(remaining / 0.45f);
    const float dim = enter * (0.22f + 0.78f * fade);
    draw.AddRectFilled(viewport.Pos, {viewport.Pos.x + screen.x, viewport.Pos.y + screen.y},
                       Color(13, 26, 29, dim));
    const float ink = enter * Ease(remaining / 0.18f);
    if (ink <= 0.0f) {
        return;
    }

    // 自機を隠さない高さに置く。狭い窓でも帯と日本語の両方が画面内に収まる。
    // 画面に収まる倍率を決めてから、文字とプレートの頂点を同じ基準で配置する。
    const float scale =
        (std::min)({1.55f, screen.x / 520.0f, screen.y / 280.0f, (std::max)(0.80f, screen.y / 590.0f)});
    const float x = std::round(viewport.Pos.x + screen.x * 0.5f);
    const float y = std::round(viewport.Pos.y + screen.y * 0.37f + (1.0f - enter) * 9.0f * scale);
    const auto point = [&](float dx, float dy) { return ImVec2(x + dx * scale, y + dy * scale); };
    constexpr float HalfWidth = 234.0f;
    constexpr float HalfHeight = 66.0f;
    constexpr float Cut = 17.0f;
    const ImVec2 plate[] = {point(-HalfWidth + Cut, -HalfHeight), point(HalfWidth, -HalfHeight),
                            point(HalfWidth, HalfHeight - Cut),   point(HalfWidth - Cut, HalfHeight),
                            point(-HalfWidth, HalfHeight),        point(-HalfWidth, -HalfHeight + Cut)};
    draw.AddConvexPolyFilled(plate, IM_ARRAYSIZE(plate), Color(14, 30, 34, ink * 0.95f));
    const float stroke = (std::max)(1.0f, scale);
    draw.AddPolyline(plate, IM_ARRAYSIZE(plate), Color(122, 157, 153, ink * 0.8f), ImDrawFlags_Closed,
                     stroke);
    const ImU32 gold = Color(245, 192, 107, ink);
    draw.AddLine(plate[5], plate[0], gold, 2.0f * stroke);
    draw.AddLine(plate[0], point(-HalfWidth + Cut + 48, -HalfHeight), gold, 2.0f * stroke);
    draw.AddLine(plate[2], plate[3], gold, 2.0f * stroke);
    draw.AddLine(plate[3], point(HalfWidth - Cut - 48, HalfHeight), gold, 2.0f * stroke);

    const ImU32 teal = Color(143, 217, 201, ink);
    draw.AddLine(point(-112, -39), point(-76, -39), teal, stroke);
    draw.AddLine(point(76, -39), point(112, -39), teal, stroke);
    CenterText(draw, "MISSION COMPLETE", 12.0f * scale, point(0, -46), teal);
    CenterText(draw, Text(Title), 44.0f * scale, point(0, -32), Color(255, 223, 157, ink));
    CenterText(draw, Text(Detail), 18.0f * scale, point(0, 28), Color(232, 239, 232, ink));
}
