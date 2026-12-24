/// @file Game.cpp
/// @brief シーン、オブジェクトの生存期間、更新順序、描画順序の管理。

#include "Application.h" //GetWindow()を使うために必要
#include "Game.h"
#include "GameClearScene.h"
#include "GameSettings.h"
#include "FinalVictoryOverlay.h"
#include "GameUIFont.h"
#include "Renderer.h"
#include "input.h"
#include "billboard.h"
#include "ExplosionManager.h"
#include "ChainLightningEffect.h"
#include "EnemyDeath.h"
#include "CParticle.h"
#include "CExperienceOrbManager.h"
#include "CBullet.h"
#include "CMissile.h"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "CPlayer.h"
#include "CAutoturret.h"
#include "CBossBattle.h"
#include "CBossEnemy.h"
#include "CBoarEnemy.h"
#include "CGhostEnemy.h"
#include "PoolManager.h"
#include "LowHealthGlitchStrength.h"

#ifdef _DEBUG
#include "CPlayerUI.h"
#include "CEnemy.h"
#include "EnemyTarget.h"
#include "CPresentBox.h"
#include "CSpanner.h"
#include "CStagePrimitive.h"
#include "Ground.h"
#include "ForestTerrain.h"
#endif
Game* Game::m_instance; //ゲームインスタンス

#ifdef _DEBUG
void Game::DrawDebugSceneMenu(bool insideModal) {
    if (!ImGui::BeginMenu(reinterpret_cast<const char*>(u8"シーン移動"))) {
        return;
    }

    struct Destination {
        SceneName scene;
        const char8_t* name;
    };

    constexpr Destination destinations[] = {{TITLE, u8"タイトル"},
                                            {STAGE1, u8"ステージ1"},
                                            {RESULT, u8"ゲームオーバー"},
                                            {GAME_CLEAR, u8"ゲームクリア"}};
    bool selected = false;
    for (const auto& destination : destinations) {
        if (ImGui::MenuItem(reinterpret_cast<const char*>(destination.name))) {
            m_instance->ChangeScene(destination.scene);
            selected = true;
        }
    }
    ImGui::EndMenu();
    if (selected && insideModal) {
        ImGui::CloseCurrentPopup();
    }
}
#endif

// コンストラクタ
Game::Game() {
    m_scene = nullptr;
}

// デストラクタ
Game::~Game() {
    delete m_scene;
    DeleteAllObject(); //すべてのオブジェクトを削除
}

// 初期化
void Game::Init() {
    //インスタンス作成
    m_instance = new Game;

    // 描画初期化処理
    Renderer::Init();
    Input::Create();

    // 成長UIはゲーム本体の機能なので、ReleaseでもImGuiを初期化する。
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    GameUIFont::Load();
    ImGui::StyleColorsDark(); // ダークモードに設定
    // Win32とDX11用の初期化（既存の機能からWindowとDeviceをもらう）
    ImGui_ImplWin32_Init(Application::GetWindow());
    ImGui_ImplDX11_Init(Renderer::GetDevice(), Renderer::GetDeviceContext());

    RECT clientRect{};
    GetClientRect(Application::GetWindow(), &clientRect);
    Renderer::ResizeWindow(clientRect.right - clientRect.left, clientRect.bottom - clientRect.top);

    // カメラ初期化
    m_instance->m_camera.Init();

    // 空の画像は起動時にまとめて読み込み、時間帯の切替時には読み込み直さない。
    if (!m_instance->m_sky.Init()) {
        std::cerr << "SkyEnvironment initialization failed. Check assets/sky and shader files.\n";
    }

#ifdef _DEBUG
    m_instance->m_collisionDebug.Init();
    m_instance->m_scene = new TitleScene;
#else

    m_instance->m_scene = new TitleScene;
#endif
}

