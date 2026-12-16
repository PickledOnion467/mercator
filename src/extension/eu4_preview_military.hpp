#pragma once

// EU4's land and naval quality and the starting armies and fleets, from the installed rules. See
// docs/MILITARY_SYSTEM_PLAN.md for what each rule was checked against.
namespace extension {
namespace {
struct preview_military_rules {
	// Shares of the land and naval force limits; negative: NCountry.STARTING_ARMY_SIZE / STARTING_FLEET_SIZE from the
	// resolved defines (0.75 / 0.9 in vanilla).
	double starting_army_size = -1;
	double starting_fleet_size = -1;
	// Measured in the 1444 save (France, England, Castile, Ottomans, Austria, Portugal, Orleans): armies of up to about
	// 15 regiments, about 2 cavalry per 7 regiments, fleets about 15% heavy ships and 28% light ships, the rest
	// transports. EU4's own split is compiled into the game.
	unsigned army_split = 15;
};

// Sum of an absolute technology value (land_morale, military_tactics, infantry_fire ...) over levels 0..level.
inline double preview_tech_sum(std::vector<preview_technology> const& tree, unsigned level, std::string_view key) {
	double total = 0;
	for(size_t i = 0; i <= level && i < tree.size(); ++i)
		for(auto const& [name, value] : tree[i].modifiers) if(name == key) total += value;
	return total;
}

// Start army and navy tradition (eu4.exe country start FUN_1402e64f0, in thousandths; literals 0.05, 0.02 and 1.25 read
// from the exe at 141dc151c, 141dc1500, 141dc1634):
// - army = 50 + 20 x the ruler's military skill (ruler +0x50);
// - navy = r x (50 + 20 x the ruler's diplomatic skill (+0x4c)) / 1000, r = min(1000, 3 x ports (+0x1c70) x 1000 /
//   provinces (+0x1344));
// - at war (+0x289b) each x 1250 / 1000; then x 100 (army 5 + 2 x MIL tradition in peace).
inline void preview_start_traditions(preview_catalog& catalog, unsigned id) {
	auto& country = catalog.countries[id];
	long provinces = 0, ports = 0;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		if(catalog.owners[p] != id || catalog.province_profiles[p].kind != preview_province_kind::land) continue;
		++provinces;
		ports += catalog.province_profiles[p].coastal ? 1 : 0;
	}
	const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& war) {
		return std::ranges::find(war.attackers, id) != war.attackers.end() || std::ranges::find(war.defenders, id) != war.defenders.end();
	});
	const long mil = country.ruler.empty() ? 0 : long(country.ruler_skills[2]);
	const long dip = country.ruler.empty() ? 0 : long(country.ruler_skills[1]);
	long army = 50 + mil * 1000 * 20 / 1000;
	const long r = provinces ? std::min(1000L, ports * 1000 * 1000 / (provinces * 1000) * 3) : 0;
	long navy = r * (dip * 1000 * 20 / 1000 + 50) / 1000;
	if(at_war) { army = army * 1250 / 1000; navy = navy * 1250 / 1000; }
	country.military.army_tradition = double(army * 100) / 1000.0;
	country.navy_tradition = double(navy * 100) / 1000.0;
}
// Discipline, morale, tactics, combat width and damage multipliers. Technology gives absolute land and naval morale
// (2.0 at military level 0, +0.5 at levels 3 and 4); ideas and other sources add percentages on top. Starting
// regiments stand at that maximum morale (1444 save: France 2.78 from 2.5 base).
inline void compute_preview_military(preview_catalog& catalog, std::array<std::vector<preview_technology>, 3> const& tech) {
	for(auto& country : catalog.countries) {
		if(!country.owned) continue;
		auto& m = country.military;
		const auto level = country.technology_level;
		const auto mod = [&](char const* key) { return preview_country_modifier(country, key); };
		const double land_base = preview_tech_sum(tech[2], level, "land_morale");
		const double naval_base = preview_tech_sum(tech[1], level, "naval_morale");
		preview_start_traditions(catalog, unsigned(&country - catalog.countries.data()));
		m.discipline = 1 + mod("discipline");
		m.land_morale = land_base * (1 + (mod("land_morale") - land_base) + .25 * m.army_tradition / 100.0);
		m.naval_morale = naval_base * (1 + (mod("naval_morale") - naval_base));
		// EU4 multiplies military tactics by discipline. The data defines no base; the live France Military tab at military
		// technology 3 showed 0.5 where technology adds nothing until level 4, so the base is 0.5.
		m.military_tactics = (.5 + preview_tech_sum(tech[2], level, "military_tactics")) * m.discipline;
		m.combat_width = mod("combat_width");
		m.fire = {mod("infantry_fire"), mod("cavalry_fire"), mod("artillery_fire")};
		m.shock = {mod("infantry_shock"), mod("cavalry_shock"), mod("artillery_shock")};
		m.known = true;
	}
}

