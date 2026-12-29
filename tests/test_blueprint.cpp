#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "automation.h"
#include "blueprint.h"
#include "cfas.h"
#include "config.h"
#include "i18n.h"
#include "script.h"

using namespace clickflow;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition)                                                           \
    do {                                                                           \
        ++g_checks;                                                                \
        if (!(condition)) {                                                        \
            ++g_failures;                                                          \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);       \
        }                                                                          \
    } while (false)

#define CHECK_MSG(condition, message)                                              \
    do {                                                                           \
        ++g_checks;                                                                \
        if (!(condition)) {                                                        \
            ++g_failures;                                                          \
            std::printf("FAIL %s:%d: %s (%s)\n", __FILE__, __LINE__, #condition, message); \
        }                                                                          \
    } while (false)

bool Contains(const std::wstring& text, const wchar_t* needle) {
    return text.find(needle) != std::wstring::npos;
}

std::wstring TempFilePath(const wchar_t* name) {
    wchar_t directory[MAX_PATH]{};
    GetTempPathW(MAX_PATH, directory);
    return std::wstring(directory) + name;
}

bool WriteBytes(const std::wstring& path, const std::string& bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
    return ok != FALSE && written == bytes.size();
}

std::vector<unsigned char> ReadBytes(const std::wstring& path) {
    std::vector<unsigned char> bytes;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return bytes;
    }
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < 1024 * 1024) {
        bytes.resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        if (!ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr)) {
            bytes.clear();
        } else {
            bytes.resize(read);
        }
    }
    CloseHandle(file);
    return bytes;
}

bool SameStep(const Step& a, const Step& b) {
    return a.type == b.type && a.x == b.x && a.y == b.y && a.durationMs == b.durationMs &&
           a.waitAfterMs == b.waitAfterMs && a.enabled == b.enabled && a.key == b.key && a.text == b.text;
}

bool SameNode(const BlueprintNode& a, const BlueprintNode& b) {
    return a.id == b.id && a.type == b.type && a.x == b.x && a.y == b.y && SameStep(a.action, b.action) &&
           a.condKind == b.condKind && a.condVar == b.condVar && a.condOp == b.condOp && a.condValue == b.condValue &&
           a.condTimeStart == b.condTimeStart && a.condTimeEnd == b.condTimeEnd && a.condSignal == b.condSignal &&
           a.condKey == b.condKey && a.condX1 == b.condX1 && a.condY1 == b.condY1 && a.condX2 == b.condX2 &&
           a.condY2 == b.condY2 && a.detectKind == b.detectKind && a.detX == b.detX && a.detY == b.detY &&
           a.detColor == b.detColor && a.detTolerance == b.detTolerance && a.detText == b.detText &&
           a.sigName == b.sigName && a.sigPayload == b.sigPayload && a.sigTimeoutMs == b.sigTimeoutMs &&
           a.sigLatch == b.sigLatch && a.varName == b.varName && a.varOp == b.varOp && a.varValue == b.varValue;
}

int AddNode(BlueprintGraph& graph, BlueprintNode node) {
    node.id = NextNodeId(graph);
    graph.nodes.push_back(node);
    return node.id;
}

// A graph runner that records visited node ids per round.
struct RunRecorder {
    std::vector<int> visited;
    std::vector<int> rounds;
    ExecResult result = ExecResult::Failed;
    std::wstring error;
    BlueprintState state;
    ULONGLONG elapsedMs = 0;
};

RunRecorder RunGraph(const BlueprintGraph& graph, int loopCount, int intervalMs, int startDelayMs = 0,
                     int stopAfterMs = -1) {
    RunRecorder rec;
    HANDLE stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread stopper;
    if (stopAfterMs >= 0) {
        stopper = std::thread([stopEvent, stopAfterMs]() {
            Sleep(static_cast<DWORD>(stopAfterMs));
            SetEvent(stopEvent);
        });
    }
    LoopSettings settings;
    settings.loopCount = loopCount;
    settings.loopIntervalMs = intervalMs;
    settings.startDelayMs = startDelayMs;
    const ULONGLONG start = GetTickCount64();
    rec.result = RunBlueprint(
        graph, settings, stopEvent,
        [&rec](const BlueprintProgress& progress) {
            rec.visited.push_back(progress.nodeId);
            rec.rounds.push_back(progress.round);
        },
        &rec.error, &rec.state);
    rec.elapsedMs = GetTickCount64() - start;
    if (stopper.joinable()) {
        stopper.join();
    }
    CloseHandle(stopEvent);
    return rec;
}

std::wstring FormatClock(int secondsOfDay) {
    const int hours = secondsOfDay / 3600;
    const int minutes = (secondsOfDay % 3600) / 60;
    wchar_t buffer[16]{};
    swprintf_s(buffer, L"%02d:%02d", hours, minutes);
    return buffer;
}

void TestPreferencesRoundTrip() {
    AppPreferences defaults = MakeDefaultPreferences();
    CHECK(defaults.defaultLoopCount == 0);
    CHECK(defaults.defaultLoopIntervalMs == 300);
    CHECK(defaults.defaultStartDelaySec == 2);
    CHECK(defaults.defaultMinimizeOnStart);
    CHECK(defaults.pickCountdownSec == 3);
    CHECK(defaults.blueprintGridSnap);

    const std::wstring path = TempFilePath(L"clickflow_prefs_test.ini");
    DeleteFileW(path.c_str());
    AppPreferences prefs;
    std::wstring error;
    CHECK(!LoadPreferencesFile(path, prefs, &error));

    AppPreferences saved;
    saved.defaultLoopCount = 7;
    saved.defaultLoopIntervalMs = 450;
    saved.defaultStartDelaySec = 4;
    saved.defaultMinimizeOnStart = false;
    saved.pickCountdownSec = 6;
    saved.blueprintGridSnap = false;
    CHECK(SavePreferencesFile(path, saved, &error));

    AppPreferences loaded;
    CHECK(LoadPreferencesFile(path, loaded, &error));
    CHECK(loaded.defaultLoopCount == 7);
    CHECK(loaded.defaultLoopIntervalMs == 450);
    CHECK(loaded.defaultStartDelaySec == 4);
    CHECK(!loaded.defaultMinimizeOnStart);
    CHECK(loaded.pickCountdownSec == 6);
    CHECK(!loaded.blueprintGridSnap);

    const std::wstring badPath = TempFilePath(L"clickflow_prefs_bad.ini");
    CHECK(WriteBytes(badPath, "version=9\r\npick_countdown_sec=99\r\n"));
    CHECK(!LoadPreferencesFile(badPath, loaded, &error));
    CHECK(Contains(error, L"版本"));
    DeleteFileW(badPath.c_str());
    DeleteFileW(path.c_str());
}

