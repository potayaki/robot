/// @file CMiniMap.h
/// @brief 自機、敵、未回収の経験値を表示するミニマップ。

#pragma once
#include "Object.h"
#include "Texture.h"
#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "Material.h"

class CMiniMap : public Object {
private:
    /// そのフレームの経験値マーカーをまとめたHUD座標の頂点列。
    std::vector<VERTEX_3D> m_orbVertices;
    /// 三角形を構成する頂点番号の配列。
    std::vector<unsigned int> m_indices;
    /// 経験値マーカーを一度に転送する動的頂点バッファ。
    VertexBuffer<VERTEX_3D> m_orbBuffer;
    /// 描画する頂点の順番を保持するGPUバッファ。
    IndexBuffer m_indexBuffer;

    /// ：背景（枠）用
    VertexBuffer<VERTEX_3D> m_vertexBufferBg;
    /// ：敵（赤色）用
    VertexBuffer<VERTEX_3D> m_vertexBufferEnemy;
    /// プレイヤーと黒い内側背景に使う白色の頂点
    VertexBuffer<VERTEX_3D> m_vertexBufferPlayer;

    /// レーダーの内側背景用
    Texture m_texBackground;
    /// 黒い空でも見える色付きの外枠用
    Texture m_texFrame;
    /// プレイヤー
    Texture m_texPlayer;
    /// 敵の点用
    Texture m_texEnemy;

    /// 敵の光点を赤の濃淡に応じた不透明度で重ねるシェーダー。
    Shader m_enemyShader;
    /// 描画時に使用する色・反射・テクスチャ有効状態。
    std::unique_ptr<Material> m_material;

    /// レーダーの探知半径
    float m_radarRange = 500.0f;

public:
    CMiniMap();
    ~CMiniMap();

    /// 背景・枠・各マーカーを載せる図形とテクスチャを準備する。
    void Init() override;

    /// レーダーの表示位置は描画時に取得するため、ここでは更新しない。
    void Update() override;

    /// 自機を基準に敵と経験値の位置をレーダー上へ投影する。
    void Draw(Camera* cam) override;

    void Uninit() override;
};
