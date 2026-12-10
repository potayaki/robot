/// @brief ボスの攻撃時計と、直線突進の加速・接触・境界を検証。
#include "../DX22_01_plane/BossAttackRules.h"
#include "../DX22_01_plane/BossRangedAim.h"
#include "../DX22_01_plane/BossBattleRules.h"
#include "../DX22_01_plane/BossRushPath.h"
#include "../DX22_01_plane/ForestCraterField.h"
#include "../DX22_01_plane/Collision.h"
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>

using DirectX::SimpleMath::Vector3;

struct Timeline {
    BossAttackPhase phase;
    float remaining;
    int attacks;
    std::array<float, 4> durations;
};

// 各ボスの攻撃を一定刻みで進め、段階が切り替わる実時間を記録する。
Timeline Simulate(BossKind kind, float frameSeconds) {
    BossAttackCycle cycle;
    cycle.Reset(kind);
    Timeline result{};
    float elapsed = 0;
    constexpr float total = 27.123f;
    while (elapsed < total) {
        float pending = (std::min)(frameSeconds, total - elapsed);
        elapsed += pending;
        while (pending > 0.000001f) {
            const auto phase = cycle.Phase();
            const float step = cycle.Consume(pending);
            pending -= step;
            result.durations[static_cast<int>(phase)] += step;
            if (cycle.Advance() && cycle.Phase() == BossAttackPhase::Charge) {
                ++result.attacks;
            }
        }
    }
    result.phase = cycle.Phase();
    result.remaining = cycle.Remaining();
    return result;
}

void CheckRush(BossKind kind) {
    const auto ground = [](float, float z) { return 0.5f * (90.0f - std::abs(z - 90.0f)); };
    const Vector3 start(15, BossHeight(kind), 0);
    const Vector3 end(-120, ground(-120, 180) + BossRadius(kind), 180);
    Vector3 heading(end.x - start.x, 0.0f, end.z - start.z);
    heading.Normalize();
    const Vector3 side(heading.z, 0.0f, -heading.x);
    BossRushPath path;
    path.Build(kind, start, end, ground);
    assert(Vector3::Distance(path.Position(0), start) < 0.001f);
    assert(Vector3::Distance(path.Position(1), end) < 0.001f);
    // 地面の起伏やフライの降下に沿っても、水平方向は最初に狙った一直線を向く。
    for (int i = 0; i <= BossRushPath::Segments; ++i) {
        const float distance = static_cast<float>(i) / BossRushPath::Segments;
        assert(std::abs((path.Position(distance) - start).Dot(side)) < 0.001f);
        const Vector3 tangent = path.Tangent(distance);
        assert(std::abs(tangent.Dot(side)) < 0.001f);
        assert(tangent.Dot(heading) > 0);
    }

    // 等しい時間ごとに、実際に掃引した折れ線の長さを測る。地形・降下も含めて加速する。
    Vector3 last = start;
    float total = 0;
    std::array<float, 4> quarters{};
    for (int i = 0; i < 4; ++i) {
        const float from = BossRushPath::Travel(i / 4.0f);
        const float to = BossRushPath::Travel((i + 1) / 4.0f);
        float distance = 0;
        path.AnySegment(from, to, [&](const Vector3& a, const Vector3& b) {
            assert(Vector3::Distance(a, last) < 0.001f);
            const float clearance = b.y - ground(b.x, b.z);
            assert(clearance >= BossRadius(kind) - 0.01f);
            if (kind != BossKind::Fly) {
                assert(std::abs(clearance - BossHeight(kind)) < 0.01f);
            }
            distance += Vector3::Distance(a, b);
            last = b;
            return false;
        });
        assert(Vector3::Distance(last, path.Position(to)) < 0.001f);
        quarters[i] = distance;
        total += distance;
    }
    assert(quarters[0] > 0 && quarters[0] < quarters[1] && quarters[1] < quarters[2] &&
           quarters[2] < quarters[3]);
    // 速度の伸びは中盤が最も大きく、発進時と最高速付近ではなだらかになる。
    const float middleGain = quarters[2] - quarters[1];
    assert(middleGain > quarters[1] - quarters[0] && middleGain > quarters[3] - quarters[2]);
    assert(std::abs((quarters[0] + quarters[1]) / total - 0.3f) < 0.001f);
    assert(std::abs(total - path.Length()) < 0.01f);
    assert(Vector3::Distance(last, end) < 0.001f);

    // 更新間隔が長くても、予告線上の標的に命中し、幅の外へ横に避けた標的には当たらない。
    constexpr float targetRadius = 3.0f;
    const auto hits = [kind](Vector3 center) {
        return [kind, center](const Vector3& a, const Vector3& b) {
            float hit = 0;
            return Collision::SegmentSphereHitFraction({a, b}, {center, targetRadius}, BossRadius(kind), hit);
        };
    };
    const Vector3 middle = path.Position(0.5f);
    const auto onLane = hits(middle);
    const auto outsideLane = hits(middle + side * (BossRadius(kind) + targetRadius + 1.0f));
    for (int fps : {1, 30, 144}) {
        BossAttackCycle cycle;
        cycle.Reset(kind);
        while (cycle.Phase() != BossAttackPhase::Charge) {
            cycle.Consume(cycle.Remaining());
            cycle.Advance();
        }
        bool hit = false;
        while (cycle.Remaining() > 0) {
            const float from = BossRushPath::Travel(cycle.Progress());
            cycle.Consume(1.0f / fps);
            const float to = BossRushPath::Travel(cycle.Progress());
            hit |= path.AnySegment(from, to, onLane);
            assert(!path.AnySegment(from, to, outsideLane));
        }
        assert(hit);
        assert(Vector3::Distance(path.Position(BossRushPath::Travel(cycle.Progress())), end) < 0.001f);
    }
}

