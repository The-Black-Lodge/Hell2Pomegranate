// Hell2Pomegranate: borrowed from Hell2Modding src/hades2/sprite_outline/sprite_outline.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). See sprite_outline.hpp. Divergences are marked "Hell2Pomegranate:".
#include "hades2/sprite_outline.hpp"

#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

#include <mutex>
#include <pthread.h>
#include <unordered_set>
#include <vector>

using namespace h2_sprite_outline;

// bink_rendering.cpp: true when DoDraw draws outlines on Bink animations.
bool h2_bink_outlines_ready();

namespace
{
	// Hell2Pomegranate: the Mac game's LuaTable (a lua_State* and a registry reference). GetByRef<LuaTable> writes one.
	struct lua_table
	{
		void* state;
		std::int32_t reference;
		std::uint32_t pad_00c;
	};

	static_assert(sizeof(lua_table) == 0x10);

	// Hell2Pomegranate: Mac signatures. ScriptArgs starts with its LuaTable, so the LuaTable functions take the args.
	// GetColor returns the color (upstream passes a pointer for it), and Float is on ScriptArgs (upstream calls
	// LuaTableExtensions::Float). GetByRef<long>(int, long&) was compiled to (lua_State*, reference, index, out).
	using get_color_t         = std::uint32_t (*)(const void* args);
	using get_float_t         = float (*)(const void* args, const char* name, float default_value);
	using get_bool_t          = bool (*)(const void* args, const char* name, bool default_value);
	using get_long_t          = bool (*)(const void* table, const char* name, long* out);
	using get_table_t         = bool (*)(const void* table, const char* name, lua_table* out);
	using get_long_at_t       = bool (*)(void* state, std::int32_t reference, int index, long* out);
	using lua_table_destroy_t = void (*)(lua_table* table);
	using get_active_thing_t  = void* (*)(void* world, int id);

	get_color_t g_get_color;
	get_float_t g_get_float;
	get_bool_t g_get_bool;
	get_long_t g_get_long;
	get_table_t g_get_table;
	get_long_at_t g_get_long_at;
	lua_table_destroy_t g_lua_table_destroy;
	get_active_thing_t g_get_active_thing;
	has_model_animation_t g_has_model_animation;
	void** g_world;
	const void* g_book_vtable;
	const void* g_slide_vtable;

	// Upstream sprite_outline.cpp:161-175.
	std::unordered_set<void*> g_highlight_top_animation_only;
	std::mutex g_highlight_top_animation_only_mutex;

	void set_highlight_top_animation_only(void* thing, bool enabled)
	{
		std::scoped_lock lock(g_highlight_top_animation_only_mutex);
		if (enabled)
		{
			g_highlight_top_animation_only.insert(thing);
		}
		else
		{
			g_highlight_top_animation_only.erase(thing);
		}
	}

	bool is_highlight_top_animation_only(void* thing)
	{
		std::scoped_lock lock(g_highlight_top_animation_only_mutex);
		return g_highlight_top_animation_only.contains(thing);
	}

	// Hell2Pomegranate: the Mac game has no ScriptArgs::Ids (upstream sprite_outline.cpp:197). This reads "Id", then
	// "Ids", as the Mac AddOutline and RemoveOutline do. Their own "Ids" loop reads only the first entry again and again.
	std::vector<int> script_ids(void* args)
	{
		std::vector<int> ids;
		long id = 0;
		if (g_get_long(args, "Id", &id))
		{
			ids.push_back(static_cast<int>(id));
			return ids;
		}
		lua_table table{};
		if (g_get_table(args, "Ids", &table))
		{
			for (int index = 1; g_get_long_at(table.state, table.reference, index, &id); index++)
			{
				ids.push_back(static_cast<int>(id));
			}
		}
		g_lua_table_destroy(&table);
		return ids;
	}

