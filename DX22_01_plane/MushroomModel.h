/// @file MushroomModel.h
/// @brief キノコモデルの読込と、通常色・予告色の描画。

#pragma once
#include "Camera.h"
#include "Shader.h"
#include "Texture.h"
#include "MeshRenderer.h"
#include "Material.h"
#include <memory>

class Ground;

class MushroomModel {
public:
    /// キノコのメッシュ、材質、接地点を用意する。他のキノコが読み込んでいれば同じ資源を使う。
    bool Init();

    /// ワールド座標の足元を基準に、通常サイズへ倍率を掛けて描画する。yawはラジアン。
    void Draw(Camera* camera, DirectX::SimpleMath::Vector3 feet, float yaw, bool red, float scale = 1.0f,
              const DirectX::SimpleMath::Color& tint = DirectX::SimpleMath::Color(1, 1, 1, 0),
              float hitFlash = 0.0f);

    /// 足元に回転を掛けた姿勢で、茎・傘が地表に接する行列のY移動量を返す（ワールド単位）。
    /// 地形が取得できないときは fallback の高さを平らな地面として使う。
    float ContactHeight(const DirectX::SimpleMath::Matrix& pose, const Ground* ground, float fallback) const;

    /// 生前と同じ材質で、横倒しを含むワールド行列を描画する。
    void DrawPose(Camera* camera, DirectX::SimpleMath::Matrix pose, bool red,
                  const DirectX::SimpleMath::Color& tint, float hitFlash = 0.0f);

private:
    struct Resources;

    /// 群れの全個体で共有するメッシュ・画像・描画シェーダー。
    std::shared_ptr<Resources> m_resources;
};
