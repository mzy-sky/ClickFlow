# ClickFlow C API（`ClickFlow.dll`）

`ClickFlow.dll` 把 ClickFlow 的文档模型、校验器与自动化执行引擎封装成稳定的 C 接口，供 Python（`ctypes`）、C / C++、C# 或其他支持调用 DLL 的语言嵌入使用。GUI 与原生 CLI 与本库共用同一套核心代码和 `.cfas` 格式。

- 头文件：[`include/clickflow/clickflow.h`](../include/clickflow/clickflow.h)
- 构建产物：`build\Release\ClickFlow.dll`、导入库 `ClickFlow.lib`
- 版本宏：`CF_VERSION_STRING`（当前 `1.2.0`）
- 参考实现：`python/clickflow/_native.py`（Python 绑定，全部函数与结构体均已声明）

## 约定

- 所有字符串均为 **UTF-8**、以 NUL 结尾；结构体里的定长 `char` 数组同样以 NUL 结尾，超长字符串按 UTF-8 字符边界截断。
- 返回 `int` 的函数：成功返回 `1`（或非负的索引 / id），失败返回 `0` 或 `-1`；失败原因通过 `cf_last_error()` 获取（按线程保存，语言随 `cf_set_language` 变化）。
- 句柄为不透明指针：`cf_document*`、`cf_run*`。文档创建 / 加载后必须 `cf_doc_destroy`；运行句柄必须 `cf_run_destroy`（会先停止仍在运行的线程）。
- 结构体是值类型：`cf_doc_step_get` / `cf_doc_node_get` 读出副本，修改后分别用 `cf_doc_step_set` / `cf_doc_node_set` 写回。
- 文档对象**不是线程安全的**；`cf_run_start` 会复制运行所需数据，因此运行期间不修改文档即可并行。进度回调在运行线程调用，回调内可调用 `cf_run_stop`。
- 先包含头文件即可链接：`#include "clickflow/clickflow.h"`，链接 `ClickFlow.lib`；运行时 `ClickFlow.dll` 需在搜索路径中。

## 语言

| 函数 | 说明 |
| --- | --- |
| `cf_version()` | 库版本字符串，如 `"1.2.0"` |
| `cf_language_count()` | 支持的语言数量（6） |
| `cf_language_code(i)` / `cf_language_name(i)` | 第 `i` 种语言的代码（`zh-CN`、`en-US`、`ru-RU`、`fr-FR`、`ar-SA`、`pt-BR`）与原生名称；越界返回空串 |
| `cf_set_language(code)` / `cf_get_language()` | 设置 / 读取当前线程后续错误与校验信息使用的语言；未知代码返回 `0` 并保持原语言 |

## 文档

| 函数 | 说明 |
| --- | --- |
| `cf_doc_create(kind)` | 新建空文档：`CF_KIND_SCRIPT` 或 `CF_KIND_BLUEPRINT`（蓝图自带一个开始节点） |
| `cf_doc_create_sample()` | 内置示例蓝图 |
| `cf_doc_load(path)` | 读取 `.cfas`；旧版 `config.ini` 自动导入为顺序脚本；失败返回 `NULL` |
| `cf_doc_destroy(doc)` | 释放文档 |
| `cf_doc_kind(doc)` | 返回文档类型 |
| `cf_doc_save(doc, path)` | 原子写入 `.cfas`（自动创建目录），成功返回 `1` |
| `cf_doc_export_legacy(doc, path)` | 导出为 v1.0 `config.ini`（蓝图返回 `0`） |
| `cf_doc_get_name` / `cf_doc_set_name` | 文档名称（最长 80 字符） |
| `cf_doc_get_field` / `cf_doc_set_field` | 循环与运行设置：`CF_FIELD_LOOP_COUNT`、`CF_FIELD_LOOP_INTERVAL_MS`、`CF_FIELD_START_DELAY_SEC`、`CF_FIELD_MINIMIZE_ON_START` |

### 顺序脚本

