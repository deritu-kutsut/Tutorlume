--!nocheck
-- Runs conformance/vectors/*.json against the Luau port.
-- Usage, from the repository root: lune run ports/luau/run_conformance
local fs = require("@lune/fs")
local serde = require("@lune/serde")
local process = require("@lune/process")
local Core = require("./TutorlumeTutorial")

local VECTORS = "conformance/vectors"
local files = fs.readDir(VECTORS)
table.sort(files)

local function readJson(path)
	return serde.decode("json", fs.readFile(path))
end

local passed, total = 0, 0
for _, file in files do
	if string.sub(file, -5) ~= ".json" then continue end
	total += 1
	local errors = {}
	local function fail(message) table.insert(errors, message) end
	local vector = readJson(VECTORS .. "/" .. file)
	local doc = vector.tutorial or readJson(VECTORS .. "/" .. vector.tutorialFile)
	local tutorial, diag = Core.load(doc)
	if not tutorial then
		for _, d in diag.items do fail(d.code .. " " .. d.path) end
	else
		local sim = Core.newSimEditor(vector.sim)
		local policy = vector.policy
		-- Profile and string table are host settings, applied to every new runtime. A string table rewrites the
		-- tutorial's texts, so each runtime gets a freshly loaded one.
		local function newRuntime()
			local created = Core.newRuntime(Core.load(doc), sim, policy)
			if vector.profile then created:setProfile(vector.profile) end
			if vector.strings then created:localize(vector.strings) end
			return created
		end
		local runtime = newRuntime()
		local commands, outcome = {}, ""
		local function flush()
			for _, e in sim.takeEvents() do runtime:post(e) end
			commands = runtime:tick()
		end
		for index, op in vector.steps do
			local where = string.format("%s step %d (%s)", file, index, op.op)
			outcome = ""
			local name = op.op
			if name == "start" then runtime:start()
			elseif name == "restart" then runtime:restart()
			elseif name == "tick" or name == "flush" then
			elseif name == "sim.select" then sim.select(op.name)
			elseif name == "sim.create" then sim.create(op.name, op.type)
			elseif name == "sim.add_component" then sim.addComponent(op.name, op.component)
			elseif name == "sim.set_property" then sim.setProperty(op.name, op.component or "", op.property, op.value)
			elseif name == "event" then runtime:post({ type = op.type, payload = op.payload or {} })
			elseif name == "step_confirm" then runtime:post({ type = "step.confirm" })
			elseif name == "show_me" then outcome = runtime:showMe()
			elseif name == "do_it" then outcome = runtime:doItForMe()
			elseif name == "confirm_action" then outcome = runtime:confirmAction(op.accept == true)
			elseif name == "skip" then runtime:skip()
			elseif name == "save_restore" then
				local saved = runtime:save()
				runtime = newRuntime()
				if not runtime:restore(saved) then fail("restore failed") end
			else
				fail("unknown op " .. tostring(name))
			end
			if not op.hold then flush() end
			local expect = op.expect
			if expect then
				local snap = runtime:snapshot()
				local function same(key, actual)
					if expect[key] ~= nil and expect[key] ~= actual then
						fail(string.format("%s: %s expected '%s' but was '%s'", where, key, tostring(expect[key]), tostring(actual)))
					end
				end
				same("session", snap.session)
				same("step", snap.step)
				same("stepState", snap.stepState)
				same("outcome", outcome)
				same("manualFallback", snap.manualFallback)
				same("awaitingConfirmation", snap.awaitingConfirmation)
				same("alreadyDone", snap.alreadyDone)
				for id, state in expect.steps or {} do
					if snap.steps[id] ~= state then fail(where .. ": step '" .. id .. "' expected " .. state .. " but was " .. tostring(snap.steps[id])) end
				end
				for _, code in expect.diagnostics or {} do
					if not runtime.diag.has(code) then fail(where .. ": missing diagnostic " .. code) end
				end
				-- stepText / hint / notice: the text of the last such command of this operation; "" when none was emitted.
				local stepText, hint, notice = "", "", ""
				for _, c in commands do
					if c.kind == "step_shown" then stepText = c.text
					elseif c.kind == "hint" then hint = c.text
					elseif c.kind == "notice" then notice = c.text end
				end
				same("stepText", stepText)
				same("hint", hint)
				same("notice", notice)
				if expect.commands then
					local at = 1
					for _, c in commands do
						if expect.commands[at] == c.kind then at += 1 end
					end
					if at ~= #expect.commands + 1 then fail(where .. ": expected ui commands not produced in order") end
				end
				if expect.focused then
					local same_ = #expect.focused == #sim.focused
					for i, f in expect.focused do same_ = same_ and sim.focused[i] == f end
					if not same_ then fail(where .. ": focused elements differ") end
				end
			end
		end
	end
	if #errors == 0 then passed += 1 end
	print((#errors == 0 and "ok   " or "FAIL ") .. string.gsub(file, "%.json$", ""))
	for _, e in errors do print("       " .. e) end
end
print(string.format("%d/%d vectors passed", passed, total))
process.exit(if passed == total and total > 0 then 0 else 1)
