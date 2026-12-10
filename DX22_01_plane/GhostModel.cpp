/// @file GhostModel.cpp
/// @brief FBXの材質色を保ったGhostと半透明の支援線を描く。

#include "GhostModel.h"
#include "EnemyTint.h"
#include "FbxImportSettings.h"
#include "GhostSupportAura.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <array>
#include <cmath>
using namespace DirectX::SimpleMath;

namespace {
    /// 支援線・霊弾は外側と芯の2枚の板で構成する。
    constexpr size_t BeamVertexCount = 12;

    /// ボスの霊弾は中心の扇、3本のグラデーション帯と後方の尾で構成する。
    constexpr size_t BossSpiritSegments = 20;
    constexpr size_t BossSpiritVertexCount = BossSpiritSegments * (3 + 3 * 6) + 6;
    constexpr float BossSpiritTrailSeconds = 0.19f;

    /// ほどける3本の光の筋。各区間は中心線の両側の四角形で描く。
    constexpr int UnravelStrands = 3;
    constexpr int UnravelSegments = 10;
    constexpr size_t UnravelVertexCount = UnravelStrands * UnravelSegments * 12;

    class GhostMesh : public Mesh {
    public:
        bool Load() {
            Assimp::Importer importer;
            ConfigureFbxImport(importer);
            const auto scene =
                importer.ReadFile("assets/model/Ghost/Ghost.fbx",
                                  aiProcess_Triangulate | aiProcess_ConvertToLeftHanded |
                                      aiProcess_PreTransformVertices | aiProcess_GenSmoothNormals);
            if (!scene || scene->mNumMeshes == 0) {
                return false;
            }
            for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
                const auto mesh = scene->mMeshes[i];
                aiColor4D color(1, 1, 1, 1);
                scene->mMaterials[mesh->mMaterialIndex]->Get(AI_MATKEY_COLOR_DIFFUSE, color);
                const auto base = static_cast<unsigned>(m_vertices.size());
                for (unsigned v = 0; v < mesh->mNumVertices; ++v) {
                    VERTEX_3D vertex{};
                    const auto pos = mesh->mVertices[v];
                    const auto normal = mesh->mNormals[v];
                    vertex.position = Vector3(pos.x, pos.y, pos.z);
                    vertex.normal = Vector3(normal.x, normal.y, normal.z);
                    vertex.color = Color(color.r, color.g, color.b, 1);
                    vertex.uv = Vector2(0.5f, 0.5f);
                    m_vertices.push_back(vertex);
                }
                for (unsigned f = 0; f < mesh->mNumFaces; ++f) {
                    for (unsigned j = 0; j < mesh->mFaces[f].mNumIndices; ++j) {
                        m_indices.push_back(base + mesh->mFaces[f].mIndices[j]);
                    }
                }
            }
            if (m_vertices.empty() || m_indices.empty()) {
                return false;
            }
            Vector3 low = m_vertices[0].position, high = low;
            for (const auto& vertex : m_vertices) {
                low = Vector3::Min(low, vertex.position);
                high = Vector3::Max(high, vertex.position);
            }
            if (high.y - low.y < 0.001f) {
                return false;
            }
            const auto center = (low + high) * 0.5f;
            const float scale = 32.0f / (high.y - low.y);
            for (auto& vertex : m_vertices) {
                vertex.position = (vertex.position - center) * scale;
            }
            return true;
        }
    };
} // namespace

std::shared_ptr<GhostModel> GhostModel::Acquire() {
    static std::weak_ptr<GhostModel> cached;
    auto result = cached.lock();
    if (!result) {
        result = std::make_shared<GhostModel>();
        if (!result->Init()) {
            return {};
        }
        cached = result;
    }
    return result;
}

bool GhostModel::Init() {
    GhostMesh mesh;
    if (!mesh.Load() || !m_white.Load("assets/texture/white.png")) {
        return false;
    }
    m_mesh.Init(mesh);
    m_indexCount = static_cast<unsigned>(mesh.GetIndices().size());
    m_shader.Create("shader/unlitTextureVS.hlsl", "shader/unlitTexturePS.hlsl");
    m_unravelShader.Create("shader/ghostUnravelVS.hlsl", "shader/ghostUnravelPS.hlsl");
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(float) * 8;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(Renderer::GetDevice()->CreateBuffer(&desc, nullptr, m_unravelParameters.GetAddressOf()))) {
        return false;
    }
    m_tint = EnemyTint::Acquire();
    m_spiritShader.Create("shader/unlitTextureVS.hlsl", "shader/ghostSpiritPS.hlsl");
    m_vertices.resize((std::max)(
        {BeamVertexCount, GhostSupportAura::VertexCount, BossSpiritVertexCount, UnravelVertexCount}));
    m_buffer.Create(m_vertices);
    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    rasterizer.MultisampleEnable = TRUE;
    return SUCCEEDED(
        Renderer::GetDevice()->CreateRasterizerState(&rasterizer, m_rasterizer.ReleaseAndGetAddressOf()));
}

