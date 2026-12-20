// Tutorlume Tutorial Authoring - document model and validator (no dependencies, runs in browsers and Node).
// The validator mirrors the core loader: same diagnostic codes, same rules.
(function (root) {
  "use strict";

  const CATALOG = {
    "editor.open_panel": { risk: 0, args: { panel: "string" } },
    "editor.focus_element": { risk: 0, args: { element: "string" } },
    "editor.select_object": { risk: 1, args: { object: "object" } },
    "editor.create_object": { risk: 2, args: { name: "string" }, optional: { objectType: "string" } },
    "editor.add_component": { risk: 2, args: { object: "object", component: "string" } },
    "editor.create_folder": { risk: 2, args: { path: "string" } },
    "editor.set_property": { risk: 3, args: { object: "object", property: "string", value: "json" }, optional: { component: "string" } },
    "editor.import_asset": { risk: 4, args: { path: "string" } },
    "host.run": { risk: 2, args: { name: "string" } },
  };
  const CAPABILITIES = ["selection.read", "objects.inspect", "ui.highlight", "actions.execute", "actions.undo", "events.subscribe", "ui.blocking", "timeline.inspect"];
  const CONDITIONS = {
    "manual": [],
    "selection-matches": ["object"],
    "object-exists": ["object"],
    "component-exists": ["object", "component"],
    "property-equals": ["object", "component?", "property", "value"],
    "property-changed": ["object", "component?", "property"],
    "event-received": ["event"],
    "action-succeeded": ["action"],
    "host": ["check"],
    "all": ["conditions"],
    "any": ["conditions"],
    "not": ["condition"],
  };
  const LEVELS = ["beginner", "intermediate", "advanced"];
  const MESSAGE_KEYS = ["manualFallback", "manualOnly", "actionCancelled", "actionFailed", "endlessLoop", "alreadyDone"];
  // What a step does when its goal already holds the moment it is shown; "confirm" is the default.
  const ON_ALREADY_DONE = ["confirm", "advance"];
  const STEP_TEXTS = ["title", "description", "hint"];
  const STEP_KEYS = ["id", "title", "description", "hint", "highlight", "requires", "goal", "show", "doIt", "next", "levels"];
  const ID_RE = /^[a-z0-9][a-z0-9._-]*$/;
  const isObj = (v) => v !== null && typeof v === "object" && !Array.isArray(v);

  function newTutorial() {
    return { schemaVersion: "1.0", id: "my-tutorial", version: "1.0.0", title: "My tutorial", description: "", steps: [newStep([])] };
  }

  function newStep(existing) {
    let n = existing.length + 1;
    const ids = new Set(existing.map((s) => s.id));
    while (ids.has("step-" + n)) n++;
    return { id: "step-" + n, title: "New step", description: "", goal: { type: "manual" } };
  }

  function newCondition(type) {
    const c = { type };
    const ref = () => ({ name: "Object" });
    switch (type) {
      case "selection-matches": case "object-exists": c.object = ref(); break;
      case "component-exists": c.object = ref(); c.component = "Component"; break;
      case "property-equals": c.object = ref(); c.property = "property"; c.value = 0; break;
      case "property-changed": c.object = ref(); c.property = "property"; break;
      case "event-received": c.event = "editor.example"; break;
      case "action-succeeded": c.action = "editor.create_object"; break;
      case "host": c.check = "app.check"; break;
      case "all": case "any": c.conditions = [{ type: "manual" }]; break;
      case "not": c.condition = { type: "manual" }; break;
    }
    return c;
  }

  function newAction(id) {
    const info = CATALOG[id];
    const args = {};
    for (const [k, t] of Object.entries(info.args)) args[k] = t === "object" ? { name: "Object" } : t === "json" ? 0 : "";
    return { action: id, args };
  }

  // Returns [{code, severity, path, message}]. Paths are JSON pointers into the document.
  function validate(doc) {
    const out = [];
    const err = (code, path, message) => out.push({ code, severity: "error", path, message });
    const keys = (obj, path, allowed) => {
      for (const k of Object.keys(obj)) if (!allowed.includes(k)) err("definition.unknown_key", path + "/" + k, `unknown property '${k}'`);
    };
    const str = (obj, key, path, required) => {
      const v = obj[key];
      if (v === undefined) { if (required) err("definition.missing_property", `${path}/${key}`, `missing required property '${key}'`); return null; }
      if (typeof v !== "string" || (required && v === "")) { err("definition.wrong_type", `${path}/${key}`, `'${key}' must be a non-empty string`); return null; }
      return v;
    };
    const ref = (v, path) => {
      if (!isObj(v)) { err("definition.wrong_type", path, "expected an object reference"); return false; }
      keys(v, path, ["name", "objectType"]);
      const name = str(v, "name", path, true);
      str(v, "objectType", path, false);
      return name !== null;
    };
    const cond = (v, path, depth) => {
      if (!isObj(v)) { err("definition.wrong_type", path, "a condition must be an object"); return; }
      if (depth > 16) { err("definition.too_deep", path, "conditions are nested too deeply"); return; }
      const t = str(v, "type", path, true);
      if (t === null) return;
      if (!(t in CONDITIONS)) { err("definition.unknown_condition", path + "/type", `unknown condition type '${t}'`); return; }
      const fields = CONDITIONS[t].map((f) => f.replace("?", ""));
      keys(v, path, ["type", ...fields]);
      for (const f of CONDITIONS[t]) {
        const name = f.replace("?", "");
        if (name === "object") ref(v.object, path + "/object");
        else if (name === "conditions") {
          if (!Array.isArray(v.conditions) || v.conditions.length === 0) err("definition.wrong_type", path + "/conditions", `'${t}' needs a non-empty 'conditions' array`);
          else v.conditions.forEach((c, i) => cond(c, `${path}/conditions/${i}`, depth + 1));
        } else if (name === "condition") {
          if (v.condition === undefined) err("definition.missing_property", path + "/condition", "'not' needs a 'condition'");
          else cond(v.condition, path + "/condition", depth + 1);
        } else if (name === "value") {
          if (v.value === undefined) err("definition.missing_property", path + "/value", "property-equals needs a 'value'");
        } else if (name === "action") {
          const a = str(v, "action", path, true);
          if (a !== null && !(a in CATALOG)) err("definition.unknown_action", path + "/action", `unknown action '${a}'`);
        } else str(v, name, path, !f.endsWith("?"));
      }
    };
    const actions = (list, path, maxRisk) => {
      if (list === undefined) return;
      if (!Array.isArray(list)) { err("definition.wrong_type", path, "expected an array of actions"); return; }
      list.forEach((item, i) => {
        const p = `${path}/${i}`;
        if (!isObj(item)) { err("definition.wrong_type", p, "an action must be an object"); return; }
        keys(item, p, ["action", "args"]);
        const id = str(item, "action", p, true);
        if (id === null) return;
        const info = CATALOG[id];
        if (!info) { err("definition.unknown_action", p + "/action", `unknown action '${id}'`); return; }
        if (item.args !== undefined && !isObj(item.args)) { err("definition.wrong_type", p + "/args", "'args' must be an object"); return; }
        if (info.risk > maxRisk) { err("definition.action_risk", p + "/action", `action '${id}' has risk ${info.risk} and is not allowed here`); return; }
        for (const name of Object.keys(info.args)) {
          if ((item.args || {})[name] === undefined) err("definition.missing_argument", `${p}/args/${name}`, `action '${id}' needs argument '${name}'`);
        }
      });
    };

    if (!isObj(doc)) return [{ code: "definition.wrong_type", severity: "error", path: "", message: "the tutorial document must be an object" }];
    keys(doc, "", ["$schema", "schemaVersion", "id", "title", "description", "version", "onAlreadyDone", "steps"]);
    const sv = str(doc, "schemaVersion", "", true);
    if (sv !== null && sv !== "1.0") err("definition.schema_version", "/schemaVersion", `unsupported schemaVersion '${sv}'`);
    const id = str(doc, "id", "", true);
    if (id && !ID_RE.test(id)) err("definition.invalid_id", "/id", "tutorial id must match ^[a-z0-9][a-z0-9._-]*$");
    str(doc, "title", "", true);
    str(doc, "description", "", false);
    str(doc, "version", "", false);
    const onDone = str(doc, "onAlreadyDone", "", false);
    if (onDone !== null && !ON_ALREADY_DONE.includes(onDone)) err("definition.invalid_value", "/onAlreadyDone", "'onAlreadyDone' must be confirm or advance");
    if (!Array.isArray(doc.steps) || doc.steps.length === 0) {
      err("definition.missing_property", "/steps", "'steps' must be a non-empty array");
      return out;
    }
    const seen = new Set();
    doc.steps.forEach((s, i) => {
      const p = `/steps/${i}`;
      if (!isObj(s)) { err("definition.wrong_type", p, "a step must be an object"); return; }
      keys(s, p, STEP_KEYS);
      const sid = str(s, "id", p, true);
      if (sid) {
        if (!ID_RE.test(sid)) err("definition.invalid_id", p + "/id", `step id '${sid}' must match ^[a-z0-9][a-z0-9._-]*$`);
        if (seen.has(sid)) err("definition.duplicate_step", p + "/id", `duplicate step id '${sid}'`);
        seen.add(sid);
      }
      if (s.levels !== undefined) {
        if (!Array.isArray(s.levels)) err("definition.wrong_type", p + "/levels", "'levels' must be an array of learner levels");
        else s.levels.forEach((l, li) => { if (!LEVELS.includes(l)) err("definition.unknown_level", p + "/levels/" + li, "level must be beginner, intermediate or advanced"); });
      }
      str(s, "title", p, true); str(s, "description", p, false); str(s, "hint", p, false); str(s, "highlight", p, false);
      if (s.requires !== undefined) {
        if (!Array.isArray(s.requires)) err("definition.wrong_type", p + "/requires", "'requires' must be an array of capability ids");
        else s.requires.forEach((c, k) => { if (!CAPABILITIES.includes(c)) err("definition.unknown_capability", `${p}/requires/${k}`, "unknown capability"); });
      }
      if (s.goal !== undefined) cond(s.goal, p + "/goal", 0);
      actions(s.show, p + "/show", 1);
      actions(s.doIt, p + "/doIt", 4);
      if (s.next !== undefined) {
        if (typeof s.next === "string") return;
        if (!Array.isArray(s.next)) { err("definition.wrong_type", p + "/next", "'next' must be a step id or an array of branches"); return; }
        s.next.forEach((b, k) => {
          const bp = `${p}/next/${k}`;
          if (!isObj(b)) { err("definition.wrong_type", bp, "a branch must be an object"); return; }
          keys(b, bp, ["when", "goto"]);
          str(b, "goto", bp, true);
          if (b.when !== undefined) cond(b.when, bp + "/when", 0);
        });
      }
    });
    doc.steps.forEach((s, i) => {
      if (!isObj(s) || s.next === undefined) return;
      const targets = typeof s.next === "string" ? [[s.next, `/steps/${i}/next`]] : Array.isArray(s.next) ? s.next.filter(isObj).map((b, k) => [b.goto, `/steps/${i}/next/${k}/goto`]) : [];
      for (const [t, path] of targets) if (typeof t === "string" && t !== "$end" && !seen.has(t)) err("definition.unknown_target", path, `unknown step '${t}'`);
    });
    return out;
  }

  // Edges for the graph: explicit branches, else the implicit step-by-step flow. "$end" is the end node.
  function edges(doc) {
    const list = [];
    (doc.steps || []).forEach((s, i) => {
      const nextId = doc.steps[i + 1] ? doc.steps[i + 1].id : "$end";
      if (typeof s.next === "string") list.push({ from: s.id, to: s.next, kind: "goto" });
      else if (Array.isArray(s.next)) {
        let defaultSeen = false;
        for (const b of s.next) {
          if (!b.when) defaultSeen = true;
          list.push({ from: s.id, to: b.goto, kind: b.when ? "branch" : "goto", when: b.when ? b.when.type : "" });
        }
        if (!defaultSeen) list.push({ from: s.id, to: nextId, kind: "flow" });
      } else list.push({ from: s.id, to: nextId, kind: "flow" });
    });
    return list;
  }

  // Renames a step id and updates every branch that points to it.
  function renameStep(doc, oldId, newId) {
    for (const s of doc.steps) {
      if (s.id === oldId) s.id = newId;
      if (s.next === oldId) s.next = newId;
      else if (Array.isArray(s.next)) for (const b of s.next) if (b.goto === oldId) b.goto = newId;
    }
  }

  // Removes a step; branches that pointed to it are dropped (a lone goto falls back to the flow).
  function removeStep(doc, id) {
    doc.steps = doc.steps.filter((s) => s.id !== id);
    for (const s of doc.steps) {
      if (s.next === id) delete s.next;
      else if (Array.isArray(s.next)) {
        s.next = s.next.filter((b) => b.goto !== id);
        if (s.next.length === 0) delete s.next;
      }
    }
  }

  // Drops empty optional strings and arrays so saved files stay minimal.
  function clean(doc) {
    const copy = JSON.parse(JSON.stringify(doc));
    for (const k of ["description", "version"]) if (copy[k] === "") delete copy[k];
    if (copy.onAlreadyDone !== undefined && Array.isArray(copy.steps)) { const steps = copy.steps; delete copy.steps; copy.steps = steps; } // keep steps last
    for (const s of copy.steps || []) {
      for (const k of ["description", "hint", "highlight"]) if (s[k] === "") delete s[k];
      for (const k of ["requires", "show", "doIt", "levels"]) if (Array.isArray(s[k]) && s[k].length === 0) delete s[k];
    }
    return copy;
  }

  // ---- localization: string tables (kind "strings"), mirrors core/src/localization.cpp ------------------

  function newStrings(doc, locale) {
    return { schemaVersion: "1.0", kind: "strings", tutorialId: doc.id, locale, steps: {} };
  }

  // Same diagnostics as the core's applyStrings (errors stop at the first document-level problem).
  function validateStrings(doc, strings) {
    const out = [];
    const add = (code, severity, path, message) => out.push({ code, severity, path, message });
    if (!isObj(strings) || strings.kind !== "strings" || strings.schemaVersion !== "1.0") {
      add("l10n.wrong_document", "error", "", "not a string table (expected kind 'strings' and schemaVersion 1.0)");
      return out;
    }
    if (strings.tutorialId !== doc.id) {
      add("l10n.wrong_tutorial", "error", "/tutorialId", `the string table belongs to tutorial '${strings.tutorialId}', not '${doc.id}'`);
      return out;
    }
    const text = (obj, key, path) => { if (obj[key] !== undefined && typeof obj[key] !== "string") add("l10n.wrong_type", "error", `${path}/${key}`, "expected a string"); };
    text(strings, "title", ""); text(strings, "description", "");
    if (strings.messages !== undefined) {
      if (!isObj(strings.messages)) add("l10n.wrong_type", "error", "/messages", "expected an object");
      else for (const k of MESSAGE_KEYS) text(strings.messages, k, "/messages");
    }
    const translated = new Set();
    if (strings.steps !== undefined) {
      if (!isObj(strings.steps)) add("l10n.wrong_type", "error", "/steps", "expected an object keyed by step id");
      else for (const [id, entry] of Object.entries(strings.steps)) {
        if (!(doc.steps || []).some((st) => st.id === id)) { add("l10n.unknown_step", "warning", "/steps/" + id, `the tutorial has no step '${id}'`); continue; }
        if (!isObj(entry)) { add("l10n.wrong_type", "error", "/steps/" + id, "expected an object"); continue; }
        for (const k of STEP_TEXTS) text(entry, k, "/steps/" + id);
        translated.add(id);
      }
    }
    for (const st of doc.steps || []) if (!translated.has(st.id)) add("l10n.untranslated_step", "info", "/steps/" + st.id, `step '${st.id}' has no translation and keeps its current text`);
    return out;
  }

  // Sets one translated text; an empty value removes it so the source text shows through.
  function setStepText(strings, stepId, field, value) {
    strings.steps = strings.steps || {};
    const entry = strings.steps[stepId] || (strings.steps[stepId] = {});
    if (value === "") delete entry[field]; else entry[field] = value;
    if (Object.keys(entry).length === 0) delete strings.steps[stepId];
  }
  function setTopText(strings, group, key, value) {
    const target = group ? (strings[group] = strings[group] || {}) : strings;
    if (value === "") delete target[key]; else target[key] = value;
    if (group && Object.keys(target).length === 0) delete strings[group];
  }

  // Counts translatable texts (those the source has) and how many the table covers.
  function translationProgress(doc, strings) {
    let total = 0, done = 0;
    const count = (source, translated) => { if (source) { total++; if (translated) done++; } };
    count(doc.title, strings.title); count(doc.description, strings.description);
    for (const st of doc.steps || []) for (const k of STEP_TEXTS) count(st[k], ((strings.steps || {})[st.id] || {})[k]);
    return { total, done };
  }

  // Drops empty texts and empty groups so saved tables stay minimal.
  function cleanStrings(strings) {
    const copy = JSON.parse(JSON.stringify(strings));
    for (const k of ["title", "description"]) if (copy[k] === "") delete copy[k];
    if (isObj(copy.messages)) { for (const k of Object.keys(copy.messages)) if (copy.messages[k] === "") delete copy.messages[k]; if (!Object.keys(copy.messages).length) delete copy.messages; }
    if (isObj(copy.steps)) for (const [id, entry] of Object.entries(copy.steps)) {
      if (isObj(entry)) for (const k of Object.keys(entry)) if (entry[k] === "") delete entry[k];
      if (!isObj(entry) || !Object.keys(entry).length) delete copy.steps[id];
    }
    return copy;
  }

  // ---- panel labels: tables of kind "ui". English is the catalog hosts have built in (test.mjs keeps it in sync).
  const UI_ENGLISH = {
    stepOf: "Step {0} of {1}",
    showMe: "Show me",
    doItForMe: "Do it for me",
    confirmStep: "Confirm step",
    skip: "Skip",
    restart: "Restart",
    allTutorials: "All tutorials",
    start: "Start",
    chooseTutorial: "Choose a tutorial",
    openFile: "Open file…",
    noTutorials: "No *.tutorial.json found",
    pickAndStart: "Pick a tutorial and press Start.",
    fileUnreadable: "The tutorial file could not be read.",
    invalidTutorial: "The tutorial is not valid:",
    language: "Language",
    level: "Level",
    hints: "Hints",
    languageAuto: "Auto",
    languageDefault: "Tutorial's own text",
    beginner: "Beginner",
    intermediate: "Intermediate",
    advanced: "Advanced",
    completedTitle: "Tutorial completed!",
    completedBody: "Nice work. You can restart it or pick another tutorial.",
    tutorialStopped: "The tutorial stopped.",
    confirmAction: "This action changes your place (you can undo it with Ctrl+Z). Let the tutorial do it?",
    confirmYes: "Yes, do it",
    confirmNo: "No",
    actionFailed: "The automatic action failed. Do this step by hand.",
    handOnly: "This step has to be done by hand.",
    lookAt: "Look at: {0}",
    windowExplorer: "the Explorer window",
    windowProperties: "the Properties window",
    windowOutput: "the Output window",
    commandsHelp: "Commands: [s]how me  [d]o it for me  [c]onfirm step  s[k]ip  [q]uit. Press Enter to refresh.",
    terminalStep: "Step {0}/{1}: {2}",
    terminalConfirm: "Run '{0}' for you? It changes your project.",
    terminalCompleted: "Tutorial completed!",
    terminalStopped: "Tutorial stopped: {0}",
    terminalYesNo: "[y/N]",
  };
  const LOCALE_PATTERN = /^[A-Za-z]{2,3}([-_][A-Za-z0-9]{2,8})*$/;
  const placeholders = (text) => (String(text).match(/\{\d+\}/g) || []).sort().join();

  function newUi(locale) { return { schemaVersion: "1.0", kind: "ui", locale, strings: {} }; }

  function validateUi(table) {
    const out = [];
    const add = (code, severity, path, message) => out.push({ code, severity, path, message });
    if (!isObj(table) || table.kind !== "ui" || table.schemaVersion !== "1.0" || !isObj(table.strings)) {
      add("ui.wrong_document", "error", "", "not a panel-label table (expected kind 'ui', schemaVersion 1.0 and strings)");
      return out;
    }
    if (typeof table.locale !== "string" || !LOCALE_PATTERN.test(table.locale)) add("ui.bad_locale", "error", "/locale", "not a language code");
    for (const [key, value] of Object.entries(table.strings)) {
      if (!Object.prototype.hasOwnProperty.call(UI_ENGLISH, key)) add("ui.unknown_label", "error", "/strings/" + key, `the panels have no label '${key}'`);
      else if (typeof value !== "string") add("ui.wrong_type", "error", "/strings/" + key, "expected a string");
      else if (value !== "" && placeholders(value) !== placeholders(UI_ENGLISH[key])) add("ui.placeholders", "error", "/strings/" + key, `use the same placeholders as '${UI_ENGLISH[key]}'`);
    }
    for (const key of Object.keys(UI_ENGLISH)) if (!table.strings[key]) add("ui.missing_label", "info", "/strings/" + key, `'${key}' stays in English`);
    return out;
  }

  function cleanUi(table) {
    const strings = {};
    for (const key of Object.keys(UI_ENGLISH)) if (table.strings[key]) strings[key] = table.strings[key];
    return { schemaVersion: "1.0", kind: "ui", locale: table.locale, strings };
  }

  const api = { ON_ALREADY_DONE, UI_ENGLISH, LOCALE_PATTERN, newUi, validateUi, cleanUi, LEVELS, MESSAGE_KEYS, newStrings, validateStrings, setStepText, setTopText, translationProgress, cleanStrings, CATALOG, CAPABILITIES, CONDITIONS, newTutorial, newStep, newCondition, newAction, validate, edges, renameStep, removeStep, clean };
  if (typeof module !== "undefined" && module.exports) module.exports = api;
  else root.TutorlumeModel = api;
})(typeof self !== "undefined" ? self : this);
