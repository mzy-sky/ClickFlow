#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "automation.h"

namespace clickflow {

struct AppPreferences;

// ---------------------------------------------------------------------------
// Limits
// ---------------------------------------------------------------------------
constexpr int kMaxNodes = 128;
constexpr int kMaxLinks = 256;
constexpr int kMaxNodeVisitsPerRound = 2000;
constexpr int kMaxSignalLen = 64;
constexpr int kMaxVarNameLen = 32;
constexpr int kMaxVarValue = 1000000000; // variables stay within +-1e9
constexpr int kMaxNodeCoord = 100000;    // canvas coordinates
constexpr int kMaxDocNameLen = 80;
constexpr int kMaxColorTextLen = 16;

// ---------------------------------------------------------------------------
// Document model: a .cfas file is either a linear script or a rule blueprint.
// ---------------------------------------------------------------------------
enum class ScriptKind : int {
    Script = 0,    // 顺序自动化脚本
    Blueprint = 1, // 规则化自动脚本（节点图）
};

enum class NodeType : int {
    Start = 0,       // 开始：每轮起点
    Action = 1,      // 动作：点击 / 移动 / 按键 / 文本 / 延时
    Condition = 2,   // 判断：预设条件，成立 / 不成立两个分支
    StateDetect = 3, // 状态检测：像素 / 窗口 / 进程，匹配 / 不匹配两个分支
    Broadcast = 4,   // 广播：发布命名信号（可带内容）
    WaitBroadcast = 5, // 等待广播：收到 / 超时两个分支
    SetVariable = 6, // 设置变量：赋值 / 加 / 减
    End = 7,         // 结束：结束本轮执行
};

constexpr int kNodeTypeCount = 8;

enum class ConditionKind : int {
    VariableCompare = 0, // 变量比较
    TimeBetween = 1,     // 时间范围
    SignalReceived = 2,  // 已收到广播
    KeyDown = 3,         // 按键是否按下
    MouseInRect = 4,     // 鼠标在矩形区域内
};

constexpr int kConditionKindCount = 5;

enum class DetectKind : int {
    PixelColor = 0,            // 屏幕像素颜色
    ForegroundWindowTitle = 1, // 前台窗口标题包含
    WindowExists = 2,          // 存在标题包含指定文本的窗口
    ProcessRunning = 3,        // 进程正在运行
};

constexpr int kDetectKindCount = 4;

enum class CompareOp : int {
    Eq = 0,
    Ne = 1,
    Gt = 2,
    Lt = 3,
    Ge = 4,
    Le = 5,
};

constexpr int kCompareOpCount = 6;

enum class VarOp : int {
    Assign = 0,
    Add = 1,
    Sub = 2,
};

constexpr int kVarOpCount = 3;

struct BlueprintNode {
    int id = 0;
    NodeType type = NodeType::Action;
    int x = 0; // canvas position (logical pixels)
    int y = 0;

    // Action node: reuse the linear step model.
    Step action;

    // Condition node.
    ConditionKind condKind = ConditionKind::VariableCompare;
    std::wstring condVar;
    CompareOp condOp = CompareOp::Eq;
    int condValue = 0;
    std::wstring condTimeStart = L"09:00";
    std::wstring condTimeEnd = L"18:00";
    std::wstring condSignal;
    std::wstring condKey = L"Shift";
    int condX1 = 0;
    int condY1 = 0;
    int condX2 = 0;
    int condY2 = 0;

    // State detection node.
    DetectKind detectKind = DetectKind::PixelColor;
    int detX = 0;
    int detY = 0;
    std::wstring detColor = L"#FFFFFF";
    int detTolerance = 16;
    std::wstring detText;

    // Broadcast / WaitBroadcast nodes.
    std::wstring sigName;
    std::wstring sigPayload;
    int sigTimeoutMs = 5000;
    bool sigLatch = true;

