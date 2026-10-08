#!/usr/bin/env python3
"""Unit tests for scripts/pakbuilder.py — pure functions + guards.
Run: python3 tests/pakbuilder_tests.py   (no unittest discovery needed;
C-attack lesson: py3.10 discover silently runs 0 tests without __init__.py
and self-shadowed packages with it)."""
import os
import subprocess
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "scripts"))
import pakbuilder as pb  # noqa: E402

GOLDEN_SDK = ('<?xml version="1.0" encoding="utf-8"?>\n'
              '<manifest xmlns:android="http://schemas.android.com/apk/res/android"'
              ' package="android">'
              '<uses-sdk android:minSdkVersion="28" android:targetSdkVersion="36"/>'
              '</manifest>')

class ManifestTemplates(unittest.TestCase):
    def test_four_variants_byte_exact(self):
        self.assertEqual(pb._synth_manifest_text("android"), GOLDEN_SDK)
        self.assertEqual(pb._synth_manifest_text("cdroid.foo"),
                         GOLDEN_SDK.replace('package="android"', 'package="cdroid.foo"'))
        self.assertEqual(pb._synth_manifest_text("cdroid.foo", trailing_nl=True),
                         GOLDEN_SDK.replace('package="android"', 'package="cdroid.foo"') + "\n")
        wx = pb._synth_manifest_text("cdroid.widgetex", versioned=True)
        self.assertIn('android:versionCode="1"', wx)
        self.assertIn("\n    ", wx)          # multi-line form
        self.assertTrue(wx.endswith("</manifest>\n"))

class ResStem(unittest.TestCase):
    def test_six_tuple(self):
        self.assertEqual(pb._res_stem("btn.9.png", pb._RES_EXTS), "btn")
        self.assertEqual(pb._res_stem("btn.9.webp", pb._RES_EXTS), "btn")
        self.assertEqual(pb._res_stem("v.xml", pb._RES_EXTS), "v")
    def test_four_tuple_must_not_strip_xml_or_9webp(self):
        # load-bearing: stripping these would divert files into the walk's
        # dead-weight skip and change pak bytes
        self.assertEqual(pb._res_stem("v.xml", pb._BIN_RES_EXTS), "v.xml")
        self.assertEqual(pb._res_stem("x.9.webp", pb._BIN_RES_EXTS), "x.9")
        self.assertEqual(pb._res_stem("btn.9.png", pb._BIN_RES_EXTS), "btn")

class NormLocale(unittest.TestCase):
    def test_spellings(self):
        self.assertEqual(pb.PakBuilder._norm_locale("zh_CN"), "zh-rcn")
        self.assertEqual(pb.PakBuilder._norm_locale("zh-CN"), "zh-rcn")
        self.assertEqual(pb.PakBuilder._norm_locale("zh-rCN"), "zh-rcn")
        self.assertEqual(pb.PakBuilder._norm_locale("en"), "en")
        self.assertEqual(pb.PakBuilder._norm_locale("b+es+419"), "b+es+419")
        self.assertEqual(pb.PakBuilder._norm_locale("zh-419"), "zh-419")

class Suggest(unittest.TestCase):
    def test_did_you_mean(self):
        self.assertIn("orientations", pb.PakBuilder._suggest("orientation",
                                                             ("densities", "locales", "orientations")))
        self.assertEqual(pb.PakBuilder._suggest("zzzz", ("densities",)), "")

class SkipLogTest(unittest.TestCase):
    def test_dedup_and_render_deterministic(self):
        log = pb.SkipLog()
        log.record("walk", "DROP", "a.ps1", "unknown extension")
        log.record("walk", "DROP", "a.ps1", "unknown extension")   # dup
        log.count("filter", 3, "dirs removed")
        log.count("filter", 3, "dirs removed")
        import io, contextlib
        buf1, buf2 = io.StringIO(), io.StringIO()
        log.render("hdr", stream=buf1)
        log.render("hdr", stream=buf2)
        self.assertEqual(buf1.getvalue(), buf2.getvalue())
        out = buf1.getvalue()
        self.assertEqual(out.count("[walk]"), 1)      # deduped
        self.assertIn("1 event(s), 1 aggregate(s)", out)
        self.assertIn("[filter] 3 x dirs removed", out)

