/// @file CEnemy.cpp
/// @brief 通常・高速・大型スライムの移動、接触攻撃、撃破報酬。

#include "CEnemy.h"
#include "Ground.h"
#include "Game.h"
#include "CombatEvents.h"
#include "CForestStage.h"
#include "EnemyCrowd.h"
#include "SlimeFlyDeath.h"
#include <cmath>

namespace {
    // 種類ごとの性能表。各値の役割を構造体の名前で示し、分岐ごとの重複を減らす。
    struct SlimeStats {
        /// 標準モデルと当たり判定に掛ける体格倍率。
        float size;
        /// 出現時の体力。
        int hp;
        /// 追跡する速度（ワールド単位/秒）。
        float speed;
        /// 接触時のダメージ量。
        int damage;
        /// 経験値オーブ10粒を落とす抽選の基礎重み。
        int orbDropWeight;
        /// プレゼントを落とす確率（%）。
        int presentChance;
    };

    constexpr SlimeStats NormalStats{1.0f, 3, 30.0f, 2, 1, 1};
    constexpr SlimeStats RunnerStats{0.7f, 2, 57.0f, 2, 2, 1};
    constexpr SlimeStats BruteStats{1.8f, 12, 18.0f, 6, 5, 4};

    constexpr float SlimeFacingOffset = DirectX::XM_PI; // モデルの正面はゲームの+Zと逆向き
    // FBXを0.2倍・X軸-30ラジアンにしたとき、モデルの最下点は原点より約0.5下にある。
    constexpr float SlimeModelBottomY = -0.5f;
} // namespace

CEnemy::~CEnemy() {
    Uninit();
}

void CEnemy::Init() {
    m_body = std::make_unique<TestModel>();
    m_body->Init();
    // FBX が参照する元の Albedo.png は無いため、同梱の albedo.tga を使う。
    m_body->Load("assets/model/slime/Slime.fbx", "assets/model/slime", "assets/model/slime/albedo.tga", true);
    m_body->SetScale(m_modelScale); // 敵の体
    m_rotation.x = m_modelPitch; // スライムの見た目に合わせた傾き
    m_body->SetRotation(
        DirectX::SimpleMath::Vector3(m_rotation.x, m_rotation.y + SlimeFacingOffset, m_rotation.z));
}

void CEnemy::Update() {
    if (IsDead()) {
        return;
    }
    const float deltaSeconds = GameTime::DeltaSeconds();
    // 攻撃待ちとダッシュの周期を、フレーム数ではなく秒で進める。
    m_moveTime = std::fmod(m_moveTime + deltaSeconds, m_dashPeriod);
    GameTime::AdvanceCooldown(m_attackTimer, deltaSeconds);

    const float radius = GetCollisionSphere().radius;
    const Ground* ground = Ground::Current();
    if (const auto player = CombatEvents::FindPlayerTarget()) {
        // 仲間を避けたり壁に止められたりするので、実際に移動できた位置で体当たりを判定する。
        ChasePlayer(player->sphere, radius, deltaSeconds);
        TryContactAttack(*player, radius, ground);
    }
    if (ground) {
        m_position.y = ground->HeightAt(m_position.x, m_position.z) + radius;
    }
}

void CEnemy::ChasePlayer(const Collision::Sphere& target, float radius, float deltaSeconds) {
    const auto previousPosition = m_position;
    auto direction = target.center - m_position;
    direction.y = 0.0f;
    if (direction.LengthSquared() > 0.0001f) {
        m_rotation.y = atan2f(direction.x, direction.z);
    }

    // 同じ場所へ群がるスライムが一体に重ならないよう、近くの敵も移動方向の計算に使う。
    std::vector<EnemyCrowd::Neighbor> neighbors;
    const auto slimes = Game::GetInstance()->GetObjects<CEnemy>();
    neighbors.reserve(slimes.size());
    for (auto slime : slimes) {
        if (slime != this && !slime->IsDead() && slime->GetActive()) {
            const auto sphere = slime->GetCollisionSphere();
            neighbors.push_back({sphere.center, sphere.radius, reinterpret_cast<std::uintptr_t>(slime)});
        }
    }

    // 高速型のダッシュも含めて移動量を制限し、大型・小型の半径で互いを押し分ける。
    const float dash =
        m_variant == SlimeVariant::Runner && m_moveTime < m_dashDuration ? m_dashMultiplier : 1.0f;
    const float speed = m_speed * EnemyVariants::Get(GetRarity()).speedMultiplier * dash;
    m_position = EnemyCrowd::Move(m_position, target.center, radius, target.radius, speed, deltaSeconds,
                                  neighbors, reinterpret_cast<std::uintptr_t>(this));
    for (auto forest : Game::GetInstance()->GetObjects<CForestStage>()) {
        m_position = forest->ConstrainMovement(previousPosition, m_position, radius);
    }
}

