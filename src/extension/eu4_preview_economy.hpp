#pragma once

// A scaled static modifier term as eu4.exe holds it: fixed point (1000 = 1.0), truncated toward zero (the 1445 save's
// trade power factor shows the prestige term 0.15 x 4.9 / 100 = 0.00735 as 0.007).
inline double preview_fixed_term(double value, double scale) {
	const double x = value * scale * 1000.0;
	return std::trunc(x + (x < 0 ? -1e-6 : 1e-6)) / 1000.0;
}
// A value in eu4.exe's fixed point (1000 = 1.0), as its integer arithmetic holds it.
inline int64_t preview_fixed(double v) { return std::llround(v * 1000.0); }
// EU4's monthly economy and military capacity at the start date, from the installed rules. Every formula here was
// measured against EU4's own saves (tools/eu4_calibration/README.md); the accuracy notes give the result.
namespace extension {
namespace {
struct preview_economy_inputs {
	preview_province_rules const* rules = nullptr;
	double manufactory_goods_factor = 2.0; // measured on a modded 1577 save (fit 1.998); not confirmed on vanilla
};

inline double preview_country_modifier(preview_country const& country, std::string_view key) {
	const auto found = country.start_modifiers.find(key);
	return found == country.start_modifiers.end() ? 0.0 : found->second;
}

// The country's religion's own `country = { }` block (common/religions), which start_modifiers does not hold: totemism and
// animism global_unrest -1, nahuatl -2, protestant global_tax_modifier +0.1, ibadi global_trade_goods_size_modifier +0.1.
inline double preview_religion_modifier(preview_catalog const& catalog, preview_country const& c, std::string_view key) {
	double total = 0.0;
	if(const auto found = catalog.religion_country_modifiers.find(c.religion_key); found != catalog.religion_country_modifiers.end())
		for(auto const& [name, value] : found->second) if(name == key) total += value;
	return total;
}
// A country's tolerance of a province's religion, as the intolerance tax term sees it (inferred from the 1445 save): own,
// heretic (same group) or heathen. Its country modifiers hold the base values, reforms (indian_sultanate_reform:
// tolerance_heathen +3), ideas, traditions and statics; the religion's own country block is added here and the legitimacy
// static's share taken out (with it, West Africa's and Burma's heathen provinces get -0.2 against the save's -0.3).
// Mercator's country.tolerance (unrest, opinions) holds only base values, religion and traditions. Open: Sunni-Shia
// heretics fit -1 rather than -2, and Bengal, Jaunpur and Gujarat -1 rather than 0.
// Unrest takes the legitimacy share as well (with_legitimacy): France's own provinces -5 (3 base, Catholic +1,
// legitimacy +1), as the save's average unrest shows for 253 countries that were 1 too high. A province of the country's
// secondary (syncretic) religion counts as its own: the Tengri hordes' Confucian and Vajrayana provinces.
inline double preview_religion_tolerance(preview_catalog const& catalog, preview_country const& c, std::string const& religion, bool with_legitimacy = false) {
	if(religion.empty()) return 0.0;
	const char* key = religion == c.religion_key || religion == c.secondary_religion_key ? "tolerance_own" :
		catalog.religion_group_of(religion) == c.religion_group_key ? "tolerance_heretic" : "tolerance_heathen";
	double tolerance = preview_country_modifier(c, key);
	if(const auto found = catalog.religion_country_modifiers.find(c.religion_key); found != catalog.religion_country_modifiers.end())
		for(auto const& [name, value] : found->second) if(name == key) tolerance += value;
	if(const auto legit = catalog.level_static_modifiers.find("legitimacy"); legit != catalog.level_static_modifiers.end())
		if(const auto applied = c.static_scale_applied.find("legitimacy"); applied != c.static_scale_applied.end()) {
			// With the legitimacy share, unrest sees it as of the last year tick (inferred from the 1445 save: of the countries
			// that lost 2-5 legitimacy to royal marriages, those married from 1444.12.31 on are 0.02 less restless per point
			// than the current legitimacy gives, about 30 of them, and those married before match).
			const double seen = !with_legitimacy ? 0.0 : c.tolerance_legitimacy_scale > -0.5 ? c.tolerance_legitimacy_scale : applied->second;
			for(auto const& [name, value] : legit->second) if(name == key) tolerance += value * (seen - applied->second);
		}
	return tolerance;
}

// Sums a province's local modifiers from its buildings (manufactories also carry the `manufactory` building) and its
// permanent province modifiers.
inline double preview_province_local(preview_province_rules const& rules, preview_province_profile const& profile,
		std::string_view key, bool manufactory_only = false) {
	double total = 0;
	const auto shared = rules.buildings.find("manufactory");
	for(auto const& name : profile.buildings) {
		const auto building = rules.buildings.find(name);
		if(building == rules.buildings.end()) continue;
		if(!manufactory_only) total += building->second.value(key);
		if(building->second.manufactory && shared != rules.buildings.end()) total += shared->second.value(key);
	}
	if(!manufactory_only)
		for(auto const& name : profile.modifiers)
			if(const auto modifier = rules.event_modifiers.find(name); modifier != rules.event_modifiers.end()) total += modifier->second.value(key);
	// The trade good's province block (common/tradegoods `province = { }`): fish local_sailors_modifier +0.25, cocoa
	// local_manpower_modifier +0.1, glass local_production_efficiency +0.1, gems local_tax_modifier +0.15, wine and sugar
	// local_unrest -1, cloth and cotton local_development_cost -0.1 ... Force limits and state maintenance add it themselves.
	if(!manufactory_only && key != "land_forcelimit" && key != "naval_forcelimit" && key != "local_state_maintenance_modifier")
		if(const auto goods = rules.goods_province.find(profile.goods_key); goods != rules.goods_province.end()) total += goods->second.value(key);
	return total;
}

inline double preview_static_value(preview_province_rules const& rules, char const* name, char const* key) {
	const auto found = rules.static_modifiers.find(name);
	return found == rules.static_modifiers.end() ? 0.0 : found->second.value(key);
}
// Each country's economy from the provinces it owns now (run at import and again when provinces change hands).
// A country's overextension (FUN_1403cf2e0): for each owned province without the owner's core, its development x
// OVEREXTENSION_FACTOR (0.8)% x (1 - X), x OVEREXTENSION_OVERSEAS_FACTOR (0.5) off the capital's continent; X is
// administrative_efficiency plus a cached base, at most 0.9 (FUN_1403fa4b0; 0 for every country in the 1444 save, where
// all 18 overextended countries match). The over_extension static modifier applies in proportion: its values are the
// effects at 100% (+5 unrest, +50% stability cost ...). The proportional scaling is not traced.
inline void preview_update_overextension(preview_catalog& catalog) {
	std::vector<double> uncored(catalog.countries.size());
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const unsigned owner = catalog.owners[p];
		if(!owner || owner >= catalog.countries.size()) continue;
		auto const& profile = catalog.province_profiles[p];
		if(std::ranges::find(profile.core_countries, owner) != profile.core_countries.end()) continue;
		const auto capital = catalog.countries[owner].capital;
		const bool overseas = capital && capital < catalog.province_profiles.size() && profile.continent &&
			catalog.province_profiles[capital].continent && profile.continent != catalog.province_profiles[capital].continent;
		uncored[owner] += double(profile.development[0] + profile.development[1] + profile.development[2]) * (overseas ? 0.5 : 1.0);
	}
	const auto terms = catalog.named_modifiers.find("over_extension");
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& country = catalog.countries[id];
		const double efficiency = std::min(0.9, preview_country_modifier(country, "administrative_efficiency"));
		country.overextension = std::max(0.0, uncored[id] * 0.008 * (1.0 - efficiency));
		if(terms == catalog.named_modifiers.end() || country.overextension == country.overextension_applied) continue;
		for(auto const& [key, value] : terms->second) country.start_modifiers[key] += (country.overextension - country.overextension_applied) * value;
		country.overextension_applied = country.overextension;
	}
}
// The emperor's states_in_hre (per member that is not a free city, the emperor excluded) and free_cities_in_hre (per
// free city) static modifiers. The 1444 save's Austria has max_manpower 66,106: without them Mercator gives 21,750, with
// 65 states x 500 + 12 free cities x 1,000 it gives 66,250. They are applied after the start armies are raised (with them
// in the force limit Austria would raise 47 regiments against the save's 18). Kept in step with membership monthly.
inline void preview_sync_emperor_bonuses(preview_catalog& catalog) {
	unsigned emperor = 0;
	for(unsigned k = 1; k < catalog.countries.size(); ++k) if(catalog.countries[k].owned && catalog.countries[k].is_emperor) { emperor = k; break; }
	double states = 0, free = 0;
	if(emperor)
		for(unsigned k = 1; k < catalog.countries.size(); ++k) {
			auto const& c = catalog.countries[k];
			if(!c.owned || !c.capital || c.capital >= catalog.province_profiles.size() || !catalog.province_profiles[c.capital].hre) continue;
			if(std::ranges::find(c.reform_keys, std::string("free_city")) != c.reform_keys.end() || c.free_city) ++free;
			else if(k != emperor) ++states;
		}
	const auto apply = [&](unsigned who, char const* name, double times) {
		if(!who || who >= catalog.countries.size() || times == 0) return;
		if(const auto terms = catalog.named_modifiers.find(name); terms != catalog.named_modifiers.end())
			for(auto const& [key, value] : terms->second) catalog.countries[who].start_modifiers[key] += value * times;
	};
	if(emperor == catalog.emperor_bonus_holder && states == catalog.emperor_bonus_states && free == catalog.emperor_bonus_free) return;
	apply(catalog.emperor_bonus_holder, "states_in_hre", -catalog.emperor_bonus_states);
	apply(catalog.emperor_bonus_holder, "free_cities_in_hre", -catalog.emperor_bonus_free);
	apply(emperor, "states_in_hre", states);
	apply(emperor, "free_cities_in_hre", free);
	catalog.emperor_bonus_holder = emperor; catalog.emperor_bonus_states = states; catalog.emperor_bonus_free = free;
}
// Estates' country modifiers (FUN_14092ece0): country_modifier_happy at loyalty >= ESTATE_HAPPY_THRESHOLD (60),
// _angry below ESTATE_ANGRY_THRESHOLD (30), _neutral between, scaled by the estate's influence (FUN_140717910, influence
// clamped to 0-100): 0 at 0, 0.25 below ESTATE_INFLUENCE_LEVEL_1 (20), 0.5 below LEVEL_2 (40), 0.75 below LEVEL_3 (60),
// else 1. The clergy's neutral +0.2 tax at 20-40 influence (+0.1) is the tax the 1445.2.2 save shows beyond the rest.
inline double preview_estate_influence_scale(preview_catalog const& catalog, double influence) {
	auto const& d = catalog.defines;
	const double level1 = d.get("NCountry.ESTATE_INFLUENCE_LEVEL_1", 20.0), level2 = d.get("NCountry.ESTATE_INFLUENCE_LEVEL_2", 40.0),
		level3 = d.get("NCountry.ESTATE_INFLUENCE_LEVEL_3", 60.0);
	influence = std::clamp(influence, 0.0, 100.0);
	return influence == 0 ? 0.0 : influence < level1 ? 0.25 : influence < level2 ? 0.5 : influence < level3 ? 0.75 : 1.0;
}
// The loyalty tier of an estate's country modifier: 0 happy, 1 neutral, 2 angry (FUN_140f2af60 picks the estate's
// definition +0x38 / +0x118 / +0x1f8 the same way).
inline size_t preview_estate_loyalty_tier(preview_catalog const& catalog, double loyalty) {
	auto const& d = catalog.defines;
	return loyalty >= d.get("NCountry.ESTATE_HAPPY_THRESHOLD", 60.0) ? 0 : loyalty < d.get("NCountry.ESTATE_ANGRY_THRESHOLD", 30.0) ? 2 : 1;
}
// Lines of a modifier as the estates view shows them (FUN_140f2af60's estate effects, FUN_140f28e00's crown land
// level): the icon ideas_EU4/<modifier>.dds (FUN_1408efc40) and the value as FUN_1408e6c70 prints it, "+5.0%" in the
// signed colour; zero terms are left out. FUN_1408eae50 hides a faction's influence modifier (rr_royalists_influence,
// the modifier's faction at +0x58) unless the country has that faction.
inline std::vector<std::pair<std::wstring, std::wstring>> preview_estate_modifier_lines(preview_catalog const& catalog, preview_country const& c,
		std::vector<std::pair<std::string, double>> const& terms, double scale) {
	std::vector<std::pair<std::wstring, std::wstring>> lines;
	for(auto const& [key, value] : terms) {
		if(key.ends_with("_influence")) {
			const auto faction = key.substr(0, key.size() - 10);
			if(catalog.faction_defs.contains(faction) && std::ranges::none_of(c.factions, [&](auto const& f) { return f.first == faction; })) continue;
		}
		const double shown = preview_fixed_term(value, scale);
		if(shown == 0) continue;
		// FUN_1408e6c70 writes no value for yes/no modifiers (eu4_modifier_hidden).
		if(const auto flags = eu4_modifier_flags_of(key); flags && (*flags & eu4_modifier_hidden)) continue;
		// Colour by the modifier's good side (eu4.exe's flags), so a cost or unrest increase reads red.
		lines.emplace_back(simple_fs::utf8_to_native("gfx/interface/ideas_EU4/" + key + ".dds"),
			simple_fs::utf8_to_native(preview_modifier_colour(key, shown)) + simple_fs::utf8_to_native(preview_tradition_value_text(key, shown)) + L"\u00a7!");
	}
	return lines;
}
inline void preview_sync_estate_modifiers(preview_catalog& catalog) {
	auto const& d = catalog.defines;
	const double angry = d.get("NCountry.ESTATE_ANGRY_THRESHOLD", 30.0);
	for(auto& c : catalog.countries) {
		std::unordered_map<std::string, double> want;
		for(size_t e = 0; c.owned && e < c.estate_keys.size(); ++e) {
			const auto defs = catalog.estate_country_modifiers.find(c.estate_keys[e]);
			if(defs == catalog.estate_country_modifiers.end()) continue;
			const double loyalty = e < c.estate_loyalty.size() ? c.estate_loyalty[e] : angry;
			const double scale = preview_estate_influence_scale(catalog, e < c.estate_influence.size() ? c.estate_influence[e] : 0.0);
			auto const& terms = defs->second[preview_estate_loyalty_tier(catalog, loyalty)];
			for(auto const& [key, value] : terms) want[key] += value * scale;
		}
		// The crown land level's modifier (common/estate_crown_land bonus; range_from <= crown land < range_to, inferred).
		if(c.owned && !c.estate_keys.empty())
			for(auto const& bonus : catalog.crown_land_bonuses)
				if(c.crown_land >= bonus.from && c.crown_land < bonus.to) {
					for(auto const& [key, value] : bonus.modifiers) want[key] += value;
					break;
				}
		for(auto& [key, applied] : c.estate_modifier_applied) {
			const double now = want.contains(key) ? want[key] : 0.0;
			if(now != applied) { c.start_modifiers[key] += now - applied; applied = now; }
		}
		for(auto const& [key, now] : want)
			if(!c.estate_modifier_applied.contains(key)) { c.start_modifiers[key] += now; c.estate_modifier_applied[key] = now; }
	}
}
// A native tribe's administrative, diplomatic and military development (eu4.exe tribe object, country +0x9a78, fields
// +0x1c, +0x20, +0x24). FUN_1404202d0 starts each at NCountry.TRIBE_STARTING_DEV (3) / 3; FUN_1403c4f30 creates the tribe
// for native_mechanic governments only under a game flag (DAT_14233ff60), taken here as Conquest of Paradise: the
// 1445.2.2 save, made without it, has no native blocks. Growth: preview_tribe_growth_month (eu4_preview_events.hpp).
inline std::array<double, 3> preview_tribe_development(preview_catalog const& catalog, unsigned id) {
	if(id == 0 || id >= catalog.countries.size() || !catalog.countries[id].gov_native) return {0, 0, 0};
	if(std::ranges::find(catalog.active_dlcs, std::string("Conquest of Paradise")) == catalog.active_dlcs.end()) return {0, 0, 0};
	auto const& d = catalog.countries[id].tribe_development;
	return {d[0] / 1000.0, d[1] / 1000.0, d[2] / 1000.0};
}

