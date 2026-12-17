--!nocheck
-- Ruvyxo Tutorial Engine - Roblox Studio plugin entry. Toolbar button -> dock widget with interactive tutorials.
-- Built-in tutorials are StringValues (JSON) under script.Tutorials; yours go in ServerStorage.RuvyxoTutorials.
local HttpService = game:GetService("HttpService")
local Selection = game:GetService("Selection")
local ChangeHistoryService = game:GetService("ChangeHistoryService")
local ServerStorage = game:GetService("ServerStorage")

local Core = require(script.RuvyxoTutorial)
local StudioAdapter = require(script.StudioAdapter)
local Controller = require(script.Controller)
local Panel = require(script.Panel)

local adapter = StudioAdapter.new({
	root = workspace,
	selection = { Get = function() return Selection:Get() end, Set = function(list) Selection:Set(list) end, Changed = Selection.SelectionChanged },
	history = ChangeHistoryService,
})
local controller = Controller.new({
	core = Core,
	adapter = adapter,
	store = {
		get = function(key) return plugin:GetSetting(key) end,
		set = function(key, value) plugin:SetSetting(key, value) end,
	},
	json = { encode = function(t) return HttpService:JSONEncode(t) end, decode = function(s) return HttpService:JSONDecode(s) end },
})

local tutorials = {}
local function collect(folder)
	if not folder then return end
	for _, item in folder:GetChildren() do
		if item:IsA("StringValue") then
			table.insert(tutorials, { name = item.Name, load = function() return HttpService:JSONDecode(item.Value) end })
		end
	end
end
collect(script:FindFirstChild("Tutorials"))
collect(ServerStorage:FindFirstChild("RuvyxoTutorials"))

local widget = plugin:CreateDockWidgetPluginGui("RuvyxoTutorials", DockWidgetPluginGuiInfo.new(Enum.InitialDockState.Right, false, false, 360, 460, 280, 240))
widget.Title = "Ruvyxo Tutorials"
Panel.build({ widget = widget, controller = controller, tutorials = tutorials })

local toolbar = plugin:CreateToolbar("Ruvyxo")
local toggle = toolbar:CreateButton("RuvyxoTutorials", "Open the interactive tutorials", "")
toggle.ClickableWhenViewportHidden = true
toggle.Click:Connect(function() widget.Enabled = not widget.Enabled end)
widget:GetPropertyChangedSignal("Enabled"):Connect(function() toggle:SetActive(widget.Enabled) end)
plugin.Unloading:Connect(function() adapter:destroy() end)
