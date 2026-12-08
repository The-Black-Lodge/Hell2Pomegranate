// Hell2Pomegranate: borrowed from Hell2Modding src/hades2/sprite_outline/sprite_outline.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). The Mac game's ScriptAction::AddOutline only sets the outline color of the thing (+0x1cc).
// Only 3D models draw that color. Sprites and Bink animations need an OutlineSystem request, so without these hooks
// they get no outline (for example, the elite outlines of Zagreus' Journey). Bink animations also need a change to
// how DrawManager::DoDraw draws them (bink_rendering.cpp). If that change is not installed, these hooks make no
// requests for Bink animations (see has_bink_movie). Divergences are marked "Hell2Pomegranate:".
//
// This header has the parts that the tests can use without the game. The layout is from the Mac game (build 143476),
// read from its disassembly. styx (tuchandra/styx) found the same layout first.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace h2_sprite_outline
{
	// sgg::Thing. Same offsets as upstream's ThingView (sprite_outline.cpp:37-55).
	inline constexpr size_t k_thing_has_outline       = 0x20;
	inline constexpr size_t k_thing_data              = 0xa0;
	inline constexpr size_t k_thing_anim              = 0x110;
	inline constexpr size_t k_thing_outline_color     = 0x1cc;
	inline constexpr size_t k_thing_granny_model_file = 0x230;
	inline constexpr size_t k_thing_data_granny_model = 0x4c;
	// sgg::Animation::pChildAnimation (upstream sprite_outline.cpp:19-27).
	inline constexpr size_t k_anim_child = 0xa8;
	// Hell2Pomegranate: the Bink movie of a BookAnimation or SlideAnimation (BookAnimation::LoadMovie stores it).
	// SlideAnimation is a subclass of BookAnimation, and no other class has this field.
	inline constexpr size_t k_book_movie = 0x6d0;
	// An object's vtable pointer is the vtable symbol + 0x10 (AnimationPool<BookAnimation>::Create writes it).
	inline constexpr size_t k_vtable_address_point = 0x10;
	// sgg::World::pOutlineSystem (upstream sprite_outline.cpp:124-130).
	inline constexpr size_t k_world_outline_system = 0x50;

	// Hell2Pomegranate: the Mac OutlineSystem. Upstream (sprite_outline.cpp:107-122) has a 0x28-byte CRITICAL_SECTION
	// at +0x0. The Mac game has a pthread mutex there (OutlineSystem::Add locks +0x0 and reads a spin count at +0x40),
	// so every field after it is 0x20 bytes later. The inline outlines are an eastl::hash_map<Thing*, OutlineInfo>.
	inline constexpr size_t k_system_fulfilling          = 0x48;
	inline constexpr size_t k_system_overlays            = 0x50;
	inline constexpr size_t k_system_requests            = 0x68;
	inline constexpr size_t k_system_inline_buckets      = 0xa0;
	inline constexpr size_t k_system_inline_bucket_count = 0xa8;
	// A hash map node: the key (Thing*) at +0x0, the OutlineInfo at +0x8, and the next node at +0x30.
	inline constexpr size_t k_node_info = 0x8;
	inline constexpr size_t k_node_next = 0x30;
	// OutlineSystem::Add and World::Update do not add more overlays than this.
	inline constexpr size_t k_max_overlays = 16;

	// The color that RemoveOutline writes (upstream sprite_outline.cpp:276, and the Mac game's RemoveOutline).
	inline constexpr std::uint32_t k_no_outline_color = 0xff000000;

	// sgg::OutlineSystem::OutlineInfo (upstream OutlineInfoView, sprite_outline.cpp:89-105).
	struct outline_info
	{
		bool as_overlay;
		bool all_animations;
		bool is_infinite;
		std::uint8_t pad_003;
		std::uint32_t color;
		float opacity;
		float duration;
		float thickness;
		float threshold;
		float fade_in_duration;
		float fade_in_time;
		void* thing;
	};

	static_assert(sizeof(outline_info) == 0x28);
	static_assert(offsetof(outline_info, color) == 0x4);
	static_assert(offsetof(outline_info, duration) == 0xc);
	static_assert(offsetof(outline_info, fade_in_time) == 0x1c);
	static_assert(offsetof(outline_info, thing) == 0x20);

	// An eastl::vector<OutlineInfo>.
	struct info_vector
	{
		outline_info* begin;
		outline_info* end;
		outline_info* capacity_end;
	};

	template<typename T>
	T& field(void* base, size_t offset)
	{
		return *reinterpret_cast<T*>(static_cast<char*>(base) + offset);
	}

	template<typename T>
	const T& field(const void* base, size_t offset)
	{
		return *reinterpret_cast<const T*>(static_cast<const char*>(base) + offset);
	}

	inline size_t count(const info_vector& v)
	{
		return v.begin ? static_cast<size_t>(v.end - v.begin) : 0;
	}

	using has_model_animation_t = bool (*)(const void* thing);

	// Upstream sprite_outline.cpp:207-209: 3D models draw the outline color, so they do not get a request.
	inline bool is_3d(const void* thing, has_model_animation_t has_model_animation)
	{
		if (field<std::uint32_t>(thing, k_thing_granny_model_file) != 0)
		{
			return true;
		}
		const void* data = field<const void*>(thing, k_thing_data);
		if (data && field<std::uint32_t>(data, k_thing_data_granny_model) != 0)
		{
			return true;
		}
		return has_model_animation(thing);
	}

	// Upstream sprite_outline.cpp:246-258: replace the request for the same thing, or add a request. Hell2Pomegranate:
	// upstream calls the game's own vector helper. The Mac game has no helper with a symbol, so this grows the vector
	// as OutlineSystem::Add and World::Update do: with malloc and free, to two times the size, or to 1 when empty.
	// The caller must hold the OutlineSystem mutex. Returns false if there is no memory.
	inline bool push_request(info_vector& v, const outline_info& info)
	{
		for (auto* existing = v.begin; existing != v.end; ++existing)
		{
			if (existing->thing == info.thing)
			{
				*existing = info;
				return true;
			}
		}
		if (v.end == v.capacity_end)
		{
			const size_t size     = count(v);
			const size_t capacity = size ? size * 2 : 1;
			auto* grown           = static_cast<outline_info*>(std::malloc(capacity * sizeof(outline_info)));
			if (!grown)
			{
				return false;
			}
			if (size)
			{
				std::memcpy(grown, v.begin, size * sizeof(outline_info));
			}
			std::free(v.begin);
			v.begin        = grown;
			v.end          = grown + size;
			v.capacity_end = grown + capacity;
		}
		*v.end++ = info;
		return true;
	}

	// Upstream calls OutlineSystem::FastRemove on the requests (sprite_outline.cpp:279-281). Hell2Pomegranate: the Mac
	// game has no FastRemove, so this moves the last request into the place of each removed one. The order of the
	// requests does not matter. The caller must hold the OutlineSystem mutex.
	inline void remove_requests(info_vector& v, const void* thing)
	{
		for (auto* e = v.begin; e != v.end;)
		{
			if (e->thing == thing)
			{
				*e = *--v.end;
			}
			else
			{
				++e;
			}
		}
	}

	// Hell2Pomegranate: World::Update removes each overlay and inline outline that is not infinite and has a duration
	// less than zero, and frees its memory. Upstream removes them itself (sprite_outline.cpp:283-285). Here they only
	// expire, so this code never frees the game's memory.
	inline void expire(outline_info& info)
	{
		info.is_infinite = false;
		info.duration    = -1.0f;
	}

	inline void expire_overlays(info_vector& v, const void* thing)
	{
		for (auto* e = v.begin; e != v.end; ++e)
		{
			if (e->thing == thing)
			{
				expire(*e);
			}
		}
	}

	// Finds the node as OutlineSystem::DrawOutline does: bucket = (Thing* as a number) % bucket count. Each bucket is a
	// list of nodes that ends with a null pointer.
	inline void expire_inline(void* system, const void* thing)
	{
		auto** buckets       = field<void**>(system, k_system_inline_buckets);
		const auto bucket_count = field<std::uint32_t>(system, k_system_inline_bucket_count);
		if (!buckets || bucket_count == 0)
		{
			return;
		}
		for (void* node = buckets[reinterpret_cast<std::uintptr_t>(thing) % bucket_count]; node;
		     node       = field<void*>(node, k_node_next))
		{
			if (field<const void*>(node, 0) == thing)
			{
				expire(field<outline_info>(node, k_node_info));
			}
		}
	}

	// Hell2Pomegranate: true if an animation in the child list plays a Bink movie. Animation::DrawOutline copies the
	// drawable with its movie, and DrawManager::DoDraw draws a drawable with a movie without the outline shader. So an
	// outline request for a Bink animation draws the animation again over itself. bink_rendering.cpp changes DoDraw.
	// If its hooks are not installed, or OutlineBink.shader did not load, Bink animations get no request.
	inline bool has_bink_movie(const void* anim, const void* book_vtable, const void* slide_vtable)
	{
		for (; anim; anim = field<const void*>(anim, k_anim_child))
		{
			const void* vtable = field<const void*>(anim, 0);
			if ((vtable == book_vtable || vtable == slide_vtable) && field<const void*>(anim, k_book_movie))
			{
				return true;
			}
		}
		return false;
	}

	// Upstream sprite_outline.cpp:305-309: HighlightTopAnimOnly draws the last animation in the child list.
	inline void* innermost_animation(void* anim)
	{
		while (void* child = field<void*>(anim, k_anim_child))
		{
			anim = child;
		}
		return anim;
	}

	// Hell2Pomegranate: instructions of the Mac game that use the layout above. If a game update changes one of them,
	// the hooks are not installed.
	struct expected_instruction
	{
		const char* symbol;
		size_t offset;
		std::uint32_t instruction;
		const char* text;
	};

	inline constexpr expected_instruction k_expected_instructions[] = {
	    {"sgg::OutlineSystem::Add", 0x24, 0x39412008, "ldrb w8, [x0, #0x48]"},
	    {"sgg::OutlineSystem::Add", 0x30, 0xa9452009, "ldp x9, x8, [x0, #0x50]"},
	    {"sgg::OutlineSystem::Add", 0x9c, 0xa946e674, "ldp x20, x25, [x19, #0x68]"},
	    {"sgg::OutlineSystem::DrawOutline", 0x20, 0xa94a240a, "ldp x10, x9, [x0, #0xa0]"},
	    {"sgg::OutlineSystem::DrawOutline", 0x44, 0xf9401908, "ldr x8, [x8, #0x30]"},
	    {"sgg::OutlineSystem::DrawOutline", 0xf0, 0xf9408953, "ldr x19, [x10, #0x110]"},
	    {"sgg::ScriptAction::AddOutline", 0x2bc, 0xb901cd15, "str w21, [x8, #0x1cc]"},
	    {"sgg::BookAnimation::LoadMovie", 0x58, 0xf9436909, "ldr x9, [x8, #0x6d0]"},
	    {"sgg::BookAnimation::LoadMovie", 0x60c, 0xf9036a75, "str x21, [x19, #0x6d0]"},
	};
} // namespace h2_sprite_outline