void CheckRushAtBoundary() {
    constexpr float radius = 140.0f;
    const auto ground = [](float, float) { return 0.0f; };
    const auto constrain = [&](Vector3 p) {
        return BossArena::ClampPosition(p, Vector3::Zero, radius, BossRadius(BossKind::Boar));
    };
    BossRushPath path;
    const Vector3 start(85, 40, -50), end(85, 40, 50);
    path.Build(BossKind::Boar, start, end, ground);
    for (int i = 0; i <= 100; ++i) {
        const auto point = path.Position(i / 100.0f);
        assert(Vector3::Distance(constrain(point), point) < 0.001f);
        assert(std::abs(point.x - start.x) < 0.001f);
    }
    assert(Vector3::Distance(path.Position(1), end) < 0.001f);
    // 壁へ向いた2発目の突進などで開始点と終点が重なる場合も有限の位置を返す。
    path.Build(BossKind::Boar, end, end, ground);
    assert(path.Length() < 0.001f);
    assert(Vector3::Distance(path.Position(0.5f), end) < 0.001f);
}

void CheckGroundRushAfterImpact() {
    const Vector3 start(-400, 0, -500), end(-200, 0, -500);
    ForestCraterField craters;
    const auto ground = [&](float x, float z) {
        return ForestLayout::GroundHeight(x, z) + craters.SampleAt(x, z).offset;
    };
    BossRushPath path;
    path.Build(BossKind::Slime, start, end, ground);
    const auto before = path.Position(BossRushPath::Travel(0.65f));
    assert(craters.Carve({before.x, ground(before.x, before.z), before.z}, 65));
    path.ReprojectGround(BossHeight(BossKind::Slime), ground);
    const auto after = path.Position(BossRushPath::Travel(0.65f));
    assert(before.x == after.x && before.z == after.z && after.y < before.y - 16);
    assert(std::abs(after.y - ground(after.x, after.z) - BossHeight(BossKind::Slime)) < 0.5f);
    assert(path.AnySegment(0, 1, [&](const Vector3& a, const Vector3& b) {
        float hit = 0;
        return Collision::SegmentSphereHitFraction({a, b}, {after, 0.05f}, 0, hit);
    }));
}

