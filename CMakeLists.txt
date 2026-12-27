cmake_minimum_required(VERSION 3.24)
project(hell2pomegranate LANGUAGES C CXX OBJC OBJCXX)

# hell2pomegranate builds one dylib that replaces the game's libsdkencryptedappticket.dylib and re-exports the
# renamed original (ADR 0001). Apple Silicon only; macOS 13.3+ for libc++ floating-point std::format (ADR 0003).
set(CMAKE_OSX_ARCHITECTURES arm64)
set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 23)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(H2_GAME_APP "$ENV{HOME}/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app"
	CACHE PATH "Hades II.app, used to make the link stub for the re-exported original")

option(H2_RELEASE "Stop if a build tool is different from cmake/release-tools.cmake" OFF)

# Keep private folder names out of the library. This is before the dependencies, so it applies to them too. The last
# one that matches is used, so the build folder comes after the folder that it's usually in.
foreach(lang C CXX OBJC OBJCXX)
	add_compile_options(
		"$<$<COMPILE_LANGUAGE:${lang}>:-ffile-prefix-map=$ENV{HOME}=home>"
		"$<$<COMPILE_LANGUAGE:${lang}>:-ffile-prefix-map=${CMAKE_SOURCE_DIR}=Hell2Pomegranate>"
		"$<$<COMPILE_LANGUAGE:${lang}>:-ffile-prefix-map=${CMAKE_BINARY_DIR}=build>")
endforeach()

include(cmake/deps.cmake)

# Check the tools. A different one stops a release build.
execute_process(COMMAND ${CMAKE_COMMAND} -E env RUSTUP_TOOLCHAIN=${H2_RUST_TOOLCHAIN} ${RUSTC} -vV OUTPUT_VARIABLE H2_RUSTC_TEXT)
string(REGEX MATCH "release: ([^\n]+)" _ "${H2_RUSTC_TEXT}")
set(H2_FOUND_RUSTC "${CMAKE_MATCH_1}")
string(REGEX MATCH "commit-hash: ([^\n]+)" _ "${H2_RUSTC_TEXT}")
string(APPEND H2_FOUND_RUSTC " (${CMAKE_MATCH_1})")
execute_process(COMMAND ${CMAKE_CXX_COMPILER} --version OUTPUT_VARIABLE H2_CLANG_TEXT)
string(REGEX MATCH "clang-[0-9.]+" H2_FOUND_CLANG "${H2_CLANG_TEXT}")
execute_process(COMMAND xcrun --show-sdk-version OUTPUT_VARIABLE H2_FOUND_SDK OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND ${CMAKE_COMMAND} -DRELEASE=${H2_RELEASE} "-DFOUND_rustc=${H2_FOUND_RUSTC}" -DFOUND_cmake=${CMAKE_VERSION}
	-DFOUND_clang=${H2_FOUND_CLANG} -DFOUND_sdk=${H2_FOUND_SDK} -P ${CMAKE_SOURCE_DIR}/cmake/check-tools.cmake
	COMMAND_ERROR_IS_FATAL ANY)

# Link stub: an arm64 copy of the original library whose install name points at the renamed file
# next to the proxy. The original is renamed if our proxy is installed, so make-link-stub.cmake uses the one that's in
# cmake/game-libraries.txt. Both are checked every time, because Steam can change them.
set(H2_ORIG_NAME libsdkencryptedappticket.orig.dylib)
set(H2_FW "${H2_GAME_APP}/Contents/Frameworks")
set(H2_STUB ${CMAKE_BINARY_DIR}/link-stub.dylib)
add_custom_target(link_stub
	COMMAND ${CMAKE_COMMAND} -DLIST=${CMAKE_SOURCE_DIR}/cmake/game-libraries.txt
		"-DCANDIDATES=${H2_FW}/${H2_ORIG_NAME}|${H2_FW}/libsdkencryptedappticket.dylib"
		-DOUTPUT=${H2_STUB} -DNAME=@loader_path/${H2_ORIG_NAME} -P ${CMAKE_SOURCE_DIR}/cmake/make-link-stub.cmake
	BYPRODUCTS ${H2_STUB}
	COMMENT "Checking the original game library and making the link stub"
	VERBATIM)

# The game's Lua: we bind to the executable's exported Lua 5.2 (one copy in the process, #5) and only supply
# what it dead-stripped. Only the listed symbols may stay undefined, so any other missing symbol still fails the link.
file(STRINGS cmake/game-lua-exports.txt H2_GAME_LUA_EXPORTS REGEX "^_")
set(H2_GAME_LUA_LINK_FLAGS "")
foreach(sym IN LISTS H2_GAME_LUA_EXPORTS)
	list(APPEND H2_GAME_LUA_LINK_FLAGS "-Wl,-U,${sym}")
