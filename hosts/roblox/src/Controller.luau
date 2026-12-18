--!nocheck
-- Tutorlume - Roblox Studio host. UI-agnostic driver: owns the runtime, drains editor events,
-- turns the core's UI commands into plain view state and persists progress.
--   deps.core      TutorlumeTutorial module        deps.adapter  StudioAdapter instance
--   deps.store     { get(key), set(key, value) } (plugin:GetSetting / SetSetting)
--   deps.json      { encode(table), decode(string) }
--   deps.uiText    UiText module (panel labels)
--   deps.uiTables  optional { [locale] = { key = text } } panel label translations (see UiText)
--   deps.systemLocale  optional editor language code (e.g. StudioService.StudioLocaleId), used by the "auto" language
-- Learner preferences (language, level, hints) are stored under tutorlume.language / tutorlume.level / tutorlume.hints.
local Controller = {}
Controller.__index = Controller

function Controller.new(deps)
	local hints = deps.store.get("tutorlume.hints")
	return setmetatable({
		core = deps.core, UiText = deps.uiText, adapter = deps.adapter, store = deps.store, json = deps.json, systemLocale = deps.systemLocale,
		language = deps.store.get("tutorlume.language") or "auto", -- "auto", "default" (the tutorial's own text) or a locale code
		level = deps.store.get("tutorlume.level") or "beginner",
		hints = hints ~= false,
		tables = {}, uiTables = deps.uiTables or {},
		runtime = nil, doc = nil,
		view = { title = "", body = "", hint = "", notice = "", progress = "", highlight = "", running = false, completed = false },
		descriptions = {},
	}, Controller)
end

function Controller:stateKey() return "tutorlume.state." .. self.doc.id end

-- The locale whose string table applies, or nil for the tutorial's own text.
function Controller:effectiveLocale()
	if self.language == "default" then return nil end
	if self.language ~= "auto" then return self.tables[self.language] and self.language or nil end
	local available = {}
	for code in self.tables do table.insert(available, code) end
	table.sort(available)
	return self.core.chooseLocale(self.systemLocale, available, nil)
end

-- tables: optional { [locale] = string table }. keep: also resume a finished tutorial (used when a preference changes).
-- Returns true, or false plus a message when the tutorial is invalid.
function Controller:load(doc, tables, keep)
	local tutorial, diag = self.core.load(doc)
	if not tutorial then
		local parts = {}
		for _, d in diag.items do table.insert(parts, d.code .. " " .. d.path) end
		return false, table.concat(parts, "; ")
	end
	self.doc, self.tutorial, self.tables = doc, tutorial, tables or {}
	self.runtime = self.core.newRuntime(tutorial, self.adapter:asCore())
	self.runtime:setProfile({ level = self.level, showHints = self.hints })
	local locale = self:effectiveLocale()
	if locale then self.runtime:localize(self.tables[locale]) end
	self.descriptions = {}
	for _, step in tutorial.steps do self.descriptions[step.id] = step.description end
	self.view = { title = "", body = "", hint = "", notice = "", progress = "", highlight = "", running = true, completed = false }
	local saved = self.store.get(self:stateKey())
	local resumed = false
	if saved then
		local okDecode, state = pcall(self.json.decode, saved)
		if okDecode and type(state) == "table" and (state.session == "running" or (keep and state.session == "completed")) then
			resumed = self.runtime:restore(state)
		end
	end
	if not resumed then self.runtime:start() end
	if self.runtime.session == "completed" then
		self.view.completed, self.view.running, self.view.title = true, false, self:t("completedTitle")
	end
	self:pump()
	return true
end

-- Re-applies language, level and hints to the open tutorial, keeping its progress.
function Controller:reload()
	if not self.doc then return end
	self:pump()
	self:load(self.doc, self.tables, true)
end

function Controller:setLanguage(code)
	self.language = code
	self.store.set("tutorlume.language", code)
	self:reload()
end

function Controller:setLevel(level)
	if level ~= "beginner" and level ~= "intermediate" and level ~= "advanced" then return false end
	self.level = level
	self.store.set("tutorlume.level", level)
	self:reload()
	return true
end

function Controller:setHints(on)
	self.hints = on == true
	self.store.set("tutorlume.hints", self.hints)
	self:reload()
end

-- Panel label in the language chosen for the tutorial texts ("auto" follows the editor; English when no table fits).
function Controller:t(key, ...)
	local locale
	if self.language ~= "default" then
		local available = {}
		for code in self.uiTables do table.insert(available, code) end
		table.sort(available)
		locale = self.core.chooseLocale(self.language == "auto" and self.systemLocale or self.language, available, nil)
	end
	return self.UiText.new(locale and self.uiTables[locale] or nil):get(key, ...)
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
			view.progress = self:t("stepOf", cmd.index, cmd.total)
		elseif cmd.kind == "hint" then view.hint = cmd.text
		elseif cmd.kind == "notice" then view.notice = cmd.text
		elseif cmd.kind == "highlight" then view.highlight = cmd.element
		elseif cmd.kind == "clear_highlight" then view.highlight = ""
		elseif cmd.kind == "tutorial_completed" then
			view.completed, view.running = true, false
			view.title, view.body, view.hint, view.highlight = self:t("completedTitle"), "", "", ""
			view.notice = ""
		elseif cmd.kind == "tutorial_failed" then view.running, view.notice = false, cmd.text
		end
	end
	if changed then self.store.set(self:stateKey(), self.json.encode(self.runtime:save())) end
	return view
end

function Controller:report(outcome)
	if outcome == "unsupported" then self.view.notice = self:t("handOnly")
	elseif outcome == "failed" then self.view.notice = self:t("actionFailed") end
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