// 更新
void Game::Update(double elapsedSeconds) {
    static int slowMoLevel = 1;

    // 切り替えを予約したフレームの先頭で新しいシーンを作る。ロードを挟んだ時間は移動や衝突の計算から外す。
    const bool sceneChanged = m_instance->m_sceneChangePending;
    const bool discardElapsed = sceneChanged || m_instance->m_skipNextElapsed;
    m_instance->m_skipNextElapsed = sceneChanged;
    if (sceneChanged) {
        m_instance->ApplySceneChange();
        FlushObjects();
        slowMoLevel = 1;

        // 読み込み時間や前画面の入力を新しいプレイへ持ち越さない。
    }
    if (discardElapsed) {
        elapsedSeconds = 0.0;
    }

    CPlayer* player = m_instance->FindPlayer();
    m_instance->CaptureGameOver(player);
    const bool paused =
        player && !m_instance->m_gameOver && !m_instance->IsFinishingStage() && player->IsGameplayPaused();

    // メニューでは矢印と決定キーで選べる。戦闘中のSpaceは自機のジャンプに使う。
    ImGuiIO& io = ImGui::GetIO();
    if (!player || paused) {
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    } else {
        io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    }

    // スロー再生はフレームを間引かず、ゲーム内で進む秒数を小さくする。
    // 一時停止中も毎フレーム計測し、再開時に停止時間を加算しない。
    GameTime::BeginFrame(elapsedSeconds, 1.0f / slowMoLevel, paused);
    // 勝利バナーは実時間で計るため、スロー再生中に倒しても終了画面までの待ち時間は同じ。
    if (m_instance->m_finalVictory.AdvanceBanner(GameTime::UnscaledDeltaSeconds())) {
        m_instance->ChangeScene(GAME_CLEAR);
    }

    // 低FPSで戦闘を複数回更新しても、今回の被弾は最初の描画で明るく見せる。
    if (player) {
        player->AdvanceHitFlash(GameTime::UnscaledDeltaSeconds());
    }
    Input::Update();
    if (sceneChanged) {
        Input::ConsumeTriggers();
    }

    // 入力を一度読んだ後、経過時間を分割して戦闘を更新する。下の UI はこのループを抜けてから一度だけ組み立てる。
    while (GameTime::NextStep()) {
        if (m_instance->IsFinishingStage()) {
            // 撃破時の視点と戦績を保つ。残っている爆発・粒子・電撃だけは最後まで動かす。
            auto* death = m_instance->m_finalVictory.Death();
            if (death) {
                death->Update();
            }
            for (auto& object : m_instance->m_objects) {
                if (!object->IsDead() && (dynamic_cast<ParticleManager*>(object.get()) ||
                                          dynamic_cast<ExplosionManager*>(object.get()) ||
                                          dynamic_cast<ChainLightningEffect*>(object.get()))) {
                    object->Update();
                }
            }
            if (death && death->IsDead()) {
                m_instance->AnnounceFinalVictory();
                break;
            }
            if (m_instance->m_sceneChangePending) {
                break;
            }
            continue;
        }
        if (m_instance->m_gameOver && player) {
            // 死亡後は残骸だけを動かす。時間・敵・報酬は確定時から進めない。
            player->Update();
            m_instance->m_deathElapsed += GameTime::DeltaSeconds();
            constexpr float DeathPresentationSeconds = 2.0f;
            if (m_instance->m_deathElapsed >= DeathPresentationSeconds) {
                m_instance->ChangeScene(RESULT);
                break;
            }
            continue;
        }

        //シーン更新
        m_instance->m_scene->Update();

        // シーンが切り替わった場合は、破棄済みのプレイヤーを参照しない。
        player = m_instance->FindPlayer();

        // 自機が照準を計算する前に、このステップの視点を確定する。以降で発生した射撃・着弾の反動は次の更新で反映する。
        m_instance->m_camera.Update();

        // 表示時間と敵の出現段階も、武器・移動と同じ経過秒数で進める。
        if (player) {
            m_instance->m_gameTime += GameTime::DeltaSeconds();
        }

        // ゲームと同じ実測秒数で空も進める。一時停止・レベルアップ中は昼夜も止まる。
        m_instance->m_sky.Update(GameTime::DeltaSeconds());

        // ステージに登録された自機・敵・弾などを順に更新する。
        for (auto& a : m_instance->m_objects) {
            if (!a->IsDead()) {
                a->Update();
            }

            // 更新途中でレベルアップした場合も、それ以降の敵から被弾させない。
            if (m_instance->m_sceneChangePending || m_instance->IsFinishingStage() ||
                (player && (player->GetHp() <= 0 || player->IsGameplayPaused()))) {
                break;
            }
        }

        if (m_instance->m_sceneChangePending || m_instance->IsFinishingStage()) {
            break;
        }

        for (auto& a : m_instance->m_uis) {
            if (!a->IsDead() && !(player && (player->GetHp() <= 0 || player->IsGameplayPaused()))) {
                a->Update();
            }
        }

        m_instance->CaptureGameOver(player);

        // 低FPSで複数回更新しても、押した瞬間の入力は1回だけ扱う。
        Input::ConsumeTriggers();
        FlushObjects();
        if (player && (player->GetHp() <= 0 || player->IsGameplayPaused())) {
            break;
        }
    }

    FlushObjects();

    RECT rect;
    GetClientRect(Application::GetWindow(), &rect);
    io.DisplaySize = ImVec2((float)(rect.right - rect.left), (float)(rect.bottom - rect.top));

    // ImGuiフレーム開始
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

#ifdef _DEBUG
    if (ImGui::BeginMainMenuBar()) {
        DrawDebugSceneMenu();
        ImGui::EndMainMenuBar();
    }
#endif
    // 撃破したボスの予告や次の目標を出さず、勝利表示中は戦闘用UIの入力も受け取らない。
    if (m_instance->IsFinishingStage()) {
        if (m_instance->m_finalVictory.ShowingBanner()) {
            DrawFinalVictoryOverlay(m_instance->m_finalVictory.BannerElapsed());
        }
        return;
    }
#ifdef _DEBUG
    // 数字キー1～3は報酬選択に使用するため、以前のHPデバッグショートカットは廃止。
    std::vector<CPlayer*> GUIPlayer = GetInstance()->GetObjects<CPlayer>();

    // Debugの一時停止中もCollisionや各種数値を確認・変更できるように表示する。
    if (!m_instance->m_gameOver && !GUIPlayer.empty() &&
        (!GUIPlayer[0]->IsGameplayPaused() || GUIPlayer[0]->IsDebugPaused())) {
        CStagePrimitive::DrawDebugUI();

        //Imguiのウィンドウを作成
        ImGui::Begin("Player Debug");

        if (!GUIPlayer.empty() && GUIPlayer[0] != nullptr) {
            // 現在の座標を取得
            DirectX::SimpleMath::Vector3 pos = GUIPlayer[0]->GetPosition();

            ImGui::Separator(); // 区切り線を追加

            // テキストの場合
            // ImGui::Text("Player Position: (%.2f, %.2f, %.2f)", pos.x, pos.y, pos.z);

            //--------------------------------------------------------------------------------
            // ImGuiのDragFloat3を使って座標を変更できるようにする
            //--------------------------------------------------------------------------------
            float posArray[3] = {pos.x, pos.y, pos.z};
            if (ImGui::DragFloat3("Player Pos", posArray, 0.5f)) {
                // UI上で数値が変更されたら、プレイヤーの座標にセットし直す
                GUIPlayer[0]->SetPosition(posArray[0], posArray[1], posArray[2]);
            }

            //-------------------------------------------------------------------------------------------
            //  ミサイルの最大数を変更するスライダー
            //-------------------------------------------------------------------------------------------
            int currentRocket = GUIPlayer[0]->getCurRocket();

            //1から20までの範囲でスライダーを作成※MaxRocketは20なので、20以上に設定しても20に制限される
            if (ImGui::SliderInt("Current Rocket", &currentRocket, 1, 20)) {
                // UI上で数値が変更されたら、プレイヤーのミサイル数にセットし直す
                GUIPlayer[0]->SetCurRocket(currentRocket);
            }

            ImGui::End();

            //-------------------------------------------------------------------------------------------

            // デバッグ情報の表示
            ImGui::Begin("Game Debug");
            ImGui::Text("FPS: %.1f", 1.0f / ImGui::GetIO().DeltaTime);

            m_instance->m_sky.DrawDebugUI();

            ImGui::Text("Player HP: %d / %d", GUIPlayer[0]->GetHp(), GUIPlayer[0]->GetMaxHp());

            ImGui::Text("Missile Cooldown (sec): %.2f / %.2f", GUIPlayer[0]->GetCurrentMissileTime(),
                        GUIPlayer[0]->GetMissileTime());

            ImGui::Text("GameTime:%.2f", GetInstance()->m_gameTime);

            // 成長UIと実際の箱の取得を、待ち時間なしで確認するためのデバッグ操作。
            if (ImGui::Button("Test kill (drop EXP orbs)")) {
                GUIPlayer[0]->OnEnemyDefeated(GUIPlayer[0]->GetPosition(), 1);
            }
            if (ImGui::Button("Drop present here")) {
                auto box = GetInstance()->AddObject<CPresentBox>();
                box->SetPosition(GUIPlayer[0]->GetPosition());
            }
            if (ImGui::Button("Restore HP")) {
                GUIPlayer[0]->SetHP(GUIPlayer[0]->GetMaxHp());
            }
            CSpanner::DrawDebugUI(*GUIPlayer[0]);

            // 武器の抽選を待たずに、砲台の攻撃方向とレーザー表示を確認するための操作。
            if (ImGui::Button("Get / upgrade companion")) {
                // デバッグでも通常の取得処理を通し、別の砲台を増やさない。
                GUIPlayer[0]->DebugGiveUpgrade(UpgradeId::Turret);
            }

            //-------------------------------------------------------------------------------------------
            //Particleのオブジェクトプール表示
            //-------------------------------------------------------------------------------------------
            std::vector<ParticleManager*> pMgrs = GetInstance()->GetObjects<ParticleManager>();
            if (!pMgrs.empty()) {
                int active = pMgrs[0]->GetActiveCount();

                // 500は最大数。プログレスバーで視覚的に表示！
                ImGui::Text("Particles:");
                float MAX = ParticleManager::MAXSIZE;
                ImGui::ProgressBar((float)active / MAX, ImVec2(0.0f, 0.0f));
            }

            std::vector<BulletManager*> bMgrs = GetInstance()->GetObjects<BulletManager>();
            if (!bMgrs.empty()) {
                int active = bMgrs[0]->GetActiveCount();
                ImGui::Text("Bullets:");
                float maxCount = (float)BulletManager::MAXSIZE;

                // わかりやすいように色を変えることもできます（例：黄色）
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.8f, 0.8f, 0.0f, 1.0f));
                ImGui::ProgressBar((float)active / maxCount, ImVec2(0.0f, 0.0f));
                ImGui::PopStyleColor();
            }

            std::vector<MissileManager*> mMgrs = GetInstance()->GetObjects<MissileManager>();
            if (!mMgrs.empty()) {
                int active = mMgrs[0]->GetActiveCount();
                ImGui::Text("Missiles:");
                float maxCount = (float)MissileManager::MAXSIZE;

                // ミサイルは赤色にしてみる
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.8f, 0.2f, 0.2f, 1.0f));
                ImGui::ProgressBar((float)active / maxCount, ImVec2(0.0f, 0.0f));
                ImGui::PopStyleColor();
            }

            //---------------------------------------------------------------------------------------
            //  敵をスポーンさせるボタン
            //---------------------------------------------------------------------------------------
            bool bossBattleActive = false;
            for (auto battle : GetInstance()->GetObjects<CBossBattle>()) {
                bossBattleActive = bossBattleActive || battle->IsBattleActive();
            }
            ImGui::BeginDisabled(bossBattleActive); // 一騎打ち中はDebugからも雑魚を追加しない。
            if (ImGui::Button("madadekiteinai Spawn Enemy")) {
                int offsetX = 150;
                int offsetZ = 50;
                float randomX = (rand() % 40) - offsetX; // -20 ～ 20
                float randomZ = (rand() % 40) - offsetZ; // 10 ～ 50
                CEnemy* enemy = GetInstance()->AddObject<CEnemy>();
                enemy->SetPosition(randomX, -3.0f, randomZ);
                enemy->SetScale(1.0f, 1.0f, 1.0f);
            }
            ImGui::EndDisabled();

            //-------------------------------------------------------------------------------------------
            //  スローモーションスライダー
            //-------------------------------------------------------------------------------------------
            ImGui::SliderInt("Slow Motion (1=Norm, 5=Slow)", &slowMoLevel, 1, 5);

            Camera* cam = m_instance->GetCamera();
            DirectX::SimpleMath::Vector3 camOffset = cam->Getoffset();
            float offsetArr[3] = {camOffset.x, camOffset.y, camOffset.z};
            if (ImGui::DragFloat3("Camera Offset", offsetArr, 0.5f)) {
                cam->Setoffset(DirectX::SimpleMath::Vector3(offsetArr[0], offsetArr[1], offsetArr[2]));
            }

            //-------------------------------------------------------------------------------------------
            // 当たり判定のサイズをリアルタイムに変更するスライダー
            //-------------------------------------------------------------------------------------------
            ImGui::Separator();
            ImGui::Text("Collision Radius Settings");
            if (ImGui::Button(m_instance->m_showCollision ? "Collision (ON)" : "Collision (OFF)")) {
                m_instance->m_showCollision = !m_instance->m_showCollision;
            }
            if (m_instance->m_showCollision) {
                // 線の色と対象を対応させ、重なっている判定を見分けやすくする。
                ImGui::TextColored(ImVec4(0.2f, 0.9f, 1, 1), "Player");
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1, 0.7f, 0.15f, 1), "Enemy");
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.3f, 1, 0.35f, 1), "Bullet");
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.9f, 0.4f, 1, 1), "Missile");
            }

            // 弾の半径変更
            static float debugBulletRadius = 2.0f;
            if (ImGui::SliderFloat("Bullet Radius", &debugBulletRadius, 1.0f, 50.0f)) {
                std::vector<BulletManager*> bMgrs = GetInstance()->GetObjects<BulletManager>();
                if (!bMgrs.empty()) {
                    // プール内のすべての弾のサイズを書き換える
                    for (auto b : bMgrs[0]->GetPool()) {
                        b->SetColRadius(debugBulletRadius);
                    }
                }
            }

            // ミサイルの半径変更
            static float debugMissileRadius = 20.0f;
            if (ImGui::SliderFloat("Missile Radius", &debugMissileRadius, 1.0f, 100.0f)) {
                std::vector<MissileManager*> mMgrs = GetInstance()->GetObjects<MissileManager>();
                if (!mMgrs.empty()) {
                    // プール内のすべてのミサイルのサイズを書き換える
                    for (auto m : mMgrs[0]->GetPool()) {
                        m->SetColRadius(debugMissileRadius);
                    }
                }
            }

        } else {
            // プレイヤーがいない時の安全な表示
            ImGui::Text("Player is dead or not spawned.");
        }

        ImGui::End();
    }