void TestCfasScriptRoundTrip() {
    const std::wstring path = TempFilePath(L"clickflow_roundtrip_script.cfas");
    ScriptDocument doc;
    doc.kind = ScriptKind::Script;
    doc.name = L"测试脚本 🚀 中文";
    doc.loopCount = 5;
    doc.loopIntervalMs = 450;
    doc.startDelaySec = 3;
    doc.minimizeOnStart = false;

    Step click;
    click.type = StepType::LeftClick;
    click.x = 100;
    click.y = -200;
    click.waitAfterMs = 150;
    doc.steps.push_back(click);

    Step key;
    key.type = StepType::KeyPress;
    key.key = L"Ctrl+C";
    key.waitAfterMs = 80;
    doc.steps.push_back(key);

    Step text;
    text.type = StepType::TextInput;
    text.text = L"你好，ClickFlow = test\\path";
    doc.steps.push_back(text);

    Step delay;
    delay.type = StepType::Delay;
    delay.durationMs = 750;
    doc.steps.push_back(delay);

    Step right;
    right.type = StepType::RightClick;
    right.x = 320;
    right.y = 240;
    right.enabled = false;
    doc.steps.push_back(right);

    std::wstring error;
    CHECK(SaveDocumentFile(path, doc, &error));

    const std::vector<unsigned char> bytes = ReadBytes(path);
    CHECK(bytes.size() > 8);
    if (bytes.size() > 8) {
        CHECK(bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF);
        const char* headerText = reinterpret_cast<const char*>(bytes.data() + 3);
        CHECK(std::strncmp(headerText, "CFAS/1\r\n", 8) == 0);
    }

    ScriptDocument loaded;
    CHECK(LoadDocumentFile(path, loaded, &error));
    CHECK(loaded.kind == ScriptKind::Script);
    CHECK(loaded.name == doc.name);
    CHECK(loaded.loopCount == 5);
    CHECK(loaded.loopIntervalMs == 450);
    CHECK(loaded.startDelaySec == 3);
    CHECK(!loaded.minimizeOnStart);
    CHECK(loaded.steps.size() == 5);
    if (loaded.steps.size() == 5) {
        for (size_t i = 0; i < 5; ++i) {
            CHECK(SameStep(loaded.steps[i], doc.steps[i]));
        }
    }
    CHECK(loaded.graph.nodes.empty());
    DeleteFileW(path.c_str());
}

void TestCfasBlueprintRoundTrip() {
    const std::wstring path = TempFilePath(L"clickflow_roundtrip_blueprint.cfas");
    AppPreferences prefs = MakeDefaultPreferences();
    ScriptDocument doc = MakeSampleBlueprint(prefs);
    CHECK(ValidateBlueprint(doc.graph, nullptr));

    // Add a node that carries every kind of parameter to exercise all fields.
    BlueprintNode extra = MakeNode(NodeType::Action, 50, 300, 520);
    extra.action.type = StepType::TextInput;
    extra.action.text = L"蓝图输入 = 中文 🚀";
    extra.action.waitAfterMs = 120;
    extra.action.enabled = false;
    extra.condKind = ConditionKind::MouseInRect;
    extra.condVar = L"变量甲";
    extra.condOp = CompareOp::Le;
    extra.condValue = -42;
    extra.condTimeStart = L"22:30";
    extra.condTimeEnd = L"06:15";
    extra.condSignal = L"信号乙";
    extra.condKey = L"Ctrl+C";
    extra.condX1 = -10;
    extra.condY1 = 20;
    extra.condX2 = 300;
    extra.condY2 = 400;
    extra.detectKind = DetectKind::PixelColor;
    extra.detX = 640;
    extra.detY = 480;
    extra.detColor = L"#1E88E5";
    extra.detTolerance = 33;
    extra.detText = L"记事本";
    extra.sigName = L"完成";
    extra.sigPayload = L"载荷内容";
    extra.sigTimeoutMs = 1234;
    extra.sigLatch = false;
    extra.varName = L"计数器";
    extra.varOp = VarOp::Sub;
    extra.varValue = 9;
    doc.graph.nodes.push_back(extra);
    AddOrReplaceLink(doc.graph, 7, 0, 50);

    std::wstring error;
    CHECK(SaveDocumentFile(path, doc, &error));

    ScriptDocument loaded;
    CHECK(LoadDocumentFile(path, loaded, &error));
    CHECK(loaded.kind == ScriptKind::Blueprint);
    CHECK(loaded.name == L"示例蓝图");
    CHECK(loaded.loopCount == 3);
    CHECK(loaded.loopIntervalMs == 200);
    CHECK(loaded.startDelaySec == 1);
    CHECK(!loaded.minimizeOnStart);
    CHECK(loaded.steps.empty());
    CHECK(loaded.graph.nodes.size() == doc.graph.nodes.size());
    if (loaded.graph.nodes.size() == doc.graph.nodes.size()) {
        for (size_t i = 0; i < doc.graph.nodes.size(); ++i) {
            CHECK(SameNode(loaded.graph.nodes[i], doc.graph.nodes[i]));
        }
    }
    CHECK(loaded.graph.links.size() == doc.graph.links.size());
    if (loaded.graph.links.size() == doc.graph.links.size()) {
        for (size_t i = 0; i < doc.graph.links.size(); ++i) {
            CHECK(loaded.graph.links[i].fromId == doc.graph.links[i].fromId);
            CHECK(loaded.graph.links[i].port == doc.graph.links[i].port);
            CHECK(loaded.graph.links[i].toId == doc.graph.links[i].toId);
        }
    }
    CHECK(ValidateBlueprint(loaded.graph, nullptr));
    DeleteFileW(path.c_str());
}

