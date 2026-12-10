/// @brief タイトル台座の周囲から襲いかかる敵フィギュア。
#pragma once
#include "MeshRenderer.h"
#include "Shader.h"
#include "Texture.h"
#include "TitleEnemyGuide.h"
#include "TitleEnemyCamera.h"
#include <array>
#include <functional>

class TitleEnemyFigures {
public:
    // 地面の高さを返す関数を受け取り、各フィギュアの配置と観察カメラの注視点を用意する。
    bool Init(const std::function<float(float, float)>& groundHeight);
    const TitleEnemyCamera::Target* GetTarget(TitleEnemyKind kind) const;
    // タイトルのライティング、カメラ、深度設定を共有する。
    void Draw(const DirectX::SimpleMath::Matrix& root, const TitleEnemyCamera& camera,
              TitleEnemyKind selected, bool shadowPass = false);

private:
    struct Figure {
        MeshRenderer renderer;
        Texture texture;
        bool ready = false;
    };

    // 同じ種類のモデルを複数置けるように、台座上の位置や大きさをモデル本体と分けて持つ。
    struct Placement {
        TitleEnemyKind kind;
        DirectX::SimpleMath::Matrix local;
        TitleEnemyCamera::Target target;
        float radius = 0;
    };

    std::array<Figure, static_cast<size_t>(TitleEnemyKind::Count)> m_figures{};
    std::array<Placement, 6> m_placements{};
    Shader m_portraitShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_portraitLight;
};