#endif // _DEBUG
    // 停止中にも操作できるデバッグ画面。通常の報酬画面とは別に描画する。
#ifdef _DEBUG
    for (CPlayer* survivor : GetInstance()->GetObjects<CPlayer>()) {
        if (!m_instance->m_gameOver) {
            survivor->DrawSurvivorDebugUI();
        }
    }
#endif
    m_instance->m_scene->DrawUI();

    // 同じUIをDebug / Releaseの両方で使用する。
    for (CPlayer* survivor : GetInstance()->GetObjects<CPlayer>()) {
        if (!m_instance->m_gameOver) {
            survivor->DrawSurvivorUI();
        }
    }
    bool inBattle = false;
    bool fortress = false;
    for (auto battle : GetInstance()->GetObjects<CBossBattle>()) {
        battle->DrawUI();
        inBattle |= battle->IsBattleActive();
        fortress |= battle->IsInFortress();
    }
    // BGMや環境音の切り替えは、戦闘が止まる報酬画面でも1フレームに1回だけ進める。
    auto soundScene = AudioMix::Scene::Result;
    if (m_instance->m_nextScene == TITLE) {
        soundScene = AudioMix::Scene::Title;
    } else if (m_instance->m_nextScene == STAGE1 && player && !m_instance->m_gameOver &&
               !m_instance->IsFinishingStage()) {
        soundScene = inBattle ? AudioMix::Scene::Boss : AudioMix::Scene::Field;
    }
    GameSettings::UpdateAudio(soundScene, paused, fortress, GameTime::UnscaledDeltaSeconds());

