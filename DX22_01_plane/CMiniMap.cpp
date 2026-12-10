/// @file CMiniMap.cpp
/// @brief 自機、敵、未回収の経験値を表示するミニマップ。

#include "CMiniMap.h"
#include "Renderer.h"
#include "Game.h"
#include "CPlayer.h"
#include "CExperienceOrbManager.h"
#include "EnemyTarget.h"
#include <algorithm>
#include <array>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
    // 150単位幅のマップ上で約5単位。判別できないほど近い粒だけをひとまとめにする。
    constexpr int OrbCellsPerAxis = 30;
    constexpr float OrbMarkerRadius = 3.0f;
    constexpr size_t MaxOrbVertices = OrbCellsPerAxis * OrbCellsPerAxis * 6;

    struct Radar {
        Vector3 origin;
        Vector2 right;
        Vector2 forward;
        float range;
        Vector2 halfSize;

        Vector2 Project(const Vector3& position) const {
            const Vector2 delta(position.x - origin.x, position.z - origin.z);
            return Vector2(delta.Dot(right), delta.Dot(forward)) / range;
        }

        Vector2 MapPoint(const Vector2& normalized) const {
            return {normalized.x * halfSize.x, normalized.y * halfSize.y};
        }
    };

    void MakeOrbMarkers(const Radar& radar, std::span<const ExperienceOrb> orbs,
                        std::vector<VERTEX_3D>& vertices) {
        vertices.clear();
        if (orbs.empty()) {
            return;
        }

        // 経験値の粒は密集しやすいので、レーダーを格子に分けて各マスの粒数と位置の合計を集める。
        struct Cell {
            Vector2 sum{};
            unsigned count = 0;
        };

        std::array<Cell, OrbCellsPerAxis * OrbCellsPerAxis> cells{};
        const auto bin = [](float axis) {
            return std::clamp(static_cast<int>((axis + 1.0f) * (0.5f * OrbCellsPerAxis)), 0,
                              OrbCellsPerAxis - 1);
        };
        const float rangeSquared = radar.range * radar.range;
        for (const auto& orb : orbs) {
            const Vector2 offset(orb.position.x - radar.origin.x, orb.position.z - radar.origin.z);
            if (offset.LengthSquared() > rangeSquared) {
                continue;
            }
            const Vector2 point = radar.Project(orb.position);
            auto& cell = cells[bin(point.y) * OrbCellsPerAxis + bin(point.x)];
            cell.sum += point;
            ++cell.count;
        }
        const Color lime(0.75f, 1.0f, 0.35f, 1.0f), green(0.16f, 0.88f, 0.36f, 1.0f);
        const Vector2 inset = radar.halfSize * 0.98f - Vector2(OrbMarkerRadius);
        for (int index = 0; index < static_cast<int>(cells.size()); ++index) {
            auto& cell = cells[index];
            if (cell.count == 0) {
                continue;
            }
            // 同じ山がセル境界をまたいでも、ひし形ひとつの直径内なら一つの重心を描く。
            const Vector2 anchor = radar.MapPoint(cell.sum / static_cast<float>(cell.count));
            const int column = index % OrbCellsPerAxis;
            const int row = index / OrbCellsPerAxis;
            constexpr POINT neighbors[] = {{1, 0}, {-1, 1}, {0, 1}, {1, 1}};
            for (const auto& step : neighbors) {
                const auto x = column + step.x, y = row + step.y;
                if (x < 0 || x >= OrbCellsPerAxis || y >= OrbCellsPerAxis) {
                    continue;
                }
                auto& other = cells[y * OrbCellsPerAxis + x];
                if (other.count == 0) {
                    continue;
                }
                const Vector2 offset = radar.MapPoint(other.sum / static_cast<float>(other.count)) - anchor;
                if (offset.LengthSquared() <= 4.0f * OrbMarkerRadius * OrbMarkerRadius) {
                    cell.sum += other.sum;
                    cell.count += other.count;
                    other.count = 0;
                }
            }
            Vector2 center = radar.MapPoint(cell.sum / static_cast<float>(cell.count));
            center = Vector2::Min(Vector2::Max(center, -inset), inset);
            const auto vertex = [&](Vector2 offset, const Color& color) {
                return VERTEX_3D{{center.x + offset.x, center.y + offset.y, 0}, {}, color, {0.5f, 0.5f}};
            };
            const auto top = vertex({0, OrbMarkerRadius}, lime);
            const auto left = vertex({-OrbMarkerRadius, 0}, green);
            const auto right = vertex({OrbMarkerRadius, 0}, lime);
            const auto bottom = vertex({0, -OrbMarkerRadius}, green);
            vertices.insert(vertices.end(), {top, right, left, left, right, bottom});
        }
    }
} // namespace

