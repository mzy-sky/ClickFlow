"""ctypes bindings for ClickFlow.dll (the ClickFlow C API).

The DLL is located in this order:
  1. the path in the CLICKFLOW_DLL environment variable;
  2. next to this package (``clickflow/_bin/ClickFlow.dll``);
  3. the package directory itself;
  4. a few common build output folders relative to the repository root.
"""

from __future__ import annotations

import ctypes
import os
import sys
from pathlib import Path

# ---------------------------------------------------------------------------
# Constants (must match include/clickflow/clickflow.h)
# ---------------------------------------------------------------------------
CF_NAME_CAP = 256
CF_KEY_CAP = 256
CF_TEXT_CAP = 2048
CF_SHORT_CAP = 128
CF_SIGNAL_CAP = 256
CF_DETECT_TEXT_CAP = 512
CF_PAYLOAD_CAP = 512
CF_TIME_CAP = 16

CF_KIND_SCRIPT = 0
CF_KIND_BLUEPRINT = 1

CF_STEP_LEFT_CLICK = 0
CF_STEP_DOUBLE_CLICK = 1
CF_STEP_RIGHT_CLICK = 2
CF_STEP_MOVE = 3
CF_STEP_KEY_PRESS = 4
CF_STEP_TEXT_INPUT = 5
CF_STEP_DELAY = 6

CF_NODE_START = 0
CF_NODE_ACTION = 1
CF_NODE_CONDITION = 2
CF_NODE_STATE_DETECT = 3
CF_NODE_BROADCAST = 4
CF_NODE_WAIT_BROADCAST = 5
CF_NODE_SET_VARIABLE = 6
CF_NODE_END = 7

CF_COND_VARIABLE_COMPARE = 0
CF_COND_TIME_BETWEEN = 1
CF_COND_SIGNAL_RECEIVED = 2
CF_COND_KEY_DOWN = 3
CF_COND_MOUSE_IN_RECT = 4

CF_DETECT_PIXEL_COLOR = 0
CF_DETECT_FOREGROUND_WINDOW_TITLE = 1
CF_DETECT_WINDOW_EXISTS = 2
CF_DETECT_PROCESS_RUNNING = 3

CF_OP_EQ = 0
CF_OP_NE = 1
CF_OP_GT = 2
CF_OP_LT = 3
CF_OP_GE = 4
CF_OP_LE = 5

CF_VAR_ASSIGN = 0
CF_VAR_ADD = 1
CF_VAR_SUB = 2

CF_RUN_COMPLETED = 0
CF_RUN_STOPPED = 1
CF_RUN_FAILED = 2

CF_FIELD_LOOP_COUNT = 0
CF_FIELD_LOOP_INTERVAL_MS = 1
CF_FIELD_START_DELAY_SEC = 2
CF_FIELD_MINIMIZE_ON_START = 3


class CfStep(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("duration_ms", ctypes.c_int),
        ("wait_after_ms", ctypes.c_int),
        ("enabled", ctypes.c_int),
        ("key", ctypes.c_char * CF_KEY_CAP),
        ("text", ctypes.c_char * CF_TEXT_CAP),
    ]


class CfNode(ctypes.Structure):
    _fields_ = [
        ("id", ctypes.c_int),
        ("type", ctypes.c_int),
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("action", CfStep),
        ("cond_kind", ctypes.c_int),
        ("cond_var", ctypes.c_char * CF_SHORT_CAP),
        ("cond_op", ctypes.c_int),
        ("cond_value", ctypes.c_int),
        ("cond_time_start", ctypes.c_char * CF_TIME_CAP),
        ("cond_time_end", ctypes.c_char * CF_TIME_CAP),
        ("cond_signal", ctypes.c_char * CF_SIGNAL_CAP),
        ("cond_key", ctypes.c_char * CF_KEY_CAP),
        ("cond_x1", ctypes.c_int),
        ("cond_y1", ctypes.c_int),
        ("cond_x2", ctypes.c_int),
        ("cond_y2", ctypes.c_int),
        ("detect_kind", ctypes.c_int),
        ("det_x", ctypes.c_int),
        ("det_y", ctypes.c_int),
        ("det_color", ctypes.c_char * CF_SHORT_CAP),
        ("det_tolerance", ctypes.c_int),
        ("det_text", ctypes.c_char * CF_DETECT_TEXT_CAP),
        ("sig_name", ctypes.c_char * CF_SIGNAL_CAP),
        ("sig_payload", ctypes.c_char * CF_PAYLOAD_CAP),
        ("sig_timeout_ms", ctypes.c_int),
        ("sig_latch", ctypes.c_int),
        ("var_name", ctypes.c_char * CF_SHORT_CAP),
        ("var_op", ctypes.c_int),
        ("var_value", ctypes.c_int),
    ]


class CfLink(ctypes.Structure):
    _fields_ = [
        ("from_id", ctypes.c_int),
        ("port", ctypes.c_int),
        ("to_id", ctypes.c_int),
    ]


