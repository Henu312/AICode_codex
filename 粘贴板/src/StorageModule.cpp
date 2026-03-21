#include "StorageModule.h"

#include <winsqlite/winsqlite3.h>

#include <algorithm>
#include <codecvt>
#include <filesystem>
#include <locale>
#include <string>
#include <utility>
#include <vector>

namespace {
std::string WStringToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return {};
    }
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    return converter.to_bytes(value);
}

std::wstring Utf8ToWString(const char* value) {
    if (value == nullptr || *value == '\0') {
        return {};
    }
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    return converter.from_bytes(value);
}
}

bool StorageModule::Initialize(const std::wstring& dbPath) {
    std::lock_guard<std::mutex> lock(mutex_);

    dbPath_ = dbPath;
    std::error_code ec;
    std::filesystem::path dbFile(dbPath_);
    if (!dbFile.parent_path().empty()) {
        std::filesystem::create_directories(dbFile.parent_path(), ec);
    }

    if (db_ != nullptr) {
        sqlite3_close(db_);
        db_ = nullptr;
    }

    const std::string dbPathUtf8 = WStringToUtf8(dbPath_);
    if (sqlite3_open_v2(
            dbPathUtf8.c_str(),
            &db_,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
            nullptr) != SQLITE_OK) {
        if (db_ != nullptr) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        return false;
    }

    const char* createTableSql =
        "CREATE TABLE IF NOT EXISTS clip_history ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "content_type INTEGER NOT NULL DEFAULT 0,"
        "content_text TEXT,"
        "image_path TEXT,"
        "created_at INTEGER NOT NULL,"
        "content_hash INTEGER NOT NULL,"
        "favorite INTEGER NOT NULL DEFAULT 0"
        ");";

    const char* createIndexesSql =
        "CREATE INDEX IF NOT EXISTS idx_created_at ON clip_history(created_at DESC);"
        "CREATE INDEX IF NOT EXISTS idx_content_type ON clip_history(content_type);"
        "CREATE INDEX IF NOT EXISTS idx_content_hash ON clip_history(content_hash);"
        "CREATE INDEX IF NOT EXISTS idx_favorite ON clip_history(favorite);";

    return ExecuteSql(createTableSql) && ExecuteSql(createIndexesSql);
}

void StorageModule::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ != nullptr) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool StorageModule::InsertItem(const ClipItem& item) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ == nullptr) {
        return false;
    }

    {
        sqlite3_stmt* dupStmt = nullptr;
        const char* dupSql =
            "SELECT content_hash FROM clip_history ORDER BY created_at DESC LIMIT 1;";
        if (sqlite3_prepare_v2(db_, dupSql, -1, &dupStmt, nullptr) == SQLITE_OK) {
            if (sqlite3_step(dupStmt) == SQLITE_ROW) {
                const uint32_t latestHash =
                    static_cast<uint32_t>(sqlite3_column_int(dupStmt, 0));
                sqlite3_finalize(dupStmt);
                if (latestHash == item.hash) {
                    return false;
                }
            } else {
                sqlite3_finalize(dupStmt);
            }
        } else {
            return false;
        }
    }

    const char* sql =
        "INSERT INTO clip_history(content_type, content_text, image_path, created_at, content_hash, favorite) "
        "VALUES(?, ?, ?, ?, ?, ?);";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    const std::string textUtf8 = WStringToUtf8(item.contentText);
    const std::string imagePathUtf8 = WStringToUtf8(item.imagePath);

    sqlite3_bind_int(stmt, 1, static_cast<int>(item.contentType));
    sqlite3_bind_text(stmt, 2, textUtf8.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, imagePathUtf8.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, static_cast<sqlite3_int64>(item.createdAt));
    sqlite3_bind_int(stmt, 5, static_cast<int>(item.hash));
    sqlite3_bind_int(stmt, 6, item.favorite ? 1 : 0);

    const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok;
}

