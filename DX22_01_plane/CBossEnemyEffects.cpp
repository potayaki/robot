/// @file CBossEnemyEffects.cpp
/// @brief ボスの攻撃予告、胞子、霊弾、着地エフェクトの描画。
#include "CBossEnemy.h"
#include "GroundProjection.h"
#include <cassert>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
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
} // namespace

void CBossEnemy::InitAttackEffects() {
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

void CBossEnemy::ReleaseAttackEffects() {
    m_effectsReady = false;
    m_effectRasterizer.Reset();
    m_effectBuffer = VertexBuffer<VERTEX_3D>{};
    m_effectVertices.clear();
    m_shader = Shader{};
}

void CBossEnemy::AppendSporeMotes(const GroundProjection& ground, const Matrix& cameraWorld, float elapsed) {
    for (size_t field = 0; field < m_spores.size(); ++field) {
        const Vector3& center = m_spores[field];
        const float seed = field * 0.32f;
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
            m_effectVertices.insert(m_effectVertices.end(), {a, b, c, c, b, d});
        }
    }
}

void CBossEnemy::DrawEffects(Camera* camera) {
    if (IsDead() || !GetActive()) {
        return;
    }

    // 予告中はこれから攻撃する場所を示す。発動後は同じ攻撃の弾や胞子の見た目に切り替える。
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
            AppendSporeMotes(ground, cameraWorld, phaseSeconds);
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

    // そのフレームのエフェクト用頂点を組み終えてから、一度に描画バッファへ渡す。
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
