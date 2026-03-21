# 需求文档

## 简介

本项目为一个运行在 Windows 系统上的剪贴板历史工具，采用 C++ + Win32 API + SQLite 技术栈实现。程序以单进程常驻系统托盘的形式运行，通过全局快捷键呼出历史面板，支持文本和图片两种剪贴板内容的历史记录、分类筛选、收藏管理、搜索以及白天/黑夜双主题切换。界面布局以用户提供的原型图为最高优先级。

## 术语表

- **Clipboard_History_Tool**：本项目的剪贴板历史工具程序主体
- **Clipboard_Listener**：剪贴板监听模块，负责注册系统剪贴板监听并读取剪贴板内容
- **Storage_Module**：存储模块，负责 SQLite 数据库的初始化、读写和维护
- **History_Panel**：历史面板，通过快捷键呼出的主界面窗口，展示剪贴板历史记录列表
- **Settings_Window**：设置窗口，独立的配置界面，用于修改程序各项设置
- **Tray_Module**：托盘模块，负责系统托盘图标的创建和交互
- **Config_Module**：配置模块，负责用户配置的加载、保存和持久化
- **ClipItem**：剪贴板记录数据结构，包含 id、内容、类型、时间戳、收藏状态等字段
- **短文本**：文本长度小于等于 50 个字符的文本记录
- **长文本**：文本长度大于 50 个字符的文本记录
- **内容哈希值**：基于剪贴板内容计算的哈希值，用于去重判断

## 需求

### 需求 1：单实例运行

**用户故事：** 作为用户，我希望程序在系统中只运行一个实例，以避免资源浪费和行为冲突。

#### 验收标准

1. WHEN Clipboard_History_Tool 启动时检测到已有实例正在运行, THE Clipboard_History_Tool SHALL 放弃创建新进程并激活已有实例的托盘逻辑
2. THE Clipboard_History_Tool SHALL 通过 CreateMutex 创建命名互斥体来实现单实例检测

### 需求 2：后台常驻托盘

**用户故事：** 作为用户，我希望程序启动后常驻系统托盘，不占用任务栏空间，并能通过托盘图标进行基本操作。

#### 验收标准

1. WHEN Clipboard_History_Tool 启动完成, THE Tray_Module SHALL 在系统托盘区域创建一个托盘图标
2. WHEN 用户左键单击托盘图标, THE Tray_Module SHALL 打开 History_Panel
3. WHEN 用户右键单击托盘图标, THE Tray_Module SHALL 显示包含以下菜单项的右键菜单：打开历史面板、暂停监听、清空历史、打开设置、退出程序
4. WHEN 用户选择托盘菜单中的"退出程序", THE Clipboard_History_Tool SHALL 安全释放所有资源并终止进程

### 需求 3：剪贴板监听

**用户故事：** 作为用户，我希望程序能自动监听系统剪贴板变化，将复制的文本和图片保存为历史记录。

#### 验收标准

1. WHEN Clipboard_History_Tool 启动完成, THE Clipboard_Listener SHALL 通过 AddClipboardFormatListener 注册系统剪贴板变化监听
2. WHEN 系统剪贴板内容发生变化且格式为 CF_UNICODETEXT, THE Clipboard_Listener SHALL 读取文本内容并创建一条类型为文本的 ClipItem 记录
3. WHEN 系统剪贴板内容发生变化且格式为 CF_DIB 或 CF_BITMAP, THE Clipboard_Listener SHALL 读取图片数据、将图片缓存到本地文件并创建一条类型为图片的 ClipItem 记录
4. WHEN Clipboard_History_Tool 自身执行重新复制操作将内容写回剪贴板, THE Clipboard_Listener SHALL 忽略该次剪贴板变化通知，不创建重复记录
5. WHEN 系统剪贴板内容的格式不属于 CF_UNICODETEXT、CF_DIB 或 CF_BITMAP, THE Clipboard_Listener SHALL 忽略该次变化不做任何处理

