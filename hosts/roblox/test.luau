--!nocheck
-- Runs the Roblox tutorial through the Luau core, the Studio adapter and the controller, on Lune's Instance
-- implementation. Studio-only services (Selection, ChangeHistory) are faked. Usage, from the repo root:
--   lune run hosts/roblox/test
local fs = require("@lune/fs")
local serde = require("@lune/serde")
local roblox = require("@lune/roblox")
local process = require("@lune/process")
local Core = require("../../ports/luau/TutorlumeTutorial")
local Adapter = require("./src/StudioAdapter")
local Controller = require("./src/Controller")
local UiText = require("./src/UiText")

local failures = 0
local function check(cond, message)
	if not cond then failures += 1 print("FAIL " .. message) end
end

local Instance = roblox.Instance
local workspace = Instance.new("Folder")
workspace.Name = "Workspace"
local picked = {}
local selection = { Get = function() return picked end, Set = function(list) picked = list end }

local settings = {}
local store = { get = function(k) return settings[k] end, set = function(k, v) settings[k] = v end }
local json = { encode = function(t) return serde.encode("json", t) end, decode = function(s) return serde.decode("json", s) end }

local doc = serde.decode("json", fs.readFile("hosts/roblox/tutorials/first-part.tutorial.json"))
local adapter = Adapter.new({ root = workspace, selection = selection, newInstance = Instance.new })
local controller = Controller.new({ core = Core, uiText = UiText, adapter = adapter, store = store, json = json })
local loaded, why = controller:load(doc)
check(loaded, "tutorial loads: " .. tostring(why))
check(controller.view.title == "Create a part named Player", "first step is shown")

-- Let the tutorial do everything; property edits (risk 3) ask for confirmation.
local asked = 0
for _ = 1, 20 do
	if controller.view.completed then break end
	controller:doIt(function() asked += 1 return true end)
	if not controller.view.completed and controller.runtime:snapshot().step == "finish" then controller:confirmStep() end
end
check(controller.view.completed, "tutorial completed (step: " .. controller.runtime:snapshot().step .. ")")
check(asked == 1, "exactly one confirmation was asked, got " .. asked)

