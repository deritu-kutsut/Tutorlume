--!nocheck
-- Tutorlume - Roblox Studio host. Answers the core's editor requests against the DataModel.
-- Everything Studio-specific comes in through `env`, so the adapter can be tested under Lune:
--   env.root       the Instance whose descendants tutorials may touch (Workspace)
--   env.selection  { Get = function() -> {Instance}, Set = function({Instance}), Changed = signal? }
--   env.newInstance optional Instance.new replacement (tests)
--   env.history    optional ChangeHistoryService (SetWaypoint)
-- Roblox has no components: a "component" is a child instance (PointLight, Script, Weld...), found by class or name.

local Adapter = {}
Adapter.__index = Adapter

local GENERIC_TYPES = { [""] = true, ["Instance"] = true, ["GameObject"] = true, ["Actor"] = true }

function Adapter.new(env)
	local self = setmetatable({}, Adapter)
	self.env = env
	self.ids = {} -- instance -> handle
	self.byId = {} -- handle -> instance
	self.nextId = 1
	self.events = {}
	self.connections = {}
	if env.selection and env.selection.Changed then
		local ok, conn = pcall(function()
			return env.selection.Changed:Connect(function()
				local picked = env.selection.Get()
				table.insert(self.events, { type = "editor.selection.changed", payload = { object = picked[1] and picked[1].Name or "" } })
			end)
		end)
		if ok then table.insert(self.connections, conn) end
	end
	return self
end

function Adapter:destroy()
	for _, conn in self.connections do pcall(function() conn:Disconnect() end) end
	self.connections = {}
end

-- Studio has the global Instance; tests pass env.newInstance because Lune has none.
function Adapter:factory()
	return self.env.newInstance or Instance.new
end

function Adapter:takeEvents()
	local out = self.events
	self.events = {}
	return out
end

function Adapter:handleOf(inst)
	local id = self.ids[inst]
	if not id then
		id = "i" .. self.nextId
		self.nextId += 1
		self.ids[inst] = id
		self.byId[id] = inst
		-- Property edits on instances the tutorial cares about become events (property-changed conditions).
		pcall(function()
			table.insert(self.connections, inst.Changed:Connect(function(property)
				table.insert(self.events, { type = "editor.property.changed", payload = { object = inst.Name, property = tostring(property) } })
			end))
		end)
	end
	return id
end

function Adapter:instance(handle)
	local inst = self.byId[handle]
	if inst and inst.Parent == nil then return nil end -- deleted since
	return inst
end

local function isA(inst, className)
	local ok, result = pcall(function() return inst:IsA(className) end)
	return ok and result
end

function Adapter:matches(ref)
	local found = {}
	local wanted = ref.objectType or ""
	for _, inst in self.env.root:GetDescendants() do
		if inst.Name == ref.name and (GENERIC_TYPES[wanted] or isA(inst, wanted)) then table.insert(found, inst) end
	end
	return found
end

function Adapter:capabilities()
	return {
		["selection.read"] = "native", ["objects.inspect"] = "native", ["actions.execute"] = "native",
		["events.subscribe"] = "native", ["actions.undo"] = "partial", ["ui.highlight"] = "partial",
	}
end

function Adapter.resolveObject(self, ref)
	local found = self:matches(ref)
	if #found == 0 then return { status = "not_found", handle = "", confidence = 0, diagnostic = "no object named '" .. ref.name .. "'" } end
	if #found > 1 then return { status = "ambiguous", handle = "", confidence = 0, diagnostic = #found .. " objects are named '" .. ref.name .. "'" } end
	return { status = "found", handle = self:handleOf(found[1]), confidence = 1, diagnostic = "" }
end

function Adapter:selection()
	local picked = self.env.selection.Get()
	return picked[1] and self:handleOf(picked[1]) or ""
end

-- A component is a direct child whose class or name matches ("PointLight", "pointlight").
function Adapter:findComponent(inst, name)
	local wanted = string.lower(name)
	for _, child in inst:GetChildren() do
		if string.lower(child.ClassName) == wanted or string.lower(child.Name) == wanted then return child end
	end
	return nil
end

function Adapter:hasComponent(handle, component)
	local inst = self:instance(handle)
	return inst ~= nil and self:findComponent(inst, component) ~= nil
end

function Adapter:getProperty(handle, component, property)
	local inst = self:instance(handle)
	if not inst then return false, nil end
	local target = inst
	if component ~= "" then target = self:findComponent(inst, component) end
	if not target then return false, nil end
	local ok, value = pcall(function() return target[property] end)
	if not ok then return false, nil end
	local kind = typeof(value)
	if kind == "number" or kind == "boolean" or kind == "string" then return true, value end
	return true, tostring(value)