inline void preview_aggregate_economy(preview_catalog& catalog) {
	preview_update_overextension(catalog);
	auto const& k = catalog.economy_constants;
	const double development_land_limit = k.development_land, development_naval_limit = k.development_naval,
		vassal_land_limit = k.vassal_land, subject_naval_limit = k.subject_naval;
	auto const& vassal_counts = k.vassal_counts;
	auto const& is_subject = k.is_subject;
	const double gold_mine_size = catalog.defines.get("NEconomy.GOLD_MINE_SIZE", 40.0);
	const double capital_autonomy = catalog.defines.get("NEconomy.CAPITAL_MAX_AUTONOMY", 0.0); // the capital's autonomy is at most this
	const double base_men = catalog.defines.get("NMilitary.BASE_MP_TO_MANPOWER", 0.25) * 1000.0;
	for(auto& country : catalog.countries) country.economy = {};
	// total_development (the trigger, the rank requirement): the owned provinces' development, recounted here (it was
	// the start date's).
	for(auto& country : catalog.countries) country.total_development = 0;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(const unsigned owner = catalog.owners[p]; owner && owner < catalog.countries.size()) {
			auto const& d = catalog.province_profiles[p].development;
			catalog.countries[owner].total_development += int64_t(d[0]) + int64_t(d[1]) + int64_t(d[2]);
		}
	catalog.province_tax.assign(catalog.owners.size(), 0.0);
	catalog.province_production.assign(catalog.owners.size(), 0.0);
	catalog.province_trade_value.assign(catalog.owners.size(), 0.0);
	catalog.province_goods_produced.assign(catalog.owners.size(), 0.0);
	// bonus_from_merchant_republics (FUN_14095e190, the province modifier update): a province's trade_goods_size_modifier
	// gains 0.5 (the static's value) x the summed share of its trade node's power (FUN_140b573a0: the country's power /
	// the node's total) held by merchant republics other than its owner (reforms with is_merchant_republic). A trade
	// league member gets bonus_from_merchant_republics_for_trade_league_member (1.0) instead (below). 1445 save: Ferrara, Mantua and
	// Urbino +0.267 from Venice's 0.534 of the Venice node; exact for 307 of 388 one-node countries. Mercator's node power stands in for the game's.
	std::vector<char> merchant_republic(catalog.countries.size(), 0);
	for(size_t id = 1; id < catalog.countries.size(); ++id)
		merchant_republic[id] = std::ranges::any_of(catalog.countries[id].reform_keys, [&](std::string const& r) {
			// The list (gamestate +0x1d30, FUN_14075f110) takes countries whose government passes two attribute tests
			// (FUN_1407acfa0 / FUN_1407acec0, offsets not mapped to names). Fitted: the reforms with the merchant republic
			// factions, so veche_republic and trading cities count too (Tver and Yaroslavl 1.207 in the 1445 save, 1.199
			// predicted from Novgorod's and Pskov's shares). Plutocratic monarchies count as well.
			// With the save's own node powers this predicts its Asian node values: Malacca 1.224 (save 1.224), Burma 1.320
			// (1.330), Gulf of Siam 1.306 (1.288), Comorin Cape 1.328 (1.363). Many of them get the reform from the AI only in the
			// first days: without Leviathan or Dharma, history's mandala_reform / nayankara_reform fail their potential and the
			// level is left empty. At 30 days, against the 1445 save: production within 2% 469 of 663 (404 without), trade
			// within 5% 143 (125), node local values within 2% 48 of 80 (41).
			if(r == "veche_republic" || r == "veche_republic_legacy" || r == "trading_city" || r == "trading_city_legacy" || r == "plutocratic_reform" || r == "arabic_plutocracy_reform") return true;
			const auto found = catalog.reform_data_by_key.find(r);
			return found != catalog.reform_data_by_key.end() && std::ranges::find(found->second.attributes, std::string("is_merchant_republic")) != found->second.attributes.end();
		});
	std::vector<double> node_total(catalog.trade_node_power.size(), 0.0), node_merchant(catalog.trade_node_power.size(), 0.0);
	for(size_t n = 0; n < catalog.trade_node_power.size(); ++n)
		for(auto const& [c, power] : catalog.trade_node_power[n]) {
			node_total[n] += power;
			if(c < merchant_republic.size() && merchant_republic[c]) node_merchant[n] += power;
		}
	std::vector<bool> league_leader(catalog.countries.size(), false);
	for(auto const& member_country : catalog.countries) if(member_country.owned && member_country.trade_league_leader && member_country.trade_league_leader < league_leader.size()) league_leader[member_country.trade_league_leader] = true;
	// The merchant republics' goods bonus (FUN_14095e190, the province modifier update): scale = the sum, over the merchant
	// republics in the game's list (gamestate +0x1d30) other than the province's owner, of FUN_140b573a0's share of the
	// province's trade node: clamp(power x 1000 / node total, 0, 1000) in fixed point, the power being the country's node
	// power with its trade power transfers (in - out). The static bonus_from_merchant_republics (trade_goods_size 0.5) x that
	// scale, or bonus_from_merchant_republics_for_trade_league_member (1.0) when the owner passes the league member test
	// FUN_140b464b0. 1445 save: production exact 372 -> 405 of 665 with the save's own node power; the Hansa (owner of
	// Lubeck) 0.287 as saved, so a league leader's own power does not count.
	const auto merchant_bonus = [&](size_t p, unsigned owner) {
		const auto n = catalog.province_profiles[p].trade_node_index;
		if(!n || n >= node_total.size() || node_total[n] <= 0 || node_merchant[n] <= 0) return 0.0;
		int64_t scale = 0;
		for(auto const& [c, power] : catalog.trade_node_power[n]) {
			if(c == owner || c >= merchant_republic.size() || !merchant_republic[c]) continue;
			scale += std::clamp<int64_t>(int64_t(std::floor(power / node_total[n] * 1000.0 + 1e-6)), 0, 1000);
		}
		const bool leader = owner < league_leader.size() && league_leader[owner];
		// The member test (FUN_140b464b0) looks the owner up in a list held at country +0x1948, its first entry left out. A
		// country transferring trade power by a diplomatic deal (not as a subject) counts (inferred: the 1445 save's nine givers,
		// BLM, MNA, BLI, MAD ..., produce 21-24% more goods than the 0.5 factor gives and match with 1.0; Naxos and Sofala,
		// subjects transferring to Venice and Zanzibar, match with 0.5). What fills the list is not traced.
		bool member = leader || (owner < catalog.countries.size() && catalog.countries[owner].trade_league_leader);
		if(owner < catalog.countries.size() && catalog.countries[owner].transfer_trade_to && int(catalog.today) >= catalog.countries[owner].transfer_trade_day) member = true;
		return preview_fixed_term(member ? 1.0 : 0.5, double(scale) / 1000.0);
	};
	const auto goods_factor = [&](size_t p, unsigned owner) {
		auto const& country = catalog.countries[owner];
		return 1 + catalog.province_local_goods[p] + merchant_bonus(p, owner) + preview_country_modifier(country, "trade_goods_size_modifier") +
			preview_country_modifier(country, "global_trade_goods_size_modifier") + preview_religion_modifier(catalog, country, "global_trade_goods_size_modifier");
	};
	// The production_leader static (trade_goods_size_modifier +0.1): the country producing the most of a trade good gets it in
	// that good's provinces. The 1445 save's production_leader_tag list (one tag a good, in the change_price order) names
	// for every good the country with the highest produced_goods_value: Kano (dyes), Tlaxcala (sugar), Xiu (cocoa) and Tuscarora
	// (tobacco) produce x 1.1 there, Ming in eight goods. Ties and any minimum are not traced.
	std::unordered_map<std::string, std::pair<unsigned, double>> production_leader;
	{
		std::unordered_map<std::string, std::unordered_map<unsigned, double>> produced;
		for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
			const unsigned owner = catalog.owners[p];
			if(!owner || owner >= catalog.countries.size() || catalog.province_profiles[p].goods_key.empty()) continue;
			produced[catalog.province_profiles[p].goods_key][owner] += catalog.province_raw_goods[p] * goods_factor(p, owner);
		}
		for(auto const& [good, by_country] : produced)
			for(auto const& [c, amount] : by_country) {
				auto& best = production_leader[good];
				if(amount > best.second || (amount == best.second && c < best.first)) best = {c, amount};
			}
	}
	// "Trading in" a good (the TRADING_IN modifier source, FUN_140d34d40): the good's `modifier` block goes to its production
	// leader (inferred: the 1445 save's production_leader_tag names Ming for tea, and Ming pays 0.9 x for advisors, tea's
	// advisor_cost -0.1, with no other source; France leads wine, global_unrest -1). Whether a minimum share applies is not traced.
	// Not before the start armies are raised (inferred: with grain's land_forcelimit_modifier +0.2, Ming's start army was
	// 113 regiments against the 1445 save's 94, which is 0.75 x its limit without it).
	if(catalog.start_armies_raised) for(auto const& [good, bonus] : catalog.goods_trading_bonus) {
		unsigned now = 0;
		if(const auto l = production_leader.find(good); l != production_leader.end() && l->second.second > 0) now = l->second.first;
		auto& held = catalog.trading_bonus_holder[good];
		if(held == now) continue;
		if(held && held < catalog.countries.size()) for(auto const& [key, value] : bonus) catalog.countries[held].start_modifiers[key] -= value;
		if(now) for(auto const& [key, value] : bonus) catalog.countries[now].start_modifiers[key] += value;
		held = now;
	}
	std::vector<double> tax(catalog.countries.size()), production(catalog.countries.size()), gold(catalog.countries.size()), men(catalog.countries.size()),
		land_extra(catalog.countries.size()), naval_extra(catalog.countries.size()), land_dev(catalog.countries.size()), coastal_dev(catalog.countries.size()), sailors(catalog.countries.size()), home_ports(catalog.countries.size());
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const unsigned owner = catalog.owners[p];
		if(!owner || owner >= catalog.countries.size()) continue;
		auto const& country = catalog.countries[owner];
		auto const& profile = catalog.province_profiles[p];
		const auto [base_tax, base_production, base_manpower] = profile.development;
		const double development = double(base_tax + base_production + base_manpower);
		// The development static modifier's land_forcelimit / naval_forcelimit (0.1 each) are "affected by autonomy":
		// x (1 - autonomy), the capital's autonomy being 0 (CAPITAL_MAX_AUTONOMY).
		const double kept_development = development * (1.0 - (country.capital == p ? 0.0 : preview_effective_autonomy(catalog, p)) / 100.0);
		land_dev[owner] += kept_development;
		// The province's own land_forcelimit (goods such as grain's 0.5, buildings) is also kept x (1 - autonomy): inferred from the
		// saves, start regiments exact 588 of 665 (1444) and 532 (1445) against 586 and 528 unscaled; Lithuania 24 as in 1445.
		if(p < catalog.province_land_forcelimit.size()) land_extra[owner] += catalog.province_land_forcelimit[p] * (1.0 - (country.capital == p ? 0.0 : preview_effective_autonomy(catalog, p)) / 100.0);
		if(p < catalog.province_naval_forcelimit.size()) naval_extra[owner] += catalog.province_naval_forcelimit[p];
		if(profile.coastal) {
			coastal_dev[owner] += kept_development;
			sailors[owner] += catalog.province_sailors[p];
			// Country +0x1c70 (RefreshKnowledge FUN_14093fe30): its ports on the capital's continent (province +0x340).
			if(country.capital && country.capital < catalog.province_profiles.size() &&
					profile.continent == catalog.province_profiles[country.capital].continent) home_ports[owner] += 1;
		}
		// An occupied province pays its owner no tax (France 1577: -1.1% with, +19% at the `occupied` -50%).
		const bool occupied = p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != owner;
		if(occupied) continue;
		// Tax (FUN_140a10480, its callers pass no base term): base tax x max(0, local_tax_modifier + global_tax_modifier) x
		// (1 - autonomy). The province's local_tax_modifier holds the statics city (+0.25), core (+0.75), same_culture_group
		// (-0.15) or non_accepted_culture (-0.33), with buildings and province modifiers; a cored city of an accepted culture
		// sums to the 1 Mercator used before. Not here: unrest (-0.02 a point).
		double tax_terms = catalog.city_tax_term;
		// The intolerance static modifier: local_tax_modifier +0.1 x a negative tolerance of the province's religion (1445 save:
		// Mewar, Kong, Jolof, Kalinga ... -0.3 at heathen tolerance -3; the Indian sultanates' reform tolerance +3 cancels it).
		// Its trade_goods_size_modifier (+0.1) is applied to goods below, with the tolerance that keeps the legitimacy share.
		const double intolerance = std::min(0.0, preview_religion_tolerance(catalog, country, profile.religion_key));
		tax_terms += 0.1 * intolerance;
		if(std::ranges::find(profile.core_countries, owner) != profile.core_countries.end()) tax_terms += catalog.core_tax_term;
		if(!profile.culture_key.empty() && profile.culture_key != country.culture_key &&
				std::ranges::find(country.accepted_culture_keys, profile.culture_key) == country.accepted_culture_keys.end())
			tax_terms += !country.culture_key.empty() && catalog.culture_group_of(profile.culture_key) == catalog.culture_group_of(country.culture_key) ?
				catalog.same_group_tax_term : catalog.other_culture_tax_term;
		// A native tribe's capital adds the tribe's administrative development, whole units only, to its base tax (eu4.exe
		// FUN_140a0d6b0: tribe field +0x1c / 1000 * 1000 when the province is the owner's capital).
		const double tribe_tax = country.capital == p ? std::floor(preview_tribe_development(catalog, owner)[0]) : 0.0;
		catalog.province_tax[p] = (base_tax + tribe_tax) * std::max(0.0, tax_terms + catalog.province_local_tax[p] +
			preview_country_modifier(country, "global_tax_modifier") + preview_religion_modifier(catalog, country, "global_tax_modifier")) *
			(1.0 - (country.capital == p ? 0.0 : preview_effective_autonomy(catalog, p)) / 100.0); // CAPITAL_MAX_AUTONOMY 0
		tax[owner] += catalog.province_tax[p];
		const auto leader = production_leader.find(profile.goods_key);
		const bool leads = leader != production_leader.end() && leader->second.first == owner && leader->second.second > 0;
		// The intolerance static's trade_goods_size_modifier (+0.1 x a negative tolerance), with the tolerance including the
		// legitimacy static's share, unlike the tax term (inferred: 1445 save, Jenne, Kong, Wadai, Nupe and Mewar produce x 0.8 at
		// heathen tolerance -2 with it, where the tax term fits -3 without it; Jolof x 0.822). Comparison mode, production within
		// 2%: 553 -> 596 of 663.
		const double goods_intolerance = 0.1 * std::min(0.0, preview_religion_tolerance(catalog, country, profile.religion_key, true));
		const double goods = catalog.province_raw_goods[p] * (goods_factor(p, owner) + (leads ? 0.1 : 0.0) + goods_intolerance);
		// The trade value: goods x price x (1 + the province's trade_value_modifier: incense's province block +0.1, as the
		// Gulf of Aden's incense provinces show against the 1445 save). Production does not use it.
		catalog.province_goods_produced[p] = goods;
		catalog.province_trade_value[p] = goods * profile.goods_base_price *
			(1.0 + (p < catalog.province_trade_value_modifier.size() ? catalog.province_trade_value_modifier[p] : 0.0));
		catalog.province_production[p] = goods * profile.goods_base_price * (1 + preview_country_modifier(country, "production_efficiency") +
			catalog.province_local_efficiency[p]) * (1.0 - (country.capital == p ? std::min(capital_autonomy, profile.local_autonomy) : preview_effective_autonomy(catalog, p)) / 100.0);
		// Gold (goldtype, base price 0) pays gold income, not production: goods produced x NEconomy.GOLD_MINE_SIZE (40) x
		// (1 - autonomy), the capital's autonomy 0. 1445 save: 8 a year per base production for every gold country without
		// autonomy or modifiers (Habsburg's 0.7% autonomy 7.944).
		// The merchant republics' goods bonus does not count for gold (inferred: Serbia, Samboja (SMB) and Pegu (PGR) pay the plain
		// 8 a year per base production in the 1445 save, where the bonus gave them 14-20% more).
		if(profile.goods_key == "gold")
			gold[owner] += (goods - catalog.province_raw_goods[p] * merchant_bonus(p, owner)) * gold_mine_size * (1.0 - (country.capital == p ? std::min(capital_autonomy, profile.local_autonomy) : preview_effective_autonomy(catalog, p)) / 100.0);
		production[owner] += catalog.province_production[p];
		// Manpower (FUN_140a0b740, summed by FUN_14034d160): base manpower (+ a tribe's military development at its capital)
		// x BASE_MP_TO_MANPOWER (250 men) x max(0, efficiency) x (1 - autonomy), the static local_autonomy_multiplicative.
		// The efficiency is a sum, with no 1 of its own: the province's local_manpower_modifier (the statics land_province
		// +0.25, core +0.75, same_culture_group -0.15 or non_accepted_culture -0.33, buildings, modifiers, devastation x
		// -2.0) + the owner's global_manpower_modifier + manpower_in_true_faith_provinces (province religion = the owner's)
		// + manpower_in_own_culture / _accepted_culture / _culture_group_provinces by the province culture's class
		// (FUN_140280390 2 / 3 / 4). A cored land province of an accepted culture sums to 1, as before; devastated or
		// non-core land now gives what EU4 shows (Bohemia's 50-devastation provinces 0: 12,215 as in the 1444 save,
		// was 16,461). Not here: x 3 with extra_manpower_at_religious_war while at a religious war (+0x287e).
		{
			const double tribe = country.capital == p ? std::floor(preview_tribe_development(catalog, owner)[2]) : 0.0;
			double efficiency = catalog.land_manpower_term + (p < catalog.province_local_manpower.size() ? catalog.province_local_manpower[p] : 0.0) +
				preview_country_modifier(country, "global_manpower_modifier");
			if(std::ranges::find(profile.core_countries, owner) != profile.core_countries.end()) efficiency += catalog.core_manpower_term;
			if(!country.religion_key.empty() && profile.religion_key == country.religion_key) efficiency += preview_country_modifier(country, "manpower_in_true_faith_provinces");
			if(!profile.culture_key.empty()) {
				const bool own = profile.culture_key == country.culture_key;
				const bool accepted = !own && std::ranges::find(country.accepted_culture_keys, profile.culture_key) != country.accepted_culture_keys.end();
				const bool group = !own && !accepted && !country.culture_key.empty() && catalog.culture_group_of(profile.culture_key) == catalog.culture_group_of(country.culture_key);
				if(own) efficiency += preview_country_modifier(country, "manpower_in_own_culture_provinces");
				else if(accepted) efficiency += preview_country_modifier(country, "manpower_in_accepted_culture_provinces");
				else if(group) efficiency += preview_country_modifier(country, "manpower_in_culture_group_provinces");
				if(!own && !accepted) efficiency += group ? catalog.same_group_manpower_term : catalog.other_culture_manpower_term;
			}
			catalog.province_manpower[p] = (double(profile.development[2]) + tribe) * base_men * std::max(0.0, efficiency) *
				(1.0 - (country.capital == p ? 0.0 : preview_effective_autonomy(catalog, p)) / 100.0);
		}
		men[owner] += catalog.province_manpower[p];
	}
	std::vector<double> land_raw(catalog.countries.size(), 0.0);
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& country = catalog.countries[id];
		if(!country.owned) continue;
		auto& e = country.economy;
		const bool subject = id < is_subject.size() && is_subject[id];
		const double tax_modifier = preview_country_modifier(country, "global_tax_modifier");
		// Flat yearly tax income (all_nations' 12, events) is not scaled by the tax modifier: Kaunas (one province of base tax 3,
		// its ideas' +0.3) has 12 + 3 x 1.3 = 15.9 a year in the 1445.2.2 save. Unscaled, 273 of 665 countries' tax is within
		// 2% of that save; scaled, 255.
		e.monthly_tax = (tax[id] + preview_country_modifier(country, "global_tax_income")) / 12.0;
		(void)tax_modifier;
		e.monthly_production = production[id] / 12.0;
		e.monthly_gold = gold[id] / 12.0;
		// 250 men per base manpower plus global_manpower thousands (base_values: 10): vanilla 1445, 567 of 665 within 1%.
		// Max manpower (FUN_14034d160): the provinces (their efficiency holds global_manpower_modifier) + global_manpower
		// (base_values: 10 thousand) x (1 + global_manpower_modifier), at least 1000. Not here: a further term from
		// FUN_14070ba10, also scaled by the modifier.
		e.max_manpower = std::max(1000.0, men[id] + preview_country_modifier(country, "global_manpower") * 1000.0 *
			(1 + preview_country_modifier(country, "global_manpower_modifier")));
		// The pool refills over NMilitary.MAX_MANPOWER (10) years, at least MIN_MONTHLY_MANPOWER (0.1 thousand) a month.
		e.monthly_manpower = std::max(catalog.defines.get("NMilitary.MIN_MONTHLY_MANPOWER", 0.1) * 1000.0, e.max_manpower / (12.0 * catalog.defines.get("NMilitary.MAX_MANPOWER", 10.0))) * (1 + preview_country_modifier(country, "manpower_recovery_speed"));
		// CalcMaxSailors (FUN_14034dea0): the provinces' sailors (FUN_140a0c6d0: local_sailors x (1 + local_sailors_modifier +
		// global_sailors_modifier), so the national modifier scales the provinces only) plus global_sailors, in whole sailors
		// ((x / 1000) x 1000 in fixed point), at least 100 with a port on the capital's continent (+0x1c70).
		e.max_sailors = std::floor(sailors[id] * (1 + preview_country_modifier(country, "global_sailors_modifier")) +
			preview_country_modifier(country, "global_sailors") + 1e-6);
		if(home_ports[id] > 0) e.max_sailors = std::max(e.max_sailors, 100.0);
		// Like manpower: NMilitary.MAX_SAILORS (10) years to refill, at least MIN_MONTHLY_SAILORS (5) a month.
		e.monthly_sailors = std::max(catalog.defines.get("NMilitary.MIN_MONTHLY_SAILORS", 5.0), e.max_sailors / (12.0 * catalog.defines.get("NMilitary.MAX_SAILORS", 10.0))) * (1 + preview_country_modifier(country, "sailors_recovery_speed"));
		// all_nations (+6 land, +12 naval, in the country modifiers), development (+0.1 each), vassal_subject and
		// march_subject (+1 each). France 1445 (five appanages, which add nothing): 31.2 here against the live 35, open.
		e.land_force_limit = (development_land_limit * land_dev[id] + land_extra[id] +
			vassal_land_limit * (id < vassal_counts.size() ? vassal_counts[id] : 0) * (1 + preview_country_modifier(country, "vassal_forcelimit_bonus")) +
			preview_country_modifier(country, "land_forcelimit")) *
			(1 + preview_country_modifier(country, "land_forcelimit_modifier"));
		e.naval_force_limit = (development_naval_limit * coastal_dev[id] + naval_extra[id] + preview_country_modifier(country, "naval_forcelimit") +
			(subject ? subject_naval_limit : 0.0)) *
			(1 + preview_country_modifier(country, "naval_forcelimit_modifier"));
		// The game keeps whole force limits, at least 1 (eu4.exe FUN_140347b60 and FUN_140347dd0 floor the modified sum).
		land_raw[id] = e.land_force_limit;
		e.land_force_limit = std::max(1.0, std::floor(e.land_force_limit));
		e.naval_force_limit = std::max(1.0, std::floor(e.naval_force_limit));
		e.known = true;
	}
	// A subject passes forcelimit_to_overlord (vassal 0.1, march 0.2, daimyo_vassal 0.1 through copy_from ...) of its
	// force limit to its overlord's base, under the overlord's modifier (common/subject_types: "percent of subject FL to
	// use as base for modifiers"; the base is the subject's own, not including its subjects').
	std::vector<double> share_in(catalog.countries.size(), 0.0);
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto const& c = catalog.countries[id];
		if(!c.owned || !c.overlord || c.overlord >= catalog.countries.size()) continue;
		const auto found = catalog.subject_forcelimit_share.find(c.subject_type);
		if(found != catalog.subject_forcelimit_share.end() && found->second > 0) share_in[c.overlord] += found->second * c.economy.land_force_limit;
	}
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		if(share_in[id] <= 0) continue;
		auto& c = catalog.countries[id];
		// vassal_forcelimit_bonus (nayankara_reform 1) multiplies both vassal terms, the static +1 and this share (inferred:
		// Orissa's four vassals give 15.5 + 4 + 1.3 = 22.1, the saves' 16 regiments; 16 without it gave 12). Applied to every
		// subject's share here; only vassals were checked.
		c.economy.land_force_limit = std::max(1.0, std::floor(land_raw[id] + share_in[id] * (1 + preview_country_modifier(c, "vassal_forcelimit_bonus")) *
			(1 + preview_country_modifier(c, "land_forcelimit_modifier"))));
	}
}

