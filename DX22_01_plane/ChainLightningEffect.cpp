#include "ChainLightningEffect.h"
#include "Application.h"
#include "EnemyTarget.h"
#include "Game.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <span>

using namespace DirectX::SimpleMath;

namespace {
    constexpr float HopSeconds = 0.055f; // 稲妻の先端が次の相手に到達するまでの秒数。
    constexpr float HoldSeconds = 0.18f; // 最後の到達から全経路を残す秒数。
    constexpr float FadeSeconds = 0.17f; // 残光が消えるまでの秒数。
    constexpr float ImpactSeconds = 0.15f; // 一体ごとの着弾光が膨らんで減衰する秒数。
    constexpr int MaxSegments = 36; // 長い電弧一本を近似する最大区間数。
    const Vector3 Cyan(0.045f, 0.76f, 1.0f);
    const Vector3 Violet(0.52f, 0.35f, 1.0f);

    float Noise(std::uint32_t seed) {
        seed ^= seed >> 16;
        seed *= 0x7feb352du;
        seed ^= seed >> 15;
        seed *= 0x846ca68bu;
        seed ^= seed >> 16;
        return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
    }

    Vector3 Unit(const Vector3& value, const Vector3& fallback) {
        const float lengthSquared = value.LengthSquared();
        return lengthSquared > 0.000001f ? value / std::sqrt(lengthSquared) : fallback;
    }

    float SurfaceRadius(const Collision::Sphere& sphere) {
        return (std::max)(2.0f, sphere.radius * 1.10f + 0.65f);
    }

    struct DischargeMesh {
        std::vector<VERTEX_3D>& vertices;
        const Matrix& cameraWorld;
        float pixelAngle;
        float age;

        // 鋭い折れ目でも白い芯が途切れないよう、隣の区間と頂点を共有する。
        void Ribbon(std::span<const Vector3> points, float width, const Vector3& tint, float opacity,
                    bool taper = false, std::uint32_t seed = 0) const {
            if (points.size() < 2 || opacity <= 0) {
                return;
            }
            const Vector3 eye = cameraWorld.Translation();
            Vector3 lastSide{};
            VERTEX_3D lastLeft{}, lastRight{};
            for (size_t i = 0; i < points.size(); ++i) {
                const Vector3& point = points[i];
                const auto tangent = points[(std::min)(i + 1, points.size() - 1)] - points[i > 0 ? i - 1 : 0];
                Vector3 side = Unit(tangent.Cross(eye - point), i > 0 ? lastSide : cameraWorld.Right());
                if (side.Dot(lastSide) < 0) {
                    side = -side;
                }
                const float pixel = pixelAngle * (std::max)(1.0f, (point - eye).Dot(cameraWorld.Backward()));
                const float t = static_cast<float>(i) / static_cast<float>(points.size() - 1);
                const float halfWidth = std::clamp(width * 2.55f, pixel * width * 4.2f, pixel * width * 8.5f);
                const float pinch = 0.91f + 0.37f * Noise(seed + static_cast<unsigned>(i) * 11);
                const Vector3 offset = side * halfWidth * pinch * (taper ? 1.0f - 0.82f * t : 1.0f);
                const Color color(tint.x, tint.y, tint.z, opacity);
                const VERTEX_3D left{point - offset, {}, color, {-1, 0}};
                const VERTEX_3D right{point + offset, {}, color, {1, 0}};
                if (i > 0) {
                    vertices.insert(vertices.end(), {lastLeft, lastRight, left, left, lastRight, right});
                }
                lastLeft = left;
                lastRight = right;
                lastSide = side;
            }
        }

        // 芯と外光を一枚の小さな板に描く。大きさは敵の表面または移動中の先端に限る。
        void Glow(const Vector3& point, float radius, float opacity) const {
            const Vector3 right = cameraWorld.Right() * radius;
            const Vector3 up = cameraWorld.Up() * radius;
            const Color color(1, 1, 1, opacity);
            const VERTEX_3D a{point - right - up, {}, color, {-1, 3}};
            const VERTEX_3D b{point + right - up, {}, color, {1, 3}};
            const VERTEX_3D c{point - right + up, {}, color, {-1, 5}};
            const VERTEX_3D d{point + right + up, {}, color, {1, 5}};
            vertices.insert(vertices.end(), {a, b, c, c, b, d});
        }

        Vector3 ContactNormal(const Collision::Sphere& sphere, const Vector3& from) const {
            const Vector3 front = Unit(cameraWorld.Translation() - sphere.center, -cameraWorld.Backward());
            const Vector3 incoming = from - sphere.center;
            const Vector3 tangent = Unit(incoming - front * incoming.Dot(front), cameraWorld.Up());
            return Unit(front + tangent * 0.65f, front);
        }

