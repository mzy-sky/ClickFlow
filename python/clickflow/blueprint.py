"""Rule-based automation blueprints (``kind = blueprint``): nodes + links."""

from __future__ import annotations

import ctypes
from dataclasses import dataclass
from typing import Iterator, Optional

from . import _native as nat
from .document import Document
from .script import STEP_TYPE_ALIASES, STEP_TYPE_NAMES, STEP_TYPES

NODE_TYPES = {
    "start": nat.CF_NODE_START,
    "action": nat.CF_NODE_ACTION,
    "condition": nat.CF_NODE_CONDITION,
    "state_detect": nat.CF_NODE_STATE_DETECT,
    "detect": nat.CF_NODE_STATE_DETECT,
    "broadcast": nat.CF_NODE_BROADCAST,
    "wait_broadcast": nat.CF_NODE_WAIT_BROADCAST,
    "set_variable": nat.CF_NODE_SET_VARIABLE,
    "end": nat.CF_NODE_END,
}
NODE_TYPE_NAMES = {
    nat.CF_NODE_START: "start",
    nat.CF_NODE_ACTION: "action",
    nat.CF_NODE_CONDITION: "condition",
    nat.CF_NODE_STATE_DETECT: "state_detect",
    nat.CF_NODE_BROADCAST: "broadcast",
    nat.CF_NODE_WAIT_BROADCAST: "wait_broadcast",
    nat.CF_NODE_SET_VARIABLE: "set_variable",
    nat.CF_NODE_END: "end",
}
CONDITION_KINDS = {
    "variable_compare": nat.CF_COND_VARIABLE_COMPARE,
    "variable": nat.CF_COND_VARIABLE_COMPARE,
    "time_between": nat.CF_COND_TIME_BETWEEN,
    "time": nat.CF_COND_TIME_BETWEEN,
    "signal_received": nat.CF_COND_SIGNAL_RECEIVED,
    "signal": nat.CF_COND_SIGNAL_RECEIVED,
    "key_down": nat.CF_COND_KEY_DOWN,
    "key": nat.CF_COND_KEY_DOWN,
    "mouse_in_rect": nat.CF_COND_MOUSE_IN_RECT,
    "mouse_rect": nat.CF_COND_MOUSE_IN_RECT,
}
CONDITION_KIND_NAMES = {
    nat.CF_COND_VARIABLE_COMPARE: "variable_compare",
    nat.CF_COND_TIME_BETWEEN: "time_between",
    nat.CF_COND_SIGNAL_RECEIVED: "signal_received",
    nat.CF_COND_KEY_DOWN: "key_down",
    nat.CF_COND_MOUSE_IN_RECT: "mouse_in_rect",
}
DETECT_KINDS = {
    "pixel_color": nat.CF_DETECT_PIXEL_COLOR,
    "pixel": nat.CF_DETECT_PIXEL_COLOR,
    "foreground_window_title": nat.CF_DETECT_FOREGROUND_WINDOW_TITLE,
    "window_title": nat.CF_DETECT_FOREGROUND_WINDOW_TITLE,
    "window_exists": nat.CF_DETECT_WINDOW_EXISTS,
    "process_running": nat.CF_DETECT_PROCESS_RUNNING,
    "process": nat.CF_DETECT_PROCESS_RUNNING,
}
DETECT_KIND_NAMES = {
    nat.CF_DETECT_PIXEL_COLOR: "pixel_color",
    nat.CF_DETECT_FOREGROUND_WINDOW_TITLE: "foreground_window_title",
    nat.CF_DETECT_WINDOW_EXISTS: "window_exists",
    nat.CF_DETECT_PROCESS_RUNNING: "process_running",
}
COMPARE_OPS = {
    "==": nat.CF_OP_EQ,
    "eq": nat.CF_OP_EQ,
    "equals": nat.CF_OP_EQ,
    "!=": nat.CF_OP_NE,
    "ne": nat.CF_OP_NE,
    ">": nat.CF_OP_GT,
    "gt": nat.CF_OP_GT,
    "<": nat.CF_OP_LT,
    "lt": nat.CF_OP_LT,
    ">=": nat.CF_OP_GE,
    "ge": nat.CF_OP_GE,
    "<=": nat.CF_OP_LE,
    "le": nat.CF_OP_LE,
}
COMPARE_OP_NAMES = {
    nat.CF_OP_EQ: "==",
    nat.CF_OP_NE: "!=",
    nat.CF_OP_GT: ">",
    nat.CF_OP_LT: "<",
    nat.CF_OP_GE: ">=",
    nat.CF_OP_LE: "<=",
}
VAR_OPS = {
    "=": nat.CF_VAR_ASSIGN,
    "assign": nat.CF_VAR_ASSIGN,
    "set": nat.CF_VAR_ASSIGN,
    "+": nat.CF_VAR_ADD,
    "+=": nat.CF_VAR_ADD,
    "add": nat.CF_VAR_ADD,
    "-": nat.CF_VAR_SUB,
    "-=": nat.CF_VAR_SUB,
    "sub": nat.CF_VAR_SUB,
    "subtract": nat.CF_VAR_SUB,
}
VAR_OP_NAMES = {nat.CF_VAR_ASSIGN: "assign", nat.CF_VAR_ADD: "add", nat.CF_VAR_SUB: "sub"}

