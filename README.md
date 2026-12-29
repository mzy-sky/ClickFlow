# ClickFlow 连点器

基于 Windows 原生 API（C++17 / Win32 / GDI+）实现的桌面自动化工具。支持两种文档，统一使用自有文件格式 `.cfas`：

- **顺序脚本**：把「点击、移动、按键、输入文本、延时」编排成步骤列表，按顺序循环执行。
- **规则蓝图**：类似 UE 蓝图的节点图 + 连线，用开始 / 动作 / 判断 / 状态检测 / 广播 / 等待广播 / 设置变量 / 结束节点实现分情况、多分支、带预设条件的自动化。

除图形界面外，还提供 **C API 动态库 `ClickFlow.dll`**、**Python 库 / `python -m clickflow`** 与 **原生命令行 `ClickFlowCLI.exe`**，可用代码创建、编辑、校验和运行同一套 `.cfas` 文档；界面、CLI 与核心提示支持 **6 种语言**（简体中文、English、Русский、Français、العربية、Português）。

单个 `ClickFlow.exe` 无任何第三方运行时依赖；`ClickFlow.dll` 与 `ClickFlowCLI.exe` 同样只依赖系统库。

![顺序脚本界面](docs/screenshot-steps.png)

![规则蓝图界面](docs/screenshot-blueprint.png)

## 功能特性

- **顶部导航栏**：`创建`（新建顺序脚本 / 新建规则蓝图 / 示例蓝图）、`打开`（打开 `.cfas`、导入 v1.0 `config.ini`）、`导出`（导出 `.cfas`、导出旧版 `.ini`）、`偏好设置`、`帮助`（使用帮助 / 关于）。
- **7 种步骤类型**：左键单击、左键双击、右键单击、移动鼠标、键盘按键、输入文本、延时。
- **规则蓝图（节点图）**：8 种节点、双分支输出端口（成立 / 不成立、匹配 / 不匹配、收到 / 超时）、任意连线、变量与广播信号跨轮保留；画布支持拖动、拖线连接、右键菜单、滚轮缩放、平移、适应视图、网格吸附、运行中高亮当前节点。
- **按序循环**：每步可设置「完成后等待（毫秒）」；全局可设置循环次数（0 = 无限循环）、轮次间隔、启动倒计时、启动时最小化窗口。
- **真实输入注入**：基于 `SendInput`，支持多显示器 / 高 DPI 的绝对坐标移动、组合键、命名键、Unicode 文本（中文、Emoji、换行）。
- **坐标拾取**：顺序脚本选中步骤后点击「拾取坐标」按偏好设置倒计时记录鼠标位置；蓝图中选中动作 / 像素检测节点后按 `F7` 或「拾取当前鼠标坐标」；随时按 `F7` 立即记录。
- **全局热键**：`F6` 开始 / 停止，`F7` 拾取坐标，`F8` 立即停止（运行中随时可中断等待与输入），`F1` 打开使用帮助。
- **统一文件格式 `.cfas`**：顺序脚本与规则蓝图共用 `CFAS/1` 文本格式，UTF-8 带 BOM、原子写入；编辑后自动（防抖）保存到当前文件，默认文档保存在 `%APPDATA%\ClickFlow\config.ini`（旧版 INI 会自动识别并导入）。
- **偏好设置**：新文档的默认循环次数 / 间隔 / 启动延时 / 最小化行为、取点倒计时（1–10 秒）、蓝图网格吸附、界面语言，保存到 `%APPDATA%\ClickFlow\preferences.ini`。
- **多语言**：界面、原生 CLI、Python 库与核心错误 / 校验信息支持简体中文、英语、俄语、法语、阿拉伯语、葡萄牙语；偏好设置中可即时切换界面语言，`--lang` 可临时覆盖。详见 [`docs/i18n.md`](docs/i18n.md)。
- **现代界面**：Per-Monitor V2 高 DPI 感知、自绘圆角按钮与卡片、步骤列表自绘、实时「执行预览」、动态节点属性面板、顶部状态与热键提示。
- **编程接口**：C API（`ClickFlow.dll`）、Python 库（`clickflow`，含命令行）、原生命令行（`ClickFlowCLI.exe`），详见下文。
- **输入校验**：步骤 / 节点参数越界自动规范到合法范围，运行前校验所有启用步骤或整张蓝图（开始节点唯一、连线合法、参数有效、按键表达式可解析等）。

