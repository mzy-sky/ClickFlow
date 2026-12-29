// Unit tests for the ClickFlow C API (ClickFlow.dll, include/clickflow/clickflow.h).
// No interactive desktop is required: only delay steps and pure-blueprint
// graphs (no input injection) are executed.
#include "clickflow/clickflow.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void Check(bool ok, const char* expr, int line) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::fprintf(stderr, "[FAIL] line %d: %s\n", line, expr);
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

struct ProgressLog {
    int count = 0;
    int lastRound = 0;
    int lastIndex = -1;
    int lastCount = 0;
    int lastNodeId = -1;
    int lastOriginalIndex = -1;
    std::vector<int> indices;
};

void CF_CALL OnProgress(const cf_progress* info, void* user) {
    auto* log = static_cast<ProgressLog*>(user);
    ++log->count;
    log->lastRound = info->round;
    log->lastIndex = info->index;
    log->lastCount = info->count;
    log->lastNodeId = info->node_id;
    log->lastOriginalIndex = info->original_index;
    log->indices.push_back(info->index);
}

cf_step MakeDelay(int ms) {
    cf_step step{};
    step.type = CF_STEP_DELAY;
    step.duration_ms = ms;
    step.wait_after_ms = 0;
    step.enabled = 1;
    return step;
}

void TestLibraryInfo() {
    CHECK(std::strcmp(cf_version(), CF_VERSION_STRING) == 0);
    CHECK(std::strcmp(cf_version(), "1.2.0") == 0);
    CHECK(cf_language_count() == 6);

    const char* expected[] = {"zh-CN", "en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR"};
    for (int i = 0; i < 6; ++i) {
        const char* code = cf_language_code(i);
        const char* name = cf_language_name(i);
        CHECK(code != nullptr && std::strcmp(code, expected[i]) == 0);
        CHECK(name != nullptr && name[0] != '\0');
    }
    CHECK(cf_language_code(6) != nullptr && cf_language_code(6)[0] == '\0');
    CHECK(cf_language_name(6) != nullptr && cf_language_name(6)[0] == '\0');

    const char* original = cf_get_language();
    std::string originalCode = original ? original : "zh-CN";

    for (int i = 0; i < 6; ++i) {
        CHECK(cf_set_language(expected[i]) == 1);
        CHECK(std::strcmp(cf_get_language(), expected[i]) == 0);
    }
    CHECK(cf_set_language("xx-XX") == 0);
    CHECK(cf_last_error() != nullptr && cf_last_error()[0] != '\0');
    CHECK(std::strcmp(cf_get_language(), "pt-BR") == 0);  // unchanged after failure
    CHECK(cf_set_language(originalCode.c_str()) == 1);
}

