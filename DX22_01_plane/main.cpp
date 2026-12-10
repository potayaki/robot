/// @file main.cpp
/// @brief アプリケーションを開始し、メインループを呼び出す入口。

#include "main.h"
#include "Application.h"

//=======================================
//エントリーポイント
//=======================================
int main(void) {
#if defined(DEBUG) || defined(_DEBUG)
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif //defined(DEBUG) || defined(_DEBUG)

    //FreeConsole();

    // アプリケーション実行
    // 初期サイズでウィンドウを持つ Application を作り、Run に入力・更新・描画の繰り返しを任せる。
    Application app(SCREEN_WIDTH, SCREEN_HEIGHT);
    app.Run();

    return 0;
}