void TestCfasErrorsAndTolerance() {
    const std::wstring path = TempFilePath(L"clickflow_cfas_edge.cfas");
    ScriptDocument doc;
    std::wstring error;

    CHECK(WriteBytes(path, "CFAS/2\r\nkind=script\r\n"));
    CHECK(!LoadDocumentFile(path, doc, &error));
    CHECK(Contains(error, L"版本"));

    CHECK(WriteBytes(path, "hello=world\r\nfoo=bar\r\n"));
    CHECK(!LoadDocumentFile(path, doc, &error));
    CHECK(Contains(error, L"CFAS"));

    CHECK(WriteBytes(path, ""));
    CHECK(!LoadDocumentFile(path, doc, &error));

    const std::string tolerant =
        "CFAS/1\r\n"
        "# comment line\r\n"
        "kind=blueprint\r\n"
        "name=plain-name\r\n"
        "loop_count=99999999\r\n"
        "loop_interval_ms=-5\r\n"
        "start_delay_sec=999999\r\n"
        "node_count=5\r\n"
        "node.0.id=2\r\n"
        "node.0.type=0\r\n"
        "node.0.x=99999999\r\n"
        "node.1.id=2\r\n"
        "node.1.type=1\r\n"
        "node.1.action_type=99\r\n"
        "node.1.action_x=9999999\r\n"
        "node.1.action_y=-9999999\r\n"
        "node.2.id=5\r\n"
        "node.2.type=99\r\n"
        "node.3.type=1\r\n"
        "node.3.action_type=6\r\n"
        "node.3.action_duration=-50\r\n"
        "node.4.id=7\r\n"
        "node.4.type=2\r\n"
        "node.4.cond_type=99\r\n"
        "link_count=10\r\n"
        "link.0.from=2\r\n"
        "link.0.port=0\r\n"
        "link.0.to=5\r\n"
        "link.1.from=2\r\n"
        "link.1.port=0\r\n"
        "link.1.to=7\r\n"
        "link.2.from=5\r\n"
        "link.2.port=0\r\n"
        "link.2.to=2\r\n"
        "link.3.from=2\r\n"
        "link.3.port=9\r\n"
        "link.3.to=7\r\n"
        "link.4.from=999\r\n"
        "link.4.port=0\r\n"
        "link.4.to=2\r\n"
        "link.5.from=7\r\n"
        "link.5.port=0\r\n"
        "link.5.to=2\r\n";
    CHECK(WriteBytes(path, tolerant));
    CHECK(LoadDocumentFile(path, doc, &error));
    CHECK(doc.kind == ScriptKind::Blueprint);
    CHECK(doc.name == L"plain-name");
    CHECK(doc.loopCount == kMaxRounds);
    CHECK(doc.loopIntervalMs == 0);
    CHECK(doc.startDelaySec == kMaxStartDelaySec);
    CHECK(doc.graph.nodes.size() == 5);
    if (doc.graph.nodes.size() == 5) {
        CHECK(doc.graph.nodes[0].id == 2);
        CHECK(doc.graph.nodes[0].type == NodeType::Start);
        CHECK(doc.graph.nodes[0].x == kMaxNodeCoord);
        // Duplicate id is repaired, unknown node type falls back to Action.
        CHECK(doc.graph.nodes[1].id != 2 && doc.graph.nodes[1].id != 7 && doc.graph.nodes[1].id != 5);
        CHECK(doc.graph.nodes[1].type == NodeType::Action);
        CHECK(doc.graph.nodes[1].action.type == StepType::LeftClick);
        CHECK(doc.graph.nodes[1].action.x == kMaxCoordAbs);
        CHECK(doc.graph.nodes[1].action.y == -kMaxCoordAbs);
        CHECK(doc.graph.nodes[2].id == 5);
        CHECK(doc.graph.nodes[2].type == NodeType::Action);
        CHECK(doc.graph.nodes[3].id != doc.graph.nodes[1].id && doc.graph.nodes[3].id != 2 &&
              doc.graph.nodes[3].id != 5 && doc.graph.nodes[3].id != 7);
        CHECK(doc.graph.nodes[3].action.type == StepType::Delay);
        CHECK(doc.graph.nodes[3].action.durationMs == 0);
        CHECK(doc.graph.nodes[4].id == 7);
        CHECK(doc.graph.nodes[4].type == NodeType::Condition);
        CHECK(doc.graph.nodes[4].condKind == ConditionKind::VariableCompare);
    }
    // Only the first valid wire from start port 0 survives.
    CHECK(doc.graph.links.size() == 1);
    if (doc.graph.links.size() == 1) {
        CHECK(doc.graph.links[0].fromId == 2 && doc.graph.links[0].port == 0 && doc.graph.links[0].toId == 5);
    }
    DeleteFileW(path.c_str());
}