class CfRunOptions(ctypes.Structure):
    _fields_ = [
        ("has_loop_count", ctypes.c_int),
        ("loop_count", ctypes.c_int),
        ("has_loop_interval_ms", ctypes.c_int),
        ("loop_interval_ms", ctypes.c_int),
        ("has_start_delay_ms", ctypes.c_int),
        ("start_delay_ms", ctypes.c_int),
    ]


class CfProgress(ctypes.Structure):
    _fields_ = [
        ("round", ctypes.c_int),
        ("index", ctypes.c_int),
        ("count", ctypes.c_int),
        ("node_id", ctypes.c_int),
        ("original_index", ctypes.c_int),
    ]


class CfRunResult(ctypes.Structure):
    _fields_ = [
        ("result", ctypes.c_int),
        ("rounds", ctypes.c_int),
    ]


CF_PROGRESS_CB = ctypes.CFUNCTYPE(None, ctypes.POINTER(CfProgress), ctypes.c_void_p)


def _candidate_paths() -> list[Path]:
    here = Path(__file__).resolve().parent
    repo_root = here.parent.parent
    candidates: list[Path] = []
    env = os.environ.get("CLICKFLOW_DLL")
    if env:
        candidates.append(Path(env))
    candidates += [
        here / "_bin" / "ClickFlow.dll",
        here / "ClickFlow.dll",
        repo_root / "dist" / "ClickFlow.dll",
        repo_root / "build" / "Release" / "ClickFlow.dll",
        repo_root / "build" / "ClickFlow.dll",
        repo_root.parent / "cf_build_ascii" / "Release" / "ClickFlow.dll",
        repo_root.parent / "cf_build_ascii" / "ClickFlow.dll",
    ]
    return candidates


def _load_library() -> ctypes.CDLL:
    if sys.platform != "win32":
        raise OSError("ClickFlow.dll requires Windows")
    errors: list[str] = []
    for candidate in _candidate_paths():
        if candidate.is_file():
            try:
                return ctypes.CDLL(str(candidate))
            except OSError as exc:  # pragma: no cover - depends on machine state
                errors.append(f"{candidate}: {exc}")
    try:
        return ctypes.CDLL("ClickFlow.dll")
    except OSError as exc:
        errors.append(f"ClickFlow.dll: {exc}")
    raise OSError(
        "ClickFlow.dll was not found. Set CLICKFLOW_DLL to its full path or copy it next to the "
        "clickflow package (clickflow/_bin/ClickFlow.dll).\n" + "\n".join(errors)
    )


lib = _load_library()

lib.cf_version.restype = ctypes.c_char_p
lib.cf_last_error.restype = ctypes.c_char_p
lib.cf_language_count.restype = ctypes.c_int
lib.cf_language_code.argtypes = [ctypes.c_int]
lib.cf_language_code.restype = ctypes.c_char_p
lib.cf_language_name.argtypes = [ctypes.c_int]
lib.cf_language_name.restype = ctypes.c_char_p
lib.cf_set_language.argtypes = [ctypes.c_char_p]
lib.cf_set_language.restype = ctypes.c_int
lib.cf_get_language.restype = ctypes.c_char_p

lib.cf_doc_create.argtypes = [ctypes.c_int]
lib.cf_doc_create.restype = ctypes.c_void_p
lib.cf_doc_create_sample.restype = ctypes.c_void_p
lib.cf_doc_load.argtypes = [ctypes.c_char_p]
lib.cf_doc_load.restype = ctypes.c_void_p
lib.cf_doc_destroy.argtypes = [ctypes.c_void_p]
lib.cf_doc_kind.argtypes = [ctypes.c_void_p]
lib.cf_doc_kind.restype = ctypes.c_int
lib.cf_doc_save.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
lib.cf_doc_save.restype = ctypes.c_int
lib.cf_doc_export_legacy.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
lib.cf_doc_export_legacy.restype = ctypes.c_int
lib.cf_doc_get_name.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
lib.cf_doc_get_name.restype = ctypes.c_int
lib.cf_doc_set_name.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
lib.cf_doc_set_name.restype = ctypes.c_int
lib.cf_doc_get_field.argtypes = [ctypes.c_void_p, ctypes.c_int]
lib.cf_doc_get_field.restype = ctypes.c_int
lib.cf_doc_set_field.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
lib.cf_doc_set_field.restype = ctypes.c_int

lib.cf_doc_step_count.argtypes = [ctypes.c_void_p]
lib.cf_doc_step_count.restype = ctypes.c_int
lib.cf_doc_step_get.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(CfStep)]
lib.cf_doc_step_get.restype = ctypes.c_int
lib.cf_doc_step_add.argtypes = [ctypes.c_void_p, ctypes.POINTER(CfStep)]
lib.cf_doc_step_add.restype = ctypes.c_int
lib.cf_doc_step_insert.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(CfStep)]
lib.cf_doc_step_insert.restype = ctypes.c_int
lib.cf_doc_step_set.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(CfStep)]
lib.cf_doc_step_set.restype = ctypes.c_int
lib.cf_doc_step_remove.argtypes = [ctypes.c_void_p, ctypes.c_int]
lib.cf_doc_step_remove.restype = ctypes.c_int
lib.cf_doc_step_clear.argtypes = [ctypes.c_void_p]
lib.cf_doc_step_clear.restype = ctypes.c_int

