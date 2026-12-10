/// @file FinalVictoryOverlay.h
/// @brief 最終ボス撃破後、戦場の上に作戦成功を表示する。

#pragma once

struct ImFontGlyphRangesBuilder;

/// 勝利表示で拡大する日本語を、高密度フォントの文字範囲に加える。
void AddFinalVictoryGlyphs(ImFontGlyphRangesBuilder& glyphs);

/// フォントの準備は初期化時に済ませ、この描画関数だけを勝利表示中の各フレームで呼ぶ。
/// 撃破演出が終わってからの実時間（秒）で表示する。入力やフォーカスは変更しない。
void DrawFinalVictoryOverlay(float elapsedSeconds);
