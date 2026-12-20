# ClickFlow 连点器

基于 Windows 原生 API（C++17 / Win32 / GDI+）实现的桌面自动化工具：把「点击、移动、按键、输入文本、延时」编排成步骤列表，按顺序循环执行。单个 `ClickFlow.exe`，无任何第三方运行时依赖。

![ClickFlow 界面](docs/screenshot-steps.png)

## 功能特性

- **7 种步骤类型**：左键单击、左键双击、右键单击、移动鼠标、键盘按键、输入文本、延时。
- **按序循环**：每步可设置「完成后等待（毫秒）」；全局可设置循环次数（0 = 无限循环）、轮次间隔、启动倒计时、启动时最小化窗口。
- **真实输入注入**：基于 `SendInput`，支持多显示器 / 高 DPI 的绝对坐标移动、组合键、命名键、Unicode 文本（中文、Emoji、换行）。
- **坐标拾取**：选中步骤后点击「拾取坐标」，3 秒倒计时结束记录鼠标位置；或随时按 `F7` 立即记录。
- **全局热键**：`F6` 开始 / 停止，`F7` 拾取坐标，`F8` 立即停止（运行中随时可中断等待与输入）。
- **自动保存**：每次修改自动（防抖）保存到 `%APPDATA%\ClickFlow\config.ini`，重启后恢复；原子写入避免配置损坏。
- **现代界面**：Per-Monitor V2 高 DPI 感知、自绘圆角按钮与卡片、步骤列表自绘（斑马纹 / 选中高亮 / 状态圆点）、实时「执行预览」、顶部状态栏。
- **输入校验**：步骤参数越界自动规范到合法范围，运行前校验所有启用步骤（坐标、按键表达式、文本长度、延时上限等）。

## 快速开始

直接运行 `dist\ClickFlow.exe`（Windows 10 1809+ / Windows 11，x64）。仓库不提交二进制文件：从 GitHub 克隆后请从 Releases 下载，或按下文「从源码构建」编译生成。

1. 点击列表下方 **「+ 添加步骤」** 创建步骤，当前鼠标位置会作为默认坐标。
2. 在右侧 **「步骤设置」** 中选择步骤类型并填写参数（或点击「拾取坐标」后把鼠标移到目标位置，3 秒后自动采集）。
3. 在底部设置循环次数、循环间隔、启动延时，点击 **「开始运行」** 或按 `F6`。
4. 运行中可点击 **「停止运行」**、按 `F6` 或 `F8` 立即停止。

### 步骤类型与参数

| 类型 | 参数 | 说明 |
| --- | --- | --- |
| 左键单击 | X、Y 坐标 | 移动光标到坐标后按下并抬起左键 |
| 左键双击 | X、Y 坐标 | 模拟系统双击（间隔小于双击时间阈值） |
| 右键单击 | X、Y 坐标 | 移动光标到坐标后按下并抬起右键 |
| 移动鼠标 | X、Y 坐标 | 仅移动光标，不点击 |
| 键盘按键 | 按键表达式 | 单键或组合键，例如 `Enter`、`F5`、`Ctrl+C`、`Alt+Tab`、`Ctrl+Shift+Esc` |
| 输入文本 | 文本内容 | 逐字符发送 Unicode 字符，支持中文、符号、Emoji（含代理对）；无需开关输入法 |
| 延时 | 延时毫秒 | 等待指定时长（可被停止操作立即打断） |

每步还可以设置：

- **完成后等待（毫秒）**：该步骤执行完毕后额外停顿，再执行下一步（延时步骤无此项）。
- **启用此步骤**：取消勾选后该步骤保留在列表中但运行时跳过。

### 键盘按键表达式

