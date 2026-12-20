# CMakeList.txt : Top-level CMake project file, do global configuration
# and include sub-projects here.
#

cmake_minimum_required (VERSION 3.15)

project (ProjectAlice LANGUAGES CXX C)
set(CMAKE_CXX_STANDARD 20 CACHE STRING "The C++ standard to use")
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Turn on compile_commands.json export for wider editor/IDE support.
# This option is ignored on anything but Unix makefiles/Ninja.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(CTest)

add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")

list(APPEND ALICE_CORE_SOURCES_LIST
	"src/main.cpp"
	"src/map/map_state.cpp"
	"src/map/map_data_loading.cpp"
	"src/map/map_borders.cpp"
	"src/map/map.cpp"
	"src/graphics/xac.cpp"
	# texture.cpp must remain a standalone translation unit so the MSVC
	# per-file ICE/PCH workaround below can apply to both game targets.
	"src/graphics/texture.cpp"
)

list(APPEND ALICE_INCREMENTAL_SOURCES_LIST
	${ALICE_CORE_SOURCES_LIST}
	"src/ai/ai.cpp"
	"src/common_types/blake2.cpp"
	"src/common_types/date_interface.cpp"
	"src/common_types/prng.cpp"
	"src/culture/culture.cpp"
	"src/culture/politics.cpp"
	"src/culture/rebels.cpp"
	"src/economy/demographics.cpp"
	"src/economy/economy.cpp"
	"src/gamestate/commands.cpp"
	"src/gamestate/diplomatic_messages.cpp"
	"src/gamestate/modifiers.cpp"
	"src/gamestate/notifications.cpp"
	"src/gamestate/serialization.cpp"
	"src/graphics/opengl_wrapper.cpp"
	"src/gui/gui_common_elements.cpp"
	"src/gui/gui_effect_tooltips.cpp"
	"src/gui/widgets/table.cpp"
	"src/gui/gui_graphics.cpp"
	"src/gui/gui_leader_select.cpp"
	"src/gui/gui_leader_tooltip.cpp"
	"src/gui/gui_modifier_tooltips.cpp"
	"src/gui/gui_province_window.cpp"
	"src/gui/gui_trigger_tooltips.cpp"
	"src/gui/gui_error_window.cpp"
	"src/gui/map_tooltip.cpp"
	"src/gui/topbar_subwindows/gui_population_window.cpp"
	"src/gui/topbar_subwindows/gui_production_window.cpp"
	"src/gui/topbar_subwindows/gui_technology_window.cpp"
	"src/gui/topbar_subwindows/gui_budget_window.cpp"
	"src/gui/unit_tooltip.cpp"
	"src/map/map_modes.cpp"
	"src/military/military.cpp"
	"src/nations/nations.cpp"
	"src/network/network.cpp"
	"src/network/null_slots.cpp"
	"src/gui/gui_startup_multiplayer.cpp"
	"src/parsing/float_from_chars.cpp"
	"src/parsing/parsers.cpp"
	"src/platform_specific.cpp"
	"src/provinces/province.cpp"
	"src/scripting/effects.cpp"
	"src/scripting/events.cpp"
	"src/scripting/triggers.cpp"
	"src/scripting/fif_triggers.cpp"
	"src/text/bmfont.cpp"
	"src/text/fonts.cpp"
	"src/text/text.cpp"
	"src/zstd/zstd.cpp"
	"src/network/pcp.cpp"
	"src/gamestate/game_scene.cpp"
)

if(WIN32)
add_executable(Alice WIN32
	${ALICE_CORE_SOURCES_LIST}
	"src/alice.rc"
	"src/game_version.rc"
	${ASSET_FILES})
add_executable(AliceIncremental WIN32
	${ALICE_INCREMENTAL_SOURCES_LIST}
	"src/alice.rc"
	"src/game_version.rc"
	${ASSET_FILES})
else()
add_executable(Alice WIN32
	${ALICE_CORE_SOURCES_LIST}
	${ASSET_FILES})
add_executable(AliceIncremental WIN32
	${ALICE_INCREMENTAL_SOURCES_LIST}
	${ASSET_FILES})
endif()

target_compile_definitions(AliceIncremental PRIVATE INCREMENTAL=1)

if(NOT WIN32)
	add_compile_definitions(PREFER_ONE_TBB)
endif()

# Include sub-projects.
add_subdirectory(dependencies)
add_subdirectory(ParserGenerator)
add_subdirectory(FifInterfaceGenerator)

add_library(AliceCommon INTERFACE)
# Script triggers and effects nest (scopes, scripted triggers, AND/OR/NOT), and mods may nest them deeper than the base
# game: every thread (the simulation, the parallel AI passes) gets 16 MB of stack address space instead of 1 MB.
if(MSVC)
	target_link_options(AliceCommon INTERFACE /STACK:16777216)
