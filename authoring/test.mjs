// Node test for the authoring model: node authoring/test.mjs (from the repo root or this folder).
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";
import assert from "node:assert/strict";
const require = createRequire(import.meta.url);
const M = require("./model.js");
import { fileURLToPath } from "node:url";
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");

// 1) Every shipped tutorial validates clean.
const docs = [];
docs.push(["examples/first-object", JSON.parse(fs.readFileSync(path.join(root, "examples/first-object.tutorial.json"), "utf8"))]);
docs.push(["unreal/first-actor", JSON.parse(fs.readFileSync(path.join(root, "hosts/unreal/TutorlumeTutorial/Content/Tutorials/first-actor.tutorial.json"), "utf8"))]);
for (const f of fs.readdirSync(path.join(root, "conformance/vectors"))) {
  const v = JSON.parse(fs.readFileSync(path.join(root, "conformance/vectors", f), "utf8"));
  if (v.tutorial) docs.push(["vector/" + f, v.tutorial]);
}
for (const [name, doc] of docs) assert.deepEqual(M.validate(doc), [], name);

// 2) Broken documents report the expected codes.
const base = () => JSON.parse(JSON.stringify(M.newTutorial()));
const codes = (d) => M.validate(d).map((e) => e.code);
let d = base(); d.steps[0].id = "Bad Id"; assert.ok(codes(d).includes("definition.invalid_id"));
d = base(); d.steps.push({ ...d.steps[0] }); assert.ok(codes(d).includes("definition.duplicate_step"));
d = base(); d.steps[0].next = "ghost"; assert.ok(codes(d).includes("definition.unknown_target"));
d = base(); d.steps[0].bogus = 1; assert.ok(codes(d).includes("definition.unknown_key"));
d = base(); d.steps[0].goal = { type: "teleport" }; assert.ok(codes(d).includes("definition.unknown_condition"));
d = base(); d.steps[0].show = [M.newAction("editor.set_property")]; assert.ok(codes(d).includes("definition.action_risk"));
d = base(); d.steps[0].doIt = [{ action: "editor.add_component", args: { object: { name: "A" } } }]; assert.ok(codes(d).includes("definition.missing_argument"));
d = base(); d.schemaVersion = "9.9"; assert.ok(codes(d).includes("definition.schema_version"));
d = base(); d.steps[0].requires = ["time.travel"]; assert.ok(codes(d).includes("definition.unknown_capability"));
d = base(); d.onAlreadyDone = "later"; assert.ok(codes(d).includes("definition.invalid_value"));
d = base(); d.onAlreadyDone = "advance"; assert.deepEqual(M.validate(d), []);

