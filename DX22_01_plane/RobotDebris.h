/// @file RobotDebris.h
/// @brief 現在のロボット姿勢から作る破片と、落下・回転・着地。

#pragma once
#include "RobotAnimationRig.h"
#include <functional>

// 死亡時の表示専用。現在の姿勢を部品へ焼き付け、骨格から独立して飛ばす。
// GPUに依存しないため、分解前後の形状・接地・FPS差を実際のFBXで検証できる。
class RobotDebris {
    struct Fragment {
        /// モデルまたはオブジェクトの位置。
        aiVector3D position;

        /// 位置を変化させる速度ベクトル（ワールド単位/秒）。
        aiVector3D velocity;

        /// モデルまたは部品の回転姿勢。
        aiQuaternion rotation;

        /// 破片が回転する軸の単位ベクトル。
        aiVector3D spinAxis;

        /// 破片の角速度（ラジアン/秒）。
        float spinSpeed = 0.0f;

        /// 地面との接触判定に使う破片の半径。
        float radius = 0.0f;

        /// 接地判定用の重複しない頂点（破片の中心を原点とする）。
        std::vector<aiVector3D> contactPoints;

        /// 破片が地面で静止したか。
        bool resting = false;
    };

    /// 描画に使用する頂点の配列。
    std::vector<RobotAnimationRig::Vertex> m_vertices;

    /// 分離した各部品の位置・速度・回転などの物理状態。
    std::vector<Fragment> m_fragments;

    /// 描画に使用する各骨、または各破片の変換行列。
    std::vector<aiMatrix4x4> m_matrices;

    /// 飛散途中に記録する結果用の姿勢。台座への配置後は台座ローカル座標。
    std::vector<aiMatrix4x4> m_recordedMatrices;

    /// 分解を開始してから物理を進めた固定ステップ数。
    size_t m_elapsedSteps = 0;

    /// 足元や破片の着地に使用する地面の高さ。
    float m_groundY = 0.0f;

    /// 破片の固定時間更新へまだ渡していない経過秒数。
    double m_pendingSeconds = 0.0;

    using HeightAt = std::function<float(float, float)>;
    void Step(float seconds, const HeightAt& heightAt);
    void WriteMatrices(std::vector<aiMatrix4x4>& pose) const;

public:
    void Start(const RobotAnimationRig& rig, const aiMatrix4x4& modelToWorld, float groundY);

    /// 経過時間を固定幅に分けて各破片を落下させ、足元の高さと照合して着地させる。
    void Update(float deltaSeconds, const HeightAt& heightAt = {});

    /// 直接結果へ移るときも、通常の死亡演出と同じ固定ステップの姿勢を残す。
    void FinishRecording(const HeightAt& heightAt = {});
    void Reset();

    // 分離した部品が存在する間は、通常の骨格の代わりに破片の行列を使って描く。
    bool IsActive() const {
        return !m_fragments.empty();
    }

    /// 結果用の破片を均等に縮尺変換し、指定半径内で各部品を天板の高さに接地する。
    bool PlaceOnPlinth(float topY, float usableRadius);

    /// 結果に使う姿勢の全頂点を囲む範囲。台座への配置後は台座ローカル座標。
    bool GetRecordedBounds(aiVector3D& minimum, aiVector3D& maximum) const;

    const std::vector<RobotAnimationRig::Vertex>& GetVertices() const {
        return m_vertices;
    }

    const std::vector<aiMatrix4x4>& GetMatrices() const {
        return m_matrices;
    }

    /// 結果に使う姿勢。飛散中の記録や台座への配置がまだなら現在の姿勢を返す。
    const std::vector<aiMatrix4x4>& GetRecordedMatrices() const {
        return m_recordedMatrices.empty() ? m_matrices : m_recordedMatrices;
    }
};
