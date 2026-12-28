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


def turn(fresh, cached, *parts):
    return {
        "type": "assistant",
        "tokens": {"input": fresh, "cache": {"read": cached, "write": 5}, "output": 8},
        "content": list(parts),
    }


class EfficiencyTest(unittest.TestCase):
    def setUp(self):
        self.export = {
            "info": {
                "id": "ses_parent",
                "tokens": {
                    "input": 300, "cache": {"read": 800, "write": 15},
                    "output": 24, "reasoning": 2,
                },
            },
            "messages": [
                turn(100, 0, completed_shell("graft ask topic --source", "x" * 40)),
                turn(150, 500, completed_read("private.c", "y" * 9),
                     completed_shell("bd show example", "abc")),
                turn(50, 300, completed_shell("echo bd", "z" * 20),
                     tool("subagent", {"status": "completed", "input": {"prompt": "private"},
                                       "content": [{"type": "text", "text": "done"}]})),
            ],
        }

    def test_v2_prompt_snapshots_and_session_totals(self):
        report = session_report.analyze_export({"data": self.export})
        evidence = report["efficiency"]
        self.assertEqual(evidence["prompt_tokens"], {
            "first": 105, "peak": 655, "latest": 355, "measured_steps": 3,
        })
        self.assertEqual(evidence["cumulative_tokens"], {
            "fresh_input": 300, "cache_read": 800, "cache_write": 15,
            "output": 24, "reasoning": 2,
        })
        self.assertEqual(report["output_tokens"], 24)
        self.assertIn("Measured prompt tokens", session_report.format_text(report))

    def test_incomplete_steps_do_not_borrow_totals_or_assume_cache_zero(self):
        del self.export["messages"][0]["tokens"]["cache"]["write"]
        self.export["messages"][2]["tokens"] = {"input": 10, "cache": None}
        self.export["info"]["tokens"] = {"input": False, "output": -1, "cache": []}
        report = session_report.analyze_export(self.export)
        evidence = report["efficiency"]
        self.assertEqual(evidence["prompt_tokens"], {
            "first": None, "peak": 655, "latest": None, "measured_steps": 1,
        })
        self.assertTrue(all(v is None for v in evidence["cumulative_tokens"].values()))
        self.assertIsNone(report["output_tokens"])

    def test_sources_and_growth_stop_before_parallel_siblings(self):
        report = session_report.analyze_export(self.export)
        evidence = report["efficiency"]
        self.assertEqual(evidence["before_first_delegation"], {
            "tool_calls": 3, "prompt_tokens": 355, "growth_tokens": 250,
            "estimated_tool_tokens": 13,
        })
        self.assertEqual(evidence["delegation_calls"], 1)
        self.assertEqual(evidence["graft_calls"], 1)
        self.assertEqual(evidence["beads_calls"], 1)
        output = evidence["tool_output"]
        self.assertEqual(output["estimated_tokens"], 19)
        self.assertEqual(output["known_calls"], 5)
        self.assertEqual(output["top_sources"][0], {
            "source": "graft", "calls": 1, "characters": 40, "estimated_tokens": 10,
        })
        self.assertIn("Estimated tool output", session_report.format_text(report))
        self.assertNotIn("private", json.dumps(report) + session_report.format_text(report))

    def test_unknown_and_redacted_values(self):
        redacted = {"redacted": "private"}
        self.export["messages"][0]["content"][0]["state"]["input"] = redacted
        self.export["messages"][1]["content"][0]["state"]["input"]["offset"] = redacted
        self.export["messages"][1]["content"][0]["state"]["content"] = redacted
        self.export["messages"].append(turn(0, 0, completed_shell("echo graft", "a")))
        self.export["messages"][-1]["content"][0]["name"] = "private"
        report = session_report.analyze_export(self.export)
        evidence = report["efficiency"]
        self.assertIsNone(evidence["graft_calls"])
        self.assertIsNone(evidence["beads_calls"])
        self.assertIsNone(evidence["before_first_delegation"]["estimated_tool_tokens"])
        self.assertIsNone(evidence["tool_output"]["estimated_tokens"])
        self.assertEqual(evidence["tool_output"]["known_calls"], 5)
        self.assertNotIn("private", json.dumps(report) + session_report.format_text(report))

    def test_no_growth_from_notification_or_missing_step(self):
        self.export["messages"].pop()
        self.export["messages"].append({
            "type": "synthetic", "metadata": {"source": "subagent", "childID": "ses_1"},
        })
        evidence = session_report.analyze_export(self.export)["efficiency"]
        self.assertIsNone(evidence["before_first_delegation"])
        self.assertEqual(evidence["delegation_calls"], 0)
        self.export["messages"].append({"type": "assistant", "content": [tool("subagent", {})]})
        before = session_report.analyze_export(self.export)["efficiency"]["before_first_delegation"]
        self.assertIsNone(before["growth_tokens"])
        self.assertIsNone(before["prompt_tokens"])

    def test_missing_message_list_is_not_an_empty_session(self):
        for data in (None, [], {}, {"messages": None}, {"messages": [{"type": "assistant"}]}):
            report = session_report.analyze_export(data)
            evidence = report["efficiency"]
            self.assertIsNone(evidence["tool_output"]["estimated_tokens"])
            self.assertIsNone(evidence["delegation_calls"])
            self.assertIsNone(evidence["beads_calls"])
            self.assertIn("unavailable", session_report.format_text(report))

    def test_hidden_tools_cannot_establish_first_delegation(self):
        self.export["messages"].insert(0, {"type": "assistant", "content": [None]})
        evidence = session_report.analyze_export(self.export)["efficiency"]
        self.assertIsNone(evidence["before_first_delegation"])
        self.assertIsNone(evidence["delegation_calls"])

    def test_first_command_counts_even_when_output_belongs_to_a_pipeline(self):
        calls = [completed_shell("bd show one | cat", "a" * 30),
                 completed_shell("graft map && echo ok", "b" * 30)]
        calls.extend(tool(name, {"status": "completed", "content": [{"text": "visible"}]})
                     for name in ("skill", "execute", "webfetch"))
        self.export["messages"].append(turn(0, 0, *calls))
        evidence = session_report.analyze_export(self.export)["efficiency"]
        self.assertEqual(evidence["graft_calls"], 2)
        self.assertEqual(evidence["beads_calls"], 2)
        sources = evidence["tool_output"]["top_sources"]
        self.assertEqual(len(sources), 5)
        self.assertEqual(sources[0], {
            "source": "shell", "calls": 3, "characters": 80, "estimated_tokens": 20,
        })

    def test_shared_shell_read_targets_do_not_disclose_commands(self):
        self.export["messages"].append(turn(100, 0,
            completed_shell("bd --readonly show ticket --json | jq -c '.[]'", "result"),
            completed_shell("cat private.c; sed -n '2,35p' 'secret name.c'", "data")))
        child = {"info": {"id": "ses_child", "parentID": "ses_parent"},
                 "messages": [turn(100, 0, completed_shell("cat 'secret name.c'", "body"),
                                   completed_shell("echo 'cat private.c'", "body"))]}
        report = session_report.analyze_export(self.export, [child])
        self.assertEqual(report["efficiency"]["beads_calls"], 2)
        self.assertEqual(report["efficiency"]["repeated_targets"]["read_paths"], 1)
        self.assertEqual(report["child_attempts"][0]["overlap"]["read_paths"], 1)
        self.assertNotIn("secret name", json.dumps(report) + session_report.format_text(report))

    def test_each_child_has_separate_totals_and_overlap(self):
        search = tool("grep", {"status": "completed", "input": {"pattern": "private"},
                               "content": [{"type": "text", "text": "match"}]})
        self.export["messages"].append(turn(100, 0, search, completed_read("private.c", "new")))
        children = [
            {"info": {"id": "ses_one", "parentID": "ses_parent", "tokens": {"output": 50}},
             "messages": [turn(2000, 0, search, completed_read("private.c", "other"))]},
            {"info": {"id": "ses_two", "parentID": "ses_parent", "tokens": {"output": 12}},
             "messages": [turn(100, 0, completed_read("different.c", "other"))]},
        ]
        self.export["children"] = children
        parent = session_report.analyze_export(self.export)
        self.assertNotIn("child_attempts", parent)
        report = session_report.analyze_export(self.export, children)
        first, second = report.pop("child_attempts")
        self.assertEqual(report, parent)
        self.assertEqual(parent["efficiency"]["repeated_targets"], {"read_paths": 1, "searches": 0})
        self.assertEqual(first["overlap"], {"read_paths": 1, "searches": 1})
        self.assertEqual(second["overlap"], {"read_paths": 0, "searches": 0})
        self.assertEqual(first["efficiency"]["cumulative_tokens"]["output"], 50)
        self.assertEqual(second["efficiency"]["cumulative_tokens"]["output"], 12)
        self.assertEqual(report["output_tokens"], 24)
        result = session_report.analyze_export(self.export, children)
        text = session_report.format_text(result)
        self.assertIn("Child ses_one", text)
        self.assertIn("Child ses_two", text)
        self.assertNotIn("private", text + json.dumps(result))

    def test_children_require_a_unique_direct_link_and_visible_targets(self):
        child = {"info": {"id": "ses_child", "parentID": "ses_parent"},
                 "messages": [turn(0, 0, tool("read", {"input": {"redacted": "input"}}))]}
        report = session_report.analyze_export(self.export, [{"data": child}])
        self.assertIsNone(report["child_attempts"][0]["overlap"]["read_paths"])
        with self.assertRaises(ValueError):
            session_report.analyze_export(self.export, [child, child])
        for parent in ("ses_other", None, "[redacted:session]"):
            child["info"]["parentID"] = parent
            with self.assertRaises(ValueError):
                session_report.analyze_export(self.export, [child])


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
