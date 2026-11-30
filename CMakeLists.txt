cmake_minimum_required(VERSION 3.24)
project(h2macos LANGUAGES C CXX OBJC OBJCXX)

# h2macos builds one dylib that replaces the game's libsdkencryptedappticket.dylib and re-exports the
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

include(cmake/deps.cmake)

# Link stub: an arm64 copy of the original library whose install name points at the renamed file
# next to the proxy. Prefer the renamed original if our proxy is already installed.
set(H2_ORIG_NAME libsdkencryptedappticket.orig.dylib)
set(H2_FW "${H2_GAME_APP}/Contents/Frameworks")
if(EXISTS "${H2_FW}/${H2_ORIG_NAME}")
	set(H2_STUB_SRC "${H2_FW}/${H2_ORIG_NAME}")
else()
	set(H2_STUB_SRC "${H2_FW}/libsdkencryptedappticket.dylib")
endif()
set(H2_STUB ${CMAKE_BINARY_DIR}/link-stub.dylib)
add_custom_command(OUTPUT ${H2_STUB}
	COMMAND lipo "${H2_STUB_SRC}" -thin arm64 -output ${H2_STUB}
	COMMAND install_name_tool -id @loader_path/${H2_ORIG_NAME} ${H2_STUB} 2>/dev/null
	DEPENDS "${H2_STUB_SRC}"
	COMMENT "Making link stub from ${H2_STUB_SRC}")
add_custom_target(link_stub DEPENDS ${H2_STUB})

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
set_source_files_properties(src/core/rom_glue.cpp PROPERTIES COMPILE_DEFINITIONS "H2_GIT_COMMIT=\"${H2_GIT_COMMIT}\"")
target_compile_options(h2rom PRIVATE -Wno-pragma-once-outside-header $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)

add_library(h2macos SHARED
	src/core/loader.c
	src/core/console.c
	src/core/frame.mm
	src/core/render.mm
	src/core/input.mm)
add_dependencies(h2macos link_stub)
set_target_properties(h2macos PROPERTIES
	OUTPUT_NAME sdkencryptedappticket
	PREFIX lib
	INSTALL_NAME_DIR @rpath
	BUILD_WITH_INSTALL_NAME_DIR ON
	LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_include_directories(h2macos PRIVATE src/core)
target_compile_options(h2macos PRIVATE -Wall $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
target_link_libraries(h2macos PRIVATE h2rom h2lua sol2 frida_gum imgui sdl2_headers ${H2_GAME_LUA_LINK_FLAGS}
	"-framework Metal" "-framework QuartzCore" "-framework Foundation" "-framework AppKit" "-framework AVFoundation"
	"-Wl,-reexport_library,${H2_STUB}" -Wl,-dead_strip
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0)
# The game requires a valid (ad-hoc) signature on every loaded dylib.
add_custom_command(TARGET h2macos POST_BUILD
	COMMAND codesign -f -s - $<TARGET_FILE:h2macos>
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
	tests/unit/loader_tests.cpp
	tests/unit/path_tests.cpp
	tests/unit/toml_tests.cpp
	src/core/console.c
	src/borrowed/rom/config/config.cpp
	src/borrowed/rom/file_manager/file.cpp
	src/borrowed/rom/file_manager/file_manager.cpp
	src/borrowed/rom/file_manager/folder.cpp
	src/borrowed/rom/logger/logger.cpp
	src/borrowed/rom/lua/bindings/toml/utilities/utilities.cpp
	src/seams/h2macos/mod_patches.cpp
	src/seams/lua/bindings/memory_known_patterns.cpp
	src/seams/paths/paths.cpp
	src/seams/rom/rom.cpp)
target_include_directories(h2_tests PRIVATE tests/unit src/seams src/borrowed/rom src/borrowed/h2m src/core)
target_compile_definitions(h2_tests PRIVATE SOL_ALL_SAFETIES_ON=1 SOL_NO_CHECK_NUMBER_PRECISION=1)
target_compile_options(h2_tests PRIVATE -Wno-pragma-once-outside-header)
target_link_libraries(h2_tests PRIVATE h2_test_lua rom_deps sol2 imgui frida_gum sdl2_headers
	"-framework Metal" "-framework QuartzCore" "-framework Foundation" "-framework AppKit")
target_include_directories(h2_tests PRIVATE ${lua522_SOURCE_DIR})
target_precompile_headers(h2_tests PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/src/seams/common.hpp>)