// 足元と移動先の両方を狙う胞子と霊弾について、予告時に決まる位置や方向を調べる。
void CheckRangedAim() {
    const Vector3 start(0, 55, 0), player(0, 10, 180);
    const Vector3 velocity(60, 0, 0);
    for (int fps : {30, 60, 144}) {
        BossRangedAim::PlayerMotion motion;
        const float dt = 1.0f / fps;
        motion.Observe(player, dt);
        assert(motion.Velocity() == Vector3::Zero);
        for (int i = 1; i <= fps * 2; ++i) {
            // 上下に跳びながら歩いても水平の実移動だけを先読みする。
            motion.Observe(player + (velocity + Vector3(0, 5, 0)) * (i * dt), dt);
        }
        assert(Vector3::Distance(motion.Velocity(), velocity) < 0.01f);
        motion.Observe(player + Vector3(400, 0, 0), dt);
        assert(motion.Velocity() == Vector3::Zero);
        motion.Observe(player, 0);
        motion.Observe(player, dt);
        assert(motion.Velocity() == Vector3::Zero);
    }
    BossAttackCycle cycle;
    cycle.Reset(BossKind::Mushroom);
    const float warning = cycle.Duration(BossAttackPhase::Windup);
    for (float sign : {-1.f, 1.f}) {
        const auto spores = BossRangedAim::SporeCenters(player, velocity, Vector3::UnitZ, warning, sign);
        assert(spores[0] == player);
        const auto covered = [&](Vector3 point) {
            return std::ranges::any_of(
                spores, [&](Vector3 spore) { return Vector3::Distance(spore, point) <= 55 + 10; });
        };
        // 同じ方向に歩くと発動時に胞子の中。円を見て逆へ移動すれば無強化でも抜けられる。
        assert(covered(player + velocity * warning));
        assert(!covered(player - velocity * warning));
    }
    cycle.Reset(BossKind::Ghost);
    const float firstWarning = cycle.Duration(BossAttackPhase::Windup);
    const Vector3 aim = BossRangedAim::SpiritTarget(start, player, velocity, firstWarning);
    const float flight = Vector3::Distance(start, aim) / BossRangedAim::SpiritSpeed;
    assert(Vector3::Distance(aim, player + velocity * (firstWarning + flight)) < 17.0f);
    assert(Vector3::Distance(aim, player - velocity * (firstWarning + flight)) > 17.0f);
    assert(BossRangedAim::SpiritTarget(start, player, Vector3::Zero, firstWarning) == player);
    const Vector3 distant = player * 100;
    assert(Vector3::Distance(distant, BossRangedAim::SpiritTarget(start, distant, velocity, firstWarning)) <
           206);
}

// ゴーストの二射目がいつ始まり、何回目の射撃で回復段階へ入るかを追う。
void CheckGhostVolley() {
    BossAttackCycle cycle;
    cycle.Reset(BossKind::Ghost);
    auto advance = [&](bool belowHalf) {
        cycle.Consume(cycle.Remaining());
        assert(cycle.Advance(belowHalf));
        return cycle.Phase();
    };
    using P = BossAttackPhase;
    // 予告の途中でHPが半分になっても、予告済みの単発を2連射に変えない。
    assert(advance(false) == P::Windup && cycle.AttacksPerCycle() == 1);
    assert(advance(true) == P::Charge);
    assert(advance(true) == P::Recover);
    const float counter = cycle.Duration();
    assert(advance(true) == P::Approach);
    assert(advance(true) == P::Windup && cycle.AttacksPerCycle() == 2);
    assert(advance(true) == P::Charge && cycle.ChargeCount() == 1);
    assert(advance(true) == P::Windup && cycle.Remaining() >= 0.9f);
    cycle.Consume(cycle.Remaining() - 0.01f);
    assert(!cycle.Advance(true));
    assert(advance(true) == P::Charge && cycle.ChargeCount() == 2);
    assert(advance(true) == P::Recover && cycle.Remaining() == counter);
    assert(advance(true) == P::Approach);
}

