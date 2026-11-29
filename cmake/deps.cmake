# Third-party dependencies. Versions are the target upstream's pins (ADR 0003): ReturnOfModdingBase
# 693360501a cmake_scripts/*.cmake and Hell2Modding a800697 cmake_scripts/*.cmake.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# frida-gum: prebuilt static devkit (ADR for #3; wxWindows Library Licence with linking exception).
FetchContent_Declare(frida_gum
	URL https://github.com/frida/frida/releases/download/17.28.1/frida-gum-devkit-17.28.1-macos-arm64.tar.xz
	DOWNLOAD_EXTRACT_TIMESTAMP ON)

# Dear ImGui v1.90.5 (ReturnOfModdingBase cmake_scripts/imgui.cmake pins 231cbee, the v1.90.5 tag).
FetchContent_Declare(imgui
	GIT_REPOSITORY https://github.com/ocornut/imgui.git
	GIT_TAG 231cbee0fc4f59dbe5b8b853a11b08dc84e57c65)

# SDL 2.32.10 headers only: the game's SDL version. We never link SDL; the game provides it.
FetchContent_Declare(sdl2
	GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
	GIT_TAG release-2.32.10
	GIT_SHALLOW ON)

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
	${imgui_SOURCE_DIR}/backends/imgui_impl_metal.mm)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR})
set_source_files_properties(${imgui_SOURCE_DIR}/backends/imgui_impl_metal.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
target_compile_options(imgui PRIVATE -w)

add_library(sdl2_headers INTERFACE)
target_include_directories(sdl2_headers INTERFACE ${sdl2_SOURCE_DIR}/include)
