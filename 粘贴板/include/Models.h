#pragma once

#include <cstdint>
#include <string>

enum class ThemeType {
    Light = 0,
    Dark = 1
};

enum class ContentType : uint32_t {
    Text = 0,
    Image = 1
};

struct ClipItem {
    int64_t id = 0;
    std::wstring contentText;
    ContentType contentType = ContentType::Text;
    std::wstring imagePath;
    uint64_t createdAt = 0;
    uint32_t textLength = 0;
    uint32_t hash = 0;
    bool favorite = false;
};

struct QueryParams {
    int offset = 0;
    int limit = 50;
    int contentType = -1;
    bool favoriteOnly = false;
    std::wstring keyword;
    int maxTextLength = -1;
    int minTextLength = -1;
};
