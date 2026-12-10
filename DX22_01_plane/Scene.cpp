/// @file Scene.cpp
/// @brief ゲームシーンの初期化・更新・描画・終了の共通インターフェース。

#include "Scene.h"

// 各シーンの地形やボタンは派生クラスで用意するため、共通の初期化は空でよい。
Scene::Scene() {}

// Scene 経由で破棄しても、先に派生クラスのデストラクタが呼ばれる。
Scene::~Scene() {}
