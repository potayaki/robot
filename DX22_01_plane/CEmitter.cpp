/// @file CEmitter.cpp
/// @brief 射撃・撃破の光、損傷した機体の放電、ボス突進の軌跡の生成。

#include "CEmitter.h"
#include "BossRushPath.h"
#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
    /// プール内の前回の用途に関係なく、粒子の姿勢・運動・寿命を初期化する。
    /// 発生位置・色・寿命を一か所で粒子に写し、各演出は必要な粒の形や配置を決める。
    void EmitParticle(ParticleManager& particles, ParticleType type, const Vector3& position,
                      const Vector3& velocity, float life, const Vector3& size, const Color& color) {
        CParticle* particle = particles.Spawn();
        particle->SetType(type);
        particle->SetPosition(position);
        particle->SetRotation(Vector3::Zero);
        particle->SetVelocity(velocity);
        particle->SetLife(life);

        particle->SetScale(size);
        particle->SetColor(color);
    }

    Vector3 HorizontalSide(const Vector3& direction) {
        Vector3 side(direction.z, 0, -direction.x);
        if (side.LengthSquared() < 0.0001f) {
            return Vector3::UnitX;
        }
        side.Normalize();
        return side;
    }
} // namespace

void CEmitter::Emit(ParticleManager& particles, const Vector3& position, const Vector3& direction) {
    if (direction.LengthSquared() < 0.0001f) {
        return;
    }
    Vector3 forward = direction;
    forward.Normalize();
    // 左右交互の連射でも同じ銃口が次に光る前に消える。30fpsでも先端と芯が読める長さ。
    constexpr float plumeSeconds = 0.065f;
    std::uniform_real_distribution<float> length(9.0f, 13.0f);
    std::uniform_real_distribution<float> width(3.0f, 4.3f);
    const float plumeLength = length(m_random);
    const float plumeWidth = width(m_random);
    EmitParticle(particles, MuzzlePlume, position, forward, plumeSeconds, Vector3(plumeLength, plumeWidth, 1),
                 Color(1.0f, 0.40f, 0.07f, 1.0f));
}

void CEmitter::EmitElectricalLeak(ParticleManager& particles, const Vector3& position, const Vector3& outward,
                                  float severity) {
    if (severity <= 0.0f || outward.LengthSquared() < 0.0001f) {
        return;
    }
    severity = (std::min)(severity, 1.0f);
    Vector3 normal = outward;
    normal.Normalize();
    const Vector3 side = HorizontalSide(normal);
    const Vector3 up = normal.Cross(side);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const auto sample = [&] { return unit(m_leakRandom); };
    const float angle = DirectX::XM_2PI * sample();
    const Vector3 along = side * std::cos(angle) + up * std::sin(angle);
    const float span = 4.5f + 3.0f * severity + 1.5f * sample();
    const float life = 0.070f + 0.025f * severity;
    const Vector3 root = position + normal * 0.2f;
    const auto arc = [&](const Vector3& start, const Vector3& end, float width) {
        const Vector3 segment = end - start;
        EmitParticle(particles, ElectricalArc, (start + end) * 0.5f, segment, life,
                     Vector3(segment.Length(), width, 1), Color(0.06f, 0.62f, 1.0f, 1));
    };
    // 装甲から一度浮き、折れながら隣の面へ戻る。重傷時には途中から枝放電する。
    const Vector3 a = root + span * (normal * 0.36f + along * 0.20f);
    const Vector3 b = root + span * (normal * 0.22f + along * 0.44f);
    const Vector3 c = root + span * (normal * (0.43f + 0.14f * sample()) + along * 0.63f);
    const Vector3 end = root + span * (normal * 0.08f + along);
    const float width = 0.48f + 0.34f * severity;
    arc(root, a, width);
    arc(a, b, width);
    arc(b, c, width);
    arc(c, end, width);
    if (severity > 0.55f) {
        const Vector3 fork = c + normal.Cross(along) * (span * 0.27f);
        arc(c, fork, width * 0.65f);
        arc(fork, fork + normal * (span * 0.24f), width * 0.45f);
    }
    const float glow = 5.5f + 4.0f * severity;
    EmitParticle(particles, ElectricalFlash, root, Vector3::Zero, life, Vector3(glow, glow, 1),
                 Color(0.32f, 0.78f, 1, 0.9f));

    const int sparkCount = 3 + static_cast<int>(4 * severity);
    for (int i = 0; i < sparkCount; ++i) {
        const float scatter = angle + DirectX::XM_2PI * (i + 0.6f * sample()) / sparkCount;
        const Vector3 lateral = side * std::cos(scatter) + up * std::sin(scatter);
        const Vector3 velocity = normal * (22 + 24 * sample()) + lateral * (12 + 18 * sample()) +
                                 Vector3::UnitY * (16 + 16 * sample());
        const Color color = i % 3 == 0 ? Color(0.22f, 0.74f, 1, 1) : Color(1, 0.50f, 0.08f, 1);
        const float sparkLife = 0.20f + 0.13f * sample();
        const float sparkLength = 1.5f + 1.4f * sample();
        EmitParticle(particles, ElectricalSpark, root, velocity, sparkLife,
                     Vector3(sparkLength, 0.38f + 0.25f * severity, 1), color);
    }
}

