/// @file main.h
/// @brief アプリケーションを開始し、メインループを呼び出す入口。

#pragma once

#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <windows.h>
#include <assert.h>
#include <functional>
#include <locale.h>
#include <string>

#pragma warning(push)
#pragma warning(disable : 4005)

#pragma warning(pop)

#pragma comment(lib, "winmm.lib")

// 起動時に Application へ渡すウィンドウサイズ。単位はピクセル。
constexpr uint32_t SCREEN_WIDTH = 1280;
constexpr uint32_t SCREEN_HEIGHT = 720;