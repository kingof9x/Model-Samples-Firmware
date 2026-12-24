"""Tests for knobmap/check_knobmap.py. Run: python -m unittest discover -s knobmap/tests"""
import pathlib
import sys
import tempfile
import tomllib
import unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import check_knobmap as K  # noqa: E402

BASE = """
[situations]
engines = ["SMPL", "ACID", "FM"]
view = ["grid", "keyboard", "step-rec"]
transport = ["stopped", "playing"]
[knobs]
DECAY = { label = "DECAY", stock = "decay", stock_func = "none" }
CUTOFF = { label = "CUTOFF", stock = "cutoff", stock_func = "unknown" }
PITCH = { label = "PITCH", stock = "pitch", stock_func = "fine tune" }
SAMPLE_START = { label = "SAMPLE START", stock = "start", stock_func = "unknown" }
[remap_slots]
SAMPLE_START = "engine main control 1"
[keys]
atoms = ["FUNC", "TRIG", "RETRIG", "REC", "PLAY"]
[[mod]]
id = "stock"
claims = [
  { control = "knob:DECAY", kind = "new", does = "decay" },
  { control = "knob:CUTOFF", kind = "new", does = "cutoff" },
  { control = "knob:PITCH", kind = "new", does = "pitch" },
  { control = "knob:SAMPLE_START", kind = "new", does = "start" },
  { control = "key:TRIG", kind = "new", does = "trig", view = ["grid"] },
  { control = "key:PLAY", kind = "new", does = "play" },
]
"""


def run(extra: str, root=None):
    data = tomllib.loads(BASE + extra)
    errors, warns, _ = K.check(data, root)
    return errors, warns


class Rules(unittest.TestCase):
    def test_clean_map_passes(self):
        self.assertEqual(run("")[0], [])

    def test_real_map_passes(self):
        data = K.load(HERE.parent / "knob-map.toml")
        errors, _, _ = K.check(data, None)
        self.assertEqual(errors, [])

    def test_two_mods_same_func_layer_fails_even_on_other_engines(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "func:DECAY", kind = "new", does = "attack" }]
[[mod]]
id = "b"
claims = [{ control = "func:DECAY", kind = "new", does = "fm amount", engines = ["FM"] }]
""")
        self.assertTrue(any("conflict" in x and "func:DECAY" in x for x in e), e)

    def test_same_key_disjoint_views_ok(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "key:RETRIG+TRIG", kind = "new", does = "x", view = ["grid"] }]
[[mod]]
id = "b"
claims = [{ control = "key:RETRIG+TRIG", kind = "new", does = "y", view = ["keyboard"] }]
""")
        self.assertEqual(e, [])

    def test_same_key_overlapping_fails(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "key:RETRIG+TRIG", kind = "new", does = "x", view = ["grid"] }]
[[mod]]
id = "b"
claims = [{ control = "key:RETRIG+TRIG", kind = "new", does = "y", transport = ["playing"] }]
""")
        self.assertTrue(any("conflict" in x for x in e), e)

    def test_extends_allows_shared_control(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "menu:TRACK SETUP/Strch/Play", kind = "new", does = "modes" }]
[[mod]]
id = "b"
claims = [{ control = "menu:TRACK SETUP/Strch/Play", kind = "refine", extends = "a", does = "adds AUTO" }]
""")
        self.assertEqual(e, [])

    def test_undeclared_change_to_stock_fails(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "key:TRIG", kind = "new", does = "sneaky", view = ["grid"] }]
""")
        self.assertTrue(any("stock already uses" in x for x in e), e)

    def test_declared_refine_of_stock_ok(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "key:TRIG", kind = "refine", does = "longer hold", view = ["grid"] }]
""")
        self.assertEqual(e, [])

    def test_remap_of_non_slot_knob_fails(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "knob:CUTOFF", kind = "remap", does = "something", engines = ["ACID"] }]
""")
        self.assertTrue(any("must keep its printed job" in x for x in e), e)

    def test_remap_on_sample_engine_fails(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "knob:SAMPLE_START", kind = "remap", does = "env" }]
""")
        self.assertTrue(any("not SMPL" in x for x in e), e)

    def test_remap_slot_on_acid_ok_and_two_engines_ok(self):
        e, _ = run("""
[[mod]]
id = "acid"
claims = [{ control = "knob:SAMPLE_START", kind = "remap", does = "env mod", engines = ["ACID"] }]
[[mod]]
id = "fm"
claims = [{ control = "knob:SAMPLE_START", kind = "remap", does = "ratio", engines = ["FM"] }]
""")
        self.assertEqual(e, [])

    def test_func_on_stock_used_layer_needs_declaring(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "func:PITCH", kind = "new", does = "x" }]
""")
        self.assertTrue(any("stock FUNC + PITCH" in x for x in e), e)

    def test_func_on_unknown_layer_warns(self):
        e, w = run("""
[[mod]]
id = "a"
claims = [{ control = "func:CUTOFF", kind = "new", does = "x" }]
""")
        self.assertEqual(e, [])
        self.assertTrue(any("FUNC + CUTOFF" in x for x in w), w)

    def test_unknown_names_fail(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = [
  { control = "knob:WOBBLE", kind = "new", does = "x" },
  { control = "key:SHIFT+TRIG", kind = "new", does = "x" },
  { control = "key:TRIG", kind = "refine", does = "x", view = ["nowhere"] },
  { control = "knob:DECAY", kind = "bend", does = "x" },
]
""")
        self.assertEqual(len(e), 4, e)

    def test_duplicate_mod_id_fails(self):
        e, _ = run("""
[[mod]]
id = "a"
claims = []
[[mod]]
id = "a"
claims = []
""")
        self.assertTrue(any("used twice" in x for x in e), e)

    def test_source_annotation_must_be_declared(self):
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            (root / "mods").mkdir()
            (root / "mods" / "x.c").write_text("/* @knobmap a func:CUTOFF */\n/* @knobmap a func:DECAY */\n")
            e, _ = run("""
[[mod]]
id = "a"
claims = [{ control = "func:CUTOFF", kind = "new", does = "x" }]
""", root)
        self.assertEqual(len(e), 1, e)
        self.assertIn("func:DECAY", e[0])

    def test_md_is_current(self):
        data = K.load(HERE.parent / "knob-map.toml")
        _, _, claims = K.check(data, None)
        md = (HERE.parent / "KNOB-MAP.md").read_text(encoding="utf-8")
        self.assertEqual(md, K.render_md(data, claims), "run: python knobmap/check_knobmap.py --write")


if __name__ == "__main__":
    unittest.main()
