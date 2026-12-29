// C API implementation for ClickFlow.dll. See include/clickflow/clickflow.h.
// CLICKFLOW_BUILD_DLL is defined by the build system for the DLL target.
#include "clickflow/clickflow.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "blueprint.h"
#include "cfas.h"
#include "config.h"
#include "i18n.h"
#include "script.h"

namespace {

thread_local std::string g_lastError;

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return std::string();
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr,
                                         nullptr);
    if (size <= 0) {
        return std::string();
    }
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &out[0], size, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const char* text) {
    if (text == nullptr || *text == '\0') {
        return std::wstring();
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (size <= 0) {
        return std::wstring();
    }
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, &out[0], size);
    while (!out.empty() && out.back() == L'\0') {
        out.pop_back();
    }
    return out;
}

void SetError(const std::wstring& message) {
    g_lastError = WideToUtf8(message);
}

void ClearError() {
    g_lastError.clear();
}

// Copies `text` into the fixed UTF-8 buffer, truncating on a code point boundary.
void CopyToBuf(const std::wstring& text, char* dst, size_t cap) {
    if (dst == nullptr || cap == 0) {
        return;
    }
    const std::string utf8 = WideToUtf8(text);
    size_t n = std::min(utf8.size(), cap - 1);
    // Do not cut in the middle of a multi-byte UTF-8 sequence.
    while (n > 0 && (static_cast<unsigned char>(utf8[n]) & 0xC0) == 0x80) {
        --n;
    }
    std::memcpy(dst, utf8.data(), n);
    dst[n] = '\0';
}

std::wstring FromBuf(const char* src, size_t cap) {
    if (src == nullptr) {
        return std::wstring();
    }
    size_t len = 0;
    while (len < cap && src[len] != '\0') {
        ++len;
    }
    return Utf8ToWide(std::string(src, len).c_str());
}

// ---------------------------------------------------------------------------
// Struct conversions
// ---------------------------------------------------------------------------
clickflow::Step StepFromCf(const cf_step& in) {
    clickflow::Step step;
    step.type = static_cast<clickflow::StepType>(clickflow::ClampInt(in.type, 0, clickflow::kStepTypeCount - 1));
    step.x = in.x;
    step.y = in.y;
    step.durationMs = in.duration_ms;
    step.waitAfterMs = in.wait_after_ms;
    step.enabled = in.enabled != 0;
    step.key = FromBuf(in.key, sizeof(in.key));
    step.text = FromBuf(in.text, sizeof(in.text));
    return step;
}

void StepToCf(const clickflow::Step& step, cf_step& out) {
    std::memset(&out, 0, sizeof(out));
    out.type = static_cast<int>(step.type);
    out.x = step.x;
    out.y = step.y;
    out.duration_ms = step.durationMs;
    out.wait_after_ms = step.waitAfterMs;
    out.enabled = step.enabled ? 1 : 0;
    CopyToBuf(step.key, out.key, sizeof(out.key));
    CopyToBuf(step.text, out.text, sizeof(out.text));
}

