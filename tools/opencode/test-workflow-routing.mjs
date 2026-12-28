import assert from "node:assert/strict";
import test from "node:test";
import { fileURLToPath } from "node:url";
import routing from "../../.opencode/plugins/workflow-routing.js";

const id = "implement-spec";
const path = fileURLToPath(new URL(`../../.agents/skills/${id}/SKILL.md`, import.meta.url));
const workflow = { id, path, autoinvoke: false };

async function fixture(skills = [workflow], check = () => {}) {
  let hook;
  const checks = [];
  let lookups = 0;
  await routing.setup({
    session: {
      hook(name, handler) {
        assert.equal(name, "prompt");
        hook = handler;
      },
    },
    skill: { list: () => { lookups++; return { data: skills }; } },
    permission: { assert: (input) => { checks.push(input); return check(); } },
  });
  return {
    admit: (prompt) => hook({ sessionID: "session", prompt }),
    checks,
    lookups: () => lookups,
  };
}

test("explicit requests add one native attachment without rewriting text", async () => {
  const { admit, checks } = await fixture();
  for (const text of [
    "@implement-spec",
    "@implement-spec xmms-classic-1234.1",
    "@implement-spec xmms-classic-demo1 xmms-classic-demo2 xmms-classic-demo3",
    "@implement-spec: handle the attached spec",
    "@implement-spec\nUse the linked tickets.",
    "Use @implement-spec for this batch.",
    "Please run @implement-spec on the open tickets.",
  ]) {
    const prompt = { text };
    await admit(prompt);
    assert.deepEqual(prompt, { text, skills: [{ id }] });
    assert.deepEqual(checks.pop(), {
      sessionID: "session", action: "skill", resources: [id], save: [id],
    });
  }
  assert.equal(workflow.autoinvoke, false);
});

test("discussion, literals and unrelated skills leave the prompt and registry alone", async () => {
  const { admit, checks, lookups } = await fixture();
  for (const text of [
    "Implement the spec.",
    "What does @implement-spec do?",
    "@implement-spec is missing from the catalog.",
    "@implement-spec: why does it fail?",
    "Use @implement-spec as a literal in the docs.",
    "@implement-spec\nWhat does this mean?",
    "Explain how to use @implement-spec",
    "See below:\n@implement-spec xmms-classic-1234",
    "team@implement-spec", "@implement-spec-extra", "@implement-spec.md",
    "'@implement-spec'", '"@implement-spec"', "> @implement-spec",
    "`@implement-spec`", "```\n@implement-spec\n```", "    @implement-spec",
    "Use `@implement-spec`", "Don't use @implement-spec",
    "@report", "@prototype", "@wizard", "@desktop-gnome", "@implement",
  ]) {
    const prompt = { text };
    await admit(prompt);
    assert.deepEqual(prompt, { text });
  }
  assert.equal(lookups(), 0);
  assert.deepEqual(checks, []);
});

test("preserve explicit attachments and mentions, including on retries", async () => {
  const { admit, checks } = await fixture();
  const mention = { start: 0, end: 15, text: "@implement-spec" };
  const prompt = { text: mention.text, skills: [{ id: "graft" }, { id, mention }] };
  const original = structuredClone(prompt);
  await admit(prompt);
  await admit(prompt);
  assert.deepEqual(prompt, original);
  assert.equal(checks.length, 2);
  const file = { text: mention.text, files: [{ uri: "file:///implement-spec", mention }] };
  await admit(file);
  assert.equal(file.skills, undefined);
  const other = { text: mention.text, skills: [{ id: "graft" }] };
  await admit(other);
  assert.deepEqual(other.skills, [{ id: "graft" }, { id }]);
});

test("do not route a missing or shadowed project skill", async () => {
  for (const skills of [[], [{ id, path: `/elsewhere/.agents/skills/${id}/SKILL.md` }]]) {
    const { admit, checks } = await fixture(skills);
    const prompt = { text: "@implement-spec" };
    await admit(prompt);
    assert.equal(prompt.skills, undefined);
    assert.deepEqual(checks, []);
  }
});

test("permission rejection stops both plain and structured requests", async () => {
  const { admit } = await fixture([workflow], async () => { throw new Error("denied"); });
  const plain = { text: "@implement-spec" };
  await assert.rejects(admit(plain), /denied/);
  assert.equal(plain.skills, undefined);
  const attached = { text: "Start", skills: [{ id, name: id }] };
  await assert.rejects(admit(attached), /denied/);
  assert.deepEqual(attached.skills, [{ id, name: id }]);
});

test("an explicit attachment still needs permission when another skill shadows the project", async () => {
  const { admit } = await fixture([{ id, path: "/elsewhere/SKILL.md" }], () => {
    throw new Error("denied");
  });
  await assert.rejects(admit({ text: "Start", skills: [{ id }] }), /denied/);
});
