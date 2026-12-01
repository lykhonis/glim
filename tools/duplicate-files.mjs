// @ts-check
// Duplicate files: a file under packages/*/{src,include}/** whose bytes
// equal a file in another package's src/ or include/ is a copy that wants
// one home. Today's copies
// are listed in tools/duplicate-files.txt, one path per line; the list only
// shrinks, so a listed path that is no longer a copy fails as stale.
import { createHash } from "node:crypto";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { checkAllowlist, walk } from "./tree.mjs";

export const allowlistPath = "tools/duplicate-files.txt";

/**
 * Every packages/*\/{src,include} file whose content also occurs in another
 * package,
 * mapped to the copies it matches.
 * @param {string} root
 */
export function duplicateFiles(root) {
  /** @type {Map<string, string[]>} */
  const byHash = new Map();
  for (const name of readdirSync(path.join(root, "packages")).sort()) {
    for (const dir of ["src", "include"]) {
      const abs = path.join(root, "packages", name, dir);
      if (!existsSync(abs)) continue;
      for (const file of walk(abs, `packages/${name}/${dir}`, [])) {
        const hash = createHash("sha1").update(readFileSync(path.join(root, file))).digest("hex");
        byHash.set(hash, [...(byHash.get(hash) ?? []), file]);
      }
    }
  }
  /** @type {Map<string, string>} */
  const copies = new Map();
  for (const files of byHash.values()) {
    const packages = new Set(files.map((f) => f.split("/")[1]));
    if (packages.size < 2) continue;
    for (const f of files) copies.set(f, `same as ${files.filter((g) => g !== f).join(", ")}`);
  }
  return copies;
}

/** @param {string} root */
export function checkDuplicateFiles(root) {
  const allowed = readFileSync(path.join(root, allowlistPath), "utf8")
    .split("\n")
    .map((line) => line.replace(/#.*/, "").trim())
    .filter(Boolean);
  checkAllowlist(`duplicate-files (${allowlistPath})`, allowed, duplicateFiles(root));
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  try {
    checkDuplicateFiles(path.resolve(path.dirname(fileURLToPath(import.meta.url)), ".."));
    console.log("duplicate files OK");
  } catch (e) {
    console.error(e instanceof Error ? e.message : e);
    process.exit(1);
  }
}
