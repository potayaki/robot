/// @file COrbitalOrb.cpp
/// @brief プレイヤーの周囲を回転して敵へダメージを与える守護オーブ。

#include "COrbitalOrb.h"
#include <DirectXMath.h>
#include "Game.h"
#include "Ground.h"
#include "EnemyTarget.h"

COrbitalOrb::COrbitalOrb() {
    m_body = nullptr;
    m_parentPlayer = nullptr;
    m_angle = 0.0f;
    m_radius = 5.0f;
    m_speed = 3.0f; // 回転スピード（ラジアン/秒）。
}

COrbitalOrb::~COrbitalOrb() {
    Uninit();
}

void COrbitalOrb::Init() {
    m_body = new TestCube();
    m_body->Init();
    // プレイヤー(1.0f)より少し小さくする
    m_body->SetScale(m_modelScale, m_modelScale, m_modelScale);
    // 獲得した武器を識別できるよう、青白いオーブとして描画する。
    m_body->SetTexture("assets/texture/white.png");
    m_body->SetMaterial(DirectX::SimpleMath::Color(0.2f, 0.8f, 1.0f, 1.0f));
}

void COrbitalOrb::SetOrbitalParam(Object* player, float startAngle, float radius, float speed) {
    m_parentPlayer = player;
    m_angle = startAngle;
    m_radius = radius;
    m_speed = speed;
    // 報酬選択中はUpdateが止まるため、生成時点でも正しい周回位置を表示する。
    UpdatePosition();
}

// 自機の現在位置に円周上のずれを加えるので、自機が歩いても軌道の中心がついてくる。
void COrbitalOrb::UpdatePosition() {
    const auto player = m_parentPlayer->GetPosition();
    m_position = player + DirectX::SimpleMath::Vector3(m_radius * cosf(m_angle), m_heightOffset,
                                                       m_radius * sinf(m_angle));
    if (const Ground* ground = Ground::Current()) {
        m_position.y += ground->HeightAt(m_position.x, m_position.z) - ground->HeightAt(player.x, player.z);
    }
    if (m_body) {
        m_body->SetPosition(m_position);
    }
}

void COrbitalOrb::Update() {
    // 基準となるプレイヤーがいなくなったら自身も消滅させる
    if (m_parentPlayer == nullptr || m_parentPlayer->IsDead()) {
        Destroy();
        return;
    }

    // 角度の更新（ラジアン）
    m_angle += m_speed * GameTime::DeltaSeconds();

    if (m_angle > DirectX::XM_2PI) {
        m_angle -= DirectX::XM_2PI;
    }

    UpdatePosition();

    //--------------------
    // 敵との当たり判定
    //--------------------
    // クールダウンを減らす
    GameTime::AdvanceCooldown(m_cooldownTime, GameTime::DeltaSeconds());

    // クールダウンが0の時だけ攻撃判定を行う
    if (m_cooldownTime <= 0.0f) {
        // ゲーム上のすべての敵を取得
        // オーブの接触判定もスライムとドローンで共通にする。
        std::vector<EnemyTarget*> enemies = Game::GetInstance()->GetObjects<EnemyTarget>();

        bool hitEnemy = false;
        for (EnemyTarget* enemy : enemies) {
            // 敵が死んでいる、または非アクティブなら判定しない
            if (enemy == nullptr || enemy->IsDead() || !enemy->GetActive()) {
                continue;
            }

            // オーブと敵の距離を計算
            DirectX::SimpleMath::Vector3 diff = m_position - enemy->GetPosition();
            float distanceSq = diff.LengthSquared();

            // お互いの半径（当たり判定のサイズ）を足す
            float myRadius = GetCollisionSphere().radius; // オーブの判定半径
            float enemyRadius = enemy->GetCollisionSphere().radius;
            float hitRange = myRadius + enemyRadius;

            // 二つの中心の距離を、両方の半径を足した距離と比べる。二乗のままなら平方根を求めずに済む。
            if (distanceSq <= (hitRange * hitRange)) {
                enemy->OnWeaponHit(RunWeapon::Orbit, m_damage, -diff);
                hitEnemy = true;

                // 貫通して複数に当たる仕様なら break は書かない
                //break;
            }
        }
        // 重なっている敵全体への1回の攻撃として、端数秒を残して次の間隔を加える。
        if (hitEnemy) {
            m_cooldownTime += m_hitInterval;
        }
    }
}

void COrbitalOrb::Draw(Camera* cam) {
    if (m_body) {
        m_body->Draw(cam);
    }
}

void COrbitalOrb::Uninit() {
    if (m_body) {
        m_body->Uninit();
        delete m_body;
        m_body = nullptr;
    }
}

Collision::Sphere COrbitalOrb::GetCollisionSphere() {
    // 独自の当たり判定サイズを返す（敵との接触判定用）
    return {m_position, m_collisionRadius};
}
