/// @file CParticle.h
/// @brief 火花などの粒子の移動、寿命、共有描画資源。

#pragma once
/*
パーティクルのクラス
*/
#include "Object.h"

#include "PoolManager.h"

enum ParticleType {
    Test,
    Spark, // 火花
    MuzzleSpark, // 発射位置から飛び散る火花
    MuzzleFlash, // 発射位置に一瞬残る閃光
    MuzzlePlume, // 位置は銃口、速度は発射軸。Xが長さ、Yが最大幅。
    BulletRibbon, // 位置は実際の移動区間の中心、速度は軸。Xが全長、Yが幅。
    ImpactChip, // 速度方向を向く金属片。Xが長さ、Yが幅。
    ImpactRing, // 接点を囲むリング。XとYが消える直前の直径。
    RushDust, // 蹄から後方へ流れ、膨らみながら消える土煙。
    RushDroplet, // スライムの後ろで弧を描いて落ちるしずく。
    ElectricalArc, // 装甲の放電をつなぐ短い線分。
    ElectricalFlash, // 漏電箇所に一瞬灯る光。
    ElectricalSpark, // 損傷した装甲から飛び出し、落下しながら速度方向に光る火花。
    LandingRing, // 着地で広がる地表の輪。速度欄にY=1の地表法線、XとYに最終直径を保持。
    GrassFlame, // 位置は燃えている草の根元。Xが炎の幅、Yが高さ。
};

class CParticle : public Object {
private:
    /// 破片粒子に加わる重力加速度（ワールド単位/秒²）。
    float m_gravity = 72.0f;

    /// 破片粒子が回転する速さ（ラジアン/秒）。
    float m_spinSpeed = 6.0f;

    /// 基準の1フレームで火花のサイズに掛ける縮小率。
    float m_shrinkPerReferenceFrame = 0.95f;

    /// 旧フレーム単位の縮小率を秒単位へ換算する基準FPS。
    float m_referenceFramesPerSecond = 60.0f;

    /// 飛んでいく方向とスピード
    DirectX::SimpleMath::Vector3 m_velocity;
    /// 残りの寿命（秒）。
    float m_life = 1.0f;
    /// 発生時の寿命（秒）。発射エフェクトのフェード率に使う。
    float m_initialLife = 1.0f;
    /// パーティクルの種類
    ParticleType m_type = Test;

    /// パーティクルの色
    DirectX::SimpleMath::Color m_color;

    /// パーティクルがアクティブかどうか
    bool m_isActive = false;

public:
    CParticle();
    ~CParticle();

    /// 火花・煙・発射光が共用する描画資源を用意する。
    void Init() override;

    /// 種類ごとに移動や大きさを変え、寿命が尽きた粒をプールに戻す。
    void Update() override;

    /// 粒子の種類に合わせて板やメッシュを選び、残り寿命に応じた見た目を描く。
    void Draw(Camera* cam) override;

    /// 個々の粒の終了時は共有資源を残す。全粒子の後片付けでは UnloadResources を使う。
    void Uninit() override;

    // 初速は距離/秒、寿命は秒で指定する。
    void SetVelocity(DirectX::SimpleMath::Vector3 vel) {
        m_velocity = vel;
    }

    void SetLife(float life) {
        m_life = life;
        m_initialLife = life;
    }

    void SetType(ParticleType type) {
        m_type = type;
    }

    bool IsElectricalLeak() const {
        return m_type == ElectricalArc || m_type == ElectricalFlash || m_type == ElectricalSpark;
    }

    void SetColor(DirectX::SimpleMath::Color color) {
        m_color = color;
    }

    bool GetActive() const {
        return m_isActive;
    }

    void SetActive(bool isActive) {
        m_isActive = isActive;
    }

    /// ステージ内の全粒子が共有する描画資源を初期化する。
    static void Preload();
    /// ステージの粒子プールを破棄した後に共有資源を解放する。
    static void UnloadResources();
};

using ParticleManager = PoolManager<CParticle, 5000>; // 最大5000個の粒子を再利用する。