        void Link(const Vector3& from, const Vector3& to, std::uint32_t seed, float progress,
                  float fade) const {
            const Vector3 delta = to - from;
            const float length = delta.Length();
            if (length < 0.01f) {
                return;
            }
            const Vector3 direction = delta / length;
            const Vector3 side =
                Unit(direction.Cross(std::abs(direction.y) < 0.85f ? Vector3::UnitY : Vector3::UnitX),
                     Vector3::UnitX);
            const Vector3 up = direction.Cross(side);
            const int segments = std::clamp(static_cast<int>(std::ceil(length / 7.0f)), 5, MaxSegments);
            const float amplitude = (std::min)(10.0f, length * 0.125f);
            const float phase = Noise(seed) * DirectX::XM_PI;
            std::array<Vector3, MaxSegments + 1> path;
            path.front() = from;
            path[segments] = to;
            for (int i = 1; i < segments; ++i) {
                const float t = (i + 0.28f * Noise(seed + 83 * i)) / segments;
                const float envelope = amplitude * std::sin(DirectX::XM_PI * t);
                const float sway = 0.27f * std::sin(t * 11.0f + phase);
                const float tremble = 0.20f * std::sin(age * 57.0f + i * 2.7f + phase);
                path[i] = from + delta * t +
                          envelope * (side * (Noise(seed + 2 * i) + sway + tremble) +
                                      up * (0.76f * Noise(seed + 2 * i + 1) - tremble));
            }
            // この更新で撃破された敵にも、先行する細い放電を同じ経路に見せる。
            if (progress < 1) {
                Ribbon({path.data(), static_cast<size_t>(segments + 1)}, 0.54f, Cyan, 0.41f * fade);
            }
            if (progress <= 0) {
                return;
            }
            const float steps = progress * segments;
            const int complete = (std::min)(segments - 1, static_cast<int>(steps));
            // 主経路と区別できるよう、枝は本線より短く、先端へ向かって細くする。
            const int junction =
                std::clamp(static_cast<int>(segments * (0.48f + Noise(seed + 71) * 0.18f)), 1, segments - 1);
            if (length > 22.0f && steps > junction) {
                const float extent = (std::min)(15.0f, 0.16f * length) * (std::min)(1.0f, steps - junction);
                const auto forkDirection =
                    Unit(direction * 0.55f + side * (Noise(seed + 78) > 0 ? 0.83f : -0.83f) +
                             up * Noise(seed + 79) * 0.50f,
                         side);
                const auto joint = path[junction];
                const std::array fork{joint, joint + forkDirection * (extent * 0.43f) + up * (extent * 0.13f),
                                      joint + forkDirection * (extent * 0.70f) - side * (extent * 0.09f),
                                      joint + forkDirection * extent};
                Ribbon(fork, 0.61f, Violet, fade * 0.82f, true);
            }
            if (length > 46.0f && complete > segments / 2) {
                const int first = segments / 2 - 1;
                const auto separation = side * (0.55f * amplitude) + up * (0.3f * amplitude);
                const std::array fork{path[first], path[first + 1] + separation,
                                      path[first + 2] + separation * 0.60f};
                Ribbon(fork, 0.59f, Cyan, fade * 0.72f, true, seed + 53);
            }
            path[complete + 1] = Vector3::Lerp(path[complete], path[complete + 1], steps - complete);
            const float flicker = 0.93f + 0.07f * std::sin(age * 48.0f + phase);
            Ribbon({path.data(), static_cast<size_t>(complete + 2)}, 1.35f, Cyan, fade * flicker, false,
                   seed);
            if (progress < 1) {
                const auto tip = path[complete + 1];
                const float pixel =
                    pixelAngle *
                    (std::max)(1.0f, (tip - cameraWorld.Translation()).Dot(cameraWorld.Backward()));
                Glow(tip, std::clamp(2.2f, 4 * pixel, 9 * pixel), fade);
            }
        }

