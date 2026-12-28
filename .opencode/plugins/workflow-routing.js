import { fileURLToPath } from "node:url";

const id = "implement-spec";
const path = fileURLToPath(new URL(`../../.agents/skills/${id}/SKILL.md`, import.meta.url));
const directive = /^ {0,3}(?:(?:please +)?(?:use|run|invoke|load) +(?:the +)?)?/i;
const argument = /^(?:$|[:\r\n]|xmms-classic-|(?:for|on|to|please|implement|bead|ticket|epic|spec|batch)\b)/i;

function requested(prompt) {
  const { text } = prompt;
  const prefix = directive.exec(text)[0];
  const start = prefix.length;
  if (!text.startsWith(`@${id}`, start)) return false;
  const tail = text.slice(start + id.length + 1);
  if (tail && !/^[\s:]/.test(tail)) return false;
  // A bare leading mention can also be the subject of a sentence.
  if (!prefix.trim() && !argument.test(tail.replace(/^[ \t]+/, ""))) return false;
  return ![prompt.files, prompt.agents, prompt.skills].some((items) =>
    items?.some((item) => item.mention?.start === start));
}

export default {
  id: "xmms.workflow-routing",
  async setup(ctx) {
    await ctx.session.hook("prompt", async ({ sessionID, prompt }) => {
      const attached = prompt.skills?.some((skill) => skill.id === id);
      if (!attached && !requested(prompt)) return;
      const { data } = await ctx.skill.list();
      if (!data.some((skill) => skill.id === id && skill.path === path)) return;

      // OpenCode 2.6.6 resolves user attachments without the skill tool's check.
      await ctx.permission.assert({ sessionID, action: "skill", resources: [id], save: [id] });
      if (!attached) (prompt.skills ??= []).push({ id });
    });
  },
};
