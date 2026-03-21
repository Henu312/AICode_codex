# 实现计划：剪贴板历史工具

## 概述

基于 C++ + Win32 API + SQLite 技术栈，按照从基础骨架到完整功能的渐进式顺序实现 Windows 剪贴板历史工具。每个任务构建在前一个任务之上，确保代码始终可编译运行。测试使用 Google Test + RapidCheck。

## 任务列表

- [x] 1. 搭建项目骨架与应用主控
  - [x] 1.1 创建 Visual Studio 项目结构和 CMakeLists.txt
    - 创建 `src/`、`include/`、`tests/`、`data/`、`icons/` 目录
    - 配置 CMake 构建，引入 SQLite（amalgamation）、Google Test、RapidCheck 依赖
    - 配置 MSVC 编译选项（C++17、Unicode 字符集）
    - _需求：技术选型_

  - [x] 1.2 实现 AppMain 类：WinMain 入口、单实例检测、消息循环
    - 实现 `AppMain::Initialize()`：CreateMutex 单实例检测，创建隐藏消息窗口，注册窗口类
    - 实现 `AppMain::CheckSingleInstance()`：检测已有实例时激活并退出
    - 实现 `AppMain::Run()`：GetMessage / TranslateMessage / DispatchMessage 消息循环
    - 实现 `AppMain::Shutdown()`：按顺序释放资源（监听→托盘→数据库→互斥体）
    - 实现 `WndProc` 静态回调，分发 WM_CLIPBOARDUPDATE、WM_HOTKEY、自定义托盘消息
    - _需求：1.1, 1.2, 17.2_

  - [x] 1.3 实现 TrayModule：托盘图标创建与右键菜单
    - 实现 `TrayModule::Create()`：Shell_NotifyIcon 创建托盘图标
    - 实现 `TrayModule::Destroy()`：NIM_DELETE 移除托盘图标
    - 实现 `TrayModule::OnTrayMessage()`：处理左键单击（打开面板）和右键单击（显示菜单）
    - 实现 `ShowContextMenu()`：包含打开历史面板、暂停监听、清空历史、打开设置、退出程序菜单项
    - _需求：2.1, 2.2, 2.3, 2.4_

- [x] 2. 检查点 - 确保项目可编译运行
  - 确保项目可编译，WinMain 启动后托盘图标正常显示，右键菜单可弹出，Esc 退出正常。如有问题请向用户确认。

