#pragma once

#include "Models.h"

#include <mutex>
#include <string>
#include <vector>

struct sqlite3;

class StorageModule {
public:
    bool Initialize(const std::wstring& dbPath);
    void Close();

    bool InsertItem(const ClipItem& item);
    std::vector<ClipItem> Query(const QueryParams& params) const;
    bool DeleteItem(int64_t id);
    bool ClearAll();
    bool UpdateFavorite(int64_t id, bool favorite);
    bool TrimToMaxCount(int maxCount);
    bool IsDuplicate(uint32_t hash) const;

private:
    bool ExecuteSql(const char* sql);

    sqlite3* db_ = nullptr;
    std::wstring dbPath_;
    mutable std::mutex mutex_;
};
