/*
 * ClickFlow C API (ClickFlow.dll)
 * --------------------------------
 * Stable C interface for embedding ClickFlow's automation engine in other
 * programs (Python via ctypes, C/C++, C#, ...).
 *
 * Conventions
 *  - All strings are UTF-8, NUL terminated.
 *  - Functions returning `int` return 1 (or >= 0) on success, 0 / -1 on error.
 *    On error `cf_last_error()` returns a UTF-8 message for the calling thread.
 *  - Opaque handles: cf_document, cf_run. Documents are value types for the
 *    API: read a struct, modify it, write it back with cf_doc_set_step /
 *    cf_doc_set_node.
 *  - Fixed-size char arrays inside structs are NUL-terminated UTF-8; strings
 *    longer than the capacity are truncated on a UTF-8 boundary.
 *  - A cf_document is not thread-safe. cf_run_start() copies everything it
 *    needs, so the document may be destroyed while a run is active.
 */
#ifndef CLICKFLOW_CLICKFLOW_H
#define CLICKFLOW_CLICKFLOW_H

#include <stddef.h>

#if defined(_WIN32)
#  if defined(CLICKFLOW_BUILD_DLL)
#    define CF_API __declspec(dllexport)
#  else
#    define CF_API __declspec(dllimport)
#  endif
#  define CF_CALL __cdecl
#else
#  define CF_API
#  define CF_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define CF_VERSION_MAJOR 1
#define CF_VERSION_MINOR 2
#define CF_VERSION_PATCH 0
#define CF_VERSION_STRING "1.2.0"

/* Buffer capacities (UTF-8 bytes, including the NUL terminator). */
#define CF_NAME_CAP 256
#define CF_KEY_CAP 256
#define CF_TEXT_CAP 2048
#define CF_SHORT_CAP 128
#define CF_SIGNAL_CAP 256
#define CF_DETECT_TEXT_CAP 512
#define CF_PAYLOAD_CAP 512
#define CF_TIME_CAP 16

typedef struct cf_document cf_document;
typedef struct cf_run cf_run;

typedef enum cf_doc_kind {
    CF_KIND_SCRIPT = 0,
    CF_KIND_BLUEPRINT = 1
} cf_doc_kind;

typedef enum cf_step_type {
    CF_STEP_LEFT_CLICK = 0,
    CF_STEP_DOUBLE_CLICK = 1,
    CF_STEP_RIGHT_CLICK = 2,
    CF_STEP_MOVE = 3,
    CF_STEP_KEY_PRESS = 4,
    CF_STEP_TEXT_INPUT = 5,
    CF_STEP_DELAY = 6
} cf_step_type;

typedef enum cf_node_type {
    CF_NODE_START = 0,
    CF_NODE_ACTION = 1,
    CF_NODE_CONDITION = 2,
    CF_NODE_STATE_DETECT = 3,
    CF_NODE_BROADCAST = 4,
    CF_NODE_WAIT_BROADCAST = 5,
    CF_NODE_SET_VARIABLE = 6,
    CF_NODE_END = 7
} cf_node_type;

typedef enum cf_condition_kind {
    CF_COND_VARIABLE_COMPARE = 0,
    CF_COND_TIME_BETWEEN = 1,
    CF_COND_SIGNAL_RECEIVED = 2,
    CF_COND_KEY_DOWN = 3,
    CF_COND_MOUSE_IN_RECT = 4
} cf_condition_kind;

typedef enum cf_detect_kind {
    CF_DETECT_PIXEL_COLOR = 0,
    CF_DETECT_FOREGROUND_WINDOW_TITLE = 1,
    CF_DETECT_WINDOW_EXISTS = 2,
    CF_DETECT_PROCESS_RUNNING = 3
} cf_detect_kind;

typedef enum cf_compare_op {
    CF_OP_EQ = 0,
    CF_OP_NE = 1,
    CF_OP_GT = 2,
    CF_OP_LT = 3,
    CF_OP_GE = 4,
    CF_OP_LE = 5
} cf_compare_op;

typedef enum cf_var_op {
    CF_VAR_ASSIGN = 0,
    CF_VAR_ADD = 1,
    CF_VAR_SUB = 2
} cf_var_op;

typedef enum cf_run_result_code {
    CF_RUN_COMPLETED = 0,
    CF_RUN_STOPPED = 1,
    CF_RUN_FAILED = 2
} cf_run_result_code;

typedef enum cf_field {
    CF_FIELD_LOOP_COUNT = 0,        /* 0 = infinite */
    CF_FIELD_LOOP_INTERVAL_MS = 1,
    CF_FIELD_START_DELAY_SEC = 2,
    CF_FIELD_MINIMIZE_ON_START = 3 /* 0 / 1 */
} cf_field;

