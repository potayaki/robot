#pragma once

struct ImFontGlyphRangesBuilder;

// ユーザーごとの設定。描画・入力側にも、画面に表示する値と同じ値を渡す。
namespace GameSettings {
    void Load();
    void Shutdown();
    void DrawControls();
    void AddSettingsGlyphs(ImFontGlyphRangesBuilder& glyphs);
    void PlayMenuSound();

    /// タイトルの操作項目にカーソルが入ったときに呼ぶ。音量はゲームの効果音設定に従う。
    void PlayTitleHoverSound();

    void PlayShotSound();
    void PlayImpactSound();

    /// 自機の装甲にダメージが通ったときに鳴らす短い打撃音。
    void PlayPlayerHitSound();
    void PlayDefeatSound();
    void PlayExperienceSound();
    void PlayExplosionSound();
    void PlayBossWarningSound();
    void PlayBossAttackSound();

    /// 最後のボスの消滅後、勝利表示に合わせて鳴らす短い完了音。
    void PlayStageVictorySound();
    void PlayStartSound();
    void PlayStartShotSound();

    // ここからは描画とウィンドウ側が、設定画面で選ばれた値を取得するときの窓口。
    bool VSync();
    bool Msaa4x();
    int FrameLimit();
    bool Fullscreen();
    void SetFullscreen(bool enabled);
} // namespace GameSettings