endforeach()
add_library(h2lua OBJECT
	src/lua/lauxlib_missing.c
	src/lua/lapi_missing.cpp
	${lua522_SOURCE_DIR}/liolib.c
	${lua522_SOURCE_DIR}/loslib.c
	${lua522_SOURCE_DIR}/loadlib.c
	${lpeg_SOURCE_DIR}/lpcap.c
	${lpeg_SOURCE_DIR}/lpcode.c
	${lpeg_SOURCE_DIR}/lpcset.c
	${lpeg_SOURCE_DIR}/lpprint.c
	${lpeg_SOURCE_DIR}/lptree.c
	${lpeg_SOURCE_DIR}/lpvm.c
	${luasocket_SOURCE_DIR}/src/luasocket.c
	${luasocket_SOURCE_DIR}/src/timeout.c
	${luasocket_SOURCE_DIR}/src/buffer.c
	${luasocket_SOURCE_DIR}/src/io.c
	${luasocket_SOURCE_DIR}/src/auxiliar.c
	${luasocket_SOURCE_DIR}/src/options.c
	${luasocket_SOURCE_DIR}/src/inet.c
	${luasocket_SOURCE_DIR}/src/except.c
	${luasocket_SOURCE_DIR}/src/select.c
	${luasocket_SOURCE_DIR}/src/tcp.c
	${luasocket_SOURCE_DIR}/src/udp.c
	${luasocket_SOURCE_DIR}/src/compat.c
	${luasocket_SOURCE_DIR}/src/usocket.c
	${luasocket_SOURCE_DIR}/src/mime.c)
target_include_directories(h2lua PUBLIC ${lua522_SOURCE_DIR} ${luasocket_SOURCE_DIR}/src)
target_compile_definitions(h2lua PUBLIC LUA_USE_MACOSX)
target_compile_options(h2lua PRIVATE -w)

