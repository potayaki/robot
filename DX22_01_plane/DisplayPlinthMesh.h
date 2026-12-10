/// @brief タイトルと結果画面に共通の、真鍮の縁が付いた円形展示台。

#pragma once
#include "Mesh.h"
#include <cmath>
#include <iterator>

class DisplayPlinthMesh : public Mesh {
public:
    /// 台座ローカル座標での天板の高さ。
    static constexpr float TopY = -1.14f;

    /// 部品を置ける平らな天板の半径（台座ローカル単位）。
    static constexpr float TopRadius = 10.10f;

    /// 真鍮の縁を含む台座全体の半径（台座ローカル単位）。
    static constexpr float OuterRadius = 10.23f;

    /// 台座ローカル座標での底の高さ。
    static constexpr float BottomY = -2.26f;

    // 旋盤で削った展示台の断面。上から順に天板、細い真鍮の縁、黒い側面、脚。
    DisplayPlinthMesh() {
        using DirectX::SimpleMath::Color;
        using DirectX::SimpleMath::Vector3;

        struct Ring {
            float radius, y;
            Color finish;
        };

        const Color charcoal(0.095f, 0.13f, 0.15f, 1);
        const Color brushed(0.25f, 0.32f, 0.33f, 1);
        const Color brass(0.64f, 0.43f, 0.21f, 1);
        const Ring profile[] = {
            {0, TopY, charcoal},          {TopRadius, TopY, brushed},      {OuterRadius, -1.23f, charcoal},
            {OuterRadius, -1.32f, brass}, {OuterRadius, -1.36f, charcoal}, {10.15f, -1.42f, charcoal},
            {10.15f, -2.06f, brushed},    {10.03f, -2.16f, charcoal},      {9.82f, -2.16f, charcoal},
            {9.82f, BottomY, charcoal}};

        // 断面の隣り合う二つの輪を一組にし、円周を一周する帯としてつなぐ。
        constexpr unsigned Sides = 128;
        for (unsigned row = 0; row + 1 < std::size(profile); ++row) {
            const auto& top = profile[row];
            const auto& bottom = profile[row + 1];
            const unsigned base = static_cast<unsigned>(m_vertices.size());
            for (unsigned i = 0; i <= Sides; ++i) {
                const float angle = i * DirectX::XM_2PI / Sides;
                const float x = std::cos(angle), z = std::sin(angle);
                Vector3 normal(x * (top.y - bottom.y), bottom.radius - top.radius, z * (top.y - bottom.y));
                normal.Normalize();
                for (auto ring : {top, bottom}) {
                    m_vertices.push_back(
                        {{x * ring.radius, ring.y, z * ring.radius}, normal, top.finish, {}});
                }
                if (i == 0) {
                    continue;
                }
                const unsigned a = base + (i - 1) * 2;
                m_indices.insert(m_indices.end(), {a, a + 2, a + 1, a + 1, a + 2, a + 3});
            }
        }
    }
};
