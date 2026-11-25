#94723 <-- DO NOT REMOVE ... the file system tests are looking for this

if(WIN32)
add_executable(tests_project "${PROJECT_SOURCE_DIR}/tests/test_main.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map_state.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map_data_loading.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map_borders.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map.cpp"
	"${PROJECT_SOURCE_DIR}/src/graphics/xac.cpp"
	"${PROJECT_SOURCE_DIR}/src/graphics/texture.cpp"
	"${PROJECT_SOURCE_DIR}/src/alice.rc")
else()
add_executable(tests_project "${PROJECT_SOURCE_DIR}/tests/test_main.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map_state.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map_data_loading.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map_borders.cpp"
	"${PROJECT_SOURCE_DIR}/src/map/map.cpp"
	"${PROJECT_SOURCE_DIR}/src/graphics/xac.cpp"
	"${PROJECT_SOURCE_DIR}/src/graphics/texture.cpp")
endif()
target_link_libraries(tests_project PRIVATE AliceCommon)

# main.cpp intentionally includes most gameplay implementation units for the
# test executable.  texture.cpp is the one production unit kept separate for
# the MSVC workaround, and the scripting implementation requires LLVM-C just
# as the normal Alice targets do.  Keep the test target's link closure aligned
# with the game target so a clean test build is meaningful.
if(WIN32)
	target_link_libraries(tests_project PRIVATE "${PROJECT_SOURCE_DIR}/libs/LLVM-C.lib")
	# The test executable includes the scripting implementation through main.cpp,
	# so it requires the same locally-shipped LLVM runtime as the game binaries.
	# This must live here (after tests_project exists), not only at top level.
	add_custom_command(TARGET tests_project POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${PROJECT_SOURCE_DIR}/libs/LLVM-C.dll"
			"$<TARGET_FILE_DIR:tests_project>"
		VERBATIM)
endif()

FetchContent_MakeAvailable(Catch2)

# Link to the desired libraries
target_link_libraries(tests_project
    PRIVATE
    Catch2::Catch2
)

# GENERATE test parsers

# The command to build the generated testparsers file
add_custom_command(
	OUTPUT ${PROJECT_SOURCE_DIR}/tests/test_parsers_generated.hpp
	COMMAND ParserGenerator ${PROJECT_SOURCE_DIR}/tests/test_parsers.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/tests/test_parsers.txt
	VERBATIM)

# Sets a dependency on the generated file
add_custom_target(GENERATE_TEST_PARSERS DEPENDS ${PROJECT_SOURCE_DIR}/tests/test_parsers_generated.hpp)
add_dependencies(tests_project GENERATE_TEST_PARSERS)

add_dependencies(tests_project GENERATE_PARSERS)
add_dependencies(tests_project GENERATE_CONTAINER ParserGenerator)

# The test entry point includes main.cpp and compiles with test-only defines.
# Give it an equivalent *target-owned* PCH rather than reusing Alice's PCH;
# that avoids MSVC C4651 when a Rust option changes compile definitions.
target_precompile_headers(tests_project PRIVATE
	<stddef.h> <stdint.h> <assert.h> <stdarg.h> <stdlib.h> <math.h> <signal.h> <ctype.h>
	<vector> <array> <optional> <memory> <variant> <string> <string_view> <charconv>
	<algorithm> <iterator> <functional> <atomic> <chrono> <tuple> <type_traits>
	<new> <limits> <cstdlib> <cstddef> <cstdint> <cassert> <cstdarg> <cmath>
	[["simple_fs.hpp"]] [["constants.hpp"]] [["unordered_dense.h"]]
	[["dcon_generated.hpp"]] [["container_types.hpp"]]
	[["parsers_declarations.hpp"]] [["cyto_any.hpp"]]
	[["date_interface.hpp"]] [["stb_image.h"]]
)

if(MSVC)
	# These headers intentionally use repeated iterator names in distinct parser
	# branches. The production targets already precompile them; test builds must
	# not fail merely because /WX sees C4456 while parsing main.cpp.
	target_compile_options(tests_project PRIVATE /wd4456 /EHsc)
	# VS 18's link-time code generator currently ICEs in texture.cpp (the game
	# target has a per-file workaround for the same compiler defect).  The test
	# binary is a correctness harness, not a performance artifact, so disable
	# whole-program optimisation for this target only.  This preserves the game
	# targets' Release optimisation settings while giving tests a reproducible
	# clean build.
	target_compile_options(tests_project PRIVATE $<$<NOT:$<CONFIG:Debug>>:/GL->)
	target_link_options(tests_project PRIVATE $<$<NOT:$<CONFIG:Debug>>:/LTCG:OFF>)
endif()
target_compile_definitions(tests_project PRIVATE IGNORE_REAL_FILES_TESTS=1)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/contrib)
list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
include(CTest)
include(Catch)
catch_discover_tests(tests_project)

# add_custom_command(
#    TARGET tests_project
#     COMMENT "Run tests"
#     POST_BUILD
#     WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
#     COMMAND ${CMAKE_CTEST_COMMAND} -C $<CONFIGURATION> -R "^tests_project$" --output-on-failures
# )