#ifdef _DEBUG
    // ImGuiの入力先が確定してから、ゲーム進行とは独立して自由視点だけを動かす。
    // Skill Debugを折り畳んでも操作でき、シーン切替でPlayerが消えた場合も解除する。
    player = m_instance->FindPlayer();
    const bool debugPaused = !m_instance->m_gameOver && player && player->IsDebugPaused();
    m_instance->m_camera.SetDebugFreeCamera(debugPaused);
    if (debugPaused) {
        m_instance->m_camera.UpdateDebugFreeCamera();
    }
#endif
}

CPlayer* Game::FindPlayer() const {
    // 生成直後の機体は追加待ちリストにいる。FlushObjects が m_objects へ移した時点から敵が狙える。
    for (const auto& object : m_objects) {
        if (auto* player = dynamic_cast<CPlayer*>(object.get()); player && !player->IsDead()) {
            return player;
        }
    }
    return nullptr;
}

void Game::FlushObjects() {
    // 削除フラグ（IsDead）が立っているオブジェクトを一括削除
    std::erase_if(m_instance->m_objects, [](const std::unique_ptr<Object>& obj) {
        if (obj->IsDead()) {
            obj->Uninit();
            return true;
        }
        return false;
    });

    std::erase_if(m_instance->m_uis, [](const std::unique_ptr<Object>& obj) {
        if (obj->IsDead()) {
            obj->Uninit();
            return true;
        }
        return false;
    });

    // 更新中に生まれた弾や敵はここで所有権を本体の一覧へ移す。これなら更新ループの途中で一覧が伸びない。
    for (auto& addObj : m_instance->m_addObjects) {
        m_instance->m_objects.emplace_back(std::move(addObj));
    }
    m_instance->m_addObjects.clear();

    for (auto& addObj : m_instance->m_addUIs) {
        m_instance->m_uis.emplace_back(std::move(addObj));
    }
    m_instance->m_addUIs.clear();
}