// 壁際に予告円が重なる配置でも、プレイヤーが円を抜けられる方向が残るか調べる。
void CheckSporeExitAtWalls() {
    using namespace DirectX;
    const auto clamp = [](Vector3 p, float radius) {
        // 円形バリアの北西部分に部屋の角が重なる配置。
        p.x = (std::max)(p.x, radius);
        p.z = (std::max)(p.z, radius);
        return BossArena::ClampPosition(p, Vector3(240, 0, 200), 350, radius);
    };
    for (float x : {10.f, 40.f, 85.f, 400.f}) {
        for (float z : {10.f, 40.f, 85.f, 475.f}) {
            const Vector3 player = clamp(Vector3(x, 0, z), 10);
            for (int heading = 0; heading < 16; ++heading) {
                const float angle = heading * XM_2PI / 16;
                const Vector3 direction(std::sin(angle), 0, std::cos(angle));
                for (float sign : {-1.f, 1.f}) {
                    auto fields = BossRangedAim::SporeCenters(player, direction * 60, direction, 1.5f, sign);
                    for (auto& field : fields) {
                        field = clamp(field, 55);
                    }
                    BossRangedAim::LeaveSporeExit(fields, player, 10, 55, clamp);
                    bool canEscape = false;
                    for (int i = 0; i < 24; ++i) {
                        const float a = i * XM_2PI / 24;
                        const Vector3 exit = clamp(player + Vector3(std::sin(a), 0, std::cos(a)) * 79, 10);
                        canEscape |= std::ranges::none_of(
                            fields, [&](Vector3 field) { return Vector3::Distance(exit, field) <= 65; });
                    }
                    assert(canEscape);
                }
            }
        }
    }
}

int main() {
    CheckRangedAim();
    CheckGhostVolley();
    CheckSporeExitAtWalls();
    for (const auto kind : {BossKind::Slime, BossKind::Fly, BossKind::Boar}) {
        CheckRush(kind);
    }
    CheckRushAtBoundary();
    CheckGroundRushAfterImpact();
    for (int i = 0; i < BossTypeCount; ++i) {
        const auto kind = static_cast<BossKind>(i);
        const auto reference = Simulate(kind, 1.0f / 60);
        for (float seconds : {1.0f / 15, 1.0f / 30, 1.0f / 120, 1.0f / 144, 0.137f, 7.0f}) {
            const auto result = Simulate(kind, seconds);
            assert(result.phase == reference.phase);
            assert(std::abs(result.remaining - reference.remaining) < 0.002f);
            assert(result.attacks == reference.attacks);
            for (size_t phase = 0; phase < result.durations.size(); ++phase) {
                assert(std::abs(result.durations[phase] - reference.durations[phase]) < 0.002f);
            }
        }
        BossAttackCycle cycle;
        cycle.Reset(kind);
        const float remaining = cycle.Remaining();
        assert(cycle.Consume(0) == 0);
        assert(cycle.Consume(-1) == 0);
        assert(cycle.Remaining() == remaining);
        assert(!cycle.Advance());
        cycle.Consume(remaining);
        assert(cycle.Advance());
        assert(cycle.Phase() == BossAttackPhase::Windup);
        cycle.Consume(cycle.Remaining() - 0.01f);
        assert(!cycle.Advance()); // 予告時間を使い切るまで攻撃を始めない。
        const float predictedChargeSeconds = cycle.Duration(BossAttackPhase::Charge);
        cycle.Consume(cycle.Remaining());
        assert(cycle.Advance());
        assert(cycle.Remaining() == predictedChargeSeconds); // 予告した進路と実際の移動に同じ秒数を使う。
    }
    BossAttackCycle boar;
    boar.Reset(BossKind::Boar);
    const BossAttackPhase sequence[] = {BossAttackPhase::Windup,  BossAttackPhase::Charge,
                                        BossAttackPhase::Windup,  BossAttackPhase::Charge,
                                        BossAttackPhase::Recover, BossAttackPhase::Approach};
    constexpr std::array chargeCounts{0, 1, 1, 2, 2, 2};
    for (size_t i = 0; i < chargeCounts.size(); ++i) {
        boar.Consume(boar.Remaining());
        assert(boar.Advance());
        assert(boar.Phase() == sequence[i]);
        assert(boar.ChargeCount() == chargeCounts[i]);
        assert(boar.Progress() == 0);
    }
    boar.Consume(boar.Remaining());
    assert(boar.Advance() && boar.ChargeCount() == 0); // 次の連続突進は1段目の予告に戻る。
    std::cout << "Boss attack timelines, accelerating straight rushes, boundaries and swept hits passed.\n";
}
