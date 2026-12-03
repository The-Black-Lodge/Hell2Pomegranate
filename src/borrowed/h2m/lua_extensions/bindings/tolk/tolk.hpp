// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/tolk/tolk.hpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>

// Hell2Pomegranate: the game's eastl::basic_string<char, eastl::allocator_forge>, read without EASTL headers (24 bytes: inline
// up to 23 chars with byte 0x17 = 23 - size, or, with byte 0x17's sign bit set, {char* data, size, capacity}).
struct alignas(8) sgg_eastl_string
{
	char m_storage[0x18];

	bool is_heap() const
	{
		return (int8_t)m_storage[0x17] < 0;
	}

	const char* c_str() const
	{
		return is_heap() ? *(char* const*)m_storage : m_storage;
	}

	size_t size() const
	{
		return is_heap() ? *(const size_t*)(m_storage + 8) : (size_t)(0x17 - m_storage[0x17]);
	}
};

static_assert(sizeof(sgg_eastl_string) == 0x18);

struct GUIComponentTextBox;

// Hell2Pomegranate: layout checked in the Mac binary: GUIComponentTextBox::Clear (0x1001a5ad8) walks mLines in 0x40-byte steps
// and frees each line's heap text at +0x18.
struct GUIComponentTextBox_Line
{
	bool mNewLine;
	bool mFormatBreak;
	float mColumnOffset;
	float mActualWidth;
	float mFixedLineSpacing;
	float mImageWidth;
	sgg_eastl_string mText;
	GUIComponentTextBox* mFormatter;
	GUIComponentTextBox* mGraftFormatter;
};

static_assert(offsetof(GUIComponentTextBox_Line, mText) == 0x18);
static_assert(sizeof(GUIComponentTextBox_Line) == 0x40);

template<typename T>
struct eastl_vector
{
	T* mpBegin;
	T* mpEnd;
};

// Hell2Pomegranate: Itanium vtable order in the Mac binary matches (vtable for sgg::GUIComponentTextBox, 0x10048f410:
// ShouldDraw, Clear, HasText).
struct /*VFT*/ GUIComponentTextBox_vtbl
{
	bool (*ShouldDraw)(void* this_);
	void (*Clear)(void* this_);
	bool (*HasText)(void* this_);
};

// Hell2Pomegranate: offsets checked in the Mac binary: HasText reads mStringBuilder at 0x5a8, Clear reads mLines at 0x608.
struct GUIComponentTextBox
{
	GUIComponentTextBox_vtbl* vtbl;
	char m_pad[0x5'A0];
	sgg_eastl_string mStringBuilder;
	char m_pad2[0x48];
	eastl_vector<GUIComponentTextBox_Line> mLines;
};

static_assert(offsetof(GUIComponentTextBox, mStringBuilder) == 0x5'A8);
static_assert(offsetof(GUIComponentTextBox, mLines) == 0x6'08);

inline std::mutex g_GUIComponentTextBoxes_mutex;
inline std::unordered_set<GUIComponentTextBox*> g_GUIComponentTextBoxes;

// Hell2Pomegranate: mTextBox at 0x580 as on Windows (GUIComponentButton::GetArea, 0x10034ac9c).
struct GUIComponentButton
{
	char m_pad[0x5'80];
	GUIComponentTextBox* mTextBox;
};

static_assert(offsetof(GUIComponentButton, mTextBox) == 0x5'80);

inline GUIComponentButton* g_currently_selected_gui_comp = nullptr;

namespace lua::tolk
{
	// Hell2Pomegranate: the text box and button hooks upstream installs in main.cpp; called from the boot.
	void init();
	void bind(sol::table& state);
} // namespace lua::tolk
