/// @file AimCursor.h
/// @brief 画面上の照準枠と、枠内に入る敵の判定。

#pragma once
#include <SimpleMath.h>
#include <cmath>
#include "BulletHoming.h"

namespace AimCursor {
    // 表示サイズと対象判定で同じ値を使い、カーソルの見た目と誘導範囲を揃える。
    constexpr float MissileDiameter = 256.0f;
    // crosshair1310.pngは128px画像の中心から約60pxの位置に円の外周がある。
    constexpr float MissileRadius = MissileDiameter * (60.0f / 128.0f);

    // 現在のカメラとカーソルから作る、ミサイル・誘導弾共通の探索範囲。
    // 描画済みの行列には依存しないため、HUDが2Dカメラを使った後でも正しく判定できる。
    class Region {
        using Vector3 = DirectX::SimpleMath::Vector3;
        using Vector2 = DirectX::SimpleMath::Vector2;
        /// 照準判定の基点となるワールド座標。
        Vector3 m_origin;
        /// カメラの前方向を表す単位ベクトル。
        Vector3 m_forward;
        /// カメラの右方向を表す単位ベクトル。
        Vector3 m_right;
        /// カメラの上方向を表す単位ベクトル。
        Vector3 m_up;
        /// カーソルを通るレイの向き。
        Vector3 m_cursorRay;
        /// 画面上のカーソル位置（ピクセル）。
        Vector2 m_cursor;
        /// 画面座標への投影に使う焦点距離（ピクセル）。
        float m_focalLength = 0.0f;
        /// 照準領域を計算できる有効なカメラ情報があるか。
        bool m_valid = false;

    public:
        /// verticalFov は3D描画に使うカメラの縦画角（ラジアン）。
        Region(const Vector3& origin, const Vector3& target, const Vector2& cursor, float screenHeight,
               float verticalFov)
            : m_origin(origin), m_forward(target - origin), m_cursor(cursor) {
            // 画面の高さ・画角・視線の向きが揃って初めて、ワールド座標をカーソルと比べられる。
            if (screenHeight <= 0 || !(verticalFov > 0 && verticalFov < DirectX::XM_PI) ||
                m_forward.LengthSquared() < 0.000001f) {
                return;
            }
            m_forward.Normalize();
            m_right = Vector3(0, 1, 0).Cross(m_forward);
            if (m_right.LengthSquared() < 0.000001f) {
                return;
            }
            m_right.Normalize();
            m_up = m_forward.Cross(m_right);

            m_focalLength = screenHeight * 0.5f / std::tan(verticalFov * 0.5f);
            m_cursorRay = m_forward * m_focalLength + m_right * cursor.x + m_up * cursor.y;
            m_cursorRay.Normalize();
            m_valid = true;
        }

        // 敵の中心を中央原点・Y上向きのHUD座標へ投影し、同じ深度での1ワールド単位の画素数を返す。
        bool TryProject(const Vector3& enemyCenter, Vector2& hudPosition, float& pixelsPerWorld) const {
            if (!m_valid) {
                return false;
            }
            const Vector3 toEnemy = enemyCenter - m_origin;
            const float depth = toEnemy.Dot(m_forward);
            if (depth <= 0.0001f) {
                return false; // カメラの背後は候補にしない。
            }

            pixelsPerWorld = m_focalLength / depth;
            hudPosition = Vector2(toEnemy.Dot(m_right), toEnemy.Dot(m_up)) * pixelsPerWorld;
            return std::isfinite(hudPosition.x) && std::isfinite(hudPosition.y);
        }

        // カーソルと敵を同じ画面座標にそろえ、中心同士の距離を二乗のまま比較する。
        bool TryGetCursorDistanceSquared(const Vector3& enemyCenter, float& distanceSquared) const {
            Vector2 position;
            float pixelsPerWorld;
            if (!TryProject(enemyCenter, position, pixelsPerWorld)) {
                return false;
            }
            distanceSquared = (position - m_cursor).LengthSquared();
            return std::isfinite(distanceSquared);
        }

        bool TryGetBulletScore(const Vector3& enemyCenter, int rank, float& distanceSquared) const {
            const float radius = BulletHoming::CursorRadius(rank);
            // 弾用カーソルは「敵の中心が枠の内側」に入ったときだけ候補にする。
            return radius > 0.0f && TryGetCursorDistanceSquared(enemyCenter, distanceSquared) &&
                   distanceSquared <= radius * radius;
        }

        bool Contains(const Vector3& enemyCenter, float enemyRadius) const {
            float distanceSquared = 0.0f;
            if (!TryGetCursorDistanceSquared(enemyCenter, distanceSquared)) {
                return false;
            }
            if (distanceSquared <= MissileRadius * MissileRadius) {
                return true;
            }

            // 大型ボスの中心が円外でも、照準の中心が体を直接捉えていれば対象にする。
            // これは従来のミサイルにもあった補助判定。遠くの別方向の敵は対象にならない。
            const Vector3 toEnemy = enemyCenter - m_origin;
            const float alongRay = toEnemy.Dot(m_cursorRay);
            if (enemyRadius <= 0.0f || alongRay <= 0.0f) {
                return false;
            }
            const Vector3 perpendicular = toEnemy - m_cursorRay * alongRay;
            return perpendicular.LengthSquared() <= enemyRadius * enemyRadius;
        }

        // ロックできる敵だけ、発射順に使うマウスレイとの内積を返す。
        bool TryGetMissileScore(const Vector3& enemyCenter, float enemyRadius, float& alignment) const {
            if (!Contains(enemyCenter, enemyRadius)) {
                return false;
            }
            Vector3 direction = enemyCenter - m_origin;
            direction.Normalize();
            alignment = direction.Dot(m_cursorRay);
            return true;
        }
    };
} // namespace AimCursor