> 最新发布的 Release 为 **v1.2.0**：在 v1.1 的导航栏 / 规则蓝图 / CFAS 格式之上，新增 C API（`ClickFlow.dll`）、Python 库、原生 CLI 与六种语言界面。

## 快速开始

Windows 10 1809+ / Windows 11，x64。仓库不提交二进制文件：可从 Releases 下载 v1.2.0（`ClickFlow-v1.2.0-win-x64.zip` 含 GUI、CLI、C API 动态库、头文件、示例与 Python 包），或按下文「从源码构建」自行编译。

### 顺序脚本

1. 顶部 `创建 → 新建顺序脚本`（默认即顺序脚本界面）。
2. 点击列表下方 **「+ 添加步骤」** 创建步骤，当前鼠标位置会作为默认坐标。
3. 在右侧 **「步骤设置」** 中选择步骤类型并填写参数（或点击「拾取坐标」后把鼠标移到目标位置，倒计时结束自动采集）。
4. 在底部设置循环次数、循环间隔、启动延时，点击 **「开始运行」** 或按 `F6`。
5. 运行中可点击 **「停止运行」**、按 `F6` 或 `F8` 立即停止。

### 规则蓝图

1. 顶部 `创建 → 新建规则蓝图`（只含一个「开始」节点）或 `创建 → 示例蓝图` 体验完整示例；也可以 `打开` 仓库 `examples\` 下的示例 `.cfas`。
2. **添加节点**：画布左上角「+ 添加节点」或右键空白处，选择动作 / 判断 / 状态检测 / 广播 / 等待广播 / 设置变量 / 结束。
3. **连线**：从节点右侧的输出端口按住左键拖到目标节点（或它的左侧输入端口）松开；同一输出端口重复连线会替换旧连线。
4. **编辑参数**：单击节点，在右侧「节点属性」面板中修改（下拉项点击后弹出选项）；`F7` 或「拾取当前鼠标坐标」可为动作点击 / 移动与像素颜色检测节点拾取屏幕坐标。
5. 点击 **「开始运行」** 或按 `F6`；运行中当前节点以绿色边框高亮，状态栏显示轮次与节点。

画布操作一览：

| 操作 | 效果 |
| --- | --- |
| 左键拖动节点 | 移动节点（偏好设置开启网格吸附时对齐 20 逻辑像素网格） |
| 左键从输出端口拖到目标 | 建立 / 替换连线；目标无效时放弃 |
| 左键单击连线 | 选中连线（高亮显示），按 `Delete` 或右键删除 |
| 右键空白处 | 添加节点菜单（节点出现在鼠标位置） |
| 右键节点 / 连线 | 删除节点、断开该节点全部连线 / 删除连线 |
| 滚轮 | 以光标为中心缩放（35%–250%） |
| 拖动空白处 | 平移画布 |
| 双击节点 | 选中节点并聚焦属性面板第一个输入框 |
| `Delete` / `Backspace` | 删除选中的节点（开始节点不可删）或连线 |
| `Esc` | 取消正在拖拽的连线 / 取消选中 |
| 方向键（`Shift` 加速） | 微调选中节点位置 |
| `F` 或「适应视图」 | 自动缩放并居中显示整张蓝图 |

> 某个输出端口没有连线时，执行到该端口即结束本轮（不会报错）。

### 节点类型

| 节点 | 输出端口 | 参数与说明 |
| --- | --- | --- |
| 开始 | 下一步 | 每轮执行的起点，只能有一个 |
| 动作 | 下一步 | 左键单击 / 双击 / 右键单击 / 移动 / 按键 / 文本 / 延时，参数同顺序脚本步骤；可设「完成后等待」 |
| 判断 | 成立 / 不成立 | 预设条件：变量比较（`== != > < >= <=`）、时间范围（支持跨午夜）、已收到广播、按键是否按下（如 `Shift`、`Ctrl+C`）、鼠标在矩形内 |
| 状态检测 | 匹配 / 不匹配 | 像素颜色（`#RRGGBB` + 容差）、前台窗口标题包含、存在标题包含的窗口、进程是否运行 |
| 广播 | 下一步 | 发布命名信号（可带附带文本）；同一次运行内后续节点可判断或等待 |
| 等待广播 | 收到 / 超时 | 等待命名信号；可设超时（0 = 不超时）与「之前已广播过则直接通过」 |
| 设置变量 | 下一步 | 变量赋值 / 加 / 减（变量范围 ±10⁹） |
| 结束 | — | 结束本轮执行 |

