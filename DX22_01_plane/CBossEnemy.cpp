/// @file CBossEnemy.cpp
/// @brief 種族ごとの攻撃と予告を共通のボス戦へ接続する。
#include "CBossEnemy.h"
#include "CBoarEnemy.h"
#include "MushroomGhostDeath.h"
#include "SlimeFlyDeath.h"
#include "Ground.h"
#include "CBossBattle.h"
#include "CEmitter.h"
#include "CombatEvents.h"
#include "Game.h"
#include "GameSettings.h"
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
    // 中央弾を挟む左右2組の偏角（ラジアン）。予告と発射で同じ方向を使う。
    constexpr std::array SpiritAngles{-0.44f, -0.22f, 0.0f, 0.22f, 0.44f};
    constexpr float BoarSpeed = 280.0f;
    constexpr float SlimeSpeed = 150.0f;
    constexpr float BoarScale = 22.85f;
    constexpr float FlyScale = 0.46f;
    constexpr float MushroomScale = 36.0f / 14.0f;
    constexpr float GhostScale = 30.0f / 16.0f;
    constexpr int ContactDamage = 8;
    constexpr int ChargeDamage = 15;
    constexpr int SporeDamage = 12;
    constexpr int SpiritDamage = 12;

    Vector3 HorizontalDirection(Vector3 from, Vector3 to) {
        Vector3 direction = to - from;
        direction.y = 0;
        if (direction.LengthSquared() < 0.0001f) {
            return Vector3(0, 0, 1);
        }
        direction.Normalize();
        return direction;
    }

    bool HasRush(BossKind kind) {
        return kind == BossKind::Slime || kind == BossKind::Boar || kind == BossKind::Fly;
    }

    std::array<Vector3, SpiritAngles.size()> SpiritDirections(Vector3 origin, Vector3 target,
                                                              Vector3 fallback) {
        Vector3 aim = target - origin;
        if (aim.LengthSquared() < 0.0001f) {
            aim = fallback;
        }
        aim.Normalize();
        std::array<Vector3, SpiritAngles.size()> directions;
        for (size_t i = 0; i < directions.size(); ++i) {
            directions[i] = Vector3::TransformNormal(aim, Matrix::CreateRotationY(SpiritAngles[i]));
        }
        return directions;
    }
} // namespace

void CBossEnemy::Init() {
    // 種類が確定するConfigureで、そのボスのモデルだけ読み込む。
    m_attack.Reset(m_kind);
}

void CBossEnemy::Configure(int hp, const Vector3& position, BossKind kind) {
    Uninit();
    m_kind = kind;
    m_maxHp = (std::max)(1, hp);
    m_hp = m_maxHp;
    m_position = position;
    m_groundY = position.y - BossHeight(kind);
    m_elapsed = m_damageCooldown = 0;
    m_attackHit = false;
    m_rushPassPending = false;
    m_orbitSign = 1;
    m_playerMotion = {};
    m_attack.Reset(kind);
    switch (kind) {
        case BossKind::Slime:
            m_body = std::make_unique<TestModel>();
            m_body->Init();
            m_body->Load("assets/model/slime/Slime.fbx", "assets/model/slime",
                         "assets/model/slime/albedo.tga", true);
            break;
        case BossKind::Fly:
            m_body = std::make_unique<TestModel>();
            m_body->Init();
            m_body->Load("assets/model/drone/Drone.fbx", "assets/model/drone",
                         "assets/model/drone/albedo.tga", true);
            break;
        case BossKind::Boar:
            m_boar = std::make_unique<BoarModel>();
            if (!m_boar->Init()) {
                Destroy();
            }
            break;
        case BossKind::Mushroom:
            m_mushroom = std::make_unique<MushroomModel>();
            if (!m_mushroom->Init()) {
                Destroy();
            }
            break;
        case BossKind::Ghost:
            m_ghost = GhostModel::Acquire();
            if (!m_ghost) {
                Destroy();
            }
            break;
        default:
            Destroy();
            return;
    }
    if (kind != BossKind::Ghost) {
        InitAttackEffects();
    }
    UpdateModel(0);
}

