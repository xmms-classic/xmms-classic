import { appendFileSync, statSync } from "node:fs";

const LIMIT = readLimit();
const TRACE_PATH = process.env.XMMS_READ_GUARD_TRACE || "";

function readLimit() {
  const raw = Number.parseInt(process.env.XMMS_READ_GUARD_LIMIT || "1", 10);
  return Number.isFinite(raw) && raw > 0 ? raw : 1;
}

function sessionState(sessionID) {
  let state = sessions.get(sessionID);
  if (!state) {
    state = { seen: new Map(), calls: new Map() };
    sessions.set(sessionID, state);
  }
  return state;
}

const sessions = new Map();
const runningJobs = new Map();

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

function hasControlOperator(command) {
  let quote = "";
  let escaped = false;
  for (let i = 0; i < command.length; i += 1) {
    const char = command[i];
    if (escaped) {
      escaped = false;
      continue;
    }
    if (char === "\\") {
      escaped = true;
      continue;
    }
    if (quote) {
      if (char === quote) quote = "";
      continue;
    }
    if (char === "'" || char === '"') {
      quote = char;
      continue;
    }
    if (char === "`" || char === "\n") return true;
    if (char === "$" && command[i + 1] === "(") return true;
    if (char === ">" || char === "<") return true;
    if (char === ";" || char === "|") return true;
    if (char === "&" && command[i + 1] === "&") return true;
  }
  return false;
}

function shellProbe(command) {
  if (typeof command !== "string") return false;
  const trimmed = command.trim();
  if (!trimmed || hasControlOperator(trimmed)) return false;
  if (/^git\s+rev-parse\s+(?:--short\s+)?HEAD$/.test(trimmed)) return true;
  if (/^git\s+status(?:\s|$)/.test(trimmed)) return true;
  if (/^gh\s+pr\s+(?:view|list)(?:\s|$)/.test(trimmed)) return true;
  return false;
}

function canonicalInput(tool, input) {
  if (!input || typeof input !== "object") return null;
  if (tool === "read") {
    if (typeof input.path !== "string") return null;
    return JSON.stringify({
      path: input.path,
      offset: input.offset ?? null,
      limit: input.limit ?? null,
    });
  }
  if (tool === "grep" || tool === "glob") {
    const sorted = {};
    for (const key of Object.keys(input).sort()) sorted[key] = input[key];
    return JSON.stringify(sorted);
  }
  if (tool === "shell" && shellProbe(input.command)) {
    return JSON.stringify({
      command: input.command.trim(),
      workdir: input.workdir ?? "",
    });
  }
  return null;
}

function targetDescription(tool, input) {
  if (tool === "shell") return input?.command ?? "";
  if (typeof input?.path === "string") return input.path;
  if (typeof input?.pattern === "string") return input.pattern;
  return "";
}

function fileStat(path) {
  try {
    const value = statSync(path);
    return `${value.mtimeMs}:${value.size}`;
  } catch {
    return null;
  }
}

function clearSession(sessionID, reason) {
  const state = sessions.get(sessionID);
  if (!state) return;
  state.seen.clear();
  trace(sessionID, "clear", { reason });
}

function isMutationTool(tool) {
  return tool === "write" || tool === "edit" || tool === "patch";
}

export default {
  id: "xmms.repeated-read-guard",
  async setup(ctx) {
    await ctx.tool.hook("execute.before", (event) => {
      const canonical = canonicalInput(event.tool, event.input);
      if (!canonical) return;
      const state = sessionState(event.sessionID);
      const key = `${event.tool}:${canonical}`;
      let entry = state.seen.get(key);
      if (event.tool === "read" && entry?.stat) {
        const currentStat = fileStat(event.input.path);
        if (currentStat && currentStat !== entry.stat) {
          state.seen.delete(key);
          trace(event.sessionID, "changed", {
            tool: event.tool,
            target: targetDescription(event.tool, event.input),
          });
          entry = undefined;
        }
      }
      const pendingCount = pendingCountFor(state, key);
      if ((entry?.count ?? 0) + pendingCount >= LIMIT) {
        trace(event.sessionID, "blocked", {
          tool: event.tool,
          target: targetDescription(event.tool, event.input),
          previous: entry?.count ?? 0,
        });
        throw new Error(
          `repeated unchanged ${event.tool} blocked after ${LIMIT} successful call(s): ` +
            `${targetDescription(event.tool, event.input)}. ` +
            "Reuse the previous result. A different target, changed state, failed retry, or fresh input permits a new read.",
        );
      }
      state.calls.set(event.id, key);
      trace(event.sessionID, "allow", {
        tool: event.tool,
        target: targetDescription(event.tool, event.input),
      });
    });

    await ctx.tool.hook("execute.after", (event) => {
      const state = sessions.get(event.sessionID);
      if (!state) return;
      const key = state.calls.get(event.id);
      if (key) state.calls.delete(event.id);
      const exit = event.result?.metadata?.exit;
      const failed =
        event.status !== "completed" || (typeof exit === "number" && exit !== 0);
      if (failed) {
        trace(event.sessionID, "failed", {
          tool: event.tool,
          target: targetDescription(event.tool, event.input),
        });
        return;
      }
      if (key) {
        const previous = state.seen.get(key)?.count ?? 0;
        state.seen.set(key, {
          count: previous + 1,
          stat: event.tool === "read" ? fileStat(event.input.path) : null,
        });
        trace(event.sessionID, "success", {
          tool: event.tool,
          target: targetDescription(event.tool, event.input),
          count: previous + 1,
        });
      }
      if (isMutationTool(event.tool)) {
        clearSession(event.sessionID, `${event.tool}-success`);
      } else if (event.tool === "shell" && !key) {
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
      } catch (error) {
        if (!controller.signal.aborted) {
          trace("", "subscription-error", { error: String(error) });
        }
      }
    })();
    return () => controller.abort();
  },
};

function pendingCountFor(state, key) {
  let count = 0;
  for (const value of state.calls.values()) {
    if (value === key) count += 1;
  }
  return count;
}
