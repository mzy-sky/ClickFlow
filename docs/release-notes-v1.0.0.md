# ClickFlow v1.0.0

首个正式版本：基于 Windows 原生 API（C++17 / Win32 / GDI+）的桌面连点器，单文件 `ClickFlow.exe`，无第三方运行时依赖。

## 下载

| 文件 | 说明 |
| --- | --- |
| `ClickFlow-v1.0.0-win-x64.zip` | 解压后直接运行 `ClickFlow.exe`（内含 `README.md` 与 `LICENSE`） |
| `ClickFlow.exe` | 单文件可执行程序（x64，Release，230,400 字节） |
| `SHA256SUMS.txt` | 校验和 |

校验和（SHA-256）：

```text
d2969e9dde056dce5c465b96db90e78e1b561fce356ac7a38bfb128a6cbab9a2  ClickFlow.exe
db14bbbf39209c498a49c880e506072739adea1eac242d4fb3ece30b1fe0743d  ClickFlow-v1.0.0-win-x64.zip
```

校验方式（PowerShell）：

```powershell
Get-FileHash .\ClickFlow.exe -Algorithm SHA256
```

## 功能亮点

- **7 种步骤**：左键单击、左键双击、右键单击、移动鼠标、键盘按键（组合键 / 命名键，如 `Ctrl+C`、`Enter`、`F5`）、输入文本（Unicode，支持中文与 Emoji）、延时。
- **按序循环**：每步可设「完成后等待」与启用状态；支持循环次数（0 = 无限）、轮次间隔、启动倒计时、启动时最小化。
- **坐标拾取**：按钮 3 秒倒计时拾取或 `F7` 立即拾取，支持多显示器与高 DPI 绝对坐标。
- **全局热键**：`F6` 开始 / 停止，`F7` 拾取坐标，`F8` 立即停止；运行中的等待与输入可立即中断。
- **界面**：高 DPI 感知、自绘圆角控件、步骤列表自绘、执行预览、实时状态栏。
- **配置自动保存**：`%APPDATA%\ClickFlow\config.ini`，原子写入并带容错。
- **输入校验**：运行前校验所有启用步骤，越界数值自动规范化。

## 系统要求

- Windows 10（1809 及以上）/ Windows 11，x64
- 以管理员身份运行的窗口需要用管理员身份运行 ClickFlow；UAC 安全桌面、锁屏等系统安全界面无法被模拟输入操作

## 质量验证

- 核心单元测试：163 项检查全部通过
- 真实 `SendInput` 端到端测试：点击 / 双击 / 右键、`Ctrl+A`、中文 + ASCII 文本、回车、延时、循环与可中断停止全部通过
- 真实界面烟测：配置加载 → `WM_HOTKEY` 启动 → 倒计时 → 自动最小化 → 点击输入框并输入 `你好，ClickFlow UI 测试 🚀`，结果逐字符一致

## 许可证

[MIT License](https://github.com/mzy-sky/ClickFlow/blob/main/LICENSE)
