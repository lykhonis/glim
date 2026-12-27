// @ts-check
// The Android shell's accessibility tree on a device: reads classic's tree
// through the system and acts on it as a screen reader does (Probe.java).
//
//   node tools/android-a11y-e2e.mjs
//
// Env: ANDROID_HOME. Needs one device with com.glim.classic installed.
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const tools = path.dirname(fileURLToPath(import.meta.url));
const sdk = process.env.ANDROID_HOME;
if (!sdk) throw new Error("ANDROID_HOME is not set");
const probe = path.join(tools, "android-a11y");
/** @param {string[]} args */
const adb = (...args) => execFileSync(path.join(sdk, "platform-tools", "adb"), args, { encoding: "utf8" });

const work = mkdtempSync(path.join(os.tmpdir(), "glim-a11y-"));
try {
  const apk = path.join(work, "probe.apk");
  execFileSync(
    process.execPath,
    [
      path.join(tools, "package-android-apk.mjs"), "-", path.join(probe, "AndroidManifest.xml"), "-", apk, sdk,
      "none", path.join(probe, "java"),
    ],
    { stdio: "inherit" },
  );
  adb("install", "-r", apk);
  adb("shell", "am", "start", "-W", "-S", "-n", "com.glim.classic/com.glim.shell.GlimActivity");
  const said = adb("shell", "am", "instrument", "-w", "com.glim.a11y/.Probe");
  if (!said.includes("glim=ok")) {
    console.error(said.trim());
    process.exitCode = 1;
  } else {
    console.log(
      "android a11y: opened Settings from the tree, stepped a slider both ways, moved focus, explored by touch, found the fields",
    );
  }
  adb("uninstall", "com.glim.a11y");
} finally {
  rmSync(work, { recursive: true, force: true });
}