inline double preview_supply_limit(preview_catalog const& catalog, uint16_t province, unsigned owner); // eu4_preview_military_sim.hpp
inline void generate_preview_armies(preview_catalog& catalog, preview_military_rules const& rules = {}) {
	const double army_size = rules.starting_army_size >= 0 ? rules.starting_army_size : catalog.defines.get("NCountry.STARTING_ARMY_SIZE", 0.75);
	const double fleet_size = rules.starting_fleet_size >= 0 ? rules.starting_fleet_size : catalog.defines.get("NCountry.STARTING_FLEET_SIZE", 0.9);
	const double at_war_size = catalog.defines.get("NCountry.STARTING_ARMY_SIZE_AT_WAR", 1.0); // also the rebel-threat approximation
	catalog.armies.clear();
	std::unordered_map<std::string, uint16_t> by_key;
	for(size_t i = 0; i < catalog.unit_types.size(); ++i) by_key.emplace(catalog.unit_types[i].key, uint16_t(i));
	const auto type_of = [&](preview_country const& country, size_t kind) -> int {
		const auto found = by_key.find(country.unit_keys[kind]);
		return found == by_key.end() ? -1 : found->second;
	};
	// Owned, controlled provinces per country by development (most first); the capital leads.
	std::vector<std::vector<uint16_t>> provinces(catalog.countries.size());
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const auto owner = catalog.owners[p];
		if(owner && owner < provinces.size() && (p >= catalog.controllers.size() || !catalog.controllers[p] || catalog.controllers[p] == owner))
			provinces[owner].push_back(uint16_t(p));
	}
	const auto development = [&](uint16_t p) {
		auto const& d = catalog.province_profiles[p].development;
		return d[0] + d[1] + d[2];
	};
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& country = catalog.countries[id];
		auto& owned = provinces[id];
		if(!country.owned || !country.economy.known || owned.empty()) continue;
		std::ranges::stable_sort(owned, std::greater{}, development);
		if(const auto capital = std::ranges::find(owned, country.capital); capital != owned.end()) std::rotate(owned.begin(), capital, capital + 1);
		unsigned names_used = 0;
		const auto next_name = [&](std::vector<std::wstring> const& names, wchar_t const* fallback) {
			const auto n = names_used++;
			if(n < names.size()) return names[n];
			return std::wstring(fallback) + L" " + std::to_wstring(n + 1);
		};
		// Land: STARTING_ARMY_SIZE x force limit, split into armies of up to `army_split` at the capital and the
		// next most developed provinces.
		const int infantry = type_of(country, 0), cavalry = type_of(country, 1);
		auto by_manpower = owned;
		std::ranges::stable_sort(by_manpower, std::greater{}, [&](uint16_t p) { return catalog.province_profiles[p].development[2]; });
		size_t raised = 0;
		std::unordered_map<uint16_t, unsigned> raised_in;
		// EU4's start army (eu4.exe FUN_1403771b0), in thousandths: STARTING_ARMY_SIZE (0.75; STARTING_ARMY_SIZE_AT_WAR 1.0 at
		// war) x the land force limit, at least one regiment and at most the whole limit. The first infantry cost /
		// (infantry + cavalry cost) of them are cavalry (2/7 at base costs; cost modifiers shift it), the rest infantry;
		// artillery would take the next tenth, but no country has it at the start.
		const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& war) {
			return std::ranges::find(war.attackers, unsigned(id)) != war.attackers.end() || std::ranges::find(war.defenders, unsigned(id)) != war.defenders.end();
		});
		// EU4 raises the start armies before the emperor's states_in_hre / free_cities_in_hre (+0.5 force limit each)
		// apply; here they may already be in the force limit (the armies are raised once the map is ready), so the
		// emperor's limit is taken without them. 1445 save: Austria 18 regiments (0.75 x 23), not 46 (0.75 x 62).
		double land_limit = country.economy.land_force_limit;
		if(id == catalog.emperor_bonus_holder) {
			double bonus = 0;
			for(auto [name, times] : {std::pair{"states_in_hre", catalog.emperor_bonus_states}, std::pair{"free_cities_in_hre", catalog.emperor_bonus_free}})
				if(const auto terms = catalog.named_modifiers.find(name); terms != catalog.named_modifiers.end())
					for(auto const& [key, value] : terms->second) if(key == "land_forcelimit") bonus += value * times;
			const auto mod = country.start_modifiers.find("land_forcelimit_modifier");
			land_limit = std::max(1.0, std::floor(land_limit - bonus * (1.0 + (mod != country.start_modifiers.end() ? mod->second : 0.0))));
		}
		const long limit_milli = long(std::floor(land_limit * 1000.0));
		// STARTING_ARMY_SIZE_REBEL_THREAT (0.05) x the country's rebel threat (country +0x1988, not traced) is added when
		// one of its provinces is held by rebels (FUN_1403771b0). Approximated as the whole force limit: MER and ETH, the
		// 1444 save's two such countries with armies, start at their full limit (13 of 13, 18 of 18).
		bool rebel_threat = false;
		for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size() && !rebel_threat; ++p)
			if(catalog.owners[p] == unsigned(id) && catalog.controllers[p] && catalog.controllers[p] < catalog.countries.size() && catalog.countries[catalog.controllers[p]].tag == "REB") rebel_threat = true;
		const long regiments_milli = std::min(std::max(1000L, long(std::floor((at_war || rebel_threat ? at_war_size : army_size) * limit_milli))),
			std::max(1000L, limit_milli / 1000 * 1000));
		const unsigned regiments = unsigned(regiments_milli / 1000);
		const auto start_modifier = [&](char const* key) {
			const auto found = country.start_modifiers.find(key);
			return found == country.start_modifiers.end() ? 0.0 : found->second;
		};
		const double infantry_cost = 10.0 * std::max(.2, 1.0 + start_modifier("infantry_cost") + start_modifier("global_regiment_cost"));
		const double cavalry_cost = 25.0 * std::max(.2, 1.0 + start_modifier("cavalry_cost") + start_modifier("global_regiment_cost"));
		const long cavalry_share_milli = long(std::floor(infantry_cost * 1000.0 / (infantry_cost + cavalry_cost)));
		// Without an infantry type the infantry share goes to cavalry (FUN_1403771b0: the cavalry share plus the infantry
		// one), so every start regiment is cavalry (Anbennar's centaurs, Harbor #463).
		const unsigned cavalry_total = cavalry < 0 ? 0 : infantry < 0 ? regiments : unsigned(cavalry_share_milli * regiments_milli / 1000 / 1000);
		const bool raises = infantry >= 0 || cavalry >= 0;
		country.military.manpower = country.economy.max_manpower;
		country.military.sailors = country.economy.max_sailors;
		// The start draw (FUN_1402e8ed0, applied through SetManpower FUN_14034ce80): the pool loses min(count x 500 / 1000,
		// manpower / 2), the count being FUN_1403771b0's 400 for each start regiment it creates, so 200 men a regiment.
		// The setup (FUN_140773b20) then runs the monthly update FUN_14075d690 twice; each runs CalcManpowerIncrease
		// (FUN_14032a2a0: + the monthly increase, at most up to the maximum).
		if(raises) country.military.manpower -= std::min(200.0 * regiments, country.military.manpower / 2.0);
		country.setup_manpower = country.military.manpower;
		for(int month = 0; month < 2; ++month)
			country.military.manpower = std::max(country.military.manpower, std::min(country.economy.max_manpower, country.military.manpower + country.economy.monthly_manpower));
		// EU4's game start (decompiled: SetTreasury 0, then ChangeTreasury by max(2 x the country's tax figure, 50 ducats)).
		// Against the 1444 save two days in: median error 3.3%, 449 of 665 countries within 5%.
		country.military.treasury = std::max(2.0 * country.economy.monthly_tax, 50.0);
		for(size_t k = 0; k < 3; ++k) country.military.power[k] = 14.0 * preview_monthly_power(catalog.defines, country, k);
		// The AI's short-term pool at the setup (FUN_1402e64f0: + the month's gain with the 12 months of power; the AI
		// object starts at 0).
		for(size_t k = 0; k < 3; ++k) {
			country.ai_pool[k] = 0;
			preview_ai_pool_add(catalog.defines, country, k, int(preview_monthly_power(catalog.defines, country, k)));
		}
		const bool subject = std::ranges::any_of(catalog.countries, [&](auto const& other) {
			return std::ranges::any_of(other.subjects, [&](auto const& s) { return s.first < catalog.countries.size() && &catalog.countries[s.first] == &country; });
		});
		country.prestige = subject ? -5.0 : 5.0;
		// EU4's grouping and placement (FUN_1403763a0; docs/EU4_DECOMPILED_RULES.md "Start army composition and placement"),
		// once the province graph exists (the import-time call, before it, keeps the development order below).
		const bool graph = catalog.neighbors.size() >= catalog.province_profiles.size() && catalog.neighbors.size() > 1;
		if(raises && regiments && graph) {
			std::unordered_set<uint16_t> mine(owned.begin(), owned.end());
			auto ordered = owned;
			std::ranges::sort(ordered);
			// Controller areas: contiguous controlled provinces, taken in the order of their lowest province (the list's
			// order in eu4.exe is not traced).
			std::vector<std::vector<uint16_t>> areas;
			std::unordered_map<uint16_t, size_t> area_of;
			for(const auto start : ordered) {
				if(area_of.contains(start)) continue;
				std::vector<uint16_t> area{start};
				area_of.emplace(start, areas.size());
				for(size_t i = 0; i < area.size(); ++i)
					for(const auto n : catalog.neighbors[area[i]])
						if(mine.contains(n) && !area_of.contains(n)) { area_of.emplace(n, areas.size()); area.push_back(n); }
				std::ranges::sort(area);
				areas.push_back(std::move(area));
			}
			const auto owner_of = [&](uint16_t q) { return q < catalog.owners.size() ? catalog.owners[q] : 0u; };
			// A hostile country: one at war with this one (taken for eu4.exe's +0x1548 list), or rebels, pirates, natives.
			const auto hostile = [&](unsigned o) {
				if(!o || o == unsigned(id) || o >= catalog.countries.size()) return false;
				auto const& tag = catalog.countries[o].tag;
				if(tag == "REB" || tag == "PIR" || tag == "NAT") return true;
				return std::ranges::any_of(catalog.wars, [&](auto const& w) {
					const auto in = [](auto const& side, unsigned x) { return std::ranges::find(side, x) != side.end(); };
					return (in(w.attackers, unsigned(id)) && in(w.defenders, o)) || (in(w.defenders, unsigned(id)) && in(w.attackers, o));
				});
			};
			const auto hostile_neighbours = [&](uint16_t q) {
				int count = 0;
				for(const auto n : catalog.neighbors[q]) if(hostile(owner_of(n))) ++count;
				return count;
			};
			const auto supply_milli = [&](uint16_t q) { return long(std::floor(preview_supply_limit(catalog, q, unsigned(id)) * 1000.0)); };
			const auto fort_level = [&](uint16_t q) { return (q < catalog.fort_levels.size() ? 2 * int(catalog.fort_levels[q]) : 0) + (q == country.capital ? 1 : 0); };
			const auto in_state = [&](uint16_t q) {
				return catalog.states.empty() || catalog.states.contains(catalog.province_profiles[q].area_key + "|" + std::to_string(id));
			};
			// FUN_140375de0: the best province of the area not yet used, and the army's weight.
			const auto pick = [&](std::vector<uint16_t> const& area, std::vector<uint16_t> const& used) -> std::pair<uint16_t, long> {
				uint16_t best = 0;
				long best_score = 0, weight = 0;
				bool hostile_border = false;
				for(const auto q : area) {
					if(std::ranges::find(used, q) != used.end()) continue;
					weight += long(catalog.province_profiles[q].development[0]); // base tax (province +0x3e4)
					const int foes = hostile_neighbours(q);
					hostile_border = hostile_border || foes > 0;
					const long score = supply_milli(q) + 2000L * fort_level(q) + 1000L + 10000L * foes;
					if(best_score < score) { best_score = score; best = q; }
				}
				if(!best) return {0, 0};
				if(hostile_border) weight += supply_milli(best) / 1000;
				if(!in_state(best)) weight /= 10;
				return {best, weight};
			};
			const uint16_t capital = mine.contains(country.capital) ? country.capital : ordered.front();
			const auto capital_area = area_of.contains(capital) ? std::optional<size_t>(area_of.at(capital)) : std::nullopt;
			const unsigned needed = (regiments + rules.army_split - 1) / rules.army_split;
			struct slot { uint16_t province; long weight; };
			std::vector<slot> slots{{capital, capital_area ? pick(areas[*capital_area], {}).second : long(catalog.province_profiles[capital].development[0])}};
			long supply_sum = supply_milli(capital) / 1000 * 1000;
			const auto done = [&] { return slots.size() >= needed && supply_sum >= long(regiments) * 1000; };
			const bool one_per_area = long(regiments) * 1000 / long(areas.size()) < 10000;
			for(size_t a = 0; a < areas.size() && !done(); ++a) {
				auto const& area = areas[a];
				const bool hostile_area = std::ranges::any_of(area, [&](uint16_t q) { return hostile_neighbours(q) > 0; });
				if(!hostile_area && area.size() <= 5) continue;
				const int quota = std::max(1, int(area.size()) / 8) - (capital_area && a == *capital_area ? 1 : 0);
				std::vector<uint16_t> used{capital};
				for(int k = 0; k < quota && !done(); ++k) {
					const auto [q, weight] = pick(area, used);
					if(!q) break;
					used.push_back(q);
					slots.push_back({q, weight});
					supply_sum += supply_milli(q) / 1000 * 1000;
					if(one_per_area) break;
				}
			}
			if(capital_area) {
				std::vector<uint16_t> used;
				for(auto const& s : slots) used.push_back(s.province);
				while(!done()) {
					const auto [q, weight] = pick(areas[*capital_area], used);
					if(!q) break;
					used.push_back(q);
					slots.push_back({q, weight});
					supply_sum += supply_milli(q) / 1000 * 1000;
				}
			}
			// The regiments shared out: each army in turn takes weight x regiments / total weight (at most its location's
			// supply limit, at least one), cavalry while under the cavalry share, then infantry; with both lists empty a new
			// regiment of the first type the country has. What is left goes to the first army.
			long total = 0;
			for(auto const& s : slots) total += s.weight;
			unsigned horses = cavalry_total, foot = regiments - cavalry_total;
			const auto add = [&](preview_army& army, int type) {
				// Each regiment's home: the owner's provinces in turn, most manpower first (in the 1445 save France's Armée
				// royale lists Paris, Reims, Chartres, Haut-Poitou ...; EU4's own assignment is compiled in).
				const auto home = by_manpower[raised++ % by_manpower.size()];
				army.units.push_back({uint16_t(type), 1.f, float(country.military.land_morale), home, uint8_t(std::min(255u, ++raised_in[home]))});
			};
			const size_t first_army = catalog.armies.size();
			for(auto const& s : slots) {
				preview_army army;
				army.owner = unsigned(id);
				army.location = s.province;
				army.name = next_name(country.army_names, L"Army");
				long share = total ? s.weight * long(regiments) * 1000 / total : -1;
				share = std::min(share, supply_milli(s.province));
				const long count = std::max(1L, share / 1000);
				const long horse_bound = int64_t(cavalry_share_milli) * share / 1000 / 1000;
				for(long r = 0; r < count; ++r) {
					if(r < horse_bound && horses) { --horses; add(army, cavalry); }
					else if(!foot && horses) { --horses; add(army, cavalry); }
					else if(foot) { --foot; add(army, infantry); }
					else add(army, infantry >= 0 ? infantry : cavalry);
				}
				catalog.armies.push_back(std::move(army));
			}
			for(; foot; --foot) add(catalog.armies[first_army], infantry);
			for(; horses; --horses) add(catalog.armies[first_army], cavalry);
		} else if(raises && regiments) {
			const unsigned armies = (regiments + rules.army_split - 1) / rules.army_split;
			unsigned placed = 0;
			for(unsigned a = 0, left = regiments; a < armies; ++a) {
				const unsigned size = std::min(left, (regiments + armies - 1) / armies);
				left -= size;
				preview_army army;
				army.owner = unsigned(id);
				army.location = owned[std::min<size_t>(a, owned.size() - 1)];
				army.name = next_name(country.army_names, L"Army");
				// The country's cavalry spread over its armies in proportion to their size.
				const unsigned horse = unsigned(uint64_t(cavalry_total) * (placed + size) / regiments - uint64_t(cavalry_total) * placed / regiments);
				placed += size;
				for(unsigned r = 0; r < size; ++r) {
					// Each regiment's home: the owner's provinces in turn, most manpower first (in the 1445 save France's
					// Armée royale lists Paris, Reims, Chartres, Haut-Poitou ...; EU4's own assignment is compiled in).
					const auto home = by_manpower[raised++ % by_manpower.size()];
					army.units.push_back({uint16_t(r < size - horse ? infantry : cavalry), 1.f, float(country.military.land_morale), home,
						uint8_t(std::min(255u, ++raised_in[home]))});
				}
				catalog.armies.push_back(std::move(army));
			}
		}
		// Naval: STARTING_FLEET_SIZE x force limit at the capital if coastal, else the most developed coastal province.
		names_used = 0;
		const auto port = std::ranges::find_if(owned, [&](uint16_t p) { return catalog.province_profiles[p].coastal; });
		const int heavy = type_of(country, 3), light = type_of(country, 4), galley = type_of(country, 5), transport = type_of(country, 6);
		// EU4's start fleet (eu4.exe FUN_1402e8ed0), in thousandths as the game counts: STARTING_FLEET_SIZE (0.9) x the naval
		// force limit, at most the limit; TRANSPORT_FRACTION (0.5) of it reserved for transports, at most half the land
		// force limit and 30; BIGSHIP_FRACTION (0.4) of the rest heavy ships and the remainder light ships. A navy under 20
		// ships of a country with under 10 provinces takes light ships for its heavy ones. Where at least
		// GALLEY_INLAND_SEA_COAST_RATIO (0.75) of the ports lie on inland seas, the heavy share becomes galleys and takes half
		// the light ships too (half the galleys turn back into heavy ships from 50 ships). Ships are then raised galleys
		// first, then heavy, then light, and transports fill the rest. Against the 1444 save this gives England 6 heavy, 9
		// light and 18 transports and the Ottomans 7 galleys, 3 light and 12 transports, as there.
		const long fleet_milli = std::min(long(std::floor(fleet_size * country.economy.naval_force_limit * 1000.0)),
			long(std::floor(country.economy.naval_force_limit * 1000.0)));
		unsigned heavy_count = 0, light_count = 0, galley_count = 0, transports = 0;
		unsigned ports = 0, inland_ports = 0;
		for(const auto p : owned) {
			if(!catalog.province_profiles[p].coastal) continue;
			++ports;
			if(catalog.province_profiles[p].inland_port) ++inland_ports;
		}
		if(fleet_milli >= 1000) {
			const long transport_cap = std::min(30000L, long(std::floor(country.economy.land_force_limit * 1000.0)) / 2);
			const long reserved = std::min(fleet_milli / 2, transport_cap);
			long heavy_milli = (fleet_milli - reserved) * 400 / 1000, light_milli = (fleet_milli - reserved) - heavy_milli, galley_milli = 0;
			if(ports && inland_ports * 4 >= ports * 3) {
				// eu4.exe FUN_14037efe0, a government attribute: in the 1444 save every galley navy keeps all its light ships
				// exactly where a reform has can_use_trade_post (Venice, Genoa, Ragusa, the Hansa, the plutocracies), and
				// gives half of them to galleys elsewhere.
				galley_milli = heavy_milli;
				if(!country.trade_posts) { galley_milli += light_milli / 2; light_milli /= 2; }
				heavy_milli = 0;
				if(fleet_milli >= 50000) { heavy_milli = galley_milli / 2; galley_milli -= galley_milli / 2; }
			}
			if(fleet_milli < 20000 && owned.size() < 10) { light_milli += heavy_milli; heavy_milli = 0; }
			// Each slot picks its type first and is raised only if the country has that type: natives without warships
			// keep just their transports (1444 save: 2-3 transports each, as here).
			for(long n = fleet_milli / 1000; n > 0; --n) {
				if(galley_milli >= 1000) { galley_milli -= 1000; if(galley >= 0) ++galley_count; }
				else if(heavy_milli >= 1000) { heavy_milli -= 1000; if(heavy >= 0) ++heavy_count; }
				else if(light_milli >= 1000) { light_milli -= 1000; if(light >= 0) ++light_count; }
				else ++transports;
			}
		}
		const unsigned ships = heavy_count + light_count + galley_count + transports;
		if(port != owned.end() && ships && transport >= 0) {
			preview_army main;
			main.owner = unsigned(id);
			main.location = *port;
			main.navy = true;
			main.name = next_name(country.fleet_names, L"Fleet");
			for(unsigned s = 0; s < heavy_count; ++s) main.units.push_back({uint16_t(heavy), 1.f, float(country.military.naval_morale)});
			for(unsigned s = 0; s < galley_count; ++s) main.units.push_back({uint16_t(galley), 1.f, float(country.military.naval_morale)});
			for(unsigned s = 0; s < transports; ++s) main.units.push_back({uint16_t(transport), 1.f, float(country.military.naval_morale)});
			// Without heavy ships or galleys the transports sail with the light ships, in the second fleet's name. In the
			// 1444 save, all 93 countries with only transports and light ships hold those setup ships in one fleet:
			// 79 named "2nd Fleet" (Brittany's 6 cogs and 8 barques at 172). The other 14 also hold a later one-to-four
			// barque fleet with an id in the 4713 range, inferred to be an AI split. Where heavy ships or galleys exist,
			// the light ships are a fleet of their own (France, England, Castile).
			const bool merged = light_count && !heavy_count && !galley_count;
			if(!main.units.empty() && !merged) catalog.armies.push_back(std::move(main));
			if(light_count) {
				preview_army scouts;
				scouts.owner = unsigned(id);
				scouts.location = *port;
				scouts.navy = true;
				scouts.name = next_name(country.fleet_names, L"Fleet");
				if(merged) scouts.units = std::move(main.units);
				for(unsigned s = 0; s < light_count; ++s) scouts.units.push_back({uint16_t(light), 1.f, float(country.military.naval_morale)});
				catalog.armies.push_back(std::move(scouts));
			}
		}
	}
	// The start-date generals lead the first armies and the admirals the first fleets, in their history order.
	for(size_t id = 1; id < catalog.countries.size() && id < catalog.management.size(); ++id) {
		auto const& record = catalog.management[id];
		size_t next_general = 0, next_admiral = 0;
		const auto take = [&](uint8_t type, size_t& from) -> int {
			for(; from < record.leader_frames.size(); ++from)
				if(record.leader_frames[from][0] == type) return int(from++);
			return -1;
		};
		for(auto& army : catalog.armies) {
			if(army.owner != id) continue;
			const int leader = army.navy ? take(2, next_admiral) : take(1, next_general);
			if(leader < 0 || size_t(leader) >= record.leaders.size()) continue;
			auto name = record.leaders[size_t(leader)];
			if(const auto dot = name.find(L" · "); dot != std::wstring::npos) name = name.substr(dot + 3);
			army.general = name;
			army.leader = leader;
			for(size_t i = 0; i < 4; ++i) army.general_pips[i] = record.leader_frames[size_t(leader)][i + 1] - 1;
		}
	}
}
}
}