endif()
target_compile_definitions(AliceCommon INTERFACE "PROJECT_ROOT=\"${PROJECT_SOURCE_DIR}\"")
if(WIN32)
	# string(REPLACE "/GR" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
	# string(REPLACE "/W3" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
	# string(REPLACE "/MDd" "" CMAKE_CXX_FLAGS_DEBUG ${CMAKE_CXX_FLAGS_DEBUG})
	# string(REPLACE "/MD" "" CMAKE_CXX_FLAGS_RELEASE ${CMAKE_CXX_FLAGS_RELEASE})
	# string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
	# string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
	# string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG ${CMAKE_CXX_FLAGS_DEBUG})

	# To build Non-AVX version : change all "/arch:AVX2" to "/d2archSSE42"
	# -march=nehalem for clang release
	set(CMAKE_CXX_FLAGS "")
	set(CMAKE_CXX_FLAGS_DEBUG "")
	set(CMAKE_CXX_FLAGS_RELEASE "")
	if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
		if(OPTIMIZE_MODE STREQUAL "On")
			message(STATUS "Optimizing with PGO data")
			target_compile_options(AliceCommon INTERFACE
				/bigobj /wd4100 /wd4189 /wd4065 /wd4201 /wd4324 /GR- /W4 /permissive- /WX /arch:AVX2 /GF /w34388 /w34389 -Wno-unused-macros -Wno-zero-length-array -Wno-switch-default -Wno-reserved-identifier -Wno-unused-parameter -Wno-unused-variable -Wno-unused-private-field /Z7 -Wno-invalid-offsetof -Wno-deprecated-volatile -Wno-missing-prototypes -Wno-reserved-identifier -Wno-implicit-int-float-conversion -Wno-unsafe-buffer-usage -Wno-float-equal -Wno-shadow-field-in-constructor -Wno-gnu-anonymous-struct -Wno-nested-anon-types -Wno-double-promotion -Wno-shadow-uncaptured-local -Wno-nonportable-system-include-path -Wno-format-nonliteral -Wno-shorten-64-to-32 -Wno-ctad-maybe-unsupported -Wno-implicit-int-conversion -Wno-disabled-macro-expansion -Wno-comma -Wno-cast-function-type-strict -Wno-cast-function-type -Wno-invalid-offsetof -Wno-microsoft-cast -Wno-reserved-identifier /DNDEBUG /wd4530 /MT /O2 /Oi /sdl- /GS- /Gy /Gw /Zc:inline -Wno-profile-instr-missing -Wno-profile-instr-out-of-date -fprofile-instr-use=code.profdata)
			target_link_options(AliceCommon INTERFACE /OPT:REF /OPT:ICF /LTCG -fprofile-instr-use=code.profdata)
		elseif(PROFILE_MODE STREQUAL "On")
			message(STATUS "Compiling for PGO instrumentation")
			target_compile_options(AliceCommon INTERFACE
				/bigobj /wd4100 /wd4189 /wd4065 /wd4201 /wd4324 /GR- /W4 /permissive- /WX /arch:AVX2 /GF /w34388 /w34389 -Wno-unused-macros -Wno-zero-length-array -Wno-switch-default -Wno-reserved-identifier -Wno-unused-parameter -Wno-unused-variable -Wno-unused-private-field /Z7 -Wno-invalid-offsetof -Wno-deprecated-volatile -Wno-missing-prototypes -Wno-reserved-identifier -Wno-implicit-int-float-conversion -Wno-unsafe-buffer-usage -Wno-float-equal -Wno-shadow-field-in-constructor -Wno-gnu-anonymous-struct -Wno-nested-anon-types -Wno-double-promotion -Wno-shadow-uncaptured-local -Wno-nonportable-system-include-path -Wno-format-nonliteral -Wno-shorten-64-to-32 -Wno-ctad-maybe-unsupported -Wno-implicit-int-conversion -Wno-disabled-macro-expansion -Wno-comma -Wno-cast-function-type-strict -Wno-cast-function-type -Wno-invalid-offsetof -Wno-microsoft-cast -Wno-reserved-identifier /DNDEBUG /wd4530 /MT /O2 /Oi /sdl- /GS- /Gy /Gw /Zc:inline -fprofile-instr-generate)
			target_link_options(AliceCommon INTERFACE /DEBUG:FULL /OPT:REF /OPT:ICF /LTCG -fprofile-instr-generate)
		else()
			target_compile_options(AliceCommon INTERFACE
											/bigobj /wd4100 /wd4189 /wd4065 /wd4201 /wd4324 /GR- /W4 /permissive- /WX /GF /w34388 /w34389 -Wno-unused-macros -Wno-unused-parameter -Wno-unused-variable -Wno-unused-private-field /Z7 -Wno-invalid-offsetof -Wno-deprecated-volatile -Wno-missing-prototypes -Wno-reserved-identifier -Wno-implicit-int-float-conversion -Wno-unsafe-buffer-usage -Wno-float-equal -Wno-shadow-field-in-constructor -Wno-gnu-anonymous-struct -Wno-nested-anon-types -Wno-double-promotion -Wno-shadow-uncaptured-local -Wno-nonportable-system-include-path -Wno-format-nonliteral -Wno-shorten-64-to-32 -Wno-ctad-maybe-unsupported -Wno-implicit-int-conversion -Wno-disabled-macro-expansion -Wno-comma -Wno-cast-function-type-strict -Wno-cast-function-type -Wno-invalid-offsetof -Wno-switch-default -Wno-zero-length-array -Wno-microsoft-cast -Wno-reserved-identifier /arch:AVX2
				$<$<CONFIG:Debug>:			/RTC1 /EHsc /MTd /Od>
				$<$<NOT:$<CONFIG:Debug>>: 	/DNDEBUG /wd4530 /MT /O2 /Oi /sdl- /GS- /Gy /Gw /Zc:inline>)
			target_link_options(AliceCommon INTERFACE
				$<$<CONFIG:Debug>: 			/DEBUG:FULL >
				$<$<NOT:$<CONFIG:Debug>>: 	/OPT:REF /OPT:ICF /LTCG>)
		endif()
	else()
		set_target_properties(AliceCommon PROPERTIES RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_CURRENT_BINARY_DIR})

		if(OPTIMIZE_MODE STREQUAL "On")
			message(STATUS "Optimizing with PGO data")
			target_compile_options(AliceCommon INTERFACE
				/bigobj /wd4100 /wd4189 /wd4065 /wd4201 /wd4324 /wd4723 /GR- /W4 /permissive- /Zc:preprocessor /WX /d2archSSE42 /GF /w34388 /w34389 /DNDEBUG /wd4530 /MT /O2 /Oi /GL /sdl- /GS- /Gy /Gw /Zc:preprocessor /Zc:inline)
			target_link_options(AliceCommon INTERFACE /OPT:REF /OPT:ICF /LTCG /USEPROFILE)
		elseif(PROFILE_MODE STREQUAL "On")
			message(STATUS "Compiling for PGO instrumentation")
			target_compile_options(AliceCommon INTERFACE
				/bigobj /wd4100 /wd4189 /wd4065 /wd4201 /wd4324 /wd4723 /GR- /W4 /permissive- /Zc:preprocessor /WX /d2archSSE42 /GF /w34388 /w34389 /Z7 /DNDEBUG /wd4530 /MT /O2 /Oi /GL /sdl- /GS- /Gy /Gw /Zc:preprocessor /Zc:inline)
			target_link_options(AliceCommon INTERFACE /DEBUG:FULL /OPT:REF /OPT:ICF /LTCG /GENPROFILE)
		else()
			message(STATUS "Normal, not PGO, build")
			target_compile_options(AliceCommon INTERFACE
				/bigobj /wd4100 /wd4189 /wd4065 /wd4201 /wd4324 /GR- /W4 /permissive- /Zc:preprocessor /WX /d2archSSE42 /GF /w34388 /w34389 /Z7
				  $<$<CONFIG:Debug>: /EHsc /MTd /RTC1 /Od>
# for faster debug builds, replace /RTC1 /Od with /O1 -- should be able to use /Ox, but for some reason that crashes ZSTD
				  $<$<NOT:$<CONFIG:Debug>>: 	/DNDEBUG /wd4530 /MT /O2 /Oi /GL /sdl- /GS- /Gy /Gw /Zc:preprocessor /Zc:inline>)
			target_link_options(AliceCommon INTERFACE
				$<$<CONFIG:Debug>: 			/DEBUG:FULL >
				$<$<NOT:$<CONFIG:Debug>>: 	/DEBUG:FULL /OPT:REF /OPT:ICF /LTCG>)
		endif()
	endif()
