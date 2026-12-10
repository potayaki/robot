/// @file RobotDebrisTests.cpp
/// @brief ロボットの撃破姿勢を残骸に引き継ぎ、部品の形・落下・着地後の静止を検証する。

#include "../DX22_01_plane/RobotDebris.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

float MatrixDifference(const std::vector<aiMatrix4x4>& a, const std::vector<aiMatrix4x4>& b) {
    assert(a.size() == b.size());
    float difference = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) {
        for (unsigned row = 0; row < 4; ++row) {
            for (unsigned column = 0; column < 4; ++column) {
                difference += std::abs(a[i][row][column] - b[i][row][column]);
            }
        }
    }
    return difference;
}

struct GeometryStats {
    /// 姿勢比較のために集計する全頂点のX座標の合計。
    double x = 0;
    /// 姿勢比較のために集計する全頂点のY座標の合計。
    double y = 0;
    /// 姿勢比較のために集計する全頂点のZ座標の合計。
    double z = 0;
    /// 剛体形状が伸びていないかを比較するための面積の合計。
    double area = 0;
    /// 描画に使用する頂点の配列。
    size_t vertices = 0;

    void AddTriangle(const aiVector3D& a, const aiVector3D& b, const aiVector3D& c) {
        for (const auto& point : {a, b, c}) {
            x += point.x;
            y += point.y;
            z += point.z;
            ++vertices;
        }
        area += ((b - a) ^ (c - a)).Length() * 0.5;
    }
};

