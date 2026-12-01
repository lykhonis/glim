// @ts-check
import { readdirSync, statSync } from "node:fs";
import path from "node:path";

export const sourcePattern = /\.(h|hpp|c|cc|cpp|m|mm|in)$/;

/**
 * Files under `dir`, sorted, as `rel/...` paths.
 * @param {string} dir @param {string} rel @param {string[]} out
 */
export function walk(dir, rel, out) {
  for (const name of readdirSync(dir).sort()) {
    if (name === ".DS_Store") continue;
    const abs = path.join(dir, name);
    const next = `${rel}/${name}`;
    if (statSync(abs).isDirectory()) walk(abs, next, out);
    else out.push(next);
  }
  return out;
}

/**
 * Reconciles today's occurrences (item -> where it occurs) with an
 * allowlist that may only shrink: every occurrence must be listed, and
 * every entry must still occur.
 * @param {string} name @param {Iterable<string>} allowed @param {Map<string, string>} found
 */
export function checkAllowlist(name, allowed, found) {
  const have = new Set(allowed);
  const unlisted = [...found].filter(([item]) => !have.has(item));
  const stale = [...have].filter((item) => !found.has(item));
  if (!unlisted.length && !stale.length) return;
  const parts = [`${name} failed`];
  if (unlisted.length)
    parts.push(`not allowed:\n${unlisted.map(([item, where]) => `${item} (${where})`).join("\n")}`);
  if (stale.length) parts.push(`stale allowlist entries, remove them:\n${stale.join("\n")}`);
  throw new Error(parts.join("\n"));
}