void TestLegacyImportExport() {
    const std::wstring iniPath = TempFilePath(L"legacy_demo_script.ini");
    const std::wstring exportPath = TempFilePath(L"legacy_export_script.ini");
    const std::string ini =
        "version=1\r\n"
        "loop_count=4\r\n"
        "loop_interval_ms=250\r\n"
        "start_delay_sec=1\r\n"
        "minimize_on_start=0\r\n"
        "step_count=2\r\n"
        "step.0.type=0\r\n"
        "step.0.x=120\r\n"
        "step.0.y=240\r\n"
        "step.0.duration=500\r\n"
        "step.0.wait=100\r\n"
        "step.0.enabled=1\r\n"
        "step.0.key=hex:\r\n"
        "step.0.text=hex:\r\n"
        "step.1.type=5\r\n"
        "step.1.x=0\r\n"
        "step.1.y=0\r\n"
        "step.1.duration=500\r\n"
        "step.1.wait=0\r\n"
        "step.1.enabled=1\r\n"
        "step.1.key=hex:\r\n"
        "step.1.text=hex:e4bda0e5a5bd\r\n";
    CHECK(WriteBytes(iniPath, ini));

    ScriptDocument doc;
    std::wstring error;
    CHECK(LoadDocumentFile(iniPath, doc, &error));
    CHECK(doc.kind == ScriptKind::Script);
    CHECK(doc.name == L"legacy_demo_script");
    CHECK(doc.loopCount == 4);
    CHECK(doc.loopIntervalMs == 250);
    CHECK(doc.startDelaySec == 1);
    CHECK(!doc.minimizeOnStart);
    CHECK(doc.steps.size() == 2);
    if (doc.steps.size() == 2) {
        CHECK(doc.steps[0].type == StepType::LeftClick && doc.steps[0].x == 120 && doc.steps[0].y == 240);
        CHECK(doc.steps[1].type == StepType::TextInput && doc.steps[1].text == L"你好");
    }

    CHECK(ExportLegacyIni(exportPath, doc, &error));
    AppConfig legacy;
    CHECK(LoadConfigFile(exportPath, legacy, &error));
    CHECK(legacy.loopCount == 4);
    CHECK(legacy.steps.size() == 2);
    if (legacy.steps.size() == 2) {
        CHECK(legacy.steps[1].text == L"你好");
    }

    // The same CFAS content can be saved as a legacy ini and re-imported.
    const std::wstring cfasPath = TempFilePath(L"legacy_roundtrip.cfas");
    CHECK(SaveDocumentFile(cfasPath, doc, &error));
    ScriptDocument again;
    CHECK(LoadDocumentFile(cfasPath, again, &error));
    CHECK(again.name == L"legacy_demo_script");
    CHECK(again.steps.size() == 2);

    DeleteFileW(iniPath.c_str());
    DeleteFileW(exportPath.c_str());
    DeleteFileW(cfasPath.c_str());
}

