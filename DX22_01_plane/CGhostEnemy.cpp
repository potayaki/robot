/// @file CGhostEnemy.cpp
/// @brief 支援線と強化効果を同じ対象選択で処理し、孤立時は霊弾で攻撃する。
#include "CGhostEnemy.h"
#include "MushroomGhostDeath.h"
#include "Game.h"
#include "Ground.h"
#include "CombatEvents.h"
#include "CEnemy.h"
#include "CBossBattle.h"
#include "CForestStage.h"
#include "imgui.h"
#include <cmath>
using namespace DirectX::SimpleMath;

GhostSupport::Settings& CGhostEnemy::SupportSettings() {
    static GhostSupport::Settings settings;
    return settings;
}

void CGhostEnemy::Init() {
    m_model = GhostModel::Acquire();
    if (!m_model) {
        Destroy();
    }
    const Ground* ground = Ground::Current();
    m_position.y =
        (ground ? ground->HeightAt(m_position.x, m_position.z) : ForestLayout::GroundY) + HoverHeight;
}

void CGhostEnemy::SetRarity(EnemyRarity rarity) {
    EnemyTarget::SetRarity(rarity);
    m_hp = EnemyVariants::Health(BaseHp, GetRarity());
}

std::vector<EnemyTarget*> CGhostEnemy::GetSupportTargets() const {
    // ポインタを次フレームへ保持せず、その時点の生存者だけを参照する。
    // Ghost死亡直後の同一フレームでも、描画・与ダメージ・被ダメージすべてで支援が消える。
    const auto player = CombatEvents::FindPlayerTarget();
    if (IsDead() || !GetActive() || !player || !player->alive) {
        return {};
    }
    const auto enemies = Game::GetInstance()->GetObjects<EnemyTarget>();
    std::vector<GhostSupport::Candidate> candidates;
    for (size_t i = 0; i < enemies.size(); ++i) {
        auto enemy = enemies[i];
        candidates.push_back(
            {i, (enemy->GetPosition() - m_position).LengthSquared(),
             !enemy->IsDead() && enemy->GetActive() && dynamic_cast<CGhostEnemy*>(enemy) == nullptr});
    }
    std::vector<EnemyTarget*> result;
    for (size_t index : GhostSupport::Select(candidates, SupportSettings(), true)) {
        result.push_back(enemies[index]);
    }
    return result;
}

