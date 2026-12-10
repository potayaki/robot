/// @file SceneBezierCurve.h
/// @brief 以前のベジェ曲線表示の試作用コード。現在のゲームでは使用しない。

#ifndef __SCENE_BEZIER_CURVE_H__
#define __SCENE_BEZIER_CURVE_H__

#include "SceneBase.hpp"
#include "DirectXTex/SimpleMath.h"
#include "ball.h"
#include <vector>

class SceneBezierCurve : public SceneBase {
public:
    /// 四つの制御点を置き、それぞれの位置を示す球を用意する。
    void Init();
    /// この試作では終了時に個別に解放するものはない。
    void Uninit();

    /// 曲線上の進行率を進め、軌跡として描く線分を追加する。
    void Update(float tick);
    /// 制御点を結ぶ折れ線と、制御点の位置を示す球を描く。
    void Draw();

private:
    /// 曲線表示の確認用に保持する経過秒数。
    float m_time = 0.0f;
    /// 曲線上を移動する再生速度の倍率。
    float m_speed = 1.0f;
    /// ベジェ曲線上の進行率（0～1）。
    float m_progress = 0.0f;

    /// 先頭と末尾が曲線の両端。間の二点を動かすと曲がり方が変わる。
    std::vector<DirectX::XMFLOAT3> m_positions;
    /// ベジェ曲線の制御点を表示する球の一覧。
    std::vector<Ball> m_ball;

    // t は曲線上の進行率。0 が最初の点、1 が最後の点に対応する。
    DirectX::XMFLOAT3 GetBezierCurvePosition(float t);
    void Beem(float t, DirectX::XMFLOAT3 end, int loop);
};

#endif // __SCENE_BEZIER_CURVE_H__