clickflow::BlueprintNode NodeFromCf(const cf_node& in) {
    clickflow::BlueprintNode node;
    node.id = in.id;
    node.type = static_cast<clickflow::NodeType>(clickflow::ClampInt(in.type, 0, clickflow::kNodeTypeCount - 1));
    node.x = in.x;
    node.y = in.y;
    node.action = StepFromCf(in.action);
    node.condKind =
        static_cast<clickflow::ConditionKind>(clickflow::ClampInt(in.cond_kind, 0, clickflow::kConditionKindCount - 1));
    node.condVar = FromBuf(in.cond_var, sizeof(in.cond_var));
    node.condOp = static_cast<clickflow::CompareOp>(clickflow::ClampInt(in.cond_op, 0, clickflow::kCompareOpCount - 1));
    node.condValue = in.cond_value;
    node.condTimeStart = FromBuf(in.cond_time_start, sizeof(in.cond_time_start));
    node.condTimeEnd = FromBuf(in.cond_time_end, sizeof(in.cond_time_end));
    node.condSignal = FromBuf(in.cond_signal, sizeof(in.cond_signal));
    node.condKey = FromBuf(in.cond_key, sizeof(in.cond_key));
    node.condX1 = in.cond_x1;
    node.condY1 = in.cond_y1;
    node.condX2 = in.cond_x2;
    node.condY2 = in.cond_y2;
    node.detectKind =
        static_cast<clickflow::DetectKind>(clickflow::ClampInt(in.detect_kind, 0, clickflow::kDetectKindCount - 1));
    node.detX = in.det_x;
    node.detY = in.det_y;
    node.detColor = FromBuf(in.det_color, sizeof(in.det_color));
    node.detTolerance = in.det_tolerance;
    node.detText = FromBuf(in.det_text, sizeof(in.det_text));
    node.sigName = FromBuf(in.sig_name, sizeof(in.sig_name));
    node.sigPayload = FromBuf(in.sig_payload, sizeof(in.sig_payload));
    node.sigTimeoutMs = in.sig_timeout_ms;
    node.sigLatch = in.sig_latch != 0;
    node.varName = FromBuf(in.var_name, sizeof(in.var_name));
    node.varOp = static_cast<clickflow::VarOp>(clickflow::ClampInt(in.var_op, 0, clickflow::kVarOpCount - 1));
    node.varValue = in.var_value;
    return node;
}

void NodeToCf(const clickflow::BlueprintNode& node, cf_node& out) {
    std::memset(&out, 0, sizeof(out));
    out.id = node.id;
    out.type = static_cast<int>(node.type);
    out.x = node.x;
    out.y = node.y;
    StepToCf(node.action, out.action);
    out.cond_kind = static_cast<int>(node.condKind);
    CopyToBuf(node.condVar, out.cond_var, sizeof(out.cond_var));
    out.cond_op = static_cast<int>(node.condOp);
    out.cond_value = node.condValue;
    CopyToBuf(node.condTimeStart, out.cond_time_start, sizeof(out.cond_time_start));
    CopyToBuf(node.condTimeEnd, out.cond_time_end, sizeof(out.cond_time_end));
    CopyToBuf(node.condSignal, out.cond_signal, sizeof(out.cond_signal));
    CopyToBuf(node.condKey, out.cond_key, sizeof(out.cond_key));
    out.cond_x1 = node.condX1;
    out.cond_y1 = node.condY1;
    out.cond_x2 = node.condX2;
    out.cond_y2 = node.condY2;
    out.detect_kind = static_cast<int>(node.detectKind);
    out.det_x = node.detX;
    out.det_y = node.detY;
    CopyToBuf(node.detColor, out.det_color, sizeof(out.det_color));
    out.det_tolerance = node.detTolerance;
    CopyToBuf(node.detText, out.det_text, sizeof(out.det_text));
    CopyToBuf(node.sigName, out.sig_name, sizeof(out.sig_name));
    CopyToBuf(node.sigPayload, out.sig_payload, sizeof(out.sig_payload));
    out.sig_timeout_ms = node.sigTimeoutMs;
    out.sig_latch = node.sigLatch ? 1 : 0;
    CopyToBuf(node.varName, out.var_name, sizeof(out.var_name));
    out.var_op = static_cast<int>(node.varOp);
    out.var_value = node.varValue;
}

