// Ruvyxo Tutorial Author - UI. Edits a tutorial document; node positions live in localStorage (never in the file).
(function () {
  "use strict";
  const M = window.RuvyxoModel;
  const $ = (id) => document.getElementById(id);
  const state = { doc: null, sel: null, layout: {}, showJson: false };

  function h(tag, attrs, ...kids) {
    const el = document.createElement(tag);
    for (const [k, v] of Object.entries(attrs || {})) {
      if (k === "class") el.className = v;
      else if (k.startsWith("on")) el.addEventListener(k.slice(2), v);
      else if (v !== undefined && v !== false) el[k] = v;
    }
    for (const kid of kids.flat()) if (kid !== null && kid !== undefined) el.append(kid);
    return el;
  }

  // ---- persistence -------------------------------------------------------------------------
  const layoutKey = () => "ruvyxo.layout." + (state.doc.id || "");
  function loadLayout() { try { state.layout = JSON.parse(localStorage.getItem(layoutKey()) || "{}"); } catch { state.layout = {}; } }
  function saveDraft() {
    try { localStorage.setItem("ruvyxo.draft", JSON.stringify(state.doc)); localStorage.setItem(layoutKey(), JSON.stringify(state.layout)); } catch { /* storage may be off */ }
  }
  function setDoc(doc) {
    state.doc = doc; state.sel = doc.steps && doc.steps[0] ? doc.steps[0].id : null;
    loadLayout(); renderAll();
  }
  function pos(step, index) {
    if (!state.layout[step.id]) state.layout[step.id] = { x: 40 + (index % 3) * 270, y: 40 + Math.floor(index / 3) * 170 };
    return state.layout[step.id];
  }

  // ---- graph -------------------------------------------------------------------------------
  const SVGNS = "http://www.w3.org/2000/svg";
  function renderGraph() {
    const canvas = $("canvas"); const svg = $("edges");
    canvas.querySelectorAll(".node").forEach((n) => n.remove());
    const issues = M.validate(state.doc);
    const badSteps = new Set(issues.map((i) => (/^\/steps\/(\d+)/.exec(i.path) || [])[1]).filter(Boolean).map(Number));
    nodeEls = {};
    (state.doc.steps || []).forEach((s, i) => {
      const p = pos(s, i);
      const node = h("div", { class: "node" + (s.id === state.sel ? " sel" : "") + (badSteps.has(i) ? " bad" : ""), style: `left:${p.x}px;top:${p.y}px` },
        h("div", { class: "n" }, `${i + 1} · ${s.id}`), h("div", { class: "t" }, s.title || "(no title)"),
        h("div", { class: "g" }, s.goal ? s.goal.type : "no goal"));
      node.addEventListener("pointerdown", (e) => startDrag(e, s, node));
      canvas.append(node);
      nodeEls[s.id] = node;
    });
    const last = state.doc.steps[state.doc.steps.length - 1];
    const lp = last ? pos(last, state.doc.steps.length - 1) : { x: 40, y: 40 };
    const endPos = state.layout["$end"] || { x: lp.x + 250 + (state.doc.steps.length % 3 === 0 ? -520 : 0), y: lp.y + (state.doc.steps.length % 3 === 0 ? 170 : 0) };
    const end = h("div", { class: "node end", style: `left:${endPos.x}px;top:${endPos.y}px` }, "end");
    canvas.append(end); nodeEls["$end"] = end;
    drawEdges();
  }
  let nodeEls = {};
  function drawEdges() {
    const svg = $("edges");
    const rects = {};
    for (const [id, el] of Object.entries(nodeEls)) rects[id] = { x: parseFloat(el.style.left), y: parseFloat(el.style.top), w: el.offsetWidth, h: el.offsetHeight };
    svg.innerHTML = '<defs><marker id="ar" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0 0L10 5L0 10z" fill="#8b92a3"/></marker></defs>';
    for (const e of M.edges(state.doc)) {
      const a = rects[e.from], b = rects[e.to];
      if (!a || !b) continue;
      const x1 = a.x + a.w, y1 = a.y + a.h / 2, x2 = b.x, y2 = b.y + b.h / 2;
      const back = x2 < x1;
      const d = back ? `M${a.x + a.w / 2} ${a.y + a.h} C${a.x + a.w / 2} ${a.y + a.h + 60} ${b.x + b.w / 2} ${b.y + b.h + 60} ${b.x + b.w / 2} ${b.y + b.h}`
        : `M${x1} ${y1} C${x1 + 60} ${y1} ${x2 - 60} ${y2} ${x2} ${y2}`;
      const path = document.createElementNS(SVGNS, "path");
      path.setAttribute("d", d); path.setAttribute("fill", "none"); path.setAttribute("marker-end", "url(#ar)");
      path.setAttribute("stroke", e.kind === "branch" ? "#f5a524" : e.kind === "goto" ? "#5aa2ff" : "#555c6b");
      path.setAttribute("stroke-width", e.kind === "flow" ? "1.3" : "2"); if (e.kind === "flow") path.setAttribute("stroke-dasharray", "5 4");
      svg.append(path);
      if (e.when) {
        const t = document.createElementNS(SVGNS, "text");
        t.setAttribute("x", back ? (a.x + b.x) / 2 + 100 : (x1 + x2) / 2); t.setAttribute("y", back ? Math.max(a.y, b.y) + 100 : (y1 + y2) / 2 - 6);
        t.setAttribute("fill", "#f5a524"); t.setAttribute("font-size", "11"); t.setAttribute("text-anchor", "middle"); t.textContent = "if " + e.when;
        svg.append(t);
      }
    }
  }
  function startDrag(ev, step, node) {
    state.sel = step.id; const p = state.layout[step.id];
    const sx = ev.clientX, sy = ev.clientY, ox = p.x, oy = p.y; let moved = false;
    const move = (e) => { moved = true; p.x = Math.max(0, ox + e.clientX - sx); p.y = Math.max(0, oy + e.clientY - sy); node.style.left = p.x + "px"; node.style.top = p.y + "px"; drawEdges(); };
    const up = () => { window.removeEventListener("pointermove", move); window.removeEventListener("pointerup", up); saveDraft(); renderGraph(); renderInspector(); };
    window.addEventListener("pointermove", move); window.addEventListener("pointerup", up);
  }

  // ---- inspector widgets ---------------------------------------------------------------------
  function text(obj, key, label, opts = {}) {
    const input = opts.multiline ? h("textarea") : h("input", { type: "text" });
    input.value = obj[key] === undefined ? "" : obj[key];
    input.addEventListener("input", () => { obj[key] = input.value; if (opts.onInput) opts.onInput(input.value); touch(); });
    return h("div", {}, h("label", {}, label), input);
  }
  function select(value, options, onChange) {
    const s = h("select", {}, options.map((o) => h("option", { value: o, selected: o === value }, o)));
    s.addEventListener("change", () => onChange(s.value)); return s;
  }
  function refEditor(obj, key) {
    const r = obj[key] || (obj[key] = { name: "" });
    const name = h("input", { type: "text", placeholder: "object name", value: r.name || "" });
    const type = h("input", { type: "text", placeholder: "type (optional)", value: r.objectType || "" });
    name.addEventListener("input", () => { r.name = name.value; touch(); });
    type.addEventListener("input", () => { if (type.value) r.objectType = type.value; else delete r.objectType; touch(); });
    return h("div", { class: "row" }, name, type);
  }
  function jsonEditor(obj, key) {
    const input = h("input", { type: "text", value: JSON.stringify(obj[key]) });
    input.addEventListener("input", () => { try { obj[key] = JSON.parse(input.value); } catch { obj[key] = input.value; } touch(); });
    return input;
  }
  function field(obj, key, kind, label) {
    if (kind === "object") return h("div", {}, h("label", {}, label), refEditor(obj, key));
    if (kind === "json") return h("div", {}, h("label", {}, label + " (JSON)"), jsonEditor(obj, key));
    return text(obj, key, label);
  }
  function conditionEditor(parent, key, label) {
    const c = parent[key];
    const box = h("div", { class: "box" });
    box.append(h("div", { class: "row" }, h("label", {}, label), select(c.type, Object.keys(M.CONDITIONS), (t) => { parent[key] = M.newCondition(t); touch(); renderInspector(); })));
    for (const f of M.CONDITIONS[c.type] || []) {
      const name = f.replace("?", "");
      if (name === "object") box.append(field(c, "object", "object", "object"));
      else if (name === "value") box.append(field(c, "value", "json", "value"));
      else if (name === "conditions") {
        c.conditions.forEach((_, i) => box.append(h("div", { class: "row" }, h("div", {}, conditionEditor(c.conditions, i, `#${i + 1}`)),
          h("button", { class: "danger", title: "Remove", onclick: () => { c.conditions.splice(i, 1); touch(); renderInspector(); } }, "✕"))));
        box.append(h("button", { onclick: () => { c.conditions.push({ type: "manual" }); touch(); renderInspector(); } }, "+ condition"));
      } else if (name === "condition") box.append(conditionEditor(c, "condition", "inner"));
      else if (name === "action") box.append(h("div", {}, h("label", {}, "action"), select(c.action, Object.keys(M.CATALOG), (v) => { c.action = v; touch(); })));
      else box.append(text(c, name, name + (f.endsWith("?") ? " (optional)" : "")));
    }
    return box;
  }
  function actionsEditor(step, key, maxRisk, label) {
    const list = step[key] || [];
    const box = h("div", {}, h("h2", {}, label));
    list.forEach((a, i) => {
      const info = M.CATALOG[a.action]; const card = h("div", { class: "box" });
      card.append(h("div", { class: "row" }, h("b", {}, `${a.action}  (risk ${info ? info.risk : "?"})`), h("button", { class: "danger", onclick: () => { list.splice(i, 1); if (!list.length) delete step[key]; touch(); renderInspector(); } }, "✕")));
      a.args = a.args || {};
      for (const [n, kind] of Object.entries(info ? info.args : {})) card.append(field(a.args, n, kind, n));
      for (const [n, kind] of Object.entries((info && info.optional) || {})) card.append(field(a.args, n, kind, n + " (optional)"));
      box.append(card);
    });
    const options = Object.keys(M.CATALOG).filter((id) => M.CATALOG[id].risk <= maxRisk);
    const pick = select(options[0], options, () => {});
    box.append(h("div", { class: "row" }, pick, h("button", { onclick: () => { (step[key] = step[key] || []).push(M.newAction(pick.value)); touch(); renderInspector(); } }, "+ add")));
    return box;
  }

  function renderInspector() {
    const el = $("inspector"); el.innerHTML = "";
    const d = state.doc;
    el.append(h("h2", {}, "Tutorial"), text(d, "id", "id", { onInput: () => { loadLayout(); } }), text(d, "title", "title"), text(d, "version", "version"), text(d, "description", "description", { multiline: true }));
    const step = d.steps.find((s) => s.id === state.sel);
    if (!step) { el.append(h("p", { style: "color:var(--dim)" }, "Select a step in the graph.")); return; }
    const idx = d.steps.indexOf(step);
    el.append(h("h2", {}, `Step ${idx + 1}`),
      h("div", { class: "row" },
        h("button", { onclick: () => move(idx, -1) }, "↑ earlier"), h("button", { onclick: () => move(idx, 1) }, "↓ later"),
        h("button", { class: "danger", onclick: () => { M.removeStep(d, step.id); state.sel = d.steps[0] ? d.steps[0].id : null; renderAll(); } }, "Delete")));
    const idInput = h("input", { type: "text", value: step.id });
    idInput.addEventListener("change", () => { const old = step.id; M.renameStep(d, old, idInput.value); if (state.layout[old]) { state.layout[idInput.value] = state.layout[old]; delete state.layout[old]; } state.sel = idInput.value; renderAll(); });
    el.append(h("label", {}, "id"), idInput, text(step, "title", "title"), text(step, "description", "description", { multiline: true }), text(step, "hint", "hint"), text(step, "highlight", "highlight (e.g. editor.hierarchy)"));
    el.append(h("h2", {}, "Requires capabilities"), h("div", { class: "caps" }, M.CAPABILITIES.map((c) => {
      const cb = h("input", { type: "checkbox", checked: (step.requires || []).includes(c) });
      cb.addEventListener("change", () => { const set = new Set(step.requires || []); cb.checked ? set.add(c) : set.delete(c); step.requires = [...set]; if (!step.requires.length) delete step.requires; touch(); });
      return h("label", {}, cb, c);
    })));
    el.append(h("h2", {}, "Goal"));
    if (!step.goal) step.goal = { type: "manual" };
    el.append(conditionEditor(step, "goal", "type"));
    el.append(actionsEditor(step, "show", 1, "Show me (risk ≤ 1)"), actionsEditor(step, "doIt", 4, "Do it for me"));
    el.append(h("h2", {}, "Next"), nextEditor(step));
  }
  function nextEditor(step) {
    const ids = ["$end", ...state.doc.steps.map((s) => s.id)];
    const box = h("div", {});
    const branches = Array.isArray(step.next) ? step.next : typeof step.next === "string" ? [{ goto: step.next }] : [];
    if (!branches.length) box.append(h("p", { style: "color:var(--dim);margin:0 0 6px" }, "Default: continue with the next step in order."));
    branches.forEach((b, i) => {
      const card = h("div", { class: "box" });
      card.append(h("div", { class: "row" }, h("label", {}, "go to"), select(b.goto, ids, (v) => { b.goto = v; sync(); }), h("button", { class: "danger", onclick: () => { branches.splice(i, 1); sync(); renderInspector(); } }, "✕")));
      const has = !!b.when;
      const cb = h("input", { type: "checkbox", checked: has }); cb.addEventListener("change", () => { if (cb.checked) b.when = { type: "manual" }; else delete b.when; sync(); renderInspector(); });
      card.append(h("label", {}, cb, " only when…")); if (has) card.append(conditionEditor(b, "when", "condition"));
      box.append(card);
    });
    function sync() { step.next = branches.length ? branches : undefined; if (step.next === undefined) delete step.next; touch(); }
    box.append(h("button", { onclick: () => { branches.push({ goto: "$end" }); sync(); renderInspector(); } }, "+ branch"));
    box.append(h("p", { style: "color:var(--dim);font-size:11px" }, "Branches are tried in order; the first whose condition holds wins (no condition = always)."));
    return box;
  }
  function move(i, d) { const a = state.doc.steps, j = i + d; if (j < 0 || j >= a.length) return; [a[i], a[j]] = [a[j], a[i]]; renderAll(); }

  // ---- problems / json -------------------------------------------------------------------------
  function renderProblems() {
    const box = $("problems"); box.innerHTML = "";
    const issues = M.validate(state.doc);
    $("status").textContent = issues.length ? `${issues.length} problem(s)` : "valid";
    if (state.showJson) { box.append(h("pre", {}, JSON.stringify(M.clean(state.doc), null, 2))); return; }
    if (!issues.length) { box.append(h("div", { class: "ok" }, "✓ The tutorial is valid.")); return; }
    for (const i of issues) {
      box.append(h("div", { class: "issue", onclick: () => { const m = /^\/steps\/(\d+)/.exec(i.path); if (m && state.doc.steps[+m[1]]) { state.sel = state.doc.steps[+m[1]].id; renderAll(); } } },
        h("b", {}, i.code), `  ${i.path || "/"}  ${i.message}`));
    }
  }
  function touch() { saveDraft(); renderGraph(); renderProblems(); }
  function renderAll() { renderGraph(); renderInspector(); renderProblems(); saveDraft(); }

  // ---- toolbar ---------------------------------------------------------------------------------
  $("bNew").onclick = () => setDoc(M.newTutorial());
  $("bAdd").onclick = () => { const s = M.newStep(state.doc.steps); state.doc.steps.push(s); state.sel = s.id; renderAll(); };
  $("bJson").onclick = () => { state.showJson = !state.showJson; renderProblems(); };
  $("bOpen").onclick = () => $("file").click();
  $("file").onchange = async (e) => { const f = e.target.files[0]; if (!f) return; try { setDoc(JSON.parse(await f.text())); } catch (err) { alert("Not valid JSON: " + err.message); } e.target.value = ""; };
  $("bSave").onclick = () => {
    const blob = new Blob([JSON.stringify(M.clean(state.doc), null, 2) + "\n"], { type: "application/json" });
    const a = h("a", { href: URL.createObjectURL(blob), download: (state.doc.id || "tutorial") + ".tutorial.json" }); a.click(); URL.revokeObjectURL(a.href);
  };
  $("bSample").onclick = () => {
    const d = M.newTutorial(); d.id = "sample-branching"; d.title = "Branching sample"; d.description = "Shows a conditional branch.";
    d.steps = [
      { id: "make", title: "Create an object named Hero", description: "Add an empty object and name it Hero.", highlight: "editor.hierarchy", goal: { type: "object-exists", object: { name: "Hero" } },
        doIt: [{ action: "editor.create_object", args: { name: "Hero" } }], next: [{ when: { type: "component-exists", object: { name: "Hero" }, component: "Collider" }, goto: "finish" }] },
      { id: "collider", title: "Add a Collider", goal: { type: "component-exists", object: { name: "Hero" }, component: "Collider" }, doIt: [{ action: "editor.add_component", args: { object: { name: "Hero" }, component: "Collider" } }] },
      { id: "finish", title: "Done!", description: "Press Confirm to finish.", goal: { type: "manual" } },
    ]; setDoc(d);
  };

  try { setDoc(JSON.parse(localStorage.getItem("ruvyxo.draft")) || M.newTutorial()); } catch { setDoc(M.newTutorial()); }
  window.__author = { state, setDoc, validate: () => M.validate(state.doc), exportJson: () => JSON.stringify(M.clean(state.doc), null, 2) };
})();