#: Named output ports per node type (port 0 is always the main / true branch).
PORT_NAMES = {
    "condition": {"true": 0, "yes": 0, "false": 1, "no": 1},
    "state_detect": {"match": 0, "true": 0, "no_match": 1, "mismatch": 1, "false": 1},
    "wait_broadcast": {"received": 0, "true": 0, "timeout": 1, "false": 1},
    "default": {"next": 0},
}


def _enum_code(mapping: dict, value, label: str) -> int:
    if isinstance(value, int):
        return value
    key = str(value).strip().lower().replace("-", "_").replace(" ", "_")
    if key in mapping:
        return mapping[key]
    raise ValueError(f"Unknown {label}: {value!r}. Valid: {', '.join(sorted(set(mapping)))}")


def _step_type_code(value) -> int:
    if isinstance(value, int):
        return value
    key = str(value).strip().lower().replace("-", "_").replace(" ", "_")
    key = STEP_TYPE_ALIASES.get(key, key)
    if key in STEP_TYPES:
        return STEP_TYPES[key]
    raise ValueError(f"Unknown action type: {value!r}. Valid: {', '.join(STEP_TYPES)}")


# ---------------------------------------------------------------------------
# Field accessors on CfNode (friendly name -> getter / setter)
# ---------------------------------------------------------------------------
def _get_field(cf: nat.CfNode, name: str):
    if name == "type":
        return NODE_TYPE_NAMES.get(cf.type, "unknown")
    if name == "action_type":
        return STEP_TYPE_NAMES.get(cf.action.type, "left_click")
    if name == "action_enabled":
        return bool(cf.action.enabled)
    if name == "cond_kind":
        return CONDITION_KIND_NAMES.get(cf.cond_kind, "variable_compare")
    if name == "cond_op":
        return COMPARE_OP_NAMES.get(cf.cond_op, "==")
    if name == "detect_kind":
        return DETECT_KIND_NAMES.get(cf.detect_kind, "pixel_color")
    if name == "var_op":
        return VAR_OP_NAMES.get(cf.var_op, "assign")
    if name == "sig_latch":
        return bool(cf.sig_latch)
    if name.startswith("action_"):
        attr = name[len("action_"):]
        attr = {"wait_ms": "wait_after_ms", "duration_ms": "duration_ms"}.get(attr, attr)
        value = getattr(cf.action, attr)
        return nat.decode(value) if isinstance(value, (bytes, bytearray)) else value
    value = getattr(cf, name)
    if isinstance(value, (bytes, bytearray)):
        return nat.decode(value)
    return value


def _set_field(cf: nat.CfNode, name: str, value) -> None:
    if name == "type":
        raise AttributeError("node type cannot be changed")
    if name == "action_type":
        cf.action.type = _step_type_code(value)
        return
    if name == "action_enabled":
        cf.action.enabled = 1 if value else 0
        return
    if name == "cond_kind":
        cf.cond_kind = _enum_code(CONDITION_KINDS, value, "condition kind")
        return
    if name == "cond_op":
        cf.cond_op = _enum_code(COMPARE_OPS, value, "compare op")
        return
    if name == "detect_kind":
        cf.detect_kind = _enum_code(DETECT_KINDS, value, "detect kind")
        return
    if name == "var_op":
        cf.var_op = _enum_code(VAR_OPS, value, "variable op")
        return
    if name == "sig_latch":
        cf.sig_latch = 1 if value else 0
        return
    if name.startswith("action_"):
        attr = name[len("action_"):]
        attr = {"wait_ms": "wait_after_ms"}.get(attr, attr)
        if attr in ("key", "text"):
            setattr(cf.action, attr, str(value).encode("utf-8"))
        else:
            setattr(cf.action, attr, int(value))
        return
    if name in ("cond_var", "cond_time_start", "cond_time_end", "cond_signal", "cond_key", "det_color",
                "det_text", "sig_name", "sig_payload", "var_name"):
        setattr(cf, name, str(value).encode("utf-8"))
        return
    setattr(cf, name, int(value))


