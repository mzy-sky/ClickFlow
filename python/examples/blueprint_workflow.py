"""Build a branching blueprint (nodes + links) from Python.

The blueprint checks whether notepad.exe is running and takes one of two
branches. Nothing is executed unless --run is passed; the "match" branch only
waits and broadcasts a signal (it does not type into other windows).
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from clickflow import Blueprint  # noqa: E402


def build() -> Blueprint:
    bp = Blueprint.new("notepad watcher")
    bp.loop_count = 1

    start = bp.start(x=40, y=160)
    detect = bp.detect("process_running", text="notepad.exe", x=260, y=160)
    notify = bp.broadcast("notepad_running", "Notepad is open", x=520, y=80)
    idle = bp.action("delay", duration_ms=200, x=520, y=280)
    end = bp.end(x=760, y=160)

    start.link(0, detect)
    detect.link("match", notify)
    detect.link("no_match", idle)
    notify.link(0, end)
    idle.link(0, end)
    return bp


def main() -> int:
    parser = argparse.ArgumentParser(description="ClickFlow blueprint example")
    parser.add_argument("--out", default="watcher.cfas", help="Output .cfas path")
    parser.add_argument("--run", action="store_true", help="Run one round after saving")
    args = parser.parse_args()

    bp = build()
    bp.validate()
    path = bp.save(args.out)
    print(f"saved: {path}")
    print(f"nodes: {len(bp)}  links: {len(bp.links)}")
    print(json.dumps(bp.describe(), ensure_ascii=False, indent=2)[:1200])

    if args.run:
        result = bp.run(start_delay_ms=0, interval_ms=0)
        print(f"run: {result.result} ({result.rounds} round(s))")
        for event in result.events:
            print(f"  round {event.round} · node #{event.node_id}")
        return 0 if result.ok else 1
    print("pass --run to execute one round")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