void TestGraphHelpersAndValidation() {
    CHECK(NodeOutputCount(NodeType::Start) == 1);
    CHECK(NodeOutputCount(NodeType::Action) == 1);
    CHECK(NodeOutputCount(NodeType::Condition) == 2);
    CHECK(NodeOutputCount(NodeType::StateDetect) == 2);
    CHECK(NodeOutputCount(NodeType::Broadcast) == 1);
    CHECK(NodeOutputCount(NodeType::WaitBroadcast) == 2);
    CHECK(NodeOutputCount(NodeType::SetVariable) == 1);
    CHECK(NodeOutputCount(NodeType::End) == 0);
    CHECK(std::wstring(NodeOutputLabel(NodeType::Condition, 0)) == L"成立");
    CHECK(std::wstring(NodeOutputLabel(NodeType::Condition, 1)) == L"不成立");
    CHECK(std::wstring(NodeOutputLabel(NodeType::StateDetect, 0)) == L"匹配");
    CHECK(std::wstring(NodeOutputLabel(NodeType::WaitBroadcast, 1)) == L"超时");
    CHECK(NodePortIsBranch(NodeType::Condition, 1));
    CHECK(!NodePortIsBranch(NodeType::Action, 0));

    AppPreferences prefs = MakeDefaultPreferences();
    ScriptDocument doc = MakeDefaultDocument(ScriptKind::Blueprint, prefs);
    CHECK(doc.kind == ScriptKind::Blueprint);
    CHECK(doc.graph.nodes.size() == 1 && doc.graph.nodes[0].type == NodeType::Start);
    std::wstring error;
    CHECK(!ValidateBlueprint(doc.graph, &error));
    CHECK(Contains(error, L"开始"));

    BlueprintGraph& g = doc.graph;
    const int startId = g.nodes[0].id;
    BlueprintNode delay = MakeNode(NodeType::Action, 2, 300, 200);
    g.nodes.push_back(delay);
    g.nodes.push_back(MakeNode(NodeType::End, 3, 560, 200));
    CHECK(ValidateBlueprint(g, &error) == false); // still not connected
    CHECK(AddOrReplaceLink(g, startId, 0, 2));
    CHECK(ValidateBlueprint(g, &error));
    CHECK(g.links.size() == 1);
    CHECK(!AddOrReplaceLink(g, startId, 0, startId)); // self link rejected
    CHECK(!AddOrReplaceLink(g, 2, 0, startId));       // cannot wire into Start
    CHECK(!AddOrReplaceLink(g, 2, 3, startId));       // invalid port
    CHECK(AddOrReplaceLink(g, startId, 0, 3));        // replaces the existing wire from port 0
    CHECK(g.links.size() == 1);
    CHECK(g.links[0].toId == 3);
    CHECK(ValidateBlueprint(g, &error));
    CHECK(AddOrReplaceLink(g, startId, 0, 2));
    CHECK(AddOrReplaceLink(g, 2, 0, 3));
    CHECK(g.links.size() == 2);
    CHECK(AddOrReplaceLink(g, 3, 0, 2) == false); // End has no output port

    // Second Start node is rejected.
    g.nodes.push_back(MakeNode(NodeType::Start, 4, 0, 0));
    CHECK(!ValidateBlueprint(g, &error));
    CHECK(Contains(error, L"只能有一个"));
    RemoveNode(g, 4);
    CHECK(ValidateBlueprint(g, &error));
    CHECK(FindNode(g, 4) == nullptr);

    // Removing a node removes its wires.
    RemoveNode(g, 2);
    CHECK(g.nodes.size() == 2);
    CHECK(g.links.empty());
    CHECK(!ValidateBlueprint(g, &error));

    // Node parameter validation.
    BlueprintNode node = MakeNode(NodeType::Condition, 9, 0, 0);
    node.condKind = ConditionKind::VariableCompare;
    node.condVar = L"";
    CHECK(!ValidateNode(node, &error));
    CHECK(Contains(error, L"变量名"));
    node.condVar = L"计数";
    CHECK(ValidateNode(node, &error));

    node.condKind = ConditionKind::TimeBetween;
    node.condTimeStart = L"25:00";
    CHECK(!ValidateNode(node, &error));
    node.condTimeStart = L"9:05";
    node.condTimeEnd = L"18:00:30";
    CHECK(ValidateNode(node, &error));

    node.condKind = ConditionKind::SignalReceived;
    node.condSignal = L"";
    CHECK(!ValidateNode(node, &error));
    node.condSignal = L"完成";
    CHECK(ValidateNode(node, &error));

    node.condKind = ConditionKind::KeyDown;
    node.condKey = L"Shift";
    CHECK(ValidateNode(node, &error));
    node.condKey = L"Ctrl+C";
    CHECK(ValidateNode(node, &error));
    node.condKey = L"NotAKeyXYZ";
    CHECK(!ValidateNode(node, &error));

    node.condKind = ConditionKind::MouseInRect;
    node.condX1 = kMaxCoordAbs + 1;
    CHECK(!ValidateNode(node, &error));
    node.condX1 = 0;
    CHECK(ValidateNode(node, &error));

    BlueprintNode detect = MakeNode(NodeType::StateDetect, 10, 0, 0);
    detect.detectKind = DetectKind::PixelColor;
    detect.detColor = L"#GGGGGG";
    CHECK(!ValidateNode(detect, &error));
    detect.detColor = L"#FF8800";
    CHECK(ValidateNode(detect, &error));
    detect.detTolerance = 300;
    CHECK(!ValidateNode(detect, &error));
    detect.detTolerance = 16;
    detect.detectKind = DetectKind::ProcessRunning;
    detect.detText = L"";
    CHECK(!ValidateNode(detect, &error));
    detect.detText = L"notepad";
    CHECK(ValidateNode(detect, &error));

    BlueprintNode broadcast = MakeNode(NodeType::Broadcast, 11, 0, 0);
    broadcast.sigName = L"";
    CHECK(!ValidateNode(broadcast, &error));
    broadcast.sigName = L"就绪";
    CHECK(ValidateNode(broadcast, &error));

    BlueprintNode wait = MakeNode(NodeType::WaitBroadcast, 12, 0, 0);
    wait.sigName = L"";
    CHECK(!ValidateNode(wait, &error));
    wait.sigName = L"就绪";
    wait.sigTimeoutMs = -1;
    CHECK(!ValidateNode(wait, &error));
    wait.sigTimeoutMs = 0;
    CHECK(ValidateNode(wait, &error));

    BlueprintNode setVar = MakeNode(NodeType::SetVariable, 13, 0, 0);
    setVar.varName = L"";
    CHECK(!ValidateNode(setVar, &error));
    setVar.varName = L"计数";
    CHECK(ValidateNode(setVar, &error));

    BlueprintNode action = MakeNode(NodeType::Action, 14, 0, 0);
    action.action.type = StepType::KeyPress;
    action.action.key = L"";
    CHECK(!ValidateNode(action, &error));
    CHECK(Contains(error, L"按键"));
    action.action.type = StepType::LeftClick;
    action.action.x = kMaxCoordAbs + 5;
    CHECK(!ValidateNode(action, &error));

    // Summary strings stay informative.
    CHECK(NodeDisplayTitle(action).find(L"动作") != std::wstring::npos);
    CHECK(!NodeSummary(MakeNode(NodeType::Broadcast, 1, 0, 0)).empty());
}

void TestConditionEvaluation() {
    BlueprintState state;
    state.variables[L"x"] = 5;

    BlueprintNode node = MakeNode(NodeType::Condition, 1, 0, 0);
    node.condKind = ConditionKind::VariableCompare;
    node.condVar = L"x";
    node.condOp = CompareOp::Eq;
    node.condValue = 5;
    CHECK(EvaluateCondition(node, state));
    node.condOp = CompareOp::Ne;
    CHECK(!EvaluateCondition(node, state));
    node.condOp = CompareOp::Gt;
    node.condValue = 4;
    CHECK(EvaluateCondition(node, state));
    node.condOp = CompareOp::Lt;
    node.condValue = 6;
    CHECK(EvaluateCondition(node, state));
    node.condOp = CompareOp::Ge;
    node.condValue = 5;
    CHECK(EvaluateCondition(node, state));
    node.condOp = CompareOp::Le;
    node.condValue = 5;
    CHECK(EvaluateCondition(node, state));
    node.condValue = 4;
    CHECK(!EvaluateCondition(node, state));
    // Unset variables read as zero.
    node.condVar = L"missing";
    node.condOp = CompareOp::Eq;
    node.condValue = 0;
    CHECK(EvaluateCondition(node, state));

    SYSTEMTIME now{};
    GetLocalTime(&now);
    const int currentSec = static_cast<int>(now.wHour) * 3600 + static_cast<int>(now.wMinute) * 60 +
                           static_cast<int>(now.wSecond);
    node.condKind = ConditionKind::TimeBetween;
    node.condTimeStart = FormatClock((currentSec - 3600 + 86400) % 86400);
    node.condTimeEnd = FormatClock((currentSec + 3600) % 86400);
    CHECK(EvaluateCondition(node, state));
    node.condTimeStart = FormatClock((currentSec + 7200) % 86400);
    node.condTimeEnd = FormatClock((currentSec + 10800) % 86400);
    CHECK(!EvaluateCondition(node, state));
    // Full-day range always matches; invalid text never matches.
    node.condTimeStart = L"00:00";
    node.condTimeEnd = L"23:59:59";
    CHECK(EvaluateCondition(node, state));
    node.condTimeStart = L"bad";
    CHECK(!EvaluateCondition(node, state));

    node.condKind = ConditionKind::SignalReceived;
    node.condSignal = L"就绪";
    CHECK(!EvaluateCondition(node, state));
    state.signalCounts[L"就绪"] = 1;
    CHECK(EvaluateCondition(node, state));

    node.condKind = ConditionKind::MouseInRect;
    POINT cursor{};
    GetCursorPos(&cursor);
    node.condX1 = cursor.x - 60;
    node.condY1 = cursor.y - 60;
    node.condX2 = cursor.x + 60;
    node.condY2 = cursor.y + 60;
    CHECK(EvaluateCondition(node, state));
    node.condX1 = cursor.x + 4000;
    node.condY1 = cursor.y + 4000;
    node.condX2 = cursor.x + 4100;
    node.condY2 = cursor.y + 4100;
    CHECK(!EvaluateCondition(node, state));

    CHECK(!IsKeyComboDown(L"NotAKeyXYZ"));
}

