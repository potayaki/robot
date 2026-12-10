/// @file Camera.h
/// @brief 自機の追従、ボス登場時の注視、戦闘時の反動と照準の計算。

#pragma once

#include <SimpleMath.h>
#include "Collision.h"

namespace AimCursor {
    class Region;
}
class Ground;

/*
ゲームのカメラを管理するクラス
*/
class Camera {
private:
    /// 画面端・デバッグキーで旋回する速さ（ラジアン/秒）。
    float m_rotationSpeed = 1.7f;

    /// マウス位置でカメラを回転させる画面端の幅（ピクセル）。
    int m_edgeWidth = 100;

    /// プレイヤー追従以外の画面で注視点から上げる高さ。
    float m_previewHeight = 20.0f;

    /// プレイヤー追従以外の画面で注視点を周回する半径。
    float m_previewRadius = 50.0f;

    /// 描画と照準で共有する、このフレームの垂直視野角（ラジアン）。
    float m_verticalFieldOfView = DirectX::XM_PIDIV4;

    /// 近距離の描画を切り取る距離。
    float m_nearPlane = 1.0f;

    /// 3D空間の遠距離の描画限界。
    float m_farPlane = 10000.0f;

    /// 2D描画で使う遠距離の描画限界。
    float m_uiFarPlane = 1000.0f;

    //カメラの基本情報
    /// カメラの位置（ワールド座標）。
    DirectX::SimpleMath::Vector3 m_position = DirectX::SimpleMath::Vector3(0.0f, 0.0f, 0.0f);
    /// 初期姿勢を保持するカメラの回転設定。
    DirectX::SimpleMath::Vector3 m_rotation = DirectX::SimpleMath::Vector3(-10.0f, 0.0f, 0.0f);
    /// モデルの拡大縮小倍率。
    DirectX::SimpleMath::Vector3 m_scale = DirectX::SimpleMath::Vector3(1.0f, 1.0f, 1.0f);

    //注視点(カメラが見る方向)
    /// カメラが注視する位置（ワールド座標）。
    DirectX::SimpleMath::Vector3 m_target{};

    //カメラのビュー行列
    /// ワールド座標をカメラ座標へ変換するビュー行列。
    DirectX::SimpleMath::Matrix m_viewMatrix{};

    //カメラの水平回転角
    /// カメラの水平回転角（ラジアン）。
    float m_cameraDirection = 0;

    //ウィンドウ幅
    /// ウィンドウまたは画像の横幅（ピクセル）。
    int m_width;

    //プレイヤー追従時のオフセット
    /// プレイヤーを基準にした追従カメラの位置のずれ。
    DirectX::SimpleMath::Vector3 m_followOffset = DirectX::SimpleMath::Vector3(0.0f, 55.0f, -135.0f);

    /// ボス登場時の寄りの基準。戦闘中の追従とは独立して、従来の構図を保つ。
    Collision::Sphere m_revealBounds{};
    /// 登場から撃破・中断まで追従する描画モデル。半径0はボスを追従していない状態。
    Collision::Sphere m_bossModel{};
    float m_revealYawOffset = 0.0f;
    float m_revealRemaining = 0.0f;
    bool m_rushFraming = false;
    float m_rushBlend = 0.0f;
    /// ボス戦での視点移動量。カメラ座標で右・上・後ろが正。
    DirectX::SimpleMath::Vector3 m_bossFrameShift{};

    // 同じステップの衝撃は最も強い1発を採用し、次の照準計算の前に視点へ反映する。
    DirectX::SimpleMath::Vector3 m_pendingImpulse{};
    DirectX::SimpleMath::Vector3 m_impactVelocity{};
    DirectX::SimpleMath::Vector3 m_impactTravel{};
    /// 通常弾の縦反動と引きが元の視点へ戻るまでの秒数。
    static constexpr float ShotRecoilSeconds = 0.105f;
    /// 通常弾のカメラ反動の残り時間（秒）。連射時も加算しない。
    float m_shotRecoilTime = 0.0f;
    /// 発射済みの弾はその瞬間の照準に合わせ、次のカメラ更新で反動を反映する。
    bool m_shotKickPending = false;