// 描画
void Game::Draw() {
    // 描画前処理
    const auto background = m_instance->m_scene->GetBackgroundColor();
    Renderer::DrawStart(background.value_or(DirectX::SimpleMath::Color(0, 0, 0, 0)));

    // 空を最背面に描いてから、その時間帯の光で地形・敵・プレイヤーを描く。
    if (!background) {
        m_instance->m_sky.Draw(&m_instance->m_camera);
    }

    // 透明な爆発と粒子は、生成された順番に関係なく本体の後で描く。
    const auto isEffect = [](Object* object) {
        return dynamic_cast<ParticleManager*>(object) != nullptr ||
               dynamic_cast<ChainLightningEffect*>(object) != nullptr ||
               dynamic_cast<CExperienceOrbManager*>(object) != nullptr ||
               dynamic_cast<ExplosionManager*>(object) != nullptr ||
               dynamic_cast<billboard*>(object) != nullptr ||
               dynamic_cast<ExplosinManager*>(object) != nullptr;
    };
    for (auto& a : m_instance->m_objects) {
        if (!a->IsDead() && !isEffect(a.get())) {
            a->Draw(&m_instance->m_camera);
        }
    }
    if (m_instance->m_scene) {
        m_instance->m_scene->Draw(&m_instance->m_camera);
    }

    // 地形の深度で手前の壁を判定しつつ、奥の敵には爆発の色を重ねる。
    for (auto& a : m_instance->m_objects) {
        if (!a->IsDead() && isEffect(a.get())) {
            a->Draw(&m_instance->m_camera);
        }
    }

    // 発光帯の先頭も残光と同じ透明パスで描き、敵の生成順に左右されないようにする。
    for (auto manager : m_instance->GetObjects<BulletManager>()) {
        for (auto bullet : manager->GetPool()) {
            if (bullet->GetActive()) {
                bullet->DrawTrailTip(&m_instance->m_camera);
            }
        }
    }

    // 突進の予測線は半透明なので、地面や敵を描き終えてから重ねる。
    for (auto boar : m_instance->GetObjects<CBoarEnemy>()) {
        boar->DrawTelegraph(&m_instance->m_camera);
    }

    // 不透明な地形・敵を描いた後で、砲台のレーザーを重ねる。
    // 後から出現した敵に光線が不自然に上書きされることを防ぐ。
    if (!m_instance->IsFinishingStage()) {
        for (auto manager : m_instance->GetObjects<AutoTurretManager>()) {
            for (auto turret : manager->GetPool()) {
                turret->DrawLaser(&m_instance->m_camera);
            }
        }
    }

    // 同じ敵のオーラは1回だけ描く。対象を毎フレーム取り直し、支援解除をすぐ反映する。
    std::vector<EnemyTarget*> auraTargets;
    for (auto ghost : m_instance->GetObjects<CGhostEnemy>()) {
        ghost->DrawEffects(&m_instance->m_camera, auraTargets);
    }
    for (auto boss : m_instance->GetObjects<CBossEnemy>()) {
        boss->DrawEffects(&m_instance->m_camera);
    }

    // 透明なバリアは地形と敵を描き終えてから重ねる。
    for (auto battle : m_instance->GetObjects<CBossBattle>()) {
        battle->DrawBarrier(&m_instance->m_camera);
    }

    const auto players = m_instance->GetObjects<CPlayer>();
#ifdef _DEBUG
    std::vector<CollisionDebugDraw::Marker> markers;
    if (m_instance->m_showCollision) {
        auto addSphere = [&](Object* obj) {
            if (!obj || obj->IsDead() || !obj->GetActive()) {
                return;
            }
            const Collision::Sphere shape = obj->GetCollisionSphere();
            if (shape.radius <= 0.0f) {
                return;
            }

            DirectX::SimpleMath::Color color(1, 1, 1, 1);
            if (auto player = dynamic_cast<CPlayer*>(obj)) {
                if (player->GetHp() <= 0) {
                    return; // 分解後の機体には接触ダメージが入らない。
                }
                color = DirectX::SimpleMath::Color(0.2f, 0.9f, 1, 1);
            } else if (dynamic_cast<EnemyTarget*>(obj)) {
                color = DirectX::SimpleMath::Color(1, 0.7f, 0.15f, 1);
            } else if (dynamic_cast<CBullet*>(obj)) {
                color = DirectX::SimpleMath::Color(0.3f, 1, 0.35f, 1);
            } else if (dynamic_cast<CMissile*>(obj)) {
                color = DirectX::SimpleMath::Color(0.9f, 0.4f, 1, 1);
            }
            markers.push_back({shape, color});
        };

        // 1. 通常のオブジェクト（Player, Enemy）を描画
        for (auto& a : m_instance->m_objects) {
            addSphere(a.get());

            // 2. プールマネージャーなら、中身の弾やミサイルも描画
            if (auto pBullet = dynamic_cast<BulletManager*>(a.get())) {
                for (auto b : pBullet->GetPool()) {
                    if (b->GetActive()) {
                        addSphere(b);
                    }
                }
            }
            if (auto pMissile = dynamic_cast<MissileManager*>(a.get())) {
                for (auto m : pMissile->GetPool()) {
                    if (m->GetActive()) {
                        addSphere(m);
                    }
                }
            }
        }
    }

    // 命中後に敵が移動・消滅しても、着弾時の爆心・命中位置と実際の半径を表示する。
    for (auto* manager : m_instance->GetObjects<ExplosionManager>()) {
        if (!manager->m_debugShowMissileBlast) {
            continue;
        }
        if (const auto* blast = manager->GetDisplayedDebugMissileBlast()) {
            constexpr DirectX::SimpleMath::Color fullColor(1.0f, 0.45f, 0.12f, 1.0f);
            constexpr DirectX::SimpleMath::Color outerColor(0.2f, 0.8f, 1.0f, 1.0f);
            markers.push_back({{blast->center, blast->fullRadius}, fullColor});
            markers.push_back({{blast->center, blast->outerRadius}, outerColor});
            markers.push_back({{blast->center, 2.5f}, DirectX::SimpleMath::Color(1, 1, 1, 1)});
            for (const auto& hit : blast->hits) {
                markers.push_back({{hit.center, 4.0f}, hit.full ? fullColor : outerColor});
            }
        }
    }
    for (auto* manager : m_instance->GetObjects<CExperienceOrbManager>()) {
        if (manager->m_debugShowMagnetRadius && !players.empty() && players.front()->GetHp() > 0) {
            auto* player = players.front();
            auto center = player->GetCollisionSphere().center;
            const auto* ground = Ground::Current();
            center.y = (ground ? ground->HeightAt(center.x, center.z) : ForestLayout::GroundY) + 1.0f;
            markers.push_back({{center, player->GetExperienceOrbMagnetRadius()},
                               DirectX::SimpleMath::Color(0.35f, 1.0f, 0.45f, 1.0f),
                               true});
        }
    }
    m_instance->m_collisionDebug.Draw(&m_instance->m_camera, markers);
#endif // _DEBUG

    if (!players.empty() && !m_instance->IsFinishingStage()) {
        auto player = players.front();
        const float glitchTime = static_cast<float>(m_instance->m_gameTime) + m_instance->m_deathElapsed;
        m_instance->m_lowHealthGlitch.Draw(LowHealthGlitchStrength(player->GetHp(), player->GetMaxHp()),
                                           glitchTime);
    }

    // Collisionの線でHP・クロスヘア・ミニマップを隠さないよう、HUDは最後に重ねる。
    Renderer::SetDepthEnable(false);
    if (!m_instance->IsFinishingStage()) {
        for (auto& a : m_instance->m_uis) {
            a->Draw(&m_instance->m_camera);
        }
    }
    Renderer::SetDepthEnable(true);
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    // 描画後処理
    Renderer::DrawEnd();
}