void CGhostEnemy::Update() {
    if (IsDead()) {
        return;
    }
    const auto player = CombatEvents::FindPlayerTarget();
    if (!player || !player->alive) {
        m_shots.clear();
        return;
    }
    const float dt = GameTime::DeltaSeconds();
    const auto previousPosition = m_position;
    const auto forests = Game::GetInstance()->GetObjects<CForestStage>();
    Vector3 direction = player->position - m_position;
    direction.y = 0;
    const float distance = direction.Length();
    if (distance > 0.0001f) {
        direction /= distance;
    } else {
        direction = Vector3(0, 0, 1);
    }

    // 自機に近すぎると離れ、遠すぎると追う。その移動後に森の壁を越えていないか確認する。
    const float speed = m_moveSpeed * EnemyVariants::Get(GetRarity()).speedMultiplier;
    m_position += direction * GhostSupport::Travel(distance, speed, dt, m_nearDistance, m_farDistance);
    m_rotation.y = std::atan2(direction.x, direction.z);
    m_elapsed += dt;
    for (auto forest : forests) {
        m_position = forest->ConstrainMovement(previousPosition, m_position, CollisionRadius);
    }
    const Ground* ground = Ground::Current();
    const float groundY = ground ? ground->HeightAt(m_position.x, m_position.z) : ForestLayout::GroundY;
    m_position.y = groundY + HoverHeight + std::sin(m_elapsed * 2.5f) * 4.0f;

    const auto& playerSphere = player->sphere;
    for (auto& shot : m_shots) {
        const Vector3 before = shot.position;
        shot.position += shot.velocity * (std::min)(dt, shot.remaining);
        shot.remaining -= dt;
        for (auto forest : forests) {
            const auto constrained = forest->ConstrainMovement(before, shot.position, ShotRadius);
            if ((constrained - shot.position).LengthSquared() > 0.0001f) {
                shot.position = constrained;
                shot.remaining = 0;
            }
        }
        if (ground) {
            if (const auto hit = ground->FirstHit(before, shot.position, ShotRadius)) {
                shot.position = Vector3::Lerp(before, shot.position, *hit);
                shot.remaining = 0;
            }
        }
        const float radius = playerSphere.radius + ShotRadius;
        // 移動区間全体で判定し、低FPSでもプレイヤーを飛び越えない。
        if (Collision::DistanceSquaredPointToSegment(playerSphere.center, {before, shot.position}) <=
            radius * radius) {
            CombatEvents::RequestDamage({player->id, SupportedOutgoingDamage(m_shotDamage)});
            shot.remaining = 0;
        }
    }
    std::erase_if(m_shots, [](const SpiritShot& shot) { return shot.remaining <= 0; });
    // 支援に切り替わっても、すでに撃った霊弾は飛び続ける。この分岐で止めるのは次の発射だけ。
    if (!GetSupportTargets().empty()) {
        m_shotCooldown = m_shotInterval;
        return;
    }
    GameTime::CountDown(m_shotCooldown, dt);
    Vector3 aim = playerSphere.center - m_position;
    // 上の霊弾でプレイヤーのHPが0になる場合がある。次弾を作る直前に同じIDの生存状態を読み直す。
    if (m_shotCooldown <= 0 && aim.LengthSquared() <= m_shotRange * m_shotRange &&
        CombatEvents::IsPlayerAlive(player->id)) {
        if (aim.LengthSquared() < 0.0001f) {
            aim = direction;
        }
        aim.Normalize();
        m_shots.push_back({m_position, aim * m_shotSpeed});
        m_shotCooldown = m_shotInterval;
    }
}

void CGhostEnemy::OnHit(int& damage) {
    if (IsDead() || damage <= 0) {
        return;
    }
    m_hp -= damage;
    if (m_hp <= 0) {
        m_shots.clear();
        MushroomGhostDeath::SpawnGhost(std::move(m_model), m_position, m_rotation.y, 1,
                                       EnemyVariants::Tint(EnemySpecies::Ghost, GetRarity()));
        constexpr int GhostOrbDropWeight = 3;
        Defeat(GhostOrbDropWeight, 2);
    }
}

void CGhostEnemy::Draw(Camera* camera) {
    if (m_model && !IsDead()) {
        const auto hit = HitPose();
        m_model->Draw(camera, m_position + hit.offset, m_rotation.y, 1.0f,
                      EnemyVariants::Tint(EnemySpecies::Ghost, GetRarity()), hit.flash);
    }
}

void CGhostEnemy::DrawEffects(Camera* camera, std::vector<EnemyTarget*>& auraTargets) {
    if (!m_model || IsDead() || !GetActive()) {
        return;
    }

    // 支援している相手を順にたどり、送る側から受ける側への線と受け手のオーラを描く。
    for (auto target : GetSupportTargets()) {
        const auto sphere = target->GetCollisionSphere();
        m_model->DrawBeam(camera, m_position, sphere.center, 3.5f, Color(0.65f, 0.3f, 1, 1));
        // ダメージ倍率と同じ対象にのみ表示し、複数Ghostから支援されても重ね描きしない。
        if (std::find(auraTargets.begin(), auraTargets.end(), target) == auraTargets.end()) {
            auraTargets.push_back(target);
            m_model->DrawSupportAura(camera, sphere.center, sphere.radius, Game::GetInstance()->m_gameTime);
        }
    }
    for (const auto& shot : m_shots) {
        Vector3 trail = shot.velocity;
        trail.Normalize();
        m_model->DrawBeam(camera, shot.position - trail * 3.0f, shot.position + trail * 3.0f,
                          ShotRadius * 2.0f, Color(0.3f, 0.9f, 1, 1), true);
    }
}