| 函数 | 说明 |
| --- | --- |
| `cf_doc_step_count(doc)` | 步骤数 |
| `cf_doc_step_get(doc, index, &step)` | 读取步骤（越界返回 `0`） |
| `cf_doc_step_add(doc, &step)` | 追加步骤，返回新下标，失败返回 `-1` |
| `cf_doc_step_insert(doc, index, &step)` | 在 `index` 前插入（自动收敛到 `[0, count]`），返回新下标 |
| `cf_doc_step_set(doc, index, &step)` | 替换步骤 |
| `cf_doc_step_remove(doc, index)` / `cf_doc_step_clear(doc)` | 删除 / 清空 |

`cf_step` 字段：`type`（`CF_STEP_LEFT_CLICK`=0、`DOUBLE_CLICK`=1、`RIGHT_CLICK`=2、`MOVE`=3、`KEY_PRESS`=4、`TEXT_INPUT`=5、`DELAY`=6）、`x`、`y`、`duration_ms`（延时步骤的等待毫秒）、`wait_after_ms`（步骤完成后的额外等待）、`enabled`（0/1）、`key[256]`（按键表达式，如 `"Ctrl+C"`）、`text[2048]`（文本，支持 UTF-8 与换行）。

### 规则蓝图

| 函数 | 说明 |
| --- | --- |
| `cf_node_init(&node, type, x, y)` | 用 `type` 对应默认值初始化节点（`id = 0`） |
| `cf_doc_node_count` / `cf_doc_node_id_at(doc, index)` | 节点数量与按文档顺序取 id（用于遍历） |
| `cf_doc_node_add(doc, &node)` | 添加节点，返回自动分配的 id，失败返回 `-1` |
| `cf_doc_node_get(doc, id, &out)` / `cf_doc_node_set(doc, &node)` | 按 id 读取 / 替换节点 |
| `cf_doc_node_remove(doc, id)` | 删除节点及其所有连线；开始节点不可删除 |
| `cf_doc_link_count` / `cf_doc_link_get(doc, index, &link)` | 读取连线（`from_id`、`port`、`to_id`） |
| `cf_doc_link_add(doc, from_id, port, to_id)` | 连接输出端口；同一 `(from_id, port)` 已存在时替换旧连线；非法目标返回 `0` |
| `cf_doc_link_remove(doc, from_id, port)` | 删除指定输出端口的连线，返回是否删除 |
| `cf_doc_link_remove_for_node(doc, node_id)` | 删除该节点全部入线 / 出线，返回删除条数 |

节点类型：`CF_NODE_START`=0、`ACTION`=1、`CONDITION`=2、`STATE_DETECT`=3、`BROADCAST`=4、`WAIT_BROADCAST`=5、`SET_VARIABLE`=6、`END`=7。输出端口 `0` 为主输出（下一步 / 成立 / 匹配 / 收到），`1` 为分支输出（不成立 / 不匹配 / 超时）。

相关字段分组：动作节点用 `action`（`cf_step`）；判断节点用 `cond_kind`（`CF_COND_VARIABLE_COMPARE`、`TIME_BETWEEN`、`SIGNAL_RECEIVED`、`KEY_DOWN`、`MOUSE_IN_RECT`）与 `cond_var` / `cond_op` / `cond_value` / `cond_time_start` / `cond_time_end` / `cond_signal` / `cond_key` / `cond_x1..y2`；状态检测节点用 `detect_kind`（`CF_DETECT_PIXEL_COLOR`、`FOREGROUND_WINDOW_TITLE`、`WINDOW_EXISTS`、`PROCESS_RUNNING`）与 `det_x`、`det_y`、`det_color`、`det_tolerance`、`det_text`；广播 / 等待广播用 `sig_name`、`sig_payload`、`sig_timeout_ms`、`sig_latch`；设置变量用 `var_name`、`var_op`（`CF_VAR_ASSIGN` / `ADD` / `SUB`）、`var_value`。完整字段与取值语义见 [`cfas-format.md`](cfas-format.md)。

## 校验与运行