// Fills catalog.countries[*].economy from owned, controlled provinces at the start date. Autonomy at the start is 0
// (Mercator does not yet model it); local autonomy lowers tax, production and manpower in EU4.
inline void compute_preview_economy(preview_catalog& catalog, preview_economy_inputs const& inputs,
		std::vector<unsigned> const& vassal_counts, std::vector<bool> const& is_subject) {
	if(!inputs.rules) return;
	auto const& rules = *inputs.rules;
	// Every country has the static `all_nations` (global_tax_income 12, land_forcelimit 6, naval_forcelimit 12); the 12 is
	// the flat national tax the calibration found by fitting. `subject_nation` (-6, -3, -6) is not applied: with it the
	// 1444 appanages' tax was 24-31% low against the vanilla 1445 save, and the subjects fit without it.
	// Its naval force limit does apply: with naval_forcelimit -6 the 1444 subjects' start fleets (0.9 x the limit) match
	// the save, where 40 of them were 5 ships high without it. Its land -3 does not (start armies exact
	// for 401 countries with it, 423 without).
	const double subject_naval_limit = 0.0; // subject types' modifier_subject now come in through start_modifiers (import)
	for(size_t id = 1; id < catalog.countries.size(); ++id)
		if(const auto found = rules.static_modifiers.find("all_nations"); found != rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) catalog.countries[id].start_modifiers[key] += value;
	const auto static_value = [&](char const* name, char const* key) {
		const auto found = rules.static_modifiers.find(name);
		return found == rules.static_modifiers.end() ? 0.0 : found->second.value(key);
	};
	// Every country starts as the AI's: ai_nation gives it an extra diplomat (the player's country gives it back on entry).
	catalog.ai_nation_diplomats = static_value("ai_nation", "diplomats");
	catalog.ai_nation_leader_pool = static_value("ai_nation", "free_leader_pool");
	catalog.forcelimit_land_leader_pool = static_value("land_forcelimit", "free_land_leader_pool");
	catalog.forcelimit_navy_leader_pool = static_value("naval_forcelimit", "free_navy_leader_pool");
	catalog.city_tax_term = static_value("city", "local_tax_modifier");
	catalog.core_tax_term = static_value("core", "local_tax_modifier");
	catalog.same_group_tax_term = static_value("same_culture_group", "local_tax_modifier");
	catalog.other_culture_tax_term = static_value("non_accepted_culture", "local_tax_modifier");
	catalog.land_manpower_term = static_value("land_province", "local_manpower_modifier");
	catalog.core_manpower_term = static_value("core", "local_manpower_modifier");
	catalog.same_group_manpower_term = static_value("same_culture_group", "local_manpower_modifier");
	catalog.other_culture_manpower_term = static_value("non_accepted_culture", "local_manpower_modifier");
	for(auto const& [name, terms] : {std::pair{"positive_stability", &catalog.positive_stability}, std::pair{"negative_stability", &catalog.negative_stability}})
		if(const auto found = rules.static_modifiers.find(name); found != rules.static_modifiers.end()) *terms = found->second.modifiers;
	if(const auto found = rules.static_modifiers.find("inflation"); found != rules.static_modifiers.end()) catalog.inflation_terms = found->second.modifiers;
	for(size_t id = 1; id < catalog.countries.size(); ++id) catalog.countries[id].diplomats += catalog.ai_nation_diplomats;
	const double development_land_limit = static_value("development", "land_forcelimit");
	const double development_naval_limit = static_value("development", "naval_forcelimit");
	const double vassal_land_limit = static_value("vassal_subject", "land_forcelimit");
	catalog.economy_constants = {development_land_limit, development_naval_limit, vassal_land_limit, subject_naval_limit, vassal_counts, is_subject};
	const size_t provinces = catalog.owners.size();
	catalog.province_local_tax.assign(provinces, 0.0);
	catalog.province_local_manpower.assign(provinces, 0.0);
	catalog.province_raw_goods.assign(provinces, 0.0);
	catalog.province_local_goods.assign(provinces, 0.0);
	catalog.province_trade_value_modifier.assign(provinces, 0.0);
	catalog.province_local_efficiency.assign(provinces, 0.0);
	catalog.province_land_forcelimit.assign(provinces, 0.0);
	catalog.province_naval_forcelimit.assign(provinces, 0.0);
	catalog.province_governing_local.assign(provinces, 0.0);
	catalog.province_local_unrest.assign(provinces, 0.0);
	catalog.province_governing_increase.assign(provinces, 0.0);
	catalog.province_manpower.assign(provinces, 0.0);
	catalog.province_sailors.assign(provinces, 0.0);
	// Start autonomy beyond history (fitted to the 1444.11.13 save, exact for 2163 of its 2472 owned provinces; not traced
	// in eu4.exe): M x (culture + religion + cores), added to the history's add_local_autonomy, at most 100. Culture: 0
	// for the owner's primary culture, 2.5 for an accepted one, 5 otherwise. Religion: 5 when the province's religion is
	// of another group than the owner's. Cores: 1 for each other country's core. M: 2 for a rank 1 (duchy) owner, else
	// 1. Capitals keep it (the save stores Edirne's 8.5) and count as 0 where autonomy is used (CAPITAL_MAX_AUTONOMY).
	// The misses are mostly provinces whose owner changed on the start date (100) and DLC history blocks.
	for(size_t p = 1; p < provinces && p < catalog.province_profiles.size(); ++p) {
		const unsigned owner = catalog.owners[p];
		if(!owner || owner >= catalog.countries.size()) continue;
		auto& profile = catalog.province_profiles[p];
		auto const& country = catalog.countries[owner];
		double term = 0;
		if(!profile.culture_key.empty() && profile.culture_key != country.culture_key)
			term += std::ranges::find(country.accepted_culture_keys, profile.culture_key) != country.accepted_culture_keys.end() ? 2.5 : 5.0;
		if(!profile.religion_key.empty() && !country.religion_key.empty() &&
				catalog.religion_group_of(profile.religion_key) != catalog.religion_group_of(country.religion_key)) term += 5.0;
		for(const auto core : profile.core_countries) if(core != owner) term += 1.0;
		profile.local_autonomy = std::min(100.0, profile.local_autonomy + (country.rank == 1 ? 2.0 : 1.0) * term);
	}
	for(size_t p = 1; p < provinces && p < catalog.province_profiles.size(); ++p) {
		auto const& profile = catalog.province_profiles[p];
		const auto [base_tax, base_production, base_manpower] = profile.development;
		const double development = double(base_tax + base_production + base_manpower);
		catalog.province_local_tax[p] = preview_province_local(rules, profile, "local_tax_modifier");
		catalog.province_local_manpower[p] = preview_province_local(rules, profile, "local_manpower_modifier");
		{
			auto& own = catalog.province_profiles[p];
			own.local_development_cost += preview_province_local(rules, profile, "local_development_cost");
			own.local_build_cost = preview_province_local(rules, profile, "local_build_cost");
			own.local_build_time = preview_province_local(rules, profile, "local_build_time");
			own.local_great_project_upgrade_cost = preview_province_local(rules, profile, "local_great_project_upgrade_cost");
			own.local_great_project_upgrade_time = preview_province_local(rules, profile, "local_great_project_upgrade_time");
			own.local_development_cost_modifier = preview_province_local(rules, profile, "local_development_cost_modifier");
			own.local_core_creation = preview_province_local(rules, profile, "local_core_creation");
			own.local_state_maintenance = preview_province_local(rules, profile, "local_state_maintenance_modifier");
			if(const auto goods = rules.goods_province.find(profile.goods_key); goods != rules.goods_province.end())
				own.local_state_maintenance += goods->second.value("local_state_maintenance_modifier");
		}
		const unsigned holder = p < catalog.owners.size() ? catalog.owners[p] : 0u;
		const bool capital = holder && holder < catalog.countries.size() && catalog.countries[holder].capital == p; // CAPITAL_MAX_AUTONOMY 0
		const double kept = 1.0 - (capital ? 0.0 : profile.local_autonomy) / 100.0; // static local_autonomy_multiplicative: tax, production, manpower, sailors x (1 - autonomy)
		// Likewise the tribe's diplomatic development is added to the capital's base production (FUN_140a0dff0, field +0x20).
		const double tribe_production = capital ? std::floor(preview_tribe_development(catalog, holder)[1]) : 0.0;
		catalog.province_raw_goods[p] = (base_production + tribe_production) * 0.2 + inputs.manufactory_goods_factor * preview_province_local(rules, profile, "trade_goods_size", true);
		// Province modifiers' flat trade_goods_size (coffea_arabica_modifier +3, skanemarket +2 ...): goods produced.
		for(auto const& name : profile.modifiers)
			if(const auto modifier = rules.event_modifiers.find(name); modifier != rules.event_modifiers.end())
				catalog.province_raw_goods[p] += modifier->second.value("trade_goods_size");
		catalog.province_local_goods[p] = preview_province_local(rules, profile, "trade_goods_size_modifier");
		catalog.province_trade_value_modifier[p] = preview_province_local(rules, profile, "trade_value_modifier");
		catalog.province_local_efficiency[p] = preview_province_local(rules, profile, "local_production_efficiency");
		// Province-scope force limit terms: the trade good's province block and buildings / province modifiers.
		catalog.province_land_forcelimit[p] = profile.goods_land_forcelimit + preview_province_local(rules, profile, "land_forcelimit");
		catalog.province_naval_forcelimit[p] = profile.goods_naval_forcelimit + preview_province_local(rules, profile, "naval_forcelimit");
		catalog.province_governing_local[p] = preview_province_local(rules, profile, "local_governing_cost");
		catalog.province_local_unrest[p] = preview_province_local(rules, profile, "local_unrest");
		catalog.province_governing_increase[p] = preview_province_local(rules, profile, "local_governing_cost_increase");
		// 125 men per base manpower x (1 + the static land_province (+0.25) and core (+0.75, the owner's core) + the culture
		// term (same_culture_group -0.15 or non_accepted_culture -0.33 against the owner's primary and accepted cultures) +
		// buildings and province modifiers) x (1 - autonomy). With the culture and core terms Castile, England, Aragon and
		// the Ottomans come within 1% of the 1444 save (a flat 250 per point matched only cored primary-culture land).
		double culture_term = 0, core_term = 0;
		if(holder && holder < catalog.countries.size()) {
			auto const& owner = catalog.countries[holder];
			if(std::ranges::find(profile.core_countries, holder) != profile.core_countries.end()) core_term = preview_static_value(rules, "core", "local_manpower_modifier");
			const bool accepted = profile.culture_key.empty() || profile.culture_key == owner.culture_key ||
				std::ranges::find(owner.accepted_culture_keys, profile.culture_key) != owner.accepted_culture_keys.end();
			if(!accepted)
				culture_term = catalog.culture_group_of(profile.culture_key) == catalog.culture_group_of(owner.culture_key) && !owner.culture_key.empty() ?
					preview_static_value(rules, "same_culture_group", "local_manpower_modifier") : preview_static_value(rules, "non_accepted_culture", "local_manpower_modifier");
		}
		// A native tribe's capital adds the tribe's military development, whole units only, to the base manpower (eu4.exe
		// FUN_140a0b740: tribe field +0x24 / 1000 * 1000). 108 native countries were 0.25 thousand short of the 1444.11.13
		// save's max_manpower without it.
		const double tribe_manpower = capital ? std::floor(preview_tribe_development(catalog, holder)[2]) : 0.0;
		catalog.province_manpower[p] = (base_manpower + tribe_manpower) * 125.0 * (1 + preview_static_value(rules, "land_province", "local_manpower_modifier") + core_term + culture_term +
			preview_province_local(rules, profile, "local_manpower_modifier")) * kept;
		// The development static modifier's local_sailors (60 per point, ports only).
		if(profile.coastal) catalog.province_sailors[p] = development * 60.0 * (1 + preview_province_local(rules, profile, "local_sailors_modifier")) * kept;
	}
	preview_aggregate_economy(catalog);
}

