const manual = ["prototype", "report", "wizard"];
const descriptions = {
  browser: "Load before using the in-app browser for navigation, forms, screenshots, logs or profiling.",
  "codebase-design": "Design module interfaces and test seams, or deepen modules.",
  "domain-modeling": "Define project terminology, edit GLOSSARY.md or write ADRs.",
  grilling: "Grill the user to stress-test a plan, idea or decision.",
  opencode: "Use for all OpenCode questions, configuration, troubleshooting, integrations and development.",
  research: "Research a question using primary sources and save findings as Markdown in the repo.",
};

function compactSkills(editor) {
  for (const id of manual) {
    if (!editor.get(id)) continue;
    editor.update(id, (skill) => {
      skill.autoinvoke = false;
    });
  }
  for (const [id, description] of Object.entries(descriptions)) {
    if (!editor.get(id)?.description) continue;
    editor.update(id, (skill) => {
      skill.description = description;
    });
  }
}

export default {
  id: "xmms.skill-catalog",
  async setup(ctx) {
    // OpenCode registers filesystem skills after project plugins. The prompt
    // hook runs after discovery and before OpenCode resolves skill mentions.
    if (!ctx.skill?.transform) return;
    let registration;
    await ctx.session.hook("prompt", async () => {
      try {
        registration ??= ctx.skill.transform(compactSkills);
        await registration;
      } catch (error) {
        registration = undefined;
        console.warn("XMMS: using the default skill catalog", error);
      }
    });
  },
};
