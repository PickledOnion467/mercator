#pragma once
// Event state used by events and decisions: country flags and timed country modifiers (EU4 set_country_flag /
// clr_country_flag / has_country_flag, add_country_modifier / remove_country_modifier / has_country_modifier). The
// modifiers' effects come from common/event_modifiers (catalog.named_modifiers) and are added to the country's
// start_modifiers while they last.
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "mercator/eu4/script.hpp"
#include <optional>
#include <random>

namespace extension {
namespace {
inline bool preview_has_country_flag(preview_country const& c, std::string_view flag) {
	return std::ranges::find(c.flags, flag) != c.flags.end();
}
inline void preview_set_country_flag(preview_country& c, std::string_view flag) {
	if(!preview_has_country_flag(c, flag)) c.flags.emplace_back(flag);
}
inline void preview_clear_country_flag(preview_country& c, std::string_view flag) {
	std::erase(c.flags, std::string(flag));
}
inline bool preview_has_country_modifier(preview_country const& c, std::string_view name) {
	return std::ranges::any_of(c.timed_modifiers, [&](auto const& m) { return m.name == name; });
}
// Adds a modifier for `days` days from `today` (a sys::date value; days < 0 is permanent). Re-adding one the country
// has extends it, as EU4 does.
inline bool preview_add_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name, uint16_t today, int days) {
	if(country >= catalog.countries.size()) return false;
	const auto definition = catalog.named_modifiers.find(std::string(name));
	if(definition == catalog.named_modifiers.end()) return false;
	auto& c = catalog.countries[country];
	const uint16_t until = days < 0 ? 0 : uint16_t(std::min<int>(0xffff, today + days));
	for(auto& m : c.timed_modifiers)
		if(m.name == name) { if(m.until && (!until || until > m.until)) m.until = until; return true; }
	c.timed_modifiers.push_back({std::string(name), until});
	for(auto const& [key, value] : definition->second) c.start_modifiers[key] += value;
	return true;
}
inline void preview_remove_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name) {
	if(country >= catalog.countries.size()) return;
	auto& c = catalog.countries[country];
	const auto found = std::ranges::find_if(c.timed_modifiers, [&](auto const& m) { return m.name == name; });
	if(found == c.timed_modifiers.end()) return;
	if(const auto definition = catalog.named_modifiers.find(found->name); definition != catalog.named_modifiers.end())
		for(auto const& [key, value] : definition->second) c.start_modifiers[key] -= value;
	c.timed_modifiers.erase(found);
}
// Daily: modifiers whose time is up are removed.
inline void preview_expire_country_modifiers(preview_catalog& catalog, uint16_t today) {
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		std::vector<std::string> done;
		for(auto const& m : catalog.countries[id].timed_modifiers) if(m.until && m.until <= today) done.push_back(m.name);
		for(auto const& name : done) preview_remove_country_modifier(catalog, unsigned(id), name);
	}
}
// Triggers evaluated during play (events, decisions): the script node's children are ANDed, with the country as
// scope. Handled: AND / OR / NOT, tag, has_country_flag, has_global_flag (none are set), has_dlc, is_year, religion,
// religion_group, primary_culture, culture_group, government, technology_group, has_country_modifier, has_reform,
// exists, is_at_war, owns, capital, any_owned_province (with development, base_tax/production/manpower,
// province_id, is_capital). Anything else is undecided (nullopt), and an undecided trigger never fires an event.
struct preview_trigger_scope {
	preview_catalog const* catalog = nullptr;
	unsigned country = 0;
	int year = 1444;
	uint16_t province = 0; // a province scope (any_owned_province), 0 for the country
};
inline std::optional<bool> preview_eval_trigger(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope, bool any = false);
inline std::optional<bool> preview_eval_trigger_node(mercator::eu4::script::Document const& doc, uint32_t index, preview_trigger_scope const& scope) {
	auto const& node = doc.nodes[index];
	auto const& catalog = *scope.catalog;
	auto const& c = catalog.countries[scope.country];
	std::string value = node.value;
	std::erase(value, '"');
	const bool yes = value == "yes", no = value == "no";
	const auto number = [&] { return std::atof(value.c_str()); };
	if(node.block) {
		if(node.key == "AND") return preview_eval_trigger(doc, index, scope);
		if(node.key == "OR") return preview_eval_trigger(doc, index, scope, true);
		if(node.key == "NOT") {
			const auto inner = preview_eval_trigger(doc, index, scope, true);
			return inner ? std::optional<bool>(!*inner) : std::nullopt;
		}
		if(node.key == "any_owned_province" && !scope.province) {
			bool undecided = false;
			for(size_t p = 1; p < catalog.owners.size(); ++p) {
				if(catalog.owners[p] != scope.country) continue;
				auto inner = scope;
				inner.province = uint16_t(p);
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(holds == true) return true;
				if(!holds) undecided = true;
			}
			return undecided ? std::nullopt : std::optional<bool>(false);
		}
		// A province's owner: the country tests again (the scope's country owns the provinces Mercator asks about).
		if(node.key == "owner" && scope.province && scope.province < catalog.owners.size() && catalog.owners[scope.province]) {
			auto inner = scope;
			inner.country = catalog.owners[scope.province];
			inner.province = 0;
			return preview_eval_trigger(doc, index, inner);
		}
		if(node.key == "capital_scope" && !scope.province && c.capital) {
			auto inner = scope;
			inner.province = c.capital;
			return preview_eval_trigger(doc, index, inner);
		}
		return std::nullopt;
	}
	if(node.key == "factor") return true; // a mean_time_to_happen modifier's factor, not a condition
	// A scripted trigger: `name = yes` holds when its block holds, `name = no` when it does not; parameterised calls are undecided.
	if(const auto scripted = catalog.scripted_triggers.find(node.key); scripted != catalog.scripted_triggers.end()) {
		if(!yes && !no) return std::nullopt;
		const auto holds = preview_eval_trigger(*catalog.event_documents[scripted->second.first], scripted->second.second, scope);
		if(!holds) return std::nullopt;
		return *holds == yes;
	}
	if(scope.province) {
		auto const& profile = catalog.province_profiles[scope.province];
		const double development = profile.development[0] + profile.development[1] + profile.development[2];
		if(node.key == "development") return development >= number();
		if(node.key == "base_tax") return profile.development[0] >= number();
		if(node.key == "base_production") return profile.development[1] >= number();
		if(node.key == "base_manpower") return profile.development[2] >= number();
		if(node.key == "province_id") return profile.original_id == unsigned(number());
		if(node.key == "is_capital" && (yes || no)) return (c.capital == scope.province) == yes;
		if(node.key == "has_port" && (yes || no)) return profile.coastal == yes;
		// The capital's location from the start date (other provinces' locations are not kept by name).
		if(scope.province == c.capital && (node.key == "area" || node.key == "region" || node.key == "superregion" || node.key == "continent"))
			if(const auto found = c.start_capital.find(node.key); found != c.start_capital.end() && !found->second.empty()) return found->second == value;
		return std::nullopt;
	}
	if(node.key == "tag") return c.tag == value;
	if(node.key == "has_country_flag") return preview_has_country_flag(c, value);
	if(node.key == "has_ruler_flag") return std::ranges::find(c.ruler_flags, value) != c.ruler_flags.end();
	if(node.key == "has_global_flag") return false;
	if(node.key == "has_dlc") return std::ranges::find(catalog.active_dlcs, value) != catalog.active_dlcs.end();
	if(node.key == "is_year") return scope.year >= int(number());
	if(value == "ROOT" || value == "FROM" || value == "PREV" || value == "THIS") return std::nullopt; // scope comparisons
	if(node.key == "religion") return c.religion_key == value;
	if(node.key == "religion_group") return c.religion_group_key == value;
	if(node.key == "primary_culture") return c.culture_key == value;
	if(node.key == "culture_group") return c.culture_group_key == value;
	if(node.key == "government") return c.government_key == value;
	if(node.key == "technology_group") return c.technology_group_key == value;
	if(node.key == "has_country_modifier") return preview_has_country_modifier(c, value);
	// Numeric country conditions: EU4's `key = N` holds at N or more.
	if(!value.empty() && (std::isdigit(static_cast<unsigned char>(value[0])) || value[0] == '-' || value[0] == '.')) {
		const double n = number();
		const double income = c.economy.monthly_tax + c.economy.monthly_production;
		if(node.key == "stability") return c.stability >= n;
		if(node.key == "prestige") return c.prestige >= n;
		if(node.key == "treasury") return c.military.treasury >= n;
		if(node.key == "corruption") return c.corruption >= n;
		if(node.key == "legitimacy") return c.legitimacy >= n;
		if(node.key == "army_tradition") return c.military.army_tradition >= n;
		if(node.key == "inflation") return c.military.inflation >= n;
		if(node.key == "manpower") return c.military.manpower >= n * 1000.0;
		if(node.key == "adm_power") return c.military.power[0] >= n;
		if(node.key == "dip_power") return c.military.power[1] >= n;
		if(node.key == "mil_power") return c.military.power[2] >= n;
		if(node.key == "num_of_loans") return double(c.military.loans.size()) >= n;
		if(node.key == "years_of_income") return income > 0 ? c.military.treasury / (12.0 * income) >= n : c.military.treasury >= 0 && n <= 0;
		if(node.key == "num_of_cities") return double(c.owned) >= n;
		if(node.key == "total_development") return double(c.total_development) >= n;
		if(node.key == "government_rank") return double(c.rank) >= n;
	}
	// Personalities from the country history; a ruler may have others EU4 gives at the start, so a missing one is undecided.
	if(node.key == "ruler_has_personality" && std::ranges::find(c.ruler_personalities, value) != c.ruler_personalities.end()) return true;
	if(node.key == "has_ruler" && (yes || no)) return !c.ruler.empty() == yes;
	if(node.key == "has_heir" && (yes || no)) return !c.heir.empty() == yes;
	if(node.key == "is_emperor" && (yes || no)) return c.is_emperor == yes;
	if(node.key == "is_elector" && (yes || no)) return c.is_elector == yes;
	if(node.key == "was_tag") return false; // tag changes are not modelled: no country has had another tag
	if(node.key == "has_government_attribute" && c.government_attributes_known)
		return std::ranges::find(c.government_attributes, value) != c.government_attributes.end();
	if(node.key == "is_part_of_hre" || node.key == "dominant_religion" || node.key == "is_emperor_of_china")
		if(const auto found = c.start_facts.find(node.key); found != c.start_facts.end() && !found->second.empty()) return found->second == value;
	if(node.key == "is_subject_of_type" || node.key == "is_march") {
		// A country that is nobody's subject is no subject of any type; the type of a subject is not looked up here.
		auto const& subjects = catalog.economy_constants.is_subject;
		if(!(scope.country < subjects.size() && subjects[scope.country])) return node.key == "is_march" ? std::optional<bool>(no) : std::optional<bool>(false);
		return std::nullopt;
	}
	if(node.key == "has_estate") return std::ranges::find(c.estate_keys, value) != c.estate_keys.end();
	if(node.key == "is_subject" && (yes || no)) {
		auto const& subjects = catalog.economy_constants.is_subject;
		return (scope.country < subjects.size() && subjects[scope.country]) == yes;
	}
	if(node.key == "has_reform") return std::ranges::find(c.reform_keys, value) != c.reform_keys.end();
	if(node.key == "exists") {
		if(yes || no) return (c.owned > 0) == yes;
		for(auto const& other : catalog.countries) if(other.tag == value) return other.owned > 0;
		return false;
	}
	if(node.key == "is_at_war" && (yes || no))
		return std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, scope.country) != w.attackers.end() || std::ranges::find(w.defenders, scope.country) != w.defenders.end(); }) == yes;
	if(node.key == "owns" || node.key == "capital") {
		const auto id = unsigned(number());
		if(node.key == "capital") return c.capital < catalog.province_profiles.size() && catalog.province_profiles[c.capital].original_id == id;
		for(size_t p = 1; p < catalog.owners.size(); ++p)
			if(catalog.province_profiles[p].original_id == id) return catalog.owners[p] == scope.country;
		return false;
	}
	return std::nullopt;
}
inline std::optional<bool> preview_eval_trigger(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope, bool any) {
	bool undecided = false;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
		const auto holds = preview_eval_trigger_node(doc, child, scope);
		if(!holds) { undecided = true; continue; }
		if(any && *holds) return true;
		if(!any && !*holds) return false;
	}
	if(undecided) return std::nullopt;
	return !any;
}
// Effects (an event option or an effect block), run for a country. Handled: add_prestige, add_treasury,
// add_stability, add_adm_power / add_dip_power / add_mil_power, add_years_of_income, add_country_modifier (name,
// duration in days, -1 permanent), remove_country_modifier, set_country_flag, clr_country_flag, country_event (queued
// for the player), if / else_if / else with limit, hidden_effect, and the no-op custom_tooltip / tooltip. Others are
// counted in `unhandled` and skipped.
struct preview_effect_context {
	preview_catalog* catalog = nullptr;
	unsigned country = 0;
	uint16_t today = 0;
	int year = 1444;
	std::vector<std::string>* queued_events = nullptr;
	size_t unhandled = 0;
	uint16_t province = 0; // a province scope (capital_scope, random_owned_province ...), 0 for the country
	std::mt19937* random = nullptr; // random_owned_province's pick
	unsigned depth = 0; // scripted effects calling scripted effects
};
// A province's development changes by `amount` (EU4 keeps each part at least 1): tax counts in the next economy
// aggregation; trade goods produced (0.2 per base production), manpower and sailors scale with the part they come from.
inline void preview_change_development(preview_catalog& catalog, uint16_t province, size_t part, double amount) {
	if(!province || province >= catalog.province_profiles.size()) return;
	auto& development = catalog.province_profiles[province].development;
	const int before = development[part];
	const int after = std::max(1, before + int(std::lround(amount)));
	if(after == before) return;
	const int total_before = development[0] + development[1] + development[2];
	development[part] = after;
	const int total_after = development[0] + development[1] + development[2];
	if(part == 1 && province < catalog.province_raw_goods.size()) catalog.province_raw_goods[province] += 0.2 * (after - before);
	if(part == 2 && province < catalog.province_manpower.size() && before > 0) catalog.province_manpower[province] *= double(after) / before;
	if(province < catalog.province_sailors.size() && total_before > 0) catalog.province_sailors[province] *= double(total_after) / total_before;
}
inline void preview_run_effects(mercator::eu4::script::Document const& doc, uint32_t block, preview_effect_context& ctx);
inline void preview_run_effect(mercator::eu4::script::Document const& doc, uint32_t index, preview_effect_context& ctx, bool& previous_branch_taken) {
	auto const& node = doc.nodes[index];
	auto& catalog = *ctx.catalog;
	auto& c = catalog.countries[ctx.country];
	std::string value = node.value;
	std::erase(value, '"');
	const double number = std::atof(value.c_str());
	const auto& key = node.key;
	if(key == "if" || key == "else_if" || key == "else") {
		if(key != "if" && previous_branch_taken) return;
		bool holds = true;
		if(key != "else")
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(doc.nodes[part].block && doc.nodes[part].key == "limit")
					holds = preview_eval_trigger(doc, part, {&catalog, ctx.country, ctx.year, ctx.province}) == true;
		previous_branch_taken = key == "if" ? holds : previous_branch_taken || holds;
		if(holds) {
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].block && doc.nodes[part].key == "limit") continue;
				bool inner = false;
				preview_run_effect(doc, part, ctx, inner);
			}
		}
		return;
	}
	previous_branch_taken = false;
	if(key == "hidden_effect") { preview_run_effects(doc, index, ctx); return; }
	if(key == "custom_tooltip" || key == "tooltip" || key == "name" || key == "ai_chance" || key == "highlight" || key == "trigger") return;
	// Province scopes: the capital, one random owned province, or every owned province, each with an optional limit.
	if(node.block && (key == "capital_scope" || key == "random_owned_province" || key == "every_owned_province")) {
		uint32_t limit = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].block && doc.nodes[part].key == "limit") limit = part;
		std::vector<uint16_t> chosen;
		if(key == "capital_scope") { if(c.capital) chosen.push_back(uint16_t(c.capital)); }
		else for(size_t p = 1; p < catalog.owners.size(); ++p)
			if(catalog.owners[p] == ctx.country && (!limit || preview_eval_trigger(doc, limit, {&catalog, ctx.country, ctx.year, uint16_t(p)}) == true))
				chosen.push_back(uint16_t(p));
		if(key == "random_owned_province" && chosen.size() > 1) {
			const size_t pick = ctx.random ? std::uniform_int_distribution<size_t>(0, chosen.size() - 1)(*ctx.random) : 0;
			chosen = {chosen[pick]};
		}
		const auto outer = ctx.province;
		for(const auto p : chosen) {
			ctx.province = p;
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!(doc.nodes[part].block && doc.nodes[part].key == "limit")) preview_run_effect(doc, part, ctx, inner);
		}
		ctx.province = outer;
		return;
	}
	if(ctx.province) {
		if(key == "add_base_tax") { preview_change_development(catalog, ctx.province, 0, number); return; }
		if(key == "add_base_production") { preview_change_development(catalog, ctx.province, 1, number); return; }
		if(key == "add_base_manpower") { preview_change_development(catalog, ctx.province, 2, number); return; }
		++ctx.unhandled;
		return;
	}
	// A scripted effect called with `= yes` runs its block; parameterised calls ($param$) are not handled.
	if(const auto scripted = catalog.scripted_effects.find(key); scripted != catalog.scripted_effects.end()) {
		if(node.block || value != "yes" || ctx.depth > 8) { ++ctx.unhandled; return; }
		++ctx.depth;
		preview_run_effects(*catalog.event_documents[scripted->second.first], scripted->second.second, ctx);
		--ctx.depth;
		return;
	}
	if(key == "add_prestige") { c.prestige = std::clamp(c.prestige + number, -100.0, 100.0); return; }
	if(key == "add_treasury") { c.military.treasury += number; return; }
	if(key == "add_stability") { preview_set_stability(catalog, ctx.country, std::clamp(c.stability + number, -3.0, 3.0)); return; }
	// Country values Mercator keeps: corruption and legitimacy (0-100), army tradition (0-100), inflation (percent,
	// not below 0), manpower (add_manpower is in thousands of men) and sailors (men).
	if(key == "add_corruption") { c.corruption = std::clamp(c.corruption + number, 0.0, 100.0); return; }
	if(key == "add_legitimacy") { c.legitimacy = std::clamp(c.legitimacy + number, 0.0, 100.0); return; }
	if(key == "add_army_tradition") { c.military.army_tradition = std::clamp(c.military.army_tradition + number, 0.0, 100.0); return; }
	if(key == "add_inflation") {
		// The static `inflation` modifier applies once per point, as for loans (preview_take_loan).
		const double change = std::max(0.0, c.military.inflation + number) - c.military.inflation;
		c.military.inflation += change;
		for(auto const& [modifier, amount] : catalog.inflation_terms) c.start_modifiers[modifier] += change * amount;
		return;
	}
	if(key == "add_manpower") { c.military.manpower = std::max(0.0, c.military.manpower + number * 1000.0); return; }
	if(key == "add_sailors") { c.military.sailors = std::max(0.0, c.military.sailors + number); return; }
	if(key == "add_adm_power") { c.military.power[0] += number; return; }
	if(key == "add_dip_power") { c.military.power[1] += number; return; }
	if(key == "add_mil_power") { c.military.power[2] += number; return; }
	if(key == "add_years_of_income") { c.military.treasury += number * 12.0 * (c.economy.monthly_tax + c.economy.monthly_production); return; }
	if(key == "set_country_flag") { preview_set_country_flag(c, value); return; }
	if(key == "set_ruler_flag") { if(std::ranges::find(c.ruler_flags, value) == c.ruler_flags.end()) c.ruler_flags.push_back(value); return; }
	if(key == "clr_ruler_flag") { std::erase(c.ruler_flags, value); return; }
	if(key == "clr_country_flag") { preview_clear_country_flag(c, value); return; }
	if(key == "remove_country_modifier") { preview_remove_country_modifier(catalog, ctx.country, value); return; }
	if(key == "add_country_modifier" && node.block) {
		std::string name;
		int days = -1;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			if(p.key == "name") { name = p.value; std::erase(name, '"'); }
			else if(p.key == "duration") days = std::atoi(p.value.c_str());
		}
		if(!preview_add_country_modifier(catalog, ctx.country, name, ctx.today, days)) ++ctx.unhandled;
		return;
	}
	if(key == "country_event" && node.block) {
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].key == "id" && ctx.queued_events) ctx.queued_events->push_back(doc.nodes[part].value);
		return;
	}
	++ctx.unhandled;
}
inline void preview_run_effects(mercator::eu4::script::Document const& doc, uint32_t block, preview_effect_context& ctx) {
	bool previous = false;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) preview_run_effect(doc, child, ctx, previous);
}
// The event entry for an id, or nullptr.
inline preview_catalog::event_entry const* preview_find_event(preview_catalog const& catalog, std::string_view id) {
	for(auto const& e : catalog.country_events) if(e.id == id) return &e;
	return nullptr;
}
// The k-th `option` block of an event (0 when it has fewer).
inline uint32_t preview_event_option(preview_catalog const& catalog, preview_catalog::event_entry const& e, size_t k) {
	auto const& doc = *catalog.event_documents[e.document];
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling)
		if(doc.nodes[field].block && doc.nodes[field].key == "option" && k-- == 0) return field;
	return 0;
}
// Runs the event's immediate block and its k-th option for a country; chained country_event ids go to the pending
// queue. Returns the number of effects that were skipped as not handled.
inline size_t preview_apply_event_option(preview_catalog& catalog, unsigned country, preview_catalog::event_entry const& e, size_t k, uint16_t today, int year) {
	auto const& doc = *catalog.event_documents[e.document];
	std::mt19937 random(uint32_t(today) * 7919u + country);
	preview_effect_context ctx{&catalog, country, today, year, &catalog.pending_events};
	ctx.random = &random;
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling)
		if(doc.nodes[field].block && doc.nodes[field].key == "immediate") preview_run_effects(doc, field, ctx);
	if(const auto option = preview_event_option(catalog, e, k)) preview_run_effects(doc, option, ctx);
	// `after` runs once whichever option was chosen.
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling)
		if(doc.nodes[field].block && doc.nodes[field].key == "after") preview_run_effects(doc, field, ctx);
	return ctx.unhandled;
}
// The months a random event takes on average for a country: mean_time_to_happen's months x each `modifier { factor }`
// whose trigger holds (undecided ones are ignored).
inline double preview_event_mtth(preview_catalog const& catalog, preview_catalog::event_entry const& e, unsigned country, int year) {
	auto const& doc = *catalog.event_documents[e.document];
	double months = e.mtth_months;
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
		if(!doc.nodes[field].block || doc.nodes[field].key != "mean_time_to_happen") continue;
		for(auto part = doc.nodes[field].first_child; part; part = doc.nodes[part].next_sibling) {
			if(!doc.nodes[part].block || doc.nodes[part].key != "modifier") continue;
			double factor = 1;
			for(auto f = doc.nodes[part].first_child; f; f = doc.nodes[f].next_sibling)
				if(doc.nodes[f].key == "factor") factor = std::atof(doc.nodes[f].value.c_str());
			if(preview_eval_trigger(doc, part, {&catalog, country, year}) == true) months *= factor;
		}
	}
	return months;
}
// Monthly: each random country event (mean_time_to_happen, not is_triggered_only) whose trigger holds for the country
// fires with chance 1 / its months (EU4's MTTH is the mean wait); fire_only_once events fire once. The fired ids go to
// the pending queue. Only the player's country rolls: other countries' options are chosen by the AI (not simulated).
template<class Random>
inline void preview_roll_events(preview_catalog& catalog, unsigned country, int year, Random& random) {
	std::uniform_real_distribution<double> roll(0.0, 1.0);
	for(auto const& e : catalog.country_events) {
		if(e.triggered_only || e.mtth_months <= 0 || !e.trigger) continue;
		if(std::ranges::find(catalog.fired_once, e.id) != catalog.fired_once.end()) continue;
		auto const& doc = *catalog.event_documents[e.document];
		if(preview_eval_trigger(doc, e.trigger, {&catalog, country, year}) != true) continue;
		const double months = std::max(1.0, preview_event_mtth(catalog, e, country, year));
		if(roll(random) >= 1.0 / months) continue;
		catalog.pending_events.push_back(e.id);
		for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling)
			if(!doc.nodes[field].block && doc.nodes[field].key == "fire_only_once" && doc.nodes[field].value == "yes") catalog.fired_once.push_back(e.id);
	}
}
// The on_actions pulses for a country in month `month` (counted from the start): a pulse of N months runs when month
// is a multiple of N (EU4 spreads countries over the period; one shared phase here). Its `events` fire when their
// trigger holds; one of its `random_events` is picked by weight among those whose trigger holds.
template<class Random>
inline void preview_run_pulses(preview_catalog& catalog, unsigned country, unsigned month, int year, Random& random) {
	const auto valid = [&](std::string const& id) {
		const auto* e = preview_find_event(catalog, id);
		if(!e) return false;
		if(!e->trigger) return true;
		return preview_eval_trigger(*catalog.event_documents[e->document], e->trigger, {&catalog, country, year}) == true;
	};
	for(auto const& pulse : catalog.pulses) {
		if(!month || month % pulse.months) continue;
		for(auto const& id : pulse.events) if(valid(id)) catalog.pending_events.push_back(id);
		std::vector<std::pair<double, std::string>> choices;
		double total = 0;
		for(auto const& [weight, id] : pulse.random_events)
			if(weight > 0 && valid(id)) { choices.emplace_back(weight, id); total += weight; }
		if(total <= 0) continue;
		double pick = std::uniform_real_distribution<double>(0.0, total)(random);
		for(auto const& [weight, id] : choices) {
			if((pick -= weight) <= 0) { catalog.pending_events.push_back(id); break; }
		}
	}
}
// An event's text for the event window: its localisation with EU4's formatting removed (\n -> line break, the §X
// colour codes and £icon£ marks dropped) and the country names [Root.GetName] / [Root.GetAdjective] filled in. Other
// [..] and $..$ placeholders are left as written (not modelled). [Root.Monarch.GetTitle] is the government_names title. A missing key shows the key, as EU4 does.
inline std::wstring preview_event_text(preview_catalog const& catalog, std::string const& key, unsigned country) {
	const auto found = catalog.event_texts.find(key);
	std::wstring text = found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(key);
	std::wstring out;
	for(size_t k = 0; k < text.size(); ++k) {
		const auto c = text[k];
		if(c == L'\\' && k + 1 < text.size() && text[k + 1] == L'n') { out += L'\n'; ++k; continue; }
		if(c == L'§') { ++k; continue; } // the section-sign colour codes: start and end (!)
		if(c == L'£') { const auto end = text.find(L'£', k + 1); if(end != text.npos) { k = end; continue; } }
		out += c;
	}
	if(country && country < catalog.countries.size() && out.find(L"[Root.Monarch.") != out.npos && !catalog.countries[country].ruler.empty()) {
		auto const& nation = catalog.countries[country];
		const bool female = nation.ruler_female;
		std::wstring title;
		// The first common/government_names entry whose trigger holds; an undecided one ends the search (no title).
		for(auto const& entry : catalog.government_names) {
			const auto holds = entry.trigger ? preview_eval_trigger(*catalog.event_documents[entry.document], entry.trigger, {&catalog, country, 1444}) : std::optional<bool>(true);
			if(!holds) break;
			if(!*holds) continue;
			const auto rank = std::clamp(nation.rank, 1u, 3u);
			auto const& title_key = (female && !entry.ruler_female[rank].empty() ? entry.ruler_female : entry.ruler_male)[rank];
			if(const auto label = catalog.event_texts.find(title_key); label != catalog.event_texts.end() && !label->second.empty()) title = label->second;
			break;
		}
		std::array<std::pair<std::wstring_view, std::wstring>, 5> monarch{{
			{L"[Root.Monarch.GetTitle]", title}, {L"[Root.Monarch.GetName]", nation.ruler},
			{L"[Root.Monarch.GetHerHis]", female ? L"her" : L"his"}, {L"[Root.Monarch.GetSheHe]", female ? L"she" : L"he"},
			{L"[Root.Monarch.GetHerHim]", female ? L"her" : L"him"}}};
		for(auto const& [from, to] : monarch)
			if(!to.empty()) for(size_t at; (at = out.find(from)) != out.npos;) out.replace(at, from.size(), to);
	}
	if(country && country < catalog.countries.size()) {
		auto const& nation = catalog.countries[country];
		for(auto const& [from, to] : {std::pair<std::wstring_view, std::wstring const*>{L"[Root.GetName]", &nation.name},
				{L"[This.GetName]", &nation.name}, {L"[Root.GetAdjective]", &nation.adjective}, {L"[This.GetAdjective]", &nation.adjective}})
			for(size_t at; (at = out.find(from)) != out.npos;) out.replace(at, from.size(), *to);
	}
	return out;
}
// The option tooltip: one line per effect the option has, as EU4 lists them (wording is Mercator's, values and modifier
// names and effects come from the game files). Effects whose `if` limit fails now are left out; hidden_effect is hidden,
// as in EU4; effects Mercator does not simulate are listed as such.
inline std::wstring preview_signed_number(double value) {
	wchar_t buffer[32];
	swprintf(buffer, 32, L"%+.2f", value);
	std::wstring text = buffer;
	while(text.back() == L'0') text.pop_back();
	if(text.back() == L'.') text.pop_back();
	return text;
}
inline void preview_describe_effects(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t block,
		unsigned country, int year, uint16_t province, std::wstring& out, unsigned depth = 0);
