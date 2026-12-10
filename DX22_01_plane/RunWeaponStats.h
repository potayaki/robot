/// @file RunWeaponStats.h
/// @brief 一度の出撃で各武器が削った敵HPの集計。

#pragma once

#include <array>
#include <cstddef>
#include <optional>

enum class RunWeapon {
    Bullet,
    Missile,
    Turret,
    Orbit,
    Shockwave,
    Lightning,
    Landing,
    Count
};

class RunWeaponStats {
    /// 武器別の実ダメージ。通常弾とミサイルは強化後も元の武器に加算する。
    std::array<int, static_cast<std::size_t>(RunWeapon::Count)> m_damage{};

public:
    void Record(RunWeapon weapon, int damage) {
        if (damage > 0) {
            m_damage[static_cast<std::size_t>(weapon)] += damage;
        }
    }

    int Damage(RunWeapon weapon) const {
        return m_damage[static_cast<std::size_t>(weapon)];
    }

    /// 同点なら武器の定義順で選び、一度もダメージがなければ空にする。
    std::optional<RunWeapon> MainWeapon() const {
        int highest = 0;
        std::optional<RunWeapon> main;

        // 累計が現在の最大値を超えた武器だけを採用する。全武器が0なら候補が空のまま返る。
        for (std::size_t i = 0; i < m_damage.size(); ++i) {
            if (m_damage[i] > highest) {
                highest = m_damage[i];
                main = static_cast<RunWeapon>(i);
            }
        }
        return main;
    }
};
