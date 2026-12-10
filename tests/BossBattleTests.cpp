/// @file BossBattleTests.cpp
/// @brief ボスの出現・撃破順、戦場の境界、自機とボスを同時に映す画角を検証する。

#include "../DX22_01_plane/BossBattleRules.h"
#include "../DX22_01_plane/BossCatalog.h"
#include "../DX22_01_plane/BossFraming.h"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace DirectX::SimpleMath;

namespace {
    // 中心だけが画面に残っても体は見切れる。球の半径まで含めて画面の各辺からの距離を調べる。
    void CheckFramedSphere(Vector3 center, float radius, float aspect, float tanY, Vector3 shift) {
        center -= Vector3(shift.x, shift.y, -shift.z);
        assert(center.z - radius >= 0.999f);
        // カメラから球に引いた接線の傾きを求め、透視投影された輪郭の両端を検証する。
        const auto checkAxis = [&](double coordinate, double tangent, double low, double high) {
            const double z = center.z;
            const double denominator = z * z - radius * radius;
            const double extent = radius * std::sqrt(coordinate * coordinate + denominator);
            const double left = (coordinate * z - extent) / (denominator * tangent);
            const double right = (coordinate * z + extent) / (denominator * tangent);
            assert(left >= low - 0.0001 && right <= high + 0.0001);
        };
        checkAxis(center.x, tanY * aspect, -0.68, 0.52);
        checkAxis(center.y, tanY, -0.72, 0.64);
    }

    void CheckBossFraming(float radius, float fov) {
        const float tanY = std::tan(fov * 0.5f);
        const Vector3 player(0, -16, 145);
        const Vector3 clearPlayer(0, 0, 350);
        const Vector3 distant(0, 0, 800);
        assert(BossFraming::Fit(player, distant, radius, fov, 16.0f / 9.0f, {}, 1.0f / 60) == Vector3{});
        for (float aspect : {16.0f / 9.0f, 4.0f / 3.0f, 9.0f / 16.0f}) {
            Vector3 shift{};
            assert(BossFraming::Fit(clearPlayer, distant, radius, fov, aspect, shift, 1.0f / 60) == shift);
            // 遠方の浮遊、真上、カメラの後ろ、画面両脇と着地点を続けて通っても全身が入る。
            for (const Vector3& boss :
                 {Vector3(0, 145, 450), Vector3(0, 110, 120), Vector3(0, 65, -72), Vector3(-340, 20, 160),
                  Vector3(420, 80, 140), Vector3(12, -20, 75)}) {
                shift = BossFraming::Fit(player, boss, radius, fov, aspect, shift, 1.0f / 60);
                CheckFramedSphere(player, 23, aspect, tanY, shift);
                CheckFramedSphere(boss, radius, aspect, tanY, shift);
            }
        }

        // 余裕がある場面での復帰はフレーム数に依存せず、停止中は動かない。
        const Vector3 previous(16, 10, 80);
        assert(BossFraming::Fit(clearPlayer, distant, radius, fov, 1, previous, 0) == previous);
        const auto after = BossFraming::Fit(clearPlayer, distant, radius, fov, 1, previous, 1);
        assert(after.z > 0 && after.z < previous.z);
        for (int fps : {15, 60, 144}) {
            auto shift = previous;
            for (int i = 0; i < fps; ++i) {
                shift = BossFraming::Fit(clearPlayer, distant, radius, fov, 1, shift, 1.0f / fps);
            }
            assert(Vector3::Distance(shift, after) < 0.001f);
        }
    }

    void CheckDodgeFootprint() {
        const std::array<Collision::Sphere, 8> world{{{{55, 6, 1087}, 23},
                                                      {{0, 126, 1437}, 42},
                                                      {{-20, 8, 1087}, 6},
                                                      {{130, 8, 1087}, 6},
                                                      {{5, 8, 1022}, 6},
                                                      {{105, 8, 1022}, 6},
                                                      {{5, 8, 1152}, 6},
                                                      {{105, 8, 1152}, 6}}};
        constexpr float fov = DirectX::XMConvertToRadians(52.0f);
        for (const Vector3& eye : {Vector3(55, 125, 980), Vector3(-75, 160, 970), Vector3(160, 150, 1050)}) {
            const auto view = DirectX::XMMatrixLookAtLH(eye, world.front().center, Vector3::Up);
            auto subjects = world;
            for (auto& sphere : subjects) {
                sphere.center = Vector3::Transform(sphere.center, view);
            }
            for (float aspect : {16.0f / 9.0f, 4.0f / 3.0f, 0.75f}) {
                const auto shift = BossFraming::Fit(subjects, fov, aspect, {}, 0);
                for (const auto& subject : subjects) {
                    CheckFramedSphere(subject.center, subject.radius, aspect, std::tan(fov / 2), shift);
                }
            }
        }
    }
} // namespace

