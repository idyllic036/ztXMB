#!/usr/bin/python3 -I
"""The settings of single games in zrn-games: what the emulators get to see."""
import importlib.machinery, importlib.util, io, json, sys, tempfile, unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.dont_write_bytecode = True
l = importlib.machinery.SourceFileLoader("g", str(Path(__file__).resolve().parent.parent / "zrn-games"))
m = importlib.util.module_from_spec(importlib.util.spec_from_loader("g", l))
l.exec_module(m)


class Settings(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.tmp = Path(t.name)
        m.GAME_SETTINGS, m.CONFIG, m.CACHE = self.tmp / "s.json", self.tmp / "config", self.tmp / "cache"
        m.find = lambda gid: {"id": gid, "system": m.gid_system(gid), "real": Path("/x/a.iso"), "path": Path("/x/a.iso"), "region": "usa"}

    def call(self, f, *a):
        out = io.StringIO()
        with redirect_stdout(out):
            f(*a)
        return [json.loads(x) for x in out.getvalue().splitlines()]

    def test_set_and_show(self):
        g = "ps2-0123456789ab"
        self.call(m.set_setting, g, "resolution", "3")
        self.call(m.set_setting, g, "vsync", "true")
        shown = {r["key"]: r["value"] for r in self.call(m.show_settings, g)}
        self.assertEqual((shown["resolution"], shown["vsync"], shown["quality"]), ("1080p (3x)", "On", "Default"))
        self.assertEqual(m.emulator_changes(g), {("EmuCore/GS", "upscale_multiplier"): "3", ("EmuCore/GS", "VsyncEnable"): "true"})
        self.call(m.set_setting, g, "vsync")
        self.assertEqual(m.game_settings(g), {"resolution": "3"})
        for k, v in (("resolution", "99"), ("nothing", "1"), ("arguments", "x")):
            with self.assertRaises(m.Problem):
                self.call(m.set_setting, g, k, v)

    def test_private_settings(self):
        """In the copy for one start only; what is changed while playing goes back, ours does not"""
        g = "ps2-0123456789ab"
        real = m.CONFIG / "PCSX2/inis/PCSX2.ini"
        real.parent.mkdir(parents=True)
        real.write_text(m.pcsx2_ini())
        before = real.read_text()
        self.call(m.set_setting, g, "resolution", "6")
        self.call(m.set_setting, g, "wide", "true")
        p = m.PrivateSettings("ps2", None, m.emulator_changes(g))
        mine = p.base / "PCSX2/inis/PCSX2.ini"
        now = m.read_ini(mine.read_text())
        self.assertEqual((now["EmuCore/GS", "upscale_multiplier"], now["EmuCore", "EnableWideScreenPatches"],
                          now["EmuCore/GS", "Renderer"]), (["6"], ["true"], ["14"]))
        mine.write_text(m.edit_ini(mine.read_text(), {("UI", "Theme"): ["x"]}))
        p.finish()
        after = m.read_ini(real.read_text())
        self.assertEqual(after.pop(("UI", "Theme")), ["x"])
        self.assertEqual(after, m.read_ini(before))

    def test_rpcs3(self):
        g = "ps3-0123456789ab"
        self.assertEqual(m.rpcs3_changes(g), [])
        f = m.CONFIG / "rpcs3/config.yml"
        f.parent.mkdir(parents=True)
        f.write_text("Core:\n  VSync: keep\nVideo:\n  Resolution Scale: 100\n  Vulkan:\n    VSync: inner\nAudio:\n  Volume: 5\n")
        for k, v in (("resolution", "200"), ("vsync", "Adaptive"), ("aspect", "4:3"), ("limit", "Off")):
            self.call(m.set_setting, g, k, v)
        option, path = m.rpcs3_changes(g)
        self.assertEqual(option, "--config")
        t = Path(path).read_text()
        self.assertIn("Core:\n  VSync: keep\nVideo:\n", t)
        self.assertIn("  Resolution Scale: 200\n  Vulkan:\n    VSync: inner\nAudio:\n  Volume: 5\n", t)
        for x in ("\n  VSync: Adaptive\n", '\n  Aspect ratio: "4:3"\n', "\n  Frame limit: Off\n"):
            self.assertIn(x, t)
        self.assertIn("Resolution Scale: 100", f.read_text())

    def test_windows(self):
        g = "win-0123456789ab"
        self.assertEqual(m.windows_changes(g), ({}, []))
        self.call(m.set_setting, g, "arguments", '-windowed "a b"')
        for k, v in (("vsync", "false"), ("limit", "60"), ("aniso", "16"), ("fps", "true")):
            self.call(m.set_setting, g, k, v)
        env, args = m.windows_changes(g)
        self.assertEqual(args, ["-windowed", "a b"])
        self.assertEqual(env, {"DXVK_CONFIG": "dxgi.syncInterval=0;d3d9.presentInterval=0;d3d11.samplerAnisotropy=16;d3d9.samplerAnisotropy=16",
                               "VKD3D_SWAPCHAIN_PRESENT_MODE": "IMMEDIATE", "DXVK_FRAME_RATE": "60", "VKD3D_FRAME_RATE": "60", "DXVK_HUD": "fps"})
        with self.assertRaises(m.Problem):
            self.call(m.set_setting, g, "arguments", '"open')


if __name__ == "__main__":
    unittest.main()