class LegacyStrings(unittest.TestCase):
    def _tmp(self, content):
        f = tempfile.NamedTemporaryFile("w", suffix=".xml", delete=False)
        f.write(content); f.close()
        self.addCleanup(os.unlink, f.name)
        return f.name

    def test_three_variants(self):
        c1 = self._tmp('<?xml version="1.0"?>\n<resources lang="cn_ZH"><string name="a">x</string></resources>')
        self.assertTrue(pb._legacy_strings_convention("strings/strings-cn.xml", c1))
        c2 = self._tmp('<resources lang="zh_CN"></resources>')
        self.assertTrue(pb._legacy_strings_convention("values/strings-cn.xml", c2))
        c3 = self._tmp('<resources android="汉语"></resources>')
        self.assertTrue(pb._legacy_strings_convention("values/strings-Chinese.xml", c3))
    def test_negatives(self):
        ok = self._tmp('<resources><string name="a">x</string></resources>')
        self.assertIsNone(pb._legacy_strings_convention("values/strings.xml", ok))
        self.assertIsNone(pb._legacy_strings_convention("layout/main.xml", ok))

class NonAscii(unittest.TestCase):
    def test_detect(self):
        self.assertTrue(pb._is_nonascii("图标.png"))
        self.assertFalse(pb._is_nonascii("icon_2.png"))
        self.assertIn("android.jar", pb._BUILD_INPUT_EXEMPT)

class Aapt2ErrorHints(unittest.TestCase):
    class FakeProc(object):
        returncode = 1
        stdout = b""
        def __init__(self, err): self.stderr = err.encode()

    def test_res_auto_hint(self):
        e = pb.Aapt2Error("link", "why", self.FakeProc(
            "layout/main.xml:4: error: attribute destination (aka cdroid.app:auto:destination) not found."))
        self.assertIn("HINT:", str(e))
        self.assertIn("res-auto", str(e))
    def test_no_hint_on_unrelated_error(self):
        e = pb.Aapt2Error("compile", "why", self.FakeProc("some random failure"))
        self.assertNotIn("HINT:", str(e))

class Guards(unittest.TestCase):
    def test_text_mode_retired(self):
        with self.assertRaises(SystemExit):
            pb.PakBuilder("ns", "/tmp", "/tmp/x.pak", "/tmp/x.h")          # no aapt2
        with self.assertRaises(SystemExit):
            pb.PakBuilder("ns", "/tmp", "/tmp/x.pak", "/tmp/x.h",
                          aapt2_path="aapt2")                              # jar slot empty
    def test_bad_shared_res_mode(self):
        with self.assertRaises(SystemExit):
            pb.PakBuilder("ns", "/tmp", "/tmp/x.pak", "/tmp/x.h",
                          aapt2_path="aapt2", android_jar="framework.apk",
                          shared_res_mode="wat")
    def test_bad_bin_exts_entry(self):
        with self.assertRaises(SystemExit):
            pb.PakBuilder("ns", "/tmp", "/tmp/x.pak", "/tmp/x.h",
                          aapt2_path="aapt2", android_jar="framework.apk",
                          extra_bin_exts=["riv"])                          # missing dot

class FilterJson(unittest.TestCase):
    def _builder(self, path):
        return pb.PakBuilder("ns", "/tmp", "/tmp/x.pak", "/tmp/x.h",
                             aapt2_path="aapt2", android_jar="framework.apk",
                             sdk_filter=path)

    def _json(self, obj):
        import json
        f = tempfile.NamedTemporaryFile("w", suffix=".json", delete=False)
        json.dump(obj, f); f.close()
        self.addCleanup(os.unlink, f.name)
        return f.name

    def test_bin_exts_accepted_and_cached(self):
        b = self._builder(self._json({"bin_exts": [".riv"]}))
        self.assertEqual(b._filter_keep(), ([], [], []))
        self.assertEqual(b._json_bin_exts, (".riv",))
        self.assertEqual(b._bin_exts()[-1], ".riv")
        self.assertIn(".png", b._bin_exts())
    def test_bad_bin_exts_entry(self):
        with self.assertRaises(SystemExit):
            self._builder(self._json({"bin_exts": ["riv"]}))._filter_keep()
    def test_unknown_key_fail_loud(self):
        with self.assertRaises(SystemExit):
            self._builder(self._json({"orientation": ["land"]}))._filter_keep()
    def test_densities_single_value(self):
        with self.assertRaises(SystemExit):
            self._builder(self._json({"densities": ["mdpi", "hdpi"]}))._preferred_density()
    def test_orientations_none_alone(self):
        with self.assertRaises(SystemExit):
            self._builder(self._json({"orientations": ["none", "land"]}))._filter_keep()
    def test_malformed_locale(self):
        with self.assertRaises(SystemExit):
            self._builder(self._json({"locales": ["zh@#"]}))._filter_keep()
    def test_filter_parsed_once(self):
        b = self._builder(self._json({"locales": ["en"]}))
        r1 = b._filter_keep()
        self.assertIs(r1, b._filter_keep())          # cached: same object