clickflow::LoopSettings SettingsFor(const clickflow::ScriptDocument& doc, const cf_run_options* options) {
    clickflow::LoopSettings settings;
    settings.loopCount = clickflow::ClampInt(doc.loopCount, 0, clickflow::kMaxRounds);
    settings.loopIntervalMs = clickflow::ClampInt(doc.loopIntervalMs, 0, clickflow::kMaxWaitMs);
    settings.startDelayMs = clickflow::ClampInt(doc.startDelaySec, 0, clickflow::kMaxStartDelaySec) * 1000;
    if (options != nullptr) {
        if (options->has_loop_count) {
            settings.loopCount = clickflow::ClampInt(options->loop_count, 0, clickflow::kMaxRounds);
        }
        if (options->has_loop_interval_ms) {
            settings.loopIntervalMs = clickflow::ClampInt(options->loop_interval_ms, 0, clickflow::kMaxWaitMs);
        }
        if (options->has_start_delay_ms) {
            settings.startDelayMs = clickflow::ClampInt(options->start_delay_ms, 0, clickflow::kMaxStartDelaySec * 1000);
        }
    }
    return settings;
}

clickflow::ExecResult ExecuteDocument(const clickflow::ScriptDocument& doc, const cf_run_options* options,
                                      cf_progress_cb cb, void* user, std::wstring* error) {
    const clickflow::LoopSettings settings = SettingsFor(doc, options);
    if (doc.kind == clickflow::ScriptKind::Blueprint) {
        return clickflow::RunBlueprint(
            doc.graph, settings, nullptr,
            [cb, user](const clickflow::BlueprintProgress& info) {
                if (cb != nullptr) {
                    cf_progress progress{};
                    progress.round = info.round;
                    progress.index = info.nodeId;
                    progress.count = 0;
                    progress.node_id = info.nodeId;
                    progress.original_index = -1;
                    cb(&progress, user);
                }
            },
            error, nullptr);
    }
    std::vector<clickflow::StepSnapshot> snapshot;
    snapshot.reserve(doc.steps.size());
    for (size_t i = 0; i < doc.steps.size(); ++i) {
        if (doc.steps[i].enabled) {
            snapshot.push_back(clickflow::StepSnapshot{doc.steps[i], static_cast<int>(i)});
        }
    }
    return clickflow::RunSequence(
        snapshot, settings, nullptr,
        [cb, user](const clickflow::ProgressInfo& info) {
            if (cb != nullptr) {
                cf_progress progress{};
                progress.round = info.round;
                progress.index = info.execIndex;
                progress.count = info.execCount;
                progress.node_id = -1;
                progress.original_index = info.originalIndex;
                cb(&progress, user);
            }
        },
        error);
}

int ValidateDocument(const clickflow::ScriptDocument& doc, std::wstring* error) {
    if (doc.kind == clickflow::ScriptKind::Blueprint) {
        return clickflow::ValidateBlueprint(doc.graph, error) ? 1 : 0;
    }
    return clickflow::ValidateSequence(doc.steps, error) ? 1 : 0;
}

}  // namespace

struct cf_document {
    clickflow::ScriptDocument doc;
};

struct cf_run {
    HANDLE stopEvent = nullptr;
    std::thread thread;
    std::mutex mutex;
    std::condition_variable cv;
    bool done = false;
    cf_run_result result{};
    std::wstring error;
    cf_progress_cb callback = nullptr;
    void* user = nullptr;
};

