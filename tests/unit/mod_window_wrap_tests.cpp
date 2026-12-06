// Word wrap in mod windows. The tests use an ImGui context with no display: they lay out text and measure it.
#include "test.hpp"

#include "hell2pomegranate/mod_window_wrap.hpp"

#include <string>

using namespace h2test;

namespace
{
	const std::string k_long_text = "This is a long line of text from a mod. Before word wrap, it ran off the right edge "
	                                "of the window, and the player could not read the end of it.";

	struct imgui_context
	{
		ImGuiContext* context;

		imgui_context()
		{
			context    = ImGui::CreateContext();
			ImGuiIO& io = ImGui::GetIO();
			io.IniFilename  = nullptr;
			io.LogFilename  = nullptr;
			io.DisplaySize  = {1920, 1080};
			io.DeltaTime    = 1.0f / 60.0f;
			unsigned char* pixels;
			int width, height;
			io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
		}

		~imgui_context()
		{
			ImGui::DestroyContext(context);
		}
	};

	struct text_result
	{
		ImVec2 size;
		float window_width = 0;
		float line_height  = 0;
	};

	// Draws a few frames, so that ImGui finishes its first layout, and measures the text in the last frame.
	text_result draw_text_in_window(ImGuiWindowFlags flags, bool use_child, bool set_size = true)
	{
		imgui_context imgui;
		text_result result;
		for (int frame = 0; frame < 4; frame++)
		{
			ImGui::NewFrame();
			if (set_size)
			{
				ImGui::SetNextWindowSize({300, 200});
			}
			if (ImGui::Begin("Mod window", nullptr, use_child ? 0 : flags))
			{
				if (!use_child)
				{
					h2gui::wrap_mod_window_text();
				}
				else if (ImGui::BeginChild("Mod child", {200, 100}, false, flags))
				{
					h2gui::wrap_mod_window_text();
				}

				ImGui::TextUnformatted(k_long_text.c_str());
				result.size         = ImGui::GetItemRectSize();
				result.window_width = ImGui::GetWindowWidth();
				result.line_height  = ImGui::GetTextLineHeight();

				if (use_child)
				{
					ImGui::EndChild();
				}
			}
			ImGui::End();
			ImGui::Render();
		}
		return result;
	}

	// The same text with Text instead of TextUnformatted, which is what most mods call.
	ImVec2 draw_formatted_text_in_window()
	{
		imgui_context imgui;
		ImVec2 size;
		for (int frame = 0; frame < 4; frame++)
		{
			ImGui::NewFrame();
			ImGui::SetNextWindowSize({300, 200});
			if (ImGui::Begin("Mod window"))
			{
				h2gui::wrap_mod_window_text();
				ImGui::Text("%s", k_long_text.c_str());
				size = ImGui::GetItemRectSize();
			}
			ImGui::End();
			ImGui::Render();
		}
		return size;
	}
} // namespace

TEST("mod window wrap: text wraps at the right edge of a mod window")
{
	const auto r = draw_text_in_window(0, false);
	CHECK(r.size.x <= r.window_width);
	CHECK(r.size.y > r.line_height * 2);

	const auto formatted = draw_formatted_text_in_window();
	CHECK(formatted.x <= 300);
	CHECK(formatted.y > r.line_height * 2);
}

TEST("mod window wrap: text wraps in a child window")
{
	const auto r = draw_text_in_window(0, true);
	CHECK(r.size.x <= 200);
	CHECK(r.size.y > r.line_height * 2);
}

TEST("mod window wrap: no wrap when the mod asks for a horizontal scroll bar")
{
	const auto r = draw_text_in_window(ImGuiWindowFlags_HorizontalScrollbar, false);
	CHECK(r.size.x > r.window_width);
	CHECK(r.size.y < r.line_height * 1.5f);
}

TEST("mod window wrap: a window that sets its width from its contents wraps at a fixed width")
{
	const auto r = draw_text_in_window(ImGuiWindowFlags_AlwaysAutoResize, false, false);
	const float limit = ImGuiStyle().WindowPadding.x + 13.0f * h2gui::k_auto_width_wrap_em; // default font: 13
	CHECK(r.size.x <= limit);
	CHECK(r.size.x > 300); // wider than one word per line
	CHECK(r.size.y > r.line_height * 1.5f);
}

TEST("mod window wrap: a new window with no saved size does not shrink to one word per line")
{
	const auto r = draw_text_in_window(0, false, false);
	CHECK(r.window_width > 300);
	CHECK(r.size.x <= r.window_width);
}
