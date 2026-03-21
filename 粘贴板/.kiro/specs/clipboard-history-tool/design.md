# 技术设计文档

## 概述

本项目是一个基于 C++ + Win32 API + SQLite 的 Windows 剪贴板历史工具。程序以单进程常驻系统托盘的形式运行，通过 `AddClipboardFormatListener` 监听系统剪贴板变化，将文本和图片内容持久化到本地 SQLite 数据库。用户通过全局快捷键（默认 Ctrl+Shift+V）呼出历史面板，支持分类筛选（收藏、图片、短文本、长文本）、搜索、收藏管理、重新复制等操作，并提供白天/黑夜双主题切换。

核心设计目标：
- 低资源占用，启动快速
- 原生 Win32 渲染，无第三方 UI 框架依赖
- 主线程消息循环 + 后台线程数据库写入，保证 UI 响应流畅
- 所有字符串使用 UTF-16（std::wstring）

## 架构

### 系统架构图

```mermaid
graph TB
    subgraph 主线程
        WinMain[WinMain 入口] --> MsgLoop[消息循环]
        MsgLoop --> ClipListener[剪贴板监听<br/>WM_CLIPBOARDUPDATE]
        MsgLoop --> HotKey[全局快捷键<br/>WM_HOTKEY]
        MsgLoop --> TrayMsg[托盘消息<br/>WM_TRAYICON]
        MsgLoop --> HistoryPanel[历史面板窗口]
        MsgLoop --> SettingsWin[设置窗口]
    end

    subgraph 后台线程
        DBWriter[数据库写入线程]
        ImgCache[图片缓存处理]
    end

    ClipListener -->|ClipItem| DBWriter
    ClipListener -->|图片数据| ImgCache
    DBWriter --> SQLite[(SQLite 数据库)]
    ImgCache --> DiskCache[本地图片缓存目录]
    HistoryPanel -->|查询| SQLite
    HistoryPanel -->|重新复制| Clipboard[系统剪贴板]

    ConfigMod[配置模块] --> INIFile[config.ini]
    SettingsWin --> ConfigMod
    ConfigMod -->|开机启动| Registry[Windows 注册表]
```

### 线程模型

| 线程 | 职责 | 通信方式 |
|------|------|----------|
| 主线程 | 消息循环、UI 渲染、剪贴板监听、快捷键响应、托盘交互 | Win32 消息队列 |
| 数据库写入线程 | ClipItem 插入、去重检查、自动淘汰 | 线程安全队列 + 条件变量 |
| 图片缓存线程 | 图片数据保存到磁盘、缩略图生成 | 线程安全队列 |

### 进程生命周期

```mermaid
sequenceDiagram
    participant User
    participant WinMain
    participant Mutex
    participant Tray
    participant ClipListener
    participant DB
    participant Config

    WinMain->>Mutex: CreateMutex 检查单实例
    alt 已有实例
        WinMain->>WinMain: 激活已有实例，退出
    else 首次启动
        WinMain->>Config: 加载 config.ini
        WinMain->>DB: 初始化 SQLite
        WinMain->>Tray: 创建托盘图标
        WinMain->>ClipListener: AddClipboardFormatListener
        WinMain->>WinMain: RegisterHotKey
        WinMain->>WinMain: 进入消息循环
    end

    User->>WinMain: 退出程序
    WinMain->>ClipListener: RemoveClipboardFormatListener
    WinMain->>Tray: 移除托盘图标
    WinMain->>DB: 关闭数据库连接
    WinMain->>Mutex: ReleaseMutex
```

## 组件与接口

### 1. AppMain（应用主控）

负责程序入口、单实例检测、子模块初始化和消息循环。

```cpp
class AppMain {
public:
    bool Initialize(HINSTANCE hInstance);
    int Run();       // 消息循环
    void Shutdown(); // 资源释放

private:
    HANDLE hMutex_;
    HWND hMsgWnd_;   // 隐藏消息窗口
    bool CheckSingleInstance();
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
};
```

