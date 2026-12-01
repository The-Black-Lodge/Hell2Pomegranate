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
