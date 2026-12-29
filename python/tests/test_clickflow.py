"""Unit tests for the ClickFlow Python package and ``python -m clickflow``.

Run from the repository root::

    python -m unittest discover -s python/tests -v

The tests only execute delay steps and pure-blueprint graphs (no mouse or
keyboard input is injected), so they are safe to run on any machine.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

PYTHON_DIR = Path(__file__).resolve().parents[1]
if str(PYTHON_DIR) not in sys.path:
    sys.path.insert(0, str(PYTHON_DIR))

import clickflow  # noqa: E402
from clickflow import (  # noqa: E402
    Blueprint,
    ClickFlowError,
    Script,
    Step,
    ValidationError,
    get_language,
    languages,
    set_language,
)


class TempDirTestCase(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory(prefix="clickflow_test_")
        self.tmp = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()


class LibraryTests(unittest.TestCase):
    def test_version_matches_dll(self) -> None:
        self.assertEqual(clickflow.version(), "1.2.0")
        self.assertEqual(clickflow.__version__, "1.2.0")

    def test_languages(self) -> None:
        items = languages()
        self.assertEqual(
            [item["code"] for item in items],
            ["zh-CN", "en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR"],
        )
        for item in items:
            self.assertTrue(item["name"])

    def test_set_language_roundtrip(self) -> None:
        original = get_language()
        try:
            for code in ("en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR", "zh-CN"):
                set_language(code)
                self.assertEqual(get_language(), code)
            with self.assertRaises(ClickFlowError):
                set_language("xx-XX")
            self.assertEqual(get_language(), "zh-CN")
        finally:
            set_language(original)


class ScriptTests(TempDirTestCase):
    def test_fluent_builder(self) -> None:
        script = Script.new("demo")
        self.assertEqual(script.kind, "script")
        self.assertEqual(script.name, "demo")

        returned = (
            script.delay(150)
            .left_click(100, 200, wait_ms=50)
            .double_click(110, 210)
            .right_click(120, 220)
            .move(130, 230)
            .key("Ctrl+C", wait_ms=80)
            .text("你好 ClickFlow 😀")
        )
        self.assertIs(returned, script)
        self.assertEqual(len(script), 7)
        self.assertEqual(script[0].type, "delay")
        self.assertEqual(script[0].duration_ms, 150)
        self.assertEqual(script[1].type, "left_click")
        self.assertEqual((script[1].x, script[1].y, script[1].wait_after_ms), (100, 200, 50))
        self.assertEqual(script[5].type, "key_press")
        self.assertEqual(script[5].key, "Ctrl+C")
        self.assertEqual(script[6].type, "text_input")
        self.assertEqual(script[6].text, "你好 ClickFlow 😀")
        self.assertEqual([step.type for step in script], [
            "delay", "left_click", "double_click", "right_click", "move", "key_press", "text_input",
        ])

    def test_aliases_and_step_dataclass(self) -> None:
        script = Script.new()
        script.click(1, 2).type_text("hi").press("Enter").wait(10)
        self.assertEqual([step.type for step in script], ["left_click", "text_input", "key_press", "delay"])

        step = Step("click", x=5, y=6)
        self.assertEqual(step.type, "left_click")
        self.assertEqual(step.type_code, 0)
        self.assertEqual(Step("wait", duration_ms=25).type_code, 6)
        with self.assertRaises(ValueError):
            Step("not_a_step")

    def test_list_operations(self) -> None:
        script = Script.new()
        script.delay(10).delay(20).delay(30)

        self.assertEqual([s.duration_ms for s in script[1:]], [20, 30])
        self.assertEqual(script[-1].duration_ms, 30)
        with self.assertRaises(IndexError):
            _ = script[99]

        script[1] = Step("delay", duration_ms=25)
        self.assertEqual(script[1].duration_ms, 25)

        script.insert(0, Step("delay", duration_ms=5))
        self.assertEqual([s.duration_ms for s in script], [5, 10, 25, 30])

        script.append(Step("delay", duration_ms=40))
        self.assertEqual(len(script), 5)
        removed = script.pop()
        self.assertEqual(removed.duration_ms, 40)

        del script[0]
        self.assertEqual([s.duration_ms for s in script], [10, 25, 30])

        script.clear()
        self.assertEqual(len(script), 0)
        with self.assertRaises(IndexError):
            script.pop()

    def test_metadata_and_description(self) -> None:
        script = Script.new("meta")
        script.loop_count = 4
        script.loop_interval_ms = 250
        script.start_delay_sec = 3
        script.minimize_on_start = True
        script.delay(45)
        data = script.describe()
        self.assertEqual(data["name"], "meta")
        self.assertEqual(data["kind"], "script")
        self.assertEqual(data["loop_count"], 4)
        self.assertEqual(data["loop_interval_ms"], 250)
        self.assertEqual(data["start_delay_sec"], 3)
        self.assertTrue(data["minimize_on_start"])
        self.assertEqual(len(data["steps"]), 1)
        self.assertEqual(data["steps"][0]["type"], "delay")
        self.assertEqual(data["steps"][0]["duration_ms"], 45)
        self.assertEqual(data["steps"][0]["type_code"], 6)

    def test_validation(self) -> None:
        script = Script.new()
        ok, error = script.is_valid()
        self.assertFalse(ok)
        self.assertTrue(error)
        with self.assertRaises(ValidationError):
            script.validate()
        with self.assertRaises(ValidationError):
            script.run(loop_count=1)

        # Disabled-only steps cannot run either.
        disabled = Step("delay", duration_ms=5, enabled=False)
        script.append(disabled)
        self.assertFalse(script.is_valid()[0])

        script.append(Step("delay", duration_ms=5))
        script.validate()
        self.assertEqual(script.is_valid(), (True, ""))

        # Invalid key expression is detected by validation.
        bad = Script.new()
        bad.key("Ctrl+NotAKey")
        ok, error = bad.is_valid()
        self.assertFalse(ok)
        self.assertTrue(error)

    def test_save_load_roundtrip_and_legacy_export(self) -> None:
        path = self.tmp / "roundtrip.cfas"
        script = Script.new("往返脚本")
        script.loop_count = 2
        script.loop_interval_ms = 120
        script.start_delay_sec = 1
        script.minimize_on_start = False
        script.delay(5).left_click(300, 400, wait_ms=70).key("Ctrl+Shift+S").text("中文 = text\nline2")
        step = script[3]
        step.enabled = False
        script[3] = step
        script.save(str(path))
        self.assertEqual(script.path, str(path))
        self.assertTrue(path.is_file())

        loaded = Script.load(str(path))
        self.assertEqual(loaded.kind, "script")
        self.assertEqual(loaded.name, "往返脚本")
        self.assertEqual(loaded.loop_count, 2)
        self.assertEqual(loaded.loop_interval_ms, 120)
        self.assertEqual(loaded.start_delay_sec, 1)
        self.assertFalse(loaded.minimize_on_start)
        self.assertEqual(len(loaded), 4)
        self.assertEqual(loaded[1].x, 300)
        self.assertEqual(loaded[1].wait_after_ms, 70)
        self.assertEqual(loaded[2].key, "Ctrl+Shift+S")
        self.assertEqual(loaded[3].text, "中文 = text\nline2")
        self.assertFalse(loaded[3].enabled)

        # clickflow.load() detects the document kind.
        generic = clickflow.load(str(path))
        self.assertIsInstance(generic, Script)
        self.assertEqual(len(generic), 4)

        # Loading with the wrong class is rejected.
        with self.assertRaises(ClickFlowError):
            Blueprint.load(str(path))

        # Saving again without a path reuses the loaded path.
        generic.delay(9)
        generic.save()
        self.assertEqual(len(clickflow.load(str(path))), 5)

        # Legacy INI export can be imported back as a script.
        legacy = self.tmp / "legacy.ini"
        legacy_script = Script.new("legacy")
        legacy_script.loop_count = 1
        legacy_script.left_click(10, 20, wait_ms=30).key("Enter")
        legacy_script.export_legacy(str(legacy))
        self.assertTrue(legacy.is_file())
        imported = Script.load(str(legacy))
        self.assertEqual(len(imported), 2)
        self.assertEqual(imported[0].type, "left_click")
        self.assertEqual((imported[0].x, imported[0].y), (10, 20))
        self.assertEqual(imported[1].key, "Enter")

        # Blueprints cannot be exported as legacy INI.
        with self.assertRaises(ClickFlowError):
            Blueprint.new().export_legacy(str(self.tmp / "bp.ini"))

    def test_save_requires_path(self) -> None:
        with self.assertRaises(ClickFlowError):
            Script.new().save()
        with self.assertRaises(ClickFlowError):
            Script.load(str(self.tmp / "missing.cfas"))

    def test_run_delay_steps_with_progress(self) -> None:
        script = Script.new("run")
        script.delay(5).delay(5)
        seen = []
        result = script.run(loop_count=2, interval_ms=1, start_delay_ms=0, on_progress=seen.append, record=True)
        self.assertTrue(result.ok)
        self.assertEqual(result.result, "completed")
        self.assertEqual(result.rounds, 2)
        self.assertEqual(result.error, "")
        self.assertEqual(result.progress_count, 4)
        self.assertEqual(len(seen), 4)
        self.assertEqual([event.round for event in seen], [1, 1, 2, 2])
        self.assertEqual([event.index for event in seen], [0, 1, 0, 1])
        self.assertEqual([event.count for event in seen], [2, 2, 2, 2])
        self.assertEqual([event.node_id for event in seen], [-1, -1, -1, -1])
        self.assertEqual([event.original_index for event in seen], [0, 1, 0, 1])
        self.assertFalse(seen[0].is_blueprint)
        self.assertEqual(str(seen[0]), "round 1 · step 1/2")

    def test_async_start_and_stop(self) -> None:
        script = Script.new("async")
        script.delay(25)
        seen = []
        with script.start(loop_count=0, interval_ms=5, start_delay_ms=0, on_progress=seen.append) as handle:
            time.sleep(0.08)
            self.assertFalse(handle.is_done())
            handle.stop()
            result = handle.wait(5000)
        self.assertTrue(result.stopped)
        self.assertEqual(result.result, "stopped")
        self.assertGreaterEqual(result.progress_count, 1)
        self.assertGreaterEqual(len(seen), 1)
        self.assertTrue(all(event.node_id == -1 for event in seen))
        self.assertTrue(handle.is_done())

    def test_async_completes_on_its_own(self) -> None:
        script = Script.new("async-done")
        script.delay(5)
        handle = script.start(loop_count=2, interval_ms=1, start_delay_ms=0)
        try:
            result = handle.wait(5000)
            self.assertTrue(result.ok)
            self.assertEqual(result.rounds, 2)
            self.assertEqual(result.progress_count, 2)
        finally:
            handle.close()

    def test_context_manager_closes_document(self) -> None:
        script = Script.new()
        with script as handle:
            handle.delay(1)
            self.assertEqual(len(handle), 1)
        with self.assertRaises(ClickFlowError):
            _ = len(script)


class BlueprintTests(TempDirTestCase):
    def test_new_blueprint_has_start_only(self) -> None:
        bp = Blueprint.new("bp")
        self.assertEqual(bp.kind, "blueprint")
        self.assertEqual(len(bp), 1)
        start = bp.start()
        self.assertEqual(start.type, "start")
        self.assertEqual(start.id, 1)
        self.assertEqual(bp.links, [])
        ok, error = bp.is_valid()
        self.assertFalse(ok)
        self.assertTrue(error)

    def test_build_links_and_roundtrip(self) -> None:
        bp = Blueprint.new("watcher")
        start = bp.start(x=40, y=160)
        self.assertEqual((start.x, start.y), (40, 160))
        detect = bp.detect("process_running", text="notepad.exe", x=260, y=160)
        notify = bp.action("text_input", text="Notepad is open", x=520, y=80)
        idle = bp.action("delay", duration_ms=250, x=520, y=260, wait_ms=10)
        end = bp.end(x=760, y=160)

        start.link(0, detect)
        detect.link("match", notify)
        detect.link("no_match", idle)
        notify.link("next", end)
        idle.link(0, end)

        self.assertEqual(len(bp), 5)
        self.assertEqual(len(bp.links), 5)
        pairs = {(link.from_id, link.port, link.to_id) for link in bp.links}
        self.assertEqual(
            pairs,
            {
                (start.id, 0, detect.id),
                (detect.id, 0, notify.id),
                (detect.id, 1, idle.id),
                (notify.id, 0, end.id),
                (idle.id, 0, end.id),
            },
        )
        bp.validate()
        self.assertEqual(bp.is_valid(), (True, ""))

        # Re-linking the same port replaces the old link.
        start.link(0, idle)
        self.assertEqual(len(bp.links), 5)
        self.assertIn((start.id, 0, idle.id), {(l.from_id, l.port, l.to_id) for l in bp.links})
        start.link(0, detect)

        path = self.tmp / "watcher.cfas"
        bp.save(str(path))
        loaded = Blueprint.load(str(path))
        self.assertEqual(loaded.name, "watcher")
        self.assertEqual(len(loaded), 5)
        self.assertEqual(len(loaded.links), 5)
        self.assertEqual(loaded.start().id, start.id)
        got = loaded.node(detect.id)
        self.assertEqual(got.type, "state_detect")
        self.assertEqual(got.detect_kind, "process_running")
        self.assertEqual(got.det_text, "notepad.exe")
        self.assertEqual((got.x, got.y), (260, 160))
        act = loaded.node(notify.id)
        self.assertEqual(act.type, "action")
        self.assertEqual(act.action_type, "text_input")
        self.assertEqual(act.action_text, "Notepad is open")
        delay = loaded.node(idle.id)
        self.assertEqual(delay.action_type, "delay")
        self.assertEqual(delay.action_duration_ms, 250)
        self.assertEqual(delay.action_wait_ms, 10)
        loaded.validate()

        with self.assertRaises(ClickFlowError):
            Script.load(str(path))

        # clickflow.load() returns a Blueprint.
        self.assertIsInstance(clickflow.load(str(path)), Blueprint)

    def test_node_fields_and_node_builders(self) -> None:
        bp = Blueprint.new()
        cond = bp.condition(
            "variable_compare", var="score", op=">=", value=10, x=200, y=50
        )
        self.assertEqual(cond.type, "condition")
        self.assertEqual(cond.cond_kind, "variable_compare")
        self.assertEqual(cond.cond_var, "score")
        self.assertEqual(cond.cond_op, ">=")
        self.assertEqual(cond.cond_value, 10)
        cond.cond_value = 42
        self.assertEqual(bp.node(cond.id).cond_value, 42)
        cond.set(cond_op="!=", cond_value=7)
        self.assertEqual((cond.cond_op, cond.cond_value), ("!=", 7))

        time_cond = bp.condition("time_between", time_start="08:00", time_end="17:30")
        self.assertEqual((time_cond.cond_time_start, time_cond.cond_time_end), ("08:00", "17:30"))
        rect_cond = bp.condition("mouse_in_rect", rect=(1, 2, 300, 400))
        self.assertEqual((rect_cond.cond_x1, rect_cond.cond_y1, rect_cond.cond_x2, rect_cond.cond_y2), (1, 2, 300, 400))
        key_cond = bp.condition("key_down", key="Shift")
        self.assertEqual(key_cond.cond_key, "Shift")

        pixel = bp.detect("pixel_color", pixel_x=10, pixel_y=20, color="#FFAA00", tolerance=8)
        self.assertEqual(pixel.detect_kind, "pixel_color")
        self.assertEqual((pixel.det_x, pixel.det_y, pixel.det_color, pixel.det_tolerance), (10, 20, "#FFAA00", 8))

        sig = bp.broadcast("ready", "payload", x=300, y=300)
        self.assertEqual((sig.type, sig.sig_name, sig.sig_payload), ("broadcast", "ready", "payload"))
        waiter = bp.wait_broadcast("ready", timeout_ms=1500, latch=False)
        self.assertEqual((waiter.type, waiter.sig_name, waiter.sig_timeout_ms, waiter.sig_latch),
                         ("wait_broadcast", "ready", 1500, False))
        var = bp.set_variable("count", "+", 2)
        self.assertEqual((var.type, var.var_name, var.var_op, var.var_value), ("set_variable", "count", "add", 2))
        end = bp.end()
        self.assertEqual(end.type, "end")

        with self.assertRaises(AttributeError):
            cond.unknown_field = 1
        with self.assertRaises(AttributeError):
            cond.type = "action"

        data = bp.describe()
        self.assertEqual(data["kind"], "blueprint")
        self.assertEqual(len(data["nodes"]), len(bp))
        self.assertEqual(data["links"], [])

    def test_link_errors_and_removal(self) -> None:
        bp = Blueprint.new()
        start = bp.start()
        action = bp.action("delay", duration_ms=10)

        with self.assertRaises(ValueError):
            start.link("bogus_port", action)
        with self.assertRaises(ValueError):
            bp.unlink(start, "bogus_port")
        with self.assertRaises(KeyError):
            bp.node(999)

        start.link(0, action)
        self.assertEqual(len(bp.links), 1)

        # Unlink by port name / number.
        start.unlink("next")
        self.assertEqual(len(bp.links), 0)
        with self.assertRaises(ClickFlowError):
            start.unlink(0)

        start.link(0, action)
        self.assertEqual(start.unlink_all(), 1)
        self.assertEqual(len(bp.links), 0)

        # Start node cannot be removed; other nodes can.
        with self.assertRaises(ClickFlowError):
            bp.remove_node(start)
        with self.assertRaises(ClickFlowError):
            bp.remove_node(999)
        other = bp.action("delay", duration_ms=5)
        start.link(0, other)
        bp.remove_node(other)
        self.assertEqual(len(bp), 2)
        self.assertEqual(len(bp.links), 0)

        # Actions were validated before unlinking; once unlinked, Start has no link.
        ok, error = bp.is_valid()
        self.assertFalse(ok)
        self.assertTrue(error)

    def test_validation_details(self) -> None:
        bp = Blueprint.new()
        start = bp.start()
        bad_cond = bp.condition("signal_received", signal="")
        start.link(0, bad_cond)
        ok, error = bp.is_valid()
        self.assertFalse(ok)
        self.assertTrue(error)

        bp2 = Blueprint.new()
        bp2.start().link(0, bp2.broadcast("x"))
        bp2.validate()

    def test_sample_blueprint(self) -> None:
        bp = Blueprint.sample()
        self.assertEqual(bp.kind, "blueprint")
        self.assertGreaterEqual(len(bp), 8)
        self.assertGreaterEqual(len(bp.links), 8)
        self.assertEqual(bp.is_valid(), (True, ""))
        hero = clickflow.sample_blueprint()
        self.assertEqual(len(hero), len(bp))

    def test_run_blueprint(self) -> None:
        bp = Blueprint.new("run")
        self.assertTrue(bp.minimize_on_start in (True, False))
        start = bp.start()
        delay = bp.action("delay", duration_ms=5)
        set_var = bp.set_variable("count", "+", 1)
        cond = bp.condition("variable_compare", var="count", op=">=", value=2)
        end = bp.end()
        start.link(0, delay)
        delay.link(0, set_var)
        set_var.link(0, cond)
        cond.link("true", end)
        cond.link("false", delay)  # loop back until count >= 2
        bp.validate()

        seen = []
        result = bp.run(loop_count=1, interval_ms=1, start_delay_ms=0, on_progress=seen.append, record=True)
        self.assertTrue(result.ok)
        self.assertEqual(result.rounds, 1)
        # start, delay, set_variable, condition(false), delay, set_variable, condition(true), end
        self.assertEqual(result.progress_count, 8)
        ids = [event.node_id for event in seen]
        self.assertEqual(ids, [start.id, delay.id, set_var.id, cond.id, delay.id, set_var.id, cond.id, end.id])
        self.assertTrue(all(event.is_blueprint for event in seen))
        self.assertTrue(all(event.original_index == -1 for event in seen))
        self.assertEqual(str(seen[0]), f"round 1 · node #{start.id}")

    def test_multiple_runs_reset_state(self) -> None:
        bp = Blueprint.new()
        start = bp.start()
        start.link(0, bp.broadcast("ping"))
        bp.validate()
        first = bp.run(loop_count=1, start_delay_ms=0)
        second = bp.run(loop_count=1, start_delay_ms=0)
        self.assertTrue(first.ok)
        self.assertTrue(second.ok)


class TopLevelHelperTests(TempDirTestCase):
    def test_helpers(self) -> None:
        script = clickflow.new_script("helper")
        self.assertIsInstance(script, Script)
        self.assertEqual(script.name, "helper")

        bp = clickflow.new_blueprint("helper-bp")
        self.assertIsInstance(bp, Blueprint)
        self.assertEqual(bp.name, "helper-bp")

        path = self.tmp / "helper.cfas"
        script.delay(5)
        script.loop_count = 1
        script.save(str(path))

        self.assertEqual(clickflow.validate_file(str(path)), (True, ""))
        ok, error = clickflow.validate_file(str(self.tmp / "missing.cfas"))
        self.assertFalse(ok)
        self.assertTrue(error)

        result = clickflow.run_file(str(path), start_delay_ms=0, interval_ms=1)
        self.assertTrue(result.ok)
        self.assertEqual(result.rounds, 1)

        bad_path = self.tmp / "bad.cfas"
        Script.new().save(str(bad_path))
        ok, error = clickflow.validate_file(str(bad_path))
        self.assertFalse(ok)
        self.assertTrue(error)


class CliTests(TempDirTestCase):
    def _run(self, *args: str) -> subprocess.CompletedProcess:
        env = os.environ.copy()
        env["PYTHONUTF8"] = "1"
        env["PYTHONIOENCODING"] = "utf-8"
        env["PYTHONPATH"] = str(PYTHON_DIR) + os.pathsep + env.get("PYTHONPATH", "")
        return subprocess.run(
            [sys.executable, "-m", "clickflow", *args],
            capture_output=True,
            text=True,
            encoding="utf-8",
            env=env,
            cwd=str(self.tmp),
            timeout=60,
        )

    def test_version_and_langs(self) -> None:
        result = self._run("--version")
        self.assertEqual(result.returncode, 0)
        self.assertIn("clickflow 1.2.0", result.stdout)

        result = self._run("langs", "--json")
        self.assertEqual(result.returncode, 0)
        items = json.loads(result.stdout)
        self.assertEqual(
            [item["code"] for item in items],
            ["zh-CN", "en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR"],
        )

        result = self._run("langs")
        self.assertEqual(result.returncode, 0)
        for code in ("zh-CN", "en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR"):
            self.assertIn(code, result.stdout)

    def test_new_info_validate_run(self) -> None:
        script_path = self.tmp / "cli script.cfas"
        result = self._run("new", "script", str(script_path), "--name", "cli demo")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(script_path.is_file())

        result = self._run("info", str(script_path), "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(result.stdout)
        self.assertEqual(data["name"], "cli demo")
        self.assertEqual(data["kind"], "script")
        self.assertEqual(data["steps"], [])

        # Empty script is invalid and cannot run.
        result = self._run("validate", str(script_path))
        self.assertEqual(result.returncode, 1)
        result = self._run("validate", str(script_path), "--json")
        self.assertEqual(result.returncode, 1)
        self.assertFalse(json.loads(result.stdout)["valid"])
        result = self._run("run", str(script_path), "--loop", "1", "--delay", "0")
        self.assertEqual(result.returncode, 1)

        bp_path = self.tmp / "cli_bp.cfas"
        result = self._run("new", "blueprint", str(bp_path), "--name", "bp")
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(self._run("info", str(bp_path), "--json").stdout)
        self.assertEqual(data["kind"], "blueprint")
        self.assertEqual(len(data["nodes"]), 1)

        sample_path = self.tmp / "sample.cfas"
        result = self._run("new", "sample", str(sample_path))
        self.assertEqual(result.returncode, 0, result.stderr)
        result = self._run("validate", str(sample_path), "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(json.loads(result.stdout)["valid"])

    def test_run_a_delay_script(self) -> None:
        # Create a script through the library, then run it via the CLI.
        script = Script.new("cli run")
        script.loop_count = 1
        script.delay(5)
        path = self.tmp / "run_me.cfas"
        script.save(str(path))

        result = self._run("run", str(path), "--delay", "0", "--interval", "0", "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(result.stdout)
        self.assertEqual(data["result"], "completed")
        self.assertTrue(data["rounds"] >= 1)

        result = self._run("run", str(path), "--delay", "0", "--quiet")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), "")

    def test_language_option(self) -> None:
        script = Script.new("cli lang")
        script.loop_count = 1
        script.delay(5)
        path = self.tmp / "lang.cfas"
        script.save(str(path))

        for args in (
            ("--lang", "en-US", "info", str(path), "--json"),
            ("info", str(path), "--json", "--lang", "fr-FR"),
            ("validate", str(path), "--lang", "ru-RU"),
            ("langs", "--lang", "pt-BR", "--json"),
        ):
            result = self._run(*args)
            self.assertEqual(result.returncode, 0, result.stderr)

        result = self._run("--lang", "xx-XX", "langs")
        self.assertNotEqual(result.returncode, 0)

    def test_convert_legacy_ini(self) -> None:
        ini_path = self.tmp / "legacy.ini"
        cfas_path = self.tmp / "converted.cfas"
        ini_path.write_text(
            "version=1\nloop_count=1\nloop_interval_ms=100\nstart_delay_sec=0\nminimize_on_start=0\n"
            "step_count=1\nstep.0.type=6\nstep.0.x=0\nstep.0.y=0\nstep.0.duration=5\nstep.0.wait=0\n"
            "step.0.enabled=1\nstep.0.key=\nstep.0.text=\n",
            encoding="utf-8",
        )
        result = self._run("convert", str(ini_path), str(cfas_path), "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(cfas_path.is_file())
        data = json.loads(self._run("info", str(cfas_path), "--json").stdout)
        self.assertEqual(data["kind"], "script")
        self.assertEqual(len(data["steps"]), 1)

        back_path = self.tmp / "back.ini"
        result = self._run("convert", str(cfas_path), str(back_path), "--legacy")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(back_path.is_file())


if __name__ == "__main__":
    unittest.main()
