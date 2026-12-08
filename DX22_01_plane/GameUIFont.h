/// @file GameUIFont.h
/// @brief 日本語UI用のフォントを読み込み、表示サイズに合う解像度を選ぶ。
#pragma once

struct ImFont;

namespace GameUIFont {
    void Load();
    /// クリア・設定画面で使う。どの解像度でも文字送りと行高は共通。
    ImFont* ForSize(float displayPixels);
} // namespace GameUIFont
