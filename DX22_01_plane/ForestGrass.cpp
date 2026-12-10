/// @brief 地表に根を置いた草株を作成し、可視区画をまとめて描画する。

#include "ForestGrass.h"
#include "ForestCraterField.h"
#include "Application.h"
#include "Camera.h"
#include "ForestLayout.h"
#include "ForestMeadow.h"
#include "Renderer.h"
// 葉が見えなくなる距離を描画側とそろえ、それより遠い区画は GPU に送らない。
#include "shader/meadowViewDistance.hlsli"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>

using namespace DirectX::SimpleMath;
using Microsoft::WRL::ComPtr;

namespace {
    struct Blade {
        /// ワールド座標の根元と、色・揺らぎに使う0～1の乱数。
        Vector4 root;

        /// 葉の高さ、半幅、方位（ラジアン）、静止時の葉先の倒れ幅。
        Vector4 traits;
    };

    static_assert(sizeof(Blade) == 32);

    constexpr int TileSize = 160;
    constexpr int CellsPerSide = 21;
    constexpr int MeadowHalfWidth = 1280;
    constexpr int MeadowStartZ = -1440;
    constexpr int BurnWidth = (MeadowHalfWidth + 4 - MeadowBurnMinX + MeadowBurnCell - 1) / MeadowBurnCell;
    constexpr int BurnHeight =
        (static_cast<int>(ForestLayout::CampMaxZ) - MeadowBurnMinZ + MeadowBurnCell - 1) / MeadowBurnCell;
    constexpr float NoFuel = (std::numeric_limits<float>::max)();
    constexpr int FireGroupCells = 4; // 炎の代表点を選ぶ32ワールド単位四方の区画。

    uint32_t FireRootPriority(uint32_t cell, uint32_t impactSeed) {
        uint32_t hash = cell ^ impactSeed;
        hash ^= hash >> 16;
        hash *= 0x7feb352du;
        hash ^= hash >> 15;
        hash *= 0x846ca68bu;
        return hash ^ (hash >> 16);
    }

    int BurnCellIndex(const Vector3& feet) {
        const int x = static_cast<int>(std::floor((feet.x - MeadowBurnMinX) / MeadowBurnCell));
        const int z = static_cast<int>(std::floor((feet.z - MeadowBurnMinZ) / MeadowBurnCell));
        return x >= 0 && x < BurnWidth && z >= 0 && z < BurnHeight ? z * BurnWidth + x : -1;
    }

    constexpr float CellSize = static_cast<float>(TileSize) / CellsPerSide;
    constexpr UINT VerticesPerBlade = 9;
} // namespace

