/// @file EnemyTarget.cpp
/// @brief 敵の被弾反応、ダメージ補正、撃破の確定と通知。

#include "EnemyTarget.h"
#include "Game.h"
#include "CombatEvents.h"
#include "CGhostEnemy.h"
#include <algorithm>

namespace {
    bool HasGhostSupport(const EnemyTarget* target) {
        for (auto ghost : Game::GetInstance()->GetObjects<CGhostEnemy>()) {
            const auto targets = ghost->GetSupportTargets();
            if (std::find(targets.begin(), targets.end(), target) != targets.end()) {
                return true; // 複数のGhostが同じ相手へつないでも倍率を重ねない。
            }
        }
        return false;
    }
} // namespace

int EnemyTarget::OnWeaponHit(RunWeapon weapon, int damage, const DirectX::SimpleMath::Vector3& incoming) {
    if (IsDead() || damage <= 0) {
        return 0;
    }
    const int previousHp = GetHp();
    m_hitReaction.Start(Game::GetInstance()->m_gameTime, incoming);
    OnHit(damage);

    // 武器の戦績には実際に減ったHPを加える。残りHPを超えた分は集計から外れる。
    const int hpLost = previousHp - GetHp();
    CombatEvents::RecordWeaponDamage(weapon, hpLost);
    return hpLost;
}

std::uint64_t EnemyTarget::GetOrCreateLightningTrackingId() {
    // 敵生成のアドレス再利用やシーンの再開始に左右されない。0に達した場合は新しいIDを発行しない。
    static std::uint64_t nextId = 1;
    if (m_lightningTrackingId == 0 && nextId != 0) {
        m_lightningTrackingId = nextId++;
    }
    return m_lightningTrackingId;
}

EnemyHitPose EnemyTarget::HitPose() {
    return m_hitReaction.Pose(Game::GetInstance()->m_gameTime, GetCollisionSphere().radius);
}

int EnemyTarget::SupportedIncomingDamage(int damage) const {
    return HasGhostSupport(this)
               ? GhostSupport::Incoming(damage, CGhostEnemy::SupportSettings().incomingMultiplier)
               : damage;
}

int EnemyTarget::SupportedOutgoingDamage(int damage) const {
    damage = EnemyVariants::Damage(damage, GetRarity());
    return HasGhostSupport(this)
               ? GhostSupport::Outgoing(damage, CGhostEnemy::SupportSettings().outgoingMultiplier)
               : damage;
}

void EnemyTarget::Defeat(int orbDropWeight, int presentChance) {
    // 同じフレームに何発当たっても、撃破を通知するのは最初の一度だけ。
    if (IsDead()) {
        return;
    }

    // Destroy は死亡フラグを立てる。敵本体を一覧から取り除くのは更新後の Game::FlushObjects。
    // 通知を受けて処理が始まる時点では、すでに死亡フラグが立っている。
    Destroy();

    // 位置・当たり判定・報酬をコピーして渡すので、受け手は撃破時点の値だけで演出やドロップを決められる。
    CombatEvents::NotifyEnemyDefeated({
        .position = m_position,
        .sphere = GetCollisionSphere(),
        .orbDropWeight = EnemyVariants::OrbDropWeight(orbDropWeight, GetRarity()),
        .presentChance = EnemyVariants::PresentChance(presentChance, GetRarity()),
    });
}