void TestStateDetection() {
    wchar_t modulePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    std::wstring exeName = modulePath;
    const size_t slash = exeName.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        exeName = exeName.substr(slash + 1);
    }
    const size_t dot = exeName.rfind(L'.');
    const std::wstring stem = (dot == std::wstring::npos) ? exeName : exeName.substr(0, dot);

    BlueprintNode detect = MakeNode(NodeType::StateDetect, 1, 0, 0);
    detect.detectKind = DetectKind::ProcessRunning;
    detect.detText = stem;
    CHECK(EvaluateStateDetect(detect));
    detect.detText = stem + L".exe";
    CHECK(EvaluateStateDetect(detect));
    detect.detText = L"zzz_no_such_process_987654";
    CHECK(!EvaluateStateDetect(detect));
    detect.detText = L"";
    CHECK(!EvaluateStateDetect(detect));

    // A hidden top-level window can be found by WindowExists.
    const wchar_t* kWindowTitle = L"ClickFlowBlueprintTestWindow_7f3a";
    HWND probe = CreateWindowExW(0, L"STATIC", kWindowTitle, WS_OVERLAPPED, 0, 0, 120, 60, nullptr, nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
    CHECK(probe != nullptr);
    detect.detectKind = DetectKind::WindowExists;
    detect.detText = L"BlueprintTestWindow_7f3a";
    CHECK(EvaluateStateDetect(detect));
    detect.detText = L"TitleThatDoesNotExist_987654";
    CHECK(!EvaluateStateDetect(detect));
    if (probe != nullptr) {
        DestroyWindow(probe);
    }

    // Pixel color parsing.
    COLORREF color = 0;
    CHECK(ParseHexColor(L"#FF8800", color));
    CHECK(GetRValue(color) == 0xFF && GetGValue(color) == 0x88 && GetBValue(color) == 0x00);
    CHECK(ParseHexColor(L"00ff00", color));
    CHECK(GetGValue(color) == 0xFF);
    CHECK(!ParseHexColor(L"#FFF", color));
    CHECK(!ParseHexColor(L"#GGGGGG", color));
    CHECK(!ParseHexColor(L"", color));

    int seconds = -1;
    CHECK(ParseClockTime(L"09:05", seconds) && seconds == 9 * 3600 + 5 * 60);
    CHECK(ParseClockTime(L"23:59:59", seconds) && seconds == 86399);
    CHECK(!ParseClockTime(L"24:00", seconds));
    CHECK(!ParseClockTime(L"12:60", seconds));
    CHECK(!ParseClockTime(L"12", seconds));
    CHECK(!ParseClockTime(L"ab:cd", seconds));
}

