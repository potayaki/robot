/// @brief 予告・移動・接触判定で共有する、直線突進のワールド座標列。
#pragma once
#include "BossCatalog.h"
#include <SimpleMath.h>
#include <algorithm>
#include <array>

class BossRushPath {
    using Vector3 = DirectX::SimpleMath::Vector3;

public:
    /// 地形の起伏をサンプリングし、各区間の実長を使って速度を決める。
    static constexpr int Segments = 32;

    /// 移動可能範囲内の始点と終点を直線で結び、地表に合わせて高さだけを補正する。
    template <class GroundHeight>
    void Build(BossKind kind, const Vector3& start, const Vector3& end, GroundHeight groundHeight) {
        const float radius = BossRadius(kind);
        m_distances[0] = 0;
        for (int i = 0; i <= Segments; ++i) {
            const float t = static_cast<float>(i) / Segments;
            Vector3 point = Vector3::Lerp(start, end, t);
            const float floor = groundHeight(point.x, point.z);
            point.y = kind == BossKind::Fly ? (std::max)(point.y, floor + radius) : floor + BossHeight(kind);
            m_points[i] = point;

            // 区間ごとの長さを積み上げる。斜面でも、通った距離から現在位置を引けるようにする。
            if (i > 0) {
                m_distances[i] = m_distances[i - 1] + Vector3::Distance(m_points[i - 1], point);
            }
        }
    }

    // 予告後に地面が変わっても、固定した水平進路と距離ごとの進行を保ったまま接地する。
    template <class GroundHeight> void ReprojectGround(float centerHeight, GroundHeight groundHeight) {
        for (auto& point : m_points) {
            point.y = groundHeight(point.x, point.z) + centerHeight;
        }
    }

    /// 速度を smoothstep で平均の36%から164%まで上げ、その積分を移動距離に使う。
    static float Travel(float phaseProgress) {
        const float t = std::clamp(phaseProgress, 0.0f, 1.0f);
        constexpr float startSpeed = 0.36f;
        const float integratedSmoothstep = t * t * t * (1.0f - 0.5f * t);
        return startSpeed * t + 2.0f * (1.0f - startSpeed) * integratedSmoothstep;
    }

    float Length() const {
        return m_distances.back();
    }

    // 全行程に対する距離の割合を受け取り、それをはさむ二つの点の間で現在位置を求める。
    Vector3 Position(float distanceFraction) const {
        const float distance = std::clamp(distanceFraction, 0.0f, 1.0f) * Length();
        const int next = NextPoint(distance);
        const float segment = m_distances[next] - m_distances[next - 1];
        const float t = segment > 0 ? (distance - m_distances[next - 1]) / segment : 0;
        return Vector3::Lerp(m_points[next - 1], m_points[next], t);
    }

    Vector3 Tangent(float distanceFraction) const {
        constexpr float sampleWidth = 0.5f / Segments;
        Vector3 direction =
            Position(distanceFraction + sampleWidth) - Position(distanceFraction - sampleWidth);
        direction.Normalize();
        return direction;
    }

    /// この更新で通過した区間を地形に沿って順番に調べる。
    template <class Intersects>
    bool AnySegment(float fromFraction, float toFraction, Intersects intersects) const {
        const float start = std::clamp(fromFraction, 0.0f, 1.0f);
        const float end = std::clamp(toFraction, start, 1.0f);
        Vector3 previous = Position(start);
        for (int i = NextPoint(start * Length()); i < Segments && m_distances[i] < end * Length(); ++i) {
            if (intersects(previous, m_points[i])) {
                return true;
            }
            previous = m_points[i];
        }
        return intersects(previous, Position(end));
    }

private:
    /// 地表の高さも反映したボス中心のワールド座標。
    std::array<Vector3, Segments + 1> m_points{};
    /// 予告開始時に測った、始点から各点までの経路長（ワールド単位）。
    std::array<float, Segments + 1> m_distances{};

    int NextPoint(float distance) const {
        const auto next = std::upper_bound(m_distances.begin() + 1, m_distances.end() - 1, distance);
        return static_cast<int>(next - m_distances.begin());
    }
};