- 修饰键前缀：`Ctrl` / `Control`、`Alt`、`Shift` / `Win` / `Meta` / `Cmd`，可任意组合，如 `Ctrl+Alt+Delete`、`Ctrl+Shift+S`。
- 命名键（不区分大小写，支持部分中文别名）：`Enter`（回车）、`Esc`、`Tab`、`Space`（空格）、`Backspace`（退格）、`Delete`（删除）、`Insert`、`Home`、`End`、`PageUp`、`PageDown`、`Up`/`Down`/`Left`/`Right`（上下左右）、`F1`–`F24`、`CapsLock`、`PrintScreen`、`Pause`、`Apps`（菜单键）、`Num0`–`Num9`、`Num*`、`Num+`、`Num-`、`Num/`、`Num.`、`Plus`/`Minus` 等符号名。
- 单字符主键：`Ctrl+A`、`Shift+1` 等；字面加号键写作 `Ctrl++`（末尾 `+` 表示加号）。
- 输入框失去焦点时会自动规范化为标准写法显示。

### 全局热键

| 热键 | 作用 |
| --- | --- |
| `F6` | 开始运行 / 停止运行（切换） |
| `F7` | 立即把当前鼠标位置写入选中步骤（仅对点击 / 移动类步骤有效） |
| `F8` | 立即停止（仅运行中有效） |

若某个热键被其他程序占用，标题栏右侧会提示「部分热键被占用」，界面按钮仍可正常使用。

## 配置文件

- 路径：`%APPDATA%\ClickFlow\config.ini`（UTF-8 带 BOM，可选手工编辑，写入时会先写临时文件再原子替换）。
- 界面内所有修改都会自动保存；启动时若读取失败会以状态栏提示并回退到默认空配置。
- 格式（`key=value` 每行一项，步骤序号从 0 开始）：

```ini
version=1
loop_count=5
loop_interval_ms=500
start_delay_sec=2
minimize_on_start=0
step_count=2
step.0.type=0
step.0.x=960
step.0.y=620
step.0.duration=500
step.0.wait=200
step.0.enabled=1
step.0.key=hex:
step.0.text=hex:
step.1.type=5
step.1.x=0
step.1.y=0
step.1.duration=500
step.1.wait=0
step.1.enabled=1
step.1.key=hex:
step.1.text=hex:4f60597d
```

字段含义：`loop_count` 循环次数（0 = 无限）、`loop_interval_ms` 每轮之间的间隔、`start_delay_sec` 点击开始后的倒计时、`minimize_on_start` 开始运行时是否最小化主窗口、`step.N.type` 步骤类型（0 左键单击 / 1 双击 / 2 右键单击 / 3 移动 / 4 按键 / 5 文本 / 6 延时）、`step.N.x` / `y` 屏幕坐标、`step.N.duration` 延时步骤的等待毫秒、`step.N.wait` 完成后等待毫秒、`step.N.enabled` 是否启用、`step.N.key` 按键表达式、`step.N.text` 文本内容。配置按整行 `key=value` 解析，不支持行尾注释。

- 字符串字段（`key`、`text`）以 `hex:<UTF-8 十六进制>` 保存，避免编码与特殊字符问题；不带 `hex:` 前缀时按原文解析。
- 缺失的字段使用默认值，越界数值自动收敛到合法范围，未知字段忽略。
- 删除该文件即可恢复为默认空配置。

## 从源码构建

环境要求：Windows 10/11 x64、Visual Studio 2022 或更高版本（MSVC，含 Windows SDK）、CMake ≥ 3.20。

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

- `-G` 请按本机安装的 Visual Studio 生成器填写，例如 `"Visual Studio 17 2022"`。
- 产物：`build\Release\ClickFlow.exe`。
- 提示：如果 CMake 在包含特殊非 ASCII 字符的路径下无法运行，请把 `-B` 构建目录指定到纯英文路径（源码目录可保持中文）。

## 测试

