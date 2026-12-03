// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/tolk/tolk.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE), with the text box and button hooks from src/main.cpp (lines 1277-1302, 1424-1452,
// 2936-2975 and 3028-3038). Tolk itself is a Platform seam (src/seams/tolk). Divergences are marked "Hell2Pomegranate:".
#include "tolk.hpp"

#include "tolk/Tolk.h"

#include <algorithm>
#include <cmath>
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>
#include <lua/lua_manager.hpp>
#include <lua_extensions/lua_manager_extension.hpp>
#include <lua_extensions/lua_module_ext.hpp>
#include <sstream>
#include <vector>

// Hell2Pomegranate: UTF-8 <-> wchar_t (UTF-32 on macOS) by hand; upstream uses Windows' MultiByteToWideChar (UTF-16).
static std::wstring utf8_to_wstring(const std::string& utf8_str)
{
	std::wstring out;
	out.reserve(utf8_str.size());
	const auto* s  = (const unsigned char*)utf8_str.data();
	const size_t n = utf8_str.size();
	size_t i       = 0;
	while (i < n)
	{
		uint32_t c      = s[i];
		const int extra = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
		if (extra < 0 || i + extra >= n + (extra == 0))
		{
			out.push_back((wchar_t)0xfffd); // invalid lead byte or truncated sequence
			i++;
			continue;
		}
		if (extra > 0)
		{
			c &= 0x3f >> extra;
			for (int k = 1; k <= extra; k++)
			{
				c = (c << 6) | (s[i + k] & 0x3f);
			}
		}
		out.push_back((wchar_t)c);
		i += extra + 1;
	}
	return out;
}

static std::string wstring_to_utf8(const std::wstring& wstr)
{
	std::string out;
	for (wchar_t wc : wstr)
	{
		const uint32_t c = (uint32_t)wc;
		if (c < 0x80)
		{
			out.push_back((char)c);
		}
		else if (c < 0x800)
		{
			out.push_back((char)(0xc0 | (c >> 6)));
			out.push_back((char)(0x80 | (c & 0x3f)));
		}
		else if (c < 0x10000)
		{
			out.push_back((char)(0xe0 | (c >> 12)));
			out.push_back((char)(0x80 | ((c >> 6) & 0x3f)));
			out.push_back((char)(0x80 | (c & 0x3f)));
		}
		else
		{
			out.push_back((char)(0xf0 | (c >> 18)));
			out.push_back((char)(0x80 | ((c >> 12) & 0x3f)));
			out.push_back((char)(0x80 | ((c >> 6) & 0x3f)));
			out.push_back((char)(0x80 | (c & 0x3f)));
		}
	}
	return out;
}

// Hell2Pomegranate: upstream main.cpp:1277-1302. The Mac constructor takes the Vector2 in s0/s1 (an HFA), so it's declared as
// two floats. Apple's arm64 C++ ABI returns `this` from constructors and non-deleting destructors, and the game uses
// it (MenuScreen::CreateTitleText stores the constructor's x0 as mTitleText), so these hooks pass it through.
static GUIComponentTextBox* sgg__GUIComponentTextBox__GUIComponentTextBox(GUIComponentTextBox* this_, float x, float y)
{
	auto* result = big::g_hooking->get_original<sgg__GUIComponentTextBox__GUIComponentTextBox>()(this_, x, y);

	std::scoped_lock l(g_GUIComponentTextBoxes_mutex);
	g_GUIComponentTextBoxes.insert(this_);
	return result;
}

// Hell2Pomegranate: Mac Update(float) (upstream declares no argument; it is passed through either way).
static void sgg__GUIComponentTextBox__Update(GUIComponentTextBox* this_, float dt)
{
	big::g_hooking->get_original<sgg__GUIComponentTextBox__Update>()(this_, dt);

	std::scoped_lock l(g_GUIComponentTextBoxes_mutex);
	g_GUIComponentTextBoxes.insert(this_);
}

// Hell2Pomegranate: D2 returns `this` (D0 passes it straight on to operator delete).
static GUIComponentTextBox* sgg__GUIComponentTextBox__GUIComponentTextBox_dctor(GUIComponentTextBox* this_)
{
	{
		std::scoped_lock l(g_GUIComponentTextBoxes_mutex);
		g_GUIComponentTextBoxes.erase(this_);
	}

	return big::g_hooking->get_original<sgg__GUIComponentTextBox__GUIComponentTextBox_dctor>()(this_);
}

