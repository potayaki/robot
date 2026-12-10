/// @file CSpanner.cpp
/// @brief 回復スパナの出現、浮遊表示、取得時のHP回復。

#include "CSpanner.h"
#include "Ground.h"
#include "Game.h"
#include "CPlayer.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#ifdef _DEBUG
#include "CBossBattle.h"
#include "CForestStage.h"
#include "imgui.h"
#endif

using namespace DirectX::SimpleMath;

void CSpanner::LoadResource() {
    if (m_sharedModel) {
        return;
    }
    if (!std::filesystem::exists("assets/model/spanner/lod_basic_shaded.fbx")) {
        return;
    }
    m_sharedModel = std::make_unique<TestModel>();
    m_sharedModel->Init();
    m_sharedModel->Load("assets/model/spanner/lod_basic_shaded.fbx", "assets/model/spanner",
                        "assets/model/spanner/shaded.png");
}

void CSpanner::UnloadResource() {
    m_sharedModel.reset();
}

void CSpanner::Init() {
    // 共有モデルの準備と同時出現数を先に確認し、表示できないスパナを取得対象に残さない。
    if (!m_sharedModel || m_instanceCount >= MaxCount) {
        Destroy();
        return;
    }
    ++m_instanceCount;
    m_counted = true;
}

#ifdef _DEBUG
void CSpanner::DrawDebugUI(CPlayer& player) {
    const auto text = [](const char8_t* value) { return reinterpret_cast<const char*>(value); };
    ImGui::SliderInt(text(u8"スパナのドロップ率"), &m_spawnChancePercent, 0, 100, "%d%%",
                     ImGuiSliderFlags_AlwaysClamp);
    ImGui::Text(text(u8"地上のスパナ %d / %d"), m_instanceCount, MaxCount);
    ImGui::BeginDisabled(player.IsDead() || player.GetHp() <= 0 || !m_sharedModel ||
                         m_instanceCount >= MaxCount);
    if (ImGui::Button(text(u8"HPを50%以下にして正面にスパナを置く"))) {
        auto* game = Game::GetInstance();
        const float yaw = game->GetCamera()->GetCameraDirection();
        const auto origin = player.GetPosition();
        const float radius = player.GetCollisionSphere().radius;
        // 普段は拾うまで少し歩ける位置に置き、壁際では自機が到達できる側に寄せる。
        constexpr float distance = 50.0f;
        auto position = origin + Vector3(-std::sin(yaw), 0, -std::cos(yaw)) * distance;
        for (auto* forest : game->GetObjects<CForestStage>()) {
            position = forest->ConstrainMovement(origin, position, radius);
        }
        for (auto* battle : game->GetObjects<CBossBattle>()) {
            position = battle->ConstrainPosition(position, radius);
        }
        const auto* ground = Ground::Current();
        position.y = ground ? ground->HeightAt(position.x, position.z) : ForestLayout::GroundY;
        auto* spanner = game->AddObject<CSpanner>();
        if (!spanner->IsDead()) {
            spanner->SetPosition(position);
            player.SetHP((std::min)(player.GetHp(), player.GetMaxHp() / 2));
        }
    }
    ImGui::EndDisabled();
}
#endif

void CSpanner::Update() {
    if (IsDead()) {
        return;
    }
    if (const auto* ground = Ground::Current()) {
        m_position.y = ground->HeightAt(m_position.x, m_position.z);
    }
    m_elapsed += GameTime::DeltaSeconds();

    // 回復が必要な自機だけが拾える。HP が満タンならスパナを地面に残す。
    for (auto player : Game::GetInstance()->GetObjects<CPlayer>()) {
        if (player->IsDead() || player->GetHp() <= 0 || player->GetHp() >= player->GetMaxHp()) {
            continue;
        }
        Vector3 offset = player->GetPosition() - m_position;
        offset.y = 0; // 見た目の上下動によらず、地面上の水平距離で拾えるようにする。
        const float reach = m_pickupRadius + player->GetCollisionSphere().radius;
        if (offset.LengthSquared() > reach * reach) {
            continue;
        }
        const int heal = (std::max)(1, (player->GetMaxHp() * m_healPercent + 99) / 100);
        Destroy(); // 同じフレームに複数回更新しても、回復は一度だけ。
        player->Heal(heal);
        return;
    }
}

void CSpanner::Draw(Camera* camera) {
    if (IsDead() || !m_sharedModel) {
        return;
    }
    const float pulse = std::sin(m_elapsed * DirectX::XM_2PI / m_bobPeriod);
    const float scale = m_baseScale * (1.0f + m_pulseAmount * pulse);
    const float angle = m_elapsed * m_rotationSpeed;
    // TestModelで読み込むFBX頂点から測った中心。回転しても中心位置がずれないよう補正する。
    const Vector3 center(-0.0000845f, 0.0000325f, -0.9479405f);
    const auto rotation = Matrix::CreateRotationY(angle);
    const Vector3 centerOffset = Vector3::TransformNormal(center * scale, rotation);
    m_sharedModel->SetScale(scale);
    m_sharedModel->SetRotation(Vector3(0, angle, 0));
    m_sharedModel->SetPosition(m_position + Vector3(0, m_hoverHeight + pulse * m_bobAmplitude, 0) -
                               centerOffset);
    m_sharedModel->Draw(camera);
}

void CSpanner::Uninit() {
    if (m_counted) {
        --m_instanceCount;
        m_counted = false;
    }
}
