// @ts-check
import { readdirSync, statSync } from "node:fs";
import path from "node:path";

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