else() # GCC or CLANG
	# See for FMA support: https://stackoverflow.com/questions/21001388/fma3-in-gcc-how-to-enable
	if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
		target_compile_options(AliceCommon INTERFACE
			-Wall -Wextra -Wpedantic -Werror -Wno-unused-parameter -Wno-unused-variable -Wno-switch -Wdangling-else -Wno-unused-private-field -Wno-invalid-offsetof -Wno-unused-but-set-variable -Wno-microsoft-cast -std=c++20
			$<$<CONFIG:Debug>:			-mfpmath=sse -mavx2 -mfma -g -pipe>
			$<$<NOT:$<CONFIG:Debug>>: 	-mfpmath=sse -mavx2 -mfma -O3 -pipe -fno-rtti -DNDEBUG>)
	else()
		target_compile_options(AliceCommon INTERFACE
										# -Wall -Wextra -Wpedantic -Werror -Wno-unused-parameter -Wno-unused-variable -Wno-switch -Wno-unused-private-field -Wno-unused-but-set-variable -Wno-parentheses
			$<$<CONFIG:Debug>:			-mfpmath=sse -mavx2 -mfma -g -pipe>
			$<$<NOT:$<CONFIG:Debug>>: 	-mfpmath=sse -mavx2 -mfma -O3 -pipe -fno-rtti -DNDEBUG>)
	endif()
endif()
target_link_libraries(AliceCommon INTERFACE dependency_DataContainer)
target_link_libraries(AliceCommon INTERFACE libglew_static)
target_link_libraries(AliceCommon INTERFACE stb_image)
target_link_libraries(AliceCommon INTERFACE freetype)
target_link_libraries(AliceCommon INTERFACE harfbuzz)
target_link_libraries(AliceCommon INTERFACE glm)
if (WIN32)
	# The Windows SDK supplies its ICU C API via icu.lib.  text.cpp/fonts.cpp
	# include <icu.h> on this platform, so this must be part of the common link
	# closure for both Alice and tests_project.
	target_link_libraries(AliceCommon INTERFACE icu)
	target_link_libraries(AliceCommon INTERFACE ws2_32)
	target_link_libraries(AliceCommon INTERFACE wsock32)
	target_link_libraries(AliceCommon INTERFACE comctl32)
else()
	target_link_libraries(AliceCommon INTERFACE dependency_tbb)
	target_link_libraries(AliceCommon INTERFACE glfw)
	target_link_libraries(AliceCommon INTERFACE miniaudio)
	target_link_libraries(AliceCommon INTERFACE dependency_icu)
endif()
target_include_directories(AliceCommon INTERFACE
	${PROJECT_SOURCE_DIR}/src
	${PROJECT_SOURCE_DIR}/src/ai
	${PROJECT_SOURCE_DIR}/src/extension
	${PROJECT_SOURCE_DIR}/src/common_types
	${PROJECT_SOURCE_DIR}/src/filesystem
	${PROJECT_SOURCE_DIR}/src/gamestate
	${PROJECT_SOURCE_DIR}/src/gui
	${PROJECT_SOURCE_DIR}/src/gui/topbar_subwindows
	${PROJECT_SOURCE_DIR}/src/gui/topbar_subwindows/diplomacy_subwindows
	${PROJECT_SOURCE_DIR}/src/gui/topbar_subwindows/production_subwindows
	${PROJECT_SOURCE_DIR}/src/gui/topbar_subwindows/politics_subwindows
	${PROJECT_SOURCE_DIR}/src/gui/topbar_subwindows/military_subwindows
	${PROJECT_SOURCE_DIR}/src/graphics
	${PROJECT_SOURCE_DIR}/src/parsing
	${PROJECT_SOURCE_DIR}/src/window
	${PROJECT_SOURCE_DIR}/src/text
	${PROJECT_SOURCE_DIR}/src/sound
	${PROJECT_SOURCE_DIR}/src/map
	${PROJECT_SOURCE_DIR}/src/network
	${PROJECT_SOURCE_DIR}/src/nations
	${PROJECT_SOURCE_DIR}/src/provinces
	${PROJECT_SOURCE_DIR}/src/economy
	${PROJECT_SOURCE_DIR}/src/culture
	${PROJECT_SOURCE_DIR}/src/military
	${PROJECT_SOURCE_DIR}/src/scripting
	${PROJECT_SOURCE_DIR}/src/zstd
	"${glew_SOURCE_DIR}/include/GL"
	"ankerl")