Vector3 CBossEnemy::Constrain(const Vector3& position, float radius) const {
    Vector3 result = position;
    for (auto battle : Game::GetInstance()->GetObjects<CBossBattle>()) {
        result = battle->ConstrainPosition(result, radius);
    }
    return result;
}

void CBossEnemy::EnterPhase(const PlayerTarget& player) {
    if (HasRush(m_kind)) {
        // 構えから突進終了まで引いた構図を保ち、予告された進路を回避中も見渡せるようにする。
        Game::GetInstance()->GetCamera()->SetBossRushFraming(GetPhase() == Phase::Windup ||
                                                             GetPhase() == Phase::Charge);
    }
    switch (GetPhase()) {
        case Phase::Windup:
            GameSettings::PlayBossWarningSound();
            PrepareAttack(player);
            break;
        case Phase::Charge:
            GameSettings::PlayBossAttackSound();
            m_rushPassPending = HasRush(m_kind) && m_rushPath.Length() > 0.001f &&
                                (player.position - m_position).Dot(m_chargeDirection) > 0;
            if (m_kind == BossKind::Ghost) {
                // 表示した射線をそのまま使う。2段目も自機を追うのは予告を出す瞬間まで。
                for (const auto& end : m_spiritEnds) {
                    const Vector3 ray = end - m_attackStart;
                    const float length = ray.Length();
                    if (length > 0.001f) {
                        m_shots.push_back({m_attackStart, ray * (BossRangedAim::SpiritSpeed / length),
                                           length / BossRangedAim::SpiritSpeed});
                    }
                }
            }
            break;
        case Phase::Recover:
            m_orbitSign = -m_orbitSign;
            break;
        case Phase::Approach:
            break;
    }
}

// 予告と実際の攻撃が一致するよう、攻撃の種類に合わせて進路や着地点をここで準備する。
void CBossEnemy::PrepareAttack(const PlayerTarget& player) {
    m_attackHit = false;
    // 予告を出す時点の位置で狙いを定める。プレイヤーは予告を見てから攻撃の進路を外れられる。
    m_attackStart = m_position;
    m_chargeDirection = HorizontalDirection(m_position, player.position);
    m_rotation.y = std::atan2(m_chargeDirection.x, m_chargeDirection.z);
    m_attackTarget = player.sphere.center;
    const Ground* ground = Ground::Current();
    const auto groundHeight = [&](float x, float z) { return ground ? ground->HeightAt(x, z) : m_groundY; };

    if (HasRush(m_kind)) {
        const float radius = BossRadius(m_kind);
        if (m_kind == BossKind::Fly) {
            m_attackTarget = Constrain(m_attackTarget + m_chargeDirection * 70.0f, radius);
            m_attackTarget.y = groundHeight(m_attackTarget.x, m_attackTarget.z) + radius;
        } else {
            const float speed = m_kind == BossKind::Boar ? BoarSpeed : SlimeSpeed;
            const float distance = speed * m_attack.Duration(Phase::Charge);
            m_attackTarget = Constrain(m_attackStart + m_chargeDirection * distance, radius);
        }
        m_rushPath.Build(m_kind, m_attackStart, m_attackTarget, groundHeight);
        m_attackTarget = m_rushPath.Position(1);
        const Vector3 heading = m_attackTarget - m_attackStart;
        if (heading.x * heading.x + heading.z * heading.z > 0.0001f) {
            m_chargeDirection = HorizontalDirection(m_attackStart, m_attackTarget);
            m_rotation.y = std::atan2(heading.x, heading.z);
        }
    } else if (m_kind == BossKind::Ghost) {
        const Vector3 target = m_attackTarget;
        m_attackTarget = Constrain(BossRangedAim::SpiritTarget(
                                       m_attackStart, target, m_playerMotion.Velocity(), m_attack.Duration()),
                                   player.sphere.radius);
        // 坂でも元の自機の足元からの高さを保つ。跳んだ自機を狙う場合も同じ。
        m_attackTarget.y +=
            groundHeight(m_attackTarget.x, m_attackTarget.z) - groundHeight(target.x, target.z);
        AimSpiritVolley();
    } else if (m_kind == BossKind::Mushroom) {
        m_spores = BossRangedAim::SporeCenters(m_attackTarget, m_playerMotion.Velocity(), m_chargeDirection,
                                               m_attack.Duration(), m_orbitSign);
        for (auto& center : m_spores) {
            center = Constrain(center, SporeRadius);
        }
        BossRangedAim::LeaveSporeExit(
            m_spores, m_attackTarget, player.sphere.radius, SporeRadius,
            [this](const Vector3& p, float radius) { return Constrain(p, radius); });
        for (auto& center : m_spores) {
            center.y = groundHeight(center.x, center.z) + 1.0f;
        }
    }
}

