/// @file FinalVictorySequence.h
/// @brief 最終ボスの死亡演出を見届け、勝利を表示してから戦績画面へ進む。

#pragma once
#include <algorithm>
#include <optional>

class EnemyDeath;

class FinalVictorySequence {
    /// 死亡演出はステージが所有する。終了を確認したステップで参照を外す。
    EnemyDeath* m_death = nullptr;

    /// 勝利を表示した実時間（秒）。死亡演出中・通常プレイ中は値を持たない。
    std::optional<double> m_bannerElapsed;

public:
    static constexpr float BannerSeconds = 2.5f;

    bool IsActive() const {
        return m_death || m_bannerElapsed.has_value();
    }

    // 倒した直後はまだバナーを出さず、演出用の敵を追跡する段階に入る。
    void WatchDeath(EnemyDeath& death) {
        m_death = &death;
    }

    EnemyDeath* Death() const {
        return m_death;
    }

    /// 表示を開始した瞬間だけtrueを返し、勝利音を1回に限定する。
    bool Announce() {
        m_death = nullptr;
        if (m_bannerElapsed) {
            return false;
        }
        m_bannerElapsed = 0.0;
        return true;
    }

    bool ShowingBanner() const {
        return m_bannerElapsed.has_value();
    }

    float BannerElapsed() const {
        return static_cast<float>(m_bannerElapsed.value_or(0.0));
    }

    bool AdvanceBanner(double realSeconds) {
        if (!m_bannerElapsed) {
            return false;
        }

        // 長い描画停止の直後でも、表示を一度に飛ばしてクリア画面へ送らない。
        *m_bannerElapsed = (std::min)(static_cast<double>(BannerSeconds),
                                      *m_bannerElapsed + std::clamp(realSeconds, 0.0, 0.25));
        return *m_bannerElapsed >= BannerSeconds;
    }
};