extern "C" {

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------
const char* CF_CALL cf_version(void) {
    return CF_VERSION_STRING;
}

const char* CF_CALL cf_last_error(void) {
    return g_lastError.c_str();
}

int CF_CALL cf_language_count(void) {
    return clickflow::kLanguageCount;
}

const char* CF_CALL cf_language_code(int index) {
    if (index < 0 || index >= clickflow::kLanguageCount) {
        return "";
    }
    thread_local std::string buffer;
    buffer = WideToUtf8(clickflow::LanguageCode(static_cast<clickflow::Language>(index)));
    return buffer.c_str();
}

const char* CF_CALL cf_language_name(int index) {
    if (index < 0 || index >= clickflow::kLanguageCount) {
        return "";
    }
    thread_local std::string buffer;
    buffer = WideToUtf8(clickflow::LanguageNativeName(static_cast<clickflow::Language>(index)));
    return buffer.c_str();
}

int CF_CALL cf_set_language(const char* code) {
    clickflow::Language lang = clickflow::Language::EnUS;
    if (code == nullptr || !clickflow::ParseLanguageCode(Utf8ToWide(code), lang)) {
        SetError(L"unsupported language code");
        return 0;
    }
    clickflow::SetLanguage(lang);
    ClearError();
    return 1;
}

const char* CF_CALL cf_get_language(void) {
    thread_local std::string buffer;
    buffer = WideToUtf8(clickflow::LanguageCode(clickflow::CurrentLanguage()));
    return buffer.c_str();
}

// ---------------------------------------------------------------------------
// Documents
// ---------------------------------------------------------------------------
cf_document* CF_CALL cf_doc_create(int kind) {
    ClearError();
    auto* handle = new cf_document();
    handle->doc = clickflow::MakeDefaultDocument(kind == CF_KIND_BLUEPRINT ? clickflow::ScriptKind::Blueprint
                                                                            : clickflow::ScriptKind::Script,
                                                  clickflow::MakeDefaultPreferences());
    return handle;
}

cf_document* CF_CALL cf_doc_create_sample(void) {
    ClearError();
    auto* handle = new cf_document();
    handle->doc = clickflow::MakeSampleBlueprint(clickflow::MakeDefaultPreferences());
    return handle;
}

cf_document* CF_CALL cf_doc_load(const char* path) {
    ClearError();
    if (path == nullptr) {
        SetError(L"path is null");
        return nullptr;
    }
    auto* handle = new cf_document();
    std::wstring error;
    if (!clickflow::LoadDocumentFile(Utf8ToWide(path), handle->doc, &error)) {
        delete handle;
        SetError(error);
        return nullptr;
    }
    clickflow::ClampDocument(handle->doc);
    return handle;
}

void CF_CALL cf_doc_destroy(cf_document* doc) {
    delete doc;
}

int CF_CALL cf_doc_kind(const cf_document* doc) {
    return doc != nullptr && doc->doc.kind == clickflow::ScriptKind::Blueprint ? CF_KIND_BLUEPRINT : CF_KIND_SCRIPT;
}

int CF_CALL cf_doc_save(const cf_document* doc, const char* path) {
    ClearError();
    if (doc == nullptr || path == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    clickflow::ScriptDocument copy = doc->doc;
    clickflow::ClampDocument(copy);
    std::wstring error;
    if (!clickflow::SaveDocumentFile(Utf8ToWide(path), copy, &error)) {
        SetError(error);
        return 0;
    }
    return 1;
}

int CF_CALL cf_doc_export_legacy(const cf_document* doc, const char* path) {
    ClearError();
    if (doc == nullptr || path == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    if (doc->doc.kind == clickflow::ScriptKind::Blueprint) {
        SetError(clickflow::Tr(L"规则蓝图由节点与分支组成，无法导出为旧版 .ini。\n请使用「导出为 .cfas」保存蓝图。"));
        return 0;
    }
    std::wstring error;
    if (!clickflow::ExportLegacyIni(Utf8ToWide(path), doc->doc, &error)) {
        SetError(error);
        return 0;
    }
    return 1;
}

int CF_CALL cf_doc_get_name(const cf_document* doc, char* out, int out_cap) {
    if (doc == nullptr) {
        return 0;
    }
    const std::string utf8 = WideToUtf8(doc->doc.name);
    if (out != nullptr && out_cap > 0) {
        const size_t n = std::min(utf8.size(), static_cast<size_t>(out_cap - 1));
        std::memcpy(out, utf8.data(), n);
        out[n] = '\0';
    }
    return static_cast<int>(utf8.size());
}

int CF_CALL cf_doc_set_name(cf_document* doc, const char* name) {
    ClearError();
    if (doc == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    doc->doc.name = clickflow::TrimWhitespace(Utf8ToWide(name));
    if (doc->doc.name.size() > static_cast<size_t>(clickflow::kMaxDocNameLen)) {
        doc->doc.name.resize(static_cast<size_t>(clickflow::kMaxDocNameLen));
    }
    return 1;
}

int CF_CALL cf_doc_get_field(const cf_document* doc, int field) {
    if (doc == nullptr) {
        return 0;
    }
    switch (field) {
        case CF_FIELD_LOOP_COUNT:
            return doc->doc.loopCount;
        case CF_FIELD_LOOP_INTERVAL_MS:
            return doc->doc.loopIntervalMs;
        case CF_FIELD_START_DELAY_SEC:
            return doc->doc.startDelaySec;
        case CF_FIELD_MINIMIZE_ON_START:
            return doc->doc.minimizeOnStart ? 1 : 0;
        default:
            return 0;
    }
}

int CF_CALL cf_doc_set_field(cf_document* doc, int field, int value) {
    ClearError();
    if (doc == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    switch (field) {
        case CF_FIELD_LOOP_COUNT:
            doc->doc.loopCount = clickflow::ClampInt(value, 0, clickflow::kMaxRounds);
            return 1;
        case CF_FIELD_LOOP_INTERVAL_MS:
            doc->doc.loopIntervalMs = clickflow::ClampInt(value, 0, clickflow::kMaxWaitMs);
            return 1;
        case CF_FIELD_START_DELAY_SEC:
            doc->doc.startDelaySec = clickflow::ClampInt(value, 0, clickflow::kMaxStartDelaySec);
            return 1;
        case CF_FIELD_MINIMIZE_ON_START:
            doc->doc.minimizeOnStart = value != 0;
            return 1;
        default:
            SetError(L"unknown field");
            return 0;
    }
}

// ---------------------------------------------------------------------------
// Steps
// ---------------------------------------------------------------------------
int CF_CALL cf_doc_step_count(const cf_document* doc) {
    return doc == nullptr ? 0 : static_cast<int>(doc->doc.steps.size());
}

int CF_CALL cf_doc_step_get(const cf_document* doc, int index, cf_step* out) {
    if (doc == nullptr || out == nullptr || index < 0 || index >= static_cast<int>(doc->doc.steps.size())) {
        return 0;
    }
    StepToCf(doc->doc.steps[static_cast<size_t>(index)], *out);
    return 1;
}

int CF_CALL cf_doc_step_add(cf_document* doc, const cf_step* step) {
    return cf_doc_step_insert(doc, doc == nullptr ? 0 : static_cast<int>(doc->doc.steps.size()), step);
}

int CF_CALL cf_doc_step_insert(cf_document* doc, int index, const cf_step* step) {
    ClearError();
    if (doc == nullptr || step == nullptr) {
        SetError(L"invalid argument");
        return -1;
    }
    if (doc->doc.kind == clickflow::ScriptKind::Blueprint) {
        SetError(L"document is a blueprint, not a script");
        return -1;
    }
    if (static_cast<int>(doc->doc.steps.size()) >= clickflow::kMaxSteps) {
        SetError(clickflow::FormatTr(L"最多支持 %d 个步骤", clickflow::kMaxSteps));
        return -1;
    }
    clickflow::Step converted = StepFromCf(*step);
    const int at = clickflow::ClampInt(index, 0, static_cast<int>(doc->doc.steps.size()));
    doc->doc.steps.insert(doc->doc.steps.begin() + at, converted);
    clickflow::ClampDocument(doc->doc);
    return at;
}

int CF_CALL cf_doc_step_set(cf_document* doc, int index, const cf_step* step) {
    ClearError();
    if (doc == nullptr || step == nullptr || index < 0 || index >= static_cast<int>(doc->doc.steps.size())) {
        SetError(L"invalid argument");
        return 0;
    }
    doc->doc.steps[static_cast<size_t>(index)] = StepFromCf(*step);
    clickflow::ClampDocument(doc->doc);
    return 1;
}

int CF_CALL cf_doc_step_remove(cf_document* doc, int index) {
    ClearError();
    if (doc == nullptr || index < 0 || index >= static_cast<int>(doc->doc.steps.size())) {
        SetError(L"invalid argument");
        return 0;
    }
    doc->doc.steps.erase(doc->doc.steps.begin() + index);
    return 1;
}

int CF_CALL cf_doc_step_clear(cf_document* doc) {
    if (doc == nullptr) {
        return 0;
    }
    doc->doc.steps.clear();
    return 1;
}

// ---------------------------------------------------------------------------
// Blueprint nodes / links
// ---------------------------------------------------------------------------
void CF_CALL cf_node_init(cf_node* node, int type, int x, int y) {
    if (node == nullptr) {
        return;
    }
    const clickflow::NodeType nodeType =
        static_cast<clickflow::NodeType>(clickflow::ClampInt(type, 0, clickflow::kNodeTypeCount - 1));
    NodeToCf(clickflow::MakeNode(nodeType, 0, x, y), *node);
}

int CF_CALL cf_doc_node_count(const cf_document* doc) {
    return doc == nullptr ? 0 : static_cast<int>(doc->doc.graph.nodes.size());
}

int CF_CALL cf_doc_node_add(cf_document* doc, const cf_node* node) {
    ClearError();
    if (doc == nullptr || node == nullptr) {
        SetError(L"invalid argument");
        return -1;
    }
    if (doc->doc.kind != clickflow::ScriptKind::Blueprint) {
        SetError(L"document is a script, not a blueprint");
        return -1;
    }
    if (static_cast<int>(doc->doc.graph.nodes.size()) >= clickflow::kMaxNodes) {
        SetError(clickflow::FormatTr(L"最多支持 %d 个节点", clickflow::kMaxNodes));
        return -1;
    }
    clickflow::BlueprintNode converted = NodeFromCf(*node);
    converted.id = clickflow::NextNodeId(doc->doc.graph);
    clickflow::ClampNode(converted);
    doc->doc.graph.nodes.push_back(converted);
    return converted.id;
}

int CF_CALL cf_doc_node_get(const cf_document* doc, int id, cf_node* out) {
    if (doc == nullptr || out == nullptr) {
        return 0;
    }
    const clickflow::BlueprintNode* node = clickflow::FindNode(doc->doc.graph, id);
    if (node == nullptr) {
        return 0;
    }
    NodeToCf(*node, *out);
    return 1;
}

int CF_CALL cf_doc_node_set(cf_document* doc, const cf_node* node) {
    ClearError();
    if (doc == nullptr || node == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    clickflow::BlueprintNode* target = clickflow::FindNode(doc->doc.graph, node->id);
    if (target == nullptr) {
        SetError(L"node not found");
        return 0;
    }
    clickflow::BlueprintNode converted = NodeFromCf(*node);
    converted.id = target->id;
    clickflow::ClampNode(converted);
    *target = converted;
    return 1;
}

int CF_CALL cf_doc_node_remove(cf_document* doc, int id) {
    ClearError();
    if (doc == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    const clickflow::BlueprintNode* node = clickflow::FindNode(doc->doc.graph, id);
    if (node == nullptr) {
        SetError(L"node not found");
        return 0;
    }
    if (node->type == clickflow::NodeType::Start) {
        SetError(L"the Start node cannot be removed");
        return 0;
    }
    clickflow::RemoveNode(doc->doc.graph, id);
    return 1;
}

int CF_CALL cf_doc_node_id_at(const cf_document* doc, int index) {
    if (doc == nullptr || index < 0 || index >= static_cast<int>(doc->doc.graph.nodes.size())) {
        return -1;
    }
    return doc->doc.graph.nodes[static_cast<size_t>(index)].id;
}

int CF_CALL cf_doc_link_count(const cf_document* doc) {
    return doc == nullptr ? 0 : static_cast<int>(doc->doc.graph.links.size());
}

int CF_CALL cf_doc_link_get(const cf_document* doc, int index, cf_link* out) {
    if (doc == nullptr || out == nullptr || index < 0 || index >= static_cast<int>(doc->doc.graph.links.size())) {
        return 0;
    }
    const clickflow::BlueprintLink& link = doc->doc.graph.links[static_cast<size_t>(index)];
    out->from_id = link.fromId;
    out->port = link.port;
    out->to_id = link.toId;
    return 1;
}

int CF_CALL cf_doc_link_add(cf_document* doc, int from_id, int port, int to_id) {
    ClearError();
    if (doc == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    if (!clickflow::AddOrReplaceLink(doc->doc.graph, from_id, port, to_id)) {
        SetError(L"cannot link: invalid source/target/port or limit reached");
        return 0;
    }
    return 1;
}

int CF_CALL cf_doc_link_remove(cf_document* doc, int from_id, int port) {
    ClearError();
    if (doc == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    const int index = clickflow::FindLinkIndex(doc->doc.graph, from_id, port);
    if (index < 0) {
        SetError(L"link not found");
        return 0;
    }
    doc->doc.graph.links.erase(doc->doc.graph.links.begin() + index);
    return 1;
}

int CF_CALL cf_doc_link_remove_for_node(cf_document* doc, int node_id) {
    if (doc == nullptr) {
        return 0;
    }
    const int before = static_cast<int>(doc->doc.graph.links.size());
    clickflow::RemoveLinksForNode(doc->doc.graph, node_id);
    return before - static_cast<int>(doc->doc.graph.links.size());
}

// ---------------------------------------------------------------------------
// Validation & running
// ---------------------------------------------------------------------------
int CF_CALL cf_doc_validate(const cf_document* doc, char* errbuf, int errcap) {
    ClearError();
    if (doc == nullptr) {
        SetError(L"invalid argument");
        if (errbuf != nullptr && errcap > 0) {
            errbuf[0] = '\0';
        }
        return 0;
    }
    std::wstring error;
    if (ValidateDocument(doc->doc, &error)) {
        if (errbuf != nullptr && errcap > 0) {
            errbuf[0] = '\0';
        }
        return 1;
    }
    SetError(error);
    if (errbuf != nullptr && errcap > 0) {
        CopyToBuf(error, errbuf, static_cast<size_t>(errcap));
    }
    return 0;
}

int CF_CALL cf_doc_run(cf_document* doc, const cf_run_options* options, cf_progress_cb cb, void* user_data,
                       cf_run_result* out) {
    ClearError();
    if (out != nullptr) {
        out->result = CF_RUN_FAILED;
        out->rounds = 0;
    }
    if (doc == nullptr) {
        SetError(L"invalid argument");
        return 0;
    }
    std::wstring error;
    if (!ValidateDocument(doc->doc, &error)) {
        SetError(error);
        return 0;
    }
    const clickflow::LoopSettings settings = SettingsFor(doc->doc, options);
    error.clear();
    const clickflow::ExecResult result = ExecuteDocument(doc->doc, options, cb, user_data, &error);
    if (out != nullptr) {
        out->result = static_cast<int>(result);
        out->rounds = result == clickflow::ExecResult::Completed ? settings.loopCount : 0;
    }
    if (result == clickflow::ExecResult::Failed) {
        SetError(error);
    }
    return 1;
}

cf_run* CF_CALL cf_run_start(cf_document* doc, const cf_run_options* options, cf_progress_cb cb, void* user_data) {
    ClearError();
    if (doc == nullptr) {
        SetError(L"invalid argument");
        return nullptr;
    }
    std::wstring error;
    if (!ValidateDocument(doc->doc, &error)) {
        SetError(error);
        return nullptr;
    }
    auto* run = new cf_run();
    run->callback = cb;
    run->user = user_data;
    run->stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (run->stopEvent == nullptr) {
        SetError(L"failed to create stop event");
        delete run;
        return nullptr;
    }
    // Copy everything the worker needs so the caller may destroy the document.
    clickflow::ScriptDocument documentCopy = doc->doc;
    cf_run_options optionsCopy{};
    if (options != nullptr) {
        optionsCopy = *options;
    }
    cf_run* handle = run;
    run->thread = std::thread([handle, documentCopy, optionsCopy]() {
        const clickflow::LoopSettings settings = SettingsFor(documentCopy, &optionsCopy);
        std::wstring localError;
        clickflow::ExecResult result = clickflow::ExecResult::Failed;
        try {
            if (documentCopy.kind == clickflow::ScriptKind::Blueprint) {
                result = clickflow::RunBlueprint(
                    documentCopy.graph, settings, handle->stopEvent,
                    [handle](const clickflow::BlueprintProgress& info) {
                        if (handle->callback != nullptr) {
                            cf_progress progress{};
                            progress.round = info.round;
                            progress.index = info.nodeId;
                            progress.count = 0;
                            progress.node_id = info.nodeId;
                            progress.original_index = -1;
                            handle->callback(&progress, handle->user);
                        }
                    },
                    &localError, nullptr);
            } else {
                std::vector<clickflow::StepSnapshot> snapshot;
                snapshot.reserve(documentCopy.steps.size());
                for (size_t i = 0; i < documentCopy.steps.size(); ++i) {
                    if (documentCopy.steps[i].enabled) {
                        snapshot.push_back(clickflow::StepSnapshot{documentCopy.steps[i], static_cast<int>(i)});
                    }
                }
                result = clickflow::RunSequence(
                    snapshot, settings, handle->stopEvent,
                    [handle](const clickflow::ProgressInfo& info) {
                        if (handle->callback != nullptr) {
                            cf_progress progress{};
                            progress.round = info.round;
                            progress.index = info.execIndex;
                            progress.count = info.execCount;
                            progress.node_id = -1;
                            progress.original_index = info.originalIndex;
                            handle->callback(&progress, handle->user);
                        }
                    },
                    &localError);
            }
        } catch (...) {
            localError = L"unexpected error";
            result = clickflow::ExecResult::Failed;
        }
        {
            std::lock_guard<std::mutex> lock(handle->mutex);
            handle->result.result = static_cast<int>(result);
            handle->result.rounds = result == clickflow::ExecResult::Completed ? settings.loopCount : 0;
            handle->error = localError;
            handle->done = true;
        }
        handle->cv.notify_all();
    });
    return run;
}

void CF_CALL cf_run_stop(cf_run* run) {
    if (run != nullptr && run->stopEvent != nullptr) {
        SetEvent(run->stopEvent);
    }
}

int CF_CALL cf_run_wait(cf_run* run, int timeout_ms) {
    if (run == nullptr) {
        return 1;
    }
    std::unique_lock<std::mutex> lock(run->mutex);
    if (timeout_ms < 0) {
        run->cv.wait(lock, [run]() { return run->done; });
        return 1;
    }
    return run->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [run]() { return run->done; }) ? 1 : 0;
}

int CF_CALL cf_run_is_done(cf_run* run) {
    if (run == nullptr) {
        return 1;
    }
    std::lock_guard<std::mutex> lock(run->mutex);
    return run->done ? 1 : 0;
}

int CF_CALL cf_run_get_result(cf_run* run, cf_run_result* out) {
    if (run == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(run->mutex);
    if (!run->done) {
        return 0;
    }
    if (out != nullptr) {
        *out = run->result;
    }
    return 1;
}

const char* CF_CALL cf_run_error(cf_run* run) {
    if (run == nullptr) {
        return "";
    }
    thread_local std::string buffer;
    std::lock_guard<std::mutex> lock(run->mutex);
    buffer = WideToUtf8(run->error);
    return buffer.c_str();
}

void CF_CALL cf_run_destroy(cf_run* run) {
    if (run == nullptr) {
        return;
    }
    if (run->stopEvent != nullptr) {
        SetEvent(run->stopEvent);
    }
    if (run->thread.joinable()) {
        run->thread.join();
    }
    if (run->stopEvent != nullptr) {
        CloseHandle(run->stopEvent);
        run->stopEvent = nullptr;
    }
    delete run;
}

}  // extern "C"
