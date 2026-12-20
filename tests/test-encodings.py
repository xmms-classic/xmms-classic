import runpy
from pathlib import Path
import shlex
import unittest


check = runpy.run_path("tools/check-encodings.py")["check"]


class EncodingTests(unittest.TestCase):
    def test_gettext_source_charset(self):
        options = next(line for line in Path("po/Makevars").read_text().splitlines()
                       if line.startswith("XGETTEXT_OPTIONS"))
        self.assertIn("--from-code=UTF-8", shlex.split(options))

    def test_source(self):
        self.assertIsNone(check("file.c", "Håvard 23°".encode()))
        for bad in (b"\xff", b"\xef\xbb\xbftext", b"\xff\xfex\x00", b"x\x00",
                    "\ufffd".encode(), "François".encode().decode("latin1").encode()):
            with self.subTest(bad=bad):
                self.assertTrue(check("file.c", bad))

    def test_catalog(self):
        header = b'"Content-Type: text/plain; charset=ISO-8859-13\\n"\n'
        text = "KĻŪDA".encode("iso-8859-13")
        self.assertIsNone(check("po/lv.po", header + text))
        self.assertTrue(check("po/lv.po", header + "KĻŪDA".encode()))
        self.assertTrue(check("po/new.po", header + text))
        self.assertTrue(check("po/lv.po", text))
        utf8 = header.replace(b"ISO-8859-13", b"UTF-8")
        self.assertIsNone(check("po/lv.po", utf8 + "KĻŪDA".encode()))
        self.assertTrue(check("po/lv.po", utf8 + text))


if __name__ == "__main__":
    unittest.main()