void TestScriptEditing() {
    cf_document* doc = cf_doc_create(CF_KIND_SCRIPT);
    CHECK(doc != nullptr);
    CHECK(cf_doc_kind(doc) == CF_KIND_SCRIPT);
    CHECK(cf_doc_step_count(doc) == 0);

    CHECK(cf_doc_set_name(doc, "\xE6\xB5\x8B\xE8\xAF\x95 script") == 1);  // "测试 script"
    char name[CF_NAME_CAP]{};
    const int nameLen = cf_doc_get_name(doc, name, CF_NAME_CAP);
    CHECK(nameLen > 0);
    CHECK(std::strcmp(name, "\xE6\xB5\x8B\xE8\xAF\x95 script") == 0);

    // Fields round-trip.
    CHECK(cf_doc_set_field(doc, CF_FIELD_LOOP_COUNT, 7) == 1);
    CHECK(cf_doc_set_field(doc, CF_FIELD_LOOP_INTERVAL_MS, 450) == 1);
    CHECK(cf_doc_set_field(doc, CF_FIELD_START_DELAY_SEC, 3) == 1);
    CHECK(cf_doc_set_field(doc, CF_FIELD_MINIMIZE_ON_START, 1) == 1);
    CHECK(cf_doc_get_field(doc, CF_FIELD_LOOP_COUNT) == 7);
    CHECK(cf_doc_get_field(doc, CF_FIELD_LOOP_INTERVAL_MS) == 450);
    CHECK(cf_doc_get_field(doc, CF_FIELD_START_DELAY_SEC) == 3);
    CHECK(cf_doc_get_field(doc, CF_FIELD_MINIMIZE_ON_START) == 1);

    // Append steps of every kind.
    cf_step delay = MakeDelay(120);
    CHECK(cf_doc_step_add(doc, &delay) == 0);

    cf_step click{};
    click.type = CF_STEP_LEFT_CLICK;
    click.x = 400;
    click.y = 300;
    click.wait_after_ms = 80;
    click.enabled = 1;
    CHECK(cf_doc_step_add(doc, &click) == 1);

    cf_step text{};
    text.type = CF_STEP_TEXT_INPUT;
    text.enabled = 1;
    std::snprintf(text.text, sizeof(text.text), "%s", "hello \xE4\xB8\xAD\xE6\x96\x87");
    CHECK(cf_doc_step_add(doc, &text) == 2);

    cf_step key{};
    key.type = CF_STEP_KEY_PRESS;
    key.enabled = 1;
    std::snprintf(key.key, sizeof(key.key), "%s", "Ctrl+C");
    const int inserted = cf_doc_step_insert(doc, 1, &key);
    CHECK(inserted == 1);
    CHECK(cf_doc_step_count(doc) == 4);

    cf_step got{};
    CHECK(cf_doc_step_get(doc, 1, &got) == 1);
    CHECK(got.type == CF_STEP_KEY_PRESS);
    CHECK(std::strcmp(got.key, "Ctrl+C") == 0);
    CHECK(cf_doc_step_get(doc, 3, &got) == 1);
    CHECK(got.type == CF_STEP_TEXT_INPUT);
    CHECK(std::strcmp(got.text, "hello \xE4\xB8\xAD\xE6\x96\x87") == 0);
    CHECK(cf_doc_step_get(doc, 99, &got) == 0);

    // Update in place, then remove.
    click.x = 640;
    CHECK(cf_doc_step_set(doc, 2, &click) == 1);
    CHECK(cf_doc_step_get(doc, 2, &got) == 1);
    CHECK(got.x == 640 && got.y == 300 && got.wait_after_ms == 80);
    CHECK(cf_doc_step_remove(doc, 1) == 1);
    CHECK(cf_doc_step_count(doc) == 3);
    CHECK(cf_doc_step_remove(doc, 99) == 0);

    // Save / load round-trip (ASCII temp path; the public API takes UTF-8).
    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    char missingPath[MAX_PATH * 2]{};
    // '?' is not a legal character in a Windows file name, so the save must fail.
    std::snprintf(missingPath, sizeof(missingPath), "%lsclickflow_bad_%lu?.cfas", tempDir,
                  static_cast<unsigned long>(GetCurrentProcessId()));
    CHECK(cf_doc_save(doc, missingPath) == 0);
    CHECK(cf_last_error() != nullptr && cf_last_error()[0] != '\0');

    char asciiPath[MAX_PATH * 2]{};
    std::snprintf(asciiPath, sizeof(asciiPath), "%lsclickflow_capi_%lu.cfas", tempDir,
                  static_cast<unsigned long>(GetCurrentProcessId()));
    DeleteFileA(asciiPath);
    CHECK(cf_doc_save(doc, asciiPath) == 1);
    CHECK(GetFileAttributesA(asciiPath) != INVALID_FILE_ATTRIBUTES);

    cf_document* loaded = cf_doc_load(asciiPath);
    CHECK(loaded != nullptr);
    CHECK(cf_doc_kind(loaded) == CF_KIND_SCRIPT);
    CHECK(cf_doc_step_count(loaded) == 3);
    CHECK(cf_doc_get_field(loaded, CF_FIELD_LOOP_COUNT) == 7);
    CHECK(cf_doc_get_field(loaded, CF_FIELD_LOOP_INTERVAL_MS) == 450);
    CHECK(cf_doc_get_name(loaded, name, CF_NAME_CAP) > 0);
    CHECK(std::strcmp(name, "\xE6\xB5\x8B\xE8\xAF\x95 script") == 0);
    CHECK(cf_doc_step_get(loaded, 1, &got) == 1);
    CHECK(got.type == CF_STEP_LEFT_CLICK && got.x == 640);
    CHECK(cf_doc_step_get(loaded, 2, &got) == 1);
    CHECK(std::strcmp(got.text, "hello \xE4\xB8\xAD\xE6\x96\x87") == 0);
    cf_doc_destroy(loaded);

    // Validation: an empty script cannot run.
    char err[512]{};
    CHECK(cf_doc_validate(doc, err, sizeof(err)) == 1);
    cf_doc_step_clear(doc);
    CHECK(cf_doc_step_count(doc) == 0);
    CHECK(cf_doc_validate(doc, err, sizeof(err)) == 0);
    CHECK(err[0] != '\0');

    cf_doc_destroy(doc);
    DeleteFileA(asciiPath);

    // Loading a missing file fails and leaves an error message.
    char missingFile[MAX_PATH * 2]{};
    std::snprintf(missingFile, sizeof(missingFile), "%lsclickflow_capi_%lu_missing.cfas", tempDir,
                  static_cast<unsigned long>(GetCurrentProcessId()));
    DeleteFileA(missingFile);
    CHECK(cf_doc_load(missingFile) == nullptr);
    CHECK(cf_last_error() != nullptr && cf_last_error()[0] != '\0');
}

