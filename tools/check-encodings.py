"""Check tracked text in a clean checkout, including gettext source catalogs."""

import os
from pathlib import Path
import re
import subprocess
import sys


BINARY = {".blend", ".gif", ".glb", ".gmo", ".jpeg", ".jpg", ".mo",
          ".png", ".woff2", ".wsz", ".zip"}

# Only existing catalogs may retain these encodings. UTF-8 is always allowed.
LEGACY = {
    f"po/{lang}.po": charset
    for charset, languages in {
        "iso-8859-1": "fr ga gl nl nn no pt_BR",
        "iso-8859-2": "hr hu pl ro",
        "iso-8859-3": "eo",
        "iso-8859-5": "mk",
        "iso-8859-7": "el",
        "iso-8859-13": "lt lv",
        "euc-jp": "ja",
        "koi8-r": "ru",
        "koi8-u": "uk",
    }.items()
    for lang in languages.split()
}
HEADER = re.compile(br'^"Content-Type:[^"\n]*charset=([\w-]+)', re.I | re.M)
# UTF-8 bytes interpreted as Western single-byte text, including smart quotes.
GARBLED = re.compile(r"[\xc2-\xc5][\xa0-\xbf]|\xe2\u20ac|\xef\xbb\xbf")


def check(path, data):
    charset = "iso-8859-1" if path == "intl/locale.alias" else "utf-8"
    if data.startswith((b"\xef\xbb\xbf", b"\xff\xfe", b"\xfe\xff")):
        return "unexpected byte order mark"
    if path.endswith(".po"):
        header = HEADER.search(data)
        if not header:
            return "missing Content-Type charset"
        charset = header[1].decode("ascii").lower()
        if charset != "utf-8" and charset != LEGACY.get(path):
            return f"unexpected catalog charset {charset}"
    try:
        text = data.decode(charset)
    except UnicodeDecodeError as error:
        return f"invalid {charset} at byte {error.start}"

    for number, line in enumerate(text.split("\n"), 1):
        if re.search(r"[\x00\x80-\x9f\ufffd\ufeff]", line):
            return f"{number}: unexpected control character, replacement character or BOM"
        if path == "docs/history/unpublished-fork-drafts.md":
            line = line.replace("The world\u00e2\u20ac\u2122s #1", "")
        if GARBLED.search(line):
            return f"{number}: possible misdecoded UTF-8"
        # Baltic encodings map some UTF-8 continuation bytes to letters.
        if charset == "iso-8859-13" and re.search(
            rb"[\xc2-\xc5][\x80-\xbf]", line.encode(charset)
        ):
            return f"{number}: possible misdecoded UTF-8"


def main():
    failed = False
    files = subprocess.check_output(["git", "ls-files", "-z"])
    for name in os.fsdecode(files).split("\0"):
        path = Path(name)
        if not name or path.suffix.lower() in BINARY or path.is_symlink():
            continue
        error = check(name, path.read_bytes())
        if error:
            print(f"{name}: {error}", file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
