"""Sequential automation scripts (``kind = script``)."""

from __future__ import annotations

import ctypes
from dataclasses import asdict, dataclass
from typing import Iterator, Optional

from . import _native as nat
from .document import Document

STEP_TYPES = {
    "left_click": nat.CF_STEP_LEFT_CLICK,
    "double_click": nat.CF_STEP_DOUBLE_CLICK,
    "right_click": nat.CF_STEP_RIGHT_CLICK,
    "move": nat.CF_STEP_MOVE,
    "key_press": nat.CF_STEP_KEY_PRESS,
    "text_input": nat.CF_STEP_TEXT_INPUT,
    "delay": nat.CF_STEP_DELAY,
}
STEP_TYPE_ALIASES = {
    "click": "left_click",
    "left": "left_click",
    "double": "double_click",
    "right": "right_click",
    "key": "key_press",
    "keys": "key_press",
    "text": "text_input",
    "type": "text_input",
    "wait": "delay",
    "sleep": "delay",
}
STEP_TYPE_NAMES = {code: name for name, code in STEP_TYPES.items()}


def step_type_code(value) -> int:
    if isinstance(value, int):
        if value not in STEP_TYPE_NAMES:
            raise ValueError(f"Unknown step type code: {value}")
        return value
    key = str(value).strip().lower().replace("-", "_").replace(" ", "_")
    key = STEP_TYPE_ALIASES.get(key, key)
    if key not in STEP_TYPES:
        raise ValueError(f"Unknown step type: {value!r}. Valid: {', '.join(STEP_TYPES)}")
    return STEP_TYPES[key]


@dataclass
class Step:
    """One step of a sequential script. Durations are in milliseconds."""

    type: str = "left_click"
    x: int = 0
    y: int = 0
    duration_ms: int = 500
    wait_after_ms: int = 200
    enabled: bool = True
    key: str = ""
    text: str = ""

    def __post_init__(self):
        code = step_type_code(self.type)
        self.type = STEP_TYPE_NAMES[code]

    @property
    def type_code(self) -> int:
        return STEP_TYPES[self.type]

    def to_dict(self) -> dict:
        data = asdict(self)
        data["type_code"] = self.type_code
        return data

    def copy(self, **changes) -> "Step":
        data = asdict(self)
        data.update(changes)
        return Step(**data)