void TestRunBlueprintBranching() {
    BlueprintGraph g;
    AddNode(g, MakeNode(NodeType::Start, 0, 0, 0));      // 1
    BlueprintNode setX = MakeNode(NodeType::SetVariable, 0, 0, 0);
    setX.varName = L"x";
    setX.varOp = VarOp::Assign;
    setX.varValue = 5;
    AddNode(g, setX);                                     // 2
    BlueprintNode cond = MakeNode(NodeType::Condition, 0, 0, 0);
    cond.condKind = ConditionKind::VariableCompare;
    cond.condVar = L"x";
    cond.condOp = CompareOp::Ge;
    cond.condValue = 5;
    AddNode(g, cond);                                     // 3
    BlueprintNode branchTrue = MakeNode(NodeType::SetVariable, 0, 0, 0);
    branchTrue.varName = L"branch";
    branchTrue.varOp = VarOp::Assign;
    branchTrue.varValue = 1;
    AddNode(g, branchTrue);                               // 4
    BlueprintNode broadcast = MakeNode(NodeType::Broadcast, 0, 0, 0);
    broadcast.sigName = L"sig";
    broadcast.sigPayload = L"hello";
    AddNode(g, broadcast);                                // 5
    BlueprintNode wait = MakeNode(NodeType::WaitBroadcast, 0, 0, 0);
    wait.sigName = L"sig";
    wait.sigTimeoutMs = 100;
    wait.sigLatch = true;
    AddNode(g, wait);                                     // 6
    BlueprintNode got = MakeNode(NodeType::SetVariable, 0, 0, 0);
    got.varName = L"got";
    got.varOp = VarOp::Assign;
    got.varValue = 1;
    AddNode(g, got);                                      // 7
    AddNode(g, MakeNode(NodeType::End, 0, 0, 0));         // 8
    BlueprintNode missed = MakeNode(NodeType::SetVariable, 0, 0, 0);
    missed.varName = L"got";
    missed.varOp = VarOp::Assign;
    missed.varValue = -1;
    AddNode(g, missed);                                   // 9
    BlueprintNode branchFalse = MakeNode(NodeType::SetVariable, 0, 0, 0);
    branchFalse.varName = L"branch";
    branchFalse.varOp = VarOp::Assign;
    branchFalse.varValue = 0;
    AddNode(g, branchFalse);                              // 10

    CHECK(AddOrReplaceLink(g, 1, 0, 2));
    CHECK(AddOrReplaceLink(g, 2, 0, 3));
    CHECK(AddOrReplaceLink(g, 3, 0, 4));
    CHECK(AddOrReplaceLink(g, 3, 1, 10));
    CHECK(AddOrReplaceLink(g, 4, 0, 5));
    CHECK(AddOrReplaceLink(g, 5, 0, 6));
    CHECK(AddOrReplaceLink(g, 6, 0, 7));
    CHECK(AddOrReplaceLink(g, 6, 1, 9));
    CHECK(AddOrReplaceLink(g, 7, 0, 8));
    CHECK(AddOrReplaceLink(g, 9, 0, 8));
    CHECK(AddOrReplaceLink(g, 10, 0, 8));
    CHECK(ValidateBlueprint(g, nullptr));

    RunRecorder rec = RunGraph(g, 1, 0);
    CHECK_MSG(rec.result == ExecResult::Completed, "true branch run should complete");
    CHECK(rec.error.empty());
    const std::vector<int> expectedOrder = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(rec.visited == expectedOrder);
    CHECK(rec.state.variables[L"x"] == 5);
    CHECK(rec.state.variables[L"branch"] == 1);
    CHECK(rec.state.variables[L"got"] == 1);
    CHECK(rec.state.signalCounts[L"sig"] == 1);
    CHECK(rec.state.signalPayloads[L"sig"] == L"hello");

    // Flip the condition so the false branch (and the timeout path of the wait) is taken.
    FindNode(g, 3)->condValue = 10;
    rec = RunGraph(g, 1, 0);
    CHECK(rec.result == ExecResult::Completed);
    const std::vector<int> falseOrder = {1, 2, 3, 10, 8};
    CHECK(rec.visited == falseOrder);
    CHECK(rec.state.variables[L"branch"] == 0);
    CHECK(rec.state.variables.count(L"got") == 0);
    CHECK(rec.state.signalCounts.empty());

    // Unconnected output ends the round cleanly.
    BlueprintGraph simple;
    AddNode(simple, MakeNode(NodeType::Start, 0, 0, 0));
    BlueprintNode delay = MakeNode(NodeType::Action, 0, 0, 0);
    delay.action.type = StepType::Delay;
    delay.action.durationMs = 5;
    AddNode(simple, delay);
    CHECK(AddOrReplaceLink(simple, 1, 0, 2));
    rec = RunGraph(simple, 2, 0);
    CHECK(rec.result == ExecResult::Completed);
    CHECK(rec.visited.size() == 4);
    CHECK((rec.rounds == std::vector<int>{1, 1, 2, 2}));
}

void TestRunBlueprintLoopsAndSignals() {
    BlueprintGraph g;
    AddNode(g, MakeNode(NodeType::Start, 0, 0, 0)); // 1
    BlueprintNode cond = MakeNode(NodeType::Condition, 0, 0, 0);
    cond.condKind = ConditionKind::SignalReceived;
    cond.condSignal = L"ping";
    AddNode(g, cond);                                // 2
    BlueprintNode seen = MakeNode(NodeType::SetVariable, 0, 0, 0);
    seen.varName = L"seen";
    seen.varOp = VarOp::Assign;
    seen.varValue = 1;
    AddNode(g, seen);                                // 3
    AddNode(g, MakeNode(NodeType::End, 0, 0, 0));    // 4
    BlueprintNode ping = MakeNode(NodeType::Broadcast, 0, 0, 0);
    ping.sigName = L"ping";
    ping.sigPayload = L"round";
    AddNode(g, ping);                                // 5
    AddNode(g, MakeNode(NodeType::End, 0, 0, 0));    // 6
    CHECK(AddOrReplaceLink(g, 1, 0, 2));
    CHECK(AddOrReplaceLink(g, 2, 0, 3));
    CHECK(AddOrReplaceLink(g, 3, 0, 4));
    CHECK(AddOrReplaceLink(g, 2, 1, 5));
    CHECK(AddOrReplaceLink(g, 5, 0, 6));

    // Round 1: not received yet -> broadcast. Round 2: signal persisted -> seen = 1.
    RunRecorder rec = RunGraph(g, 2, 0);
    CHECK(rec.result == ExecResult::Completed);
    const std::vector<int> order = {1, 2, 5, 6, 1, 2, 3, 4};
    CHECK(rec.visited == order);
    CHECK((rec.rounds == std::vector<int>{1, 1, 1, 1, 2, 2, 2, 2}));
    CHECK(rec.state.variables[L"seen"] == 1);
    CHECK(rec.state.signalCounts[L"ping"] == 1);
    CHECK(rec.state.signalPayloads[L"ping"] == L"round");

    // Loop count and round interval are honoured.
    BlueprintGraph linear;
    AddNode(linear, MakeNode(NodeType::Start, 0, 0, 0));
    AddNode(linear, MakeNode(NodeType::End, 0, 0, 0));
    CHECK(AddOrReplaceLink(linear, 1, 0, 2));
    rec = RunGraph(linear, 3, 40);
    CHECK(rec.result == ExecResult::Completed);
    CHECK(rec.visited.size() == 6);
    CHECK(rec.elapsedMs >= 70); // two gaps of 40 ms
    CHECK(rec.elapsedMs < 1200);
}

