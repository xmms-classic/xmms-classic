#!/usr/bin/env python3
"""Contract tests for tools/check-architecture.py.

Fixtures exercise both accepted patterns and each deterministic failure class:
self-IPC, blocked GUI primitives, wrong-context callbacks and unbounded queues.
"""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

SCRIPT = Path(__file__).resolve()
ROOT = SCRIPT.parent.parent
CHECKER = ROOT / "tools" / "check-architecture.py"


def run_checker(root, exceptions_text=""):
    with TemporaryDirectory() as tmp:
        exceptions = Path(tmp) / "exceptions.tsv"
        exceptions.write_text(exceptions_text, encoding="utf-8")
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
        )


def fixture(files):
    tmp = TemporaryDirectory()
    root = Path(tmp.name)
    for rel, text in files.items():
        path = root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    return tmp, root


class ArchitectureGuardTests(unittest.TestCase):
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
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_self_ipc(self):
        files = {
            "xmms/demo.c": (
                "void demo_play(void)\n"
                "{\n"
                "\txmms_remote_play(0);\n"
                "}\n"
            )
        }
        self.assert_fails(files, ["self-ipc", "xmms_remote_play"])
        self.assert_passes(
            {
                "xmms/demo.c": (
                    "void demo_play(void)\n"
                    "{\n"
                    "#if 0\n"
                    "\txmms_remote_play(0);\n"
                    "#endif\n"
                    "\t/* xmms_remote_stop(0); */\n"
                    "}\n"
                )
            }
        )
        exceptions = (
            "self-ipc\txmms/demo.c\txmms_remote_*\tdemo_play\tfixture reason\n"
        )
        self.assert_passes(files, exceptions)
        self.assert_passes(
            {
                "prefs/client.c": (
                    "void client_play(void)\n"
                    "{\n"
                    "\txmms_remote_play(0);\n"
                    "}\n"
                )
            }
        )
        self.assert_fails(
            {"xmms/demo.c": "void demo(void) {}\n"},
            ["stale exception"],
            exceptions,
        )

    def test_gui_blocking(self):
        files = {
            "xmms/ui.c": (
                "static void refresh(void)\n"
                "{\n"
                "\tg_usleep(1000);\n"
                "}\n"
            )
        }
        self.assert_fails(files, ["gui-blocking", "g_usleep"])
        exceptions = (
            "gui-blocking\txmms/ui.c\tg_usleep\trefresh\tfixture reason\n"
        )
        self.assert_passes(files, exceptions)
        self.assert_passes(
            {
                "xmms/ui.c": (
                    "void schedule(void)\n"
                    "{\n"
                    "\tg_idle_add(callback, NULL);\n"
                    "}\n"
                    "void reap(pid_t pid)\n"
                    "{\n"
                    "\twaitpid(pid, NULL, WNOHANG);\n"
                    "}\n"
                )
            }
        )
        self.assert_fails(
            {
                "xmms/ui.c": (
                    "void reap(pid_t pid)\n"
                    "{\n"
                    "\twaitpid(pid, NULL, 0);\n"
                    "}\n"
                )
            },
            ["gui-blocking", "waitpid"],
        )
        self.assert_fails(
            {
                "xmms/ui.c": (
                    "void spin(void)\n"
                    "{\n"
                    "\twhile (g_main_context_iteration(NULL, TRUE)) {}\n"
                    "}\n"
                )
            },
            ["gui-blocking", "g_main_context_iteration"],
        )

    def test_callback_context(self):
        self.assert_fails(
            {
                "xmms/dispatch.c": (
                    "typedef struct { GMainContext *owner; } Dispatcher;\n"
                    "void arm(Dispatcher *dispatch)\n"
                    "{\n"
                    "\tg_idle_add(callback, dispatch);\n"
                    "}\n"
                )
            },
            ["callback-context", "g_idle_add"],
        )
        self.assert_fails(
            {
                "xmms/dispatch.c": (
                    "void arm(GSource *source)\n"
                    "{\n"
                    "\tg_source_attach(source, NULL);\n"
                    "}\n"
                )
            },
            ["callback-context", "default context"],
        )
        self.assert_fails(
            {
                "xmms/dispatch.c": (
                    "void arm(void)\n"
                    "{\n"
                    "\tg_main_context_invoke(NULL, callback, NULL);\n"
                    "}\n"
                )
            },
            ["callback-context", "default context"],
        )
        self.assert_passes(
            {
                "xmms/dispatch.c": (
                    "void arm(GSource *source, GMainContext *owner)\n"
                    "{\n"
                    "\tg_source_attach(source, owner);\n"
                    "}\n"
                )
            }
        )

    def test_queue_capacity(self):
        positive = {
            "libxmms/work.h": (
                "#define XMMS_WORK_MAX_ACTIVE 2\n"
                "#define XMMS_WORK_MAX_QUEUED 8\n"
            ),
            "libxmms/work.c": (
                "void submit(void)\n"
                "{\n"
                "\tif (pool_queue.length >= XMMS_WORK_MAX_QUEUED)\n"
                "\t\treturn;\n"
                "\tensure_workers();\n"
                "}\n"
                "void ensure_workers(void)\n"
                "{\n"
                "\twhile (pool_thread_count < XMMS_WORK_MAX_ACTIVE)\n"
                "\t\tspawn();\n"
                "}\n"
            ),
        }
        self.assert_passes(positive)
        negative = dict(positive)
        negative["libxmms/work.c"] = (
            "void submit(void)\n"
            "{\n"
            "\tensure_workers();\n"
            "\tpool_queue_push();\n"
            "}\n"
            "void ensure_workers(void)\n"
            "{\n"
            "\twhile (pool_thread_count < XMMS_WORK_MAX_ACTIVE)\n"
            "\t\tspawn();\n"
            "}\n"
        )
        self.assert_fails(negative, ["queue-capacity", "work-pool"])
        commented = dict(positive)
        commented["libxmms/work.h"] = (
            "#define XMMS_WORK_MAX_QUEUED 8\n"
            "/* #define XMMS_WORK_MAX_ACTIVE 2 */\n"
        )
        self.assert_fails(commented, ["queue-capacity", "work-pool"])
        commented = dict(positive)
        commented["libxmms/work.c"] = (
            "void submit(void)\n"
            "{\n"
            "\t/* if (pool_queue.length >= XMMS_WORK_MAX_QUEUED)\n"
            "\t\treturn; */\n"
            "\tensure_workers();\n"
            "\tpool_queue_push();\n"
            "}\n"
            "void ensure_workers(void)\n"
            "{\n"
            "\twhile (pool_thread_count < XMMS_WORK_MAX_ACTIVE)\n"
            "\t\tspawn();\n"
            "}\n"
        )
        self.assert_fails(commented, ["queue-capacity", "work-pool"])
        disabled = dict(positive)
        disabled["libxmms/work.h"] = (
            "#if 0\n"
            "#define XMMS_WORK_MAX_QUEUED 8\n"
            "#define XMMS_WORK_MAX_ACTIVE 2\n"
            "#endif\n"
        )
        self.assert_fails(disabled, ["queue-capacity", "work-pool"])
        disabled = dict(positive)
        disabled["libxmms/work.c"] = (
            "void submit(void)\n"
            "{\n"
            "#if 0\n"
            "\tif (pool_queue.length >= XMMS_WORK_MAX_QUEUED)\n"
            "\t\treturn;\n"
            "#endif\n"
            "\tensure_workers();\n"
            "\tpool_queue_push();\n"
            "}\n"
            "void ensure_workers(void)\n"
            "{\n"
            "\twhile (pool_thread_count < XMMS_WORK_MAX_ACTIVE)\n"
            "\t\tspawn();\n"
            "}\n"
        )
        self.assert_fails(disabled, ["queue-capacity", "work-pool"])
        reenabled = dict(positive)
        reenabled["libxmms/work.c"] = (
            "void submit(void)\n"
            "{\n"
            "#if 0\n"
            "\tif (pool_queue.length >= XMMS_WORK_MAX_QUEUED)\n"
            "\t\treturn;\n"
            "#else\n"
            "\tif (pool_queue.length >= XMMS_WORK_MAX_QUEUED)\n"
            "\t\treturn;\n"
            "#endif\n"
            "\tensure_workers();\n"
            "}\n"
            "void ensure_workers(void)\n"
            "{\n"
            "\twhile (pool_thread_count < XMMS_WORK_MAX_ACTIVE)\n"
            "\t\tspawn();\n"
            "}\n"
        )
        self.assert_passes(reenabled)
        self.assert_fails(
            {
                "xmms/control_outbox.h": (
                    "#define XMMS_CTRL_MAX_PENDING_BYTES (256u * 1024u)\n"
                    "#define XMMS_CTRL_MAX_PENDING_TOTAL (1024u * 1024u)\n"
                ),
                "xmms/control_outbox.c": (
                    "void queue(void)\n"
                    "{\n"
                    "\tif (queued + frame_len > outbox->max_pending)\n"
                    "\t\treturn;\n"
                    "}\n"
                ),
            },
            ["queue-capacity", "max_total"],
        )


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        ROOT = Path(sys.argv.pop(1)).resolve()
        CHECKER = ROOT / "tools" / "check-architecture.py"
    unittest.main()
