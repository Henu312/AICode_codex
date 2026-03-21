#pragma once

#include "Models.h"

#include <windows.h>

struct ThemeColors {
    COLORREF windowBg;
    COLORREF cardBg;
    COLORREF cardHoverBg;
    COLORREF cardSelectedBg;
    COLORREF cardSelectedBorder;
    COLORREF primaryText;
    COLORREF secondaryText;
    COLORREF accentBlue;
    COLORREF searchBoxBg;
    COLORREF searchBoxBorder;
    COLORREF iconTint;
};

class ThemeManager {
public:
    static const ThemeColors& GetColors(ThemeType type);
    static const ThemeColors LightTheme;
    static const ThemeColors DarkTheme;
};
