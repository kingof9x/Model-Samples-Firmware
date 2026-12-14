#!/usr/bin/env python3
"""Build check for the modded-samples knob map (knobmap/knob-map.toml).

    python knobmap/check_knobmap.py            check; exit 1 on any error (CI runs this)
    python knobmap/check_knobmap.py --write    also regenerate knobmap/KNOB-MAP.md
    python knobmap/check_knobmap.py --map other.toml --root some/dir   (used by the tests)

Fails when:
  * two mods claim the same control in an overlapping situation (engine, view, transport),
    unless one declares `extends = "<other mod>"`;
  * two mods claim the same FUNC + knob layer, on any engine (a FUNC layer means the same thing everywhere);
  * a mod changes a stock control without saying so (kind = "new" where stock already uses it);
  * a mod remaps a knob other than SAMPLE START / SAMPLE LENGTH, or remaps one on the sample engine;
  * a claim names an unknown knob, key, engine, view or transport;
  * source code carries a `@knobmap <mod> <control>` annotation that the map doesn't declare;
  * KNOB-MAP.md is out of date with the .toml.
Warnings (printed, not fatal): claims marked verify = true, and FUNC layers whose stock job is still unknown.

Standard library only (Python 3.11+ for tomllib).
"""
from __future__ import annotations

import argparse
import pathlib
import re
import sys
import tomllib

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent
KINDS = ("new", "refine", "remap")
SOURCE_EXT = {".c", ".h", ".S", ".s", ".py", ".ld", ".inc", ".js"}
ANNOT = re.compile(r"@knobmap\s+([a-z0-9-]+)\s+(\S+)")


class Claim:
    def __init__(self, mod: str, raw: dict, situations: dict):
        self.mod = mod
        self.raw = raw
        self.control = raw.get("control", "")
        self.kind = raw.get("kind", "new")
        self.does = raw.get("does", "")
        self.extends = raw.get("extends")
        self.verify = bool(raw.get("verify", False))
        self.engines = set(raw.get("engines", ["*"]))
        self.view = set(raw.get("view", ["*"]))
        self.transport = set(raw.get("transport", ["*"]))
        self.situations = situations

    def dims(self):
        return (("engines", self.engines), ("view", self.view), ("transport", self.transport))

    def expand(self, dim, vals):
        return set(self.situations[dim]) if "*" in vals else vals

    def overlaps(self, other: "Claim", ignore_engine=False) -> bool:
        for (dim, a), (_, b) in zip(self.dims(), other.dims()):
            if ignore_engine and dim == "engines":
                continue
            if not (self.expand(dim, a) & other.expand(dim, b)):
                return False
        return True

    def where(self) -> str:
        parts = []
        for dim, vals in self.dims():
            if "*" not in vals:
                parts.append("/".join(sorted(vals)))
        return ", ".join(parts) or "everywhere"

    def __repr__(self):
        return f"{self.mod}:{self.control}[{self.where()}]"


def load(path: pathlib.Path) -> dict:
    with open(path, "rb") as f:
        return tomllib.load(f)


def control_kind(control: str) -> tuple[str, str]:
    if ":" not in control:
        return "", control
    k, v = control.split(":", 1)
    return k, v


def key_atoms(name: str) -> list[str]:
    return [re.sub(r"\(.*?\)", "", a) for a in name.split("+")]


