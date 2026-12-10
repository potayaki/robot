/// @brief ステージ上の経験値の粒を保持し、機体に届いた分だけ経験値を渡す。
#pragma once
#include "ExperienceOrb.h"
#include "ExperienceOrbRenderer.h"
#include "Object.h"
#include <random>
#include <span>
#include <vector>

class CPlayer;

class CExperienceOrbManager : public Object {
public:
    void Init() override;

    // 粒ごとに落下や吸い寄せを進め、自機に届いた分をこのフレームの経験値にまとめる。
    void Update() override;
    void Draw(Camera* camera) override;
    void Uninit() override;
    /// 撃破した敵のワールド座標から8〜10粒を落とす。重みが0以下なら報酬はない。
    void Drop(const DirectX::SimpleMath::Vector3& position, int dropWeight);

    /// 未回収の粒の現在位置をミニマップの描画中に参照する。
    std::span<const ExperienceOrb> GetOrbs() const {
        return m_orbs;
    }

#ifdef _DEBUG
    /// 自機の足元に現在の水平回収半径を表示する。
    bool m_debugShowMagnetRadius = false;
    void DrawDebugUI(CPlayer& player);
#endif

private:
    /// 敵や短命の演出パーティクルと独立して、回収されるまでステージに残す。
    std::vector<ExperienceOrb> m_orbs;
    /// 粒の抽選と飛び方を、敵の出現・装備抽選とは独立に決める乱数。
    std::mt19937 m_random{std::random_device{}()};
    /// 全ての粒の描画資源を共有する。
    ExperienceOrbRenderer m_renderer;
};