// upstream main.cpp:1424-1452
static void hook_GUIComponentButton_OnSelected(GUIComponentButton* this_, GUIComponentTextBox* prevSelection)
{
	std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

	big::g_hooking->get_original<hook_GUIComponentButton_OnSelected>()(this_, prevSelection);

	g_currently_selected_gui_comp = this_;

	auto gui_button = g_currently_selected_gui_comp;
	auto gui_text   = gui_button->mTextBox;
	// Hell2Pomegranate: a button without a text box (upstream dereferences it unconditionally).
	if (!gui_text || !big::g_lua_manager)
	{
		return;
	}

	std::vector<std::string> lines;
	for (auto i = gui_text->mLines.mpBegin; i < gui_text->mLines.mpEnd; i++)
	{
		if (i->mText.size())
		{
			lines.push_back(i->mText.c_str());
		}
	}

	for (const auto& mod_ : big::g_lua_manager->m_modules)
	{
		auto mod = (big::lua_module_ext*)mod_.get();
		for (const auto& f : mod->m_data_ext.m_on_button_hover)
		{
			f(lines);
		}
	}
}

namespace lua::tolk
{
	// Hell2Pomegranate: screen_read only reads the text box set when the destructor hook keeps it free of deleted boxes.
	static bool g_text_box_tracking = false;

	// Hell2Pomegranate: upstream installs these in main.cpp (2936-2975, 3028-3038).
	void init()
	{
		auto& map = big::hades2_symbol_to_address;

		if (auto ctor = map["sgg::GUIComponentTextBox::GUIComponentTextBox"])
		{
			big::hooking::detour_hook_helper::add_queue<sgg__GUIComponentTextBox__GUIComponentTextBox>("sgg__GUIComponentTextBox__GUIComponentTextBox", ctor);
		}
		if (auto update = map["sgg::GUIComponentTextBox::Update"])
		{
			big::hooking::detour_hook_helper::add_queue<sgg__GUIComponentTextBox__Update>("sgg__GUIComponentTextBox__Update", update);
		}

		// Hell2Pomegranate: the Mac binary has three destructors under this name (D1, D0, D2), told apart only by order in the
		// symbol map. D1 is a single `b D2`, and D0 calls D2, so D2 is found by following D1's branch.
		void* d2 = nullptr;
		for (const char* name : {"sgg::GUIComponentTextBox::~GUIComponentTextBox",
		                         "sgg::GUIComponentTextBox::~GUIComponentTextBox_2",
		                         "sgg::GUIComponentTextBox::~GUIComponentTextBox_3"})
		{
			auto address = map[name];
			if (!address)
			{
				continue;
			}
			const uint32_t insn = *address.as<const uint32_t*>();
			if ((insn & 0xfc000000) == 0x14000000) // b imm26
			{
				const int64_t imm = ((int64_t)(int32_t)(insn << 6)) >> 6;
				d2                = address.as<uint8_t*>() + imm * 4;
				break;
			}
		}
		if (d2)
		{
			g_text_box_tracking = true;
			big::hooking::detour_hook_helper::add_queue<sgg__GUIComponentTextBox__GUIComponentTextBox_dctor>("sgg__GUIComponentTextBox__GUIComponentTextBox_dctor", d2);
		}
		else
		{
			LOG(ERROR) << "rom.tolk: GUIComponentTextBox destructor not found; screen_read is disabled";
		}

		if (auto on_selected = map["sgg::GUIComponentButton::OnSelected"])
		{
			big::hooking::detour_hook_helper::add_queue<hook_GUIComponentButton_OnSelected>("GUIComponentButton_OnSelected", on_selected);
		}
	}

	// Lua API: Function
	// Table: tolk
	// Name: silence
	// Silences the screen reader.
	static void silence()
	{
		if (Tolk_IsLoaded())
		{
			Tolk_Silence();
		}
	}

	// Lua API: Function
	// Table: tolk
	// Name: output
	// Param: str: string: The text to output.
	// Outputs text through the current screen reader driver.
	static void output(const std::string& str)
	{
		if (Tolk_IsLoaded())
		{
			Tolk_Output(utf8_to_wstring(str).c_str());
		}
	}

	// Hell2Pomegranate: Mac GUIComponent::GetLocation returns the Vector2 in s0/s1 (upstream: through an out pointer).
	struct location
	{
		float mX;
		float mY;
	};

