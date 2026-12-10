/// @file GameUIFont.h
/// @brief 日本語UI用のフォントを読み込み、表示サイズに合う解像度を選ぶ。

#pragma once

struct ImFont;

namespace GameUIFont {
    // 画面を描き始める前に、使用する日本語と表示サイズに合わせてフォントを用意する。
    void Load();

    /// クリア・設定画面で使う。どの解像度でも文字送りと行高は共通。
    ImFont* ForSize(float displayPixels);
} // namespace GameUIFont
