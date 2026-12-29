# ClickFlow for Python

用 Python 代码创建、编辑、校验和运行 ClickFlow 自动化文档（`.cfas` 顺序脚本与规则蓝图）。包通过 `ctypes` 调用 C API 动态库 `ClickFlow.dll`，与 GUI / 原生 CLI 共用同一套执行引擎、文件格式与多语言资源。

- 支持 Python 3.9+（Windows x64）
- 纯标准库，无第三方依赖
- 同时提供库 API 与命令行：`python -m clickflow ...` / `clickflow ...`

## 安装 / 引入

仓库不提交二进制文件，`clickflow` 需要 `ClickFlow.dll`。任选其一：

1. 在仓库根目录用 CMake 构建（`build\Release\ClickFlow.dll`，本包会自动在 `build/Release/`、`dist/` 等常见位置查找）；
2. 设置环境变量 `CLICKFLOW_DLL` 指向 `ClickFlow.dll` 的完整路径；
3. 把 `ClickFlow.dll` 复制到 `python\clickflow\_bin\ClickFlow.dll`。

```powershell
# 仓库根目录
pip install -e python
# 或者不安装，直接把 python\ 加入 PYTHONPATH 后运行
$env:PYTHONPATH = "$PWD\python"
python -c "import clickflow; print(clickflow.version())"
```

## 快速开始

```python
import clickflow

script = clickflow.Script.new("demo")
script.loop_count = 1
script.delay(300).left_click(400, 300, wait_ms=150).text("hello").key("Enter")
script.save("demo.cfas")

print(script.is_valid())          # (True, '')
result = script.run(start_delay_ms=0)
print(result.result, result.rounds)   # completed 1
```

规则蓝图：

```python
import clickflow

bp = clickflow.Blueprint.new("notepad watcher")
start = bp.start(x=40, y=160)
detect = bp.detect("process_running", text="notepad.exe", x=260, y=160)
yes = bp.action("text_input", text="Notepad is open", x=520, y=80)
no = bp.action("delay", duration_ms=400, x=520, y=280)
end = bp.end(x=760, y=160)

start.link(0, detect)
detect.link("match", yes)
detect.link("no_match", no)
yes.link(0, end)
no.link(0, end)

bp.save("watcher.cfas")
print(bp.describe())
```

## 顺序脚本 `Script`

| 成员 | 说明 |
| --- | --- |
| `Script.new(name="")` / `Script.load(path)` | 新建 / 读取 `.cfas`（旧版 `config.ini` 会自动导入为顺序脚本） |
| `name` `loop_count` `loop_interval_ms` `start_delay_sec` `minimize_on_start` | 文档元数据；`loop_count=0` 表示无限循环 |
| `delay(ms)` `left_click(x, y, wait_ms=200)` `double_click` `right_click` `move` | 链式追加步骤，均返回脚本自身；别名 `click` `wait` |
| `key("Ctrl+C", wait_ms=200)` `text("中文 😀", wait_ms=200)` | 追加按键 / 文本输入步骤；别名 `press` `type_text` |
| `append(step)` `insert(i, step)` `pop()` `clear()` | 列表式编辑，同样返回脚本自身（`pop` 返回 `Step`） |
| `script[i]`、`script[a:b]`、`len(script)`、`for step in script` | 读取步骤（`Step` 是快照；修改后需写回：`s = script[i]; s.enabled = False; script[i] = s`） |
| `script[i] = step`、`del script[i]` | 替换 / 删除步骤（负下标有效） |
| `Step(type, x=0, y=0, duration_ms=500, wait_after_ms=200, enabled=True, key="", text="")` | 步骤值对象；`type` 可用 `left_click` `double_click` `right_click` `move` `key_press` `text_input` `delay` 或别名 `click` `key` `text` `wait` 等 |

文档公共能力（`Script` 与 `Blueprint` 共用，定义在 `Document`）：

- `save(path=None)`（不传路径时沿用读取 / 上次保存的路径）、`export_legacy(path)`（仅顺序脚本）、`close()`，并支持 `with` 上下文管理器。
- `validate()`：不合法时抛 `ValidationError`；`is_valid() -> (bool, error)`。
- `describe() -> dict`：名称、类型、循环设置、步骤列表（脚本）或节点与连线（蓝图）。
- `run(loop_count=None, interval_ms=None, start_delay_ms=None, on_progress=None, record=False) -> RunResult`：在**当前线程**同步运行；只覆盖传入的参数，其余沿用文档设置。`record=True` 会把进度事件保存在 `result.events`。
- `start(...) -> RunHandle`：在后台线程运行。`RunHandle` 提供 `stop()`、`is_done()`、`wait(timeout_ms=None)`、`result()`、`close()`，并支持 `with`。
- `RunResult`：`result`（`"completed"` / `"stopped"` / `"failed"`）、`ok` / `stopped` / `failed`、`rounds`（已完成的轮数；中途停止可能是 0）、`error`、`progress_count`、`events`。
- `Progress`：`round`、`index`、`count`、`node_id`、`original_index`、`is_blueprint`。