// Moves a country to a new stability level (EU4: positive_stability once per point above 0, negative_stability once per
// point below). Takes the old level's terms off its modifiers and adds the new level's, then updates the tax the
// changed global_tax_modifier gives: owned, unoccupied provinces' base tax.
inline thread_local char const* preview_stab_reason = "other";
inline thread_local char const* preview_stab_event = "";
inline void preview_set_stability(preview_catalog& catalog, unsigned id, double level) {
	if(id >= catalog.countries.size()) return;
	auto& country = catalog.countries[id];
	{ static const bool dbg = std::getenv("MERCATOR_STAB_DEBUG") != nullptr; if(dbg && level < country.stability) std::fprintf(stderr, "stabloss %s %s %.0f\n", country.tag.c_str(), preview_stab_reason, level); preview_stab_reason = "other"; }
	const double before = preview_country_modifier(country, "global_tax_modifier");
	const auto apply = [&](double stability, double sign) {
		auto const& terms = stability > 0 ? catalog.positive_stability : catalog.negative_stability;
		// Scaled by the signed level, like every level static: negative_stability's global_unrest -2 is +2 at -1, its
		// interest -1 is +1 (1445 save: the countries at -1 after a ruler's death are 2 more restless).
		for(auto const& [key, value] : terms) country.start_modifiers[key] += sign * stability * value;
	};
	apply(country.stability, -1.0);
	country.stability = level;
	apply(country.stability, 1.0);
	const double change = preview_country_modifier(country, "global_tax_modifier") - before;
	if(change == 0.0 || !country.economy.known) return;
	double base = 0; // the flat global_tax_income is not scaled by the tax modifier
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size() && p < catalog.province_tax.size(); ++p) {
		if(catalog.owners[p] != id || (p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != id)) continue;
		const double province_base = catalog.province_profiles[p].development[0];
		catalog.province_tax[p] += province_base * change;
		base += province_base;
	}
	country.economy.monthly_tax += base * change / 12.0;
}
}
}