	void hook_add_outline(void* args)
	{
		std::uint32_t color = g_get_color(args);
		if (color == 0)
		{
			color = 0xff'ff'ff'ff;
		}

		const auto opacity                      = g_get_float(args, "Opacity", 0.0f);
		const auto thickness                    = g_get_float(args, "Thickness", 0.0f);
		const auto threshold                    = g_get_float(args, "Threshold", 0.0f);
		const auto duration                     = g_get_float(args, "Duration", -1.0f);
		const auto fade_in_duration             = g_get_float(args, "FadeInDuration", -1.0f);
		const auto as_overlay                   = g_get_bool(args, "AsOverlay", false);
		const auto all_animations               = g_get_bool(args, "AllAnimations", false);
		const auto highlight_top_animation_only = g_get_bool(args, "HighlightTopAnimOnly", false);

		void* world = *g_world;
		if (!world)
		{
			return;
		}
		void* outline_system = field<void*>(world, k_world_outline_system);
		for (const int id : script_ids(args))
		{
			void* thing = g_get_active_thing(world, id);
			if (thing == nullptr)
			{
				continue;
			}

			field<std::uint32_t>(thing, k_thing_outline_color) = color;
			if (is_3d(thing, g_has_model_animation))
			{
				set_highlight_top_animation_only(thing, false);
				continue;
			}
			// Hell2Pomegranate: see has_bink_movie. The game's own AddOutline also stops here.
			if (!h2_bink_outlines_ready() && has_bink_movie(field<void*>(thing, k_thing_anim), g_book_vtable, g_slide_vtable))
			{
				set_highlight_top_animation_only(thing, false);
				continue;
			}

			set_highlight_top_animation_only(thing, highlight_top_animation_only);
			if (!outline_system || field<bool>(outline_system, k_system_fulfilling))
			{
				continue;
			}
			if (count(field<info_vector>(outline_system, k_system_overlays)) >= k_max_overlays)
			{
				continue;
			}

			const outline_info request{
			    .as_overlay       = as_overlay,
			    .all_animations   = all_animations,
			    .is_infinite      = duration < 0.0f,
			    .pad_003          = 0,
			    .color            = color,
			    .opacity          = opacity,
			    .duration         = duration,
			    .thickness        = thickness,
			    .threshold        = threshold,
			    .fade_in_duration = fade_in_duration,
			    .fade_in_time     = 0.0f,
			    .thing            = thing,
			};

			auto* mutex = static_cast<pthread_mutex_t*>(outline_system);
			pthread_mutex_lock(mutex);
			const bool added = push_request(field<info_vector>(outline_system, k_system_requests), request);
			pthread_mutex_unlock(mutex);
			if (!added)
			{
				LOG(ERROR) << "Sprite outline: no memory for an outline request";
			}
		}
	}

	void hook_remove_outline(void* args)
	{
		void* world = *g_world;
		if (!world)
		{
			return;
		}
		void* outline_system = field<void*>(world, k_world_outline_system);
		for (const int id : script_ids(args))
		{
			void* thing = g_get_active_thing(world, id);
			if (thing == nullptr)
			{
				continue;
			}

			field<std::uint32_t>(thing, k_thing_outline_color) = k_no_outline_color;
			set_highlight_top_animation_only(thing, false);
			if (!outline_system)
			{
				continue;
			}

			auto* mutex = static_cast<pthread_mutex_t*>(outline_system);
			pthread_mutex_lock(mutex);
			remove_requests(field<info_vector>(outline_system, k_system_requests), thing);
			pthread_mutex_unlock(mutex);

			expire_overlays(field<info_vector>(outline_system, k_system_overlays), thing);
			expire_inline(outline_system, thing);
			field<bool>(thing, k_thing_has_outline) = false;
		}
	}

	// Upstream sprite_outline.cpp:290-294: a new thing can get the address of a disposed thing.
	void hook_world_on_disposed(void* world, void* component)
	{
		set_highlight_top_animation_only(component, false);
		big::g_hooking->get_original<hook_world_on_disposed>()(world, component);
	}

	// Upstream hooks Thing::DrawOutline (sprite_outline.cpp:296-317) and calls the innermost animation's DrawOutline.
	// Hell2Pomegranate: on the Mac, Thing::DrawOutline is part of OutlineSystem::DrawOutline, which also calculates the
	// color and the fade. So this sets pAnim to the innermost animation for the call, then puts it back. The game
	// calls DrawOutline from World::Draw on the same thread as World::Update, and DrawOutline itself changes the child
	// list of the animation for the call in the same way.
	void hook_outline_system_draw_outline(void* outline_system, void* component)
	{
		if (component && is_highlight_top_animation_only(component))
		{
			auto& anim = field<void*>(component, k_thing_anim);
			if (void* saved = anim)
			{
				anim = innermost_animation(saved);
				big::g_hooking->get_original<hook_outline_system_draw_outline>()(outline_system, component);
				anim = saved;
				return;
			}
		}
		big::g_hooking->get_original<hook_outline_system_draw_outline>()(outline_system, component);
	}