// 3) Editing helpers.
d = base(); d.steps.push(M.newStep(d.steps)); d.steps[0].next = [{ when: { type: "manual" }, goto: d.steps[1].id }];
M.renameStep(d, d.steps[1].id, "second"); assert.equal(d.steps[0].next[0].goto, "second"); assert.deepEqual(M.validate(d), []);
M.removeStep(d, "second"); assert.equal(d.steps[0].next, undefined); assert.deepEqual(M.validate(d), []);
for (const t of Object.keys(M.CONDITIONS)) { const g = base(); g.steps[0].goal = M.newCondition(t); assert.deepEqual(M.validate(g), [], t); }
for (const a of Object.keys(M.CATALOG)) { const g = base(); g.steps[0].doIt = [M.newAction(a)]; assert.deepEqual(M.validate(g), [], a); }
// 4) Localization: levels, string tables and their helpers.
d = base(); d.steps[0].levels = ["beginner"]; assert.deepEqual(M.validate(d), []);
d.steps[0].levels = ["expert"]; assert.ok(codes(d).includes("definition.unknown_level"));
d.steps[0].levels = []; assert.equal(M.clean(d).steps[0].levels, undefined, "empty levels are not saved");
const loc = JSON.parse(fs.readFileSync(path.join(root, "examples/first-object.tutorial.json"), "utf8"));
const xa = JSON.parse(fs.readFileSync(path.join(root, "tests/fixtures/strings/first-object.en-XA.strings.json"), "utf8"));
assert.deepEqual(M.validateStrings(loc, xa), [], "test-only en-XA table is clean");
assert.deepEqual(M.translationProgress(loc, xa), { total: M.translationProgress(loc, xa).total, done: M.translationProgress(loc, xa).total }, "fully translated");
for (const text of [xa.title, xa.description, ...Object.values(xa.steps).flatMap((s) => Object.values(s))]) assert.ok(text.startsWith("[XA] "), text);
const stringsDir = path.join(root, "examples/strings");
const shippedTables = (fs.existsSync(stringsDir) ? fs.readdirSync(stringsDir) : []).concat(fs.readdirSync(path.join(root, "examples/ui")));
assert.ok(!shippedTables.some((v) => /\.es\./.test(v)), "no Spanish table is shipped");
const fresh = M.newStrings(loc, "fr");
assert.deepEqual(M.validateStrings(loc, fresh).map((i) => i.code), Array(loc.steps.length).fill("l10n.untranslated_step"));
M.setStepText(fresh, "create-object", "title", "[test] Create Player"); M.setTopText(fresh, null, "title", "[test] First object"); M.setTopText(fresh, "messages", "manualOnly", "[test] By hand");
assert.equal(fresh.steps["create-object"].title, "[test] Create Player");
assert.equal(M.translationProgress(loc, fresh).done, 2);
M.setStepText(fresh, "create-object", "title", ""); assert.equal(fresh.steps["create-object"], undefined, "an emptied step entry disappears");
M.setTopText(fresh, "messages", "manualOnly", ""); assert.equal(fresh.messages, undefined, "an emptied group disappears");
assert.deepEqual(M.validateStrings(loc, { ...fresh, tutorialId: "x" }).map((i) => i.code), ["l10n.wrong_tutorial"]);
fresh.steps = { ghost: { title: "x" }, "add-component": { title: "" } };
assert.deepEqual(Object.keys(M.cleanStrings(fresh).steps || {}), ["ghost"], "clean drops empty entries and keeps the rest");
// 5) Panel-label tables.
const uiDir = path.join(root, "examples/ui");
assert.deepEqual(M.UI_ENGLISH, JSON.parse(fs.readFileSync(path.join(uiDir, "tutorlume.en.ui.json"), "utf8")).strings, "built-in catalog matches the English table");
assert.deepEqual(fs.readdirSync(uiDir), ["tutorlume.en.ui.json"], "only the English catalog is shipped");
const xaUi = JSON.parse(fs.readFileSync(path.join(root, "tests/fixtures/ui/tutorlume.en-XA.ui.json"), "utf8"));
assert.deepEqual(M.validateUi(xaUi), [], "the en-XA labels are complete");
assert.deepEqual(Object.keys(xaUi.strings).sort(), Object.keys(M.UI_ENGLISH).sort(), "the en-XA table holds every label");
for (const [key, text] of Object.entries(xaUi.strings)) assert.ok(text.startsWith("[XA] "), `${key}: ${text}`);
const fr = M.newUi("fr");
assert.equal(M.validateUi(fr).filter((i) => i.code === "ui.missing_label").length, Object.keys(M.UI_ENGLISH).length);
fr.strings = { stepOf: "[test] Step {0}", nope: "x", skip: 3, start: "[test] Start" };
assert.deepEqual(M.validateUi(fr).filter((i) => i.severity === "error").map((i) => i.code).sort(), ["ui.placeholders", "ui.unknown_label", "ui.wrong_type"]);
assert.deepEqual(M.cleanUi({ ...fr, strings: { start: "[test] Start", skip: "", nope: "x" } }).strings, { start: "[test] Start" });
assert.deepEqual(M.validateUi({ kind: "strings" }).map((i) => i.code), ["ui.wrong_document"]);
console.log(`authoring model: ${docs.length} documents clean, all checks passed`);
