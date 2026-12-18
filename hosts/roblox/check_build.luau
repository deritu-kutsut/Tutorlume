--!nocheck
-- Compiles every script of dist/RuvyxoTutorial.rbxmx (syntax check; Studio-only globals are not resolved).
local fs = require("@lune/fs")
local roblox = require("@lune/roblox")
local luau = require("@lune/luau")
local process = require("@lune/process")

local model = roblox.deserializeModel(fs.readFile("dist/RuvyxoTutorial.rbxmx"))
local root = model[1]
local bad, count = 0, 0
local function visit(inst)
	if inst:IsA("LuaSourceContainer") then
		count += 1
		local ok, err = pcall(luau.compile, inst.Source)
		if not ok then bad += 1 print("FAIL " .. inst:GetFullName() .. ": " .. tostring(err)) end
	end
	for _, child in inst:GetChildren() do visit(child) end
end
visit(root)
local tutorials = root:FindFirstChild("Tutorials")
local n = tutorials and #tutorials:GetChildren() or 0
if n == 0 then bad += 1 print("FAIL no tutorials in the plugin") end
local strings = root:FindFirstChild("Strings")
if not strings or #strings:GetChildren() == 0 then bad += 1 print("FAIL no string tables in the plugin") end
print(string.format("%d scripts compiled, %d tutorial(s), %d problem(s)", count, n, bad))
process.exit(if bad == 0 then 0 else 1)