- [x] 3. 实现配置模块与主题管理
  - [x] 3.1 实现 ConfigModule：ini 配置文件读写
    - 实现 `ConfigModule::Load()`：使用 GetPrivateProfileString 读取 ini 文件
    - 实现 `ConfigModule::Save()`：使用 WritePrivateProfileString 写入 ini 文件
    - 处理 ini 文件不存在时使用默认值，格式错误时回退默认值
    - 配置项包括：快捷键（Modifiers + VirtualKey）、最大历史条数、开机启动、主题、去重开关、自动关闭面板
    - _需求：15.1, 15.2_

  - [ ]* 3.2 编写属性测试：配置序列化 round-trip
    - **属性 P12：配置序列化 round-trip**
    - 随机生成有效配置值组合，写入 ini 后重新加载，验证所有配置项值一致
    - **验证需求：11.3, 14.4, 15.1, 15.2**

  - [x] 3.3 实现 ThemeManager：白天/黑夜双主题配色
    - 定义 ThemeColors 结构体，包含窗口背景、卡片背景、悬停色、选中色、文字色、强调蓝等颜色值
    - 实现 LightTheme 和 DarkTheme 两套静态配色常量
    - 实现 `GetColors(ThemeType)` 静态方法
    - _需求：14.1, 14.2_

  - [x] 3.4 实现 ConfigModule::SetAutoStart()：开机启动注册表操作
    - 开启时写入 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`
    - 关闭时删除对应注册表键值
    - _需求：13.1, 13.2_

- [x] 4. 实现存储模块
  - [x] 4.1 实现 StorageModule：SQLite 初始化与建表
    - 实现 `StorageModule::Initialize()`：打开/创建 SQLite 数据库文件
    - 创建 clip_history 表（id, content_type, content_text, image_path, created_at, content_hash, favorite）
    - 创建索引：idx_created_at, idx_content_type, idx_content_hash, idx_favorite
    - _需求：4.1_

  - [x] 4.2 实现 StorageModule CRUD 操作
    - 实现 `InsertItem()`：插入记录，含去重检查（IsDuplicate 比较最近一条 hash）
    - 实现 `Query()`：按 QueryParams 分页查询，支持类型筛选、收藏筛选、关键词搜索、文本长度范围
    - 实现 `DeleteItem()`：按 id 删除单条记录
    - 实现 `ClearAll()`：清空全部记录并清理图片缓存
    - 实现 `UpdateFavorite()`：更新收藏状态
    - 实现 `TrimToMaxCount()`：裁剪到最大条数，保留收藏记录，删除最早的非收藏记录
    - _需求：4.2, 4.3, 4.4, 9.1, 9.2, 9.3, 10.1, 10.2, 15.3_

  - [ ]* 4.3 编写属性测试：记录插入查询 round-trip 与排序不变量
    - **属性 P4：记录插入查询 round-trip 与排序不变量**
    - 随机生成多条 ClipItem，依次插入后查询，验证完整性和 created_at 降序排列
    - **验证需求：4.2, 5.4**

  - [ ]* 4.4 编写属性测试：连续去重
    - **属性 P5：连续去重**
    - 生成相同 hash 的记录对，连续插入，验证第二条被跳过
    - **验证需求：4.3**

  - [ ]* 4.5 编写属性测试：裁剪保留收藏不变量
    - **属性 P6：裁剪保留收藏不变量**
    - 随机记录集合 + 随机最大条数，执行裁剪后验证：非收藏记录总数不超过上限，所有收藏记录保留，被删除的是最早的非收藏记录
    - **验证需求：4.4, 9.3, 15.3**

  - [ ]* 4.6 编写属性测试：收藏状态 round-trip
    - **属性 P10：收藏状态 round-trip**
    - 随机记录，执行收藏后查询验证 favorite==true，取消收藏后验证 favorite==false
    - **验证需求：9.1, 9.2**

  - [ ]* 4.7 编写属性测试：删除后不可查
    - **属性 P11：删除后不可查**
    - 随机记录，删除后以 id 查询验证返回空，总记录数减少 1
    - **验证需求：10.1**

  - [x] 4.8 实现 DBWriteQueue：后台数据库写入线程
    - 实现线程安全队列（std::queue + std::mutex + std::condition_variable）
    - 实现 `Start()`：启动工作线程
    - 实现 `Stop()`：通知线程退出并等待 join
    - 实现 `Enqueue()`：将 ClipItem 入队
    - 实现 `WorkerLoop()`：循环取出队列中的 ClipItem 调用 StorageModule::InsertItem
    - _需求：4.2, 4.5_

- [x] 5. 检查点 - 确保存储模块功能正确
  - 确保所有测试通过，数据库 CRUD 操作正常，后台写入线程稳定。如有问题请向用户确认。

- [x] 6. 实现剪贴板监听模块
  - [x] 6.1 实现 ClipboardListener：注册监听与文本读取
    - 实现 `Start()`：调用 AddClipboardFormatListener 注册监听
    - 实现 `Stop()`：调用 RemoveClipboardFormatListener 注销监听
    - 实现 `OnClipboardUpdate()`：判断剪贴板格式，分发到 ReadText / ReadImage
    - 实现 `ReadText()`：OpenClipboard → GetClipboardData(CF_UNICODETEXT) → 构建 ClipItem（contentType=CT_TEXT, 计算 hash, textLength）→ CloseClipboard
    - 实现 `OpenClipboardWithRetry()`：最多重试 3 次，间隔 100ms
    - _需求：3.1, 3.2, 3.5, 17.1_

  - [x] 6.2 实现 ClipboardListener：图片读取与缓存
    - 实现 `ReadImage()`：OpenClipboard → GetClipboardData(CF_DIB/CF_BITMAP) → 保存图片到 data/images/ 目录 → 构建 ClipItem（contentType=CT_IMAGE, imagePath, 计算 hash）→ CloseClipboard
    - _需求：3.3_

  - [x] 6.3 实现自身写回忽略机制
    - 实现 `SetIgnoreNextChange(true)`：重新复制前调用
    - 在 `OnClipboardUpdate()` 中检查 ignoreNext_ 标志，为 true 时跳过处理并重置为 false
    - _需求：3.4_

  - [ ]* 6.4 编写属性测试：文本记录创建正确性
    - **属性 P1：文本记录创建正确性**
    - 随机生成 UTF-16 文本，验证创建的 ClipItem 字段：contentType==CT_TEXT, contentText 一致, textLength 正确
    - **验证需求：3.2**

  - [ ]* 6.5 编写属性测试：图片记录创建正确性
    - **属性 P2：图片记录创建正确性**
    - 随机生成有效 DIB 图片数据，验证创建的 ClipItem 字段：contentType==CT_IMAGE, imagePath 指向实际存在的非空文件
    - **验证需求：3.3**

  - [ ]* 6.6 编写属性测试：自身写回忽略
    - **属性 P3：自身写回忽略**
    - 随机内容 + ignoreNext=true，验证不产生新记录，标志重置为 false
    - **验证需求：3.4**

  - [ ]* 6.7 编写属性测试：剪贴板打开重试上限
    - **属性 P14：剪贴板打开重试上限**
    - 模拟 OpenClipboard 失败，验证重试次数不超过 3 次，总阻塞时间不超过 300ms
    - **验证需求：17.1**

- [x] 7. 串联监听与存储：将 ClipboardListener 接入 DBWriteQueue
  - 在 AppMain::Initialize 中初始化 ConfigModule → StorageModule → DBWriteQueue → ClipboardListener → TrayModule
  - 在 ClipboardListener::OnClipboardUpdate 中将新建的 ClipItem 通过 DBWriteQueue::Enqueue 入队
  - 在 AppMain::Shutdown 中按正确顺序停止各模块
  - 注册全局快捷键 RegisterHotKey（使用 ConfigModule 中的快捷键配置）
  - _需求：3.1, 4.2, 5.1, 17.2_

- [x] 8. 检查点 - 确保监听与存储链路打通
  - 确保复制文本后数据库中出现新记录，去重生效，快捷键注册成功。如有问题请向用户确认。

- [ ] 9. 实现历史面板窗口
  - [x] 9.1 实现 HistoryPanel 窗口创建与三段式布局
    - 注册窗口类，创建 760×520 圆角窗口（WS_EX_LAYERED + SetLayeredWindowAttributes 实现圆角和淡入）
    - 实现三段式布局：顶部图标区（5 个图标 + 设置按钮）、搜索栏、历史列表区
    - 实现 `Show()`：AnimateWindow 淡入显示
    - 实现 `Hide()`：隐藏窗口
    - 实现 Esc 键关闭面板（WM_KEYDOWN 处理 VK_ESCAPE）
    - _需求：5.1, 5.2, 5.3, 5.6, 6.1, 6.2_

  - [x] 9.2 实现顶部图标区与搜索框
    - 绘制 5 个图标按钮（收藏、图片、短文本、长文本、搜索），加载 icons/ 目录中的图标资源
    - 绘制右侧设置按钮
    - 实现搜索框：高度 40px、圆角 8-10px、占位文字"搜索"、常态浅背景蓝色细边框、聚焦蓝色高亮边框
    - 实现图标点击事件：设置 FilterType 并调用 RefreshList
    - 实现搜索图标点击：激活搜索框焦点
    - 实现设置按钮点击：打开 SettingsWindow
    - _需求：6.1, 6.2, 6.3, 6.4, 6.5, 6.6, 6.7, 6.8, 7.1, 7.2, 7.3_

  - [x] 9.3 实现历史列表卡片绘制与滚动
    - 实现 `DrawCard()`：绘制单张卡片（72-88px 高度、圆角 14px、间距 8px）
    - 卡片内容：左侧蓝色小圆点、中间标题文本（文本摘要或"[图片]"）、下方副标题（"文本 · N字"）、右侧时间标签
    - 实现列表滚动（WM_MOUSEWHEEL）
    - 实现底部快捷键提示栏：Enter 复制、Delete 删除、Esc 关闭
    - _需求：5.4, 5.5, 18.1, 18.2_

  - [x] 9.4 实现卡片交互：悬停、选中、键盘导航
    - 实现 `OnMouseMove()`：悬停时卡片背景变亮，鼠标切换手型指针
    - 实现 `OnLButtonDown()`：点击选中卡片，显示浅蓝灰底色 + 蓝色细边框
    - 实现 `OnKeyDown()`：上下箭头键导航选中项
    - _需求：16.2, 16.3_

  - [x] 9.5 实现分类筛选与搜索过滤
    - 实现 `SetFilter()`：根据 FilterType 构建 QueryParams 调用 StorageModule::Query
    - 实现 `SetSearchKeyword()`：实时过滤，将关键词传入 QueryParams.keyword
    - 实现 `RefreshList()`：重新查询并刷新列表显示
    - _需求：6.3, 6.4, 6.5, 6.6, 7.4_

  - [ ]* 9.6 编写属性测试：分类筛选正确性
    - **属性 P7：分类筛选正确性**
    - 随机记录集合 + 随机筛选类型，验证结果中每条记录满足筛选条件
    - **验证需求：6.3, 6.4, 6.5, 6.6**

  - [ ]* 9.7 编写属性测试：搜索过滤正确性
    - **属性 P8：搜索过滤正确性**
    - 随机关键词 + 随机记录集合，验证搜索结果中每条记录的 content_text 包含关键词
    - **验证需求：7.4**

  - [ ]* 9.8 编写属性测试：卡片信息格式化完整性
    - **属性 P15：卡片信息格式化完整性**
    - 随机 ClipItem，验证格式化输出包含：内容摘要或"[图片]"、副标题含类型和字数、有效时间字符串
    - **验证需求：18.2**

  - [x] 9.9 实现主题感知渲染
    - 在 OnPaint 中根据 ThemeManager::GetColors(currentTheme) 获取配色
    - 白天模式：浅白背景、米黄图标
    - 黑夜模式：暗灰背景、暗灰图标，确保文字清晰可读
    - _需求：14.1, 14.2, 18.3, 18.4_

- [ ] 10. 实现重新复制与删除操作
  - [x] 10.1 实现重新复制功能
    - 实现 `CopySelectedItem()`：双击或 Enter 触发
    - 文本记录：SetClipboardData(CF_UNICODETEXT) 写入剪贴板
    - 图片记录：从缓存路径加载图片，SetClipboardData(CF_DIB) 写入剪贴板
    - 写入前调用 ClipboardListener::SetIgnoreNextChange(true)
    - _需求：8.1, 8.2, 8.3, 8.4_

  - [ ]* 10.2 编写属性测试：重新复制 round-trip
    - **属性 P9：重新复制 round-trip**
    - 随机文本内容，写入剪贴板后读取，验证与原始内容一致
    - **验证需求：8.1, 8.2, 8.3, 8.4**

  - [x] 10.3 实现删除功能
    - Delete 键删除选中记录：调用 StorageModule::DeleteItem 并刷新列表
    - 托盘菜单/设置窗口"清空历史"：调用 StorageModule::ClearAll 并刷新列表
    - _需求：10.1, 10.2_

- [x] 11. 检查点 - 确保历史面板核心功能完整
  - 确保面板显示、筛选、搜索、重新复制、删除功能正常，所有测试通过。如有问题请向用户确认。

- [x] 12. 实现设置窗口
  - [x] 12.1 实现 SettingsWindow 窗口创建与布局
    - 创建独立小窗口，淡入动画显示
    - 分组布局：通用（开机启动开关、最大历史条数输入框、白天/黑夜主题下拉）、快捷键（修饰键组合选择 + 主键选择）、数据（清空历史按钮、数据库位置显示）
    - 实现保存按钮和取消按钮
    - Esc 键关闭设置窗口（不保存修改）
    - 打开设置窗口时历史面板保持可见
    - _需求：11.1, 11.2, 11.4, 11.5_

  - [x] 12.2 实现设置保存逻辑
    - 保存时调用 ConfigModule::Save() 写入 ini 文件
    - 最大历史条数修改后立即调用 StorageModule::TrimToMaxCount
    - 主题切换后通知 HistoryPanel 和 SettingsWindow 重绘
    - 开机启动修改后调用 ConfigModule::SetAutoStart
    - _需求：11.3, 14.3, 15.3_

  - [x] 12.3 实现快捷键自定义与注册
    - 提供修饰键组合选择（Ctrl、Alt、Ctrl+Shift）和主键选择（A-Z、F1-F12）
    - 保存时先 UnregisterHotKey 注销旧快捷键，再 RegisterHotKey 注册新快捷键
    - 注册失败时显示错误提示，回退到之前的快捷键设置
    - _需求：12.1, 12.2, 12.3_

  - [x]* 12.4 编写属性测试：快捷键注册失败回退
    - **属性 P13：快捷键注册失败回退**
    - 模拟 RegisterHotKey 失败，验证当前生效快捷键与修改前一致
    - **验证需求：12.3**

  - [x] 12.5 实现设置窗口主题感知
    - 根据当前主题渲染设置窗口
    - 黑夜模式下确保所有文字和控件内容清晰可读
    - _需求：14.3, 14.5_

- [x] 13. 最终检查点 - 确保所有功能完整且测试通过
  - 确保所有模块串联正常，全部测试通过，白天/黑夜主题切换正确，快捷键自定义生效，开机启动注册表操作正确。如有问题请向用户确认。

## 备注

- 标记 `*` 的子任务为可选测试任务，可跳过以加速 MVP 开发
- 每个任务引用了具体的需求编号，确保需求可追溯
- 检查点任务用于阶段性验证，确保增量开发的稳定性
- 属性测试验证设计文档中定义的 15 个正确性属性（P1-P15）
- 单元测试和属性测试均使用 Google Test + RapidCheck 框架
