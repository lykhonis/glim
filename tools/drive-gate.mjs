// @ts-check
// Live input-to-screen gate: runs an example's drive script in a real
// window and fails on any stall (an event waiting, or the screen frozen,
// over 100 ms) or when the drive report's `present` p95 (input to on
// screen) is over its ceiling in tools/drive-ceilings.json.
//
//   node tools/drive-gate.mjs [--build build/macos-metal-release]
//
// Where the runner cannot say when a frame reached the screen, the report
// stands in GPU end plus one refresh (60 Hz unless measured), so `present`
// is there either way; a report without it measured nothing and fails.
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

/** @typedef {{ example: string, drive: string, present_p95_ms: number }} Gate */
/** @typedef {{ presentP95: number | null, lagged: number, gaps: number }} Report */

/** @param {string} text @returns {Report | null} */
export function parseReport(text) {
  const stalls = text.match(/^ {2}stalls\s+(\d+) events lagged, (\d+) frame gaps/m);
  if (!stalls) return null;
  const present = text.match(/^ {2}present\s+p50\s+[\d.]+\s+p95\s+([\d.]+)/m);
  return {
    presentP95: present ? Number(present[1]) : null,
    lagged: Number(stalls[1]),
    gaps: Number(stalls[2]),
  };
}

/** @param {Report} r @param {Gate} gate @returns {string[]} */
export function judge(r, gate) {
  const why = [];
  if (r.lagged > 0 || r.gaps > 0) why.push(`${r.lagged} events lagged, ${r.gaps} frame gaps`);
  if (r.presentP95 === null) why.push("no input frame reached the report");
  else if (r.presentP95 > gate.present_p95_ms) why.push(`present p95 ${r.presentP95} ms > ${gate.present_p95_ms}`);
  return why;
}

function main() {
  const args = process.argv.slice(2);
  const b = args.indexOf("--build");
  const build = b < 0 ? "build/macos-metal-release" : args[b + 1];
  if (!build) fail("--build needs a directory");
  /** @type {{ gates: Gate[] }} */
  const ceilings = JSON.parse(readFileSync(path.join(root, "tools/drive-ceilings.json"), "utf8"));
  let failed = 0;
  console.log(`drive gate: ${build}`);
  for (const gate of ceilings.gates) {
    const bin = path.join(root, build, "examples", gate.example, `glim-${gate.example}`);
    if (!existsSync(bin)) fail(`missing ${bin}`);
    const r = spawnSync(bin, ["--drive", path.join(root, gate.drive)], { encoding: "utf8", timeout: 120000 });
    const out = `${r.stdout ?? ""}${r.stderr ?? ""}`;
    const report = parseReport(out);
    if (!report || (r.status !== 0 && r.status !== 1)) {
      fail(`${gate.example}: drive did not report (status ${r.status})\n${out}`);
    }
    const why = judge(report, gate);
    console.log(
      `  ${gate.example.padEnd(10)} present p95 ${String(report.presentP95).padStart(7)} ms (ceiling ${gate.present_p95_ms})` +
        `  stalls ${report.lagged}/${report.gaps}${why.length ? `  FAIL: ${why.join("; ")}` : ""}`
    );
    if (why.length) {
      ++failed;
      console.log(out);
    }
  }
  if (failed) {
    console.error(`drive gate: ${failed} drive(s) failed`);
    process.exit(1);
  }
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) main();
