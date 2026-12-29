// ClickFlow command line interface (ClickFlowCLI.exe).
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "blueprint.h"
#include "cfas.h"
#include "config.h"
#include "examples.h"
#include "i18n.h"
#include "script.h"

using namespace clickflow;

namespace {

constexpr wchar_t kCliVersion[] = L"1.2.0";

HANDLE g_stopEvent = nullptr;

BOOL WINAPI ConsoleCtrlHandler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
        if (g_stopEvent != nullptr) {
            SetEvent(g_stopEvent);
        }
        return TRUE;
    }
    return FALSE;
}

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return std::string();
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr,
                                         nullptr);
    std::string out(static_cast<size_t>(size), '\0');
    if (size > 0) {
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &out[0], size, nullptr, nullptr);
    }
    return out;
}

std::wstring Utf8ToWide(const char* text) {
    if (text == nullptr || *text == '\0') {
        return std::wstring();
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, &out[0], size);
    while (!out.empty() && out.back() == L'\0') {
        out.pop_back();
    }
    return out;
}

void WriteStream(FILE* stream, const std::string& utf8) {
    std::fwrite(utf8.data(), 1, utf8.size(), stream);
    std::fflush(stream);
}

void Out(const std::wstring& text) {
    WriteStream(stdout, WideToUtf8(text) + "\n");
}

void Err(const std::wstring& text) {
    WriteStream(stderr, WideToUtf8(text) + "\n");
}

