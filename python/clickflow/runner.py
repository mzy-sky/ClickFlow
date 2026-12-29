"""Running documents: progress callbacks, results and async run handles."""

from __future__ import annotations

import ctypes
from dataclasses import dataclass, field
from typing import Callable, Optional

from . import _native as nat

RESULT_NAMES = {
    nat.CF_RUN_COMPLETED: "completed",
    nat.CF_RUN_STOPPED: "stopped",
    nat.CF_RUN_FAILED: "failed",
}


@dataclass
class Progress:
    """One progress notification (before each step / node visit)."""

    round: int
    index: int
    count: int
    node_id: int
    original_index: int

    @property
    def is_blueprint(self) -> bool:
        return self.node_id >= 0

    def __str__(self) -> str:  # pragma: no cover - cosmetic
        if self.is_blueprint:
            return f"round {self.round} · node #{self.node_id}"
        return f"round {self.round} · step {self.index + 1}/{self.count}"


@dataclass
class RunResult:
    result: str  # "completed" | "stopped" | "failed"
    code: int
    rounds: int
    error: str = ""
    progress_count: int = 0
    events: list[Progress] = field(default_factory=list, repr=False)

    @property
    def ok(self) -> bool:
        return self.result == "completed"

    @property
    def stopped(self) -> bool:
        return self.result == "stopped"

    @property
    def failed(self) -> bool:
        return self.result == "failed"


def build_options(loop_count: Optional[int], interval_ms: Optional[int], start_delay_ms: Optional[int]):
    options = nat.CfRunOptions()
    if loop_count is not None:
        options.has_loop_count = 1
        options.loop_count = int(loop_count)
    if interval_ms is not None:
        options.has_loop_interval_ms = 1
        options.loop_interval_ms = int(interval_ms)
    if start_delay_ms is not None:
        options.has_start_delay_ms = 1
        options.start_delay_ms = int(start_delay_ms)
    return options


def _options_pointer(options: nat.CfRunOptions):
    return ctypes.byref(options)


def make_callback(on_progress: Optional[Callable[[Progress], None]], sink: Optional[list] = None):
    """Wraps a Python callback into a C callback; returns (cb, keepalive)."""

    def _trampoline(info_ptr, _user):
        info = info_ptr.contents
        event = Progress(
            round=info.round,
            index=info.index,
            count=info.count,
            node_id=info.node_id,
            original_index=info.original_index,
        )
        if sink is not None:
            sink.append(event)
        if on_progress is not None:
            try:
                on_progress(event)
            except Exception:  # never let a Python exception cross the C boundary
                pass

    callback = nat.CF_PROGRESS_CB(_trampoline)
    return callback, callback


class RunHandle:
    """Handle for a background run started with :meth:`Document.start`."""

    def __init__(self, handle: int, callback, doc_keepalive, events: list[Progress]):
        self._handle = handle
        self._callback = callback  # keep the ctypes callback alive while running
        self._doc = doc_keepalive
        self._events = events
        self._closed = False

    # -- control ---------------------------------------------------------
    def stop(self) -> None:
        if self._handle and not self._closed:
            nat.lib.cf_run_stop(self._handle)

    def is_done(self) -> bool:
        if self._closed or not self._handle:
            return True
        return bool(nat.lib.cf_run_is_done(self._handle))

    def wait(self, timeout_ms: Optional[int] = None) -> RunResult:
        """Waits for completion (``None`` = forever) and returns the result."""
        if self._closed or not self._handle:
            raise nat.ClickFlowError("run handle is closed")
        nat.lib.cf_run_wait(self._handle, -1 if timeout_ms is None else int(timeout_ms))
        return self.result()

    def result(self) -> RunResult:
        if self._closed or not self._handle:
            raise nat.ClickFlowError("run handle is closed")
        raw = nat.CfRunResult()
        if not nat.lib.cf_run_get_result(self._handle, ctypes.byref(raw)):
            raise nat.ClickFlowError("run is still in progress")
        error = nat.decode(nat.lib.cf_run_error(self._handle))
        return RunResult(
            result=RESULT_NAMES.get(raw.result, "failed"),
            code=raw.result,
            rounds=raw.rounds,
            error=error,
            progress_count=len(self._events),
            events=list(self._events),
        )

    def close(self) -> None:
        if not self._closed and self._handle:
            nat.lib.cf_run_destroy(self._handle)
            self._handle = None
            self._closed = True

    def __enter__(self) -> "RunHandle":
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        self.close()

    def __del__(self):  # pragma: no cover - GC timing is not deterministic
        try:
            self.close()
        except Exception:
            pass