### 需求 4：数据持久化存储

**用户故事：** 作为用户，我希望剪贴板历史记录能持久化保存在本地，程序重启后历史记录不丢失。

#### 验收标准

1. WHEN Clipboard_History_Tool 首次启动, THE Storage_Module SHALL 初始化 SQLite 数据库并创建包含 id、content_type、content_text、image_path、created_at、content_hash、favorite 字段的历史记录表
2. WHEN Clipboard_Listener 创建一条新的 ClipItem 记录, THE Storage_Module SHALL 将该记录插入数据库并按 created_at 降序存储
3. WHEN 插入新记录前检测到数据库中已存在相同内容哈希值的最近一条记录, THE Storage_Module SHALL 跳过本次插入以实现连续去重
4. WHEN 数据库中的记录总数超过用户配置的最大历史条数, THE Storage_Module SHALL 自动删除最早的非收藏记录直到总数不超过上限
5. IF 数据库写入操作失败, THEN THE Clipboard_History_Tool SHALL 记录错误日志并继续正常运行，不中断程序

### 需求 5：历史面板显示

**用户故事：** 作为用户，我希望通过快捷键快速呼出一个历史面板，以列表形式浏览和操作剪贴板历史记录。

#### 验收标准

1. WHEN 用户按下已注册的全局快捷键（默认为 Ctrl+Shift+V）, THE History_Panel SHALL 在屏幕上显示并带有淡入动画效果
2. THE History_Panel SHALL 采用三段式布局：顶部图标区含设置按钮、中上搜索栏、中部历史列表
3. THE History_Panel SHALL 以宽度约 760px、高度约 520px、圆角 20px、内边距 16px 的尺寸显示
4. THE History_Panel SHALL 按 created_at 降序以卡片列表形式展示历史记录，每张卡片包含左侧蓝色小圆点、中间标题文本、下方副标题（格式如"文本 · 13字"）和右侧时间标签
5. THE History_Panel SHALL 在底部显示快捷键提示：Enter 复制、Delete 删除、Esc 关闭
6. WHEN 用户按下 Esc 键, THE History_Panel SHALL 立即关闭面板但不退出程序

### 需求 6：顶部图标区

**用户故事：** 作为用户，我希望历史面板顶部提供分类图标入口，方便快速筛选不同类型的记录。

#### 验收标准

1. THE History_Panel SHALL 在顶部左侧依次显示 5 个纯图标按钮，顺序为：收藏、图片、短文本、长文本、搜索
2. THE History_Panel SHALL 在顶部右侧显示一个白色"设置"按钮
3. WHEN 用户点击收藏图标, THE History_Panel SHALL 仅显示 favorite 字段为 true 的记录
4. WHEN 用户点击图片图标, THE History_Panel SHALL 仅显示 content_type 为图片类型的记录
5. WHEN 用户点击短文本图标, THE History_Panel SHALL 仅显示 content_type 为文本类型且 textLength 小于等于 50 的记录
6. WHEN 用户点击长文本图标, THE History_Panel SHALL 仅显示 content_type 为文本类型且 textLength 大于 50 的记录
7. WHEN 用户点击搜索图标, THE History_Panel SHALL 激活搜索框并将输入焦点移至搜索框
8. WHEN 用户点击设置按钮, THE History_Panel SHALL 打开 Settings_Window

### 需求 7：搜索功能

**用户故事：** 作为用户，我希望能在历史面板中搜索特定的剪贴板记录，快速找到需要的内容。

#### 验收标准

1. THE History_Panel SHALL 在顶部图标区下方显示一个高度约 40px、圆角 8-10px 的搜索框，占位文字为"搜索"
2. WHEN 搜索框处于常态, THE History_Panel SHALL 以浅背景加蓝色细边框样式显示搜索框
3. WHEN 搜索框获得输入焦点, THE History_Panel SHALL 以更明显的蓝色高亮边框样式显示搜索框
4. WHEN 用户在搜索框中输入关键词, THE History_Panel SHALL 实时过滤历史列表，仅显示 content_text 中包含该关键词的记录