- 变量与广播信号在一次运行内**跨轮保留**，每次开始运行都会重置。
- 单轮最多访问 2000 个节点，超过按死循环报错停止；节点上限 128 个，连线上限 256 条。

### 步骤类型与参数（顺序脚本）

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
| `F7` | 顺序脚本：把鼠标位置写入选中步骤（点击 / 移动类）；规则蓝图：为选中节点拾取坐标（动作点击 / 移动、像素颜色检测） |
| `F8` | 立即停止（仅运行中有效） |
| `F1` | 打开「使用帮助」（非运行状态） |

若某个热键被其他程序占用，标题栏右侧会提示「部分热键被占用」，界面按钮仍可正常使用。

## 编程调用

三种方式共用 `.cfas` 格式与同一执行引擎：C API（`ClickFlow.dll`）、Python 库（`clickflow`）与命令行（原生 `ClickFlowCLI.exe` / `python -m clickflow`）。它们都会真实注入输入，运行时请确认目标窗口与坐标。

### Python 库

需要 Python 3.9+（Windows x64），无第三方依赖；`ClickFlow.dll` 需先构建好（包会自动在 `build/Release/`、`dist/` 等处查找，也可用 `CLICKFLOW_DLL` 指定）。完整说明见 [`python/README.md`](python/README.md) 与 [`docs/python.md`](docs/python.md)。

```python
import clickflow

# 顺序脚本：链式创建、保存、校验与运行
script = clickflow.Script.new("demo")
script.loop_count = 1
script.delay(300).left_click(400, 300, wait_ms=150).text("你好 😀").key("Enter")
script.save("demo.cfas")
result = script.run(start_delay_ms=0)
print(result.result, result.rounds)      # completed 1

# 规则蓝图：节点 + 连线（端口可写名字：match / no_match / true / false / ...）
bp = clickflow.Blueprint.new("notepad watcher")
start = bp.start(x=40, y=160)
detect = bp.detect("process_running", text="notepad.exe", x=260, y=160)
notify = bp.action("text_input", text="Notepad is open", x=520, y=80)
idle = bp.action("delay", duration_ms=400, x=520, y=280)
start.link(0, detect)
detect.link("match", notify)
detect.link("no_match", idle)
bp.save("watcher.cfas")
bp.validate()

# 读取任意 .cfas（自动识别类型）并异步运行
doc = clickflow.load("watcher.cfas")
with doc:
    handle = doc.start(loop_count=3, start_delay_ms=0)
    result = handle.wait()       # 或 handle.stop() 提前停止
```

安装与命令行：

```powershell
pip install -e python            # 可选；也可设置 PYTHONPATH=python 直接使用
python -m clickflow --help
python -m clickflow langs
python -m clickflow new script demo.cfas --name "demo"
python -m clickflow info demo.cfas --json
python -m clickflow validate demo.cfas
python -m clickflow run demo.cfas --loop 1 --delay 0 --interval 0 --json
python -m clickflow --lang en-US info demo.cfas
python -m clickflow convert demo.cfas legacy.ini --legacy
```

可运行示例见 [`python/examples/`](python/examples/)（`quickstart_script.py`、`blueprint_workflow.py`、`run_document.py`）。

### 原生 CLI