void TestScriptRun() {
    cf_document* doc = cf_doc_create(CF_KIND_SCRIPT);
    CHECK(doc != nullptr);
    CHECK(cf_doc_set_field(doc, CF_FIELD_LOOP_COUNT, 1) == 1);
    cf_step step = MakeDelay(5);
    cf_doc_step_add(doc, &step);
    cf_doc_step_add(doc, &step);
    step.enabled = 0;
    cf_doc_step_add(doc, &step);  // disabled: skipped and not counted

    cf_run_options options{};
    options.has_loop_count = 1;
    options.loop_count = 2;
    options.has_loop_interval_ms = 1;
    options.loop_interval_ms = 1;
    options.has_start_delay_ms = 1;
    options.start_delay_ms = 0;

    ProgressLog log;
    cf_run_result result{};
    CHECK(cf_doc_run(doc, &options, OnProgress, &log, &result) == 1);
    CHECK(result.result == CF_RUN_COMPLETED);
    CHECK(result.rounds == 2);
    CHECK(log.count == 4);  // 2 enabled steps x 2 rounds
    CHECK(log.lastRound == 2);
    CHECK(log.lastCount == 2);
    CHECK(log.lastNodeId == -1);
    CHECK(log.indices.size() == 4);
    CHECK(log.indices[0] == 0 && log.indices[1] == 1 && log.indices[2] == 0 && log.indices[3] == 1);
    CHECK(log.lastOriginalIndex == 1);

    // Zero-initialized options use the document's own settings (loop_count=1).
    cf_run_options defaults{};
    ProgressLog log2;
    cf_run_result result2{};
    CHECK(cf_doc_run(doc, &defaults, OnProgress, &log2, &result2) == 1);
    CHECK(result2.result == CF_RUN_COMPLETED);
    CHECK(result2.rounds == 1);
    CHECK(log2.count == 2);

    // Invalid document: cf_doc_run returns 0 and sets the last error.
    cf_doc_step_clear(doc);
    cf_run_result bad{};
    CHECK(cf_doc_run(doc, &defaults, nullptr, nullptr, &bad) == 0);
    CHECK(bad.result == CF_RUN_FAILED);
    CHECK(cf_last_error() != nullptr && cf_last_error()[0] != '\0');

    cf_doc_destroy(doc);
}

void TestAsyncRun() {
    cf_document* doc = cf_doc_create(CF_KIND_SCRIPT);
    cf_step step = MakeDelay(30);
    cf_doc_step_add(doc, &step);

    cf_run_options options{};
    options.has_loop_count = 1;
    options.loop_count = 0;  // run until stopped
    options.has_loop_interval_ms = 1;
    options.loop_interval_ms = 5;
    options.has_start_delay_ms = 1;
    options.start_delay_ms = 0;

    ProgressLog log;
    cf_run* run = cf_run_start(doc, &options, OnProgress, &log);
    CHECK(run != nullptr);
    if (run != nullptr) {
        Sleep(60);
        cf_run_stop(run);
        CHECK(cf_run_wait(run, 5000) == 1);
        CHECK(cf_run_is_done(run) == 1);
        cf_run_result result{};
        CHECK(cf_run_get_result(run, &result) == 1);
        CHECK(result.result == CF_RUN_STOPPED);
        CHECK(log.count >= 1);
        cf_run_destroy(run);
    }

    // Invalid document cannot start an async run.
    cf_doc_step_clear(doc);
    cf_run* invalid = cf_run_start(doc, &options, nullptr, nullptr);
    CHECK(invalid == nullptr);
    cf_doc_destroy(doc);
}