// 終了処理
void Game::Uninit() {
    m_instance->m_lowHealthGlitch = LowHealthGlitch{};
    m_instance->m_sky.Uninit();
#ifdef _DEBUG
    m_instance->m_collisionDebug.Uninit();
#endif
    // カメラ終了処理
    m_instance->m_camera.Uninit();

    // テストオブジェクト終了処理
    m_instance->m_plane.Uninit();
    m_instance->m_model.Uninit();

    billboard::ReleaseTextures("smoke"); //ビルボードのテクスチャ解放

    // シーンと共有描画資源を、描画デバイスが有効なうちに破棄する。
    delete m_instance;
    m_instance = nullptr;

    // ImGui終了処理
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    Input::Release();

    // 描画終了処理
    Renderer::Uninit();
}

Game* Game::GetInstance() {
    return m_instance;
}

// UIやオブジェクトのメソッド実行中には自身を破棄せず、次フレームへ予約する。
void Game::ChangeScene(SceneName sName) {
    m_nextScene = sName;
    m_sceneChangePending = true;
}

void Game::FinishStageAfterDefeat(EnemyDeath* death) {
    if (IsFinishingStage() || m_sceneChangePending) {
        return;
    }

    // 最後の敵に消滅演出があれば終了を待つ。すでに消えている場合はここから勝利表示を始める。
    if (death && !death->IsDead()) {
        m_finalVictory.WatchDeath(*death);
    } else {
        AnnounceFinalVictory();
    }
}

