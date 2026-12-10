/// @file CombatEvents.h
/// @brief 敵がプレイヤーを狙うための情報と、命中・撃破を伝える戦闘イベント。

#pragma once

#include "Collision.h"
#include <cstdint>
#include <optional>

enum class RunWeapon;

/// 1回のプレイに登場したプレイヤー個体のID。再挑戦で作られた機体には新しいIDを割り当てる。
struct PlayerId {
    std::uint64_t value;
    bool operator==(const PlayerId&) const = default;
};

/// 敵が狙いを決めた時点のプレイヤーの情報。
/// 敵はこの値を使って追跡と命中判定を行う。プレイヤー本体へのポインタを持ち続ける必要はない。
struct PlayerTarget {
    /// ダメージを届ける宛先。
    PlayerId id;
    /// 追跡するワールド座標。
    DirectX::SimpleMath::Vector3 position;
    /// 命中判定に使うワールド座標の球。
    Collision::Sphere sphere;
    /// 取得した時点でHPが残っているか。
    bool alive;
};

/// 敵からの「この相手にこの量の攻撃が当たった」という要求。実際に減るHPは TakeDamage で決まる。
struct DamageRequested {
    /// 命中したプレイヤー個体。
    PlayerId targetId;
    /// 敵の攻撃補正を適用した後、プレイヤーの装甲で軽減する前のダメージ。
    int amount;
};

/// 敵が撃破を確定したときの記録。演出と報酬はここにある値を使うので、元の敵を探し直さずに済む。
struct EnemyDefeated {
    /// 報酬を落とすワールド座標。
    DirectX::SimpleMath::Vector3 position;
    /// 撃破エフェクトを出す位置と大きさ。
    Collision::Sphere sphere;
    /// 敵のレア度を反映した経験値オーブの抽選重み。
    int orbDropWeight;
    /// 敵のレア度を反映したプレゼントのドロップ率（%）。
    int presentChance;
};

// 敵は照準用に写した位置を使い、命中の通知では ID を渡す。これで判定した後も自機を直接保持せずに済む。
namespace CombatEvents {
    /// シーンにプレイヤーが登場していれば、敵が狙うための情報を返す。
    std::optional<PlayerTarget> FindPlayerTarget();

    /// 攻撃の直後に続けて行動するときは、相手の現在の生存状態を確認する。
    bool IsPlayerAlive(PlayerId id);

    /// 指定された個体に、その場で届ける。装甲・無敵時間・HPは受け手が判定する。
    void RequestDamage(const DamageRequested& request);

    /// 敵が実際に失ったHPを、命中させた自機の武器へ加算する。
    void RecordWeaponDamage(RunWeapon weapon, int damage);

    /// 撃破が確定した時点で演出と報酬に伝える。配送順は EnemyDefeated.cpp にある。
    void NotifyEnemyDefeated(const EnemyDefeated& event);
} // namespace CombatEvents
