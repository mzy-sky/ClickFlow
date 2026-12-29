# Python 库 `clickflow`

用代码创建、编辑、校验和运行 `.cfas` 顺序脚本与规则蓝图。通过 `ctypes` 调用 [`ClickFlow.dll`](c-api.md)，与 GUI / 原生 CLI 共用执行引擎、文件格式与 6 种语言资源。

完整 API 说明、字段表与注意事项见 **[`python/README.md`](../python/README.md)**；可运行示例见 [`python/examples/`](../python/examples/)；测试见 [`python/tests/test_clickflow.py`](../python/tests/test_clickflow.py)。

## 引入

需要 Python 3.9+（Windows x64），无第三方依赖。包会按以下顺序查找 `ClickFlow.dll`：环境变量 `CLICKFLOW_DLL` → `python/clickflow/_bin/ClickFlow.dll` → 包目录 → 仓库 `dist/`、`build/Release/` 等。仓库不提交二进制文件，请先用 CMake 构建出 `ClickFlow.dll`，或手动复制 / 设置 `CLICKFLOW_DLL`。

```powershell
# 仓库根目录（可编辑安装；或不安装而设置 PYTHONPATH=python）
pip install -e python
python -c "import clickflow; print(clickflow.version(), len(clickflow.languages()))"
```

## 快速示例

```python
import clickflow

# 顺序脚本：链式添加步骤
script = clickflow.Script.new("demo")
script.loop_count = 1
script.delay(300).left_click(400, 300, wait_ms=150).text("你好 😀").key("Enter")
script.save("demo.cfas")
result = script.run(start_delay_ms=0)
assert result.ok, result.error

# 规则蓝图：节点 + 命名端口连线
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

# 读取任意 .cfas（自动识别脚本 / 蓝图）并异步运行
doc = clickflow.load("watcher.cfas")
with doc:
    handle = doc.start(loop_count=3, start_delay_ms=0)
    result = handle.wait()          # 或 handle.stop() 提前停止
    print(result.result, result.rounds, result.progress_count)
```

## 命令行

```powershell
python -m clickflow --help
python -m clickflow langs
python -m clickflow new script demo.cfas --name "demo"
python -m clickflow info demo.cfas --json
python -m clickflow validate demo.cfas
python -m clickflow run demo.cfas --loop 1 --delay 0 --interval 0 --json
python -m clickflow --lang en-US info demo.cfas
python -m clickflow convert demo.cfas legacy.ini --legacy
```

子命令：`run`、`validate`、`info`、`new`（`script` / `blueprint` / `sample`）、`convert`、`langs`；`--lang` 可放在子命令前后；`pip install -e python` 后也可直接使用 `clickflow` 命令。

## 测试

```powershell
python -m unittest discover -s python/tests -v
```

测试仅执行延时步骤与纯蓝图逻辑（不注入鼠标键盘），并覆盖 `python -m clickflow` 子命令。
