/// @file EnemyDefeated.cpp
/// @brief 敵の撃破通知を受けて演出を再生し、プレイヤーに報酬を渡す。

#include "CombatEvents.h"
#include "CEmitter.h"
#include "CPlayer.h"
#include "CPresentBox.h"
#include "CSpanner.h"
#include "ForestTerrain.h"
#include "Game.h"
#include "GameSettings.h"
#include "GameTime.h"
#include "Ground.h"
#include <algorithm>
#include <cstdlib>

namespace {
    void PlayDefeatEffects(Game& game, const Collision::Sphere& sphere) {
        const auto view =
            DirectX::SimpleMath::Vector3::Transform(sphere.center, game.GetCamera()->GetViewMatrix());
        GameSettings::PlayDefeatSound(AudioMix::Pan(view.x, view.z));
        GameTime::PulseOnDefeat();
        const auto particles = game.GetObjects<ParticleManager>();
        if (!particles.empty()) {
            CEmitter::EmitDefeat(*particles.front(), sphere);
        }
    }

    void GrantDefeatRewards(Game& game, const EnemyDefeated& event) {
        CPlayer* player = game.FindPlayer();
        if (!player || player->GetHp() <= 0) {
            return;
        }

        // 撃破数はここで増える。経験値は、ここで落としたオーブをプレイヤーが回収したときに加算する。
        player->OnEnemyDefeated(event.position, event.orbDropWeight);

        // 空中の敵を倒したときも、アイテムは拾える地面の高さに置く。
        const Ground* ground = Ground::Current();
        const auto& position = event.position;
        const bool dropSpanner = std::rand() % 100 < std::clamp(CSpanner::m_spawnChancePercent, 0, 100);
        if (dropSpanner) {
            auto spanner = game.AddObject<CSpanner>();
            const float groundY = ground ? ground->HeightAt(position.x, position.z) : ForestLayout::GroundY;
            spanner->SetPosition(position.x, groundY, position.z);
        }

        if (std::rand() % 100 < event.presentChance) {
            // 同時に落ちたスパナと箱が重ならないよう、箱だけを横にずらす。
            constexpr float PresentOffsetX = 25.0f;
            auto present = game.AddObject<CPresentBox>();
            const float x = position.x + (dropSpanner ? PresentOffsetX : 0.0f);
            const float groundY = ground ? ground->HeightAt(x, position.z) : ForestLayout::GroundY;
            present->SetPosition(x, groundY + CPresentBox::HoverHeight, position.z);
        }
    }
} // namespace

void CombatEvents::NotifyEnemyDefeated(const EnemyDefeated& event) {
    Game& game = *Game::GetInstance();

    // プレイヤーの生死にかかわらず撃破演出を出す。報酬を渡せるかは、その後で判定する。
    // 撃破音と粒子は敵の位置で発生する。報酬の種類や数は撃破通知の値を使う。
    PlayDefeatEffects(game, event.sphere);
    GrantDefeatRewards(game, event);
}
