#!/usr/bin/env python3
"""Summarize one OpenCode session export.

Reads `opencode session export <session-id>` JSON from a file or stdin.
The analysis stays local and outside the XMMS build and CI jobs.

Definitions:
- Session boundary: only top-level messages in the exported session. Nested
  child session transcripts are not included; synthetic subagent references
  are counted separately.
- Assistant metrics count assistant messages, tool parts, and text parts.
- Output tokens come from `info.tokens.output`.
- Command groups classify simple `git rev-parse --short HEAD` shell calls,
  simple `git status` shell variants, and reads of `*-pr.md` and
  `*-pr-title.txt` targets.
- A reread or repeated command is a successful call whose complete identity
  (tool, target/arguments, result digest) appeared before. Same target with a
  changed result is a changed revision, not a repeat. Failed calls are
  retries, not repeats.
- A status-only message is an assistant message with at least one text part,
  no tool parts, plain text (no heading, list, table, or code fence), and at
  most 200 visible characters. A mixed message has both text and tool parts;
  each message counts once regardless of part count.
- Redacted or missing fields are reported as unavailable instead of guessed.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shlex
import sys
from collections import Counter
from pathlib import Path

GROUP_ORDER = ("head_reads", "status_variants", "pr_body_reads", "pr_title_reads")
GROUP_LABELS = {
    "head_reads": "HEAD reads (git rev-parse --short HEAD)",
    "status_variants": "status variants (git status)",
    "pr_body_reads": "PR body reads (*-pr.md)",
    "pr_title_reads": "PR title reads (*-pr-title.txt)",
}
PR_BODY_RE = re.compile(r"(?:^|[-_.])pr\.md$", re.IGNORECASE)
PR_TITLE_RE = re.compile(r"(?:^|[-_.])pr-title\.txt$", re.IGNORECASE)


def normalize_command(command: str) -> str:
    return re.sub(r"\s+", " ", command.strip())


def has_control_operator(command: str) -> bool:
    quote = ""
    escaped = False
    i = 0
    while i < len(command):
        char = command[i]
        if escaped:
            escaped = False
        elif char == "\\":
            escaped = True
        elif quote:
            if char == quote:
                quote = ""
        elif char in ("'", '"'):
            quote = char
        elif char in ("`", "\n", ">", "<", ";", "|"):
            return True
        elif char == "$" and i + 1 < len(command) and command[i + 1] == "(":
            return True
        elif char == "&" and i + 1 < len(command) and command[i + 1] == "&":
            return True
        i += 1
    return False


def is_redacted(value) -> bool:
    if isinstance(value, dict):
        return "redacted" in value
    return isinstance(value, str) and value.startswith("[redacted:")


def visible(value) -> bool:
    return isinstance(value, str) and bool(value.strip()) and not is_redacted(value)


def shell_group(command: str) -> str | None:
    if has_control_operator(command):
        return None
    normalized = normalize_command(command)
    if normalized == "git rev-parse --short HEAD":
        return "head_reads"
    if re.match(r"^git\s+status(?:\s|$)", normalized):
        return "status_variants"
    return None


def read_group(path: str) -> str | None:
    base = Path(path).name
    if PR_BODY_RE.search(base):
        return "pr_body_reads"
    if PR_TITLE_RE.search(base):
        return "pr_title_reads"
    return None


def result_texts(state: dict) -> list[str] | None:
    content = state.get("content")
    if not isinstance(content, list) or not content:
        return None
    texts = []
    for part in content:
        text = fields(part).get("text")
        if not isinstance(text, str) or is_redacted(text):
            return None
        texts.append(text)
    return texts


def status_only_text(texts: list[str]) -> bool:
    if not texts:
        return False
    combined = "".join(texts)
    if len(combined) > 200:
        return False
    lines = combined.splitlines()
    if any(line.lstrip().startswith(("#", "```")) for line in lines):
        return False
    if any(re.match(r"^\s*(?:[-*+]|\d+[.)])\s+", line) for line in lines):
        return False
    if "|" in combined:
        return False
    return True


def fields(value) -> dict:
    return value if isinstance(value, dict) and not is_redacted(value) else {}


def count(value) -> int | None:
    return value if type(value) is int and value >= 0 else None


def token_counts(record: dict) -> dict:
    tokens = fields(record.get("tokens"))
    cache = fields(tokens.get("cache"))
    return {
        "fresh_input": count(tokens.get("input")),
        "cache_read": count(cache.get("read")),
        "cache_write": count(cache.get("write")),
        "output": count(tokens.get("output")),
        "reasoning": count(tokens.get("reasoning")),
    }


def estimate(characters: int) -> int:
    return (characters + 3) // 4


def output_source(name, args: dict) -> str:
    if name == "shell":
        command = args.get("command")
        if not visible(command):
            return "unknown"
        if not has_control_operator(command):
            program = command.split(maxsplit=1)[0]
            return {"graft": "graft", "bd": "beads"}.get(program, "shell")
        return "shell"
    if name in ("read", "grep", "glob", "skill", "subagent", "webfetch", "websearch",
                "patch", "execute"):
        return name
    return "other"


def shell_read_paths(command: str) -> list[str]:
    """Recognize literal cat and sed ranges, including simple read-only chains."""
    if not re.match(r"\s*(cat|sed)\s", command) or any(c in command for c in "$`\n<>"):
        return []
    lexer = shlex.shlex(command, posix=True, punctuation_chars=True)
    lexer.whitespace_split = True
    try:
        tokens = list(lexer)
    except ValueError:
        return []
    paths, words = [], []
    if tokens and tokens[-1] != ";":
        tokens.append(";")
    for token in tokens:
        if token not in (";", "&&"):
            words.append(token)
            continue
        if words[:1] == ["cat"]:
            files = words[1:]
        elif (words[:2] == ["sed", "-n"] and len(words) > 3
              and re.fullmatch(r"\d+(,\d+)?p", words[2])):
            files = words[3:]
        else:
            return []
        if any(re.search(r"[*?\[|&();]", path) for path in files):
            return []
        paths.extend(path for path in files if path and not path.startswith("-"))
        words = []
    return paths


class Efficiency:
    def __init__(self, complete: bool):
        self.complete = complete
        self.prompts = []
        self.calls = Counter()
        self.programs = Counter()
        self.known = Counter()
        self.characters = Counter()
        self.before = None
        self.targets = {"read_paths": Counter(), "searches": Counter()}
        self.hidden_targets = set()

    def estimated_output(self):
        if self.complete and self.calls == self.known:
            return estimate(sum(self.characters.values()))
        return None

    def step(self, message: dict, tools: list[dict]):
        tokens = token_counts(message)
        parts = [tokens[key] for key in ("fresh_input", "cache_read", "cache_write")]
        prompt = sum(parts) if None not in parts else None
        self.prompts.append(prompt)
        if (self.complete and self.before is None
                and any(tool.get("name") == "subagent" for tool in tools)):
            first = self.prompts[0]
            self.before = {
                "tool_calls": sum(self.calls.values()),
                "prompt_tokens": prompt,
                "growth_tokens": prompt - first if None not in (prompt, first) else None,
                "estimated_tool_tokens": self.estimated_output(),
            }

    def tool(self, name, args: dict, texts: list[str] | None):
        if not visible(name):
            self.complete = False
        source = output_source(name, args)
        self.calls[source] += 1
        if texts is not None:
            self.known[source] += 1
            self.characters[source] += sum(map(len, texts))
        if name == "shell":
            command = args.get("command")
            if visible(command):
                program = command.split(maxsplit=1)[0]
                if program in ("bd", "graft"):
                    self.programs[program] += 1
                self.targets["read_paths"].update(shell_read_paths(command))
            else:
                self.hidden_targets.add("read_paths")
        elif name == "read":
            path = args.get("path")
            if visible(path):
                self.targets["read_paths"][path] += 1
            else:
                self.hidden_targets.add("read_paths")
        elif name in ("grep", "glob"):
            if not isinstance(args.get("pattern"), str) or any(map(is_redacted, args.values())):
                self.hidden_targets.add("searches")
            else:
                self.targets["searches"][name, json.dumps(args, sort_keys=True)] += 1

    def overlap(self, child: Efficiency | None = None) -> dict:
        result = {}
        for key, targets in self.targets.items():
            if not self.complete or key in self.hidden_targets:
                result[key] = None
            elif child is None:
                result[key] = sum(targets.values()) - len(targets)
            elif not child.complete or key in child.hidden_targets:
                result[key] = None
            else:
                result[key] = len(targets.keys() & child.targets[key].keys())
        return result

    def report(self, totals: dict) -> dict:
        measured = [size for size in self.prompts if size is not None]
        commands_known = self.complete and not self.calls["unknown"]
        return {
            "cumulative_tokens": totals,
            "prompt_tokens": {
                "first": self.prompts[0] if self.prompts else None,
                "peak": max(measured, default=None),
                "latest": self.prompts[-1] if self.prompts else None,
                "measured_steps": len(measured),
            },
            "graft_calls": self.programs["graft"] if commands_known else None,
            "beads_calls": self.programs["bd"] if commands_known else None,
            "delegation_calls": self.calls["subagent"] if self.complete else None,
            "before_first_delegation": self.before,
            "repeated_targets": self.overlap(),
            "tool_output": {
                "estimated_tokens": self.estimated_output(),
                "known_calls": sum(self.known.values()),
                "top_sources": [
                    {"source": source, "calls": self.known[source],
                     "characters": size, "estimated_tokens": estimate(size)}
                    for source, size in self.characters.most_common(5)
                ],
            },
        }


def unpack(export: dict) -> dict:
    export = fields(export)
    if "messages" not in export and "info" not in export:
        return fields(export.get("data"))
    return export


def analyze_export(export: dict, children=()) -> dict:
    result, parent = analyze_session(unpack(export))
    parent_id = result["session_id"]
    seen = {parent_id}
    for child in children:
        child = unpack(child)
        info = fields(child.get("info"))
        child_id = info.get("id")
        if (not parent_id or info.get("parentID") != parent_id
                or not visible(child_id) or child_id in seen):
            raise ValueError("--child requires a distinct session with matching info.parentID")
        seen.add(child_id)
        report, evidence = analyze_session(child)
        result.setdefault("child_attempts", []).append({
            "session_id": child_id,
            "tool_calls": report["tool_calls"],
            "efficiency": report["efficiency"],
            "overlap": parent.overlap(evidence),
        })
    return result


def analyze_session(export: dict) -> tuple[dict, Efficiency]:
    info = fields(export.get("info"))
    efficiency = Efficiency(isinstance(export.get("messages"), list))
    messages = export.get("messages") if isinstance(export.get("messages"), list) else []
    unavailable: set[str] = set()
    if not isinstance(export.get("info"), dict):
        unavailable.add("session info missing")
    if not isinstance(export.get("messages"), list):
        unavailable.add("message list missing")

    assistant_messages = 0
    tool_calls = 0
    text_parts = 0
    status_only_messages = 0
    narrative_only_messages = 0
    mixed_messages = 0
    tool_only_messages = 0
    status_text_available = True

    command_grouping_available = True
    identity_available = True
    failure_status_available = True
    groups = {
        name: {
            "total": 0,
            "failed": 0,
            "distinct_identities": 0,
            "repeats_after_first": 0,
            "changed_results": 0,
        }
        for name in GROUP_ORDER
    }
    group_identities = {name: set() for name in GROUP_ORDER}
    group_targets = {name: set() for name in GROUP_ORDER}

    read_seen: set[tuple] = set()
    shell_seen: set[tuple] = set()
    read_targets: dict[tuple, str] = {}
    shell_targets: dict[tuple, str] = {}
    failed_targets: set[tuple] = set()
    retried_targets: set[tuple] = set()
    rereads = 0
    repeated_commands = 0
    failed_calls = 0
    successful_retries = 0
    changed_revisions = 0
    nested_children: set[str] = set()
    nested_notifications = 0
    nested_metadata_available = True

    for message in messages:
        if not visible(fields(message).get("type")):
            efficiency.complete = False
            unavailable.add("message entry missing")
            continue
        kind = message.get("type")
        if kind == "synthetic":
            metadata = message.get("metadata")
            if is_redacted(metadata):
                nested_metadata_available = False
            elif isinstance(metadata, dict) and metadata.get("source") == "subagent":
                child = metadata.get("childID")
                if isinstance(child, str) and child and not is_redacted(child):
                    nested_children.add(child)
                    nested_notifications += 1
                else:
                    nested_metadata_available = False
            continue
        if kind != "assistant":
            continue
        assistant_messages += 1
        content = message.get("content")
        if not isinstance(content, list):
            efficiency.complete = False
            unavailable.add("assistant message content missing")
            content = []
        tools = []
        texts = []
        message_text_parts = 0
        for part in content:
            if not visible(fields(part).get("type")):
                efficiency.complete = False
                continue
            part_type = part.get("type")
            if part_type == "tool":
                tools.append(part)
            elif part_type == "text":
                message_text_parts += 1
                text_parts += 1
                text = part.get("text")
                if isinstance(text, str) and not is_redacted(text):
                    texts.append(text)
                else:
                    status_text_available = False
        if message_text_parts and tools:
            mixed_messages += 1
        elif tools:
            tool_only_messages += 1
        elif message_text_parts and status_text_available:
            if status_only_text(texts):
                status_only_messages += 1
            else:
                narrative_only_messages += 1

        efficiency.step(message, tools)
        for tool in tools:
            tool_calls += 1
            name = tool.get("name")
            state = fields(tool.get("state"))
            state_input = fields(state.get("input"))
            output = result_texts(state)
            efficiency.tool(name, state_input, output)
            status = state.get("status")
            metadata = fields(state.get("metadata"))
            if status not in ("completed", "error"):
                failure_status_available = False
            if name == "shell" and status == "completed":
                if is_redacted(state.get("metadata")) or not isinstance(
                    metadata.get("exit"), int
                ):
                    failure_status_available = False
            exit_code = metadata.get("exit")
            failed = status != "completed" or (
                isinstance(exit_code, int) and not isinstance(exit_code, bool) and exit_code != 0
            )

            group = None
            target_key = None
            if name == "shell":
                command = state_input.get("command")
                workdir = state_input.get("workdir", "")
                if (not visible(command)
                        or not isinstance(workdir, str) or is_redacted(workdir)):
                    command_grouping_available = False
                else:
                    group = shell_group(command)
                    target_key = (
                        "shell",
                        normalize_command(command),
                        workdir,
                    )
            elif name == "read":
                path = state_input.get("path")
                bounds = (state_input.get("offset"), state_input.get("limit"))
                if (not visible(path)
                        or any(n is not None and count(n) is None for n in bounds)):
                    command_grouping_available = False
                else:
                    group = read_group(path)
                    target_key = ("read", path, *bounds)
            if group:
                groups[group]["total"] += 1

            digest = None
            if not failed:
                if output is None:
                    identity_available = False
                else:
                    digest = hashlib.sha256(json.dumps([output, exit_code]).encode()).hexdigest()

            if failed:
                failed_calls += 1
                if group:
                    groups[group]["failed"] += 1
                if target_key is not None:
                    failed_targets.add(target_key)
                continue

            if target_key is not None and target_key in failed_targets:
                if target_key not in retried_targets:
                    retried_targets.add(target_key)
                    successful_retries += 1

            if name in ("read", "shell") and target_key is not None and digest is not None:
                identity = (target_key, digest)
                target_map = read_targets if name == "read" else shell_targets
                seen = read_seen if name == "read" else shell_seen
                if target_key in target_map:
                    if target_map[target_key] != digest:
                        changed_revisions += 1
                target_map[target_key] = digest
                if identity in seen:
                    if name == "read":
                        rereads += 1
                    else:
                        repeated_commands += 1
                else:
                    seen.add(identity)

            if group and digest is not None and target_key is not None:
                identity = (target_key, digest)
                if identity in group_identities[group]:
                    groups[group]["repeats_after_first"] += 1
                else:
                    group_identities[group].add(identity)
                    groups[group]["distinct_identities"] += 1
                    if target_key in group_targets[group]:
                        groups[group]["changed_results"] += 1
                    group_targets[group].add(target_key)

    if not command_grouping_available:
        unavailable.add("command_grouping: tool input missing or redacted")
    if not identity_available:
        unavailable.add("reread_identity: tool result missing or redacted")
    if not failure_status_available:
        unavailable.add("call_failures: tool status or exit metadata missing or redacted")
    if not status_text_available:
        unavailable.add("status_only: assistant text missing or redacted")
    if not nested_metadata_available:
        unavailable.add("nested_sessions: synthetic metadata missing or redacted")

    totals = token_counts(info)
    output_tokens = totals["output"]
    if output_tokens is None:
        unavailable.add("output_tokens: info.tokens.output missing")

    for name in GROUP_ORDER:
        if not command_grouping_available:
            for key in (
                "total",
                "failed",
                "distinct_identities",
                "repeats_after_first",
                "changed_results",
            ):
                groups[name][key] = None
        elif not identity_available:
            for key in ("distinct_identities", "repeats_after_first", "changed_results"):
                groups[name][key] = None

    group_total = (
        sum(groups[name]["total"] for name in GROUP_ORDER)
        if command_grouping_available
        else None
    )
    group_share = (
        round(group_total * 100 / tool_calls) if group_total is not None and tool_calls else None
    )

    result = {
        "session_id": info.get("id") if visible(info.get("id")) else None,
        "boundary": "top-level export only; nested child transcripts excluded",
        "assistant_messages": assistant_messages,
        "tool_calls": tool_calls,
        "text_parts": text_parts,
        "output_tokens": output_tokens,
        "output_tokens_source": "info.tokens.output",
        "efficiency": efficiency.report(totals),
        "groups": groups,
        "group_total": group_total,
        "group_share_percent": group_share,
        "rereads": rereads if identity_available else None,
        "repeated_commands": repeated_commands if identity_available else None,
        "failed_calls": failed_calls if failure_status_available else None,
        "successful_retries": successful_retries
        if failure_status_available and command_grouping_available
        else None,
        "changed_revisions": changed_revisions if identity_available else None,
        "status_only_messages": status_only_messages if status_text_available else None,
        "mixed_messages": mixed_messages,
        "narrative_only_messages": narrative_only_messages
        if status_text_available
        else None,
        "tool_only_messages": tool_only_messages,
        "nested": {
            "referenced_sessions": len(nested_children)
            if nested_metadata_available
            else None,
            "notifications": nested_notifications
            if nested_metadata_available
            else None,
            "transcripts_included": False,
        },
        "unavailable": sorted(unavailable),
    }
    return result, efficiency


def value(item):
    return "unavailable" if item is None else str(item)


def format_efficiency(evidence: dict) -> list[str]:
    prompt = evidence["prompt_tokens"]
    totals = evidence["cumulative_tokens"]
    output = evidence["tool_output"]
    sources = ", ".join(
        f"{row['source']}={row['estimated_tokens']}" for row in output["top_sources"]
    )
    repeats = evidence["repeated_targets"]
    lines = [
        f"Measured prompt tokens ({prompt['measured_steps']} steps): "
        f"first={value(prompt['first'])}, peak={value(prompt['peak'])}, "
        f"latest={value(prompt['latest'])}",
        "Cumulative tokens (info.tokens): "
        + ", ".join(f"{key}={value(n)}" for key, n in totals.items()),
        f"Estimated tool output: {value(output['estimated_tokens'])} tokens "
        f"({output['known_calls']} calls with text; top sources: {sources or 'unavailable'})",
        f"Calls: graft={value(evidence['graft_calls'])}, Beads={value(evidence['beads_calls'])}, "
        f"subagent={value(evidence['delegation_calls'])}",
        f"Repeated targets: read paths={value(repeats['read_paths'])}, "
        f"searches={value(repeats['searches'])}",
    ]
    before = evidence["before_first_delegation"]
    if before:
        lines.append(
            f"Before first delegation: calls={value(before['tool_calls'])}, "
            f"prompt tokens={value(before['prompt_tokens'])}, "
            f"growth={value(before['growth_tokens'])}, "
            f"estimated tool tokens={value(before['estimated_tool_tokens'])}"
        )
    return lines


def format_text(result: dict) -> str:
    lines = [
        f"Session report: {result['session_id'] or 'unavailable'}",
        f"Boundary: {result['boundary']}",
        f"Assistant messages: {value(result['assistant_messages'])}",
        f"Tool calls: {value(result['tool_calls'])}",
        f"Text parts: {value(result['text_parts'])}",
        f"Output tokens: {value(result['output_tokens'])} ({result['output_tokens_source']})",
        *format_efficiency(result["efficiency"]),
        "Command groups:",
    ]
    for name in GROUP_ORDER:
        group = result["groups"][name]
        lines.append(
            f"  {GROUP_LABELS[name]}: total={value(group['total'])}, "
            f"distinct={value(group['distinct_identities'])}, "
            f"repeats_after_first={value(group['repeats_after_first'])}, "
            f"changed_results={value(group['changed_results'])}, "
            f"failed={value(group['failed'])}"
        )
    lines.append(
        f"Top four groups: {value(result['group_total'])} of "
        f"{value(result['tool_calls'])} calls ({value(result['group_share_percent'])}%)"
    )
    lines.extend(
        [
            f"Rereads: {value(result['rereads'])}",
            f"Repeated commands: {value(result['repeated_commands'])}",
            f"Failed calls: {value(result['failed_calls'])}",
            f"Successful retries: {value(result['successful_retries'])}",
            f"Changed revisions: {value(result['changed_revisions'])}",
            f"Status-only messages: {value(result['status_only_messages'])}",
            f"Mixed messages: {value(result['mixed_messages'])}",
            f"Narrative-only messages: {value(result['narrative_only_messages'])}",
            f"Tool-only messages: {value(result['tool_only_messages'])}",
            f"Nested sessions referenced: {value(result['nested']['referenced_sessions'])} "
            f"(notifications: {value(result['nested']['notifications'])}, "
            f"transcripts included: {result['nested']['transcripts_included']})",
            "Unavailable: "
            + (", ".join(result["unavailable"]) if result["unavailable"] else "none"),
        ]
    )
    for attempt in result.get("child_attempts", []):
        overlap = attempt["overlap"]
        lines.append(
            f"Child {attempt['session_id']} ({attempt['tool_calls']} calls), "
            f"shared with parent: read paths={value(overlap['read_paths'])}, "
            f"searches={value(overlap['searches'])}"
        )
        lines.extend("  " + line for line in format_efficiency(attempt["efficiency"]))
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("export", nargs="?", default="-", help="session export JSON or -")
    parser.add_argument("--child", type=Path, action="append", default=[],
                        help="compare a direct child export (repeat for separate attempts)")
    parser.add_argument("--json", action="store_true", help="emit JSON")
    args = parser.parse_args()
    try:
        if args.export == "-":
            data = json.load(sys.stdin)
        else:
            data = json.loads(Path(args.export).read_text(encoding="utf-8"))
        children = (json.loads(path.read_text(encoding="utf-8")) for path in args.child)
        result = analyze_export(data, children)
    except (OSError, ValueError) as error:
        print(f"session_report: {error}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(result, indent=2, sort_keys=True))
    else:
        print(format_text(result))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