## 规则蓝图 `Blueprint`

| 成员 | 说明 |
| --- | --- |
| `Blueprint.new(name="")` / `Blueprint.sample()` / `Blueprint.load(path)` | 新建（只含开始节点）/ 内置示例 / 读取 |
| `bp.start(x=None, y=None)` | 取得唯一的开始节点，可选同时调整画布位置 |
| `bp.action(action="delay", *, x, y, click_x, click_y, key, text, duration_ms, wait_ms, enabled)` | 动作节点：`left_click` `double_click` `right_click` `move` `key_press` `text_input` `delay` |
| `bp.condition(kind="variable_compare", *, x, y, var, op, value, time_start, time_end, signal, key, rect)` | 判断节点（端口 0 = 成立，1 = 不成立）；`kind`：`variable_compare` `time_between` `signal_received` `key_down` `mouse_in_rect` |
| `bp.detect(kind="process_running", *, x, y, pixel_x, pixel_y, color, tolerance, text)` | 状态检测节点（端口 0 = 匹配，1 = 不匹配）；`kind`：`pixel_color` `foreground_window_title` `window_exists` `process_running` |
| `bp.broadcast(signal, payload="", *, x, y)` | 广播节点 |
| `bp.wait_broadcast(signal, *, timeout_ms=5000, latch=True, x, y)` | 等待广播节点（端口 0 = 收到，1 = 超时） |
| `bp.set_variable(name, op="add", value=1, *, x, y)` | 设置变量节点（`assign` / `add` / `sub`，也可写 `=` `+` `-`） |
| `bp.end(*, x, y)` | 结束节点 |
| `Node.link(port, target)` / `Node.unlink(port=0)` / `Node.unlink_all()` / `Node.remove()` | 连线（端口可写数字或名字：`next` `true` `false` `match` `no_match` `received` `timeout`）与删除 |
| `bp.link(from_node, port, to_node)` / `bp.unlink(...)` / `bp.unlink_all(node)` / `bp.remove_node(node)` | 同上，节点可传 `Node` 或 id；同一输出端口重复连线会替换旧连线 |
| `bp.nodes`、`bp.node(id)`、`bp.links`、`len(bp)`、`for node in bp` | 读取图结构；`Link.from_id` / `port` / `to_id` |
| `node.<字段>` / `node.set(**fields)` / `node.to_dict()` | 读写节点参数，例如 `node.cond_value`、`node.action_text`、`node.det_tolerance`；字段表见 `clickflow.blueprint.NODE_FIELDS` |

顶层便捷函数：`clickflow.load(path)`（自动识别脚本 / 蓝图）、`new_script(name)`、`new_blueprint(name)`、`sample_blueprint()`、`run_file(path, **kwargs)`、`validate_file(path)`、`version()`、`languages()`、`set_language(code)`、`get_language()`。

## 多语言

`clickflow.set_language("en-US")` 切换 DLL 的校验 / 错误信息语言；支持 `zh-CN` `en-US` `ru-RU` `fr-FR` `ar-SA` `pt-BR`（`clickflow.languages()` 可列出）。无效代码抛 `ClickFlowError`。

## 命令行

```powershell
python -m clickflow --help
python -m clickflow langs
python -m clickflow new script demo.cfas --name "demo"
python -m clickflow info demo.cfas --json
python -m clickflow validate demo.cfas
python -m clickflow run demo.cfas --loop 1 --delay 0 --interval 0 --json
python -m clickflow --lang en-US info demo.cfas
python -m clickflow convert demo.cfas demo-legacy.ini --legacy
```

`run` 的退出码：`0` 完成、`130` 被停止、`3` 运行失败、`1` 文档无效 / 文件错误、`2` 参数错误。`--lang` 既可放在子命令前，也可放在子命令后。安装后也可直接使用 `clickflow` 命令。

## 示例与测试

- 示例脚本：`python/examples/quickstart_script.py`、`python/examples/blueprint_workflow.py`、`python/examples/run_document.py`。
- 测试（只运行延时步骤与纯蓝图逻辑，不会注入鼠标键盘输入）：

```powershell
python -m unittest discover -s python/tests -v
```

## 注意

- `run()` / `start()` 会真实注入输入，执行点击 / 按键 / 文本前请确认目标窗口与坐标；可用 `start_delay_ms` 留出切换窗口的时间。测试与 CI 只使用 `delay` 步骤。
- 文档对象不是线程安全的：一次运行期间不要修改同一个文档；`start()` 返回的句柄会保持文档引用。
- `Step` 是值快照；读出的步骤修改后请写回 `script[i] = step`。