CMiniMap::CMiniMap() {}

CMiniMap::~CMiniMap() {
    Uninit();
}

void CMiniMap::Init() {
    // 頂点の作成（中心基準の四角形）
    std::vector<VERTEX_3D> quad(4);
    quad[0].position = Vector3(-0.5f, 0.5f, 0);
    quad[1].position = Vector3(0.5f, 0.5f, 0);
    quad[2].position = Vector3(-0.5f, -0.5f, 0);
    quad[3].position = Vector3(0.5f, -0.5f, 0);
    quad[0].uv = Vector2(0, 0);
    quad[1].uv = Vector2(1, 0);
    quad[2].uv = Vector2(0, 1);
    quad[3].uv = Vector2(1, 1);

    // 外枠の色にする。
    for (int i = 0; i < 4; i++) {
        quad[i].color = Color(1.0f, 1.0f, 1.0f, 1.0f);
    }
    m_vertexBufferBg.Create(quad);

    // 敵の点用の頂点は「赤色」で作る
    for (int i = 0; i < 4; i++) {
        quad[i].color = Color(1.0f, 0.0f, 0.0f, 1.0f);
    }
    m_vertexBufferEnemy.Create(quad);

    for (int i = 0; i < 4; i++) {
        quad[i].color = Color(1.0f, 1.0f, 1.0f, 1.0f);
    }
    m_vertexBufferPlayer.Create(quad);
    m_orbVertices.resize(MaxOrbVertices);
    m_orbBuffer.Create(m_orbVertices);
    m_orbVertices.clear();

    m_indices = {0, 1, 2, 3};
    m_indexBuffer.Create(m_indices);

    m_shader.Create("shader/unlitTextureVS.hlsl", "shader/unlitTexturePS.hlsl");
    m_enemyShader.Create("shader/unlitTextureVS.hlsl", "shader/minimapEnemyPS.hlsl");

    m_texBackground.Load("assets/texture/black.png");
    m_texFrame.Load("assets/texture/white.png");
    m_texEnemy.Load("assets/texture/spark.png");
    m_texPlayer.Load("assets/texture/icchann.png");

    m_material = std::make_unique<Material>();
    MATERIAL mtrl;
    mtrl.Diffuse = Color(1, 1, 1, 1);
    mtrl.TextureEnable = true;
    m_material->Create(mtrl);
}

void CMiniMap::Update() {}

