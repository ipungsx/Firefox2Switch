#pragma once

#include <cstdint>

namespace f2s {

struct Color {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a = 255;
};

struct Theme {
    const char* name;
    Color bg;              // Main page / window background
    Color surface;         // Cards, toolbar, drawers
    Color surfaceElevated; // Inputs, hover/focused cards
    Color border;          // Subtle dividers
    Color textPrimary;     // Headings & body
    Color textSecondary;   // URLs, subtitles, hints
    Color accent;          // Firefox orange-red (#FF7139)
    Color accentPurple;    // Firefox Fenix purple (#9059FF)
    Color link;            // Clickable hyperlinks
    Color linkFocused;     // Focused link highlight fill
    Color badgeBg;         // Tab count / pills
    Color danger;          // Close / destructive actions
    Color success;         // HTTPS secure lock
    Color codeBg;          // <pre> / <code> blocks
};

// Firefox for Android (Fenix) Acorn Dark palette
inline constexpr Theme kDarkTheme = {
    "Dark",
    {28, 27, 34, 255},     // bg (#1C1B22)
    {43, 42, 51, 255},     // surface (#2B2A33)
    {66, 65, 77, 255},     // surfaceElevated (#42414D)
    {82, 82, 94, 255},     // border (#52525E)
    {251, 251, 254, 255},  // textPrimary (#FBFBFE)
    {191, 191, 201, 255},  // textSecondary (#BFBFC9)
    {255, 113, 57, 255},   // accent (#FF7139)
    {144, 89, 255, 255},   // accentPurple (#9059FF)
    {117, 184, 255, 255},  // link (#75B8FF)
    {74, 56, 130, 255},    // linkFocused
    {58, 57, 70, 255},     // badgeBg
    {255, 106, 117, 255},  // danger
    {84, 255, 189, 255},   // success
    {35, 34, 43, 255},     // codeBg
};

// Firefox for Android (Fenix) Acorn Light palette
inline constexpr Theme kLightTheme = {
    "Light",
    {249, 249, 251, 255},  // bg (#F9F9FB)
    {255, 255, 255, 255},  // surface (#FFFFFF)
    {237, 237, 240, 255},  // surfaceElevated (#EDEDF0)
    {215, 215, 224, 255},  // border (#D7D7E0)
    {21, 20, 26, 255},     // textPrimary (#15141A)
    {91, 91, 102, 255},    // textSecondary (#5B5B66)
    {255, 90, 31, 255},    // accent
    {117, 66, 229, 255},   // accentPurple (#7542E5)
    {0, 96, 223, 255},     // link (#0060DF)
    {219, 232, 255, 255},  // linkFocused
    {228, 228, 236, 255},  // badgeBg
    {215, 0, 34, 255},     // danger
    {5, 139, 0, 255},      // success
    {240, 240, 244, 255},  // codeBg
};

constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 720;
constexpr int kToolbarHeight = 68;
constexpr int kStatusBarHeight = 32;

} // namespace f2s
