import assert from "node:assert/strict";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";

delete process.env.XMMS_READ_GUARD_TRACE;
process.env.XMMS_READ_GUARD_LIMIT = "1";
process.env.XMMS_READ_GUARD_OUTPUT_LIMIT = "1200";
const { default: guard } = await import("../../.opencode/plugins/repeated-read-guard.js");

const ask = 'graft ask "How does playback start?" --source';
const source = "xmms/play.c";
const repeatVerification = /Repeated unchanged verification command blocked/;

async function fixture(t) {
  const root = mkdtempSync(join(tmpdir(), "xmms-output-"));
  const previousOutputDir = process.env.XMMS_READ_GUARD_OUTPUT_DIR;
  process.env.XMMS_READ_GUARD_OUTPUT_DIR = join(root, "captured");
  t.after(() => {
    if (previousOutputDir === undefined) delete process.env.XMMS_READ_GUARD_OUTPUT_DIR;
    else process.env.XMMS_READ_GUARD_OUTPUT_DIR = previousOutputDir;
    rmSync(root, { recursive: true });
  });
  const hooks = {};
  const register = (name, callback) => { hooks[name] = callback; };
  let emit;
  const stop = await guard.setup({
    location: { directory: root },
    tool: { hook: register },
    session: { hook: register },
    event: {
      subscribe: () => ({
        [Symbol.asyncIterator]() { return this; },
        next: () => new Promise((resolve) => { emit = (value) => resolve({ value }); }),
      }),
    },
  });
  t.after(stop);
  let id = 0;
  function session(sessionID) {
    function begin(tool, input) {
      const event = { sessionID, id: ++id, tool, input };
      const before = structuredClone(event);
      try {
        hooks["execute.before"](event);
      } finally {
        assert.deepEqual(event, before);
      }
      return (options = {}) => {
        const status = options.status ?? "completed";
        let result = options.result;
        if (!result) {
          const metadata = { ...(options.metadata ?? {}) };
          if (options.exit !== undefined) metadata.exit = options.exit;
          result = { metadata };
          if (options.content !== undefined) {
            result.content = typeof options.content === "string"
              ? [{ type: "text", text: options.content }]
              : options.content;
          }
          if (options.output !== undefined) result.output = options.output;
        }
        const completed = { ...event, status, result };
        hooks["execute.after"](completed);
        return completed.result;
      };
    }
    function shell(command, options = {}, workdir) {
      return begin("shell", { command, workdir })(options);
    }
    function read(offset, limit, path = source, result) {
      return begin("read", { path, offset, limit })(result);
    }
    return {
      begin,
      shell,
      read,
      prompt: () => hooks.prompt({ sessionID }),
    };
  }
  return {
    ...session("parent"),
    root,
    session,
    notify: async (event) => {
      emit(event);
      await new Promise((resolve) => setTimeout(resolve, 0));
    },
  };
}

function textOf(result) {
  return (result.content ?? [])
    .filter((item) => item?.type === "text")
    .map((item) => item.text)
    .join("\n");
}

