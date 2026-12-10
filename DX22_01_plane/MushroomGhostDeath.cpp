/// @file MushroomGhostDeath.cpp
/// @brief 茎から横倒しになるキノコと、裾からほどけて昇るGhostの撃破姿勢。

#include "MushroomGhostDeath.h"
#include "EnemyDeath.h"
#include "ForestTerrain.h"
#include "Game.h"
#include "GhostModel.h"
#include "Ground.h"
#include "MushroomModel.h"
#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
    /// 茎が傾き、傘の外縁が最初に地面を打つまでの秒数。
    constexpr float CapLanding = 0.40f;

    /// 着地後に一度揺れて静止し、地面に消えるまでを含めた秒数。
    constexpr float MushroomDuration = 0.94f;

    /// 裾から顔の順に姿を失い、最後の残光が消えるまでの秒数。
    constexpr float GhostDuration = 0.92f;

    float Smooth(float a, float b, float t) {
        t = std::clamp((t - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    class FallenMushroom final : public EnemyDeath {
        /// 撃破された個体のモデル。メッシュと材質のGPU資源は群れと共有する。
        std::unique_ptr<MushroomModel> m_model;

        /// 生前の種別による色味。
        Color m_tint;

        /// 跳ねた頂点でも初期位置を保つ、地面からのワールドY変位。
        float m_initialLift = 0;

        /// 群れが同じ向きに倒れないように選んだローカル横方向の符号。
        float m_side = 1;

        /// 自爆予告中の赤は撃破直後だけ引き継ぐ。
        bool m_warningRed = false;

    public:
        void Start(std::unique_ptr<MushroomModel> model, Vector3 feet, float yaw, float scale, Color tint,
                   bool red) {
            m_model = std::move(model);
            m_position = feet;
            m_rotation.y = yaw;
            SetScale(scale);
            m_tint = tint;
            m_warningRed = red;
            m_side = std::sin(feet.x * 0.41f + feet.z * 0.23f) < 0 ? -1.0f : 1.0f;
            const Matrix upright = Matrix::CreateScale(scale) *
                                   Matrix::CreateRotationY(yaw + DirectX::XM_PI) *
                                   Matrix::CreateTranslation(feet);
            m_initialLift =
                feet.y - m_model->ContactHeight(upright, Ground::Current(), ForestLayout::GroundY);
            StartTimer(MushroomDuration);
        }

        void Draw(Camera* camera) override {
            const float fall = std::clamp(m_elapsed / CapLanding, 0.0f, 1.0f);

            // 重い傘は後半ほど速く落ちる。接地後は反動で少しだけ逆に揺れて止まる。
            const float rebound = (std::max)(0.0f, m_elapsed - CapLanding);
            const float rock = 0.30f * std::sin(rebound * 28) * std::exp(-rebound * 14);
            const float tilt = m_side * (1.73f * fall * (0.24f + 0.76f * fall) - rock);
            const float vanish = Smooth(0.68f, MushroomDuration, m_elapsed);
            const float size = 1.0f - 0.98f * vanish;
            const float thump = std::sin(DirectX::XM_PI * std::clamp(rebound / 0.14f, 0.0f, 1.0f));
            const Matrix heading = Matrix::CreateRotationY(m_rotation.y + DirectX::XM_PI);

            // 傘の着地点へ縮むので、最後に根元へ引き戻されたように見えない。
            const Vector3 drift =
                Vector3::TransformNormal(Vector3(-m_side * 16 * vanish * m_scale.x, 0, 0), heading);
            Matrix pose = Matrix::CreateScale(m_scale.x * size) * Matrix::CreateRotationZ(tilt) * heading *
                          Matrix::CreateScale(1.0f, 1.0f - 0.13f * thump, 1.0f) *
                          Matrix::CreateTranslation(m_position + drift);
            pose._42 = m_model->ContactHeight(pose, Ground::Current(), ForestLayout::GroundY) +
                       m_initialLift * (1.0f - fall * fall) - 1.5f * m_scale.x * vanish;
            m_model->DrawPose(camera, pose, m_warningRed && m_elapsed < 0.05f, m_tint);
        }
    };

    class DissolvingGhost final : public EnemyDeath {
        /// メッシュと描画バッファのみを生存中のGhostと共有する。
        std::shared_ptr<GhostModel> m_model;

        /// 撃破時の種別による色味。
        Color m_tint;

    public:
        void Start(std::shared_ptr<GhostModel> model, Vector3 center, float yaw, float scale, Color tint) {
            m_model = std::move(model);
            m_position = center;
            m_rotation.y = yaw;
            SetScale(scale);
            m_tint = tint;
            StartTimer(GhostDuration);
        }

        void Draw(Camera* camera) override {
            // 消滅の進み具合を0～1にして、上へ浮く距離とモデルがほどける見え方を同じ時刻に合わせる。
            const float t = std::clamp(m_elapsed / GhostDuration, 0.0f, 1.0f);
            const float rise = 24.0f * m_scale.x * Smooth(0, 1, t);
            m_model->DrawUnravel(camera, m_position + Vector3(0, rise, 0), m_rotation.y, m_scale.x, m_tint,
                                 t);
        }
    };
} // namespace

EnemyDeath* MushroomGhostDeath::SpawnMushroom(std::unique_ptr<MushroomModel> model, const Vector3& feet,
                                              float yaw, float scale, const Color& tint, bool warningRed) {
    if (!model) {
        return nullptr;
    }
    auto effect = Game::GetInstance()->AddObject<FallenMushroom>();
    effect->Start(std::move(model), feet, yaw, scale, tint, warningRed);
    return effect;
}

EnemyDeath* MushroomGhostDeath::SpawnGhost(std::shared_ptr<GhostModel> model, const Vector3& center,
                                           float yaw, float scale, const Color& tint) {
    if (!model) {
        return nullptr;
    }
    auto effect = Game::GetInstance()->AddObject<DissolvingGhost>();
    effect->Start(std::move(model), center, yaw, scale, tint);
    return effect;
}