### 需求 8：重新复制

**用户故事：** 作为用户，我希望能从历史记录中选择一条内容重新复制到系统剪贴板，方便粘贴使用。

#### 验收标准

1. WHEN 用户在历史列表中双击一条记录, THE History_Panel SHALL 将该记录的内容写入系统剪贴板
2. WHEN 用户在历史列表中选中一条记录并按下 Enter 键, THE History_Panel SHALL 将该记录的内容写入系统剪贴板
3. WHEN 重新复制的记录类型为文本, THE History_Panel SHALL 以 CF_UNICODETEXT 格式写入系统剪贴板
4. WHEN 重新复制的记录类型为图片, THE History_Panel SHALL 从缓存路径加载图片并以 CF_DIB 格式写入系统剪贴板

### 需求 9：收藏管理

**用户故事：** 作为用户，我希望能收藏重要的剪贴板记录，防止被自动淘汰，并能快速查看所有收藏内容。

#### 验收标准

1. WHEN 用户对一条未收藏的记录执行收藏操作, THE Storage_Module SHALL 将该记录的 favorite 字段更新为 true 并持久化到数据库
2. WHEN 用户对一条已收藏的记录执行取消收藏操作, THE Storage_Module SHALL 将该记录的 favorite 字段更新为 false 并持久化到数据库
3. WHEN Storage_Module 执行自动淘汰旧记录, THE Storage_Module SHALL 跳过 favorite 为 true 的记录，仅淘汰非收藏记录

### 需求 10：删除记录

**用户故事：** 作为用户，我希望能删除不需要的历史记录，包括单条删除和清空全部。

#### 验收标准

1. WHEN 用户在历史列表中选中一条记录并按下 Delete 键, THE Storage_Module SHALL 从数据库中删除该条记录，且 History_Panel 立即从列表中移除该条目
2. WHEN 用户通过托盘菜单或设置窗口选择"清空历史", THE Storage_Module SHALL 删除数据库中所有历史记录并清理关联的图片缓存文件

### 需求 11：设置窗口

**用户故事：** 作为用户，我希望有一个独立的设置窗口，方便修改程序的各项配置。

#### 验收标准

1. WHEN 用户打开 Settings_Window, THE Settings_Window SHALL 以独立小窗口形式显示，并带有淡入动画效果
2. THE Settings_Window SHALL 提供以下设置项分组：通用（开机启动开关、最大历史条数、白天/黑夜主题切换）、快捷键（呼出历史面板快捷键配置）、数据（清空历史按钮、数据库位置显示）
3. WHEN 用户修改设置并点击保存, THE Config_Module SHALL 将所有修改写入本地配置文件并立即生效
4. WHEN 用户点击取消或按下 Esc 键, THE Settings_Window SHALL 放弃未保存的修改并关闭窗口
5. WHILE Settings_Window 处于打开状态, THE History_Panel SHALL 保持可见状态，避免因打开设置窗口而误关闭历史面板

### 需求 12：快捷键自定义

**用户故事：** 作为用户，我希望能自定义呼出历史面板的全局快捷键，以适应个人使用习惯。

#### 验收标准

1. THE Settings_Window SHALL 提供修饰键组合选择（支持 Ctrl、Alt、Ctrl+Shift）和主键选择（支持 A-Z、F1-F12）
2. WHEN 用户保存新的快捷键设置, THE Clipboard_History_Tool SHALL 注销旧的全局快捷键并使用 RegisterHotKey 注册新的快捷键组合
3. IF 新快捷键注册失败, THEN THE Clipboard_History_Tool SHALL 向用户显示明确的错误提示并自动回退到之前的快捷键设置

### 需求 13：开机启动

**用户故事：** 作为用户，我希望能设置程序开机自动启动，无需每次手动打开。

#### 验收标准

