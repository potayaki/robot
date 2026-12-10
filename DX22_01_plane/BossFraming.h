/// @brief ボスと自機の全身を同じ画角に収める、ビュー空間のカメラ移動。
#pragma once

#include <SimpleMath.h>
#include "Collision.h"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <span>

namespace BossFraming {
    using Vector3 = DirectX::SimpleMath::Vector3;

    /// 入力はビュー空間の描画範囲。戻り値は画面の安全枠に収めるための右・上・後ろへの移動量。
    inline Vector3 Fit(std::span<const Collision::Sphere> subjects, float verticalFieldOfView, float aspect,
                       const Vector3& previousShift, float seconds) {
        if (subjects.empty() || !(aspect > 0 && std::isfinite(aspect) && verticalFieldOfView > 0 &&
                                  verticalFieldOfView < DirectX::XM_PI)) {
            return previousShift;
        }
        constexpr float nearPlane = 1.0f;
        const float tanY = std::tan(verticalFieldOfView * 0.5f);
        const float tanX = tanY * aspect;

        struct PanInterval {
            float lowerSlope, upperSlope; // 画面の安全枠の各辺を通る直線の傾き。
            float minimum, maximum; // 後退前のカメラに対して、2体を収められるパン量の下限・上限。

            float RequiredRetreat() const {
                return (minimum - maximum) / (upperSlope - lowerSlope);
            }

            float ConstrainPan(float pan, float retreat) const {
                const float low = minimum - upperSlope * retreat;
                const float high = maximum - lowerSlope * retreat;
                // 2体が両端にちょうど接するときの浮動小数点誤差を許す。
                return std::clamp(pan, low, (std::max)(low, high));
            }
        };

        const auto interval = [&](float Vector3::* axis, float lowerSlope, float upperSlope) {
            // 球全体を境界面の内側に置く。球の中心と平面の距離を求めるため法線の長さを使う。
            const float upperNormal = std::hypot(1.0f, upperSlope);
            const float lowerNormal = std::hypot(1.0f, lowerSlope);
            float minimum = -FLT_MAX, maximum = FLT_MAX;
            for (const auto& subject : subjects) {
                const auto& center = subject.center;
                minimum =
                    (std::max)(minimum, center.*axis - upperSlope * center.z + subject.radius * upperNormal);
                maximum =
                    (std::min)(maximum, center.*axis - lowerSlope * center.z - subject.radius * lowerNormal);
            }
            return PanInterval{lowerSlope, upperSlope, minimum, maximum};
        };
        // 時計・ボス表示と右側の装備欄を考慮し、上と右に少し広く余白を取る。
        const auto horizontal = interval(&Vector3::x, -0.68f * tanX, 0.52f * tanX);
        const auto vertical = interval(&Vector3::y, -0.72f * tanY, 0.64f * tanY);
        // 必要な引きとパンはこのフレームで確保し、余裕が戻った分だけ元の構図へ滑らかに戻す。
        constexpr float returnRate = 3.2f; // 余分な移動量が約0.22秒で半分になる。
        const float keep = std::exp(-returnRate * (std::max)(seconds, 0.0f));
        float retreat = (std::max)(
            {0.0f, previousShift.z * keep, horizontal.RequiredRetreat(), vertical.RequiredRetreat()});

        // 左右・上下が枠内でもカメラに近すぎると手前で像が切れる。球の手前側まで確認する。
        for (const auto& subject : subjects) {
            retreat = (std::max)(retreat, nearPlane + subject.radius - subject.center.z);
        }
        return {horizontal.ConstrainPan(previousShift.x * keep, retreat),
                vertical.ConstrainPan(previousShift.y * keep, retreat), retreat};
    }

    // プレイヤーとボスの中心をそれぞれ半径付きの球として渡し、二体の体全体が入る画角を求める。
    inline Vector3 Fit(const Vector3& playerView, const Vector3& bossView, float bossRadius,
                       float verticalFieldOfView, float aspect, const Vector3& previousShift, float seconds) {
        const std::array<Collision::Sphere, 2> subjects{{{playerView, 23.0f}, {bossView, bossRadius}}};
        return Fit(subjects, verticalFieldOfView, aspect, previousShift, seconds);
    }
} // namespace BossFraming