void Game::AnnounceFinalVictory() {
    if (m_finalVictory.Announce()) {
        // 戦闘更新を止めているため、飛びかけの弾を勝利プレートの後ろに浮かせない。
        for (auto* pool : GetObjects<BulletManager>()) {
            for (auto* bullet : pool->GetPool()) {
                bullet->SetActive(false);
            }
        }
        for (auto* pool : GetObjects<MissileManager>()) {
            for (auto* missile : pool->GetPool()) {
                missile->SetActive(false);
            }
        }
        GameSettings::PlayStageVictorySound();
    }
}

namespace {
    RunResult CaptureRunResult(Game& game, const CPlayer& player) {
        RunResult result;
        result.survivalSeconds = game.m_gameTime;
        result.kills = player.GetKills();
        result.level = player.GetLevel();
        for (auto* battle : game.GetObjects<CBossBattle>()) {
            result.defeatedBossTypes = battle->GetDefeatedBossTypes();
        }
        return result;
    }
} // namespace

void Game::CaptureGameOver(CPlayer* player) {
    if (m_gameOver || IsFinishingStage() || !player || player->GetHp() > 0) {
        return;
    }
    m_gameOver = true;
    GameSettings::PlayGameOverSound();

    // 死亡後は通常のカメラ更新が止まるので、ここでボス注視や突進の引きを解除して自機を映す。
    m_camera.EndBossCamera();

    // 死亡演出中は戦闘時間が止まるため、連鎖中の稲妻を空中に残さない。
    for (auto* lightning : GetObjects<ChainLightningEffect>()) {
        lightning->Destroy();
    }

    // 死亡演出では粒子プールの時間が止まる。分解前の放電を空中に残さない。
    for (auto pool : GetObjects<ParticleManager>()) {
        for (auto particle : pool->GetPool()) {
            if (particle->GetActive() && particle->IsElectricalLeak()) {
                particle->SetActive(false);
            }
        }
    }
    GameTime::ClearImpact();
    m_deathElapsed = 0.0f;
    m_result = CaptureRunResult(*this, *player);
}

