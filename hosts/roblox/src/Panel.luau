--!nocheck
-- Tutorlume - Roblox Studio host. Dock widget UI. Only runs inside Studio (uses Instance.new / plugin).
-- Restyle: an interactive editor tour. Dark palette, Nunito (ExtraBold headings, Bold buttons, Regular body), a
-- header with the tutorial title, a step counter and progress bar, a rounded step card with the hint in a side-bar
-- box, and chunky footer buttons (primary accent buttons with a darker bottom edge).
local Panel = {}

-- Palette
local BACKGROUND = Color3.fromRGB(7, 23, 31) -- #07171f
local CARD = Color3.fromRGB(12, 35, 48) -- #0c2330
local RAISED = Color3.fromRGB(34, 57, 70) -- #223946
local BORDER = Color3.fromRGB(35, 77, 101) -- #234d65
local TEXT = Color3.fromRGB(234, 251, 255) -- #eafbff
local MUTED = Color3.fromRGB(147, 169, 177) -- #93a9b1: text at 60% opacity over the background
local ACCENT = Color3.fromRGB(34, 211, 197) -- #22d3c5
local ON_ACCENT = Color3.fromRGB(6, 42, 39) -- #062a27
local ACCENT_SHADOW = Color3.fromRGB(18, 137, 127) -- #12897f

-- Fonts: the built-in Roblox Nunito family by weight (ExtraBold headings, Bold buttons, Regular body).
local HEADING = Font.new("rbxasset://fonts/families/Nunito.json", Enum.FontWeight.ExtraBold, Enum.FontStyle.Normal)
local BUTTON = Font.new("rbxasset://fonts/families/Nunito.json", Enum.FontWeight.Bold, Enum.FontStyle.Normal)
local BODY = Font.new("rbxasset://fonts/families/Nunito.json", Enum.FontWeight.Regular, Enum.FontStyle.Normal)
local CHUNKY = Font.new("rbxasset://fonts/families/Nunito.json", Enum.FontWeight.ExtraBold, Enum.FontStyle.Normal)

local BUTTON_HEIGHT = 36
local BUTTON_EDGE = 3
local PROGRESS_HEIGHT = 6

local function corner(parent, radius)
	local c = Instance.new("UICorner")
	c.CornerRadius = UDim.new(0, radius)
	c.Parent = parent
	return c
end

local function stroke(parent, color, thickness, transparency)
	local s = Instance.new("UIStroke")
	s.Color = color
	s.Thickness = thickness or 1
	s.Transparency = transparency or 0
	s.ApplyStrokeMode = Enum.ApplyStrokeMode.Border
	s.Parent = parent
	return s
end

local function padding(parent, left, right, top, bottom)
	local p = Instance.new("UIPadding")
	p.PaddingLeft, p.PaddingRight = UDim.new(0, left), UDim.new(0, right)
	p.PaddingTop, p.PaddingBottom = UDim.new(0, top), UDim.new(0, bottom)
	p.Parent = parent
	return p
end

local function stack(parent, order, spacing, direction)
	local layout = Instance.new("UIListLayout")
	layout.FillDirection = direction or Enum.FillDirection.Vertical
	layout.SortOrder = Enum.SortOrder.LayoutOrder
	layout.HorizontalAlignment = Enum.HorizontalAlignment.Left
	layout.VerticalAlignment = if direction == Enum.FillDirection.Horizontal then Enum.VerticalAlignment.Center else Enum.VerticalAlignment.Top
	layout.Padding = UDim.new(0, spacing)
	layout.Parent = parent
	return layout
end

local function frame(parent, order, height)
	local f = Instance.new("Frame")
	f.BackgroundColor3 = CARD
	f.BorderSizePixel = 0
	f.AutomaticSize = Enum.AutomaticSize.Y
	f.Size = UDim2.new(1, 0, 0, height or 0)
	f.LayoutOrder = order
	f.Parent = parent
	return f
end

