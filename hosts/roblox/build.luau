--!nocheck
-- Builds dist/TutorlumeTutorial.rbxmx (a Studio plugin) from ports/luau and hosts/roblox. From the repo root:
--   lune run hosts/roblox/build
local fs = require("@lune/fs")
local roblox = require("@lune/roblox")
local Instance = roblox.Instance

local function module(name, path)
	local m = Instance.new("ModuleScript")
	m.Name = name
	m.Source = fs.readFile(path)
	return m
end

local plugin = Instance.new("Script")
plugin.Name = "TutorlumeTutorials"
plugin.Source = fs.readFile("hosts/roblox/src/Plugin.server.luau")
module("TutorlumeTutorial", "ports/luau/TutorlumeTutorial.luau").Parent = plugin
module("StudioAdapter", "hosts/roblox/src/StudioAdapter.luau").Parent = plugin
module("Controller", "hosts/roblox/src/Controller.luau").Parent = plugin
module("Panel", "hosts/roblox/src/Panel.luau").Parent = plugin
module("UiText", "hosts/roblox/src/UiText.luau").Parent = plugin

local folder = Instance.new("Folder")
folder.Name = "Tutorials"
folder.Parent = plugin
for _, file in fs.readDir("hosts/roblox/tutorials") do
	local value = Instance.new("StringValue")
	value.Name = string.gsub(file, "%.tutorial%.json$", "")
	value.Value = fs.readFile("hosts/roblox/tutorials/" .. file)
	value.Parent = folder
end

local strings = Instance.new("Folder")
strings.Name = "Strings"
strings.Parent = plugin
-- No translated tables ship: the folder stays empty unless a translation is dropped in (tutorials live in every editor).
if fs.isDir("hosts/roblox/strings") then
	for _, file in fs.readDir("hosts/roblox/strings") do
		if string.match(file, "%.strings%.json$") then
			local value = Instance.new("StringValue")
			value.Name = string.gsub(file, "%.strings%.json$", "")
			value.Value = fs.readFile("hosts/roblox/strings/" .. file)
			value.Parent = strings
		end
	end
end

local ui = Instance.new("Folder")
ui.Name = "Ui"
ui.Parent = plugin
for _, file in fs.readDir("examples/ui") do
	if string.match(file, "%.ui%.json$") then
		local value = Instance.new("StringValue")
		value.Name = string.gsub(file, "%.json$", "")
		value.Value = fs.readFile("examples/ui/" .. file)
		value.Parent = ui
	end
end

fs.writeDir("dist")
fs.writeFile("dist/TutorlumeTutorial.rbxmx", roblox.serializeModel({ plugin }, true))
print("built dist/TutorlumeTutorial.rbxmx")
