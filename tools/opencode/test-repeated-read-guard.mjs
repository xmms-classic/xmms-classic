import assert from "node:assert/strict";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";

delete process.env.XMMS_READ_GUARD_TRACE;
process.env.XMMS_READ_GUARD_LIMIT = "1";
const { default: guard } = await import("../../.opencode/plugins/repeated-read-guard.js");

const ask = 'graft ask "How does playback start?" --source';
const source = "xmms/play.c";
const broad = /graft ask ".+" --source/;
const overlap = /overlap.*lines/i;
const repeat = /repeated unchanged/;

async function fixture(t) {
  const root = mkdtempSync(join(tmpdir(), "xmms-read-"));
  t.after(() => rmSync(root, { recursive: true }));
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
    function start(tool, input) {
      const event = { sessionID, id: ++id, tool, input };
      const before = structuredClone(event);
      try {
        hooks["execute.before"](event);
      } finally {
        assert.deepEqual(event, before);
      }
      return ({ status = "completed", ...metadata } = {}) =>
        hooks["execute.after"]({ ...event, status, result: { metadata } });
    }
    return {
      start,
      shell: (command, result, workdir) => start("shell", { command, workdir })(result),
      read: (offset, limit, path = source, result) => start("read", { path, offset, limit })(result),
      prompt: () => hooks.prompt({ sessionID }),
    };
  }
  return { ...session("parent"), root, session, notify: async (event) => { emit(event); } };
}

test("redirects broad source discovery in the coordinator and each worker independently", async (t) => {
  const parent = await fixture(t);
  const worker = parent.session("child");
  for (const command of [
    "cat xmms/play.c",
    "cat xmms/*.h",
    "sed -n '1,350p' xmms/play.c",
    "sed -ne '1,350p' xmms/play.c",
    "nl -ba xmms/play.c | sed -n '10,510p'",
    "cat xmms/play.c | head -n 400",
    "head -n 500 xmms/play.c",
    "tail -n +1 xmms/play.c",
    "tail -300 xmms/play.c",
    "grep -rn 'start' xmms",
    "grep -n start xmms/*.c",
    "rg --files -g '*.c' | head",
    "rg -n 'play|stop' xmms/ | head -60",
    "git grep -n 'play.*start' -- '*.c'",
    "find . -name '*.c' -print",
    "ls -R xmms",
    "cat README.md; echo '---'; cat xmms/play.c",
    "git status && sed -n '1,90p' xmms/a.c && sed -n '1,100p' xmms/b.c",
    "cd xmms && cat play.c\ncat playlist.h",
    "cat xmms/play.c | grep play || true",
    "cat xmms/play.c; cat xmms/play.h 2>/dev/null",
  ]) assert.throws(() => parent.shell(command), broad, command);
  assert.throws(() => parent.read(), broad);
  assert.throws(() => parent.start("glob", { pattern: "**/*.c" }), broad);
  assert.throws(() => parent.start("grep", { pattern: ".*", include: "*.h" }), broad);
  parent.shell(ask);
  parent.read();
  assert.throws(() => worker.read(), broad);
  worker.shell("graft skeleton xmms/play.c");
  worker.read();
  worker.prompt();
  assert.throws(() => worker.read(), broad);
  assert.throws(() => parent.read(), repeat);
});

test("known targets, metadata, docs, diagnostics and unrelated paths stay available", async (t) => {
  const { start, shell, read, root } = await fixture(t);
  read(25, 60);
  read(1, 300, "docs/example.c");
  read(1, 500, "../another/project.c");
  read(1, 500, "meson.build");
  start("grep", { pattern: "play_start", path: "xmms" })();
  start("grep", { pattern: ".*", path: source })();
  start("glob", { pattern: "**/*.md" })();
  start("glob", { pattern: "**/play.c" })();
  for (const command of [
    "cat AGENTS.md docs/TESTING.md",
    "grep -R 'play' docs/",
    "grep -R --include='*.md' play .",
    "rg --files -g '*.md'",
    "find docs -name '*.md'",
    "find . -name '*.md'",
    "git diff -- xmms/play.c",
    "sed -n '30,45p' xmms/play.c",
    "grep -n 'start;stop' xmms/play.c",
    "cat xmms/play.c | head -30",
    "head -n 25 xmms/play.c",
    "tail -25 xmms/play.c",
    "nl -ba xmms/play.c | sed -n '20,50p'",
    "cat build/debug/meson-logs/testlog.txt",
    "cat ../another/project.c",
  ]) shell(command);
  shell("cat xmms/play.c", {}, join(root, ".."));
  assert.throws(() => shell("cat xmms/play.c"), broad);
});

test("leaves mutations, ambiguous syntax and mixed commands intact", async (t) => {
  const { shell } = await fixture(t);
  for (const command of [
    "just build && cat xmms/a.c",
    "cat xmms/a.c; just test playlist",
    "cat xmms/a.c > copy.c",
    "cat xmms/a.c | tee out.c",
    "cat xmms/a.c && sed -i 's/a/b/' xmms/b.c",
    "sed -n '1,500p;w copy' xmms/a.c",
    "find . -name '*.c' -exec touch {} +",
    "find . -name '*.c' -delete",
    "rg --pre formatter token xmms",
    "git grep --open-files-in-pager=formatter token",
    "cat xmms/a.c; printf -vresult %s hello",
    'cat xmms/a.c "$(touch stamp)"',
    "cat <<'EOF' >script\ncat xmms/a.c\nEOF",
    "cat xmms/a.c & wait",
    "cat xmms/a.c; false || touch stamp",
  ]) {
    shell(command);
    shell(command);
  }
});

