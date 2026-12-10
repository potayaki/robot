/// @file CombatEvents.cpp
/// @brief 敵が見つけたプレイヤー個体へ、その場でダメージを届ける。

#include "CombatEvents.h"
#include "CPlayer.h"
#include "Game.h"

namespace {
    CPlayer* FindPlayerById(PlayerId id) {
        CPlayer* player = Game::GetInstance()->FindPlayer();
        // 再挑戦後も「現在のプレイヤー」は見つかる。狙った機体にだけ届けるため、個体IDまで照合する。
        if (player && player->GetPlayerId() == id) {
            return player;
        }
        return nullptr;
    }
} // namespace

// 敵の更新に必要な値をその場で写す。プレイヤーがいない場面では標的なしとして返す。
std::optional<PlayerTarget> CombatEvents::FindPlayerTarget() {
    CPlayer* player = Game::GetInstance()->FindPlayer();
    if (!player) {
        return std::nullopt;
    }

    return PlayerTarget{player->GetPlayerId(), player->GetPosition(), player->GetCollisionSphere(),
                        player->GetHp() > 0};
}

bool CombatEvents::IsPlayerAlive(PlayerId id) {
    // ボスが続けて攻撃するとき、最初の一撃でHPが尽きることがある。ここでは現在のHPを読み直す。
    const CPlayer* player = FindPlayerById(id);
    return player && player->GetHp() > 0;
}

void CombatEvents::RecordWeaponDamage(RunWeapon weapon, int damage) {
    if (CPlayer* player = Game::GetInstance()->FindPlayer()) {
        player->RecordWeaponDamage(weapon, damage);
    }
}

// ダメージを渡す直前に対象の ID を照合し、別のプレイヤーに同じ要求が届くのを防ぐ。
void CombatEvents::RequestDamage(const DamageRequested& request) {
    if (CPlayer* player = FindPlayerById(request.targetId)) {
        // この呼び出し中に被弾処理が終わるため、同じフレームの次の攻撃には、ここで始まった無敵時間が効く。
        player->TakeDamage(request.amount);
    }
}
