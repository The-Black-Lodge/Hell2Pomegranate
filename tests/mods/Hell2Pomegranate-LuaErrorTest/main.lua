-- Hell2Pomegranate test mod (#19): rom.toml raises Lua errors from C++ error paths. Each call below must fail with a normal
-- Lua error, the game must keep running, and no "C++ exception still registered" warning may appear in the log.
local function describe(err)
	if type(err) == "table" then return "table reason=" .. tostring(err.reason) end
	return type(err) .. " " .. tostring(err)
end

local results = {}
local function check(name, f, ...)
	local ok, err = pcall(f, ...)
	results[#results + 1] = string.format("%s: ok=%s %s", name, tostring(ok), describe(err))
end

check("decode(bad)", rom.toml.decode, "x = ")
check("decodeFromFile(missing)", rom.toml.decodeFromFile, "/nonexistent/hell2pomegranate-test.toml")
check("encode(function value)", rom.toml.encode, { a = function() end })
for i = 1, 1000 do pcall(rom.toml.decode, "x = ") end
results[#results + 1] = "1000 more failing decodes done"

for _, line in ipairs(results) do rom.log.info("LuaErrorTest " .. line) end