end

local function ok() return { ok = true, error = "" } end
local function fail(message) return { ok = false, error = message } end

local function convert(current, value)
	-- JSON has no Color3/Vector3; accept {r,g,b} / {x,y,z} arrays and strings for those.
	local kind = typeof(current)
	if kind == "Color3" and type(value) == "table" then return Color3.new(value[1] or 0, value[2] or 0, value[3] or 0) end
	if kind == "Vector3" and type(value) == "table" then return Vector3.new(value[1] or 0, value[2] or 0, value[3] or 0) end
	return value
end

function Adapter:execute(action)
	local id, args = action.id, action.args or {}
	local env = self.env
	local function waypoint(name) if env.history then pcall(function() env.history:SetWaypoint(name) end) end end
	-- A registered tool shows its own elements.
	local extensions = env.extensions
	if id == "editor.focus_element" and extensions and extensions.handles and extensions.handles(args.element) then
		local problem = extensions.run(args.element)
		return if problem then fail(problem) else ok()
	end
	if id == "editor.open_panel" or id == "editor.focus_element" then
		return ok() -- plugins cannot open Studio panels; the panel shows the highlight as text
	end
	if id == "host.run" then -- env.extensions = { check = fn(name) -> boolean, run = fn(name) -> error?, handles = fn(element) -> boolean }
		if not (env.extensions and env.extensions.run) then return fail("unknown host action") end
		local problem = env.extensions.run(args.name)
		return if problem then fail(problem) else ok()
	end
	if id == "editor.import_asset" then return fail("import_asset is not supported by the Studio host yet") end
	if id == "editor.create_folder" then
		local parent = env.root
		for part in string.gmatch(string.gsub(args.path or "", "\\", "/"), "[^/]+") do
			if part == ".." or string.find(part, ":", 1, true) then return fail("invalid folder path") end
			local nextParent = parent:FindFirstChild(part)
			if not nextParent then
				nextParent = self:factory()("Folder")
				nextParent.Name = part
				nextParent.Parent = parent
			end
			parent = nextParent
		end
		waypoint("Tutorlume: create folder")
		return ok()
	end
	if id == "editor.create_object" then
		local className = args.objectType
		if className == nil or GENERIC_TYPES[className] then className = "Part" end
		local created, inst = pcall(self:factory(), className)
		if not created then return fail("unknown class '" .. tostring(className) .. "'") end
		inst.Name = args.name
		inst.Parent = env.root
		waypoint("Tutorlume: create object")
		return ok()
	end

	local ref = args.object
	if type(ref) ~= "table" then return fail("missing object argument") end
	local found = self:matches(ref)
	if #found > 1 then return fail("the object reference is ambiguous: " .. ref.name) end
	if #found == 0 then return fail("object not found: " .. ref.name) end
	local inst = found[1]
	if id == "editor.select_object" then
		env.selection.Set({ inst })
		return ok()
	end
	if id == "editor.add_component" then
		if self:findComponent(inst, args.component) then return ok() end
		local created, child = pcall(self:factory(), args.component)
		if not created then return fail("unknown component '" .. tostring(args.component) .. "'") end
		child.Parent = inst
		waypoint("Tutorlume: add component")
		return ok()
	end
	if id == "editor.set_property" then
		local target = inst
		if args.component and args.component ~= "" then target = self:findComponent(inst, args.component) end
		if not target then return fail("component '" .. tostring(args.component) .. "' not found") end
		local read, current = pcall(function() return target[args.property] end)
		if not read then return fail("property '" .. tostring(args.property) .. "' not found") end
		local wrote, err = pcall(function() target[args.property] = convert(current, args.value) end)
		if not wrote then return fail("could not set '" .. args.property .. "': " .. tostring(err)) end
		waypoint("Tutorlume: set property")
		return ok()
	end
	return fail(id .. " is not supported by the Studio host")
end

-- The core calls adapter functions without `self`; this returns that closure-style table.
function Adapter:asCore()
	return {
		capabilities = function() return self:capabilities() end,
		resolveObject = function(ref) return self:resolveObject(ref) end,
		selection = function() return self:selection() end,
		hasComponent = function(handle, component) return self:hasComponent(handle, component) end,
		getProperty = function(handle, component, property) return self:getProperty(handle, component, property) end,
		execute = function(action) return self:execute(action) end,
		hostCheck = function(name)
			local extensions = self.env.extensions
			return extensions ~= nil and extensions.check ~= nil and extensions.check(name) == true
		end,
	}
end

return Adapter