target_link_libraries(Alice PRIVATE AliceCommon)
target_link_libraries(AliceIncremental PRIVATE AliceCommon)

if (WIN32)
	target_link_libraries(Alice PRIVATE ${PROJECT_SOURCE_DIR}/libs/LLVM-C.lib)
	# a dedicated server never uses these, and Wine does not have all of them
	if(MSVC)
		target_link_libraries(Alice PRIVATE delayimp)
		target_link_options(Alice PRIVATE /DELAYLOAD:LLVM-C.dll /DELAYLOAD:icu.dll /DELAYLOAD:OPENGL32.dll)
	endif()
	target_link_libraries(AliceIncremental PRIVATE ${PROJECT_SOURCE_DIR}/libs/LLVM-C.lib)
	# LLVM-C is deliberately shipped with the project rather than installed in
	# PATH.  Stage its runtime beside every executable which uses the scripting
	# backend, including the CTest binary.  Without this, Catch cannot launch
	# tests for discovery on a clean Windows machine (0xc0000135).
	set(ALICE_LLVM_RUNTIME "${PROJECT_SOURCE_DIR}/libs/LLVM-C.dll")
	foreach(alice_runtime_target Alice AliceIncremental tests_project)
		if(TARGET ${alice_runtime_target})
			add_custom_command(TARGET ${alice_runtime_target} POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_if_different
					"${ALICE_LLVM_RUNTIME}"
					"$<TARGET_FILE_DIR:${alice_runtime_target}>"
				VERBATIM)
		endif()
	endforeach()
endif()

# System headers
target_precompile_headers(Alice
	PRIVATE <stddef.h>
	PRIVATE <stdint.h>
	PRIVATE <assert.h>
	PRIVATE <stdarg.h>
	PRIVATE <stdlib.h>
	PRIVATE <math.h>
	PRIVATE <signal.h>
	PRIVATE <ctype.h>
)
target_precompile_headers(AliceIncremental
	PRIVATE <stddef.h>
	PRIVATE <stdint.h>
	PRIVATE <assert.h>
	PRIVATE <stdarg.h>
	PRIVATE <stdlib.h>
	PRIVATE <math.h>
	PRIVATE <signal.h>
	PRIVATE <ctype.h>
)
# Standard C++ library headers
target_precompile_headers(Alice
	PRIVATE <vector>
	PRIVATE <array>
	PRIVATE <optional>
	PRIVATE <memory>
	PRIVATE <variant>
	PRIVATE <string>
	PRIVATE <string_view>
	PRIVATE <charconv>
	PRIVATE <algorithm>
	PRIVATE <iterator>
	PRIVATE <functional>
	PRIVATE <atomic>
	PRIVATE <chrono>
	PRIVATE <tuple>
	PRIVATE <type_traits>
	PRIVATE <new>
	PRIVATE <limits>
	PRIVATE <iterator>
)
target_precompile_headers(AliceIncremental
	PRIVATE <vector>
	PRIVATE <array>
	PRIVATE <optional>
	PRIVATE <memory>
	PRIVATE <variant>
	PRIVATE <string>
	PRIVATE <string_view>
	PRIVATE <charconv>
	PRIVATE <algorithm>
	PRIVATE <iterator>
	PRIVATE <functional>
	PRIVATE <atomic>
	PRIVATE <chrono>
	PRIVATE <tuple>
	PRIVATE <type_traits>
	PRIVATE <new>
	PRIVATE <limits>
	PRIVATE <iterator>
)
# Aliases for C library
target_precompile_headers(Alice
	PRIVATE <cstdlib>
	PRIVATE <cstddef>
	PRIVATE <cstdint>
	PRIVATE <cassert>
	PRIVATE <cstdarg>
	PRIVATE <cmath>
)
target_precompile_headers(AliceIncremental
	PRIVATE <cstdlib>
	PRIVATE <cstddef>
	PRIVATE <cstdint>
	PRIVATE <cassert>
	PRIVATE <cstdarg>
	PRIVATE <cmath>
)
# Alice provided headers
target_precompile_headers(Alice
	PRIVATE [["simple_fs.hpp"]]
	PRIVATE [["constants.hpp"]]
	PRIVATE [["unordered_dense.h"]]
	PRIVATE [["dcon_generated.hpp"]]
	PRIVATE [["container_types.hpp"]]
	PRIVATE [["parsers_declarations.hpp"]]
	PRIVATE [["cyto_any.hpp"]]
	PRIVATE [["date_interface.hpp"]]
	PRIVATE [["stb_image.h"]]
)
target_precompile_headers(AliceIncremental
	PRIVATE [["simple_fs.hpp"]]
	PRIVATE [["constants.hpp"]]
	PRIVATE [["unordered_dense.h"]]
	PRIVATE [["dcon_generated.hpp"]]
	PRIVATE [["container_types.hpp"]]
	PRIVATE [["parsers_declarations.hpp"]]
	PRIVATE [["cyto_any.hpp"]]
	PRIVATE [["date_interface.hpp"]]
	PRIVATE [["stb_image.h"]]
)

