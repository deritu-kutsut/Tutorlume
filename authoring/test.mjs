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
docs.push(["unreal/first-actor", JSON.parse(fs.readFileSync(path.join(root, "hosts/unreal/RuvyxoTutorial/Content/Tutorials/first-actor.tutorial.json"), "utf8"))]);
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

// 3) Editing helpers.
d = base(); d.steps.push(M.newStep(d.steps)); d.steps[0].next = [{ when: { type: "manual" }, goto: d.steps[1].id }];
M.renameStep(d, d.steps[1].id, "second"); assert.equal(d.steps[0].next[0].goto, "second"); assert.deepEqual(M.validate(d), []);
M.removeStep(d, "second"); assert.equal(d.steps[0].next, undefined); assert.deepEqual(M.validate(d), []);
for (const t of Object.keys(M.CONDITIONS)) { const g = base(); g.steps[0].goal = M.newCondition(t); assert.deepEqual(M.validate(g), [], t); }
for (const a of Object.keys(M.CATALOG)) { const g = base(); g.steps[0].doIt = [M.newAction(a)]; assert.deepEqual(M.validate(g), [], a); }
console.log(`authoring model: ${docs.length} documents clean, all checks passed`);
