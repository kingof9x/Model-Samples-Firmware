"""Checks docs/knob-map.json: no two mods may claim the same control in overlapping
contexts, and every claim names a known context. Writes docs/knob-map.md from it.
    python3 tools/knobmap/check.py [--write]
Standard library only."""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "docs" / "knob-map.json"
OUT = ROOT / "docs" / "knob-map.md"


def overlaps(a, b):
    return a == b or "all" in (a, b)


def check(data):
    errors = []
    claims = data["claims"]
    for c in claims:
        if c["context"] not in data["contexts"]:
            errors.append(f"{c['mod']}: unknown context {c['context']!r}")
    for i, a in enumerate(claims):
        for b in claims[i + 1:]:
            if a["mod"] != b["mod"] and a["control"] == b["control"] and overlaps(a["context"], b["context"]):
                errors.append(f"{a['control']}: claimed by {a['mod']} ({a['context']}) and {b['mod']} ({b['context']})")
    return errors


def render(data):
    lines = ["# Knob map", "", "Generated from `docs/knob-map.json` by `tools/knobmap/check.py --write`. Edit the JSON, not this file.", "", "## Rules", ""]
    lines += [f"{i}. {r}" for i, r in enumerate(data["rules"], 1)]
    lines += ["", "## Claims", "", "| Control | Where | Does | Mod | Status |", "| --- | --- | --- | --- | --- |"]
    for c in sorted(data["claims"], key=lambda c: (c["control"], c["context"])):
        lines.append(f"| {c['control']} | {data['contexts'][c['context']]} | {c['does']} | {c['mod']} | {c['status']} |")
    return "\n".join(lines) + "\n"


def main():
    data = json.loads(SRC.read_text())
    errors = check(data)
    for e in errors:
        print("conflict:", e)
    text = render(data)
    if "--write" in sys.argv:
        OUT.write_text(text)
    elif not OUT.exists() or OUT.read_text() != text:
        errors.append("docs/knob-map.md is out of date: run python3 tools/knobmap/check.py --write")
        print(errors[-1])
    if errors:
        sys.exit(1)
    print(f"knob map ok: {len(data['claims'])} claims, no conflicts")


if __name__ == "__main__":
    main()