target_precompile_headers(AliceIncremental
	PRIVATE [["system_state.hpp"]]
	)

if(WIN32)
else()
	target_precompile_headers(Alice
		PRIVATE [["miniaudio.h"]])
	target_precompile_headers(AliceIncremental
		PRIVATE [["miniaudio.h"]])
endif()

# GENERATE CONTAINER
set(CONTAINER_PATH ${PROJECT_SOURCE_DIR}/src/gamestate/dcon_generated)

# The command to build the generated file
add_custom_command(
	OUTPUT ${CONTAINER_PATH}.hpp
	COMMAND DCONGENERATOR ${CONTAINER_PATH}.txt
	DEPENDS ${CONTAINER_PATH}.txt
	VERBATIM)

add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/gamestate/fif_dcon_generated.hpp
	COMMAND DCONINTERFACEGEN ${CONTAINER_PATH}.txt
	DEPENDS ${CONTAINER_PATH}.txt
	VERBATIM)

# Sets a dependency on the generated file
add_custom_target(GENERATE_CONTAINER DEPENDS ${CONTAINER_PATH}.hpp)
add_dependencies(Alice GENERATE_CONTAINER ParserGenerator)
add_dependencies(AliceIncremental GENERATE_CONTAINER ParserGenerator)

add_custom_target(GENERATE_CONTAINERIFACE DEPENDS ${PROJECT_SOURCE_DIR}/src/gamestate/fif_dcon_generated.hpp)
add_dependencies(Alice GENERATE_CONTAINERIFACE)
add_dependencies(AliceIncremental GENERATE_CONTAINERIFACE)

# The command to build the generated parsers file
add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/parsing/parser_defs_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/parsing/parser_defs.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/parsing/parser_defs.txt
	VERBATIM)

add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/parsing/tutorial_parser_defs_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/parsing/tutorial_parser_defs.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/parsing/tutorial_parser_defs.txt
	VERBATIM)

add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/parsing/gui_parser_defs_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/parsing/gui_parser_defs.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/parsing/gui_parser_defs.txt
	VERBATIM)

add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/parsing/save_parser_defs_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/parsing/save_parser_defs.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/parsing/save_parser_defs.txt
	VERBATIM)

add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/parsing/news_parser_defs_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/parsing/news_parser_defs.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/parsing/news_parser_defs.txt
	VERBATIM)

add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/parsing/effect_parser_defs_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/parsing/effect_parser_defs.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/parsing/effect_parser_defs.txt
	VERBATIM)

add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/src/parsing/trigger_parser_defs_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/parsing/trigger_parser_defs.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/parsing/trigger_parser_defs.txt
	VERBATIM)

add_custom_command(
  OUTPUT ${PROJECT_SOURCE_DIR}/src/text/font_defs_generated.hpp
  COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/text/font_defs.txt
  DEPENDS ${PROJECT_SOURCE_DIR}/src/text/font_defs.txt
  VERBATIM)

add_custom_command(
  OUTPUT ${PROJECT_SOURCE_DIR}/src/text/bmfont_defs_generated.hpp
  COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/src/text/bmfont_defs.txt
  DEPENDS ${PROJECT_SOURCE_DIR}/src/text/bmfont_defs.txt
  VERBATIM)

# Sets a dependency on the generated file
add_custom_target(GENERATE_PARSERS DEPENDS
	${PROJECT_SOURCE_DIR}/src/parsing/parser_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/parsing/save_parser_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/parsing/tutorial_parser_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/parsing/gui_parser_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/parsing/news_parser_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/parsing/effect_parser_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/parsing/trigger_parser_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/text/bmfont_defs_generated.hpp
	${PROJECT_SOURCE_DIR}/src/text/font_defs_generated.hpp)
add_dependencies(Alice GENERATE_PARSERS)
add_dependencies(AliceIncremental GENERATE_PARSERS)

if (BUILD_TESTING)
    enable_testing()
	add_subdirectory(tests)
endif()

add_subdirectory(SaveEditor)
if(WIN32)
	add_subdirectory(DbgAlice)
	add_subdirectory(Launcher)
endif()

# Installation
if(NOT WIN32)
    install(FILES ${PROJECT_SOURCE_DIR}/src/alice.desktop DESTINATION /usr/share/applications)
    install(FILES ${PROJECT_SOURCE_DIR}/src/alice.png DESTINATION /usr/share/icons/hicolor/128x128/apps)
endif()


# -----------------------------------------------------------------------------
# Rust migration. All experimental runtime features link a single static FFI
# archive built from the Cargo workspace. This avoids duplicate Rust runtimes
# and makes lexer + country tooling selectable together.
# -----------------------------------------------------------------------------
option(ALICE_USE_RUST_LEXER "Replace the native script tokenizer with Rust" ON)
option(ALICE_RUST_DATA_SHADOW "Audit countries.txt with Rust after native C++ loading" OFF)
option(ALICE_USE_RUST_COUNTRY_LOADER "Use Rust for the countries.txt registry phase" ON)
option(ALICE_USE_RUST_COUNTRY_DEFINITION_LOADER "Use Rust for outer common/countries file parsing" ON)
option(ALICE_USE_RUST_COUNTRY_HISTORY_LOADER "Use Rust for outer history/countries file traversal" ON)
option(ALICE_USE_RUST_PROVINCE_HISTORY_LOADER "Use Rust for outer history/provinces text file traversal" ON)
option(ALICE_USE_RUST_POP_HISTORY_LOADER "Use Rust for outer history/pops text file traversal" ON)
option(ALICE_USE_RUST_OOB_LOADER "Use Rust for outer history/units OOB file traversal" ON)

