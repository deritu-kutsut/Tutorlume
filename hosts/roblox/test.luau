--!nocheck
-- Runs the Roblox tutorial through the Luau core, the Studio adapter and the controller, on Lune's Instance
-- implementation. Studio-only services (Selection, ChangeHistory) are faked. Usage, from the repo root:
--   lune run hosts/roblox/test
local fs = require("@lune/fs")
local serde = require("@lune/serde")
local roblox = require("@lune/roblox")
local process = require("@lune/process")
local Core = require("../../ports/luau/RuvyxoTutorial")
local Adapter = require("./src/StudioAdapter")
local Controller = require("./src/Controller")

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
local controller = Controller.new({ core = Core, adapter = adapter, store = store, json = json })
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

-- Ambiguity is never guessed.
local twin = Instance.new("Part") twin.Name = "Player" twin.Parent = workspace
local result = adapter:resolveObject({ name = "Player" })
check(result.status == "ambiguous", "two Players are ambiguous")
check(adapter:execute({ id = "editor.select_object", args = { object = { name = "Player" } } }).ok == false, "select refuses an ambiguous object")
check(adapter:execute({ id = "editor.add_component", args = { object = { name = "Ghost" }, component = "PointLight" } }).ok == false, "missing object fails")
check(adapter:execute({ id = "editor.import_asset", args = { path = "x" } }).ok == false, "import is not supported")
check(adapter:execute({ id = "editor.create_folder", args = { path = "../escape" } }).ok == false, "folder path traversal is refused")
check(adapter:execute({ id = "editor.create_folder", args = { path = "Props/Trees" } }).ok == true and workspace:FindFirstChild("Props") ~= nil, "nested folders are created")

if failures == 0 then print("roblox host: all checks passed") end
process.exit(if failures == 0 then 0 else 1)
