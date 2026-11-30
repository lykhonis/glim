// @ts-check
// Full-redraw regression gate (rendering-pipeline RP1): runs each example's
// `bench 60 gpu` probe on a release build and fails when the median draw_ms
// or the draw count is over its ceiling in tools/bench-ceilings.json.
//
//   node tools/bench-gate.mjs [--build build/macos-metal-release] [example ...]
//
// Ceilings are about 3x the measured draw_ms (at least 15 ms) and 2x the
// draws: hosted CI VMs run a paravirtual GPU with noisy timing, so the gate
// catches order-of-magnitude regressions (classic's rotated bands cost
// 177 ms), not noise. Draws are deterministic per scene and backend.
import { spawnSync } from "node:child_process";
import { existsSync, readFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");

/** @param {string} message @returns {never} */
function fail(message) {
  console.error(message);
  process.exit(2);
}

/** @typedef {{ draw_ms: number, draws: number }} Ceiling */

const args = process.argv.slice(2);
const b = args.indexOf("--build");
const build = b < 0 ? "build/macos-metal-release" : args.splice(b, 2)[1];
if (!build) fail("--build needs a directory");

/** @type {{ examples: Record<string, Ceiling> }} */
const ceilings = JSON.parse(readFileSync(path.join(root, "tools/bench-ceilings.json"), "utf8"));
const names = args.length ? args : Object.keys(ceilings.examples);

/** @param {string} name @returns {Ceiling} */
function bench(name) {
  const bin = path.join(root, build, "examples", name, `glim-${name}`);
  if (!existsSync(bin)) fail(`missing ${bin}`);
  const r = spawnSync(bin, ["--probe", "-"], { input: "bench 60 gpu\n", encoding: "utf8", timeout: 300000 });
  const line = r.stdout?.match(/^bench gpu .*$/m)?.[0];
  if (r.status !== 0 || !line) fail(`${name}: bench failed (status ${r.status})\n${r.stdout ?? ""}${r.stderr ?? ""}`);
  /** @param {string} key */
  const field = (key) => {
    const m = line.match(new RegExp(`\\b${key}=([\\d.]+)`));
    if (!m) fail(`${name}: no ${key} in "${line}"`);
    return Number(m[1]);
  };
  return { draw_ms: field("draw_ms"), draws: field("draws") };
}

let over = 0;
console.log(`bench gate: ${build}, bench 60 gpu`);
console.log(`  ${"example".padEnd(14)}${"draw_ms".padStart(9)}${"ceiling".padStart(9)}${"draws".padStart(8)}${"ceiling".padStart(9)}`);
for (const name of names) {
  const ceiling = ceilings.examples[name];
  if (!ceiling) fail(`no ceiling for ${name} in tools/bench-ceilings.json`);
  const got = bench(name);
  const bad = got.draw_ms > ceiling.draw_ms || got.draws > ceiling.draws;
  if (bad) ++over;
  console.log(
    `  ${name.padEnd(14)}${got.draw_ms.toFixed(1).padStart(9)}${String(ceiling.draw_ms).padStart(9)}` +
      `${String(got.draws).padStart(8)}${String(ceiling.draws).padStart(9)}${bad ? "  OVER" : ""}`
  );
}
if (over) {
  console.error(`bench gate: ${over} example(s) over their ceiling`);
  process.exit(1);
}