### 2. ClipboardListener（剪贴板监听）

```cpp
class ClipboardListener {
public:
    bool Start(HWND hWnd);
    void Stop();
    void OnClipboardUpdate();  // 处理 WM_CLIPBOARDUPDATE

    void SetIgnoreNextChange(bool ignore); // 重新复制时设置忽略标志

private:
    HWND hWnd_;
    bool ignoreNext_ = false;

    std::optional<ClipItem> ReadText();
    std::optional<ClipItem> ReadImage();
    bool OpenClipboardWithRetry(HWND hWnd, int maxRetries = 3, int intervalMs = 100);
};
```

### 3. StorageModule（存储模块）

```cpp
class StorageModule {
public:
    bool Initialize(const std::wstring& dbPath);
    void Close();

    bool InsertItem(const ClipItem& item);          // 插入（含去重检查）
    std::vector<ClipItem> Query(const QueryParams& params); // 分页查询
    bool DeleteItem(int64_t id);
    bool ClearAll();                                  // 清空全部（含图片缓存）
    bool UpdateFavorite(int64_t id, bool favorite);
    bool TrimToMaxCount(int maxCount);               // 裁剪到最大条数
    bool IsDuplicate(uint32_t hash);                  // 连续去重检查

private:
    sqlite3* db_ = nullptr;
    std::mutex dbMutex_;
};

struct QueryParams {
    int offset = 0;
    int limit = 50;
    int contentType = -1;    // -1 表示全部
    bool favoriteOnly = false;
    std::wstring keyword;
    int maxTextLength = -1;  // 短文本筛选用
    int minTextLength = -1;  // 长文本筛选用
};
```

### 4. TrayModule（托盘模块）

```cpp
class TrayModule {
public:
    bool Create(HWND hWnd, HICON hIcon);
    void Destroy();
    void OnTrayMessage(WPARAM wParam, LPARAM lParam);

private:
    NOTIFYICONDATA nid_;
    void ShowContextMenu(HWND hWnd);
};
```

### 5. HistoryPanel（历史面板）

```cpp
class HistoryPanel {
public:
    bool Create(HINSTANCE hInstance);
    void Show();   // 淡入显示
    void Hide();
    bool IsVisible() const;

    void RefreshList();
    void SetFilter(FilterType type);  // 分类筛选
    void SetSearchKeyword(const std::wstring& keyword);
    void CopySelectedItem();          // 重新复制选中项

private:
    HWND hWnd_;
    HWND hSearchBox_;
    FilterType currentFilter_ = FilterType::All;
    int selectedIndex_ = -1;
    std::vector<ClipItem> displayItems_;

    void OnPaint(HDC hdc);
    void OnKeyDown(WPARAM vk);
    void OnMouseMove(int x, int y);
    void OnLButtonDown(int x, int y);
    void OnLButtonDblClk(int x, int y);
    void DrawCard(HDC hdc, const ClipItem& item, const RECT& rc, bool hover, bool selected);
};

enum class FilterType {
    All,
    Favorite,
    Image,
    ShortText,
    LongText
};
```

### 6. SettingsWindow（设置窗口）

```cpp
class SettingsWindow {
public:
    bool Create(HINSTANCE hInstance, HWND hParent);
    void Show();
    void Hide();

private:
    HWND hWnd_;
    void OnSave();
    void OnCancel();
    void ApplyTheme(ThemeType theme);
};
```

### 7. ConfigModule（配置模块）

