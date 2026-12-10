/// @file utility.h
/// @brief モデル読込などから使う補助関数。

#pragma once
#include <string>

namespace utility {
    // Windows の ANSI コードページで受け取る API に、ワイド文字列を渡すときの変換。
    std::string wide_to_multi_winapi(std::wstring const& src);

    // UTF-8 で読んだパスや名前を、Windows のワイド文字列として扱うための変換。
    std::wstring utf8_to_wide_winapi(std::string const& src);
    std::string utf8_to_multi_winapi(std::string const& src);
}; // namespace utility