bool ForestGrass::Init() {
    *this = ForestGrass{};
    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"GRASS_ROOT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"GRASS_TRAITS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1},
    };
    if (FAILED(Renderer::CreateVertexShader(m_vertexShader.GetAddressOf(), m_layout.GetAddressOf(), layout,
                                            ARRAYSIZE(layout), "shader/forestGrassVS.hlsl")) ||
        FAILED(Renderer::CreatePixelShader(m_pixelShader.GetAddressOf(), "shader/forestGrassPS.hlsl"))) {
        return false;
    }
    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    rasterizer.MultisampleEnable = TRUE;
    auto device = Renderer::GetDevice();
    if (FAILED(device->CreateRasterizerState(&rasterizer, m_rasterizer.GetAddressOf()))) {
        return false;
    }

    m_fuelRoots.assign(BurnWidth * BurnHeight, Vector3(0, NoFuel, 0));
    m_ignition.resize(BurnWidth * BurnHeight);
    std::mt19937 random(62041);
    const auto unit = [&] { return static_cast<float>(random() >> 8) / 16777216.0f; };
    std::vector<Blade> blades;
    constexpr int tileColumns = 2 * MeadowHalfWidth / TileSize;
    constexpr int tileRows =
        (static_cast<int>(ForestLayout::CampMaxZ) - MeadowStartZ + TileSize - 1) / TileSize;
    // 道や野営地の空きも含め、1セルあたり約5枚を先に確保する。
    blades.reserve(tileColumns * tileRows * CellsPerSide * CellsPerSide * 5);

    // 1セルの中で株の中心をずらす。葉は株ごとに近い背丈を持ち、根元から別々の方向へ倒れる。
    for (int z = MeadowStartZ; z < ForestLayout::CampMaxZ; z += TileSize) {
        for (int x = -MeadowHalfWidth; x < MeadowHalfWidth; x += TileSize) {
            const auto first = static_cast<UINT>(blades.size());
            float low = (std::numeric_limits<float>::max)();
            float high = std::numeric_limits<float>::lowest();
            for (int row = 0; row < CellsPerSide; ++row) {
                for (int col = 0; col < CellsPerSide; ++col) {
                    const float cx = x + (col + unit()) * CellSize;
                    const float cz = z + (row + unit()) * CellSize;
                    const float cover = ForestMeadow::Cover(cx, cz);
                    if (unit() >= cover) {
                        continue;
                    }
                    const float height = 4.4f + 4.1f * unit();
                    const float facing = DirectX::XM_2PI * unit();
                    const int count = 4 + static_cast<int>(random() % 4);
                    for (int i = 0; i < count; ++i) {
                        const float yaw = facing + i * 2.40f + unit() * 0.6f;
                        const float spread = 0.5f + unit() * 3.5f;
                        const float bx = cx + std::cos(yaw) * spread;
                        const float bz = cz + std::sin(yaw) * spread;

                        // 密生域は境界まで株の広がり以上の余裕がある。境界付近だけ各葉を調べる。
                        if (cover < 1.0f && ForestMeadow::Cover(bx, bz) <= 0.0f) {
                            continue;
                        }
                        const float by = ForestLayout::GroundHeight(bx, bz) - 0.22f;
                        const float length = height * (0.78f + 0.45f * unit());
                        const float halfWidth = length * (0.034f + 0.028f * unit());
                        blades.push_back({{bx, by, bz, unit()},
                                          {length, halfWidth, yaw, length * (0.09f + 0.26f * unit())}});
                        RegisterFuel({bx, by, bz});
                        low = (std::min)(low, by);
                        high = (std::max)(high, by + length);
                    }
                }
            }
            const auto count = static_cast<UINT>(blades.size()) - first;
            if (count != 0) {
                // 株の広がりと風で葉先が区画の辺を越える分も、境界に含める。
                constexpr float half = TileSize * 0.5f;
                const float halfHeight = (high - low) * 0.5f;
                const float radius = std::sqrt(2.0f * half * half + halfHeight * halfHeight) + 16.0f;
                m_tiles.push_back({{x + half, low + halfHeight, z + half}, radius, first, count});
            }
        }
    }
    if (blades.empty()) {
        return false;
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(sizeof(Blade) * blades.size());
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = blades.data();
    if (FAILED(device->CreateBuffer(&desc, &initial, m_instances.GetAddressOf()))) {
        return false;
    }

    // 草の頂点は作り直さず、セルごとの着火時刻を別のテクスチャでシェーダーへ渡す。
    D3D11_TEXTURE2D_DESC burnDesc{};
    burnDesc.Width = BurnWidth;
    burnDesc.Height = BurnHeight;
    burnDesc.MipLevels = burnDesc.ArraySize = burnDesc.SampleDesc.Count = 1;
    burnDesc.Format = DXGI_FORMAT_R32_FLOAT;
    burnDesc.Usage = D3D11_USAGE_DEFAULT;
    burnDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA burnInitial{};
    burnInitial.pSysMem = m_ignition.data();
    burnInitial.SysMemPitch = BurnWidth * sizeof(float);
    return SUCCEEDED(device->CreateTexture2D(&burnDesc, &burnInitial, m_burnTexture.GetAddressOf())) &&
           SUCCEEDED(
               device->CreateShaderResourceView(m_burnTexture.Get(), nullptr, m_burnView.GetAddressOf()));
}

void ForestGrass::RegisterFuel(const Vector3& feet) {
    const int cell = BurnCellIndex(feet);
    if (cell >= 0 && !m_fuelRoots.empty()) {
        m_fuelRoots[cell] = feet;
    }
}