```cpp
class ConfigModule {
public:
    bool Load(const std::wstring& iniPath);
    bool Save();

    // 配置项
    UINT hotKeyModifiers = MOD_CONTROL | MOD_SHIFT;
    UINT hotKeyVk = 'V';
    int maxHistoryCount = 500;
    bool autoStart = false;
    ThemeType theme = ThemeType::Light;
    bool deduplication = true;
    bool autoClosePanel = false;

    // 开机启动
    bool SetAutoStart(bool enable);

private:
    std::wstring iniPath_;
    void WriteIniValue(const std::wstring& section, const std::wstring& key, const std::wstring& value);
    std::wstring ReadIniValue(const std::wstring& section, const std::wstring& key, const std::wstring& defaultValue);
};

enum class ThemeType {
    Light,
    Dark
};
```

### 8. ThemeManager（主题管理）

```cpp
struct ThemeColors {
    COLORREF windowBg;
    COLORREF cardBg;
    COLORREF cardHoverBg;
    COLORREF cardSelectedBg;
    COLORREF cardSelectedBorder;
    COLORREF primaryText;
    COLORREF secondaryText;
    COLORREF accentBlue;      // #4C8DFF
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
```

### 9. DBWriteQueue（数据库写入队列）

```cpp
class DBWriteQueue {
public:
    void Start(StorageModule* storage);
    void Stop();
    void Enqueue(ClipItem item);

private:
    std::queue<ClipItem> queue_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::thread workerThread_;
    bool running_ = false;
    StorageModule* storage_ = nullptr;

    void WorkerLoop();
};
```

## 数据模型

### ClipItem 结构

```cpp
struct ClipItem {
    int64_t id = 0;
    std::wstring contentText;     // 文本内容（图片类型时为空）
    uint32_t contentType = 0;     // 0: 文本, 1: 图片
    std::wstring imagePath;       // 图片缓存路径
    uint64_t createdAt = 0;       // Unix 时间戳（毫秒）
    uint32_t textLength = 0;      // 文本长度
    uint32_t hash = 0;            // 内容哈希值（用于去重）
    bool favorite = false;        // 是否收藏
};
```

### 内容类型枚举

```cpp
enum ContentType : uint32_t {
    CT_TEXT  = 0,
    CT_IMAGE = 1
};
```

### 分类规则

| 分类 | 条件 |
|------|------|
| 收藏 | `favorite == true` |
| 图片 | `contentType == CT_IMAGE` |
| 短文本 | `contentType == CT_TEXT && textLength <= 50` |
| 长文本 | `contentType == CT_TEXT && textLength > 50` |

### SQLite 表结构

```sql
CREATE TABLE IF NOT EXISTS clip_history (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    content_type  INTEGER NOT NULL DEFAULT 0,
    content_text  TEXT,
    image_path    TEXT,
    created_at    INTEGER NOT NULL,
    content_hash  INTEGER NOT NULL,
    favorite      INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX idx_created_at ON clip_history(created_at DESC);
CREATE INDEX idx_content_type ON clip_history(content_type);
CREATE INDEX idx_content_hash ON clip_history(content_hash);
CREATE INDEX idx_favorite ON clip_history(favorite);
```

### 哈希计算策略

- 文本内容：对 `contentText` 的 UTF-16 字节序列计算 CRC32 或 FNV-1a 哈希
- 图片内容：对原始 DIB 数据计算 CRC32 哈希
- 去重逻辑：插入前检查最近一条记录的 `content_hash` 是否与新记录相同，相同则跳过

### 配置文件格式（config.ini）

```ini
[General]
MaxHistoryCount=500
AutoStart=0
Theme=Light
Deduplication=1
AutoClosePanel=0

[HotKey]
Modifiers=6
VirtualKey=86

[Data]
DatabasePath=data\clipboard.db
ImageCachePath=data\images
```

### 文件目录结构

```
ClipboardHistoryTool/
├── ClipboardHistoryTool.exe
├── config.ini
├── data/
│   ├── clipboard.db
│   └── images/
│       ├── img_1234567890.png
│       └── ...
└── icons/
    ├── icon-01.png ~ icon-10.png
    └── app.ico
```


## 正确性属性

