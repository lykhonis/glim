// @ts-nocheck
// The web shell's accessibility tree (A11y.cpp). The canvas is opaque to a
// screen reader, so every published element has an invisible twin over it:
// real roles, names, values and frames. The mouse passes through; what a
// screen reader does to a twin comes back as an A11yCommand.
addToLibrary({
  // Adds or updates twin `i`. Roles count as A11yRole does; flags are
  // 1 checked, 2 disabled, 4 adjustable.
  glim_web_a11y_node__deps: ['$UTF8ToString', 'glim_web_a11y_perform'],
  glim_web_a11y_node: (selector, i, parent, role, flags, label, value, x, y, w, h) => {
    const canvas = document.querySelector(UTF8ToString(selector));
    if (!canvas) return;
    let a11y = Module.glimA11y;
    if (!a11y) {
      const root = document.createElement("div");
      root.setAttribute("data-glim-a11y", "");
      root.style.cssText = "position:fixed;opacity:0;pointer-events:none;overflow:hidden";
      canvas.insertAdjacentElement("afterend", root);
      a11y = Module.glimA11y = { root, twins: [], setting: false };
    }
    const [TEXT, HEADING, BUTTON, SWITCH, SLIDER, TEXT_FIELD, IMAGE] = [1, 2, 3, 4, 5, 6, 7];
    const Command = { Activate: 0, Increment: 1, Decrement: 2, Focus: 3 };
    const adjustable = (flags & 4) !== 0;
    // A range input is the one control every screen reader can step.
    const tag = adjustable ? "input" : role === BUTTON || role === SWITCH ? "button" : "div";
    let twin = a11y.twins[i];
    if (!twin || twin.localName !== tag) {
      const el = document.createElement(tag);
      el.tabIndex = -1;
      el.style.cssText = "position:absolute;margin:0;padding:0;border:0;overflow:hidden;white-space:pre";
      const send = (command) => _glim_web_a11y_perform(a11y.twins.indexOf(el), command);
      el.addEventListener("focus", () => { if (!a11y.setting) send(Command.Focus); });
      if (adjustable) {
        el.type = "range";
        el.min = 0;
        el.max = 2;
        el.step = 1;
        el.value = 1;
        el.addEventListener("input", () => {
          const command = Number(el.value) > 1 ? Command.Increment : Command.Decrement;
          el.value = 1;
          send(command);
        });
        // Keys are the app's: only a screen reader moves the thumb.
        el.addEventListener("keydown", (e) => { if (e.key !== "Tab") e.preventDefault(); });
      } else {
        el.addEventListener("click", (e) => { e.stopPropagation(); send(Command.Activate); });
      }
      if (twin) {
        el.append(...twin.children);
        twin.replaceWith(el);
      }
      a11y.twins[i] = twin = el;
    }
    const attribute = (name, v) => {
      if (v === null) twin.removeAttribute(name);
      else if (twin.getAttribute(name) !== v) twin.setAttribute(name, v);
    };
    const name = UTF8ToString(label);
    const shown = UTF8ToString(value);
    const roles = { [HEADING]: "heading", [SWITCH]: "switch", [SLIDER]: "slider", [TEXT_FIELD]: "textbox", [IMAGE]: "img" };
    const text = role === TEXT || role === HEADING;
    attribute("role", adjustable ? null : roles[role] ?? (role === 0 ? "group" : null));
    attribute("aria-label", text || !name ? null : name);
    attribute("aria-level", role === HEADING ? "2" : null);
    attribute("aria-checked", role === SWITCH ? String((flags & 1) !== 0) : null);
    attribute("aria-disabled", flags & 2 ? "true" : null);
    attribute("aria-valuetext", adjustable || role === SLIDER ? shown : null);
    attribute("aria-valuenow", role === SLIDER && !adjustable ? String(Number(shown) || 0) : null);
    attribute("aria-description", role === BUTTON && shown ? shown : null);
    // Its own text node, first, so nested twins stay beside it.
    const content = text ? [name, shown].filter(Boolean).join(" ") : role === TEXT_FIELD ? shown : "";
    if (!adjustable) {
      if (!twin.glimText) twin.prepend((twin.glimText = document.createTextNode("")));
      if (twin.glimText.data !== content) twin.glimText.data = content;
    }
    const home = parent < 0 ? a11y.root : a11y.twins[parent];
    if (twin.parentNode !== home) home.appendChild(twin);
    const inner = parent < 0 ? { x: 0, y: 0 } : home.glimFrame;
    twin.glimFrame = { x, y };
    twin.glimRole = role;
    twin.glimName = name;
    twin.style.left = x - inner.x + "px";
    twin.style.top = y - inner.y + "px";
    twin.style.width = w + "px";
    twin.style.height = h + "px";
  },

  // Ends a publish of `count` twins, `focused` holding the app's focus (or
  // -1). The page's focus follows it only when it is already Glim's.
  glim_web_a11y_end__deps: ['$UTF8ToString'],
  glim_web_a11y_end: (selector, count, focused) => {
    const a11y = Module.glimA11y;
    if (!a11y) return;
    const canvas = document.querySelector(UTF8ToString(selector));
    if (canvas) {
      const at = canvas.getBoundingClientRect();
      for (const side of ["left", "top", "width", "height"]) a11y.root.style[side] = at[side] + "px";
    }
    for (const el of a11y.twins.splice(count)) el.remove();
    // The text bridge's <input> stands in for the field being edited, so it
    // takes the field's name and the twin steps aside.
    const TEXT_FIELD = 6;
    const twin = a11y.twins[focused];
    const input = Module.glimTextInput;
    const editing = twin && twin.glimRole === TEXT_FIELD && document.activeElement === input;
    for (const el of a11y.twins) {
      if (el === twin && editing) el.setAttribute("aria-hidden", "true");
      else el.removeAttribute("aria-hidden");
    }
    if (input) {
      if (editing) {
        input.removeAttribute("aria-hidden");
        input.setAttribute("aria-label", twin.glimName);
      } else {
        input.setAttribute("aria-hidden", "true");
      }
    }
    const active = document.activeElement;
    const ours = !active || active === document.body || active === canvas || a11y.root.contains(active);
    if (twin && !editing && ours && active !== twin && twin.glimRole !== TEXT_FIELD) {
      a11y.setting = true;
      twin.focus({ preventScroll: true });
      a11y.setting = false;
    }
  },
});