def check(data: dict, root: pathlib.Path | None = None) -> tuple[list[str], list[str], list[Claim]]:
    errors: list[str] = []
    warns: list[str] = []
    sit = data.get("situations", {})
    situations = {"engines": sit.get("engines", []), "view": sit.get("view", []), "transport": sit.get("transport", [])}
    knobs = data.get("knobs", {})
    atoms = set(data.get("keys", {}).get("atoms", []))
    remap_slots = data.get("remap_slots", {})
    mods = data.get("mod", [])

    ids = [m.get("id") for m in mods]
    for i in {x for x in ids if ids.count(x) > 1}:
        errors.append(f"mod id '{i}' is used twice")
    if "stock" not in ids:
        errors.append("the map has no 'stock' baseline mod")

    claims: list[Claim] = []
    for m in mods:
        for raw in m.get("claims", []):
            c = Claim(m["id"], raw, situations)
            claims.append(c)
            # --- field validation
            if c.kind not in KINDS:
                errors.append(f"{c!r}: kind must be one of {KINDS}, not '{c.kind}'")
            for dim, vals in c.dims():
                bad = vals - set(situations[dim]) - {"*"}
                if bad:
                    errors.append(f"{c!r}: unknown {dim} {sorted(bad)}")
            ck, name = control_kind(c.control)
            if ck in ("knob", "func"):
                if name not in knobs:
                    errors.append(f"{c!r}: unknown knob '{name}' (knobs: {', '.join(knobs)})")
            elif ck in ("key", "enc"):
                bad = [a for a in key_atoms(name) if a not in atoms]
                if bad:
                    errors.append(f"{c!r}: unknown key(s) {bad}")
            elif ck not in ("menu", "midi"):
                errors.append(f"{c!r}: control must start with knob:, func:, key:, enc:, menu: or midi:")
            if c.extends and c.extends not in ids:
                errors.append(f"{c!r}: extends unknown mod '{c.extends}'")
            if c.verify:
                warns.append(f"verify on the device: {c.mod} {c.control} ({c.does})")

    stock = [c for c in claims if c.mod == "stock"]
    mod_claims = [c for c in claims if c.mod != "stock"]

    # --- rule 3: remaps
    for c in mod_claims:
        ck, name = control_kind(c.control)
        if c.kind == "remap" and ck == "knob":
            if name not in remap_slots:
                errors.append(f"{c!r}: only {', '.join(remap_slots)} may be remapped (rule 3); "
                              f"'{name}' must keep its printed job")
            engines = c.expand("engines", c.engines)
            if "SMPL" in engines:
                errors.append(f"{c!r}: a knob may only be remapped on a non-sample engine, not SMPL (rule 3)")

    # --- rule 2: FUNC layers, one owner everywhere
    for c in mod_claims:
        ck, name = control_kind(c.control)
        if ck == "func":
            sf = knobs.get(name, {}).get("stock_func", "unknown")
            if sf == "unknown":
                warns.append(f"{c.mod} uses FUNC + {name}, whose stock job is not confirmed free yet")
            elif sf != "none" and c.kind == "new":
                errors.append(f"{c!r}: stock FUNC + {name} is '{sf}'; declare kind = 'refine' or 'remap'")

    # --- rule 5: undeclared changes to stock controls
    for c in mod_claims:
        hits = [s for s in stock if s.control == c.control and s.overlaps(c)]
        if hits and c.kind == "new":
            errors.append(f"{c!r}: stock already uses {c.control} here ('{hits[0].does}'); "
                          f"declare kind = 'refine' or 'remap' and say what changes")
        if c.kind in ("refine", "remap") and not hits and not c.extends:
            errs = [o for o in mod_claims if o.control == c.control and o.mod != c.mod]
            if not errs:
                warns.append(f"{c!r}: kind = '{c.kind}' but nothing stock or modded uses this control here")

    # --- rule 4: two mods on one control
    for i, a in enumerate(mod_claims):
        for b in mod_claims[i + 1:]:
            if a.mod == b.mod or a.control != b.control:
                continue
            is_func = a.control.startswith("func:")
            if not a.overlaps(b, ignore_engine=is_func):
                continue
            if a.extends == b.mod or b.extends == a.mod:
                continue
            why = "FUNC layers mean the same on every engine" if is_func else "same situation"
            errors.append(f"conflict: {a.mod} and {b.mod} both claim {a.control} ({why}: "
                          f"{a.where()} vs {b.where()})")

    # --- rule 6: source annotations must be declared
    if root is not None:
        declared = {(c.mod, c.control) for c in claims}
        for path in sorted(root.rglob("*")):
            if not path.is_file() or path.suffix not in SOURCE_EXT or ".git" in path.parts:
                continue
            if path.resolve() == pathlib.Path(__file__).resolve() or "tests" in path.parts:
                continue
            try:
                text = path.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            for n, line in enumerate(text.splitlines(), 1):
                for mod, control in ANNOT.findall(line):
                    if (mod, control) not in declared:
                        errors.append(f"{path.relative_to(root)}:{n}: @knobmap {mod} {control} "
                                      f"is not declared in knob-map.toml")
    return errors, warns, claims