std::wstring JsonEscape(const std::wstring& text) {
    std::string utf8 = WideToUtf8(text);
    std::string out;
    out.reserve(utf8.size() + 8);
    for (unsigned char ch : utf8) {
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (ch < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x", ch);
                    out += buffer;
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    return Utf8ToWide(out.c_str());
}

bool ParseIntArg(const std::wstring& text, int& value) {
    return TryParseInt(text, value);
}

bool HasIniExtension(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) {
        return false;
    }
    std::wstring ext = path.substr(dot);
    for (wchar_t& ch : ext) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return ext == L".ini";
}

std::wstring FileNameOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// ---------------------------------------------------------------------------
// Help
// ---------------------------------------------------------------------------
void PrintHelp() {
    Out(Tr(L"用法：ClickFlowCLI <命令> [选项]"));
    Out(L"");
    Out(Tr(L"命令："));
    Out(Tr(L"  run <文件.cfas>            运行顺序脚本或规则蓝图"));
    Out(Tr(L"      --loop N               覆盖循环次数（0 = 无限）"));
    Out(Tr(L"      --interval MS          覆盖循环间隔（毫秒）"));
    Out(Tr(L"      --delay SEC            覆盖启动延时（秒）"));
    Out(Tr(L"      --quiet                不打印进度"));
    Out(Tr(L"  validate <文件.cfas>       检查文档是否可以运行"));
    Out(Tr(L"  info <文件.cfas>           显示文档摘要（--json 输出 JSON）"));
    Out(Tr(L"  new script|blueprint|sample <输出.cfas> [--name 名称]  新建文档"));
    Out(Tr(L"  convert <输入> <输出> [--legacy]  转换 .cfas 与旧版 .ini"));
    Out(Tr(L"  examples [目录]            生成示例 .cfas 文档"));
    Out(Tr(L"  langs                      列出支持的语言"));
    Out(Tr(L"  version                    显示版本"));
    Out(Tr(L"  help                       显示本帮助"));
    Out(L"");
    Out(Tr(L"全局选项："));
    Out(Tr(L"  --lang <代码>              zh-CN | en-US | ru-RU | fr-FR | ar-SA | pt-BR"));
    Out(Tr(L"  --json                     尽可能输出 JSON"));
    Out(Tr(L"环境变量 CLICKFLOW_LANG 也可指定语言。"));
}

// ---------------------------------------------------------------------------
// info
// ---------------------------------------------------------------------------
void PrintInfoText(const ScriptDocument& doc) {
    const std::wstring name = doc.name.empty() ? Tr(L"未命名") : doc.name;
    Out(FormatTr(L"名称：%ls", name.c_str()));
    Out(FormatTr(L"类型：%ls", ScriptKindName(doc.kind)));
    Out(FormatTr(L"循环次数：%d（0 = 无限）", doc.loopCount));
    Out(FormatTr(L"循环间隔：%d ms", doc.loopIntervalMs));
    Out(FormatTr(L"启动延时：%d s", doc.startDelaySec));
    Out(FormatTr(L"开始时最小化：%ls", doc.minimizeOnStart ? Tr(L"是") : Tr(L"否")));
    if (doc.kind == ScriptKind::Blueprint) {
        Out(FormatTr(L"节点数：%d · 连线数：%d", static_cast<int>(doc.graph.nodes.size()),
                     static_cast<int>(doc.graph.links.size())));
        Out(Tr(L"节点："));
        for (const BlueprintNode& node : doc.graph.nodes) {
            Out(L"  #" + std::to_wstring(node.id) + L"  " + NodeDisplayTitle(node) + L"  ·  " + NodeSummary(node));
        }
        Out(Tr(L"连线："));
        for (const BlueprintLink& link : doc.graph.links) {
            Out(L"  #" + std::to_wstring(link.fromId) + L"." + std::to_wstring(link.port) + L" → #" +
                std::to_wstring(link.toId));
        }
    } else {
        Out(FormatTr(L"步骤数：%d", static_cast<int>(doc.steps.size())));
        Out(Tr(L"步骤："));
        for (size_t i = 0; i < doc.steps.size(); ++i) {
            const Step& step = doc.steps[i];
            Out(L"  " + std::to_wstring(i + 1) + L". " + StepTypeName(step.type) + L"  " + FormatStepParameter(step) +
                L"  ·  " + Tr(L"完成后等待") + L" " + FormatStepWait(step) + L"  ·  " +
                (step.enabled ? Tr(L"启用") : Tr(L"停用")));
        }
    }
}

void PrintInfoJson(const ScriptDocument& doc) {
    std::wstring out = L"{";
    out += L"\"name\":\"" + JsonEscape(doc.name) + L"\",";
    out += std::wstring(L"\"kind\":\"") + (doc.kind == ScriptKind::Blueprint ? L"blueprint" : L"script") + L"\",";
    out += L"\"loopCount\":" + std::to_wstring(doc.loopCount) + L",";
    out += L"\"loopIntervalMs\":" + std::to_wstring(doc.loopIntervalMs) + L",";
    out += L"\"startDelaySec\":" + std::to_wstring(doc.startDelaySec) + L",";
    out += L"\"minimizeOnStart\":" + std::wstring(doc.minimizeOnStart ? L"true" : L"false");
    if (doc.kind == ScriptKind::Blueprint) {
        out += L",\"nodes\":[";
        for (size_t i = 0; i < doc.graph.nodes.size(); ++i) {
            const BlueprintNode& node = doc.graph.nodes[i];
            if (i > 0) {
                out += L",";
            }
            out += L"{\"id\":" + std::to_wstring(node.id) + L",\"type\":" + std::to_wstring(static_cast<int>(node.type)) +
                   L",\"typeName\":\"" + JsonEscape(NodeDisplayTitle(node)) + L"\",\"x\":" + std::to_wstring(node.x) +
                   L",\"y\":" + std::to_wstring(node.y) + L",\"summary\":\"" + JsonEscape(NodeSummary(node)) + L"\"}";
        }
        out += L"],\"links\":[";
        for (size_t i = 0; i < doc.graph.links.size(); ++i) {
            const BlueprintLink& link = doc.graph.links[i];
            if (i > 0) {
                out += L",";
            }
            out += L"{\"from\":" + std::to_wstring(link.fromId) + L",\"port\":" + std::to_wstring(link.port) +
                   L",\"to\":" + std::to_wstring(link.toId) + L"}";
        }
        out += L"]";
    } else {
        out += L",\"steps\":[";
        for (size_t i = 0; i < doc.steps.size(); ++i) {
            const Step& step = doc.steps[i];
            if (i > 0) {
                out += L",";
            }
            out += L"{\"type\":" + std::to_wstring(static_cast<int>(step.type)) + L",\"typeName\":\"" +
                   JsonEscape(StepTypeName(step.type)) + L"\",\"x\":" + std::to_wstring(step.x) +
                   L",\"y\":" + std::to_wstring(step.y) + L",\"durationMs\":" + std::to_wstring(step.durationMs) +
                   L",\"waitAfterMs\":" + std::to_wstring(step.waitAfterMs) + L",\"enabled\":" +
                   (step.enabled ? L"true" : L"false") + L",\"key\":\"" + JsonEscape(step.key) + L"\",\"text\":\"" +
                   JsonEscape(step.text) + L"\",\"summary\":\"" + JsonEscape(FormatStepParameter(step)) + L"\"}";
        }
        out += L"]";
    }
    out += L"}";
    Out(out);
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------
int CommandInfo(const std::vector<std::wstring>& pos, bool json) {
    if (pos.size() < 2) {
        Err(FormatTr(L"缺少参数：%ls", L"<文件.cfas>"));
        return 2;
    }
    ScriptDocument doc;
    std::wstring error;
    if (!LoadDocumentFile(pos[1], doc, &error)) {
        Err(error);
        return 1;
    }
    ClampDocument(doc);
    if (json) {
        PrintInfoJson(doc);
    } else {
        PrintInfoText(doc);
    }
    return 0;
}

int CommandValidate(const std::vector<std::wstring>& pos, bool json) {
    if (pos.size() < 2) {
        Err(FormatTr(L"缺少参数：%ls", L"<文件.cfas>"));
        return 2;
    }
    ScriptDocument doc;
    std::wstring error;
    if (!LoadDocumentFile(pos[1], doc, &error)) {
        if (json) {
            Out(L"{\"valid\":false,\"error\":\"" + JsonEscape(error) + L"\"}");
        } else {
            Err(error);
        }
        return 1;
    }
    ClampDocument(doc);
    std::wstring validationError;
    const bool ok = doc.kind == ScriptKind::Blueprint ? ValidateBlueprint(doc.graph, &validationError)
                                                      : ValidateSequence(doc.steps, &validationError);
    if (json) {
        Out(std::wstring(L"{\"valid\":") + (ok ? L"true" : L"false") + L",\"error\":\"" +
            JsonEscape(ok ? std::wstring() : validationError) + L"\"}");
    } else if (ok) {
        Out(Tr(L"文档有效"));
    } else {
        Err(FormatTr(L"文档无效：%ls", validationError.c_str()));
    }
    return ok ? 0 : 1;
}

int CommandRun(const std::vector<std::wstring>& pos, bool json, bool quiet, const LoopSettings& overrideSettings,
               const bool hasOverride[3]) {
    if (pos.size() < 2) {
        Err(FormatTr(L"缺少参数：%ls", L"<文件.cfas>"));
        return 2;
    }
    ScriptDocument doc;
    std::wstring error;
    if (!LoadDocumentFile(pos[1], doc, &error)) {
        Err(error);
        return 1;
    }
    ClampDocument(doc);
    const bool blueprint = doc.kind == ScriptKind::Blueprint;
    if (blueprint) {
        if (!ValidateBlueprint(doc.graph, &error)) {
            Err(error);
            return 1;
        }
    } else {
        if (!ValidateSequence(doc.steps, &error)) {
            Err(error);
            return 1;
        }
    }

    LoopSettings settings;
    settings.loopCount = ClampInt(doc.loopCount, 0, kMaxRounds);
    settings.loopIntervalMs = ClampInt(doc.loopIntervalMs, 0, kMaxWaitMs);
    settings.startDelayMs = ClampInt(doc.startDelaySec, 0, kMaxStartDelaySec) * 1000;
    if (hasOverride[0]) {
        settings.loopCount = overrideSettings.loopCount;
    }
    if (hasOverride[1]) {
        settings.loopIntervalMs = overrideSettings.loopIntervalMs;
    }
    if (hasOverride[2]) {
        settings.startDelayMs = overrideSettings.startDelayMs;
    }

    if (!json && !quiet) {
        const std::wstring name = doc.name.empty() ? Tr(L"未命名") : doc.name;
        Out(FormatTr(L"开始运行：%ls（%ls）", name.c_str(), ScriptKindName(doc.kind)));
        if (settings.loopCount == 0) {
            Out(Tr(L"循环次数为 0（无限循环），按 Ctrl+C 停止。"));
        } else {
            Out(FormatTr(L"计划运行 %d 轮，按 Ctrl+C 可停止。", settings.loopCount));
        }
    }

    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
    ExecResult result = ExecResult::Failed;
    if (blueprint) {
        const ScriptDocument* docPtr = &doc;
        result = RunBlueprint(
            doc.graph, settings, g_stopEvent,
            [json, quiet, docPtr](const BlueprintProgress& info) {
                if (json) {
                    Out(L"{\"event\":\"progress\",\"round\":" + std::to_wstring(info.round) + L",\"nodeId\":" +
                        std::to_wstring(info.nodeId) + L",\"title\":\"" +
                        JsonEscape(NodeDisplayTitle(*FindNode(docPtr->graph, info.nodeId))) + L"\"}");
                } else if (!quiet) {
                    const BlueprintNode* node = FindNode(docPtr->graph, info.nodeId);
                    Out(FormatTr(L"第 %d 轮 · 节点 #%d：%ls", info.round, info.nodeId,
                                 node != nullptr ? NodeDisplayTitle(*node).c_str() : L""));
                }
            },
            &error, nullptr);
    } else {
        std::vector<StepSnapshot> snapshot;
        for (size_t i = 0; i < doc.steps.size(); ++i) {
            if (doc.steps[i].enabled) {
                snapshot.push_back(StepSnapshot{doc.steps[i], static_cast<int>(i)});
            }
        }
        const ScriptDocument* docPtr = &doc;
        result = RunSequence(
            snapshot, settings, g_stopEvent,
            [json, quiet, docPtr](const ProgressInfo& info) {
                if (json) {
                    Out(L"{\"event\":\"progress\",\"round\":" + std::to_wstring(info.round) + L",\"step\":" +
                        std::to_wstring(info.execIndex + 1) + L",\"count\":" + std::to_wstring(info.execCount) +
                        L",\"type\":\"" + JsonEscape(StepTypeName(docPtr->steps[static_cast<size_t>(info.originalIndex)].type)) +
                        L"\"}");
                } else if (!quiet) {
                    const Step& step = docPtr->steps[static_cast<size_t>(info.originalIndex)];
                    Out(FormatTr(L"第 %d 轮 · 步骤 %d/%d：%ls", info.round, info.execIndex + 1, info.execCount,
                                 StepTypeName(step.type)));
                }
            },
            &error);
    }
    SetConsoleCtrlHandler(ConsoleCtrlHandler, FALSE);
    CloseHandle(g_stopEvent);
    g_stopEvent = nullptr;

    switch (result) {
        case ExecResult::Completed:
            if (json) {
                Out(L"{\"event\":\"done\",\"result\":\"completed\",\"rounds\":" + std::to_wstring(settings.loopCount) + L"}");
            } else if (!quiet) {
                Out(FormatTr(L"运行完成 · 共 %d 轮", settings.loopCount));
            }
            return 0;
        case ExecResult::Stopped:
            if (json) {
                Out(L"{\"event\":\"done\",\"result\":\"stopped\"}");
            } else if (!quiet) {
                Out(Tr(L"已停止运行"));
            }
            return 130;
        case ExecResult::Failed:
        default:
            if (json) {
                Out(L"{\"event\":\"done\",\"result\":\"failed\",\"error\":\"" + JsonEscape(error) + L"\"}");
            } else {
                Err(FormatTr(L"运行失败：%ls", error.c_str()));
            }
            return 3;
    }
}

int CommandNew(const std::vector<std::wstring>& pos, const std::wstring& name, bool json) {
    if (pos.size() < 3) {
        Err(FormatTr(L"缺少参数：%ls", L"new script|blueprint|sample <输出.cfas>"));
        return 2;
    }
    const std::wstring& kind = pos[1];
    const std::wstring& path = pos[2];
    const AppPreferences prefs = MakeDefaultPreferences();
    ScriptDocument doc;
    if (kind == L"script") {
        doc = MakeDefaultDocument(ScriptKind::Script, prefs);
    } else if (kind == L"blueprint") {
        doc = MakeDefaultDocument(ScriptKind::Blueprint, prefs);
    } else if (kind == L"sample") {
        doc = MakeSampleBlueprint(prefs);
    } else {
        Err(FormatTr(L"未知文档类型：%ls", kind.c_str()));
        return 2;
    }
    if (!name.empty()) {
        doc.name = name;
    }
    std::wstring error;
    if (!SaveDocumentFile(path, doc, &error)) {
        Err(error);
        return 1;
    }
    if (json) {
        Out(L"{\"created\":\"" + JsonEscape(path) + L"\",\"kind\":\"" + JsonEscape(kind) + L"\"}");
    } else {
        Out(FormatTr(L"已创建：%ls", path.c_str()));
    }
    return 0;
}

int CommandConvert(const std::vector<std::wstring>& pos, bool legacy, bool json) {
    if (pos.size() < 3) {
        Err(FormatTr(L"缺少参数：%ls", L"convert <输入> <输出>"));
        return 2;
    }
    const std::wstring& input = pos[1];
    const std::wstring& output = pos[2];
    std::wstring error;
    if (legacy) {
        ScriptDocument doc;
        if (!LoadDocumentFile(input, doc, &error)) {
            Err(error);
            return 1;
        }
        if (doc.kind == ScriptKind::Blueprint) {
            Err(Tr(L"蓝图不能导出为旧版 .ini。"));
            return 1;
        }
        if (!ExportLegacyIni(output, doc, &error)) {
            Err(FormatTr(L"转换失败：%ls", error.c_str()));
            return 1;
        }
    } else {
        ScriptDocument doc;
        if (HasIniExtension(input)) {
            if (!LoadLegacyIniAsDocument(input, doc, &error)) {
                Err(error);
                return 1;
            }
        } else if (!LoadDocumentFile(input, doc, &error)) {
            Err(error);
            return 1;
        }
        ClampDocument(doc);
        if (!SaveDocumentFile(output, doc, &error)) {
            Err(FormatTr(L"转换失败：%ls", error.c_str()));
            return 1;
        }
    }
    if (json) {
        Out(L"{\"input\":\"" + JsonEscape(input) + L"\",\"output\":\"" + JsonEscape(output) + L"\"}");
    } else {
        Out(FormatTr(L"已转换：%ls → %ls", input.c_str(), output.c_str()));
    }
    return 0;
}

int CommandExamples(const std::vector<std::wstring>& pos, bool json) {
    const std::wstring dir = pos.size() >= 2 ? pos[1] : L"examples";
    std::wstring error;
    if (!WriteExampleDocuments(dir, &error)) {
        Err(FormatTr(L"示例生成失败：%ls", error.c_str()));
        return 1;
    }
    const int count = static_cast<int>(MakeExampleDocuments().size());
    if (json) {
        Out(L"{\"count\":" + std::to_wstring(count) + L",\"dir\":\"" + JsonEscape(dir) + L"\"}");
    } else {
        Out(FormatTr(L"已生成 %d 个示例到 %ls", count, dir.c_str()));
    }
    return 0;
}

void CommandLangs(bool json) {
    if (json) {
        std::wstring out = L"[";
        for (int i = 0; i < kLanguageCount; ++i) {
            const Language lang = static_cast<Language>(i);
            if (i > 0) {
                out += L",";
            }
            out += L"{\"code\":\"" + JsonEscape(LanguageCode(lang)) + L"\",\"name\":\"" +
                   JsonEscape(LanguageNativeName(lang)) + L"\",\"english\":\"" + JsonEscape(LanguageEnglishName(lang)) +
                   L"\"}";
        }
        out += L"]";
        Out(out);
        return;
    }
    Out(Tr(L"语言列表："));
    for (int i = 0; i < kLanguageCount; ++i) {
        const Language lang = static_cast<Language>(i);
        Out(L"  " + std::wstring(LanguageCode(lang)) + L"  " + LanguageNativeName(lang) + L"  (" +
            LanguageEnglishName(lang) + L")" + (lang == CurrentLanguage() ? L" *" : L""));
    }
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    // Language: --lang on the command line, CLICKFLOW_LANG env, else system.
    {
        wchar_t envBuffer[64]{};
        const DWORD envLen = GetEnvironmentVariableW(L"CLICKFLOW_LANG", envBuffer, static_cast<DWORD>(std::size(envBuffer)));
        if (envLen > 0 && envLen < std::size(envBuffer)) {
            Language lang = Language::EnUS;
            if (ParseLanguageCode(envBuffer, lang)) {
                SetLanguage(lang);
            }
        }
    }

    std::vector<std::wstring> pos;
    std::vector<std::wstring> raw;
    for (int i = 1; i < argc; ++i) {
        raw.push_back(argv[i]);
    }

    bool json = false;
    bool quiet = false;
    bool legacy = false;
    std::wstring name;
    LoopSettings overrideSettings{};
    bool hasOverride[3] = {false, false, false};
    std::wstring languageCode;

    for (size_t i = 0; i < raw.size(); ++i) {
        const std::wstring& arg = raw[i];
        auto needValue = [&](const wchar_t* option) -> bool {
            if (i + 1 >= raw.size()) {
                Err(FormatTr(L"选项 %ls 缺少参数", option));
                return false;
            }
            ++i;
            return true;
        };
        if (arg == L"--json") {
            json = true;
        } else if (arg == L"--quiet") {
            quiet = true;
        } else if (arg == L"--legacy") {
            legacy = true;
        } else if (arg == L"--lang") {
            if (!needValue(L"--lang")) {
                return 2;
            }
            languageCode = raw[i];
        } else if (arg == L"--loop" || arg == L"--interval" || arg == L"--delay") {
            if (!needValue(arg.c_str())) {
                return 2;
            }
            int value = 0;
            if (!ParseIntArg(raw[i], value)) {
                Err(FormatTr(L"选项 %ls 需要整数", arg.c_str()));
                return 2;
            }
            if (arg == L"--loop") {
                overrideSettings.loopCount = ClampInt(value, 0, kMaxRounds);
                hasOverride[0] = true;
            } else if (arg == L"--interval") {
                overrideSettings.loopIntervalMs = ClampInt(value, 0, kMaxWaitMs);
                hasOverride[1] = true;
            } else {
                overrideSettings.startDelayMs = ClampInt(value, 0, kMaxStartDelaySec) * 1000;
                hasOverride[2] = true;
            }
        } else if (arg == L"--name") {
            if (!needValue(L"--name")) {
                return 2;
            }
            name = raw[i];
        } else if (arg == L"--help" || arg == L"-h") {
            pos.insert(pos.begin(), L"help");
        } else if (!arg.empty() && arg[0] == L'-' && arg != L"-") {
            Err(FormatTr(L"未知选项：%ls", arg.c_str()));
            return 2;
        } else {
            pos.push_back(arg);
        }
    }

    if (!languageCode.empty()) {
        Language lang = Language::EnUS;
        if (!ParseLanguageCode(languageCode, lang)) {
            Err(FormatTr(L"不支持的语言：%ls", languageCode.c_str()));
            return 2;
        }
        SetLanguage(lang);
    }

    if (pos.empty()) {
        PrintHelp();
        return 2;
    }

    const std::wstring& command = pos[0];
    if (command == L"help") {
        PrintHelp();
        return 0;
    }
    if (command == L"version" || command == L"--version") {
        if (json) {
            Out(std::wstring(L"{\"version\":\"") + kCliVersion + L"\",\"format\":\"CFAS/1\"}");
        } else {
            Out(std::wstring(L"ClickFlow CLI ") + kCliVersion + L" (CFAS/1)");
        }
        return 0;
    }
    if (command == L"langs" || command == L"languages") {
        CommandLangs(json);
        return 0;
    }
    if (command == L"info") {
        return CommandInfo(pos, json);
    }
    if (command == L"validate") {
        return CommandValidate(pos, json);
    }
    if (command == L"run") {
        return CommandRun(pos, json, quiet, overrideSettings, hasOverride);
    }
    if (command == L"new") {
        return CommandNew(pos, name, json);
    }
    if (command == L"convert") {
        return CommandConvert(pos, legacy, json);
    }
    if (command == L"examples") {
        return CommandExamples(pos, json);
    }
    Err(FormatTr(L"未知命令：%ls", command.c_str()));
    Err(Tr(L"使用 ClickFlowCLI help 查看帮助。"));
    return 2;
}
