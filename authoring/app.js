// Tutorlume Tutorial Author - UI. Edits a tutorial document; node positions live in localStorage (never in the file).
(function () {
  "use strict";
  const M = window.TutorlumeModel;
  const $ = (id) => document.getElementById(id);
  const state = { doc: null, sel: null, layout: {}, showJson: false, strings: {}, locale: "" }; // strings: locale -> string table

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
  const layoutKey = () => "tutorlume.layout." + (state.doc.id || "");
  function loadLayout() { try { state.layout = JSON.parse(localStorage.getItem(layoutKey()) || "{}"); } catch { state.layout = {}; } }
  const stringsKey = () => "tutorlume.strings." + (state.doc.id || "");
  function loadStrings() { try { state.strings = JSON.parse(localStorage.getItem(stringsKey()) || "{}"); } catch { state.strings = {}; } state.locale = ""; }
  function saveDraft() {
    try {
      localStorage.setItem("tutorlume.draft", JSON.stringify(state.doc)); localStorage.setItem(layoutKey(), JSON.stringify(state.layout));
      localStorage.setItem(stringsKey(), JSON.stringify(state.strings));
    } catch { /* storage may be off */ }
  }
  function setDoc(doc) {
    state.doc = doc; state.sel = doc.steps && doc.steps[0] ? doc.steps[0].id : null;
    loadLayout(); loadStrings(); renderAll();
  }
  // The translated title when a language is being edited, else the source title.
  function shownTitle(step) {
    const t = state.locale && state.strings[state.locale];
    return (t && t.steps && t.steps[step.id] && t.steps[step.id].title) || step.title || "(no title)";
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
        h("div", { class: "n" }, `${i + 1} · ${s.id}`), h("div", { class: "t" }, shownTitle(s)),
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
    if (state.locale) el.append(translationEditor());
    el.append(h("h2", {}, "Tutorial"), text(d, "id", "id", { onInput: () => { loadLayout(); for (const t of Object.values(state.strings)) t.tutorialId = d.id; } }), text(d, "title", "title"), text(d, "version", "version"), text(d, "description", "description", { multiline: true }),
      h("label", {}, "when a step is already done"),
      select(d.onAlreadyDone || "confirm", M.ON_ALREADY_DONE, (v) => { if (v === "confirm") delete d.onAlreadyDone; else d.onAlreadyDone = v; touch(); }),
      h("p", { style: "color:var(--dim);font-size:11px;margin:4px 0" }, "confirm: a step whose goal already holds when it is shown waits for Confirm step. advance: it completes at once, unseen."));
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
    el.append(h("h2", {}, "Learner levels"), h("div", { class: "caps" }, M.LEVELS.map((lv) => {
      const cb = h("input", { type: "checkbox", checked: (step.levels || []).includes(lv) });
      cb.addEventListener("change", () => { const set = new Set(step.levels || []); cb.checked ? set.add(lv) : set.delete(lv); step.levels = M.LEVELS.filter((x) => set.has(x)); if (!step.levels.length) delete step.levels; touch(); });
      return h("label", {}, cb, lv);
    })), h("p", { style: "color:var(--dim);font-size:11px;margin:4px 0" }, "Leave all unchecked to show the step to every level; otherwise it is skipped for the others."));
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
  // ---- translations ------------------------------------------------------------------------------
  function translationEditor() {
    const t = state.strings[state.locale], d = state.doc;
    const box = h("div", { class: "box" });
    const progress = M.translationProgress(d, t);
    box.append(h("h2", { style: "margin-top:2px" }, `Translation · ${state.locale}`),
      h("p", { style: "color:var(--dim);margin:0 0 4px" }, `${progress.done} of ${progress.total} texts translated. Empty fields keep the source text.`));
    const tfield = (label, source, get, set, multiline) => {
      const input = multiline ? h("textarea") : h("input", { type: "text" });
      input.value = get() || "";
      input.addEventListener("input", () => { set(input.value); touch(); renderLocale(); });
      return h("div", {}, h("label", {}, label), h("div", { class: "src" }, source || "(empty in the source)"), input);
    };
    box.append(tfield("title", d.title, () => t.title, (v) => M.setTopText(t, null, "title", v)),
      tfield("description", d.description, () => t.description, (v) => M.setTopText(t, null, "description", v), true));
    const messages = h("details", {}, h("summary", {}, "Messages the runtime shows"));
    for (const k of M.MESSAGE_KEYS) messages.append(tfield(k, "", () => (t.messages || {})[k], (v) => M.setTopText(t, "messages", k, v)));
    box.append(messages);
    const step = d.steps.find((s) => s.id === state.sel);
    if (step) {
      box.append(h("label", { style: "margin-top:10px" }, `Step ${d.steps.indexOf(step) + 1} · ${step.id}`));
      for (const k of ["title", "description", "hint"]) {
        box.append(tfield(k, step[k], () => ((t.steps || {})[step.id] || {})[k], (v) => M.setStepText(t, step.id, k, v), k === "description"));
      }
    }
    box.append(h("div", { class: "row", style: "margin-top:8px" }, h("button", { class: "danger", onclick: () => {
      if (!confirm(`Delete the '${state.locale}' translation?`)) return;
      delete state.strings[state.locale]; state.locale = ""; renderLocale(); renderAll();
    } }, "Delete this translation")));
    return box;
  }
  function renderLocale() {
    const sel = $("locale"); sel.innerHTML = "";
    sel.append(h("option", { value: "", selected: state.locale === "" }, "Source text"));
    for (const code of Object.keys(state.strings).sort()) {
      const p = M.translationProgress(state.doc, state.strings[code]);
      sel.append(h("option", { value: code, selected: code === state.locale }, `${code} (${p.done}/${p.total})`));
    }
    $("bSaveStrings").disabled = !state.locale;
  }
  function addLocale(code) {
    if (!/^[A-Za-z]{2,3}([-_][A-Za-z0-9]{2,8})*$/.test(code || "")) return false;
    if (!state.strings[code]) state.strings[code] = M.newStrings(state.doc, code);
    state.locale = code; renderLocale(); renderAll(); return true;
  }
  $("locale").onchange = (e) => { state.locale = e.target.value; renderLocale(); renderAll(); };
  $("bLang").onclick = () => { const code = (prompt("Language code (for example fr, pt-BR, de):") || "").trim(); if (code && !addLocale(code)) alert("Not a valid language code."); };
  $("bSaveStrings").onclick = () => {
    const t = state.strings[state.locale]; if (!t) return;
    const blob = new Blob([JSON.stringify(M.cleanStrings(t), null, 2) + "\n"], { type: "application/json" });
    const a = h("a", { href: URL.createObjectURL(blob), download: `${state.doc.id || "tutorial"}.${state.locale}.strings.json` }); a.click(); URL.revokeObjectURL(a.href);
  };

  // ---- panel labels (kind "ui"), independent of the open tutorial ---------------------------------
  const ui = { tables: {}, locale: "" };
  try { ui.tables = JSON.parse(localStorage.getItem("tutorlume.ui") || "{}"); } catch { /* storage may be off */ }
  const saveUiDraft = () => { try { localStorage.setItem("tutorlume.ui", JSON.stringify(ui.tables)); } catch { /* storage may be off */ } };

  function addUiLocale(code) {
    if (!M.LOCALE_PATTERN.test(code || "")) return false;
    if (!ui.tables[code]) ui.tables[code] = M.newUi(code);
    ui.locale = code; saveUiDraft(); renderUi(); return true;
  }
  function renderUi() {
    const dlg = $("uiDialog"); dlg.innerHTML = "";
    if (!ui.tables[ui.locale]) ui.locale = Object.keys(ui.tables).sort()[0] || "";
    const table = ui.tables[ui.locale];
    const select = h("select", {}, Object.keys(ui.tables).sort().map((c) => h("option", { value: c, selected: c === ui.locale }, c)));
    select.addEventListener("change", () => { ui.locale = select.value; renderUi(); });
    const summary = h("p", { style: "color:var(--dim)" });
    const save = h("button", { onclick: () => {
      const blob = new Blob([JSON.stringify(M.cleanUi(table), null, 2) + "\n"], { type: "application/json" });
      const a = h("a", { href: URL.createObjectURL(blob), download: `tutorlume.${ui.locale}.ui.json` }); a.click(); URL.revokeObjectURL(a.href);
    } }, "Save labels");
    dlg.append(h("h2", {}, "Panel labels"), h("div", { class: "row" }, select,
      h("button", { onclick: () => { const code = (prompt("Language code (for example fr, pt-BR, de):") || "").trim(); if (code && !addUiLocale(code)) alert("Not a valid language code."); } }, "+ Language"),
      h("button", { onclick: () => $("file").click() }, "Open…"), save, h("button", { onclick: () => dlg.close() }, "Close")), summary);
    if (!table) { summary.textContent = "Add a language, or open a *.ui.json table."; save.disabled = true; return; }
    const rows = {};
    const check = () => {
      const issues = M.validateUi(table);
      const errors = issues.filter((i) => i.severity === "error");
      for (const [key, row] of Object.entries(rows)) {
        const issue = errors.find((i) => i.path === "/strings/" + key);
        row.className = issue ? "bad" : ""; row.title = issue ? issue.message : "";
      }
      const missing = issues.filter((i) => i.code === "ui.missing_label").length;
      const total = Object.keys(M.UI_ENGLISH).length;
      summary.textContent = `${total - missing} of ${total} labels translated; empty ones stay in English.` + (errors.length ? ` ${errors.length} problem(s): ${errors[0].message}.` : "");
      save.disabled = errors.length > 0;
    };
    const body = h("table");
    for (const [key, english] of Object.entries(M.UI_ENGLISH)) {
      const input = h("input", { type: "text" }); input.value = table.strings[key] || "";
      input.addEventListener("input", () => { if (input.value) table.strings[key] = input.value; else delete table.strings[key]; saveUiDraft(); check(); });
      rows[key] = h("tr", {}, h("td", {}, english, h("div", { class: "src" }, key)), h("td", {}, input));
      body.append(rows[key]);
    }
    dlg.append(body); check();
  }
  $("bUi").onclick = () => { renderUi(); $("uiDialog").showModal(); };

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
    const t = state.locale && state.strings[state.locale];
    const l10n = t ? M.validateStrings(state.doc, t) : [];
    const l10nBad = l10n.filter((i) => i.severity !== "info");
    $("status").textContent = issues.length + l10nBad.length ? `${issues.length + l10nBad.length} problem(s)` : "valid";
    if (state.showJson) { box.append(h("pre", {}, JSON.stringify(M.clean(state.doc), null, 2))); return; }
    const untranslated = l10n.filter((i) => i.code === "l10n.untranslated_step").length;
    for (const i of l10nBad) box.append(h("div", { class: i.severity === "warning" ? "warn" : "" }, h("b", {}, i.code), `  [${state.locale}] ${i.path || "/"}  ${i.message}`));
    if (t && untranslated) box.append(h("div", { class: "info" }, `${untranslated} step(s) have no translation in '${state.locale}' yet.`));
    if (!issues.length) { if (!l10nBad.length) box.append(h("div", { class: "ok" }, "✓ The tutorial is valid.")); return; }
    for (const i of issues) {
      box.append(h("div", { class: "issue", onclick: () => { const m = /^\/steps\/(\d+)/.exec(i.path); if (m && state.doc.steps[+m[1]]) { state.sel = state.doc.steps[+m[1]].id; renderAll(); } } },
        h("b", {}, i.code), `  ${i.path || "/"}  ${i.message}`));
    }
  }
  function touch() { saveDraft(); renderGraph(); renderProblems(); }
  function renderAll() { renderGraph(); renderInspector(); renderProblems(); renderLocale(); saveDraft(); }

  // ---- toolbar ---------------------------------------------------------------------------------
  $("bNew").onclick = () => setDoc(M.newTutorial());
  $("bAdd").onclick = () => { const s = M.newStep(state.doc.steps); state.doc.steps.push(s); state.sel = s.id; renderAll(); };
  $("bJson").onclick = () => { state.showJson = !state.showJson; renderProblems(); };
  $("bOpen").onclick = () => $("file").click();
  // Opens a tutorial and/or string tables (kind "strings"); tables attach to the tutorial they name.
  async function openFiles(files) {
    const docs = [];
    for (const f of files) { try { docs.push(JSON.parse(await f.text())); } catch (err) { alert(`${f.name} is not valid JSON: ${err.message}`); } }
    for (const t of docs.filter((x) => x && x.kind === "ui")) {
      const bad = M.validateUi(t).find((i) => i.code === "ui.wrong_document" || i.code === "ui.bad_locale");
      if (bad) { alert(`Panel-label table rejected: ${bad.message}`); continue; }
      ui.tables[t.locale] = t; ui.locale = t.locale; saveUiDraft(); renderUi();
      if (!$("uiDialog").open) $("uiDialog").showModal();
    }
    const tutorial = docs.find((x) => x && x.kind !== "strings" && x.kind !== "ui");
    if (tutorial) setDoc(tutorial);
    for (const t of docs.filter((x) => x && x.kind === "strings")) {
      if (t.tutorialId !== state.doc.id) { alert(`The string table '${t.locale}' belongs to '${t.tutorialId}', not to '${state.doc.id}'.`); continue; }
      if (typeof t.locale !== "string" || !t.locale) { alert("A string table needs a locale."); continue; }
      state.strings[t.locale] = t; state.locale = t.locale;
    }
    renderAll();
  }
  $("file").onchange = async (e) => { await openFiles([...e.target.files]); e.target.value = ""; };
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

  try { setDoc(JSON.parse(localStorage.getItem("tutorlume.draft")) || M.newTutorial()); } catch { setDoc(M.newTutorial()); }
  window.__author = { state, ui, addUiLocale, setDoc, addLocale, openFiles, validate: () => M.validate(state.doc), exportJson: () => JSON.stringify(M.clean(state.doc), null, 2) };
})();
