#pragma once
// Declarations of the scripted-function checks (common/scripted_functions), for headers included before
// eu4_preview_events.hpp, which defines them. True when the function is missing or passes; `failed_tooltip` (may be null)
// receives the failing condition's tooltip key, stored in the catalog (empty when the condition has none).
#include "world_preview_catalog.hpp"
#include <string>
#include <string_view>
#include <cstdint>

namespace extension {
namespace {
// ROOT = the country.
inline bool preview_scripted_function_country(preview_catalog const& catalog, std::string const& name, unsigned country, std::string const** failed_tooltip);
// ROOT = the province, FROM = the country.
inline bool preview_scripted_function_province(preview_catalog const& catalog, std::string const& name, uint16_t province, unsigned country,
	std::string const** failed_tooltip);
// An action's absolutism in the current age (eu4_preview_events.hpp): `multiplier` in thousandths (1000: once).
inline void preview_absolutism_action(preview_catalog& catalog, unsigned country, std::string_view action, uint16_t province = 0,
	int64_t multiplier = 1000);
}
}
