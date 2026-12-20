--!nocheck
-- Tutorlume - Luau port of the core (for Roblox Studio plugins and Lune).
-- Same behavior as the C++ core: it must pass every vector in conformance/vectors.
-- Documents are plain Lua tables (decode JSON with HttpService:JSONDecode or Lune's serde).

local M = {}
M.VERSION = "0.2.0"
M.SCHEMA_VERSION = "1.0"

-- ---- Catalog ----------------------------------------------------------------------------------

local CATALOG = {
	["editor.open_panel"] = { risk = 0, args = { "panel" } },
	["editor.focus_element"] = { risk = 0, args = { "element" } },
	["editor.select_object"] = { risk = 1, args = { "object" } },
	["editor.create_object"] = { risk = 2, args = { "name" } },
	["editor.add_component"] = { risk = 2, args = { "object", "component" } },
	["editor.create_folder"] = { risk = 2, args = { "path" } },
	["editor.set_property"] = { risk = 3, args = { "object", "property", "value" } },
	["editor.import_asset"] = { risk = 4, args = { "path" } },
	["host.run"] = { risk = 2, args = { "name" } },
}
M.CATALOG = CATALOG

local CAPABILITIES = {
	["selection.read"] = true, ["objects.inspect"] = true, ["ui.highlight"] = true, ["actions.execute"] = true,
	["actions.undo"] = true, ["events.subscribe"] = true, ["ui.blocking"] = true, ["timeline.inspect"] = true,
}

local function deepEqual(a, b)
	if type(a) ~= type(b) then return false end
	if type(a) ~= "table" then return a == b end
	for k, v in a do if not deepEqual(v, b[k]) then return false end end
	for k in b do if a[k] == nil then return false end end
	return true
end

local function set(list) local s = {} for _, v in list do s[v] = true end return s end

-- ---- Loader -----------------------------------------------------------------------------------

local function validId(s)
	return type(s) == "string" and string.match(s, "^[a-z0-9][a-z0-9._%-]*$") ~= nil
end

local function newDiagnostics()
	local diag = { items = {} }
	function diag.add(code, severity, path, message)
		table.insert(diag.items, { code = code, severity = severity, path = path, message = message })
	end
	function diag.error(code, path, message) diag.add(code, "error", path, message) end
	function diag.has(code)
		for _, d in diag.items do if d.code == code then return true end end
		return false
	end
	function diag.hasErrors()
		for _, d in diag.items do if d.severity == "error" then return true end end
		return false
	end
	return diag
end

local function checkKeys(diag, obj, path, allowed)
	for key in obj do
		if not allowed[key] then diag.error("definition.unknown_key", path .. "/" .. tostring(key), "unknown property '" .. tostring(key) .. "'") end
	end
end

local function reqString(diag, obj, key, path, required)
	local v = obj[key]
	if v == nil then
		if required then diag.error("definition.missing_property", path .. "/" .. key, "missing required property '" .. key .. "'") end
		return nil
	end
	if type(v) ~= "string" or (required and v == "") then
		diag.error("definition.wrong_type", path .. "/" .. key, "'" .. key .. "' must be a non-empty string")
		return nil
	end
	return v
end

local function objectRef(diag, v, path)
	if type(v) ~= "table" then diag.error("definition.wrong_type", path, "expected an object reference") return nil end
	checkKeys(diag, v, path, set({ "name", "objectType" }))
	local name = reqString(diag, v, "name", path, true)
	if not name then return nil end
	return { name = name, objectType = reqString(diag, v, "objectType", path, false) or "" }
end

local function condition(diag, v, path, depth)
	if type(v) ~= "table" then diag.error("definition.wrong_type", path, "a condition must be an object") return nil end
	if depth > 16 then diag.error("definition.too_deep", path, "conditions are nested too deeply") return nil end
	local t = reqString(diag, v, "type", path, true)
	if not t then return nil end
	local c = { kind = t, children = {} }
	if t == "manual" then
		checkKeys(diag, v, path, set({ "type" }))
	elseif t == "selection-matches" or t == "object-exists" then
		checkKeys(diag, v, path, set({ "type", "object" }))
		c.object = objectRef(diag, v.object, path .. "/object")
		if not c.object then return nil end
	elseif t == "component-exists" then
		checkKeys(diag, v, path, set({ "type", "object", "component" }))
		c.object = objectRef(diag, v.object, path .. "/object")
		c.component = reqString(diag, v, "component", path, true)
		if not c.object or not c.component then return nil end
	elseif t == "property-equals" or t == "property-changed" then
		checkKeys(diag, v, path, set({ "type", "object", "component", "property", "value" }))
		c.object = objectRef(diag, v.object, path .. "/object")
		c.property = reqString(diag, v, "property", path, true)
		c.component = reqString(diag, v, "component", path, false) or ""
		local ok = c.object ~= nil and c.property ~= nil
		if t == "property-equals" then
			if v.value == nil then diag.error("definition.missing_property", path .. "/value", "property-equals needs a 'value'") ok = false end
			c.value = v.value
		end
		if not ok then return nil end
	elseif t == "event-received" then
		checkKeys(diag, v, path, set({ "type", "event" }))
		c.event = reqString(diag, v, "event", path, true)
		if not c.event then return nil end
	elseif t == "action-succeeded" then
		checkKeys(diag, v, path, set({ "type", "action" }))
		c.action = reqString(diag, v, "action", path, true)
		if not c.action then return nil end
		if not CATALOG[c.action] then diag.error("definition.unknown_action", path .. "/action", "unknown action '" .. c.action .. "'") return nil end
	elseif t == "host" then
		checkKeys(diag, v, path, set({ "type", "check" }))
		c.check = reqString(diag, v, "check", path, true)
		if not c.check then return nil end
	elseif t == "all" or t == "any" then
		checkKeys(diag, v, path, set({ "type", "conditions" }))
		if type(v.conditions) ~= "table" or #v.conditions == 0 then
			diag.error("definition.wrong_type", path .. "/conditions", "'" .. t .. "' needs a non-empty 'conditions' array")
			return nil
		end
		local ok = true
		for i, item in v.conditions do
			local child = condition(diag, item, path .. "/conditions/" .. (i - 1), depth + 1)
			if child then table.insert(c.children, child) else ok = false end
		end
		if not ok then return nil end
	elseif t == "not" then
		checkKeys(diag, v, path, set({ "type", "condition" }))
		if v.condition == nil then diag.error("definition.missing_property", path .. "/condition", "'not' needs a 'condition'") return nil end
		local child = condition(diag, v.condition, path .. "/condition", depth + 1)
		if not child then return nil end
		table.insert(c.children, child)
	else
		diag.error("definition.unknown_condition", path .. "/type", "unknown condition type '" .. t .. "'")
		return nil
	end
	return c
end

local function actions(diag, list, path, out, maxRisk)
	if list == nil then return end
	if type(list) ~= "table" then diag.error("definition.wrong_type", path, "expected an array of actions") return end
	for i, item in list do
		local p = path .. "/" .. (i - 1)
		if type(item) ~= "table" then diag.error("definition.wrong_type", p, "an action must be an object") continue end
		checkKeys(diag, item, p, set({ "action", "args" }))
		local id = reqString(diag, item, "action", p, true)
		if not id then continue end
		local info = CATALOG[id]
		if not info then diag.error("definition.unknown_action", p .. "/action", "unknown action '" .. id .. "'") continue end
		if item.args ~= nil and type(item.args) ~= "table" then diag.error("definition.wrong_type", p .. "/args", "'args' must be an object") continue end
		local args = item.args or {}
		if info.risk > maxRisk then diag.error("definition.action_risk", p .. "/action", "action '" .. id .. "' has risk " .. info.risk .. " and is not allowed here") continue end
		local ok = true
		for _, name in info.args do
			if args[name] == nil then diag.error("definition.missing_argument", p .. "/args/" .. name, "action '" .. id .. "' needs argument '" .. name .. "'") ok = false end
		end
		if ok then table.insert(out, { id = id, args = args }) end
	end
end

local STEP_KEYS = set({ "id", "title", "description", "hint", "highlight", "requires", "goal", "show", "doIt", "next", "levels" })

local function step(diag, v, path)
	local s = { id = "", title = "", description = "", hint = "", highlight = "", requires = {}, show = {}, doIt = {}, next = {}, levels = {} }
	if type(v) ~= "table" then diag.error("definition.wrong_type", path, "a step must be an object") return s end
	checkKeys(diag, v, path, STEP_KEYS)
	s.id = reqString(diag, v, "id", path, true) or ""
	if s.id ~= "" and not validId(s.id) then diag.error("definition.invalid_id", path .. "/id", "step id '" .. s.id .. "' must match ^[a-z0-9][a-z0-9._-]*$") end
	s.title = reqString(diag, v, "title", path, true) or ""
	s.description = reqString(diag, v, "description", path, false) or ""
	s.hint = reqString(diag, v, "hint", path, false) or ""
	s.highlight = reqString(diag, v, "highlight", path, false) or ""
	if v.requires ~= nil then
		if type(v.requires) ~= "table" then
			diag.error("definition.wrong_type", path .. "/requires", "'requires' must be an array of capability ids")
		else
			for i, c in v.requires do
				if type(c) ~= "string" or not CAPABILITIES[c] then diag.error("definition.unknown_capability", path .. "/requires/" .. (i - 1), "unknown capability")
				else table.insert(s.requires, c) end
			end
		end
	end
	if v.levels ~= nil then
		if type(v.levels) ~= "table" then
			diag.error("definition.wrong_type", path .. "/levels", "'levels' must be an array of learner levels")
		else
			for i, l in v.levels do
				if l ~= "beginner" and l ~= "intermediate" and l ~= "advanced" then diag.error("definition.unknown_level", path .. "/levels/" .. (i - 1), "level must be beginner, intermediate or advanced")
				else table.insert(s.levels, l) end
			end
		end
	end
	if v.goal ~= nil then s.goal = condition(diag, v.goal, path .. "/goal", 0) end
	actions(diag, v.show, path .. "/show", s.show, 1)
	actions(diag, v.doIt, path .. "/doIt", s.doIt, 4)
	if v.next ~= nil then
		if type(v.next) == "string" then
			table.insert(s.next, { target = v.next })
		elseif type(v.next) == "table" then
			for i, b in v.next do
				local p = path .. "/next/" .. (i - 1)
				if type(b) ~= "table" then diag.error("definition.wrong_type", p, "a branch must be an object") continue end
				checkKeys(diag, b, p, set({ "when", "goto" }))
				local target = reqString(diag, b, "goto", p, true)
				if not target then continue end
				local branch = { target = target }
				if b.when ~= nil then
					branch.when = condition(diag, b.when, p .. "/when", 0)
					if not branch.when then continue end
				end
				table.insert(s.next, branch)
			end
		else
			diag.error("definition.wrong_type", path .. "/next", "'next' must be a step id or an array of branches")
		end
	end
	return s
end

-- Returns tutorial, diagnostics. The tutorial is nil when there are errors.
-- Picks the best of `available` (array of locale codes) for `requested`: exact, same language, any variant, else fallback.
function M.chooseLocale(requested, available, fallback)
	local function norm(l) return string.lower((string.gsub(l or "", "_", "-"))) end
	local function lang(l) return string.match(l, "^[^-]*") end
	local want = norm(requested)
	if want == "" then return fallback end
	for _, a in available do if norm(a) == want then return a end end
	for _, a in available do if norm(a) == lang(want) then return a end end
	for _, a in available do if lang(norm(a)) == lang(want) then return a end end
	return fallback
end

function M.load(doc)
	local diag = newDiagnostics()
	if type(doc) ~= "table" then diag.error("definition.wrong_type", "", "the tutorial document must be an object") return nil, diag end
	checkKeys(diag, doc, "", set({ "$schema", "schemaVersion", "id", "title", "description", "version", "onAlreadyDone", "steps" }))
	local t = { steps = {}, messages = {
		manualFallback = "This editor cannot verify this step automatically. Confirm it when you are done.",
		manualOnly = "This step has to be done by hand.",
		actionCancelled = "Automatic action cancelled.",
		actionFailed = "The automatic action failed:",
		endlessLoop = "The tutorial was stopped because it never ends.",
		alreadyDone = "Already done in your project. Read this step, then press Confirm step to continue.",
	} }
	t.schemaVersion = reqString(diag, doc, "schemaVersion", "", true)
	if t.schemaVersion and t.schemaVersion ~= M.SCHEMA_VERSION then diag.error("definition.schema_version", "/schemaVersion", "unsupported schemaVersion '" .. t.schemaVersion .. "'") end
	t.id = reqString(diag, doc, "id", "", true) or ""
	if t.id ~= "" and not validId(t.id) then diag.error("definition.invalid_id", "/id", "tutorial id must match ^[a-z0-9][a-z0-9._-]*$") end
	t.title = reqString(diag, doc, "title", "", true) or ""
	t.description = reqString(diag, doc, "description", "", false) or ""
	t.version = reqString(diag, doc, "version", "", false) or ""
	-- What a step does when its goal already holds the moment it is shown: "confirm" (default) or "advance".
	t.onAlreadyDone = reqString(diag, doc, "onAlreadyDone", "", false) or "confirm"
	if t.onAlreadyDone ~= "confirm" and t.onAlreadyDone ~= "advance" then
		diag.error("definition.invalid_value", "/onAlreadyDone", "'onAlreadyDone' must be confirm or advance")
	end
	if type(doc.steps) ~= "table" or #doc.steps == 0 then
		diag.error("definition.missing_property", "/steps", "'steps' must be a non-empty array")
		return nil, diag
	end
	for i, s in doc.steps do t.steps[i] = step(diag, s, "/steps/" .. (i - 1)) end
	local seen = {}
	for i, s in t.steps do
		if s.id ~= "" then
			if seen[s.id] then diag.error("definition.duplicate_step", "/steps/" .. (i - 1) .. "/id", "duplicate step id '" .. s.id .. "'") end
			seen[s.id] = true
		end
	end
	for i, s in t.steps do
		for b, branch in s.next do
			if branch.target ~= "$end" and not seen[branch.target] then
				diag.error("definition.unknown_target", "/steps/" .. (i - 1) .. "/next/" .. (b - 1) .. "/goto", "unknown step '" .. branch.target .. "'")
			end
		end
	end
	if diag.hasErrors() then return nil, diag end
	return t, diag
end

-- ---- Runtime ----------------------------------------------------------------------------------

local Runtime = {}
Runtime.__index = Runtime
M.Runtime = Runtime

local DEFAULT_POLICY = { autoMaxRisk = 2, maxQueuedEvents = 1024, maxTransitions = 10000 }

function M.newRuntime(tutorial, adapter, policy)
	local self = setmetatable({}, Runtime)
	self.tutorial = tutorial
	self.adapter = adapter
	self.policy = {}
	for k, v in DEFAULT_POLICY do
		local override = policy and policy[k]
		if override == nil then override = v end
		self.policy[k] = override
	end
	self.diag = newDiagnostics()
	self.capabilities = adapter.capabilities()
	self.session = "idle"
	self.profile = { level = "beginner", showHints = true }
	self.states = {}
	for i = 1, #tutorial.steps do self.states[i] = "pending" end
	self.current = 0
	self.manualFallback = false
	self.alreadyDone = false
	self.history = { events = {}, actions = {}, confirmed = false }
	self.queue = {}
	self.outbox = {}
	self.transitions = 0
	self.pending = 0
	self.warned = {}
	return self
end

function Runtime:setProfile(profile)
	if profile.level ~= nil then
		if profile.level ~= "beginner" and profile.level ~= "intermediate" and profile.level ~= "advanced" then return false end
		self.profile.level = profile.level
	end
	if profile.showHints ~= nil then self.profile.showHints = profile.showHints == true end
	return true
end

-- Overlays a string table (kind "strings") onto the tutorial; ids, goals and actions are never localized.
function Runtime:localize(strings)
	local t = self.tutorial
	if type(strings) ~= "table" or strings.kind ~= "strings" or strings.schemaVersion ~= "1.0" then
		self.diag.error("l10n.wrong_document", "", "not a string table (expected kind 'strings' and schemaVersion 1.0)")
		return false
	end
	if strings.tutorialId ~= t.id then
		self.diag.error("l10n.wrong_tutorial", "/tutorialId", "the string table belongs to another tutorial")
		return false
	end
	local function set(tbl, key, target, field, path)
		local v = tbl[key]
		if v == nil then return end
		if type(v) ~= "string" then self.diag.error("l10n.wrong_type", path .. "/" .. key, "expected a string") return end
		target[field] = v
	end
	set(strings, "title", t, "title", "")
	set(strings, "description", t, "description", "")
	if type(strings.messages) == "table" then
		for _, key in { "manualFallback", "manualOnly", "actionCancelled", "actionFailed", "endlessLoop", "alreadyDone" } do set(strings.messages, key, t.messages, key, "/messages") end
	end
	local translated = {}
	if type(strings.steps) == "table" then
		for id, entry in strings.steps do
			local index = self:indexOf(id)
			if index == 0 then
				self.diag.add("l10n.unknown_step", "warning", "/steps/" .. id, "the tutorial has no step '" .. id .. "'")
			elseif type(entry) == "table" then
				for _, key in { "title", "description", "hint" } do set(entry, key, t.steps[index], key, "/steps/" .. id) end
				translated[id] = true
			end
		end
	end
	for _, step in t.steps do
		if not translated[step.id] then self.diag.add("l10n.untranslated_step", "info", "/steps/" .. step.id, "step '" .. step.id .. "' has no translation and keeps its current text") end
	end
	return true
end

function Runtime:indexOf(id)
	for i, s in self.tutorial.steps do if s.id == id then return i end end
	return 0
end

function Runtime:support(cap)
	return self.capabilities[cap] or "unsupported"
end

function Runtime:warnOnce(code, path, message)
	local key = code .. "|" .. path
	if not self.warned[key] then
		self.warned[key] = true
		self.diag.add(code, "warning", path, message)
	end
end

function Runtime:emit(kind, stepId, text, element, index, total)
	table.insert(self.outbox, { kind = kind, step = stepId or "", text = text or "", element = element or "", index = index or 0, total = total or 0 })
end

function Runtime:currentStepId()
	return self.current > 0 and self.tutorial.steps[self.current].id or ""
end

function Runtime:currentStepState()
	return self.current > 0 and self.states[self.current] or "pending"
end

function Runtime:start()
	if self.session ~= "idle" then return false end
	self.session = "running"
	self:enter(1)
	return true
end

function Runtime:restart()
	for i = 1, #self.tutorial.steps do self.states[i] = "pending" end
	self.queue, self.outbox, self.warned = {}, {}, {}
	self.transitions, self.pending, self.current = 0, 0, 0
	self.session = "running"
	self:enter(1)
end

function Runtime:post(event)
	if #self.queue >= self.policy.maxQueuedEvents then
		self:warnOnce("runtime.event_queue_full", event.type, "the event queue is full, events are being dropped")
		return
	end
	table.insert(self.queue, { type = event.type, payload = event.payload or {} })
end

function Runtime:finish(state, text)
	self.session = state
	self.alreadyDone = false
	if self.current > 0 then self:emit("clear_highlight", self.tutorial.steps[self.current].id) end
	self:emit(state == "completed" and "tutorial_completed" or "tutorial_failed", "", text)
end

local function requiredCaps(c, out)
	local k = c.kind
	if k == "selection-matches" then
		out["selection.read"] = true
		out["objects.inspect"] = true
	elseif k == "object-exists" or k == "component-exists" or k == "property-equals" then
		out["objects.inspect"] = true
	elseif k == "property-changed" then
		out["objects.inspect"] = true
		out["events.subscribe"] = true
	elseif k == "event-received" then
		out["events.subscribe"] = true
	end
	for _, child in c.children do requiredCaps(child, out) end
end

-- fresh = false only when restoring a step the learner already saw.
function Runtime:enter(index, fresh)
	if fresh == nil then fresh = true end
	local steps = self.tutorial.steps
	if index < 1 or index > #steps then
		self:finish("completed", self.tutorial.title)
		return
	end
	self.transitions += 1
	if self.transitions > self.policy.maxTransitions then
		self.diag.error("runtime.transition_limit", steps[index].id, "too many step transitions, the tutorial looks like an endless loop")
		self:finish("failed", "The tutorial was stopped because it never ends.")
		return
	end
	if #steps[index].levels > 0 and not table.find(steps[index].levels, self.profile.level) then
		self.states[index] = "skipped" -- not meant for this learner level
		self:enter(index + 1)
		return
	end
	self.current = index
	self.states[index] = "waiting_for_detection"
	self.history = { events = {}, actions = {}, confirmed = false }
	self.pending = 0
	self.alreadyDone = false
	local step = steps[index]
	local needed = {}
	for _, c in step.requires do needed[c] = true end
	if step.goal then requiredCaps(step.goal, needed) end
	self.manualFallback = false
	local names = {}
	for cap in needed do table.insert(names, cap) end
	table.sort(names)
	for _, cap in names do
		if self:support(cap) == "unsupported" then
			self.manualFallback = true
			self:warnOnce("runtime.capability_missing", step.id, "adapter does not support '" .. cap .. "'; the step needs manual confirmation")
		end
	end
	self:emit("step_shown", step.id, step.title, "", index, #steps)
	if step.highlight ~= "" and self:support("ui.highlight") ~= "unsupported" then self:emit("highlight", step.id, "", step.highlight) end
	if step.hint ~= "" and self.profile.showHints then self:emit("hint", step.id, step.hint) end
	if self.manualFallback then self:emit("notice", step.id, "This editor cannot verify this step automatically. Confirm it when you are done.") end
	-- A goal that already holds before the learner did anything here does not complete the step unseen: it waits for
	-- step.confirm. The event history is still empty, so only state counts; later events complete steps as usual.
	if fresh and self.tutorial.onAlreadyDone ~= "advance" and not self.manualFallback and step.goal and self:evaluate(step.goal) then
		self.alreadyDone = true
		self:emit("notice", step.id, self.tutorial.messages.alreadyDone)
	end
end

function Runtime:evaluate(c)
	local k, a = c.kind, self.adapter
	if k == "manual" then return self.history.confirmed end
	if k == "selection-matches" then
		local r = a.resolveObject(c.object)
		if r.status == "ambiguous" then self:warnOnce("runtime.ambiguous_object", c.object.name, "more than one object matches '" .. c.object.name .. "'; add an objectType to the tutorial") end
		return r.status == "found" and r.handle ~= "" and a.selection() == r.handle
	elseif k == "object-exists" then
		local r = a.resolveObject(c.object)
		if r.status == "ambiguous" then self:warnOnce("runtime.ambiguous_object", c.object.name, "more than one object matches '" .. c.object.name .. "'; add an objectType to the tutorial") end
		return r.status == "found"
	elseif k == "component-exists" then
		local r = a.resolveObject(c.object)
		return r.status == "found" and a.hasComponent(r.handle, c.component)
	elseif k == "property-equals" then
		local r = a.resolveObject(c.object)
		if r.status ~= "found" then return false end
		local found, value = a.getProperty(r.handle, c.component or "", c.property)
		return found and deepEqual(value, c.value)
	elseif k == "property-changed" then
		local r = a.resolveObject(c.object)
		if r.status ~= "found" then return false end
		for _, e in self.history.events do
			if e.type == "editor.property.changed" and e.payload.object == c.object.name and e.payload.property == c.property then
				local comp = e.payload.component or ""
				if not (c.component ~= "" and comp ~= "" and comp ~= c.component) then return true end
			end
		end
		return false
	elseif k == "event-received" then
		for _, e in self.history.events do if e.type == c.event then return true end end
		return false
	elseif k == "action-succeeded" then
		return self.history.actions[c.action] == true
	elseif k == "host" then
		return a.hostCheck ~= nil and a.hostCheck(c.check) == true
	elseif k == "all" then
		for _, child in c.children do if not self:evaluate(child) then return false end end
		return true
	elseif k == "any" then
		for _, child in c.children do if self:evaluate(child) then return true end end
		return false
	elseif k == "not" then
		return #c.children > 0 and not self:evaluate(c.children[1])
	end
	return false
end

function Runtime:goalSatisfied()
	local step = self.tutorial.steps[self.current]
	if not step.goal or self.manualFallback or self.alreadyDone then return self.history.confirmed end
	return self:evaluate(step.goal)
end

function Runtime:advanceFrom(index)
	for _, branch in self.tutorial.steps[index].next do
		if branch.when and not self:evaluate(branch.when) then continue end
		if branch.target == "$end" then
			self:finish("completed", self.tutorial.title)
			return
		end
		self:enter(self:indexOf(branch.target))
		return
	end
	self:enter(index + 1)
end

function Runtime:settle()
	while self.session == "running" and self.current > 0 and self.states[self.current] == "waiting_for_detection" and self:goalSatisfied() do
		local done = self.current
		local step = self.tutorial.steps[done]
		self.states[done] = "completed"
		self:emit("step_completed", step.id, step.title)
		self:emit("clear_highlight", step.id)
		self:advanceFrom(done)
	end
end

-- Events are handled one at a time so an event meant for the next step is never swallowed by the previous one.
function Runtime:tick()
	if self.session == "running" then
		while #self.queue > 0 and self.session == "running" do
			local event = table.remove(self.queue, 1)
			if event.type == "step.confirm" then self.history.confirmed = true end
			table.insert(self.history.events, event)
			self:settle()
		end
		self:settle()
	end
	local out = self.outbox
	self.outbox = {}
	return out
end

function Runtime:runActions(list, from, firstConfirmed)
	for i = from, #list do
		local info = CATALOG[list[i].id]
		local needs = info.risk >= 4 or info.risk > self.policy.autoMaxRisk
		if needs and not (firstConfirmed and i == from) then
			self.pending = i
			self:emit("confirmation_needed", self:currentStepId(), list[i].id)
			return "needs_confirmation"
		end
		local result = self.adapter.execute(list[i])
		if not result.ok then
			self.diag.error("runtime.action_failed", list[i].id, (result.error and result.error ~= "") and result.error or "the action failed")
			self:emit("notice", self:currentStepId(), self.tutorial.messages.actionFailed .. " " .. (result.error or ""))
			return "failed"
		end
		self.history.actions[list[i].id] = true
	end
	return "executed"
end

function Runtime:showMe()
	if self.session ~= "running" or self.current == 0 then return "denied" end
	local step = self.tutorial.steps[self.current]
	if #step.show == 0 then
		if step.highlight ~= "" and self:support("ui.highlight") ~= "unsupported" then
			self:emit("highlight", step.id, "", step.highlight)
			return "executed"
		end
		return "unsupported"
	end
	if self:support("actions.execute") == "unsupported" then return "unsupported" end
	return self:runActions(step.show, 1, false)
end

function Runtime:doItForMe()
	if self.session ~= "running" or self.current == 0 then return "denied" end
	local step = self.tutorial.steps[self.current]
	if self.alreadyDone and step.goal then
		-- Nothing is left to do, so this completes the step like Confirm step. If the work was undone meanwhile, the step
		-- goes back to normal detection and the actions run.
		if self:evaluate(step.goal) then
			self.history.confirmed = true
			return "executed"
		end
		self.alreadyDone = false
	end
	if #step.doIt == 0 or self:support("actions.execute") == "unsupported" then
		self:emit("notice", step.id, self.tutorial.messages.manualOnly)
		return "unsupported"
	end
	return self:runActions(step.doIt, 1, false)
end

function Runtime:confirmAction(accept)
	if self.pending == 0 or self.session ~= "running" then return "denied" end
	local from = self.pending
	self.pending = 0
	if not accept then
		self:emit("notice", self:currentStepId(), "Automatic action cancelled.")
		return "denied"
	end
	return self:runActions(self.tutorial.steps[self.current].doIt, from, true)
end

function Runtime:skip()
	if self.session ~= "running" or self.current == 0 then return end
	local index = self.current
	self.states[index] = "skipped"
	self:emit("clear_highlight", self.tutorial.steps[index].id)
	self:enter(index + 1)
end

function Runtime:stepTable()
	local steps = {}
	for i, s in self.tutorial.steps do steps[s.id] = self.states[i] end
	return steps
end

function Runtime:save()
	return {
		format = "tutorlume.tutorial.state", version = 1, tutorialId = self.tutorial.id, tutorialVersion = self.tutorial.version,
		session = self.session, currentStep = self:currentStepId(), alreadyDone = self.alreadyDone, steps = self:stepTable(),
	}
end

function Runtime:restore(state)
	if state.format ~= "tutorlume.tutorial.state" or state.tutorialId ~= self.tutorial.id then
		self.diag.error("persistence.mismatch", "", "the saved state belongs to a different tutorial")
		return false
	end
	if type(state.steps) ~= "table" then
		self.diag.error("persistence.corrupt", "/steps", "the saved state has no step table")
		return false
	end
	local loaded = {}
	for i, s in self.tutorial.steps do
		local v = state.steps[s.id] or "pending"
		loaded[i] = (v == "completed" or v == "skipped" or v == "waiting_for_detection") and v or "pending"
	end
	local current = self:indexOf(state.currentStep or "")
	self.queue, self.outbox, self.pending, self.alreadyDone = {}, {}, 0, false
	self.states = loaded
	if state.session == "completed" then
		self.session = "completed"
		self.current = 0
		return true
	end
	if state.session ~= "running" or current == 0 then
		self.diag.add("persistence.step_missing", "warning", "/currentStep", "the saved step no longer exists, resuming at the first unfinished step")
		local first = 1
		while first <= #loaded and (loaded[first] == "completed" or loaded[first] == "skipped") do first += 1 end
		self.session = "running"
		self:enter(first)
		return true
	end
	self.session = "running"
	-- The goal is re-checked against the real editor, never trusted from disk. The learner already saw this step, so a goal
	-- that holds now completes it; a step that was waiting as already done keeps waiting for step.confirm.
	self:enter(current, false)
	if state.alreadyDone == true and self.session == "running" and self.current == current and not self.manualFallback
		and self.tutorial.onAlreadyDone ~= "advance" and self.tutorial.steps[current].goal then
		self.alreadyDone = true
		self:emit("notice", self.tutorial.steps[current].id, self.tutorial.messages.alreadyDone)
	end
	return true
end

function Runtime:snapshot()
	return {
		session = self.session, step = self:currentStepId(), stepState = self:currentStepState(),
		manualFallback = self.manualFallback, alreadyDone = self.alreadyDone, awaitingConfirmation = self.pending > 0, steps = self:stepTable(),
	}
end

-- ---- Simulated editor (same behavior as the C++ SimEditor, used by the conformance vectors) ------

function M.newSimEditor(state)
	local sim = { objects = {}, caps = {}, selected = "", events = {}, panels = {}, focused = {}, folders = {}, nextId = 1 }
	for _, id in { "selection.read", "objects.inspect", "ui.highlight", "actions.execute", "events.subscribe" } do sim.caps[id] = "native" end
	sim.caps["actions.undo"] = "unsupported"
	sim.caps["ui.blocking"] = "unsupported"
	sim.caps["timeline.inspect"] = "unsupported"

	local function matches(ref)
		local found = {}
		for _, o in sim.objects do
			if o.name == ref.name and (ref.objectType == nil or ref.objectType == "" or o.type == ref.objectType) then table.insert(found, o) end
		end
		return found
	end
	local function byHandle(h)
		for _, o in sim.objects do if o.handle == h then return o end end
		return nil
	end
	local function push(kind, payload) table.insert(sim.events, { type = kind, payload = payload }) end
	local OK = { ok = true, error = "" }

	function sim.resolveObject(ref)
		local found = matches(ref)
		if #found == 0 then return { status = "not_found", handle = "", confidence = 0, diagnostic = "no object named '" .. ref.name .. "'" } end
		if #found == 1 then return { status = "found", handle = found[1].handle, confidence = 1, diagnostic = "" } end
		return { status = "ambiguous", handle = "", confidence = 0, diagnostic = "several objects named '" .. ref.name .. "'" }
	end
	function sim.capabilities() return sim.caps end
	function sim.selection() return sim.selected end
	function sim.hasComponent(h, c)
		local o = byHandle(h)
		return o ~= nil and table.find(o.components, c) ~= nil
	end
	function sim.getProperty(h, component, property)
		local o = byHandle(h)
		if not o then return false, nil end
		if component ~= "" then
			local v = o.properties[component .. "." .. property]
			return v ~= nil, v
		end
		for key, v in o.properties do
			if key == property or string.sub(key, -(#property + 1)) == "." .. property then return true, v end
		end
		return false, nil
	end
	function sim.select(name)
		local r = sim.resolveObject({ name = name, objectType = "" })
		if r.status ~= "found" then return false end
		sim.selected = r.handle
		push("editor.selection.changed", { object = name })
		return true
	end
	function sim.create(name, kind)
		table.insert(sim.objects, { handle = "obj-" .. sim.nextId, name = name, type = (kind and kind ~= "") and kind or "GameObject", components = { "Transform" }, properties = {} })
		sim.nextId += 1
		push("editor.object.created", { object = name })
		return true
	end
	function sim.addComponent(name, component)
		local r = sim.resolveObject({ name = name, objectType = "" })
		if r.status ~= "found" then return false end
		table.insert(byHandle(r.handle).components, component)
		push("editor.component.added", { object = name, component = component })
		return true
	end
	function sim.setProperty(name, component, property, value)
		local r = sim.resolveObject({ name = name, objectType = "" })
		if r.status ~= "found" then return false end
		byHandle(r.handle).properties[(component ~= "" and component .. "." or "") .. property] = value
		push("editor.property.changed", { object = name, component = component, property = property })
		return true
	end
	function sim.takeEvents()
		local out = sim.events
		sim.events = {}
		return out
	end
	function sim.execute(action)
		local args, id = action.args, action.id
		if id == "editor.open_panel" then table.insert(sim.panels, args.panel) return OK end
		if id == "editor.focus_element" then table.insert(sim.focused, args.element) return OK end
		if id == "editor.create_folder" then table.insert(sim.folders, args.path) return OK end
		if id == "editor.import_asset" then return OK end
		if id == "editor.create_object" then sim.create(args.name, args.objectType) return OK end
		local ref = args.object
		if type(ref) ~= "table" then return { ok = false, error = "missing object argument" } end
		local r = sim.resolveObject({ name = ref.name, objectType = ref.objectType })
		if r.status == "ambiguous" then return { ok = false, error = "the object reference is ambiguous: " .. ref.name } end
		if r.status ~= "found" then return { ok = false, error = "object not found: " .. ref.name } end
		if id == "editor.select_object" then sim.select(ref.name) return OK end
		if id == "editor.add_component" then sim.addComponent(ref.name, args.component) return OK end
		if id == "editor.set_property" then sim.setProperty(ref.name, args.component or "", args.property, args.value) return OK end
		return { ok = false, error = "unsupported action " .. id }
	end

	state = state or {}
	for key, v in state.capabilities or {} do sim.caps[key] = v end
	for _, item in state.objects or {} do
		sim.create(item.name, item.type or "GameObject")
		local o = sim.objects[#sim.objects]
		for _, c in item.components or {} do table.insert(o.components, c) end
		for key, v in item.properties or {} do o.properties[key] = v end
	end
	sim.events = {}
	if state.selection and state.selection ~= "" then
		sim.select(state.selection)
		sim.events = {}
	end
	return sim
end

return M
