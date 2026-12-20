// Emits valid and deliberately broken documents with the codes the authoring validator reports (used by parity_test.py).
const M = require("./model.js");
const base = () => { const d = M.newTutorial(); d.steps.push(M.newStep(d.steps)); return JSON.parse(JSON.stringify(d)); };
const cases = [];
const add = (name, mut) => { const d = base(); mut(d); cases.push({ name, doc: d, codes: [...new Set(M.validate(d).map((e) => e.code))].sort() }); };
add("valid", () => {});
add("bad id", (d) => { d.steps[0].id = "Bad Id"; });
add("duplicate", (d) => { d.steps[1].id = d.steps[0].id; });
add("unknown target", (d) => { d.steps[0].next = "ghost"; });
add("unknown key", (d) => { d.steps[0].bogus = 1; });
add("unknown condition", (d) => { d.steps[0].goal = { type: "teleport" }; });
add("risky show", (d) => { d.steps[0].show = [M.newAction("editor.set_property")]; });
add("missing argument", (d) => { d.steps[0].doIt = [{ action: "editor.add_component", args: { object: { name: "A" } } }]; });
add("schema version", (d) => { d.schemaVersion = "9.9"; });
add("onAlreadyDone advance", (d) => { d.onAlreadyDone = "advance"; });
add("onAlreadyDone unknown", (d) => { d.onAlreadyDone = "later"; });
add("onAlreadyDone not a string", (d) => { d.onAlreadyDone = 1; });
add("unknown capability", (d) => { d.steps[0].requires = ["time.travel"]; });
add("empty all", (d) => { d.steps[0].goal = { type: "all", conditions: [] }; });
add("not without condition", (d) => { d.steps[0].goal = { type: "not" }; });
add("property-equals without value", (d) => { d.steps[0].goal = { type: "property-equals", object: { name: "A" }, property: "p" }; });
add("branch to end", (d) => { d.steps[0].next = [{ when: { type: "manual" }, goto: "$end" }]; });
for (const t of Object.keys(M.CONDITIONS)) add("goal " + t, (d) => { d.steps[0].goal = M.newCondition(t); });
for (const a of Object.keys(M.CATALOG)) add("doIt " + a, (d) => { d.steps[0].doIt = [M.newAction(a)]; });

// String tables: the core and the authoring validator must report the same codes.
const strings = [];
const addStrings = (name, mut) => {
  const doc = base(); doc.id = "t"; doc.steps[0].id = "a"; doc.steps[1].id = "b";
  const table = M.newStrings(doc, "en-XA"); mut(table, doc);
  strings.push({ name, doc, table, codes: [...new Set(M.validateStrings(doc, table).map((e) => e.code))].sort() });
};
addStrings("empty table", () => {});
addStrings("full", (t) => { t.title = "T"; t.description = "D"; t.steps = { a: { title: "A", description: "x", hint: "h" }, b: { title: "B" } }; });
addStrings("partial", (t) => { t.steps = { a: { title: "A" } }; });
addStrings("unknown step", (t) => { t.steps = { a: { title: "A" }, b: { title: "B" }, ghost: { title: "G" } }; });
addStrings("wrong tutorial", (t) => { t.tutorialId = "other"; });
addStrings("wrong kind", (t) => { t.kind = "tutorial"; });
addStrings("wrong schema", (t) => { t.schemaVersion = "2.0"; });
addStrings("title not a string", (t) => { t.title = 5; });
addStrings("messages not an object", (t) => { t.messages = "x"; });
addStrings("message not a string", (t) => { t.messages = { manualOnly: 3 }; });
addStrings("already-done message", (t) => { t.messages = { alreadyDone: "Done before" }; });
addStrings("steps not an object", (t) => { t.steps = []; });
addStrings("entry not an object", (t) => { t.steps = { a: "x", b: { title: "B" } }; });
addStrings("hint not a string", (t) => { t.steps = { a: { hint: 1 }, b: {} }; });
process.stdout.write(JSON.stringify({ cases, strings }));
