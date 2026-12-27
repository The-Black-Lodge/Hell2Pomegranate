// Hell2Pomegranate: see model_swap.hpp.
#include "hell2pomegranate/model_swap.hpp"

#include <cstring>

namespace hell2pomegranate::model_swap
{
	namespace
	{
		template<typename T>
		T read(const std::uint8_t* at)
		{
			T value;
			std::memcpy(&value, at, sizeof value);
			return value;
		}

		template<typename T>
		void write(std::uint8_t* at, T value)
		{
			std::memcpy(at, &value, sizeof value);
		}
	} // namespace

	result grow_static_vertex_buffer(const game& game, std::int64_t effect, std::uint64_t new_size, std::uint64_t old_size)
	{
		if (effect < 0 || effect >= static_cast<std::int64_t>(kShaderEffectCount) || old_size == 0 || new_size <= old_size
		    || new_size > kMaxBufferSize)
		{
			return result::bad_arguments;
		}
		if (!game.shader_effects || !game.draw_buffers || !game.add_resource)
		{
			return result::no_game;
		}

		const std::uint8_t* begin = game.draw_buffers[0];
		const std::uint8_t* end   = game.draw_buffers[1];
		const auto index = read<std::uint32_t>(game.shader_effects + effect * kShaderEffectSize + kGeometryBufferIndexOffset);
		if (!begin || end < begin || index >= static_cast<std::size_t>(end - begin) / kGeometryBuffersSize)
		{
			return result::no_buffer;
		}
		auto* buffers   = const_cast<std::uint8_t*>(begin) + index * kGeometryBuffersSize;
		const auto size = read<std::uint64_t>(buffers + kBufferSizeOffset);
		if (size == new_size)
		{
			return result::already_grown;
		}
		if (size != old_size)
		{
			return result::unexpected_size;
		}

		void* new_buffer = nullptr;
		std::uint8_t desc[kBufferLoadDescSize] = {};
		write<void**>(desc, &new_buffer);
		write<std::uint64_t>(desc + 0x10, new_size);
		write<std::uint32_t>(desc + 0x10 + 0xc, 3);
		write<std::uint32_t>(desc + 0x10 + 0x10, 4);
		write<std::uint32_t>(desc + 0x10 + 0x54, 0x200);
		std::uint64_t token = 0;
		game.add_resource(desc, &token);
		if (!new_buffer)
		{
			return result::add_resource_failed;
		}

		write<void*>(buffers + kBufferOffset, new_buffer);
		write<std::uint64_t>(buffers + kBufferSizeOffset, new_size);
		return result::grown;
	}

	const char* describe(result result)
	{
		switch (result)
		{
			case result::grown:
				return "the buffer is larger";
			case result::already_grown:
				return "the buffer already has the new size";
			case result::bad_arguments:
				return "the effect or the sizes are not correct";
			case result::no_game:
				return "a symbol of the game was not found";
			case result::no_buffer:
				return "the effect has no static vertex buffer";
			case result::unexpected_size:
				return "the buffer does not have the old size";
			case result::add_resource_failed:
				return "addResource did not make a buffer";
		}
		return "unknown result";
	}
} // namespace hell2pomegranate::model_swap
