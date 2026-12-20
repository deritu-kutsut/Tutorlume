--!nocheck
-- Checks learner levels and string tables in the Luau port (mirrors the M9 unit tests of the C++ core).
-- Usage, from the repository root: lune run ports/luau/run_m9
local fs = require("@lune/fs")
local serde = require("@lune/serde")
local process = require("@lune/process")
local Core = require("./TutorlumeTutorial")

local failed = 0
local function check(cond, label)
	if not cond then failed += 1 print("FAIL " .. label) end
end
local function readJson(path) return serde.decode("json", fs.readFile(path)) end

local function shown(commands)
	local ids, hint = {}, false
	for _, c in commands do
		if c.kind == "step_shown" then table.insert(ids, c.step) end
		if c.kind == "hint" then hint = true end
	end
	return table.concat(ids, ","), hint
end

local levels = readJson("examples/levels.tutorial.json")
local function run(level, hints)
	local tutorial = Core.load(levels)
	local sim = Core.newSimEditor({ objects = {} })
	local rt = Core.newRuntime(tutorial, sim)
	rt:setProfile({ level = level, showHints = hints })
	rt:start()
	local all = rt:tick()
	rt:post({ type = "step.confirm", payload = {} })
	for _, c in rt:tick() do table.insert(all, c) end
	return shown(all)
end
check(run("beginner", true) == "welcome,tour-hierarchy", "beginner path")
check(run("advanced", true) == "welcome,shortcut", "advanced path")
local _, withHint = run("beginner", true)
local _, noHint = run("beginner", false)
check(withHint and not noHint, "hints can be turned off")

-- Profile survives save/restore and skipped steps are recorded.
local tutorial = Core.load(levels)
local sim = Core.newSimEditor({ objects = {} })
local rt = Core.newRuntime(tutorial, sim)
rt:setProfile({ level = "advanced", showHints = false })
rt:start()
rt:post({ type = "step.confirm", payload = {} })
rt:tick()
check(rt:stepTable()["tour-hierarchy"] == "skipped" and rt:currentStepId() == "shortcut", "skipped step recorded")
local again = Core.newRuntime(Core.load(levels), sim)
again:setProfile({ level = "advanced", showHints = false }) -- the profile is a host preference, not saved progress
check(again:restore(rt:save()) and again.profile.level == "advanced" and again:currentStepId() == "shortcut", "progress restored under the host profile")
check(Core.chooseLocale("en-XA", { "en", "en-XA" }, "en") == "en-XA" and Core.chooseLocale("en-xa", { "en", "en-XA" }, "en") == "en-XA" and Core.chooseLocale("pt", { "pt-BR" }, "en") == "pt-BR" and Core.chooseLocale("de", { "en" }, "en") == "en", "locale negotiation")
local _, d = Core.load({ schemaVersion = "1.0", id = "x", title = "X", steps = { { id = "a", title = "A", levels = { "expert" } } } })
local codes = {}
for _, item in d.items do codes[item.code] = true end
check(codes["definition.unknown_level"], "unknown level rejected")
local _, d2 = Core.load({ schemaVersion = "1.0", id = "x", title = "X", onAlreadyDone = "later", steps = { { id = "a", title = "A" } } })
check(d2.has("definition.invalid_value"), "unknown onAlreadyDone rejected")
local advance = Core.load({ schemaVersion = "1.0", id = "x", title = "X", onAlreadyDone = "advance", steps = { { id = "a", title = "A" } } })
check(advance ~= nil and advance.onAlreadyDone == "advance", "onAlreadyDone advance accepted")

-- Localization.
-- The test-only pseudo-locale (en-XA) fixture: English marked with a "[XA] " prefix.
local first = Core.load(readJson("examples/first-object.tutorial.json"))
local xa = readJson("tests/fixtures/strings/first-object.en-XA.strings.json")
local rt2 = Core.newRuntime(first, Core.newSimEditor({ objects = {} }))
check(rt2:localize(xa), "localize applies")
check(first.title == "[XA] Create your first object and add a component", "title localized")
check(first.steps[1].title == "[XA] Create an object named Player" and first.steps[1].id == "create-object", "step localized, id intact")
check(first.messages.manualOnly == "[XA] This step has to be done by hand.", "messages localized")
check(first.messages.alreadyDone == "[XA] Already done in your project. Read this step, then press Confirm step to continue.", "already-done notice localized")
rt2:start()
local texts = {}
for _, c in rt2:tick() do if c.kind == "step_shown" then table.insert(texts, c.text) end end
check(texts[1] == "[XA] Create an object named Player", "runtime emits localized text")
-- "Do it for me" on a step without actions answers in the learner's language.
local byHand = Core.load({ schemaVersion = "1.0", id = "x", title = "X", steps = { { id = "a", title = "A", goal = { type = "manual" } } } })
local rt3 = Core.newRuntime(byHand, Core.newSimEditor({ objects = {} }))
rt3:localize({ schemaVersion = "1.0", kind = "strings", tutorialId = "x", locale = "en-XA", messages = { manualOnly = "[XA] Done by hand." } })
rt3:start()
rt3:tick()
rt3:doItForMe()
local notice = ""
for _, c in rt3:tick() do if c.kind == "notice" then notice = c.text end end
check(notice == "[XA] Done by hand.", "manual-only notice localized")
local other = Core.newRuntime(Core.load(readJson("examples/first-object.tutorial.json")), Core.newSimEditor({ objects = {} }))
check(not other:localize({ schemaVersion = "1.0", kind = "strings", tutorialId = "other", locale = "en-XA" }), "wrong tutorial refused")

if failed > 0 then print(failed .. " check(s) failed") process.exit(1) end
print("luau m9: ok")