local function label(parent, order, size, font, color)
	local l = Instance.new("TextLabel")
	l.BackgroundTransparency = 1
	l.TextXAlignment = Enum.TextXAlignment.Left
	l.TextYAlignment = Enum.TextYAlignment.Top
	l.TextWrapped = true
	l.RichText = false
	l.TextTruncate = Enum.TextTruncate.None
	l.FontFace = font or BODY
	l.TextSize = size or 14
	l.TextColor3 = color or TEXT
	l.AutomaticSize = Enum.AutomaticSize.Y
	l.Size = UDim2.new(1, 0, 0, 0)
	l.LayoutOrder = order
	l.Parent = parent
	return l
end

-- Button: chunky, rounded (10px), 36px tall. Primary (accent) or outlined (card background, border colour).
-- The bottom edge is a 3px strip inside the button (behind the text), darker for primary buttons.
local function button(parent, text, order, onClick, kind)
	local b = Instance.new("TextButton")
	local primary = kind == "primary"
	b.AutoButtonColor = false
	b.BorderSizePixel = 0
	b.Text = text
	b.FontFace = CHUNKY
	b.TextSize = 13
	b.TextColor3 = if primary then ON_ACCENT else TEXT
	b.TextTruncate = Enum.TextTruncate.AtEnd
	b.AutomaticSize = Enum.AutomaticSize.X
	b.Size = UDim2.new(0, 0, 0, BUTTON_HEIGHT)
	b.BackgroundColor3 = if primary then ACCENT else CARD
	b.LayoutOrder = order
	b.ZIndex = 1
	corner(b, 10)
	if not primary then stroke(b, BORDER, 1, 0) end
	local edge = Instance.new("Frame")
	edge.Name = "Edge"
	edge.BorderSizePixel = 0
	edge.Active = false
	edge.BackgroundColor3 = if primary then ACCENT_SHADOW else RAISED
	edge.Position = UDim2.new(0, -12, 1, 0)
	edge.Size = UDim2.new(1, 24, 0, BUTTON_EDGE)
	edge.ZIndex = 2
	edge.Parent = b
	corner(edge, 2)
	padding(b, 12, 12, 0, BUTTON_EDGE)
	b.Activated:Connect(onClick)
	b.Parent = parent
	return b
end

