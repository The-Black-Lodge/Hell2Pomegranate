// SetLocation through vtable slot 16.
// h2-workspace notes/hell2pomegranate/research/mac-symbol-map.md: the game loads the slot at +0x80
// and calls it. Unit and Obstacle have their own functions. On arm64 the Vector2
// argument uses s0 and s1, the same as two float arguments.
#pragma once

inline void h2_thing_set_location(void *thing, float x, float y)
{
	if (!thing)
	{
		return;
	}
	using set_location_fn = void (*)(void *, float, float);
	auto **vtable = *reinterpret_cast<set_location_fn **>(thing);
	if (!vtable || !vtable[16])
	{
		return;
	}
	vtable[16](thing, x, y);
}
