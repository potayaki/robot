/// @file SlimeFlyDeath.cpp
/// @brief 地面に広がるスライムと、片翼を落として着地するドローンの撃破演出。

#include "SlimeFlyDeath.h"
#include "EnemyDeath.h"
#include "ForestLayout.h"
#include "Game.h"
#include "Ground.h"
#include "TestCube.h"
#include "TestModel.h"
#include <algorithm>
#include <cmath>
#include <limits>

using namespace DirectX::SimpleMath;

namespace {
    float Smooth(float start, float end, float time) {
        const float t = std::clamp((time - start) / (end - start), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    float HitFlash(float initial, float seconds) {
        return initial * (1.0f - Smooth(0, 0.075f, seconds));
    }

    class SlimeDeath final : public EnemyDeath {
        std::unique_ptr<TestModel> m_model;
        /// 素材の軸補正と、撃破時のつぶれ・体格倍率を含む。
        Matrix m_world;
        Vector3 m_feet;
        Color m_tint;
        float m_flash = 0;
        static constexpr float Duration = 0.66f;

    public:
        void Start(std::unique_ptr<TestModel> model, const Matrix& world, const Vector3& feet,
                   const Color& tint, float flash) {
            m_model = std::move(model);
            m_world = world;
            m_feet = feet;
            m_tint = tint;
            m_flash = flash;
            StartTimer(Duration);
        }

        void Draw(Camera* camera) override {
            // ぺしゃりとつぶれ、一回だけ戻ってから、薄い水たまりの輪郭が足元へ縮む。
            Vector3 scale = Vector3::Lerp(Vector3::One, {1.38f, 0.30f, 1.38f}, Smooth(0, 0.105f, m_elapsed));
            scale = Vector3::Lerp(scale, {0.93f, 0.82f, 0.93f}, Smooth(0.105f, 0.21f, m_elapsed));
            scale = Vector3::Lerp(scale, {1.49f, 0.10f, 1.49f}, Smooth(0.21f, 0.39f, m_elapsed));
            scale *= 1.0f - Smooth(0.46f, Duration, m_elapsed);
            const Matrix collapse = Matrix::CreateTranslation(-m_feet) * Matrix::CreateScale(scale) *
                                    Matrix::CreateTranslation(m_feet);
            m_model->DrawWorld(camera, m_world * collapse, m_tint, HitFlash(m_flash, m_elapsed));
        }
    };

    class FlyDeath final : public EnemyDeath {
    public:
        std::unique_ptr<TestModel> m_model;
        Matrix m_world;
        Color m_tint;
        SlimeFlyDeath::DroneParts m_parts;
        SlimeFlyDeath::PartWorlds m_partWorlds;
        std::shared_ptr<EnemyTint> m_partTint;

    private:
        /// 傾ける前の胴体のワールド中心と、機首の単位方向。
        Vector3 m_center, m_forward;
        /// 接地点に残る翼先か機体底のワールド座標。
        Vector3 m_contact;
        /// 着地までに機体中心が移動するワールド距離。
        Vector3 m_travel;
        float m_fallTime = 0, m_radius = 0, m_flash = 0;
        static constexpr float Bank = DirectX::XMConvertToRadians(58.0f);
        static constexpr float SettleTime = 0.17f;
        static constexpr float RestTime = 0.14f;
        static constexpr float ShrinkTime = 0.20f;

        Matrix BankAroundCenter(float angle) const {
            return Matrix::CreateTranslation(-m_center) * Matrix::CreateFromAxisAngle(m_forward, angle) *
                   Matrix::CreateTranslation(m_center);
        }

    public:
        void Start(const Vector3& center, float yaw, float radius, float flash) {
            m_center = center;
            m_forward = {std::sin(yaw), 0, std::cos(yaw)};
            m_radius = radius;
            m_flash = flash;
            m_travel = m_forward * (radius * 0.52f);
            const Matrix landed = BankAroundCenter(Bank) * Matrix::CreateTranslation(m_travel);
            const Ground* ground = Ground::Current();
            float lift = std::numeric_limits<float>::lowest();
            // 最初に接地する翼先・腹部を斜面やクレーター上でも地表に固定する。
            auto testContact = [&](const Vector3& point) {
                const float groundY = ground ? ground->HeightAt(point.x, point.z) : ForestLayout::GroundY;
                if (groundY - point.y > lift) {
                    lift = groundY - point.y;
                    m_contact = {point.x, groundY, point.z};
                }
            };
            if (m_model) {
                // Drone.fbxを58度バンクさせ、平地と前後左右の勾配±0.6で接地する実頂点を測定。
                const Vector3 supports[] = {{-60.954f, 0.130f, -121.191f},  {0, -60.627f, -34.745f},
                                            {-53.416f, -9.777f, -119.724f}, {-69.687f, 26.381f, -108.081f},
                                            {-66.351f, 13.925f, -119.091f}, {-47.678f, -13.890f, -116.996f},
                                            {-60.455f, 0.275f, -118.934f},  {-66.850f, 13.066f, -114.652f},
                                            {-68.413f, 29.177f, -113.593f}};
                const Matrix modelLanding = m_world * landed;
                for (const auto& point : supports) {
                    testContact(Vector3::Transform(point, modelLanding));
                }
            } else {
                // 簡易モデルは機体・回転翼すべての実頂点で同じ接地位置を求める。
                for (size_t i = 0; i < m_parts.size(); ++i) {
                    if (!m_parts[i]) {
                        continue;
                    }
                    const Matrix partLanding = m_partWorlds[i] * landed;
                    for (float x : {-10.0f, 10.0f}) {
                        for (float y : {-10.0f, 10.0f}) {
                            for (float z : {-10.0f, 10.0f}) {
                                testContact(Vector3::Transform(Vector3(x, y, z), partLanding));
                            }
                        }
                    }
                }
            }

            // 接地点までの落差から落下時間を決める。着地後に揺れ、静止し、縮む時間も寿命に含める。
            m_travel.y = lift;
            constexpr float gravity = 330.0f;
            m_fallTime = std::clamp(std::sqrt((std::max)(0.0f, -2.0f * lift / gravity)), 0.23f, 0.95f);
            StartTimer(m_fallTime + SettleTime + RestTime + ShrinkTime);
        }

        void Draw(Camera* camera) override {
            const float fall = (std::min)(1.0f, m_elapsed / m_fallTime);
            Vector3 displacement = m_travel * fall;
            displacement.y *= fall; // 揚力が切れた後、地表まで加速する。

            // ここからは着地を時刻ゼロとし、地面に当たった後の跳ね返りを計算する。
            const float afterImpact = m_elapsed - m_fallTime;
            const float settle = std::clamp(afterImpact / SettleTime, 0.0f, 1.0f);
            const float bounce = 4.0f * settle * (1.0f - settle);
            displacement.y += m_radius * 0.10f * bounce;
            const float bank = Bank * Smooth(0, 1, fall) - 0.13f * bounce;
            const float size =
                1.0f - Smooth(SettleTime + RestTime, SettleTime + RestTime + ShrinkTime, afterImpact);
            const Matrix crash = BankAroundCenter(bank) * Matrix::CreateTranslation(displacement) *
                                 Matrix::CreateTranslation(-m_contact) * Matrix::CreateScale(size) *
                                 Matrix::CreateTranslation(m_contact);
            const float flash = HitFlash(m_flash, m_elapsed);
            if (m_model) {
                m_model->DrawWorld(camera, m_world * crash, m_tint, flash);
            } else {
                for (size_t i = 0; i < m_parts.size(); ++i) {
                    if (m_parts[i]) {
                        m_parts[i]->DrawWorld(camera, m_partWorlds[i] * crash, m_partTint, flash);
                    }
                }
            }
        }
    };
} // namespace

EnemyDeath* SlimeFlyDeath::StartSlime(std::unique_ptr<TestModel> model, const Matrix& world,
                                      const Vector3& feet, const Color& tint, float flash) {
    if (!model) {
        return nullptr;
    }
    auto* death = Game::GetInstance()->AddObject<SlimeDeath>();
    death->Start(std::move(model), world, feet, tint, flash);
    return death;
}

EnemyDeath* SlimeFlyDeath::StartFly(std::unique_ptr<TestModel> model, const Matrix& world,
                                    const Vector3& center, float yaw, float radius, const Color& tint,
                                    float flash) {
    if (!model) {
        return nullptr;
    }
    auto* death = Game::GetInstance()->AddObject<FlyDeath>();
    death->m_model = std::move(model);
    death->m_world = world;
    death->m_tint = tint;
    death->Start(center, yaw, radius, flash);
    return death;
}

EnemyDeath* SlimeFlyDeath::StartFly(DroneParts parts, const PartWorlds& worlds,
                                    std::shared_ptr<EnemyTint> tint, const Vector3& center, float yaw,
                                    float radius, float flash) {
    if (std::none_of(parts.begin(), parts.end(), [](const auto& part) { return part != nullptr; })) {
        return nullptr;
    }
    auto* death = Game::GetInstance()->AddObject<FlyDeath>();
    death->m_parts = std::move(parts);
    death->m_partWorlds = worlds;
    death->m_partTint = std::move(tint);
    death->Start(center, yaw, radius, flash);
    return death;
}
