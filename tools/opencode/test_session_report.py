#!/usr/bin/env python3
"""Deterministic tests for tools/opencode/session_report.py."""
from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import session_report  # noqa: E402

FIXTURE = HERE / "fixtures" / "session-report-events.json"


def tool(name: str, state: dict) -> dict:
    return {"type": "tool", "id": "call_test", "name": name, "state": state}


def completed_shell(command: str, output: str) -> dict:
    return tool(
        "shell",
        {
            "status": "completed",
            "input": {"command": command},
            "content": [{"type": "text", "text": output}],
            "metadata": {"exit": 0},
        },
    )


def completed_read(path: str, output: str) -> dict:
    return tool(
        "read",
        {
            "status": "completed",
            "input": {"path": path},
            "content": [{"type": "text", "text": output}],
            "metadata": {},
        },
    )


class SessionReportFixtureTest(unittest.TestCase):
    def setUp(self):
        self.export = json.loads(FIXTURE.read_text(encoding="utf-8"))
        self.report = session_report.analyze_export(self.export)

    def test_measurement_totals(self):
        report = self.report
        self.assertEqual(report["assistant_messages"], 371)
        self.assertEqual(report["tool_calls"], 418)
        self.assertEqual(report["text_parts"], 322)
        self.assertEqual(report["output_tokens"], 53122)
        self.assertEqual(report["output_tokens_source"], "info.tokens.output")

    def test_four_group_totals_and_share(self):
        groups = self.report["groups"]
        self.assertEqual(groups["head_reads"]["total"], 66)
        self.assertEqual(groups["status_variants"]["total"], 74)
        self.assertEqual(groups["pr_body_reads"]["total"], 49)
        self.assertEqual(groups["pr_title_reads"]["total"], 47)
        self.assertEqual(self.report["group_total"], 236)
        self.assertEqual(self.report["group_total"], 66 + 74 + 49 + 47)
        self.assertEqual(self.report["group_share_percent"], 56)

    def test_group_repeats_are_separate_from_totals(self):
        self.assertEqual(self.report["groups"]["head_reads"]["repeats_after_first"], 64)
        self.assertEqual(self.report["groups"]["head_reads"]["changed_results"], 1)
        self.assertEqual(self.report["groups"]["status_variants"]["repeats_after_first"], 71)
        self.assertEqual(self.report["groups"]["pr_body_reads"]["repeats_after_first"], 47)
        self.assertEqual(self.report["groups"]["pr_body_reads"]["changed_results"], 1)
        self.assertEqual(self.report["groups"]["pr_title_reads"]["repeats_after_first"], 45)
        self.assertEqual(self.report["groups"]["pr_title_reads"]["changed_results"], 1)

    def test_rereads_repeated_commands_retries_revisions(self):
        self.assertEqual(self.report["rereads"], 92)
        self.assertEqual(self.report["repeated_commands"], 135)
        self.assertEqual(self.report["failed_calls"], 1)
        self.assertEqual(self.report["successful_retries"], 1)
        self.assertEqual(self.report["changed_revisions"], 3)

    def test_message_classification_counts_messages_once(self):
        self.assertEqual(self.report["status_only_messages"], 30)
        self.assertEqual(self.report["mixed_messages"], 50)
        self.assertEqual(self.report["narrative_only_messages"], 5)
        self.assertEqual(self.report["tool_only_messages"], 286)
        self.assertEqual(
            self.report["status_only_messages"]
            + self.report["mixed_messages"]
            + self.report["narrative_only_messages"]
            + self.report["tool_only_messages"],
            371,
        )

    def test_nested_sessions_are_reported_separately(self):
        self.assertEqual(self.report["nested"]["referenced_sessions"], 1)
        self.assertEqual(self.report["nested"]["notifications"], 2)
        self.assertFalse(self.report["nested"]["transcripts_included"])
        self.assertEqual(self.report["unavailable"], [])

    def test_text_format_has_documented_fields(self):
        text = session_report.format_text(self.report)
        for snippet in (
            "Assistant messages: 371",
            "Tool calls: 418",
            "Text parts: 322",
            "Output tokens: 53122 (info.tokens.output)",
            "Top four groups: 236 of 418 calls (56%)",
            "Status-only messages: 30",
            "Unavailable: none",
        ):
            self.assertIn(snippet, text)