void CMiniMap::Draw(Camera* cam) {
    std::vector<CPlayer*> players = Game::GetInstance()->GetObjects<CPlayer>();
    if (players.empty() || players[0] == nullptr) {
        return;
    }

    Renderer::SetDepthEnable(false);
    cam->SetCamera(1);
    ID3D11DeviceContext* dc = Renderer::GetDeviceContext();

    m_shader.SetGPU();
    m_indexBuffer.SetGPU();
    Renderer::SetUV(0, 0, 1, 1);
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    Renderer::SetBlendState(BS_ALPHABLEND);

    // ==========================================
    // 1. レーダーの外枠と背景の描画
    // ==========================================
    // 外側を青灰色で描き、黒い空との境界をはっきりさせる。
    m_vertexBufferBg.SetGPU();
    m_texFrame.SetGPU();

    MATERIAL mtrlBg;
    mtrlBg.Diffuse = Color(1.0f, 1.0f, 1.0f, 1.0f);
    mtrlBg.TextureEnable = true;
    Renderer::SetMaterial(mtrlBg);

    // 背景より大きい四角形を先に描き、外側の約2ピクセルを細い枠として残す。
    Matrix worldMtxBg = Matrix::CreateScale(m_scale) * Matrix::CreateTranslation(m_position);
    Renderer::SetWorldMatrix(&worldMtxBg);
    dc->DrawIndexed(4, 0, 0);

    // 枠の内側だけ従来の黒背景で覆い、赤い敵の点の視認性を保つ。
    m_vertexBufferPlayer.SetGPU();
    m_texBackground.SetGPU();
    Matrix innerScale = Matrix::CreateScale(m_scale.x * 0.98f, m_scale.y * 0.98f, m_scale.z);
    Matrix worldMtxInner = innerScale * Matrix::CreateTranslation(m_position);
    Renderer::SetWorldMatrix(&worldMtxInner);
    dc->DrawIndexed(4, 0, 0);

    const float yaw = cam->GetCameraDirection();
    const float sine = std::sin(yaw), cosine = std::cos(yaw);
    const Radar radar{players.front()->GetPosition(),
                      {-cosine, sine},
                      {-sine, -cosine},
                      m_radarRange,
                      {m_scale.x * 0.5f, m_scale.y * 0.5f}};

    // 拾う場所を先に描き、重なったときは敵と自機の印が上に出るようにする。
    Matrix mapOrigin = Matrix::CreateTranslation(m_position);
    Renderer::SetWorldMatrix(&mapOrigin);
    m_texFrame.SetGPU();
    m_orbBuffer.SetGPU();
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (const auto* manager : Game::GetInstance()->GetObjects<CExperienceOrbManager>()) {
        MakeOrbMarkers(radar, manager->GetOrbs(), m_orbVertices);
        if (!m_orbVertices.empty()) {
            m_orbBuffer.Modify(m_orbVertices);
            dc->Draw(static_cast<UINT>(m_orbVertices.size()), 0);
        }
    }

    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    m_enemyShader.SetGPU();
    m_vertexBufferEnemy.SetGPU();
    m_texEnemy.SetGPU();

    MATERIAL mtrlEnemy;
    mtrlEnemy.Diffuse = Color(1.0f, 0.0f, 0.0f, 1.0f); // 真っ赤に塗る
    mtrlEnemy.TextureEnable = true;
    Renderer::SetMaterial(mtrlEnemy);

    // 飛行ドローンも既存の敵マーカーとして表示する。
    std::vector<EnemyTarget*> enemies = Game::GetInstance()->GetObjects<EnemyTarget>();

    for (auto& enemy : enemies) {
        if (enemy == nullptr || enemy->IsDead()) {
            continue;
        }

        // レーダーの外の敵も方向が分かるよう、円の外へ出た点は同じ向きの縁まで戻す。
        Vector2 point = radar.Project(enemy->GetPosition());
        if (point.LengthSquared() > 1.0f) {
            point.Normalize();
        }
        const Vector2 offset = radar.MapPoint(point);
        const Vector3 pointPos = m_position + Vector3(offset.x, offset.y, 0);

        // 敵の点を配置して描画
        Matrix pt = Matrix::CreateTranslation(pointPos);
        Matrix ps = Matrix::CreateScale(15.0f, 15.0f, 1.0f);
        Matrix pWorld = ps * pt;

        Renderer::SetWorldMatrix(&pWorld);
        dc->DrawIndexed(4, 0, 0);
    }
    m_shader.SetGPU();
    // ==========================================
    //3.Player
    // ==========================================
    m_vertexBufferPlayer.SetGPU(); //
    m_texPlayer.SetGPU();

    // プレイヤーは常にレーダーの中心
    Matrix ptPlayer = Matrix::CreateTranslation(m_position);
    Matrix psPlayer = Matrix::CreateScale(20.0f, 20.0f, 1.0f);
    Matrix pWorldPlayer = psPlayer * ptPlayer;

    Renderer::SetWorldMatrix(&pWorldPlayer);
    dc->DrawIndexed(4, 0, 0);

    Renderer::SetDepthEnable(true);
}

void CMiniMap::Uninit() {}
