/// @file Object.h
/// @brief 位置・回転・倍率と、Init・Update・Draw・Uninitを持つ共通基底。

#pragma once
/*
オブジェクトの基底クラス
ゲーム内のすべてのオブジェクト（プレイヤー、敵、弾、地面など）が継承する共通クラス。
位置・回転・スケールなどの SRT（姿勢情報）と、
描画・更新・破棄などの基本インターフェースを提供する。
*/
#include "Camera.h"
#include "GameTime.h"
#include "Shader.h"
#include "Collision.h"

class Object {
protected:
    //-----------------------------
    //SRT（姿勢情報）
    //-----------------------------
    /// オブジェクトの位置（ワールド座標）。
    DirectX::SimpleMath::Vector3 m_position = DirectX::SimpleMath::Vector3(0.0f, 0.0f, 0.0f);

    /// 各軸まわりの回転角（ラジアン）。
    DirectX::SimpleMath::Vector3 m_rotation = DirectX::SimpleMath::Vector3(0.0f, 0.0f, 0.0f);

    /// 各軸方向の拡大縮小倍率。1が元のサイズ。
    DirectX::SimpleMath::Vector3 m_scale = DirectX::SimpleMath::Vector3(1.0f, 1.0f, 1.0f);

    //-----------------------------
    // 描画の為の情報（見た目に関わる部分）
    //-----------------------------
    /// シェーダー
    Shader m_shader;

    //-----------------------------
    //オブジェクト状態管理
    //-----------------------------
    /// オブジェクトが死んでいるかどうかのフラグ
    bool m_dead = false;

    /// 更新・描画の対象として有効になっているか。
    bool m_active = true;

public:
    virtual ~Object(); //仮想デストラクタ

    //-----------------------------
    //派生クラスで実装する純粋仮想関数
    //-----------------------------
    /// 生成直後に呼ばれる。派生クラスで初期位置や描画資源など、その個体の初期状態を決める。
    virtual void Init() = 0;

    /// ゲーム内の時間が1ステップ進むたびに、派生クラスが移動・当たり判定などを進める。
    virtual void Update() = 0;

    /// 指定のカメラから見た姿を描く。プレイヤーや敵など、具体的な描き方は派生クラスで決まる。
    virtual void Draw(Camera* cam) = 0;

    /// 死亡後の一覧からの削除やシーン終了の際に、破棄前に必要な後始末を行う。
    virtual void Uninit() = 0;

    // 位置の取得
    DirectX::SimpleMath::Vector3 GetPosition() const {
        return m_position;
    }

    DirectX::SimpleMath::Vector3 GetScale() const {
        return m_scale;
    }

    //-----------------------------
    //Getter/Setter
    //-----------------------------
    void SetRotation(DirectX::SimpleMath::Vector3 rot) {
        m_rotation = rot;
    }

    Object* SetPosition(float x, float y, float z) {
        DirectX::SimpleMath::Vector3 p = {x, y, z};
        m_position = p;
        return this;
    }

    void SetPosition(DirectX::SimpleMath::Vector3 pos) {
        m_position = pos;
    }

    void SetScale(DirectX::SimpleMath::Vector3 scl) {
        m_scale = scl;
    }

    Object* SetScale(float x, float y, float z) {
        m_scale.x = x;
        m_scale.y = y;
        m_scale.z = z;
        return this;
    }

    Object* SetScale(float size) {
        m_scale.x = size;
        m_scale.y = size;
        m_scale.z = size;
        return this;
    }

    //デフォルトでは半径0（当たり判定なし）の球を返すようにしておく
    virtual Collision::Sphere GetCollisionSphere() {
        return {m_position, 0.0f};
    }

    //-----------------------------
    //オブジェクトの生存管理
    //-----------------------------
    // ここで立てた死亡フラグを Game が更新後に確認し、オブジェクト一覧から取り除く。
    void Destroy() {
        m_dead = true;
    }

    bool IsDead() const {
        return m_dead;
    } //オブジェクトが死んでいるかどうかを返す

    void SetActive(bool active) {
        m_active = active; //オブジェクトのアクティブ状態を設定する
    }

    bool GetActive() const {
        return m_active;
    }
};
