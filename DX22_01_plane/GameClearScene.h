/// @file GameClearScene.h
/// @brief 最後のボスを倒した後、蜘蛛ロボットが勝利を祝う画面。

#pragma once

#include "ClearReport.h"
#include "Scene.h"
#include "MeshRenderer.h"
#include "PlayerRobotModel.h"
#include "TitleFigureShadows.h"

struct ImFontGlyphRangesBuilder;

class GameClearScene : public Scene {
    /// クリア時点で確定した武器とスキルの戦績。
    ClearReport m_report;

    /// プレイヤー機の骨格と6本脚の足運びを、そのまま勝利のジャンプに使う。
    PlayerRobotModel m_robot;

    /// 展示台の天板がジャンプの着地点になる。
    MeshRenderer m_plinth;
    Shader m_plinthFinish;
    TitleFigureShadows m_shadows;

    /// ダンスの進行は戦績の値から独立しており、クリア画面にいる間だけ更新する。
    /// 左右に1回ずつ跳ぶまでを1周期とする時計（秒）。
    float m_danceSeconds = 0.0f;

    /// 戦闘から押し続けていた射撃・決定の入力を、戻るボタンに持ち越さない。
    bool m_waitForRelease = true;

public:
    explicit GameClearScene(const ClearReport& report);
    static void AddGlyphs(ImFontGlyphRangesBuilder& glyphs);

    std::optional<DirectX::SimpleMath::Color> GetBackgroundColor() const override {
        return DirectX::SimpleMath::Color(0.052f, 0.102f, 0.112f, 1.0f);
    }

    void Update() override;
    void Draw(Camera*) override;
    void DrawUI() override;
};