inline void preview_describe_effect(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t index,
		unsigned country, int year, uint16_t province, std::wstring& out, bool& previous_branch_taken, unsigned depth) {
	auto const& node = doc.nodes[index];
	auto const& key = node.key;
	std::string value = node.value;
	std::erase(value, '"');
	const double number = std::atof(value.c_str());
	const auto line = [&](std::wstring const& text) { if(!out.empty()) out += L"\n"; out += text; };
	if(key == "if" || key == "else_if" || key == "else") {
		if(key != "if" && previous_branch_taken) return;
		bool holds = true;
		if(key != "else")
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(doc.nodes[part].block && doc.nodes[part].key == "limit")
					holds = preview_eval_trigger(doc, part, {&catalog, country, year, province}) == true;
		previous_branch_taken = key == "if" ? holds : previous_branch_taken || holds;
		if(holds)
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].block && doc.nodes[part].key == "limit") continue;
				bool inner = false;
				preview_describe_effect(catalog, doc, part, country, year, province, out, inner, depth);
			}
		return;
	}
	previous_branch_taken = false;
	if(key == "hidden_effect" || key == "name" || key == "ai_chance" || key == "highlight" || key == "trigger" || key == "tooltip" ||
		key == "country_event" || key == "set_country_flag" || key == "clr_country_flag" || key == "set_ruler_flag" || key == "clr_ruler_flag" || key == "goto") return;
	if(key == "custom_tooltip") {
		if(const auto found = catalog.event_texts.find(value); found != catalog.event_texts.end() && !found->second.empty())
			line(preview_event_text(catalog, value, country));
		return;
	}
	if(node.block && (key == "capital_scope" || key == "random_owned_province" || key == "every_owned_province")) {
		std::wstring inner;
		const uint16_t scope = key == "capital_scope" && country < catalog.countries.size() ? uint16_t(catalog.countries[country].capital) : 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(!(doc.nodes[part].block && doc.nodes[part].key == "limit")) {
				bool branch = false;
				preview_describe_effect(catalog, doc, part, country, year, scope, inner, branch, depth);
			}
		if(inner.empty()) return;
		const std::wstring where = key == "capital_scope" ? (scope && scope < catalog.names.size() ? catalog.names[scope] : std::wstring(L"Capital")) :
			key == "random_owned_province" ? std::wstring(L"A random owned province") : std::wstring(L"Every owned province");
		line(where + L":");
		size_t from = 0;
		for(size_t at; (at = inner.find(L'\n', from)) != inner.npos || from < inner.size(); from = at + 1) {
			if(at == inner.npos) at = inner.size();
			out += L"\n   " + inner.substr(from, at - from);
		}
		return;
	}
	if(key == "add_base_tax") { line(L"Base tax " + preview_signed_number(number)); return; }
	if(key == "add_base_production") { line(L"Base production " + preview_signed_number(number)); return; }
	if(key == "add_base_manpower") { line(L"Base manpower " + preview_signed_number(number)); return; }
	if(key == "add_prestige") { line(L"Prestige " + preview_signed_number(number)); return; }
	if(key == "add_treasury") { line(L"Treasury " + preview_signed_number(number) + L" ducats"); return; }
	if(key == "add_stability") { line(L"Stability " + preview_signed_number(number)); return; }
	if(key == "add_adm_power") { line(L"Administrative power " + preview_signed_number(number)); return; }
	if(key == "add_dip_power") { line(L"Diplomatic power " + preview_signed_number(number)); return; }
	if(key == "add_mil_power") { line(L"Military power " + preview_signed_number(number)); return; }
	if(key == "add_corruption") { line(L"Corruption " + preview_signed_number(number)); return; }
	if(key == "add_legitimacy") { line(L"Legitimacy " + preview_signed_number(number)); return; }
	if(key == "add_army_tradition") { line(L"Army tradition " + preview_signed_number(number)); return; }
	if(key == "add_inflation") { line(L"Inflation " + preview_signed_number(number)); return; }
	if(key == "add_manpower") { line(L"Manpower " + preview_signed_number(number * 1000.0)); return; }
	if(key == "add_sailors") { line(L"Sailors " + preview_signed_number(number)); return; }
	if(key == "add_years_of_income") {
		double ducats = 0;
		if(country < catalog.countries.size()) { auto const& e = catalog.countries[country].economy; ducats = number * 12.0 * (e.monthly_tax + e.monthly_production); }
		line(L"Treasury " + preview_signed_number(ducats) + L" ducats (" + preview_signed_number(number) + L" years of income)");
		return;
	}
	if(key == "add_country_modifier" || key == "remove_country_modifier") {
		std::string name = value;
		int days = -1;
		if(node.block)
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "name") { name = doc.nodes[part].value; std::erase(name, '"'); }
				else if(doc.nodes[part].key == "duration") days = std::atoi(doc.nodes[part].value.c_str());
			}
		const auto found = catalog.modifier_texts.find(name);
		const std::wstring label = found != catalog.modifier_texts.end() ? found->second.first : simple_fs::utf8_to_native(name);
		if(key == "remove_country_modifier") { line(L"Lose the modifier '" + label + L"'"); return; }
		std::wstring how_long = days < 0 ? std::wstring(L"until removed") : days % 365 == 0 ? L"for " + std::to_wstring(days / 365) + L" years" : L"for " + std::to_wstring(days) + L" days";
		line(L"Gain the modifier '" + label + L"' " + how_long + (found != catalog.modifier_texts.end() && !found->second.second.empty() ? L", giving:" : L""));
		if(found != catalog.modifier_texts.end()) {
			std::wstring effects = found->second.second;
			for(size_t at; (at = effects.find(L"\r\n")) != effects.npos;) effects.replace(at, 2, L"\n   ");
			if(!effects.empty()) out += L"\n   " + effects;
		}
		return;
	}
	if(const auto scripted = catalog.scripted_effects.find(key); scripted != catalog.scripted_effects.end() && !node.block && value == "yes" && depth < 8) {
		preview_describe_effects(catalog, *catalog.event_documents[scripted->second.first], scripted->second.second, country, year, province, out, depth + 1);
		return;
	}
	line(L"(not simulated: " + simple_fs::utf8_to_native(key) + L")");
}
inline void preview_describe_effects(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t block,
		unsigned country, int year, uint16_t province, std::wstring& out, unsigned depth) {
	bool previous = false;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling)
		preview_describe_effect(catalog, doc, child, country, year, province, out, previous, depth);
}
// What the event window shows for an event: title, description (the first `desc = { trigger desc }` whose trigger
// holds, else the plain desc), picture sprite, and the options whose `trigger` holds (undecided ones are shown).
struct preview_event_presentation {
	std::wstring title, desc;
	std::string picture;
	std::vector<size_t> options; // option indices (preview_event_option)
	std::vector<std::wstring> option_names;
	std::vector<std::wstring> option_tooltips; // the effects of each shown option
};
// Options whose trigger cannot be decided (a ruler personality, for example) are hidden unless no other option is left.
inline preview_event_presentation preview_present_event(preview_catalog const& catalog, preview_catalog::event_entry const& e, unsigned country, int year, bool decided_only = true) {
	auto const& doc = *catalog.event_documents[e.document];
	preview_event_presentation shown;
	std::string title, plain_desc, chosen_desc;
	size_t option_index = 0;
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
		auto const& f = doc.nodes[field];
		if(!f.block && f.key == "title") title = f.value;
		else if(!f.block && f.key == "desc") plain_desc = f.value;
		else if(!f.block && f.key == "picture" && shown.picture.empty()) shown.picture = f.value;
		else if(f.block && f.key == "desc" && chosen_desc.empty()) {
			std::string key;
			uint32_t trigger = 0;
			for(auto part = f.first_child; part; part = doc.nodes[part].next_sibling) {
				if(!doc.nodes[part].block && doc.nodes[part].key == "desc") key = doc.nodes[part].value;
				if(doc.nodes[part].block && doc.nodes[part].key == "trigger") trigger = part;
			}
			if(!key.empty() && (!trigger || preview_eval_trigger(doc, trigger, {&catalog, country, year}) != false)) chosen_desc = key;
		} else if(f.block && f.key == "option") {
			std::string name;
			bool visible = true, decided = true;
			for(auto part = f.first_child; part; part = doc.nodes[part].next_sibling) {
				if(!doc.nodes[part].block && doc.nodes[part].key == "name") name = doc.nodes[part].value;
				if(doc.nodes[part].block && doc.nodes[part].key == "trigger") {
					const auto holds = preview_eval_trigger(doc, part, {&catalog, country, year});
					visible = holds != false;
					decided = holds.has_value();
				}
			}
			if(visible) {
				if(decided_only && !decided) { ++option_index; continue; }
				shown.options.push_back(option_index);
				shown.option_names.push_back(preview_event_text(catalog, name, country));
				std::wstring tooltip;
				preview_describe_effects(catalog, doc, field, country, year, 0, tooltip);
				shown.option_tooltips.push_back(std::move(tooltip));
			}
			++option_index;
		}
	}
	if(decided_only && shown.options.empty()) return preview_present_event(catalog, e, country, year, false);
	shown.title = preview_event_text(catalog, title, country);
	shown.desc = preview_event_text(catalog, chosen_desc.empty() ? plain_desc : chosen_desc, country);
	return shown;
}
}
}
