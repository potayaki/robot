/// @file CEmitter.cpp
/// @brief 銃口の噴炎、着弾・撃破の光、ボスの飛沫・土煙・翼端の残光の生成。

#include "CEmitter.h"
#include "BossRushPath.h"
#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
    /// プール内の前回の用途に関係なく、粒子の姿勢・運動・寿命を初期化する。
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

    Vector3 RushSide(const Vector3& direction) {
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
    const float distance = static_cast<float>(sample) / count;
    const Vector3 center = path.Position(distance);
    const Vector3 tangent = path.Tangent(distance);
    const Vector3 side = RushSide(tangent);
    const float radius = BossRadius(kind);
    if (kind == BossKind::Fly) {
        // 左右の翼端が直前に通った区間をつなぐ。加速するほど同時に残る線が長くなる。
        const float previous = static_cast<float>(sample - 1) / count;
        const Vector3 start = path.Position(previous);
        const Vector3 previousSide = RushSide(path.Tangent(previous));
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