    struct ViewPose {
        DirectX::SimpleMath::Vector3 eye;
        DirectX::SimpleMath::Vector3 target;
    };
    // 死亡・中断時も、その時点の自機を映す基本姿勢へ即座に戻せるよう差分で保持する。
    ViewPose m_combatOffset{};
    /// 実際に出した姿勢と直前の入力から、壁に近づく少し前に視点を移し始める。
    ViewPose m_sceneryPose{};
    DirectX::SimpleMath::Vector3 m_lastSceneryPlayer{};
    DirectX::SimpleMath::Vector3 m_lastDesiredEye{};
    bool m_hasSceneryPose = false;
    bool m_sceneryActive = false;
    int m_sceneryOrbit = -1;
    float m_sceneryReselect = 0.0f;
    float m_sceneryClearTime = 0.0f;
    void AvoidScenery(ViewPose& pose, const DirectX::SimpleMath::Vector3& player, const Ground* ground, float seconds);
    void UpdateFollow(const DirectX::SimpleMath::Vector3& player, float seconds);
    DirectX::SimpleMath::Vector3 FrameBoss(ViewPose& pose, const DirectX::SimpleMath::Vector3& player,
                                          const DirectX::SimpleMath::Vector3& previousShift,
                                          float seconds, float weight) const;
    void QueueImpulse(const DirectX::SimpleMath::Vector3& impulse);

    /// 描画・照準レイ・ロックオン判定に共通の、そのステップの視点。
    ViewPose GetViewPose() const;

#ifdef _DEBUG
    // 一時停止中だけ使う視点。通常の追従位置を保存し、再開時にそのまま戻す。
    /// 一時停止中の自由カメラ操作が有効か。
    bool m_debugFreeCamera = false;
    /// 自由カメラ開始前の通常カメラ位置。
    DirectX::SimpleMath::Vector3 m_debugSavedPosition{};
    /// 自由カメラ開始前の通常カメラ注視点。
    DirectX::SimpleMath::Vector3 m_debugSavedTarget{};
    /// 一時停止の瞬間に実際に表示していた、反動と演出込みの視点。
    ViewPose m_debugStartingPose{};
    /// 自由カメラの水平角度（度）。
    float m_debugYawDegrees = 0.0f;
    /// 自由カメラの上下角度（度）。
    float m_debugPitchDegrees = 0.0f;
    /// ワールド座標での移動量 / 秒。
    float m_debugMoveSpeed = 100.0f;

    void ResetDebugFreeCamera();
    void ApplyDebugFreeLook();
#endif

public:
    /// 視点を開始位置に置き、前のシーンの反動とボス演出をリセットする。
    void Init();

    /// 自機の追従やボスの演出に合わせて、視点と注視点を次の位置へ進める。
    void Update();
    void SetCamera(int mode = 0);

    void Uninit();
#ifdef _DEBUG
    void SetDebugFreeCamera(bool enabled);
    void UpdateDebugFreeCamera();
    void DrawDebugFreeCameraUI();
#endif
    void SetPosition(DirectX::SimpleMath::Vector3 camera_pos) {
        m_position = camera_pos;
    }

    void SetTarget(DirectX::SimpleMath::Vector3 target);

    //マウスレイ取得
    bool GetMouseRay(DirectX::SimpleMath::Vector3& rayOrigin,
                     DirectX::SimpleMath::Vector3& rayDirection) const;

    AimCursor::Region GetAimCursor() const;

    float GetVerticalFieldOfView() const {
        return m_verticalFieldOfView;
    }

    DirectX::SimpleMath::Matrix GetViewMatrix() const {
        return m_viewMatrix;
    }

    //Debug用のオフセット
    DirectX::SimpleMath::Vector3 Getoffset() const {
        return m_followOffset;
    }

    void Setoffset(DirectX::SimpleMath::Vector3 off) {
        m_followOffset = off;
    }

    float GetCameraDirection() const {
        return m_cameraDirection;
    }

    void KickForShot() {
        m_shotKickPending = true;
    }

    /// 出現位置を注視し、ボスの半径に合わせて全身が入る距離を取る。
    void BeginBossReveal(const Collision::Sphere& revealBounds, const Collision::Sphere& modelBounds);

    /// ボスの移動直後に座標を受け取り、次のカメラ・照準更新に使う。
    void SetBossFramingTarget(const DirectX::SimpleMath::Vector3& center) {
        if (m_bossModel.radius > 0.0f) {
            m_bossModel.center = center;
        }
    }

    /// ボス側はこの間だけ行動開始を待つ。自機への復帰も演出時間に含む。
    bool IsBossRevealActive() const {
        return m_revealRemaining > 0.0f;
    }
    /// ボス戦終了や自機の死亡時に、注視・突進の引き・衝撃による視点のずれを即座に解除する。
    void EndBossCamera();
    void SetBossRushFraming(bool active) {
        m_rushFraming = active;
    }
    /// すれ違った側から視点を押す。strength は当たり判定どうしの隙間が小さいほど1に近い。
    void KickForRushPass(const DirectX::SimpleMath::Vector3& closestBossPosition, float strength);
    void KickForMissile(const DirectX::SimpleMath::Vector3& explosion,
                        const DirectX::SimpleMath::Vector3& player, float blastScale);
};
