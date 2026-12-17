--!nocheck
-- Ruvyxo Tutorial Engine - Roblox Studio host. UI-agnostic driver: owns the runtime, drains editor events,
-- turns the core's UI commands into plain view state and persists progress.
--   deps.core      RuvyxoTutorial module        deps.adapter  StudioAdapter instance
--   deps.store     { get(key), set(key, value) } (plugin:GetSetting / SetSetting)
--   deps.json      { encode(table), decode(string) }
local Controller = {}
Controller.__index = Controller

function Controller.new(deps)
	return setmetatable({
		core = deps.core, adapter = deps.adapter, store = deps.store, json = deps.json,
		runtime = nil, doc = nil,
		view = { title = "", body = "", hint = "", notice = "", progress = "", highlight = "", running = false, completed = false },
		descriptions = {},
	}, Controller)
end

function Controller:stateKey() return "ruvyxo.state." .. self.doc.id end

-- Returns true, or false plus a message when the tutorial is invalid.
function Controller:load(doc)
	local tutorial, diag = self.core.load(doc)
	if not tutorial then
		local parts = {}
		for _, d in diag.items do table.insert(parts, d.code .. " " .. d.path) end
		return false, table.concat(parts, "; ")
	end
	self.doc, self.tutorial = doc, tutorial
	self.descriptions = {}
	for _, step in tutorial.steps do self.descriptions[step.id] = step.description end
	self.runtime = self.core.newRuntime(tutorial, self.adapter:asCore())
	self.view = { title = "", body = "", hint = "", notice = "", progress = "", highlight = "", running = true, completed = false }
	local saved = self.store.get(self:stateKey())
	local resumed = false
	if saved then
		local okDecode, state = pcall(self.json.decode, saved)
		if okDecode and type(state) == "table" and state.session == "running" then resumed = self.runtime:restore(state) end
	end
	if not resumed then self.runtime:start() end
	self:pump()
	return true
end

function Controller:pump()
	if not self.runtime then return self.view end
	for _, event in self.adapter:takeEvents() do self.runtime:post(event) end
	local view = self.view
	local changed = false
	for _, cmd in self.runtime:tick() do
		changed = true
		if cmd.kind == "step_shown" then
			view.title, view.body = cmd.text, self.descriptions[cmd.step] or ""
			view.hint, view.notice, view.highlight = "", "", ""
			view.progress = string.format("Step %d of %d", cmd.index, cmd.total)
		elseif cmd.kind == "hint" then view.hint = cmd.text
		elseif cmd.kind == "notice" then view.notice = cmd.text
		elseif cmd.kind == "highlight" then view.highlight = cmd.element
		elseif cmd.kind == "clear_highlight" then view.highlight = ""
		elseif cmd.kind == "tutorial_completed" then
			view.completed, view.running = true, false
			view.title, view.body, view.hint, view.highlight = "Tutorial completed!", "", "", ""
		elseif cmd.kind == "tutorial_failed" then view.running, view.notice = false, cmd.text
		end
	end
	if changed then self.store.set(self:stateKey(), self.json.encode(self.runtime:save())) end
	return view
end

function Controller:report(outcome)
	if outcome == "unsupported" then self.view.notice = "This step has to be done by hand."
	elseif outcome == "failed" then self.view.notice = "The automatic action failed. Do this step by hand." end
end

function Controller:showMe()
	if not self.runtime then return end
	self:report(self.runtime:showMe())
	self:pump()
end

-- `confirm` is asked for actions that change the place (risk above the auto limit) and returns a boolean.
function Controller:doIt(confirm)
	if not self.runtime then return end
	local outcome = self.runtime:doItForMe()
	if outcome == "needs_confirmation" then outcome = self.runtime:confirmAction(confirm()) end
	self:report(outcome)
	self:pump()
end

function Controller:confirmStep()
	if not self.runtime then return end
	self.runtime:post({ type = "step.confirm" })
	self:pump()
end

function Controller:skip()
	if not self.runtime then return end
	self.runtime:skip()
	self:pump()
end

function Controller:restart()
	if not self.runtime then return end
	self.store.set(self:stateKey(), nil)
	self.view.completed, self.view.running = false, true
	self.runtime:restart()
	self:pump()
end

return Controller
