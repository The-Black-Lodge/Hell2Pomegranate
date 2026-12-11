// Tests for the options that mods give rom.toml. They must do the same as before, because they change the files that
// mods save.
#include "test.hpp"

#include "lua/bindings/gui_element.hpp"
#include "lua/bindings/toml/utilities/utilities.hpp"

#include <lua/sol_include.hpp>

using namespace h2test;
using toml::format_flags;

struct option
{
	format_flags flag;
	const char* name; // in Lua
	bool is_default;
};

// Every option that mods can use.
static const option k_options[] = {
    {format_flags::quote_dates_and_times, "quoteDatesAndTimes", false},
    {format_flags::quote_infinities_and_nans, "quoteInfinitiesAndNans", false},
    {format_flags::allow_literal_strings, "allowLiteralStrings", false},
    {format_flags::allow_multi_line_strings, "allowMultiLineStrings", false},
    {format_flags::allow_real_tabs_in_strings, "allowRealTabsInStrings", false},
    {format_flags::allow_unicode_strings, "allowUnicodeStrings", true},
    {format_flags::allow_binary_integers, "allowBinaryIntegers", true},
};

TEST("rom.toml options")
{
	sol::state lua;
	const auto with = [&](std::vector<std::pair<std::string, bool>> values)
	{
		sol::table table = lua.create_table();
		for (const auto& [name, value] : values)
		{
			table[name] = value;
		}
		return tableToFormatFlags(table);
	};

	// No table: the defaults, including some that can't be used by name.
	const auto defaults = format_flags::allow_unicode_strings | format_flags::allow_binary_integers
	                      | format_flags::allow_hexadecimal_integers | format_flags::allow_octal_integers | format_flags::indentation;
	CHECK(tableToFormatFlags(sol::nullopt) == defaults);
	// An empty table turns everything off.
	CHECK(with({}) == format_flags{});

	// Any other table: these options, and the default for indentation.
	const auto base = format_flags::allow_unicode_strings | format_flags::allow_binary_integers | format_flags::indentation;
	CHECK(with({{"unknownName", true}}) == base);
	for (const auto& option : k_options)
	{
		CHECK_FOR(with({{option.name, true}}) == (base | option.flag), option.name);
		CHECK_FOR(with({{option.name, false}}) == (option.is_default ? base & ~option.flag : base), option.name);
	}
	std::vector<std::pair<std::string, bool>> all;
	for (const auto& option : k_options)
	{
		all.emplace_back(option.name, true);
	}
	auto expected = base;
	for (const auto& option : k_options)
	{
		expected |= option.flag;
	}
	CHECK(with(all) == expected);

	// These names have no effect.
	for (const char* name : {"none", "None", "indentation", "indentSubTables", "indentArrayElements", "allowOctalIntegers",
	         "allowHexadecimalIntegers", "relaxedFloatPrecision", "terseKeyValuePairs", "quote_dates_and_times",
	         "quotedatesandtimes", "QuoteDatesAndTimes", "allow_unicode_strings", " allowUnicodeStrings"})
	{
		CHECK_FOR(with({{name, true}}) == base, name);
		CHECK_FOR(with({{name, false}}) == base, name);
	}
	// Indentation uses an empty name.
	CHECK(with({{"", false}}) == (base & ~format_flags::indentation));
	CHECK(with({{"", true}}) == base);
}

// Calls getTableFromStringInState from Lua, so that a Lua error in it is caught by pcall.
static int table_from_string(lua_State* L)
{
	auto result = getTableFromStringInState(sol::state_view(L), 1);
	if (auto table = std::get_if<toml::table*>(&result))
	{
		lua_pushinteger(L, static_cast<lua_Integer>((*table)->size()));
		delete *table;
		return 1;
	}
	return std::get<int>(result);
}

// Each path of getTableFromStringInState returns a value or raises a Lua error (#84).
TEST("rom.toml text to table")
{
	sol::state lua;
	lua.open_libraries(sol::lib::base);
	lua.set_function("table_from_string", &table_from_string);

	sol::table good = lua.safe_script("return {pcall(table_from_string, 'a = 1\\nb = 2')}");
	CHECK(good[1].get<bool>());
	CHECK(good[2].get<int>() == 2);

	// Text that is not TOML: the error value is a table that tells where the error is.
	sol::table bad_text = lua.safe_script("return {pcall(table_from_string, 'a = ')}");
	CHECK(!bad_text[1].get<bool>());
	CHECK(bad_text[2].get_type() == sol::type::table);

	// Not a string: a Lua error with a message.
	sol::table not_text = lua.safe_script("return {pcall(table_from_string, {})}");
	CHECK(!not_text[1].get<bool>());
	CHECK(not_text[2].get_type() == sol::type::string);
}

// Mods give std::unique_ptr<gui_element> objects, which delete subclasses through the base class (#84).
static_assert(std::has_virtual_destructor_v<lua::gui::gui_element>);