void GhostModel::Draw(Camera* camera, Vector3 center, float yaw, float scale, const Color& tint,
                      float hitFlash) {
    camera->SetCamera();

    // 元モデルは-Z方向が顔。プレイヤーへ向く角度は+Z基準。
    Matrix world = Matrix::CreateScale(scale) * Matrix::CreateRotationY(yaw + DirectX::XM_PI) *
                   Matrix::CreateTranslation(center);
    Renderer::SetWorldMatrix(&world);
    Renderer::SetUV(0, 0, 1, 1);
    m_shader.SetGPU();
    EnemyTintScope tintScope(m_tint, tint, true, hitFlash);
    m_white.SetGPU();
    m_mesh.BeforeDraw();
    m_mesh.DrawSubset(m_indexCount, 0, 0);
}

void GhostModel::DrawUnravel(Camera* camera, Vector3 center, float yaw, float scale, const Color& tint,
                             float progress) {
    if (!camera) {
        return;
    }
    camera->SetCamera();
    auto* context = Renderer::GetDeviceContext();
    Microsoft::WRL::ComPtr<ID3D11Buffer> previous;
    context->VSGetConstantBuffers(8, 1, previous.GetAddressOf());
    const float parameters[]{tint.x, tint.y, tint.z, tint.w, progress, 0, 0, 0};
    context->UpdateSubresource(m_unravelParameters.Get(), 0, nullptr, parameters, 0, 0);
    context->VSSetConstantBuffers(8, 1, m_unravelParameters.GetAddressOf());
    Matrix world = Matrix::CreateScale(scale) * Matrix::CreateRotationY(yaw + DirectX::XM_PI) *
                   Matrix::CreateTranslation(center);
    Renderer::SetWorldMatrix(&world);
    m_unravelShader.SetGPU();
    m_mesh.BeforeDraw();
    m_mesh.DrawSubset(m_indexCount, 0, 0);
    context->VSSetConstantBuffers(8, 1, previous.GetAddressOf());

    // 足元の布端に始まる、太さ・巻き方の異なる3筋。消えた布の上を遅れて昇る。
    if (progress <= 0.12f || progress >= 1) {
        return;
    }
    const float strandAge = (progress - 0.12f) / 0.88f;
    const float envelope = std::sin(DirectX::XM_PI * strandAge);
    const Vector3 right = camera->GetViewMatrix().Invert().Right();
    const Color base(0.56f, 0.39f, 0.96f, 1);
    const Color hue = Color::Lerp(base, tint, tint.w * 0.65f);
    m_vertices.clear();
    for (int strand = 0; strand < UnravelStrands; ++strand) {
        // 描画用の帯は中心が明るく縁が透明。各端でも幅と不透明度を滑らかに0へ戻す。
        const auto knot = [&](float u) {
            const float phase =
                yaw + strand * 2.17f + strandAge * (3.4f + strand * 0.44f) + u * (2.7f + 0.28f * strand);
            const float radius = (7.8f - 3.6f * u + 4.2f * envelope) * (1.0f - 0.72f * strandAge);
            const float length = (13.0f + 2.8f * strand) * (0.65f + envelope * 0.35f);
            const Vector3 line =
                center + Vector3(radius * std::cos(phase), -15.0f + strandAge * 21.0f + length * u,
                                 radius * std::sin(phase)) *
                             scale;
            const float taper = std::sin(DirectX::XM_PI * u);
            const auto span = right * ((1.05f + 0.26f * strand) * scale * envelope * taper);
            const auto vertex = [](Vector3 pos, Color color) {
                VERTEX_3D v{};
                v.position = pos;
                v.color = color;
                v.uv = {0.5f, 0.5f};
                return v;
            };
            return std::array{vertex(line - span, Color(hue.x, hue.y, hue.z, 0)),
                              vertex(line, Color(0.68f + hue.x * 0.28f, 0.73f + hue.y * 0.22f, 0.99f,
                                                 envelope * taper * 0.94f)),
                              vertex(line + span, Color(hue.x, hue.y, hue.z, 0))};
        };
        auto a = knot(0);
        for (int j = 1; j <= UnravelSegments; ++j) {
            auto b = knot(static_cast<float>(j) / UnravelSegments);
            for (int side = 0; side < 2; ++side) {
                m_vertices.insert(m_vertices.end(),
                                  {a[side], b[side], a[side + 1], a[side + 1], b[side], b[side + 1]});
            }
            a = b;
        }
    }
    DrawEffectVertices(m_shader, BS_ALPHABLEND);
}

