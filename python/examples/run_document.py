"""Load an existing document and run it with a progress callback, or stop it early.

Usage::

    python examples/run_document.py path/to/doc.cfas --loop 1 --delay 2
    python examples/run_document.py path/to/doc.cfas --seconds 3   # stop after 3 s
"""

from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import clickflow  # noqa: E402


def on_progress(event: clickflow.Progress) -> None:
    print(f"  progress: {event}", flush=True)


def main() -> int:
    parser = argparse.ArgumentParser(description="Run a .cfas document")
    parser.add_argument("file")
    parser.add_argument("--loop", type=int, default=1, help="Loop count (0 = until stopped)")
    parser.add_argument("--delay", type=float, default=0.0, help="Start delay in seconds")
    parser.add_argument("--interval", type=int, default=None, help="Loop interval in ms")
    parser.add_argument("--seconds", type=float, default=None, help="Stop after N seconds (async run)")
    args = parser.parse_args()

    doc = clickflow.load(args.file)
    with doc:
        doc.validate()
        print(f"{doc.kind}: {doc.name or '(untitled)'}")

        if args.seconds is None:
            result = doc.run(
                loop_count=args.loop,
                interval_ms=args.interval,
                start_delay_ms=int(args.delay * 1000),
                on_progress=on_progress,
            )
        else:
            handle = doc.start(
                loop_count=args.loop,
                interval_ms=args.interval,
                start_delay_ms=int(args.delay * 1000),
                on_progress=on_progress,
            )
            time.sleep(args.seconds)
            handle.stop()
            result = handle.wait(5000)
            handle.close()

    print(f"result: {result.result}  rounds: {result.rounds}  error: {result.error or '-'}")
    return 0 if result.ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