// 着地点と地面の法線を受け取り、傾いた地面でも足元に沿う衝撃の輪を作る。
void CEmitter::EmitLandingPulse(ParticleManager& particles, const Vector3& foot, const Vector3& groundNormal,
                                float radius) {
    if (radius <= 0.0f) {
        return;
    }
    // n・(p-foot)=0 から同じ水平距離での高低差を求める。輪と土煙を同じ斜面に乗せる。
    const Vector3 normal = groundNormal.y > 0.001f ? groundNormal / groundNormal.y : Vector3::UnitY;
    const Vector3 center = foot + Vector3::UnitY * 1.1f;
    const float diameter = 2.0f * radius;
    EmitParticle(particles, LandingRing, center, normal, 0.28f, Vector3(diameter, diameter, 1),
                 Color(0.12f, 0.76f, 0.80f, 0.92f));

    constexpr int dustCount = 6;
    for (int i = 0; i < dustCount; ++i) {
        const float angle = DirectX::XM_2PI * (i + 0.18f) / dustCount;
        Vector3 ray(std::cos(angle), 0, std::sin(angle));
        ray.y = -normal.Dot(ray);
        const Vector3 origin = center + ray * (radius * 0.29f) + Vector3::UnitY;
        const Vector3 velocity = ray * (24.0f + (i % 3) * 4.0f) + Vector3::UnitY * 11.0f;
        const float size = 7.0f + (i % 3);
        EmitParticle(particles, RushDust, origin, velocity, 0.30f + (i % 3) * 0.025f,
                     Vector3(size * 1.3f, size, 1), Color(0.74f, 0.66f, 0.52f, 0.76f));
    }
}

void CEmitter::EmitGrassFire(ParticleManager& particles, const Vector3& foot, float strength, unsigned int seed) {
    strength = std::clamp(strength, 0.0f, 1.0f);
    if (strength <= 0.0f) {
        return;
    }
    std::minstd_rand random(seed);
    random.discard(2); // 連続する発生番号でも、最初から十分に異なる寸法を得る。
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const float width = (10.0f + 13.0f * strength) * (0.78f + 0.50f * unit(random));
    const float height = (4.0f + 10.0f * strength) * (0.65f + 0.62f * unit(random));
    const float life = 0.48f + 0.12f * unit(random);
    EmitParticle(particles, GrassFlame, foot, Vector3::Zero, life, Vector3(width, height, 1),
                 Color(0.87f, 0.22f, 0.035f, 0.94f * strength));

    if (unit(random) < 0.32f * strength) {
        const float angle = DirectX::XM_2PI * unit(random);
        const Vector3 velocity(5.0f + 6.0f * std::cos(angle), 26.0f + 8.0f * unit(random), 6.0f * std::sin(angle));
        const Vector3 origin = foot + Vector3::UnitY * (height * 0.45f);
        EmitParticle(particles, MuzzleSpark, origin, velocity, 0.50f, Vector3(1.8f, 2.4f, 1),
                     Color(1, 0.48f, 0.07f, strength));
    }
}

void CEmitter::EmitImpact(ParticleManager& particles, const Vector3& position, const Vector3& incoming) {
    if (incoming.LengthSquared() < 0.0001f) {
        return;
    }
    // 縦に撃つ場合も入射方向の手前側へ散らす。
    Vector3 back = -incoming;
    back.Normalize();
    Vector3 right = (std::abs(back.y) < 0.99f ? Vector3::UnitY : Vector3::UnitX).Cross(back);
    right.Normalize();
    const Vector3 up = back.Cross(right);
    constexpr int chipCount = 5;
    constexpr float ringDiameter = 15.0f;
    EmitParticle(particles, ImpactRing, position, Vector3::Zero, 0.095f,
                 Vector3(ringDiameter, ringDiameter, 1), Color(0.72f, 0.015f, 0.22f, 1.0f));

    // ドロップや武器抽選の乱数を消費せず、同じ場所への連射でも破片の角度と大きさを変える。
    static thread_local std::minstd_rand impactRandom{7301};
    std::uniform_real_distribution<float> sample(0.0f, 1.0f);
    const float phase = DirectX::XM_2PI * sample(impactRandom);
    for (int i = 0; i < chipCount; ++i) {
        const float angle = phase + DirectX::XM_2PI * (i + 0.55f * sample(impactRandom)) / chipCount;
        const Vector3 sideways = std::cos(angle) * right + std::sin(angle) * up;
        const float rebound = 45.0f + 28.0f * sample(impactRandom);
        const float scatter = 88.0f + 55.0f * sample(impactRandom);
        const Vector3 velocity = rebound * back + scatter * sideways + Vector3::UnitY * 22.0f;
        const float life = 0.23f + 0.13f * sample(impactRandom);
        const float length = 2.8f + 2.4f * sample(impactRandom);
        const float width = length * (0.35f + 0.22f * sample(impactRandom));
        const Color chipColor =
            Color::Lerp(Color(0.62f, 0.01f, 0.16f, 1), Color(0.98f, 0.045f, 0.36f, 1), sample(impactRandom));
        EmitParticle(particles, ImpactChip, position, velocity, life, Vector3(length, width, 1), chipColor);
    }
}