bool CBossEnemy::SpiritOutsideArena(const Vector3& position) const {
    return Vector3::DistanceSquared(Constrain(position, SpiritRadius), position) > 0.01f;
}

void CBossEnemy::AimSpiritVolley() {
    const auto directions = SpiritDirections(m_attackStart, m_attackTarget, m_chargeDirection);
    static_assert(std::tuple_size_v<decltype(directions)> == std::tuple_size_v<decltype(m_spiritEnds)>);
    const Ground* ground = Ground::Current();
    for (size_t i = 0; i < directions.size(); ++i) {
        Vector3 end =
            m_attackStart + directions[i] * (BossRangedAim::SpiritSpeed * BossRangedAim::SpiritLifetime);
        if (ground) {
            if (const auto hit = ground->FirstHit(m_attackStart, end, SpiritRadius)) {
                end = Vector3::Lerp(m_attackStart, end, *hit);
            }
        } else if (end.y < m_groundY + SpiritRadius) {
            const float fraction = (m_attackStart.y - m_groundY - SpiritRadius) / (m_attackStart.y - end.y);
            end = Vector3::Lerp(m_attackStart, end, fraction);
        }
        // 境界を越す場合も、元の射線上で部屋または円形バリアに触れる所まで描く。
        if (SpiritOutsideArena(end)) {
            Vector3 inside = m_attackStart;
            constexpr int boundarySteps = 13; // 最大射程1050を0.13ワールド単位以内まで絞る。

            // 内側の点と外側の点の中点を繰り返し調べ、射線の向きを保ったまま境界ぎりぎりまで長さを詰める。
            for (int step = 0; step < boundarySteps; ++step) {
                const Vector3 mid = (inside + end) * 0.5f;
                if (SpiritOutsideArena(mid)) {
                    end = mid;
                } else {
                    inside = mid;
                }
            }
            end = inside;
        }
        m_spiritEnds[i] = end;
    }
}

void CBossEnemy::Update() {
    if (IsDead()) {
        return;
    }
    const auto player = CombatEvents::FindPlayerTarget();
    if (!player || !player->alive) {
        m_shots.clear();
        return;
    }
    float remaining = GameTime::DeltaSeconds();

    // 移動先を狙うキノコとゴーストだけが、自機の移動の向きと速さを記録する。
    if (m_kind == BossKind::Mushroom || m_kind == BossKind::Ghost) {
        m_playerMotion.Observe(player->position, remaining);
    }
    if (Game::GetInstance()->GetCamera()->IsBossRevealActive()) {
        // 自機への復帰と最初の攻撃を同期させる。演出中もプレイヤーは動けるので、ボス側の接近と攻撃だけを待たせる。
        if (m_boar) {
            m_boar->Update(BoarMotion::Idle, remaining, 0);
        }
        return;
    }
    // フェーズ境界をまたぐ時間を次の動作へ渡し、FPSで予告や突進時間が変わらないようにする。
    // 直前の区間で接触や霊弾が致命傷になれば、このフレームに時間が残っていても次の区間へ進まない。
    while (remaining > 0.000001f && CombatEvents::IsPlayerAlive(player->id)) {
        const float previousProgress = m_attack.Progress();
        const float step = m_attack.Consume(remaining);
        remaining -= step;
        m_elapsed += step;
        GameTime::CountDown(m_damageCooldown, step);
        UpdateMovement(*player, step, previousProgress);
        UpdateShots(*player, step);
        UpdateModel(step);
        if (m_attack.Advance(m_hp <= m_maxHp / 2)) {
            EnterPhase(*player);
        }
    }
    // 境界直後の描画にも新しい予告姿勢を反映する。
    UpdateModel(0);
    Game::GetInstance()->GetCamera()->SetBossFramingTarget(GetVisualBounds().center);
}