1. WHEN 用户在 Settings_Window 中开启"开机启动"开关, THE Config_Module SHALL 在 Windows 注册表 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 中写入程序启动项，修改立即生效
2. WHEN 用户在 Settings_Window 中关闭"开机启动"开关, THE Config_Module SHALL 从 Windows 注册表中删除对应的启动项，修改立即生效

### 需求 14：白天/黑夜主题

**用户故事：** 作为用户，我希望程序支持白天和黑夜两套主题，并能在设置中切换，切换后所有窗口同步生效。

#### 验收标准

1. WHILE 当前主题为白天模式, THE History_Panel 和 Settings_Window SHALL 使用浅白色窗口背景和米黄色图标配色
2. WHILE 当前主题为黑夜模式, THE History_Panel 和 Settings_Window SHALL 使用暗灰色窗口背景和暗灰色图标配色
3. WHEN 用户在 Settings_Window 中切换主题, THE History_Panel 和 Settings_Window SHALL 同步更新为新主题的配色方案
4. THE Config_Module SHALL 将用户选择的主题持久化保存到配置文件，下次启动时自动加载上次选择的主题
5. WHILE 当前主题为黑夜模式, THE Settings_Window SHALL 确保所有文字和控件内容在暗色背景上清晰可读

### 需求 15：配置持久化

**用户故事：** 作为用户，我希望程序的所有配置在修改后能持久化保存，下次启动时自动恢复。

#### 验收标准

1. THE Config_Module SHALL 使用 ini 文件格式保存以下配置项：快捷键组合、最大历史条数、开机启动开关、白天/黑夜主题选择、去重开关、自动关闭面板开关
2. WHEN Clipboard_History_Tool 启动, THE Config_Module SHALL 从本地 ini 配置文件加载所有配置项并应用
3. WHEN 用户修改最大历史条数并保存, THE Storage_Module SHALL 立即检查当前记录总数，若超出新上限则裁剪最早的非收藏记录

### 需求 16：交互体验

**用户故事：** 作为用户，我希望程序的交互体验流畅自然，包括动画效果和视觉反馈。

#### 验收标准

1. WHEN History_Panel 或 Settings_Window 打开, THE Clipboard_History_Tool SHALL 以淡入动画效果显示窗口
2. WHEN 用户鼠标悬停在历史列表的卡片上, THE History_Panel SHALL 将该卡片背景色变为稍亮的悬停色，并将鼠标光标切换为手型指针
3. WHEN 用户选中历史列表中的一条记录, THE History_Panel SHALL 将该卡片显示为浅蓝灰底色加蓝色细边框的选中样式

### 需求 17：剪贴板访问异常处理

**用户故事：** 作为用户，我希望程序在剪贴板被其他程序占用时能稳定运行，不会崩溃或丢失数据。

#### 验收标准

1. IF OpenClipboard 调用失败, THEN THE Clipboard_Listener SHALL 在 100ms 间隔内最多重试 3 次，若仍失败则放弃本次读取并记录日志
2. WHEN Clipboard_History_Tool 退出, THE Clipboard_History_Tool SHALL 依次释放剪贴板监听、托盘图标和数据库连接资源

### 需求 18：历史列表卡片样式

**用户故事：** 作为用户，我希望历史列表中的每条记录以美观的卡片形式展示，信息清晰易读。

#### 验收标准

1. THE History_Panel SHALL 以高度 72-88px、圆角 14px、间距 8px 的卡片样式展示每条历史记录
2. THE History_Panel SHALL 在每张卡片中显示：左侧蓝色小圆点指示器、中间区域的标题文本（文本记录显示内容摘要，图片记录显示"[图片]"标识）、下方副标题（格式为"类型 · N字"）、右侧时间标签
3. WHILE 当前主题为白天模式, THE History_Panel SHALL 使用白色或浅白色作为卡片默认背景色
4. WHILE 当前主题为黑夜模式, THE History_Panel SHALL 使用暗灰色作为卡片默认背景色并确保文字清晰可读