```powershell
ClickFlowCLI.exe run demo.cfas --loop 1 --delay 0 --interval 100 --json
ClickFlowCLI.exe validate demo.cfas
ClickFlowCLI.exe info demo.cfas --json
ClickFlowCLI.exe new script|blueprint|sample out.cfas [--name 名称]
ClickFlowCLI.exe convert in.ini out.cfas            # 旧版 INI → CFAS
ClickFlowCLI.exe convert in.cfas out.ini --legacy   # 顺序脚本 → 旧版 INI
ClickFlowCLI.exe examples .\out
ClickFlowCLI.exe langs
ClickFlowCLI.exe --lang ru-RU info demo.cfas
```

命令、选项、退出码与 `--json` 事件流说明见 [`docs/cli.md`](docs/cli.md)。

### C API（`ClickFlow.dll`）

头文件 [`include/clickflow/clickflow.h`](include/clickflow/clickflow.h)：字符串统一 UTF-8，结构体为值类型（读出 → 修改 → 写回），`cf_doc_validate` / `cf_doc_run` / `cf_run_start` 等函数提供同步与后台运行、停止、进度回调；Python 绑定就是基于该 DLL。完整接口说明与 C 示例见 [`docs/c-api.md`](docs/c-api.md)，测试见 [`tests/test_capi.cpp`](tests/test_capi.cpp)。

## 多语言

支持 6 种语言：`zh-CN` 简体中文、`en-US` English、`ru-RU` Русский、`fr-FR` Français、`ar-SA` العربية、`pt-BR` Português。

- **界面**：`偏好设置 → 界面语言` 选择后保存即时生效，并写入 `preferences.ini` 的 `language=xx-XX`；或用 `ClickFlow.exe --lang en-US [文件.cfas]` 临时覆盖本次启动。
- **原生 CLI**：`--lang <代码>` 或环境变量 `CLICKFLOW_LANG`。
- **Python**：`clickflow.set_language("fr-FR")`，或 `python -m clickflow --lang fr-FR ...`。
- **C API**：`cf_set_language("pt-BR")`（按线程生效）。

翻译表位于 `src/i18n_core.inc`、`i18n_cli.inc`、`i18n_ui.inc`，实现与扩展方式见 [`docs/i18n.md`](docs/i18n.md)。用户文档内容（名称、文本、信号、变量等）不翻译。

## 文件格式与配置

- **文档文件 `.cfas`**：顺序脚本与规则蓝图共用 `CFAS/1` 文本格式（UTF-8 带 BOM、CRLF、`key=value`），详见 [`docs/cfas-format.md`](docs/cfas-format.md)。可通过 `创建 / 打开 / 导出` 或命令行参数 `ClickFlow.exe <文件路径>` 打开。
- **默认文档**：`%APPDATA%\ClickFlow\config.ini`，现在也以 CFAS 格式写入；每次修改自动（防抖）保存，写入时先写临时文件再原子替换。
- **旧版兼容**：首行为 `version=1` 的 v1.0 `config.ini` 会被自动识别并导入为顺序脚本（名称取文件名）；也可用 `打开 → 导入旧版配置` 手动导入，或用 `导出 → 导出为旧版 .ini` 导出顺序脚本（规则蓝图不支持导出为旧格式）。
- **偏好设置**：`%APPDATA%\ClickFlow\preferences.ini`（新文档默认循环次数 / 间隔 / 启动延时 / 最小化、取点倒计时 1–10 秒、蓝图网格吸附、界面语言 `language=xx-XX`），在顶部 `偏好设置` 中修改。
- 界面内所有修改都会自动保存；启动时若读取失败会在状态栏提示并回退到默认空文档。删除对应文件即可恢复默认。
- 程序不联网、不收集任何数据（包括 C API、Python 库与 CLI）。

## 从源码构建

环境要求：Windows 10/11 x64、Visual Studio 2022 或更高版本（MSVC，含 Windows SDK）、CMake ≥ 3.20。

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

