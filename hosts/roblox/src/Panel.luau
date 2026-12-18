--!nocheck
-- Ruvyxo Tutorial Engine - Roblox Studio host. Dock widget UI. Only runs inside Studio (uses Instance.new / plugin).
local Panel = {}

local ROW = 22

local function themeColor(guide, modifier)
	return settings().Studio.Theme:GetColor(guide, modifier or Enum.StudioStyleGuideModifier.Default)
end

local function label(parent, order, size)
	local l = Instance.new("TextLabel")
	l.BackgroundTransparency = 1
	l.TextXAlignment = Enum.TextXAlignment.Left
	l.TextYAlignment = Enum.TextYAlignment.Top
	l.TextWrapped = true
	l.RichText = false
	l.Font = Enum.Font.BuilderSans
	l.TextSize = size or 14
	l.AutomaticSize = Enum.AutomaticSize.Y
	l.Size = UDim2.new(1, 0, 0, 0)
	l.LayoutOrder = order
	l.Parent = parent
	return l
end

local function button(parent, text, order, onClick)
	local b = Instance.new("TextButton")
	b.Text = text
	b.Font = Enum.Font.BuilderSansBold
	b.TextSize = 14
	b.AutomaticSize = Enum.AutomaticSize.X
	b.Size = UDim2.new(0, 0, 0, 26)
	b.LayoutOrder = order
	b.BorderSizePixel = 0
	local pad = Instance.new("UIPadding")
	pad.PaddingLeft, pad.PaddingRight = UDim.new(0, 10), UDim.new(0, 10)
	pad.Parent = b
	local corner = Instance.new("UICorner")
	corner.CornerRadius = UDim.new(0, 4)
	corner.Parent = b
	b.Activated:Connect(onClick)
	b.Parent = parent
	return b
end

local function row(parent, order)
	local r = Instance.new("Frame")
	r.BackgroundTransparency = 1
	r.AutomaticSize = Enum.AutomaticSize.Y
	r.Size = UDim2.new(1, 0, 0, 0)
	r.LayoutOrder = order
	local layout = Instance.new("UIListLayout")
	layout.FillDirection = Enum.FillDirection.Horizontal
	layout.Wraps = true
	layout.SortOrder = Enum.SortOrder.LayoutOrder
	layout.Padding = UDim.new(0, 6)
	layout.Parent = r
	r.Parent = parent
	return r
end

local LANGUAGE_NAMES = { en = "English", es = "Spanish", pt = "Português", fr = "Français", de = "Deutsch", it = "Italiano", ja = "日本語", ko = "한국어", ru = "Русский", ["zh-CN"] = "简体中文" }
local LEVELS = { "beginner", "intermediate", "advanced" }

