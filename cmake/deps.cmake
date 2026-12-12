# Third-party dependencies. Versions are the target upstream's pins (ADR 0003): ReturnOfModdingBase
# 693360501a cmake_scripts/*.cmake and Hell2Modding a800697 cmake_scripts/*.cmake. Use a full commit ID or a
# SHA-256 for each one. Tags can move, so they're only in comments. ./run-tests checks this.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# frida-gum: prebuilt static devkit (ADR for #3; wxWindows Library Licence with linking exception).
FetchContent_Declare(frida_gum
	URL https://github.com/frida/frida/releases/download/17.28.1/frida-gum-devkit-17.28.1-macos-arm64.tar.xz
	URL_HASH SHA256=17c17fa87ab91319a8693ccd873b20db7c8e1d5dda017567150bf5c9021388dd
	DOWNLOAD_EXTRACT_TIMESTAMP ON)

# Dear ImGui v1.90.5 (ReturnOfModdingBase cmake_scripts/imgui.cmake pins 231cbee, the v1.90.5 tag).
FetchContent_Declare(imgui
	GIT_REPOSITORY https://github.com/ocornut/imgui.git
	GIT_TAG 231cbee0fc4f59dbe5b8b853a11b08dc84e57c65)

# SDL 2.32.10 headers only: the game's SDL version. We never link SDL; the game provides it.
FetchContent_Declare(sdl2
	GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
	GIT_TAG 5d249570393f7a37e037abf22cd6012a4cc56a71) # release-2.32.10

FetchContent_MakeAvailable(frida_gum)
FetchContent_Populate(imgui)
FetchContent_GetProperties(sdl2)
if(NOT sdl2_POPULATED)
	FetchContent_Populate(sdl2)
endif()

add_library(frida_gum STATIC IMPORTED GLOBAL)
set_target_properties(frida_gum PROPERTIES
	IMPORTED_LOCATION ${frida_gum_SOURCE_DIR}/libfrida-gum.a
	INTERFACE_INCLUDE_DIRECTORIES ${frida_gum_SOURCE_DIR}
	INTERFACE_LINK_LIBRARIES resolv)