void TestRunBlueprintWaitBroadcastTimeout() {
    BlueprintGraph g;
    AddNode(g, MakeNode(NodeType::Start, 0, 0, 0)); // 1
    BlueprintNode wait = MakeNode(NodeType::WaitBroadcast, 0, 0, 0);
    wait.sigName = L"never";
    wait.sigTimeoutMs = 40;
    wait.sigLatch = false;
    AddNode(g, wait);                                // 2
    BlueprintNode got = MakeNode(NodeType::SetVariable, 0, 0, 0);
    got.varName = L"got";
    got.varOp = VarOp::Assign;
    got.varValue = 1;
    AddNode(g, got);                                 // 3
    AddNode(g, MakeNode(NodeType::End, 0, 0, 0));    // 4
    BlueprintNode timedOut = MakeNode(NodeType::SetVariable, 0, 0, 0);
    timedOut.varName = L"timeout";
    timedOut.varOp = VarOp::Assign;
    timedOut.varValue = 1;
    AddNode(g, timedOut);                            // 5
    AddNode(g, MakeNode(NodeType::End, 0, 0, 0));    // 6
    CHECK(AddOrReplaceLink(g, 1, 0, 2));
    CHECK(AddOrReplaceLink(g, 2, 0, 3));
    CHECK(AddOrReplaceLink(g, 3, 0, 4));
    CHECK(AddOrReplaceLink(g, 2, 1, 5));
    CHECK(AddOrReplaceLink(g, 5, 0, 6));

    RunRecorder rec = RunGraph(g, 1, 0);
    CHECK(rec.result == ExecResult::Completed);
    const std::vector<int> order = {1, 2, 5, 6};
    CHECK(rec.visited == order);
    CHECK(rec.state.variables[L"timeout"] == 1);
    CHECK(rec.state.variables.count(L"got") == 0);
    CHECK(rec.elapsedMs >= 30);
    CHECK(rec.elapsedMs < 1500);

    // A running wait is interrupted immediately by the stop event.
    FindNode(g, 2)->sigTimeoutMs = 5000;
    rec = RunGraph(g, 1, 0, 0, 60);
    CHECK(rec.result == ExecResult::Stopped);
    CHECK(rec.elapsedMs < 900);

    // Latched signal makes the wait pass immediately even with a long timeout.
    BlueprintGraph latched;
    AddNode(latched, MakeNode(NodeType::Start, 0, 0, 0)); // 1
    BlueprintNode b = MakeNode(NodeType::Broadcast, 0, 0, 0);
    b.sigName = L"never";
    AddNode(latched, b);                                  // 2
    wait.sigTimeoutMs = 5000;
    wait.sigLatch = true;
    AddNode(latched, wait);                               // 3
    BlueprintNode ok = MakeNode(NodeType::SetVariable, 0, 0, 0);
    ok.varName = L"ok";
    ok.varOp = VarOp::Assign;
    ok.varValue = 1;
    AddNode(latched, ok);                                 // 4
    AddNode(latched, MakeNode(NodeType::End, 0, 0, 0));   // 5
    CHECK(AddOrReplaceLink(latched, 1, 0, 2));
    CHECK(AddOrReplaceLink(latched, 2, 0, 3));
    CHECK(AddOrReplaceLink(latched, 3, 0, 4));
    CHECK(AddOrReplaceLink(latched, 4, 0, 5));
    rec = RunGraph(latched, 1, 0);
    CHECK(rec.result == ExecResult::Completed);
    CHECK(rec.state.variables[L"ok"] == 1);
    CHECK(rec.elapsedMs < 1000);
}

void TestRunBlueprintVisitLimitAndStop() {
    // Two SetVariable nodes wired in a cycle never terminate within a round.
    BlueprintGraph cycle;
    AddNode(cycle, MakeNode(NodeType::Start, 0, 0, 0)); // 1
    BlueprintNode a = MakeNode(NodeType::SetVariable, 0, 0, 0);
    a.varName = L"a";
    a.varOp = VarOp::Add;
    a.varValue = 1;
    AddNode(cycle, a);                                  // 2
    BlueprintNode b = MakeNode(NodeType::SetVariable, 0, 0, 0);
    b.varName = L"b";
    b.varOp = VarOp::Add;
    b.varValue = 1;
    AddNode(cycle, b);                                  // 3
    CHECK(AddOrReplaceLink(cycle, 1, 0, 2));
    CHECK(AddOrReplaceLink(cycle, 2, 0, 3));
    CHECK(AddOrReplaceLink(cycle, 3, 0, 2));
    RunRecorder rec = RunGraph(cycle, 1, 0);
    CHECK(rec.result == ExecResult::Failed);
    CHECK(Contains(rec.error, L"死循环") || Contains(rec.error, L"上限"));
    CHECK(static_cast<int>(rec.visited.size()) <= kMaxNodeVisitsPerRound + 1);

    // Stopping during a long action delay returns quickly.
    BlueprintGraph slow;
    AddNode(slow, MakeNode(NodeType::Start, 0, 0, 0));
    BlueprintNode delay = MakeNode(NodeType::Action, 0, 0, 0);
    delay.action.type = StepType::Delay;
    delay.action.durationMs = 5000;
    AddNode(slow, delay);
    AddNode(slow, MakeNode(NodeType::End, 0, 0, 0));
    CHECK(AddOrReplaceLink(slow, 1, 0, 2));
    CHECK(AddOrReplaceLink(slow, 2, 0, 3));
    rec = RunGraph(slow, 1, 0, 0, 60);
    CHECK(rec.result == ExecResult::Stopped);
    CHECK(rec.elapsedMs < 900);

    // Invalid graphs fail with the validation message.
    BlueprintGraph empty;
    rec = RunGraph(empty, 1, 0);
    CHECK(rec.result == ExecResult::Failed);
    CHECK(!rec.error.empty());
}

}  // namespace

int main() {
    SetLanguage(Language::ZhCN);
    TestPreferencesRoundTrip();
    TestCfasScriptRoundTrip();
    TestCfasBlueprintRoundTrip();
    TestCfasErrorsAndTolerance();
    TestLegacyImportExport();
    TestGraphHelpersAndValidation();
    TestConditionEvaluation();
    TestStateDetection();
    TestRunBlueprintBranching();
    TestRunBlueprintLoopsAndSignals();
    TestRunBlueprintWaitBroadcastTimeout();
    TestRunBlueprintVisitLimitAndStop();

    std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
