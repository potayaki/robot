/// @file CEnemy.h
/// @brief 通常・高速・大型スライムの移動、接触攻撃、撃破報酬。

#pragma once

#include "TestModel.h"
#include "EnemyTarget.h"

class Ground;
struct PlayerTarget;

// 同じモデルを使っても、体格・移動・攻撃性能で異なる役割を持たせる。
enum class SlimeVariant {
    Normal,
    Runner,
    Brute
};

class CEnemy : public EnemyTarget {
private:
    /// 通常サイズのスライムモデルに掛ける倍率。
    float m_modelScale = 0.2f;

    /// 素材の向きを合わせるX軸回転（ラジアン）。
    float m_modelPitch = -30.0f;

    /// 通常サイズの判定半径。体格倍率を掛けて使用する。
    float m_collisionRadius = 10.0f;

    /// 高速型のダッシュを繰り返す周期（秒）。
    float m_dashPeriod = 2.5f;

    /// 高速型が周期の先頭で加速する時間（秒）。
    float m_dashDuration = 25.0f / 60.0f;

    /// 高速型のダッシュ中に掛ける移動速度の倍率。
    float m_dashMultiplier = 1.7f;

    /// 接触ダメージを与える間隔（秒）。
    float m_contactInterval = 1.0f;

    /// スライムの本体を描画するモデル。
    std::unique_ptr<TestModel> m_body;

    /// 現在の体力。0以下になると撃破報酬を渡す。
    int m_hp = 3;

    /// 移動速度（距離/秒）。プレイヤーは60。
    float m_speed = 30.0f;

    /// プレゼントのドロップ率
    int m_dropPercent = 1;

    /// プレイヤーに与える接触攻撃のダメージ量。
    int m_damage = 2;

    /// 攻撃のクールダウンタイマー
    float m_attackTimer = 0.0f;
    /// 通常型・高速型・大型のスライムの種類。
    SlimeVariant m_variant = SlimeVariant::Normal;
    /// 標準モデルに対する体格の倍率。見た目と判定半径に使用する。
    float m_size = 1.0f;
    /// 経験値オーブ10粒を落とす抽選の基礎重み。
    int m_orbDropWeight = 1;
    /// ダッシュ周期内の経過秒数。
    float m_moveTime = 0.0f;

    /// 周りのスライムと押し分けながら追跡し、森の通行可能な範囲に収める。
    void ChasePlayer(const Collision::Sphere& target, float radius, float deltaSeconds);
    /// 攻撃待ちが終わり、水平距離と高さの両方が届いたときにダメージを送る。
    void TryContactAttack(const PlayerTarget& player, float radius, const Ground* ground);
    /// 被弾姿勢を含む描画行列と、その姿勢の接地点をまとめて求める。
    DirectX::SimpleMath::Matrix BodyWorld(const EnemyHitPose& hit, DirectX::SimpleMath::Vector3& feet) const;

public:
    ~CEnemy();

    /// スライムのモデルを読み込み、表示倍率と向きを合わせる。
    void Init() override;

    /// 自機へ近づき、攻撃の待ち時間と距離の両方が条件を満たせば接触ダメージを与える。
    void Update() override;

    /// 移動や被弾で変化した姿勢を、スライムのモデルに反映して描く。
    void Draw(Camera* cam) override;

    /// このスライムのモデルを片付ける。すでに撃破演出へ渡した場合は何もしない。
    void Uninit() override;

    int GetHp() const override {
        return (std::max)(0, m_hp);
    }

    void OnHit(int& damage) override; //弾に当たったときの処理
    void SetVariant(SlimeVariant variant);
    /// 出現時の通常種・亜種・希少種を設定し、その種の最大HPで初期化する。
    void SetRarity(EnemyRarity rarity) override;

    void SetPosition(float x, float y, float z) {
        DirectX::SimpleMath::Vector3 p = {x, y, z};
        m_position = p;
    }

    Collision::Sphere GetCollisionSphere() override {
        return {m_position, m_collisionRadius * m_size}; // 大型・小型の見た目に判定も合わせる。
    }
};
