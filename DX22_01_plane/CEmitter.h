/// @file CEmitter.h
/// @brief 粒子プールから射撃・撃破の光、機体の放電、ボス突進の軌跡を生成する。

#pragma once
#include "CParticle.h"
#include <random>

enum class BossKind;
class BossRushPath;

// 呼び出し元が渡したプールから粒を取り出して配置する。配置後の移動や消滅は CParticle が受け持つ。
class CEmitter {
private:
    /// 連射時の噴炎の長さと幅にばらつきを与える、ゲーム判定と独立した乱数。
    std::mt19937 m_random{std::random_device{}()};
    /// 放電の向きと火花のばらつき。射撃や敵の出現抽選と独立させる。
    std::minstd_rand m_leakRandom{3491};

public:
    /// ワールド座標の銃口から射撃方向に短い噴炎を1回出す。
    void Emit(ParticleManager& particles, const DirectX::SimpleMath::Vector3& position,
              const DirectX::SimpleMath::Vector3& direction);

    /// 装甲の漏電箇所で青白い電弧を走らせ、外側へ火花を散らす。severity は0～1。
    void EmitElectricalLeak(ParticleManager& particles, const DirectX::SimpleMath::Vector3& position,
                            const DirectX::SimpleMath::Vector3& outward, float severity);

    /// 着地した脚の周りに土煙を上げ、地表に沿った輪を攻撃の水平半径まで広げる。
    static void EmitLandingPulse(ParticleManager& particles, const DirectX::SimpleMath::Vector3& foot,
                                 const DirectX::SimpleMath::Vector3& groundNormal, float radius);

    /// 燃えている草の根元に炎を灯し、ときどき火の粉を飛ばす。strength は0～1。
    static void EmitGrassFire(ParticleManager& particles, const DirectX::SimpleMath::Vector3& foot,
                              float strength, unsigned int seed);

    /// 命中した位置に白い衝撃環を出し、入射方向の反対へ角ばった破片を放出する。
    static void EmitImpact(ParticleManager& particles, const DirectX::SimpleMath::Vector3& position,
                           const DirectX::SimpleMath::Vector3& incoming);

    /// 敵の判定球の中心を囲む光を、体格に合わせた半径から外へ広げる。
    static void EmitDefeat(ParticleManager& particles, const Collision::Sphere& sphere);

    /// 突進経路を等距離に区切り、通過した区間（1～count）に種族ごとの軌跡を残す。
    static void EmitRushWake(ParticleManager& particles, BossKind kind, const BossRushPath& path, int sample,
                             int count);
};
