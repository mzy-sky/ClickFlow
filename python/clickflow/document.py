"""Base class shared by :class:`clickflow.Script` and :class:`clickflow.Blueprint`."""

from __future__ import annotations

import ctypes
from typing import Callable, Optional

from . import _native as nat
from .runner import Progress, RunHandle, RunResult, build_options, make_callback

_KIND_NAMES = {nat.CF_KIND_SCRIPT: "script", nat.CF_KIND_BLUEPRINT: "blueprint"}


class Document:
    """Common behaviour of CFAS documents: metadata, saving, validation, running."""

    _expected_kind: Optional[int] = None

    def __init__(self, ptr: int, path: Optional[str] = None):
        self._doc = ptr
        self._path = str(path) if path else None

    # -- lifecycle -------------------------------------------------------
    @classmethod
    def _adopt(cls, ptr: int, path: Optional[str] = None):
        if not ptr:
            raise nat.ClickFlowError(nat.last_error() or "Failed to create document")
        if cls._expected_kind is not None and nat.lib.cf_doc_kind(ptr) != cls._expected_kind:
            nat.lib.cf_doc_destroy(ptr)
            expected = "script" if cls._expected_kind == nat.CF_KIND_SCRIPT else "blueprint"
            raise nat.ClickFlowError(f"Document is not a {expected}")
        return cls(ptr, path)

    def close(self) -> None:
        if getattr(self, "_doc", None):
            nat.lib.cf_doc_destroy(self._doc)
            self._doc = None

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        self.close()

    def __del__(self):  # pragma: no cover - GC timing is not deterministic
        try:
            self.close()
        except Exception:
            pass

    def _require(self) -> int:
        if not self._doc:
            raise nat.ClickFlowError("Document is closed")
        return self._doc

    # -- metadata --------------------------------------------------------
    @property
    def path(self) -> Optional[str]:
        return self._path

    @property
    def kind(self) -> str:
        return _KIND_NAMES.get(nat.lib.cf_doc_kind(self._require()), "script")

    @property
    def name(self) -> str:
        buf = ctypes.create_string_buffer(nat.CF_NAME_CAP)
        nat.lib.cf_doc_get_name(self._require(), buf, nat.CF_NAME_CAP)
        return nat.decode(buf.value)

    @name.setter
    def name(self, value: str) -> None:
        nat.check(nat.lib.cf_doc_set_name(self._require(), nat.encode(value)))

    @property
    def loop_count(self) -> int:
        return int(nat.lib.cf_doc_get_field(self._require(), nat.CF_FIELD_LOOP_COUNT))

    @loop_count.setter
    def loop_count(self, value: int) -> None:
        nat.check(nat.lib.cf_doc_set_field(self._require(), nat.CF_FIELD_LOOP_COUNT, int(value)))

    @property
    def loop_interval_ms(self) -> int:
        return int(nat.lib.cf_doc_get_field(self._require(), nat.CF_FIELD_LOOP_INTERVAL_MS))

    @loop_interval_ms.setter
    def loop_interval_ms(self, value: int) -> None:
        nat.check(nat.lib.cf_doc_set_field(self._require(), nat.CF_FIELD_LOOP_INTERVAL_MS, int(value)))

    @property
    def start_delay_sec(self) -> int:
        return int(nat.lib.cf_doc_get_field(self._require(), nat.CF_FIELD_START_DELAY_SEC))

    @start_delay_sec.setter
    def start_delay_sec(self, value: int) -> None:
        nat.check(nat.lib.cf_doc_set_field(self._require(), nat.CF_FIELD_START_DELAY_SEC, int(value)))

    @property
    def minimize_on_start(self) -> bool:
        return bool(nat.lib.cf_doc_get_field(self._require(), nat.CF_FIELD_MINIMIZE_ON_START))

    @minimize_on_start.setter
    def minimize_on_start(self, value: bool) -> None:
        nat.check(nat.lib.cf_doc_set_field(self._require(), nat.CF_FIELD_MINIMIZE_ON_START, 1 if value else 0))

    # -- persistence -----------------------------------------------------
    def save(self, path: Optional[str] = None) -> str:
        target = str(path) if path else self._path
        if not target:
            raise nat.ClickFlowError("No path given and the document was not loaded from a file")
        if not nat.lib.cf_doc_save(self._require(), nat.encode(target)):
            raise nat.ClickFlowError(nat.last_error())
        self._path = target
        return target

    def export_legacy(self, path: str) -> str:
        """Exports a script to the v1.0 config.ini format (blueprints are rejected)."""
        if not nat.lib.cf_doc_export_legacy(self._require(), nat.encode(path)):
            raise nat.ClickFlowError(nat.last_error())
        return str(path)

    # -- validation ------------------------------------------------------
    def validate(self) -> None:
        """Raises :class:`ValidationError` when the document cannot run."""
        buf = ctypes.create_string_buffer(1024)
        if not nat.lib.cf_doc_validate(self._require(), buf, len(buf)):
            raise nat.ValidationError(nat.decode(buf.value) or nat.last_error())

    def is_valid(self) -> tuple[bool, str]:
        buf = ctypes.create_string_buffer(1024)
        ok = bool(nat.lib.cf_doc_validate(self._require(), buf, len(buf)))
        return ok, "" if ok else (nat.decode(buf.value) or nat.last_error())

    # -- running ---------------------------------------------------------
    def run(
        self,
        *,
        loop_count: Optional[int] = None,
        interval_ms: Optional[int] = None,
        start_delay_ms: Optional[int] = None,
        on_progress: Optional[Callable[[Progress], None]] = None,
        record: bool = False,
    ) -> RunResult:
        """Runs the document on the calling thread and returns a :class:`RunResult`.

        ``loop_count=0`` means run until stopped (use :meth:`start` for background runs).
        """
        options = build_options(loop_count, interval_ms, start_delay_ms)
        events = [] if record else None
        callback, _keepalive = make_callback(on_progress, events)
        out = nat.CfRunResult()
        ok = nat.lib.cf_doc_run(self._require(), ctypes.byref(options), callback, None, ctypes.byref(out))
        if not ok:
            raise nat.ValidationError(nat.last_error() or "Invalid document")
        result_name = {nat.CF_RUN_COMPLETED: "completed", nat.CF_RUN_STOPPED: "stopped"}.get(out.result, "failed")
        error = nat.last_error() if out.result == nat.CF_RUN_FAILED else ""
        return RunResult(
            result=result_name,
            code=int(out.result),
            rounds=int(out.rounds),
            error=error,
            progress_count=len(events) if events is not None else 0,
            events=list(events) if events is not None else [],
        )

    def start(
        self,
        *,
        loop_count: Optional[int] = None,
        interval_ms: Optional[int] = None,
        start_delay_ms: Optional[int] = None,
        on_progress: Optional[Callable[[Progress], None]] = None,
    ) -> RunHandle:
        """Starts a background run and returns a :class:`RunHandle`."""
        options = build_options(loop_count, interval_ms, start_delay_ms)
        events: list[Progress] = []
        callback, keepalive = make_callback(on_progress, events)
        handle = nat.lib.cf_run_start(self._require(), ctypes.byref(options), callback, None)
        if not handle:
            raise nat.ValidationError(nat.last_error() or "Invalid document")
        return RunHandle(handle, keepalive, self, events)

    # -- description -----------------------------------------------------
    def describe(self) -> dict:
        return {
            "name": self.name,
            "kind": self.kind,
            "loop_count": self.loop_count,
            "loop_interval_ms": self.loop_interval_ms,
            "start_delay_sec": self.start_delay_sec,
            "minimize_on_start": self.minimize_on_start,
        }

    def __repr__(self) -> str:  # pragma: no cover - cosmetic
        return f"<{type(self).__name__} name={self.name!r} path={self._path!r}>"
