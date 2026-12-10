/// @file EnemyTarget.h
/// @brief 敵の共通インターフェースと、被弾・撃破の処理。

#pragma once

#include "Object.h"
#include "EnemyRarity.h"
#include "EnemyHitReaction.h"
#include "RunWeaponStats.h"
#include <cstdint>

// スライム・飛行ドローン・Boarなどを、攻撃やロックオンから同じ「敵」として扱うための共通型。
class EnemyTarget : public Object {
private:
    /// 通常種・亜種・希少種の区分。ボスは既定の通常種倍率で扱う。
    EnemyRarity m_rarity = EnemyRarity::Normal;

    /// この個体で最後に発生した命中の時刻と方向。
    EnemyHitReaction m_hitReaction;

    /// 連鎖雷を受けて初めて割り当てる個体ID。0は追従対象外。
    std::uint64_t m_lightningTrackingId = 0;

protected:
    EnemyTarget() = default;
    EnemyTarget(const EnemyTarget&) = delete;
    EnemyTarget& operator=(const EnemyTarget&) = delete;

    /// プレイ時間に合わせた、現在フレームの被弾姿勢。
    EnemyHitPose HitPose();

    /// 死亡を確定し、撃破位置とレア度補正後の報酬を一度だけ通知する。
    void Defeat(int orbDropWeight, int presentChance);

    // 攻撃元の整数ダメージを変更せず、現在つながっているGhostの倍率を適用する。
    int SupportedIncomingDamage(int damage) const;
    int SupportedOutgoingDamage(int damage) const;

public:
    /// 出現直後の個体へ種別を設定する。派生クラスは最大HPも初期化する。
    virtual void SetRarity(EnemyRarity rarity) {
        m_rarity = EnemyVariants::Normalize(rarity);
    }

    EnemyRarity GetRarity() const {
        return m_rarity;
    }

    /// 残りHP。撃破後は0を返す。
    /// 武器は敵ごとのHP実装をこの窓口から参照し、命中前後の差を戦績に使う。
    virtual int GetHp() const = 0;
    virtual void OnHit(int& damage) = 0;

    /// 自機の攻撃方向に合わせて被弾反応を出し、その武器が実際に削ったHPを記録して返す。
    int OnWeaponHit(RunWeapon weapon, int damage, const DirectX::SimpleMath::Vector3& incoming);
    std::uint64_t GetOrCreateLightningTrackingId();

    std::uint64_t GetLightningTrackingId() const {
        return m_lightningTrackingId;
    }
};
