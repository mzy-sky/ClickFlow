"""ClickFlow for Python - build, edit, validate and run ClickFlow automation
scripts and blueprints directly from code.

Quick start::

    import clickflow

    script = clickflow.Script.new("demo")
    script.loop_count = 1
    script.delay(200).left_click(400, 300).text("hello").key("Enter")
    script.save("demo.cfas")
    result = script.run()

    bp = clickflow.Blueprint.new("watcher")
    start = bp.start()
    detect = bp.detect("process_running", text="notepad", x=300, y=180)
    notify = bp.action("text_input", text="Notepad is open", x=580, y=90)
    start.link(0, detect)
    detect.link("match", notify)
    print(bp.describe())
"""

from __future__ import annotations

from . import _native
from ._native import ClickFlowError, ValidationError, get_language, languages, set_language, version
from .blueprint import (
    COMPARE_OPS,
    CONDITION_KINDS,
    DETECT_KINDS,
    NODE_TYPES,
    VAR_OPS,
    Blueprint,
    Link,
    Node,
)
from .document import Document
from .runner import Progress, RunHandle, RunResult
from .script import STEP_TYPES, Script, Step

__version__ = version()

__all__ = [
    "Blueprint",
    "ClickFlowError",
    "COMPARE_OPS",
    "CONDITION_KINDS",
    "DETECT_KINDS",
    "Document",
    "Link",
    "NODE_TYPES",
    "Node",
    "Progress",
    "RunHandle",
    "RunResult",
    "STEP_TYPES",
    "Script",
    "Step",
    "VAR_OPS",
    "ValidationError",
    "__version__",
    "get_language",
    "languages",
    "load",
    "new_blueprint",
    "new_script",
    "run_file",
    "sample_blueprint",
    "set_language",
    "validate_file",
    "version",
]


def load(path: str) -> Document:
    """Loads a ``.cfas`` file and returns a :class:`Script` or :class:`Blueprint`."""
    ptr = _native.lib.cf_doc_load(_native.encode(str(path)))
    if not ptr:
        raise ClickFlowError(_native.last_error() or f"Cannot open {path}")
    if _native.lib.cf_doc_kind(ptr) == _native.CF_KIND_BLUEPRINT:
        return Blueprint._adopt(ptr, str(path))
    return Script._adopt(ptr, str(path))


def new_script(name: str = "") -> Script:
    return Script.new(name)


def new_blueprint(name: str = "") -> Blueprint:
    return Blueprint.new(name)


def sample_blueprint() -> Blueprint:
    return Blueprint.sample()


def run_file(path: str, **kwargs) -> RunResult:
    """Loads ``path`` and runs it. Keyword arguments are forwarded to :meth:`Document.run`."""
    return load(path).run(**kwargs)


def validate_file(path: str) -> tuple[bool, str]:
    """Returns ``(is_valid, error_message)`` for a ``.cfas`` file."""
    try:
        doc = load(path)
    except ClickFlowError as exc:
        return False, str(exc)
    with doc:
        return doc.is_valid()