NODE_FIELDS = (
    "x", "y", "action_type", "action_x", "action_y", "action_duration_ms", "action_wait_ms", "action_key",
    "action_text", "action_enabled", "cond_kind", "cond_var", "cond_op", "cond_value", "cond_time_start",
    "cond_time_end", "cond_signal", "cond_key", "cond_x1", "cond_y1", "cond_x2", "cond_y2", "detect_kind",
    "det_x", "det_y", "det_color", "det_tolerance", "det_text", "sig_name", "sig_payload", "sig_timeout_ms",
    "sig_latch", "var_name", "var_op", "var_value",
)


@dataclass
class Link:
    from_id: int
    port: int
    to_id: int

    def to_dict(self) -> dict:
        return {"from": self.from_id, "port": self.port, "to": self.to_id}


class Node:
    """Handle to a blueprint node. Field access reads/writes the document live."""

    __slots__ = ("_bp", "_id")

    def __init__(self, bp: "Blueprint", node_id: int):
        object.__setattr__(self, "_bp", bp)
        object.__setattr__(self, "_id", int(node_id))

    @property
    def id(self) -> int:
        return self._id

    @property
    def blueprint(self) -> "Blueprint":
        return self._bp

    def _get(self) -> nat.CfNode:
        cf = nat.CfNode()
        if not nat.lib.cf_doc_node_get(self._bp._require(), self._id, ctypes.byref(cf)):
            raise nat.ClickFlowError(f"Node #{self._id} no longer exists")
        return cf

    def _set(self, cf: nat.CfNode) -> None:
        if not nat.lib.cf_doc_node_set(self._bp._require(), ctypes.byref(cf)):
            raise nat.ClickFlowError(nat.last_error() or f"Cannot update node #{self._id}")

    def get(self, name: str):
        if name not in NODE_FIELDS and name not in ("type", "id"):
            raise AttributeError(name)
        if name == "id":
            return self._id
        return _get_field(self._get(), name)

    def set(self, **fields) -> "Node":
        cf = self._get()
        for name, value in fields.items():
            if name not in NODE_FIELDS:
                raise AttributeError(f"Unknown node field: {name}")
            _set_field(cf, name, value)
        self._set(cf)
        return self

    def __getattr__(self, name: str):
        if name in NODE_FIELDS or name == "type":
            return self.get(name)
        raise AttributeError(name)

    def __setattr__(self, name: str, value) -> None:
        if name in ("_bp", "_id"):
            object.__setattr__(self, name, value)
            return
        if name not in NODE_FIELDS:
            raise AttributeError(f"Unknown node field: {name}")
        cf = self._get()
        _set_field(cf, name, value)
        self._set(cf)

    # -- graph editing ---------------------------------------------------
    def link(self, port, target: "Node | int") -> "Node":
        """Connects an output port (number or name like ``"false"``) to ``target``."""
        self._bp.link(self, port, target)
        return self

    def unlink(self, port=0) -> "Node":
        self._bp.unlink(self, port)
        return self

    def unlink_all(self) -> int:
        """Removes every link connected to this node (incoming and outgoing); returns the count."""
        return self._bp.unlink_all(self)

    def remove(self) -> None:
        self._bp.remove_node(self)

    def to_dict(self) -> dict:
        cf = self._get()
        data = {"id": self._id, "type": _get_field(cf, "type")}
        for name in NODE_FIELDS:
            data[name] = _get_field(cf, name)
        return data

    def __repr__(self) -> str:  # pragma: no cover - cosmetic
        return f"<Node #{self._id} {self.get('type')}>"


