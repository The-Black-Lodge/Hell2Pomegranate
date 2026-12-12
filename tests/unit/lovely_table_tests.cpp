// Tests for the lovely-lib patch table lock (#129). The game loads Lua files on worker threads, and the hot reload
// rebuilds the patch table on the main thread, so a file load and a rebuild can occur at the same time.
#include "test.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace h2test;

// The lovely-lib C functions, as src/borrowed/h2m/hades2/hades_lua.hpp declares them.
extern "C"
{
	struct lovely_result
	{
		std::uint8_t* data_ptr;
		std::size_t data_len;
		std::int32_t status; // 0 is Ok: data_ptr is a new buffer to free
	};
	std::int32_t lovely_init(const char* plugins_directory_path_ptr);
	lovely_result* lovely_apply_buffer_patches(const char* buf_ptr, std::size_t size, const char* name_ptr, const char* plugins_directory_path_ptr);
}

namespace
{
	// More than 100 characters, so lovely-lib writes no dump file. A rebuild deletes the dump folder, and a dump
	// write at the same time can fail. That is not what this test checks.
	const std::string k_target = std::string(110, 'a') + ".lua";

	// Applies the patches to one buffer. Returns the result text, or "<status N>" when lovely-lib made no new buffer.
	std::string apply(const std::string& source, const std::string& plugins)
	{
		lovely_result* result = lovely_apply_buffer_patches(source.data(), source.size(), ("@" + k_target).c_str(), plugins.c_str());
		std::string text;
		if (result->status == 0)
		{
			text.assign(reinterpret_cast<const char*>(result->data_ptr), result->data_len);
			std::free(result->data_ptr);
		}
		else
		{
			text = "<status " + std::to_string(result->status) + ">";
		}
		std::free(result);
		return text;
	}
} // namespace

TEST("a lovely file load and a patch table rebuild can run at the same time (#129)")
{
	const auto root    = new_folder("lovely-table");
	const auto plugins = root / "plugins";
	write(plugins / "Author-Mod" / "lovely.toml",
	      "[manifest]\nversion = \"1.0.0\"\npriority = 0\n\n"
	      "[[patches]]\n[patches.pattern]\ntarget = \"" + k_target + "\"\npattern = \"local a = 1\"\n"
	      "position = \"after\"\npayload = \"local b = 2\"\nmatch_indent = false\n");
	const std::string plugins_text = plugins.string();
	const std::string source       = "local a = 1\nreturn a\n";

	CHECK(lovely_init(plugins_text.c_str()) == 0);
	const std::string expected = apply(source, plugins_text);
	CHECK(expected.find("local b = 2") != std::string::npos);

	std::atomic<bool> loading{true};
	std::atomic<int> rebuilds{0};
	std::atomic<int> bad_rebuilds{0};
	std::thread rebuilder([&] {
		while (loading)
		{
			if (lovely_init(plugins_text.c_str()) != 0)
			{
				++bad_rebuilds;
			}
			++rebuilds;
		}
	});

	std::atomic<int> wrong{0};
	std::vector<std::thread> loaders;
	for (int t = 0; t < 4; ++t)
	{
		loaders.emplace_back([&] {
			for (int i = 0; i < 300; ++i)
			{
				// Each load sees the old table or the new table. Both have the same patch.
				if (apply(source, plugins_text) != expected)
				{
					++wrong;
				}
			}
		});
	}
	for (auto& loader : loaders)
	{
		loader.join();
	}
	loading = false;
	rebuilder.join();

	CHECK(wrong == 0);
	CHECK(bad_rebuilds == 0);
	CHECK(rebuilds > 0);
}
