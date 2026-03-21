#include "ThemeManager.h"

const ThemeColors ThemeManager::LightTheme = {
    RGB(246, 248, 252), // windowBg
    RGB(255, 255, 255), // cardBg
    RGB(242, 247, 255), // cardHoverBg
    RGB(233, 241, 255), // cardSelectedBg
    RGB(76, 141, 255),  // cardSelectedBorder
    RGB(35, 40, 52),    // primaryText
    RGB(115, 124, 145), // secondaryText
    RGB(76, 141, 255),  // accentBlue
    RGB(255, 255, 255), // searchBoxBg
    RGB(182, 207, 255), // searchBoxBorder
    RGB(208, 180, 124)  // iconTint
};

const ThemeColors ThemeManager::DarkTheme = {
    RGB(38, 41, 46),    // windowBg
    RGB(50, 54, 60),    // cardBg
    RGB(60, 65, 73),    // cardHoverBg
    RGB(64, 75, 92),    // cardSelectedBg
    RGB(76, 141, 255),  // cardSelectedBorder
    RGB(236, 239, 245), // primaryText
    RGB(166, 174, 190), // secondaryText
    RGB(76, 141, 255),  // accentBlue
    RGB(47, 52, 59),    // searchBoxBg
    RGB(91, 105, 128),  // searchBoxBorder
    RGB(98, 104, 116)   // iconTint
};

const ThemeColors& ThemeManager::GetColors(ThemeType type) {
    return type == ThemeType::Dark ? DarkTheme : LightTheme;
}