*正确性属性是指在系统所有有效执行中都应成立的特征或行为——本质上是对系统应做什么的形式化陈述。属性是人类可读规范与机器可验证正确性保证之间的桥梁。*

### 属性 1：文本记录创建正确性

*对于任意* UTF-16 文本内容，当剪贴板监听模块检测到 CF_UNICODETEXT 格式的剪贴板变化时，创建的 ClipItem 应满足：contentType == CT_TEXT，contentText 与原始剪贴板文本完全一致，textLength 等于文本的实际字符数。

**验证需求：3.2**

### 属性 2：图片记录创建正确性

*对于任意* 有效的 DIB 图片数据，当剪贴板监听模块检测到 CF_DIB 或 CF_BITMAP 格式的剪贴板变化时，创建的 ClipItem 应满足：contentType == CT_IMAGE，imagePath 指向一个实际存在的非空文件。

**验证需求：3.3**

### 属性 3：自身写回忽略

*对于任意* ClipItem 记录，当程序自身执行重新复制操作（ignoreNext 标志为 true）后触发的剪贴板变化通知，监听模块不应创建任何新的 ClipItem 记录，且 ignoreNext 标志应被重置为 false。

**验证需求：3.4**

### 属性 4：记录插入查询 round-trip 与排序不变量

*对于任意* 一组 ClipItem 记录，依次插入数据库后，按默认参数查询返回的列表应：（a）包含所有已插入的记录，（b）按 created_at 严格降序排列。

**验证需求：4.2, 5.4**

### 属性 5：连续去重

*对于任意* 两条具有相同 content_hash 的 ClipItem 记录，连续插入时第二条应被跳过，数据库中该哈希值对应的记录数不应增加。

**验证需求：4.3**

### 属性 6：裁剪保留收藏不变量

*对于任意* 最大历史条数 N 和任意记录集合（包含收藏和非收藏记录），执行裁剪操作后：（a）数据库中的非收藏记录总数不超过 N 减去收藏记录数（或总数不超过 N），（b）所有 favorite == true 的记录均被保留，（c）被删除的记录一定是最早的非收藏记录。

**验证需求：4.4, 9.3, 15.3**

### 属性 7：分类筛选正确性

*对于任意* 记录集合和任意筛选类型（收藏、图片、短文本、长文本），筛选结果中的每条记录都应满足该筛选类型的条件：收藏筛选要求 favorite == true；图片筛选要求 contentType == CT_IMAGE；短文本筛选要求 contentType == CT_TEXT 且 textLength <= 50；长文本筛选要求 contentType == CT_TEXT 且 textLength > 50。

**验证需求：6.3, 6.4, 6.5, 6.6**

### 属性 8：搜索过滤正确性

*对于任意* 关键词和任意记录集合，搜索结果中的每条记录的 content_text 都应包含该关键词（不区分大小写），且原始集合中所有包含该关键词的记录都应出现在搜索结果中。

**验证需求：7.4**

### 属性 9：重新复制 round-trip

*对于任意* 文本类型的 ClipItem，将其内容以 CF_UNICODETEXT 格式写入系统剪贴板后，再以相同格式读取，应得到与原始 contentText 完全一致的文本。*对于任意* 图片类型的 ClipItem，将其缓存图片以 CF_DIB 格式写入系统剪贴板后，读取的数据应为有效的 DIB 图片数据。

**验证需求：8.1, 8.2, 8.3, 8.4**

### 属性 10：收藏状态 round-trip

*对于任意* 数据库中的 ClipItem 记录，执行收藏操作后查询该记录应返回 favorite == true；再执行取消收藏操作后查询该记录应返回 favorite == false。收藏与取消收藏互为逆操作。

**验证需求：9.1, 9.2**

### 属性 11：删除后不可查

*对于任意* 数据库中的 ClipItem 记录，执行删除操作后，以该记录的 id 查询应返回空结果，且数据库总记录数应减少 1。

**验证需求：10.1**

### 属性 12：配置序列化 round-trip