void TestBlueprintEditing() {
    cf_document* doc = cf_doc_create(CF_KIND_BLUEPRINT);
    CHECK(doc != nullptr);
    CHECK(cf_doc_kind(doc) == CF_KIND_BLUEPRINT);
    CHECK(cf_doc_node_count(doc) == 1);
    const int startId = cf_doc_node_id_at(doc, 0);
    CHECK(startId > 0);
    cf_node start{};
    CHECK(cf_doc_node_get(doc, startId, &start) == 1);
    CHECK(start.type == CF_NODE_START);

    // Start alone is not a runnable blueprint.
    char err[512]{};
    CHECK(cf_doc_validate(doc, err, sizeof(err)) == 0);
    CHECK(err[0] != '\0');

    cf_node detect{};
    cf_node_init(&detect, CF_NODE_STATE_DETECT, 300, 180);
    detect.detect_kind = CF_DETECT_PROCESS_RUNNING;
    std::snprintf(detect.det_text, sizeof(detect.det_text), "%s", "notepad.exe");
    const int detectId = cf_doc_node_add(doc, &detect);
    CHECK(detectId > startId);

    cf_node action{};
    cf_node_init(&action, CF_NODE_ACTION, 560, 120);
    action.action.type = CF_STEP_TEXT_INPUT;
    action.action.enabled = 1;
    std::snprintf(action.action.text, sizeof(action.action.text), "%s", "ready");
    const int actionId = cf_doc_node_add(doc, &action);
    CHECK(actionId > detectId);

    cf_node end{};
    cf_node_init(&end, CF_NODE_END, 800, 200);
    const int endId = cf_doc_node_add(doc, &end);
    CHECK(endId > actionId);

    CHECK(cf_doc_link_add(doc, startId, 0, detectId) == 1);
    CHECK(cf_doc_link_add(doc, detectId, 0, actionId) == 1);
    CHECK(cf_doc_link_add(doc, detectId, 1, endId) == 1);
    CHECK(cf_doc_link_add(doc, actionId, 0, endId) == 1);
    CHECK(cf_doc_link_add(doc, startId, 0, detectId) == 1);  // same port replaces the old link
    CHECK(cf_doc_link_count(doc) == 4);

    cf_link link{};
    CHECK(cf_doc_link_get(doc, 0, &link) == 1);
    CHECK(link.from_id == startId && link.port == 0 && link.to_id == detectId);
    CHECK(cf_doc_link_get(doc, 99, &link) == 0);

    // Invalid link targets are rejected.
    CHECK(cf_doc_link_add(doc, startId, 0, startId) == 0);
    CHECK(cf_doc_link_add(doc, endId, 0, detectId) == 0);
    CHECK(cf_doc_link_add(doc, startId, 0, 99999) == 0);

    CHECK(cf_doc_validate(doc, err, sizeof(err)) == 1);
    CHECK(err[0] == '\0');

    // Save / load round-trip.
    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    char asciiPath[MAX_PATH * 2]{};
    std::snprintf(asciiPath, sizeof(asciiPath), "%lsclickflow_capi_%lu_blueprint.cfas", tempDir,
                  static_cast<unsigned long>(GetCurrentProcessId()));
    DeleteFileA(asciiPath);
    CHECK(cf_doc_save(doc, asciiPath) == 1);

    cf_document* loaded = cf_doc_load(asciiPath);
    CHECK(loaded != nullptr);
    CHECK(cf_doc_kind(loaded) == CF_KIND_BLUEPRINT);
    CHECK(cf_doc_node_count(loaded) == 4);
    CHECK(cf_doc_link_count(loaded) == 4);
    cf_node got{};
    CHECK(cf_doc_node_get(loaded, detectId, &got) == 1);
    CHECK(got.type == CF_NODE_STATE_DETECT);
    CHECK(got.x == 300 && got.y == 180);
    CHECK(got.detect_kind == CF_DETECT_PROCESS_RUNNING);
    CHECK(std::strcmp(got.det_text, "notepad.exe") == 0);
    cf_doc_destroy(loaded);

    // Detach links and remove nodes.
    CHECK(cf_doc_link_remove(doc, detectId, 1) == 1);
    CHECK(cf_doc_link_count(doc) == 3);
    CHECK(cf_doc_link_remove(doc, detectId, 1) == 0);
    CHECK(cf_doc_link_remove_for_node(doc, endId) == 1);
    CHECK(cf_doc_link_count(doc) == 2);
    CHECK(cf_doc_link_remove_for_node(doc, 99999) == 0);

    CHECK(cf_doc_node_remove(doc, startId) == 0);  // Start cannot be removed
    CHECK(cf_doc_node_remove(doc, endId) == 1);
    CHECK(cf_doc_node_count(doc) == 3);
    CHECK(cf_doc_node_remove(doc, endId) == 0);

    // Blueprint export to the legacy INI format is rejected.
    char legacyPath[MAX_PATH * 2]{};
    std::snprintf(legacyPath, sizeof(legacyPath), "%lsclickflow_capi_%lu_legacy.ini", tempDir,
                  static_cast<unsigned long>(GetCurrentProcessId()));
    CHECK(cf_doc_export_legacy(doc, legacyPath) == 0);
    DeleteFileA(legacyPath);

    cf_doc_destroy(doc);
    DeleteFileA(asciiPath);
}