bool ForestGrass::Ignite(const Vector3& center, float radius, std::vector<Vector3>& fireFeet,
                         const ForestCraterField* craters) {
    fireFeet.clear();
    if (!m_burnView || radius <= 0) {
        return false;
    }
    const auto bound = [](float value, int origin, int size) {
        return std::clamp(static_cast<int>(std::floor((value - origin) / MeadowBurnCell)), 0, size - 1);
    };
    const int left = bound(center.x - radius, MeadowBurnMinX, BurnWidth);
    const int right = bound(center.x + radius, MeadowBurnMinX, BurnWidth);
    const int front = bound(center.z - radius, MeadowBurnMinZ, BurnHeight);
    const int back = bound(center.z + radius, MeadowBurnMinZ, BurnHeight);
    const float radiusSq = radius * radius;
    const float stamp = BurnClock();
    const auto withinBlast = [&](Vector3 feet) {
        if (craters) {
            feet.y += craters->SampleAt(feet.x, feet.z).offset;
        }
        return Vector3::DistanceSquared(feet, center) <= radiusSq;
    };

    struct FireRoot {
        int cell = -1;
        uint32_t priority = UINT32_MAX;
    };

    const int groupWidth = right / FireGroupCells - left / FireGroupCells + 1;
    const int groupHeight = back / FireGroupCells - front / FireGroupCells + 1;
    std::vector<FireRoot> fireGroups(groupWidth * groupHeight);
    std::vector<int> bareSoil;
    FireRoot fallback;

    // 爆発位置から毎回同じ優先順を作り、燃えた区画の中から炎を表示する根を選ぶ。
    const uint32_t impactSeed = (left + front * BurnWidth) * 0x9e3779b9u;
    for (int z = front; z <= back; ++z) {
        for (int x = left; x <= right; ++x) {
            const int i = z * BurnWidth + x;
            const Vector3& root = m_fuelRoots[i];
            if (m_ignition[i] != 0) {
                continue;
            }
            if (root.y == NoFuel) {
                // 密生した草地では株と株の間の土も焦がし、焼け跡に緑の点が残るのを防ぐ。
                const float sx = MeadowBurnMinX + (x + 0.5f) * MeadowBurnCell;
                const float sz = MeadowBurnMinZ + (z + 0.5f) * MeadowBurnCell;
                if (ForestMeadow::Cover(sx, sz) >= 0.90f &&
                    withinBlast({sx, ForestLayout::GroundHeight(sx, sz), sz})) {
                    bareSoil.push_back(i);
                }
                continue;
            }
            if (!withinBlast(root)) {
                continue;
            }
            m_ignition[i] = stamp;
            const int groupX = x / FireGroupCells - left / FireGroupCells;
            const int groupZ = z / FireGroupCells - front / FireGroupCells;
            auto& pick = fireGroups[groupZ * groupWidth + groupX];
            const auto priority = FireRootPriority(i, impactSeed);
            if (pick.cell < 0 || priority < pick.priority) {
                pick = {i, priority};
            }
            if (fallback.cell < 0 || priority < fallback.priority) {
                fallback = {i, priority};
            }
        }
    }
    if (fallback.cell < 0) {
        return false;
    }
    for (int cell : bareSoil) {
        m_ignition[cell] = stamp;
    }

    // 各株に1/8の確率を与え、当たった区画ごとに1点だけ残す。外縁の小さな区画ほど間引かれる。
    for (const auto& pick : fireGroups) {
        if (pick.cell >= 0 && pick.priority < UINT32_MAX / 8) {
            fireFeet.push_back(m_fuelRoots[pick.cell]);
        }
    }
    if (fireFeet.empty()) {
        fireFeet.push_back(m_fuelRoots[fallback.cell]);
    }
    D3D11_BOX box{static_cast<UINT>(left),      static_cast<UINT>(front),    0,
                  static_cast<UINT>(right + 1), static_cast<UINT>(back + 1), 1};
    if (m_dirty.back != 0) {
        box.left = (std::min)(box.left, m_dirty.left);
        box.top = (std::min)(box.top, m_dirty.top);
        box.right = (std::max)(box.right, m_dirty.right);
        box.bottom = (std::max)(box.bottom, m_dirty.bottom);
    }
    m_dirty = box;
    m_hasIgnited = true;
    return true;
}