class Blueprint(Document):
    """A node graph with branching, state detection, variables and broadcasts.

    Example::

        bp = Blueprint.new("notepad watcher")
        start = bp.start()
        detect = bp.detect("process_running", text="notepad", x=300, y=180)
        notify = bp.action("text_input", text="Notepad is open", x=580, y=90)
        idle = bp.action("delay", duration_ms=400, x=580, y=290)
        start.link(0, detect)
        detect.link("match", notify)
        detect.link("no_match", idle)
        bp.save("watcher.cfas")
    """

    _expected_kind = nat.CF_KIND_BLUEPRINT

    # -- construction ----------------------------------------------------
    @classmethod
    def new(cls, name: str = "") -> "Blueprint":
        """Creates an empty blueprint with a single Start node."""
        doc = cls._adopt(nat.lib.cf_doc_create(nat.CF_KIND_BLUEPRINT))
        if name:
            doc.name = name
        return doc

    @classmethod
    def sample(cls) -> "Blueprint":
        """Creates the built-in sample blueprint."""
        return cls._adopt(nat.lib.cf_doc_create_sample())

    @classmethod
    def load(cls, path: str) -> "Blueprint":
        ptr = nat.lib.cf_doc_load(nat.encode(str(path)))
        if not ptr:
            raise nat.ClickFlowError(nat.last_error() or f"Cannot open {path}")
        return cls._adopt(ptr, str(path))

    # -- nodes -----------------------------------------------------------
    def __len__(self) -> int:
        return int(nat.lib.cf_doc_node_count(self._require()))

    def __iter__(self) -> Iterator[Node]:
        for i in range(len(self)):
            yield Node(self, nat.lib.cf_doc_node_id_at(self._require(), i))

    @property
    def nodes(self) -> list[Node]:
        return list(self)

    def node(self, node_id: int) -> Node:
        cf = nat.CfNode()
        if not nat.lib.cf_doc_node_get(self._require(), int(node_id), ctypes.byref(cf)):
            raise KeyError(f"Node #{node_id} not found")
        return Node(self, node_id)

    get_node = node

    def start(self, *, x: Optional[int] = None, y: Optional[int] = None) -> Node:
        """Returns the Start node (every blueprint has exactly one).

        ``x`` / ``y`` optionally reposition it on the canvas.
        """
        for node in self:
            if node.type == "start":
                if x is not None or y is not None:
                    cf = node._get()
                    if x is not None:
                        cf.x = int(x)
                    if y is not None:
                        cf.y = int(y)
                    node._set(cf)
                return node
        raise nat.ClickFlowError("Blueprint has no Start node")

    def _add(self, node_type: str, x: int, y: int, **fields) -> Node:
        cf = nat.CfNode()
        nat.lib.cf_node_init(ctypes.byref(cf), _enum_code(NODE_TYPES, node_type, "node type"), int(x), int(y))
        for name, value in fields.items():
            if value is None:
                continue
            _set_field(cf, name, value)
        node_id = nat.lib.cf_doc_node_add(self._require(), ctypes.byref(cf))
        if node_id < 0:
            raise nat.ClickFlowError(nat.last_error() or "Cannot add node")
        return Node(self, node_id)

    def action(
        self,
        action: str = "delay",
        *,
        x: int = 0,
        y: int = 0,
        click_x: Optional[int] = None,
        click_y: Optional[int] = None,
        key: Optional[str] = None,
        text: Optional[str] = None,
        duration_ms: Optional[int] = None,
        wait_ms: Optional[int] = None,
        enabled: bool = True,
    ) -> Node:
        """Adds an Action node (click / move / key / text / delay)."""
        return self._add(
            "action",
            x,
            y,
            action_type=action,
            action_x=click_x,
            action_y=click_y,
            action_key=key,
            action_text=text,
            action_duration_ms=duration_ms,
            action_wait_ms=wait_ms,
            action_enabled=enabled,
        )

    def condition(
        self,
        kind: str = "variable_compare",
        *,
        x: int = 0,
        y: int = 0,
        var: Optional[str] = None,
        op: Optional[str] = None,
        value: Optional[int] = None,
        time_start: Optional[str] = None,
        time_end: Optional[str] = None,
        signal: Optional[str] = None,
        key: Optional[str] = None,
        rect: Optional[tuple[int, int, int, int]] = None,
    ) -> Node:
        """Adds a Condition node: port 0 = true, port 1 = false."""
        fields = {
            "cond_kind": kind,
            "cond_var": var,
            "cond_op": op,
            "cond_value": value,
            "cond_time_start": time_start,
            "cond_time_end": time_end,
            "cond_signal": signal,
            "cond_key": key,
        }
        if rect is not None:
            fields.update(cond_x1=rect[0], cond_y1=rect[1], cond_x2=rect[2], cond_y2=rect[3])
        return self._add("condition", x, y, **fields)

    def detect(
        self,
        kind: str = "process_running",
        *,
        x: int = 0,
        y: int = 0,
        pixel_x: Optional[int] = None,
        pixel_y: Optional[int] = None,
        color: Optional[str] = None,
        tolerance: Optional[int] = None,
        text: Optional[str] = None,
    ) -> Node:
        """Adds a StateDetect node: port 0 = match, port 1 = no match."""
        return self._add(
            "state_detect",
            x,
            y,
            detect_kind=kind,
            det_x=pixel_x,
            det_y=pixel_y,
            det_color=color,
            det_tolerance=tolerance,
            det_text=text,
        )

    def broadcast(self, signal: str, payload: str = "", *, x: int = 0, y: int = 0) -> Node:
        """Adds a Broadcast node publishing a named signal."""
        return self._add("broadcast", x, y, sig_name=signal, sig_payload=payload)

    def wait_broadcast(
        self, signal: str, *, timeout_ms: int = 5000, latch: bool = True, x: int = 0, y: int = 0
    ) -> Node:
        """Adds a WaitBroadcast node: port 0 = received, port 1 = timeout."""
        return self._add(
            "wait_broadcast", x, y, sig_name=signal, sig_timeout_ms=timeout_ms, sig_latch=latch
        )

    def set_variable(self, name: str, op: str = "add", value: int = 1, *, x: int = 0, y: int = 0) -> Node:
        """Adds a SetVariable node (assign / add / sub)."""
        return self._add("set_variable", x, y, var_name=name, var_op=op, var_value=value)

    def end(self, *, x: int = 0, y: int = 0) -> Node:
        """Adds an End node."""
        return self._add("end", x, y)

    def remove_node(self, node: "Node | int") -> None:
        node_id = node.id if isinstance(node, Node) else int(node)
        if not nat.lib.cf_doc_node_remove(self._require(), node_id):
            raise nat.ClickFlowError(nat.last_error() or f"Cannot remove node #{node_id}")

    # -- links -----------------------------------------------------------
    def link(self, from_node: "Node | int", port, to_node: "Node | int") -> "Blueprint":
        """Connects ``from_node``'s output ``port`` to ``to_node`` (replaces an existing link)."""
        from_id = from_node.id if isinstance(from_node, Node) else int(from_node)
        to_id = to_node.id if isinstance(to_node, Node) else int(to_node)
        if isinstance(port, str):
            node_type = self.node(from_id).type
            names = PORT_NAMES.get(node_type, PORT_NAMES["default"])
            key = port.strip().lower()
            if key not in names:
                raise ValueError(f"Unknown port name {port!r} for node type {node_type!r}")
            port = names[key]
        if not nat.lib.cf_doc_link_add(self._require(), from_id, int(port), to_id):
            raise nat.ClickFlowError(nat.last_error() or "Cannot link nodes")
        return self

    def unlink(self, from_node: "Node | int", port=0) -> "Blueprint":
        from_id = from_node.id if isinstance(from_node, Node) else int(from_node)
        if isinstance(port, str):
            node_type = self.node(from_id).type
            names = PORT_NAMES.get(node_type, PORT_NAMES["default"])
            key = port.strip().lower()
            if key not in names:
                raise ValueError(f"Unknown port name {port!r} for node type {node_type!r}")
            port = names[key]
        if not nat.lib.cf_doc_link_remove(self._require(), from_id, int(port)):
            raise nat.ClickFlowError(nat.last_error() or "Cannot remove link")
        return self

    def unlink_all(self, node: "Node | int") -> int:
        node_id = node.id if isinstance(node, Node) else int(node)
        return int(nat.lib.cf_doc_link_remove_for_node(self._require(), node_id))

    @property
    def links(self) -> list[Link]:
        result = []
        for i in range(int(nat.lib.cf_doc_link_count(self._require()))):
            link = nat.CfLink()
            if nat.lib.cf_doc_link_get(self._require(), i, ctypes.byref(link)):
                result.append(Link(link.from_id, link.port, link.to_id))
        return result

    # -- description -----------------------------------------------------
    def describe(self) -> dict:
        data = super().describe()
        data["nodes"] = [node.to_dict() for node in self]
        data["links"] = [link.to_dict() for link in self.links]
        return data
