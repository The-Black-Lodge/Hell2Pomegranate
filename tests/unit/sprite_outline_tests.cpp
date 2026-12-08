// The OutlineSystem helpers of the sprite outline hooks, with fake things, vectors, and hash map nodes.
#include "test.hpp"

#include "hades2/sprite_outline.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>

using namespace h2test;
using namespace h2_sprite_outline;

namespace
{
	// Large enough for every offset in sprite_outline.hpp (the largest is the movie at 0x6d0).
	struct alignas(8) fake_object
	{
		std::array<unsigned char, 0x800> bytes{};
	};

	static_assert(k_book_movie + sizeof(void*) <= sizeof(fake_object));
	static_assert(k_thing_outline_color + sizeof(std::uint32_t) <= sizeof(fake_object));
	static_assert(k_thing_granny_model_file + sizeof(std::uint32_t) <= sizeof(fake_object));

	bool g_model_animation = false;

	bool fake_has_model_animation(const void*)
	{
		return g_model_animation;
	}

	outline_info request_for(void* thing, float duration)
	{
		outline_info info{};
		info.thing       = thing;
		info.duration    = duration;
		info.is_infinite = duration < 0.0f;
		info.color       = 0x11223344;
		return info;
	}

	// Like the game's eastl hash_map node: the key at +0x0, the OutlineInfo at +0x8, and the next node at +0x30.
	struct alignas(8) fake_node
	{
		std::array<unsigned char, 0x38> bytes{};

		fake_node(void* key, void* next)
		{
			field<void*>(bytes.data(), 0)           = key;
			field<void*>(bytes.data(), k_node_next) = next;
			auto& info                              = field<outline_info>(bytes.data(), k_node_info);
			info                                    = request_for(key, 5.0f);
			info.is_infinite                        = true;
		}

		outline_info& info()
		{
			return field<outline_info>(bytes.data(), k_node_info);
		}
	};
} // namespace

TEST("a sprite outline request goes into an empty vector, and the vector grows as the game grows it")
{
	info_vector v{};
	int things[5]{};
	for (int i = 0; i < 5; i++)
	{
		CHECK(push_request(v, request_for(&things[i], 1.0f)));
	}
	CHECK(count(v) == 5);
	// 0 -> 1 -> 2 -> 4 -> 8
	CHECK(v.capacity_end - v.begin == 8);
	for (int i = 0; i < 5; i++)
	{
		CHECK(v.begin[i].thing == &things[i]);
	}
	std::free(v.begin);
}

TEST("a second sprite outline request for the same thing replaces the first")
{
	info_vector v{};
	int a = 0, b = 0;
	CHECK(push_request(v, request_for(&a, 1.0f)));
	CHECK(push_request(v, request_for(&b, 1.0f)));
	auto replacement  = request_for(&a, 9.0f);
	replacement.color = 0xff0000ff;
	CHECK(push_request(v, replacement));
	CHECK(count(v) == 2);
	CHECK(v.begin[0].thing == &a && v.begin[0].duration == 9.0f && v.begin[0].color == 0xff0000ff);
	std::free(v.begin);
}

TEST("removing sprite outline requests removes every request for that thing and keeps the others")
{
	info_vector v{};
	int a = 0, b = 0, c = 0;
	for (void* thing : {(void*)&a, (void*)&b, (void*)&c})
	{
		CHECK(push_request(v, request_for(thing, 1.0f)));
	}
	// A duplicate that push_request would not make, to show that all matches go.
	v.begin[2].thing = &a;
	remove_requests(v, &a);
	CHECK(count(v) == 1);
	CHECK(v.begin[0].thing == &b);
	remove_requests(v, &b);
	CHECK(count(v) == 0);
	remove_requests(v, &c);
	CHECK(count(v) == 0);
	std::free(v.begin);

	info_vector empty{};
	remove_requests(empty, &a);
	CHECK(count(empty) == 0);
}

TEST("removing a sprite outline makes the overlay of that thing expire, and no other overlay")
{
	info_vector v{};
	int a = 0, b = 0;
	CHECK(push_request(v, request_for(&a, -1.0f)));
	CHECK(push_request(v, request_for(&b, -1.0f)));
	expire_overlays(v, &a);
	// World::Update removes an outline that is not infinite and has a duration less than zero.
	CHECK(!v.begin[0].is_infinite && v.begin[0].duration < 0.0f);
	CHECK(v.begin[1].is_infinite);
	std::free(v.begin);
}

