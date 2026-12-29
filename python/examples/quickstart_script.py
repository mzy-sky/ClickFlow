"""Build a sequential script from Python, validate it and save it as .cfas.

Run from this directory::

    python examples/quickstart_script.py
    python examples/quickstart_script.py --run   # actually injects input
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

# Allow running straight from a checkout without installing the package.
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import clickflow  # noqa: E402
from clickflow import Script  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description="ClickFlow Python quick start")
    parser.add_argument("--out", default="quickstart.cfas", help="Output .cfas path")
    parser.add_argument("--run", action="store_true", help="Run the script after saving (injects real input)")
    args = parser.parse_args()

    script = Script.new("quickstart")
    script.loop_count = 1
    script.start_delay_sec = 2
    (
        script.delay(300)
        .left_click(400, 300, wait_ms=150)
        .text("Hello from ClickFlow for Python", wait_ms=100)
        .key("Enter", wait_ms=100)
        .right_click(400, 300, wait_ms=100)
        .move(500, 320, wait_ms=50)
    )

    ok, error = script.is_valid()
    print(f"valid: {ok}" + (f" ({error})" if error else ""))
    if not ok:
        return 1

    path = script.save(args.out)
    print(f"saved: {path}")
    print(script.describe())

    if args.run:
        result = script.run()
        print(f"run: {result.result} ({result.rounds} round(s))")
        return 0 if result.ok else 1
    print("pass --run to execute the script (it will move the mouse and send keys)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