typedef struct cf_step {
    int type; /* cf_step_type */
    int x;
    int y;
    int duration_ms;  /* Delay: wait time; other steps ignore it */
    int wait_after_ms; /* extra pause after the step */
    int enabled;      /* 0 / 1 */
    char key[CF_KEY_CAP];   /* KeyPress: "Ctrl+C", "Enter", ... */
    char text[CF_TEXT_CAP]; /* TextInput: Unicode text */
} cf_step;

typedef struct cf_node {
    int id;
    int type; /* cf_node_type */
    int x;    /* canvas position (logical pixels) */
    int y;

    /* Action node */
    cf_step action;

    /* Condition node */
    int cond_kind; /* cf_condition_kind */
    char cond_var[CF_SHORT_CAP];
    int cond_op; /* cf_compare_op */
    int cond_value;
    char cond_time_start[CF_TIME_CAP]; /* "HH:MM" or "HH:MM:SS" */
    char cond_time_end[CF_TIME_CAP];
    char cond_signal[CF_SIGNAL_CAP];
    char cond_key[CF_KEY_CAP];
    int cond_x1;
    int cond_y1;
    int cond_x2;
    int cond_y2;

    /* State detection node */
    int detect_kind; /* cf_detect_kind */
    int det_x;
    int det_y;
    char det_color[CF_SHORT_CAP]; /* "#RRGGBB" */
    int det_tolerance;            /* 0..255 */
    char det_text[CF_DETECT_TEXT_CAP];

    /* Broadcast / WaitBroadcast nodes */
    char sig_name[CF_SIGNAL_CAP];
    char sig_payload[CF_PAYLOAD_CAP];
    int sig_timeout_ms;
    int sig_latch; /* 0 / 1: pass immediately if already broadcast */

    /* SetVariable node */
    char var_name[CF_SHORT_CAP];
    int var_op; /* cf_var_op */
    int var_value;
} cf_node;

typedef struct cf_link {
    int from_id;
    int port;
    int to_id;
} cf_link;

/* Zero-initialize = use the document's own loop settings. */
typedef struct cf_run_options {
    int has_loop_count;
    int loop_count;
    int has_loop_interval_ms;
    int loop_interval_ms;
    int has_start_delay_ms;
    int start_delay_ms;
} cf_run_options;

typedef struct cf_progress {
    int round;          /* 1-based round number */
    int index;          /* script: exec index; blueprint: node id */
    int count;          /* script: enabled step count; blueprint: 0 */
    int node_id;        /* blueprint: node id; script: -1 */
    int original_index; /* script: index in the document steps; blueprint: -1 */
} cf_progress;

typedef void (CF_CALL *cf_progress_cb)(const cf_progress* info, void* user_data);

typedef struct cf_run_result {
    int result; /* cf_run_result_code */
    int rounds; /* rounds completed or started */
} cf_run_result;

/* ------------------------------------------------------------------------- */
/* Library                                                                   */
/* ------------------------------------------------------------------------- */

CF_API const char* CF_CALL cf_version(void);
CF_API const char* CF_CALL cf_last_error(void);

/* Languages: codes "zh-CN", "en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR". */
CF_API int CF_CALL cf_language_count(void);
CF_API const char* CF_CALL cf_language_code(int index);
CF_API const char* CF_CALL cf_language_name(int index);
CF_API int CF_CALL cf_set_language(const char* code);
CF_API const char* CF_CALL cf_get_language(void);

/* ------------------------------------------------------------------------- */
/* Documents                                                                 */
/* ------------------------------------------------------------------------- */

/* Creates an empty script or blueprint (blueprints start with a Start node). */
CF_API cf_document* CF_CALL cf_doc_create(int kind);
/* Creates the built-in sample blueprint. */
CF_API cf_document* CF_CALL cf_doc_create_sample(void);
/* Loads a .cfas file (legacy config.ini files are imported as scripts). */
CF_API cf_document* CF_CALL cf_doc_load(const char* path);
CF_API void CF_CALL cf_doc_destroy(cf_document* doc);

CF_API int CF_CALL cf_doc_kind(const cf_document* doc);

/* Writes .cfas (atomic). cf_doc_save returns 1 on success, 0 on failure. */
CF_API int CF_CALL cf_doc_save(const cf_document* doc, const char* path);
/* Exports a script to the legacy v1.0 config.ini format (blueprints fail). */
CF_API int CF_CALL cf_doc_export_legacy(const cf_document* doc, const char* path);

/* Document name: copies up to out_cap-1 bytes and returns the length. */
CF_API int CF_CALL cf_doc_get_name(const cf_document* doc, char* out, int out_cap);
CF_API int CF_CALL cf_doc_set_name(cf_document* doc, const char* name);