Collision::Sphere CBossEnemy::GetVisualBounds() const {
    const auto bounds = BossModelBounds(m_kind);
    const Vector3 offset(std::sin(m_rotation.y) * bounds.forward, bounds.up,
                         std::cos(m_rotation.y) * bounds.forward);
    return {m_position + offset, bounds.radius};
}

void CBossEnemy::UpdateMovement(const PlayerTarget& player, float seconds, float previousProgress) {
    const Phase phase = GetPhase();
    const bool rushing = phase == Phase::Charge && HasRush(m_kind);
    // 同じ移動区間を位置、接触判定、通過エフェクトで使う。
    const float from = rushing ? BossRushPath::Travel(previousProgress) : 0.0f;
    const float to = rushing ? BossRushPath::Travel(m_attack.Progress()) : 0.0f;
    const Vector3 before = m_position;
    const Vector3 direction = HorizontalDirection(m_position, player.position);
    Vector3 offset = player.position - m_position;
    offset.y = 0;
    const float distance = offset.Length();
    const Ground* ground = Ground::Current();

    // 追跡中はボスごとに構える距離が違う。残りの距離を上限にして、次の攻撃の間合いで止まる。
    if (phase == Phase::Approach) {
        float speed = 22.0f;
        float stop = 37.0f;
        if (m_kind == BossKind::Boar) {
            speed = 55.0f;
            stop = 160.0f;
        }
        if (m_kind == BossKind::Mushroom) {
            speed = 28.0f;
            stop = 150.0f;
        }
        if (m_kind == BossKind::Fly || m_kind == BossKind::Ghost) {
            speed = 45.0f;
            stop = 180.0f;
        }
        m_position += direction * (std::min)(speed * seconds, (std::max)(0.0f, distance - stop));
        m_rotation.y = std::atan2(direction.x, direction.z);
        if (m_kind == BossKind::Fly || m_kind == BossKind::Ghost) {
            const Vector3 side(direction.z, 0, -direction.x);
            m_position += side * (m_orbitSign * 30.0f * seconds);
        }
    } else if (rushing) {
        // 突進中に地面が掘られたら経路の高さだけ合わせ直す。予告済みの水平位置はそのまま使う。
        if (m_kind != BossKind::Fly && ground && !ground->Craters().Offsets().empty()) {
            m_rushPath.ReprojectGround(BossHeight(m_kind),
                                       [ground](float x, float z) { return ground->HeightAt(x, z); });
        }
        m_position = m_rushPath.Position(to);
    } else if (phase == Phase::Recover && m_kind == BossKind::Ghost) {
        // 発射後に横へ退避する。移動中も照準・被弾の対象になる。
        m_position += Vector3(direction.z, 0, -direction.x) * (m_orbitSign * 90.0f * seconds);
    }
    if (!rushing) {
        m_position = Constrain(m_position, BossRadius(m_kind));
        if (ground) {
            m_groundY = ground->HeightAt(m_position.x, m_position.z);
        }
        if (m_kind == BossKind::Fly) {
            if (phase == Phase::Approach || phase == Phase::Recover) {
                const float hover = m_groundY + BossHeight(m_kind) + std::sin(m_elapsed * 2.5f) * 7.0f;
                m_position.y += std::clamp(hover - m_position.y, -65.0f * seconds, 65.0f * seconds);
            }
            m_position.y = (std::max)(m_position.y, m_groundY + BossRadius(m_kind));
        } else if (m_kind == BossKind::Ghost) {
            m_position.y = m_groundY + BossHeight(m_kind) + std::sin(m_elapsed * 2.5f) * 5.0f;
        } else {
            m_position.y = m_groundY + BossHeight(m_kind);
        }
    } else if (m_kind != BossKind::Fly) {
        // 地上種の描画の足元も、進路上の判定球と同じ高さを使う。
        m_groundY = m_position.y - BossHeight(m_kind);
    }
    const auto& target = player.sphere;
    const float hitRadius = BossRadius(m_kind) + target.radius;
    const bool striking = phase == Phase::Charge && (m_kind == BossKind::Fly || m_kind == BossKind::Boar);
    // この更新で通った区間の最近点を使い、高速で機体を横切ったときも接触とかすめを判別する。
    Vector3 closest = m_position;
    float distanceSq = Vector3::DistanceSquared(closest, target.center);
    const auto touchesPlayer = [&](const Vector3& a, const Vector3& b) {
        Vector3 point;
        const float d2 = Collision::DistanceSquaredPointToSegment(target.center, {a, b}, point);
        if (d2 < distanceSq) {
            closest = point;
            distanceSq = d2;
        }
        return distanceSq <= hitRadius * hitRadius;
    };

    // 坂や段差では始点と終点を直線で結ぶと実際の進路から外れる。突進中はたどった区間を順に調べる。
    const bool contact =
        rushing ? m_rushPath.AnySegment(from, to, touchesPlayer) : touchesPlayer(before, m_position);
    if (contact && m_damageCooldown <= 0 && (!striking || !m_attackHit)) {
        const int damage = phase == Phase::Charge ? ChargeDamage : ContactDamage;
        CombatEvents::RequestDamage({player.id, SupportedOutgoingDamage(damage)});
        m_damageCooldown = 0.8f;
        m_attackHit = striking;
    }
    if (rushing) {
        const Vector3 toPlayer = target.center - m_position;
        if (contact) {
            // 無敵時間中に機体へ重なった場合も、回避成功には数えない。
            m_rushPassPending = false;
        } else if (m_rushPassPending && toPlayer.Dot(m_chargeDirection) <= 0 &&
                   toPlayer.Dot(m_position - before) <= 0) {
            // 急降下では真上を過ぎてもまだ接近していることがある。離れ始めてから反応する。
            m_rushPassPending = false;
            // gap は機体とボスの当たり球の表面間距離。余裕が小さいほど、通過した側から強くカメラを押す。
            constexpr float nearMissMargin = 28.0f;
            const float gap = std::sqrt(distanceSq) - hitRadius;
            if (gap < nearMissMargin) {
                Game::GetInstance()->GetCamera()->KickForRushPass(closest, 1.0f - gap / nearMissMargin);
            }
        }
        EmitRushWake(from, to);
    } else if (m_kind == BossKind::Mushroom && phase == Phase::Charge && m_damageCooldown <= 0) {
        const float targetGround = ground ? ground->HeightAt(target.center.x, target.center.z) : m_groundY;
        for (const auto& center : m_spores) {
            Vector3 horizontal = target.center - center;
            horizontal.y = 0;
            const float reach = SporeRadius + target.radius;
            // 胞子の円に重なっていても、ジャンプで足元が胞子の高さを越えれば回避できる。
            if (horizontal.LengthSquared() <= reach * reach &&
                target.center.y - target.radius <= targetGround + SporeHeight) {
                CombatEvents::RequestDamage({player.id, SupportedOutgoingDamage(SporeDamage)});
                m_damageCooldown = 0.85f;
                break;
            }
        }
    }
}