*对于任意* 有效的配置值组合（快捷键、最大历史条数、开机启动开关、主题选择、去重开关、自动关闭面板开关），将其写入 ini 文件后重新加载，所有配置项的值应与写入前完全一致。

**验证需求：11.3, 14.4, 15.1, 15.2**

### 属性 13：快捷键注册失败回退

*对于任意* 快捷键组合，如果 RegisterHotKey 注册失败，当前生效的快捷键应与修改前的快捷键完全一致，不应处于无快捷键可用的状态。

**验证需求：12.3**

### 属性 14：剪贴板打开重试上限

*对于任意* OpenClipboard 失败场景，重试次数不应超过 3 次，且每次重试间隔为 100ms，总阻塞时间不应超过 300ms。

**验证需求：17.1**

### 属性 15：卡片信息格式化完整性

*对于任意* ClipItem 记录，格式化后的卡片显示信息应包含：（a）文本记录显示内容摘要，图片记录显示"[图片]"标识；（b）副标题包含类型标识和字符数（格式如"文本 · 13字"）；（c）时间标签为有效的时间字符串。

**验证需求：18.2**

## 错误处理

### 剪贴板访问错误

| 场景 | 处理策略 |
|------|----------|
| `OpenClipboard` 失败 | 100ms 间隔重试，最多 3 次；仍失败则放弃本次读取，记录日志 |
| `GetClipboardData` 返回 NULL | 关闭剪贴板，记录日志，不创建记录 |
| 剪贴板数据格式不支持 | 静默忽略，不记录日志 |
| `SetClipboardData` 失败（重新复制） | 向用户显示简短错误提示 |

### 数据库错误

| 场景 | 处理策略 |
|------|----------|
| 数据库初始化失败 | 记录错误日志，程序继续运行但不保存历史（降级模式） |
| 插入记录失败 | 记录错误日志，不中断程序，丢弃本条记录 |
| 查询失败 | 返回空列表，记录错误日志 |
| 删除/清空失败 | 向用户显示错误提示 |
| 数据库文件损坏 | 尝试备份后重建数据库 |

### 配置错误

| 场景 | 处理策略 |
|------|----------|
| ini 文件不存在 | 使用默认配置值，首次保存时创建文件 |
| ini 文件格式错误 | 使用默认配置值，记录日志 |
| 配置值超出有效范围 | 使用默认值替代，记录日志 |
| 写入 ini 文件失败 | 向用户显示错误提示，保持内存中的配置不变 |

### 快捷键错误

| 场景 | 处理策略 |
|------|----------|
| `RegisterHotKey` 失败 | 向用户显示错误提示，回退到之前的快捷键设置 |
| 快捷键被其他程序占用 | 提示用户更换快捷键组合 |

### 图片缓存错误

| 场景 | 处理策略 |
|------|----------|
| 图片保存到磁盘失败 | 记录错误日志，不创建该条图片记录 |
| 图片缓存文件丢失 | 卡片显示"[图片已丢失]"占位符 |
| 磁盘空间不足 | 记录错误日志，尝试清理最早的非收藏图片缓存 |

### 资源释放

程序退出时按以下顺序释放资源：
1. `RemoveClipboardFormatListener` — 停止剪贴板监听
2. `UnregisterHotKey` — 注销全局快捷键
3. `Shell_NotifyIcon(NIM_DELETE)` — 移除托盘图标
4. 等待后台线程完成并退出
5. `sqlite3_close` — 关闭数据库连接
6. `ReleaseMutex` — 释放单实例互斥体

## 测试策略

### 双重测试方法

本项目采用单元测试 + 属性测试的双重测试策略，确保全面覆盖。

### 属性测试