void GhostModel::DrawBeam(Camera* cam, Vector3 start, Vector3 end, float width, Color color, bool spirit) {
    const Vector3 direction = end - start;
    if (direction.LengthSquared() < 0.000001f) {
        return;
    }
    m_vertices.resize(BeamVertexCount); // オーラ用の予約容量は維持し、線に必要な頂点だけ転送する。

    // 始点・終点を動かさず、板の幅方向だけをカメラへ向ける。
    // 地上のスライムにも空中のドローンにも、同じ方法で線を引ける。
    cam->SetCamera();
    const Matrix inverseView = cam->GetViewMatrix().Invert();
    const Vector3 center = (start + end) * 0.5f;
    const Vector3 toCamera = inverseView.Translation() - center;
    Vector3 side = direction.Cross(toCamera);

    // 光線を真正面から見る場合は外積が0になるので、別の軸で幅方向を作る。
    if (side.LengthSquared() < 0.000001f) {
        side = direction.Cross(Vector3(0.0f, 1.0f, 0.0f));
    }
    if (side.LengthSquared() < 0.000001f) {
        side = direction.Cross(Vector3(1.0f, 0.0f, 0.0f));
    }
    side.Normalize();

    if (spirit) {
        // 霊弾は進行方向によらずカメラに正対した円として表示する。
        side = Vector3::TransformNormal(Vector3(1, 0, 0), inverseView);
        side.Normalize();
        Vector3 up = Vector3::TransformNormal(Vector3(0, 1, 0), inverseView);
        up.Normalize();
        start = center - up * width * 0.5f;
        end = center + up * width * 0.5f;
    }

    // 色付きの外側と細い芯で支援線を見やすくする。
    const auto setStrip = [&](int firstVertex, float width, const Color& color) {
        const Vector3 offset = side * (width * 0.5f);
        const Vector3 corners[4] = {start - offset, start + offset, end - offset, end + offset};
        const int indices[6] = {0, 1, 2, 2, 1, 3};
        const Vector2 uv[4] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};

        for (int i = 0; i < 6; ++i) {
            VERTEX_3D& vertex = m_vertices[firstVertex + i];
            vertex.position = corners[indices[i]];
            vertex.color = color;
            vertex.uv = spirit ? uv[indices[i]] : Vector2(0.5f, 0.5f);
        }
    };

    setStrip(0, width, Color(color.x, color.y, color.z, 0.3f));
    setStrip(6, spirit ? width : width * 0.3f, Color(color.x, color.y, color.z, 0.95f));
    DrawEffectVertices(spirit ? m_spiritShader : m_shader, BS_ADDITIVE);
}

