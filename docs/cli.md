# 原生命令行 `ClickFlowCLI.exe`

`ClickFlowCLI.exe` 是基于同一核心库的 Windows 命令行工具，适合脚本批处理、计划任务和 CI 中创建 / 检查 / 运行 `.cfas` 文档。不依赖界面，输出使用 UTF-8（控制台代码页自动设为 UTF-8）。

> Python 环境也可使用 `python -m clickflow ...`（见 [`python.md`](python.md)），额外提供 `--json`、异步与库 API；两者共用文件格式与执行引擎。

## 用法

```text
ClickFlowCLI <命令> [选项]

命令：
  run <文件.cfas>            运行顺序脚本或规则蓝图
      --loop N               覆盖循环次数（0 = 无限）
      --interval MS          覆盖循环间隔（毫秒）
      --delay SEC            覆盖启动延时（秒）
      --quiet                不打印进度
  validate <文件.cfas>       检查文档是否可以运行
  info <文件.cfas>           显示文档摘要（--json 输出 JSON）
  new script|blueprint|sample <输出.cfas> [--name 名称]  新建文档
  convert <输入> <输出> [--legacy]  转换 .cfas 与旧版 .ini
  examples [目录]            生成示例 .cfas 文档（默认 examples）
  langs                      列出支持的语言
  version                    显示版本
  help                       显示本帮助

全局选项：
  --lang <代码>              zh-CN | en-US | ru-RU | fr-FR | ar-SA | pt-BR
  --json                     尽可能输出 JSON
```

- `--lang` 也可通过环境变量 `CLICKFLOW_LANG` 指定；命令行 `--lang` 优先。未指定时取系统语言。
- `run` 中的 `--loop` / `--interval` / `--delay` 只覆盖对应项，其余沿用文档设置；`Ctrl+C` 可随时停止。
- `validate` / `info` / `convert` 同样支持读取旧版 `config.ini`（`version=1`）：`convert in.ini out.cfas` 会导入并另存为 `.cfas`，`convert in.cfas out.ini --legacy` 导出旧格式（仅顺序脚本；蓝图会报错）。
- `new` 使用默认偏好生成新文档；`sample` 为内置示例蓝图。

## 退出码

| 退出码 | 含义 |
| --- | --- |
| `0` | 成功（`validate` 有效、`run` 正常完成） |
| `1` | 文件读取 / 保存 / 转换失败，或 `validate` 判定无效，或 `new` 失败 |
| `2` | 参数错误（未知命令 / 选项、缺少参数、不支持的语言、`run` 文档无效） |
| `3` | `run` 运行失败（引擎返回错误） |
| `130` | `run` 被 `Ctrl+C` 中断 |

## `--json` 输出

- `version`：`{"version":"1.2.0","format":"CFAS/1"}`
- `langs`：`[{"code":"zh-CN","name":"简体中文","english":"Chinese (Simplified)"}, ...]`
- `validate`：`{"valid":true,"error":""}`（无效时 `valid` 为 `false` 且带 `error`）
- `info`：文档摘要对象（`name`、`kind`、`loopCount`、`loopIntervalMs`、`startDelaySec`、`minimizeOnStart`、`steps` 或 `nodes` + `links`）
- `new`：`{"created":"...","kind":"script"}`
- `convert`：`{"input":"...","output":"..."}`
- `examples`：`{"count":3,"dir":"examples"}`
- `run`：逐行 JSON 事件（NDJSON）：
  - 进度：`{"event":"progress","round":1,"step":1,"count":2,"type":"延时"}`（蓝图：`{"event":"progress","round":1,"nodeId":3,"title":"..."}`）
  - 结束：`{"event":"done","result":"completed","rounds":2}`；失败时 `{"event":"done","result":"failed","error":"..."}`；停止时 `{"event":"done","result":"stopped"}`

`run --json` 时的进度与结束事件都输出到标准输出，每行一个 JSON 对象，便于 `ConvertFrom-Json` / `ForEach-Object` 逐行处理。

## 示例

```powershell
# 生成示例文档与列出语言
ClickFlowCLI.exe examples .\out
ClickFlowCLI.exe langs

# 新建、校验、查看摘要
ClickFlowCLI.exe new script demo.cfas --name "demo"
ClickFlowCLI.exe new sample sample.cfas
ClickFlowCLI.exe validate sample.cfas --json
ClickFlowCLI.exe --lang en-US info sample.cfas

# 运行（覆盖循环次数与启动延时），输出 JSON 事件
ClickFlowCLI.exe run demo.cfas --loop 1 --delay 0 --interval 100 --json
ClickFlowCLI.exe run demo.cfas --loop 0 --quiet

# 旧格式互转
ClickFlowCLI.exe convert "%APPDATA%\ClickFlow\config.ini" old.cfas
ClickFlowCLI.exe convert old.cfas old.ini --legacy
```

> `run` 会真实注入鼠标与键盘输入；在非交互会话（如服务 / 部分 CI）中只能运行不涉及输入的步骤（如 `delay`）。要操作管理员窗口，请以管理员身份运行终端。
