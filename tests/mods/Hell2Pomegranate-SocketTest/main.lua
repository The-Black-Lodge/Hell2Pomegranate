-- Hell2Pomegranate test mod (#25): LuaSocket. On load it requires 'socket' (and the bundled 'socket.http', 'socket.url',
-- 'ltn12', 'mime'), connects to 127.0.0.1:47123 and sends one line, then logs the result. Listen first with
-- `nc -l 127.0.0.1 47123`; nc prints the line. Results go to LogOutput.log.
local function check(name)
	local ok, mod = pcall(require, name)
	rom.log.info(string.format("SocketTest require('%s') -> %s", name, ok and type(mod) or tostring(mod)))
	return ok and mod or nil
end

local socket = check("socket")
for _, name in ipairs({ "socket.http", "socket.url", "ltn12", "mime" }) do
	check(name)
end

if socket then
	local client = socket.tcp()
	client:settimeout(2)
	local ok, err = client:connect("127.0.0.1", 47123)
	if ok then
		client:send("Hell2Pomegranate SocketTest: " .. tostring(socket._VERSION) .. ", time " .. tostring(socket.gettime()) .. "\n")
		client:close()
		rom.log.info("SocketTest: connected and sent a line")
	else
		rom.log.warning("SocketTest: connect failed: " .. tostring(err))
	end
end
