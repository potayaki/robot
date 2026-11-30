/// @file CEmitter.h
/// @brief 粒子プールから射撃・撃破の光と、ボス突進の軌跡を生成する。

#pragma once
#include "CParticle.h"
#include <random>

enum class BossKind;
class BossRushPath;

class CEmitter {
private:
    /// 連射時の噴炎の長さと幅にばらつきを与える、ゲーム判定と独立した乱数。
    std::mt19937 m_random{std::random_device{}()};

public:
    /// ワールド座標の銃口から射撃方向に短い噴炎を1回出す。
    void Emit(ParticleManager& particles, const DirectX::SimpleMath::Vector3& position,
              const DirectX::SimpleMath::Vector3& direction);
    /// 命中した位置に白い衝撃環を出し、入射方向の反対へ角ばった破片を放出する。
    static void EmitImpact(ParticleManager& particles, const DirectX::SimpleMath::Vector3& position,
                           const DirectX::SimpleMath::Vector3& incoming);
    /// 敵の判定球の中心を囲む光を、体格に合わせた半径から外へ広げる。
    static void EmitDefeat(ParticleManager& particles, const Collision::Sphere& sphere);
    /// 突進経路を等距離に区切り、通過した区間（1～count）に種族ごとの軌跡を残す。
    static void EmitRushWake(ParticleManager& particles, BossKind kind, const BossRushPath& path, int sample,
                             int count);
};
