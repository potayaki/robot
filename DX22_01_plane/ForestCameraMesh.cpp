#include "ForestCameraMesh.h"
#include <algorithm>
#include <limits>

using namespace DirectX;
using namespace DirectX::SimpleMath;

void ForestCameraMesh::Build(const std::vector<Vector3>& positions, const std::vector<unsigned>& indices) {
    m_nodes.clear();
    m_triangles.clear();
    m_triangles.reserve(indices.size() / 3);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const Triangle triangle{positions[indices[i]], positions[indices[i + 1]], positions[indices[i + 2]]};
        if ((triangle.b - triangle.a).Cross(triangle.c - triangle.a).LengthSquared() > 1.0e-20f) {
            m_triangles.push_back(triangle);
        }
    }
    if (!m_triangles.empty()) {
        BuildNode(0, static_cast<unsigned>(m_triangles.size()));
    }
}

unsigned ForestCameraMesh::BuildNode(unsigned first, unsigned count) {
    auto low = m_triangles[first].a, high = low;
    const auto begin = m_triangles.begin() + first, end = begin + count;
    for (auto triangle = begin; triangle != end; ++triangle) {
        low = Vector3::Min(low, Vector3::Min(triangle->a, Vector3::Min(triangle->b, triangle->c)));
        high = Vector3::Max(high, Vector3::Max(triangle->a, Vector3::Max(triangle->b, triangle->c)));
    }
    const auto index = static_cast<unsigned>(m_nodes.size());
    m_nodes.push_back({{(low + high) * 0.5f, (high - low) * 0.5f}, first, count});

    // 三角形が多い箱は二つに分ける。視線が通らない箱に入った三角形はまとめて検査を省ける。
    if (count > 8) {
        const Vector3 span = high - low;
        const auto axis = span.x > span.y && span.x > span.z ? Vector3::UnitX
                          : span.y > span.z                  ? Vector3::UnitY
                                                             : Vector3::UnitZ;
        const unsigned half = count / 2;
        std::nth_element(begin, begin + half, end, [&](const Triangle& lhs, const Triangle& rhs) {
            return (lhs.a + lhs.b + lhs.c).Dot(axis) < (rhs.a + rhs.b + rhs.c).Dot(axis);
        });
        BuildNode(first, half); // The first child follows its parent immediately.
        const unsigned right = BuildNode(first + half, count - half);
        m_nodes[index].right = right;
        m_nodes[index].count = 0;
    }
    return index;
}

BoundingBox ForestCameraMesh::Bounds() const {
    return m_nodes.empty() ? BoundingBox{{0, 0, 0}, {0, 0, 0}} : m_nodes.front().box;
}

bool ForestCameraMesh::Trace(unsigned index, const Ray& ray, float length, unsigned* crossings) const {
    const auto& node = m_nodes[index];
    float distance;
    if (!ray.Intersects(node.box, distance) || distance > length) {
        return false;
    }
    if (node.count == 0) {
        if (Trace(index + 1, ray, length, crossings) && !crossings) {
            return true;
        }
        return Trace(node.right, ray, length, crossings);
    }
    for (unsigned i = node.first; i < node.first + node.count; ++i) {
        const auto& triangle = m_triangles[i];
        if (ray.Intersects(triangle.a, triangle.b, triangle.c, distance) && distance <= length) {
            if (!crossings) {
                return true;
            }
            ++*crossings;
        }
    }
    return false;
}

bool ForestCameraMesh::BlocksSegment(const Vector3& from, const Vector3& to) const {
    const Vector3 delta = to - from;
    const float length = delta.Length();
    return !m_nodes.empty() && length > 1.0e-6f && Trace(0, Ray(from, delta / length), length, nullptr);
}

bool ForestCameraMesh::Touches(unsigned index, const BoundingSphere& sphere) const {
    const auto& node = m_nodes[index];
    if (!node.box.Intersects(sphere)) {
        return false;
    }
    if (node.count == 0) {
        return Touches(index + 1, sphere) || Touches(node.right, sphere);
    }
    for (unsigned i = node.first; i < node.first + node.count; ++i) {
        const auto& triangle = m_triangles[i];
        if (sphere.Intersects(triangle.a, triangle.b, triangle.c)) {
            return true;
        }
    }
    return false;
}

bool ForestCameraMesh::ObstructsEye(const Vector3& center, float radius) const {
    if (m_nodes.empty()) {
        return false;
    }
    const BoundingSphere eye{center, radius};
    if (Touches(0, eye)) {
        return true;
    }
    if (m_nodes.front().box.Contains(center) == DISJOINT) {
        return false;
    }

    // Odd crossings in both directions distinguish a closed interior from an open face or arch.
    // 閉じたモデルの内側では、外へ向かう線が表面を横切る回数が奇数になる。
    Vector3 direction(0.719f, 0.413f, 0.559f);
    direction.Normalize();
    for (const auto& side : {direction, -direction}) {
        unsigned crossings = 0;
        Trace(0, Ray(center, side), (std::numeric_limits<float>::max)(), &crossings);
        if ((crossings & 1u) == 0) {
            return false;
        }
    }
    return true;
}
