/// @file Object.cpp
/// @brief 位置・回転・倍率と、Init・Update・Draw・Uninitを持つ共通基底。

#include "Object.h"

using namespace DirectX::SimpleMath;

// 基底クラスにはここで個別に解放する資源はない。

// 派生クラスを Object のポインターから破棄できるようにした仮想デストラクターの定義。
Object::~Object() {}