    // SetVariable node.
    std::wstring varName;
    VarOp varOp = VarOp::Assign;
    int varValue = 1;
};

struct BlueprintLink {
    int fromId = 0;
    int port = 0; // output port of the source node
    int toId = 0;
};

struct BlueprintGraph {
    std::vector<BlueprintNode> nodes;
    std::vector<BlueprintLink> links;
};

struct ScriptDocument {
    ScriptKind kind = ScriptKind::Script;
    std::wstring name;
    int loopCount = 0;        // 0 = infinite
    int loopIntervalMs = 300; // pause between rounds
    int startDelaySec = 2;    // grace period before the first round
    bool minimizeOnStart = true;
    std::vector<Step> steps;      // kind == Script
    BlueprintGraph graph;         // kind == Blueprint
};

// ---------------------------------------------------------------------------
// Names & metadata
// ---------------------------------------------------------------------------
const wchar_t* ScriptKindName(ScriptKind kind);
const wchar_t* ScriptKindHint(ScriptKind kind);
const wchar_t* NodeTypeName(NodeType type);
const wchar_t* NodeTypeDescription(NodeType type);
const wchar_t* ConditionKindName(ConditionKind kind);
const wchar_t* ConditionKindHint(ConditionKind kind);
const wchar_t* DetectKindName(DetectKind kind);
const wchar_t* DetectKindHint(DetectKind kind);
const wchar_t* CompareOpName(CompareOp op);
const wchar_t* CompareOpSymbol(CompareOp op);
const wchar_t* VarOpName(VarOp op);
const wchar_t* VarOpSymbol(VarOp op);

bool IsValidNodeType(int value);
bool IsValidConditionKind(int value);
bool IsValidDetectKind(int value);
bool IsValidCompareOp(int value);
bool IsValidVarOp(int value);

// Number of execution output pins of a node type (End = 0).
int NodeOutputCount(NodeType type);
// Label of an output port: "下一步" / "成立" / "不成立" / "匹配" / "不匹配" / "收到" / "超时".
const wchar_t* NodeOutputLabel(NodeType type, int port);
// Second port is a "branch" port (false branch / mismatch / timeout).
bool NodePortIsBranch(NodeType type, int port);

// Canvas geometry (logical pixels, before view transform).
constexpr float kNodeWidth = 204.0f;
constexpr float kNodeHeaderHeight = 26.0f;
constexpr float kNodeSummaryTop = 30.0f;
constexpr float kNodePortsTop = 54.0f;
constexpr float kNodePortRowHeight = 22.0f;
constexpr float kNodePortRadius = 5.0f;

float NodeHeight(NodeType type);
void NodeInputPin(const BlueprintNode& node, float& px, float& py);
void NodeOutputPin(const BlueprintNode& node, int port, float& px, float& py);

// ---------------------------------------------------------------------------
// Construction & graph helpers
// ---------------------------------------------------------------------------
ScriptDocument MakeDefaultDocument(ScriptKind kind, const struct AppPreferences& prefs);
ScriptDocument MakeSampleBlueprint(const struct AppPreferences& prefs);
BlueprintNode MakeNode(NodeType type, int id, int x, int y);
BlueprintNode* FindNode(BlueprintGraph& graph, int id);
const BlueprintNode* FindNode(const BlueprintGraph& graph, int id);
int FindLinkIndex(const BlueprintGraph& graph, int fromId, int port);
bool AddOrReplaceLink(BlueprintGraph& graph, int fromId, int port, int toId);
void RemoveLinksForNode(BlueprintGraph& graph, int nodeId);
void RemoveNode(BlueprintGraph& graph, int nodeId);
int NextNodeId(const BlueprintGraph& graph);
int CountNodesOfType(const BlueprintGraph& graph, NodeType type);

void ClampNode(BlueprintNode& node);
void ClampDocument(ScriptDocument& doc);

// Short text drawn on the node card / used in the status bar.
std::wstring NodeSummary(const BlueprintNode& node);
std::wstring NodeDisplayTitle(const BlueprintNode& node);
std::wstring FormatBlueprintStats(const BlueprintGraph& graph);

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------
// Checks a node's parameters (not its links). `error` receives a message
// starting with "节点 #id（类型）：".
bool ValidateNode(const BlueprintNode& node, std::wstring* error = nullptr);
// Checks the whole graph: single Start node, connected start, valid links and
// all node parameters.
bool ValidateBlueprint(const BlueprintGraph& graph, std::wstring* error = nullptr);

// Parsing helpers shared by validation, the engine and the UI.
bool ParseClockTime(const std::wstring& text, int& secondsOfDay); // "HH:MM" / "HH:MM:SS"
bool ParseHexColor(const std::wstring& text, COLORREF& out);      // "#RRGGBB"

}  // namespace clickflow
