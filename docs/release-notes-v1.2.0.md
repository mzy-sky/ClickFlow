# ClickFlow v1.2.0

在 v1.0.0 顺序脚本的基础上，加入 v1.1 的顶部导航栏、规则蓝图（节点图 + 连线）与统一 `.cfas` 格式，以及 v1.2 的 C API、Python 库、原生 CLI 与六种语言界面。

## 下载

| 文件 | 说明 |
| --- | --- |
| `ClickFlow-v1.2.0-win-x64.zip` | 完整发行包：`ClickFlow.exe`、`ClickFlowCLI.exe`、`ClickFlow.dll`、`ClickFlow.lib`、C 头文件、示例、Python 包、`README.md`、`LICENSE` |
| `ClickFlow.exe` | 图形界面主程序（x64，Release，645,120 字节） |
| `ClickFlowCLI.exe` | 原生命令行工具（x64，Release，485,376 字节） |
| `ClickFlow.dll` | C API 动态库（x64，Release，436,736 字节） |
| `SHA256SUMS.txt` | 以上文件的 SHA-256 校验和 |

校验和（SHA-256）：

```text
e67a003677ed8e395ef289ed753ff899ea75bc0361694fd6377eae21f82e1858  ClickFlow-v1.2.0-win-x64.zip
dc0b4f4a6741b9228f02b7312e4ed1b71c71c33f90f2adfc9b4e2a227c4cdd82  ClickFlow.exe
4ab4d62759c631fd75f466e219fb49405515bef40b90158fae0b4c77a27f1c88  ClickFlowCLI.exe
23fe83dd85d306e3d74318e8cf8d53a38048c5cd6ed41866e5a7becff924e488  ClickFlow.dll
```

校验方式（PowerShell）：

```powershell
Get-FileHash .\ClickFlow-v1.2.0-win-x64.zip -Algorithm SHA256
```

## 新增功能

- **顶部导航栏**：创建（顺序脚本 / 规则蓝图 / 示例蓝图）、打开、导出、偏好设置、帮助。
- **规则蓝图（节点图）**：开始 / 动作 / 判断 / 状态检测 / 广播 / 等待广播 / 设置变量 / 结束 8 种节点，双分支输出端口，任意连线；画布支持拖动、拖线连接、右键菜单、缩放、平移、适应视图、网格吸附，运行中高亮当前节点。
- **统一文件格式 `.cfas`**：顺序脚本与规则蓝图共用 `CFAS/1` 文本格式（UTF-8 带 BOM、原子写入）；自动识别并导入旧版 `config.ini`，可导出旧版 INI。
- **C API（`ClickFlow.dll`）**：头文件 `include/clickflow/clickflow.h`，提供文档 / 步骤 / 节点 / 连线增删改查、校验、同步与后台运行、停止、进度回调、语言切换；接口说明见 `docs/c-api.md`。
- **Python 库（`python/clickflow`）**：纯标准库 ctypes 绑定，`Script` 链式构建、`Blueprint` 节点图编辑、保存 / 加载 / 校验 / 运行、进度回调、旧版 INI 转换；可直接用 `python -m clickflow` 或安装后的 `clickflow` 命令执行 `run` `validate` `info` `new` `convert` `langs`，详见 `python/README.md`。
- **原生 CLI（`ClickFlowCLI.exe`）**：`run` `validate` `info` `new` `convert` `examples` `langs` `version`，支持 `--json` 事件流、`--loop` `--interval` `--delay` 覆盖与 `--lang`，详见 `docs/cli.md`。
- **六种语言**：简体中文、English、Русский、Français、العربية、Português，覆盖 GUI、CLI、Python 库与核心错误 / 校验信息；偏好设置中可即时切换界面语言，`--lang` 可临时覆盖，详见 `docs/i18n.md`。
- **其他**：`F1` 打开使用帮助；保留步骤 / 动作文本中的换行与制表符。

## 系统要求

- Windows 10（1809 及以上）/ Windows 11，x64
- Python 库需要 Python 3.9+（Windows x64，无第三方依赖）；发行包已内置 `python/clickflow/_bin/ClickFlow.dll`
- 要操作以管理员身份运行的窗口，请以管理员身份运行 ClickFlow；UAC 安全桌面、锁屏等系统安全界面无法被模拟输入操作
- 程序不联网、不收集任何数据；文档与偏好设置仅保存在本机 `%APPDATA%\ClickFlow\`
