/// @file GameUIFont.cpp
/// @brief UIのレイアウトに使うサイズを保ちながら、拡大する文字を高密度で焼く。
#include "GameUIFont.h"
#include "GameClearScene.h"
#include "GameRules.h"
#include "GameSettings.h"
#include "imgui.h"
#include <Windows.h>
#include <filesystem>

namespace {
    constexpr float BaseSize = 18.0f;
    ImFont* doubleDensity = nullptr;
    ImFont* quadDensity = nullptr;
} // namespace

void GameUIFont::Load() {
    doubleDensity = quadDensity = nullptr;
    char windowsDirectory[MAX_PATH]{};
    GetWindowsDirectoryA(windowsDirectory, MAX_PATH);
    const std::string path = std::string(windowsDirectory) + "/Fonts/meiryo.ttc";
    if (!std::filesystem::exists(path)) {
        return;
    }

    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    // ImGuiは初回描画時にアトラスを構築するため、文字範囲の配列は保持する。
    static ImVector<ImWchar> screenRanges, gameRanges;
    screenRanges.clear();
    gameRanges.clear();
    ImFontGlyphRangesBuilder screen;
    screen.AddRanges(atlas.GetGlyphRangesDefault());
    GameClearScene::AddGlyphs(screen);
    GameSettings::AddSettingsGlyphs(screen);
    for (int i = 0; i < static_cast<int>(RunWeapon::Count); ++i) {
        screen.AddText(reinterpret_cast<const char*>(RunWeaponName(static_cast<RunWeapon>(i))));
    }
    for (int i = 0; i < static_cast<int>(UpgradeId::Count); ++i) {
        screen.AddText(reinterpret_cast<const char*>(GetUpgradeDefinition(static_cast<UpgradeId>(i)).name));
    }
    screen.BuildRanges(&screenRanges);

    ImFontGlyphRangesBuilder game;
    game.AddRanges(atlas.GetGlyphRangesJapanese());
    game.AddRanges(screenRanges.Data);
    GameRules::AddGlyphs(game);
    for (int i = 0; i < static_cast<int>(UpgradeId::Count); ++i) {
        const auto id = static_cast<UpgradeId>(i);
        const auto& definition = GetUpgradeDefinition(id);
        game.AddText(reinterpret_cast<const char*>(definition.description));
        game.AddText(GetUpgradeEffectText(id, definition.maxRank).c_str());
    }
    game.BuildRanges(&gameRanges);
    atlas.AddFontFromFileTTF(path.c_str(), BaseSize, nullptr, gameRanges.Data);

    // 高密度のグリフはこの2画面で使う文字だけに絞る。サイズとベースラインは通常版と同じ。
    ImFontConfig config;
    config.OversampleH = 1;
    config.RasterizerDensity = 2.0f;
    doubleDensity = atlas.AddFontFromFileTTF(path.c_str(), BaseSize, &config, screenRanges.Data);
    config.RasterizerDensity = 4.0f;
    quadDensity = atlas.AddFontFromFileTTF(path.c_str(), BaseSize, &config, screenRanges.Data);
}

ImFont* GameUIFont::ForSize(float displayPixels) {
    // わずかな拡大なら等倍に近い方を使い、小さい文字の線が縮小で細くなるのを抑える。
    constexpr float scaleTolerance = 1.05f;
    if (quadDensity && displayPixels > 2.0f * BaseSize * scaleTolerance) {
        return quadDensity;
    }
    if (doubleDensity && displayPixels > BaseSize * scaleTolerance) {
        return doubleDensity;
    }
    return ImGui::GetIO().Fonts->Fonts[0];
}
