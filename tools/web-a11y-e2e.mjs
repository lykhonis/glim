// @ts-check
// The web shell's accessibility tree in Chrome: reads what a screen reader
// reads (the browser's own computed tree) and acts as one does.
//
//   node tools/web-a11y-e2e.mjs
//
// Env: GLIM_BUILD_DIR, WEBGPU_ANGLE, CHROME_BIN.
import { fail, openPage } from "./web-page.mjs";

const { send, evaluate, until, click, close } = await openPage({ name: "classic", width: 1024, height: 640 });
await send("Accessibility.enable");
await send("DOM.enable");

/** @typedef {{ role: string, name: string, id: number }} Node */
/** @returns {Promise<Node[]>} */
const tree = async () =>
  /** @type {any} */ (await send("Accessibility.getFullAXTree")).result.nodes
    .filter((/** @type {any} */ n) => !n.ignored)
    .map((/** @type {any} */ n) => ({
      role: n.role?.value ?? "",
      name: n.name?.value ?? "",
      id: n.backendDOMNodeId,
    }));
/** @param {string} role @param {string} name */
const find = async (role, name) => (await tree()).find((n) => n.role === role && n.name === name);
/** What a reader speaks as the control's value. @param {string} name */
const spoken = (name) => evaluate(`document.querySelector('[aria-label="${name}"]')?.getAttribute("aria-valuetext")`);
/** @param {Node} node @param {string} body */
const act = async (node, body) => {
  const { object } = /** @type {any} */ (await send("DOM.resolveNode", { backendNodeId: node.id })).result;
  await send("Runtime.callFunctionOn", { objectId: object.objectId, functionDeclaration: `function () { ${body} }` });
};
/** @param {string} role @param {string} name */
const need = async (role, name) => (await find(role, name)) ?? fail(`no ${role} "${name}" in the tree`);

await until(async () => (await find("button", "Settings")) !== undefined, "published the Dock's Settings button");

// The twin lies over what it names: a real click at its centre lands on
// the canvas, not on the twin.
await act(await need("button", "Settings"), "window.glimTwin = this");
const at = await evaluate(`(() => { const r = window.glimTwin.getBoundingClientRect();
  return [r.x + r.width / 2, r.y + r.height / 2, document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2)?.id]; })()`);
if (Math.abs(at[0] - 698) > 2 || Math.abs(at[1] - 580) > 2) fail(`Settings lies at ${at[0]}, ${at[1]}`);
if (at[2] !== "glim") fail(`the mouse hits ${at[2]}, not the canvas`);

// Activating the twin opens the window.
await act(await need("button", "Settings"), "this.click()");
await until(async () => (await find("slider", "Shadow size")) !== undefined, "opened Settings from the tree");
const before = (await spoken("Shadow size"));
if (before !== "0.5") fail(`Shadow size starts at ${before}`);

// Stepping the slider steps the app's value, and the tree says so.
await act(await need("slider", "Shadow size"), "this.stepUp(); this.dispatchEvent(new Event('input', { bubbles: true }))");
await until(async () => (await spoken("Shadow size")) === "0.75", "stepped Shadow size up");
await act(await need("slider", "Shadow size"), "this.stepDown(); this.dispatchEvent(new Event('input', { bubbles: true }))");
await until(async () => (await spoken("Shadow size")) === "0.5", "stepped Shadow size down");

// Focus goes both ways: the reader's cursor takes the app's focus with it,
// so a key steps the slider it is on, once.
await act(await need("slider", "Shadow darkness"), "this.focus()");
const darkness = Number(await spoken("Shadow darkness"));
await send("Input.dispatchKeyEvent", { type: "rawKeyDown", key: "ArrowRight", code: "ArrowRight", windowsVirtualKeyCode: 39 });
await send("Input.dispatchKeyEvent", { type: "keyUp", key: "ArrowRight", code: "ArrowRight", windowsVirtualKeyCode: 39 });
await until(async () => Number(await spoken("Shadow darkness")) === darkness + 0.25, "stepped the slider the reader is on");
if ((await spoken("Shadow size")) !== "0.5") fail("the key also stepped Shadow size");
const active = await evaluate("document.activeElement.getAttribute('aria-label')");
if (active !== "Shadow darkness") fail(`the page's focus is on ${active}`);

// Done takes the sliders out of the tree.
await act(await need("button", "Done"), "this.click()");
await until(async () => (await find("slider", "Shadow size")) === undefined, "closed Settings");

// The field being edited reads as one text box, by name.
await click(512, 143);
await until(async () => (await evaluate("document.activeElement === Module.glimTextInput")) === true, "focused Title");
await until(async () => (await tree()).filter((n) => n.role === "textbox" && n.name === "Title").length === 1, "named the edited field Title");

console.log("web a11y: read the tree, opened Settings, stepped a slider both ways, followed focus, named the edited field");
await close();