TEST("removing a sprite outline makes the inline outline of that thing expire, in its own bucket only")
{
	fake_object system;
	int a = 0, b = 0;
	// Two buckets. Use the same arithmetic as the game to put each thing in its bucket.
	constexpr std::uint32_t bucket_count = 2;
	fake_node node_b(&b, nullptr);
	fake_node node_a(&a, node_b.bytes.data());
	void* buckets[bucket_count + 1]{};
	const auto bucket_a = reinterpret_cast<std::uintptr_t>(&a) % bucket_count;
	buckets[bucket_a]   = node_a.bytes.data();
	field<void**>(system.bytes.data(), k_system_inline_buckets)              = buckets;
	field<std::uint32_t>(system.bytes.data(), k_system_inline_bucket_count) = bucket_count;

	expire_inline(system.bytes.data(), &a);
	CHECK(!node_a.info().is_infinite && node_a.info().duration < 0.0f);
	CHECK(node_b.info().is_infinite);

	// A node later in the list is found.
	node_b.info().is_infinite = true;
	field<void*>(node_b.bytes.data(), 0) = &a;
	expire_inline(system.bytes.data(), &a);
	CHECK(!node_b.info().is_infinite);
}

TEST("removing a sprite outline does nothing when the inline map has no buckets")
{
	fake_object system;
	int a = 0;
	expire_inline(system.bytes.data(), &a);
	void* buckets[1]{};
	field<void**>(system.bytes.data(), k_system_inline_buckets) = buckets;
	expire_inline(system.bytes.data(), &a);
	CHECK(true);
}

TEST("a 3D model does not get a sprite outline request")
{
	fake_object thing;
	fake_object data;
	g_model_animation = false;
	CHECK(!is_3d(thing.bytes.data(), fake_has_model_animation));

	field<std::uint32_t>(thing.bytes.data(), k_thing_granny_model_file) = 7;
	CHECK(is_3d(thing.bytes.data(), fake_has_model_animation));
	field<std::uint32_t>(thing.bytes.data(), k_thing_granny_model_file) = 0;

	field<void*>(thing.bytes.data(), k_thing_data) = data.bytes.data();
	CHECK(!is_3d(thing.bytes.data(), fake_has_model_animation));
	field<std::uint32_t>(data.bytes.data(), k_thing_data_granny_model) = 3;
	CHECK(is_3d(thing.bytes.data(), fake_has_model_animation));
	field<std::uint32_t>(data.bytes.data(), k_thing_data_granny_model) = 0;

	g_model_animation = true;
	CHECK(is_3d(thing.bytes.data(), fake_has_model_animation));
	g_model_animation = false;
}

TEST("HighlightTopAnimOnly uses the last animation in the child list")
{
	fake_object top, middle, inner;
	CHECK(innermost_animation(top.bytes.data()) == top.bytes.data());
	field<void*>(top.bytes.data(), k_anim_child)    = middle.bytes.data();
	field<void*>(middle.bytes.data(), k_anim_child) = inner.bytes.data();
	CHECK(innermost_animation(top.bytes.data()) == inner.bytes.data());
}

TEST("an animation list with a Bink movie gets no sprite outline request")
{
	int book_vtable = 0, slide_vtable = 0, other_vtable = 0, movie = 0;
	fake_object top, child;
	CHECK(!has_bink_movie(nullptr, &book_vtable, &slide_vtable));

	// A BookAnimation with no movie is a usual sprite.
	field<void*>(top.bytes.data(), 0) = &book_vtable;
	CHECK(!has_bink_movie(top.bytes.data(), &book_vtable, &slide_vtable));
	field<void*>(top.bytes.data(), k_book_movie) = &movie;
	CHECK(has_bink_movie(top.bytes.data(), &book_vtable, &slide_vtable));

	// Another class can have other data at the movie offset.
	field<void*>(top.bytes.data(), 0) = &other_vtable;
	CHECK(!has_bink_movie(top.bytes.data(), &book_vtable, &slide_vtable));

	// A SlideAnimation with a movie, lower in the child list.
	field<void*>(top.bytes.data(), k_anim_child)   = child.bytes.data();
	field<void*>(child.bytes.data(), 0)            = &slide_vtable;
	CHECK(!has_bink_movie(top.bytes.data(), &book_vtable, &slide_vtable));
	field<void*>(child.bytes.data(), k_book_movie) = &movie;
	CHECK(has_bink_movie(top.bytes.data(), &book_vtable, &slide_vtable));
}

TEST("the sprite outline layout agrees with the Mac game")
{
	CHECK(k_thing_has_outline == 0x20);
	CHECK(k_thing_anim == 0x110);
	CHECK(k_thing_outline_color == 0x1cc);
	CHECK(k_world_outline_system == 0x50);
	CHECK(k_system_fulfilling == 0x48);
	CHECK(k_system_overlays == 0x50);
	CHECK(k_system_requests == 0x68);
	CHECK(k_system_inline_buckets == 0xa0);
	CHECK(k_max_overlays == 16);
	CHECK(k_thing_data == 0xa0 && k_thing_data_granny_model == 0x4c && k_thing_granny_model_file == 0x230);
	CHECK(k_anim_child == 0xa8 && k_book_movie == 0x6d0 && k_vtable_address_point == 0x10);
	CHECK(sizeof(k_expected_instructions) / sizeof(k_expected_instructions[0]) == 9);
}
