"""Check tracked text in a clean checkout, including gettext source catalogs."""

import os
from pathlib import Path
import re
import shlex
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
HEADER = re.compile(br'^"Content-Type:[^"\n]*charset=([\w-]+)\\n"$', re.I | re.M)
# Page breaks, Autoconf bells and gettext's terminal styling.
CONTROLS = {
    **dict.fromkeys(("COPYING", "Input/mikmod/COPYING", "intl/l10nflist.c",
                     "intl/plural.c", "wmxmms/getopt.c", "wmxmms/getopt1.c",
                     "xmms/getopt.c", "xmms/getopt1.c"), "\f"),
    "configure": "\a",
    "libxmms/configure": "\a",
    "po/boldquot.sed": "\x1b",
}
FORBIDDEN = re.compile(r"[\x00-\x08\x0b-\x1f\x7f-\x9f\ufffd\ufeff\u202a-\u202e\u2066-\u2069]")
# UTF-8 bytes interpreted as Western single-byte text, including smart quotes.
GARBLED = re.compile(r"[\xc2-\xc5][\xa0-\xbf]|\xe2\u20ac|\xef\xbb\xbf")


def check(path, data, warn=None):
    charset = "iso-8859-1" if path == "intl/locale.alias" else "utf-8"
    if data.startswith((b"\xef\xbb\xbf", b"\xff\xfe", b"\xfe\xff")):
        return "unexpected byte order mark"
    if b"\r" in data:
        return "use LF line endings"
    if path.endswith(".po"):
        header = HEADER.search(data.split(b"\n\n", 1)[0])
        if not header:
            return "missing Content-Type charset"
        charset = header[1].decode("ascii").lower()
        if charset != "utf-8" and charset != LEGACY.get(path):
            return f"unexpected catalog charset {charset}"
    try:
        text = data.decode(charset)
    except UnicodeDecodeError as error:
        return f"invalid {charset} at byte {error.start}"
    if text.encode(charset) != data:
        return f"bytes do not round-trip through {charset}"

    for number, line in enumerate(text.split("\n"), 1):
        for match in FORBIDDEN.finditer(line):
            if match[0] != CONTROLS.get(path):
                return f"{number}: unexpected U+{ord(match[0]):04X}"
        if warn is None:
            continue
        if path == "docs/history/unpublished-fork-drafts.md":
            line = line.replace("The world\u00e2\u20ac\u2122s #1", "")
        # Baltic encodings map some UTF-8 continuation bytes to letters.
        baltic = charset == "iso-8859-13" and re.search(
            rb"[\xc2-\xc5][\x80-\xbf]", line.encode(charset)
        )
        if baltic or GARBLED.search(line):
            warn(f"{path}:{number}: possible misdecoded UTF-8")


def gettext_tool(*args, data=None):
    result = subprocess.run(args, input=data, capture_output=True)
    if result.returncode:
        raise ValueError(result.stderr.decode(errors="replace").strip() or f"{args[0]} failed")
    return result.stdout


def normalized_catalog(data):
    # gettext versions differ in binary layout and output charset.
    po = gettext_tool("msgunfmt", "--sort-output", "--no-wrap", data=data)
    return gettext_tool("msgconv", "-t", "UTF-8", "--no-wrap", data=po)


def check_catalog(path):
    compiled = gettext_tool("msgfmt", "--check", "-o", "-", path)
    gmo = path.with_suffix(".gmo")
    if normalized_catalog(compiled) != normalized_catalog(gmo.read_bytes()):
        raise ValueError(f"{gmo} is stale; run msgfmt --check -o {gmo} {path}")


def check_extraction():
    makevars = Path("po/Makevars").read_text(encoding="utf-8")
    options = re.search(r"^XGETTEXT_OPTIONS\s*=(.*)$", makevars, re.M)
    if not options:
        raise ValueError("missing XGETTEXT_OPTIONS")
    pot = gettext_tool("xgettext", *shlex.split(options[1]), "--files-from=po/POTFILES.in",
                       "--no-wrap", "-o", "-").decode("utf-8")
    for label in ("Save as…", "From file…", "Manage…"):
        if f'msgid "{label}"' not in pot.splitlines():
            raise ValueError(f"xgettext did not preserve {label!r}")


def warning(message):
    prefix = "::warning::" if os.getenv("GITHUB_ACTIONS") else "warning: "
    print(prefix + message, file=sys.stderr)


def main():
    failed = False
    files = subprocess.check_output(["git", "ls-files", "--eol", "-z"])
    for entry in os.fsdecode(files).split("\0")[:-1]:
        metadata, name = entry.split("\t", 1)
        path = Path(name)
        if path.suffix.lower() in BINARY or path.is_symlink():
            continue
        try:
            if metadata.startswith(("i/crlf", "i/mixed")):
                raise ValueError("committed line endings must be LF")
            error = check(name, path.read_bytes(), warning)
            if error:
                raise ValueError(error)
            if path.suffix == ".po":
                check_catalog(path)
        except (OSError, ValueError) as error:
            print(f"{name}: {error}", file=sys.stderr)
            failed = True
    try:
        check_extraction()
    except (OSError, ValueError) as error:
        print(f"po/Makevars: {error}", file=sys.stderr)
        failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
