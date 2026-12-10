/// @brief このプレイでミサイルが掘った、土の地表からの頂点ごとの高低差。

#pragma once
#include "ForestTerrain.h"
#include <vector>

class ForestCraterField {
public:
    static constexpr int Cell = ForestLayout::TerrainCell / 4;
    static constexpr int MinX = ForestLayout::TerrainMinX, MaxX = ForestLayout::TerrainMaxX;
    static constexpr int MinZ = ForestLayout::TerrainMinZ, MaxZ = ForestLayout::TerrainMaxZ;
    static constexpr int Columns = (MaxX - MinX) / Cell + 1;
    static constexpr int Rows = (MaxZ - MinZ) / Cell + 1;

    struct Bounds {
        // 頂点番号。right と bottom は転送範囲のすぐ外側。
        unsigned left{}, top{}, right{}, bottom{};
    };

    struct Sample {
        float offset{}, slopeX{}, slopeZ{};
    };

    const std::vector<float>& Offsets() const {
        return m_offsets;
    }

    Bounds DirtyVertices() const {
        return m_dirty;
    }

    void ClearDirty() {
        m_dirty = {};
    }

    Sample SampleAt(float x, float z) const {
        if (m_offsets.empty() || !(x >= MinX && x < MaxX && z >= MinZ && z < MaxZ)) {
            return {};
        }
        const float gx = (x - MinX) / Cell;
        const float gz = (z - MinZ) / Cell;
        const int col = (std::min)(static_cast<int>(gx), Columns - 2);
        const int row = (std::min)(static_cast<int>(gz), Rows - 2);
        const float u = gx - col, v = gz - row;
        const float* h = &m_offsets[row * Columns + col];

        // 森のメッシュと同じ対角線で分割し、それぞれの三角形の平面を使う。
        if (u + v <= 1.0f) {
            const float dx = h[1] - h[0], dz = h[Columns] - h[0];
            return {h[0] + u * dx + v * dz, dx / Cell, dz / Cell};
        }
        const float farCorner = h[Columns + 1];
        const float dx = farCorner - h[Columns], dz = farCorner - h[1];
        return {farCorner + (u - 1) * dx + (v - 1) * dz, dx / Cell, dz / Cell};
    }

    bool Carve(const DirectX::SimpleMath::Vector3& impact, float radius) {
        if (!std::isfinite(radius) ||
            !(impact.x > MinX && impact.x < MaxX && impact.z > MinZ && impact.z < MaxZ && radius > 0)) {
            return false;
        }
        const float groundY =
            ForestLayout::GroundHeight(impact.x, impact.z) + SampleAt(impact.x, impact.z).offset;
        // 地面に触れた弾と地上の小型敵への直撃は深く掘り、上空の爆発は地表に届かない。
        const float altitude = std::abs(impact.y - groundY) / radius;
        if (!(altitude < 0.45f)) {
            return false;
        }
        const float force = 1.0f - Smooth((altitude - 0.12f) / (0.45f - 0.12f));
        const float reach = radius * std::sqrt(force);
        if (reach <= 0) {
            return false;
        }

        // 最外周の頂点は元の高さに固定し、石畳や場外との接続を保つ。
        const auto vertexIndex = [](float world, int origin, int count) {
            return static_cast<int>(std::clamp((world - origin) / Cell, 1.0f, static_cast<float>(count - 2)));
        };
        const int left = vertexIndex(impact.x - reach, MinX, Columns);
        const int right = vertexIndex(impact.x + reach, MinX, Columns);
        const int front = vertexIndex(impact.z - reach, MinZ, Rows);
        const int back = vertexIndex(impact.z + reach, MinZ, Rows);
        bool changed = false;

        // 爆発の周囲だけを走査する。中心を掘り、縁は少し持ち上げて地面に高さの差を残す。
        for (int row = front; row <= back; ++row) {
            const float z = static_cast<float>(MinZ + row * Cell);
            for (int col = left; col <= right; ++col) {
                const float x = static_cast<float>(MinX + col * Cell);
                const float dx = x - impact.x, dz = z - impact.z;
                const float t = std::sqrt(dx * dx + dz * dz) / reach;
                if (t >= 1.0f) {
                    continue;
                }
                const float bowl = (std::max)(0.0f, 1.0f - t * t / (0.82f * 0.82f));
                const float lip = Smooth(1.0f - std::abs(t - 0.82f) / 0.18f);
                const float border = (std::min)({x - MinX, MaxX - x, z - MinZ, MaxZ - z});
                const float offset =
                    radius * force * (0.076f * lip - 0.29f * bowl * bowl) * Smooth(border / (2.0f * Cell));
                if (m_offsets.empty()) {
                    m_offsets.resize(Columns * Rows);
                }
                float& current = m_offsets[row * Columns + col];

                // 爆心が重なる所は深い方の穴を残す。盛り土が穴の底を埋め戻すことはない。
                const float merged =
                    (current < 0 || offset < 0) ? (std::min)(current, offset) : (std::max)(current, offset);
                if (merged != current) {
                    current = merged;
                    changed = true;
                }
            }
        }
        if (changed) {
            const Bounds patch{static_cast<unsigned>(left), static_cast<unsigned>(front),
                               static_cast<unsigned>(right + 1), static_cast<unsigned>(back + 1)};
            if (m_dirty.right == 0) {
                m_dirty = patch;
            } else {
                m_dirty = {(std::min)(m_dirty.left, patch.left), (std::min)(m_dirty.top, patch.top),
                           (std::max)(m_dirty.right, patch.right), (std::max)(m_dirty.bottom, patch.bottom)};
            }
        }
        return changed;
    }

private:
    static float Smooth(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    std::vector<float> m_offsets;
    Bounds m_dirty{};
};
