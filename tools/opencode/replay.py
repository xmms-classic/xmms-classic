#!/usr/bin/env python3
"""Deterministic OpenCode replay for background handoff, repeated reads and skills.

Runs isolated OpenCode sessions against a local mock OpenAI-compatible provider.
No network, user configuration, credentials, or player build is touched.

Usage:
  python3 tools/opencode/replay.py [--scenario NAME ...] [--json]
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PLUGINS = REPO / ".opencode" / "plugins"
TICKET = "xmms-classic-demo1: check lines 425-427. Own only xmms/fixture.c. Use graft first."
SCENARIOS = (
    "background-yield",
    "background-handoff",
    "background-failure",
    "independent-work",
    "guard-repeated-reads",
    "verification-output",
    "skill-catalog",
    "workflow-discovery",
    "worker-discovery",
    "upstream-polling",
)


def free_port() -> int:
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def tool_step(tool: str, args: dict, delay: float = 0.0) -> dict:
    return {"type": "tool", "tool": tool, "args": args, "delay": delay}


def text_step(text: str, delay: float = 0.0) -> dict:
    return {"type": "text", "text": text, "delay": delay}


class MockProvider:
    def __init__(self, port: int, project: Path, steps: list[dict]):
        self.port = port
        self.project = project
        self.steps = steps
        self.worker_steps: list[dict] = []
        self.worker_requests = 0
        self.lock = threading.Lock()
        self.agent_requests: list[dict] = []
        self.first_catalog = ""
        self.title_requests = 0
        self.errors: list[str] = []
        provider = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, fmt, *args):
                return

            def do_POST(self):
                length = int(self.headers.get("content-length", "0"))
                body = json.loads(self.rfile.read(length) or b"{}")
                messages = body.get("messages", [])
                is_title = "You name conversations" in json.dumps(messages[:2])
                if is_title:
                    with provider.lock:
                        provider.title_requests += 1
                    provider.stream_text(self, "Replay session")
                    return
                with provider.lock:
                    index = len(provider.agent_requests)
                    prompt = json.dumps(messages, ensure_ascii=False, separators=(",", ":"))
                    if index == 0:
                        provider.first_catalog = prompt.partition("<available_skills>")[2].partition(
                            "</available_skills>"
                        )[0]
                    request = {
                        "index": index,
                        "start": time.time(),
                        "message_bytes": len(prompt.encode()),
                        "workflow_copies": prompt.count("WORKFLOW_BODY_FIXTURE"),
                        "source_lines": prompt.count("fixture_source_line_"),
                    }
                    # Parent and worker requests may arrive in either order.
                    worker = bool(provider.worker_steps) and any(
                        m.get("role") == "user" and "REPLAY_WORKER" in str(m.get("content"))
                        for m in messages
                    )
                    request["worker"] = worker
                    request["handoff"] = worker and TICKET in prompt
                    steps = provider.worker_steps if worker else provider.steps
                    position = provider.worker_requests if worker else index - provider.worker_requests
                    if worker:
                        provider.worker_requests += 1
                    provider.agent_requests.append(request)
                    step = (
                        steps[position]
                        if position < len(steps)
                        else text_step("unexpected replay request")
                    )
                    if position >= len(steps):
                        provider.errors.append(f"unscripted agent request {index + 1}")
                if step.get("delay"):
                    time.sleep(step["delay"])
                if step["type"] == "tool":
                    args = json.loads(
                        json.dumps(step["args"]).replace("__PROJECT__", str(provider.project))
                    )
                    provider.stream_tool(self, index + 1, step["tool"], args)
                else:
                    provider.stream_text(self, step["text"])
                with provider.lock:
                    request["end"] = time.time()
                    request["kind"] = step["type"]

        self.server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
        self.server.daemon_threads = True
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)

    def start(self):
        self.thread.start()
        return self

    def stop(self):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join(timeout=2)

    def _begin(self, handler):
        handler.send_response(200)
        handler.send_header("Content-Type", "text/event-stream")
        handler.send_header("Cache-Control", "no-cache")
        handler.end_headers()

    def _chunk(self, handler, delta: dict, finish: str | None = None, usage: dict | None = None):
        payload = {
            "id": "chatcmpl-replay",
            "object": "chat.completion.chunk",
            "created": 1,
            "model": "mock-model",
            "choices": [{"index": 0, "delta": delta, "finish_reason": finish}],
        }
        if usage:
            payload["usage"] = usage
        handler.wfile.write(f"data: {json.dumps(payload)}\n\n".encode())
        handler.wfile.flush()

    def _done(self, handler):
        handler.wfile.write(b"data: [DONE]\n\n")
        handler.wfile.flush()

    def stream_text(self, handler, text: str):
        self._begin(handler)
        self._chunk(handler, {"role": "assistant", "content": text})
        self._chunk(
            handler,
            {},
            "stop",
            {"prompt_tokens": 1, "completion_tokens": 1, "total_tokens": 2},
        )
        self._done(handler)

    def stream_tool(self, handler, number: int, tool: str, args: dict):
        self._begin(handler)
        call_id = f"call_{number}"
        self._chunk(
            handler,
            {
                "role": "assistant",
                "tool_calls": [
                    {
                        "index": 0,
                        "id": call_id,
                        "type": "function",
                        "function": {"name": tool, "arguments": json.dumps(args)},
                    }
                ],
            },
        )
        self._chunk(handler, {}, "tool_calls")
        self._done(handler)


def git_project(project: Path) -> None:
    env = {"PATH": os.environ["PATH"], "HOME": str(project.parent / "home")}
    env.update(
        GIT_AUTHOR_DATE="2026-01-01T00:00:00Z",
        GIT_COMMITTER_DATE="2026-01-01T00:00:00Z",
        GIT_CONFIG_GLOBAL="/dev/null",
        GIT_CONFIG_SYSTEM="/dev/null",
    )
    subprocess.run(["git", "init", "-q", "-b", "main"], cwd=project, env=env, check=True)
    (project / "independent.txt").write_text("independent work\n", encoding="utf-8")
    (project / "sample-pr.md").write_text("PR body revision A\n", encoding="utf-8")
    (project / "sample-pr-title.txt").write_text("PR title\n", encoding="utf-8")
    (project / "other-a.txt").write_text("same content\n", encoding="utf-8")
    (project / "other-b.txt").write_text("same content\n", encoding="utf-8")
    subprocess.run(["git", "add", "-A"], cwd=project, env=env, check=True)
    subprocess.run(
        [
            "git",
            "-c",
            "user.name=Replay",
            "-c",
            "user.email=replay@example.invalid",
            "commit",
            "-qm",
            "replay fixture",
        ],
        cwd=project,
        env=env,
        check=True,
    )


class IsolatedEnvironment:
    def __init__(self, root: Path, project: Path, mock_port: int, with_plugin: bool):
        self.root = root
        self.project = project
        self.home = root / "home"
        self.config = root / "config" / "opencode"
        self.data = root / "data"
        self.cache = root / "cache"
        self.state = root / "state"
        for directory in (self.home, self.config, self.data, self.cache, self.state):
            directory.mkdir(parents=True, exist_ok=True)
        config = {
            "$schema": "https://opencode.ai/config.json",
            "model": "mock/mock-model",
            "update": "disable",
            "share": "disabled",
            "providers": {
                "mock": {
                    "name": "Replay Mock",
                    "env": ["MOCK_API_KEY"],
                    "package": "@opencode/ai/providers/openai-compatible",
                    "settings": {"baseURL": f"http://127.0.0.1:{mock_port}/v1"},
                    "models": {"mock-model": {"name": "Mock Model"}},
                }
            },
        }
        (self.config / "opencode.json").write_text(
            json.dumps(config, indent=2) + "\n", encoding="utf-8"
        )
        if with_plugin:
            plugins = project / ".opencode" / "plugins"
            plugins.mkdir(parents=True, exist_ok=True)
            for plugin in PLUGINS.glob("*.js"):
                shutil.copyfile(plugin, plugins / plugin.name)
        self.trace_path = root / "guard-trace.jsonl"
        self.output_dir = root / "guard-output"
        self.env = {"PATH": os.environ["PATH"]}
        self.env.update(
            HOME=str(self.home),
            XDG_CONFIG_HOME=str(root / "config"),
            XDG_DATA_HOME=str(self.data),
            XDG_CACHE_HOME=str(self.cache),
            XDG_STATE_HOME=str(self.state),
            MOCK_API_KEY="replay",
            XMMS_READ_GUARD_TRACE=str(self.trace_path),
            XMMS_READ_GUARD_OUTPUT_DIR=str(self.output_dir),
            OPENCODE_DISABLE_AUTOUPDATE="1",
        )


def run_process(
    command: list[str], cwd: Path, env: dict, timeout: float = 40.0
) -> subprocess.CompletedProcess:
    process = subprocess.Popen(
        command,
        cwd=cwd,
        env=env,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        start_new_session=True,
    )
    try:
        stdout, stderr = process.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        os.killpg(process.pid, signal.SIGTERM)
        stdout, stderr = process.communicate(timeout=5)
        raise RuntimeError(f"replay command timed out after {timeout}s") from None
    return subprocess.CompletedProcess(command, process.returncode, stdout, stderr)


def parse_events(stdout: str) -> tuple[list[dict], str | None]:
    events = []
    session_id = None
    for line in stdout.splitlines():
        line = line.strip()
        if not line:
            continue
        try:
            event = json.loads(line)
        except json.JSONDecodeError:
            continue
        events.append(event)
        if not session_id and event.get("sessionID"):
            session_id = event["sessionID"]
    return events, session_id


def read_trace(path: Path) -> list[dict]:
    if not path.exists():
        return []
    rows = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.strip():
            rows.append(json.loads(line))
    return rows


class ServerSession:
    def __init__(self, opencode: str, env: IsolatedEnvironment):
        self.opencode = opencode
        self.env = env
        self.port = free_port()
        self.process = None
        self.password = ""

    def __enter__(self):
        self.process = subprocess.Popen(
            [
                self.opencode,
                "serve",
                "--hostname",
                "127.0.0.1",
                "--port",
                str(self.port),
            ],
            cwd=self.env.project,
            env=self.env.env,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            start_new_session=True,
        )
        deadline = time.monotonic() + 10
        line = ""
        while time.monotonic() < deadline:
            line = self.process.stdout.readline()
            if not line:
                if self.process.poll() is not None:
                    raise RuntimeError("opencode serve exited before listening")
                continue
            if line.startswith("server password "):
                self.password = line.strip().split(" ", 2)[2]
                break
            if line.startswith("server listening"):
                continue
        if not self.password:
            raise RuntimeError("could not read server password")
        self.env.env["OPENCODE_PASSWORD"] = self.password
        return self

    def __exit__(self, exc_type, exc, tb):
        if self.process:
            os.killpg(self.process.pid, signal.SIGTERM)
            try:
                self.process.communicate(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(self.process.pid, signal.SIGKILL)
                self.process.communicate(timeout=5)

    def run(self, prompt: str, session_id: str | None = None) -> subprocess.CompletedProcess:
        args = [
            self.opencode,
            "run",
            "--server",
            f"http://127.0.0.1:{self.port}",
            "--format",
            "json",
        ]
        if session_id:
            args += ["--session", session_id]
        args.append(prompt)
        return run_process(args, self.env.project, self.env.env)


def sanitize(value: str, env: IsolatedEnvironment) -> str:
    value = value.replace(str(env.project), "<project>")
    value = value.replace(str(env.root), "<tmp>")
    value = value.replace(str(env.home), "<home>")
    return value


def summarize_trace(rows: list[dict], env: IsolatedEnvironment) -> list[str]:
    sessions: dict[str, str] = {}
    lines = []
    for row in rows:
        session_id = row.get("sessionID", "")
        if session_id and session_id not in sessions:
            sessions[session_id] = f"session-{len(sessions) + 1}"
        label = sessions.get(session_id, "no-session")
        event = row.get("event")
        if event == "event":
            lines.append(f"{label} observe {row.get('kind')} status={row.get('status', '-')}")
            continue
        if event == "clear":
            lines.append(f"{label} clear reason={row.get('reason')}")
            continue
        if event in {"allow", "blocked", "success", "failed", "changed"}:
            target = sanitize(str(row.get("target", "")), env)
            extra = ""
            if event == "success":
                extra = f" count={row.get('count')}"
            elif event == "blocked":
                extra = f" previous={row.get('previous')}"
            elif event == "bounded":
                extra = f" log={sanitize(str(row.get('logPath', '')), env)}"
            lines.append(f"{label} {event} {row.get('tool')} {target}{extra}")
            continue
        lines.append(f"{label} {event} {sanitize(json.dumps(row, sort_keys=True), env)}")
    return lines


def summarize_cli(events: list[dict], env: IsolatedEnvironment) -> list[str]:
    lines = []
    for event in events:
        kind = event.get("type")
        part = event.get("part") or {}
        if kind == "tool_use":
            state = part.get("state") or {}
            tool = part.get("tool")
            input_value = state.get("input") or {}
            if tool == "shell":
                target = input_value.get("command", "")
                if input_value.get("background"):
                    target += " [background]"
            elif isinstance(input_value.get("path"), str):
                target = input_value["path"]
            else:
                target = json.dumps(input_value, sort_keys=True)
            lines.append(
                f"cli tool {tool} {sanitize(target, env)} status={state.get('status')}"
            )
        elif kind == "text":
            lines.append(f"cli text {sanitize(str(part.get('text', '')), env)}")
        elif kind in {"background_wait", "step_finish"}:
            reason = part.get("reason")
            lines.append(
                f"cli {kind}" + (f" reason={reason}" if reason is not None else "")
            )
    return lines


class Case:
    def __init__(self, name: str, root: Path, opencode: str, steps: list[dict], plugin: bool):
        self.name = name
        self.root = root
        self.opencode = opencode
        self.steps = steps
        self.plugin = plugin
        self.project = root / "project"
        self.project.mkdir(parents=True)
        git_project(self.project)
        self.mock_port = free_port()
        self.env = IsolatedEnvironment(root, self.project, self.mock_port, plugin)
        self.mock = MockProvider(self.mock_port, self.project, steps)
        self.checks: list[tuple[bool, str]] = []
        self.trace_rows: list[dict] = []
        self.cli_events: list[dict] = []
        self.run_outputs: list[subprocess.CompletedProcess] = []

    def check(self, condition: bool, description: str):
        self.checks.append((bool(condition), description))

    def run_standalone(self, prompt: str):
        result = run_process(
            [self.opencode, "run", "--standalone", "--format", "json", prompt],
            self.project,
            self.env.env,
        )
        self.run_outputs.append(result)
        events, session_id = parse_events(result.stdout)
        self.cli_events.extend(events)
        self.session_id = session_id
        return result

    def run_server(self, prompts: list[str]):
        with ServerSession(self.opencode, self.env) as server:
            session_id = None
            for prompt in prompts:
                result = server.run(prompt, session_id)
                self.run_outputs.append(result)
                events, found = parse_events(result.stdout)
                self.cli_events.extend(events)
                session_id = session_id or found

    def finish(self):
        self.mock.stop()
        self.trace_rows = read_trace(self.env.trace_path)

    def result(self, *, traces: bool = True) -> dict:
        return {
            "name": self.name,
            "checks": self.checks,
            "passed": all(ok for ok, _ in self.checks) and not self.mock.errors,
            "errors": self.mock.errors,
            "agent_requests": len(self.mock.agent_requests),
            "title_requests": self.mock.title_requests,
            "returns": [r.returncode for r in self.run_outputs],
            "guard_trace": summarize_trace(self.trace_rows, self.env) if traces else [],
            "cli_trace": summarize_cli(self.cli_events, self.env) if traces else [],
        }


def scenario_background_yield(root: Path, opencode: str) -> dict:
    steps = [
        tool_step("shell", {"command": "sleep 0.4; echo finished", "background": True}),
        text_step("Launched background task; waiting."),
        text_step("Background completed."),
    ]
    case = Case("background-yield", root, opencode, steps, plugin=True)
    case.mock.start()
    try:
        result = case.run_standalone("replay background yield")
    finally:
        case.finish()
    events = case.cli_events
    texts = [e["part"]["text"] for e in events if e.get("type") == "text"]
    tool_uses = [e for e in events if e.get("type") == "tool_use"]
    case.check(result.returncode == 0, "opencode run exits zero")
    case.check(len(case.mock.agent_requests) == 3, "exactly three model requests: launch, handoff, completion")
    case.check(len(tool_uses) == 1, "no polling tool calls after background launch")
    case.check(any(e.get("type") == "background_wait" for e in events), "background_wait observed")
    case.check(
        any(
            row.get("event") == "event"
            and row.get("kind") == "experimental.job.updated"
            and row.get("status") == "completed"
            for row in case.trace_rows
        ),
        "completion event observed",
    )
    case.check(texts.count("Background completed.") == 1, "completion resumes work once")
    case.check(texts == ["Launched background task; waiting.", "Background completed."], "no extra status messages")
    return case.result()


def scenario_background_handoff(root: Path, opencode: str) -> dict:
    steps = [
        tool_step("shell", {"command": "sleep 0.15; echo finished", "background": True}),
        text_step("Launched background task; waiting.", delay=0.5),
        text_step("Resumed once."),
    ]
    case = Case("background-handoff", root, opencode, steps, plugin=True)
    case.mock.start()
    try:
        result = case.run_standalone("replay completion during handoff")
    finally:
        case.finish()
    events = case.cli_events
    texts = [e["part"]["text"] for e in events if e.get("type") == "text"]
    tool_uses = [e for e in events if e.get("type") == "tool_use"]
    case.check(result.returncode == 0, "opencode run exits zero")
    case.check(len(case.mock.agent_requests) == 3, "exactly three model requests")
    case.check(len(tool_uses) == 1, "no polling tool calls")
    case.check(texts == ["Launched background task; waiting.", "Resumed once."], "one resume during handoff")
    completed = [
        row
        for row in case.trace_rows
        if row.get("event") == "event"
        and row.get("kind") == "experimental.job.updated"
        and row.get("status") == "completed"
    ]
    case.check(len(completed) == 1, "one completion event observed")
    if len(case.mock.agent_requests) >= 2 and completed:
        handoff = case.mock.agent_requests[1]
        case.check(
            handoff["start"] * 1000 <= completed[0]["at"] <= handoff["end"] * 1000,
            "completion arrived while the handoff response was in flight",
        )
    return case.result()


def scenario_background_failure(root: Path, opencode: str) -> dict:
    steps = [
        tool_step("shell", {"command": "sleep 0.2; exit 2", "background": True}),
        text_step("Launched failing background task; waiting."),
        text_step("Background failure observed."),
    ]
    case = Case("background-failure", root, opencode, steps, plugin=True)
    case.mock.start()
    try:
        result = case.run_standalone("replay background failure")
    finally:
        case.finish()
    events = case.cli_events
    texts = [e["part"]["text"] for e in events if e.get("type") == "text"]
    tool_uses = [e for e in events if e.get("type") == "tool_use"]
    case.check(result.returncode == 0, "opencode run exits zero")
    case.check(len(case.mock.agent_requests) == 3, "exactly three model requests: launch, handoff, failure")
    case.check(len(tool_uses) == 1, "no polling tool calls after background launch")
    case.check(
        texts == ["Launched failing background task; waiting.", "Background failure observed."],
        "failure resumes work once",
    )
    case.check(
        any(
            row.get("event") == "event"
            and row.get("kind") == "experimental.job.updated"
            and row.get("status") in {"error", "completed", "cancelled"}
            for row in case.trace_rows
        ),
        "failure completion event observed",
    )
    return case.result()


def scenario_independent_work(root: Path, opencode: str) -> dict:
    steps = [
        tool_step("shell", {"command": "sleep 0.8; echo finished", "background": True}),
        tool_step("read", {"path": "__PROJECT__/independent.txt"}),
        text_step("Independent work finished; waiting."),
        text_step("Background completed."),
    ]
    case = Case("independent-work", root, opencode, steps, plugin=True)
    case.mock.start()
    try:
        result = case.run_standalone("replay independent work")
    finally:
        case.finish()
    events = case.cli_events
    texts = [e["part"]["text"] for e in events if e.get("type") == "text"]
    tool_uses = [e for e in events if e.get("type") == "tool_use"]
    case.check(result.returncode == 0, "opencode run exits zero")
    case.check(len(case.mock.agent_requests) == 4, "exactly four model requests")
    case.check(
        [e["part"]["tool"] for e in tool_uses] == ["shell", "read"],
        "independent read ran while the background task was active",
    )
    case.check(texts == ["Independent work finished; waiting.", "Background completed."], "completion resumes work once")
    read_success = next(
        (
            index
            for index, row in enumerate(case.trace_rows)
            if row.get("event") == "success" and row.get("tool") == "read"
        ),
        None,
    )
    completed_index = next(
        (
            index
            for index, row in enumerate(case.trace_rows)
            if row.get("event") == "event"
            and row.get("kind") == "experimental.job.updated"
            and row.get("status") == "completed"
        ),
        None,
    )
    case.check(
        read_success is not None
        and completed_index is not None
        and read_success < completed_index,
        "read completed before background job completion",
    )
    return case.result()


def scenario_guard(root: Path, opencode: str) -> dict:
    steps = [
        tool_step("shell", {"command": "git rev-parse --short HEAD"}),
        tool_step("shell", {"command": "git status --porcelain"}),
        tool_step("read", {"path": "__PROJECT__/sample-pr.md"}),
        tool_step("shell", {"command": "git rev-parse --short HEAD"}),
        tool_step("shell", {"command": "git status --porcelain"}),
        tool_step("read", {"path": "__PROJECT__/sample-pr.md"}),
        tool_step("shell", {"command": "sh -c 'exit 3'"}),
        tool_step("shell", {"command": "sh -c 'exit 3'"}),
        tool_step("read", {"path": "__PROJECT__/other-a.txt"}),
        tool_step("read", {"path": "__PROJECT__/other-b.txt"}),
        tool_step(
            "write",
            {
                "path": "__PROJECT__/sample-pr.md",
                "content": "PR body revision B\n",
            },
        ),
        tool_step("shell", {"command": "git rev-parse --short HEAD"}),
        tool_step("read", {"path": "__PROJECT__/sample-pr.md"}),
        tool_step("shell", {"command": "git status --porcelain"}),
        text_step("Guard checks complete."),
        tool_step("shell", {"command": "git rev-parse --short HEAD"}),
        text_step("Fresh input read allowed."),
    ]
    case = Case("guard-repeated-reads", root, opencode, steps, plugin=True)
    case.mock.start()
    try:
        result = case.run_server(["replay guard checks", "fresh input"])
    finally:
        case.finish()
    rows = case.trace_rows
    blocked = [row for row in rows if row.get("event") == "blocked"]
    texts = [e["part"]["text"] for e in case.cli_events if e.get("type") == "text"]
    case.check(all(r.returncode == 0 for r in case.run_outputs), "both prompts exit zero")
    case.check(
        texts == ["Guard checks complete.", "Fresh input read allowed."],
        "fresh user input resumes the session once",
    )
    case.check(len(case.mock.agent_requests) == len(steps), "one model request per scripted step")
    case.check(
        [row.get("tool") for row in blocked]
        == ["shell", "shell", "read"],
        "second unchanged HEAD, status and PR reads are blocked",
    )
    successes = [row for row in rows if row.get("event") == "success"]
    case.check(
        any(row.get("tool") == "read" and str(row.get("target", "")).endswith("other-a.txt") for row in successes)
        and any(row.get("tool") == "read" and str(row.get("target", "")).endswith("other-b.txt") for row in successes),
        "different targets permit reads with identical content",
    )
    failed = [row for row in rows if row.get("event") == "failed"]
    case.check(len(failed) == 2, "failed command retry is allowed twice and stays failed")
    case.check(
        any(row.get("event") == "clear" and row.get("reason") == "write-success" for row in rows),
        "successful write clears the guard state",
    )
    clears = [
        index
        for index, row in enumerate(rows)
        if row.get("event") == "clear" and row.get("reason") == "write-success"
    ]
    later = rows[clears[-1] + 1 :] if clears else []
    case.check(
        any(row.get("event") == "success" and row.get("tool") == "shell" for row in later)
        and any(
            row.get("event") == "success"
            and row.get("tool") == "read"
            and str(row.get("target", "")).endswith("sample-pr.md")
            for row in later
        ),
        "HEAD, status and changed PR reads are allowed after the relevant change",
    )
    fresh = [
        index
        for index, row in enumerate(rows)
        if row.get("event") == "clear" and row.get("reason") == "fresh-input"
    ]
    case.check(len(fresh) >= 1, "prompt hook records fresh input")
    after_fresh = rows[fresh[-1] + 1 :] if fresh else []
    case.check(
        any(
            row.get("event") == "success"
            and row.get("tool") == "shell"
            and "rev-parse" in str(row.get("target", ""))
            for row in after_fresh
        ),
        "fresh input permits a new HEAD read in the same session",
    )
    return case.result()


def scenario_verification_output(root: Path, opencode: str) -> dict:
    """Compare raw and bounded output plus repeated verification commands."""
    steps = [
        tool_step("shell", {"command": "just lint"}),
        tool_step("shell", {"command": "just lint"}),
        tool_step("write", {"path": "__PROJECT__/fixture.txt", "content": "changed\n"}),
        tool_step("shell", {"command": "just test"}),
        tool_step("shell", {"command": "just test"}),
        text_step("Verification guard complete."),
        tool_step("shell", {"command": "just lint"}),
        text_step("Fresh input verified."),
    ]
    justfile = (
        "lint:\n"
        "\t@i=0; while [ $i -lt 2400 ]; do "
        "echo \"lint line $i: xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\"; "
        "i=$((i+1)); done\n\n"
        "test:\n"
        "\t@i=0; while [ $i -lt 2000 ]; do "
        "echo \"test line $i: yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy\"; "
        "i=$((i+1)); done\n"
        "\t@echo \"FAIL playlist test: assertion failed in fixture\"\n"
        "\t@exit 1\n"
    )
    results = {}
    observed = {}
    for mode, plugin in (("control", False), ("guarded", True)):
        case = Case(f"verification-{mode}", root / mode, opencode, steps, plugin=plugin)
        (case.project / "Justfile").write_text(justfile, encoding="utf-8")
        case.mock.start()
        try:
            case.run_server(["replay verification", "fresh input"])
        finally:
            case.finish()
        requests = [r for r in case.mock.agent_requests if not r["worker"]]
        tool_uses = [e for e in case.cli_events if e.get("type") == "tool_use"]
        shell_status = [
            (e["part"]["state"].get("input", {}).get("command"), e["part"]["state"].get("status"))
            for e in tool_uses if e["part"].get("tool") == "shell"
        ]
        delta = lambda index: requests[index]["message_bytes"] - requests[index - 1]["message_bytes"]
        case.check(all(r.returncode == 0 for r in case.run_outputs), "both prompts exit zero")
        case.check(len(requests) == len(steps), "one model request per scripted step")
        bounded = [row for row in case.trace_rows if row.get("event") == "bounded"]
        blocked = [row for row in case.trace_rows if row.get("event") == "blocked"]
        if plugin:
            case.check(
                len(blocked) == 1
                and "just lint" in str(blocked[0].get("target", ""))
                and blocked[0].get("reason") == "repeat",
                "second unchanged just lint is blocked",
            )
            case.check(
                shell_status.count(("just lint", "error")) == 1
                and shell_status.count(("just lint", "completed")) == 2,
                "blocked lint fails while fresh-input lint runs",
            )
            case.check(
                shell_status.count(("just test", "completed")) == 2,
                "failed test retry runs twice after the write",
            )
            case.check(
                len(bounded) == 4
                and all(
                    Path(row["logPath"]).is_file()
                    and Path(row["logPath"]).stat().st_size > 45000
                    for row in bounded
                ),
                "large lint and failed test output capture full logs",
            )
            case.check(
                any(row.get("event") == "clear" and row.get("reason") == "write-success" for row in case.trace_rows)
                and any(row.get("event") == "clear" and row.get("reason") == "fresh-input" for row in case.trace_rows),
                "write and fresh input clear verification state",
            )
            case.check(
                delta(1) < 15000 and delta(7) < 15000 and len(requests) >= 8,
                "bounded tool results keep post-tool context growth small",
            )
        else:
            case.check(not case.trace_rows, "control run loads no guard plugin")
            case.check(
                shell_status.count(("just lint", "completed")) == 3
                and shell_status.count(("just test", "completed")) == 2,
                "control run repeats every verification command",
            )
            case.check(
                delta(1) > 45000 and delta(7) > 45000,
                "control run loads full verification output into context",
            )
        results[mode] = case
        observed[mode] = {
            "agent_requests": len(requests),
            "message_bytes": [r["message_bytes"] for r in requests],
            "post_tool_growth": [delta(1), delta(7)] if len(requests) >= 8 else [],
            "bounded_calls": len(bounded),
            "blocked_calls": len(blocked),
        }
    checks = [(ok, f"{mode}: {label}") for mode, case in results.items() for ok, label in case.checks]
    errors = [error for case in results.values() for error in case.mock.errors]
    return {
        "name": "verification-output",
        "observed": observed,
        "checks": checks,
        "passed": all(ok for ok, _ in checks) and not errors,
        "errors": errors,
        "agent_requests": sum(len(case.mock.agent_requests) for case in results.values()),
        "title_requests": sum(case.mock.title_requests for case in results.values()),
        "returns": [r.returncode for case in results.values() for r in case.run_outputs],
        "guard_trace": summarize_trace(results["guarded"].trace_rows, results["guarded"].env),
        "cli_trace": summarize_cli(results["guarded"].cli_events, results["guarded"].env),
    }


def scenario_skill_catalog(root: Path, opencode: str) -> dict:
    manual = ("report", "prototype", "wizard", "desktop-gnome")
    steps = [tool_step("skill", {"id": name}) for name in manual]
    case = Case("skill-catalog", root, opencode, [*steps, text_step("Done.")], plugin=True)
    skills = Path(".agents/skills")
    for name in ("desktop-gnome", "graft"):
        shutil.copytree(REPO / skills / name, case.project / skills / name)
    for name in ("prototype", "wizard", "research"):
        folder = case.env.home / skills / name
        folder.mkdir(parents=True)
        (folder / "SKILL.md").write_text(
            f"---\nname: {name}\ndescription: Fixture description for {name}\n---\nTest body.\n",
            encoding="utf-8",
        )
    case.mock.start()
    try:
        result = case.run_standalone("Check skill discovery and explicit access.")
    finally:
        case.finish()
    case.check(result.returncode == 0, "opencode run exits zero")
    catalog = case.mock.first_catalog
    case.check("<id>graft</id>" in catalog, "project skills remain visible")
    case.check(
        "<id>research</id>" in catalog and "Fixture description for research" not in catalog,
        "shared descriptions change before the first model request",
    )
    for name in manual:
        case.check(f"<id>{name}</id>" not in catalog, f"{name} stays out of the catalog")
    loaded = [
        e["part"]["state"]["input"]["id"] for e in case.cli_events
        if e.get("type") == "tool_use" and e["part"].get("tool") == "skill"
        and e["part"]["state"]["status"] == "completed"
    ]
    case.check(loaded == list(manual), "all four manual skills load by ID")
    return case.result()


def discovery_fixture(case: Case, mode: str) -> None:
    plugins = case.project / ".opencode/plugins"
    if not case.plugin:
        # Keep the compact catalog identical in the control runs.
        plugins.mkdir(parents=True)
        shutil.copyfile(PLUGINS / "skill-catalog.js", plugins / "skill-catalog.js")
    if mode.startswith("structured"):
        # Simulate the selected skill a V2 client sends, without loading its body.
        (plugins / "00-attachment.js").write_text(
            """export default {
              id: "replay.attachment",
              async setup(ctx) {
                await ctx.session.hook("prompt", ({ prompt }) => {
                  if (!prompt.text.startsWith("@implement-spec")) return
                  prompt.skills = [{ id: "implement-spec", name: "implement-spec" }]
                })
              }
            }""", encoding="utf-8"
        )
    if mode.endswith("-denied"):
        config = case.env.config / "opencode.json"
        settings = json.loads(config.read_text(encoding="utf-8"))
        settings["permissions"] = [
            {"action": "skill", "resource": "implement-spec", "effect": "deny"}
        ]
        config.write_text(json.dumps(settings), encoding="utf-8")
    skills = Path(".agents/skills")
    for path in (REPO / skills).glob("*/SKILL.md"):
        dest = case.project / path.relative_to(REPO)
        dest.parent.mkdir(parents=True)
        shutil.copyfile(path, dest)
    with (case.project / skills / "implement-spec/SKILL.md").open("a", encoding="utf-8") as skill:
        skill.write("\nWORKFLOW_BODY_FIXTURE\n")
    source = case.project / "xmms/fixture.c"
    (case.project / "ticket.md").write_text(TICKET, encoding="utf-8")
    source.parent.mkdir()
    source.write_text(
        "".join(f"int fixture_source_line_{i:03};\n" for i in range(450)), encoding="utf-8"
    )


def scenario_discovery(root: Path, opencode: str) -> dict:
    """Compare the same scripted calls with the catalog alone and all plugins."""
    prompt = "@implement-spec xmms-classic-demo1 xmms-classic-demo2 xmms-classic-demo3"
    steps = [
        tool_step("read", {"path": "__PROJECT__/ticket.md"}),
        tool_step("shell", {"command": "cat xmms/fixture.c; sed -n '1,400p' xmms/fixture.c"}),
        tool_step("shell", {"command": "sed -n '100,420p' xmms/fixture.c"}),
        tool_step("read", {"path": "__PROJECT__/xmms/fixture.c", "offset": 425, "limit": 3}),
        tool_step("subagent", {
            "agent": "general", "description": "Check synthetic ticket",
            "prompt": f"REPLAY_WORKER: {TICKET}",
        }),
        text_step("Delegated."),
        text_step("Done."),
    ]
    delegation = next(i for i, step in enumerate(steps) if step.get("tool") == "subagent")
    checks, errors, returns = [], [], []
    observed = {}
    requests = titles = 0
    modes = (
        ("plain-control", 0), ("structured-control", 1),
        ("plain", 1), ("structured", 1), ("plain-denied", 0), ("structured-denied", 0),
        ("discussion", 0),
    )
    for index, (mode, copies) in enumerate(modes):
        script = steps if copies or mode == "plain-control" else steps[-1:]
        # Equal-length fixture paths keep serialized message sizes comparable.
        case = Case(mode, root / str(index), opencode, script, plugin=not mode.endswith("-control"))
        discovery_fixture(case, mode)
        if len(script) > 1:
            case.mock.worker_steps = [text_step("Checked.")]
        case.mock.start()
        try:
            result = case.run_standalone(
                "Explain the `@implement-spec` syntax." if mode == "discussion" else prompt
            )
        finally:
            case.finish()
        rows = [r for r in case.mock.agent_requests if not r["worker"]]
        workers = [r for r in case.mock.agent_requests if r["worker"]]
        requests += len(case.mock.agent_requests)
        titles += case.mock.title_requests
        returns.append(result.returncode)
        errors.extend(case.mock.errors)
        if mode.endswith("-denied"):
            case.check(result.returncode == 1 and not case.mock.agent_requests, "denial stops model dispatch")
        else:
            # A quick worker can complete before the parent yields.
            minimum = len(script) - int(bool(workers))
            case.check(result.returncode == 0 and len(rows) >= minimum, "ran through completion")
            case.check(rows and all(r["workflow_copies"] == copies for r in rows),
                       f"{copies} workflow copies from the first request through the last")
            case.check("<id>implement-spec</id>" not in case.mock.first_catalog,
                       "workflow stays manual")
        if len(script) > 1:
            case.check(len(workers) == 1 and workers[0]["handoff"]
                       and not workers[0]["workflow_copies"] and not workers[0]["source_lines"],
                       "worker receives ticket, ownership and constraints without parent source")
            case.check(len(rows) > delegation and
                       rows[delegation]["source_lines"] - rows[delegation - 1]["source_lines"] == 3,
                       "narrow read supplies three lines before delegation")
        checks.extend((ok, f"{mode}: {label}") for ok, label in case.checks)
        # Never include messages, fixture content, tool arguments or session IDs.
        observed[mode] = {
            key: [r[key] for r in rows] for key in ("message_bytes", "workflow_copies", "source_lines")
        }
        if len(rows) > delegation:
            observed[mode]["delegation_bytes"] = rows[delegation]["message_bytes"]
    for mode in ("plain", "structured"):
        control = observed[f"{mode}-control"]
        guarded = observed[mode]
        checks.append((
            min(len(control["source_lines"]), len(guarded["source_lines"])) > delegation
            and control["source_lines"][delegation] > 1000
            and guarded["source_lines"][delegation] == 3
            and guarded["delegation_bytes"] < control["delegation_bytes"],
            f"{mode}: fewer source lines and message bytes at delegation",
        ))
    return {
        "name": "workflow-discovery", "observed": observed, "checks": checks,
        "passed": all(ok for ok, _ in checks) and not errors, "errors": errors,
        "agent_requests": requests, "title_requests": titles, "returns": returns,
        "guard_trace": [], "cli_trace": [],
    }


def scenario_worker_discovery(root: Path, opencode: str) -> dict:
    steps = [
        tool_step("subagent", {
            "agent": "general", "description": "Inspect synthetic source",
            "prompt": "REPLAY_WORKER: Inspect the fixture.",
        }),
        text_step("Delegated."),
        text_step("Done."),
    ]
    case = Case("worker-discovery", root, opencode, steps, plugin=True)
    discovery_fixture(case, "plain")
    # Simulate an unindexed file without touching a developer's source graph.
    stub = case.env.home / "graft"
    stub.write_text("#!/bin/sh\necho 'File not indexed' >&2\nexit 1\n", encoding="utf-8")
    stub.chmod(0o700)
    case.env.env["PATH"] = f"{stub.parent}{os.pathsep}{case.env.env['PATH']}"
    case.mock.worker_steps = [
        tool_step("shell", {"command": "cat xmms/fixture.c; sed -n '1,400p' xmms/fixture.c"}),
        tool_step("shell", {"command": "graft skeleton xmms/fixture.c"}),
        tool_step("shell", {"command": "sed -n '1,300p' xmms/fixture.c"}),
        tool_step("shell", {"command": "sed -n '51,350p' xmms/fixture.c"}),
        tool_step("read", {"path": "__PROJECT__/xmms/fixture.c", "offset": 425, "limit": 3}),
        text_step("Checked."),
    ]
    case.mock.start()
    try:
        result = case.run_standalone("@implement-spec xmms-classic-demo1")
    finally:
        case.finish()
    worker = [r for r in case.mock.agent_requests if r["worker"]]
    case.check(result.returncode == 0, "handoff exits zero")
    case.check([r["source_lines"] for r in worker] == [0, 0, 0, 300, 300, 303],
               "worker skips the dump, falls back after graft, avoids overlap and reads three lines")
    case.check(all(r["workflow_copies"] == 0 for r in worker),
               "worker does not inherit the parent workflow")
    summary = case.result(traces=False)
    summary["observed"] = {"worker_source_lines": [r["source_lines"] for r in worker]}
    return summary


def scenario_upstream_polling(root: Path, opencode: str) -> dict:
    steps = [
        tool_step("shell", {"command": "sleep 2.5; echo finished", "background": True}),
        tool_step("shell", {"command": "git rev-parse --short HEAD"}),
        tool_step("shell", {"command": "git status --porcelain"}),
        tool_step("read", {"path": "__PROJECT__/sample-pr.md"}),
        tool_step("shell", {"command": "git rev-parse --short HEAD"}),
        tool_step("shell", {"command": "git status --porcelain"}),
        tool_step("read", {"path": "__PROJECT__/sample-pr.md"}),
        text_step("Polling finished."),
        text_step("Background completed."),
    ]
    case = Case("upstream-polling", root, opencode, steps, plugin=False)
    case.mock.start()
    try:
        result = case.run_standalone("replay polling after background launch")
    finally:
        case.finish()
    events = case.cli_events
    tool_uses = [e for e in events if e.get("type") == "tool_use"]
    texts = [e["part"]["text"] for e in events if e.get("type") == "text"]
    case.check(result.returncode == 0, "opencode run exits zero")
    case.check(len(case.mock.agent_requests) == 9, "no-guard replay makes nine model requests")
    case.check(len(tool_uses) == 7, "no-guard replay executes all six polls plus background launch")
    case.check(texts == ["Polling finished.", "Background completed."], "completion still resumes once")
    result_data = case.result()
    result_data["observed"] = {
        "agent_requests": len(case.mock.agent_requests),
        "tool_calls": len(tool_uses),
        "poll_calls": len(tool_uses) - 1,
        "model_requests_without_completion": 8,
    }
    return result_data


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--scenario", action="append", choices=SCENARIOS)
    parser.add_argument("--opencode", default=shutil.which("opencode") or "opencode")
    parser.add_argument("--json", action="store_true", help="print JSON results")
    parser.add_argument("--keep", action="store_true", help="keep temporary directories")
    args = parser.parse_args()
    selected = args.scenario or list(SCENARIOS)
    opencode = args.opencode
    if not Path(opencode).exists() and shutil.which(opencode) is None:
        print(f"opencode executable not found: {opencode}", file=sys.stderr)
        return 2
    version = subprocess.run(
        [opencode, "--version"], text=True, capture_output=True, check=True
    ).stdout.strip()
    runners = {
        "background-yield": scenario_background_yield,
        "background-handoff": scenario_background_handoff,
        "background-failure": scenario_background_failure,
        "independent-work": scenario_independent_work,
        "guard-repeated-reads": scenario_guard,
        "verification-output": scenario_verification_output,
        "skill-catalog": scenario_skill_catalog,
        "workflow-discovery": scenario_discovery,
        "worker-discovery": scenario_worker_discovery,
        "upstream-polling": scenario_upstream_polling,
    }
    results = []
    temp_dirs = []
    try:
        for name in selected:
            root = Path(tempfile.mkdtemp(prefix=f"oc-replay-{name}-", dir="/tmp/opencode"))
            temp_dirs.append(root)
            results.append(runners[name](root, opencode))
    finally:
        if not args.keep:
            for root in temp_dirs:
                shutil.rmtree(root, ignore_errors=True)
    if args.json:
        print(json.dumps({"opencode": version, "scenarios": results}, indent=2, sort_keys=True))
    else:
        print(version if version.lower().startswith("opencode") else f"opencode {version}")
        for result in results:
            status = "PASS" if result["passed"] else "FAIL"
            print(f"\n## {result['name']}: {status}")
            print(
                f"model_requests={result['agent_requests']} "
                f"title_requests={result['title_requests']} "
                f"runs={result['returns']}"
            )
            for ok, description in result["checks"]:
                print(f"  [{'ok' if ok else 'FAIL'}] {description}")
            if result["errors"]:
                print(f"  errors: {result['errors']}")
            if "observed" in result:
                print(f"  observed: {json.dumps(result['observed'])}")
            if result["guard_trace"]:
                print("  guard trace:")
                for line in result["guard_trace"]:
                    print(f"    {line}")
            print("  call trace:")
            for line in result["cli_trace"]:
                print(f"    {line}")
    return 0 if all(r["passed"] for r in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
