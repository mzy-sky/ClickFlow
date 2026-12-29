"""``python -m clickflow`` / ``clickflow`` console entry point."""

from __future__ import annotations

import argparse
import json
import sys
from typing import Optional

from . import ClickFlowError, Script, Blueprint, __version__, load, set_language
from ._native import languages as list_languages


def _progress_printer(quiet: bool):
    def _print(event):
        if quiet:
            return
        if event.is_blueprint:
            print(f"round {event.round} · node #{event.node_id}", flush=True)
        else:
            print(f"round {event.round} · step {event.index + 1}/{event.count}", flush=True)

    return _print


def _cmd_run(args) -> int:
    doc = load(args.file)
    with doc:
        kwargs = {"on_progress": _progress_printer(args.quiet or args.json)}
        if args.loop is not None:
            kwargs["loop_count"] = args.loop
        if args.interval is not None:
            kwargs["interval_ms"] = args.interval
        if args.delay is not None:
            kwargs["start_delay_ms"] = int(args.delay * 1000)
        try:
            result = doc.run(**kwargs)
        except ClickFlowError as exc:
            print(f"error: {exc}", file=sys.stderr)
            return 1
    if args.json:
        print(json.dumps({"result": result.result, "rounds": result.rounds, "error": result.error}))
    elif not args.quiet:
        if result.ok:
            print(f"completed · {result.rounds} round(s)")
        elif result.stopped:
            print("stopped")
        else:
            print(f"failed: {result.error}", file=sys.stderr)
    if result.ok:
        return 0
    return 130 if result.stopped else 3


def _cmd_validate(args) -> int:
    try:
        doc = load(args.file)
    except ClickFlowError as exc:
        if args.json:
            print(json.dumps({"valid": False, "error": str(exc)}))
        else:
            print(f"invalid: {exc}", file=sys.stderr)
        return 1
    with doc:
        ok, error = doc.is_valid()
    if args.json:
        print(json.dumps({"valid": ok, "error": error}))
    elif ok:
        print("valid")
    else:
        print(f"invalid: {error}", file=sys.stderr)
    return 0 if ok else 1


def _cmd_info(args) -> int:
    doc = load(args.file)
    with doc:
        data = doc.describe()
    if args.json:
        print(json.dumps(data, ensure_ascii=False))
    else:
        print(f"Name: {data['name'] or '(untitled)'}")
        print(f"Kind: {data['kind']}")
        print(f"Loop count: {data['loop_count']} (0 = infinite)")
        print(f"Loop interval: {data['loop_interval_ms']} ms")
        print(f"Start delay: {data['start_delay_sec']} s")
        print(f"Minimize on start: {'yes' if data['minimize_on_start'] else 'no'}")
        if data["kind"] == "script":
            print(f"Steps: {len(data['steps'])}")
            for i, step in enumerate(data["steps"], 1):
                detail = step["text"] if step["type"] == "text_input" else step["key"] if step["type"] == "key_press" else f"({step['x']}, {step['y']})"
                print(f"  {i}. {step['type']}  {detail}  wait={step['wait_after_ms']}ms  enabled={step['enabled']}")
        else:
            print(f"Nodes: {len(data['nodes'])} · Links: {len(data['links'])}")
            for node in data["nodes"]:
                print(f"  #{node['id']} {node['type']} at ({node['x']}, {node['y']})")
            for link in data["links"]:
                print(f"  #{link['from']}.{link['port']} -> #{link['to']}")
    return 0


def _cmd_new(args) -> int:
    if args.kind == "script":
        doc = Script.new(args.name or "")
    elif args.kind == "blueprint":
        doc = Blueprint.new(args.name or "")
    else:
        doc = Blueprint.sample()
        if args.name:
            doc.name = args.name
    with doc:
        doc.save(args.output)
    print(f"created {args.output}")
    return 0


def _cmd_langs(args) -> int:
    if args.json:
        print(json.dumps(list_languages(), ensure_ascii=False))
    else:
        for item in list_languages():
            print(f"{item['code']}  {item['name']}")
    return 0


def _cmd_convert(args) -> int:
    doc = load(args.input)
    with doc:
        try:
            if args.legacy:
                doc.export_legacy(args.output)
            else:
                doc.save(args.output)
        except ClickFlowError as exc:
            print(f"error: {exc}", file=sys.stderr)
            return 1
    if args.json:
        print(json.dumps({"input": args.input, "output": args.output}))
    else:
        print(f"converted {args.input} -> {args.output}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="clickflow", description="ClickFlow automation from Python")
    parser.add_argument("--lang", help="Language code: zh-CN, en-US, ru-RU, fr-FR, ar-SA, pt-BR")
    parser.add_argument("--version", action="version", version=f"clickflow {__version__}")
    sub = parser.add_subparsers(dest="command")

    def _add_lang(parser: argparse.ArgumentParser) -> None:
        # Accept --lang after the subcommand as well (SUPPRESS keeps the global value).
        parser.add_argument("--lang", default=argparse.SUPPRESS, help="Language code")

    run = sub.add_parser("run", help="Run a .cfas script or blueprint")
    _add_lang(run)
    run.add_argument("file")
    run.add_argument("--loop", type=int, help="Override loop count (0 = infinite)")
    run.add_argument("--interval", type=int, help="Override loop interval in ms")
    run.add_argument("--delay", type=float, help="Override start delay in seconds")
    run.add_argument("--quiet", action="store_true")
    run.add_argument("--json", action="store_true")
    run.set_defaults(func=_cmd_run)

    validate = sub.add_parser("validate", help="Validate a .cfas document")
    _add_lang(validate)
    validate.add_argument("file")
    validate.add_argument("--json", action="store_true")
    validate.set_defaults(func=_cmd_validate)

    info = sub.add_parser("info", help="Show document summary")
    _add_lang(info)
    info.add_argument("file")
    info.add_argument("--json", action="store_true")
    info.set_defaults(func=_cmd_info)

    new = sub.add_parser("new", help="Create a new document")
    _add_lang(new)
    new.add_argument("kind", choices=["script", "blueprint", "sample"])
    new.add_argument("output")
    new.add_argument("--name", default="")
    new.set_defaults(func=_cmd_new)

    langs = sub.add_parser("langs", help="List supported languages")
    _add_lang(langs)
    langs.add_argument("--json", action="store_true")
    langs.set_defaults(func=_cmd_langs)

    convert = sub.add_parser("convert", help="Convert between .cfas and the legacy v1.0 .ini format")
    _add_lang(convert)
    convert.add_argument("input", help="Input .cfas or legacy .ini file")
    convert.add_argument("output", help="Output file")
    convert.add_argument("--legacy", action="store_true", help="Write the legacy v1.0 .ini format (scripts only)")
    convert.add_argument("--json", action="store_true")
    convert.set_defaults(func=_cmd_convert)
    return parser


def main(argv: Optional[list[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if getattr(args, "lang", None):
        try:
            set_language(args.lang)
        except ClickFlowError as exc:
            parser.error(str(exc))
    if not getattr(args, "func", None):
        parser.print_help()
        return 2
    try:
        return args.func(args)
    except ClickFlowError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
