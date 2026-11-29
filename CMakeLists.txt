cmake_minimum_required(VERSION 3.24)
project(h2macos LANGUAGES C CXX OBJC OBJCXX)

# h2macos builds one dylib that replaces the game's libsdkencryptedappticket.dylib and re-exports the
# renamed original (ADR 0001). Apple Silicon only; the game's own minimum is macOS 11 (ADR 0003).
set(CMAKE_OSX_ARCHITECTURES arm64)
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0)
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
	${lua522_SOURCE_DIR}/loadlib.c)
target_include_directories(h2lua PUBLIC ${lua522_SOURCE_DIR})
target_compile_definitions(h2lua PUBLIC LUA_USE_MACOSX)
target_compile_options(h2lua PRIVATE -w)

add_library(h2macos SHARED
	src/core/loader.c
	src/core/frame.mm
	src/core/render.mm
	src/core/input.mm
	src/core/lua_boot.cpp)
add_dependencies(h2macos link_stub)
set_target_properties(h2macos PROPERTIES
	OUTPUT_NAME sdkencryptedappticket
	PREFIX lib
	INSTALL_NAME_DIR @rpath
	BUILD_WITH_INSTALL_NAME_DIR ON
	LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_include_directories(h2macos PRIVATE src/core)
target_compile_options(h2macos PRIVATE -Wall $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
target_link_libraries(h2macos PRIVATE h2lua sol2 frida_gum imgui sdl2_headers ${H2_GAME_LUA_LINK_FLAGS}
	"-framework Metal" "-framework QuartzCore" "-framework Foundation" "-framework AppKit"
	"-Wl,-reexport_library,${H2_STUB}" -Wl,-dead_strip
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0)
# The game requires a valid (ad-hoc) signature on every loaded dylib.
add_custom_command(TARGET h2macos POST_BUILD
	COMMAND codesign -f -s - $<TARGET_FILE:h2macos>
	COMMENT "Ad-hoc signing")
