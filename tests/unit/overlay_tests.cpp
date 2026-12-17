#include "test.hpp"

#include "imgui.h"
#include "overlay_font.h"
#include "hell2pomegranate/imgui_input_reset.hpp"

#include <string>

using namespace h2test;
namespace fs = std::filesystem;

TEST("IM_ASSERT evaluates and does not stop the process")
{
	int called = 0;
	IM_ASSERT(++called);
	CHECK(called == 1);
	IM_ASSERT(0);
	CHECK(called == 1);
}

TEST("the overlay font must be a regular file")
{
	const auto folder = new_folder("overlay-font");
	const auto font = folder / "font.ttf";
	const auto link = folder / "link.ttf";
	write(font, "font");
	CHECK(h2_overlay_font_is_file(font.c_str()));
	fs::create_symlink(font.filename(), link);
	CHECK(!h2_overlay_font_is_file(link.c_str()));
	CHECK(!h2_overlay_font_is_file(nullptr));
	CHECK(read(font) == "font");
}

// Clicks a text field after a stop in the frames, types, and returns the text. The key is down when the frames stop.
static std::string type_after_stop(ImGuiKey held, bool release)
{
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.DisplaySize = {800, 600};
	io.DeltaTime = 1.0f / 60.0f;
	unsigned char* pixels;
	int width, height;
	io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

	char text[32] = "";
	ImVec2 field;
	const auto frames = [&](int count) {
		for (int i = 0; i < count; i++)
		{
			ImGui::NewFrame();
			ImGui::Begin("window");
			ImGui::InputText("##text", text, sizeof text);
			field = ImGui::GetItemRectMin();
			ImGui::Button("button");
			ImGui::End();
			ImGui::Render();
		}
	};
	frames(2);
	io.AddMousePosEvent(field.x + 5, field.y + 5);
	frames(2);
	io.AddKeyEvent(held, true);
	frames(30);
	if (release)
	{
		CHECK(h2gui::release_imgui_input(io) == 1);
		CHECK(io.MousePos.x == field.x + 5);
	}
	io.AddMouseButtonEvent(0, true);
	frames(2);
	io.AddMouseButtonEvent(0, false);
	frames(20);
	io.AddInputCharacter('a');
	frames(2);
	ImGui::DestroyContext();
	return text;
}

TEST("a key that was down when the frames stopped does not block a text field")
{
	CHECK(type_after_stop(ImGuiKey_Enter, false) == ""); // the problem
	CHECK(type_after_stop(ImGuiKey_Enter, true) == "a");
	CHECK(type_after_stop(ImGuiKey_Escape, true) == "a");
	CHECK(type_after_stop(ImGuiKey_Tab, true) == "a");
}