-- options: { widget = DockWidgetPluginGui, controller, tutorials = { {name, load = function() -> doc, strings = { [locale] = string table }} } }
function Panel.build(options)
	local widget, controller, tutorials = options.widget, options.controller, options.tutorials
	local labeled = {} -- { { instance, key } } relabeled whenever the language changes
	local root = Instance.new("Frame")
	root.Size = UDim2.fromScale(1, 1)
	root.BorderSizePixel = 0
	root.Parent = widget
	local scroll = Instance.new("ScrollingFrame")
	scroll.Size = UDim2.fromScale(1, 1)
	scroll.BackgroundTransparency = 1
	scroll.BorderSizePixel = 0
	scroll.AutomaticCanvasSize = Enum.AutomaticSize.Y
	scroll.CanvasSize = UDim2.new()
	scroll.ScrollBarThickness = 6
	scroll.Parent = root
	local pad = Instance.new("UIPadding")
	pad.PaddingLeft, pad.PaddingRight, pad.PaddingTop, pad.PaddingBottom = UDim.new(0, 10), UDim.new(0, 10), UDim.new(0, 10), UDim.new(0, 10)
	pad.Parent = scroll
	local list = Instance.new("UIListLayout")
	list.Padding = UDim.new(0, 8)
	list.SortOrder = Enum.SortOrder.LayoutOrder
	list.Parent = scroll

	-- Preferences: language, learner level and hints. Changing one re-applies it to the open tutorial.
	local prefs = Instance.new("Frame")
	prefs.BackgroundTransparency = 1
	prefs.AutomaticSize = Enum.AutomaticSize.Y
	prefs.Size = UDim2.new(1, 0, 0, 0)
	prefs.LayoutOrder = 0
	local prefsLayout = Instance.new("UIListLayout")
	prefsLayout.Padding = UDim.new(0, 4)
	prefsLayout.SortOrder = Enum.SortOrder.LayoutOrder
	prefsLayout.Parent = prefs
	prefs.Parent = scroll
	local locales, seen = {}, {}
	for _, tutorial in tutorials do
		for code in tutorial.strings or {} do
			if not seen[code] then seen[code] = true table.insert(locales, code) end
		end
	end
	table.sort(locales)
	local restyle

	local function rebuildPrefs()
		for _, child in prefs:GetChildren() do if not child:IsA("UIListLayout") then child:Destroy() end end
		local function choice(order, caption, options, selected, onPick) -- options: { { value, label } }
			local r = row(prefs, order)
			local l = label(r, 0, 13)
			l.AutomaticSize = Enum.AutomaticSize.XY
			l.Size = UDim2.new(0, 0, 0, 22)
			l.Text = caption
			for index, option in options do
				button(r, (option[1] == selected and "● " or "") .. option[2], index, function() onPick(option[1]) end)
			end
		end
		if #locales > 0 then
			local options = { { "auto", controller:t("languageAuto") }, { "default", controller:t("languageDefault") } }
			for _, code in locales do table.insert(options, { code, LANGUAGE_NAMES[code] or code }) end
			choice(1, controller:t("language"), options, controller.language, function(code) controller:setLanguage(code) rebuildPrefs() end)
		end
		local levelOptions = {}
		for _, level in LEVELS do table.insert(levelOptions, { level, controller:t(level) }) end
		choice(2, controller:t("level"), levelOptions, controller.level, function(level) controller:setLevel(level) rebuildPrefs() end)
		-- One toggle button: the check and cross glyphs do not render in Builder Sans.
		button(row(prefs, 3), (controller.hints and "● " or "") .. controller:t("hints"), 1, function() controller:setHints(not controller.hints) rebuildPrefs() end)
		restyle()
	end

	-- Tutorial picker
	local picker = Instance.new("Frame")
	picker.BackgroundTransparency = 1
	picker.AutomaticSize = Enum.AutomaticSize.Y
	picker.Size = UDim2.new(1, 0, 0, 0)
	picker.LayoutOrder = 1
	local pickerLayout = Instance.new("UIListLayout")
	pickerLayout.Padding = UDim.new(0, 6)
	pickerLayout.SortOrder = Enum.SortOrder.LayoutOrder
	pickerLayout.Parent = picker
	picker.Parent = scroll
	local heading = label(picker, 0, 16)
	labeled[#labeled + 1] = { heading, "chooseTutorial" }
	heading.Font = Enum.Font.BuilderSansBold

	-- Active tutorial
	local active = Instance.new("Frame")
	active.BackgroundTransparency = 1
	active.AutomaticSize = Enum.AutomaticSize.Y
	active.Size = UDim2.new(1, 0, 0, 0)
	active.LayoutOrder = 2
	active.Visible = false
	local activeLayout = Instance.new("UIListLayout")
	activeLayout.Padding = UDim.new(0, 8)
	activeLayout.SortOrder = Enum.SortOrder.LayoutOrder
	activeLayout.Parent = active
	active.Parent = scroll
	local progress, title, body, hint, notice, highlight = label(active, 1, 12), label(active, 2, 17), label(active, 3), label(active, 4), label(active, 5), label(active, 6, 12)
	title.Font = Enum.Font.BuilderSansBold
	local actions = row(active, 8)
	local confirmBox = row(active, 7) -- above the buttons, or it opens below the visible area
	confirmBox.Visible = false
	local confirmText = label(confirmBox, 0)
	labeled[#labeled + 1] = { confirmText, "confirmAction" }

	local answer = Instance.new("BindableEvent")
	local function ask()
		confirmBox.Visible = true
		local result = answer.Event:Wait()
		confirmBox.Visible = false
		return result
	end
	labeled[#labeled + 1] = { button(confirmBox, "", 1, function() answer:Fire(true) end), "confirmYes" }
	labeled[#labeled + 1] = { button(confirmBox, "", 2, function() answer:Fire(false) end), "confirmNo" }

	local buttons = {}
	local function act(fn) return function() task.spawn(fn) end end
	buttons[#buttons + 1] = {key = "showMe", inst = button(actions, "", 1, act(function() controller:showMe() end)) }
	buttons[#buttons + 1] = {key = "doItForMe", inst = button(actions, "", 2, act(function() controller:doIt(ask) end)) }
	buttons[#buttons + 1] = {key = "confirmStep", inst = button(actions, "", 3, act(function() controller:confirmStep() end)) }
	buttons[#buttons + 1] = {key = "skip", inst = button(actions, "", 4, act(function() controller:skip() end)) }
	buttons[#buttons + 1] = {key = "restart", inst = button(actions, "", 5, act(function() controller:restart() end)) }
	buttons[#buttons + 1] = {key = "allTutorials", inst = button(actions, "", 6, function() controller.runtime = nil active.Visible = false picker.Visible = true end) }

	restyle = function()
		local bg = themeColor(Enum.StudioStyleGuideColor.MainBackground)
		local text = themeColor(Enum.StudioStyleGuideColor.MainText)
		root.BackgroundColor3 = bg
		for _, inst in root:GetDescendants() do
			if inst:IsA("TextLabel") then inst.TextColor3 = text end
			if inst:IsA("TextButton") then
				inst.BackgroundColor3 = themeColor(Enum.StudioStyleGuideColor.Button)
				inst.TextColor3 = themeColor(Enum.StudioStyleGuideColor.ButtonText)
			end
		end
		notice.TextColor3 = Color3.fromRGB(230, 150, 30)
		hint.TextColor3 = themeColor(Enum.StudioStyleGuideColor.SubText)
		progress.TextColor3 = themeColor(Enum.StudioStyleGuideColor.SubText)
		highlight.TextColor3 = themeColor(Enum.StudioStyleGuideColor.LinkText)
	end

	local NAMES = { ["editor.hierarchy"] = "windowExplorer", ["editor.inspector"] = "windowProperties", ["editor.console"] = "windowOutput" }
	local function render()
		local view = controller.view
		for _, item in labeled do item[1].Text = controller:t(item[2]) end
		for _, b in buttons do b.inst.Text = controller:t(b.key) end
		progress.Text, title.Text, body.Text, hint.Text, notice.Text = view.progress, view.title, view.body, view.hint, view.notice
		local target = NAMES[view.highlight] and controller:t(NAMES[view.highlight]) or (view.highlight ~= "" and view.highlight or nil)
		highlight.Text = target and controller:t("lookAt", target) or ""
		for _, b in buttons do
			if b.key == "confirmStep" or b.key == "skip" or b.key == "showMe" or b.key == "doItForMe" then b.inst.Visible = view.running end
		end
	end

	for index, tutorial in tutorials do
		button(picker, tutorial.name, index, function()
			local ok, message = controller:load(tutorial.load(), tutorial.strings)
			if not ok then controller.view.notice = tostring(message) end
			picker.Visible, active.Visible = false, true
			restyle()
			render()
		end).Size = UDim2.new(1, 0, 0, 28)
	end

	pcall(function() settings().Studio.ThemeChanged:Connect(restyle) end)
	rebuildPrefs()
	task.spawn(function()
		while widget.Parent ~= nil do
			if widget.Enabled then
				if controller.runtime then controller:pump() end
				render()
			end
			task.wait(0.25)
		end
	end)
	return { render = render, restyle = restyle }
end

return Panel
