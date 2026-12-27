// @ts-check
// Typing into a Glim text field in Chrome. Serves the web build of the
// text example, drives the page over the DevTools protocol (click the
// field, insert text, Backspace) and reads the values the example logs.
//
//   node tools/web-text-e2e.mjs
//
// Env: GLIM_BUILD_DIR, WEBGPU_ANGLE, CHROME_BIN.
import { openPage } from "./web-page.mjs";

const { send, evaluate, until, click, logs, origin, close } = await openPage({ name: "text", width: 480, height: 320 });

// The field sits at the top left; tap until the app is up and the text
// bridge holds focus.
await until(async () => {
  await click(40, 16);
  return (await evaluate("document.activeElement === Module.glimTextInput")) === true;
}, "focused the field");
await send("Input.insertText", { text: "glim" });
await until(async () => logs.includes("text value glim"), "typed glim");
await send("Input.dispatchKeyEvent", { type: "rawKeyDown", key: "Backspace", code: "Backspace", windowsVirtualKeyCode: 8 });
await send("Input.dispatchKeyEvent", { type: "keyUp", key: "Backspace", code: "Backspace", windowsVirtualKeyCode: 8 });
await until(async () => logs.includes("text value gli"), "deleted backward");

// Glim's edit menu: select all, right-click the field, pick Cut (the
// first item); the field empties and the system clipboard holds the text.
await send("Browser.grantPermissions", {
  origin,
  permissions: ["clipboardReadWrite", "clipboardSanitizedWrite"],
});
await send("Input.dispatchKeyEvent", { type: "rawKeyDown", key: "a", code: "KeyA", windowsVirtualKeyCode: 65, modifiers: 4, commands: ["selectAll"] });
await send("Input.dispatchKeyEvent", { type: "keyUp", key: "a", code: "KeyA", windowsVirtualKeyCode: 65, modifiers: 4 });
await new Promise((r) => setTimeout(r, 500));
for (const type of ["mousePressed", "mouseReleased"]) {
  await send("Input.dispatchMouseEvent", { type, x: 60, y: 16, button: "right", clickCount: 1 });
}
await new Promise((r) => setTimeout(r, 500));
await click(78, 30);
await until(async () => logs.includes("text value "), "cut the field from the menu");
await until(
  async () => (await send("Runtime.evaluate", { expression: "navigator.clipboard.readText()", awaitPromise: true, returnByValue: true }).then((/** @type {any} */ m) => m.result.result.value)) === "gli",
  "put the cut text on the clipboard",
);

// Text copied elsewhere reaches the edit menu's Paste (the only item on an
// empty field) once the page regains focus.
await evaluate(`navigator.clipboard.writeText("web clip").then(() => window.dispatchEvent(new Event("focus")))`);
await new Promise((r) => setTimeout(r, 500));
for (const type of ["mousePressed", "mouseReleased"]) {
  await send("Input.dispatchMouseEvent", { type, x: 60, y: 16, button: "right", clickCount: 1 });
}
await new Promise((r) => setTimeout(r, 500));
await click(78, 30);
await until(async () => logs.includes("text value web clip"), "pasted from the edit menu");

// IME composition: marked text shows in the field, and the commit
// replaces it.
await send("Input.imeSetComposition", { text: "にほん", selectionStart: 3, selectionEnd: 3 });
await until(async () => logs.includes("text value web clipにほん"), "showed the composition");
await send("Input.insertText", { text: "日本" });
await until(async () => logs.includes("text value web clip日本"), "committed the composition");

console.log("web text: focused, typed glim, deleted to gli, cut gli and pasted from the edit menu, composed 日本");
await close();
