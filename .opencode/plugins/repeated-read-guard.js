import { appendFileSync, mkdirSync, statSync, writeFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { tmpdir } from "node:os";
import { basename, join, relative, resolve } from "node:path";

// Environment:
//   XMMS_READ_GUARD_LIMIT: allowed unchanged repeats per identity (default 1).
//   XMMS_READ_GUARD_OUTPUT_LIMIT: max chars for verification output before a
//     bounded summary + captured log (default 12000; 0 disables).
//   XMMS_READ_GUARD_OUTPUT_DIR: captured verification log directory
//     (default $TMPDIR/xmms-guard-output).
//   XMMS_READ_GUARD_TRACE: optional JSONL trace file.
const LIMIT = readLimit();
const OUTPUT_LIMIT = readOutputLimit();
const TRACE_PATH = process.env.XMMS_READ_GUARD_TRACE || "";
const NARROW = 160;
const SOURCE = /\.(?:[ch]|cc|cpp|hpp|py|[cm]?js|ts|sh|rs|vala|blp|ui)$/i;
const METADATA = /\.(?:md|txt|jsonc?|ya?ml|log|toml|ini|po|pot|xml)$/i;
const WILDCARD = /[*?\[]/;
const VERIFY_RECIPE = /^(?:build|test(?:-[a-z0-9-]+)?|smoke|lint|check|ci|checks-for-diff|deep-check|format-check|clang-tidy|warning-policy|asan|ubsan|tsan|valgrind|coverage|package-check|release-check|pinned|bench-build)$/;
const ERROR_LINE = /error|fail|warning|assert|fatal|panic|dirty|timed? ?out|not ok/i;
let logSequence = 0;

function identity(...fields) {
  return createHash("sha256").update(JSON.stringify(fields)).digest("hex");
}

function readLimit() {
  const raw = Number.parseInt(process.env.XMMS_READ_GUARD_LIMIT || "1", 10);
  return Number.isFinite(raw) && raw > 0 ? raw : 1;
}

function readOutputLimit() {
  const raw = process.env.XMMS_READ_GUARD_OUTPUT_LIMIT;
  if (raw === undefined || raw === "") return 12000;
  const value = Number.parseInt(raw, 10);
  if (value === 0) return 0;
  return Number.isFinite(value) && value > 0 ? value : 12000;
}

function trace(sessionID, event, details = {}) {
  if (!TRACE_PATH) return;
  try {
    appendFileSync(
      TRACE_PATH,
      `${JSON.stringify({ at: Date.now(), sessionID, event, limit: LIMIT, ...details })}\n`,
    );
  } catch {
    // Tracing is optional and must never affect tool execution.
  }
}

function quoteShell(value) {
  return `'${String(value).replace(/'/g, "'\\''")}'`;
}

function outputDirectory() {
  return process.env.XMMS_READ_GUARD_OUTPUT_DIR || join(tmpdir(), "xmms-guard-output");
}

function shortHash(value, length = 12) {
  return createHash("sha256").update(String(value)).digest("hex").slice(0, length);
}

function captureOutput(sessionID, command, text) {
  try {
    const dir = outputDirectory();
    mkdirSync(dir, { recursive: true });
    const path = join(
      dir,
      `${shortHash(sessionID)}-${shortHash(command, 8)}-${Date.now()}-${++logSequence}.log`,
    );
    writeFileSync(path, text, { encoding: "utf8", mode: 0o600 });
    return path;
  } catch {
    return null;
  }
}

function headSlice(text, budget) {
  if (budget <= 0) return "";
  if (text.length <= budget) return text;
  let value = text.slice(0, budget);
  const newline = value.lastIndexOf("\n");
  if (newline > budget * 0.6) value = value.slice(0, newline + 1);
  return value;
}

function tailSlice(text, budget) {
  if (budget <= 0) return "";
  if (text.length <= budget) return text;
  let value = text.slice(text.length - budget);
  const newline = value.indexOf("\n");
  if (newline >= 0 && newline < budget * 0.4) value = value.slice(newline + 1);
  return value;
}

function summarizeOutput(text, { command, exit, sessionID }) {
  const logPath = captureOutput(sessionID, command, text);
  const label = command.length > 240 ? `${command.slice(0, 237)}...` : command;
  const pathHint = logPath ? quoteShell(logPath) : "";
  const header = [
    `[xmms output guard] Large verification output (${text.length} chars) for: ${label}`,
    typeof exit === "number" ? `Exit status: ${exit}.` : "",
    logPath ? `Full log: ${logPath}` : "Full log capture failed; showing a bounded summary.",
    logPath
      ? `Inspect: sed -n '1,160p' ${pathHint} ; ` +
        `grep -n -E 'error|fail|FAILED|warning|assert' ${pathHint} | head -80 ; ` +
        `tail -n 100 ${pathHint}`
      : "",
  ].filter(Boolean).join("\n");
  const bodyBudget = Math.max(0, OUTPUT_LIMIT - header.length - 160);
  const headBudget = Math.floor(bodyBudget * 0.45);
  const tailBudget = Math.floor(bodyBudget * 0.35);
  const notableBudget = bodyBudget - headBudget - tailBudget;
  const head = headSlice(text, headBudget);
  const tail = tailSlice(text, Math.min(tailBudget, Math.max(0, text.length - head.length)));
  const middle = text.slice(head.length, text.length - tail.length);
  const notable = [];
  let notableLength = 0;
  if (middle && notableBudget > 0) {
    for (const line of middle.split("\n")) {
      const trimmed = line.trim();
      if (!trimmed || !ERROR_LINE.test(trimmed)) continue;
      const clipped = trimmed.length > 240 ? `${trimmed.slice(0, 237)}...` : trimmed;
      if (notableLength + clipped.length + 1 > notableBudget) break;
      notable.push(clipped);
      notableLength += clipped.length + 1;
    }
  }
  const sections = [header];
  if (head) sections.push("--- output head ---", head);
  if (notable.length) sections.push("--- notable omitted lines ---", notable.join("\n"));
  if (tail) sections.push("--- output tail ---", tail);
  sections.push(
    `[xmms output guard] Omitted ${text.length - head.length - tail.length} chars from the middle. ` +
    `Read the captured log instead of rerunning.`,
  );
  let summary = sections.join("\n");
  if (summary.length > OUTPUT_LIMIT + 512) {
    summary = summary.slice(0, OUTPUT_LIMIT) +
      `\n[xmms output guard] Summary clipped; full log: ${logPath ?? "unavailable"}`;
  }
  return { text: summary, logPath, originalChars: text.length };
}

function boundVerificationOutput(event, call) {
  if (!OUTPUT_LIMIT || !event?.result || typeof event.result !== "object") return null;
  const result = event.result;
  const items = Array.isArray(result.content) ? result.content : [];
  const textItems = items.filter((item) => item?.type === "text" && typeof item.text === "string");
  const contentText = textItems.map((item) => item.text).join("\n");
  const outputText = typeof result.output === "string" ? result.output : null;
  const contentLarge = contentText.length > OUTPUT_LIMIT;
  const outputLarge = Boolean(outputText && outputText.length > OUTPUT_LIMIT);
  if (!contentLarge && !outputLarge) return null;
  const fullText = contentText.length >= (outputText?.length ?? 0) && contentLarge
    ? contentText : outputText;
  const summary = summarizeOutput(fullText, {
    command: call.target ?? call.command ?? "verification command",
    exit: result.metadata?.exit,
    sessionID: event.sessionID,
  });
  const largest = Math.max(contentText.length, outputText?.length ?? 0);
  if (summary.text.length >= largest) return null;
  let content = result.content;
  if (contentLarge) {
    let inserted = false;
    content = [];
    for (const item of items) {
      if (item?.type === "text" && typeof item.text === "string") {
        if (!inserted) {
          content.push({ ...item, text: summary.text });
          inserted = true;
        }
      } else {
        content.push(item);
      }
    }
  }
  const next = {
    ...result,
    ...(contentLarge ? { content } : {}),
    ...(outputLarge ? { output: summary.text } : {}),
    metadata: {
      ...(result.metadata ?? {}),
      xmmsOutputGuard: {
        limit: OUTPUT_LIMIT,
        originalChars: summary.originalChars,
        shownChars: summary.text.length,
        logPath: summary.logPath,
      },
    },
  };
  event.result = next;
  return summary.logPath;
}

function inScope(root, path) {
  return !/^(?:\.\.|docs|build|graft|\.git|\.beads)(?:\/|$)/.test(relative(root, path));
}

function span(path, first = 1, last = Infinity) {
  return { path, first, last, stat: fileStat(path) };
}

// Accept only simple words and read-only chains. Reject substitutions, writes,
// background jobs and unfamiliar syntax from classification, never rewrite them.
function splitShell(command) {
  const token = /[ \t]+|\\\n|2>(?:\/dev\/null|&1)(?=\s|$)|(&&|\|\||[;|\n])|((?:'[^']*'|"[^"$`\\]*"|[^\s'"\\$`<>&;|()#])+)/gy;
  const parts = [];
  let words = [];
  while (token.lastIndex < command.length) {
    const match = token.exec(command);
    if (!match) return [];
    if (match[1]) {
      if (words.length) parts.push({ words, operator: match[1] });
      words = [];
    } else if (match[2]) {
      words.push(match[2].replace(/'([^']*)'|"([^"]*)"/g, "$1$2"));
    }
  }
  if (words.length) parts.push({ words });
  return parts;
}

function probe(command) {
  return /^git\s+(?:rev-parse\s+(?:--short\s+)?HEAD$|status(?:\s|$))/.test(command) ||
    /^gh\s+pr\s+(?:view|list)(?:\s|$)/.test(command);
}

function unwrapWords(words) {
  let i = 0;
  while (i < words.length && /^[A-Za-z_][A-Za-z0-9_]*=/.test(words[i])) i++;
  if (i < words.length && basename(words[i]) === "env") {
    i++;
    while (i < words.length && (words[i].startsWith("-") || /^[A-Za-z_][A-Za-z0-9_]*=/.test(words[i]))) i++;
  }
  if (i < words.length && basename(words[i]) === "timeout") {
    let j = i + 1;
    while (j < words.length && words[j].startsWith("-")) j++;
    if (j < words.length && /^\d+(?:\.\d+)?[smhd]?$/.test(words[j])) {
      i = j + 1;
    }
  }
  return words.slice(i);
}

function scriptCommand(words) {
  const [name, ...args] = words;
  const cmd = basename(name);
  if (["sh", "bash", "dash"].includes(cmd)) {
    let i = 0;
    while (i < args.length && /^-[A-Za-z]+$/.test(args[i]) && !/c/.test(args[i])) i++;
    if (i < args.length && !args[i].startsWith("-")) {
      return { cmd: basename(args[i]), args: args.slice(i + 1), path: args[i] };
    }
  }
  return { cmd, args, path: name };
}

function justRecipe(args) {
  let i = 0;
  while (i < args.length && args[i].startsWith("-")) {
    const flag = args[i];
    if (flag === "--") { i++; break; }
    if (/^--(?:quiet|verbose|dry-run|no-dotenv)$/.test(flag) || /^-[qvnd]+$/.test(flag)) {
      i++;
      continue;
    }
    return null;
  }
  return VERIFY_RECIPE.test(args[i] ?? "") ? args[i] : null;
}

function isVerificationPart(rawWords) {
  const words = unwrapWords(rawWords);
  if (!words.length) return false;
  const { cmd, args, path } = scriptCommand(words);
  if (cmd === "just") return Boolean(justRecipe(args));
  if (cmd === "ci-wait.sh" || /(?:^|\/)tools\/ci-wait\.sh$/.test(path)) {
    return !args.some((arg) => /^(?:-h|--help)$/.test(arg));
  }
  if (cmd === "dev-ci.sh" || /(?:^|\/)tools\/dev-ci\.sh$/.test(path)) return true;
  if (cmd === "check-scope.sh" || /(?:^|\/)tools\/check-scope\.sh$/.test(path)) return true;
  if (cmd === "dev-just.sh" || /(?:^|\/)tools\/dev-just\.sh$/.test(path)) {
    return VERIFY_RECIPE.test(args.find((arg) => !arg.startsWith("-")) ?? "");
  }
  if (cmd === "package.sh" || /(?:^|\/)tools\/package\.sh$/.test(path)) {
    return args[0] === "check";
  }
  if (cmd === "run-quality.py" || /(?:^|\/)run-quality\.py$/.test(path)) {
    const sub = args.find((arg) => !arg.startsWith("-"));
    return /^(?:lint|format-check|clang-tidy)$/.test(sub ?? "");
  }
  if (cmd === "python" || cmd === "python3") {
    let i = 0;
    while (i < args.length && args[i].startsWith("-")) {
      if (args[i] === "-m") {
        return /^(?:unittest|pytest)$/.test(args[i + 1] ?? "");
      }
      if (args[i] === "-c") return false;
      i++;
    }
    const script = args[i];
    const rest = args.slice(i + 1);
    if (script && /(?:^|\/)run-quality\.py$/.test(script)) {
      const sub = rest.find((arg) => !arg.startsWith("-"));
      return /^(?:lint|format-check|clang-tidy)$/.test(sub ?? "");
    }
    return Boolean(script && /(?:^|\/)test_[^/]+\.py$/.test(script));
  }
  if (cmd === "pytest") return true;
  if (cmd === "node") {
    return args.includes("--test") && !args.some((arg) => /^(?:-e|--eval|-p|--print)$/.test(arg));
  }
  if (cmd === "meson") return /^(?:test|compile)$/.test(args.find((arg) => !arg.startsWith("-")) ?? "");
  if (cmd === "ninja") {
    return !args.some((arg) => arg === "-t" || arg === "--tool" || arg === "clean");
  }
  if (cmd === "ctest") return true;
  return false;
}

function isPurePart(words) {
  const [rawName, ...args] = unwrapWords(words);
  if (!rawName) return false;
  const name = basename(rawName);
  return ["echo", "pwd", "true"].includes(name) ||
    (name === "printf" && !args.some((arg) => arg.startsWith("-v")));
}

function verification(root, input) {
  const command = input.command?.trim();
  if (!command) return;
  const parts = splitShell(command);
  if (!parts.length) return;
  let cwd = resolve(root, input.workdir ?? ".");
  let found = false;
  for (const [i, { words, operator }] of parts.entries()) {
    if (operator !== undefined && !["&&", ";", "\n"].includes(operator)) return;
    if (words[0] === "cd" && words.length === 2 && operator === "&&" && i < parts.length - 1) {
      cwd = resolve(cwd, words[1]);
      continue;
    }
    if (isVerificationPart(words)) {
      found = true;
      continue;
    }
    if (isPurePart(words)) continue;
    return;
  }
  if (!found) return;
  return { key: identity("verify", cwd, command), target: command, verify: true };
}

function recursiveSearch(name, args, root, cwd) {
  if (args.some((arg) => /^(?:--pre(?:=|$)|--open-files-in-pager|-O)/.test(arg))) return null;
  if (name === "find" && args.some((arg) =>
    arg.startsWith("-") && !/^-(?:i?name|path|type|maxdepth|mindepth|print0?|L|P|o|a|not|prune)$/.test(arg)
  )) return null;
  const paths = args.filter((arg) => !arg.startsWith("-"));
  if (name === "ls" && !args.some((a) => /^-\w*R|^--recursive$/.test(a))) return false;
  if (name === "grep" && !args.some((a) => /^-\w*[rR]|^--recursive$/.test(a)) &&
      !paths.slice(1).some((p) => WILDCARD.test(p))) return false;
  const filters = args.filter((arg, i) => /^--(?:include|glob)=/.test(arg) ||
    ["-name", "-iname", "-g", "--glob"].includes(args[i - 1]));
  if (filters.length && filters.every((filter) => METADATA.test(filter))) return false;
  const targets = /^(?:grep|rg|git)$/.test(name) && !args.includes("--files")
    ? paths.slice(1) : paths;
  if (!targets.length) return inScope(root, cwd);
  return targets.some((path) => inScope(root, resolve(cwd, path)) &&
    !METADATA.test(path) && (!SOURCE.test(path) || WILDCARD.test(path)));
}

function sedRange([name, option, script, ...files]) {
  if (name !== "sed" || !/^-(?:n|ne)$/.test(option)) return;
  if (files.some((file) => file.startsWith("-"))) return;
  const range = /^(\d+)(?:,(\d+|\$))?p$/.exec(script);
  if (!range) return;
  const last = range[2] === "$" ? Infinity : Number(range[2] ?? range[1]);
  return { first: Number(range[1]), last, files };
}

function lineRange([name, ...args]) {
  if (name !== "head" && name !== "tail") return;
  let count = "10";
  if (args[0] === "-n" || args[0] === "--lines") {
    args.shift();
    count = args.shift();
  } else if (args[0]?.startsWith("-")) {
    count = /^(?:-n|--lines=|-)(\+?\d+)$/.exec(args.shift())?.[1];
  }
  if (!/^\+?\d+$/.test(count) || args.some((a) => a.startsWith("-"))) return;
  if (name === "tail" && count.startsWith("+")) {
    return { first: Math.max(1, Number(count)), last: Infinity, files: args };
  }
  // A suffix has no known start without reading the file.
  return { first: 1, last: Number(count), files: args, suffix: name === "tail" };
}

function graftQuery([verb, ...args]) {
  return verb === "map" || (/^(ask|grep|skeleton|callers)$/.test(verb) &&
    args.some((arg) => arg.trim() && !arg.startsWith("-")));
}

function shellRead(root, input) {
  const command = input.command?.trim();
  if (!command) return;
  const parts = splitShell(command);
  if (!parts.length) return;
  let cwd = resolve(root, input.workdir ?? ".");
  const key = identity("shell", cwd, command);
  if (parts.length === 1 && probe(command)) {
    const target = /^(?:git rev-parse (?:--short )?HEAD|git status(?: --porcelain)?)$/.test(command)
      ? command : "metadata";
    return { key, target };
  }
  const spans = [];
  let search = false;
  let filtered = false;
  let metadata = false;
  for (const [i, { words, operator }] of parts.entries()) {
    const [name, ...args] = words;
    if (name === "cd" && args.length === 1 && operator === "&&") {
      cwd = resolve(cwd, args[0]);
      continue;
    }
    if (name === "graft" && graftQuery(args) && i === parts.length - 1 && inScope(root, cwd) &&
        parts.slice(0, i).every((part) => part.words[0] === "cd")) {
      return { graft: true, target: "graft" };
    }
    if (probe(words.join(" "))) {
      metadata = true;
      continue;
    }
    if ((name === "bd" && args[0] === "--readonly") ||
        (name === "git" && args[0] === "diff" &&
         args.slice(1).every((arg) => /^(?:--stat|--name-only|--check|--cached|--staged)$/.test(arg)))) {
      if (parts.length > 1 && !(parts.length === 2 && operator === "|" &&
          parts[1].words[0] === "jq")) return;
      return { target: "probe" };
    }
    if (["echo", "pwd", "true"].includes(name) ||
        (name === "printf" && !args.some((arg) => arg.startsWith("-v")))) continue;
    if (["grep", "rg", "find", "ls"].includes(name) || (name === "git" && args[0] === "grep")) {
      const broad = recursiveSearch(name, name === "git" ? args.slice(1) : args, root, cwd);
      if (broad === null) return;
      search ||= broad;
      continue;
    }
    if (["head", "tail", "wc"].includes(name) && parts[i - 1]?.operator === "|") continue;
    const range = sedRange(words) ?? lineRange(words);
    if (range?.suffix) filtered = true;
    if (!range && name !== "cat" && name !== "nl") return;
    let { first = 1, last = Infinity } = range ?? {};
    if (operator === "|") {
      const next = parts[i + 1]?.words ?? [];
      const slice = sedRange(next);
      if (next[0] === "wc") continue;
      if (slice && !range && !slice.files.length && args.filter((arg) => !arg.startsWith("-")).length === 1) {
        ({ first, last } = slice);
      } else if (["head", "tail"].includes(next[0])) {
        const lines = next.length === 1 ? 10 :
          Number(/^(?:-n ?|--lines=|-)(\d+)$/.exec(next.slice(1).join(" "))?.[1]);
        if (lines <= NARROW) continue;
        filtered = true;
      } else {
        filtered = true;
      }
    }
    for (const arg of range?.files ?? args) {
      const path = resolve(cwd, arg);
      if (!SOURCE.test(path) || !inScope(root, path)) continue;
      if (WILDCARD.test(path)) search = true;
      else spans.push(span(path, first, last));
    }
  }
  if (!spans.length && !search) return metadata ? { key, target: "metadata" } : { target: "probe" };
  const broad = search || spans.reduce((n, s) => n + s.last - s.first + 1, 0) > NARROW;
  // A filter or a conditional may discard part of the requested source.
  const partial = filtered || parts.some(({ operator }, i) => operator === "||" ||
    (operator === "&&" && parts.slice(i + 1).some((p) => /^(;|\n)$/.test(p.operator))));
  return { key, target: "source", broad, spans, partial };
}

function describe(root, { tool, input }) {
  if (!input || typeof input !== "object") return;
  if (tool === "shell") {
    const read = shellRead(root, input);
    if (read) return read;
    return verification(root, input) ?? { mutation: true };
  }
  if (!["read", "grep", "glob"].includes(tool)) return;
  const path = resolve(root, input.path ?? ".");
  if (tool === "read" && input.path) {
    const first = input.offset ?? 1;
    const size = input.limit ?? 2000;
    const source = SOURCE.test(path) && inScope(root, path);
    return {
      key: identity(tool, path, first, size),
      target: basename(path),
      spans: [span(path, first, first + size - 1)],
      source, broad: source && size > NARROW,
    };
  }
  if (tool === "grep" || tool === "glob") {
    const key = identity(tool, Object.entries(input).sort());
    const filter = tool === "glob" ? input.pattern : input.include;
    const broad = inScope(root, path) && !SOURCE.test(path) && !METADATA.test(path) &&
      !METADATA.test(filter) && (tool === "glob"
        ? input.pattern.includes("**") && WILDCARD.test(basename(input.pattern)) &&
          !input.pattern.startsWith("docs/")
        : /^(?:\^?\.\*|\.\+|.*\|.*)$/.test(input.pattern));
    return { key, target: tool, broad };
  }
}

function fileStat(path) {
  try {
    const value = statSync(path);
    return `${value.mtimeMs}:${value.size}`;
  } catch {
    return null;
  }
}

function guidance(call) {
  const file = basename(call.spans?.[0]?.path ?? "");
  const query = /^[\w.-]+$/.test(file)
    ? `graft ask "How does ${file} work?" --source`
    : 'graft map or graft ask "Where is <behavior> implemented?" --source';
  return `Broad source read. Try ${query} first. ` +
    `For missing or truncated code, read a known file in ranges of up to ${NARROW} lines.`;
}

function overlaps(next, old) {
  if (!old || next.path !== old.path || next.stat !== old.stat) return false;
  const size = next.last - next.first + 1;
  const common = Math.min(next.last, old.last) - Math.max(next.first, old.first) + 1;
  return size > NARROW && common >= 100 && (common >= size / 2 || !Number.isFinite(size));
}

function checkHistory(state, call, tool) {
  let previous = 0;
  let overlap;
  if (!call.partial && call.spans?.some((next, i) =>
    call.spans.slice(0, i).some((old) => overlaps(next, old)))) {
    return { reason: "overlap", message: "Large overlap in one command. Request the shared lines once." };
  }
  const check = (entry) => {
    if (entry.key === call.key) {
      previous += entry.count ?? 1;
      return;
    }
    if (call.source === false || !call.spans || !entry.spans || call.partial || entry.partial) return;
    for (const next of call.spans) {
      const old = entry.spans.find((s) => overlaps(next, s));
      if (!old) continue;
      const missing = [];
      if (next.first < old.first) missing.push(`${next.first}-${old.first - 1}`);
      if (next.last > old.last) missing.push(`${old.last + 1}-${next.last === Infinity ? "end" : next.last}`);
      const last = old.last === Infinity ? "end" : old.last;
      overlap = `Large overlap with lines ${old.first}-${last} of ${basename(old.path)}. ` +
        (missing.length ? `Read only lines ${missing.join(" and ")}.` :
          `Reuse the earlier read or request the missing span (up to ${NARROW} lines).`);
    }
  };
  for (const entry of state.seen.values()) check(entry);
  for (const entry of state.calls.values()) check(entry);
  if (previous >= LIMIT) {
    return { reason: "repeat", previous, message:
      `repeated unchanged ${tool} blocked. Reuse the previous result or narrow the target.` };
  }
  if (overlap) return { reason: "overlap", message: overlap };
}

function isMutationTool(tool) {
  return tool === "write" || tool === "edit" || tool === "patch";
}

export default {
  id: "xmms.repeated-read-guard",
  async setup(ctx) {
    const root = ctx.location.directory;
    const sessions = new Map();
    const runningJobs = new Map();

    function clearSession(sessionID, reason) {
      const state = sessions.get(sessionID);
      if (!state) return;
      state.seen.clear();
      state.calls.clear();
      state.verify.clear();
      if (reason === "fresh-input") sessions.delete(sessionID);
      trace(sessionID, "clear", { reason });
    }

    function clearReadHistory(state) {
      state.seen.clear();
      for (const [id, entry] of state.calls) {
        if (!entry.verify) state.calls.delete(id);
      }
    }

    await ctx.tool.hook("execute.before", (event) => {
      const call = describe(root, event);
      if (!call) return;
      const { sessionID, tool } = event;
      if (!sessions.has(sessionID)) {
        sessions.set(sessionID, {
          seen: new Map(), calls: new Map(), verify: new Map(), graft: false,
        });
      }
      const state = sessions.get(sessionID);
      const target = call.target;
      for (const next of call.spans ?? []) {
        for (const history of [state.seen, state.calls]) {
          for (const [key, entry] of history) {
            if (entry.spans?.some((old) => old.path === next.path && old.stat !== next.stat)) {
              history.delete(key);
              trace(sessionID, "changed", { tool, target });
            }
          }
        }
      }
      let block = call.broad && !state.graft
        ? { reason: "graft-first", message: guidance(call) }
        : undefined;
      if (!block && call.verify) {
        const done = state.verify.get(call.key);
        let pending = 0;
        for (const entry of state.calls.values()) {
          if (entry.key === call.key) pending += 1;
        }
        const previous = (done?.count ?? 0) + pending;
        if (previous >= LIMIT) {
          const hint = done?.logPath
            ? ` Previous full log: ${done.logPath} (inspect: sed -n '1,160p' ${quoteShell(done.logPath)}).`
            : " Reuse the previous result.";
          block = {
            reason: "repeat",
            previous,
            message: "Repeated unchanged verification command blocked." + hint +
              " Edit files, change the command, or wait for fresh user input before rerunning.",
          };
        }
      } else if (!block && call.key) {
        block = checkHistory(state, call, tool);
      }
      if (block) {
        trace(sessionID, "blocked", { tool, target, reason: block.reason, previous: block.previous });
        throw new Error(block.message);
      }
      state.calls.set(event.id, call);
      if (call.key || call.graft) trace(sessionID, "allow", { tool, target });
    });

    await ctx.tool.hook("execute.after", (event) => {
      const state = sessions.get(event.sessionID);
      if (!state) return;
      const call = state.calls.get(event.id);
      state.calls.delete(event.id);
      // A missing CLI, an unindexed file and a weak result all need fallback.
      if (call?.graft) state.graft = true;
      let logPath = null;
      if (call?.verify && event.status === "completed") {
        try {
          logPath = boundVerificationOutput(event, call);
        } catch {
          // Output bounding is best effort and must never fail the tool.
        }
        if (logPath) {
          trace(event.sessionID, "bounded", {
            tool: event.tool,
            target: call.target,
            logPath,
          });
        }
      }
      const exit = event.result?.metadata?.exit;
      const failed =
        event.status !== "completed" || (typeof exit === "number" && exit !== 0);
      if (failed) {
        trace(event.sessionID, "failed", {
          tool: event.tool,
          target: call?.target,
        });
        return;
      }
      if (call?.verify) {
        const previous = state.verify.get(call.key)?.count ?? 0;
        state.verify.set(call.key, {
          ...call,
          count: previous + 1,
          logPath: logPath ?? state.verify.get(call.key)?.logPath,
        });
        clearReadHistory(state);
        trace(event.sessionID, "success", {
          tool: event.tool,
          target: call.target,
          count: previous + 1,
        });
        return;
      }
      if (call?.key) {
        const previous = state.seen.get(call.key)?.count ?? 0;
        if (!event.result?.metadata?.truncated) {
          state.seen.set(call.key, { ...call, count: previous + 1 });
        }
        trace(event.sessionID, "success", {
          tool: event.tool,
          target: call.target,
          count: previous + 1,
        });
      }
      if (isMutationTool(event.tool)) {
        clearSession(event.sessionID, `${event.tool}-success`);
      } else if (call?.mutation) {
        clearSession(event.sessionID, "shell-success");
      }
    });

    await ctx.session.hook("prompt", (event) => {
      clearSession(event.sessionID, "fresh-input");
    });

    const controller = new AbortController();
    void (async () => {
      try {
        for await (const event of ctx.event.subscribe({
          signal: controller.signal,
          types: ["experimental.job.updated", "session.synthetic"],
        })) {
          if (event.type === "experimental.job.updated") {
            const info = event.data?.info;
            if (!info?.id || !info.sessionID) continue;
            if (info.status === "running") {
              runningJobs.set(info.id, info.sessionID);
              trace(info.sessionID, "event", {
                kind: event.type,
                status: info.status,
              });
            } else if (
              info.status === "completed" ||
              info.status === "error" ||
              info.status === "cancelled"
            ) {
              const owner = runningJobs.get(info.id);
              if (owner) {
                runningJobs.delete(info.id);
                trace(owner, "event", {
                  kind: event.type,
                  status: info.status,
                });
                clearSession(owner, `background-${info.status}`);
              }
            }
          } else if (event.type === "session.synthetic") {
            if (event.data?.sessionID) {
              trace(event.data.sessionID, "event", { kind: event.type });
              clearSession(event.data.sessionID, "synthetic");
            }
          }
        }
      } catch {
        if (!controller.signal.aborted) {
          trace("", "subscription-error");
        }
      }
    })();
    return () => controller.abort();
  },
};
