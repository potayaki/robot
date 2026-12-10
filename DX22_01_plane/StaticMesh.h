/// @file StaticMesh.h
/// @brief Assimpの静的モデルから作る頂点、材質、テクスチャ。

#pragma once

#include <simplemath.h>
#include <string>
#include <vector>
#include <memory>
#include "Texture.h"
#include "Mesh.h"
#include "renderer.h"

class StaticMesh : public Mesh {
public:
    void Load(std::string filename, std::string texturedirectory = "");

    // この二つの配列は参照で返す。サブセットの材質番号で描画に使う材質を引ける。
    const std::vector<MATERIAL>& GetMaterials() {
        return m_materials;
    }

    const std::vector<SUBSET>& GetSubsets() {
        return m_subsets;
    }

    const std::vector<std::string>& GetTextureNames() {
        return m_texturenames;
    }

    // 埋め込み画像の所有権を呼び出し側に渡す。取得後の画像は返り値の側が保持する。
    std::vector<std::unique_ptr<Texture>> GetTextures() {
        return std::move(m_textures);
    }

private:
    /// マテリアル情報
    std::vector<MATERIAL> m_materials;
    /// テクスチャ名
    std::vector<std::string> m_texturenames;
    /// サブセット情報
    std::vector<SUBSET> m_subsets;
    /// テクスチャ群
    std::vector<std::unique_ptr<Texture>> m_textures;
};