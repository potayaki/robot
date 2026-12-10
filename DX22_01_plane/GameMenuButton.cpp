/// @file GameMenuButton.cpp
/// @brief 装甲板の輪郭とセンサーで、操作できる項目と現在の選択を示す。

#include "GameMenuButton.h"
#include "imgui_internal.h"
#include <algorithm>

namespace GameMenuButton {
    bool Draw(const char* label, const ImVec2& requestedSize, bool primary) {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (window->SkipItems) {
            return false;
        }
        const ImVec2 padding = ImGui::GetStyle().FramePadding;
        const ImVec2 labelSize = ImGui::CalcTextSize(label, nullptr, true);
        const ImVec2 size = ImGui::CalcItemSize(requestedSize, labelSize.x + 2 * padding.x,
                                                labelSize.y + 2 * padding.y);
        const ImVec2 p = window->DC.CursorPos;
        const ImRect bounds(p, {p.x + size.x, p.y + size.y});
        const ImGuiID id = window->GetID(label);

        // 通常ボタンと同じ登録と入力判定を使い、無効化・キーボード決定・クリックの取り消しを引き継ぐ。
        ImGui::ItemSize(size, padding.y);
        if (!ImGui::ItemAdd(bounds, id)) {
            return false;
        }
        bool hovered, held;
        const bool pressed = ImGui::ButtonBehavior(bounds, id, &hovered, &held);
        const bool enabled = !(ImGui::GetItemFlags() & ImGuiItemFlags_Disabled);
        const bool lit = enabled && hovered; // ButtonBehavior はキーボードで選んだ項目も hovered にする。
        const bool down = lit && held;

        // 左上と右下を同じ角度で切る。小さいタブ・矢印でも切り欠きが枠を越えないようにする。
        const float cut = (std::min)({size.y * 0.24f, size.x * 0.16f, 15.0f});
        const float left = bounds.Min.x + 0.5f, top = bounds.Min.y + 0.5f;
        const float right = bounds.Max.x - 0.5f, bottom = bounds.Max.y - 0.5f;
        const ImVec2 outline[] = {{left + cut, top}, {right, top}, {right, bottom - cut},
                                  {right - cut, bottom}, {left, bottom}, {left, top + cut}};
        ImDrawList* draw = window->DrawList;
        ImU32 face = primary ? IM_COL32(56, 51, 45, 255) : IM_COL32(35, 42, 47, 255);
        ImU32 rim = primary ? IM_COL32(196, 156, 94, 255) : IM_COL32(98, 107, 110, 255);

        // 同じボタンでも、カーソルを合わせた状態と押し込んだ状態で装甲板の明るさを変える。
        if (lit) {
            face = down ? IM_COL32(42, 35, 34, 255) : IM_COL32(64, 57, 51, 255);
            rim = IM_COL32(255, 207, 131, 255);
        }
        draw->AddConvexPolyFilled(outline, IM_ARRAYSIZE(outline), ImGui::GetColorU32(face));
        draw->AddPolyline(outline, IM_ARRAYSIZE(outline), ImGui::GetColorU32(rim), ImDrawFlags_Closed, 1.0f);

        const float unit = (std::min)(size.y, ImGui::GetFontSize() * 2.0f);
        const bool longPlate = size.x >= 4.0f * unit && size.x - labelSize.x >= 1.8f * unit;
        ImVec2 textMin = bounds.Min, textMax = bounds.Max;
        if (longPlate) {
            const float centerY = (top + bottom) * 0.5f;
            const ImVec2 sensor(left + unit * 0.47f, centerY);
            const float radius = unit * 0.122f;
            const ImU32 lens = lit ? IM_COL32(255, 77, 64, 255) : IM_COL32(47, 42, 44, 255);
            draw->AddCircleFilled(sensor, radius + 1.5f, ImGui::GetColorU32(rim), 16);
            draw->AddCircleFilled(sensor, radius, ImGui::GetColorU32(lens), 16);
            if (lit) {
                draw->AddCircleFilled({sensor.x - radius * 0.23f, sensor.y - radius * 0.26f}, radius * 0.38f,
                                      ImGui::GetColorU32(IM_COL32(255, 224, 185, 255)), 12);
            }
            draw->AddLine({left + unit * 0.93f, top + 3}, {left + unit * 0.70f, bottom - 3},
                          ImGui::GetColorU32(rim));
            // 右端の短い金属の見切り線は、ロゴの斜めの払いと同じ向きに揃える。
            draw->AddLine({right - cut - 4, bottom - 4}, {right - 4, bottom - cut - 4},
                          ImGui::GetColorU32(rim), 1.0f);
            textMin.x += unit * 1.14f;
            textMax.x -= unit * 0.65f;
        } else if (lit) {
            // 短いボタンは文字幅を優先し、左端の赤いラインでフォーカスを示す。
            draw->AddLine({left + 2, top + cut}, {left + 2, bottom - 2},
                          ImGui::GetColorU32(IM_COL32(255, 80, 65, 255)), 2.0f);
        }
        if (down) {
            textMin.y += 2.0f;
        }
        ImGui::PushStyleColor(ImGuiCol_Text, primary || lit ? IM_COL32(255, 235, 202, 255)
                                                            : IM_COL32(225, 230, 228, 255));
        ImGui::RenderTextClipped(textMin, textMax, label, nullptr, &labelSize,
                                 {longPlate ? 0.0f : 0.5f, 0.5f}, &bounds);
        ImGui::PopStyleColor();
        ImGuiContext& g = *ImGui::GetCurrentContext();
        IMGUI_TEST_ENGINE_ITEM_INFO(id, label, g.LastItemData.StatusFlags);
        return pressed;
    }
}
