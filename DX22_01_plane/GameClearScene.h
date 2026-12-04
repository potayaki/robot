/// @file GameClearScene.h
/// @brief 最後のボスを倒した後、蜘蛛ロボットが勝利を祝う画面。
#pragma once

#include "Scene.h"
#include "MeshRenderer.h"
#include "PlayerRobotModel.h"
#include "TitleFigureShadows.h"

class GameClearScene : public Scene {
    /// プレイヤー機の骨格と6本脚の足運びを、そのまま勝利のジャンプに使う。
    PlayerRobotModel m_robot;
    /// 展示台の天板がジャンプの着地点になる。
    MeshRenderer m_plinth;
    Shader m_plinthFinish;
    TitleFigureShadows m_shadows;
    /// 左右に1回ずつ跳ぶまでを1周期とする時計（秒）。
    float m_danceSeconds = 0.0f;

public:
    GameClearScene();

    std::optional<DirectX::SimpleMath::Color> GetBackgroundColor() const override {
        return DirectX::SimpleMath::Color(0.052f, 0.102f, 0.112f, 1.0f);
    }

    void Update() override;
    void Draw(Camera*) override;
    void DrawUI() override;
};
