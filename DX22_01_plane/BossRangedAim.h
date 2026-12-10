/// @file BossRangedAim.h
/// @brief 自機の地上での移動を読み、予告開始時に胞子と霊弾の狙いを決める。
#pragma once
#include <SimpleMath.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace BossRangedAim {
    using DirectX::SimpleMath::Vector3;

    /// 地面を歩く速度も含めて観測する。発動後の攻撃を追尾させる用途には使わない。
    class PlayerMotion {
        /// 前回の戦闘更新で見た自機の中心（ワールド座標）。
        Vector3 m_previous{};
        /// 小さな進路変更をならした水平速度（ワールド単位/秒）。
        Vector3 m_velocity{};
        /// 初回やワープ直後の位置を速度と取り違えないためのフラグ。
        bool m_sampled = false;

    public:
        void Observe(Vector3 center, float seconds) {
            Vector3 step = center - m_previous;
            m_previous = center;

            // ジャンプの上下動は予測から外し、地面に沿ってどちらへ進んでいるかを測る。
            step.y = 0;
            constexpr float maxWalkSpeed = 110.0f;
            if (!m_sampled || seconds <= 0.000001f || seconds > 0.25f ||
                step.Length() > maxWalkSpeed * seconds + 0.01f) {
                m_sampled = true;
                m_velocity = Vector3::Zero;
                return;
            }
            constexpr float smoothingSeconds = 0.12f;
            m_velocity =
                Vector3::Lerp(m_velocity, step / seconds, 1.0f - std::exp(-seconds / smoothingSeconds));
        }

        Vector3 Velocity() const {
            return m_velocity;
        }
    };

    /// 霊弾の速度（ワールド単位/秒）。照準の先読み、射程、発射に同じ値を使う。
    inline constexpr float SpiritSpeed = 210.0f;
    /// 部屋の対角でも予告・実弾が届く最大飛行秒数。実際には地形とバリアまで。
    inline constexpr float SpiritLifetime = 5.0f;

    // 予告中に歩く分と、発射してから弾が届くまでに歩く分を順に見積もる。
    inline Vector3 SpiritTarget(Vector3 origin, Vector3 target, Vector3 velocity, float warningSeconds) {
        const Vector3 launchTarget = target + velocity * warningSeconds;
        const float flightSeconds = Vector3::Distance(launchTarget, origin) / SpiritSpeed;
        Vector3 lead = velocity * (warningSeconds + flightSeconds);
        constexpr float maxLead = 205.0f;
        const float distance = lead.Length();
        if (distance > maxLead) {
            lead *= maxLead / distance;
        }
        return target + lead;
    }

    inline std::array<Vector3, 3> SporeCenters(Vector3 target, Vector3 velocity, Vector3 fallback,
                                               float windupSeconds, float sideSign) {
        const float speed = velocity.Length();
        const Vector3 heading = speed > 4.0f ? velocity / speed : fallback;
        const Vector3 side = Vector3(heading.z, 0, -heading.x) * sideSign;
        const float ahead = std::clamp(speed * windupSeconds, 72.0f, 120.0f);
        // 足元・進路の先・その脇。後方に逃げ道を残し、左右の配置は一斉射ごとに反転する。
        return {target, target + heading * ahead + side * 22.0f,
                target + heading * (ahead * 0.5f) - side * 80.0f};
    }

    /// 壁で押し戻された胞子が唯一の出口を塞ぐ場合だけ、該当する円を自機寄りに戻す。
    template <class ClampPosition>
    void LeaveSporeExit(std::array<Vector3, 3>& fields, Vector3 player, float bodyRadius, float sporeRadius,
                        ClampPosition constrain) {
        const auto distanceSq = [](Vector3 a, Vector3 b) {
            const float dx = a.x - b.x, dz = a.z - b.z;
            return dx * dx + dz * dz;
        };
        const float clearance = sporeRadius + bodyRadius + 2.0f;
        const float safeSq = clearance * clearance;
        constexpr int directions = 24;
        // 基礎歩速60で約1.32秒。1.5秒の予告を見てから動き出す余裕も残す。
        Vector3 bestExit;
        float bestGap = -1;
        for (int i = 0; i < directions; ++i) {
            const float angle = DirectX::XM_2PI * i / directions;
            const Vector3 direction(std::sin(angle), 0, std::cos(angle));
            const Vector3 exit = constrain(player + direction * (clearance + 12.0f), bodyRadius);
            if (distanceSq(exit, player) <= safeSq) {
                continue;
            }
            const float gap = (std::min)(
                {distanceSq(exit, fields[0]), distanceSq(exit, fields[1]), distanceSq(exit, fields[2])});
            if (gap >= safeSq) {
                return;
            }
            if (gap > bestGap) {
                bestGap = gap;
                bestExit = exit;
            }
        }
        if (bestGap < 0) {
            return;
        }
        for (auto& field : fields) {
            if (distanceSq(bestExit, field) >= safeSq) {
                continue;
            }
            float low = 0, high = 1;
            for (int i = 0; i < 8; ++i) {
                const float mid = (low + high) * 0.5f;
                if (distanceSq(bestExit, Vector3::Lerp(player, field, mid)) >= safeSq) {
                    low = mid;
                } else {
                    high = mid;
                }
            }
            field = Vector3::Lerp(player, field, low);
        }
    }
} // namespace BossRangedAim