int main() {
    CheckDodgeFootprint();
    BossRoster roster;
    assert(roster.Next() == BossKind::Slime);
    assert(roster.DefeatedCount() == 0);
    // 序盤2戦は従来通り。中庭以降は本人の装備・撃破順に依存しない固定HPを持つ。
    assert(BossDefaultMaxHp[static_cast<size_t>(BossKind::Slime)] == 250);
    assert(BossDefaultMaxHp[static_cast<size_t>(BossKind::Fly)] == 250);
    assert(BossDefaultMaxHp[static_cast<size_t>(BossKind::Boar)] == 400);
    assert(BossDefaultMaxHp[static_cast<size_t>(BossKind::Mushroom)] == 650);
    assert(BossDefaultMaxHp[static_cast<size_t>(BossKind::Ghost)] == 850);
    for (int index = 0; index < BossTypeCount; ++index) {
        const auto kind = static_cast<BossKind>(index);
        const auto model = BossModelBounds(kind);
        for (const float fov : {DirectX::XM_PIDIV4, DirectX::XMConvertToRadians(52.0f)}) {
            CheckBossFraming(model.radius, fov);
        }
        assert(roster.Next() == kind);
        roster.RecordDefeat(kind);
        assert(roster.DefeatedCount() == index + 1);
        assert(BossHeight(kind) >= BossRadius(kind));
        assert(BossName(kind)[0] != u8'\0');
    }
    assert(roster.Next() == BossKind::Slime);
    roster.RecordDefeat(BossKind::Slime);
    assert(roster.DefeatedCount() == BossTypeCount);
    assert(roster.Next() == BossKind::Fly);
    BossRoster retry;
    retry.SelectNext(BossKind::Ghost);
    assert(retry.DefeatedCount() == 0); // Selecting or cancelling an encounter awards no defeat.
    retry.RecordDefeat(BossKind::Ghost);
    assert(retry.Next() == BossKind::Slime);
    assert(retry.DefeatedCount() == 1);

    BossBattleProgress progress;
    assert(progress.RemainingKills(0) == 30);
    assert(!progress.ShouldStart(29));
    assert(progress.ShouldStart(30));
    assert(progress.ShouldStart(34)); // Several enemies may fall to one explosion.
    progress.Begin();
    assert(progress.IsActive());
    assert(!progress.ShouldStart(100)); // Never spawn a second boss during the duel.
    progress.Finish(35); // Includes the defeated boss, which must not count toward the next encounter.
    assert(!progress.IsActive());
    assert(progress.RemainingKills(35) == 30);
    assert(!progress.ShouldStart(64));
    assert(progress.ShouldStart(65));

    progress.m_killsPerBoss = 3;
    assert(progress.RemainingKills(36) == 2);
    assert(progress.ShouldStart(38));
    progress.Begin();
    progress.Finish(38); // Cancel on player death; restart counting after recovery.
    assert(!progress.ShouldStart(38));
    assert(progress.ShouldStart(41));

    // 中心が原点以外にある戦場で、移動を制限しても高さを保てるかを試す。
    const Vector3 center(120, -5, -500);
    const Vector3 inside(140, 25, -480);
    assert(BossArena::ClampPosition(inside, center, 220, 10) == inside);
    const auto boundary = BossArena::ClampPosition(Vector3(1120, 70, -500), center, 220, 10);
    assert(std::abs(boundary.x - 330) < 0.001f);
    assert(boundary.y == 70); // Jump height is preserved.
    assert(boundary.z == -500);
    const auto bossBoundary = BossArena::ClampPosition(Vector3(1120, 30, -500), center, 220, 35);
    assert(std::abs(bossBoundary.x - 305) < 0.001f);
    for (int index = 0; index < BossTypeCount; ++index) {
        const auto kind = static_cast<BossKind>(index);
        const auto boundary =
            BossArena::ClampPosition(Vector3(1120, BossHeight(kind), -500), center, 140, BossRadius(kind));
        assert(std::abs(boundary.x - (center.x + 140 - BossRadius(kind))) < 0.001f);
        assert(boundary.y == BossHeight(kind));
    }

    // Huge steps, diagonal travel, and every wall direction must remain inside the same fixed circle.
    for (int degrees = 0; degrees < 360; ++degrees) {
        const float angle = DirectX::XMConvertToRadians(static_cast<float>(degrees));
        const Vector3 outside = center + Vector3(std::sin(angle) * 10000, 27, std::cos(angle) * 10000);
        const auto result = BossArena::ClampPosition(outside, center, 220, 10);
        Vector3 offset = result - center;
        offset.y = 0;
        assert(std::abs(offset.Length() - 210) < 0.002f);
        assert(result.y == outside.y);
        const auto repeated = BossArena::ClampPosition(result, center, 220, 10);
        assert((result - repeated).Length() < 0.001f);
    }
    const auto oversized = BossArena::ClampPosition(inside, center, 5, 10);
    assert(oversized.x == center.x && oversized.z == center.z && oversized.y == inside.y);
    std::cout << "Boss encounter progression, arena boundary and five boss framing tests passed.\n";
}
