import assert from "node:assert/strict";
import test from "node:test";
import catalog from "../../.opencode/plugins/skill-catalog.js";

async function apply(skills) {
  let prompt;
  let registrations = 0;
  await catalog.setup({
    session: {
      hook(name, callback) {
        assert.equal(name, "prompt");
        prompt = callback;
      },
    },
    skill: {
      async transform(callback) {
        registrations++;
        callback({
          get: (id) => skills.get(id),
          update(id, edit) {
            assert.ok(skills.has(id), `Missing skill: ${id}`);
            edit(skills.get(id));
          },
        });
      },
    },
  });
  assert.equal(registrations, 0);
  await Promise.all([prompt(), prompt()]);
  assert.equal(registrations, 1);
}

test("manual skills keep their instructions and file locations", async () => {
  const original = { description: "Manual", content: "Instructions", path: "SKILL.md" };
  const skills = new Map(["prototype", "report", "wizard"].map((id) => [id, { ...original }]));
  await apply(skills);
  for (const id of ["prototype", "report", "wizard"]) {
    assert.deepEqual(skills.get(id), { ...original, autoinvoke: false });
  }
});

test("shortening descriptions preserves visibility, including implicit opt-outs", async () => {
  const hidden = { description: "Long", content: "Body", autoinvoke: false };
  const skills = new Map([
    ["browser", { ...hidden }],
    ["research", { content: "No description" }],
    ["unrelated", { description: "Original" }],
  ]);
  await apply(skills);
  const { description, ...rest } = skills.get("browser");
  assert.match(description, /before.*browser/);
  assert.deepEqual(rest, { content: "Body", autoinvoke: false });
  assert.deepEqual(skills.get("research"), { content: "No description" });
  assert.deepEqual(skills.get("unrelated"), { description: "Original" });
});

test("a registration failure leaves the prompt usable and allows a retry", async (t) => {
  const warn = t.mock.method(console, "warn", () => {});
  let prompt;
  let attempts = 0;
  await catalog.setup({
    session: { hook: (_, callback) => { prompt = callback; } },
    skill: {
      async transform() {
        if (++attempts === 1) throw new Error("Registry unavailable");
      },
    },
  });
  await prompt();
  await prompt();
  assert.equal(attempts, 2);
  assert.equal(warn.mock.callCount(), 1);
});
