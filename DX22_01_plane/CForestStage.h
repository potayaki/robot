/// @brief Stageの自然アセットで構成した森の入口と戦闘広場。
#pragma once
#include "Object.h"
#include "ForestModel.h"
#include "ForestLayout.h"
#include "ForestProgress.h"
#include "ForestGrass.h"
#include "StageSunShadows.h"
#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "Material.h"
#include <memory>
#include <random>

class Ground;

class CForestStage : public Object {
    inline static CForestStage* s_current = nullptr;
    struct Prop {
        /// 共有モデル配列の番号。
        size_t model;
        /// 地面に接する足元のワールド座標。
        DirectX::SimpleMath::Vector3 feet;
        /// Y軸周りの回転（ラジアン）。
        float yaw;
        /// ワールド単位の全高。
        float height;
    };

    /// 種類ごとに一度だけ読み込む自然モデル。
    std::vector<std::unique_ptr<ForestModel>> m_models;
    /// 固定シードで配置する樹木・岩・草花。
    std::vector<Prop> m_props;

    // 障害物を大きな箱で絞り込み、その内側だけをモデル自身の座標で詳しく調べる。
    struct CameraBlocker {
        const ForestCameraMesh* mesh;
        DirectX::BoundingBox bounds;
        DirectX::SimpleMath::Matrix toLocal;
        DirectX::SimpleMath::Vector3 feet;
        float height;
        size_t gate; // 固定物には GateCount を使う。
    };
    std::vector<CameraBlocker> m_cameraBlockers;
    void BuildCameraBlockers();
    float GateLiftAt(size_t index) const;
    /// 外周の土手、草地、土の道、石畳を頂点色で描く地表メッシュ。
    VertexBuffer<VERTEX_3D> m_groundVertices;
    /// 地表面の三角形インデックス。
    IndexBuffer m_groundIndices;
    /// 地表面に使用する照明付き材質。
    Material m_groundMaterial;
    /// 頂点色の上に土粒と石の細かな模様を重ねる共有テクスチャ。
    Texture m_groundDetail{};
    /// 草原を覆う細い葉のインスタンス。
    ForestGrass m_grass;

    // 着弾地点ごとに火の経過時間と次の発生時刻を持ち、一度の着弾からしばらく炎を出す。
    struct GrassFire {
        DirectX::SimpleMath::Vector3 feet;
        float age;
        float nextFlame;
        float strength;
    };
    std::vector<GrassFire> m_grassFires;
    std::minstd_rand m_fireRandom{62042};
    /// ロボットが地表と草に落とす影の深度マップ。
    StageSunShadows m_sunShadows;
    /// 草、花、地表の明暗に同じ風の時刻を渡す定数バッファ。
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_windBuffer;
    /// ゲーム時間で進む風の周期内の経過秒数。
    double m_windSeconds = 0;
    /// 地表面のインデックス数。
    unsigned m_groundIndexCount = 0;
    // 着弾した区画だけ、地表のインデックスを粗い40単位から細かい10単位へ切り替える。
    std::vector<bool> m_refinedGround;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_craterTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_craterView;
    /// このプレイの開門状態。シーンの再生成で閉じた状態に戻る。
    ForestGateProgress m_gate;
    /// 上へ引き上げて開く門扉の共有モデル。
    std::unique_ptr<ForestModel> m_gateModel;
    void BuildGround();
    void PrepareCraterMap(Ground* ground);
    void DrawGroundMesh() const;
    void UpdateGrassFires(float seconds);

public:
    static CForestStage* Current() {
        return s_current;
    }
    ~CForestStage() override {
        Uninit();
    }

    void Init() override;

    void Update() override;

    /// 視点から機体・ボス・回避経路への遮蔽率。ボス半径0は通常追従。
    float ScoreCameraObstruction(const DirectX::SimpleMath::Vector3& eye,
                                 const DirectX::SimpleMath::Vector3& playerCenter, float playerRadius,
                                 const DirectX::SimpleMath::Vector3& bossCenter, float bossRadius,
                                 const Ground* ground = nullptr) const;

    /// 着弾前の草に着火し、地表に届いた爆発で土を掘る。
    void OnMissileImpact(const DirectX::SimpleMath::Vector3& center, float radius);

    /// その戦闘の部屋とボスから門を進め、最終戦の初回クリアをボス戦管理に知らせる。
    bool OnBossDefeated(BossKind kind, ForestLayout::Area area) {
        return m_gate.OnBossDefeated(kind, area);
    }

    bool IsGateUnlocked(size_t index = 0) const {
        return m_gate.IsUnlocked(index);
    }

    bool IsGateOpen(size_t index = 0) const {
        return m_gate.IsOpen(index);
    }

    ForestLayout::Area GetArea(const DirectX::SimpleMath::Vector3& position) const {
        return ForestLayout::GetArea(position, m_gate.OpenGateCount());
    }

    BossKind NextBoss(ForestLayout::Area area) const {
        return m_gate.NextBoss(area);
    }

    bool IsAreaCleared(ForestLayout::Area area) const {
        return m_gate.IsAreaCleared(area);
    }

    bool IsComplete() const {
        return m_gate.IsComplete();
    }

    DirectX::SimpleMath::Vector3 ConstrainMovement(const DirectX::SimpleMath::Vector3& previous,
                                                   const DirectX::SimpleMath::Vector3& requested,
                                                   float radius) const {
        return ForestLayout::ConstrainMovement(previous, requested, radius, m_gate.OpenGateCount());
    }

    void Draw(Camera* camera) override;
    void Uninit() override;
};