-- The real instances must match what the tutorial claims.
local players = {}
for _, inst in workspace:GetChildren() do if inst.Name == "Player" then table.insert(players, inst) end end
check(#players == 1 and players[1].ClassName == "Part", "one Part named Player exists")
local light = players[1] and players[1]:FindFirstChildWhichIsA("PointLight")
check(light ~= nil and light.Brightness == 5, "PointLight with Brightness 5")
check(picked[1] == players[1], "Player is selected")

-- Persistence: a finished tutorial is not offered as running again; restart clears the saved state.
controller:restart()
check(controller.view.running and not controller.view.completed, "restart runs again")
-- Player already exists, so the first step is shown with the notice and waits for Confirm step (shown while running).
check(controller.view.title == "Create a part named Player" and controller.runtime.alreadyDone
	and controller.view.notice == controller.runtime.tutorial.messages.alreadyDone, "a step already done shows the notice and waits")
controller:confirmStep()
check(controller.runtime:snapshot().steps["create-part"] == "completed" and controller.view.title ~= "Create a part named Player", "Confirm step completes it")

-- Ambiguity is never guessed.
local twin = Instance.new("Part") twin.Name = "Player" twin.Parent = workspace
local result = adapter:resolveObject({ name = "Player" })
check(result.status == "ambiguous", "two Players are ambiguous")
check(adapter:execute({ id = "editor.select_object", args = { object = { name = "Player" } } }).ok == false, "select refuses an ambiguous object")
check(adapter:execute({ id = "editor.add_component", args = { object = { name = "Ghost" }, component = "PointLight" } }).ok == false, "missing object fails")
check(adapter:execute({ id = "editor.import_asset", args = { path = "x" } }).ok == false, "import is not supported")
check(adapter:execute({ id = "editor.create_folder", args = { path = "../escape" } }).ok == false, "folder path traversal is refused")
check(adapter:execute({ id = "editor.create_folder", args = { path = "Props/Trees" } }).ok == true and workspace:FindFirstChild("Props") ~= nil, "nested folders are created")

-- Studio refuses a Font object in .Font (it wants .FontFace); the mocks here would accept it.
for _, name in { "Panel", "Controller" } do
	local source = fs.readFile(`hosts/roblox/src/{name}.luau`)
	check(not source:find("%.Font%s*=%s*[%u_]+[%s\n]") and not source:find("%.Font%s*=%s*font"), name .. " sets font faces through FontFace")
end

-- Language, level and hints: preferences persist, apply to the open tutorial and keep its progress.
do
	-- The test-only pseudo-locale (en-XA) fixture: English marked with a "[XA] " prefix. Its variant is the editor locale.
	local xa = serde.decode("json", fs.readFile("tests/fixtures/strings/first-part.en-XA.strings.json"))
	local prefs = {}
	local pstore = { get = function(k) return prefs[k] end, set = function(k, v) prefs[k] = v end }
	local ws = Instance.new("Folder")
	ws.Name = "Workspace"
	local c = Controller.new({ core = Core, uiText = UiText, adapter = Adapter.new({ root = ws, selection = selection, newInstance = Instance.new }), store = pstore, json = json, systemLocale = "en-XA" })
	-- Panel labels: English built in, translated from ui tables, and in sync with the shipped catalog.
	local enDoc = serde.decode("json", fs.readFile("examples/ui/tutorlume.en.ui.json"))
	local xaDoc = serde.decode("json", fs.readFile("tests/fixtures/ui/tutorlume.en-XA.ui.json"))
	local enFiles = {}
	for _, file in fs.readDir("examples/ui") do table.insert(enFiles, file) end
	check(#enFiles == 1 and enFiles[1] == "tutorlume.en.ui.json", "only the English catalog is shipped")
	local same = true
	for key, text in enDoc.strings do same = same and UiText.DEFAULTS[key] == text end
	for key in UiText.DEFAULTS do same = same and enDoc.strings[key] ~= nil end
	check(same, "built-in English labels match examples/ui/tutorlume.en.ui.json")
	local allKeys = true
	for key in UiText.DEFAULTS do allKeys = allKeys and xaDoc.strings[key] ~= nil end
	for key in xaDoc.strings do allKeys = allKeys and UiText.DEFAULTS[key] ~= nil end
	check(allKeys, "the en-XA fixture holds every label")
	check(UiText.new():get("stepOf", 2, 5) == "Step 2 of 5" and UiText.new(xaDoc.strings):get("stepOf", 2, 5) == "[XA] Step 2 of 5", "placeholders are filled")
	local ui = Controller.new({ core = Core, uiText = UiText, adapter = Adapter.new({ root = ws, selection = selection, newInstance = Instance.new }), store = pstore, json = json, systemLocale = "en-XA", uiTables = { ["en-XA"] = xaDoc.strings } })
	check(ui:t("skip") == "[XA] Skip", "auto language translates the panel to the editor language")
	ui.language = "default"
	check(ui:t("skip") == "Skip", "tutorial's own text keeps the English panel")
	ui.language = "en-XA"
	check(ui:t("lookAt", "x") == "[XA] Look at: x", "a chosen language translates the panel")
	check(c.language == "auto" and c.level == "beginner" and c.hints == true, "default preferences")
	check(c:load(doc, { ["en-XA"] = xa }), "loads with a string table")
	check(c.view.title == "[XA] Create a part named Player", "auto language follows the editor locale (en-XA -> en-XA)")
	c:setLanguage("default")
	check(c.view.title == "Create a part named Player" and prefs["tutorlume.language"] == "default", "default language shows the tutorial text and is saved")
	c:setLanguage("en-XA")
	c:doIt(function() return true end)
	check(c.runtime:snapshot().step == "select-part", "a step was completed in the pseudo-locale")
	c:setLanguage("en-xa")
	c:setLanguage("default")
	check(c.runtime:snapshot().step == "select-part" and c.view.title == "Select Player", "switching language keeps progress")
	c:setLevel("advanced")
	check(c.level == "advanced" and prefs["tutorlume.level"] == "advanced" and c:setLevel("expert") == false, "level is validated and saved")
	c:setHints(false)
	check(c.hints == false and prefs["tutorlume.hints"] == false, "hints preference saved")
	local again = Controller.new({ core = Core, uiText = UiText, adapter = Adapter.new({ root = ws, selection = selection, newInstance = Instance.new }), store = pstore, json = json })
	check(again.language == "default" and again.level == "advanced" and again.hints == false, "preferences are read back on the next session")
end

if failures == 0 then print("roblox host: all checks passed") end
process.exit(if failures == 0 then 0 else 1)