local function row(parent, order, spacing)
	local r = Instance.new("Frame")
	r.BackgroundTransparency = 1
	r.AutomaticSize = Enum.AutomaticSize.Y
	r.Size = UDim2.new(1, 0, 0, 0)
	r.LayoutOrder = order
	stack(r, order, spacing or 6, Enum.FillDirection.Horizontal).Wraps = true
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
	root.BackgroundColor3 = BACKGROUND
	root.BorderSizePixel = 0
	root.Size = UDim2.fromScale(1, 1)
	root.Parent = widget
	local scroll = Instance.new("ScrollingFrame")
	scroll.Size = UDim2.fromScale(1, 1)
	scroll.BackgroundTransparency = 1
	scroll.BorderSizePixel = 0
	scroll.AutomaticCanvasSize = Enum.AutomaticSize.Y
	scroll.CanvasSize = UDim2.new()
	scroll.ScrollBarThickness = 6
	scroll.ScrollBarImageColor3 = BORDER
	scroll.Parent = root
	padding(scroll, 12, 12, 12, 12)
	stack(scroll, 0, 10)

	-- Preferences: language, learner level and hints, compact on a raised background. Changing one re-applies it to the open tutorial.
	local prefs = frame(scroll, 0)
	prefs.BackgroundColor3 = RAISED
	corner(prefs, 10)
	padding(prefs, 10, 10, 8, 8)
	stack(prefs, 0, 6)
	local locales, seen = {}, {}
	for _, tutorial in tutorials do
		for code in tutorial.strings or {} do
			if not seen[code] then seen[code] = true table.insert(locales, code) end
		end
	end
	table.sort(locales)
	local restyle

	local function rebuildPrefs()
		for _, child in prefs:GetChildren() do
			if child:IsA("UIListLayout") or child:IsA("UIPadding") or child:IsA("UICorner") then continue end
			child:Destroy()
		end
		local function choice(order, caption, options, selected, onPick) -- options: { { value, label } }
			local r = row(prefs, order)
			local l = label(r, 0, 11, HEADING, MUTED)
			l.TextYAlignment = Enum.TextYAlignment.Center
			l.AutomaticSize = Enum.AutomaticSize.XY
			l.Size = UDim2.new(0, 0, 0, 0)
			l.TextWrapped = false
			l.Text = string.upper(caption)
			for index, option in options do
				button(r, string.upper((option[1] == selected and "● " or "") .. option[2]), index, function() onPick(option[1]) end, if option[1] == selected then "primary" else "outline")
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
		-- One toggle button, marked with a dot when on.
		button(row(prefs, 3), string.upper((controller.hints and "● " or "") .. controller:t("hints")), 1, function() controller:setHints(not controller.hints) rebuildPrefs() end, if controller.hints then "primary" else "outline")
		restyle()
	end

	-- Tutorial picker
	local picker = frame(scroll, 1)
	picker.BackgroundTransparency = 1
	picker.AutomaticSize = Enum.AutomaticSize.Y
	stack(picker, 1, 6)
	local heading = label(picker, 0, 18, HEADING, ACCENT)
	labeled[#labeled + 1] = { heading, "chooseTutorial" }

	-- Active tutorial
	local active = frame(scroll, 2)
	active.BackgroundTransparency = 1
	active.Visible = false
	stack(active, 2, 10)

	-- Header: title in accent, small muted "Step x of y" and the progress bar.
	local header = frame(active, 0)
	header.BackgroundTransparency = 1
	stack(header, 0, 6)
	local title = label(header, 0, 22, HEADING, ACCENT)
	local progress = label(header, 1, 11, HEADING, MUTED)
	local bar = Instance.new("Frame")
	bar.BackgroundColor3 = RAISED
	bar.BorderSizePixel = 0
	bar.Size = UDim2.new(1, 0, 0, PROGRESS_HEIGHT)
	bar.LayoutOrder = 2
	bar.Parent = header
	corner(bar, PROGRESS_HEIGHT / 2)
	local fill = Instance.new("Frame")
	fill.BackgroundColor3 = ACCENT
	fill.BorderSizePixel = 0
	fill.Size = UDim2.new(0, 0, 1, 0)
	fill.Parent = bar
	corner(fill, PROGRESS_HEIGHT / 2)

	-- Step card: rounded, with a border and padding.
	local card = frame(active, 1)
	card.BackgroundColor3 = CARD
	corner(card, 12)
	stroke(card, BORDER, 1, 0)
	padding(card, 14, 14, 14, 14)
	stack(card, 0, 10)
	local body = label(card, 0, 15, BODY, TEXT)

	-- Hint: a box with a 3px accent left bar.
	local hintBox = frame(card, 1)
	hintBox.BackgroundColor3 = RAISED
	hintBox.Visible = false
	corner(hintBox, 8)
	padding(hintBox, 0, 10, 8, 8)
	local hintBar = Instance.new("Frame")
	hintBar.BackgroundColor3 = ACCENT
	hintBar.BorderSizePixel = 0
	hintBar.Position = UDim2.new(0, 0, 0, 0)
	hintBar.Size = UDim2.new(0, 3, 1, 0)
	hintBar.ZIndex = 2
	hintBar.Parent = hintBox
	local hint = label(hintBox, 0, 13, BODY, TEXT)
	hint.Position = UDim2.new(0, 12, 0, 0)
	hint.Size = UDim2.new(1, -12, 0, 0)

	local highlight, notice = label(card, 2, 12, BUTTON, ACCENT), label(card, 3, 13, BUTTON, ACCENT)
	highlight.TextWrapped = true
	notice.TextWrapped = true

	-- Footer: the large buttons, then the confirmation box above them.
	local actions = row(active, 2, 6)
	local confirmBox = row(active, 1, 6) -- above the buttons, or it opens below the visible area
	confirmBox.BackgroundColor3 = CARD
	confirmBox.AutomaticSize = Enum.AutomaticSize.Y
	confirmBox.Visible = false
	corner(confirmBox, 10)
	stroke(confirmBox, BORDER, 1, 0)
	padding(confirmBox, 10, 10, 10, 10)
	local confirmText = label(confirmBox, 0, 13, BODY, TEXT)
	confirmText.Size = UDim2.new(1, 0, 0, 0)
	confirmText.LayoutOrder = -1
	labeled[#labeled + 1] = { confirmText, "confirmAction" }

	local answer = Instance.new("BindableEvent")
	local function ask()
		confirmBox.Visible = true
		local result = answer.Event:Wait()
		confirmBox.Visible = false
		return result
	end
	labeled[#labeled + 1] = { button(confirmBox, "", 1, function() answer:Fire(true) end, "primary"), "confirmYes" }
	labeled[#labeled + 1] = { button(confirmBox, "", 2, function() answer:Fire(false) end, "outline"), "confirmNo" }

	local buttons = {}
	local function act(fn) return function() task.spawn(fn) end end
	buttons[#buttons + 1] = {key = "showMe", inst = button(actions, "", 1, act(function() controller:showMe() end), "outline") }
	buttons[#buttons + 1] = {key = "doItForMe", inst = button(actions, "", 2, act(function() controller:doIt(ask) end), "primary") }
	buttons[#buttons + 1] = {key = "confirmStep", inst = button(actions, "", 3, act(function() controller:confirmStep() end), "primary") }
	buttons[#buttons + 1] = {key = "skip", inst = button(actions, "", 4, act(function() controller:skip() end), "outline") }
	buttons[#buttons + 1] = {key = "restart", inst = button(actions, "", 5, act(function() controller:restart() end), "outline") }
	buttons[#buttons + 1] = {key = "allTutorials", inst = button(actions, "", 6, function() controller.runtime = nil active.Visible = false picker.Visible = true end, "outline") }

	restyle = function()
		-- The palette is fixed (dark theme), so this only re-applies the label colours after a rebuild.
		title.TextColor3 = ACCENT
		progress.TextColor3 = MUTED
		notice.TextColor3 = ACCENT
		hint.TextColor3 = TEXT
		highlight.TextColor3 = ACCENT
	end

	local NAMES = { ["editor.hierarchy"] = "windowExplorer", ["editor.inspector"] = "windowProperties", ["editor.console"] = "windowOutput" }
	local function setProgress(text)
		local index, total = string.match(text or "", "(%d+).-(%d+)")
		local ratio = 0
		if index and total then -- some languages put the total first; the bar counts finished steps
			local step, count = math.min(tonumber(index), tonumber(total)), math.max(tonumber(index), tonumber(total))
			if count > 0 then ratio = math.clamp((step - 1) / count, 0, 1) end
		end
		fill.Size = UDim2.new(ratio, 0, 1, 0)
	end
	local function render()
		local view = controller.view
		for _, item in labeled do item[1].Text = controller:t(item[2]) end
		for _, b in buttons do b.inst.Text = string.upper(controller:t(b.key)) end
		title.Text, title.TextSize = string.upper(view.title or ""), 22
		body.Text, hint.Text, notice.Text = view.body, view.hint, view.notice
		hintBox.Visible = (view.hint or "") ~= ""
		progress.Text, progress.TextSize = string.upper(view.progress or ""), 11
		setProgress(view.progress)
		if view.completed then fill.Size = UDim2.new(1, 0, 1, 0) end
		card.Visible = not view.completed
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
		end, "outline").Size = UDim2.new(1, 0, 0, 32)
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
