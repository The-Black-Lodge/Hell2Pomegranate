// Lua bootstrap (#16). Runs on entry to sgg::ScriptManager::Load. When the game loads "Main.lua", the game's
// lua_State exists (sgg::ScriptManager::LuaInterface) with its engine globals registered, but no game script
// has run yet. Hell2Modding builds its Lua manager and loads mods at exactly this point
// (Hell2Modding src/hades2/hades_lua.hpp:172-181).
//
// For now this is the first probe: it proves sol2 can drive the game's own Lua (one copy in the process, #5)
// and that the shims for the dead-stripped API (src/lua) work.
#define SOL_ALL_SAFETIES_ON 1
#define SOL_NO_CHECK_NUMBER_PRECISION 1
#include <sol/sol.hpp>

#include <cstring>
#include <string>

extern "C" {
#include "lualib.h"
void logf_(const char *fmt, ...);
int luaopen_io(lua_State *L);
int luaopen_os(lua_State *L);
int luaopen_package(lua_State *L);
}

namespace {
struct probe_type {
	int value = 41;
	int bump() { return ++value; }
};

void run_probe(lua_State *L) {
	sol::state_view lua(L);
	// The game opens no io/os/package and the binary doesn't even contain them (research: lua-abi.md section 2).
	luaL_requiref(L, "io", luaopen_io, 1);
	luaL_requiref(L, "os", luaopen_os, 1);
	luaL_requiref(L, "package", luaopen_package, 1);
	lua_pop(L, 3);

	lua.set_function("h2macos_log", [](const std::string &s) { logf_("lua: %s", s.c_str()); });
	// A usertype goes through luaL_newmetatable / luaL_setmetatable / luaL_testudata (shimmed).
	lua.new_usertype<probe_type>("h2macos_probe", "bump", &probe_type::bump);
	// lua_rawsetp / lua_rawgetp (shimmed, they touch luaH_set/luaH_get in the game).
	static int key;
	lua_pushstring(L, "rawp-ok");
	lua_rawsetp(L, LUA_REGISTRYINDEX, &key);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &key);
	logf_("lua probe: rawsetp/rawgetp -> %s", lua_tostring(L, -1));
	lua_pop(L, 1);

	auto r = lua.safe_script(R"(
		local p = h2macos_probe.new()
		local tmp = os.tmpname()
		local f = assert(io.open(tmp, "w")); f:write("io works"); f:close()
		local g = assert(io.open(tmp, "r")); local text = g:read("*a"); g:close(); os.remove(tmp)
		h2macos_log(string.format("%s, usertype bump=%d, io=%q, package.path set=%s, debug=%s",
			_VERSION, p:bump(), text, tostring(package.path ~= nil), tostring(debug ~= nil)))
		return 7 * 6
	)", sol::script_pass_on_error);
	if (r.valid()) logf_("lua probe: OK, returned %d", r.get<int>());
	else logf_("lua probe: FAILED: %s", r.get<sol::error>().what());
}
} // namespace

extern "C" void h2_lua_on_script_load(const char *file, void *lua_state) {
	if (!file || !lua_state || std::strcmp(file, "Main.lua") != 0) return;
	logf_("lua: ScriptManager::Load(\"Main.lua\"), lua_State %p", lua_state);
	run_probe(static_cast<lua_State *>(lua_state));
}
