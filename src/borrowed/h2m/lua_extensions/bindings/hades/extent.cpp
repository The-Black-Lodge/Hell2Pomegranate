// Hell2Pomegranate: borrowed in part from Hell2Modding src/lua_extensions/bindings/hades/extent.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE): rom.extent.toggle / are_drawn, the ConfigOptions flags and the SubmitDraw hook that
// draws each Thing's extents with the game's own DrawExtents functions. Divergences are marked "Hell2Pomegranate:".
//
// Hell2Pomegranate: what's drawn differs from upstream (#31, #121):
// - The game's extents (Thing, Unit, Projectile, BeamProjectile and Obstacle::DrawExtents, which draw collision
//   shapes, circles and arcs) are drawn through virtual slot 9 (vtable for sgg::Thing, 0x100492290). Upstream
//   picks Projectile/Unit/Thing::DrawExtents by Rtti type, so its obstacles get Thing::DrawExtents where these
//   get Obstacle::DrawExtents (which calls Thing::DrawExtents and adds to it).
// - The per-type items (obstacle, projectile, unit) filter by Rtti type, as upstream does. Each type follows only
//   its own item (see h2_extent::should_draw). The rules are in hell2pomegranate/extent_filter.hpp.
// - Upstream's additions are not drawn: coloured collision polygon outlines (DrawManager::DrawLine is inlined on
//   Mac), unit AI movement vectors and goals (MoveAI::CalcGoalLocation has no symbol), and projectile detonation
//   circles (found on Windows by byte pattern, with Windows Projectile field offsets). So the colours and the
//   "Draw Unit AI Extents" item have no effect yet. The work is deferred in #121.
// - On Mac, Unit::SubmitDraw and Obstacle::SubmitDraw don't call Thing::SubmitDraw (it's only reached through the
//   vtable), so all three are hooked.
#include "extent.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hell2pomegranate/extent_filter.hpp>
#include <hooks/hooking.hpp>

#include <cstddef>
#include <cstdint>

namespace lua::hades::extent
{
	bool g_draw_extents = false;
	bool g_draw_unit_extents       = true;
	bool g_draw_projectile_extents = true;
	bool g_draw_obstacle_extents   = true;
	bool g_draw_unit_ai_extent     = true;

	unsigned int thing_color              = 0xFF00FF00; // green
	unsigned int projectile_polygon_color = 0xFF0000FF; // red
	unsigned int projectile_ellipse_color = 0xFF0000FF; // red
	unsigned int unit_color               = 0xFFFFFF00; // cyan
	unsigned int unit_ai_vector_color     = 0xFF00FFFF; // yellow
	unsigned int unit_ai_target_color     = 0xFFFF0000; // blue

	// Hell2Pomegranate: sgg::Rtti::mType. Thing::Thing(Rtti::Type) at 0x1002c6c0c stores its type argument at +0x8
	// (`str w1, [x0, #0x8]`, build 1.143476). Upstream (hades_ida.hpp) has the same offset on Windows.
	struct Rtti_partial
	{
		void* vtable;             // 0x0
		std::uint32_t mType;      // 0x8
	};
	static_assert(offsetof(Rtti_partial, mType) == 0x8);

	// Hell2Pomegranate: virtual void DrawExtents() is slot 9 of every Thing vtable (Thing, Unit, Projectile, BeamProjectile,
	// Obstacle, checked in the Mac binary).
	constexpr size_t kDrawExtentsSlot = 9;

	static void thing_draw_extent(void* thing)
	{
		if (!thing)
		{
			return;
		}
		// Hell2Pomegranate: the per-type items (#121). Upstream thing_draw_extent, extent.cpp:183-235.
		const h2_extent::filters on{g_draw_obstacle_extents, g_draw_projectile_extents, g_draw_unit_extents};
		if (!h2_extent::should_draw(static_cast<Rtti_partial*>(thing)->mType, on))
		{
			return;
		}
		auto vtable = *reinterpret_cast<void (***)(void*)>(thing);
		vtable[kDrawExtentsSlot](thing);
	}

	static void hook_Thing_SubmitDraw(void* thing, float w)
	{
		big::g_hooking->get_original<hook_Thing_SubmitDraw>()(thing, w);
		if (g_draw_extents)
		{
			thing_draw_extent(thing);
		}
	}

	// Hell2Pomegranate: see the note at the top.
	static void hook_Unit_SubmitDraw(void* thing, float w)
	{
		big::g_hooking->get_original<hook_Unit_SubmitDraw>()(thing, w);
		if (g_draw_extents)
		{
			thing_draw_extent(thing);
		}
	}

	static void hook_Obstacle_SubmitDraw(void* thing, float w)
	{
		big::g_hooking->get_original<hook_Obstacle_SubmitDraw>()(thing, w);
		if (g_draw_extents)
		{
			thing_draw_extent(thing);
		}
	}

	void set_internal_debugdraw_config()
	{
		auto DrawExtentsForPassable = big::hades2_symbol_to_address["sgg::ConfigOptions::DrawExtentsForPassable"].as<bool*>();
		auto DrawExtents            = big::hades2_symbol_to_address["sgg::ConfigOptions::DrawExtents"].as<bool*>();
		// Hell2Pomegranate: null checks (upstream writes unconditionally)
		if (DrawExtentsForPassable)
		{
			*DrawExtentsForPassable = g_draw_extents;
		}
		if (DrawExtents)
		{
			*DrawExtents = g_draw_extents;
		}
	}

	// Lua API: Function
	// Table: extent
	// Name: toggle
	// Returns: boolean: Whether extents are being drawn or not after the toggle is triggered.
	static bool toggle_extents()
	{
		g_draw_extents = !g_draw_extents;
		set_internal_debugdraw_config();
		return g_draw_extents;
	}

	// Lua API: Function
	// Table: extent
	// Name: are_drawn
	// Returns: boolean: Whether extents are being drawn or not.
	static bool are_extents_drawn()
	{
		return g_draw_extents;
	}

	void bind(sol::state_view& state, sol::table& lua_ext)
	{
		// Register debug draw hooks (Hell2Pomegranate: once, since bind runs again for every new Lua state)
		static const bool hooked = []
		{
			auto& map = big::hades2_symbol_to_address;
			if (auto addr = map["sgg::Thing::SubmitDraw"])
			{
				big::hooking::detour_hook_helper::add<hook_Thing_SubmitDraw>("hook_Thing_SubmitDraw", addr);
			}
			if (auto addr = map["sgg::Unit::SubmitDraw"])
			{
				big::hooking::detour_hook_helper::add<hook_Unit_SubmitDraw>("hook_Unit_SubmitDraw", addr);
			}
			if (auto addr = map["sgg::Obstacle::SubmitDraw"])
			{
				big::hooking::detour_hook_helper::add<hook_Obstacle_SubmitDraw>("hook_Obstacle_SubmitDraw", addr);
			}
			return true;
		}();
		(void)hooked;

		// Register Lua API
		auto ns = lua_ext.create_named("extent");
		ns.set_function("toggle", toggle_extents);
		ns.set_function("are_drawn", are_extents_drawn);
	}
} // namespace lua::hades::extent