        void Impact(const Collision::Sphere& sphere, const Vector3& normal, std::uint32_t seed,
                    float sinceHit, float fade) const {
            const Vector3 tangent = Unit(normal.Cross(cameraWorld.Up()), cameraWorld.Right());
            const Vector3 bitangent = normal.Cross(tangent);
            const float radius = SurfaceRadius(sphere);
            const float burst = sinceHit < 0 ? 0 : std::clamp(1 - sinceHit / ImpactSeconds, 0.0f, 1.0f);
            const int count = sinceHit < 0 ? 2 : 3;
            for (int i = 0; i < count; ++i) {
                const float start = Noise(seed + 25) * DirectX::XM_PI + i * 2.25f;
                const float sweep =
                    (0.86f + Noise(seed + i) * 0.25f) * (sinceHit < 0 ? 0.47f : 0.72f + 0.66f * burst);
                std::array<Vector3, 6> crawl;
                for (size_t j = 0; j < crawl.size(); ++j) {
                    const float t = static_cast<float>(j) / static_cast<float>(crawl.size() - 1);
                    const float turn = start + Noise(seed + 11 * i + static_cast<unsigned>(j)) * 0.22f;
                    const Vector3 along = tangent * std::cos(turn) + bitangent * std::sin(turn);
                    const auto surface = normal * std::cos(t * sweep) + along * std::sin(t * sweep);
                    const float lift = j + 1 == crawl.size() ? burst * 0.11f : 0;
                    crawl[j] = sphere.center + surface * (radius * (1 + lift));
                }
                const float intensity = sinceHit < 0 ? 0.56f : 0.78f + 0.22f * burst;
                Ribbon(crawl, sinceHit < 0 ? 0.59f : 0.80f + 0.33f * burst, i == 1 ? Violet : Cyan,
                       fade * intensity, true);
            }
            const Vector3 point = sphere.center + normal * radius;
            const Vector3 front = Unit(cameraWorld.Translation() - point, -cameraWorld.Backward());
            const Vector3 glowCenter = point + front * (0.22f * radius);
            const float pixel =
                pixelAngle *
                (std::max)(1.0f, (glowCenter - cameraWorld.Translation()).Dot(cameraWorld.Backward()));
            if (burst > 0) {
                // 火花は着弾位置から短く走り、長さも発射角も一発ごとに変わる。
                for (int i = 0; i < 4; ++i) {
                    const float a = Noise(seed + 35) * DirectX::XM_PI + i * 1.53f + 0.25f * Noise(seed + i);
                    const auto direction = cameraWorld.Right() * std::cos(a) + cameraWorld.Up() * std::sin(a);
                    const auto bend = direction.Cross(front) * (0.07f * Noise(seed + 61 + i));
                    const float extent =
                        std::clamp(radius * (0.67f + 0.31f * Noise(seed + 43 + i)), pixel * 6, pixel * 20);
                    const Vector3 head = glowCenter + direction * (extent * (1.22f - 0.50f * burst));
                    const std::array spark{head - direction * (extent * (0.26f + 0.29f * burst)),
                                           head - direction * (0.18f * extent) + bend * extent, head};
                    Ribbon(spark, 0.69f, i % 2 ? Violet : Cyan, fade * burst, true, seed + i);
                }
            }
            const float expansion = std::clamp(sinceHit / 0.033f, 0.0f, 1.0f) * burst;
            const float size = sinceHit < 0 ? 0.34f : 0.47f + 0.58f * expansion;
            const float glowRadius =
                std::clamp(radius * size, pixel * (4 + 11 * expansion), pixel * (11 + 22 * expansion));
            Glow(glowCenter, glowRadius, fade * (sinceHit < 0 ? 0.56f : 0.83f + 0.17f * burst));
        }
    };
} // namespace

void ChainLightningEffect::Init() {
    Uninit();
    m_shader.Create("shader/unlitTextureVS.hlsl", "shader/chainLightningPS.hlsl");
    D3D11_RASTERIZER_DESC desc{};
    desc.FillMode = D3D11_FILL_SOLID;
    desc.CullMode = D3D11_CULL_NONE;
    desc.DepthClipEnable = TRUE;
    desc.MultisampleEnable = TRUE;
    Renderer::GetDevice()->CreateRasterizerState(&desc, m_rasterizer.GetAddressOf());
}

// 命中順と始点を保存し、一本の雷が敵から敵へ順番に届く様子を後の描画で組み立てる。
void ChainLightningEffect::Start(const Vector3& origin, std::vector<Hit> hits) {
    m_origin = origin;
    m_hits = std::move(hits);
    m_age = 0;
    ++m_seed;
}

void ChainLightningEffect::RefreshTargets(std::vector<Hit>& hits) {
    if (std::ranges::none_of(hits, [](const Hit& hit) { return hit.trackingId != 0; })) {
        return;
    }

    // 生きている敵を識別番号で探す。前のフレームの敵をポインタで保持せずに接点を追従させる。
    for (auto* enemy : Game::GetInstance()->GetObjects<EnemyTarget>()) {
        const auto id = enemy->GetLightningTrackingId();
        if (id == 0) {
            continue;
        }
        const auto hit = std::ranges::find(hits, id, &Hit::trackingId);
        if (hit != hits.end()) {
            if (enemy->IsDead() || enemy->GetHp() <= 0) {
                hit->trackingId = 0;
            } else if (enemy->GetActive()) {
                hit->sphere = enemy->GetCollisionSphere();
            }
        }
    }
}

