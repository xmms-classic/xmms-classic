#!/usr/bin/env python3
"""Contract tests for tools/measure-playback.py.

The player-level measurement tool is opt-in and never runs as a CI timing
gate. These tests cover its workload definitions, /proc parsing, trace stage
counting, summary statistics, redaction and CLI contract without starting a
player or display.
"""
import argparse
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOL = ROOT / "tools" / "measure-playback.py"


def load_tool():
    spec = importlib.util.spec_from_file_location("measure_playback", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class MeasurePlaybackContractTest(unittest.TestCase):
    def setUp(self):
        self.tool = load_tool()

    def test_workloads_cover_required_axes(self):
        workloads = self.tool.WORKLOADS
        for name in ("short-title", "long-title", "vis-analyzer", "eq-flat"):
            self.assertIn(name, workloads)
        self.assertEqual({w["title"] for w in workloads.values()},
                         {"short", "long"})
        self.assertEqual({w["visualizer"] for w in workloads.values()},
                         {"off", "analyzer"})
        self.assertEqual({w["equalizer"] for w in workloads.values()},
                         {"off", "flat"})
        for definition in workloads.values():
            self.assertIn(definition["fixture"], self.tool.FIXTURES)

    def test_thread_snapshot_and_deltas(self):
        with tempfile.TemporaryDirectory() as tmp:
            proc = Path(tmp) / "proc"
            task = proc / "42" / "task"
            for tid, name, utime, stime, vol, nonvol in (
                (42, "xmms-classic", 100, 20, 5, 1),
                (43, "ffaudio", 10, 5, 2, 0),
            ):
                entry = task / str(tid)
                entry.mkdir(parents=True)
                (entry / "stat").write_text(
                    "%d (%s) S 1 1 1 0 -1 4194304 0 0 0 0 %d %d 0 0 "
                    "20 0 2 0 1 0 0 0\n" % (tid, name, utime, stime)
                )
                (entry / "status").write_text(
                    "Name:\t%s\nState:\tS (sleeping)\n"
                    "voluntary_ctxt_switches:\t%d\n"
                    "nonvoluntary_ctxt_switches:\t%d\n" % (name, vol, nonvol)
                )
            before = self.tool.read_thread_snapshot(42, proc)
            self.assertEqual(before[43]["name"], "ffaudio")
            for tid, utime, stime, vol, nonvol in (
                (42, 130, 30, 9, 2),
                (43, 18, 7, 5, 1),
            ):
                entry = task / str(tid)
                old_head = (entry / "stat").read_text().split(") ", 1)[0]
                fields = (entry / "stat").read_text().split(") ", 1)[1].split()
                fields[11] = str(utime)
                fields[12] = str(stime)
                (entry / "stat").write_text(
                    "%s) %s\n" % (old_head, " ".join(fields)))
                status = (entry / "status").read_text().splitlines()
                status = [
                    ("voluntary_ctxt_switches:\t%d" % vol)
                    if line.startswith("voluntary_ctxt_switches:") else
                    ("nonvoluntary_ctxt_switches:\t%d" % nonvol)
                    if line.startswith("nonvoluntary_ctxt_switches:") else line
                    for line in status
                ]
                (entry / "status").write_text("\n".join(status) + "\n")
            after = self.tool.read_thread_snapshot(42, proc)
            deltas = self.tool.thread_deltas(before, after, 100)
            by_tid = {entry["tid"]: entry for entry in deltas["threads"]}
            self.assertAlmostEqual(by_tid[42]["user_seconds"], 0.30)
            self.assertAlmostEqual(by_tid[42]["system_seconds"], 0.10)
            self.assertEqual(by_tid[42]["voluntary_ctxt_switches"], 4)
            self.assertEqual(by_tid[43]["nonvoluntary_ctxt_switches"], 1)
            self.assertAlmostEqual(deltas["totals"]["cpu_seconds"], 0.50)

    def test_thread_deltas_account_for_spawned_and_exited_threads(self):
        before = {
            1: {"name": "main", "utime": 10, "stime": 5,
                "voluntary_ctxt_switches": 2,
                "nonvoluntary_ctxt_switches": 0},
            2: {"name": "worker", "utime": 1, "stime": 1,
                "voluntary_ctxt_switches": 1,
                "nonvoluntary_ctxt_switches": 0},
        }
        after = {
            1: {"name": "main", "utime": 20, "stime": 10,
                "voluntary_ctxt_switches": 5,
                "nonvoluntary_ctxt_switches": 1},
            2: {"name": "worker", "utime": 2, "stime": 2,
                "voluntary_ctxt_switches": 2,
                "nonvoluntary_ctxt_switches": 0},
            3: {"name": "new", "utime": 5, "stime": 1,
                "voluntary_ctxt_switches": 3,
                "nonvoluntary_ctxt_switches": 0},
        }
        result = self.tool.thread_deltas(before, after, 100)
        by_tid = {entry["tid"]: entry for entry in result["threads"]}
        self.assertAlmostEqual(by_tid[3]["cpu_seconds"], 0.06)
        self.assertEqual(by_tid[3]["present_at_start"], False)
        self.assertEqual(by_tid[1]["present_at_start"], True)

    def test_thread_deltas_identity_and_main_thread_separation(self):
        before = {
            100: {"name": "xmms-classic", "utime": 10, "stime": 0,
                  "runtime_ns": 0, "voluntary_ctxt_switches": 1,
                  "nonvoluntary_ctxt_switches": 0},
            101: {"name": "xmms-classic", "utime": 1, "stime": 0,
                  "runtime_ns": 0, "voluntary_ctxt_switches": 2,
                  "nonvoluntary_ctxt_switches": 0},
        }
        after = {
            100: {"name": "xmms-classic", "utime": 20, "stime": 0,
                  "runtime_ns": 100000000, "voluntary_ctxt_switches": 5,
                  "nonvoluntary_ctxt_switches": 0},
            101: {"name": "xmms-classic", "utime": 5, "stime": 0,
                  "runtime_ns": 40000000, "voluntary_ctxt_switches": 9,
                  "nonvoluntary_ctxt_switches": 0},
        }
        deltas = self.tool.thread_deltas(before, after, 100, pid=100)
        by_tid = {entry["tid"]: entry for entry in deltas["threads"]}
        self.assertEqual(by_tid[100]["pid"], 100)
        self.assertTrue(by_tid[100]["is_main_thread"])
        self.assertFalse(by_tid[101]["is_main_thread"])
        # Raw identity stays per-thread; the summary separates the main
        # thread from same-name helper threads instead of summing them.
        summary = self.tool.thread_summary([{
            "pid": 100,
            "threads": deltas["threads"],
        }])
        self.assertIn("xmms-classic (main)", summary)
        self.assertIn("xmms-classic (non-main)", summary)
        self.assertAlmostEqual(
            summary["xmms-classic (main)"]["runtime_seconds"]["median"], 0.1)
        self.assertEqual(
            summary["xmms-classic (main)"]
            ["voluntary_ctxt_switches"]["median"], 4)
        self.assertAlmostEqual(
            summary["xmms-classic (non-main)"]["runtime_seconds"]["median"],
            0.04)
        self.assertEqual(
            summary["xmms-classic (non-main)"]
            ["voluntary_ctxt_switches"]["median"], 7)

    def test_audio_output_policy_rejects_hardware_paths(self):
        for plugin in ("libvis_sink.so", "libcore_sink.so"):
            self.tool.validate_audio_path(
                Path("/build/tools") / plugin, None)
            self.tool.validate_audio_path(
                Path("/build/tools") / plugin, "null")
            with self.assertRaises(ValueError):
                self.tool.validate_audio_path(
                    Path("/build/tools") / plugin, "hw:0,0")
            with self.assertRaises(ValueError):
                self.tool.validate_audio_path(
                    Path("/build/tools") / plugin, "default")
        self.tool.validate_audio_path("/private/Plugins/libALSA.so", "null")
        with self.assertRaises(ValueError):
            self.tool.validate_audio_path(
                "/private/Plugins/libALSA.so", None)
        with self.assertRaises(ValueError):
            self.tool.validate_audio_path(
                "/private/Plugins/libALSA.so", "default")
        with self.assertRaises(ValueError):
            self.tool.validate_audio_path(
                "/private/Plugins/libALSA.so", "hw:0,0")
        with self.assertRaises(ValueError):
            self.tool.validate_audio_path(
                "/private/Plugins/libpipewire.so", "null")
        with self.assertRaises(ValueError):
            self.tool.render_player_config(
                Path("/build"), self.tool.WORKLOADS["short-title"],
                "/private/Plugins/libALSA.so", "hw:0,0")

    def test_environment_reports_actual_isolated_output(self):
        args = argparse.Namespace(
            output_plugin="/build/tools/libvis_sink.so", alsa_device=None)
        env = self.tool.build_environment(Path("/build"), args, [])
        output = env["isolation"]["output"]
        self.assertIn("libvis_sink.so", output)
        self.assertIn("discard", output)
        self.assertIn("no physical audio device", output)
        args = argparse.Namespace(
            output_plugin="/build/Plugins/libALSA.so", alsa_device="null")
        env = self.tool.build_environment(Path("/build"), args, [])
        output = env["isolation"]["output"]
        self.assertIn("libALSA.so", output)
        self.assertIn("pcm_device=null", output)
        self.assertIn("no physical audio device", output)
        self.assertNotIn("real-time discard sink", output)

    def test_cli_rejects_hardware_audio_paths_before_build(self):
        for extra in (["--alsa-device", "hw:0,0"],
                      ["--output-plugin", "/private/libpipewire.so"]):
            proc = subprocess.run(
                [sys.executable, str(TOOL), "run", "--build",
                 "/nonexistent-build", *extra],
                capture_output=True, text=True)
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("isolated", proc.stderr)

    def test_trace_stage_counting_uses_byte_offset(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "trace.jsonl"
            prefix = '{"stage":"vis.draw","detail":"old"}\n'
            path.write_text(prefix)
            offset = path.stat().st_size
            rows = [
                {"stage": "player.tick.begin"},
                {"stage": "player.tick.end"},
                {"stage": "vis.draw", "detail": "vis"},
                {"stage": "vis.transform"},
                {"stage": "input.draw", "detail": "XMMS_Player"},
                {"stage": "input.paint", "detail": "XMMS_Player"},
                {"stage": "vis.draw", "detail": "svis"},
            ]
            with path.open("a") as handle:
                for row in rows:
                    handle.write(json.dumps(row) + "\n")
            result = self.tool.count_trace_stages(path, offset)
            self.assertEqual(result["counts"]["player.tick"], 1)
            self.assertEqual(result["counts"]["vis.draw"], 2)
            self.assertEqual(result["counts"]["vis.transform"], 1)
            self.assertEqual(result["counts"]["input.draw"], 1)
            self.assertEqual(result["counts"]["input.paint"], 1)
            self.assertEqual(result["exact"]["player.tick.end"], 1)
            self.assertEqual(result["total"], len(rows))

    def test_summary_and_redaction(self):
        stats = self.tool.summarize_samples([1.0, 2.0, 3.0])
        self.assertEqual(stats["median"], 2.0)
        self.assertEqual(stats["min"], 1.0)
        self.assertEqual(stats["max"], 3.0)
        self.assertEqual(stats["samples"], [1.0, 2.0, 3.0])
        self.assertAlmostEqual(stats["stdev"], 0.816496580927726)
        prefixes = [("/tmp/private", "<tmp>"), ("/home/user", "<home>")]
        value = {"path": "/tmp/private/home/user/x",
                 "list": ["/home/user/a", 3]}
        redacted = self.tool.redact_value(value, prefixes)
        self.assertEqual(redacted["path"], "<tmp><home>/x")
        self.assertEqual(redacted["list"], ["<home>/a", 3])

    def test_config_renderer_sets_workload_axes(self):
        config = self.tool.render_player_config(
            Path("/build"), self.tool.WORKLOADS["eq-flat"])
        self.assertIn("output_plugin=/build/tools/libvis_sink.so",
                      config)
        self.assertIn("equalizer_active=TRUE", config)
        self.assertIn("equalizer_gain_format=db-v1", config)
        self.assertIn("equalizer_band9=0.0", config)
        self.assertIn("coverviewerxp_default_applied=TRUE", config)
        self.assertIn("vis_type=2", config)
        config = self.tool.render_player_config(
            Path("/build"), self.tool.WORKLOADS["vis-analyzer"],
            "/private/Plugins/libvis_sink.so")
        self.assertIn("output_plugin=/private/Plugins/libvis_sink.so", config)
        self.assertIn("vis_type=0", config)
        self.assertIn("equalizer_active=FALSE", config)
        config = self.tool.render_player_config(
            Path("/build"), self.tool.WORKLOADS["short-title"],
            "/private/Plugins/libALSA.so", "null")
        self.assertIn("output_plugin=/private/Plugins/libALSA.so", config)
        self.assertIn("[ALSA]\n", config)
        self.assertIn("pcm_device=null", config)
        self.assertIn("soft_volume=TRUE", config)

    def test_cli_lists_workloads(self):
        proc = subprocess.run(
            [sys.executable, str(TOOL), "workloads", "--json"],
            capture_output=True, text=True, check=True)
        data = json.loads(proc.stdout)
        self.assertEqual(set(data["workloads"]), set(self.tool.WORKLOADS))
        proc = subprocess.run(
            [sys.executable, str(TOOL), "run", "--help"],
            capture_output=True, text=True, check=True)
        for option in ("--profile", "--build", "--output-plugin",
                       "--alsa-device", "--duration", "--reps",
                       "--trace-duration", "--trace-reps", "--workloads",
                       "--out", "--combined"):
            self.assertIn(option, proc.stdout)


if __name__ == "__main__":
    unittest.main()