/* Loop / delay / minimize settings (see cf_field). */
CF_API int CF_CALL cf_doc_get_field(const cf_document* doc, int field);
CF_API int CF_CALL cf_doc_set_field(cf_document* doc, int field, int value);

/* ---- Sequential script steps ------------------------------------------- */

CF_API int CF_CALL cf_doc_step_count(const cf_document* doc);
CF_API int CF_CALL cf_doc_step_get(const cf_document* doc, int index, cf_step* out);
/* Appends a step and returns its index, or -1 on failure. */
CF_API int CF_CALL cf_doc_step_add(cf_document* doc, const cf_step* step);
/* Inserts before `index` (clamped to [0, count]) and returns the new index. */
CF_API int CF_CALL cf_doc_step_insert(cf_document* doc, int index, const cf_step* step);
CF_API int CF_CALL cf_doc_step_set(cf_document* doc, int index, const cf_step* step);
CF_API int CF_CALL cf_doc_step_remove(cf_document* doc, int index);
CF_API int CF_CALL cf_doc_step_clear(cf_document* doc);

/* ---- Blueprint nodes and links ---------------------------------------- */

/* Fills `node` with the default values for `type` (id = 0, position x/y). */
CF_API void CF_CALL cf_node_init(cf_node* node, int type, int x, int y);

CF_API int CF_CALL cf_doc_node_count(const cf_document* doc);
/* Adds a node; its id is assigned automatically. Returns the new id or -1. */
CF_API int CF_CALL cf_doc_node_add(cf_document* doc, const cf_node* node);
/* Fetches a node by id. Returns 1 if found. */
CF_API int CF_CALL cf_doc_node_get(const cf_document* doc, int id, cf_node* out);
/* Replaces the node with the same id. Returns 1 on success. */
CF_API int CF_CALL cf_doc_node_set(cf_document* doc, const cf_node* node);
/* Removes a node and all its links. Start cannot be removed. */
CF_API int CF_CALL cf_doc_node_remove(cf_document* doc, int id);
/* Returns the id of the n-th node in document order (for iteration), or -1. */
CF_API int CF_CALL cf_doc_node_id_at(const cf_document* doc, int index);

CF_API int CF_CALL cf_doc_link_count(const cf_document* doc);
CF_API int CF_CALL cf_doc_link_get(const cf_document* doc, int index, cf_link* out);
/* Connects an output port (replaces an existing link on that port). */
CF_API int CF_CALL cf_doc_link_add(cf_document* doc, int from_id, int port, int to_id);
/* Removes the link starting at (from_id, port). Returns 1 if removed. */
CF_API int CF_CALL cf_doc_link_remove(cf_document* doc, int from_id, int port);
/* Removes every link whose source or target is `node_id`. */
CF_API int CF_CALL cf_doc_link_remove_for_node(cf_document* doc, int node_id);

/* ---- Validation -------------------------------------------------------- */

/* Returns 1 if the document can run. On failure returns 0 and writes a
 * UTF-8 message into errbuf (may be NULL). */
CF_API int CF_CALL cf_doc_validate(const cf_document* doc, char* errbuf, int errcap);

/* ------------------------------------------------------------------------- */
/* Running                                                                   */
/* ------------------------------------------------------------------------- */

/* Runs the document on the calling thread. Returns 1 if the run finished
 * (completed, stopped or failed - check `out->result`), 0 if the document
 * itself is invalid (see cf_last_error). */
CF_API int CF_CALL cf_doc_run(cf_document* doc, const cf_run_options* options, cf_progress_cb cb,
                              void* user_data, cf_run_result* out);

/* Starts a run on a worker thread. Returns NULL on failure. */
CF_API cf_run* CF_CALL cf_run_start(cf_document* doc, const cf_run_options* options, cf_progress_cb cb,
                                    void* user_data);
/* Requests the run to stop (thread-safe, may be called from callbacks). */
CF_API void CF_CALL cf_run_stop(cf_run* run);
/* Waits for completion. Returns 1 when finished, 0 on timeout. */
CF_API int CF_CALL cf_run_wait(cf_run* run, int timeout_ms);
CF_API int CF_CALL cf_run_is_done(cf_run* run);
/* Returns 1 if the run finished; fills `out`. */
CF_API int CF_CALL cf_run_get_result(cf_run* run, cf_run_result* out);
/* Error message of a failed run (UTF-8), empty string otherwise. */
CF_API const char* CF_CALL cf_run_error(cf_run* run);
/* Stops (if still running) and frees the handle. */
CF_API void CF_CALL cf_run_destroy(cf_run* run);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* CLICKFLOW_CLICKFLOW_H */