if(ALICE_USE_RUST_LEXER OR ALICE_RUST_DATA_SHADOW OR ALICE_USE_RUST_COUNTRY_LOADER OR ALICE_USE_RUST_COUNTRY_DEFINITION_LOADER OR ALICE_USE_RUST_COUNTRY_HISTORY_LOADER OR ALICE_USE_RUST_PROVINCE_HISTORY_LOADER OR ALICE_USE_RUST_POP_HISTORY_LOADER OR ALICE_USE_RUST_OOB_LOADER)
    find_program(ALICE_CARGO_EXECUTABLE NAMES cargo REQUIRED)
    set(ALICE_RUST_TARGET_DIR "${CMAKE_CURRENT_BINARY_DIR}/alice-rust-target")
    if(WIN32)
        set(ALICE_RUST_BRIDGE_LIB "${ALICE_RUST_TARGET_DIR}/release/alice_data_ffi.lib")
    else()
        set(ALICE_RUST_BRIDGE_LIB "${ALICE_RUST_TARGET_DIR}/release/libalice_data_ffi.a")
    endif()

    file(GLOB_RECURSE ALICE_RUST_SOURCES CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/rust/*.rs"
        "${PROJECT_SOURCE_DIR}/rust/Cargo.toml"
        "${PROJECT_SOURCE_DIR}/rust/Cargo.lock"
        "${PROJECT_SOURCE_DIR}/rust/*/Cargo.toml"
    )
    add_custom_command(
        OUTPUT "${ALICE_RUST_BRIDGE_LIB}"
        COMMAND ${CMAKE_COMMAND} -E env
            "CARGO_TARGET_DIR=${ALICE_RUST_TARGET_DIR}"
            "${ALICE_CARGO_EXECUTABLE}" build --locked --release --package alice-data-ffi --lib
            --manifest-path "${PROJECT_SOURCE_DIR}/rust/Cargo.toml"
        DEPENDS ${ALICE_RUST_SOURCES}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/rust"
        COMMENT "Building the unified Project Alice Rust FFI bridge"
        VERBATIM
    )
    add_custom_target(alice_rust_bridge_build DEPENDS "${ALICE_RUST_BRIDGE_LIB}")
    add_library(alice_rust_bridge STATIC IMPORTED GLOBAL)
    set_target_properties(alice_rust_bridge PROPERTIES IMPORTED_LOCATION "${ALICE_RUST_BRIDGE_LIB}")
    add_dependencies(alice_rust_bridge alice_rust_bridge_build)

    set(ALICE_RUST_LINK_TARGETS Alice AliceIncremental save_editor)
    if(TARGET tests_project)
        list(APPEND ALICE_RUST_LINK_TARGETS tests_project)
    endif()
    if(TARGET launch_alice)
        list(APPEND ALICE_RUST_LINK_TARGETS launch_alice)
    endif()

    foreach(alice_target IN LISTS ALICE_RUST_LINK_TARGETS)
        target_link_libraries(${alice_target} PRIVATE alice_rust_bridge)
        if(ALICE_USE_RUST_LEXER)
            target_compile_definitions(${alice_target} PRIVATE ALICE_USE_RUST_LEXER=1)
        endif()
        if(ALICE_RUST_DATA_SHADOW)
            target_compile_definitions(${alice_target} PRIVATE ALICE_RUST_DATA_SHADOW=1)
        endif()
        if(ALICE_USE_RUST_COUNTRY_LOADER)
            target_compile_definitions(${alice_target} PRIVATE ALICE_USE_RUST_COUNTRY_LOADER=1)
        endif()
        if(ALICE_USE_RUST_COUNTRY_DEFINITION_LOADER)
            target_compile_definitions(${alice_target} PRIVATE ALICE_USE_RUST_COUNTRY_DEFINITION_LOADER=1)
        endif()
        if(ALICE_USE_RUST_COUNTRY_HISTORY_LOADER)
            target_compile_definitions(${alice_target} PRIVATE ALICE_USE_RUST_COUNTRY_HISTORY_LOADER=1)
        endif()
        if(ALICE_USE_RUST_PROVINCE_HISTORY_LOADER)
            target_compile_definitions(${alice_target} PRIVATE ALICE_USE_RUST_PROVINCE_HISTORY_LOADER=1)
        endif()
        if(ALICE_USE_RUST_POP_HISTORY_LOADER)
            target_compile_definitions(${alice_target} PRIVATE ALICE_USE_RUST_POP_HISTORY_LOADER=1)
        endif()
        if(ALICE_USE_RUST_OOB_LOADER)
            target_compile_definitions(${alice_target} PRIVATE ALICE_USE_RUST_OOB_LOADER=1)
        endif()
        if(ALICE_RUST_DATA_SHADOW OR ALICE_USE_RUST_COUNTRY_LOADER OR ALICE_USE_RUST_COUNTRY_DEFINITION_LOADER OR ALICE_USE_RUST_COUNTRY_HISTORY_LOADER OR ALICE_USE_RUST_PROVINCE_HISTORY_LOADER OR ALICE_USE_RUST_POP_HISTORY_LOADER OR ALICE_USE_RUST_OOB_LOADER)
            target_sources(${alice_target} PRIVATE "${PROJECT_SOURCE_DIR}/src/parsing/rust_data_shadow.cpp")
        endif()
        if(WIN32)
            # Required by Rust's Windows standard library in both Debug and
            # Release C++ configurations; the Rust archive itself is Release.
            target_link_libraries(${alice_target} PRIVATE userenv)
        elseif(UNIX AND NOT APPLE)
            target_link_libraries(${alice_target} PRIVATE dl pthread m)
        endif()
    endforeach()
endif()

