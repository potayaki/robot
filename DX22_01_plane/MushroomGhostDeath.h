/// @file MushroomGhostDeath.h
/// @brief キノコとGhostの生前のモデルを、戦闘判定のない撃破演出に引き継ぐ。
#pragma once
#include <SimpleMath.h>
#include <memory>

class EnemyDeath;
class GhostModel;
class MushroomModel;

namespace MushroomGhostDeath {
    /// feetは撃破時の茎の根元（ジャンプを含むワールド座標）。yawはラジアン。
    EnemyDeath* SpawnMushroom(std::unique_ptr<MushroomModel> model, const DirectX::SimpleMath::Vector3& feet,
                              float yaw, float scale, const DirectX::SimpleMath::Color& tint,
                              bool warningRed = false);
    /// centerは撃破時の浮遊中心（ワールド座標）。共有モデルに個体の消滅状態を保持しない。
    EnemyDeath* SpawnGhost(std::shared_ptr<GhostModel> model, const DirectX::SimpleMath::Vector3& center,
                           float yaw, float scale, const DirectX::SimpleMath::Color& tint);
} // namespace MushroomGhostDeath