void CEnemy::TryContactAttack(const PlayerTarget& player, float radius, const Ground* ground) {
    const auto& target = player.sphere;
    // 真上から見た二つの判定球は円になる。中心間の水平距離が半径の合計より短ければ円が重なる。
    auto separation = target.center - m_position;
    separation.y = 0;
    const float hitRange = radius + target.radius;
    const bool attackReady = m_attackTimer <= 0.0f;
    const bool inHorizontalRange = separation.LengthSquared() < hitRange * hitRange;
    if (!attackReady || !inHorizontalRange) {
        return;
    }

    // 体当たりは体の中心の高さまで届く。斜面でもプレイヤーの足元の地表を基準にする。
    const float floor = ground ? ground->HeightAt(target.center.x, target.center.z) : m_position.y - radius;
    if (target.center.y - target.radius <= floor + radius) {
        // 相手のIDと攻撃力を渡す。装甲と無敵時間を考慮してHPの減少量を決めるのは、プレイヤー側のTakeDamage。
        CombatEvents::RequestDamage({player.id, SupportedOutgoingDamage(m_damage)});
        m_attackTimer += m_contactInterval;
    }
}

void CEnemy::SetVariant(SlimeVariant variant) {
    m_variant = variant;
    // 小型は追い込み役、大型は高耐久・高報酬の敵として調整する。
    const SlimeStats& stats = variant == SlimeVariant::Runner  ? RunnerStats
                              : variant == SlimeVariant::Brute ? BruteStats
                                                               : NormalStats;
    m_size = stats.size;
    m_hp = EnemyVariants::Health(stats.hp, GetRarity());
    m_speed = stats.speed;
    m_damage = stats.damage;
    m_orbDropWeight = stats.orbDropWeight;
    m_dropPercent = stats.presentChance;
}

void CEnemy::SetRarity(EnemyRarity rarity) {
    EnemyTarget::SetRarity(rarity);
    // 体格・役割を保ち、再設定でもHP倍率を重ねない。
    SetVariant(m_variant);
}

DirectX::SimpleMath::Matrix CEnemy::BodyWorld(const EnemyHitPose& hit,
                                              DirectX::SimpleMath::Vector3& feet) const {
    using namespace DirectX::SimpleMath;
    feet = m_position - Vector3(0, m_collisionRadius * m_size, 0) + hit.offset;
    const float width = 1.0f + 0.12f * hit.recoil;
    const float height = 1.0f - 0.22f * hit.recoil;
    // 素材の傾きを補正してから足元を原点に押しつぶす。体格・向きに関わらず接地を保つ。
    return Matrix::CreateScale(m_modelScale * m_size) *
           Matrix::CreateFromYawPitchRoll(m_rotation.y + SlimeFacingOffset, m_rotation.x, m_rotation.z) *
           Matrix::CreateTranslation(0, -SlimeModelBottomY * m_size, 0) *
           Matrix::CreateScale(width, height, width) * Matrix::CreateTranslation(feet);
}

void CEnemy::Draw(Camera* cam) {
    if (m_body) {
        const auto hit = HitPose();
        DirectX::SimpleMath::Vector3 feet;
        const auto world = BodyWorld(hit, feet);
        m_body->DrawWorld(cam, world, EnemyVariants::Tint(EnemySpecies::Slime, GetRarity()), hit.flash);
    }
}

void CEnemy::Uninit() {
    if (m_body) {
        m_body->Uninit();
        m_body.reset();
    }
}

void CEnemy::OnHit(int& damage) {
    if (IsDead() || damage <= 0) {
        return;
    }
    // 共通の被弾処理ではダメージだけを扱い、爆発と画面揺れはミサイルの命中処理に任せる。
    m_hp -= SupportedIncomingDamage(damage); // 攻撃元のダメージ値は変更しない。

    // 撃破時点の足元と姿勢を演出に渡すと、生きていた位置から倒れる動きが続く。
    if (m_hp <= 0) {
        const auto hit = HitPose();
        DirectX::SimpleMath::Vector3 feet;
        const auto world = BodyWorld(hit, feet);
        SlimeFlyDeath::StartSlime(std::move(m_body), world, feet,
                                  EnemyVariants::Tint(EnemySpecies::Slime, GetRarity()), hit.flash);
        Defeat(m_orbDropWeight, m_dropPercent);
    }
}