- 属性测试库：使用 [RapidCheck](https://github.com/emil-e/rapidcheck)（C++ 属性测试框架）
- 测试框架：Google Test + RapidCheck 集成
- 每个属性测试最少运行 100 次迭代
- 每个属性测试必须以注释标注对应的设计属性编号
- 标注格式：**Feature: clipboard-history-tool, Property {编号}: {属性标题}**

属性测试覆盖范围：

| 属性编号 | 属性标题 | 测试重点 |
|----------|----------|----------|
| P1 | 文本记录创建正确性 | 生成随机 UTF-16 文本，验证 ClipItem 字段正确性 |
| P2 | 图片记录创建正确性 | 生成随机 DIB 数据，验证 ClipItem 字段和文件存在性 |
| P3 | 自身写回忽略 | 随机内容 + ignoreNext 标志，验证不产生新记录 |
| P4 | 记录插入查询 round-trip | 随机生成多条记录，插入后查询验证完整性和排序 |
| P5 | 连续去重 | 生成相同哈希的记录对，验证第二条被跳过 |
| P6 | 裁剪保留收藏不变量 | 随机记录集合 + 随机最大条数，验证裁剪后不变量 |
| P7 | 分类筛选正确性 | 随机记录集合 + 随机筛选类型，验证结果满足条件 |
| P8 | 搜索过滤正确性 | 随机关键词 + 随机记录集合，验证过滤结果 |
| P9 | 重新复制 round-trip | 随机文本/图片内容，写入后读取验证一致性 |
| P10 | 收藏状态 round-trip | 随机记录，收藏/取消收藏后验证状态 |
| P11 | 删除后不可查 | 随机记录，删除后验证查询为空 |
| P12 | 配置序列化 round-trip | 随机配置值组合，写入后读取验证一致性 |
| P13 | 快捷键注册失败回退 | 模拟注册失败，验证回退到旧快捷键 |
| P14 | 剪贴板打开重试上限 | 模拟 OpenClipboard 失败，验证重试次数和时间 |
| P15 | 卡片信息格式化完整性 | 随机 ClipItem，验证格式化输出包含必要信息 |

### 单元测试

单元测试聚焦于具体示例、边界情况和错误条件：

- 数据库初始化：验证表结构正确创建（需求 4.1）
- 清空历史：验证清空后查询返回空列表（需求 10.2）
- Esc 关闭面板：验证按 Esc 后面板隐藏且程序不退出（需求 5.6）
- 设置取消：验证取消操作不保存修改（需求 11.4）
- 快捷键注册：验证 RegisterHotKey 调用参数正确（需求 12.2）
- 开机启动注册表操作：验证注册表键值正确写入和删除（需求 13.1, 13.2）
- 不支持的剪贴板格式：验证静默忽略（需求 3.5）
- 数据库写入失败：验证程序不崩溃（需求 4.5）
- 单实例检测：验证 CreateMutex 返回已存在时的行为（需求 1.1）

### 测试目录结构

```
tests/
├── test_storage.cpp        // StorageModule 属性测试 + 单元测试
├── test_config.cpp         // ConfigModule 属性测试 + 单元测试
├── test_clipboard.cpp      // ClipboardListener 属性测试 + 单元测试
├── test_filter.cpp         // 分类筛选和搜索属性测试
├── test_format.cpp         // 卡片格式化属性测试
└── test_hotkey.cpp         // 快捷键相关测试
```

### 每个属性测试必须遵循的格式

```cpp
// Feature: clipboard-history-tool, Property 4: 记录插入查询 round-trip 与排序不变量
RC_GTEST_PROP(StorageTest, InsertQueryRoundTrip, ()) {
    // 生成随机 ClipItem 列表
    auto items = *rc::gen::container<std::vector<ClipItem>>(rc::gen::arbitrary<ClipItem>());
    // 依次插入
    for (const auto& item : items) {
        storage.InsertItem(item);
    }
    // 查询并验证降序排列
    auto results = storage.Query({});
    for (size_t i = 1; i < results.size(); ++i) {
        RC_ASSERT(results[i - 1].createdAt >= results[i].createdAt);
    }
}
```
