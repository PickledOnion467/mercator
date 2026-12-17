#pragma once
// Declarations of the scripted-function checks (common/scripted_functions), for headers included before
// eu4_preview_events.hpp, which defines them. True when the function is missing or passes; `failed_tooltip` (may be null)
// receives the failing condition's tooltip key, stored in the catalog (empty when the condition has none).
#include "world_preview_catalog.hpp"
#include <string>

namespace extension {
namespace {
// ROOT = the country.
inline bool preview_scripted_function_country(preview_catalog const& catalog, std::string const& name, unsigned country, std::string const** failed_tooltip);
// ROOT = the province, FROM = the country.
inline bool preview_scripted_function_province(preview_catalog const& catalog, std::string const& name, uint16_t province, unsigned country,
	std::string const** failed_tooltip);
}
}