void ChainLightningEffect::Update() {
    if (m_hits.empty()) {
        return;
    }
    m_age += GameTime::DeltaSeconds();
    if (m_age >= HopSeconds * static_cast<float>(m_hits.size()) + HoldSeconds + FadeSeconds) {
        m_hits.clear();
    }
}

void ChainLightningEffect::Draw(Camera* camera) {
    if (!camera || m_hits.empty() || !m_rasterizer) {
        return;
    }
    // この更新で生成・移動した敵も含め、実際に描く直前の位置から接点を決める。
    RefreshTargets(m_hits);
    camera->SetCamera();
    const Matrix cameraWorld = camera->GetViewMatrix().Invert();
    const float pixelAngle =
        2 * std::tan(camera->GetVerticalFieldOfView() * 0.5f) / (std::max)(1u, Application::GetHeight());
    m_vertices.clear();
    const DischargeMesh mesh{m_vertices, cameraWorld, pixelAngle, m_age};

    // 最後の相手まで伝わってから少し残し、その後で放電全体を薄くする。
    const float tail = m_age - (HopSeconds * static_cast<float>(m_hits.size()) + HoldSeconds);
    const float fade = std::clamp(1.0f - tail / FadeSeconds, 0.0f, 1.0f);
    // 次の相手へ向かう本線を描いた後に、各接点の白い芯と余光を重ねる。
    for (bool drawContacts : {false, true}) {
        Vector3 from = m_origin;
        for (size_t i = 0; i < m_hits.size(); ++i) {
            const auto& sphere = m_hits[i].sphere;
            const auto seed = m_seed * 1103515245u + static_cast<std::uint32_t>(i) * 2654435761u;
            const float time = m_age - static_cast<float>(i) * HopSeconds;
            const Vector3 normal = mesh.ContactNormal(sphere, from);
            const Vector3 contact = sphere.center + normal * SurfaceRadius(sphere);
            if (drawContacts) {
                mesh.Impact(sphere, normal, seed, time - HopSeconds, fade);
            } else {
                mesh.Link(from, contact, seed, std::clamp(time / HopSeconds, 0.0f, 1.0f), fade);
            }
            from = contact;
        }
    }
    if (m_vertices.size() > m_capacity) {
        const size_t capacity = (m_vertices.size() + 255u) / 256u * 256u;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(capacity * sizeof(VERTEX_3D));
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        if (FAILED(Renderer::GetDevice()->CreateBuffer(&desc, nullptr, buffer.GetAddressOf()))) {
            return;
        }
        m_buffer = std::move(buffer);
        m_capacity = capacity;
    }
    auto context = Renderer::GetDeviceContext();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (!m_buffer || FAILED(context->Map(m_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        return;
    }
    std::memcpy(mapped.pData, m_vertices.data(), m_vertices.size() * sizeof(VERTEX_3D));
    context->Unmap(m_buffer.Get(), 0);
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
    float factors[4]{};
    UINT mask, stencil;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    context->OMGetBlendState(blend.GetAddressOf(), factors, &mask);
    context->OMGetDepthStencilState(depth.GetAddressOf(), &stencil);
    context->RSGetState(rasterizer.GetAddressOf());
    context->IAGetPrimitiveTopology(&topology);
    Matrix world = Matrix::Identity;
    Renderer::SetWorldMatrix(&world);
    Renderer::SetUV(0, 0, 1, 1);
    Renderer::SetBlendState(BS_ALPHABLEND);
    Renderer::SetDepthEnable(false); // Read opaque depth, without writing the translucent effect into it.
    context->RSSetState(m_rasterizer.Get());
    m_shader.SetGPU();
    UINT stride = sizeof(VERTEX_3D), offset = 0;
    context->IASetVertexBuffers(0, 1, m_buffer.GetAddressOf(), &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(static_cast<UINT>(m_vertices.size()), 0);
    context->OMSetBlendState(blend.Get(), factors, mask);
    context->OMSetDepthStencilState(depth.Get(), stencil);
    context->RSSetState(rasterizer.Get());
    context->IASetPrimitiveTopology(topology);
}

void ChainLightningEffect::Uninit() {
    m_hits.clear();
    m_vertices.clear();
    m_buffer.Reset();
    m_rasterizer.Reset();
    m_shader = {};
    m_capacity = 0;
    m_seed = 0;
    m_age = 0;
}