test("bounds an 18k-token just lint output into an actionable summary with full captured log", async (t) => {
  const parent = await fixture(t);
  const lines = Array.from({ length: 2600 }, (_, index) =>
    `lint line ${index + 1}: ` + "x".repeat(28));
  lines[1300] = "xmms/fixture.c:10:5: error: broken invariant";
  const big = `${lines.join("\n")}\n`;
  assert.ok(big.length > 70000, "fixture resembles the observed large lint step");

  const result = parent.shell("just lint", {
    content: [{ type: "text", text: big }],
    exit: 0,
  });
  const output = textOf(result);
  assert.ok(output.length < big.length);
  assert.ok(output.length < 2000, "bounded summary stays small");
  assert.match(output, /\[xmms output guard\] Large verification output/);
  assert.match(output, /Exit status: 0/);
  assert.match(output, /Full log: \//);
  assert.match(output, /Inspect: sed -n '1,160p' .*grep -n -E .*tail -n 100/);
  assert.match(output, /--- output head ---/);
  assert.match(output, /--- notable omitted lines ---/);
  assert.match(output, /broken invariant/);
  assert.match(output, /--- output tail ---/);
  assert.match(output, /lint line 2600/);
  assert.doesNotMatch(output, /lint line 1300/);

  const guardMeta = result.metadata.xmmsOutputGuard;
  assert.equal(guardMeta.limit, 1200);
  assert.equal(guardMeta.originalChars, big.length);
  assert.ok(guardMeta.shownChars < big.length);
  assert.equal(existsSync(guardMeta.logPath), true);
  assert.equal(readFileSync(guardMeta.logPath, "utf8"), big);
  assert.equal(result.metadata.exit, 0);
  assert.equal(result.metadata.truncated, undefined);

  assert.throws(
    () => parent.shell("just lint"),
    (error) => repeatVerification.test(error.message) &&
      error.message.includes(guardMeta.logPath) &&
      /Edit files, change the command, or wait for fresh user input/.test(error.message),
  );
});

test("bounds large failed verification output without hiding the failure and allows retries", async (t) => {
  const parent = await fixture(t);
  const lines = Array.from({ length: 1200 }, (_, index) =>
    `test line ${index + 1}: ` + "y".repeat(24));
  lines[600] = "FAIL playlist test: assertion failed in fixture";
  const failedOutput = lines.join("\n");
  const first = parent.shell("just test playlist", { content: failedOutput, exit: 1 });
  const summary = textOf(first);
  assert.match(summary, /Exit status: 1/);
  assert.match(summary, /FAIL playlist test/);
  const logPath = first.metadata.xmmsOutputGuard.logPath;
  assert.equal(readFileSync(logPath, "utf8"), failedOutput);
  assert.equal(first.metadata.exit, 1);

  const retry = parent.shell("just test playlist", { content: failedOutput, exit: 1 });
  assert.equal(textOf(retry).includes("Exit status: 1"), true);

  parent.shell("just test playlist", { content: "all passed\n", exit: 0 });
  assert.throws(() => parent.shell("just test playlist"), repeatVerification);
});

test("tracks recognized verification commands and allows pure chains only", async (t) => {
  const parent = await fixture(t);
  for (const command of [
    "just lint",
    "just test playlist",
    "just test-suite pr",
    "just build debug",
    "tools/ci-wait.sh --pr 319",
    "sh tools/ci-wait.sh --pr 319",
    "timeout 300 tools/ci-wait.sh --pr 319",
    "python3 tools/run-quality.py lint",
    "meson test -C build",
    "node --test tools/opencode/test-example.mjs",
    "XMMS_PROFILE=debug just lint",
  ]) {
    parent.shell(command, { content: "ok\n", exit: 0 });
    assert.throws(() => parent.shell(command), repeatVerification, command);
    parent.prompt();
  }
  parent.shell("just lint && echo done", { content: "ok\n", exit: 0 });
  assert.throws(() => parent.shell("just lint && echo done"), repeatVerification, "pure chain");
});

test("allows different inputs, failed CI waits, mixed side effects and non-verification commands", async (t) => {
  const parent = await fixture(t);
  parent.shell("just test playlist", { content: "ok\n" });
  parent.shell("just test playlist-debug", { content: "ok\n" });
  assert.throws(() => parent.shell("just test playlist"), repeatVerification);
  parent.shell("just test playlist", { content: "different workdir\n" }, "build");
  parent.prompt();

  parent.shell("tools/ci-wait.sh --pr 319", { content: "timeout\n", exit: 2 });
  parent.shell("tools/ci-wait.sh --pr 319", { content: "timeout again\n", exit: 2 });
  parent.shell("tools/ci-wait.sh --pr 319", { content: "passed\n", exit: 0 });
  assert.throws(() => parent.shell("tools/ci-wait.sh --pr 319"), repeatVerification);
  parent.shell("tools/ci-wait.sh --pr 320", { content: "passed\n", exit: 0 });
  parent.shell("tools/ci-wait.sh --help", { content: "usage\n", exit: 0 });
  parent.shell("tools/ci-wait.sh --help", { content: "usage\n", exit: 0 });
  parent.prompt();

  for (const command of [
    "just lint && touch stamp",
    "just lint; just test playlist && touch stamp",
    "just lint || true",
    "just lint | tail -20",
    "just lint > out.log",
    "just format",
    "just setup",
  ]) {
    parent.shell(command, { content: "ok\n" });
    parent.shell(command, { content: "ok\n" });
  }
  const big = "x".repeat(5000);
  const cat = parent.shell("cat README.md", { content: big });
  assert.equal(textOf(cat), big, "non-verification output stays untouched");
});

test("verification success clears read history but keeps verification repeat state", async (t) => {
  const parent = await fixture(t);
  parent.shell(ask);
  parent.read(1, 300);
  parent.shell("just build", { content: "built\n", exit: 0 });
  parent.read(1, 300);
  assert.throws(() => parent.shell("just build"), repeatVerification);

  parent.prompt();
  parent.shell(ask);
  parent.shell("just lint", { content: "ok\n", exit: 0 });
  parent.shell("just test playlist", { content: "ok\n", exit: 0 });
  assert.throws(() => parent.shell("just lint"), repeatVerification,
    "another verification command does not reset the repeat state");

  const file = join(parent.root, "changed.c");
  writeFileSync(file, "one\n");
  parent.begin("write", { path: file })({ content: "written", exit: 0 });
  parent.shell("just lint", { content: "ok\n", exit: 0 });
  assert.throws(() => parent.shell("just lint"), repeatVerification);

  parent.shell("touch stamp", { content: "touched\n", exit: 0 });
  parent.shell("just lint", { content: "ok\n", exit: 0 });
  assert.throws(() => parent.shell("just lint"), repeatVerification);

  parent.prompt();
  parent.shell("just lint", { content: "ok\n", exit: 0 });
});

test("pending, failed, background, synthetic and session-local verification state", async (t) => {
  const parent = await fixture(t);
  const worker = parent.session("child");
  const first = parent.begin("shell", { command: "just lint" });
  assert.throws(() => parent.shell("just lint"), repeatVerification);
  first({ status: "error" });
  parent.shell("just lint", { content: "ok\n", exit: 0 });
  assert.throws(() => parent.shell("just lint"), repeatVerification);
  worker.shell("just lint", { content: "ok\n", exit: 0 });
  assert.throws(() => worker.shell("just lint"), repeatVerification);
  parent.prompt();
  worker.prompt();

  parent.shell("just lint", { content: "ok\n", exit: 0 });
  const job = (status) => parent.notify({
    type: "experimental.job.updated",
    data: { info: { sessionID: "parent", id: "job-1", status } },
  });
  await job("running");
  await job("completed");
  parent.shell("just lint", { content: "ok\n", exit: 0 });
  assert.throws(() => parent.shell("just lint"), repeatVerification);

  await parent.notify({ type: "session.synthetic", data: { sessionID: "parent" } });
  parent.shell("just lint", { content: "ok\n", exit: 0 });
  const child = parent.session("child");
  child.shell("just lint", { content: "ok\n", exit: 0 });
  child.prompt();
  parent.prompt();
});
