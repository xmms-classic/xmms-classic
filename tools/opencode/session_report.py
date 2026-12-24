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
import sys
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


def result_digest(state: dict) -> tuple[str | None, bool]:
    content = state.get("content")
    if not isinstance(content, list) or not content:
        return None, True
    texts = []
    for part in content:
        if not isinstance(part, dict):
            return None, True
        text = part.get("text")
        if not isinstance(text, str) or is_redacted(text):
            return None, True
        texts.append(text)
    metadata = state.get("metadata")
    exit_code = metadata.get("exit") if isinstance(metadata, dict) else None
    return hashlib.sha256(json.dumps([texts, exit_code]).encode()).hexdigest(), False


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


def analyze_export(export: dict) -> dict:
    info = export.get("info") if isinstance(export.get("info"), dict) else {}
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
        if not isinstance(message, dict):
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
            unavailable.add("assistant message content missing")
            content = []
        tools = []
        texts = []
        message_text_parts = 0
        for part in content:
            if not isinstance(part, dict):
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

        for tool in tools:
            tool_calls += 1
            name = tool.get("name")
            state = tool.get("state") if isinstance(tool.get("state"), dict) else {}
            state_input = state.get("input") if isinstance(state.get("input"), dict) else {}
            status = state.get("status")
            metadata = state.get("metadata") if isinstance(state.get("metadata"), dict) else {}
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
                if not isinstance(command, str) or is_redacted(command):
                    command_grouping_available = False
                else:
                    group = shell_group(command)
                    target_key = (
                        "shell",
                        normalize_command(command),
                        state_input.get("workdir", ""),
                    )
            elif name == "read":
                path = state_input.get("path")
                if not isinstance(path, str) or is_redacted(path):
                    command_grouping_available = False
                else:
                    group = read_group(path)
                    target_key = (
                        "read",
                        path,
                        state_input.get("offset"),
                        state_input.get("limit"),
                    )
            if group:
                groups[group]["total"] += 1

            digest = None
            digest_missing = False
            if not failed:
                digest, digest_missing = result_digest(state)
                if digest_missing:
                    identity_available = False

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

    tokens = info.get("tokens") if isinstance(info.get("tokens"), dict) else {}
    output_tokens = tokens.get("output")
    if not isinstance(output_tokens, int) or isinstance(output_tokens, bool):
        output_tokens = None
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
        "session_id": info.get("id"),
        "boundary": "top-level export only; nested child transcripts excluded",
        "assistant_messages": assistant_messages,
        "tool_calls": tool_calls,
        "text_parts": text_parts,
        "output_tokens": output_tokens,
        "output_tokens_source": "info.tokens.output",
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
    return result


def format_text(result: dict) -> str:
    def value(item):
        return "unavailable" if item is None else str(item)

    lines = [
        f"Session report: {result['session_id'] or 'unavailable'}",
        f"Boundary: {result['boundary']}",
        f"Assistant messages: {value(result['assistant_messages'])}",
        f"Tool calls: {value(result['tool_calls'])}",
        f"Text parts: {value(result['text_parts'])}",
        f"Output tokens: {value(result['output_tokens'])} ({result['output_tokens_source']})",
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
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("export", nargs="?", default="-", help="session export JSON or -")
    parser.add_argument("--json", action="store_true", help="emit JSON")
    args = parser.parse_args()
    try:
        if args.export == "-":
            data = json.load(sys.stdin)
        else:
            data = json.loads(Path(args.export).read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        print(f"session_report: {error}", file=sys.stderr)
        return 2
    result = analyze_export(data)
    if args.json:
        print(json.dumps(result, indent=2, sort_keys=True))
    else:
        print(format_text(result))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
