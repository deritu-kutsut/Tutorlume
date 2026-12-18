--!nocheck
-- Tutorlume - Roblox Studio plugin entry. Toolbar button -> dock widget with interactive tutorials.
-- Built-in tutorials are StringValues (JSON) under script.Tutorials; yours go in ServerStorage.TutorlumeTutorials.
local HttpService = game:GetService("HttpService")
local Selection = game:GetService("Selection")
local ChangeHistoryService = game:GetService("ChangeHistoryService")
local ServerStorage = game:GetService("ServerStorage")

local Core = require(script.TutorlumeTutorial)
local StudioAdapter = require(script.StudioAdapter)
local Controller = require(script.Controller)
local Panel = require(script.Panel)
local UiText = require(script.UiText)

local adapter = StudioAdapter.new({
	root = workspace,
	selection = { Get = function() return Selection:Get() end, Set = function(list) Selection:Set(list) end, Changed = Selection.SelectionChanged },
	history = ChangeHistoryService,
})
-- Panel label translations: StringValues named "tutorlume.<locale>.ui" (kind "ui") in the "Ui" folder.
local uiTables = {}
local uiFolder = script:FindFirstChild("Ui")
for _, item in (uiFolder and uiFolder:GetChildren() or {}) do
	if item:IsA("StringValue") then
		local ok, doc = pcall(function() return HttpService:JSONDecode(item.Value) end)
		if ok and type(doc) == "table" and doc.kind == "ui" and type(doc.locale) == "string" and type(doc.strings) == "table" then uiTables[doc.locale] = doc.strings end
	end
end

local controller = Controller.new({
	core = Core, uiText = UiText, uiTables = uiTables,
	adapter = adapter,
	store = {
		get = function(key) return plugin:GetSetting(key) end,
		set = function(key, value) plugin:SetSetting(key, value) end,
	},
	systemLocale = (function()
		local ok, id = pcall(function() return game:GetService("StudioService").StudioLocaleId end)
		return ok and id or "en"
	end)(),
	json = { encode = function(t) return HttpService:JSONEncode(t) end, decode = function(s) return HttpService:JSONDecode(s) end },
})

-- String tables are StringValues named "<tutorial id>.<locale>" (e.g. first-part.fr) in a "Strings" folder next to the tutorials.
local tutorials = {}
local function collect(folder, stringsFolder)
	if not folder then return end
	for _, item in folder:GetChildren() do
		if item:IsA("StringValue") then
			local strings = {}
			if stringsFolder then
				local prefix = item.Name .. "."
				for _, candidate in stringsFolder:GetChildren() do
					if candidate:IsA("StringValue") and string.sub(candidate.Name, 1, #prefix) == prefix then
						local ok, doc = pcall(function() return HttpService:JSONDecode(candidate.Value) end)
						if ok then strings[string.sub(candidate.Name, #prefix + 1)] = doc end
					end
				end
			end
			table.insert(tutorials, { name = item.Name, load = function() return HttpService:JSONDecode(item.Value) end, strings = strings })
		end
	end
end
collect(script:FindFirstChild("Tutorials"), script:FindFirstChild("Strings"))
collect(ServerStorage:FindFirstChild("TutorlumeTutorials"), ServerStorage:FindFirstChild("TutorlumeStrings"))

local widget = plugin:CreateDockWidgetPluginGui("TutorlumeTutorials", DockWidgetPluginGuiInfo.new(Enum.InitialDockState.Right, false, false, 360, 460, 280, 240))
widget.Title = "Tutorlume Tutorials"
Panel.build({ widget = widget, controller = controller, tutorials = tutorials })

local toolbar = plugin:CreateToolbar("Tutorlume")
local toggle = toolbar:CreateButton("TutorlumeTutorials", "Open the interactive tutorials", "")
toggle.ClickableWhenViewportHidden = true
toggle.Click:Connect(function() widget.Enabled = not widget.Enabled end)
widget:GetPropertyChangedSignal("Enabled"):Connect(function() toggle:SetActive(widget.Enabled) end)
plugin.Unloading:Connect(function() adapter:destroy() end)