add_library(imgui STATIC
	${imgui_SOURCE_DIR}/imgui.cpp
	${imgui_SOURCE_DIR}/imgui_draw.cpp
	${imgui_SOURCE_DIR}/imgui_tables.cpp
	${imgui_SOURCE_DIR}/imgui_widgets.cpp
	${imgui_SOURCE_DIR}/imgui_demo.cpp
	${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_metal.mm)
# SYSTEM: clang does not show warnings from library headers, so a new warning in our code is easy to see (#84).
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR})
target_include_directories(imgui PUBLIC ${CMAKE_SOURCE_DIR}/src/core)
# Hell2Modding src/gui/imgui_config.hpp turns IM_ASSERT off. A Debug build must not stop the game.
target_compile_definitions(imgui PUBLIC IMGUI_USER_CONFIG="hell2pomegranate_imconfig.h")
set_source_files_properties(${imgui_SOURCE_DIR}/backends/imgui_impl_metal.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
target_compile_options(imgui PRIVATE -w)

add_library(sdl2_headers INTERFACE)
target_include_directories(sdl2_headers INTERFACE ${sdl2_SOURCE_DIR}/include)

# Lua 5.2.2 sources: headers for the game's Lua ABI, and liolib/loslib/loadlib, which the game dead-stripped.
# github.com/lua/lua @ c8e96d6e is the commit ReturnOfModdingBase cmake_scripts/lua.cmake uses as 5.2.2
# (lua.org's tarball host doesn't resolve from every network). We never build Lua's core: the game's is used.
FetchContent_Declare(lua522
	GIT_REPOSITORY https://github.com/lua/lua.git
	GIT_TAG c8e96d6e91dc2e3d5b175cc4cd811398ab35c82d)
FetchContent_GetProperties(lua522)
if(NOT lua522_POPULATED)
	FetchContent_Populate(lua522)
endif()

# sol2 v3.3.0 (ReturnOfModdingBase cmake_scripts/lua.cmake), header-only, with the one-line fix Apple clang 21
# needs (optional<T&>::emplace calls a nonexistent construct()); see patches/sol2-optional-emplace.patch.
FetchContent_Declare(sol2
	GIT_REPOSITORY https://github.com/ThePhD/sol2.git
	GIT_TAG eba86625b707e3c8c99bbfc4624e51f42dc9e561 # v3.3.0
	PATCH_COMMAND ${CMAKE_COMMAND} -DPATCH=${CMAKE_CURRENT_LIST_DIR}/patches/sol2-optional-emplace.patch
		-P ${CMAKE_CURRENT_LIST_DIR}/apply-patch.cmake)
FetchContent_GetProperties(sol2)
if(NOT sol2_POPULATED)
	FetchContent_Populate(sol2)
endif()
add_library(sol2 INTERFACE)
target_include_directories(sol2 INTERFACE ${sol2_SOURCE_DIR}/include)

# Libraries behind the borrowed ReturnOfModdingBase code, at its pins (cmake_scripts/*.cmake @ 693360501a).
# patches/asynclogger-flush.patch (#128): FlushQueue and the worker never run the sinks at the same time, FlushQueue never
# waits for a new message, and Destroy cannot wait forever.
FetchContent_Declare(asynclogger GIT_REPOSITORY https://github.com/xiaoxiao921/AsyncLogger.git
	GIT_TAG 6a52a826cd5f615beed167aa097baa0533c122b6
	PATCH_COMMAND ${CMAKE_COMMAND} -DPATCH=${CMAKE_CURRENT_LIST_DIR}/patches/asynclogger-flush.patch
		-P ${CMAKE_CURRENT_LIST_DIR}/apply-patch.cmake)
FetchContent_Declare(nlohmann_json GIT_REPOSITORY https://github.com/nlohmann/json.git
	GIT_TAG 9f40a7b454befb6e836b493b41df9e64c7a6fd63)
FetchContent_Declare(cpp_semver GIT_REPOSITORY https://github.com/z4kn4fein/cpp-semver.git
	GIT_TAG 4ec4ef214f6ecb2782ccc1f04e775902de7cad82) # v0.3.2
FetchContent_Declare(tomlplusplus GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
	GIT_TAG 30172438cee64926dc41fdd9c11fb3ba5b2ba9de) # v3.4.0
FetchContent_Declare(unordered_dense GIT_REPOSITORY https://github.com/martinus/unordered_dense.git
	GIT_TAG 73f3cbb237e84d483afafc743f1f14ec53e12314)
foreach(dep nlohmann_json cpp_semver tomlplusplus unordered_dense asynclogger)
	FetchContent_GetProperties(${dep})
	if(NOT ${dep}_POPULATED)
		FetchContent_Populate(${dep})
	endif()
endforeach()

add_library(rom_deps INTERFACE)
# SYSTEM: see the imgui include above (#84).
target_include_directories(rom_deps SYSTEM INTERFACE
	${nlohmann_json_SOURCE_DIR}/single_include
	${cpp_semver_SOURCE_DIR}/include
	${tomlplusplus_SOURCE_DIR}
	${unordered_dense_SOURCE_DIR}/include)
add_subdirectory(${asynclogger_SOURCE_DIR} ${CMAKE_BINARY_DIR}/_deps/asynclogger-build EXCLUDE_FROM_ALL)
set_property(TARGET AsyncLogger PROPERTY CXX_STANDARD 23)
target_compile_options(AsyncLogger PRIVATE -w)
target_link_libraries(rom_deps INTERFACE AsyncLogger)

# LPeg 1.1.0 at Hell2Modding's pin (cmake_scripts/lpeg.cmake @ a800697); SJSON does require("lpeg"). MIT.
FetchContent_Declare(lpeg GIT_REPOSITORY https://github.com/xiaoxiao921/lpeg-1.1.0.git
	GIT_TAG 27fb17657b9529cd430f99fc21318183f53c1741)
FetchContent_GetProperties(lpeg)
if(NOT lpeg_POPULATED)
	FetchContent_Populate(lpeg)
endif()

# LuaSocket at Hell2Modding's pin (cmake_scripts/luasocket.cmake @ a800697), MIT. Built into h2lua with usocket.c in
# place of upstream's wsocket.c (#25).
FetchContent_Declare(luasocket GIT_REPOSITORY https://github.com/xiaoxiao921/luasocket.git
	GIT_TAG e86e864dc585b65f86769d51a8ed4cc804429040)
FetchContent_GetProperties(luasocket)
if(NOT luasocket_POPULATED)
	FetchContent_Populate(luasocket)
endif()

# lovely-lib at Hell2Modding's pin (cmake_scripts/lovely.cmake @ a800697), MIT. Rust: built with cargo (stable; the
# crate pins nightly, which it doesn't need) as an arm64 static library. Two-line patch for macOS (#8):
# patches/lovely-lib-macos.patch. Output goes to build/lovely-target. No MACOSX_DEPLOYMENT_TARGET: with it set, rustc
# cannot load its proc-macro dylibs; Rust's default arm64 target (macOS 11.0) is below ours anyway.
FetchContent_Declare(lovely_lib GIT_REPOSITORY https://github.com/xiaoxiao921/lovely-lib.git
	GIT_TAG 19f5a98430bd09a6a0e337cd9e62d189b9c43f6a
	PATCH_COMMAND ${CMAKE_COMMAND} -DPATCH=${CMAKE_CURRENT_LIST_DIR}/patches/lovely-lib-macos.patch
		-P ${CMAKE_CURRENT_LIST_DIR}/apply-patch.cmake)
FetchContent_GetProperties(lovely_lib)
if(NOT lovely_lib_POPULATED)
	FetchContent_Populate(lovely_lib)
endif()
find_program(CARGO cargo HINTS $ENV{HOME}/.cargo/bin REQUIRED)
find_program(RUSTC rustc HINTS $ENV{HOME}/.cargo/bin REQUIRED)
# The toolchain's name can stay the same when its version changes, so check-tools.cmake checks the version and commit.
set(H2_RUST_TOOLCHAIN stable CACHE STRING "The rustup toolchain. A release needs the version in release-tools.cmake")
# Keep private folder names out of the library. Crates from crates.io are checked against Cargo.lock (--locked).
if(DEFINED ENV{CARGO_HOME})
	set(H2_CARGO_HOME "$ENV{CARGO_HOME}")
else()
	set(H2_CARGO_HOME "$ENV{HOME}/.cargo")
endif()
set(H2_RUST_FLAGS "")
foreach(pair "${lovely_lib_SOURCE_DIR}=lovely-lib" "${CMAKE_BINARY_DIR}=build" "${CMAKE_SOURCE_DIR}=Hell2Pomegranate" "${H2_CARGO_HOME}=cargo" "$ENV{HOME}=home")
	# Cargo separates these with this character, so folder names can have spaces.
	string(ASCII 31 separator)
	if(H2_RUST_FLAGS)
		string(APPEND H2_RUST_FLAGS "${separator}")
	endif()
	string(APPEND H2_RUST_FLAGS "--remap-path-prefix=${pair}")
endforeach()
set(LOVELY_TARGET_DIR ${CMAKE_BINARY_DIR}/lovely-target)
set(LOVELY_LIB ${LOVELY_TARGET_DIR}/aarch64-apple-darwin/release/liblovely_lib.a)
file(GLOB_RECURSE LOVELY_SOURCES CONFIGURE_DEPENDS ${lovely_lib_SOURCE_DIR}/crates/*.rs ${lovely_lib_SOURCE_DIR}/crates/*.toml)
add_custom_command(OUTPUT ${LOVELY_LIB}
	COMMAND ${CMAKE_COMMAND} -E env RUSTUP_TOOLCHAIN=${H2_RUST_TOOLCHAIN}
		--unset=RUSTFLAGS "CARGO_ENCODED_RUSTFLAGS=${H2_RUST_FLAGS}"
		CARGO_TARGET_DIR=${LOVELY_TARGET_DIR}
		${CARGO} build --release --locked --target aarch64-apple-darwin -p lovely-lib
	WORKING_DIRECTORY ${lovely_lib_SOURCE_DIR}
	DEPENDS ${LOVELY_SOURCES} ${lovely_lib_SOURCE_DIR}/Cargo.lock
	COMMENT "Building lovely-lib (cargo)"
	VERBATIM)
add_custom_target(lovely_build DEPENDS ${LOVELY_LIB})
add_library(lovely_lib STATIC IMPORTED GLOBAL)
set_target_properties(lovely_lib PROPERTIES IMPORTED_LOCATION ${LOVELY_LIB} INTERFACE_LINK_LIBRARIES iconv)
add_dependencies(lovely_lib lovely_build)
