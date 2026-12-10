/// @file SlimeFlyDeath.h
/// @brief 生きていた個体の描画資源を受け取り、撃破後の姿勢だけを再生する。

#pragma once

#include <SimpleMath.h>
#include <array>
#include <memory>

class EnemyDeath;
class EnemyTint;
class TestCube;
class TestModel;

namespace SlimeFlyDeath {
    /// worldは最後の描画姿勢、feetはその姿勢をつぶすワールド座標の接地点。
    EnemyDeath* StartSlime(std::unique_ptr<TestModel> model, const DirectX::SimpleMath::Matrix& world,
                           const DirectX::SimpleMath::Vector3& feet,
                           const DirectX::SimpleMath::Color& tint = {1, 1, 1, 0}, float flash = 0);

    /// ドローンのFBX原点は胴体から離れているため、回転の中心と正面方向を別に渡す。
    EnemyDeath* StartFly(std::unique_ptr<TestModel> model, const DirectX::SimpleMath::Matrix& world,
                         const DirectX::SimpleMath::Vector3& center, float yaw, float radius,
                         const DirectX::SimpleMath::Color& tint = {1, 1, 1, 0}, float flash = 0);

    // 簡易ドローンでは、各部品と撃破時の行列が同じ添字で対応する。
    using DroneParts = std::array<std::unique_ptr<TestCube>, 9>;
    using PartWorlds = std::array<DirectX::SimpleMath::Matrix, 9>;
    /// FBX未配置時は、ローターを含む九つの部品をそのまま引き継ぐ。
    EnemyDeath* StartFly(DroneParts parts, const PartWorlds& worlds, std::shared_ptr<EnemyTint> tint,
                         const DirectX::SimpleMath::Vector3& center, float yaw, float radius, float flash);
} // namespace SlimeFlyDeath