	// Lua API: Function
	// Table: tolk
	// Name: screen_read
	// Feeds to tolk the text from all currently visible game gui components.
	static void screen_read()
	{
		std::vector<std::pair<GUIComponentTextBox*, location>> sorted_components;

		static auto gui_comp_get_location = big::hades2_symbol_to_address["sgg::GUIComponent::GetLocation"].as_func<location(GUIComponentTextBox*)>();
		if (!gui_comp_get_location || !g_text_box_tracking)
		{
			return;
		}

		// Hell2Pomegranate: held for the whole read; text boxes are created and destroyed on other threads too.
		std::scoped_lock l(g_GUIComponentTextBoxes_mutex);
		for (auto* gui_comp : g_GUIComponentTextBoxes)
		{
			sorted_components.push_back({gui_comp, gui_comp_get_location(gui_comp)});
		}

		std::sort(sorted_components.begin(),
		          sorted_components.end(),
		          [](std::pair<GUIComponentTextBox*, location>& a, std::pair<GUIComponentTextBox*, location>& b)
		          {
			          if (std::abs(a.second.mY - b.second.mY) < 5)
			          {
				          return a.second.mX < b.second.mX;
			          }
			          else
			          {
				          return a.second.mY < b.second.mY;
			          }
		          });

		std::unordered_set<std::string> already_printed;
		std::stringstream text_buffer;
		for (auto& [gui_comp, gui_comp_loc] : sorted_components)
		{
			if (gui_comp->vtbl->ShouldDraw(gui_comp))
			{
				for (auto i = gui_comp->mLines.mpBegin; i < gui_comp->mLines.mpEnd; i++)
				{
					if (i->mText.size() && !already_printed.contains(i->mText.c_str()))
					{
						already_printed.insert(i->mText.c_str());
						text_buffer << i->mText.c_str() << "\n";
					}
				}
			}
		}
		if (text_buffer.str().size())
		{
			LOG(INFO) << text_buffer.str();

			const auto text_buffer_wide = utf8_to_wstring(text_buffer.str());
			if (!Tolk_Output(text_buffer_wide.c_str()))
			{
				LOG(ERROR) << "Failed to output to tolk";
			}
		}
	}

	namespace sgg
	{
		// Hell2Pomegranate: same offsets on Mac: TextComponent::Reset reads mTextBoxes at 0x28, ScriptAction::ModifyTextBox
		// reads the Thing's text component at 0xF8 (0x100282300).
		struct TextComponent
		{
			char m_pad[0x28];

			eastl_vector<GUIComponentTextBox*> mTextBoxes;
		};

		static_assert(offsetof(TextComponent, mTextBoxes) == 0x28);

		struct Thing
		{
			char m_pad[0xF8];
			TextComponent* pText;
		};

		static_assert(offsetof(Thing, pText) == 0xF8);

	} // namespace sgg

	// Lua API: Function
	// Table: tolk
	// Name: get_lines_from_thing
	// Param: thing_id: integer: Id of the sgg::Thing.
	// Returns: table<int, string>: Returns the lines inside a lua table
	static std::vector<std::string> get_lines_from_thing(int thing_id)
	{
		std::vector<std::string> res;

		static auto world_ptr = big::hades2_symbol_to_address["sgg::world"].as<void**>();
		static auto get_active_thing = big::hades2_symbol_to_address["sgg::World::GetActiveThing"].as_func<sgg::Thing*(void* this_, int id)>();
		if (!world_ptr || !*world_ptr || !get_active_thing)
		{
			return res;
		}

		sgg::Thing* active_thing = get_active_thing(*world_ptr, thing_id);

		if (!active_thing || !active_thing->pText)
		{
			return res;
		}

		for (auto i = active_thing->pText->mTextBoxes.mpBegin; i != active_thing->pText->mTextBoxes.mpEnd; i++)
		{
			for (auto j = (*i)->mLines.mpBegin; j < (*i)->mLines.mpEnd; j++)
			{
				res.push_back(j->mText.c_str());
			}
		}

		return res;
	}

	// Lua API: Function
	// Table: tolk
	// Name: on_button_hover
	// Param: function: function: Function called when a button is hovered. The function must match signature: (table of string) -> returns nothing
	// **Example Usage:**
	//
	// ```lua
	// tolk.on_button_hover(function(lines)
	//     tolk.silence()
	//     for i = 1, #lines do
	//         tolk.output(lines[i])
	//     end
	// end)
	// ```
	static void on_button_hover(sol::protected_function f, sol::this_environment env)
	{
		auto mod = (big::lua_module_ext*)big::lua_module::this_from(env);
		if (mod)
		{
			mod->m_data_ext.m_on_button_hover.push_back(f);
		}
	}

	void bind(sol::table& state)
	{
		if (!Tolk_IsLoaded())
		{
			Tolk_TrySAPI(true);

			Tolk_Load();

			const wchar_t* name = Tolk_DetectScreenReader();
			if (name)
			{
				LOG(INFO) << "The active screen reader driver is: " << wstring_to_utf8(name);
			}
			else
			{
				LOG(INFO) << "None of the supported screen readers is running";
			}
		}

		auto ns = state.create_named("tolk");
		ns.set_function("screen_read", screen_read);
		ns.set_function("silence", silence);
		ns.set_function("output", output);
		ns.set_function("on_button_hover", on_button_hover);

		ns.set_function("get_lines_from_thing", get_lines_from_thing);
	}
} // namespace lua::tolk
