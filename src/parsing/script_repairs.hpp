#pragma once
#include <deque>
#include <string>
#include <string_view>

#include "parsers.hpp"
#include "simple_fs.hpp"

namespace parsers {

// Corrections for known typing mistakes in released mods. They are applied to the text in memory while a scenario is built; the
// files of the mod are never written. A correction only applies when its exact text is present, so it has no effect on other mods
// or on a version where the mistake has been fixed, and each use is listed in the scenario report. Replacements must not add or
// remove lines, so that the line numbers in other messages stay correct.
// Only mistakes whose intent is clear belong here: anything doubtful is left to be reported as an error.
struct script_repair {
	std::string_view file; // the end of the path, with forward slashes
	std::string_view wrong;
	std::string_view right;
};

inline constexpr script_repair script_repairs[] = {
	// GFM
	{ "common/cb_types.txt", "\tas_global_flag = lebanon_war", "\thas_global_flag = lebanon_war" },
	{ "decisions/Transcaucasia.txt", "{ neighbours = THIS", "{ neighbour = THIS" },
	{ "decisions/Transcaucasia.txt", "add_accepted_culture = kazakh", "add_accepted_culture = kazak" },
	{ "decisions/Yakutat.txt", "name = mobilize_tribesmen", "name = rally_tribesmen" }, // the base modifier the decision of that name gives
	{ "decisions/MiniMod-HUN #cleared.txt", "\nrestore_kingdom_of_hungary = {", "\npolitical_decisions = { restore_kingdom_of_hungary = {" }, // closed by the end of the file
	{ "events/FlavourMod_Romania.txt", "{ remove_core RUS }", "{ remove_core = RUS }" },
	{ "events/ITAFlavor.txt", "any_pop = { factor = 0.02 value = conservative }", "any_pop = { ideology = { factor = 0.02 value = conservative } }" },
	{ "events/ITAFlavor.txt", "any_pop = { factor = 0.10 value = liberal }", "any_pop = { ideology = { factor = 0.10 value = liberal } }" },
	// Conditions that can never be evaluated (a tag and a culture that do not exist, a state test on a country); without them the
	// result is the one the game already reached by skipping them.
	{ "common/cb_types.txt", "tag = IQC", "# no such tag" },
	{ "events/Anthems.txt", "has_pop_culture = qajar", "" },
	{ "events/V2ME Cleanup (GFM).txt", "\n\t\t\t\t\tstate_scope = {\n\t\t\t\t\t\tempty = no\n\t\t\t\t\t\tNOT = { empty = yes }\n\t\t\t\t\t}\n", "\n# state test on a country removed\n\n\n\n" },
	// Sitka.txt has a different event with this id. Every use in Yakutat.txt means its own event.
	{ "events/Yakutat.txt", "398493288", "1398493288" },
	// Divergences of Darkness (Fan Fork): states were renamed on the map. The replacement holds the province the old name spoke of.
	{ "decisions/ARE decisions.txt", "LOT_2358", "LOT_6" },
	{ "decisions/Inca.txt", "LOT_2358", "LOT_6" },
	{ "events/MOD Andes Battle Royale -66900.txt", "LOT_2358", "LOT_6" },
	{ "decisions/MOD Divergences colonization.txt", "DNG_91", "DNG_95" },
	{ "events/MOD New Japan - 3347XX.txt", "DNG_4 = {", "NA_4 = {" },
	{ "events/MOD New Japan - 3347XX.txt", "region = DNG_4#", "region = NA_4#" },
	{ "events/MOD New Japan - 3347XX.txt", "region = NA_39", "region = DNG_222" },
	{ "events/MOD New Japan - 3347XX.txt", "NA_15 = {", "DNG_3395 = {" },
	{ "decisions/MOD Qingqiu.txt", "inhert = ", "inherit = " },
	{ "events/MOD Qingqiu -65XXX.txt", "is_cultural_group = ", "is_culture_group = " },
	{ "events/MODHPM Canals Construction.txt", "\n            owner = { ai = no }", "\n" }, // a condition outside of its limit; the scope does nothing
	{ "events/MOD Arcadia General.txt", "remove_core = ARC\n\t\t\tadd_core = FROM", "remove_core = ARC\n\t\t\tadd_core = THIS" }, // as in the rest of that event, which nobody sends
};

// storage must outlive every use of the returned text
inline simple_fs::file_contents repair_script(std::string const& path, simple_fs::file_contents content, std::deque<std::string>& storage,
	error_handler& err) {

	std::string name = path;
	for(auto& c : name) {
		if(c == '\\')
			c = '/';
	}
	std::string text;
	bool loaded = false;
	for(auto const& r : script_repairs) {
		if(name.size() < r.file.size() || std::string_view(name).substr(name.size() - r.file.size()) != r.file)
			continue;
		auto const source = loaded ? std::string_view(text) : std::string_view(content.data, content.file_size);
		size_t pos = source.find(r.wrong);
		if(pos == std::string_view::npos)
			continue;
		if(!loaded) {
			text = std::string(source);
			loaded = true;
		}
		int32_t count = 0;
		for(; pos != std::string::npos; pos = text.find(r.wrong, pos + r.right.size())) {
			text.replace(pos, r.wrong.size(), r.right);
			++count;
		}
		auto label = r.right.empty() ? std::string_view("(removed)") : r.right;
		label.remove_prefix(std::min(label.find_first_not_of("\t\n"), label.size()));
		label = label.substr(0, label.find_last_not_of("\t\n") + 1);
		err.accumulated_warnings += "repaired " + std::to_string(count) + "x in memory (" + std::string(r.file) + "): \"" + std::string(label) + "\"\n";
	}
	if(!loaded)
		return content;
	storage.push_back(std::move(text));
	return simple_fs::file_contents{ storage.back().data(), uint32_t(storage.back().size()) };
}

} // namespace parsers