test("a finished graft query opens fallback, including missing CLI and unindexed files", async (t) => {
  const { shell, start, prompt, read } = await fixture(t);
  shell("echo 'graft ask foo --source'");
  shell("graft --version");
  shell("graft ask");
  assert.throws(() => read(), broad);
  const done = start("shell", { command: ask });
  assert.throws(() => read(), broad);
  done({ exit: 127 });
  read();
  prompt();
  shell("graft grep play_start", { exit: 1 });
  shell("cat xmms/play.c; cat xmms/play.h");
  prompt();
  shell("graft skeleton xmms/play.c", { status: "error" });
  read(1, 400);
});

test("detects large shifted reads across tools and suggests the missing range", async (t) => {
  const { shell, read, root } = await fixture(t);
  shell(ask);
  read(1, 300);
  shell("git status");
  assert.throws(() => shell("echo '---'; sed -n '51,350p' ./xmms/play.c"), /301.*350/);
  assert.throws(() => read(101, 250, join(root, source)), overlap);
  assert.throws(() => shell("cat xmms/play.c"), /301.*end/);
  read(115, 15);
  read(290, 300);
  read(1, 300, "xmms/other.c");
  shell("sed -n '1,300p' xmms/next.c && cat README.md");
  assert.throws(() => read(2, 299, "xmms/next.c"), overlap);
  shell("cat xmms/whole.c; cat xmms/whole.h");
  assert.throws(() => shell("cat xmms/whole.h && cat xmms/whole.c"), overlap);
});

test("changing the shell wrapper does not reopen a large read", async (t) => {
  const { shell, read } = await fixture(t);
  shell(ask);
  shell("cat xmms/play.c");
  shell("grep play_start xmms/play.c");
  assert.throws(() => shell("echo before; sed -n '20,300p' xmms/play.c"), overlap);
  assert.throws(() => read(1, 400), overlap);
  shell("cat xmms/play.c && touch stamp");
  read(1, 400);
});

test("pending, failed and truncated reads never poison later requests", async (t) => {
  const { shell, read, start, prompt } = await fixture(t);
  shell(ask);
  const fail = start("read", { path: source, offset: 1, limit: 300 });
  assert.throws(() => read(2, 300), overlap);
  fail({ status: "error" });
  read(1, 300, source, { truncated: true });
  read(75, 250);
  const stale = start("read", { path: "xmms/next.c", limit: 300 });
  const lateShell = start("shell", { command: "cat xmms/old.c" });
  prompt();
  stale();
  shell(ask);
  read(1, 300, "xmms/next.c");
  lateShell();
  assert.throws(() => read(1, 300, "xmms/next.c"), repeat);
});

test("successful chains can skip conditional source reads", async (t) => {
  const { shell, read } = await fixture(t);
  shell(ask);
  shell("grep -q absent README.md && cat xmms/play.c; true");
  read(1, 300);
});

test("read-only metadata preserves history and chains cannot repeat large ranges", async (t) => {
  const { shell } = await fixture(t);
  shell(ask);
  assert.throws(() => shell("cat xmms/play.c; sed -n '1,400p' xmms/play.c"), overlap);
  shell("head -n 300 xmms/play.c");
  for (const command of ["bd --readonly show ticket --short",
    "bd --readonly show ticket --json | jq -c '.[]'", "git diff --stat"]) {
    shell(command);
    assert.throws(() => shell("sed -n '50,350p' xmms/play.c"), overlap);
  }
  shell("tail -n +301 xmms/play.c");
});

test("file changes and successful mutations allow a fresh read", async (t) => {
  const { root, shell, start, read } = await fixture(t);
  const file = join(root, "play.c");
  writeFileSync(file, "one\n");
  shell(ask);
  shell("sed -n '1,300p' play.c");
  assert.throws(() => read(1, 300, file), overlap);
  writeFileSync(file, "revision two\n");
  read(1, 300, file);
  start("edit", { path: file })({ status: "error" });
  assert.throws(() => read(1, 300, file), repeat);
  for (const tool of ["write", "edit", "patch"]) {
    start(tool, { path: file })();
    read(1, 300, file);
  }
  shell("just build");
  read(1, 300, file);
});

test("#318: exact probes, retry, fresh input and background resets remain session-local", async (t) => {
  const { shell, start, read, prompt, notify } = await fixture(t);
  const head = "git rev-parse --short HEAD";
  const done = start("shell", { command: head });
  assert.throws(() => shell(head), repeat);
  done({ exit: 1 });
  shell(head);
  shell("git status --porcelain");
  shell("git status && git rev-parse HEAD");
  read(undefined, undefined, "sample-pr.md");
  assert.throws(() => shell(head), repeat);
  assert.throws(() => shell("git status --porcelain"), repeat);
  assert.throws(() => shell("git status && git rev-parse HEAD"), repeat);
  assert.throws(() => read(undefined, undefined, "sample-pr.md"), repeat);
  const job = (status) => notify({
    type: "experimental.job.updated", data: { info: { sessionID: "parent", id: "j", status } },
  });
  await job("completed");
  assert.throws(() => shell(head), repeat);
  await job("running");
  await job("completed");
  shell(head);
  await notify({ type: "session.synthetic", data: { sessionID: "parent" } });
  shell(head);
  prompt();
  shell(head);
  const other = await fixture(t);
  other.shell(head);
});