void Game::ApplySceneChange() {
    GameTime::ClearImpact();
    m_sceneChangePending = false;
    std::unique_ptr<PlayerRobotModel> wreckage;
    ClearReport clearReport;

    // シーンのオブジェクトを片付ける前に、結果画面へ渡す戦績と残骸をプレイヤーから受け取る。
    if (m_nextScene == RESULT) {
        if (auto* player = FindPlayer()) {
            if (!m_gameOver) {
                m_result = CaptureRunResult(*this, *player);
                m_deathElapsed = 0.0f;
            }
            wreckage = player->TakeWreckage();
        } else {
            m_result = RunResult{};
            m_deathElapsed = 0.0f;
        }
    } else if (m_nextScene == GAME_CLEAR) {
        // 最終ボスを倒した攻撃のダメージまで記録してから、プレイヤーを破棄する。
        if (const auto* player = FindPlayer()) {
            clearReport = player->CaptureClearReport();
        }
    }
    // 引き継ぐデータを取り出したので、古い画面とオブジェクトを片付ける。カメラも次の画面の初期状態に戻す。
    delete m_scene;
    m_scene = nullptr;
    DeleteAllObject();
    m_camera = Camera{};
    m_camera.Init();
    switch (m_nextScene) {
        case TITLE:
            m_scene = new TitleScene;
            break;
        case STAGE1:
            m_result = RunResult{};
            m_gameOver = false;
            m_deathElapsed = 0.0f;
            m_scene = new Stage1Scene;
            break;
        case RESULT: {
            const float glitchTime = static_cast<float>(m_result.survivalSeconds) + m_deathElapsed;
            m_scene = new ResultScene(m_result, std::move(wreckage), m_lowHealthGlitch, glitchTime);
            break;
        }
        case GAME_CLEAR:
            m_scene = new GameClearScene(clearReport);
            break;
    }
}

void Game::DeleteAllObject() {
    m_finalVictory = {};

    // 子UIを参照するオブジェクトがあるため、先に全Uninitを済ませてからメモリを解放する。
    for (auto& o : m_instance->m_objects) {
        o->Uninit();
    }
    for (auto& o : m_instance->m_uis) {
        o->Uninit();
    }
    for (auto& o : m_instance->m_addObjects) {
        o->Uninit();
    }
    for (auto& o : m_instance->m_addUIs) {
        o->Uninit();
    }
    m_instance->m_objects.clear();
    m_instance->m_uis.clear();
    m_instance->m_addObjects.clear();
    m_instance->m_addUIs.clear();
}