void GhostModel::DrawBossSpirit(Camera* camera, Vector3 center, Vector3 velocity, float radius) {
    camera->SetCamera();

    // カメラの右と上を使って霊弾の正面を作る。どの方向から見ても弾頭が手前に見える。
    const Matrix inverseView = camera->GetViewMatrix().Invert();
    const Vector3 right = inverseView.Right() * radius;
    const Vector3 up = inverseView.Up() * radius;
    m_vertices.clear();
    const auto vertex = [](Vector3 position, Color color) {
        VERTEX_3D result{};
        result.position = position;
        result.color = color;
        result.uv = Vector2(0.5f, 0.5f);
        return result;
    };

    // 進行方向の後ろにだけ、先細りの短い残光を置く。正面からは円い弾頭が見える。
    Vector3 side = velocity.Cross(inverseView.Translation() - center);
    if (side.LengthSquared() > 0.000001f) {
        side.Normalize();
        const auto tip = vertex(center - velocity * BossSpiritTrailSeconds, Color(0.58f, 0.24f, 1, 0));
        const auto spine = vertex(center, Color(0.64f, 0.88f, 1, 0.92f));
        const Color edge(0.36f, 0.18f, 0.95f, 0.18f);
        const auto left = vertex(center - side * (radius * 0.85f), edge);
        const auto rightEdge = vertex(center + side * (radius * 0.85f), edge);
        m_vertices.insert(m_vertices.end(), {tip, left, spine, tip, spine, rightEdge});
    }

    // 判定半径に濃い紫の輪郭を合わせて、明るい地面でも弾頭と尾を区別できるようにする。
    const auto rings = [&](Vector3 radial) {
        return std::array{vertex(center + radial * 0.54f, Color(0.70f, 1, 1, 1)),
                          vertex(center + radial * 0.79f, Color(0.13f, 0.66f, 1, 1)),
                          vertex(center + radial, Color(0.24f, 0.12f, 0.51f, 0.94f)),
                          vertex(center + radial * 1.38f, Color(0.70f, 0.38f, 1, 0))};
    };
    const auto core = vertex(center, Color(1, 1, 1, 1));
    auto previous = rings(right);
    for (size_t i = 1; i <= BossSpiritSegments; ++i) {
        const float angle = DirectX::XM_2PI * static_cast<float>(i) / BossSpiritSegments;
        const auto next = rings(right * std::cos(angle) + up * std::sin(angle));
        m_vertices.insert(m_vertices.end(), {core, previous[0], next[0]});
        for (size_t j = 1; j < next.size(); ++j) {
            m_vertices.insert(m_vertices.end(),
                              {previous[j - 1], previous[j], next[j - 1], next[j - 1], previous[j], next[j]});
        }
        previous = next;
    }
    DrawEffectVertices(m_shader, BS_ALPHABLEND);
}

void GhostModel::DrawEffectVertices(Shader& shader, EBlendState blend) {
    // ビームや霊弾が今回組み立てた頂点列を、共用の描画バッファへ転送する。
    m_buffer.Modify(m_vertices);

    ID3D11DeviceContext* context = Renderer::GetDeviceContext();

    // 描画状態を保存し、半透明エフェクトの設定を後続のUIや他のオブジェクトに残さない。
    Microsoft::WRL::ComPtr<ID3D11BlendState> previousBlend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> previousDepth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> previousRasterizer;
    float previousBlendFactor[4]{};
    UINT previousSampleMask = 0;
    UINT previousStencilReference = 0;
    D3D11_PRIMITIVE_TOPOLOGY previousTopology;

    context->OMGetBlendState(previousBlend.GetAddressOf(), previousBlendFactor, &previousSampleMask);
    context->OMGetDepthStencilState(previousDepth.GetAddressOf(), &previousStencilReference);
    context->RSGetState(previousRasterizer.GetAddressOf());
    context->IAGetPrimitiveTopology(&previousTopology);

    Renderer::SetBlendState(blend);

    // このプロジェクトのfalse設定は、深度テストを残して深度の書き込みだけを止める。
    // 地形や敵に隠れる部分は隠しつつ、透明な光で他の描画を遮らないようにする。
    Renderer::SetDepthEnable(false);
    context->RSSetState(m_rasterizer.Get());

    Matrix world = Matrix::Identity; // 頂点にワールド座標を直接設定している。
    Renderer::SetWorldMatrix(&world);
    Renderer::SetUV(0, 0, 1, 1);
    shader.SetGPU();
    m_white.SetGPU();
    m_buffer.SetGPU();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(static_cast<UINT>(m_vertices.size()), 0);

    context->OMSetBlendState(previousBlend.Get(), previousBlendFactor, previousSampleMask);
    context->OMSetDepthStencilState(previousDepth.Get(), previousStencilReference);
    context->RSSetState(previousRasterizer.Get());
    context->IASetPrimitiveTopology(previousTopology);
}

void GhostModel::DrawSupportAura(Camera* camera, Vector3 center, float radius, double seconds) {
    if (!camera || !m_rasterizer) {
        return;
    }
    camera->SetCamera();
    const Matrix inverseView = camera->GetViewMatrix().Invert();
    const Vector3 right = Vector3::TransformNormal(Vector3(1, 0, 0), inverseView);
    const Vector3 up = Vector3::TransformNormal(Vector3(0, 1, 0), inverseView);
    m_vertices.resize(GhostSupportAura::VertexCount); // Initで確保済みの容量から再利用する。
    const size_t count = GhostSupportAura::Build(m_vertices, center, radius, seconds, right, up);
    if (count == 0) {
        return;
    }
    m_vertices.resize(count);
    DrawEffectVertices(m_shader, BS_ADDITIVE);
}