void CBossEnemy::UpdateShots(const PlayerTarget& player, float seconds) {
    const auto& target = player.sphere;
    const Ground* ground = m_shots.empty() ? nullptr : Ground::Current();

    // 霊弾ごとに移動前の位置を残し、この更新で通過した区間まで命中判定に含める。
    for (auto& shot : m_shots) {
        const Vector3 before = shot.position;
        shot.position += shot.velocity * (std::min)(seconds, shot.remaining);
        shot.remaining -= seconds;
        if (ground) {
            if (const auto hit = ground->FirstHit(before, shot.position, SpiritRadius)) {
                shot.position = Vector3::Lerp(before, shot.position, *hit);
                shot.remaining = 0;
            }
        }
        const float radius = SpiritRadius + target.radius;
        if (Collision::DistanceSquaredPointToSegment(target.center, {before, shot.position}) <=
            radius * radius) {
            CombatEvents::RequestDamage({player.id, SupportedOutgoingDamage(SpiritDamage)});
            shot.remaining = 0;
        }
        if ((!ground && shot.position.y <= m_groundY + SpiritRadius) || SpiritOutsideArena(shot.position)) {
            shot.remaining = 0;
        }
    }
    std::erase_if(m_shots, [](const SpiritShot& shot) { return shot.remaining <= 0; });
}

