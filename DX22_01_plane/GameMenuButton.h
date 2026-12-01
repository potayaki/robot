#pragma once
#include "imgui.h"

namespace GameMenuButton {
    /// ゲーム画面共通の操作ボタン。primary は開始・再挑戦・現在のタブを示す金色の縁。
    bool Draw(const char* label, const ImVec2& size = ImVec2(0, 0), bool primary = false);
}
