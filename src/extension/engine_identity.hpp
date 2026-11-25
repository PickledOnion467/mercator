#pragma once
#include <cstdint>

// Keeps this build apart from other builds of the engine on the same computer.
// Binary names are set at the end of CMakeLists.txt.
#define ENGINE_DATA_FOLDER "Project Mercator"
#define ENGINE_DATA_VARIABLE "MERCATOR_DATA_DIR"

namespace engine {
inline constexpr int16_t default_port = 19840;
}