void TestBlueprintRun() {
    cf_document* doc = cf_doc_create(CF_KIND_BLUEPRINT);
    CHECK(doc != nullptr);
    const int startId = cf_doc_node_id_at(doc, 0);

    cf_node delay{};
    cf_node_init(&delay, CF_NODE_ACTION, 300, 100);
    delay.action.type = CF_STEP_DELAY;
    delay.action.duration_ms = 10;
    delay.action.enabled = 1;
    const int delayId = cf_doc_node_add(doc, &delay);

    cf_node setVar{};
    cf_node_init(&setVar, CF_NODE_SET_VARIABLE, 520, 100);
    setVar.var_op = CF_VAR_ADD;
    setVar.var_value = 2;
    std::snprintf(setVar.var_name, sizeof(setVar.var_name), "%s", "count");
    const int setVarId = cf_doc_node_add(doc, &setVar);

    cf_node end{};
    cf_node_init(&end, CF_NODE_END, 740, 100);
    const int endId = cf_doc_node_add(doc, &end);

    CHECK(cf_doc_link_add(doc, startId, 0, delayId) == 1);
    CHECK(cf_doc_link_add(doc, delayId, 0, setVarId) == 1);
    CHECK(cf_doc_link_add(doc, setVarId, 0, endId) == 1);

    char err[512]{};
    CHECK(cf_doc_validate(doc, err, sizeof(err)) == 1);

    cf_run_options options{};
    options.has_loop_count = 1;
    options.loop_count = 3;
    options.has_loop_interval_ms = 1;
    options.loop_interval_ms = 1;
    options.has_start_delay_ms = 1;
    options.start_delay_ms = 0;

    ProgressLog log;
    cf_run_result result{};
    CHECK(cf_doc_run(doc, &options, OnProgress, &log, &result) == 1);
    CHECK(result.result == CF_RUN_COMPLETED);
    CHECK(result.rounds == 3);
    CHECK(log.count == 12);  // start + delay + set_variable + end per round
    CHECK(log.lastRound == 3);
    CHECK(log.lastNodeId == endId);
    CHECK(log.lastOriginalIndex == -1);
    cf_doc_destroy(doc);

    // Built-in sample blueprint is valid and has nodes and links.
    cf_document* sample = cf_doc_create_sample();
    CHECK(sample != nullptr);
    if (sample != nullptr) {
        CHECK(cf_doc_kind(sample) == CF_KIND_BLUEPRINT);
        CHECK(cf_doc_node_count(sample) >= 5);
        CHECK(cf_doc_link_count(sample) >= 5);
        CHECK(cf_doc_validate(sample, err, sizeof(err)) == 1);
        cf_doc_destroy(sample);
    }
}

}  // namespace

int main() {
    TestLibraryInfo();
    TestScriptEditing();
    TestScriptRun();
    TestAsyncRun();
    TestBlueprintEditing();
    TestBlueprintRun();

    if (g_failures == 0) {
        std::printf("ClickFlow C API tests passed (%d checks)\n", g_checks);
        return 0;
    }
    std::fprintf(stderr, "ClickFlow C API tests: %d of %d checks failed\n", g_failures, g_checks);
    return 1;
}