- `-G` 请按本机安装的 Visual Studio 生成器填写，例如 `"Visual Studio 17 2022"`。
- 产物（位于 `build\Release\`）：`ClickFlow.exe`（图形界面）、`ClickFlowCLI.exe`（命令行）、`ClickFlow.dll`（C API，供 Python / 其他语言调用）及导入库 `ClickFlow.lib`。
- 提示：如果 CMake 在包含特殊非 ASCII 字符的路径下无法运行，请把 `-B` 构建目录指定到纯英文路径（源码目录可保持中文）。

## 测试

测试默认不编译，通过 `-DCLICKFLOW_BUILD_TESTS=ON` 开启：

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCLICKFLOW_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

| 测试 | 位置 | 说明 |
| --- | --- | --- |
| 核心单元测试 | `tests\test_core.cpp` → `ClickFlowTests.exe` | 163 项断言：数值解析与饱和、按键表达式解析、步骤校验与格式化、可中断等待、循环调度、旧版 INI 读写往返与容错 |
| 格式 / 偏好 / 蓝图单元测试 | `tests\test_blueprint.cpp` → `ClickFlowBlueprintTests.exe` | 330 项断言：偏好设置往返、CFAS 脚本 / 蓝图往返与容错（版本、BOM、重复 id、非法连线、未知类型）、旧 INI 导入与导出、图辅助与校验、条件求值（变量 / 时间 / 信号 / 按键 / 鼠标矩形）、状态检测（进程 / 窗口 / 像素颜色）、分支执行顺序、未连线输出结束本轮、变量与信号跨轮保留、等待广播超时 / 停止中断 / latch、死循环访问上限 |
| C API 测试 | `tests\test_capi.cpp` → `ClickFlowCapiTests.exe` | 174 项断言：版本 / 6 种语言切换、脚本步骤增删改查与保存读取往返、字段与校验、同步 / 异步运行与停止、进度回调、蓝图节点与连线、非法连线与开始节点保护、蓝图运行、示例蓝图合法性（不需要交互桌面） |
| Python 库与 CLI 测试 | `python\tests\test_clickflow.py` | 28 个用例：`Script` / `Blueprint` 构建与编辑、保存读取往返与旧版 INI 互转、校验、延时步骤同步 / 异步运行与进度事件、语言切换、顶层函数、`python -m clickflow` 全部子命令（不注入鼠标键盘） |
| 端到端测试（需交互桌面） | `tests\e2e_harness.cpp` → `ClickFlowE2E.exe` | 用真实 `SendInput` 驱动 Win32 测试窗口：左键 / 双击 / 右键、`Ctrl+A`、中文 + Emoji 文本、回车、替换选区、延时、循环与进度回调；**本机通过** |
| 界面烟测（需交互桌面） | `tests\ui_host.cpp` + `tools\ui_smoke.ps1` | 启动真实 `ClickFlow.exe`：写入旧版 `config.ini`（验证自动导入）→ 投递 F6 的 `WM_HOTKEY` → 验证倒计时、自动最小化、真实点击与中文 / Emoji 输入；**本机通过** |

运行方式：

```powershell
build\Release\ClickFlowTests.exe
build\Release\ClickFlowBlueprintTests.exe
build\Release\ClickFlowCapiTests.exe
build\Release\ClickFlowE2E.exe
python -m unittest discover -s python\tests -v
powershell -ExecutionPolicy Bypass -File tools\ui_smoke.ps1 -Exe build\Release\ClickFlow.exe -HostExe build\Release\ClickFlowUiHost.exe
```

生成示例文档与界面截图：

```powershell
build\Release\ClickFlowMakeExamples.exe examples
powershell -ExecutionPolicy Bypass -File tools\screenshot.ps1 -Exe build\Release\ClickFlow.exe -Out docs\screenshot-blueprint.png -FileArg examples\示例蓝图.cfas
```

> 说明：界面烟测直接向窗口投递 `WM_HOTKEY`（与按下 F6 时系统投递的消息一致），因为合成 `keybd_event` 输入在部分环境下不会触发 `RegisterHotKey`；热键注册本身由系统完成。CI 运行不依赖交互桌面的核心 / 蓝图 / C API 单元测试与 Python 测试；E2E 与界面烟测留给本机验证。Python 测试通过 `build/Release/ClickFlow.dll`（CI）或本机 `python\clickflow\_bin\ClickFlow.dll` 加载 DLL。

## 目录结构

```
ClickFlow/
├── CMakeLists.txt
├── README.md
├── include/clickflow/clickflow.h   C API 头文件（ClickFlow.dll）
├── src/
│   ├── main.cpp            图形界面入口（DPI 感知、GDI+、命令行 --lang 与文件参数）
│   ├── app.h / app.cpp     主窗口：导航栏、文档生命周期、布局、自绘、顺序脚本编辑、运行控制、热键
│   ├── app_blueprint.cpp   蓝图编辑：节点画布（自绘 / 交互 / 变换）、节点属性面板
│   ├── app_dialogs.cpp     导航菜单、文件对话框、偏好设置（含界面语言）/ 帮助 / 关于对话框、文档读写
│   ├── ui_paint.h          共用调色板与 GDI+ 绘制辅助
│   ├── ui_controls.h/.cpp  自绘按钮与复选框控件
│   ├── automation.h/.cpp   步骤模型、按键解析、SendInput 执行引擎、循环调度
│   ├── script.h/.cpp       文档模型（脚本 / 蓝图节点）、节点元数据、图辅助与校验
│   ├── blueprint.h/.cpp    蓝图执行引擎、条件求值与状态检测
│   ├── cfas.h/.cpp         CFAS/1 读写、旧版 INI 导入 / 导出
│   ├── config.h/.cpp       偏好设置（含 language）与旧版配置读写
│   ├── examples.h/.cpp     内置示例文档
│   ├── i18n.h/.cpp         多语言（Tr / FormatTr、语言枚举与解析、系统语言检测）
│   ├── i18n_core.inc       核心层翻译表（zh/en/ru/fr/ar/pt）
│   ├── i18n_cli.inc        原生 CLI 翻译表
│   ├── i18n_ui.inc         图形界面翻译表
│   ├── capi.cpp            C API 导出实现（ClickFlow.dll）
│   └── cli.cpp             原生命令行实现（ClickFlowCLI.exe）
├── python/
│   ├── pyproject.toml      打包配置（包名 clickflow、控制台命令 clickflow）
│   ├── README.md           Python 库完整说明与 API 参考
│   ├── clickflow/          包源码（_native、document、script、blueprint、runner、cli）
│   ├── examples/           可运行示例脚本
│   └── tests/              Python 单元测试与 CLI 测试
├── resources/              图标（.ico）、资源脚本（.rc，版本 1.2.0）、清单（PerMonitorV2）
├── examples/               示例 .cfas（顺序脚本、示例蓝图、进程检测示例）
├── tests/                  单元测试（核心 / 蓝图 / C API）、端到端测试、UI 烟测辅助窗口
├── tools/                  图标生成、示例生成、界面截图、UI 烟测脚本
├── docs/                   截图、CFAS 格式、C API、Python、CLI、多语言与发布说明
└── dist/                   本地保留的 v1.2.0 发布产物（不提交）
```

## 注意事项与限制

- 本程序向当前交互桌面注入输入。要操作**以管理员身份运行**的窗口，请以管理员身份运行 ClickFlow；否则受 UIPI 限制点击 / 按键不会生效。
- UAC 安全桌面、锁屏界面、部分受保护的游戏或安全软件可能拦截模拟输入。
- 输入文本通过 `SendInput` 的 `KEYEVENTF_UNICODE` 直接发送字符，不依赖输入法；若目标程序是经典 Win32 `EDIT` 控件，`Ctrl+A` 全选属于系统控件行为（富文本 / 浏览器 / 现代应用均支持）。
- 顺序脚本步数上限 200；蓝图节点上限 128、连线上限 256、单轮访问上限 2000；单步等待 / 延时上限 1 小时，文本最长 512 个 UTF-16 单元，按键表达式最长 64 个字符。
- 无限循环（循环次数为 0）会一直运行到手动停止；建议在「启动延时」内切到目标窗口。
- 程序不联网、不收集任何数据；文档与偏好设置仅保存在本机 `%APPDATA%\ClickFlow\`。