	bool layout_is_expected()
	{
		for (const auto& expected : k_expected_instructions)
		{
			const auto address = big::hades2_symbol_to_address[expected.symbol];
			if (!address)
			{
				return false;
			}
			std::uint32_t instruction = 0;
			std::memcpy(&instruction, address.offset(static_cast<int32_t>(expected.offset)).as<void*>(), sizeof instruction);
			if (instruction != expected.instruction)
			{
				LOG(WARNING) << "Sprite outline: expected \"" << expected.text << "\" at " << expected.symbol << "+0x"
				             << std::hex << expected.offset << std::dec;
				return false;
			}
		}
		return true;
	}
} // namespace

// Upstream sprite_outline.cpp:320-379.
void h2_init_sprite_outline()
{
	auto& map                       = big::hades2_symbol_to_address;
	const auto add_outline          = map["sgg::ScriptAction::AddOutline"];
	const auto remove_outline       = map["sgg::ScriptAction::RemoveOutline"];
	const auto get_color            = map["sgg::ScriptArgs::GetColor"];
	const auto get_float            = map["sgg::ScriptArgs::Float"];
	const auto get_bool             = map["sgg::ScriptArgs::Bool"];
	const auto get_long             = map.find_mangled("_ZNK8LuaTable8GetByRefIlEEbPKcRT_");
	const auto get_table            = map.find_mangled("_ZNK8LuaTable8GetByRefIS_EEbPKcRT_");
	const auto get_long_at          = map.find_mangled("_ZNK8LuaTable8GetByRefIlEEbiRT_");
	const auto lua_table_destroy    = map.find_mangled("_ZN8LuaTableD1Ev");
	const auto get_active_thing     = map["sgg::World::GetActiveThing"];
	const auto has_model_animation  = map["sgg::Thing::HasModelAnimation"];
	const auto world_on_disposed    = map["sgg::World::OnDisposed"];
	const auto draw_outline         = map["sgg::OutlineSystem::DrawOutline"];
	const auto world                = map["sgg::world"];
	const auto book_vtable          = map.find_mangled("_ZTVN3sgg13BookAnimationE");
	const auto slide_vtable         = map.find_mangled("_ZTVN3sgg14SlideAnimationE");

	if (!(add_outline && remove_outline && get_color && get_float && get_bool && get_long && get_table && get_long_at
	      && lua_table_destroy && get_active_thing && has_model_animation && world_on_disposed && draw_outline && world
	      && book_vtable && slide_vtable))
	{
		LOG(WARNING) << "Sprite outline hooks are off: a game symbol is missing";
		return;
	}
	if (!layout_is_expected())
	{
		LOG(WARNING) << "Sprite outline hooks are off: the OutlineSystem code of the game is different";
		return;
	}

	g_get_color           = get_color.as_func<std::uint32_t(const void*)>();
	g_get_float           = get_float.as_func<float(const void*, const char*, float)>();
	g_get_bool            = get_bool.as_func<bool(const void*, const char*, bool)>();
	g_get_long            = get_long.as_func<bool(const void*, const char*, long*)>();
	g_get_table           = get_table.as_func<bool(const void*, const char*, lua_table*)>();
	g_get_long_at         = get_long_at.as_func<bool(void*, std::int32_t, int, long*)>();
	g_lua_table_destroy   = lua_table_destroy.as_func<void(lua_table*)>();
	g_get_active_thing    = get_active_thing.as_func<void*(void*, int)>();
	g_has_model_animation = has_model_animation.as_func<bool(const void*)>();
	g_world               = world.as<void**>();
	g_book_vtable         = book_vtable.offset(k_vtable_address_point).as<const void*>();
	g_slide_vtable        = slide_vtable.offset(k_vtable_address_point).as<const void*>();

	// Hell2Pomegranate: upstream adds the four hooks with no order. Here AddOutline is last, and only if the other
	// hooks are installed, so that a request can always be removed again.
	using helper = big::hooking::detour_hook_helper;
	helper::add_now<hook_world_on_disposed>("sgg::World::OnDisposed", world_on_disposed);
	helper::add_now<hook_outline_system_draw_outline>("sgg::OutlineSystem::DrawOutline", draw_outline);
	helper::add_now<hook_remove_outline>("sgg::ScriptAction::RemoveOutline", remove_outline);
	if (!helper::original<hook_world_on_disposed>() || !helper::original<hook_outline_system_draw_outline>()
	    || !helper::original<hook_remove_outline>())
	{
		LOG(ERROR) << "Sprite outline: a hook failed, so AddOutline stays as the game made it";
		return;
	}
	helper::add_now<hook_add_outline>("sgg::ScriptAction::AddOutline", add_outline);
	if (helper::original<hook_add_outline>())
	{
		LOG(INFO) << "Sprite outline hooks installed";
	}
}