void CBossEnemy::EmitRushWake(float fromDistanceFraction, float toDistanceFraction) {
    constexpr float wakeSpacing = 9.0f;
    const float length = m_rushPath.Length();
    if (length < 1.0f) {
        return;
    }

    // 前回と今回の距離を発生位置の番号に直す。低いフレームレートで複数箇所を通り越したときも軌跡をつなげる。
    const int count = static_cast<int>(std::ceil(length / wakeSpacing));
    const int last = static_cast<int>(fromDistanceFraction * count);
    const int now = static_cast<int>(toDistanceFraction * count);
    if (last == now) {
        return;
    }
    const auto pools = Game::GetInstance()->GetObjects<ParticleManager>();
    if (!pools.empty()) {
        for (int i = last + 1; i <= now; ++i) {
            CEmitter::EmitRushWake(*pools.front(), m_kind, m_rushPath, i, count);
        }
    }
}

void CBossEnemy::UpdateModel(float seconds) {
    if (m_body && m_kind == BossKind::Slime) {
        m_body->SetPosition(m_position.x, m_position.y - BossRadius(m_kind) + 1.75f, m_position.z);
        m_body->SetRotation(Vector3(-30.0f, m_rotation.y + DirectX::XM_PI, 0));
        const bool windup = GetPhase() == Phase::Windup;
        m_body->SetScale(Vector3(windup ? 0.78f : 0.7f, windup ? 0.56f : 0.7f, 0.7f));
    } else if (m_body && m_kind == BossKind::Fly) {
        const Vector3 center(0, -2.9281f, -66.2454f);
        const Matrix rotation = Matrix::CreateRotationY(m_rotation.y);
        m_body->SetScale(FlyScale);
        m_body->SetRotation(Vector3(0, m_rotation.y, 0));
        m_body->SetPosition(m_position - Vector3::TransformNormal(center * FlyScale, rotation));
    }
    if (m_boar) {
        constexpr BoarMotion motions[] = {BoarMotion::Run, BoarMotion::Windup, BoarMotion::Charge,
                                          BoarMotion::Recover};
        m_boar->Update(motions[static_cast<int>(GetPhase())], seconds, m_attack.Progress());
    }
}

EnemyDeath* CBossEnemy::CreateDeathAnimation() {
    const Vector3 feet(m_position.x, m_groundY, m_position.z);
    const Color originalColor(1, 1, 1, 0);
    switch (m_kind) {
        case BossKind::Slime:
        case BossKind::Fly: {
            if (!m_body) {
                return nullptr;
            }
            const auto world = m_body->GetWorldMatrix();
            if (m_kind == BossKind::Slime) {
                return SlimeFlyDeath::StartSlime(std::move(m_body), world, feet);
            }
            return SlimeFlyDeath::StartFly(std::move(m_body), world, m_position, m_rotation.y,
                                           GetVisualBounds().radius);
        }
        case BossKind::Boar:
            return SpawnBoarDeath(std::move(m_boar), feet, m_rotation.y, BoarScale, originalColor);
        case BossKind::Mushroom: {
            const bool flash = GetPhase() == Phase::Windup && static_cast<int>(m_elapsed * 10) % 2 == 0;
            return MushroomGhostDeath::SpawnMushroom(std::move(m_mushroom), feet, m_rotation.y, MushroomScale,
                                                     originalColor, flash);
        }
        case BossKind::Ghost:
            return MushroomGhostDeath::SpawnGhost(std::move(m_ghost), m_position, m_rotation.y, GhostScale,
                                                  originalColor);
        default:
            return nullptr;
    }
}

