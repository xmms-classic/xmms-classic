#!/usr/bin/env python3
"""Contract tests for tools/check-plugin-config-writes.py.

Fixtures cover unsafe whole-profile rewrites, explicit shared-profile paths,
protected sparse updates, private plugin files, standalone plugins, optional
plugin families and narrow reviewed exceptions.
"""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

SCRIPT = Path(__file__).resolve()
ROOT = SCRIPT.parent.parent
CHECKER = ROOT / "tools" / "check-plugin-config-writes.py"


def fixture(files):
    tmp = TemporaryDirectory()
    root = Path(tmp.name)
    for rel, text in files.items():
        path = root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    return tmp, root


def run_checker(root, exceptions_text="", timeout=15, memory_limit_mb=None):
    exceptions = root / "exceptions.tsv"
    exceptions.write_text(exceptions_text, encoding="utf-8")
    preexec = None
    if memory_limit_mb is not None:
        import resource

        def limit():
            limit_bytes = memory_limit_mb * 1024 * 1024
            resource.setrlimit(resource.RLIMIT_AS, (limit_bytes, limit_bytes))

        preexec = limit
    return subprocess.run(
        [
            sys.executable,
            str(CHECKER),
            "--root",
            str(root),
            "--exceptions",
            str(exceptions),
            "--quiet",
        ],
        capture_output=True,
        text=True,
        timeout=timeout,
        preexec_fn=preexec,
    )


