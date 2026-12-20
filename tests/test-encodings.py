from contextlib import chdir
from pathlib import Path
import runpy
from tempfile import TemporaryDirectory
import unittest


guard = runpy.run_path("tools/check-encodings.py")
check = guard["check"]


class EncodingTests(unittest.TestCase):
    def test_source(self):
        self.assertIsNone(check("file.c", "Håvard 23°".encode()))
        for bad in (b"\x93Windows\x94", b"\xef\xbb\xbftext", "text".encode("utf-16"),
                    b"x\x00", b"line\r\n", b"one\ntwo\r\n", b"\x07", b"\x1b", b"\x7f",
                    "\ufffd".encode(), "\u202e".encode(), "Håvard".encode() + b"\xe9"):
            with self.subTest(bad=bad):
                self.assertTrue(check("file.c", bad))

    def test_narrow_exceptions(self):
        self.assertIsNone(check("configure", b"\a"))
        self.assertTrue(check("configure", b"\x1b"))
        self.assertIsNone(check("intl/locale.alias", b"fran\xe7ais"))
        self.assertTrue(check("other/locale.alias", b"fran\xe7ais"))

    def test_suspicious_text_warns(self):
        warnings = []
        bad = "François".encode().decode("latin1").encode()
        self.assertIsNone(check("file.c", bad, warnings.append))
        self.assertEqual(len(warnings), 1)
        self.assertTrue(check("file.c", bad + b"\n\x07", warnings.append))

    def test_catalog(self):
        header = b'"Content-Type: text/plain; charset=ISO-8859-13\\n"\n'
        text = "KĻŪDA".encode("iso-8859-13")
        self.assertIsNone(check("po/lv.po", header + text))
        warnings = []
        self.assertIsNone(check("po/lv.po", header + "KĻŪDA".encode(), warnings.append))
        self.assertEqual(len(warnings), 1)
        self.assertTrue(check("po/new.po", header + text))
        self.assertTrue(check("po/lv.po", text))
        utf8 = header.replace(b"ISO-8859-13", b"UTF-8")
        self.assertIsNone(check("po/lv.po", utf8 + "KĻŪDA".encode()))
        self.assertTrue(check("po/lv.po", utf8 + text))

    def test_stale_catalog(self):
        with TemporaryDirectory() as tmp:
            po = Path(tmp) / "en.po"
            po.write_bytes(Path("po/en.po").read_bytes())
            gmo = po.with_suffix(".gmo")
            gmo.write_bytes(Path("po/en.gmo").read_bytes())
            guard["check_catalog"](po)
            gmo.write_bytes(Path("po/lv.gmo").read_bytes())
            with self.assertRaisesRegex(ValueError, "stale"):
                guard["check_catalog"](po)

    def test_extraction_charset(self):
        with TemporaryDirectory() as tmp, chdir(tmp):
            Path("po").mkdir()
            Path("po/POTFILES.in").write_text("menu.c\n")
            Path("menu.c").write_text(
                '_("Save as…"); _("From file…"); _("Manage…");', encoding="utf-8"
            )
            options = Path("po/Makevars")
            options.write_text("XGETTEXT_OPTIONS = --keyword=_ --from-code=UTF-8\n")
            guard["check_extraction"]()
            options.write_text("XGETTEXT_OPTIONS = --keyword=_ --from-code=ISO-8859-1\n")
            with self.assertRaisesRegex(ValueError, "did not preserve"):
                guard["check_extraction"]()


if __name__ == "__main__":
    unittest.main()
