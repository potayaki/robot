/// @file Mesh.h
/// @brief モデルの頂点とインデックスを保持する共通データ。

#pragma once
#include <vector>
#include "renderer.h"

class Mesh {
protected:
    /// 頂点座標群
    std::vector<VERTEX_3D> m_vertices;

    /// インデックスデータ群
    /// 各値は m_vertices の添字。同じ頂点を別の三角形でも共有できる。
    std::vector<unsigned int> m_indices;

public:
    // 頂点データ取得
    const std::vector<VERTEX_3D>& GetVertices() {
        return m_vertices;
    }

    // インデックスデータ取得
    const std::vector<unsigned int>& GetIndices() {
        return m_indices;
    }
};
