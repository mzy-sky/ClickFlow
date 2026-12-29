#include "script.h"

#include <algorithm>
#include <cwctype>

#include "config.h"
#include "i18n.h"

namespace clickflow {

namespace {

bool IsAllDigits(const std::wstring& text) {
    if (text.empty()) {
        return false;
    }
    for (wchar_t ch : text) {
        if (ch < L'0' || ch > L'9') {
            return false;
        }
    }
    return true;
}

std::wstring LowerAscii(std::wstring text) {
    for (wchar_t& ch : text) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return text;
}

bool IsModifierOnlyKey(const std::wstring& text) {
    const std::wstring lower = LowerAscii(TrimWhitespace(text));
    return lower == L"ctrl" || lower == L"control" || lower == L"alt" || lower == L"shift" || lower == L"win" ||
           lower == L"meta" || lower == L"cmd";
}

int HexValue(wchar_t ch) {
    if (ch >= L'0' && ch <= L'9') {
        return ch - L'0';
    }
    if (ch >= L'a' && ch <= L'f') {
        return ch - L'a' + 10;
    }
    if (ch >= L'A' && ch <= L'F') {
        return ch - L'A' + 10;
    }
    return -1;
}

std::wstring Truncate(const std::wstring& text, size_t maxUnits) {
    if (text.size() <= maxUnits) {
        return text;
    }
    return text.substr(0, maxUnits);
}

bool ValidateRectCoords(const BlueprintNode& node, std::wstring* error) {
    const int values[4] = {node.condX1, node.condY1, node.condX2, node.condY2};
    for (int value : values) {
        if (value < -kMaxCoordAbs || value > kMaxCoordAbs) {
            if (error) {
                *error = FormatTr(L"矩形坐标超出允许范围（±%d）", kMaxCoordAbs);
            }
            return false;
        }
    }
    return true;
}

std::wstring RectSummary(const BlueprintNode& node) {
    return L"(" + FormatInt(node.condX1) + L", " + FormatInt(node.condY1) + L") – (" + FormatInt(node.condX2) +
           L", " + FormatInt(node.condY2) + L")";
}

}  // namespace

// ---------------------------------------------------------------------------
// Names
// ---------------------------------------------------------------------------
const wchar_t* ScriptKindName(ScriptKind kind) {
    switch (kind) {
        case ScriptKind::Blueprint:
            return Tr(L"规则蓝图");
        case ScriptKind::Script:
        default:
            return Tr(L"顺序脚本");
    }
}

const wchar_t* ScriptKindHint(ScriptKind kind) {
    switch (kind) {
        case ScriptKind::Blueprint:
            return Tr(L"规则化自动脚本 · 节点图与条件分支");
        case ScriptKind::Script:
        default:
            return Tr(L"多步骤按序循环自动化");
    }
}

const wchar_t* NodeTypeName(NodeType type) {
    switch (type) {
        case NodeType::Start:
            return Tr(L"开始");
        case NodeType::Action:
            return Tr(L"动作");
        case NodeType::Condition:
            return Tr(L"判断");
        case NodeType::StateDetect:
            return Tr(L"状态检测");
        case NodeType::Broadcast:
            return Tr(L"广播");
        case NodeType::WaitBroadcast:
            return Tr(L"等待广播");
        case NodeType::SetVariable:
            return Tr(L"设置变量");
        case NodeType::End:
            return Tr(L"结束");
        default:
            return Tr(L"未知");
    }
}

const wchar_t* NodeTypeDescription(NodeType type) {
    switch (type) {
        case NodeType::Start:
            return Tr(L"每轮执行的起点，只能有一个开始节点。");
        case NodeType::Action:
            return Tr(L"执行一个鼠标、键盘或延时动作，完成后沿「下一步」继续。");
        case NodeType::Condition:
            return Tr(L"按预设条件判断，成立走「成立」分支，不成立走「不成立」分支。");
        case NodeType::StateDetect:
            return Tr(L"检测系统状态（像素颜色、窗口标题、进程等），匹配走「匹配」，否则走「不匹配」。");
        case NodeType::Broadcast:
            return Tr(L"发布一个命名信号（可附带文本），本次运行中后续节点可检测或等待它。");
        case NodeType::WaitBroadcast:
            return Tr(L"等待命名广播出现；收到走「收到」，超时走「超时」。");
        case NodeType::SetVariable:
            return Tr(L"对脚本变量做赋值、加或减，供判断节点比较。");
        case NodeType::End:
            return Tr(L"结束本轮执行，等待下一轮或运行结束。");
        default:
            return L"";
    }
}

const wchar_t* ConditionKindName(ConditionKind kind) {
    switch (kind) {
        case ConditionKind::VariableCompare:
            return Tr(L"变量比较");
        case ConditionKind::TimeBetween:
            return Tr(L"时间范围");
        case ConditionKind::SignalReceived:
            return Tr(L"已收到广播");
        case ConditionKind::KeyDown:
            return Tr(L"按键是否按下");
        case ConditionKind::MouseInRect:
            return Tr(L"鼠标在矩形内");
        default:
            return Tr(L"未知条件");
    }
}

const wchar_t* ConditionKindHint(ConditionKind kind) {
    switch (kind) {
        case ConditionKind::VariableCompare:
            return Tr(L"比较脚本变量与指定数值");
        case ConditionKind::TimeBetween:
            return Tr(L"当前本地时间是否在起止时间之间（支持跨午夜）");
        case ConditionKind::SignalReceived:
            return Tr(L"本次运行中是否已广播过指定信号");
        case ConditionKind::KeyDown:
            return Tr(L"指定按键当前是否处于按下状态");
        case ConditionKind::MouseInRect:
            return Tr(L"鼠标是否位于屏幕矩形区域内（含边界）");
        default:
            return L"";
    }
}

const wchar_t* DetectKindName(DetectKind kind) {
    switch (kind) {
        case DetectKind::PixelColor:
            return Tr(L"像素颜色");
        case DetectKind::ForegroundWindowTitle:
            return Tr(L"前台窗口标题");
        case DetectKind::WindowExists:
            return Tr(L"窗口是否存在");
        case DetectKind::ProcessRunning:
            return Tr(L"进程是否运行");
        default:
            return Tr(L"未知检测");
    }
}

const wchar_t* DetectKindHint(DetectKind kind) {
    switch (kind) {
        case DetectKind::PixelColor:
            return Tr(L"读取屏幕坐标处的像素颜色，与目标色在容差内视为匹配");
        case DetectKind::ForegroundWindowTitle:
            return Tr(L"当前前台窗口标题包含指定文本（不区分英文大小写）");
        case DetectKind::WindowExists:
            return Tr(L"任意顶层窗口标题包含指定文本");
        case DetectKind::ProcessRunning:
            return Tr(L"存在进程名包含指定文本的进程（可省略 .exe）");
        default:
            return L"";
    }
}

const wchar_t* CompareOpName(CompareOp op) {
    switch (op) {
        case CompareOp::Eq:
            return Tr(L"等于 (==)");
        case CompareOp::Ne:
            return Tr(L"不等于 (!=)");
        case CompareOp::Gt:
            return Tr(L"大于 (>)");
        case CompareOp::Lt:
            return Tr(L"小于 (<)");
        case CompareOp::Ge:
            return Tr(L"大于等于 (>=)");
        case CompareOp::Le:
            return Tr(L"小于等于 (<=)");
        default:
            return Tr(L"等于 (==)");
    }
}

const wchar_t* CompareOpSymbol(CompareOp op) {
    switch (op) {
        case CompareOp::Eq:
            return L"==";
        case CompareOp::Ne:
            return L"!=";
        case CompareOp::Gt:
            return L">";
        case CompareOp::Lt:
            return L"<";
        case CompareOp::Ge:
            return L">=";
        case CompareOp::Le:
            return L"<=";
        default:
            return L"==";
    }
}

const wchar_t* VarOpName(VarOp op) {
    switch (op) {
        case VarOp::Assign:
            return Tr(L"设为 (=)");
        case VarOp::Add:
            return Tr(L"加上 (+=)");
        case VarOp::Sub:
            return Tr(L"减去 (-=)");
        default:
            return Tr(L"设为 (=)");
    }
}

const wchar_t* VarOpSymbol(VarOp op) {
    switch (op) {
        case VarOp::Assign:
            return L"=";
        case VarOp::Add:
            return L"+=";
        case VarOp::Sub:
            return L"-=";
        default:
            return L"=";
    }
}

bool IsValidNodeType(int value) {
    return value >= 0 && value < kNodeTypeCount;
}

bool IsValidConditionKind(int value) {
    return value >= 0 && value < kConditionKindCount;
}

bool IsValidDetectKind(int value) {
    return value >= 0 && value < kDetectKindCount;
}

bool IsValidCompareOp(int value) {
    return value >= 0 && value < kCompareOpCount;
}

bool IsValidVarOp(int value) {
    return value >= 0 && value < kVarOpCount;
}

int NodeOutputCount(NodeType type) {
    switch (type) {
        case NodeType::End:
            return 0;
        case NodeType::Condition:
        case NodeType::StateDetect:
        case NodeType::WaitBroadcast:
            return 2;
        default:
            return 1;
    }
}

const wchar_t* NodeOutputLabel(NodeType type, int port) {
    switch (type) {
        case NodeType::Condition:
            return port == 0 ? Tr(L"成立") : Tr(L"不成立");
        case NodeType::StateDetect:
            return port == 0 ? Tr(L"匹配") : Tr(L"不匹配");
        case NodeType::WaitBroadcast:
            return port == 0 ? Tr(L"收到") : Tr(L"超时");
        case NodeType::End:
            return L"";
        default:
            return port == 0 ? Tr(L"下一步") : L"";
    }
}

bool NodePortIsBranch(NodeType type, int port) {
    return port == 1 && NodeOutputCount(type) == 2;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------
float NodeHeight(NodeType type) {
    const int rows = NodeOutputCount(type);
    if (rows <= 0) {
        return kNodePortsTop + 8.0f;
    }
    return kNodePortsTop + static_cast<float>(rows) * kNodePortRowHeight + 8.0f;
}

void NodeInputPin(const BlueprintNode& node, float& px, float& py) {
    px = static_cast<float>(node.x);
    py = static_cast<float>(node.y) + kNodePortsTop + kNodePortRowHeight * 0.5f;
}

void NodeOutputPin(const BlueprintNode& node, int port, float& px, float& py) {
    px = static_cast<float>(node.x) + kNodeWidth;
    py = static_cast<float>(node.y) + kNodePortsTop + kNodePortRowHeight * 0.5f +
         static_cast<float>(port) * kNodePortRowHeight;
}

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------
BlueprintNode MakeNode(NodeType type, int id, int x, int y) {
    BlueprintNode node;
    node.id = id;
    node.type = type;
    node.x = ClampInt(x, -kMaxNodeCoord, kMaxNodeCoord);
    node.y = ClampInt(y, -kMaxNodeCoord, kMaxNodeCoord);
    node.action.type = StepType::LeftClick;
    node.action.x = 0;
    node.action.y = 0;
    node.action.durationMs = 500;
    node.action.waitAfterMs = 200;
    node.action.enabled = true;
    switch (type) {
        case NodeType::Action:
            node.action.type = StepType::Delay;
            node.action.durationMs = 200;
            node.action.waitAfterMs = 0;
            break;
        case NodeType::Condition:
            node.condKind = ConditionKind::VariableCompare;
            node.condVar = Tr(L"计数");
            node.condOp = CompareOp::Ge;
            node.condValue = 1;
            break;
        case NodeType::StateDetect:
            node.detectKind = DetectKind::ProcessRunning;
            node.detText = L"notepad";
            node.detColor = L"#FFFFFF";
            break;
        case NodeType::Broadcast:
            node.sigName = Tr(L"信号1");
            node.sigPayload.clear();
            break;
        case NodeType::WaitBroadcast:
            node.sigName = Tr(L"信号1");
            node.sigTimeoutMs = 5000;
            node.sigLatch = true;
            break;
        case NodeType::SetVariable:
            node.varName = Tr(L"计数");
            node.varOp = VarOp::Add;
            node.varValue = 1;
            break;
        default:
            break;
    }
    return node;
}

ScriptDocument MakeDefaultDocument(ScriptKind kind, const AppPreferences& prefs) {
    ScriptDocument doc;
    doc.kind = kind;
    doc.name.clear();
    doc.loopCount = ClampInt(prefs.defaultLoopCount, 0, kMaxRounds);
    doc.loopIntervalMs = ClampInt(prefs.defaultLoopIntervalMs, 0, kMaxWaitMs);
    doc.startDelaySec = ClampInt(prefs.defaultStartDelaySec, 0, kMaxStartDelaySec);
    doc.minimizeOnStart = prefs.defaultMinimizeOnStart;
    if (kind == ScriptKind::Blueprint) {
        doc.graph.nodes.push_back(MakeNode(NodeType::Start, 1, 80, 200));
    }
    return doc;
}

ScriptDocument MakeSampleBlueprint(const AppPreferences& prefs) {
    ScriptDocument doc = MakeDefaultDocument(ScriptKind::Blueprint, prefs);
    doc.name = Tr(L"示例蓝图");
    doc.loopCount = 3;
    doc.loopIntervalMs = 200;
    doc.startDelaySec = 1;
    doc.minimizeOnStart = false;
    BlueprintGraph& g = doc.graph;
    g.nodes.clear();
    g.links.clear();

    g.nodes.push_back(MakeNode(NodeType::Start, 1, 30, 200));

    BlueprintNode setVar = MakeNode(NodeType::SetVariable, 2, 250, 200);
    setVar.varName = Tr(L"轮次计数");
    setVar.varOp = VarOp::Add;
    setVar.varValue = 1;
    g.nodes.push_back(setVar);

    BlueprintNode cond = MakeNode(NodeType::Condition, 3, 470, 200);
    cond.condKind = ConditionKind::VariableCompare;
    cond.condVar = Tr(L"轮次计数");
    cond.condOp = CompareOp::Ge;
    cond.condValue = 2;
    g.nodes.push_back(cond);

    BlueprintNode broadcast = MakeNode(NodeType::Broadcast, 4, 720, 90);
    broadcast.sigName = Tr(L"完成两轮");
    broadcast.sigPayload = Tr(L"轮次计数达到 2");
    g.nodes.push_back(broadcast);

    BlueprintNode delayFalse = MakeNode(NodeType::Action, 5, 720, 320);
    delayFalse.action.type = StepType::Delay;
    delayFalse.action.durationMs = 120;
    delayFalse.action.waitAfterMs = 0;
    g.nodes.push_back(delayFalse);

    BlueprintNode wait = MakeNode(NodeType::WaitBroadcast, 6, 970, 90);
    wait.sigName = Tr(L"完成两轮");
    wait.sigTimeoutMs = 500;
    wait.sigLatch = true;
    g.nodes.push_back(wait);

    BlueprintNode delayDone = MakeNode(NodeType::Action, 7, 1210, 90);
    delayDone.action.type = StepType::Delay;
    delayDone.action.durationMs = 80;
    delayDone.action.waitAfterMs = 0;
    g.nodes.push_back(delayDone);

    g.nodes.push_back(MakeNode(NodeType::End, 8, 1450, 90));

    BlueprintNode detect = MakeNode(NodeType::StateDetect, 9, 970, 320);
    detect.detectKind = DetectKind::ProcessRunning;
    detect.detText = L"ClickFlow";
    g.nodes.push_back(detect);

    g.nodes.push_back(MakeNode(NodeType::End, 10, 1220, 320));

    AddOrReplaceLink(g, 1, 0, 2);
    AddOrReplaceLink(g, 2, 0, 3);
    AddOrReplaceLink(g, 3, 0, 4);
    AddOrReplaceLink(g, 3, 1, 5);
    AddOrReplaceLink(g, 4, 0, 6);
    AddOrReplaceLink(g, 6, 0, 7);
    AddOrReplaceLink(g, 6, 1, 8);
    AddOrReplaceLink(g, 7, 0, 8);
    AddOrReplaceLink(g, 5, 0, 9);
    AddOrReplaceLink(g, 9, 0, 10);
    AddOrReplaceLink(g, 9, 1, 10);
    return doc;
}

BlueprintNode* FindNode(BlueprintGraph& graph, int id) {
    for (BlueprintNode& node : graph.nodes) {
        if (node.id == id) {
            return &node;
        }
    }
    return nullptr;
}

const BlueprintNode* FindNode(const BlueprintGraph& graph, int id) {
    for (const BlueprintNode& node : graph.nodes) {
        if (node.id == id) {
            return &node;
        }
    }
    return nullptr;
}

int FindLinkIndex(const BlueprintGraph& graph, int fromId, int port) {
    for (size_t i = 0; i < graph.links.size(); ++i) {
        if (graph.links[i].fromId == fromId && graph.links[i].port == port) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool AddOrReplaceLink(BlueprintGraph& graph, int fromId, int port, int toId) {
    if (fromId == toId) {
        return false;
    }
    const BlueprintNode* from = FindNode(graph, fromId);
    if (from == nullptr) {
        return false;
    }
    if (port < 0 || port >= NodeOutputCount(from->type)) {
        return false;
    }
    const BlueprintNode* to = FindNode(graph, toId);
    if (to == nullptr || to->type == NodeType::Start) {
        return false;
    }
    const int existing = FindLinkIndex(graph, fromId, port);
    if (existing >= 0) {
        graph.links[static_cast<size_t>(existing)].toId = toId;
        return true;
    }
    if (static_cast<int>(graph.links.size()) >= kMaxLinks) {
        return false;
    }
    BlueprintLink link;
    link.fromId = fromId;
    link.port = port;
    link.toId = toId;
    graph.links.push_back(link);
    return true;
}

void RemoveLinksForNode(BlueprintGraph& graph, int nodeId) {
    graph.links.erase(std::remove_if(graph.links.begin(), graph.links.end(),
                                     [nodeId](const BlueprintLink& link) {
                                         return link.fromId == nodeId || link.toId == nodeId;
                                     }),
                      graph.links.end());
}

void RemoveNode(BlueprintGraph& graph, int nodeId) {
    RemoveLinksForNode(graph, nodeId);
    graph.nodes.erase(std::remove_if(graph.nodes.begin(), graph.nodes.end(),
                                     [nodeId](const BlueprintNode& node) { return node.id == nodeId; }),
                      graph.nodes.end());
}

int NextNodeId(const BlueprintGraph& graph) {
    int maxId = 0;
    for (const BlueprintNode& node : graph.nodes) {
        maxId = std::max(maxId, node.id);
    }
    return maxId + 1;
}

int CountNodesOfType(const BlueprintGraph& graph, NodeType type) {
    int count = 0;
    for (const BlueprintNode& node : graph.nodes) {
        if (node.type == type) {
            ++count;
        }
    }
    return count;
}

void ClampNode(BlueprintNode& node) {
    node.x = ClampInt(node.x, -kMaxNodeCoord, kMaxNodeCoord);
    node.y = ClampInt(node.y, -kMaxNodeCoord, kMaxNodeCoord);
    node.action.x = ClampInt(node.action.x, -kMaxCoordAbs, kMaxCoordAbs);
    node.action.y = ClampInt(node.action.y, -kMaxCoordAbs, kMaxCoordAbs);
    node.action.durationMs = ClampInt(node.action.durationMs, 0, kMaxWaitMs);
    node.action.waitAfterMs = ClampInt(node.action.waitAfterMs, 0, kMaxWaitMs);
    node.action.key = Truncate(TrimWhitespace(node.action.key), static_cast<size_t>(kMaxKeyLen));
    if (node.action.text.size() > static_cast<size_t>(kMaxTextLen)) {
        node.action.text.resize(kMaxTextLen);
    }
    node.condVar = Truncate(TrimWhitespace(node.condVar), static_cast<size_t>(kMaxVarNameLen));
    node.condSignal = Truncate(TrimWhitespace(node.condSignal), static_cast<size_t>(kMaxSignalLen));
    node.condKey = Truncate(TrimWhitespace(node.condKey), static_cast<size_t>(kMaxKeyLen));
    node.condTimeStart = Truncate(TrimWhitespace(node.condTimeStart), 8);
    node.condTimeEnd = Truncate(TrimWhitespace(node.condTimeEnd), 8);
    node.condValue = ClampInt(node.condValue, -kMaxVarValue, kMaxVarValue);
    node.condX1 = ClampInt(node.condX1, -kMaxCoordAbs, kMaxCoordAbs);
    node.condY1 = ClampInt(node.condY1, -kMaxCoordAbs, kMaxCoordAbs);
    node.condX2 = ClampInt(node.condX2, -kMaxCoordAbs, kMaxCoordAbs);
    node.condY2 = ClampInt(node.condY2, -kMaxCoordAbs, kMaxCoordAbs);
    node.detX = ClampInt(node.detX, -kMaxCoordAbs, kMaxCoordAbs);
    node.detY = ClampInt(node.detY, -kMaxCoordAbs, kMaxCoordAbs);
    node.detColor = Truncate(TrimWhitespace(node.detColor), static_cast<size_t>(kMaxColorTextLen));
    node.detTolerance = ClampInt(node.detTolerance, 0, 255);
    node.detText = Truncate(TrimWhitespace(node.detText), 128);
    node.sigName = Truncate(TrimWhitespace(node.sigName), static_cast<size_t>(kMaxSignalLen));
    node.sigPayload = Truncate(node.sigPayload, 128);
    node.sigTimeoutMs = ClampInt(node.sigTimeoutMs, 0, kMaxWaitMs);
    node.varName = Truncate(TrimWhitespace(node.varName), static_cast<size_t>(kMaxVarNameLen));
    node.varValue = ClampInt(node.varValue, -kMaxVarValue, kMaxVarValue);
}

void ClampDocument(ScriptDocument& doc) {
    doc.name = Truncate(TrimWhitespace(doc.name), static_cast<size_t>(kMaxDocNameLen));
    doc.loopCount = ClampInt(doc.loopCount, 0, kMaxRounds);
    doc.loopIntervalMs = ClampInt(doc.loopIntervalMs, 0, kMaxWaitMs);
    doc.startDelaySec = ClampInt(doc.startDelaySec, 0, kMaxStartDelaySec);
    if (doc.steps.size() > static_cast<size_t>(kMaxSteps)) {
        doc.steps.resize(static_cast<size_t>(kMaxSteps));
    }
    for (Step& step : doc.steps) {
        step.x = ClampInt(step.x, -kMaxCoordAbs, kMaxCoordAbs);
        step.y = ClampInt(step.y, -kMaxCoordAbs, kMaxCoordAbs);
        step.durationMs = ClampInt(step.durationMs, 0, kMaxWaitMs);
        step.waitAfterMs = ClampInt(step.waitAfterMs, 0, kMaxWaitMs);
        step.key = Truncate(TrimWhitespace(step.key), static_cast<size_t>(kMaxKeyLen));
        if (step.text.size() > static_cast<size_t>(kMaxTextLen)) {
            step.text.resize(static_cast<size_t>(kMaxTextLen));
        }
    }
    if (doc.graph.nodes.size() > static_cast<size_t>(kMaxNodes)) {
        doc.graph.nodes.resize(static_cast<size_t>(kMaxNodes));
    }
    for (BlueprintNode& node : doc.graph.nodes) {
        ClampNode(node);
    }
    // Drop links that reference removed nodes.
    doc.graph.links.erase(std::remove_if(doc.graph.links.begin(), doc.graph.links.end(),
                                         [&doc](const BlueprintLink& link) {
                                             return FindNode(doc.graph, link.fromId) == nullptr ||
                                                    FindNode(doc.graph, link.toId) == nullptr;
                                         }),
                          doc.graph.links.end());
    if (doc.graph.links.size() > static_cast<size_t>(kMaxLinks)) {
        doc.graph.links.resize(static_cast<size_t>(kMaxLinks));
    }
}

// ---------------------------------------------------------------------------
// Summaries
// ---------------------------------------------------------------------------
std::wstring NodeDisplayTitle(const BlueprintNode& node) {
    switch (node.type) {
        case NodeType::Action:
            return std::wstring(NodeTypeName(node.type)) + L" · " + StepTypeName(node.action.type);
        case NodeType::Condition:
            return std::wstring(NodeTypeName(node.type)) + L" · " + ConditionKindName(node.condKind);
        case NodeType::StateDetect:
            return std::wstring(NodeTypeName(node.type)) + L" · " + DetectKindName(node.detectKind);
        case NodeType::SetVariable:
            return std::wstring(NodeTypeName(node.type)) + L" · " + VarOpSymbol(node.varOp);
        default:
            return NodeTypeName(node.type);
    }
}

std::wstring NodeSummary(const BlueprintNode& node) {
    switch (node.type) {
        case NodeType::Start:
            return Tr(L"每轮从这里开始");
        case NodeType::End:
            return Tr(L"结束本轮执行");
        case NodeType::Action: {
            std::wstring text = FormatStepParameter(node.action);
            if (node.action.type != StepType::Delay && node.action.waitAfterMs > 0) {
                text += FormatTr(L" · 后等 %d ms", node.action.waitAfterMs);
            }
            return text;
        }
        case NodeType::Condition:
            switch (node.condKind) {
                case ConditionKind::VariableCompare:
                    return node.condVar + L" " + CompareOpSymbol(node.condOp) + L" " + FormatInt(node.condValue);
                case ConditionKind::TimeBetween:
                    return node.condTimeStart + L" – " + node.condTimeEnd;
                case ConditionKind::SignalReceived:
                    return FormatTr(L"已广播：%ls", node.condSignal.c_str());
                case ConditionKind::KeyDown:
                    return FormatTr(L"按下 %ls", node.condKey.c_str());
                case ConditionKind::MouseInRect:
                    return RectSummary(node);
                default:
                    return L"";
            }
        case NodeType::StateDetect:
            switch (node.detectKind) {
                case DetectKind::PixelColor:
                    return L"(" + FormatInt(node.detX) + L", " + FormatInt(node.detY) + L") " + node.detColor +
                           L" ±" + FormatInt(node.detTolerance);
                case DetectKind::ForegroundWindowTitle:
                    return FormatTr(L"标题包含：%ls", node.detText.c_str());
                case DetectKind::WindowExists:
                    return FormatTr(L"窗口包含：%ls", node.detText.c_str());
                case DetectKind::ProcessRunning:
                    return FormatTr(L"进程：%ls", node.detText.c_str());
                default:
                    return L"";
            }
        case NodeType::Broadcast: {
            std::wstring text = FormatTr(L"信号：%ls", node.sigName.c_str());
            if (!node.sigPayload.empty()) {
                text += L" · " + node.sigPayload;
            }
            return text;
        }
        case NodeType::WaitBroadcast: {
            std::wstring text = FormatTr(L"信号：%ls", node.sigName.c_str());
            if (node.sigLatch) {
                text += Tr(L" · 已广播可通过");
            }
            text += node.sigTimeoutMs > 0 ? FormatTr(L" · 超时 %d ms", node.sigTimeoutMs) : std::wstring(Tr(L" · 不超时"));
            return text;
        }
        case NodeType::SetVariable:
            return node.varName + L" " + VarOpSymbol(node.varOp) + L" " + FormatInt(node.varValue);
        default:
            return L"";
    }
}

std::wstring FormatBlueprintStats(const BlueprintGraph& graph) {
    return FormatTr(L"节点 %d · 连线 %d", static_cast<int>(graph.nodes.size()), static_cast<int>(graph.links.size()));
}

// ---------------------------------------------------------------------------
// Parsing helpers
// ---------------------------------------------------------------------------
bool ParseClockTime(const std::wstring& text, int& secondsOfDay) {
    const std::wstring trimmed = TrimWhitespace(text);
    if (trimmed.empty()) {
        return false;
    }
    const size_t firstColon = trimmed.find(L':');
    if (firstColon == std::wstring::npos) {
        return false;
    }
    const size_t secondColon = trimmed.find(L':', firstColon + 1);
    const std::wstring hourPart = trimmed.substr(0, firstColon);
    std::wstring minutePart;
    std::wstring secondPart = L"0";
    if (secondColon == std::wstring::npos) {
        minutePart = trimmed.substr(firstColon + 1);
    } else {
        if (trimmed.find(L':', secondColon + 1) != std::wstring::npos) {
            return false;
        }
        minutePart = trimmed.substr(firstColon + 1, secondColon - firstColon - 1);
        secondPart = trimmed.substr(secondColon + 1);
    }
    if (!IsAllDigits(hourPart) || !IsAllDigits(minutePart) || !IsAllDigits(secondPart)) {
        return false;
    }
    if (hourPart.size() > 2 || minutePart.size() > 2 || secondPart.size() > 2) {
        return false;
    }
    const int hours = std::stoi(hourPart);
    const int minutes = std::stoi(minutePart);
    const int seconds = std::stoi(secondPart);
    if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59 || seconds < 0 || seconds > 59) {
        return false;
    }
    secondsOfDay = hours * 3600 + minutes * 60 + seconds;
    return true;
}

bool ParseHexColor(const std::wstring& text, COLORREF& out) {
    std::wstring trimmed = TrimWhitespace(text);
    if (!trimmed.empty() && trimmed[0] == L'#') {
        trimmed.erase(0, 1);
    }
    if (trimmed.size() != 6) {
        return false;
    }
    int digits[6];
    for (int i = 0; i < 6; ++i) {
        digits[i] = HexValue(trimmed[static_cast<size_t>(i)]);
        if (digits[i] < 0) {
            return false;
        }
    }
    const int r = (digits[0] << 4) | digits[1];
    const int g = (digits[2] << 4) | digits[3];
    const int b = (digits[4] << 4) | digits[5];
    out = RGB(r, g, b);
    return true;
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------
bool ValidateNode(const BlueprintNode& node, std::wstring* error) {
    auto fail = [&](const std::wstring& detail) {
        if (error) {
            *error = FormatTr(L"节点 #%d（%ls）：%ls", node.id, NodeTypeName(node.type), detail.c_str());
        }
        return false;
    };

    if (!IsValidNodeType(static_cast<int>(node.type))) {
        return fail(Tr(L"节点类型无效"));
    }
    switch (node.type) {
        case NodeType::Start:
        case NodeType::End:
            return true;
        case NodeType::Action: {
            std::wstring stepError;
            if (!ValidateStepFields(node.action, &stepError)) {
                return fail(stepError);
            }
            return true;
        }
        case NodeType::Condition:
            switch (node.condKind) {
                case ConditionKind::VariableCompare:
                    if (TrimWhitespace(node.condVar).empty()) {
                        return fail(Tr(L"请填写要比较的变量名"));
                    }
                    return true;
                case ConditionKind::TimeBetween: {
                    int start = 0;
                    int end = 0;
                    if (!ParseClockTime(node.condTimeStart, start) || !ParseClockTime(node.condTimeEnd, end)) {
                        return fail(Tr(L"时间格式应为 HH:MM 或 HH:MM:SS（例如 09:00）"));
                    }
                    return true;
                }
                case ConditionKind::SignalReceived:
                    if (TrimWhitespace(node.condSignal).empty()) {
                        return fail(Tr(L"请填写要检测的广播信号名"));
                    }
                    return true;
                case ConditionKind::KeyDown: {
                    if (IsModifierOnlyKey(node.condKey)) {
                        return true;
                    }
                    KeyCombo combo{};
                    std::wstring keyError;
                    if (!ParseKeyCombo(node.condKey, combo, &keyError)) {
                        return fail(FormatTr(L"按键格式无效，%ls", keyError.c_str()));
                    }
                    return true;
                }
                case ConditionKind::MouseInRect: {
                    std::wstring coordError;
                    if (!ValidateRectCoords(node, &coordError)) {
                        return fail(coordError);
                    }
                    return true;
                }
                default:
                    return fail(Tr(L"条件类型无效"));
            }
        case NodeType::StateDetect:
            switch (node.detectKind) {
                case DetectKind::PixelColor: {
                    if (node.detX < -kMaxCoordAbs || node.detX > kMaxCoordAbs || node.detY < -kMaxCoordAbs ||
                        node.detY > kMaxCoordAbs) {
                        return fail(FormatTr(L"像素坐标超出允许范围（±%d）", kMaxCoordAbs));
                    }
                    COLORREF color = 0;
                    if (!ParseHexColor(node.detColor, color)) {
                        return fail(Tr(L"颜色格式应为 #RRGGBB（例如 #FF8800）"));
                    }
                    if (node.detTolerance < 0 || node.detTolerance > 255) {
                        return fail(Tr(L"颜色容差应在 0–255 之间"));
                    }
                    return true;
                }
                case DetectKind::ForegroundWindowTitle:
                case DetectKind::WindowExists:
                    if (TrimWhitespace(node.detText).empty()) {
                        return fail(Tr(L"请填写窗口标题要包含的文本"));
                    }
                    return true;
                case DetectKind::ProcessRunning:
                    if (TrimWhitespace(node.detText).empty()) {
                        return fail(Tr(L"请填写进程名（例如 notepad 或 notepad.exe）"));
                    }
                    return true;
                default:
                    return fail(Tr(L"检测类型无效"));
            }
        case NodeType::Broadcast:
            if (TrimWhitespace(node.sigName).empty()) {
                return fail(Tr(L"请填写广播信号名"));
            }
            return true;
        case NodeType::WaitBroadcast:
            if (TrimWhitespace(node.sigName).empty()) {
                return fail(Tr(L"请填写要等待的广播信号名"));
            }
            if (node.sigTimeoutMs < 0 || node.sigTimeoutMs > kMaxWaitMs) {
                return fail(FormatTr(L"超时时间应在 0–%d ms 之间", kMaxWaitMs));
            }
            return true;
        case NodeType::SetVariable:
            if (TrimWhitespace(node.varName).empty()) {
                return fail(Tr(L"请填写变量名"));
            }
            if (node.varValue < -kMaxVarValue || node.varValue > kMaxVarValue) {
                return fail(FormatTr(L"变量数值超出允许范围（±%d）", kMaxVarValue));
            }
            return true;
        default:
            return fail(Tr(L"节点类型无效"));
    }
}

bool ValidateBlueprint(const BlueprintGraph& graph, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (graph.nodes.empty()) {
        if (error) {
            *error = Tr(L"蓝图是空的，请先添加「开始」节点并连接其他节点。");
        }
        return false;
    }
    if (graph.nodes.size() > static_cast<size_t>(kMaxNodes)) {
        return fail(FormatTr(L"节点数量超过上限（最多 %d 个）。", kMaxNodes));
    }

    const BlueprintNode* start = nullptr;
    int startCount = 0;
    for (const BlueprintNode& node : graph.nodes) {
        if (node.type == NodeType::Start) {
            start = &node;
            ++startCount;
        }
    }
    if (startCount == 0) {
        return fail(Tr(L"蓝图缺少「开始」节点，请右键空白处添加一个开始节点。"));
    }
    if (startCount > 1) {
        return fail(Tr(L"蓝图只能有一个「开始」节点，请删除多余的开始节点。"));
    }
    if (FindLinkIndex(graph, start->id, 0) < 0) {
        return fail(Tr(L"「开始」节点还没有连接到任何节点，请从它的输出端口拖出连线。"));
    }

    for (const BlueprintNode& node : graph.nodes) {
        std::wstring nodeError;
        if (!ValidateNode(node, &nodeError)) {
            if (error) {
                *error = nodeError;
            }
            return false;
        }
    }

    for (const BlueprintLink& link : graph.links) {
        const BlueprintNode* from = FindNode(graph, link.fromId);
        const BlueprintNode* to = FindNode(graph, link.toId);
        if (from == nullptr || to == nullptr) {
            return fail(Tr(L"存在指向已删除节点的连线，请删除该连线后重试。"));
        }
        if (link.port < 0 || link.port >= NodeOutputCount(from->type)) {
            return fail(FormatTr(L"节点 #%d 存在无效的输出端口连线。", from->id));
        }
    }
    return true;
}

}  // namespace clickflow