单元测试与端到端测试默认不编译，通过 `-DCLICKFLOW_BUILD_TESTS=ON` 开启：

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCLICKFLOW_BUILD_TESTS=ON
cmake --build build --config Release --parallel
```

| 测试 | 位置 | 说明 |
| --- | --- | --- |
| 核心单元测试 | `tests\test_core.cpp` → `ClickFlowTests.exe` | 163 项断言：数值解析与饱和、空白裁剪、按键表达式解析（组合键 / 命名键 / 中文别名 / F1–F24 / 符号 / 错误输入）、步骤校验与格式化、空按键 / 空文本执行失败、延时与可中断等待、无限循环定时停止（< 600ms）、配置读写往返（BOM、中文、换行）、异常配置容错（缺文件 / 错版本 / 空文件 / 截断 / 越界 clamp） |
| 端到端测试（需交互桌面） | `tests\e2e_harness.cpp` → `ClickFlowE2E.exe` | 用真实 `SendInput` 驱动一个 Win32 测试窗口：左键 / 双击 / 右键计数、`Ctrl+A` 全选、中文 + ASCII 文本输入、回车、替换选区、延时、2 轮循环与轮间间隔、进度回调次数；**全部通过** |
| 界面烟测（需交互桌面） | `tests\ui_host.cpp` + `tools\ui_smoke.ps1` | 启动真实 `ClickFlow.exe`：写入临时配置（点击输入框 + 输入「你好，ClickFlow UI 测试 🚀」）→ 投递 F6 对应的 `WM_HOTKEY` → 验证倒计时、自动最小化、真实点击与中文 / Emoji 输入结果，结束后还原原配置；**通过** |

运行方式：

```powershell
build\Release\ClickFlowTests.exe
build\Release\ClickFlowE2E.exe
powershell -ExecutionPolicy Bypass -File tools\ui_smoke.ps1 -Exe dist\ClickFlow.exe -HostExe build\Release\ClickFlowUiHost.exe
```

> 说明：界面烟测直接向窗口投递 `WM_HOTKEY`（与按下 F6 时系统投递的消息一致），因为合成 `keybd_event` 输入在部分环境下不会触发 `RegisterHotKey`；热键注册本身由系统完成。

## 目录结构

```
ClickFlow/
├── CMakeLists.txt
├── README.md
├── src/
│   ├── main.cpp          程序入口（DPI 感知、GDI+、公共控件初始化、消息循环）
│   ├── app.h / app.cpp   主窗口：布局、自绘、步骤编辑、运行控制、热键、配置保存
│   ├── ui_controls.h/.cpp 自绘按钮与复选框控件
│   ├── automation.h/.cpp 步骤模型、按键解析、SendInput 执行引擎、循环调度
│   └── config.h/.cpp     配置结构、INI 读写、校验与容错
├── resources/            图标（.ico）、资源脚本（.rc）、清单（PerMonitorV2）与版本信息
├── tests/                核心单元测试、端到端测试、UI 烟测辅助窗口
├── tools/                图标生成脚本、界面截图脚本、UI 烟测脚本
├── docs/                 界面截图与图标预览
└── dist/                 已编译的 ClickFlow.exe（Release x64）
```

## 注意事项与限制

- 本程序向当前交互桌面注入输入。要操作**以管理员身份运行**的窗口，请以管理员身份运行 ClickFlow；否则受 UIPI 限制点击 / 按键不会生效。
- UAC 安全桌面、锁屏界面、部分受保护的游戏或安全软件可能拦截模拟输入。
- 输入文本通过 `SendInput` 的 `KEYEVENTF_UNICODE` 直接发送字符，不依赖输入法；若目标程序是经典 Win32 `EDIT` 控件，`Ctrl+A` 全选属于系统控件行为（富文本 / 浏览器 / 现代应用均支持）。
- 步数上限 200，单步等待 / 延时上限 1 小时，文本最长 512 个 UTF-16 单元，按键表达式最长 64 个字符。
- 无限循环（循环次数为 0）会一直运行到手动停止；建议在「启动延时」内切到目标窗口。
- 程序不联网、不收集任何数据；配置仅保存在本机 `%APPDATA%\ClickFlow\`。