void CEmitter::EmitDefeat(ParticleManager& particles, const Collision::Sphere& sphere) {
    constexpr int ringSparkCount = 10;
    const float radius = std::clamp(sphere.radius, 8.0f, 35.0f);
    EmitParticle(particles, MuzzleFlash, sphere.center, Vector3::Zero, 0.16f,
                 Vector3(radius * 3.8f, radius * 1.4f, 1.0f), Color(0.66f, 1.0f, 0.94f, 1.0f));
    for (int i = 0; i < ringSparkCount; ++i) {
        const float angle = DirectX::XM_2PI * i / ringSparkCount;
        const Vector3 outward(std::cos(angle), 0.0f, std::sin(angle));
        const Vector3 origin = sphere.center + outward * (radius * 0.55f);
        const Vector3 velocity = outward * (95.0f + radius) + Vector3::UnitY * (35.0f + 35.0f * (i % 2));
        EmitParticle(particles, MuzzleSpark, origin, velocity, 0.33f, Vector3(radius * 0.9f),
                     Color(0.18f, 0.95f, 1.0f, 1.0f));
    }
}

void CEmitter::EmitRushWake(ParticleManager& particles, BossKind kind, const BossRushPath& path, int sample,
                            int count) {
    // フレームごとの時刻ではなく突進経路上の距離で発生位置を決め、残光を進路に並べる。
    const float distance = static_cast<float>(sample) / count;
    const Vector3 center = path.Position(distance);
    const Vector3 tangent = path.Tangent(distance);
    const Vector3 side = HorizontalSide(tangent);
    const float radius = BossRadius(kind);
    if (kind == BossKind::Fly) {
        // 左右の翼端が直前に通った区間をつなぐ。加速するほど同時に残る線が長くなる。
        const float previous = static_cast<float>(sample - 1) / count;
        const Vector3 start = path.Position(previous);
        const Vector3 previousSide = HorizontalSide(path.Tangent(previous));
        for (float wing : {-1.0f, 1.0f}) {
            const float offset = wing * radius * 0.78f;
            const Vector3 a = start + previousSide * offset;
            const Vector3 b = center + side * offset;
            const Vector3 axis = b - a;
            EmitParticle(particles, BulletRibbon, (a + b) * 0.5f, axis, 0.14f + 0.12f * distance,
                         Vector3(axis.Length(), 1.5f + 1.3f * distance, 1), Color(0.42f, 0.84f, 1, 0.7f));
        }
        return;
    }

    // 同じ軌道では同じ飛沫を出す。ゲームプレイの抽選や描画FPSに依存しない。
    const float scatter = std::fmod(sample * 0.618034f, 1.0f);
    const Vector3 foot = center - Vector3::UnitY * BossHeight(kind);
    if (kind == BossKind::Boar) {
        for (float hoof : {-1.0f, 1.0f}) {
            const Vector3 outward = hoof * side;
            const Vector3 origin = foot + outward * (radius * 0.53f) - tangent * 9.0f + Vector3::UnitY * 6;
            const Vector3 velocity = outward * (17 + 14 * scatter) - tangent * 21 + Vector3::UnitY * 24;
            const float size = 17 + 10 * distance + 6 * scatter;
            EmitParticle(particles, RushDust, origin, velocity, 0.38f + 0.15f * scatter,
                         Vector3(size * 1.22f, size, 1), Color(0.79f, 0.63f, 0.46f, 0.76f));
        }
    } else if (kind == BossKind::Slime) {
        const Vector3 outward = sample % 2 ? side : -side;
        const Vector3 origin = foot + outward * (radius * 0.67f) + Vector3::UnitY * (radius * 0.32f);
        const Vector3 velocity = outward * (26 + 25 * scatter) - tangent * 17 + Vector3::UnitY * 45;
        const float size = 5 + 4 * scatter + 2 * distance;
        EmitParticle(particles, RushDroplet, origin, velocity, 0.34f + 0.08f * scatter,
                     Vector3(size, size * 1.22f, 1), Color(1.0f, 0.32f, 0.12f, 0.95f));
    }
}