# ---------------------------------------------------------------------------------------------------------------
# KNOB-MAP.md

def render_md(data: dict, claims: list[Claim]) -> str:
    knobs = data.get("knobs", {})
    mods = {m["id"]: m for m in data.get("mod", [])}
    by_control: dict[str, list[Claim]] = {}
    for c in claims:
        by_control.setdefault(c.control, []).append(c)

    def cell(c: Claim) -> str:
        s = f"**{c.mod}**" if c.mod != "stock" else "stock"
        s += f" ({c.kind})" if c.mod != "stock" else ""
        s += f": {c.does}"
        if c.where() != "everywhere":
            s += f" _[{c.where()}]_"
        if c.verify:
            s += " ⚠ verify"
        return s

    out = ["# modded-samples knob map", "",
           "Generated from `knobmap/knob-map.toml` by `python knobmap/check_knobmap.py --write`. "
           "Do not edit by hand: CI fails if this file and the .toml disagree.", "",
           "Kinds: **new** = a control nothing used before; **refine** = same job, more of it "
           "(finer steps, an extra value); **remap** = a different job (only SAMPLE START / SAMPLE LENGTH, "
           "only on non-sample engines). `[…]` = only in that engine / view / transport state.", "",
           "## Track knobs", "",
           "| Knob | Base layer | FUNC + knob |", "|---|---|---|"]
    for k, info in knobs.items():
        base = by_control.get(f"knob:{k}", [])
        func = by_control.get(f"func:{k}", [])
        base_s = "<br>".join(cell(c) for c in base) or "—"
        if func:
            func_s = "<br>".join(cell(c) for c in func)
        else:
            sf = info.get("stock_func", "unknown")
            func_s = {"none": "free", "unknown": "stock job not checked yet"}.get(sf, f"stock: {sf}")
        out.append(f"| {info.get('label', k)} | {base_s} | {func_s} |")

    def section(title, prefix):
        rows = sorted(c for c in by_control if c.startswith(prefix))
        if not rows:
            return
        out.extend(["", f"## {title}", "", "| Control | Who uses it |", "|---|---|"])
        for ctl in rows:
            out.append(f"| `{ctl.split(':', 1)[1]}` | " + "<br>".join(cell(c) for c in by_control[ctl]) + " |")

    section("Keys", "key:")
    section("Encoder", "enc:")
    section("Menus", "menu:")
    section("MIDI", "midi:")

    out.extend(["", "## Mods", "", "| Mod | Source | Status | Phase | Controls |", "|---|---|---|---|---|"])
    for mid, m in mods.items():
        if mid == "stock":
            continue
        n = len(m.get("claims", []))
        out.append(f"| {mid} — {m.get('name', '')} | {m.get('source', '')} | {m.get('status', '')} | "
                   f"{m.get('phase', '—')} | {n or 'none (display only)'} |")
    return "\n".join(out) + "\n"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", type=pathlib.Path, default=HERE / "knob-map.toml")
    ap.add_argument("--md", type=pathlib.Path, default=HERE / "KNOB-MAP.md")
    ap.add_argument("--root", type=pathlib.Path, default=REPO, help="tree scanned for @knobmap annotations")
    ap.add_argument("--write", action="store_true", help="regenerate KNOB-MAP.md")
    ap.add_argument("--no-md", action="store_true", help="skip the KNOB-MAP.md freshness check")
    args = ap.parse_args(argv)

    data = load(args.map)
    errors, warns, claims = check(data, args.root)
    md = render_md(data, claims)
    if args.write:
        args.md.write_text(md, encoding="utf-8", newline="\n")
        print(f"wrote {args.md}")
    elif not args.no_md:
        if not args.md.exists() or args.md.read_text(encoding="utf-8") != md:
            errors.append(f"{args.md.name} is out of date: run python knobmap/check_knobmap.py --write")

    for w in warns:
        print(f"warning: {w}")
    for e in errors:
        print(f"ERROR: {e}")
    mods = len(data.get("mod", []))
    print(f"knob map: {mods} mods, {len(claims)} claims, {len(errors)} errors, {len(warns)} warnings")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