int main() {
    RobotAnimationRig rig;
    std::string error;
    assert(rig.Load("DX22_01_plane/assets/model/Player", error));
    // 歩行途中に上半身を右上へ向けた状態で死亡させ、待機姿勢へ戻らないことを調べる。
    rig.Update(RobotMotion::Left, 0.37f, 1.0f, 0.8f, 0.3f);
    const aiMatrix4x4 world(aiVector3D(0.025f, 0.025f, 0.025f), aiQuaternion(aiVector3D(0, 1, 0), 1.2f),
                            aiVector3D(120, 30, -400));
    constexpr float groundY = -5.0f;
    RobotDebris debris;
    debris.Start(rig, world, groundY);
    assert(debris.IsActive());
    assert(debris.GetMatrices().size() >= 12 && debris.GetMatrices().size() <= 128);

    GeometryStats before, after;
    for (const auto& part : rig.GetParts()) {
        for (size_t i = 0; i < part.vertices.size(); i += 3) {
            aiVector3D points[3];
            for (size_t corner = 0; corner < 3; ++corner) {
                const auto& vertex = part.vertices[i + corner];
                points[corner] = world * rig.GetMatrices()[vertex.node] * vertex.position;
            }
            before.AddTriangle(points[0], points[1], points[2]);
        }
    }
    const auto& vertices = debris.GetVertices();
    for (size_t i = 0; i < vertices.size(); i += 3) {
        const auto& a = vertices[i];
        const auto& b = vertices[i + 1];
        const auto& c = vertices[i + 2];
        assert(a.node == b.node && b.node == c.node); // 関節をまたぐ面も、別々の破片へ引き裂かない。
        const auto& matrix = debris.GetMatrices()[a.node];
        after.AddTriangle(matrix * a.position, matrix * b.position, matrix * c.position);
        assert(std::abs(a.normal.Length() - 1.0f) < 0.001f);
    }
    assert(before.vertices == after.vertices && after.vertices == 25996 * 3);
    assert(std::abs(before.x - after.x) < 0.2);
    assert(std::abs(before.y - after.y) < 0.2);
    assert(std::abs(before.z - after.z) < 0.2);
    assert(std::abs(before.area - after.area) < 0.1); // 分解した瞬間に形状・面積が変わらない。

    const auto initial = debris.GetMatrices();
    debris.Update(0.25f);
    assert(MatrixDifference(initial, debris.GetMatrices()) > 10.0f);
    const auto moved = debris.GetMatrices();
    assert(MatrixDifference(moved, debris.GetRecordedMatrices()) == 0); // 記録前は現在の姿勢。
    debris.Update(0);
    debris.Start(rig, world, groundY);
    assert(MatrixDifference(moved, debris.GetMatrices()) == 0); // 停止中やHP0の再通知では再発生しない。

    // 破片が回転しても、三角形の辺の長さを保つ（骨間がゴムのように伸びない）。
    for (size_t i = 0; i < vertices.size(); i += 3) {
        const auto& matrix = moved[vertices[i].node];
        const auto a = matrix * vertices[i].position;
        const auto b = matrix * vertices[i + 1].position;
        assert(std::abs((a - b).Length() - (vertices[i].position - vertices[i + 1].position).Length()) <
               0.001f);
    }

    // ちょうど分解0.30秒で停止した実際のメッシュを、記録用の行列・範囲の基準にする。
    debris.Update(0.05f);
    const auto recorded = debris.GetMatrices();
    aiVector3D expectedMin = recorded[vertices.front().node] * vertices.front().position;
    aiVector3D expectedMax = expectedMin;
    for (const auto& vertex : vertices) {
        const auto point = recorded[vertex.node] * vertex.position;
        for (unsigned axis = 0; axis < 3; ++axis) {
            expectedMin[axis] = (std::min)(point[axis], expectedMin[axis]);
            expectedMax[axis] = (std::max)(point[axis], expectedMax[axis]);
        }
    }
    auto checkRecording = [&](const RobotDebris& subject) {
        assert(MatrixDifference(recorded, subject.GetRecordedMatrices()) == 0);
        aiVector3D minimum, maximum;
        assert(subject.GetRecordedBounds(minimum, maximum));
        assert(minimum == expectedMin && maximum == expectedMax);
    };
    checkRecording(debris);

    // 即時遷移では、分解開始直後や演出の途中からでも同じ瞬間の破片を展示する。
    for (const float elapsed : {0.0f, 0.18f, 2.0f}) {
        RobotDebris direct;
        direct.Start(rig, world, groundY);
        direct.Update(elapsed);
        direct.FinishRecording();
        checkRecording(direct);
    }

    RobotDebris slow, fast;
    slow.Start(rig, world, groundY);
    fast.Start(rig, world, groundY);
    auto advance = [](RobotDebris& subject, int fps, int seconds) {
        for (int i = 0; i < fps * seconds; ++i) {
            subject.Update(1.0f / fps);
        }
    };
    // 24fpsでは1フレームが0.30秒をまたぐ。結果の描画は両FPSとも同じ瞬間を使う。
    advance(slow, 24, 2);
    advance(fast, 120, 2);
    checkRecording(slow);
    checkRecording(fast);
    assert(MatrixDifference(recorded, slow.GetMatrices()) > 10.0f);
    assert(MatrixDifference(slow.GetMatrices(), fast.GetMatrices()) < 0.01f);
    advance(slow, 24, 6);
    advance(fast, 120, 6);
    checkRecording(slow);
    assert(MatrixDifference(slow.GetMatrices(), fast.GetMatrices()) < 0.01f);
    for (const auto& vertex : slow.GetVertices()) {
        const auto point = slow.GetMatrices()[vertex.node] * vertex.position;
        assert(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z));
        assert(point.y >= groundY - 0.001f); // すべての破片が床より上にある。
    }
    const auto settled = slow.GetMatrices();
    slow.Update(1.0f);
    assert(MatrixDifference(settled, slow.GetMatrices()) == 0); // 着地した残骸は落ち着いて停止する。

    // 空中で記録した実FBXの全部品を、同じ縮尺とXZ配置のまま丸い天板に載せる。
    constexpr float topY = -1.14f, plinthRadius = 8.8f;
    const auto center = (expectedMin + expectedMax) * 0.5f;
    float originalRadius = 0.0f;
    std::vector<float> originalBottom(recorded.size(), (std::numeric_limits<float>::max)());
    for (const auto& vertex : vertices) {
        const auto point = recorded[vertex.node] * vertex.position;
        originalBottom[vertex.node] = (std::min)(originalBottom[vertex.node], point.y);
        originalRadius = (std::max)(originalRadius, std::hypot(point.x - center.x, point.z - center.z));
    }
    assert(!slow.PlaceOnPlinth(topY, 0.0f));
    checkRecording(slow);
    assert(slow.PlaceOnPlinth(topY, plinthRadius));
    const float displayScale = plinthRadius / originalRadius;
    std::vector<float> displayedBottom(recorded.size(), (std::numeric_limits<float>::max)());
    for (const auto& vertex : vertices) {
        const auto original = recorded[vertex.node] * vertex.position;
        const auto displayed = slow.GetRecordedMatrices()[vertex.node] * vertex.position;
        const aiVector3D expected((original.x - center.x) * displayScale,
                                  topY + (original.y - originalBottom[vertex.node]) * displayScale,
                                  (original.z - center.z) * displayScale);
        assert((displayed - expected).Length() < 0.001f);
        assert(std::hypot(displayed.x, displayed.z) <= plinthRadius + 0.001f);
        displayedBottom[vertex.node] = (std::min)(displayedBottom[vertex.node], displayed.y);
    }
    for (float bottom : displayedBottom) {
        assert(std::abs(bottom - topY) < 0.001f);
    }
    aiVector3D displayMin, displayMax;
    assert(slow.GetRecordedBounds(displayMin, displayMax));
    assert(std::abs(displayMin.y - topY) < 0.001f && displayMax.y > topY);
    assert(MatrixDifference(settled, slow.GetMatrices()) == 0); // ステージの破片と影の姿勢を保つ。

    // 平地で求めた着地点を流用していないか、傾きのある地面でも部品を落として確かめる。
    const auto slope = [](float x, float z) { return -5 + (x - 120) * 0.14f + (z + 400) * 0.08f; };
    RobotDebris hillside;
    hillside.Start(rig, world, groundY);
    hillside.Update(8, slope);
    std::vector<float> clearance(hillside.GetMatrices().size(), 1000.0f);
    for (const auto& vertex : hillside.GetVertices()) {
        const auto point = hillside.GetMatrices()[vertex.node] * vertex.position;
        clearance[vertex.node] = (std::min)(clearance[vertex.node], point.y - slope(point.x, point.z));
    }
    for (float gap : clearance) {
        assert(std::abs(gap) < 0.001f); // 各破片の最下点が、その地点の斜面に接する。
    }

    debris.Reset();
    assert(!debris.IsActive() && debris.GetVertices().empty() && debris.GetMatrices().empty());
    assert(debris.GetRecordedMatrices().empty());
    aiVector3D minimum, maximum;
    assert(!debris.GetRecordedBounds(minimum, maximum));
    assert(!debris.PlaceOnPlinth(topY, plinthRadius));
    debris.Start(rig, world, groundY);
    assert(MatrixDifference(initial, debris.GetMatrices()) == 0); // Debugで復帰した後の再テスト。
    std::cout << "Robot debris: " << initial.size() << " fragments, " << after.vertices / 3
              << " triangles; pose, rigid faces, one-shot, pause, ground, recorded pose and bounds, FPS and "
                 "reset checks passed.\n";
}
