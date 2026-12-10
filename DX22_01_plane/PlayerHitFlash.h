/// @file PlayerHitFlash.h
/// @brief 自機の装甲が被弾の瞬間だけ明るくなる時間を管理する。

#pragma once
#include <algorithm>

class PlayerHitFlash {
    /// 最初の約2フレーム（60fps）は明るさを保ち、その後なめらかに消える。
    static constexpr float HoldSeconds = 0.03f;

    /// 点灯から元の装甲色に戻るまでの実時間（秒）。
    static constexpr float Duration = 0.12f;

    /// 残りの表示秒数。無敵時間や装甲スキルの強さとは独立している。
    float m_remaining = 0;

public:
    void Trigger() {
        m_remaining = Duration;
    }

    void Advance(float elapsedSeconds) {
        m_remaining = (std::max)(0.0f, m_remaining - elapsedSeconds);
    }

    float Strength() const {
        // 残り時間が十分ある間は最大の明るさに保ち、その後は滑らかに装甲の色へ戻す。
        const float t = (std::min)(1.0f, m_remaining / (Duration - HoldSeconds));
        return t * t * (3.0f - 2.0f * t);
    }
};
