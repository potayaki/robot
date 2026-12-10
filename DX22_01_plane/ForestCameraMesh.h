/// @brief 描画する森の三角形を、カメラからの有限な視線で調べる。

#pragma once
#include <SimpleMath.h>
#include <vector>

class ForestCameraMesh {
    using Vector3 = DirectX::SimpleMath::Vector3;
    using Ray = DirectX::SimpleMath::Ray;

    struct Triangle {
        Vector3 a, b, c;
    };

    struct Node {
        DirectX::BoundingBox box{};

        // first と count は葉が持つ三角形の範囲。分岐では count を 0 とし、right に右の子の位置を記録する。
        unsigned first{}, count{}, right{};
    };

    std::vector<Triangle> m_triangles;
    std::vector<Node> m_nodes;
    unsigned BuildNode(unsigned first, unsigned count);
    bool Trace(unsigned index, const Ray& ray, float length, unsigned* crossings) const;
    bool Touches(unsigned index, const DirectX::BoundingSphere& sphere) const;

public:
    /// 頂点・視線・球はすべて同じ座標系。裏側からの遮蔽も調べる。
    void Build(const std::vector<Vector3>& positions, const std::vector<unsigned>& indices);
    DirectX::BoundingBox Bounds() const;
    bool BlocksSegment(const Vector3& from, const Vector3& to) const;
    bool ObstructsEye(const Vector3& center, float radius) const;
};
