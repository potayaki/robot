/// @file CombatEvents.cpp
/// @brief 敵が見つけたプレイヤー個体へ、その場でダメージを届ける。

#include "CombatEvents.h"
#include "CPlayer.h"
#include "Game.h"

namespace {
    CPlayer* FindPlayerById(PlayerId id) {
        CPlayer* player = Game::GetInstance()->FindPlayer();
        if (player && player->GetPlayerId() == id) {
            return player;
        }
        return nullptr;
    }
} // namespace

std::optional<PlayerTarget> CombatEvents::FindPlayerTarget() {
    CPlayer* player = Game::GetInstance()->FindPlayer();
    if (!player) {
        return std::nullopt;
    }
    return PlayerTarget{player->GetPlayerId(), player->GetPosition(), player->GetCollisionSphere(),
                        player->GetHp() > 0};
}

bool CombatEvents::IsPlayerAlive(PlayerId id) {
    const CPlayer* player = FindPlayerById(id);
    return player && player->GetHp() > 0;
}

void CombatEvents::RequestDamage(const DamageRequested& request) {
    if (CPlayer* player = FindPlayerById(request.targetId)) {
        player->TakeDamage(request.amount);
    }
}
