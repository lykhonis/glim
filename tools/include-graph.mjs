// @ts-check
// Include direction. Each package includes only the glim/ prefixes its row
// in tools/include-graph.json allows (lib and tests apart), examples include
// only public headers, and no #include or CMake include directory reaches
// into another package's or example's src/ beyond the listed `srcReach`.
// Every row entry must still occur, so the table only shrinks.
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { checkAllowlist, sourcePattern, walk } from "./tree.mjs";

export const tablePath = "tools/include-graph.json";

const includePattern = /^\s*#\s*(?:include|import)\s*[<"]([^>"]+)[>"]/gm;

/** @param {string} root @param {string} kind */
function units(root, kind) {
  return readdirSync(path.join(root, kind))
    .sort()
    .filter((name) => statSync(path.join(root, kind, name)).isDirectory())
    .map((name) => `${kind}/${name}`);
}

/** `packages/x` or `examples/x` holding a repo-relative path, and whether it is in its src/. */
function owner(/** @type {string} */ rel) {
  const [kind, name, dir] = rel.split("/");
  if ((kind !== "packages" && kind !== "examples") || !name) return null;
  return { unit: `${kind}/${name}`, src: dir === "src" };
}

/** @param {string} source */
function includes(source) {
  return [...source.matchAll(includePattern)].map((m) => {
    const line = source.slice(0, m.index).split("\n").length;
    return { spec: m[1], line };
  });
}

/** Longest table prefix naming `spec`: a directory (`glim/paint/`) or a header (`glim/math.h`). */
function bucket(/** @type {string[]} */ prefixes, /** @type {string} */ spec) {
  let best = "";
  for (const p of prefixes)
    if ((p.endsWith("/") ? spec.startsWith(p) : spec === p) && p.length > best.length) best = p;
  return best;
}

/**
 * CMake include directories, resolved to repo-relative paths.
 * @param {string} root @param {string} file
 */
function cmakeIncludeDirs(root, file) {
  const dir = path.dirname(file);
  const text = readFileSync(path.join(root, file), "utf8").replace(/#.*$/gm, "");
  /** @type {string[]} */
  const out = [];
  for (const call of text.matchAll(/target_include_directories\s*\(([^)]*)\)/g)) {
    for (const raw of call[1].trim().split(/\s+/).slice(1)) {
      const arg = raw.replace(/^"|"$/g, "").replace(/^\$<BUILD_INTERFACE:(.*)>$/, "$1");
      if (/^(PRIVATE|PUBLIC|INTERFACE|SYSTEM|BEFORE|AFTER)$/.test(arg)) continue;
      const resolved = arg.startsWith("${CMAKE_SOURCE_DIR}")
        ? arg.replace("${CMAKE_SOURCE_DIR}", ".")
        : `${dir}/${arg.replace("${CMAKE_CURRENT_SOURCE_DIR}", ".")}`;
      if (resolved.includes("${") || path.isAbsolute(arg)) continue;
      out.push(path.posix.normalize(resolved));
    }
  }
  return out;
}

/** @param {string} root */
export function checkIncludeGraph(root) {
  /** @type {{packages: Record<string, {lib: string[], tests: string[]}>, srcReach: string[]}} */
  const table = JSON.parse(readFileSync(path.join(root, tablePath), "utf8"));
  const prefixes = [
    ...new Set(Object.values(table.packages).flatMap((row) => [...row.lib, ...row.tests])),
  ];
  /** @type {string[]} */
  const allowed = [];
  for (const [name, row] of Object.entries(table.packages))
    for (const scope of /** @type {const} */ (["lib", "tests"]))
      for (const p of row[scope]) allowed.push(`${name} ${scope} ${p}`);

  /** @type {Map<string, string>} */
  const edges = new Map();
  /** @type {Map<string, string>} */
  const reach = new Map();
  /** @type {string[]} */
  const errors = [];

  for (const unit of [...units(root, "packages"), ...units(root, "examples")]) {
    const name = unit.slice(unit.indexOf("/") + 1);
    const example = unit.startsWith("examples/");
    for (const file of walk(path.join(root, unit), unit, [])) {
      if (path.basename(file) === "CMakeLists.txt")
        for (const dir of cmakeIncludeDirs(root, file)) {
          const to = owner(dir);
          if (to && to.src && to.unit !== unit) reach.set(`${unit} -> ${to.unit}`, file);
        }
      if (!sourcePattern.test(file)) continue;
      const scope = file.includes("/tests/") ? "tests" : "lib";
      for (const { spec, line } of includes(readFileSync(path.join(root, file), "utf8"))) {
        const at = `${file}:${line}`;
        const to = owner(path.posix.normalize(`${path.posix.dirname(file)}/${spec}`));
        if (spec.includes("packages/") || (to && to.src && to.unit !== unit))
          reach.set(`${unit} -> ${to ? to.unit : spec}`, at);
        if (!spec.startsWith("glim/")) continue;
        if (example) {
          const public_ = units(root, "packages").some((p) =>
            existsSync(path.join(root, p, "include", spec))
          );
          if (!public_) errors.push(`${at}: ${spec} is not a public header`);
          continue;
        }
        const b = bucket(prefixes, spec);
        if (!b) errors.push(`${at}: ${spec} matches no prefix in ${tablePath}`);
        else if (!edges.has(`${name} ${scope} ${b}`)) edges.set(`${name} ${scope} ${b}`, at);
      }
    }
  }
  if (errors.length) throw new Error(`include-graph failed\n${errors.join("\n")}`);
  checkAllowlist(`include-graph (${tablePath} packages)`, allowed, edges);
  checkAllowlist(`include-graph (${tablePath} srcReach)`, table.srcReach, reach);
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  try {
    checkIncludeGraph(path.resolve(path.dirname(fileURLToPath(import.meta.url)), ".."));
    console.log("include graph OK");
  } catch (e) {
    console.error(e instanceof Error ? e.message : e);
    process.exit(1);
  }
}