void CGhostEnemy::Uninit() {
    m_shots.clear();
    m_model.reset();
}

#ifdef _DEBUG
void CGhostEnemy::DrawDebugUI() {
    const auto text = [](const char8_t* value) { return reinterpret_cast<const char*>(value); };
    if (!ImGui::CollapsingHeader(text(u8"Ghostの支援設定"))) {
        return;
    }
    auto& settings = SupportSettings();
    ImGui::SliderInt(text(u8"支援対象数"), &settings.targetCount, 0, 10, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat(text(u8"支援範囲"), &settings.range, 50, 600, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat(text(u8"支援対象の被ダメージ倍率"), &settings.incomingMultiplier, 0.1f, 1.0f, "%.2f",
                       ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat(text(u8"支援対象の与ダメージ倍率"), &settings.outgoingMultiplier, 1, 3, "%.2f",
                       ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::Button(text(u8"支援設定を初期値に戻す"))) {
        settings = GhostSupport::Settings{};
    }
    const auto player = CombatEvents::FindPlayerTarget();
    if (!player) {
        return;
    }
    bool bossActive = false;
    for (auto battle : Game::GetInstance()->GetObjects<CBossBattle>()) {
        bossActive |= battle->IsBattleActive();
    }
    ImGui::BeginDisabled(bossActive || !player->alive);
    const float angle = Game::GetInstance()->GetCamera()->GetCameraDirection();
    const Vector3 forward(-std::sin(angle), 0, -std::cos(angle));
    if (ImGui::Button(text(u8"Ghostを正面に出す"))) {
        auto ghost = Game::GetInstance()->AddObject<CGhostEnemy>();
        const auto position = player->position + forward * 220.0f;
        const Ground* ground = Ground::Current();
        const float feet = ground ? ground->HeightAt(position.x, position.z) : ForestLayout::GroundY;
        ghost->SetPosition(position.x, feet + HoverHeight, position.z);
    }
    if (ImGui::Button(text(u8"支援確認用スライムを4体出す"))) {
        const Vector3 side(forward.z, 0, -forward.x);
        for (int i = 0; i < 4; ++i) {
            auto enemy = Game::GetInstance()->AddObject<CEnemy>();
            const auto position = player->position + forward * 250.0f + side * (float(i) - 1.5f) * 45.0f;
            const Ground* ground = Ground::Current();
            const float feet = ground ? ground->HeightAt(position.x, position.z) : ForestLayout::GroundY;
            enemy->SetPosition(position.x, feet + enemy->GetCollisionSphere().radius, position.z);
        }
    }
    ImGui::EndDisabled();
    CGhostEnemy* nearest = nullptr;
    float nearestDistance = 1e20f;
    for (auto ghost : Game::GetInstance()->GetObjects<CGhostEnemy>()) {
        const float distance = (ghost->GetPosition() - player->position).LengthSquared();
        if (!ghost->IsDead() && distance < nearestDistance) {
            nearest = ghost;
            nearestDistance = distance;
        }
    }
    if (nearest) {
        ImGui::Text(text(u8"一番近いGhost: HP %d / 支援 %d体 / 霊弾 %d発"), nearest->m_hp,
                    static_cast<int>(nearest->GetSupportTargets().size()),
                    static_cast<int>(nearest->m_shots.size()));
        if (ImGui::Button(text(u8"Ghostを倒して支援解除を確認"))) {
            int damage = 10000;
            nearest->OnHit(damage);
        }
    }
    ImGui::TextWrapped("%s", text(u8"設定は全Ghost共通・実行中のみ有効。Ghost同士は支援せず、倍率は重複しませ"
                                  u8"ん。被ダメージは切り捨て（最低1）、与ダメージは切り上げ。"));
    ImGui::TextWrapped("%s", text(u8"強化中の敵には紫のオーラを表示。支援範囲外・Ghost撃破で消えます。"));
}
#endif