class Script(Document):
    """A sequential automation script: an ordered list of steps run in a loop.

    Example::

        script = Script.new("login macro")
        (script.delay(500)
               .left_click(400, 300, wait_ms=150)
               .text("hello", wait_ms=100)
               .key("Enter"))
        script.loop_count = 3
        script.save("login.cfas")
        script.run()
    """

    _expected_kind = nat.CF_KIND_SCRIPT

    # -- construction ----------------------------------------------------
    @classmethod
    def new(cls, name: str = "") -> "Script":
        """Creates an empty script."""
        doc = cls._adopt(nat.lib.cf_doc_create(nat.CF_KIND_SCRIPT))
        if name:
            doc.name = name
        return doc

    @classmethod
    def load(cls, path: str) -> "Script":
        """Loads a ``.cfas`` script (legacy config.ini files are imported too)."""
        ptr = nat.lib.cf_doc_load(nat.encode(str(path)))
        if not ptr:
            raise nat.ClickFlowError(nat.last_error() or f"Cannot open {path}")
        return cls._adopt(ptr, str(path))

    # -- step conversion ------------------------------------------------
    @staticmethod
    def _to_cf(step: Step) -> nat.CfStep:
        cf = nat.CfStep()
        cf.type = step.type_code
        cf.x = int(step.x)
        cf.y = int(step.y)
        cf.duration_ms = int(step.duration_ms)
        cf.wait_after_ms = int(step.wait_after_ms)
        cf.enabled = 1 if step.enabled else 0
        cf.key = step.key.encode("utf-8")
        cf.text = step.text.encode("utf-8")
        return cf

    @staticmethod
    def _from_cf(cf: nat.CfStep) -> Step:
        return Step(
            type=STEP_TYPE_NAMES.get(cf.type, "left_click"),
            x=cf.x,
            y=cf.y,
            duration_ms=cf.duration_ms,
            wait_after_ms=cf.wait_after_ms,
            enabled=bool(cf.enabled),
            key=nat.decode(cf.key),
            text=nat.decode(cf.text),
        )

    # -- step list -------------------------------------------------------
    def __len__(self) -> int:
        return int(nat.lib.cf_doc_step_count(self._require()))

    def _get(self, index: int) -> Step:
        cf = nat.CfStep()
        if not nat.lib.cf_doc_step_get(self._require(), index, ctypes.byref(cf)):
            raise IndexError(index)
        return self._from_cf(cf)

    def __getitem__(self, index):
        if isinstance(index, slice):
            return [self._get(i) for i in range(*index.indices(len(self)))]
        if index < 0:
            index += len(self)
        return self._get(index)

    def __setitem__(self, index: int, step: Step) -> None:
        if index < 0:
            index += len(self)
        cf = self._to_cf(step)
        nat.check(nat.lib.cf_doc_step_set(self._require(), index, ctypes.byref(cf)))

    def __delitem__(self, index: int) -> None:
        if index < 0:
            index += len(self)
        nat.check(nat.lib.cf_doc_step_remove(self._require(), index))

    def __iter__(self) -> Iterator[Step]:
        for i in range(len(self)):
            yield self._get(i)

    @property
    def steps(self) -> list[Step]:
        return list(self)

    def insert(self, index: int, step: Step) -> int:
        cf = self._to_cf(step)
        result = nat.lib.cf_doc_step_insert(self._require(), int(index), ctypes.byref(cf))
        if result < 0:
            raise nat.ClickFlowError(nat.last_error())
        return result

    def append(self, step: Step) -> "Script":
        self.insert(len(self), step)
        return self

    add = append

    def pop(self, index: int = -1) -> Step:
        if not len(self):
            raise IndexError("pop from empty script")
        if index < 0:
            index += len(self)
        step = self._get(index)
        del self[index]
        return step

    def clear(self) -> "Script":
        nat.check(nat.lib.cf_doc_step_clear(self._require()))
        return self

    # -- fluent builders -------------------------------------------------
    def _add(self, step: Step) -> "Script":
        self.append(step)
        return self

    def left_click(self, x: int, y: int, *, wait_ms: int = 200) -> "Script":
        return self._add(Step("left_click", x=x, y=y, wait_after_ms=wait_ms))

    click = left_click

    def double_click(self, x: int, y: int, *, wait_ms: int = 200) -> "Script":
        return self._add(Step("double_click", x=x, y=y, wait_after_ms=wait_ms))

    def right_click(self, x: int, y: int, *, wait_ms: int = 200) -> "Script":
        return self._add(Step("right_click", x=x, y=y, wait_after_ms=wait_ms))

    def move(self, x: int, y: int, *, wait_ms: int = 200) -> "Script":
        return self._add(Step("move", x=x, y=y, wait_after_ms=wait_ms))

    def key(self, keys: str, *, wait_ms: int = 200) -> "Script":
        return self._add(Step("key_press", key=keys, wait_after_ms=wait_ms))

    press = key

    def text(self, value: str, *, wait_ms: int = 200) -> "Script":
        return self._add(Step("text_input", text=value, wait_after_ms=wait_ms))

    type_text = text

    def delay(self, ms: int) -> "Script":
        return self._add(Step("delay", duration_ms=int(ms), wait_after_ms=0))

    wait = delay

    # -- description -----------------------------------------------------
    def describe(self) -> dict:
        data = super().describe()
        data["steps"] = [step.to_dict() for step in self]
        return data
