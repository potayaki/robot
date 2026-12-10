/// @file CPlayerUI.h
/// @brief HPとミサイル待ち時間をリング状に表示するUI。

#pragma once
#include "Object.h"
#include "Texture.h"
#include "VertexBuffer.h"
#include "IndexBuffer.h"

struct UIBuffer {
    /// リングUIの残量（0～1）。
    float Rate;
    /// リングに表示するRGB色。
    DirectX::SimpleMath::Vector3 Color;
};

class CPlayerUI : public Object {
private:
    /// 描画に使用する頂点の配列。
    std::vector<VERTEX_3D> m_vertices;
    /// 三角形を構成する頂点番号の配列。
    std::vector<unsigned int> m_indices;
    /// 描画頂点を保持するGPUバッファ。
    VertexBuffer<VERTEX_3D> m_vertexBuffer;
    /// 描画する頂点の順番を保持するGPUバッファ。
    IndexBuffer m_indexBuffer;

    /// HPリングの描画に使用する画像。
    Texture m_textureHP;
    /// ミサイルの待ち時間リングに使用する画像。
    Texture m_textureMissile;

    /// このオブジェクトの描画に使用するシェーダー。
    Shader m_shader;

    /// GPUに値を送るためのバッファ
    ID3D11Buffer* m_pUIBuffer = nullptr;

    /// 現在HPを最大HPで割った割合（0～1）。
    float m_hpRate;
    /// ミサイルの再発射準備が完了した割合（0～1）。
    float m_missileRate;

public:
    CPlayerUI();
    ~CPlayerUI();

    /// HP とミサイルのリングを描く四角形とシェーダーを準備する。
    void Init() override;

    /// 自機の残り HP とミサイルの装填時間を、それぞれ 0～1 の割合に直す。
    void Update() override;

    /// 共通の中心で大きさと色を変え、二つのリングを重ねる。
    void Draw(Camera* cam) override;

    /// リングの色と残量をシェーダーに渡していた定数バッファを解放する。
    void Uninit() override;

    // 外から割合を設定するための関数
    void SetHpRate(float rate) {
        m_hpRate = rate;
    }

    void SetMissileRate(float rate) {
        m_missileRate = rate;
    }
};
