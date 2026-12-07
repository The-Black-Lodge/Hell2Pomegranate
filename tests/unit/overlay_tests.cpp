#include "test.hpp"

#include "imgui.h"
#include "overlay_font.h"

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
