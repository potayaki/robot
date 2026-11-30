/// @file CBossEnemy.cpp
/// @brief 種族ごとの攻撃と予告を共通のボス戦へ接続する。
#include "CBossEnemy.h"
#include "Ground.h"
#include "CBossBattle.h"
#include "CEmitter.h"
#include "CPlayer.h"
#include "Game.h"
#include "GameSettings.h"
#include "GroundProjection.h"
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
    constexpr float SporeRadius = 55.0f;
    constexpr float SpiritRadius = 7.0f;
    constexpr float SpiritSpeed = 135.0f;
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
    constexpr float SporeHeight = 35.0f;
    constexpr float LandingRippleSeconds = 0.36f;
    constexpr int MotesPerSpore = 12;
    // 胞子3面と粒、または地上の進路・着地点・空中の降下線をまとめて転送する。
    constexpr int EffectVertexCapacity =
        (std::max)(3 * (GroundProjection::MaxStripVertices + 6 * MotesPerSpore),
                   2 * GroundProjection::MaxStripVertices + 6 * GroundProjection::MaxStripSegments);

    // bossAttackMarkPS.hlsl へ形、種族、フェーズ進捗、攻撃中フラグを頂点ごとに渡す。
    enum class AttackMark {
        Lane,
        Target,
        Landing,
        Mote,
        DivePath
    };

    Color MarkParameters(AttackMark mark, BossKind kind, float progress, bool active) {
        return {static_cast<float>(mark), static_cast<float>(kind), progress, active ? 1.0f : 0.0f};
    }

    void AppendTarget(std::vector<VERTEX_3D>& vertices, const GroundProjection& ground, const Vector3& center,
                      float radius, const Color& parameters) {
        const Vector3 offset = Vector3::UnitZ * radius;
        const size_t first = vertices.size();
        ground.AppendStrip(vertices, center - offset, center + offset, Vector3::UnitX * radius, parameters);
        for (size_t i = first; i < vertices.size(); ++i) {
            const Vector3 local = vertices[i].position - center;
            vertices[i].uv = {local.x / radius, 0.5f + 0.5f * local.z / radius};
        }
    }

    // eye指定時は降下線を飛行高度でカメラに向け、地面の帯は接線に直交する判定幅で接地させる。
    // 通過済みの区間だけを切り落とし、UVには全経路上の距離を使って矢印の間隔を保つ。
    void AppendRushRibbon(std::vector<VERTEX_3D>& vertices, const BossRushPath& path, float first,
                          float halfWidth, const GroundProjection& ground, const Color& parameters,
                          const Vector3* eye = nullptr) {
        constexpr float cellSize = 16.0f;
        const float length = path.Length() * (1.0f - first);
        if (length < 0.01f) {
            return;
        }
        const float pathSegments = BossRushPath::Segments * (1.0f - first);
        const int segments =
            std::clamp(static_cast<int>(std::ceil((std::max)(pathSegments, length / cellSize))), 1,
                       GroundProjection::MaxStripSegments);
        const int columns = eye ? 1
                                : std::clamp(static_cast<int>(std::ceil(2 * halfWidth / cellSize)), 1,
                                             GroundProjection::MaxStripColumns);
        std::array<VERTEX_3D, GroundProjection::MaxStripColumns + 1> previous{}, current{};
        Vector3 lastSide = Vector3::UnitX;
        for (int i = 0; i <= segments; ++i) {
            const float along = std::lerp(first, 1.0f, static_cast<float>(i) / segments);
            const Vector3 center = path.Position(along);
            const Vector3 tangent = path.Tangent(along);
            Vector3 side = eye ? tangent.Cross(*eye - center) : Vector3(tangent.z, 0, -tangent.x);
            if (side.LengthSquared() > 0.000001f) {
                side.Normalize();
                // 降下線がカメラを向いても、隣り合う断面の表裏を反転させない。
                if (eye && side.Dot(lastSide) < 0.0f) {
                    side = -side;
                }
                lastSide = side;
            }
            for (int col = 0; col <= columns; ++col) {
                const float across = 2.0f * col / columns - 1.0f;
                const Vector3 position = center + lastSide * (halfWidth * across);
                auto& vertex = current[col];
                if (eye) {
                    vertex.position = position;
                    vertex.color = parameters;
                } else {
                    vertex = ground.Vertex(position, parameters);
                }
                vertex.uv = {across, along};
            }
            if (i != 0) {
                for (int col = 0; col < columns; ++col) {
                    vertices.insert(vertices.end(), {previous[col], previous[col + 1], current[col],
                                                     current[col], previous[col + 1], current[col + 1]});
                }
            }
            previous = current;
        }
    }

    void AppendSporeMotes(std::vector<VERTEX_3D>& vertices, const GroundProjection& ground,
                          const Vector3& center, const Matrix& cameraWorld, float elapsed, float seed) {
        for (int i = 0; i < MotesPerSpore; ++i) {
            const float age = std::fmod(elapsed * 1.15f + i * 0.618f + seed, 1.0f);
            const float angle = i * 2.4f + seed + age * 0.65f;
            const float radius = SporeRadius * (0.2f + 0.54f * (i % 4) / 3.0f + 0.12f * age);
            const Vector3 foot = center + Vector3(std::cos(angle), 0, std::sin(angle)) * radius;
            const Vector3 position = ground.Point(foot, 2.0f + age * (SporeHeight - 2.0f));
            const float size = 2.3f + 1.6f * std::sin(DirectX::XM_PI * age);
            const Vector3 right = cameraWorld.Right() * size;
            const Vector3 up = cameraWorld.Up() * size;
            const auto corner = [&](float u, float v) {
                VERTEX_3D vertex{};
                vertex.position = position + right * u + up * v;
                vertex.color = MarkParameters(AttackMark::Mote, BossKind::Mushroom, age, true);
                vertex.uv = {u, v};
                return vertex;
            };
            const auto a = corner(-1, -1), b = corner(1, -1), c = corner(-1, 1), d = corner(1, 1);
            vertices.insert(vertices.end(), {a, b, c, c, b, d});
        }
    }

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
    m_orbitSign = 1;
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
        m_shader.Create("shader/unlitTextureVS.hlsl", "shader/bossAttackMarkPS.hlsl");
        m_effectVertices.resize(EffectVertexCapacity);
        m_effectBuffer.Create(m_effectVertices);
        m_effectVertices.clear();
        D3D11_RASTERIZER_DESC desc{};
        desc.FillMode = D3D11_FILL_SOLID;
        desc.CullMode = D3D11_CULL_NONE;
        desc.DepthClipEnable = TRUE;
        desc.MultisampleEnable = TRUE;
        m_effectsReady = SUCCEEDED(
            Renderer::GetDevice()->CreateRasterizerState(&desc, m_effectRasterizer.ReleaseAndGetAddressOf()));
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