class AtomicHelpers(unittest.TestCase):
    def test_atomic_replace_and_copy(self):
        d = tempfile.mkdtemp()
        src = os.path.join(d, "src"); open(src, "w").write("hello")
        pb._atomic_copy(src, os.path.join(d, "dst"))
        self.assertEqual(open(os.path.join(d, "dst")).read(), "hello")
        self.assertFalse(os.path.exists(os.path.join(d, "dst.tmp")))
        open(src, "w").write("world")
        pb._atomic_replace(src, os.path.join(d, "dst"))
        self.assertEqual(open(os.path.join(d, "dst")).read(), "world")

class WidgetexTrees(unittest.TestCase):
    def test_collector_shape(self):
        trees = pb._widgetex_res_trees()
        labels = [l for l, _ in trees]
        self.assertIn("tablayout", labels)
        self.assertIn("navigation", labels)
        for _, t in trees:
            self.assertTrue(os.path.isdir(t), t)

class Aapt2Version(unittest.TestCase):
    def test_probe_with_fake_aapt2(self):
        d = tempfile.mkdtemp()
        fake = os.path.join(d, "aapt2")
        with open(fake, "w") as f:
            f.write("#!/bin/sh\necho 'Android Asset Packaging Tool (aapt) 2.19-test'\n")
        os.chmod(fake, 0o755)
        self.assertIn("2.19-test", pb._aapt2_version(fake) or "")


class NinePatch(unittest.TestCase):
    def _make(self, stretch_x=((2, 5),), pad=(1, 1, 1, 1)):
        """Synthesize a 10x10 bordered .9.png: black guides on the border."""
        from PIL import Image
        im = Image.new("RGBA", (10, 10), (0, 0, 0, 0))
        px = im.load()
        for s, e in stretch_x:
            for x in range(s + 1, e + 1):
                px[x, 0] = (0, 0, 0, 255)
        # padding guides: left/right on the BOTTOM edge, top/bottom on the
        # RIGHT edge (AOSP geometry — NOT the stretch edges)
        # One continuous guide run per padding edge (the scanner reads the
        # FIRST run): inner span (1,7) -> pad_l=1, pad_r=8-7=1.
        l, t, r, b = pad
        if l and r:
            for x in range(2, 8): px[x, 9] = (0, 0, 0, 255)
        if t and b:
            for y in range(2, 8): px[9, y] = (0, 0, 0, 255)
        return im

    def test_scan_divs_and_padding(self):
        import ninepatch
        im = self._make()
        xd, yd, pl, pr, pt, pbs = ninepatch._scan_9patch(im)
        self.assertEqual(xd, [2, 5])          # content-relative stretch span
        self.assertEqual(yd, [])              # no left-edge guides
        self.assertEqual((pl, pr, pt, pbs), (1, 1, 1, 1))

    def test_compile_produces_cdnp_chunk(self):
        import io, ninepatch
        import zipfile  # noqa
        im = self._make()
        f = tempfile.NamedTemporaryFile(suffix=".9.png", delete=False)
        im.save(f, format="PNG"); f.close()
        self.addCleanup(os.unlink, f.name)
        data = ninepatch.compile_9patch(f.name)
        self.assertIsNotNone(data)
        self.assertIn(b"cdNp", data)          # chunk spliced before IEND
        self.assertTrue(data.endswith(b"IEND\xaeB\x60\x82"))
        from PIL import Image as I2
        w, h = I2.open(io.BytesIO(data)).size
        self.assertEqual((w, h), (8, 8))      # 1px guide border stripped

if __name__ == "__main__":
    unittest.main(verbosity=1)