void CBossEnemy::OnHit(int& damage) {
    if (IsDead() || damage <= 0) {
        return;
    }
    m_hp = (std::max)(0, m_hp - SupportedIncomingDamage(damage));
    if (m_hp > 0) {
        return;
    }

    // ボスが倒れたら飛行中の弾を消し、死亡演出を戦闘管理側に引き渡す。
    m_shots.clear();
    EnemyDeath* death = CreateDeathAnimation();
    constexpr int BossOrbDropWeight = 15;
    Defeat(BossOrbDropWeight, 100);
    for (auto battle : Game::GetInstance()->GetObjects<CBossBattle>()) {
        battle->OnBossDefeated(m_kind, death);
    }
}

void CBossEnemy::Draw(Camera* camera) {
    if (IsDead()) {
        return;
    }
    if (m_body) {
        m_body->Draw(camera);
    }
    if (m_boar) {
        m_boar->Draw(camera, Vector3(m_position.x, m_groundY, m_position.z), m_rotation.y, BoarScale);
    }
    if (m_mushroom) {
        const bool flash = GetPhase() == Phase::Windup && static_cast<int>(m_elapsed * 10) % 2 == 0;
        m_mushroom->Draw(camera, Vector3(m_position.x, m_groundY, m_position.z), m_rotation.y, flash,
                         MushroomScale);
    }
    if (m_ghost) {
        m_ghost->Draw(camera, m_position, m_rotation.y, GhostScale);
    }
}

const char8_t* CBossEnemy::GetAttackNotice() const {
    if (GetPhase() == Phase::Recover) {
        if (m_kind == BossKind::Ghost) {
            return m_shots.empty() ? u8"退避するボスを追撃" : u8"飛んでくる霊弾をかわして追撃";
        }
        if (m_kind == BossKind::Fly) {
            return u8"上昇するボスを狙おう";
        }
        return u8"動きが止まったボスを狙おう";
    }
    if (GetPhase() == Phase::Approach) {
        return m_shots.empty() ? u8"距離を保って攻撃" : u8"残った霊弾をかわそう";
    }
    switch (m_kind) {
        case BossKind::Fly:
            return u8"急降下　進路と着地点の円から離れよう";
        case BossKind::Boar: {
            const int leg = m_attack.ChargeCount() + (GetPhase() == Phase::Windup ? 1 : 0);
            return leg == 1 ? u8"連続突進 1/2　横へ避け、次の突進に注意" : u8"連続突進 2/2　新しい進路の外へ";
        }
        case BossKind::Mushroom:
            return u8"先回り胞子　進路を変えて紫の円の外へ";
        case BossKind::Ghost:
            if (m_attack.AttacksPerCycle() == 2) {
                const int volley = m_attack.ChargeCount() + (GetPhase() == Phase::Windup ? 1 : 0);
                return volley == 1 ? u8"連続霊弾 1/2　次の射線にも注意" : u8"連続霊弾 2/2　新しい射線の外へ";
            }
            return u8"扇状の霊弾　進路を変えて射線の外へ";
        default:
            return u8"突進　進路の外へ横移動";
    }
}

void CBossEnemy::Uninit() {
    m_shots.clear();
    m_body.reset();
    m_boar.reset();
    m_mushroom.reset();
    m_ghost.reset();
    ReleaseAttackEffects();
}