# Borrowed ReturnOfModdingBase and Hell2Modding files (src/borrowed/{rom,h2m}, at upstream's relative paths), the
# macOS platform seams they call (src/seams, same paths and shapes as upstream's Windows versions), and the glue to
# our core. ADR 0003.
file(GLOB_RECURSE H2_ROM_SOURCES CONFIGURE_DEPENDS src/borrowed/rom/*.cpp src/borrowed/h2m/*.cpp src/seams/*.cpp src/seams/*.mm)
add_library(h2rom STATIC ${H2_ROM_SOURCES} src/core/rom_glue.cpp)
target_include_directories(h2rom PUBLIC src/seams src/borrowed/rom src/borrowed/h2m src/core)
target_compile_definitions(h2rom PUBLIC SOL_ALL_SAFETIES_ON=1 SOL_NO_CHECK_NUMBER_PRECISION=1)
target_link_libraries(h2rom PUBLIC rom_deps sol2 imgui h2lua frida_gum sdl2_headers lovely_lib)
# Borrowed code expects Hell2Modding's precompiled common.hpp; ours is the macOS seam version.
target_precompile_headers(h2rom PRIVATE src/seams/common.hpp)
# The build line in LogOutput.log, like Hell2Modding's "Build v{} (Commit {})" (main.cpp:3326).
execute_process(COMMAND git describe --always --dirty --abbrev=7 WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
	OUTPUT_VARIABLE H2_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT H2_GIT_COMMIT)
	set(H2_GIT_COMMIT unknown)
endif()
set_source_files_properties(src/core/rom_glue.cpp src/core/loader.c PROPERTIES COMPILE_DEFINITIONS "H2_GIT_COMMIT=\"${H2_GIT_COMMIT}\"")
target_compile_options(h2rom PRIVATE -Wno-pragma-once-outside-header $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)

add_library(hell2pomegranate SHARED
	src/core/loader.c
	src/core/crash_report.c
	src/core/crash_terminate.cpp
	src/core/console.c
	src/core/fatal.c
	src/core/game_build.c
	src/core/game_reports.c
	src/core/home.c
	src/core/mod_state.c
	src/core/probe_log.c
	src/core/frame.mm
	src/core/render.mm
	src/core/input.mm)
add_dependencies(hell2pomegranate link_stub)
set_target_properties(hell2pomegranate PROPERTIES
	OUTPUT_NAME sdkencryptedappticket
	PREFIX lib
	INSTALL_NAME_DIR @rpath
	BUILD_WITH_INSTALL_NAME_DIR ON
	LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_include_directories(hell2pomegranate PRIVATE src/core)
target_compile_options(hell2pomegranate PRIVATE -Wall $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
target_link_libraries(hell2pomegranate PRIVATE h2rom h2lua sol2 frida_gum imgui sdl2_headers ${H2_GAME_LUA_LINK_FLAGS}
	"-framework Metal" "-framework QuartzCore" "-framework Foundation" "-framework AppKit" "-framework AVFoundation"
	"-Wl,-reexport_library,${H2_STUB}" -Wl,-dead_strip
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0)
# Debug information has the full paths of the build's files, so remove it. This keeps the names of functions, and
# has to be before signing. The game requires a valid (ad-hoc) signature on every loaded dylib.
add_custom_command(TARGET hell2pomegranate POST_BUILD
	COMMAND strip -S $<TARGET_FILE:hell2pomegranate>
	COMMAND codesign -f -s - $<TARGET_FILE:hell2pomegranate>
	COMMENT "Ad-hoc signing")

# The tests have no game, so they use their own copy of Lua. It's never part of the dylib.
file(GLOB H2_TEST_LUA_SOURCES ${lua522_SOURCE_DIR}/l*.c)
list(FILTER H2_TEST_LUA_SOURCES EXCLUDE REGEX "/(lua|luac|ltests)\\.c$")
add_library(h2_test_lua STATIC EXCLUDE_FROM_ALL ${H2_TEST_LUA_SOURCES})
target_compile_definitions(h2_test_lua PRIVATE LUA_USE_MACOSX)
target_compile_options(h2_test_lua PRIVATE -w)

# The automatic tests (./run-tests). They only include code that doesn't need the game, and aren't part of the
# normal build. They don't need the game's library either.
add_executable(h2_tests EXCLUDE_FROM_ALL
	tests/unit/main.cpp
	tests/unit/ambient_light_tests.cpp
	tests/unit/animation_hue_tests.cpp
	tests/unit/bits_string_tests.cpp
	tests/unit/code_search_tests.cpp
	tests/unit/crash_report_tests.cpp
	tests/unit/dev_mode_status_tests.cpp
	tests/unit/dev_mode_tests.cpp
	tests/unit/extent_filter_tests.cpp
	tests/unit/game_build_tests.cpp
	tests/unit/game_reports_tests.cpp
	tests/unit/gui_prefs_tests.cpp
	tests/unit/home_tests.cpp
	tests/unit/hooking_tests.cpp
	tests/unit/game_overrides_tests.cpp
	tests/unit/package_guid_tests.cpp
	tests/unit/hotkey_tests.cpp
	tests/unit/loader_tests.cpp
	tests/unit/model_swap_tests.cpp
	tests/unit/lua_lock_tests.cpp
	tests/unit/local_mods_tests.cpp
	tests/unit/logger_tests.cpp
	tests/unit/logger_flush_tests.cpp
	tests/unit/lovely_table_tests.cpp
	tests/unit/lovely_rebuild_tests.cpp
	tests/unit/mod_files_tests.cpp
	tests/unit/mod_state_tests.cpp
	tests/unit/mod_window_wrap_tests.cpp
	tests/unit/obstacle_guard_tests.cpp
	tests/unit/overlay_tests.cpp
	tests/unit/path_tests.cpp
	tests/unit/probe_log_tests.cpp
	tests/unit/project_writes_tests.cpp
	tests/unit/sprite_outline_tests.cpp
	tests/unit/sort_score_stack_tests.cpp
	tests/unit/bink_rendering_tests.cpp
	tests/unit/thread_frame_allocator_tests.cpp
	tests/unit/text_buffers_tests.cpp
	tests/unit/thing_set_location_tests.cpp
	tests/unit/toml_tests.cpp



	src/core/console.c
	src/core/crash_report.c
	src/core/crash_terminate.cpp
	src/core/fatal.c
	src/core/game_build.c
	src/core/game_reports.c
	src/core/home.c
	src/core/mod_state.c
	src/core/probe_log.c
	src/borrowed/rom/config/config.cpp
	src/borrowed/rom/file_manager/file.cpp
	src/borrowed/rom/file_manager/file_manager.cpp
	src/borrowed/rom/file_manager/folder.cpp
	src/borrowed/rom/input/hotkey.cpp
	src/borrowed/rom/logger/logger.cpp
	src/borrowed/rom/lua/bindings/toml/utilities/utilities.cpp
	src/seams/hell2pomegranate/ambient_light.cpp
	src/seams/hell2pomegranate/animation_hue.cpp
	src/seams/hell2pomegranate/dev_mode.cpp
	src/seams/hell2pomegranate/dev_mode_status.cpp
	src/seams/hell2pomegranate/game_overrides.cpp
	src/seams/hell2pomegranate/package_guid.cpp
	src/seams/hell2pomegranate/gui_prefs.cpp
	src/seams/hell2pomegranate/local_mods.cpp
	src/seams/hell2pomegranate/lovely_rebuild.cpp
	src/seams/hell2pomegranate/mod_patches.cpp
	src/seams/hell2pomegranate/model_swap.cpp
	src/seams/hell2pomegranate/project_writes.cpp
	src/seams/hooks/hooking.cpp
	src/seams/lua/bindings/memory_known_patterns.cpp
	src/seams/paths/paths.cpp
	src/seams/rom/rom.cpp)
target_include_directories(h2_tests PRIVATE tests/unit src/seams src/borrowed/rom src/borrowed/h2m src/core)
target_compile_definitions(h2_tests PRIVATE SOL_ALL_SAFETIES_ON=1 SOL_NO_CHECK_NUMBER_PRECISION=1)
target_compile_options(h2_tests PRIVATE -Wno-pragma-once-outside-header)
target_link_libraries(h2_tests PRIVATE h2_test_lua rom_deps sol2 imgui frida_gum sdl2_headers lovely_lib
	"-framework Metal" "-framework QuartzCore" "-framework Foundation" "-framework AppKit")
target_include_directories(h2_tests PRIVATE ${lua522_SOURCE_DIR})
target_precompile_headers(h2_tests PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/src/seams/common.hpp>)