# ALICE_TEXTURE_MSVC_WORKAROUND
# Avoid an MSVC 2026 code-generation crash in texture.cpp.
# All other AliceIncremental source files retain Release optimization.
if(MSVC)
    set_source_files_properties(
        "${PROJECT_SOURCE_DIR}/src/graphics/texture.cpp"
        PROPERTIES
            # The target PCH is generated with the normal Release /O2 /GL
            # options.  texture.cpp needs the per-file ICE workaround, so it
            # must not consume that incompatible PCH.
            SKIP_PRECOMPILE_HEADERS ON
            COMPILE_OPTIONS "/Od;/GL-"
    )
endif()

# Distinct binary names, so this fork can never be confused with or overwrite
# the Victoria II build it was copied from.
set_target_properties(Alice PROPERTIES OUTPUT_NAME Mercator)
if(WIN32)
	target_sources(Alice PRIVATE src/extension/world_preview_win.cpp src/extension/eu4_music_win.cpp)
	# The music player compiles miniaudio and stb_vorbis (third-party, their own warnings off) in its own file.
	set_source_files_properties(src/extension/eu4_music_win.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON SKIP_UNITY_BUILD_INCLUSION ON
		INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/dependencies/miniaudio;${PROJECT_SOURCE_DIR}/dependencies/stb")
	if(MSVC)
		set_source_files_properties(src/extension/eu4_music_win.cpp PROPERTIES COMPILE_OPTIONS "/W0;/EHsc")
	endif()
	if(MSVC)
		# Preview and SDK own exception-safe resource lifetimes unlike the unity simulation target.
		set_source_files_properties(src/extension/world_preview_win.cpp PROPERTIES COMPILE_OPTIONS /EHsc SKIP_PRECOMPILE_HEADERS ON)
	endif()
endif()
set(MERCATOR_EU4_SDK "" CACHE PATH "Detached checkout of the pinned independent EU4 SDK")
if(MERCATOR_EU4_SDK)
	if(NOT WIN32)
		message(FATAL_ERROR "The EU4 preview entry point is currently Windows-only")
	endif()
	find_package(Git REQUIRED)
	set(MERCATOR_EU4_REVISION cfcdf6b97646281e1ef9b719b9faccc657c8a4c5)
	file(TO_CMAKE_PATH "${MERCATOR_EU4_SDK}" _sdk_dir)
	execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${_sdk_dir}" -C "${_sdk_dir}" rev-parse HEAD
		RESULT_VARIABLE _sdk_code OUTPUT_VARIABLE _sdk_revision OUTPUT_STRIP_TRAILING_WHITESPACE)
	execute_process(COMMAND "${GIT_EXECUTABLE}" --no-optional-locks -c "safe.directory=${_sdk_dir}" -C "${_sdk_dir}" status --porcelain --untracked-files=no
		RESULT_VARIABLE _sdk_status_code OUTPUT_VARIABLE _sdk_status OUTPUT_STRIP_TRAILING_WHITESPACE)
	if(NOT _sdk_code EQUAL 0 OR NOT _sdk_status_code EQUAL 0 OR
			NOT _sdk_revision STREQUAL MERCATOR_EU4_REVISION OR _sdk_status)
		message(FATAL_ERROR "Use a clean checkout of the Mercator EU4 SDK at ${MERCATOR_EU4_REVISION}")
	endif()
	function(add_pinned_mercator_sdk source_dir)
		if(MSVC)
			# Match Alice's CRT for the library and all of its consumers in this subproject.
			set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
			set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /EHsc")
		endif()
		add_subdirectory("${source_dir}" mercator-eu4-sdk EXCLUDE_FROM_ALL)
	endfunction()
	add_pinned_mercator_sdk("${_sdk_dir}")
	target_link_libraries(Alice PRIVATE mercator_eu4)
	# Profile-guided optimisation of the Release executable with MSVC (tools/perf/pgo.ps1 runs all the steps). The objects
	# are already /GL, so only the link changes. INSTRUMENT: a build that records a profile; USE: one optimised with it.
	set(MERCATOR_PGO "OFF" CACHE STRING "Profile-guided optimisation: OFF, INSTRUMENT or USE")
	set_property(CACHE MERCATOR_PGO PROPERTY STRINGS OFF INSTRUMENT USE)
	set(_pgd "${CMAKE_BINARY_DIR}/pgo/Mercator.pgd")
	# The profiling link warns of a guarded division by 0 in scripting/triggers.cpp, which main.cpp includes; the PGO modes above turn it off too.
	set_source_files_properties(src/main.cpp PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/wd4723>")
	if(MSVC AND MERCATOR_PGO STREQUAL "INSTRUMENT")
		file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/pgo")
		target_link_options(Alice PRIVATE "$<$<CONFIG:Release>:/FASTGENPROFILE:PGD=${_pgd}>")
	elseif(MSVC AND MERCATOR_PGO STREQUAL "USE")
		if(NOT EXISTS "${_pgd}")
			message(FATAL_ERROR "MERCATOR_PGO=USE needs ${_pgd}: run tools/perf/pgo.ps1")
		endif()
		target_link_options(Alice PRIVATE "$<$<CONFIG:Release>:/USEPROFILE:PGD=${_pgd}>")
	endif()
	set_source_files_properties(src/extension/world_preview_win.cpp PROPERTIES COMPILE_DEFINITIONS MERCATOR_EU4_PREVIEW=1)
endif()


if(BUILD_TESTING AND MERCATOR_EU4_SDK)
	add_executable(mercator_ui_runtime_tests tests/eu4_ui_runtime_tests.cpp)
	target_include_directories(mercator_ui_runtime_tests PRIVATE src/extension src/gui)
	target_link_libraries(mercator_ui_runtime_tests PRIVATE mercator_eu4)
	if(MSVC)
		target_compile_options(mercator_ui_runtime_tests PRIVATE /EHsc)
	endif()
	set_property(TARGET mercator_ui_runtime_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	add_test(NAME mercator_ui_runtime COMMAND mercator_ui_runtime_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/eu4_ui")
	# Gameplay rules under synthetic mod data (tests/fixtures/eu4_sim): defines through the mod overlay and the
	# simulation steps that read them.
	add_executable(mercator_sim_tests tests/eu4_sim_tests.cpp)
	target_link_libraries(mercator_sim_tests PRIVATE AliceCommon mercator_eu4)
	set_property(TARGET mercator_sim_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	add_test(NAME mercator_sim_overrides COMMAND mercator_sim_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/eu4_sim")
endif()

option(MERCATOR_GPU_TESTS "Run isolated Windows OpenGL smoke tests" OFF)
set(MERCATOR_EU4_TEST_DATA "" CACHE PATH "Vanilla EU4 installation for the optional GPU test")
if(WIN32 AND BUILD_TESTING AND MERCATOR_GPU_TESTS)
	set(_gpu_dir "${CMAKE_CURRENT_BINARY_DIR}/preview-test")
	file(MAKE_DIRECTORY "${_gpu_dir}")
	add_test(NAME mercator_gpu_synthetic COMMAND $<TARGET_FILE:Alice> --synthetic-map
		"${CMAKE_CURRENT_SOURCE_DIR}" "${_gpu_dir}/synthetic.bmp")
	set_tests_properties(mercator_gpu_synthetic PROPERTIES TIMEOUT 60
		ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
	if(MERCATOR_EU4_SDK AND MERCATOR_EU4_TEST_DATA)
		add_test(NAME mercator_gpu_eu4 COMMAND $<TARGET_FILE:Alice> --eu4-map
			"${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}/eu4.bmp")
		set_tests_properties(mercator_gpu_eu4 PROPERTIES TIMEOUT 60
			ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
		add_test(NAME mercator_gpu_eu4_interface COMMAND $<TARGET_FILE:Alice> --eu4-map-ui
			"${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}/interface.bmp")
		set_tests_properties(mercator_gpu_eu4_interface PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE
			ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")

		# MERCATOR_HEADLESS: the campaign's start and 30 days with no window or OpenGL context, ending with a state dump.
		add_test(NAME mercator_sim_headless COMMAND $<TARGET_FILE:Alice> --eu4-map-ui
			"${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}/headless.bmp")
		set_tests_properties(mercator_sim_headless PROPERTIES TIMEOUT 120
			ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_HEADLESS=1;MERCATOR_CLOCK_PROFILE=30;MERCATOR_STATE_DUMP=${_gpu_dir}/headless-state.txt;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")

		add_test(NAME mercator_gpu_eu4_external_ui COMMAND $<TARGET_FILE:Alice> --eu4-map-ui
			"${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}/external-interface.bmp")
		set_tests_properties(mercator_gpu_eu4_external_ui PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
			ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_DATA_DIR=${_gpu_dir};MERCATOR_UI_LAYOUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/eu4_ui/overlay/interface/mercator_campaign.gui;TEMP=${_gpu_dir};TMP=${_gpu_dir}")
		add_test(NAME mercator_gpu_water_refraction COMMAND $<TARGET_FILE:Alice> --eu4-map
			"${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}/refraction.bmp")
		set_tests_properties(mercator_gpu_water_refraction PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
			ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_WATER_REFRACTION=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
		add_test(NAME mercator_gpu_underwater_lighting COMMAND $<TARGET_FILE:Alice> --eu4-map
			"${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}/underwater-light.bmp")
		set_tests_properties(mercator_gpu_underwater_lighting PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
			ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_WATER_REFRACTION=2;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
		add_test(NAME mercator_gpu_water_runtime COMMAND $<TARGET_FILE:Alice> --eu4-map
			"${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}")
		set_tests_properties(mercator_gpu_water_runtime PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
			ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_WATER_CAPTURE=${_gpu_dir}/water-live;MERCATOR_WATER_CAPTURE_HIDDEN=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
		find_package(Python3 QUIET COMPONENTS Interpreter)
		if(Python3_Interpreter_FOUND)
			add_test(NAME mercator_gpu_scene_restore
				COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_eu4_scene_restore.py"
				"$<TARGET_FILE:Alice>" "${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}")
			set_tests_properties(mercator_gpu_scene_restore PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
				ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
			add_test(NAME mercator_gpu_water_surface
				COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_eu4_water_surface.py"
				"$<TARGET_FILE:Alice>" "${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}")
			set_tests_properties(mercator_gpu_water_surface PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
				ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
			add_test(NAME mercator_gpu_river_material
				COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_eu4_river_material.py"
				"$<TARGET_FILE:Alice>" "${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}")
			set_tests_properties(mercator_gpu_river_material PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
				ENVIRONMENT "ALICE_NO_DIALOGS=1;MERCATOR_DATA_DIR=${_gpu_dir};TEMP=${_gpu_dir};TMP=${_gpu_dir}")
			add_test(NAME mercator_gpu_mod_graphics
				COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_eu4_mod_graphics.py"
				$<TARGET_FILE:Alice> "${CMAKE_CURRENT_SOURCE_DIR}" "${MERCATOR_EU4_TEST_DATA}" "${_gpu_dir}")
			set_tests_properties(mercator_gpu_mod_graphics PROPERTIES TIMEOUT 75 RUN_SERIAL TRUE)
		endif()
	endif()
endif()

set_target_properties(AliceIncremental PROPERTIES OUTPUT_NAME MercatorIncremental)
if(WIN32)
	set_target_properties(launch_alice PROPERTIES OUTPUT_NAME launch_mercator)
	set_target_properties(dbg_alice PROPERTIES OUTPUT_NAME dbg_mercator)
endif()