class PluginConfigWriterGuardTests(unittest.TestCase):
    def assert_fails(self, files, expected, exceptions_text=""):
        tmp, root = fixture(files)
        try:
            result = run_checker(root, exceptions_text)
        finally:
            tmp.cleanup()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        for text in expected:
            self.assertIn(text, result.stdout)

    def assert_passes(self, files, exceptions_text=""):
        tmp, root = fixture(files)
        try:
            result = run_checker(root, exceptions_text)
        finally:
            tmp.cleanup()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_repository_passes_with_reviewed_exceptions(self):
        result = subprocess.run(
            [sys.executable, str(CHECKER), "--quiet"],
            cwd=ROOT,
            capture_output=True,
            text=True,
            timeout=30,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unsafe_whole_profile_rewrite_fails(self):
        files = {
            "General/rewrite.c": (
                "static void save(ConfigFile *cfg)\n"
                "{\n"
                "\txmms_cfg_write_default_file(cfg);\n"
                "}\n"
            )
        }
        self.assert_fails(
            files,
            ["default-file-write", "xmms_cfg_write_default_file"],
        )

    def test_protected_sparse_update_passes(self):
        files = {
            "General/protected.c": (
                "static void save(void)\n"
                "{\n"
                "\tXmmsCfgChange changes[] = {\n"
                "\t\t{ \"plugin\", \"alpha\", \"one\" },\n"
                "\t\t{ \"plugin\", \"removed\", NULL },\n"
                "\t};\n"
                "\txmms_cfg_apply_default_changes(changes, 2);\n"
                "}\n"
            )
        }
        self.assert_passes(files)

    def test_explicit_shared_profile_writes_fail(self):
        self.assert_fails(
            {
                "General/direct.c": (
                    "static void save(ConfigFile *cfg)\n"
                    "{\n"
                    "\txmms_cfg_write_file(cfg, "
                    "xmms_cfg_get_default_filename());\n"
                    "}\n"
                )
            },
            ["shared-profile-write", "xmms_cfg_write_file"],
        )
        self.assert_fails(
            {
                "General/alias.c": (
                    "static void save(ConfigFile *cfg)\n"
                    "{\n"
                    "\tgchar *path = xmms_user_path(\"config\");\n"
                    "\txmms_cfg_write_file(cfg, path);\n"
                    "\tpath = xmms_cfg_get_default_filename();\n"
                    "\txmms_cfg_write_file(cfg, path);\n"
                    "}\n"
                )
            },
            ["shared-profile-write", "alias.c"],
        )
        self.assert_fails(
            {
                "General/contents.c": (
                    "static void save(void)\n"
                    "{\n"
                    "\tg_file_set_contents(xmms_user_path(\"config\"), "
                    "\"[]\\n\", 3, NULL);\n"
                    "}\n"
                )
            },
            ["shared-profile-write", "g_file_set_contents"],
        )
        self.assert_fails(
            {
                "Input/sample/config.c": (
                    "static void save(void)\n"
                    "{\n"
                    "\tgchar *path = xmms_user_path(\"config\");\n"
                    "\tFILE *file = fopen(path, \"w\");\n"
                    "\tfclose(file);\n"
                    "}\n"
                )
            },
            ["shared-profile-write", "fopen"],
        )
        self.assert_fails(
            {
                "General/literal-alias.c": (
                    "static void save(ConfigFile *cfg)\n"
                    "{\n"
                    "\tgchar *p = \"/tmp/.xmms/config\";\n"
                    "\txmms_cfg_write_file(cfg, p);\n"
                    "}\n"
                )
            },
            ["shared-profile-write", "literal-alias.c"],
        )
        self.assert_passes(
            {
                "General/private-literal-alias.c": (
                    "static void save(ConfigFile *cfg)\n"
                    "{\n"
                    "\tgchar *p = \"/tmp/private-plugin.dat\";\n"
                    "\txmms_cfg_write_file(cfg, p);\n"
                    "}\n"
                )
            }
        )

    def test_comments_disabled_code_and_reads_pass(self):
        files = {
            "General/commented.c": (
                "static void save(ConfigFile *cfg)\n"
                "{\n"
                "\t/* xmms_cfg_write_default_file(cfg); */\n"
                "\t// xmms_cfg_write_file(cfg, "
                "xmms_cfg_get_default_filename());\n"
                "#if 0\n"
                "\txmms_cfg_write_default_file(cfg);\n"
                "#endif\n"
                "\tconst gchar *note = \"xmms_cfg_write_default_file\";\n"
                "\t(void) note;\n"
                "}\n"
            ),
            "General/read.c": (
                "static ConfigFile *load(void)\n"
                "{\n"
                "\tgchar *path = xmms_user_path(\"config\");\n"
                "\tConfigFile *cfg = xmms_cfg_open_file(path);\n"
                "\tFILE *file = fopen(path, \"r\");\n"
                "\tif (file)\n"
                "\t\tfclose(file);\n"
                "\treturn cfg;\n"
                "}\n"
            ),
        }
        self.assert_passes(files)

    def test_private_exports_and_standalone_plugins_are_distinguished(self):
        self.assert_passes(
            {
                "Input/cdaudio/cdinfo.c": (
                    "static void save(ConfigFile *cfg)\n"
                    "{\n"
                    "\tgchar *filename = xmms_user_path(\"cdinfo\");\n"
                    "\txmms_cfg_write_file(cfg, filename);\n"
                    "\txmms_cfg_write_file(cfg, "
                    "xmms_user_path(\"cdinfo-export\"));\n"
                    "}\n"
                ),
                "General/coverviewerxp/export.c": (
                    "static void export_cover(const gchar *data)\n"
                    "{\n"
                    "\tgchar *dir = xmms_user_path(\"Covers\");\n"
                    "\tgchar *path = g_build_filename(dir, "
                    "\"export.jpg\", NULL);\n"
                    "\tg_file_set_contents(path, data, -1, NULL);\n"
                    "}\n"
                ),
                "examples/standalone-plugin/plugin.c": (
                    "void save(ConfigFile *cfg)\n"
                    "{\n"
                    "\txmms_cfg_write_default_file(cfg);\n"
                    "}\n"
                ),
                "tests/standalone-plugin.c": (
                    "void save(ConfigFile *cfg)\n"
                    "{\n"
                    "\txmms_cfg_write_default_file(cfg);\n"
                    "}\n"
                ),
            }
        )
        helper = {
            "General/helper.c": (
                "static void export(ConfigFile *cfg, gchar *target)\n"
                "{\n"
                "\txmms_cfg_write_file(cfg, target);\n"
                "}\n"
            )
        }
        self.assert_fails(helper, ["unreviewed-config-write", "export"])
        exceptions = (
            "unreviewed-config-write\tGeneral/helper.c\t"
            "xmms_cfg_write_file\texport\tprivate export helper fixture\n"
        )
        self.assert_passes(helper, exceptions)
        self.assert_fails(
            {"General/read.c": "void read(void) {}\n"},
            ["stale exception"],
            exceptions,
        )

    def test_optional_plugin_families_are_scanned(self):
        files = {
            path: (
                "static void save(ConfigFile *cfg)\n"
                "{\n"
                "\txmms_cfg_write_default_file(cfg);\n"
                "}\n"
            )
            for path in (
                "Output/alsa/configure.c",
                "Visualization/opengl_spectrum/configure.c",
                "Input/ffaudio/config.c",
                "Input/mikmod/config.c",
                "Effect/echo_plugin/gui.c",
                "General/ir/ir_config.c",
                "vis/plugins/example/config.c",
            )
        }
        self.assert_fails(
            files,
            [
                "Output/alsa/configure.c",
                "Visualization/opengl_spectrum/configure.c",
                "Input/ffaudio/config.c",
                "Input/mikmod/config.c",
                "Effect/echo_plugin/gui.c",
                "General/ir/ir_config.c",
                "vis/plugins/example/config.c",
            ],
        )

    def test_recursive_aliases_are_bounded(self):
        files = {
            "General/loop.c": (
                "static void save(ConfigFile *cfg, gchar *target)\n"
                "{\n"
                "\tgint i = 0;\n"
                "\tgchar *a = (gchar *) &i;\n"
                "\tgchar *b = a;\n"
                "\ti = i + 1;\n"
                "\ta = b;\n"
                "\tb = a;\n"
                "\txmms_cfg_write_file(cfg, i ? a : b);\n"
                "\txmms_cfg_write_file(cfg, target);\n"
                "}\n"
            )
        }
        self.assert_fails(
            files, ["unreviewed-config-write", "General/loop.c"]
        )

    def test_alias_expansion_is_memory_bounded(self):
        long_path = "/tmp/.xmms/config/" + "x" * 3900
        assignments = "".join(
            f'\tgchar *a = "{long_path}";\n' for _ in range(8)
        )
        expression = "+".join(["a"] * 2048)
        files = {
            "General/bomb.c": (
                "static void save(ConfigFile *cfg)\n"
                "{\n"
                + assignments
                + f"\txmms_cfg_write_file(cfg, {expression});\n"
                + "}\n"
            )
        }
        tmp, root = fixture(files)
        try:
            result = run_checker(root, timeout=5, memory_limit_mb=64)
        finally:
            tmp.cleanup()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("shared-profile-write", result.stdout)


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        ROOT = Path(sys.argv.pop(1)).resolve()
        CHECKER = ROOT / "tools" / "check-plugin-config-writes.py"
    unittest.main()