void CBossEnemy::EnterPhase(CPlayer* player) {
    if (GetPhase() == Phase::Charge) {
        GameSettings::PlayBossAttackSound();
    }
    if (GetPhase() == Phase::Windup) {
        GameSettings::PlayBossWarningSound();
        const Ground* ground = Ground::Current();
        m_attackHit = false;
        m_attackStart = m_position;
        m_chargeDirection = HorizontalDirection(m_position, player->GetPosition());
        m_rotation.y = std::atan2(m_chargeDirection.x, m_chargeDirection.z);
        m_attackTarget = player->GetCollisionSphere().center;
        if (m_kind == BossKind::Fly) {
            m_attackTarget += m_chargeDirection * 70.0f;
            m_attackTarget = Constrain(m_attackTarget, BossRadius(m_kind));
            m_attackTarget.y = (ground ? ground->HeightAt(m_attackTarget.x, m_attackTarget.z) : m_groundY) +
                               BossRadius(m_kind);
        } else if (m_kind == BossKind::Boar || m_kind == BossKind::Slime) {
            const float speed = m_kind == BossKind::Boar ? BoarSpeed : SlimeSpeed;
            const float distance = speed * m_attack.Duration(Phase::Charge);
            m_attackTarget = Constrain(m_attackStart + m_chargeDirection * distance, BossRadius(m_kind));
        } else if (m_kind == BossKind::Ghost) {
            AimSpiritVolley();
        } else if (m_kind == BossKind::Mushroom) {
            const Vector3 side(m_chargeDirection.z, 0, -m_chargeDirection.x);
            for (size_t i = 0; i < m_spores.size(); ++i) {
                m_spores[i] =
                    Constrain(m_attackTarget + side * (static_cast<float>(i) - 1.0f) * 100.0f, SporeRadius);
                m_spores[i].y = (ground ? ground->HeightAt(m_spores[i].x, m_spores[i].z) : m_groundY) + 1.0f;
            }
        }
        if (HasRush(m_kind)) {
            m_rushPath.Build(m_kind, m_attackStart, m_attackTarget,
                             [&](float x, float z) { return ground ? ground->HeightAt(x, z) : m_groundY; });
            m_attackTarget = m_rushPath.Position(1);
            const Vector3 heading = m_attackTarget - m_attackStart;
            if (heading.x * heading.x + heading.z * heading.z > 0.0001f) {
                m_rotation.y = std::atan2(heading.x, heading.z);
            }
        }
    } else if (GetPhase() == Phase::Charge && m_kind == BossKind::Ghost) {
        for (const auto& direction : SpiritDirections(m_attackStart, m_attackTarget, m_chargeDirection)) {
            m_shots.push_back({m_attackStart, direction * SpiritSpeed});
        }
    } else if (GetPhase() == Phase::Recover) {
        m_orbitSign = -m_orbitSign;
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
        Vector3 end = m_attackStart + directions[i] * (SpiritSpeed * SpiritShot::Lifetime);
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
            constexpr int boundarySteps = 12; // 最大射程540を0.14ワールド単位以内まで絞る。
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
    const auto players = Game::GetInstance()->GetObjects<CPlayer>();
    if (players.empty() || players[0]->GetHp() <= 0) {
        m_shots.clear();
        return;
    }
    auto player = players[0];
    float remaining = GameTime::DeltaSeconds();
    // フェーズ境界をまたぐ時間を次の動作へ渡し、FPSで予告や突進時間が変わらないようにする。
    while (remaining > 0.000001f && player->GetHp() > 0) {
        const float previousProgress = m_attack.Progress();
        const float step = m_attack.Consume(remaining);
        remaining -= step;
        m_elapsed += step;
        GameTime::CountDown(m_damageCooldown, step);
        UpdateMovement(player, step, previousProgress);
        if (GetPhase() == Phase::Charge && HasRush(m_kind)) {
            EmitRushWake(previousProgress);
        }
        UpdateShots(player, step);
        UpdateModel(step);
        if (m_attack.Advance()) {
            EnterPhase(player);
        }
    }
    // 境界直後の描画にも新しい予告姿勢を反映する。
    UpdateModel(0);
}

void CBossEnemy::UpdateMovement(CPlayer* player, float seconds, float previousProgress) {
    const Phase phase = GetPhase();
    const bool rushing = phase == Phase::Charge && HasRush(m_kind);
    const Vector3 before = m_position;
    const Vector3 direction = HorizontalDirection(m_position, player->GetPosition());
    Vector3 offset = player->GetPosition() - m_position;
    offset.y = 0;
    const float distance = offset.Length();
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
        const float travel = BossRushPath::Travel(m_attack.Progress());
        m_position = m_rushPath.Position(travel);
    } else if (phase == Phase::Recover && m_kind == BossKind::Ghost) {
        // 発射後に横へ退避する。移動中も照準・被弾の対象になる。
        m_position += Vector3(direction.z, 0, -direction.x) * (m_orbitSign * 90.0f * seconds);
    }
    const Ground* ground = Ground::Current();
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
    const auto target = player->GetCollisionSphere();
    const float hitRadius = BossRadius(m_kind) + target.radius;
    const bool striking = phase == Phase::Charge && (m_kind == BossKind::Fly || m_kind == BossKind::Boar);
    if (m_damageCooldown <= 0 && (!striking || !m_attackHit)) {
        const auto hits = [&](const Vector3& a, const Vector3& b) {
            return Collision::DistanceSquaredPointToSegment(target.center, {a, b}) <= hitRadius * hitRadius;
        };
        const bool contact = rushing ? m_rushPath.AnySegment(BossRushPath::Travel(previousProgress),
                                                             BossRushPath::Travel(m_attack.Progress()), hits)
                                     : hits(before, m_position);
        if (contact) {
            const int damage = phase == Phase::Charge ? ChargeDamage : ContactDamage;
            player->TakeDamage(SupportedOutgoingDamage(damage));
            m_damageCooldown = 0.8f;
            m_attackHit = striking;
        }
    }
    if (m_kind == BossKind::Mushroom && phase == Phase::Charge && m_damageCooldown <= 0) {
        const float targetGround = ground ? ground->HeightAt(target.center.x, target.center.z) : m_groundY;
        for (const auto& center : m_spores) {
            Vector3 horizontal = target.center - center;
            horizontal.y = 0;
            const float reach = SporeRadius + target.radius;
            if (horizontal.LengthSquared() <= reach * reach &&
                target.center.y - target.radius <= targetGround + SporeHeight) {
                player->TakeDamage(SupportedOutgoingDamage(SporeDamage));
                m_damageCooldown = 0.85f;
                break;
            }
        }
    }
}

