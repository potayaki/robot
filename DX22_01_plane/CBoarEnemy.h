/// @file CBoarEnemy.h
/// @brief 突進型の敵Boarと、その死亡演出。

#pragma once

#include "EnemyTarget.h"
#include "BoarCharge.h"
#include "BoarModel.h"

class EnemyDeath;
/// 生前のモデルを引き継いで、通常敵・ボス共通の死亡モーションを再生する。
EnemyDeath* SpawnBoarDeath(std::unique_ptr<BoarModel> model, DirectX::SimpleMath::Vector3 feet, float yaw,
                           float scale, DirectX::SimpleMath::Color tint);

// 地上を追いかけ、赤い予測線で方向を知らせてから一直線に突進する敵。
class CBoarEnemy : public EnemyTarget {
public:
    /// Boarが予備動作を始めるプレイヤーとの標準距離。
    static constexpr float DefaultChargeStartRange = 170.0f;

    // Playerとの水平距離がこの値以下になると予備動作を開始する。
    // 調整したい「突進を始める範囲」はこのメンバ変数。
    /// この距離以内へ近づくと、突進の予備動作を始める。
    float m_chargeStartRange = DefaultChargeStartRange;

    /// イノシシのモデルを用意する。準備できなければ当たり判定ごと退場させる。
    void Init() override;

    /// 追跡・予備動作・突進・硬直の各状態に合わせて、移動と接触を処理する。
    void Update() override;

    /// 現在の突進動作に対応する姿勢でイノシシの体を描く。
    void Draw(Camera* camera) override;
    void DrawTelegraph(Camera* camera);

    /// この個体のモデルを手放す。ほかのイノシシが参照している共有資源は残る。
    void Uninit() override;

    int GetHp() const override {
        return (std::max)(0, m_hp);
    }

    void OnHit(int& damage) override;
    /// 出現時の種別を設定し、最大HP・移動速度を初期化する。予備動作の秒数は維持する。
    void SetRarity(EnemyRarity rarity) override;

    Collision::Sphere GetCollisionSphere() override {
        return {m_position, m_collisionRadius};
    }
#ifdef _DEBUG
    static void DrawDebugUI();
#endif

private:
    /// このオブジェクトの見た目を描画するモデル。
    std::unique_ptr<BoarModel> m_model;
    /// Boarの接近・予備動作・突進・硬直を管理する状態。
    BoarCharge m_charge;
    /// 通常種の最大HP。亜種・希少種の初期HPもこの値から計算する。
    static constexpr int BaseHp = 8;
    /// 現在の体力。出現時に種別の倍率を適用する。
    int m_hp = BaseHp;
    /// 突進がプレイヤーへ命中したときに与えるダメージ量。
    int m_chargeDamage = 6;
    /// 経験値オーブ10粒を落とす抽選の基礎重み。
    int m_orbDropWeight = 4;
    /// 撃破時にプレゼントを落とす確率（パーセント）。
    int m_presentChance = 3;
    /// 当たり判定の球の半径（ワールド単位）。
    float m_collisionRadius = 14.0f;
    /// 元の高さ約3.5を、ゲーム内の高さ約28へ合わせる。
    float m_modelScale = 8.0f;
};