class SessionReportEdgeTest(unittest.TestCase):
    def test_targets_revisions_retries_and_part_counting(self):
        messages = [
            {
                "type": "assistant",
                "content": [
                    {"type": "text", "text": "First status note."},
                    {"type": "text", "text": "Second status note."},
                ],
            },
            {
                "type": "assistant",
                "content": [
                    {"type": "text", "text": "Checking files."},
                    completed_read("/sandbox/pr/a-pr.md", "revision A\n"),
                    completed_read("/sandbox/pr/a-pr.md", "revision A\n"),
                    completed_read("/sandbox/other-a.txt", "same\n"),
                    completed_read("/sandbox/other-b.txt", "same\n"),
                ],
            },
            {
                "type": "assistant",
                "content": [
                    completed_read("/sandbox/pr/a-pr.md", "revision B\n"),
                    completed_shell("git status --porcelain", "clean\n"),
                    completed_shell("git status --porcelain", "clean\n"),
                    completed_read("/sandbox/pr/a-pr-title.txt", "Title\n"),
                    completed_read("/sandbox/pr/a-pr-title.txt", "Title\n"),
                    tool(
                        "shell",
                        {
                            "status": "error",
                            "input": {"command": "sh flaky.sh"},
                            "error": {"name": "ToolError", "message": "exit 1"},
                        },
                    ),
                    completed_shell("sh flaky.sh", "ok\n"),
                ],
            },
            {
                "type": "synthetic",
                "metadata": {"source": "subagent", "childID": "ses_child"},
                "text": "<background-result>done</background-result>",
            },
        ]
        export = {
            "info": {"id": "ses_edge", "tokens": {"output": 7}},
            "messages": messages,
        }
        report = session_report.analyze_export(export)
        self.assertEqual(report["assistant_messages"], 3)
        self.assertEqual(report["text_parts"], 3)
        self.assertEqual(report["status_only_messages"], 1)
        self.assertEqual(report["mixed_messages"], 1)
        self.assertEqual(report["tool_only_messages"], 1)
        self.assertEqual(report["groups"]["pr_body_reads"]["total"], 3)
        self.assertEqual(report["groups"]["pr_body_reads"]["repeats_after_first"], 1)
        self.assertEqual(report["groups"]["pr_body_reads"]["changed_results"], 1)
        self.assertEqual(report["groups"]["pr_title_reads"]["repeats_after_first"], 1)
        self.assertEqual(report["rereads"], 2)
        self.assertEqual(report["repeated_commands"], 1)
        self.assertEqual(report["failed_calls"], 1)
        self.assertEqual(report["successful_retries"], 1)
        self.assertEqual(report["changed_revisions"], 1)
        self.assertEqual(report["nested"]["referenced_sessions"], 1)

    def test_redacted_export_flags_unavailable_fields(self):
        export = json.loads((HERE / "fixtures" / "session-report-redacted.json").read_text(encoding="utf-8"))
        report = session_report.analyze_export(export)
        self.assertEqual(report["assistant_messages"], 1)
        self.assertEqual(report["tool_calls"], 1)
        self.assertEqual(report["text_parts"], 1)
        self.assertIsNone(report["output_tokens"])
        self.assertIsNone(report["groups"]["head_reads"]["total"])
        self.assertIsNone(report["group_total"])
        self.assertIsNone(report["rereads"])
        self.assertIsNone(report["failed_calls"])
        self.assertIsNone(report["successful_retries"])
        self.assertIsNone(report["status_only_messages"])
        self.assertIsNone(report["nested"]["referenced_sessions"])
        self.assertTrue(any("command_grouping" in item for item in report["unavailable"]))
        self.assertTrue(any("output_tokens" in item for item in report["unavailable"]))
        self.assertTrue(any("nested_sessions" in item for item in report["unavailable"]))

if __name__ == "__main__":
    unittest.main()