std::vector<ClipItem> StorageModule::Query(const QueryParams& params) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ClipItem> result;
    if (db_ == nullptr) {
        return result;
    }

    std::string sql =
        "SELECT id, content_type, content_text, image_path, created_at, content_hash, favorite "
        "FROM clip_history WHERE 1=1";

    if (params.favoriteOnly) {
        sql += " AND favorite = 1";
    }
    if (params.contentType >= 0) {
        sql += " AND content_type = ?";
    }
    if (params.maxTextLength >= 0) {
        sql += " AND LENGTH(COALESCE(content_text, '')) <= ?";
    }
    if (params.minTextLength >= 0) {
        sql += " AND LENGTH(COALESCE(content_text, '')) >= ?";
    }
    if (!params.keyword.empty()) {
        sql += " AND LOWER(COALESCE(content_text, '')) LIKE LOWER(?)";
    }

    sql += " ORDER BY created_at DESC LIMIT ? OFFSET ?";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        return result;
    }

    int paramIndex = 1;
    if (params.contentType >= 0) {
        sqlite3_bind_int(stmt, paramIndex++, params.contentType);
    }
    if (params.maxTextLength >= 0) {
        sqlite3_bind_int(stmt, paramIndex++, params.maxTextLength);
    }
    if (params.minTextLength >= 0) {
        sqlite3_bind_int(stmt, paramIndex++, params.minTextLength);
    }
    if (!params.keyword.empty()) {
        const std::string keyword = "%" + WStringToUtf8(params.keyword) + "%";
        sqlite3_bind_text(stmt, paramIndex++, keyword.c_str(), -1, SQLITE_TRANSIENT);
    }

    const int limit = std::max(0, params.limit);
    const int offset = std::max(0, params.offset);
    sqlite3_bind_int(stmt, paramIndex++, limit);
    sqlite3_bind_int(stmt, paramIndex++, offset);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        ClipItem item;
        item.id = sqlite3_column_int64(stmt, 0);
        item.contentType = static_cast<ContentType>(sqlite3_column_int(stmt, 1));
        item.contentText = Utf8ToWString(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2)));
        item.imagePath = Utf8ToWString(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3)));
        item.createdAt = static_cast<uint64_t>(sqlite3_column_int64(stmt, 4));
        item.hash = static_cast<uint32_t>(sqlite3_column_int(stmt, 5));
        item.favorite = sqlite3_column_int(stmt, 6) != 0;
        item.textLength = static_cast<uint32_t>(item.contentText.size());
        result.push_back(std::move(item));
    }

    sqlite3_finalize(stmt);
    return result;
}

bool StorageModule::DeleteItem(int64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ == nullptr) {
        return false;
    }

    const char* sql = "DELETE FROM clip_history WHERE id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_int64(stmt, 1, id);
    const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok && sqlite3_changes(db_) > 0;
}

bool StorageModule::ClearAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ == nullptr) {
        return false;
    }

    std::vector<std::wstring> imagePaths;
    {
        const char* querySql = "SELECT image_path FROM clip_history WHERE image_path IS NOT NULL AND image_path <> '';";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, querySql, -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                imagePaths.push_back(Utf8ToWString(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))));
            }
            sqlite3_finalize(stmt);
        }
    }

    if (!ExecuteSql("DELETE FROM clip_history;")) {
        return false;
    }

    std::error_code ec;
    for (const auto& path : imagePaths) {
        if (!path.empty()) {
            std::filesystem::remove(path, ec);
        }
    }
    return true;
}

bool StorageModule::UpdateFavorite(int64_t id, bool favorite) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ == nullptr) {
        return false;
    }

    const char* sql = "UPDATE clip_history SET favorite = ? WHERE id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_int(stmt, 1, favorite ? 1 : 0);
    sqlite3_bind_int64(stmt, 2, id);
    const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok && sqlite3_changes(db_) > 0;
}

bool StorageModule::TrimToMaxCount(int maxCount) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ == nullptr || maxCount < 1) {
        return false;
    }

    sqlite3_stmt* countStmt = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT COUNT(*) FROM clip_history;", -1, &countStmt, nullptr) !=
        SQLITE_OK) {
        return false;
    }

    int total = 0;
    if (sqlite3_step(countStmt) == SQLITE_ROW) {
        total = sqlite3_column_int(countStmt, 0);
    }
    sqlite3_finalize(countStmt);

    while (total > maxCount) {
        const char* deleteOldestNonFavorite =
            "DELETE FROM clip_history WHERE id = ("
            "SELECT id FROM clip_history WHERE favorite = 0 ORDER BY created_at ASC LIMIT 1"
            ");";
        if (!ExecuteSql(deleteOldestNonFavorite)) {
            return false;
        }
        if (sqlite3_changes(db_) == 0) {
            break;
        }
        --total;
    }

    return true;
}

bool StorageModule::IsDuplicate(uint32_t hash) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ == nullptr) {
        return false;
    }

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT content_hash FROM clip_history ORDER BY created_at DESC LIMIT 1;";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    bool isDuplicate = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const uint32_t latestHash = static_cast<uint32_t>(sqlite3_column_int(stmt, 0));
        isDuplicate = latestHash == hash;
    }
    sqlite3_finalize(stmt);
    return isDuplicate;
}

bool StorageModule::ExecuteSql(const char* sql) {
    char* errorMsg = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &errorMsg);
    if (errorMsg != nullptr) {
        sqlite3_free(errorMsg);
    }
    return rc == SQLITE_OK;
}
