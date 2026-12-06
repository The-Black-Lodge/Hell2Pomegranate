// Hotkey display names. Widget drawing needs a live ImGui context and is covered in-game.
#include "test.hpp"

#include "gui/widgets/imgui_hotkey.hpp"
#include "input/win32_keys.hpp"

using namespace h2test;

TEST("hotkey key names match the virtual-key table")
{
	CHECK(std::string(ImGui::key_names[0]) == "Unknown");
	CHECK(std::string(ImGui::key_names[VK_BACK]) == "VK_BACK");
	CHECK(std::string(ImGui::key_names[VK_ESCAPE]) == "VK_ESCAPE");
	CHECK(std::string(ImGui::key_names['A']) == "A");
	CHECK(std::string(ImGui::key_names[VK_F10]) == "VK_F10");
	CHECK(std::string(ImGui::key_names[VK_RMENU]) == "VK_RMENU");
	CHECK(sizeof(ImGui::key_names) / sizeof(ImGui::key_names[0]) == static_cast<size_t>(VK_RMENU) + 1);
}

TEST("Hotkey key argument converts like Hell2Modding's unchecked sol2")
{
	sol::state lua;
	lua.open_libraries(sol::lib::base);
	lua.set_function("key", [](sol::object value) { return static_cast<int>(ImGui::hotkey_key_from_lua(value)); });

	CHECK(lua.script("return key(89)").get<int>() == 89);
	CHECK(lua.script("return key(89.6)").get<int>() == 90);
	CHECK(lua.script("return key('89')").get<int>() == 89);
	// Jowday-DamageMeter passes nil every frame. It must read as no key, not raise an error.
	CHECK(lua.script("return key(nil)").get<int>() == 0);
	CHECK(lua.script("return key()").get<int>() == 0);
	CHECK(lua.script("return key('Y')").get<int>() == 0);
	CHECK(lua.script("return key({})").get<int>() == 0);
	CHECK(lua.script("return key(true)").get<int>() == 0);
	CHECK(lua.script("return key(256 + 65)").get<int>() == 65);
}
