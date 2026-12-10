/// @file BoarModel.h
/// @brief Boarのモデル、テクスチャ、突進予測線の描画。

#pragma once

#include "BoarAnimationRig.h"
#include "Camera.h"
#include <memory>

class GroundProjection;

// モデル・画像・シェーダーは全Boarで共有し、アニメーションの姿勢だけ個別に持つ。
class BoarModel {
public:
    /// 骨格を読み込み、ほかのイノシシと共有できるメッシュ・画像・シェーダーを取得する。
    bool Init();

    bool IsReady() const {
        return static_cast<bool>(m_resources);
    }

    /// この個体の動作と進行度を骨格に反映する。
    void Update(BoarMotion motion, float deltaSeconds, float progress = 0.0f);

    /// 足元の位置と向きを基準に、現在の骨の姿勢でイノシシを描く。
    void Draw(Camera* camera, const DirectX::SimpleMath::Vector3& feet, float yaw, float scale,
              const DirectX::SimpleMath::Color& tint = DirectX::SimpleMath::Color(1, 1, 1, 0),
              float hitFlash = 0.0f);

    // 予告開始時の始点と終点を渡す。地表の高さに沿った帯が、突進前に進路を示す。
    void DrawTelegraph(Camera* camera, DirectX::SimpleMath::Vector3 start, DirectX::SimpleMath::Vector3 end,
                       const GroundProjection& ground, float halfWidth, float progress);

private:
    struct Resources;
    /// 同じ種類の敵で共有する描画資源。
    std::shared_ptr<Resources> m_resources;
    /// モデルの骨格とアニメーションの再生状態。
    BoarAnimationRig m_rig;
    /// 現在再生している動作の種類。
    BoarMotion m_motion = BoarMotion::Idle;
};