| 函数 | 说明 |
| --- | --- |
| `cf_doc_validate(doc, errbuf, errcap)` | 可运行时返回 `1`；否则返回 `0` 并把 UTF-8 原因写入 `errbuf`（可为 `NULL`） |
| `cf_doc_run(doc, options, cb, user, &result)` | 在调用线程同步运行。`options` 可传 `NULL` 或全零结构体（使用文档自身设置）；返回 `1` 表示已结束（看 `result.result`），`0` 表示文档无效 |
| `cf_run_start(doc, options, cb, user)` | 后台线程运行，返回 `cf_run*`；失败返回 `NULL` |
| `cf_run_stop(run)` | 请求停止（线程安全，可在回调或任意线程调用） |
| `cf_run_wait(run, timeout_ms)` | 等待结束（`timeout_ms < 0` 表示无限等待），结束时返回 `1`，超时 `0` |
| `cf_run_is_done(run)` | 是否已结束 |
| `cf_run_get_result(run, &result)` | 结束后读取结果，未结束返回 `0` |
| `cf_run_error(run)` | 运行失败时的错误信息（UTF-8），否则为空串 |
| `cf_run_destroy(run)` | 停止并释放句柄 |

`cf_run_options`：`has_loop_count` + `loop_count`（`0` = 无限）、`has_loop_interval_ms` + `loop_interval_ms`、`has_start_delay_ms` + `start_delay_ms`；未设置（`has_* = 0`）的项沿用文档自身设置。

`cf_progress` 回调在**每个步骤 / 每个节点访问前**触发：

- 顺序脚本：`node_id = -1`，`index` 为启用步骤中的执行序号，`count` 为启用步骤总数，`original_index` 为文档中的下标。
- 规则蓝图：`node_id` 为节点 id，`index = 0`，`count = 0`，`original_index = -1`。

`cf_run_result`：`result` 为 `CF_RUN_COMPLETED`(0)、`CF_RUN_STOPPED`(1)、`CF_RUN_FAILED`(2)；`rounds` 为完成的轮数（中途停止可能小于已开始的轮数）。

## 示例（C）

```c
#include "clickflow/clickflow.h"
#include <stdio.h>

static void CF_CALL on_progress(const cf_progress* p, void* user) {
    (void)user;
    printf("round %d step %d/%d\n", p->round, p->index + 1, p->count);
}

int main(void) {
    cf_document* doc = cf_doc_create(CF_KIND_SCRIPT);
    cf_doc_set_name(doc, "demo");
    cf_doc_set_field(doc, CF_FIELD_LOOP_COUNT, 1);

    cf_step step = {0};
    step.type = CF_STEP_DELAY;
    step.duration_ms = 200;
    step.enabled = 1;
    cf_doc_step_add(doc, &step);

    step.type = CF_STEP_LEFT_CLICK;
    step.x = 400;
    step.y = 300;
    step.wait_after_ms = 100;
    cf_doc_step_add(doc, &step);

    char err[512] = {0};
    if (!cf_doc_validate(doc, err, sizeof(err))) {
        fprintf(stderr, "invalid: %s\n", err);
        cf_doc_destroy(doc);
        return 1;
    }
    if (!cf_doc_save(doc, "demo.cfas")) {
        fprintf(stderr, "save failed: %s\n", cf_last_error());
    }

    cf_run_options options = {0};
    options.has_start_delay_ms = 1;
    options.start_delay_ms = 500;
    cf_run_result result = {0};
    if (cf_doc_run(doc, &options, on_progress, NULL, &result)) {
        printf("result=%d rounds=%d\n", result.result, result.rounds);
    }
    cf_doc_destroy(doc);
    return 0;
}
```

蓝图编辑示例可参考 [`python/clickflow/blueprint.py`](../python/clickflow/blueprint.py)，运行示例见 [`tests/test_capi.cpp`](../tests/test_capi.cpp)。

## 注意

- `cf_doc_run` / `cf_run_start` 会真实注入鼠标和键盘输入；`cf_doc_run` 在调用线程上阻塞直到完成或停止。目标窗口是管理员权限时，调用进程也需提升权限，否则受 UIPI 限制。
- 蓝图节点上限 128、连线上限 256、单轮访问上限 2000；顺序脚本上限 200 步；这些约束在保存 / 校验 / 运行时由核心层执行。
- 修改 `cf_node` / `cf_step` 后务必写回 `cf_doc_node_set` / `cf_doc_step_set`，只改局部副本不会影响文档。