float ForestGrass::BurnFraction(const Vector3& feet) const {
    const int i = BurnCellIndex(feet);
    if (m_ignition.empty() || i < 0 || m_ignition[i] == 0) {
        return 0;
    }
    return std::clamp((BurnClock() - m_ignition[i]) / BurnDuration, 0.0f, 1.0f);
}

ID3D11ShaderResourceView* ForestGrass::PrepareBurnMap() {
    if (m_dirty.back != 0) {
        const float* start = m_ignition.data() + m_dirty.top * BurnWidth + m_dirty.left;
        Renderer::GetDeviceContext()->UpdateSubresource(m_burnTexture.Get(), 0, &m_dirty, start,
                                                        BurnWidth * sizeof(float), 0);
        m_dirty = {};
    }
    return m_hasIgnited ? m_burnView.Get() : nullptr;
}

void ForestGrass::Draw(Camera* camera) const {
    if (!camera || !m_instances) {
        return;
    }

    // 呼び出し側が設定した3Dカメラと風の定数バッファを、地表と共有する。
    const Matrix view = camera->GetViewMatrix();
    const float tanY = std::tan(camera->GetVerticalFieldOfView() * 0.5f);
    const float tanX = tanY * Application::GetWidth() / (std::max)(1u, Application::GetHeight());
    auto context = Renderer::GetDeviceContext();
    ComPtr<ID3D11VertexShader> oldVS;
    ComPtr<ID3D11PixelShader> oldPS;
    ComPtr<ID3D11InputLayout> oldLayout;
    ComPtr<ID3D11Buffer> oldBuffer;
    ComPtr<ID3D11RasterizerState> oldRasterizer;
    D3D11_PRIMITIVE_TOPOLOGY oldTopology;
    UINT oldStride, oldOffset;
    context->VSGetShader(oldVS.GetAddressOf(), nullptr, nullptr);
    context->PSGetShader(oldPS.GetAddressOf(), nullptr, nullptr);
    context->IAGetInputLayout(oldLayout.GetAddressOf());
    context->IAGetVertexBuffers(0, 1, oldBuffer.GetAddressOf(), &oldStride, &oldOffset);
    context->IAGetPrimitiveTopology(&oldTopology);
    context->RSGetState(oldRasterizer.GetAddressOf());

    constexpr UINT stride = sizeof(Blade);
    constexpr UINT offset = 0;
    context->IASetVertexBuffers(0, 1, m_instances.GetAddressOf(), &stride, &offset);
    context->IASetInputLayout(m_layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->RSSetState(m_rasterizer.Get());
    context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    for (const auto& tile : m_tiles) {
        const Vector3 center = Vector3::Transform(tile.center, view);
        const float farZ = center.z + tile.radius;

        // 区画の端だけが描画距離に入る場合もあるので、中心からの距離に区画の半径を考慮する。
        const float farDistance = GrassBladeFadeEnd + tile.radius;
        if (farZ > 0 && center.LengthSquared() < farDistance * farDistance &&
            std::abs(center.x) <= farZ * tanX + tile.radius &&
            std::abs(center.y) <= farZ * tanY + tile.radius) {
            context->DrawInstanced(VerticesPerBlade, tile.count, 0, tile.first);
        }
    }
    context->VSSetShader(oldVS.Get(), nullptr, 0);
    context->PSSetShader(oldPS.Get(), nullptr, 0);
    context->IASetInputLayout(oldLayout.Get());
    context->IASetVertexBuffers(0, 1, oldBuffer.GetAddressOf(), &oldStride, &oldOffset);
    context->IASetPrimitiveTopology(oldTopology);
    context->RSSetState(oldRasterizer.Get());
}