void CBossEnemy::UpdateShots(CPlayer* player, float seconds) {
    const auto target = player->GetCollisionSphere();
    const Ground* ground = m_shots.empty() ? nullptr : Ground::Current();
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
            player->TakeDamage(SupportedOutgoingDamage(SpiritDamage));
            shot.remaining = 0;
        }
        if ((!ground && shot.position.y <= m_groundY + SpiritRadius) || SpiritOutsideArena(shot.position)) {
            shot.remaining = 0;
        }
    }
    std::erase_if(m_shots, [](const SpiritShot& shot) { return shot.remaining <= 0; });
}

void CBossEnemy::EmitRushWake(float previousProgress) {
    constexpr float wakeSpacing = 9.0f;
    const float length = m_rushPath.Length();
    if (length < 1.0f) {
        return;
    }
    const int count = static_cast<int>(std::ceil(length / wakeSpacing));
    const int last = static_cast<int>(BossRushPath::Travel(previousProgress) * count);
    const int now = static_cast<int>(BossRushPath::Travel(m_attack.Progress()) * count);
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

void CBossEnemy::OnHit(int& damage) {
    if (IsDead() || damage <= 0) {
        return;
    }
    m_hp = (std::max)(0, m_hp - SupportedIncomingDamage(damage));
    if (m_hp > 0) {
        return;
    }
    m_shots.clear();
    constexpr int BossOrbDropWeight = 15;
    Defeat(BossOrbDropWeight, 100);
    for (auto battle : Game::GetInstance()->GetObjects<CBossBattle>()) {
        battle->OnBossDefeated(m_kind);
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
            return u8"胞子　紫の円の外へ";
        case BossKind::Ghost:
            return u8"扇状の霊弾　弾道の間を抜けよう";
        default:
            return u8"突進　進路の外へ横移動";
    }
}

void CBossEnemy::DrawEffects(Camera* camera) {
    if (IsDead() || !GetActive()) {
        return;
    }
    const bool warning = GetPhase() == Phase::Windup;
    if (m_ghost) {
        if (warning) {
            const float progress = m_attack.Progress();
            const Color warningColor(0.78f, 0.26f + 0.45f * progress, 1, 1);
            for (const auto& end : m_spiritEnds) {
                m_ghost->DrawBeam(camera, m_attackStart, end, 2.0f + 2.5f * progress, warningColor);
            }
        }
        for (const auto& shot : m_shots) {
            m_ghost->DrawBossSpirit(camera, shot.position, shot.velocity, SpiritRadius);
        }
        return;
    }
    const bool active = GetPhase() == Phase::Charge;
    const float phaseSeconds = m_attack.Duration() - m_attack.Remaining();
    const bool landing =
        m_kind == BossKind::Fly && GetPhase() == Phase::Recover && phaseSeconds < LandingRippleSeconds;
    if (!m_effectsReady || (!warning && !active && !landing)) {
        return;
    }
    camera->SetCamera();
    const GroundProjection ground(Ground::Current(), m_groundY);
    const float progress = m_attack.Progress();
    const Color target = MarkParameters(AttackMark::Target, m_kind, progress, active);
    auto& vertices = m_effectVertices;
    vertices.clear();
    if (landing) {
        AppendTarget(vertices, ground, m_attackTarget, BossRadius(m_kind) * 1.65f,
                     MarkParameters(AttackMark::Landing, m_kind, phaseSeconds / LandingRippleSeconds, false));
    } else if (m_kind == BossKind::Mushroom) {
        for (const Vector3& spore : m_spores) {
            AppendTarget(vertices, ground, spore, SporeRadius, target);
        }
        if (active) {
            const Matrix cameraWorld = camera->GetViewMatrix().Transpose();
            for (size_t i = 0; i < m_spores.size(); ++i) {
                AppendSporeMotes(vertices, ground, m_spores[i], cameraWorld, phaseSeconds, i * 0.32f);
            }
        }
    } else {
        const float radius = BossRadius(m_kind);
        const float travel = BossRushPath::Travel(progress);
        const float first = active ? travel : 0.0f;
        AppendRushRibbon(vertices, m_rushPath, first, radius, ground,
                         MarkParameters(AttackMark::Lane, m_kind, travel, active));
        AppendTarget(vertices, ground, m_attackTarget, radius, target);
        if (m_kind == BossKind::Fly) {
            constexpr float diveHalfWidth = 2.8f;
            const Vector3 eye = camera->GetViewMatrix().Invert().Translation();
            AppendRushRibbon(vertices, m_rushPath, first, diveHalfWidth, ground,
                             MarkParameters(AttackMark::DivePath, m_kind, travel, active), &eye);
        }
    }
    assert(vertices.size() <= EffectVertexCapacity);
    m_effectBuffer.Modify(vertices);
    auto context = Renderer::GetDeviceContext();
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
    float factors[4]{};
    UINT mask = 0, stencil = 0;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    context->OMGetBlendState(blend.GetAddressOf(), factors, &mask);
    context->OMGetDepthStencilState(depth.GetAddressOf(), &stencil);
    context->RSGetState(rasterizer.GetAddressOf());
    context->IAGetPrimitiveTopology(&topology);
    Matrix world = Matrix::Identity;
    Renderer::SetWorldMatrix(&world);
    Renderer::SetUV(0, 0, 1, 1);
    Renderer::SetBlendState(BS_ALPHABLEND);
    Renderer::SetDepthEnable(false);
    context->RSSetState(m_effectRasterizer.Get());
    m_shader.SetGPU();
    m_effectBuffer.SetGPU();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(static_cast<UINT>(vertices.size()), 0);
    context->OMSetBlendState(blend.Get(), factors, mask);
    context->OMSetDepthStencilState(depth.Get(), stencil);
    context->RSSetState(rasterizer.Get());
    context->IASetPrimitiveTopology(topology);
}

void CBossEnemy::Uninit() {
    m_shots.clear();
    m_body.reset();
    m_boar.reset();
    m_mushroom.reset();
    m_ghost.reset();
    m_effectsReady = false;
    m_effectRasterizer.Reset();
    m_effectBuffer = VertexBuffer<VERTEX_3D>{};
    m_effectVertices.clear();
    m_shader = Shader{};
}
