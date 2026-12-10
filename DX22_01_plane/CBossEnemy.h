/// @file CBossEnemy.h
/// @brief 5種のボスの攻撃、予告表示、共通の被弾と撃破。
#pragma once
#include "EnemyTarget.h"
#include "TestModel.h"
#include "BoarModel.h"
#include "MushroomModel.h"
#include "GhostModel.h"
#include "BossAttackRules.h"
#include "BossRangedAim.h"
#include "BossRushPath.h"
#include <array>
#include <memory>

struct PlayerTarget;
class EnemyDeath;
class GroundProjection;

class CBossEnemy : public EnemyTarget {
public:
    using Phase = BossAttackPhase;

    ~CBossEnemy() override {
        Uninit();
    }

    void Init() override;

    // 出現位置と HP に加え、どのモデル・攻撃パターンを使うかを戦闘の開始時に決める。
    void Configure(int hp, const DirectX::SimpleMath::Vector3& position, BossKind kind = BossKind::Slime);
    void Update() override;
    void Draw(Camera* camera) override;
    void DrawEffects(Camera* camera);
    void Uninit() override;
    void OnHit(int& damage) override;

    int GetHp() const override {
        return (std::max)(0, m_hp);
    }

    int GetMaxHp() const {
        return m_maxHp;
    }

    BossKind GetKind() const {
        return m_kind;
    }

    Phase GetPhase() const {
        return m_attack.Phase();
    }

    /// 残り秒数や連続突進の段数を、実際の攻撃と同じ時計で表示する。
    const BossAttackCycle& GetAttackCycle() const {
        return m_attack;
    }

    const char8_t* GetAttackNotice() const;

    Collision::Sphere GetVisualBounds() const;

    Collision::Sphere GetCollisionSphere() override {
        return {m_position, BossRadius(m_kind)};
    }

private:
    // 予告・描画と当たり判定が共有する攻撃範囲（ワールド単位）。
    static constexpr float SporeRadius = 55.0f;
    static constexpr float SporeHeight = 7.0f;
    static constexpr float SpiritRadius = 7.0f;

    struct SpiritShot {
        /// 霊弾の中心のワールド座標。
        DirectX::SimpleMath::Vector3 position;
        /// 霊弾の速度（ワールド単位/秒）。
        DirectX::SimpleMath::Vector3 velocity;
        /// 霊弾が消えるまでの秒数。
        float remaining;
    };

    /// 描画・攻撃に使用するボスの種類。
    BossKind m_kind = BossKind::Slime;
    /// 秒数に基づく攻撃フェーズと連続突進の状態。
    BossAttackCycle m_attack;
    /// キノコとゴーストが予告時の狙いに使う、直近の自機の水平移動。
    BossRangedAim::PlayerMotion m_playerMotion;
    /// 現在の体力。
    int m_hp = 250;
    /// HPバーに使用する最大体力。
    int m_maxHp = 250;
    /// 現在のボスの足元にある地表のワールドY座標。
    float m_groundY = -5.0f;
    /// ホバリング・予告点滅に使う経過秒数。
    float m_elapsed = 0.0f;
    /// 次に接触・胞子ダメージを与えられるまでの秒数。
    float m_damageCooldown = 0.0f;
    /// 今回の突進・急降下が既に命中したか。
    bool m_attackHit = false;
    /// この突進で、プレイヤーを追い越す瞬間をまだ判定していないか。
    bool m_rushPassPending = false;
    /// 予告開始時に固定した水平方向。
    DirectX::SimpleMath::Vector3 m_chargeDirection{0, 0, 1};
    /// 予告開始時のボスのワールド位置。
    DirectX::SimpleMath::Vector3 m_attackStart{};
    /// 突進・急降下の終点、または霊弾の照準位置。
    DirectX::SimpleMath::Vector3 m_attackTarget{};
    /// 予告開始時に確定する突進の進路。ボス中心の座標を描画と当たり判定でも共有する。
    BossRushPath m_rushPath;
    /// 次の退避で移動する左右方向。攻撃ごとに反転する。
    float m_orbitSign = 1.0f;
    /// 予告開始時に固定する3か所の胞子領域中心。
    std::array<DirectX::SimpleMath::Vector3, 3> m_spores{};
    /// 予告開始時に、地面とバリアで切り詰めた5本の霊弾の終点。
    std::array<DirectX::SimpleMath::Vector3, 5> m_spiritEnds{};
    /// 生存中の霊弾。このボスの寿命に追従する。
    std::vector<SpiritShot> m_shots;
    /// スライムとフライの静的モデル。
    std::unique_ptr<TestModel> m_body;
    /// イノシシのアニメーションモデル。
    std::unique_ptr<BoarModel> m_boar;
    /// キノコの点滅対応モデル。
    std::unique_ptr<MushroomModel> m_mushroom;
    /// ゴーストのモデルと霊弾描画資源。
    std::shared_ptr<GhostModel> m_ghost;
    /// 地形に沿う攻撃予告と胞子の頂点をフレーム間で再利用する。
    std::vector<VERTEX_3D> m_effectVertices;
    /// 攻撃範囲と発動エフェクト用の動的頂点バッファ。
    VertexBuffer<VERTEX_3D> m_effectBuffer;
    /// 攻撃エフェクトを両面から描く描画状態。
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_effectRasterizer;
    /// 攻撃エフェクトのGPU資源が使用できるか。
    bool m_effectsReady = false;

    // 攻撃の段階が切り替わる瞬間の処理。狙いを決める処理を毎フレームの移動から分けている。
    void EnterPhase(const PlayerTarget& player);
    void PrepareAttack(const PlayerTarget& player);
    void AimSpiritVolley();
    void EmitRushWake(float fromDistanceFraction, float toDistanceFraction);
    bool SpiritOutsideArena(const DirectX::SimpleMath::Vector3& position) const;
    void UpdateMovement(const PlayerTarget& player, float seconds, float previousProgress);
    void UpdateShots(const PlayerTarget& player, float seconds);
    void UpdateModel(float seconds);
    EnemyDeath* CreateDeathAnimation();
    void InitAttackEffects();
    void ReleaseAttackEffects();
    void AppendSporeMotes(const GroundProjection& ground, const DirectX::SimpleMath::Matrix& cameraWorld,
                          float elapsed);
    DirectX::SimpleMath::Vector3 Constrain(const DirectX::SimpleMath::Vector3& position, float radius) const;
};