lib.cf_node_init.argtypes = [ctypes.POINTER(CfNode), ctypes.c_int, ctypes.c_int, ctypes.c_int]
lib.cf_doc_node_count.argtypes = [ctypes.c_void_p]
lib.cf_doc_node_count.restype = ctypes.c_int
lib.cf_doc_node_add.argtypes = [ctypes.c_void_p, ctypes.POINTER(CfNode)]
lib.cf_doc_node_add.restype = ctypes.c_int
lib.cf_doc_node_get.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(CfNode)]
lib.cf_doc_node_get.restype = ctypes.c_int
lib.cf_doc_node_set.argtypes = [ctypes.c_void_p, ctypes.POINTER(CfNode)]
lib.cf_doc_node_set.restype = ctypes.c_int
lib.cf_doc_node_remove.argtypes = [ctypes.c_void_p, ctypes.c_int]
lib.cf_doc_node_remove.restype = ctypes.c_int
lib.cf_doc_node_id_at.argtypes = [ctypes.c_void_p, ctypes.c_int]
lib.cf_doc_node_id_at.restype = ctypes.c_int

lib.cf_doc_link_count.argtypes = [ctypes.c_void_p]
lib.cf_doc_link_count.restype = ctypes.c_int
lib.cf_doc_link_get.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(CfLink)]
lib.cf_doc_link_get.restype = ctypes.c_int
lib.cf_doc_link_add.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
lib.cf_doc_link_add.restype = ctypes.c_int
lib.cf_doc_link_remove.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
lib.cf_doc_link_remove.restype = ctypes.c_int
lib.cf_doc_link_remove_for_node.argtypes = [ctypes.c_void_p, ctypes.c_int]
lib.cf_doc_link_remove_for_node.restype = ctypes.c_int

lib.cf_doc_validate.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
lib.cf_doc_validate.restype = ctypes.c_int
lib.cf_doc_run.argtypes = [
    ctypes.c_void_p,
    ctypes.POINTER(CfRunOptions),
    CF_PROGRESS_CB,
    ctypes.c_void_p,
    ctypes.POINTER(CfRunResult),
]
lib.cf_doc_run.restype = ctypes.c_int
lib.cf_run_start.argtypes = [ctypes.c_void_p, ctypes.POINTER(CfRunOptions), CF_PROGRESS_CB, ctypes.c_void_p]
lib.cf_run_start.restype = ctypes.c_void_p
lib.cf_run_stop.argtypes = [ctypes.c_void_p]
lib.cf_run_wait.argtypes = [ctypes.c_void_p, ctypes.c_int]
lib.cf_run_wait.restype = ctypes.c_int
lib.cf_run_is_done.argtypes = [ctypes.c_void_p]
lib.cf_run_is_done.restype = ctypes.c_int
lib.cf_run_get_result.argtypes = [ctypes.c_void_p, ctypes.POINTER(CfRunResult)]
lib.cf_run_get_result.restype = ctypes.c_int
lib.cf_run_error.argtypes = [ctypes.c_void_p]
lib.cf_run_error.restype = ctypes.c_char_p
lib.cf_run_destroy.argtypes = [ctypes.c_void_p]


# ---------------------------------------------------------------------------
# Helpers shared by the Python wrappers
# ---------------------------------------------------------------------------
class ClickFlowError(RuntimeError):
    """Raised when a ClickFlow API call fails."""


class ValidationError(ClickFlowError):
    """Raised when a document cannot run (invalid parameters / structure)."""


def last_error() -> str:
    raw = lib.cf_last_error()
    return raw.decode("utf-8", "replace") if raw else ""


def check(ok: int, message: str | None = None) -> None:
    if not ok:
        raise ClickFlowError(message or last_error() or "ClickFlow API call failed")


def check_validation(ok: int, error: str | None = None) -> None:
    if not ok:
        raise ValidationError(error or last_error() or "Invalid document")


def encode(text: str | None) -> bytes:
    return (text or "").encode("utf-8")


def decode(raw: bytes | None) -> str:
    if not raw:
        return ""
    return raw.split(b"\0", 1)[0].decode("utf-8", "replace")


def version() -> str:
    return decode(lib.cf_version())


def languages() -> list[dict[str, str]]:
    result = []
    for i in range(lib.cf_language_count()):
        result.append(
            {
                "code": decode(lib.cf_language_code(i)),
                "name": decode(lib.cf_language_name(i)),
            }
        )
    return result


def set_language(code: str) -> None:
    check(lib.cf_set_language(encode(code)), f"Unsupported language: {code}")


def get_language() -> str:
    return decode(lib.cf_get_language())
