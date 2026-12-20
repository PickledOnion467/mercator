#pragma once
#include <string_view>
#include <unordered_map>
#include <execution>
#include <queue>
#include <random>
#include "eu4_preview_scripted_functions.hpp"

// Daily army movement and land battles on the EU4 model. Rules from the installed defines are cited; the constants EU4
// compiles into the game are approximations and say so.
namespace extension {
using namespace std::string_view_literals;
namespace {
// War exhaustion from a battle (FUN_1402209c0, called for both sides as the battle ends, FUN_140237d50): each country
// with armies on a side gains 0.2 x the side's losses (land: in thousands of men; naval: ships), divided by its force
// limit / 10 (land: FUN_140347b60, naval: FUN_140347dd0; whole, only when at least 2). The units of the losses are
// inferred (the land army study: England loses 3,315 men and France 7,887).
// A country's maximum morale (FUN_14033fc70, called by FUN_14093e160 with the maintenance slider): the land or naval
// morale (technology and modifiers) x the maintenance slider. FUN_14033fc70 raises the slider to 0.75 when a per-country
// value in a table at game +0x1d48 is 0; what that table holds is not identified, so this is not modelled.
inline double preview_max_morale(preview_country const& c, bool naval) {
	return naval ? c.military.naval_morale * c.naval_maintenance : c.military.land_morale * c.land_maintenance;
}
inline void preview_battle_war_exhaustion(preview_catalog& catalog, preview_catalog::battle_side const& side, bool naval) {
	std::vector<unsigned> owners;
	for(const auto a : side.armies) if(std::ranges::find(owners, catalog.armies[a].owner) == owners.end()) owners.push_back(catalog.armies[a].owner);
	for(const auto owner : owners) {
		if(!owner || owner >= catalog.countries.size()) continue;
		auto& k = catalog.countries[owner];
		double gain = 0.2 * (naval ? side.losses : side.losses / 1000.0);
		const double tenth = std::floor((naval ? k.economy.naval_force_limit : k.economy.land_force_limit) / 10.0);
		if(tenth > 1) gain /= tenth;
		k.war_exhaustion = std::clamp(k.war_exhaustion + gain, 0.0, 20.0);
	}
}

// A country's naval strength, as eu4.exe keeps it at country +0x9968 and the save stores it (navy_strength): FUN_14036e7a0.
// In the exe's 17.15 fixed point (1.0 = 0x8000), per fleet: the sum over its ships of q x (cannons + hull size), q = the
// ship's strength (1000 = full) << 30 / (1000 << 15), then (sum << 15) / 0x50000; the country's total of those again
// (<< 15) / 0x50000. Cannons (FUN_140aebeb0) and hull size (FUN_140aecb80) are the unit type's base_cannons and hull_size;
// the exe adds number_of_cannons / hull_size and scales by their _modifier and per-kind modifiers only for a ship whose
// +0x40 is set, which no ship in the 1444 and 1445 saves needed (668 of 668 countries match without them in both).
inline double preview_navy_strength(preview_catalog const& catalog, unsigned country) {
	int64_t total = 0;
	for(auto const& fleet : catalog.armies) {
		if(!fleet.navy || fleet.owner != country) continue;
		int64_t sum = 0;
		for(auto const& ship : fleet.units) {
			if(ship.type >= catalog.unit_types.size()) continue;
			auto const& type = catalog.unit_types[ship.type];
			const int64_t hp = int64_t(std::lround(double(ship.strength) * 1000.0));
			const int64_t q = (hp << 30) / (int64_t(1000) << 15);
			const int64_t value = int64_t(std::lround(type.base_cannons)) + int64_t(std::lround(type.hull_size));
			sum += (q * value * 0x8000) >> 15;
		}
		total += (sum << 15) / 0x50000;
	}
	return double((total << 15) / 0x50000) / 32768.0;
}
// Every country's naval strength in one pass over the fleets (the same values as preview_navy_strength, in 17.15).
inline std::vector<int64_t> preview_navy_strengths(preview_catalog const& catalog) {
	std::vector<int64_t> total(catalog.countries.size(), 0);
	for(auto const& fleet : catalog.armies) {
		if(!fleet.navy || fleet.owner >= total.size()) continue;
		int64_t sum = 0;
		for(auto const& ship : fleet.units) {
			if(ship.type >= catalog.unit_types.size()) continue;
			auto const& type = catalog.unit_types[ship.type];
			const int64_t hp = int64_t(std::lround(double(ship.strength) * 1000.0));
			const int64_t q = (hp << 30) / (int64_t(1000) << 15);
			const int64_t value = int64_t(std::lround(type.base_cannons)) + int64_t(std::lround(type.hull_size));
			sum += (q * value * 0x8000) >> 15;
		}
		total[fleet.owner] += (sum << 15) / 0x50000;
	}
	for(auto& t : total) t = (t << 15) / 0x50000;
	return total;
}
// The AI's land strength (eu4.exe FUN_14093c790, kept at country +0x96c0 and compared by the threat list FUN_140189e70),
// in thousandths. A quadratic in thousandths, as the exe's Taylor-series defines: p0 + p1 (x - o) + p2 (x - o)^2.
inline int64_t preview_ai_taylor(int64_t x, int64_t origin, int64_t p0, int64_t p1, int64_t p2) {
	const int64_t d = x - origin;
	return std::max<int64_t>(0, p0 + p1 * d / 1000 + int64_t(int32_t(d * d / 1000)) * p2 / 1000);
}
// NMilitary.DAMAGE_STRENGTH_FACTOR_* (origin 1, 1, 0.34, -0.112).
inline int64_t preview_ai_damage_poly(int64_t x) { return preview_ai_taylor(x, 1000, 1000, 340, -112); }
// FUN_140aeddf0: base^n in 17.15 fixed point by repeated squaring (n < 16 by plain products).
inline int64_t preview_ai_fixed_pow(int64_t base, unsigned n) {
	if(n == 0) return 0x8000;
	if(n < 16) { int64_t r = base; for(unsigned i = 1; i < n; ++i) r = r * base >> 15; return r; }
	const int64_t sq = base * base >> 15;
	if((n & 1) == 0) return preview_ai_fixed_pow(sq, n >> 1);
	return base * preview_ai_fixed_pow(sq, n >> 1) >> 15;
}
// A regiment type's damage value for a country (FUN_140ae01d0, with FUN_140adb070, FUN_1403c77c0, FUN_140ae00e0 and
// FUN_140341820), in thousandths. Per phase, NMilitary.COMBAT_PIP_IMPORTANCE (1.04573, read as (int64)(float x 32768 +
// 0.5) = 34266 by FUN_1414a7270) ^ (FIRE_PIP_MULT 3 x (offensive + defensive fire) + MORALE_PIP_MULT 2 x (offensive +
// defensive morale)), shock likewise with SHOCK_PIP_MULT 3, rounded to thousandths in float. Fire x the damage poly of
// (1 + fire_damage) / (1 + fire_damage_received), shock likewise; each x the category's fire / shock value (technology
// + modifiers; artillery x (1 + backrow_artillery_damage)); summed; x (1 + infantry/cavalry/artillery_power); x military
// tactics (0.5 + technology + military_tactics, FUN_1403c74a0) x discipline (FUN_1403c77c0); x the morale ratio r =
// (1 + morale_damage) / max(1 + morale_damage_received, 0.1) over its damage poly clamped to 0.5 - 2.0 (FUN_140ae00e0);
// x discipline again (FUN_140341820: 1 + discipline, at least 0.01). The native ferocity term (natives' tag only) and the
// nomad terrain term (only with a province, which this call does not pass) do not apply.
inline int64_t preview_ai_regiment_damage(preview_country const& c, preview_unit_type const& t) {
	const auto mod = [&](char const* key) {
		const auto found = c.start_modifiers.find(key);
		return found == c.start_modifiers.end() ? int64_t(0) : int64_t(std::llround(found->second * 1000.0));
	};
	const auto phase = [](int exponent) {
		const float p = float(preview_ai_fixed_pow(34266, unsigned(std::max(0, exponent))));
		float x = p * 3.0517578e-5f * 1000.0f + 0.5f;
		if(p * 3.0517578e-5f < 0.0f) x = std::floor(x);
		return int64_t(x);
	};
	const int morale_pips = int(t.pips[1] + t.pips[2]);
	const int64_t fire_phase = phase(int(t.pips[3] + t.pips[4]) * 3 + morale_pips * 2);
	const int64_t shock_phase = phase(int(t.pips[5] + t.pips[6]) * 3 + morale_pips * 2);
	const auto ratio = [&](char const* dealt, char const* received) {
		const int64_t below = mod(received) + 1000;
		return below == 0 ? int64_t(-1) : (mod(dealt) + 1000) * 1000 / below;
	};
	const int64_t fire_part = preview_ai_damage_poly(ratio("fire_damage", "fire_damage_received")) * fire_phase / 1000;
	const int64_t shock_poly = preview_ai_damage_poly(ratio("shock_damage", "shock_damage_received"));
	const size_t kind = t.kind == "cavalry"sv ? 1 : t.kind == "artillery"sv ? 2 : 0;
	static constexpr std::array<char const*, 3> fire_keys{"infantry_fire", "cavalry_fire", "artillery_fire"};
	static constexpr std::array<char const*, 3> shock_keys{"infantry_shock", "cavalry_shock", "artillery_shock"};
	static constexpr std::array<char const*, 3> power_keys{"infantry_power", "cavalry_power", "artillery_power"};
	int64_t fire = mod(fire_keys[kind]), shock = mod(shock_keys[kind]);
	if(kind == 2) {
		const int64_t backrow = mod("backrow_artillery_damage") + 1000;
		fire = backrow * fire / 1000;
		shock = backrow * shock / 1000;
	}
	int64_t d = int64_t(int32_t(shock * int64_t(int32_t(shock_poly * shock_phase / 1000)) / 1000)) + int64_t(int32_t(fire * fire_part / 1000));
	d = (mod(power_keys[kind]) + 1000) * d / 1000;
	const int64_t discipline = std::max<int64_t>(10, 1000 + mod("discipline"));
	const int64_t tactics = 500 + mod("military_tactics");
	d = d * (tactics * discipline / 1000) / 1000;
	const int64_t morale_received = std::max<int64_t>(100, mod("morale_damage_received") + 1000);
	const int64_t r = (mod("morale_damage") + 1000) * 1000 / morale_received;
	d = d * (r * 1000 / std::clamp<int64_t>(preview_ai_damage_poly(r), 500, 2000)) / 1000;
	return d * discipline / 1000;
}
// A country's land strength (FUN_14093c790 over its armies, FUN_140d46800 per army, FUN_140ae0f00 per regiment), as a
// real number (the exe's 17.15 value / 32768). Regiment = men (thousandths of a full regiment) x the morale factor
// (MORALE_STRENGTH_FACTOR_* in the country's maximum morale, origin 4) x the type's damage value; drill's factor is 1.0 at
// no drill and the per-type factor FUN_140ae1330 is 1.0 without unit-type modifiers, which Mercator does not model. Army =
// the sum of (s << 30) / (1000 << 15). Not modelled: the supply term (INSUFFICIENT_SUPPORT, armies above their
// province's supply) and the x (0.25 + 0.75 x months / 18) for a unit type unlocked under 18 months ago.
// armies (optional): the country's land armies in catalog order, when the caller has them (preview_threat_inputs).
inline double preview_ai_land_strength(preview_catalog const& catalog, unsigned country, std::vector<uint32_t> const* armies = nullptr) {
	if(country == 0 || country >= catalog.countries.size()) return 0.0;
	auto const& c = catalog.countries[country];
	// The country's max morale (+0x9878) without the maintenance factor: with it, the 1445 save's threat lists (most AIs at
	// peace keep 0 maintenance) are exact for 95 of 3,414 pairs (median 1.12); without it 333 of 3,425 (median 0.99). The
	// 1444 save (maintenance 1) is unchanged at 345.
	const int64_t morale = std::llround(c.military.land_morale * 1000.0);
	const int64_t morale_factor = preview_ai_taylor(morale, 4000, 6233, 2057, 82);
	std::vector<int64_t> damage(catalog.unit_types.size(), -1);
	int64_t total = 0;
	const auto count = [&](preview_army const& army) {
		int64_t sum = 0;
		for(auto const& regiment : army.units) {
			if(regiment.type >= catalog.unit_types.size() || !catalog.unit_types[regiment.type].land()) continue;
			if(damage[regiment.type] < 0) damage[regiment.type] = preview_ai_regiment_damage(c, catalog.unit_types[regiment.type]);
			const int64_t men = std::llround(double(regiment.strength) * 1000.0);
			const int64_t s = int64_t(int32_t(morale_factor * men / 1000)) * damage[regiment.type] / 1000;
			sum += (s << 30) / 0x1f40000;
		}
		if(total + sum > 0) total += sum;
	};
	if(armies) for(const auto i : *armies) count(catalog.armies[i]);
	else for(auto const& army : catalog.armies) if(!army.navy && army.owner == country) count(army);
	return double(total) / 32768.0;
}
inline bool preview_at_war(preview_catalog const& catalog, unsigned a, unsigned b) {
	if(!a || !b || a == b) return false;
	for(auto const& war : catalog.wars) {
		const bool a_att = preview_list_has(war.attackers, a), a_def = preview_list_has(war.defenders, a);
		if(!a_att && !a_def) continue;
		const bool b_att = preview_list_has(war.attackers, b), b_def = preview_list_has(war.defenders, b);
		if((a_att && b_def) || (a_def && b_att)) return true;
	}
	return false;
}
// Whether the armies of two countries fight (battles, sieges, retreats, the AI's targets): at war, or one is the REB
// country and the other a country rebels rise in (preview_catalog::rebel_target). Rebels are not a war: no war score,
// no war participants, and preview_at_war stays false for them.
inline bool preview_armies_hostile(preview_catalog const& catalog, unsigned a, unsigned b) {
	if(!a || !b || a == b) return false;
	if(const unsigned reb = catalog.rebel_country; reb && (a == reb || b == reb)) {
		const unsigned other = a == reb ? b : a;
		return other < catalog.rebel_target.size() && catalog.rebel_target[other];
	}
	return preview_at_war(catalog, a, b);
}
// The country whose military values an army fights with: its owner, or for a rebel army the country it rises in (the REB
// country has none of its own; Mercator's stand-in, EU4's rebel combat values are not traced beyond REVOLT_TECH_MORALE).
inline preview_country const& preview_army_country(preview_catalog const& catalog, preview_army const& army) {
	if(army.rebel_faction)
		for(auto const& f : catalog.rebel_factions)
			if(f.id == army.rebel_faction && f.country < catalog.countries.size()) return catalog.countries[f.country];
	return catalog.countries[army.owner];
}
// An army's maximum land morale: its owner's (preview_max_morale), or for rebels their type's `morale` times their
// country's land morale, which that country's maintenance slider does not cut.
inline double preview_army_max_morale(preview_catalog const& catalog, preview_army const& army) {
	if(army.rebel_faction)
		for(auto const& f : catalog.rebel_factions)
			if(f.id == army.rebel_faction && f.type < catalog.rebel_types.size() && f.country < catalog.countries.size())
				return catalog.countries[f.country].military.land_morale * catalog.rebel_types[f.type].morale;
	return preview_max_morale(catalog.countries[army.owner], false);
}
// War losses (preview_catalog::war::participants, Harbor #206 layout): a unit kind's first slot, + 0 battle, + 1
// attrition, + 2 captured.
inline void preview_war_sync_participants(preview_catalog::war& war) {
	const size_t n = war.attackers.size() + war.defenders.size();
	bool same = war.participants.size() == n;
	for(size_t i = 0; same && i < n; ++i)
		same = war.participants[i].country == (i < war.attackers.size() ? war.attackers[i] : war.defenders[i - war.attackers.size()]);
	if(same) return;
	std::vector<preview_catalog::war::participant> list;
	for(size_t i = 0; i < n; ++i) {
		const unsigned c = i < war.attackers.size() ? war.attackers[i] : war.defenders[i - war.attackers.size()];
		const auto old = std::ranges::find(war.participants, c, &preview_catalog::war::participant::country);
		list.push_back(old != war.participants.end() ? *old : preview_catalog::war::participant{c, {}});
	}
	war.participants = std::move(list);
}
inline size_t preview_loss_slot(preview_catalog const& catalog, unsigned type) {
	if(type >= catalog.unit_types.size()) return 0;
	static constexpr std::array<std::string_view, 7> kinds{"infantry", "cavalry", "artillery", "heavy_ship", "light_ship", "galley", "transport"};
	const auto k = size_t(std::ranges::find(kinds, std::string_view(catalog.unit_types[type].kind)) - kinds.begin());
	return k < 7 ? k * 3 : 0;
}
// Losses go to the war in which the unit's owner fights `enemy` (battles, assaults); with no enemy (attrition) to the
// owner's oldest war. Which war eu4.exe credits when a country fights several is not traced: an approximation.
inline void preview_war_record_loss(preview_catalog& catalog, unsigned owner, unsigned enemy, size_t slot, double amount) {
	if(amount <= 0 || slot >= 21) return;
	for(auto& war : catalog.wars) {
		const bool a_att = std::ranges::find(war.attackers, owner) != war.attackers.end(), a_def = std::ranges::find(war.defenders, owner) != war.defenders.end();
		if(!a_att && !a_def) continue;
		if(enemy && !(a_att ? std::ranges::find(war.defenders, enemy) != war.defenders.end() : std::ranges::find(war.attackers, enemy) != war.attackers.end())) continue;
		preview_war_sync_participants(war);
		std::ranges::find(war.participants, owner, &preview_catalog::war::participant::country)->losses[slot] += amount;
		return;
	}
}
// Split in half (the army panel's split_half button, eu4.exe FUN_14147fa70 / FUN_14147f8c0, command FUN_140d63680).
// Allowed (FUN_140d63fc0 / FUN_140d45de0) for an army of two or more regiments that is not in combat
// (NO_REORGANISE_UNIT_IN_COMBAT), not retreating (NO_REORGANISE_UNIT_RETREATING) and, for a land army, not at sea
// (NO_REORGANISE_UNIT_EMBARKED). Not ported, as Mercator has none of them: garrisons, locked units, condottieri,
// mercenary companies, fleets on transfer.
inline std::string_view preview_split_refusal(preview_catalog const& catalog, size_t index) {
	if(index >= catalog.armies.size()) return "NO_UNIT";
	auto const& army = catalog.armies[index];
	if(army.units.size() < 2) return "NO_UNIT";
	if(army.battle != UINT_MAX || army.state == preview_army::activity::fighting) return "NO_REORGANISE_UNIT_IN_COMBAT";
	if(army.state == preview_army::activity::retreating) return "NO_REORGANISE_UNIT_RETREATING";
	if(!army.navy && army.location < catalog.water_province.size() && catalog.water_province[army.location]) return "NO_REORGANISE_UNIT_EMBARKED";
	return {};
}
// Assigning a leader (the unit panel's leader picker, unitpanel_sub.gui leader_selection_panel; row tooltip
// FUN_14145ddb0). A leader moving from another unit must pass FUN_140862a70:
//  - the unit it leads is in combat: SELECT_LEADER_IN_COMBAT;
//  - that army is embarked: NO_SELECT_LEADER_SHIP;
//  - it stands in hostile territory: SELECT_LEADER_IN_HOSTILE_TERRITORY. The exe treats the province as hostile when its
//    owner is not the leader's country and either lists that country among its enemies (owner +0x1548) or the owner
//    or controller is one of three special tags. Mercator reads the enemy list as "at war" and has no rebel or
//    native controllers.
// Not ported: condottieri and mercenary-company leaders, explorers, and fleets at sea (Mercator's leaders here are
// generals for armies; admirals take a fleet anywhere it is in port).
// The target land army takes any general (FUN_140862fa0 returns 1 for a land unit).
inline size_t preview_leader_army(preview_catalog const& catalog, unsigned country, int leader) {
	for(size_t i = 0; i < catalog.armies.size(); ++i)
		if(catalog.armies[i].owner == country && catalog.armies[i].leader == leader && !catalog.armies[i].units.empty()) return i;
	return SIZE_MAX;
}
inline std::string_view preview_leader_reassign_refusal(preview_catalog const& catalog, unsigned country, int leader) {
	const size_t from = preview_leader_army(catalog, country, leader);
	if(from == SIZE_MAX) return {};
	auto const& army = catalog.armies[from];
	if(army.battle != UINT_MAX || army.state == preview_army::activity::fighting) return "SELECT_LEADER_IN_COMBAT";
	if(!army.navy && army.location < catalog.water_province.size() && catalog.water_province[army.location]) return "NO_SELECT_LEADER_SHIP";
	if(!army.navy && army.location < catalog.owners.size()) {
		const unsigned owner = catalog.owners[army.location];
		if(owner && owner != country && preview_at_war(catalog, owner, country)) return "SELECT_LEADER_IN_HOSTILE_TERRITORY";
	}
	return {};
}
// The leader's kind fits the unit: generals and conquistadors (frames 1, 3) lead armies, admirals and explorers (2, 4)
// fleets.
inline bool preview_leader_fits(preview_catalog const& catalog, preview_army const& army, int leader) {
	if(army.owner >= catalog.management.size() || leader < 0) return false;
	auto const& frames = catalog.management[army.owner].leader_frames;
	if(size_t(leader) >= frames.size()) return false;
	const uint8_t type = frames[size_t(leader)][0];
	// A dead or dismissed leader (registry death on or before today) leads nothing.
	auto const& roster = catalog.management[army.owner].roster;
	if(size_t(leader) < roster.size() && roster[size_t(leader)].death <= catalog.start_days + int(catalog.today)) return false;
	return army.navy ? (type == 2 || type == 4) : (type == 1 || type == 3);
}
// Puts the leader in command: it leaves its old unit, and the unit's previous leader becomes unassigned.
inline bool preview_assign_leader(preview_catalog& catalog, size_t index, int leader) {
	if(index >= catalog.armies.size()) return false;
	auto& army = catalog.armies[index];
	if(army.units.empty() || army.leader == leader || !preview_leader_fits(catalog, army, leader)) return false;
	if(!preview_leader_reassign_refusal(catalog, army.owner, leader).empty()) return false;
	auto const& record = catalog.management[army.owner];
	if(const size_t from = preview_leader_army(catalog, army.owner, leader); from != SIZE_MAX) {
		catalog.armies[from].general.clear();
		catalog.armies[from].general_pips = {};
		catalog.armies[from].leader = -1;
	}
	auto name = size_t(leader) < record.leaders.size() ? record.leaders[size_t(leader)] : std::wstring{};
	if(const auto dot = name.find(L" \u00b7 "); dot != std::wstring::npos) name = name.substr(dot + 3);
	army.general = name;
	for(size_t i = 0; i < 4; ++i) army.general_pips[i] = record.leader_frames[size_t(leader)][i + 1] - 1;
	army.leader = leader;
	return true;
}
// The picker's No Leader button.
inline bool preview_remove_leader(preview_catalog& catalog, size_t index) {
	if(index >= catalog.armies.size() || catalog.armies[index].general.empty()) return false;
	auto& army = catalog.armies[index];
	if(army.leader >= 0 && !preview_leader_reassign_refusal(catalog, army.owner, army.leader).empty()) return false;
	army.general.clear();
	army.general_pips = {};
	army.leader = -1;
	return true;
}
// The military view's leader rows (FUN_140fac140, the row's tooltips and button states).
//  - Dismiss: refused for the ruler (CV_MILITARY_DISMISS_LEADER_NOTKING) and the heir (_NOTHEIR), which Mercator's
//    leaders never are, and for a leader commanding troops (_NOTCOMM); otherwise the tooltip is DISMISS. The
//    dismissed leader's registry entry stays, with today as its death (preview_historical_management::roster).
//  - Detach: needs a unit (CV_MILITARY_DETACH_LEADER_NOATTACHED); the tooltip is CV_MILITARY_DETACH with $ARMY$ and
//    $LOCATION$. The confirmation's command is not traced; Mercator applies the reassignment checks
//    (preview_leader_reassign_refusal) to it.
inline int preview_calendar_today(preview_catalog const& catalog) { return catalog.start_days + int(catalog.today); }
// Whether the leader is listed: alive (no death on or before today) or still in command.
inline bool preview_leader_listed(preview_catalog const& catalog, unsigned country, size_t index) {
	if(country >= catalog.management.size()) return false;
	auto const& roster = catalog.management[country].roster;
	if(index >= roster.size() || roster[index].death > preview_calendar_today(catalog)) return true;
	return preview_leader_army(catalog, country, int(index)) != SIZE_MAX;
}
inline std::string_view preview_dismiss_leader_refusal(preview_catalog const& catalog, unsigned country, size_t index) {
	if(preview_leader_army(catalog, country, int(index)) != SIZE_MAX) return "CV_MILITARY_DISMISS_LEADER_NOTCOMM";
	return {};
}
inline bool preview_dismiss_leader(preview_catalog& catalog, unsigned country, size_t index) {
	if(country >= catalog.management.size() || index >= catalog.management[country].roster.size()) return false;
	if(!preview_dismiss_leader_refusal(catalog, country, index).empty()) return false;
	auto& entry = catalog.management[country].roster[index];
	if(entry.death <= preview_calendar_today(catalog)) return false;
	entry.death = preview_calendar_today(catalog);
	return true;
}
inline std::string_view preview_detach_leader_refusal(preview_catalog const& catalog, unsigned country, size_t index) {
	if(preview_leader_army(catalog, country, int(index)) == SIZE_MAX) return "CV_MILITARY_DETACH_LEADER_NOATTACHED";
	return preview_leader_reassign_refusal(catalog, country, int(index));
}
inline bool preview_detach_leader(preview_catalog& catalog, unsigned country, size_t index) {
	if(!preview_detach_leader_refusal(catalog, country, index).empty()) return false;
	return preview_remove_leader(catalog, preview_leader_army(catalog, country, int(index)));
}
// The split: ceil(n / 2) regiments (FUN_14147fa70) leave for a new army in the same province. FUN_140d63920 shares them
// over the seven unit kinds (infantry, cavalry, artillery, heavy, light, galley, transport): each kind gets
// floor(count x take / n) with the ratio truncated to thousandths, and the shortfall is filled kind by kind in that order
// up to each kind's count. FUN_140d63700 then moves the first regiments of each kind in the army's order. The general
// stays. Returns the new army's index, or SIZE_MAX when refused.
// A new army's name as a recruited one's (preview_advance_recruitment): the country's next army or fleet name.
inline std::wstring preview_next_unit_name(preview_catalog const& catalog, unsigned owner, bool navy) {
	if(owner >= catalog.countries.size()) return {};
	auto const& names = navy ? catalog.countries[owner].fleet_names : catalog.countries[owner].army_names;
	const auto existing = size_t(std::ranges::count_if(catalog.armies, [&](auto const& a) { return a.owner == owner && a.navy == navy; }));
	return existing < names.size() ? names[existing] : std::wstring(navy ? L"Fleet " : L"Army ") + std::to_wstring(existing + 1);
}
inline size_t preview_split_army(preview_catalog& catalog, size_t index) {
	if(!preview_split_refusal(catalog, index).empty()) return SIZE_MAX;
	static constexpr std::array<std::string_view, 7> kinds{"infantry", "cavalry", "artillery", "heavy_ship", "light_ship", "galley", "transport"};
	const auto kind_of = [&](preview_regiment const& r) {
		if(r.type >= catalog.unit_types.size()) return size_t(7);
		return size_t(std::ranges::find(kinds, std::string_view(catalog.unit_types[r.type].kind)) - kinds.begin());
	};
	auto& army = catalog.armies[index];
	const int n = int(army.units.size());
	const int take = (n * 1000 + 1999) / 2000;
	std::array<int, 7> count{}, share{};
	for(auto const& r : army.units) if(const auto k = kind_of(r); k < 7) ++count[k];
	int total = 0;
	for(const int c : count) total += c;
	const int want = std::min(take, total);
	if(want < 1) return SIZE_MAX;
	const long long ratio = (long long)want * 1000 * 1000 / ((long long)total * 1000);
	int sum = 0;
	for(size_t k = 0; k < 7; ++k) sum += share[k] = int(count[k] * 1000LL * ratio / 1000 / 1000);
	for(size_t k = 0; k < 7 && sum < want;) {
		if(share[k] < count[k]) ++share[k], ++sum;
		else ++k;
	}
	preview_army half;
	half.owner = army.owner;
	half.location = army.location;
	half.navy = army.navy;
	std::vector<preview_regiment> keep;
	for(auto const& r : army.units) {
		const auto k = kind_of(r);
		if(k < 7 && share[k] > 0) { --share[k]; half.units.push_back(r); }
		else keep.push_back(r);
	}
	army.units = std::move(keep);
	half.name = preview_next_unit_name(catalog, half.owner, half.navy);
	catalog.armies.push_back(std::move(half));
	return catalog.armies.size() - 1;
}

// Disbanding an army or fleet (eu4.exe FUN_1403428c0, the check; localisation DISBAND_UNIT_CANT). Refused while it
// fights (EStopMissionReason_InCombat); a land army also in a province whose controller is at war with its owner
// (IN_ENEMY_TERRITORY), or with an enemy land army in its province or a neighbouring land province (DISBAND_UNIT_CANT).
// Not ported, as Mercator has none of them: condottieri, regiments aboard ships, foreign units aboard, rebels as the
// enemy, and the extra gate FUN_1400cfff0 on the territory test (taken as holding). Returns the refusal, or empty.
inline std::string_view preview_disband_refusal(preview_catalog const& catalog, size_t index) {
	if(index >= catalog.armies.size()) return "NO_UNIT";
	auto const& army = catalog.armies[index];
	if(army.battle != UINT_MAX || army.state == preview_army::activity::fighting) return "EStopMissionReason_InCombat";
	if(army.navy) return {};
	const auto p = army.location;
	if(p < catalog.controllers.size() && preview_armies_hostile(catalog, army.owner, catalog.controllers[p])) return "IN_ENEMY_TERRITORY";
	const auto enemy_in = [&](uint16_t q) {
		for(auto const& other : catalog.armies)
			if(!other.navy && !other.units.empty() && other.location == q && preview_armies_hostile(catalog, army.owner, other.owner)) return true;
		return false;
	};
	if(enemy_in(p)) return "DISBAND_UNIT_CANT";
	if(p < catalog.neighbors.size())
		for(const auto q : catalog.neighbors[p])
			if(q < catalog.province_profiles.size() && catalog.province_profiles[q].kind == preview_province_kind::land && enemy_in(q)) return "DISBAND_UNIT_CANT";
	return {};
}
// The disbanding itself: the units leave the game (the army stays as an empty entry, as merged armies do). A land
// army's men go back to the manpower pool only when the owner has may_return_manpower_on_disband (modifier 0xf4,
// FUN_140ae6ec0), each regiment its current men (FUN_140ae3660), together no further than the maximum manpower
// (FUN_14147fd60: min(sum, max - current), not below 0). Fleets' sailors are not returned here: eu4.exe's gate for them
// (FUN_140ae35f0's naval branch, a condition on the fleet's location) is not decoded, and unit types carry no sailors.
inline bool preview_disband_army(preview_catalog& catalog, size_t index) {
	if(!preview_disband_refusal(catalog, index).empty()) return false;
	auto& army = catalog.armies[index];
	if(!army.navy && army.owner < catalog.countries.size()) {
		auto& k = catalog.countries[army.owner];
		if(const auto may = k.start_modifiers.find("may_return_manpower_on_disband"); may != k.start_modifiers.end() && may->second > 0.0) {
			double men = 0;
			for(auto const& u : army.units) men += double(u.strength) * 1000.0;
			k.military.manpower += std::max(0.0, std::min(men, k.economy.max_manpower - k.military.manpower));
		}
	}
	army.units.clear();
	army.path.clear();
	army.general.clear();
	army.general_pips = {};
	army.leader = -1;
	army.state = preview_army::activity::idle;
	army.protect_trade = false;
	return true;
}
inline float preview_province_distance(preview_catalog const& catalog, uint16_t a, uint16_t b, glm::vec2 map_size) {
	if(a >= catalog.army_positions.size() || b >= catalog.army_positions.size()) return 1.f;
	return glm::distance(catalog.army_positions[a] * map_size, catalog.army_positions[b] * map_size);
}

// Shortest route by distance between army positions; armies keep to land, fleets to water. Empty when unreachable.
// With `embark`, an army may also cross water (an AI army carried by its transports).
inline std::vector<uint16_t> preview_find_path(preview_catalog const& catalog, uint16_t from, uint16_t to, bool navy, glm::vec2 map_size, bool embark = false) {
	const size_t n = catalog.neighbors.size();
	if(from >= n || to >= n || from == to) return {};
	const auto allowed = [&](uint16_t p) {
		if(catalog.impassable[p]) return false;
		if(embark) return catalog.water_province[p] != 0 || p == to || !navy;
		return navy ? (catalog.water_province[p] != 0 || p == to) : catalog.water_province[p] == 0;
	};
	if(!allowed(to)) return {};
	std::vector<float> cost(n, std::numeric_limits<float>::infinity());
	std::vector<uint16_t> via(n, 0);
	using entry = std::pair<float, uint16_t>;
	std::priority_queue<entry, std::vector<entry>, std::greater<entry>> open;
	cost[from] = 0;
	open.emplace(0.f, from);
	while(!open.empty()) {
		const auto [c, p] = open.top();
		open.pop();
		if(c > cost[p]) continue;
		if(p == to) break;
		for(const auto q : catalog.neighbors[p]) {
			if(!allowed(q)) continue;
			const float next = c + preview_province_distance(catalog, p, q, map_size);
			if(next < cost[q]) { cost[q] = next; via[q] = p; open.emplace(next, q); }
		}
	}
	if(!std::isfinite(cost[to])) return {};
	std::vector<uint16_t> path;
	for(uint16_t p = to; p != from; p = via[p]) path.push_back(p);
	std::ranges::reverse(path);
	return path;
}

// Merging the selected units (the selection bar's merge button FUN_1414813a0, command vtable 0x141d1dbd8: validity
// FUN_140d60d10, execute FUN_140d60020; the tooltip check FUN_141480d00 with the per-unit FUN_140d45de0). Refused with
// fewer than two units (NO_REORGANISE_SINGLE_UNIT), units of another country (NO_MERGE_UNITS_OF_DIFFERENT_COUNTRIES), in
// other provinces (NO_REORGANISE_UNITS_DIFFERENT_LOCATION), a unit in combat (NO_REORGANISE_UNIT_IN_COMBAT) or retreating
// (NO_REORGANISE_UNIT_RETREATING); armies and fleets never merge together (the validity check fails, with no text).
// Not modelled: mercenary companies, mothballed fleets, embarked armies.
inline std::string preview_merge_refusal(preview_catalog const& catalog, std::vector<int> const& units) {
	std::vector<preview_army const*> list;
	for(const int u : units)
		if(u >= 0 && size_t(u) < catalog.armies.size() && !catalog.armies[size_t(u)].units.empty()) list.push_back(&catalog.armies[size_t(u)]);
	if(list.size() < 2) return "NO_REORGANISE_SINGLE_UNIT";
	for(auto const* a : list) {
		if(a->owner != list.front()->owner) return "NO_MERGE_UNITS_OF_DIFFERENT_COUNTRIES";
		if(a->location != list.front()->location) return "NO_REORGANISE_UNITS_DIFFERENT_LOCATION";
		if(a->state == preview_army::activity::fighting) return "NO_REORGANISE_UNIT_IN_COMBAT";
		if(a->state == preview_army::activity::retreating) return "NO_REORGANISE_UNIT_RETREATING";
		if(a->navy != list.front()->navy) return "MERGE_UNITS";
	}
	return {};
}
// The merge itself (FUN_140d60020): the units join the selected unit standing first in the province (here the lowest
// slot), which keeps its own march. A merged unit's leader takes over when the kept unit has none, or when its pips weigh
// more: fire, shock, maneuver, siege weighted 1, 1, 2, 2 for generals and conquistadors (DAT_141c34380) and 0, 2, 1, 1
// for admirals and explorers (DAT_141cbc218), the displaced leader going back to the pool. Units attached to a merged
// unit now follow the kept one. Returns the kept unit, or SIZE_MAX when refused.
inline size_t preview_merge_armies(preview_catalog& catalog, std::vector<int> const& units) {
	if(!preview_merge_refusal(catalog, units).empty()) return SIZE_MAX;
	size_t keep = SIZE_MAX;
	for(const int u : units)
		if(u >= 0 && size_t(u) < catalog.armies.size() && !catalog.armies[size_t(u)].units.empty()) keep = std::min(keep, size_t(u));
	auto& into = catalog.armies[keep];
	const auto weight = [](preview_army const& a) {
		static constexpr std::array<int, 4> land{1, 1, 2, 2}, naval{0, 2, 1, 1};
		auto const& w = a.navy ? naval : land;
		return w[0] * a.general_pips[0] + w[1] * a.general_pips[1] + w[2] * a.general_pips[2] + w[3] * a.general_pips[3];
	};
	for(const int u : units) {
		if(u < 0 || size_t(u) >= catalog.armies.size() || size_t(u) == keep || catalog.armies[size_t(u)].units.empty()) continue;
		auto& from = catalog.armies[size_t(u)];
		into.units.insert(into.units.end(), from.units.begin(), from.units.end());
		if(!from.general.empty() && (into.general.empty() || weight(into) < weight(from))) {
			into.general = from.general;
			into.general_pips = from.general_pips;
			into.leader = from.leader;
		}
		from.units.clear();
		from.general.clear();
		from.leader = -1;
		from.path.clear();
		from.state = preview_army::activity::idle;
		from.attached_to = UINT_MAX;
		for(auto& other : catalog.armies)
			if(other.attached_to == unsigned(u)) other.attached_to = &other == &into ? UINT_MAX : unsigned(keep);
	}
	return keep;
}
// Reorganising (the unit panel's and the selection bar's reorganize buttons, reorg_window_main.gui): regiments move one
// at a time (each entry's transfer button) or a whole kind at once (the transfer-all buttons under each kind's count)
// between two units in one province, under the merge check above (FUN_140342f60 is shared: NO_REORGANISE_*). With one
// unit selected the other side starts as a new, empty unit, created on the first transfer to it (to == SIZE_MAX). A unit
// emptied by a transfer leaves the map, its leader back in the pool and its followers released. Returns the unit the
// regiments went to, or SIZE_MAX when refused.
inline size_t preview_reorg_transfer(preview_catalog& catalog, size_t from, size_t to, std::vector<size_t> regiments) {
	if(from >= catalog.armies.size() || regiments.empty()) return SIZE_MAX;
	if(to != SIZE_MAX && (to >= catalog.armies.size() || to == from || catalog.armies[to].navy != catalog.armies[from].navy ||
		!preview_merge_refusal(catalog, {int(from), int(to)}).empty())) return SIZE_MAX;
	if(to == SIZE_MAX) {
		auto const& a = catalog.armies[from];
		if(a.state == preview_army::activity::fighting) return SIZE_MAX;
		if(a.state == preview_army::activity::retreating) return SIZE_MAX;
		preview_army fresh;
		fresh.owner = a.owner;
		fresh.location = a.location;
		fresh.navy = a.navy;
		fresh.name = preview_next_unit_name(catalog, a.owner, a.navy);
		catalog.armies.push_back(std::move(fresh));
		to = catalog.armies.size() - 1;
	}
	auto& source = catalog.armies[from];
	auto& target = catalog.armies[to];
	std::ranges::sort(regiments, std::greater<>{});
	regiments.erase(std::unique(regiments.begin(), regiments.end()), regiments.end());
	std::vector<preview_regiment> moved;
	for(const size_t r : regiments)
		if(r < source.units.size()) {
			moved.push_back(source.units[r]);
			source.units.erase(source.units.begin() + std::ptrdiff_t(r));
		}
	target.units.insert(target.units.end(), moved.rbegin(), moved.rend());
	if(source.units.empty()) {
		source.general.clear();
		source.leader = -1;
		source.path.clear();
		source.state = preview_army::activity::idle;
		source.attached_to = UINT_MAX;
		for(auto& other : catalog.armies)
			if(other.attached_to == unsigned(from)) other.attached_to = UINT_MAX;
	}
	return to;
}
// The regiments of one kind (GFX_unit_types_strip order: infantry, cavalry, artillery; heavy, light, galley, transport).
inline std::vector<size_t> preview_regiments_of_kind(preview_catalog const& catalog, size_t army, std::string_view kind) {
	std::vector<size_t> list;
	if(army >= catalog.armies.size()) return list;
	auto const& units = catalog.armies[army].units;
	for(size_t r = 0; r < units.size(); ++r)
		if(units[r].type < catalog.unit_types.size() && catalog.unit_types[units[r].type].kind == kind) list.push_back(r);
	return list;
}

// Detaching damaged regiments or ships (the unit card's button; check FUN_140345420, command vtable 0x141d1d8d0: validity
// FUN_140d635d0, execute FUN_140d63300). Allowed outside combat, for a fleet only without troops aboard
// (CANT_DETACH_IN_COMBAT, CANT_DETACH_HAS_TROOPS; the latter not modelled, Mercator keeps no embarked armies), when a
// regiment or ship is below its full strength. Every one below full strength moves to a new unit; when none is at full
// strength the unit itself is the detached one and nothing moves. eu4.exe then sends a detached fleet to port for repairs
// and back (FUN_140d6f220) under a DLC flag (DAT_14233ff3c, UNIT_AUTO_REPAIR_DAMAGED); that mission is not ported.
// The retreat refusal follows the unit's +0x203 flag, read as retreating (inferred from the reorganise check's use).
inline std::string_view preview_detach_damaged_refusal(preview_catalog const& catalog, size_t index) {
	if(index >= catalog.armies.size() || catalog.armies[index].units.empty()) return "NO_UNIT";
	auto const& a = catalog.armies[index];
	if(a.state == preview_army::activity::fighting || a.state == preview_army::activity::retreating) return "CANT_DETACH_IN_COMBAT";
	if(std::ranges::none_of(a.units, [](auto const& r) { return r.strength < 1.f; })) return "NONE_DAMAGED";
	return {};
}
inline size_t preview_detach_damaged(preview_catalog& catalog, size_t index) {
	if(!preview_detach_damaged_refusal(catalog, index).empty()) return SIZE_MAX;
	auto& a = catalog.armies[index];
	if(std::ranges::all_of(a.units, [](auto const& r) { return r.strength < 1.f; })) return index;
	std::vector<size_t> damaged;
	for(size_t r = 0; r < a.units.size(); ++r)
		if(a.units[r].strength < 1.f) damaged.push_back(r);
	return preview_reorg_transfer(catalog, index, SIZE_MAX, damaged);
}


inline float preview_step_days(preview_catalog const& catalog, uint16_t from, uint16_t to, glm::vec2 map_size,
		preview_military_sim_rules const* rules_override = nullptr) {
	auto const& rules = rules_override ? *rules_override : catalog.sim_rules;
	const float cost = to < catalog.province_profiles.size() ? catalog.province_profiles[to].movement_cost : 1.f;
	return float(preview_province_distance(catalog, from, to, map_size) * rules.days_per_texel_at_speed_one * cost / rules.unit_speed);
}
// Supply limit, as EU4 computes it (decompiled: docs/EU4_DECOMPILED_RULES.md): (SUPPLYLIMIT_BASE_MULTIPLIER 6 + the
// terrain's supply_limit) x (1 + the sum of supply_limit_modifier): the province's static modifiers (development 0.02 a
// point, coastal 0.5, climate: tropical -0.3, arid -0.2, arctic -0.4, winter while it lasts: mild -0.1, normal -0.2,
// severe -0.3), and for the army's country +0.25 where it owns and controls the province, otherwise +0.1 on its cores or
// where it occupies the province (military access and alliances, which also give +0.1, are not modelled). EU4 shows the
// integer part. Against seven live-game tooltips in February 1445 (France's army): Paris 25, Reims 23, Chartres 23,
// Troyes 22, Nemours 20, Caux 27 exactly; Blois 17 against 15 (EU4 draws each winter's severity per province, and a
// normal winter there would give 15). EU4 rolls winter severity each year; Mercator uses the climate file's zone.
// Whether two countries are allied at the start date (history/diplomacy alliances, the diplomacy view's Allies row).
inline bool preview_allied(preview_catalog const& catalog, unsigned a, unsigned b) {
	if(!a || !b || a == b || a >= catalog.management.size()) return false;
	for(auto const& row : catalog.management[a].diplomacy)
		if(row.sprite == "GFX_diplomacy_alliances"sv) return std::ranges::find(row.countries, b) != row.countries.end();
	return false;
}
inline double preview_supply_limit(preview_catalog const& catalog, uint16_t province, unsigned owner) {
	if(province >= catalog.province_profiles.size()) return 0;
	auto const& profile = catalog.province_profiles[province];
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	double modifier = .02 * development + (profile.coastal ? .5 : 0.0);
	if(province < catalog.climate_zones.size()) {
		static constexpr std::array<double, 4> climate{0, -.3, -.2, -.4};
		modifier += climate[std::min<size_t>(3, catalog.climate_zones[province])];
	}
	if(catalog.winter_season && province < catalog.winter_zones.size()) modifier -= .1 * std::min<int>(3, catalog.winter_zones[province]);
	const unsigned holder = province < catalog.controllers.size() && catalog.controllers[province] ? catalog.controllers[province] :
		province < catalog.owners.size() ? catalog.owners[province] : 0u;
	const bool owns = province < catalog.owners.size() && catalog.owners[province] == owner && holder == owner;
	const bool core = std::ranges::find(profile.core_countries, owner) != profile.core_countries.end();
	// EU4 gives the owner +25% and otherwise the first of access, core, allied (SUPPLY_ALLIED) or controlled +10%.
	if(owns) modifier += .25;
	else if(core || holder == owner || preview_allied(catalog, owner, holder)) modifier += .1;
	return (6.0 + profile.terrain_supply) * std::max(0.0, 1.0 + modifier);
}
// The supply limit's terms as EU4's tooltip lists them, with its localisation labels (SUPPLY_LIMIT, TERRAIN_COLON,
// SUPPLY_OWNER, SUPPLY_CORE, SUPPLY_CONTROLLER and the static modifiers' names): the base and terrain, then each
// percentage, then the total EU4 shows (its whole part).
inline std::wstring preview_supply_breakdown(preview_catalog const& catalog, uint16_t province, unsigned owner) {
	if(province >= catalog.province_profiles.size()) return {};
	auto const& profile = catalog.province_profiles[province];
	const auto number = [](double v, int digits) {
		std::wostringstream o;
		o.imbue(std::locale::classic());
		o << std::fixed << std::setprecision(digits) << v;
		return o.str();
	};
	const auto percent = [&](double v) { return (v >= 0 ? L"+" : L"") + number(v * 100.0, 0) + L"%"; };
	std::wstring text = L"Supply Limit: " + number(std::floor(preview_supply_limit(catalog, province, owner)), 0) + L"\n";
	text += L"Base: 6.00\n";
	text += L"Terrain: " + std::wstring(profile.terrain_supply >= 0 ? L"+" : L"") + number(profile.terrain_supply, 2) + L"\n";
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	text += L"Development: " + percent(.02 * development) + L"\n";
	if(profile.coastal) text += L"Coastal: " + percent(.5) + L"\n";
	if(province < catalog.climate_zones.size() && catalog.climate_zones[province]) {
		static constexpr std::array<wchar_t const*, 4> names{L"", L"Tropical", L"Arid", L"Arctic"};
		static constexpr std::array<double, 4> climate{0, -.3, -.2, -.4};
		const auto zone = std::min<size_t>(3, catalog.climate_zones[province]);
		text += std::wstring(names[zone]) + L": " + percent(climate[zone]) + L"\n";
	}
	if(catalog.winter_season && province < catalog.winter_zones.size() && catalog.winter_zones[province]) {
		static constexpr std::array<wchar_t const*, 4> names{L"", L"Mild Winter", L"Normal Winter", L"Severe Winter"};
		const auto zone = std::min<size_t>(3, catalog.winter_zones[province]);
		text += std::wstring(names[zone]) + L": " + percent(-.1 * double(zone)) + L"\n";
	}
	const unsigned holder = province < catalog.controllers.size() && catalog.controllers[province] ? catalog.controllers[province] :
		province < catalog.owners.size() ? catalog.owners[province] : 0u;
	const bool owns = province < catalog.owners.size() && catalog.owners[province] == owner && holder == owner;
	const bool core = std::ranges::find(profile.core_countries, owner) != profile.core_countries.end();
	if(owns) text += L"Owner: " + percent(.25) + L"\n";
	else if(core) text += L"Core: " + percent(.1) + L"\n";
	else if(holder == owner) text += L"Controlled: " + percent(.1) + L"\n";
	else if(preview_allied(catalog, owner, holder)) text += L"Allied: " + percent(.1) + L"\n";
	text += L"Maximum unit weight that the province can supply without causing attrition. Actual attrition depends on various other factors as well.";
	return text;
}
// Forced march (eu4.exe):
//  - Allowed (FUN_1403809e0) when the country has enable_forced_march (modifier 0x1f6) or a technology with
//    may_force_march (administrative 15 in vanilla), for an army (not a fleet) not already on forced march, standing
//    still, whose owner has the cost in military power. The refusals are NOT_TECH_FOR_FORCE_MARCH, NOT_AN_ARMY_FM,
//    ALREADY_ON_FM, IS_MOVING_FM and NOFM_NO_POINTS. Turning it off is always allowed.
//  - Cost (FUN_1409526d0 case 8): 0 with force_march_free (0xe2), else NCountry.PS_FORCE_MARCH, finished with
//    all_power_cost (FUN_1409524d0), military power.
//  - Charged (FUN_140d59df0, from the unit move FUN_140d51520) at the start of each step to the next province. Forced
//    march turns itself off when the power left is below the next cost.
//  - Speed (FUN_1401a6800): NMilitary.FORCE_MARCH_FACTOR is added to the movement multiplier
//    (preview_army_speed_factor).
//  - Morale does not recover while the army moves on forced march (the game's NO_MORALE_WHILE_FORCE_MARCH).
// Not ported: a general's enable_forced_march, and the exe's per-country table (+0x1d48) that makes the charge 0.
inline double preview_force_march_modifier(preview_country const& c, std::string_view key) {
	const auto found = c.start_modifiers.find(key);
	return found == c.start_modifiers.end() ? 0.0 : found->second;
}
inline bool preview_may_force_march(preview_catalog const& catalog, preview_country const& c) {
	if(preview_force_march_modifier(c, "enable_forced_march") > 0) return true;
	auto const& levels = catalog.technologies[0];
	for(size_t level = 0; level <= c.tech[0] && level < levels.size(); ++level)
		if(std::ranges::find(levels[level].unlocks, std::string("may_force_march")) != levels[level].unlocks.end()) return true;
	return false;
}
inline double preview_force_march_cost(preview_catalog const& catalog, preview_country const& c) {
	if(preview_force_march_modifier(c, "force_march_free") > 0) return 0;
	return std::floor(catalog.defines.get("NCountry.PS_FORCE_MARCH", 2.0) * std::max(0.1, 1.0 + preview_force_march_modifier(c, "all_power_cost")));
}
// The refusal's localisation key (empty when allowed) for turning forced march on.
inline std::string preview_force_march_refusal(preview_catalog const& catalog, size_t army_index) {
	if(army_index >= catalog.armies.size()) return "NOT_AN_ARMY_FM";
	auto const& army = catalog.armies[army_index];
	if(army.owner >= catalog.countries.size()) return "NOT_AN_ARMY_FM";
	auto const& c = catalog.countries[army.owner];
	if(!preview_may_force_march(catalog, c)) return "NOT_TECH_FOR_FORCE_MARCH";
	if(army.navy) return "NOT_AN_ARMY_FM";
	if(army.forced_march) return "ALREADY_ON_FM";
	if(!army.path.empty()) return "IS_MOVING_FM";
	if(c.military.power[2] < preview_force_march_cost(catalog, c)) return "NOFM_NO_POINTS";
	// can_order_force_march (common/scripted_functions; FUN_1403809e0 passes ROOT = the country, FROM = the army's
	// province (unit +0xe8); a province FROM is not representable in preview_trigger_scope and is left empty).
	if(std::string const* failed = nullptr; !preview_scripted_function_country(catalog, "can_order_force_march", army.owner, &failed))
		return failed && !failed->empty() ? *failed : "[can_order_force_march]";
	return {};
}
inline bool preview_toggle_force_march(preview_catalog& catalog, size_t army_index) {
	if(army_index >= catalog.armies.size()) return false;
	auto& army = catalog.armies[army_index];
	if(army.forced_march) { army.forced_march = false; return true; }
	if(!preview_force_march_refusal(catalog, army_index).empty()) return false;
	army.forced_march = true;
	return true;
}
inline void preview_force_march_charge(preview_catalog& catalog, preview_army& army) {
	if(!army.forced_march || army.owner >= catalog.countries.size()) return;
	auto& c = catalog.countries[army.owner];
	const double cost = preview_force_march_cost(catalog, c);
	c.military.power[2] -= cost;
	if(c.military.power[2] < cost) army.forced_march = false;
}
// A land army's daily progress relative to an infantry army at speed 1 (army.cpp FUN_1401a6800 "vSpeed"):
//  - The base: NMilitary.ARTILLERY_SPEED with any artillery, else INFANTRY_SPEED with any infantry, else CAVALRY_SPEED;
//    preview_step_days already divides by INFANTRY_SPEED, so the ratio to it is applied here.
//  - The multiplier, in thousandths: 1 + movement_speed (modifier 0xfb) + the general's maneuver x 0.05 (the leader's
//    +0x48 x 50) + FORCE_MARCH_FACTOR on forced march + in a hostile province HOSTILE_TERRITORY_SPEED_MODIFIER
//    (+ local_hostile_movement_speed); in a friendly one local_friendly_movement_speed. Never below 0.
//  - The army moves at the slowest of itself and the armies attached to it.
// The province movement modifiers come from its timed modifiers (scorched_earth's local_hostile_movement_speed -0.5).
// Not ported: SHATTERED_RETREAT_SPEED_MODIFIER (Mercator has no shattered retreat), the exe's friendliness test (FUN_140368560; here the controller is the owner or an ally)
// and attached armies. The days-per-texel fit (catalog sim_rules) came from an unled Armée royale, multiplier 1.
inline double preview_army_speed_factor(preview_catalog const& catalog, preview_army const& army, preview_military_sim_rules const& rules) {
	if(army.navy) return 1.0;
	const auto speed = [&](char const* key) { return catalog.defines.get(key, rules.unit_speed); };
	bool artillery = false, infantry = false;
	for(auto const& r : army.units)
		if(r.type < catalog.unit_types.size()) {
			artillery |= catalog.unit_types[r.type].kind == "artillery";
			infantry |= catalog.unit_types[r.type].kind == "infantry";
		}
	const double base = artillery ? speed("NMilitary.ARTILLERY_SPEED") : infantry ? speed("NMilitary.INFANTRY_SPEED") : speed("NMilitary.CAVALRY_SPEED");
	double factor = 1.0;
	if(army.owner < catalog.countries.size()) factor += preview_force_march_modifier(catalog.countries[army.owner], "movement_speed");
	if(!army.general.empty()) factor += 0.05 * army.general_pips[2];
	if(army.forced_march) factor += catalog.defines.get("NMilitary.FORCE_MARCH_FACTOR", 0.5);
	const auto p = army.location;
	const unsigned holder = p < catalog.controllers.size() && catalog.controllers[p] ? catalog.controllers[p] : p < catalog.owners.size() ? catalog.owners[p] : 0u;
	if(holder && holder != army.owner && !preview_allied(catalog, army.owner, holder))
		factor += catalog.defines.get("NMilitary.HOSTILE_TERRITORY_SPEED_MODIFIER", 0.0) + preview_province_timed_modifier(catalog, p, "local_hostile_movement_speed");
	else factor += preview_province_timed_modifier(catalog, p, "local_friendly_movement_speed");
	return std::max(0.0, std::floor(factor * 1000.0 + 0.5) / 1000.0) * base / std::max(1e-3, rules.unit_speed);
}
// A new campaign's player starts with no general or admiral in command, as EU4 does: the game assigns no leaders at
// load (England1444_11_13.eu4, two days in: 14 of 713 land armies led, all by the AI; the player ENG's general leads
// neither of its armies). The AI's armies keep the start assignment (eu4_preview_military.hpp), which stands in for the
// AI's leader management (FUN_1400b3450, not ported).
inline void preview_unassign_start_leaders(preview_catalog& catalog, unsigned country) {
	for(auto& army : catalog.armies)
		if(army.owner == country) { army.general.clear(); army.general_pips = {}; army.leader = -1; }
}
// Attaching (the unit panel's attach button; check FUN_141487390 over the units in the province, FUN_140d565b0):
// a unit may follow another of the same kind (army / fleet), not itself, when
//  - the target's owner is friendly to the attacher's (FUN_140368560, for armies through the owners' tags (vfunc +0x60),
//    for fleets through +0xd0; here: the same country or an ally);
//  - the target is the attacher's own or allows attachment (FUN_140d4f0c0, the allow-attach toggle);
//  - the target is not attached itself (+0x50) nor in combat (FUN_140099ca0);
//  - neither is moving (vfunc +0x118), unless Shift is held (not ported).
// An attached unit no longer moves by itself: it keeps the leader's location, path and progress; the leader moves at
// the slowest of itself and its followers (FUN_1401a6800), and the followers enter its battles. Ordering the follower
// to move, the leader's disbanding or the follower's retreat ends it. Not ported: attaching to a moving unit with
// Shift, and the target picker when several qualify (the first in the province is taken).
inline bool preview_can_attach(preview_catalog const& catalog, size_t attacher, size_t target) {
	if(attacher == target || attacher >= catalog.armies.size() || target >= catalog.armies.size()) return false;
	auto const& a = catalog.armies[attacher];
	auto const& t = catalog.armies[target];
	if(a.navy != t.navy || t.units.empty() || a.units.empty() || a.location != t.location) return false;
	if(t.owner != a.owner && !preview_allied(catalog, a.owner, t.owner)) return false;
	if(t.owner != a.owner && !t.allow_attach) return false;
	if(t.attached_to != UINT_MAX || t.battle != UINT_MAX || t.state == preview_army::activity::fighting) return false;
	const auto moving = [](preview_army const& x) { return x.state == preview_army::activity::moving || x.state == preview_army::activity::retreating || !x.path.empty(); };
	return !moving(a) && !moving(t);
}
inline size_t preview_attach_target(preview_catalog const& catalog, size_t attacher) {
	for(size_t j = 0; j < catalog.armies.size(); ++j) if(preview_can_attach(catalog, attacher, j)) return j;
	return SIZE_MAX;
}
// Attaches to the first unit that qualifies, or detaches an attached one; false when neither applies.
inline bool preview_toggle_attach(preview_catalog& catalog, size_t attacher) {
	if(attacher >= catalog.armies.size()) return false;
	auto& a = catalog.armies[attacher];
	if(a.attached_to != UINT_MAX) { a.attached_to = UINT_MAX; return true; }
	const size_t target = preview_attach_target(catalog, attacher);
	if(target == SIZE_MAX) return false;
	a.attached_to = unsigned(target);
	return true;
}
inline void preview_order_move(preview_catalog& catalog, unsigned army_index, uint16_t target, glm::vec2 map_size,
		preview_military_sim_rules const* rules_override = nullptr, bool embark = false) {
	auto const& rules = rules_override ? *rules_override : catalog.sim_rules;
	auto& army = catalog.armies.at(army_index);
	if(army.state == preview_army::activity::fighting) return;
	army.attached_to = UINT_MAX; // a follower ordered elsewhere leaves its leader
	army.path = preview_find_path(catalog, army.location, target, army.navy, map_size, embark);
	army.progress = 0;
	army.travel_days = army.path.empty() ? 0.f : preview_step_days(catalog, army.location, army.path.front(), map_size, &rules);
	army.state = army.path.empty() ? preview_army::activity::idle : preview_army::activity::moving;
}

// One regiment's daily damage to its opponent, as EU4 computes it (combat.cpp, decompiled from eu4.exe 1.37: the function
// that reads WAR_LENGTH_DAMAGE_MODIFIER). Values there are fixed point (1000 = 1.0).
//  - The roll: x = die + the attacker's offensive pip for the phase - the target's defensive pip (+ the general's pip
//    difference, which the caller adds to the die). Base = 25 + 25 x clamp(x + 2, 0, 21) ("Combat Str Dice Roll").
//  - Men lost = 0.2 x base x FRONT_LINE_MODIFIER (1) x discipline x the attacking regiment's strength x its unit type's
//    fire or shock value / the target country's military tactics, x 2 when the target is artillery.
//  - Morale lost = base' x FRONT_LINE_MODIFIER x discipline x strength x (the attacker's maximum morale / 2.7) x the fire
//    or shock value / tactics / 1000, where base' rolls x + the attacker's offensive morale pip - the target's defensive
//    morale pip ("Combat Mor Roll").
//  The caller multiplies both by 1 + WAR_LENGTH_DAMAGE_MODIFIER x battle days. Damage dealt and received modifiers
//  (fire_damage, shock_damage and their _received) and combat ability are 0 at the start date and not applied.
struct preview_hit { double men = 0, morale = 0; };
inline preview_hit preview_regiment_hit(preview_unit_type const& attacker, preview_regiment const& from, preview_country const& attacker_country,
		preview_unit_type const& defender, preview_country const& defender_country, bool shock, int die) {
	const size_t kind = attacker.kind == "cavalry"sv ? 1 : attacker.kind == "artillery"sv ? 2 : 0;
	const int offensive = int(shock ? attacker.pips[5] : attacker.pips[3]);
	const int defensive = int(shock ? defender.pips[6] : defender.pips[4]);
	const auto roll = [](int x) { return 25.0 + 25.0 * std::clamp(x + 2, 0, 21); };
	const double multiplier = shock ? attacker_country.military.shock[kind] : attacker_country.military.fire[kind];
	const double tactics = std::max(.05, defender_country.military.military_tactics);
	const double common = attacker_country.military.discipline * from.strength * multiplier / tactics;
	preview_hit hit;
	hit.men = .2 * roll(die + offensive - defensive) * common * (defender.kind == "artillery"sv ? 2.0 : 1.0);
	hit.morale = roll(die + offensive - defensive + int(attacker.pips[1]) - int(defender.pips[2])) * common *
		(attacker_country.military.land_morale / 2.7) / 1000.0;
	return hit;
}

// A naval battle day. From the defines: NAVAL_BASE_ENGAGEMENT_WIDTH (5) ships' worth fire, heavy ships taking
// HEAVY_SHIP_COMBAT_WIDTH (3) and the others 1; a die per side every DAYS_PER_PHASE; BATTLE_DAILY_MORALE_DAMAGE; damaged
// losers' ships are captured at CAPTURED_SHIP_STRENGTH and CAPTURED_SHIP_MORALE (0.3). EU4's naval damage formula is
// compiled in. Mercator's: each ship in the line hits a random enemy ship in its line for (15 + 5 x die) x cannons x
// strength / (target hull x 300) of its hull, and the enemy fleet's morale for (15 + 5 x die) x cannons x strength / 800,
// spread over its ships. Calibrated against the 38 evenly matched naval battles in the 1577 save: a 12-against-12
// battle lasts about 14 days and the loser loses a median 33% of its ships (save 36%); the winner 8% (save 0%).
inline void preview_naval_battle_day(preview_catalog& catalog, preview_catalog::battle& b, std::mt19937& dice,
		preview_military_sim_rules const& rules, int attacker_die, int defender_die) {
	const auto line_of = [&](preview_catalog::battle_side const& side) {
		std::vector<std::pair<unsigned, unsigned>> ships;
		for(const auto a : side.armies)
			for(unsigned s = 0; s < catalog.armies[a].units.size(); ++s)
				if(catalog.armies[a].units[s].strength > 0.f) ships.emplace_back(a, s);
		const auto heavy = [&](auto const& ref) { return catalog.unit_types[catalog.armies[ref.first].units[ref.second].type].kind == "heavy_ship"sv; };
		std::ranges::stable_partition(ships, heavy);
		std::vector<std::pair<unsigned, unsigned>> line;
		unsigned width = 0;
		for(auto const& ref : ships) {
			const unsigned w = heavy(ref) ? 3u : 1u;
			if(width + w > 5 && !line.empty()) continue;
			line.push_back(ref);
			width += w;
		}
		return line;
	};
	auto attackers = line_of(b.attacker), defenders = line_of(b.defender);
	if(attackers.empty() || defenders.empty()) { b.over = true; return; }
	const auto fire = [&](auto const& from_line, auto const& to_line, preview_catalog::battle_side& target_side, int die) {
		std::uniform_int_distribution<size_t> pick(0, to_line.size() - 1);
		size_t fleet_ships = 0;
		for(const auto a : target_side.armies) fleet_ships += catalog.armies[a].units.size();
		for(auto const& ref : from_line) {
			auto const& ship = catalog.armies[ref.first].units[ref.second];
			// As on land, damage scales with the firing ship's share of its maximum morale.
			const double maximum = preview_max_morale(catalog.countries[catalog.armies[ref.first].owner], true);
			const double cannons = catalog.unit_types[ship.type].base_cannons * (maximum > 0 ? std::clamp(double(ship.morale) / maximum, 0.0, 1.0) : 1.0);
			const double base = 15.0 + 5.0 * die;
			auto const& target_ref = to_line[pick(dice)];
			auto& target = catalog.armies[target_ref.first].units[target_ref.second];
			const double hull = std::max(1.f, catalog.unit_types[target.type].hull_size);
			target.strength = float(std::max(0.0, target.strength - base * cannons * ship.strength / (hull * 300.0)));
			target_side.losses += 0; // ships are counted when the battle ends
			const double morale = base * cannons * ship.strength / 800.0 / std::max<size_t>(1, fleet_ships);
			for(const auto a : target_side.armies)
				for(auto& unit : catalog.armies[a].units) unit.morale = float(std::max(0.0, unit.morale - morale));
		}
	};
	fire(attackers, defenders, b.defender, attacker_die);
	fire(defenders, attackers, b.attacker, defender_die);
	for(auto const* side : {&b.attacker, &b.defender})
		for(const auto a : side->armies) {
			auto& fleet = catalog.armies[a];
			const auto max_morale = preview_max_morale(catalog.countries[fleet.owner], true);
			for(auto& unit : fleet.units) unit.morale = float(std::max(0.0, unit.morale - rules.daily_morale_damage * max_morale));
		}
	++b.days;
	const auto beaten = [&](preview_catalog::battle_side const& side) {
		double morale = 0, hull = 0;
		size_t count = 0;
		for(const auto a : side.armies)
			for(auto const& unit : catalog.armies[a].units) { morale += unit.morale; hull += unit.strength; ++count; }
		return !count || hull <= .01 || morale / count <= .01;
	};
	const bool attacker_lost = beaten(b.attacker), defender_lost = beaten(b.defender);
	if(!attacker_lost && !defender_lost) return;
	b.over = true;
	auto& loser = attacker_lost ? b.attacker : b.defender;
	auto& winner = attacker_lost ? b.defender : b.attacker;
	b.result = std::wstring(attacker_lost ? L"Defender" : L"Attacker") + L" won";
	if(!catalog.message_memory.empty() || catalog.player) {
		const std::wstring name = L"Naval Battle of " + (b.province < catalog.names.size() ? catalog.names[b.province] : std::wstring{});
		const auto owners = [&](auto const& side) { std::vector<unsigned> v; for(const auto a : side.armies) v.push_back(catalog.armies[a].owner); return v; };
		// NAVALBATTLEOVER_6: the ships each side loses as counted below (the winner's sunk, the loser's under 30% strength),
		// those captured (the loser's damaged but afloat), the other side's leader and the winner's adjective.
		const auto count = [&](auto const& side, auto&& pick) {
			int n = 0;
			for(const auto a : side.armies) for(auto const& unit : catalog.armies[a].units) n += pick(unit) ? 1 : 0;
			return n;
		};
		const int winner_lost = count(winner, [](auto const& u) { return u.strength <= 0.f; });
		const int loser_lost = count(loser, [](auto const& u) { return u.strength < .3f; });
		const int captured = count(loser, [](auto const& u) { return u.strength > 0.f && u.strength < .3f; });
		const auto leader = [&](auto const& side) { return side.armies.empty() ? 0u : catalog.armies[side.armies.front()].owner; };
		const auto country = [&](unsigned id) -> decltype(&catalog.countries[0]) { return id && id < catalog.countries.size() ? &catalog.countries[id] : nullptr; };
		const auto* victor = country(leader(winner));
		const auto view_of = [&](auto const& them, bool us_won, int ours, int theirs) {
			const auto* other = country(leader(them));
			return std::vector<std::pair<std::wstring, std::wstring>>{{L"$SHIPS$", std::to_wstring(ours)}, {L"$THEIRSHIP$", std::to_wstring(theirs)},
				{L"$CAPTURE$", std::to_wstring(captured)}, {L"$WINNER$", victor ? victor->adjective : std::wstring{}},
				{L"$OTHER$", other ? other->name : std::wstring{}}, {L"$OTHERRESULT$", preview_localised(catalog, us_won ? "RESULT_LOSS" : "RESULT_WON")}};
		};
		preview_log_result(catalog, "NAVALBATTLEOVER", owners(winner), true, name, b.province, view_of(loser, true, winner_lost, loser_lost), leader(loser));
		preview_log_result(catalog, "NAVALBATTLEOVER", owners(loser), false, name, b.province, view_of(winner, false, loser_lost, winner_lost), leader(winner));
	}
	// Damaged losing ships are captured by the winner's first fleet; sunk ships are gone.
	auto& captor = catalog.armies[winner.armies.front()];
	const unsigned beaten_owner = catalog.armies[loser.armies.front()].owner, captor_owner = captor.owner;
	for(const auto a : winner.armies)
		for(auto const& unit : catalog.armies[a].units)
			if(unit.strength <= 0.f) preview_war_record_loss(catalog, catalog.armies[a].owner, beaten_owner, preview_loss_slot(catalog, unit.type), 1.0);
	for(const auto a : loser.armies)
		for(auto const& unit : catalog.armies[a].units)
			if(unit.strength < .3f) preview_war_record_loss(catalog, catalog.armies[a].owner, captor_owner, preview_loss_slot(catalog, unit.type) + (unit.strength > 0.f ? 2 : 0), 1.0);
	for(const auto a : winner.armies) {
		auto& fleet = catalog.armies[a];
		winner.losses += double(std::erase_if(fleet.units, [](auto const& u) { return u.strength <= 0.f; }));
		fleet.state = preview_army::activity::idle;
		fleet.battle = UINT_MAX;
	}
	for(const auto a : loser.armies) {
		auto& fleet = catalog.armies[a];
		for(auto const& unit : fleet.units)
			if(unit.strength > 0.f && unit.strength < .3f) captor.units.push_back({unit.type, .3f, float(.3 * preview_max_morale(catalog.countries[captor.owner], true))});
		loser.losses += double(std::erase_if(fleet.units, [](auto const& u) { return u.strength < .3f; }));
		fleet.battle = UINT_MAX;
		fleet.path.clear();
		uint16_t refuge = 0;
		for(const auto q : catalog.neighbors[fleet.location])
			if(q < catalog.water_province.size() && catalog.water_province[q]) { refuge = q; break; }
		if(refuge && !fleet.units.empty()) {
			fleet.path.push_back(refuge);
			fleet.progress = 0;
			fleet.travel_days = 4.f;
			fleet.state = preview_army::activity::retreating;
		} else fleet.state = preview_army::activity::idle;
	}
	preview_battle_war_exhaustion(catalog, winner, true);
	preview_battle_war_exhaustion(catalog, loser, true);
	// Naval battle war score (eu4.exe FUN_1401dd600, the branch without the land flag): 0.1 + (the loser's losses + a
	// quarter of the winner's) / 20, counted in ships here; the record's units for sea battles are not confirmed. Its
	// last term (offsets 0x84 and 0xfc) is left out, as for land battles.
	if(!winner.armies.empty() && !loser.armies.empty()) {
		const auto winner_owner = catalog.armies[winner.armies.front()].owner, loser_owner = catalog.armies[loser.armies.front()].owner;
		const double score = .1 + (loser.losses + winner.losses / 4.0) / 20.0;
		for(auto& war : catalog.wars) {
			const auto on = [&](std::vector<unsigned> const& side, unsigned c) { return std::ranges::find(side, c) != side.end(); };
			if(on(war.attackers, winner_owner) && on(war.defenders, loser_owner)) war.battle_score = std::min(rules.battle_score_max, war.battle_score + score);
			else if(on(war.defenders, winner_owner) && on(war.attackers, loser_owner)) war.battle_score = std::max(-40.0, war.battle_score - score);
		}
	}
}

inline void preview_advance_battles(preview_catalog& catalog, std::mt19937& dice, preview_military_sim_rules const& rules) {
	for(auto& b : catalog.battles) {
		if(b.over) continue;
		const bool shock = (b.days / rules.days_per_phase) % 2 == 1;
		const bool new_phase = b.days % rules.days_per_phase == 0;
		if(new_phase) {
			std::uniform_int_distribution<int> roll(0, rules.dice_sides - 1);
			b.attacker_die = roll(dice);
			b.defender_die = roll(dice);
		}
		const int attacker_die = b.attacker_die, defender_die = b.defender_die;
		// Each side's front line: up to the combat width of regiments with strength left, infantry and cavalry first.
		const auto front = [&](preview_catalog::battle_side const& side, unsigned width) {
			std::vector<std::pair<unsigned, unsigned>> line; // (army, regiment)
			for(const auto a : side.armies)
				for(unsigned r = 0; r < catalog.armies[a].units.size(); ++r)
					// EU4 takes a regiment out of the battle once it has under 1 man or under 0.01 morale (combat.cpp).
					if(catalog.armies[a].units[r].strength >= .001f && catalog.armies[a].units[r].morale >= .01f) line.emplace_back(a, r);
			std::ranges::stable_sort(line, {}, [&](auto const& u) {
				return catalog.unit_types[catalog.armies[u.first].units[u.second].type].kind == "artillery"sv;
			});
			if(line.size() > width) line.resize(width);
			return line;
		};
		const auto width_of = [&](preview_catalog::battle_side const& side) {
			return side.armies.empty() ? 15u : unsigned(std::max(1.0, preview_army_country(catalog, catalog.armies[side.armies.front()]).military.combat_width));
		};
		if(b.naval) {
			preview_naval_battle_day(catalog, b, dice, rules, attacker_die, defender_die);
			continue;
		}
		auto attackers = front(b.attacker, width_of(b.attacker)), defenders = front(b.defender, width_of(b.defender));
		// A side with no regiment able to fight (all under 1 man or 0.01 morale, e.g. an army that just lost a battle) loses
		// at once and retreats, like any beaten side below. Ending the battle here without that left both sides' armies
		// "fighting" for good: they never moved, besieged or met another army again, so such wars stood at war score 0.
		if(attackers.empty() && defenders.empty()) {
			b.over = true;
			for(auto const* side : {&b.attacker, &b.defender})
				for(const auto a : side->armies) { catalog.armies[a].state = preview_army::activity::idle; catalog.armies[a].battle = UINT_MAX; }
			continue;
		}
		if(!attackers.empty() && !defenders.empty()) {
			const auto strike = [&](auto const& from_line, auto const& to_line, int die, double& losses) {
				for(size_t i = 0; i < from_line.size(); ++i) {
					auto const& from_army = catalog.armies[from_line[i].first];
					auto const& from = from_army.units[from_line[i].second];
					auto const& target_ref = to_line[i % to_line.size()];
					auto& target_army = catalog.armies[target_ref.first];
					auto& target = target_army.units[target_ref.second];
					const auto hit = preview_regiment_hit(catalog.unit_types[from.type], from, preview_army_country(catalog, from_army),
						catalog.unit_types[target.type], preview_army_country(catalog, target_army), shock, die);
					const double lengthening = 1.0 + rules.war_length_damage * b.days;
					const float lost = float(std::min<double>(target.strength, hit.men * lengthening / 1000.0));
					target.strength -= lost;
					losses += lost * 1000.0;
					preview_war_record_loss(catalog, target_army.owner, from_army.owner, preview_loss_slot(catalog, target.type), lost * 1000.0);
					target.morale = float(std::max(0.0, target.morale - hit.morale * lengthening));
				}
			};
			// Generals: the side whose best general has more fire (shock) pips adds the difference to its fire (shock) rolls.
			const auto general = [&](preview_catalog::battle_side const& side) {
				int best = 0;
				for(const auto a : side.armies) best = std::max(best, catalog.armies[a].general_pips[shock ? 1 : 0]);
				return best;
			};
			const int attacker_general = general(b.attacker), defender_general = general(b.defender);
			strike(attackers, defenders, attacker_die + std::max(0, attacker_general - defender_general), b.defender.losses);
			strike(defenders, attackers, defender_die + std::max(0, defender_general - attacker_general), b.attacker.losses);
			// Regiments in the line lose BATTLE_DAILY_MORALE_DAMAGE of the maximum morale each day, those waiting in reserve
			// RESERVE_DAILY_MORALE_DAMAGE (0.02; reserves_organisation, 0 at the start, would reduce it).
			for(auto const* side : {&b.attacker, &b.defender}) {
				auto const& line = side == &b.attacker ? attackers : defenders;
				for(const auto a : side->armies) {
					auto& army = catalog.armies[a];
					const auto max_morale = preview_army_max_morale(catalog, army);
					for(unsigned r = 0; r < army.units.size(); ++r) {
						const bool fighting = std::ranges::find(line, std::pair<unsigned, unsigned>{a, r}) != line.end();
						auto& unit = army.units[r];
						unit.morale = float(std::max(0.0, unit.morale - (fighting ? rules.daily_morale_damage : rules.reserve_morale_damage) * max_morale));
					}
				}
			}
		}
		++b.days;
		// A side with no regiment left able to fight (men and at least 0.01 morale) loses; its armies retreat (EU4 keeps the
		// first days locked; not modelled).
		const auto beaten = [&](preview_catalog::battle_side const& side) {
			for(const auto a : side.armies)
				for(auto const& unit : catalog.armies[a].units)
					if(unit.strength >= .001f && unit.morale >= .01f) return false;
			return true;
		};
		const bool attacker_lost = beaten(b.attacker), defender_lost = beaten(b.defender);
		if(!attacker_lost && !defender_lost) continue;
		b.over = true;
		auto& loser = attacker_lost ? b.attacker : b.defender;
		auto& winner = attacker_lost ? b.defender : b.attacker;
		b.result = std::wstring(attacker_lost ? L"Defender" : L"Attacker") + L" won";
		if(!catalog.message_memory.empty() || catalog.player) {
			const std::wstring name = L"Battle of " + (b.province < catalog.names.size() ? catalog.names[b.province] : std::wstring{});
			const auto owners = [&](auto const& side) { std::vector<unsigned> v; for(const auto a : side.armies) v.push_back(catalog.armies[a].owner); return v; };
			// LANDBATTLEOVER_4 .. _6: each side's men (those left plus its losses) and losses, and the other side's leader.
			const auto men = [&](auto const& side) {
				double total = side.losses;
				for(const auto a : side.armies) for(auto const& unit : catalog.armies[a].units) total += std::max(0.f, unit.strength) * 1000.0;
				return std::to_wstring(std::llround(total));
			};
			const auto lost = [](auto const& side) { return std::to_wstring(std::llround(side.losses)); };
			const auto leader = [&](auto const& side) { return side.armies.empty() ? 0u : catalog.armies[side.armies.front()].owner; };
			const auto country_name = [&](unsigned id) { return id && id < catalog.countries.size() ? catalog.countries[id].name : std::wstring{}; };
			const auto view_of = [&](auto const& us, auto const& them, bool us_won) {
				return std::vector<std::pair<std::wstring, std::wstring>>{{L"$USNUM$", men(us)}, {L"$USLOSS$", lost(us)},
					{L"$THEIRNUM$", men(them)}, {L"$THEIRLOST$", lost(them)}, {L"$OTHER$", country_name(leader(them))},
					{L"$OTHERRESULT$", preview_localised(catalog, us_won ? "RESULT_LOSS" : "RESULT_WON")}};
			};
			preview_log_result(catalog, "LANDBATTLEOVER", owners(winner), true, name, b.province, view_of(winner, loser, true), leader(loser));
			preview_log_result(catalog, "LANDBATTLEOVER", owners(loser), false, name, b.province, view_of(loser, winner, false), leader(winner));
		}
		// Battle war score (eu4.exe FUN_1401dd600, land): WARSCORE_MAX_FROM_BATTLES / 2 (20) x the loser's losses /
		// (2 x the larger of the loser's land force limit in men and those losses), at least 0.1, for every war the
		// two owners fight on opposite sides; a war's battle score stays within +-40. The function's last term (two
		// battle fields, offsets 0x84 and 0xfc) is not identified and is left out.
		if(!winner.armies.empty() && !loser.armies.empty()) {
			const auto winner_owner = catalog.armies[winner.armies.front()].owner, loser_owner = catalog.armies[loser.armies.front()].owner;
			const double limit = loser_owner < catalog.countries.size() ? catalog.countries[loser_owner].economy.land_force_limit * 1000.0 : 0.0;
			const double denominator = 2.0 * std::max(limit, loser.losses);
			const double score = std::max(.1, denominator > 0 ? 20.0 * loser.losses / denominator : .1);
			for(auto& war : catalog.wars) {
				const auto on = [&](std::vector<unsigned> const& side, unsigned c) { return std::ranges::find(side, c) != side.end(); };
				if(on(war.attackers, winner_owner) && on(war.defenders, loser_owner)) war.battle_score = std::min(rules.battle_score_max, war.battle_score + score);
				else if(on(war.defenders, winner_owner) && on(war.attackers, loser_owner)) war.battle_score = std::max(-40.0, war.battle_score - score);
			}
		}
		preview_battle_war_exhaustion(catalog, winner, false);
		preview_battle_war_exhaustion(catalog, loser, false);
		for(const auto a : winner.armies) { catalog.armies[a].state = preview_army::activity::idle; catalog.armies[a].battle = UINT_MAX; }
		for(const auto a : loser.armies) {
			auto& army = catalog.armies[a];
			army.battle = UINT_MAX;
			std::erase_if(army.units, [](auto const& unit) { return unit.strength <= .001f; });
			// Retreat to the first neighbour the enemy does not hold.
			uint16_t refuge = 0;
			for(const auto q : catalog.neighbors[army.location])
				if(!catalog.water_province[q] && !catalog.impassable[q] && (q >= catalog.owners.size() ||
						!preview_armies_hostile(catalog, army.owner, catalog.owners[q]))) { refuge = q; break; }
			// Rebels stand in the land of those they fight: they fall back to a neighbour with no hostile army, and are
			// destroyed with none (Mercator's stand-in; EU4's rebel retreat is not traced).
			if(!refuge && army.rebel_faction)
				for(const auto q : catalog.neighbors[army.location])
					if(!catalog.water_province[q] && !catalog.impassable[q] && !std::ranges::any_of(catalog.armies, [&](auto const& other) {
							return !other.navy && !other.units.empty() && other.location == q && preview_armies_hostile(catalog, army.owner, other.owner); })) { refuge = q; break; }
			army.path.clear();
			if(refuge) {
				army.path.push_back(refuge);
				army.progress = 0;
				army.travel_days = 4.f;
				army.state = preview_army::activity::retreating;
			} else {
				army.state = preview_army::activity::idle;
				if(army.rebel_faction) army.units.clear();
			}
		}
	}
	// Destroyed armies keep their slot (battles and the selection refer to armies by index); they have no units.
}

inline double preview_land_upkeep(preview_catalog const& catalog, unsigned owner);
inline double preview_naval_upkeep(preview_catalog const& catalog, unsigned owner);
inline double preview_fort_upkeep(preview_catalog const& catalog, unsigned owner);
inline double preview_state_upkeep(preview_catalog const& catalog, unsigned owner, float map_width, uint32_t only_area);
// The new game's monthly update (gamestate.cpp "Initializing new game", FUN_140773b20 -> FUN_14075d690(.., 1) ->
// FUN_1402f36c0 with the power gain): one month of monarch power for every country, the AI's national focus already set.
// With it the 1445.1.20 save has three monthly gains after the start (setup, Dec 1, Jan 1), as its powers show (Jaunpur
// 112 -> 143 administrative: 3 x (8 + 2)).
// The historical lucky nations (the default game rule; FUN_140761d20): common/historial_lucky.txt's tags in file order
// ("Order here is the priority for taking them, if trigger is true"), skipping countries that do not exist, human players
// and those whose trigger fails, until eight are lucky (the 8 is eu4.exe's own, iVar26 = 8 in FUN_140761d20; no define).
// They carry the static modifier luck. With France played the 1444 start gives CAS, TUR, MOS, ENG, HAB, POR, MJZ and BRA,
// the France 1445 save's luck = yes. The triggers are read with the start's facts: always, exists, is_year and
// NOT/AND/OR; any other trigger counts as false and is reported on stderr. EU4 re-checks the list later in the game
// (a tag such as SPA or GBR taking over); Mercator chooses once.
inline bool preview_lucky_trigger(preview_catalog const& catalog, uint32_t parent, bool any) {
	auto const& nodes = catalog.lucky_doc.nodes;
	const auto exists = [&](std::string_view tag) {
		return std::ranges::any_of(catalog.countries, [&](preview_country const& k) { return k.owned && k.tag == tag; });
	};
	bool result = !any;
	for(auto n = nodes[parent].first_child; n; n = nodes[n].next_sibling) {
		auto const& node = nodes[n];
		bool holds = false;
		if(node.block && preview_logic_key(node.key, "NOT")) holds = !preview_lucky_trigger(catalog, n, true);
		else if(node.block && preview_logic_key(node.key, "AND")) holds = preview_lucky_trigger(catalog, n, false);
		else if(node.block && preview_logic_key(node.key, "OR")) holds = preview_lucky_trigger(catalog, n, true);
		else if(!node.block && node.key == "always"sv) holds = node.value == "yes"sv;
		else if(!node.block && node.key == "exists"sv) holds = node.value == "yes"sv || node.value == "no"sv ? false : exists(node.value);
		else if(!node.block && node.key == "is_year"sv) holds = catalog.start_year >= std::atoi(node.value.c_str());
		else std::fprintf(stderr, "historial_lucky.txt: trigger %s is not read (counts as false)\n", node.key.c_str());
		if(any && holds) return true;
		if(!any && !holds) return false;
	}
	return result;
}
inline void preview_choose_lucky_nations(preview_catalog& catalog) {
	constexpr int lucky_nations = 8;
	int chosen = 0;
	for(auto const& [tag, trigger] : catalog.lucky_candidates) {
		if(chosen >= lucky_nations) break;
		for(size_t id = 1; id < catalog.countries.size(); ++id) {
			auto& k = catalog.countries[id];
			if(k.tag != tag || !k.owned || k.lucky) continue;
			if(preview_human(catalog, id, catalog.player) || id == catalog.rolled_player) break;
			if(!preview_lucky_trigger(catalog, trigger, false)) break;
			k.lucky = true;
			for(auto const& [key, value] : catalog.luck_modifiers) k.start_modifiers[key] += value;
			++chosen;
			break;
		}
	}
	if(std::getenv("MERCATOR_LUCKY_DEBUG")) {
		std::fprintf(stderr, "lucky nations (player %u, rolled %u):", catalog.player, catalog.rolled_player);
		for(auto const& k : catalog.countries) if(k.lucky) std::fprintf(stderr, " %s", k.tag.c_str());
		std::fprintf(stderr, "\n");
	}
}
// Leader upkeep (eu4.exe FUN_140384a60, the monthly power cost after the policies'):
//  - military power (kind 2): the land leaders (generals and conquistadors) beyond the land pool;
//  - diplomatic power (kind 1): the naval leaders (admirals and explorers) beyond the naval pool;
//  - each costs NMilitary.LEADER_MAINTENANCE_COST.
// Leaders that are rulers, heirs or consorts are not counted (roster person != 0), nor are conquistadors and explorers
// on an exploration mission (none in Mercator).
// The pools (FUN_1403841b0 land, FUN_140384450 naval): whole free_leader_pool plus whole free_land_leader_pool
// (free_navy_leader_pool), each truncated. Their sources:
//  - free_leader_pool: start_modifiers holds base_values and the power_projection static; the ai_nation static adds
//    its value for AI countries;
//  - the land_forcelimit / naval_forcelimit statics give their value per 100 force limit ("#80 Army forcelimit -> +1
//    free leader", common/static_modifiers). The exe's scaling of these statics is not traced.
// A leader counts while its registry entry is alive (preview_historical_management::roster).
inline int preview_leader_pool(preview_catalog const& catalog, size_t id, bool navy) {
	auto const& k = catalog.countries[id];
	const auto modifier = [&](std::string_view key) { const auto found = k.start_modifiers.find(key); return found == k.start_modifiers.end() ? 0.0 : found->second; };
	// The static's share in eu4.exe's fixed point (thousandths, truncated), as preview_fixed_term.
	const double scaled = (navy ? catalog.forcelimit_navy_leader_pool : catalog.forcelimit_land_leader_pool) *
		(navy ? k.economy.naval_force_limit : k.economy.land_force_limit) / 100.0 * 1000.0;
	const double general = modifier("free_leader_pool") + (!preview_human(catalog, id, catalog.player) ? catalog.ai_nation_leader_pool : 0.0);
	const double own = modifier(navy ? "free_navy_leader_pool" : "free_land_leader_pool") + std::trunc(scaled + (scaled < 0 ? -1e-6 : 1e-6)) / 1000.0;
	return int(std::trunc(general + 1e-9)) + int(std::trunc(own + 1e-9));
}
inline int preview_leader_count(preview_catalog const& catalog, size_t id, bool navy) {
	if(id >= catalog.management.size()) return 0;
	auto const& record = catalog.management[id];
	int n = 0;
	for(size_t l = 0; l < record.leader_frames.size(); ++l) {
		const uint8_t type = record.leader_frames[l][0];
		if(navy ? (type != 2 && type != 4) : (type != 1 && type != 3)) continue;
		if(l < record.roster.size() && (record.roster[l].death <= catalog.start_days + int(catalog.today) || record.roster[l].person)) continue;
		++n;
	}
	return n;
}
inline double preview_leader_upkeep(preview_catalog const& catalog, size_t id, size_t kind) {
	if(kind == 0) return 0.0;
	const bool navy = kind == 1;
	const int over = preview_leader_count(catalog, id, navy) - preview_leader_pool(catalog, id, navy);
	return over > 0 ? over * catalog.defines.get("NMilitary.LEADER_MAINTENANCE_COST", 1.0) : 0.0;
}
// War taxes (eu4.exe country +0xd08). Raised or stopped by the player (the economy view's raise_wartaxes button); the
// AI's use is not ported. While raised and at war (FUN_14033ce50: +0xd08 and the at-war flag +0x289b):
//  - the war_taxes static modifier applies (common/static_modifiers: lower land, naval and mercenary maintenance);
//  - the month's military power costs include the war taxes' cost (FUN_140384a60, MIL_UPKEEP_WAR_TAXES): power
//    spending 0x18 (FUN_14033ce70 -> FUN_1409526d0), NCountry.PS_RAISE_WAR_TAXES x (1 + war_taxes_cost_modifier,
//    modifier 0x12d), clamped to [PS_WAR_TAXES_LIMIT_MIN, NCountry.POWER_MAX], whole points; all_power_cost does not
//    apply;
//  - the monthly update (FUN_1402f36c0) stops them (DisableWartaxes FUN_14033cdd0, the RAISEWARTAXESSTOPPED message)
//    when the whole military power is below 1.
// Defined in eu4_preview_events.hpp (which includes this header).
inline bool preview_has_country_modifier(preview_country const& c, std::string_view name);
inline bool preview_add_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name, preview_day today, int days);
inline void preview_remove_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name);
inline bool preview_country_at_war(preview_catalog const& catalog, unsigned id) {
	return std::ranges::any_of(catalog.wars, [&](auto const& w) {
		return std::ranges::find(w.attackers, id) != w.attackers.end() || std::ranges::find(w.defenders, id) != w.defenders.end(); });
}
inline int preview_war_taxes_cost(preview_catalog const& catalog, preview_country const& c) {
	const long long base = (long long)std::llround(catalog.defines.get("NCountry.PS_RAISE_WAR_TAXES", 2.0) * 1000.0);
	const long long scaled = (std::llround([&] { const auto f = c.start_modifiers.find("war_taxes_cost_modifier"); return f == c.start_modifiers.end() ? 0.0 : f->second; }() * 1000.0) + 1000) * base / 1000;
	const long long low = std::llround(catalog.defines.get("NCountry.PS_WAR_TAXES_LIMIT_MIN", 0.0) * 1000.0);
	const long long high = std::llround(catalog.defines.get("NCountry.POWER_MAX", 999.0) * 1000.0);
	return int((scaled < low ? low : scaled > high ? high : scaled) / 1000);
}
inline bool preview_war_taxes_active(preview_catalog const& catalog, unsigned id) {
	return id < catalog.countries.size() && catalog.countries[id].war_taxes && preview_country_at_war(catalog, id);
}
// The war_taxes static modifier follows preview_war_taxes_active.
inline void preview_sync_war_taxes_modifier(preview_catalog& catalog, unsigned id) {
	const bool want = preview_war_taxes_active(catalog, id);
	if(want == preview_has_country_modifier(catalog.countries[id], "war_taxes")) return;
	if(want) preview_add_country_modifier(catalog, id, "war_taxes", catalog.today, -1);
	else preview_remove_country_modifier(catalog, id, "war_taxes");
}
inline void preview_set_war_taxes(preview_catalog& catalog, unsigned id, bool on) {
	if(!id || id >= catalog.countries.size()) return;
	catalog.countries[id].war_taxes = on;
	preview_sync_war_taxes_modifier(catalog, id);
}
inline double preview_war_taxes_upkeep(preview_catalog const& catalog, size_t id, size_t kind) {
	return kind == 2 && preview_war_taxes_active(catalog, unsigned(id)) ? double(preview_war_taxes_cost(catalog, catalog.countries[id])) : 0.0;
}
inline void preview_start_month_tick(preview_catalog& catalog) {
	catalog.start_tick_done = true;
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& country = catalog.countries[id];
		if(!country.economy.known || !country.owned) continue;
		if(!preview_human(catalog, id, catalog.player) && country.military.focus < 0) country.military.focus = 0;
		for(size_t k = 0; k < 3; ++k) {
			const double gain = preview_monthly_power(catalog.defines, country, k);
			country.military.power[k] = std::min(999.0, country.military.power[k] + gain) - preview_policy_cost(catalog.defines, country, k) -
				preview_leader_upkeep(catalog, id, k) - preview_war_taxes_upkeep(catalog, id, k);
			if(!preview_human(catalog, id, catalog.player)) preview_ai_pool_month(catalog.defines, country, k, gain); // the AI's short-term pool (FUN_1402f36c0)
		}
	}
}
// Monthly: regiments outside battle refill MONTHLY_REINFORCE of their strength from their owner's manpower pool, morale
// recovers MORALE_RECOVERY_SPEED of the maximum (more at home), and pools refill with the monthly recovery.
// Subjects pay their overlord monthly: the subject type's pays_overlord (vassal 1, march 0, personal union 0, eyalet 1.25)
// x the overlord's vassal_income (base_values 0.1, legitimacy's static 0.1 scaled by (legitimacy - 50) / 100, government
// reforms) x the subject's monthly tax. Booked as the subject's expense 21 (vassal fee) and the overlord's income 5. From
// the 1445 save's ledgers: France's appanages pay 0.1497 of their tax (0.15 at legitimacy 100), Muscovy's vassals 0.1384
// (0.1392 at 89.2), the Timurids' 0.469 (0.1 + 0.33 + 0.039), papal and republican overlords 0.099.
// A subject at 50 or more liberty desire pays nothing (EU4's rule as the game describes it; the 1445 save: the six subjects
// above 50 in both reference saves pay nothing, the four that fall below 50 between them pay only the later month; the
// branch in eu4.exe is not traced). Liberty desire is computed monthly by preview_update_liberty_desire.
// Comparison runs can still read EU4's values from the reference saves ("liberty" lines, linear between their dates,
// preview_rolled_liberty) to compare against.
inline double preview_rolled_liberty(preview_catalog const& catalog, unsigned country) {
	preview_catalog::rolled_liberty_point const* before = nullptr;
	preview_catalog::rolled_liberty_point const* after = nullptr;
	const int today = int(catalog.today);
	for(auto const& p : catalog.rolled_liberty) {
		if(p.country != country) continue;
		if(p.day <= today && (!before || p.day > before->day)) before = &p;
		if(p.day > today && (!after || p.day < after->day)) after = &p;
	}
	if(!before && !after) return -1.0;
	if(!before) return after->value;
	if(!after) return before->value;
	return before->value + (after->value - before->value) * double(today - before->day) / double(after->day - before->day);
}
// Liberty desire of a subject towards its overlord (eu4.exe FUN_1403ca1a0, docs/EU4_DECOMPILED_RULES.md "Liberty desire"),
// the terms Mercator has inputs for, summed and kept within MIN/MAX_LIBERTY_DESIRE 0..100:
// - the subject type's base_liberty_desire, plus liberty_desire_development_ratio x the subject's development;
// - relative power x 75 (RELATIVE_POWER_MULTIPLIER): land = (2 x the manpower share + the regiment share) / 4 and
//   economy = the development share / 4, each share = the subjects' / (the subjects' + the overlord's). Relative power
//   class 1 counts the subject alone, class 2 every subject of the overlord in class 2 (vassals and marches). eu4.exe
//   weighs manpower and regiments by their combat value (FUN_14093ca70, FUN_140ae0f00); max manpower and regiment counts
//   stand in for them, and the share form a / (a + b) is inferred from the saves (fits better than a / b);
// - trust: (trust - 50) x -0.4, with trust 85 for every subject (calibrated: 59 of the 63 vassals in the 1444 save start at
//   85, the rest at 70-95 after start-date wars; appanages and daimyos store none, and 85 fits them best). Trust is not
//   otherwise tracked;
// - the subject's opinion of its overlord: x -0.1 when positive, x -0.2 when negative. Mercator counts +50 for the
//   subject relation (fitted for every type), same religion +25 or -10, the overlord's core on the subject's land -20,
//   same dynasty +15 and royal marriage +25 (common/opinion_modifiers); opinion modifiers from events and past wars are not
//   tracked;
// - diplomatic technology above the overlord's x 5; same dynasty x the type's liberty_desire_same_dynasty; royal marriage
//   -5; negative prestige x the type's liberty_desire_negative_prestige.
// Not counted: the overlord's diplomatic reputation, historical friends and rivals, modifiers (liberty_desire,
// reduced_liberty_desire), war exhaustion, mercantilism, the countries supporting independence.
// Against the saves' cached_liberty_desire (vassals, marches, appanages, daimyos, personal unions): the 1444 save 66 of 101
// within 5 and 92 on the same side of 50; the 1445 save 84 of 89 on the same side. Other subject types are not computed (-1).
inline void preview_update_liberty_desire(preview_catalog& catalog) {
	const size_t n = catalog.countries.size();
	std::vector<double> development(n, 0.0), regiments(n, 0.0);
	std::vector<uint8_t> overlord_core(n, 0);
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
		const unsigned owner = catalog.owners[p];
		if(!owner || owner >= n) continue;
		auto const& profile = catalog.province_profiles[p];
		development[owner] += double(profile.development[0] + profile.development[1] + profile.development[2]);
		const unsigned overlord = catalog.countries[owner].overlord;
		if(overlord && std::ranges::find(profile.core_countries, overlord) != profile.core_countries.end()) overlord_core[owner] = 1;
	}
	for(auto const& army : catalog.armies)
		if(!army.navy && army.owner < n) regiments[army.owner] += double(army.units.size());
	static constexpr char const* computed[] = {"vassal", "march", "appanage", "daimyo_vassal", "personal_union"};
	const auto params = [&](preview_country const& c) -> preview_catalog::subject_liberty_info const* {
		if(!c.owned || !c.overlord || c.overlord >= n) return nullptr;
		// A mod's type built on a computed one (copy_from, Anbennar's great_daimyo_vassal and vizier_vassal from vassal,
		// Harbor #487) takes its terms the same way.
		bool known = false;
		std::string_view t = c.subject_type;
		for(int depth = 0; depth < 8 && !known && !t.empty(); ++depth) {
			known = std::ranges::find(computed, t) != std::end(computed);
			const auto base = catalog.subject_copy_from.find(std::string(t));
			t = base == catalog.subject_copy_from.end() ? std::string_view{} : std::string_view(base->second);
		}
		if(!known) return nullptr;
		const auto found = catalog.subject_liberty.find(c.subject_type);
		return found == catalog.subject_liberty.end() ? nullptr : &found->second;
	};
	const auto share = [](double a, double b) { return a + b > 0 ? a / (a + b) : 0.0; };
	for(size_t id = 1; id < n; ++id) {
		auto& s = catalog.countries[id];
		auto const* type = params(s);
		if(!type) { s.liberty_desire = -1; continue; }
		auto const& o = catalog.countries[s.overlord];
		double manpower = 0, regs = 0, dev = 0;
		for(size_t other = 1; other < n; ++other) {
			auto const& k = catalog.countries[other];
			if(other != id) {
				if(type->power_class != 2 || k.overlord != s.overlord) continue;
				auto const* kt = params(k);
				if(!kt || kt->power_class != 2) continue;
			}
			manpower += k.economy.max_manpower; regs += regiments[other]; dev += development[other];
		}
		const double land = (2.0 * share(manpower, o.economy.max_manpower) + share(regs, regiments[s.overlord])) / 4.0;
		const double economy = share(dev, development[s.overlord]) / 4.0;
		const bool same_dynasty = !s.ruler_dynasty.empty() && s.ruler_dynasty == o.ruler_dynasty;
		const bool married = std::ranges::find(s.royal_marriages, s.overlord) != s.royal_marriages.end();
		const double opinion = 50.0 + (s.religion_key == o.religion_key ? 25.0 : -10.0) - (overlord_core[id] ? 20.0 : 0.0)
			+ (same_dynasty ? 15.0 : 0.0) + (married ? 25.0 : 0.0);
		constexpr double trust = 85.0;
		double ld = type->base + type->development_ratio * development[id] + 75.0 * (land + economy)
			- 0.4 * (trust - 50.0) + (opinion > 0 ? -0.1 * opinion : -0.2 * opinion)
			+ 5.0 * std::max(0.0, double(s.tech[1]) - double(o.tech[1]))
			+ (same_dynasty ? type->same_dynasty : 0.0) - (married ? 5.0 : 0.0)
			- std::min(0.0, s.prestige) * type->negative_prestige;
		s.liberty_desire = std::clamp(ld, 0.0, 100.0);
	}
}
// A subject's monthly payment to its overlord (as preview_pay_overlords pays it); 0 for a type that pays nothing.
inline double preview_subject_payment(preview_catalog const& catalog, size_t id) {
	auto const& s = catalog.countries[id];
	if(!s.owned || !s.overlord || s.overlord >= catalog.countries.size() || s.overlord == id) return 0;
	const auto pays = catalog.subject_pays_overlord.find(s.subject_type);
	if(pays == catalog.subject_pays_overlord.end() || pays->second <= 0) return 0;
	if(s.liberty_desire >= catalog.defines.get("NCountry.HIGH_LIBERTY_DESIRE", 50.0)) return 0;
	auto const& o = catalog.countries[s.overlord];
	const auto rate = o.start_modifiers.find("vassal_income");
	return pays->second * std::max(0.0, rate == o.start_modifiers.end() ? 0.0 : rate->second) * std::max(0.0, s.economy.monthly_tax);
}
// A value in two decimals cut towards zero, as eu4.exe prints its fixed-point thousandths ("0.92").
inline std::wstring preview_two_decimals(double v) {
	wchar_t b[32];
	std::swprintf(b, 32, L"%.2f", std::trunc(v * 100.0 + (v < 0 ? -1e-6 : 1e-6)) / 100.0);
	return b;
}
inline void preview_pay_overlords(preview_catalog& catalog) {
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& s = catalog.countries[id];
		if(!s.owned || !s.overlord || s.overlord >= catalog.countries.size() || s.overlord == id) continue;
		const auto pays = catalog.subject_pays_overlord.find(s.subject_type);
		if(pays == catalog.subject_pays_overlord.end() || pays->second <= 0) continue;
		auto& o = catalog.countries[s.overlord];
		const double fee = preview_subject_payment(catalog, id);
		if(fee <= 0) continue;
		s.military.treasury -= fee;
		s.military.expense_book[21] += fee;
		o.military.treasury += fee;
		o.military.income_book[5] += fee;
	}
}
// Prestige: the yearly `prestige` modifier (power projection's among them), less `prestige_decay` (base_values 5%) of the
// current prestige a year, a twelfth each month, cut towards 0 to 0.001 and kept within -100 and 100. The cut is inferred
// from the saves' fixed-point values: from 5, two updates give 4.960 at power projection 0 or 1 and 4.961 at 2 (step
// -0.020 then -0.019), -4.960 and -4.958 below 0; all 495 such countries of the 1444 save fit, and 5 updates give the
// 1445 save's 4.900 / 4.902 / 4.904.
// The static uncontested_cores (prestige -0.1 a year) applies scaled by the country's count at +0x20f4 (eu4.exe
// FUN_140934640: the static at the statics table +0x7f0, scale = the count x 1000), the cores it holds on provinces another
// country owns. In the 1445 save a country's prestige is 0.041 under Mercator's for each such core (1 core: 31 of 44
// countries at -0.040 to -0.043; 2: -0.083; 4: -0.164), the 5 updates x -0.1 / 12. Which cores count is inferred: leaving
// out those on its own subjects' provinces fits 56 of the 84 countries with such cores (all cores: 49); the rest, for
// example Naples on Aragon's or Afghanistan on the Timurids', pay less or nothing, unexplained.
inline void preview_count_uncontested_cores(preview_catalog& catalog) {
	std::vector<unsigned> count(catalog.countries.size(), 0);
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p)
		for(const auto c : catalog.province_profiles[p].core_countries)
			if(c != catalog.owners[p] && c < count.size()
					&& !std::ranges::any_of(catalog.countries[c].subjects, [&](auto const& sub) { return sub.first == catalog.owners[p]; }))
				++count[c];
	for(size_t id = 0; id < catalog.countries.size(); ++id) catalog.countries[id].uncontested_core_prestige = catalog.uncontested_cores_prestige * count[id];
}
inline void preview_prestige_month(preview_country& country) {
	const auto modifier = [&](char const* key) {
		const auto found = country.start_modifiers.find(key);
		return found == country.start_modifiers.end() ? 0.0 : found->second;
	};
	const double step = (modifier("prestige") + country.uncontested_core_prestige - country.prestige * modifier("prestige_decay")) / 12.0 * 1000.0;
	country.prestige = std::clamp(country.prestige + std::trunc(step + (step < 0 ? -1e-6 : 1e-6)) / 1000.0, -100.0, 100.0);
}
inline void preview_advance_military_month(preview_catalog& catalog, preview_military_sim_rules const* rules_override = nullptr) {
	auto const& rules = rules_override ? *rules_override : catalog.sim_rules;
	preview_update_liberty_desire(catalog);
	preview_pay_overlords(catalog);
	preview_count_uncontested_cores(catalog);
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& country = catalog.countries[id];
		if(!country.economy.known) continue;
		country.military.manpower = std::min(country.economy.max_manpower, country.military.manpower + country.economy.monthly_manpower);
		country.military.sailors = std::min(country.economy.max_sailors, country.military.sailors + country.economy.monthly_sailors);
		// The AI's national focus: administrative, set in the first days (inferred from the 1445 save, not traced: 555 of
		// 557 countries have national_focus=ADM; the 1444.11.13 save has none yet). Before the month's gain, as the game's
		// first monthly tick already counts it (Jaunpur 112 -> 143 administrative by 1445.1.20).
		if(!preview_human(catalog, id, catalog.player) && country.owned && country.military.focus < 0) country.military.focus = 0;
		for(size_t k = 0; k < 3; ++k) {
			const double gain = preview_monthly_power(catalog.defines, country, k);
			// The policies' monthly cost (preview_policy_cost), the leaders' (preview_leader_upkeep) and the war taxes'
			// (preview_war_taxes_upkeep) after the gain.
			country.military.power[k] = std::min(999.0, country.military.power[k] + gain) - preview_policy_cost(catalog.defines, country, k) -
				preview_leader_upkeep(catalog, id, k) - preview_war_taxes_upkeep(catalog, id, k);
			if(!preview_human(catalog, id, catalog.player)) preview_ai_pool_month(catalog.defines, country, k, gain); // the AI's short-term pool (FUN_1402f36c0)
		}
		if(country.debase_months > 0) --country.debase_months; // debase charges recharge a month at a time (preview_debase_currency)
		// Raised war taxes stop when the military power runs out (FUN_1402f36c0), else their modifier follows the wars.
		if(country.war_taxes && preview_war_taxes_active(catalog, unsigned(id)) && int(country.military.power[2]) < 1) country.war_taxes = false;
		if(country.war_taxes || preview_has_country_modifier(country, "war_taxes")) preview_sync_war_taxes_modifier(catalog, unsigned(id));
		preview_prestige_month(country);
		{
			auto& m = country.military;
			const double land = preview_land_upkeep(catalog, unsigned(id)), naval = preview_naval_upkeep(catalog, unsigned(id)),
				forts = preview_fort_upkeep(catalog, unsigned(id)), state = preview_state_upkeep(catalog, unsigned(id), 5632.f, 0u);
			m.treasury += country.economy.monthly_tax + country.economy.monthly_production + country.economy.monthly_gold - land - naval - forts - state;
			m.income_book[0] += country.economy.monthly_tax; m.income_book[1] += country.economy.monthly_production; m.income_book[3] += country.economy.monthly_gold;
			m.expense_book[6] += land; m.expense_book[7] += naval; m.expense_book[8] += forts; m.expense_book[2] += state;
		}
	}
	// Attrition, as EU4 computes it (decompiled from eu4.exe; docs/EU4_DECOMPILED_RULES.md), in percent of strength a month:
	//  - supply: the owner's regiments in the province (its weight) over the supply limit, weight / limit when the weight
	//    is larger, else 0;
	//  - hostile: in a province held by a foreign power it is at war with, and still controlled by its owner, the owner's
	//    hostile_attrition (0 at the start) + the province's local_hostile_attrition (static modifiers: tropical 2, arctic
	//    and arid 1, mild/normal/severe winter 1/2/3 while winter lasts; monsoons, whose season is not in the files, are
	//    left out) + SIEGE_ATTRITION (1) while the province is besieged;
	//  - total = max(supply + hostile, hostile) x (1 + land_attrition, at least 0.1; 0 at the start), at most the
	//    land_province static modifier's max_attrition (5).
	std::map<std::pair<uint16_t, unsigned>, double> weight;
	for(auto const& army : catalog.armies)
		if(!army.navy && !army.units.empty()) weight[{army.location, army.owner}] += double(army.units.size());
	for(auto& army : catalog.armies) {
		if(army.navy || army.units.empty()) continue;
		const auto p = army.location;
		const double limit = preview_supply_limit(catalog, p, army.owner);
		const double load = weight[{p, army.owner}];
		const double supply = limit > 0 && load > limit ? load / limit : 0.0;
		double hostile = 0;
		const unsigned controller = p < catalog.controllers.size() ? catalog.controllers[p] : 0u;
		const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
		if(controller && controller != army.owner && controller == owner && preview_armies_hostile(catalog, army.owner, controller)) {
			static constexpr std::array<double, 4> climate{0, 2, 1, 1};
			if(p < catalog.climate_zones.size()) hostile += climate[std::min<size_t>(3, catalog.climate_zones[p])];
			if(catalog.winter_season && p < catalog.winter_zones.size()) hostile += std::min<int>(3, catalog.winter_zones[p]);
			if(std::ranges::any_of(catalog.sieges, [&](auto const& s) { return s.province == p; })) hostile += 1.0;
		}
		army.attrition = float(std::min(5.0, std::max(supply + hostile, hostile)));
		for(auto& unit : army.units) {
			const float before = unit.strength;
			unit.strength = float(unit.strength * (1.0 - army.attrition / 100.0));
			preview_war_record_loss(catalog, army.owner, 0, preview_loss_slot(catalog, unit.type) + 1, (before - unit.strength) * 1000.0);
		}
	}
	for(auto& army : catalog.armies) {
		if(army.units.empty() || army.navy || army.state == preview_army::activity::fighting) continue;
		auto& owner = catalog.countries[army.owner];
		const bool marching = army.forced_march && !army.path.empty(); // NO_MORALE_WHILE_FORCE_MARCH
		const bool home = army.location < catalog.controllers.size() && catalog.controllers[army.location] == army.owner;
		const double max_morale = preview_army_max_morale(catalog, army);
		const double recovery = (rules.morale_recovery + (home ? rules.morale_recovery_home : 0.0)) * max_morale;
		for(auto& unit : army.units) {
			if(!marching) unit.morale = float(std::min(max_morale, unit.morale + recovery));
			const double wanted = std::min<double>(rules.monthly_reinforce, 1.0 - unit.strength) * 1000.0;
			const double taken = std::min(wanted, std::max(0.0, owner.military.manpower));
			owner.military.manpower -= taken;
			unit.strength = float(std::min(1.0, unit.strength + taken / 1000.0));
		}
	}
}

// Blockade of a coastal province: enemy fleets in the neighbouring sea zones, (total sail speed / NMilitary.BLOCKADE_FACTOR
// (3)) x blockade efficiency (1) / the province's development, at most 1.
inline double preview_blockade(preview_catalog const& catalog, uint16_t province) {
	if(province >= catalog.province_profiles.size() || !catalog.province_profiles[province].coastal) return 0;
	const unsigned holder = province < catalog.controllers.size() && catalog.controllers[province] ? catalog.controllers[province] :
		province < catalog.owners.size() ? catalog.owners[province] : 0u;
	double speed = 0;
	for(auto const& fleet : catalog.armies) {
		if(!fleet.navy || fleet.units.empty() || !preview_at_war(catalog, fleet.owner, holder)) continue;
		if(std::ranges::find(catalog.neighbors[province], fleet.location) == catalog.neighbors[province].end()) continue;
		for(auto const& ship : fleet.units) speed += catalog.unit_types[ship.type].sail_speed;
	}
	auto const& d = catalog.province_profiles[province].development;
	return std::min(1.0, speed / 3.0 / std::max(1, d[0] + d[1] + d[2]));
}

// Sieges, daily. An army standing idle in a province whose controller it is at war with besieges it, if it has
// SIEGE_FORCE_NEEDED_MULTIPLIER times the garrison. The fort level is the province's (+0x2de0: fort buildings,
// capital_city and modifiers), the full garrison fort level x GARRISON_SIZE x (1 + the controller's garrison_size + the
// province's local_garrison_size) (FUN_140a0e860). Each phase (preview_siege_phase_days) (eu4.exe combat.cpp
// FUN_14023fce0):
//  - bonus (FUN_140240db0) = siege status + the general's siege pips + breaches + artillery - fort level + the obsolete
//    fort term max(0, (the besieger's best fort level - max(2, level)) / 2) + 1 while the garrison is below half, + the
//    coastal term (FUN_140243440): when the controller is the rebels or can have ships, a coastal fort not blockaded
//    -2 (-1 when the rebels besiege), blockaded the besieger's siege_blockade_progress + its admirals' siege pips;
//  - artillery (FUN_140242bd0): the besiegers' artillery strength x (1 + artillery_level_modifier) / (level / 2 + 1),
//    at most artillery_levels_available_vs_fort, at least 1 when above 0;
//  - a d14 roll; total = roll + bonus (99 with the garrison below SIEGE_GARRISON_SURRENDER); a 1 that would win is a 2;
//  - 1: disease (SIEGE_DISEASE_IMPACT of the besiegers); else when artillery / 2 + roll + obsolete / 2 < 14, or at
//    MAX_BREACH, or total >= SIEGE_WIN: total above 4 and below SIEGE_WIN - 8 supplies shortage (status +
//    SIEGE_BONUS_SUPPLIES_SHORTAGE, garrison -1%), below - 6 food (+FOOD, -3%), below - 4 water (+WATER, -5%), below
//    SIEGE_WIN desertion (+DEFENDERS_DESERT, -10%), else the fort falls; otherwise a breach (+1 breach, status + 2,
//    garrison -5%);
//  - the status is kept within 0 and SIEGE_MEMORY + the besieger's best fort level x SIEGE_MEMORY_SCALED (FUN_14023ca20).
// The besieger's best fort level (country +0x2020) is taken as its highest owned fort level. Not ported: the
// province's persistent garrison and status between sieges. Unfortified provinces fall after one phase. Returns the taken provinces and their new controllers; the caller
// applies them (the map recolours occupied land).
inline double preview_siege_modifier(preview_country const& country, char const* key) {
	const auto found = country.start_modifiers.find(key);
	return found == country.start_modifiers.end() ? 0.0 : found->second;
}
// A province modifier from its buildings (local_defensiveness, local_garrison_size).
inline double preview_siege_local(preview_catalog const& catalog, uint16_t p, std::string_view key) {
	double total = 0;
	if(p >= catalog.province_profiles.size()) return 0;
	for(auto const& name : catalog.province_profiles[p].buildings)
		for(auto const& def : catalog.building_defs)
			if(def.key == name) {
				for(auto const& [modifier, amount] : def.modifiers) if(modifier == key) total += amount;
				break;
			}
	return total;
}
// Days of a siege phase (eu4.exe FUN_140242340): DAYS_PER_SIEGE_PHASE x max(0.1, 1 + fort defence - siege ability -
// tactics), fort defence (FUN_1402418c0) = the controller's defensiveness + the province's local_defensiveness, siege
// ability (FUN_140241d70) = the besieger's siege_ability (the leader's and the army's own terms are not modelled), and,
// unless the rebels besiege or hold it, tactics (FUN_1402416f0) = 0.25 x (the besieger's military tactics - the
// controller's), within +-0.5; all in thousandths as the exe has them.
inline unsigned preview_siege_phase_days(preview_catalog const& catalog, preview_military_sim_rules const& rules, uint16_t province, unsigned besieger, unsigned holder) {
	if(besieger >= catalog.countries.size() || holder >= catalog.countries.size()) return rules.siege_phase_days;
	auto const& b = catalog.countries[besieger];
	auto const& h = catalog.countries[holder];
	const auto fp = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	const bool rebels = b.tag == "REB"sv;
	const int64_t ability = rebels ? 0 : fp(preview_siege_modifier(b, "siege_ability"));
	int64_t tactics = 0;
	if(!rebels && h.tag != "REB"sv)
		tactics = std::clamp<int64_t>((fp(preview_siege_modifier(b, "military_tactics")) - fp(preview_siege_modifier(h, "military_tactics"))) * 250 / 1000, -500, 500);
	const int64_t defence = fp(preview_siege_modifier(h, "defensiveness")) + fp(preview_siege_local(catalog, province, "local_defensiveness"));
	const int64_t factor = std::max<int64_t>(100, defence + 1000 - ability - tactics);
	return unsigned(std::max<int64_t>(1, int64_t(rules.siege_phase_days) * 1000 * factor / 1000 / 1000));
}
// The province's full garrison (FUN_140a0e860): fort level x GARRISON_SIZE x (1 + the controller's garrison_size + the
// province's local_garrison_size).
inline double preview_full_garrison(preview_catalog const& catalog, preview_military_sim_rules const& rules, uint16_t province) {
	const int level = province < catalog.province_profiles.size() ? int(std::lround(catalog.province_profiles[province].fort_level)) : 0;
	const unsigned holder = province < catalog.controllers.size() ? catalog.controllers[province] : 0u;
	return std::max(0, level) * rules.garrison_size *
		std::max(0.0, 1.0 + (holder && holder < catalog.countries.size() ? preview_siege_modifier(catalog.countries[holder], "garrison_size") : 0.0) +
			preview_siege_local(catalog, province, "local_garrison_size"));
}
// The men a siege needs, in thousands (FUN_140a1edf0): 1 without a fort, else the full garrison (whole men) x
// SIEGE_FORCE_NEEDED_MULTIPLIER (whole), x GARRISON_SIZE / 1,000,000, truncated as the exe's fixed point does.
inline int preview_siege_force_thousands(preview_catalog const& catalog, preview_military_sim_rules const& rules, uint16_t province) {
	const int level = province < catalog.province_profiles.size() ? int(std::lround(catalog.province_profiles[province].fort_level)) : 0;
	if(level < 1) return 1;
	const long long men = (long long)std::floor(preview_full_garrison(catalog, rules, province));
	const long long force = (long long)std::floor(double(men) * rules.siege_force_needed);
	return int((long long)std::floor(double(force) * rules.garrison_size) / 1000 / 1000);
}
// Detach for siege (the army panel's detach_siege button; check FUN_140345c60, command FUN_141482d10 -> vtable
// 0x141d1cc18, execute 0x140d64f40, selection FUN_140d65570). Allowed for an army that is not in combat
// (EStopMissionReason_InCombat), stands where a siege is under way (DETSIEG_NOSIEGE), is not retreating
// (EStopMissionReason_Retreating), and has a regiment it could give up while keeping the siege force
// (preview_siege_force_thousands x 1,000 men; DETSIEG_NOTENOUGH). Regiment men are whole men as the exe keeps them.
// Not ported: condottieri, mercenary companies and the province flags at +0x468 / +0x3f8.
inline int preview_regiment_men(preview_regiment const& r) { return int(std::lround(r.strength * 1000.0)); }
// Scorched earth (the unit panel's scorch button; SCORCH_EARTH_TITLE, UNIT_SCORCH_PROVINCE_IRO).
//  - Allowed (FUN_140344a40), every failing condition listed: not a colony still growing (province +0x3f8 > 0,
//    NO_SCORCH_COLONY); devastation below 90 (the exe's literal 89999 thousandths, NO_SCORCH_HI_DEVASTATION); not
//    already scorched (NO_SCORCH_ALREADY); the army's owner controls or owns the province, or is at war with its owner
//    (NO_SCORCH_OTHER); the owner is at war (country +0x289b, NO_SCORCH_AT_WAR); the army is not retreating (+0x203,
//    NO_SCORCH_RETREATING); and military power covers the cost (FUN_140951980 action 0xd: NCountry.PS_SCORCH_EARTH,
//    scaled by all_power_cost as forced march; NOSE_NO_POINTS).
//  - The effect (spend-power dispatcher FUN_14094fcb0 case 0xd -> FUN_140d58840 "ScorchEarth"): devastation +
//    NMilitary.SCORCHED_DEVASTATION_IMPACT within 0..100, and the static modifier scorched_earth for
//    SCORCHED_DURATION x 30 days (FUN_1409f9de0), whose local_monthly_devastation and local_hostile_movement_speed
//    then apply.
// Not ported: NO_SCORCH_EXILED (no exiled armies) and a last check through FUN_140acccf0 (unidentified).
inline double preview_scorch_cost(preview_catalog const& catalog, preview_country const& c) {
	return std::floor(catalog.defines.get("NCountry.PS_SCORCH_EARTH", 5.0) * std::max(0.1, 1.0 + preview_force_march_modifier(c, "all_power_cost")));
}
inline std::vector<std::string_view> preview_scorch_refusals(preview_catalog const& catalog, size_t index) {
	std::vector<std::string_view> out;
	if(index >= catalog.armies.size() || catalog.armies[index].navy) { out.push_back("NO_UNIT"); return out; }
	auto const& army = catalog.armies[index];
	const uint16_t p = army.location;
	const unsigned country = army.owner;
	if(std::ranges::any_of(catalog.colonies, [&](auto const& c) { return c.province == p && c.settlers > 0; })) out.push_back("NO_SCORCH_COLONY");
	if(p < catalog.province_devastation.size() && catalog.province_devastation[p] * 1000.0 > 89999.0) out.push_back("NO_SCORCH_HI_DEVASTATION");
	if(p < catalog.province_profiles.size() && std::ranges::find(catalog.province_profiles[p].event_modifiers, std::string("scorched_earth"), &preview_province_profile::timed_modifier::name) != catalog.province_profiles[p].event_modifiers.end())
		out.push_back("NO_SCORCH_ALREADY");
	const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	const unsigned controller = p < catalog.controllers.size() && catalog.controllers[p] ? catalog.controllers[p] : owner;
	if(controller != country && owner != country && !preview_at_war(catalog, country, owner)) out.push_back("NO_SCORCH_OTHER");
	if(!std::ranges::any_of(catalog.wars, [&](auto const& w) { return std::ranges::find(w.attackers, country) != w.attackers.end() || std::ranges::find(w.defenders, country) != w.defenders.end(); }))
		out.push_back("NO_SCORCH_AT_WAR");
	if(army.state == preview_army::activity::retreating) out.push_back("NO_SCORCH_RETREATING");
	if(country < catalog.countries.size() && catalog.countries[country].military.power[2] < preview_scorch_cost(catalog, catalog.countries[country])) out.push_back("NOSE_NO_POINTS");
	// can_scorch_earth (common/scripted_functions; FUN_140344a40 passes ROOT = the country, FROM = the army's province,
	// which is left empty here as for force march).
	if(std::string const* failed = nullptr; !preview_scripted_function_country(catalog, "can_scorch_earth", country, &failed))
		out.push_back(failed && !failed->empty() ? std::string_view(*failed) : "[can_scorch_earth]"sv);
	return out;
}
// Ordering an assault (eu4.exe's check FUN_140381070; a power-spending action, type 9, whose effect FUN_14023c960 starts
// the assault). Refusals in eu4.exe's order: the province has no fort (NOAS_NO_FORT); the country controls it
// (NOAS_YOU_ARE_DEFENDING); the siege is already assaulting (NOAS_ALREADY_ASSAULTING); no breach (NOAS_NO_BREACH); the
// army's infantry below 10 thousandths (NOAS_NO_INFANTRY; the unit of FUN_140d72920's figure is inferred); the country
// does not lead the siege (NOAS_NOT_LEADING; eu4.exe also lets an overlord with troops there lead, not modelled); the
// army's morale below 0.5 (NOAS_LOW_MORALE); military power below the cost (NOAS_NO_POINTS); can_order_assault
// (ROOT = the country, FROM = the province, left empty). Cost (FUN_140951980 type 9): PS_ASSAULT x (1 +
// assault_fort_cost_modifier + local_assault_fort_cost_modifier), whole points. The local term is read from the
// province's event modifiers (vanilla sets it only there; a mod's building carrying it is not counted). The define's
// slot (DAT_14233f660) is taken to be PS_ASSAULT by its name; the slot is not traced.
inline double preview_assault_cost(preview_catalog const& catalog, preview_country const& c, uint16_t province = 0) {
	const int64_t factor = 1000 + std::llround(preview_force_march_modifier(c, "assault_fort_cost_modifier") * 1000.0) +
		std::llround(preview_province_timed_modifier(catalog, province, "local_assault_fort_cost_modifier") * 1000.0);
	return double(std::llround(catalog.defines.get("NCountry.PS_ASSAULT", 5.0) * 1000.0) * factor / 1000 / 1000);
}
inline std::string preview_assault_refusal(preview_catalog const& catalog, size_t index) {
	if(index >= catalog.armies.size() || catalog.armies[index].navy) return "NOAS_NO_FORT";
	auto const& army = catalog.armies[index];
	const uint16_t p = army.location;
	const unsigned country = army.owner;
	if(p >= catalog.province_profiles.size() || country >= catalog.countries.size() || catalog.province_profiles[p].fort_level < 1.0) return "NOAS_NO_FORT";
	const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	const unsigned controller = p < catalog.controllers.size() && catalog.controllers[p] ? catalog.controllers[p] : owner;
	if(controller == country) return "NOAS_YOU_ARE_DEFENDING";
	const auto siege = std::ranges::find(catalog.sieges, p, &preview_catalog::siege::province);
	if(siege != catalog.sieges.end() && siege->assaulting) return "NOAS_ALREADY_ASSAULTING";
	if(siege == catalog.sieges.end() || siege->breaches < 1) return "NOAS_NO_BREACH";
	double infantry = 0, morale = 0;
	for(auto const& unit : army.units) {
		if(unit.type < catalog.unit_types.size() && catalog.unit_types[unit.type].kind == "infantry") infantry += unit.strength;
		morale += unit.morale;
	}
	if(std::llround(infantry * 1000.0) < 10) return "NOAS_NO_INFANTRY";
	if(siege->besieger != country) return "NOAS_NOT_LEADING";
	if(army.units.empty() || std::llround(morale / double(army.units.size()) * 1000.0) < 500) return "NOAS_LOW_MORALE";
	auto const& c = catalog.countries[country];
	if(c.military.power[2] < preview_assault_cost(catalog, c, p)) return "NOAS_NO_POINTS";
	if(std::string const* failed = nullptr; !preview_scripted_function_country(catalog, "can_order_assault", country, &failed))
		return failed && !failed->empty() ? *failed : "[can_order_assault]";
	return {};
}
inline bool preview_order_assault(preview_catalog& catalog, size_t index) {
	if(!preview_assault_refusal(catalog, index).empty()) return false;
	auto const& army = catalog.armies[index];
	auto& c = catalog.countries[army.owner];
	c.military.power[2] -= preview_assault_cost(catalog, c, army.location);
	std::ranges::find(catalog.sieges, army.location, &preview_catalog::siege::province)->assaulting = true;
	return true;
}
// The AI's assaults (eu4.exe FUN_140156a10), for one country, values in thousandths. For each siege it leads that is
// not assaulting, in order:
//  - the enemies' men (thousands, whole regiments' men / 1000) in adjacent provinces (FUN_140150500) must not exceed the
//    men in all the country's armies / 4000; enemies are those at war with it and the rebel, pirate and native tags;
//  - the assault check (preview_assault_refusal) passes;
//  - the assault score (FUN_14023cab0) is above 1499: (infantry men x ASSAULT_DEFENDER_LOSS x discipline x (1000 +
//    tactics term), x the besiegers' strength-weighted morale (FUN_140d736b0; 0 below 200)) x 1000 / (garrison morale
//    x max(500, 1000 + defensiveness + local_defensiveness - siege_ability) x ASSAULT_ATTACKER_LOSS x the holder's
//    discipline x (garrison + 1000) x garrison / 1000), plus 100 when the garrison is under 250 men and under a fifth of
//    the infantry, and 200 when under a twentieth of it (else 100 when under a tenth);
//  - the besiegers' morale + 10, x 1000 / (their country's max land morale + 10), is at least 750;
//  - no enemy army stands in the province;
//  - the cost fits the AI's short-term military pool (country +0x3d0 -> +0x44, ai_pool[2]), which pays it.
// Not modelled: the threat-map filter (DAT_14242ba00 / FUN_140198c70: risk over 2400 days below 0.3), and the
// artillery barrage eu4.exe's army routine FUN_1400eab50 tries first (FUN_1401563b0). Daily, as eu4.exe's army AI
// (FUN_1400ea250) runs every day while its country is at war. The besiegers' morale for the 750 test (a side virtual at +0x98) is taken as the same
// strength-weighted morale.
inline bool preview_ai_assaults(preview_catalog& catalog, unsigned country) {
	if(country >= catalog.countries.size() ||
		std::ranges::none_of(catalog.sieges, [&](auto const& s) { return s.besieger == country && !s.assaulting; })) return false;
	auto const& d = catalog.defines;
	const auto fp = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	const auto enemy_of = [&](unsigned owner) {
		if(owner == country || owner >= catalog.countries.size()) return false;
		const auto& tag = catalog.countries[owner].tag;
		return tag == "REB"sv || tag == "PIR"sv || tag == "NAT"sv || preview_at_war(catalog, country, owner);
	};
	int64_t own_men = 0;
	for(auto const& army : catalog.armies)
		if(army.owner == country && !army.navy) for(auto const& unit : army.units) own_men += preview_regiment_men(unit);
	const int64_t limit = own_men / 4000;
	bool ordered = false;
	for(auto& s : catalog.sieges) {
		if(s.besieger != country || s.assaulting) continue;
		const uint16_t p = s.province;
		int64_t enemies = 0;
		if(p < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[p])
				for(auto const& army : catalog.armies) {
					if(army.location != q || army.navy || !enemy_of(army.owner)) continue;
					int64_t men = 0;
					for(auto const& unit : army.units) men += preview_regiment_men(unit);
					enemies += men / 1000;
				}
		if(enemies > limit) continue;
		size_t index = catalog.armies.size();
		for(size_t i = 0; i < catalog.armies.size(); ++i)
			if(catalog.armies[i].location == p && catalog.armies[i].owner == country && !catalog.armies[i].navy && !catalog.armies[i].units.empty()) { index = i; break; }
		if(index == catalog.armies.size() || !preview_assault_refusal(catalog, index).empty()) continue;
		const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
		const unsigned holder = p < catalog.controllers.size() && catalog.controllers[p] ? catalog.controllers[p] : owner;
		if(holder >= catalog.countries.size()) continue;
		auto const& bc = catalog.countries[country];
		auto const& hc = catalog.countries[holder];
		int64_t infantry = 0, men = 0, morale_men = 0;
		bool enemy_here = false;
		for(auto const& army : catalog.armies) {
			if(army.location != p || army.navy) continue;
			if(army.owner != country) { enemy_here |= enemy_of(army.owner) && !army.units.empty(); continue; }
			for(auto const& unit : army.units) {
				const int64_t m = preview_regiment_men(unit);
				men += m;
				morale_men += fp(unit.morale) * m / 1000;
				if(unit.type < catalog.unit_types.size() && catalog.unit_types[unit.type].kind == "infantry") infantry += m;
			}
		}
		int64_t morale = men > 0 ? morale_men * 1000 / men : 0;
		const bool rebels = bc.tag == "REB"sv || hc.tag == "REB"sv;
		const int64_t tactics = rebels ? 0 : (fp(preview_siege_modifier(bc, "military_tactics")) - fp(preview_siege_modifier(hc, "military_tactics"))) * 250 / 1000;
		int64_t attack = std::max<int64_t>(0, (infantry * fp(d.get("NMilitary.ASSAULT_DEFENDER_LOSS", .05)) / 1000) * (1000 + fp(preview_siege_modifier(bc, "discipline"))) / 1000 * (tactics + 1000) / 1000);
		attack = attack * (morale < 200 ? 0 : morale) / 1000;
		const int64_t garrison = int64_t(s.garrison);
		const int64_t defence = std::max<int64_t>(500, 1000 + fp(preview_siege_modifier(hc, "defensiveness")) + fp(preview_siege_local(catalog, p, "local_defensiveness")) - fp(preview_siege_modifier(bc, "siege_ability")));
		const int64_t hold = int64_t(s.garrison_morale) * (defence * (fp(d.get("NMilitary.ASSAULT_ATTACKER_LOSS", 1.0)) * ((1000 + fp(preview_siege_modifier(hc, "discipline"))) * ((garrison + 1000) * garrison / 1000) / 1000) / 1000) / 1000) / 1000;
		int64_t score = hold == 0 ? -1 : attack * 1000 / hold;
		if(garrison < 250 && garrison * 5 < infantry) score += 100;
		if(garrison * 20 < infantry) score += 200;
		else if(garrison * 10 < infantry) score += 100;
		if(score <= 1499) continue;
		const int64_t max_morale = fp(bc.military.land_morale);
		if(max_morale + 10 == 0 || (morale + 10) * 1000 / (max_morale + 10) < 750) continue;
		if(enemy_here) continue;
		auto& c = catalog.countries[country];
		const double cost = preview_assault_cost(catalog, c, p);
		if(cost > c.ai_pool[2]) continue;
		if(preview_order_assault(catalog, index)) {
			preview_ai_pool_add(catalog.defines, c, 2, -int(cost));
			ordered = true;
		}
	}
	return ordered;
}
inline bool preview_scorch_earth(preview_catalog& catalog, size_t index, preview_day today) {
	if(!preview_scorch_refusals(catalog, index).empty()) return false;
	auto const& army = catalog.armies[index];
	const uint16_t p = army.location;
	auto& c = catalog.countries[army.owner];
	c.military.power[2] -= preview_scorch_cost(catalog, c);
	if(p < catalog.province_devastation.size())
		catalog.province_devastation[p] = std::clamp(catalog.province_devastation[p] + catalog.defines.get("NMilitary.SCORCHED_DEVASTATION_IMPACT", 10.0), 0.0, 100.0);
	if(catalog.named_modifiers.contains("scorched_earth")) {
		const int days = int(catalog.defines.get("NMilitary.SCORCHED_DURATION", 60.0)) * 30;
		catalog.province_profiles[p].event_modifiers.push_back({"scorched_earth", preview_day(int(today) + days)});
	}
	return true;
}
// Consolidate regiments (the unit panel's consolidate_button; CONSOLIDATE_BUTTON / CONSOLIDATE_BUTTON2).
//  - Allowed (FUN_1401a5610, unit vfunc +0x148) unless the unit is in combat (EStopMissionReason_InCombat), when a
//    regiment has no men, or two regiments below full strength share a kind (unit type +0x10) and key (+0x64);
//    otherwise CANNOT_CONSOLIDATE_FULL_STRENGTH.
//  - The merge (command vtable 0x141d1d350, execute FUN_140d691f0): each regiment below full strength, in the army's
//    order, takes men from the later regiments of the same unit type and key that are below full, until full. Moving
//    men (FUN_140adde10) averages morale by men: (old men x old morale + added x donor morale) / new men. A donor left
//    with no men is removed.
// Not ported: the +0x64 key (unidentified; all Mercator regiments share it), and Shift-click, which keeps
// 0-strength regiments for later reinforcement.
inline std::string_view preview_consolidate_refusal(preview_catalog const& catalog, size_t index) {
	if(index >= catalog.armies.size() || catalog.armies[index].units.empty()) return "NO_UNIT";
	auto const& army = catalog.armies[index];
	if(army.battle != UINT_MAX || army.state == preview_army::activity::fighting) return "EStopMissionReason_InCombat";
	std::vector<std::string_view> seen;
	for(auto const& r : army.units) {
		const int men = int(std::lround(r.strength * 1000.0));
		if(men == 0) return {};
		if(men >= 1000) continue;
		const std::string_view kind = r.type < catalog.unit_types.size() ? std::string_view(catalog.unit_types[r.type].kind) : std::string_view{};
		if(std::ranges::find(seen, kind) != seen.end()) return {};
		seen.push_back(kind);
	}
	return "CANNOT_CONSOLIDATE_FULL_STRENGTH";
}
inline bool preview_consolidate(preview_catalog& catalog, size_t index) {
	if(!preview_consolidate_refusal(catalog, index).empty()) return false;
	auto& units = catalog.armies[index].units;
	const auto men = [](preview_regiment const& r) { return int(std::lround(r.strength * 1000.0)); };
	for(size_t i = 0; i < units.size(); ++i) {
		if(men(units[i]) >= 1000) continue;
		for(size_t j = i + 1; j < units.size() && men(units[i]) < 1000;) {
			if(units[j].type != units[i].type || men(units[j]) >= 1000) { ++j; continue; }
			const int old = men(units[i]), moved = std::min(1000 - old, men(units[j]));
			const int now = old + moved;
			units[i].morale = now > 0 ? float((double(old) * units[i].morale + double(moved) * units[j].morale) / now) : 0.f;
			units[i].strength = float(now / 1000.0);
			units[j].strength = float((men(units[j]) - moved) / 1000.0);
			if(men(units[j]) < 1) units.erase(units.begin() + std::ptrdiff_t(j));
			else ++j;
		}
	}
	return true;
}
inline std::string_view preview_detach_siege_refusal(preview_catalog const& catalog, size_t index) {
	if(index >= catalog.armies.size()) return "NO_UNIT";
	auto const& army = catalog.armies[index];
	if(army.navy || army.units.empty()) return "NO_UNIT";
	if(army.battle != UINT_MAX || army.state == preview_army::activity::fighting) return "EStopMissionReason_InCombat";
	if(std::ranges::find(catalog.sieges, army.location, &preview_catalog::siege::province) == catalog.sieges.end()) return "DETSIEG_NOSIEGE";
	if(army.state == preview_army::activity::retreating) return "EStopMissionReason_Retreating";
	int total = 0;
	for(auto const& r : army.units) total += preview_regiment_men(r);
	const int need = preview_siege_force_thousands(catalog, catalog.sim_rules, army.location) * 1000;
	for(auto const& r : army.units) if(total - preview_regiment_men(r) >= need) return {};
	return "DETSIEG_NOTENOUGH";
}
// The detachment (FUN_140d65570): infantry in the army's order while the picked men are short of the siege force, then
// cavalry; for a fortified province artillery too, and when under 1,000 artillery men were picked, the next artillery
// regiment. The picked regiments form a new army in the province (in the picked order); the general stays.
inline size_t preview_detach_siege(preview_catalog& catalog, size_t index) {
	if(!preview_detach_siege_refusal(catalog, index).empty()) return SIZE_MAX;
	auto& army = catalog.armies[index];
	const int need = preview_siege_force_thousands(catalog, catalog.sim_rules, army.location) * 1000;
	const auto kind_is = [&](preview_regiment const& r, std::string_view k) { return r.type < catalog.unit_types.size() && catalog.unit_types[r.type].kind == k; };
	std::vector<size_t> picked;
	int men = 0, artillery = 0;
	const auto pick = [&](size_t i) { picked.push_back(i); men += preview_regiment_men(army.units[i]); };
	for(const auto kind : {"infantry"sv, "cavalry"sv})
		for(size_t i = 0; i < army.units.size() && men < need; ++i) if(kind_is(army.units[i], kind)) pick(i);
	const bool fort = army.location < catalog.province_profiles.size() && std::lround(catalog.province_profiles[army.location].fort_level) >= 1;
	if(fort) {
		size_t i = 0;
		for(; i < army.units.size() && men < need; ++i)
			if(kind_is(army.units[i], "artillery"sv)) { artillery += preview_regiment_men(army.units[i]); pick(i); }
		if(artillery <= 999)
			for(; i < army.units.size(); ++i)
				if(kind_is(army.units[i], "artillery"sv)) { pick(i); break; }
	}
	if(picked.empty()) return SIZE_MAX;
	preview_army detachment;
	detachment.owner = army.owner;
	detachment.location = army.location;
	for(const auto i : picked) detachment.units.push_back(army.units[i]);
	std::vector<preview_regiment> keep;
	for(size_t i = 0; i < army.units.size(); ++i) if(std::ranges::find(picked, i) == picked.end()) keep.push_back(army.units[i]);
	army.units = std::move(keep);
	if(detachment.owner < catalog.countries.size()) {
		auto const& names = catalog.countries[detachment.owner].army_names;
		const auto existing = size_t(std::ranges::count_if(catalog.armies, [&](auto const& a) { return a.owner == detachment.owner && !a.navy; }));
		detachment.name = existing < names.size() ? names[existing] : L"Army " + std::to_wstring(existing + 1);
	}
	catalog.armies.push_back(std::move(detachment));
	return catalog.armies.size() - 1;
}
inline std::vector<std::pair<uint16_t, unsigned>> preview_advance_sieges(preview_catalog& catalog, std::mt19937& dice,
		preview_military_sim_rules const* rules_override = nullptr) {
	auto const& rules = rules_override ? *rules_override : catalog.sim_rules;
	std::vector<std::pair<uint16_t, unsigned>> changed;
	// Besiegers per province.
	std::unordered_map<uint16_t, std::pair<unsigned, double>> besiegers; // province -> (owner, men)
	for(auto const& army : catalog.armies) {
		if(army.navy || army.units.empty() || army.state != preview_army::activity::idle) continue;
		const auto p = army.location;
		if(p >= catalog.controllers.size() || !catalog.controllers[p] || !preview_armies_hostile(catalog, army.owner, catalog.controllers[p])) continue;
		double men = 0;
		for(auto const& unit : army.units) men += unit.strength * 1000.0;
		auto& entry = besiegers[p];
		if(!entry.first) entry.first = army.owner;
		if(entry.first == army.owner || !preview_armies_hostile(catalog, entry.first, army.owner)) entry.second += men;
	}
	// Lift sieges nobody holds any more.
	std::erase_if(catalog.sieges, [&](auto const& s) { return !besiegers.contains(s.province); });
	for(auto const& [province, force] : besiegers) {
		const int level = province < catalog.province_profiles.size() ? int(std::lround(catalog.province_profiles[province].fort_level)) : 0;
		const unsigned holder = province < catalog.controllers.size() ? catalog.controllers[province] : 0u;
		const double garrison_full = preview_full_garrison(catalog, rules, province);
		if(force.second < rules.siege_force_needed * garrison_full) continue;
		auto found = std::ranges::find(catalog.sieges, province, &preview_catalog::siege::province);
		if(found == catalog.sieges.end()) {
			catalog.sieges.push_back({province, force.first, 0, 0, 0, 0, garrison_full});
			found = catalog.sieges.end() - 1;
			found->started = int(catalog.today);
			// SIEGEUS to the province's controller, SIEGETHEM to the besieger (the humans among them).
			preview_log_province(catalog, "SIEGEUS", holder, province);
			preview_log_province(catalog, "SIEGETHEM", force.first, province);
		}
		auto& s = *found;
		// The assault (eu4.exe combat.cpp FUN_14023ce40), each day while ordered, in thousandths as the exe has them:
		//  - every DAYS_PER_PHASE days both sides roll rand % COMBAT_DICE_SIDE;
		//  - width W (men) = min(the besieger's infantry men here, the full garrison x ASSAULT_WIDTH_LIMIT);
		//  - attacker value a = 25 + 25 x clamp(die + 2, 0, 21); defender value d likewise, its die + ASSAULT_DICE_MODIFIER
		//    while there is no breach;
		//  - with fewer garrison men than W, the garrison's morale (siege +0x50) falls by a;
		//  - garrison loss = W x (1 + tactics term (FUN_1402416f0)) x discipline x a x ASSAULT_DEFENDER_LOSS x
		//    max(0.1, 1 + assault_fort_ability + local_assault_fort_ability);
		//  - attacker loss = garrison x the holder's discipline x d x ASSAULT_ATTACKER_LOSS / that max(0.1, ...) x
		//    max(0.5, 1 + defensiveness + local_defensiveness - siege_ability) x (1 + garrison_damage +
		//    local_garrison_damage); each infantry regiment in the army's order, until their men reach W, loses
		//    loss x 1000 / W / 1000 men and d of morale (FUN_140addd70 / FUN_140ade280; a full regiment is 1,000,000);
		//  - the assault stops (FUN_14023c960) when the garrison's morale or its men run out, or no infantry is left.
		// Not modelled: assault_fort_ability on the regiments themselves (FUN_140d72b00 averages each regiment's own
		// modifier set; Mercator's regiments have none), the leader's siege_ability, the fort term FUN_140a686b0 (behind a
		// session flag), the base military tactics (only the modifiers, as preview_siege_phase_days).
		if(s.assaulting && level > 0) {
			auto const& d = catalog.defines;
			const auto define = [&](char const* key, double fallback) { return int64_t(std::llround(d.get(key, fallback) * 1000.0)); };
			auto const& bc = catalog.countries[s.besieger];
			auto const& hc = catalog.countries[holder];
			const auto fp = [](double v) { return int64_t(std::llround(v * 1000.0)); };
			const int64_t phase_days = std::max<int64_t>(1, std::llround(d.get("NMilitary.DAYS_PER_PHASE", 3.0)));
			const int sides = std::max(1, int(std::lround(d.get("NMilitary.COMBAT_DICE_SIDE", 10.0))));
			if(s.assault_day < 0 || s.assault_day >= phase_days) {
				s.attacker_die = int(dice() % unsigned(sides));
				s.defender_die = int(dice() % unsigned(sides));
				s.assault_day = 0;
			}
			++s.assault_day;
			int64_t infantry = 0;
			std::vector<preview_regiment*> foot;
			for(auto& army : catalog.armies) {
				if(army.location != province || army.owner != s.besieger || army.navy) continue;
				for(auto& unit : army.units)
					if(unit.type < catalog.unit_types.size() && catalog.unit_types[unit.type].kind == "infantry") { infantry += preview_regiment_men(unit); foot.push_back(&unit); }
			}
			const int64_t width = std::min<int64_t>(infantry, int64_t(garrison_full) * define("NMilitary.ASSAULT_WIDTH_LIMIT", 5.0) / 1000);
			const int64_t a = 25 + 25 * std::clamp<int64_t>(s.attacker_die + 2, 0, 21);
			const int64_t no_breach = s.breaches < 1 ? std::llround(d.get("NMilitary.ASSAULT_DICE_MODIFIER", 5.0)) : 0;
			const int64_t dv = 25 + 25 * std::clamp<int64_t>(s.defender_die + 2 + no_breach, 0, 21);
			const int64_t garrison_men = int64_t(s.garrison);
			if(garrison_men < width) s.garrison_morale -= int(a);
			const bool rebels = bc.tag == "REB"sv || hc.tag == "REB"sv;
			const int64_t tactics = rebels ? 0 : (fp(preview_siege_modifier(bc, "military_tactics")) - fp(preview_siege_modifier(hc, "military_tactics"))) * 250 / 1000;
			const int64_t b_discipline = 1000 + fp(preview_siege_modifier(bc, "discipline"));
			const int64_t h_discipline = 1000 + fp(preview_siege_modifier(hc, "discipline"));
			const int64_t ability = std::max<int64_t>(100, 1000 + fp(preview_siege_modifier(bc, "assault_fort_ability")) +
				fp(preview_province_timed_modifier(catalog, province, "local_assault_fort_ability")));
			const int64_t per_man = (1000 + tactics) * (b_discipline * (a * define("NMilitary.ASSAULT_DEFENDER_LOSS", .05) / 1000) / 1000) / 1000;
			const int64_t garrison_loss = width * 1000 * per_man / 1000 * ability / 1000; // men x 1000
			int64_t defence = 1000 + fp(preview_siege_modifier(hc, "defensiveness")) + fp(preview_siege_local(catalog, province, "local_defensiveness")) -
				fp(preview_siege_modifier(bc, "siege_ability"));
			defence = std::max<int64_t>(500, defence);
			const int64_t ratio = defence * ((h_discipline * dv / 1000 * define("NMilitary.ASSAULT_ATTACKER_LOSS", 1.0) / 1000) * 1000 / ability) / 1000;
			const int64_t damage = 1000 + fp(preview_siege_modifier(hc, "garrison_damage")) + fp(preview_province_timed_modifier(catalog, province, "local_garrison_damage"));
			const int64_t attacker_loss = garrison_men * 1000 * ratio / 1000 * damage / 1000; // men x 1000
			if(width > 0) {
				const int64_t per_regiment = attacker_loss * 1000 / width; // loss per 1,000 men of width, men x 1000
				int64_t counted = 0;
				const unsigned enemy = holder;
				for(auto* unit : foot) {
					if(counted >= width) break;
					counted += preview_regiment_men(*unit);
					const double take = std::min<double>(double(per_regiment) / 1000.0, unit->strength * 1000.0);
					unit->strength -= float(take / 1000.0);
					unit->morale = std::max(0.f, unit->morale - float(dv) / 1000.f);
					preview_war_record_loss(catalog, s.besieger, enemy, preview_loss_slot(catalog, unit->type), take);
				}
			}
			for(auto& army : catalog.armies)
				if(army.location == province && army.owner == s.besieger && !army.navy) std::erase_if(army.units, [](auto const& u) { return u.strength <= .001f; });
			s.garrison = std::max(0.0, s.garrison - double(garrison_loss) / 1000.0);
			if(s.garrison < rules.garrison_surrender) { s.stormed = true; changed.emplace_back(province, s.besieger); continue; }
			bool any_infantry = false;
			for(auto const& army : catalog.armies)
				if(army.location == province && army.owner == s.besieger && !army.navy)
					for(auto const& unit : army.units) any_infantry |= unit.type < catalog.unit_types.size() && catalog.unit_types[unit.type].kind == "infantry";
			// Stopped with morale left (no infantry: "AssaultStopped3") the garrison also regains max morale / 3; run out of
			// morale ("AssaultStopped1") it does not.
			if(s.garrison_morale <= 0 || !any_infantry) {
				if(s.garrison_morale > 0) {
					const int max_morale = int(std::llround(hc.military.land_morale * 1000.0));
					s.garrison_morale = std::min(max_morale, s.garrison_morale + max_morale / 3);
				}
				s.assaulting = false;
				s.assault_day = -1;
			}
		}
		if(++s.days < preview_siege_phase_days(catalog, rules, province, s.besieger, holder)) continue;
		s.days = 0;
		++s.phases;
		// Each phase the garrison's morale regains the holder's max land morale / 3, capped at it (FUN_14023fce0). A new
		// siege's morale is 0 (the constructor FUN_14023bf50 zeroes siege +0x50).
		if(holder < catalog.countries.size()) {
			const int max_morale = int(std::llround(catalog.countries[holder].military.land_morale * 1000.0));
			s.garrison_morale = std::min(max_morale, s.garrison_morale + max_morale / 3);
		}
		bool taken = level <= 0;
		if(level > 0) {
			auto const& d = catalog.defines;
			auto const& besieger = catalog.countries[s.besieger];
			// The besieger's best fort level.
			int best_fort = 0;
			for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
				if(catalog.owners[q] == s.besieger) best_fort = std::max(best_fort, int(std::lround(catalog.province_profiles[q].fort_level)));
			// Artillery and the general's siege pips.
			double artillery = 0;
			int leader = 0;
			for(auto const& a : catalog.armies) {
				if(a.location != province || a.navy || (a.owner != s.besieger && !(std::ranges::find(besieger.allies, a.owner) != besieger.allies.end() && preview_at_war(catalog, a.owner, holder)))) continue;
				if(a.owner == s.besieger) leader = std::max(leader, a.general_pips[3]);
				for(auto const& unit : a.units)
					if(unit.type < catalog.unit_types.size() && catalog.unit_types[unit.type].kind == "artillery"sv) artillery += unit.strength;
			}
			const int64_t art_fp = int64_t(std::llround(artillery * 1000.0)) * (1000 + int64_t(std::llround(preview_siege_modifier(besieger, "artillery_level_modifier") * 1000.0))) / 1000;
			const int64_t art_scaled = art_fp * 1000 / (int64_t(level / 2 + 1) * 1000);
			int art_bonus = int(std::min<int64_t>(art_scaled / 1000, int64_t(preview_siege_modifier(besieger, "artillery_levels_available_vs_fort"))));
			if(art_scaled > 0 && art_bonus == 0) art_bonus = 1;
			// The coastal term.
			// The coastal term applies when the controller is the rebels or can have ships (FUN_14036d0b0, eu4.exe's
			// NOCOLONISE_NO_SHIPS test), taken as owning a coastal province.
			bool shipping = holder < catalog.countries.size() && catalog.countries[holder].tag == "REB"sv;
			for(size_t q = 1; !shipping && q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
				shipping = catalog.owners[q] == holder && catalog.province_profiles[q].coastal;
			int coastal = 0;
			if(shipping && province < catalog.province_profiles.size() && catalog.province_profiles[province].coastal) {
				if(preview_blockade(catalog, province) >= 1.0) {
					coastal = int(preview_siege_modifier(besieger, "siege_blockade_progress"));
					for(auto const& fleet : catalog.armies)
						if(fleet.navy && fleet.owner == s.besieger && std::ranges::find(catalog.neighbors[province], fleet.location) != catalog.neighbors[province].end())
							coastal += std::max(0, fleet.general_pips[3]);
				} else coastal = besieger.tag == "REB"sv ? -1 : -2;
			}
			const int obsolete = std::max(0, (best_fort - std::max(2, level)) / 2);
			const int bonus = s.bonus + leader + s.breaches + art_bonus + coastal - level + obsolete + (s.garrison < garrison_full / 2.0 ? 1 : 0);
			int roll = std::uniform_int_distribution<int>(1, 14)(dice);
			int total = roll + bonus;
			if(s.garrison < rules.garrison_surrender) total = 99;
			if(roll == 1 && total >= rules.siege_win) roll = 2;
			s.last_roll = roll;
			const int cap = d.get_int("NMilitary.SIEGE_MEMORY", 11) + int(best_fort * d.get("NMilitary.SIEGE_MEMORY_SCALED", 0.5));
			double loss = 0;
			if(roll == 1) {
				for(auto& army : catalog.armies)
					if(army.location == province && army.owner == s.besieger && !army.navy)
						for(auto& unit : army.units) unit.strength = float(unit.strength * (1.0 - rules.siege_disease));
			} else if(art_bonus / 2 + roll + obsolete / 2 < 14 || s.breaches >= rules.max_breach || total >= rules.siege_win) {
				if(total > 4) {
					const int win = rules.siege_win;
					if(total < win - 8) { s.bonus += d.get_int("NMilitary.SIEGE_BONUS_SUPPLIES_SHORTAGE", 1); loss = .01; }
					else if(total < win - 6) { s.bonus += d.get_int("NMilitary.SIEGE_BONUS_FOOD_SHORTAGE", 2); loss = .03; }
					else if(total < win - 4) { s.bonus += d.get_int("NMilitary.SIEGE_BONUS_WATER_SHORTAGE", 3); loss = .05; }
					else if(total < win) { s.bonus += d.get_int("NMilitary.SIEGE_BONUS_DEFENDERS_DESERT", 2); loss = .1; }
					else taken = true;
				}
			} else {
				++s.breaches;
				s.bonus += 2;
				loss = .05;
			}
			s.bonus = std::clamp(s.bonus, 0, std::max(0, cap));
			s.garrison = std::min(garrison_full, std::max(0.0, s.garrison - std::floor(s.garrison) * loss));
		}
		if(taken) changed.emplace_back(province, s.besieger);
	}
	// SIEGEOVER for the humans: won by the new controller, lost by the owner when it is not the new controller.
	// SIEGEOVER_4 .. _6: the days since the siege began; the reason SIEGE_ASSAULT for a garrison stormed, SIEGE_DEFEAT
	// ("hunger and disease.") otherwise; the garrison put to the sword after an assault (SIEGE_REASON_DESC_KILL), let out
	// otherwise (_LIVE) -- which reason and fate EU4 picks is not traced; this pairing is Mercator's.
	for(const auto [province, controller] : changed) {
		const auto s = std::ranges::find(catalog.sieges, province, &preview_catalog::siege::province);
		if(s == catalog.sieges.end()) continue;
		const unsigned owner = province < catalog.owners.size() ? catalog.owners[province] : 0u;
		const auto country_name = [&](unsigned id) { return id && id < catalog.countries.size() ? catalog.countries[id].name : std::wstring{}; };
		const std::vector<std::pair<std::wstring, std::wstring>> extra{
			{L"$TIME$", std::to_wstring(std::max(0, int(catalog.today) - s->started))},
			{L"$REASON$", preview_localised(catalog, s->stormed ? "SIEGE_ASSAULT" : "SIEGE_DEFEAT")},
			{L"$WINNER$", country_name(controller)},
			{L"$RESDESC$", preview_localised(catalog, s->stormed ? "SIEGE_REASON_DESC_KILL" : "SIEGE_REASON_DESC_LIVE")}};
		const std::wstring name = L"Siege of " + (province < catalog.names.size() ? catalog.names[province] : std::wstring{});
		preview_log_result(catalog, "SIEGEOVER", {controller}, true, name, province, extra, owner != controller ? owner : 0u);
		if(owner != controller) preview_log_result(catalog, "SIEGEOVER", {owner}, false, name, province, extra, controller);
	}
	std::erase_if(catalog.sieges, [&](auto const& s) {
		return std::ranges::find(changed, s.province, &std::pair<uint16_t, unsigned>::first) != changed.end();
	});
	return changed;
}

// Recruiting a regiment in an owned, controlled province: NMilitary.INF/CAV/ART_REGIMENT_MANPOWER_COST (1,000 men) from
// the pool and INFANTRY/CAVALRY/ARTILLERY_TIME days (60, 90, 120). The ducat cost (INFANTRY/CAVALRY/ARTILLERY_COST:
// 10, 25, 30 before modifiers) is shown but not charged: Mercator has no treasury yet. Returns why it was refused, or
// an empty string.
// Kinds 0-2 are infantry, cavalry and artillery; 3-6 heavy ships, light ships, galleys and transports (NMilitary
// HEAVY_SHIP/LIGHT_SHIP/GALLEY/TRANSPORT _COST and _TIME: 50, 20, 10, 12 ducats; 730, 365, 365, 365 days), built in a
// coastal province.
inline unsigned preview_recruit_days(preview_catalog const& catalog, size_t kind) {
	static constexpr std::array<char const*, 7> keys{"NMilitary.INFANTRY_TIME", "NMilitary.CAVALRY_TIME", "NMilitary.ARTILLERY_TIME",
		"NMilitary.HEAVY_SHIP_TIME", "NMilitary.LIGHT_SHIP_TIME", "NMilitary.GALLEY_TIME", "NMilitary.TRANSPORT_TIME"};
	static constexpr std::array<int, 7> vanilla{60, 90, 120, 730, 365, 365, 365};
	return kind < keys.size() ? unsigned(std::max(0, catalog.defines.get_int(keys[kind], vanilla[kind]))) : 0u;
}
// The manpower (NMilitary.INF/CAV/ART_REGIMENT_MANPOWER_COST, 1 = 1,000 men) or sailors (HEAVY_SHIP/LIGHT_SHIP/GALLEY_SHIP/
// TRANSPORT_SHIP_SAILORS_COST, in men) a unit of kind 0-6 takes.
inline double preview_recruit_men(preview_catalog const& catalog, size_t kind) {
	static constexpr std::array<char const*, 7> keys{"NMilitary.INF_REGIMENT_MANPOWER_COST", "NMilitary.CAV_REGIMENT_MANPOWER_COST",
		"NMilitary.ART_REGIMENT_MANPOWER_COST", "NMilitary.HEAVY_SHIP_SAILORS_COST", "NMilitary.LIGHT_SHIP_SAILORS_COST",
		"NMilitary.GALLEY_SHIP_SAILORS_COST", "NMilitary.TRANSPORT_SHIP_SAILORS_COST"};
	static constexpr std::array<double, 7> vanilla{1, 1, 1, 200, 50, 50, 50};
	if(kind >= keys.size()) return 0;
	const double v = std::max(0.0, catalog.defines.get(keys[kind], vanilla[kind]));
	return kind < 3 ? v * 1000.0 : v;
}
// NMilitary.LAND_MAINTENANCE_FACTOR (0.25) of each regiment's cost a year, +LAND_TECH_MAINTENANCE_IMPACT (2%) per military
// technology level. Matches the 1444 save's land maintenance: France 7.84 (save 7.817), England 8.28 (8.257), the
// Ottomans 9.05 (9.028).
// A country modifier at the start (base values, technology, reforms, traditions; preview_country::start_modifiers).
inline double preview_start_modifier(preview_country const& country, char const* key) {
	const auto found = country.start_modifiers.find(key);
	return found == country.start_modifiers.end() ? 0.0 : found->second;
}
// The unit cost the maintenance formulas start from (eu4.exe FUN_140348330): the base cost x (1 + the type's cost
// modifier + the global regiment or ship cost modifier), at least 20% of the base.
inline double preview_unit_cost(preview_country const& country, std::string const& kind) {
	double base = 10.0, modifier = 0.0;
	if(kind == "cavalry"sv) { base = 25.0; modifier = preview_start_modifier(country, "cavalry_cost"); }
	else if(kind == "artillery"sv) { base = 30.0; modifier = preview_start_modifier(country, "artillery_cost"); }
	else if(kind == "heavy_ship"sv) { base = 50.0; modifier = preview_start_modifier(country, "heavy_ship_cost"); }
	else if(kind == "light_ship"sv) { base = 20.0; modifier = preview_start_modifier(country, "light_ship_cost"); }
	else if(kind == "galley"sv) { base = 10.0; modifier = preview_start_modifier(country, "galley_cost"); }
	else if(kind == "transport"sv) { base = 12.0; modifier = preview_start_modifier(country, "transport_cost"); }
	else modifier = preview_start_modifier(country, "infantry_cost");
	const bool ship = kind == "heavy_ship"sv || kind == "light_ship"sv || kind == "galley"sv || kind == "transport"sv;
	modifier += preview_start_modifier(country, ship ? "global_ship_cost" : "global_regiment_cost");
	return base * std::max(.2, 1.0 + modifier);
}
// A regiment's monthly upkeep (eu4.exe FUN_1403c6970), in fixed-point thousandths with each step truncated:
//  - the unit cost (FUN_140348330) x LAND_MAINTENANCE_FACTOR (0.25), then / 12;
//  - x (1 + LAND_TECH_MAINTENANCE_IMPACT 0.02 per technology level) (FUN_1403c64e0);
//  - x (1 + land_maintenance_modifier), at least MIN_ARMY_MAINTENANCE (0.1) (FUN_1403c6650).
// An infantry regiment at technology 3 pays 0.220 (2.500 / 12 = 0.208, x 1.06), where floating point gave 0.2208: the
// 0.38% by which 242 countries' army upkeep ran over the 1445 save's.
inline int64_t preview_regiment_upkeep_fixed(preview_country const& country, std::string const& kind) {
	int64_t m = std::llround(preview_unit_cost(country, kind) * 1000.0) * 250 / 1000;
	m = m * 1000 / 12000;
	m = m * (1000 + 20 * int64_t(country.technology_level)) / 1000;
	m = m * std::max<int64_t>(100, 1000 + std::llround(preview_start_modifier(country, "land_maintenance_modifier") * 1000.0)) / 1000;
	return m;
}
// The regiments summed, x (0.5 + the land maintenance slider / 2) (FUN_14034a7f0, the slider at +0xe0c).
inline double preview_land_upkeep(preview_catalog const& catalog, unsigned owner) {
	auto const& country = catalog.countries[owner];
	int64_t total = 0;
	for(auto const& army : catalog.armies)
		if(army.owner == owner && !army.navy)
			for(auto const& unit : army.units) total += preview_regiment_upkeep_fixed(country, catalog.unit_types[unit.type].kind);
	total = total * (500 + std::llround(500.0 * country.land_maintenance)) / 1000;
	return double(total) / 1000.0;
}
// Fleet maintenance (eu4.exe FUN_1403c6010), in the game's fixed-point thousandths with each step truncated:
//  - the ship type's yearly *_MAINT_FACTOR (heavy 0.10, light 0.03, galley 0.04, transport 0.04) / 12, truncated: 8, 2,
//    3, 3 thousandths a month (so a light ship pays 0.002 of its cost, not 0.0025);
//  - x the unit cost (FUN_140348330: heavy 50, light 20, galley 10, transport 12, x the cost modifiers);
//  - x (1 + the technology's naval_maintenance, country +0x2440 +0x5c: diplomatic technology 3, the Early Carrack,
//    gives +0.1);
//  - x (1 + NAVAL_TECH_MAINTENANCE_IMPACT 0.02 per technology level);
//  - x (1 + naval_maintenance_modifier), at least MIN_NAVY_MAINTENANCE (0.1).
// The country's ships are summed, then x (0.5 + the naval maintenance slider / 2) (FUN_14034b180, the slider at
// +0xe10). Against the saves' last-month fleet ledger: 253 of 280 navies exact in the 1444 save (the float formula
// before: none; it ran 5-13% high). The technology level used is Mercator's military level; all start at the same.
inline int64_t preview_ship_upkeep_fixed(preview_country const& country, std::string const& kind) {
	const int64_t factor = kind == "heavy_ship"sv ? 100 * 1000 / 12000 : kind == "light_ship"sv ? 30 * 1000 / 12000 : 40 * 1000 / 12000;
	const int64_t cost = int64_t(std::llround(preview_unit_cost(country, kind) * 1000.0));
	int64_t m = cost * factor / 1000;
	m = m * (1000 + std::llround(preview_start_modifier(country, "naval_maintenance") * 1000.0)) / 1000;
	m = m * (1000 + 20 * int64_t(country.technology_level)) / 1000;
	m = m * std::max<int64_t>(100, 1000 + std::llround(preview_start_modifier(country, "naval_maintenance_modifier") * 1000.0)) / 1000;
	return m;
}
inline double preview_naval_upkeep(preview_catalog const& catalog, unsigned owner) {
	auto const& country = catalog.countries[owner];
	int64_t total = 0;
	for(auto const& army : catalog.armies)
		if(army.owner == owner && army.navy)
			for(auto const& unit : army.units) total += preview_ship_upkeep_fixed(country, catalog.unit_types[unit.type].kind);
	total = total * (500 + std::llround(500.0 * country.naval_maintenance)) / 1000;
	return double(total) / 1000.0;
}
// State maintenance (eu4.exe FUN_140a27d90), a month for each owned province: STATE_MAINTENANCE_DEV_FACTOR (0.007) x its
// development x (1 + its modifiers + STATE_MAINTENANCE_CONTINENT_FACTOR (0.25) off the capital's continent
// + STATE_MAINTENANCE_CULTURE_FACTOR (0.25) for a culture the owner does not accept + STATE_MAINTENANCE_DISTANCE_FACTOR
// (0.001) x the great-circle distance to the capital in map pixels), at least 0. Of the modifiers, in_capital_state
// (-0.5 in the capital's area) is applied; reforms, ideas and buildings are not modelled. Against the 1444 save the
// median country comes out 1.3% high (France 1.678 against 1.626).
// only_area (an area index, 0 for all): one state's part, as the state view shows it.
inline double preview_state_upkeep(preview_catalog const& catalog, unsigned owner, float map_width = 5632.f, uint32_t only_area = 0) {
	if(!owner || owner >= catalog.countries.size()) return 0;
	auto const& country = catalog.countries[owner];
	const uint16_t capital = country.capital;
	if(!capital || capital >= catalog.province_profiles.size()) return 0;
	auto const& home = catalog.province_profiles[capital];
	const auto where = [&](uint16_t p) {
		const auto at = p < catalog.army_positions.size() ? catalog.army_positions[p] : glm::vec2(-1.f);
		// Normalized map position (y from the top) to latitude and longitude on EU4's map (MIN/MAX_LATITUDE_FOR_MAP -60/72).
		return glm::vec2(glm::radians(72.f - at.y * 132.f), glm::radians(at.x * 360.f - 180.f));
	};
	const auto home_at = where(capital);
	const auto accepted = [&](uint32_t culture) {
		if(!culture || culture >= catalog.province_labels.size()) return true;
		auto const& name = catalog.province_labels[culture];
		return std::ranges::any_of(country.accepted_cultures, [&](auto const& c) { return c.name == name; });
	};
	double cost = 0;
	auto const& d = catalog.defines;
	const double dev_factor = d.get("NCountry.STATE_MAINTENANCE_DEV_FACTOR", .007), distance_factor = d.get("NCountry.STATE_MAINTENANCE_DISTANCE_FACTOR", .001);
	const double continent_factor = d.get("NCountry.STATE_MAINTENANCE_CONTINENT_FACTOR", .25), culture_factor = d.get("NCountry.STATE_MAINTENANCE_CULTURE_FACTOR", .25);
	const double country_factor = preview_start_modifier(country, "state_maintenance_modifier");
	const auto own_group = catalog.culture_group_of(country.culture_key);
	for(const size_t p : preview_provinces_of(catalog.owners, owner, catalog.province_profiles.size())) {
		auto const& profile = catalog.province_profiles[p];
		if(profile.kind != preview_province_kind::land) continue;
		if(only_area && profile.area != only_area) continue;
		const double development = profile.development[0] + profile.development[1] + profile.development[2];
		double factor = 1.0 + country_factor + profile.local_state_maintenance; // + the province's local_state_maintenance_modifier (goods, buildings, modifiers)
		if(profile.area && profile.area == home.area) factor -= .5;
		if(profile.continent != home.continent) factor += continent_factor;
		// STATE_MAINTENANCE_CULTURE_FACTOR only when the culture is not accepted and is of another culture group than the
		// owner's primary culture (FUN_140a27d90: the +0x88 culture group test after FUN_1402fc3e0).
		if(!accepted(profile.culture) && catalog.culture_group_of(profile.culture_key) != own_group) factor += culture_factor;
		const auto at = where(uint16_t(p));
		const double h = std::pow(std::sin((at.x - home_at.x) / 2.0), 2.0) + std::cos(at.x) * std::cos(home_at.x) * std::pow(std::sin((at.y - home_at.y) / 2.0), 2.0);
		factor += distance_factor * 2.0 * std::asin(std::sqrt(std::clamp(h, 0.0, 1.0))) * map_width / (2.0 * 3.14159265358979323846);
		// The game counts in fixed point (thousandths): each province's cost is truncated to 0.001.
		cost += std::floor(dev_factor * development * std::max(0.0, factor) * 1000.0) / 1000.0;
	}
	return cost;
}
// Fort maintenance: 1 ducat a month per fort level of each fort building the country owns (fort_15th 1 up to fort_18th 4),
// x (1 + fort_maintenance_modifier, not modelled). Exact for 128 of the 154 countries paying for forts in the 1444 save;
// the rest carry modifiers from ideas or government.
inline double preview_fort_upkeep(preview_catalog const& catalog, unsigned owner) {
	double cost = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, owner, catalog.province_profiles.size())) {
		double fort = 0;
		for(auto const& building : catalog.province_profiles[p].buildings)
			if(building == "fort_15th"sv) fort += 1;
			else if(building == "fort_16th"sv) fort += 2;
			else if(building == "fort_17th"sv) fort += 3;
			else if(building == "fort_18th"sv) fort += 4;
		// A mothballed fort costs half (eu4.exe FUN_140157890: x 500 / 1000 for mothball status 2).
		cost += p < catalog.fort_mothballed.size() && catalog.fort_mothballed[p] ? fort / 2.0 : fort;
	}
	return cost * std::max(0.0, 1.0 + preview_start_modifier(catalog.countries[owner], "fort_maintenance_modifier"));
}
// A country's forts and how many are mothballed (FUN_140116420 counts the forts, FUN_14011ed70 the mothballed ones).
inline std::pair<unsigned, unsigned> preview_fort_counts(preview_catalog const& catalog, unsigned country) {
	unsigned forts = 0, mothballed = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.fort_levels.size()))
		if(catalog.owners[p] == country && catalog.fort_levels[p]) {
			++forts;
			if(p < catalog.fort_mothballed.size() && catalog.fort_mothballed[p]) ++mothballed;
		}
	return {forts, mothballed};
}
// The military view's mothball_all / activate_all buttons: every fort of the country mothballed or maintained. Not here:
// EU4's confirmation (CONFIRM_MOTHBALL_ALL_TITLE) and the mothballed garrison's depletion (sieges start at full garrison).
inline void preview_set_all_forts_mothballed(preview_catalog& catalog, unsigned country, bool mothball) {
	catalog.fort_mothballed.resize(catalog.owners.size(), 0);
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.fort_levels.size()))
		if(catalog.owners[p] == country && catalog.fort_levels[p]) catalog.fort_mothballed[p] = mothball ? 1 : 0;
}
// The AI mothballs forts (eu4.exe FUN_140157890, the fort minister; FUN_140144a30 marks the provinces within
// FORT_MOTHBALL_SAFETY_DISTANCE (5) of a threat, which is not ported). Approximation, monthly from the first month-end: an AI
// country at peace whose fort maintenance is above FORT_BUDGET_FRACTION (0.3) x FORT_FRACTION_MILITARIST (1.25) /
// _CAPITALIST (0.8) x its monthly income mothballs its forts, the dearest first, until it is not. At war its forts are
// maintained again. The 1445 save: 70 of the 154 countries with forts had mothballed one (mothball_status 2), from
// December; this rule picks the same set for 114 of the 154.
inline void preview_ai_mothball(preview_catalog& catalog, unsigned player) {
	catalog.fort_mothballed.resize(catalog.owners.size(), 0);
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || preview_human(catalog, id, player)) continue;
		const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, id) != w.attackers.end() || std::ranges::find(w.defenders, id) != w.defenders.end(); });
		if(at_war) {
			for(const size_t p : preview_provinces_of(catalog.owners, id)) if(catalog.owners[p] == id) catalog.fort_mothballed[p] = 0;
			continue;
		}
		// Comparison mode: the save's mothballed forts in place of the approximation (the fort minister is not fully traced).
		if(!catalog.rolled_mothballed.empty()) {
			for(const size_t p : preview_provinces_of(catalog.owners, id))
				if(catalog.owners[p] == id) catalog.fort_mothballed[p] = catalog.rolled_mothballed.contains(uint16_t(p)) ? 1 : 0;
			continue;
		}
		const double income = c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold +
			(id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0);
		auto const& d = catalog.defines;
		const double fraction = d.get("NAI.FORT_BUDGET_FRACTION", .3) * (c.ai_personality == "ai_militarist"sv ? d.get("NAIEconomy.FORT_FRACTION_MILITARIST", 1.25) :
			c.ai_personality == "ai_capitalist"sv ? d.get("NAIEconomy.FORT_FRACTION_CAPITALIST", .8) : 1.0);
		while(preview_fort_upkeep(catalog, id) > fraction * income) {
			size_t best = 0;
			for(const size_t p : preview_provinces_of(catalog.owners, id, catalog.fort_levels.size()))
				if(catalog.owners[p] == id && catalog.fort_levels[p] && !catalog.fort_mothballed[p] && (!best || catalog.fort_levels[p] > catalog.fort_levels[best]))
					best = p;
			if(!best) break;
			catalog.fort_mothballed[best] = 1;
		}
	}
}
// `unit` (optional): the unit type to raise, in place of the country's own type of that kind (comparison replays).
inline std::wstring preview_recruit(preview_catalog& catalog, uint16_t province, unsigned owner, size_t kind, std::string const* unit = nullptr) {
	if(kind > 6 || !owner || owner >= catalog.countries.size()) return L"Nothing to recruit";
	if(province >= catalog.owners.size() || catalog.owners[province] != owner) return L"Regiments are recruited in your own provinces";
	if(province < catalog.controllers.size() && catalog.controllers[province] && catalog.controllers[province] != owner)
		return L"The province is occupied";
	auto& country = catalog.countries[owner];
	const auto type = std::ranges::find(catalog.unit_types, unit ? *unit : country.unit_keys[kind], &preview_unit_type::key);
	if(type == catalog.unit_types.end()) return L"No unit of that kind is available";
	const bool ship = kind >= 3;
	if(ship && (province >= catalog.province_profiles.size() || !catalog.province_profiles[province].coastal)) return L"Ships are built in coastal provinces";
	const double crew = preview_recruit_men(catalog, kind);
	if(!ship && country.military.manpower < crew) return L"Not enough manpower";
	if(ship && country.military.sailors < crew) return L"Not enough sailors";
	// The price is the unit cost (FUN_140348330, preview_unit_cost): the 1445 save's constructions cost 10, 9.5, 8 ... for
	// infantry, as the cost modifiers give.
	const double price = preview_unit_cost(country, type->kind);
	if(country.military.treasury < price) return L"Not enough ducats";
	if(!ship) country.military.manpower -= crew;
	else country.military.sailors -= crew;
	country.military.treasury -= price;
	country.military.expense_book[ship ? 12 : 11] += price;
	// The blockaded static modifier: regiment_recruit_speed and ship_recruit_speed +0.2 (20% longer).
	const double slower = preview_blockade(catalog, province) >= 1.0 ? 1.2 : 1.0;
	catalog.recruitments.push_back({province, owner, uint16_t(type - catalog.unit_types.begin()), unsigned(std::lround(preview_recruit_days(catalog, kind) * slower))});
	return {};
}
// Comparison mode (MERCATOR_ROLLS_FILE "recruit TAG province date unittype"): the save's AI recruiting, replayed on its day
// (retried daily until it can be paid). Who recruits is decided by the AI's budget funds (country +0x404 - +0x410), whose
// writer is not found statically; the purchase itself follows preview_recruit. Unit "-" is the country's basic infantry,
// "-ship" its galley (inferred, for units the save shows only as spending).
inline void preview_replay_recruits(preview_catalog& catalog) {
	static constexpr std::array<char const*, 7> kinds{"infantry", "cavalry", "artillery", "heavy_ship", "light_ship", "galley", "transport"};
	for(auto& r : catalog.rolled_recruits) {
		if(r.done || r.day > int(catalog.today) || r.country >= catalog.countries.size() || !catalog.countries[r.country].owned) continue;
		size_t kind = r.unit == "-ship"sv ? 5 : 0;
		std::string const* unit = nullptr;
		if(r.unit != "-"sv && r.unit != "-ship"sv) {
			const auto t = std::ranges::find(catalog.unit_types, r.unit, &preview_unit_type::key);
			if(t == catalog.unit_types.end()) { r.done = true; continue; }
			kind = size_t(std::ranges::find(kinds, t->kind) - kinds.begin());
			unit = &r.unit;
		}
		uint16_t province = r.province;
		if(province >= catalog.owners.size() || catalog.owners[province] != r.country) province = uint16_t(catalog.countries[r.country].capital);
		r.done = preview_recruit(catalog, province, r.country, kind, unit).empty();
	}
}
inline double preview_advisor_salary(preview_catalog const& catalog, preview_country const& c, preview_country::advisor const& a, int year); // eu4_preview_advisors.hpp
// The AI's budget envelopes and peacetime recruiting, daily. Observed in EU4 1.37.5 (vanilla, the save's DLC set, a new
// 1444.11.11 game run 83 days with -start_tag=FRA and a startup command file; country +0x400 - +0x460 and the treasury
// +0xbb0 read from memory each day, read-only; docs/EU4_AI_TRACE.md "Budget envelopes"):
//  - the four funds +0x404 (pool), +0x408 (land), +0x40c (navy), +0x410 (reserve) partition the treasury;
//  - at the start the reserve is 25% of the treasury (12.5 of 50 for 1,300 countries) and the pool the rest;
//  - every second day (by country) 1.0 ducat leaves the pool and, the next day, it and any new money are split among
//    pool, land and navy. The split is the budget's (median land 0.35, quartiles 0.30 - 0.40; navy about 0.3). It starts
//    once the first budget has run (13 - 27 November, most 15 - 18);
//  - recruiting pays from the land fund (199 countries in the run, 189 in the 1445 save).
// Ported with the median split (calibrated: 0.35 pool, 0.35 land, 0.30 navy), the drip from the fifth day, and money that
// leaves the treasury taken from the pool first, then navy, land and reserve (inferred). The code that fills the funds is
// not found (statically they are written only by FUN_1401dc570's subtraction), so the per-country split is not ported.
// A country at peace below its land force limit with 1,000 manpower raises one regiment of its infantry in its capital
// when the land fund covers the price; at war preview_advance_ai recruits from the treasury as before.
// Whether a country militarises (FUN_14011f1a0, docs/EU4_AI_TRACE.md "Militarising and the army cap"), its neighbour
// branch: no overlord, fewer than 4 provinces (+0x1344), and a land neighbour that is not allied or our subject whose side
// in a war (FUN_140503e70, the defenders: below) has no country above 2.5x the neighbour's and 5x our development (+0xe28). Not ported: the government
// attributes, the overlord's test, 3+ allies, war and rebel threat (at war the country recruits from the treasury).
// Against the sampled run this picks 305 countries: 203 with an army post above the normal cap, 37 capped (docs/EU4_AI_TRACE.md).
// The AI's wanted share of cavalry, in thousandths (eu4.exe FUN_14016b2b0), from the cav_to_inf_ratio modifier r
// (modifier 0x12b; base_values 0.5):
//  - a horde (FUN_1407ac920 on the government, taken to be the steppe_horde reform as elsewhere) wants min(r, max);
//  - any other country weighs the cavalry's worth against the infantry's: each unit's strength is its six morale, fire
//    and shock pips + 40, x (1 + infantry_power / cavalry_power) (FUN_14016b200, FUN_140adb070), and
//    e = (cavalry strength x infantry cost) / (cavalry cost x infantry strength) (costs FUN_140348330);
//    y = max(100, combat width / min(r, s)) x e x 2.5, where combat width is the military technology's (+0x2440 +0x60)
//    and s = 15 x (1 + the technology's supply_limit, +0x8c) x (1 + min(regiments, 50) / 100) (FUN_1403ed2f0);
//    the share is y held within [min(r, MIN_CAV_PERCENTAGE), min(r, MAX_CAV_PERCENTAGE)] (5% and 50%).
// The hook at gamestate +0x7060 (a script override of r) is taken as absent.
inline int preview_ai_cavalry_share(preview_catalog const& catalog, unsigned id, size_t regiments) {
	auto const& k = catalog.countries[id];
	auto const& d = catalog.defines;
	const auto fixed = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	const int64_t r = fixed(preview_start_modifier(k, "cav_to_inf_ratio"));
	const int64_t most = std::min<int64_t>(fixed(d.get("NAI.MAX_CAV_PERCENTAGE", 50.0)) * 10 / 1000, r);
	if(std::ranges::find(k.reform_keys, std::string("steppe_horde")) != k.reform_keys.end()) return int(most);
	double width = 0, supply = 0;
	for(unsigned level = 0; level <= k.tech[2] && level < catalog.technologies[2].size(); ++level)
		for(auto const& [key, value] : catalog.technologies[2][level].modifiers) {
			if(key == "combat_width"sv) width += value;
			else if(key == "supply_limit"sv) supply += value;
		}
	const int64_t n = int64_t(std::min<size_t>(regiments, 50)) * 10;
	const int64_t s = (fixed(supply) + 1000) * ((n + 1000) * 15) / 1000 / 1000;
	int64_t lowest = std::min(r, s * 1000);
	const int64_t ratio = lowest == 0 ? -1 : fixed(width) * 1000 / lowest;
	const auto strength = [&](size_t kind) -> int64_t {
		const auto type = std::ranges::find(catalog.unit_types, k.unit_keys[kind], &preview_unit_type::key);
		if(type == catalog.unit_types.end()) return 0;
		int64_t pips = 0;
		for(size_t pip = 1; pip < type->pips.size(); ++pip) pips += int64_t(type->pips[pip]); // pips[0] is maneuver
		const int64_t power = 1000 + fixed(preview_start_modifier(k, kind == 1 ? "cavalry_power" : "infantry_power"));
		return power * ((pips + 40) * 1000) / 1000;
	};
	const int64_t inf_cost = fixed(preview_unit_cost(k, "infantry")), cav_cost = fixed(preview_unit_cost(k, "cavalry"));
	const int64_t below = cav_cost * strength(0) / 1000;
	const int64_t worth = below == 0 ? -1 : (strength(1) * inf_cost / 1000) * 1000 / below;
	const int64_t y = std::max<int64_t>(ratio, 100) * (worth * 2500 / 1000) / 1000;
	int64_t share = std::min(r, fixed(d.get("NAI.MIN_CAV_PERCENTAGE", 5.0)) * 10 / 1000);
	if(share <= y) share = std::min(y, most);
	return int(share);
}
// The AI's wanted army in thousandths [infantry, cavalry, artillery] (eu4.exe FUN_14016b600, recruiting.cpp's minister):
//  - cavalry = the cavalry share (above) - 20 (a literal 0x14), infantry the rest;
//  - with an artillery unit, artillery = NAI.ARTILLERY_FRACTION (0.25), doubled from military technology
//    FORCE_COMPOSITION_CHANGE_TECH_LEVEL (11), held within [0, 1]; infantry and cavalry keep their shares of the rest;
//    without a cavalry unit its share goes to the infantry;
//  - "reduced when on tight budget": the full army at the force limit costs C = the force limit x the shares' upkeep
//    (each kind's FUN_1403c6970 x (1 + the over-force-limit factor FUN_14034b0a0: regiments over the limit x
//    LAND_FORCELIMIT_EXTRA_COST_FACTOR / the limit) x (slider / 2 + 0.5)) + 0.01. When the army post (+0x440) covers C the
//    shares stand; otherwise, with t = 1 - post / C, each share is cut by t x its kind's part of the three upkeeps and
//    the shares are scaled back to 1.
inline std::array<int, 3> preview_ai_force_shares(preview_catalog const& catalog, unsigned id, size_t regiments, double army_post) {
	auto const& k = catalog.countries[id];
	auto const& d = catalog.defines;
	const auto fixed = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	const bool has_cavalry = !k.unit_keys[1].empty(), has_artillery = !k.unit_keys[2].empty();
	int64_t cav = preview_ai_cavalry_share(catalog, id, regiments) - 20, inf = 1000 - cav, art = 0;
	if(has_artillery) {
		art = fixed(d.get("NAI.ARTILLERY_FRACTION", 0.25));
		if(int(k.tech[2]) >= d.get_int("NAI.FORCE_COMPOSITION_CHANGE_TECH_LEVEL", 11)) art *= 2;
		art = std::clamp<int64_t>(art, 0, 1000);
		inf = inf * (1000 - art) / 1000;
		cav = cav * (1000 - art) / 1000;
	}
	if(!has_cavalry) { inf += cav; cav = 0; }
	const int64_t limit = fixed(k.economy.land_force_limit);
	int64_t over = 0;
	if(limit > 0) {
		over = (int64_t(regiments) * 1000 - limit) * fixed(d.get("NMilitary.LAND_FORCELIMIT_EXTRA_COST_FACTOR", 10.0)) / 1000 * 1000 / limit;
		over = std::max<int64_t>(over, 0);
	}
	const int64_t slider = fixed(k.land_maintenance) * 1000 / 2000;
	const auto upkeep = [&](char const* kind) {
		const int64_t u = preview_regiment_upkeep_fixed(k, kind);
		return (slider + 500) * (u * over / 1000 + u) / 1000;
	};
	const int64_t w_inf = upkeep("infantry"), w_cav = upkeep("cavalry"), w_art = upkeep("artillery");
	const int64_t cost = (art * w_art / 1000 + cav * w_cav / 1000 + inf * w_inf / 1000) * limit / 1000 + 10;
	const int64_t t = 1000 - fixed(army_post) * 1000 / cost;
	if(t < 1) return {int(inf), int(cav), int(art)};
	const int64_t sum_w = w_inf + w_cav + w_art;
	if(sum_w == 0) return {int(inf), int(cav), int(art)};
	const auto cut = [&](int64_t share, int64_t w) { return (1000 - (t * w / 1000) * 1000 / sum_w) * share / 1000; };
	const int64_t i2 = cut(inf, w_inf), c2 = cut(cav, w_cav), a2 = cut(art, w_art), total = i2 + c2 + a2;
	if(total <= 0) return {-1, -1, -1};
	return {int(i2 * 1000 / total), int(c2 * 1000 / total), int(a2 * 1000 / total)};
}
// Which kind the AI recruits next (eu4.exe FUN_14016c6d0), from the shares above: the wanted numbers are each share x
// the whole force limit, against the regiments of each kind fielded and queued (c). The order, with every unit available:
//  - infantry while fewer than half its number; else cavalry under half, artillery under half; infantry, cavalry,
//    artillery under their numbers; then under twice their numbers (all past twice: the dice's kind, unchecked);
//  - but infantry while 2 or fewer, the first cavalry once there are 3 infantry, infantry up to 5, and a second cavalry
//    after that.
// The money: when the kind's price (FUN_1403c5eb0 / FUN_140348330, the unit cost) is above the fund, artillery falls back to
// cavalry under its number and infantry wanted under its number is bought instead; at war a priced-out kind falls back to
// infantry. Mercator's AI hires no mercenaries, so FUN_140ae3130 (the companies) is 0 and the infantry test (bVar3) always
// holds; the dice (FUN_1414c71b0, random) are the country and day. Not identified: country +0x1c80, taken as 0.
inline size_t preview_ai_recruit_kind(preview_catalog const& catalog, unsigned id, std::array<size_t, 3> const& have,
		std::array<int, 3> const& shares, double fund, bool at_war) {
	auto const& k = catalog.countries[id];
	const int64_t whole = int64_t(std::floor(std::max(0.0, k.economy.land_force_limit)));
	std::array<int64_t, 3> want{}, c{};
	for(size_t i = 0; i < 3; ++i) { want[i] = int64_t(shares[i]) * whole * 1000 / 1000 / 1000; c[i] = int64_t(have[i]); }
	const std::array<bool, 3> av{!k.unit_keys[0].empty(), !k.unit_keys[1].empty(), !k.unit_keys[2].empty()};
	size_t choice = 0;
	const int dice = int((id + catalog.today) % 3);
	if(dice == 1 && c[1] < want[1] && av[1]) choice = 1;
	else if(dice == 2 && c[2] < want[2] && av[2]) choice = 2;
	bool settled = false; // the infantry branch (LAB_14016ca82) or a kind from the ladder
	if(c[0] < want[0] / 2 && av[0]) { choice = 0; settled = true; }
	else {
		const auto ladder = [&](int64_t num, int64_t den) -> int {
			if(c[1] < want[1] * num / den && av[1]) return 1;
			if(c[2] < want[2] * num / den && av[2]) return 2;
			return -1;
		};
		int k1 = -1;
		if(c[1] < want[1] / 2 && av[1]) k1 = 1;
		else if(c[2] < want[2] / 2 && av[2]) k1 = 2;
		else if(c[0] < want[0] && av[0]) k1 = 0;
		else if((k1 = ladder(1, 1)) < 0) {
			if(c[0] < 2 * want[0] && av[0]) k1 = 0;
			else k1 = ladder(2, 1);
		}
		if(k1 < 0) return choice; // every kind past twice its number (LAB_14016ccd3)
		choice = size_t(k1);
		settled = true;
	}
	if(settled) {
		if(c[0] <= 2 && av[0]) choice = 0;
		else if(c[1] < 1 && av[1]) choice = 1;
		else if(c[0] <= 5 && av[0]) choice = 0;
		else if(c[1] < 2 && av[1]) choice = 1;
	}
	static constexpr std::array<char const*, 3> names{"infantry", "cavalry", "artillery"};
	const auto price = [&](size_t kind) { return preview_unit_cost(k, names[kind]); };
	// First the per-regiment price (param_6), then the cost against the fund (param_7); both are the unit cost here.
	if(fund < price(choice)) {
		if(choice == 0 || want[0] <= c[0]) {
			if(choice == 2 && c[1] < want[1]) choice = 1;
			else if(at_war) choice = 0;
		}
		else choice = 0;
	}
	if(fund < price(choice)) {
		if(choice != 0 && c[0] < want[0] && price(0) < fund) choice = 0;
		else if(choice == 2 && c[1] < want[1] && price(1) < fund) choice = 1;
	}
	return choice;
}
inline void preview_ai_militarise_month(preview_catalog& catalog) {
	const size_t n = catalog.countries.size();
	std::vector<int> provinces(n, 0);
	std::vector<double> development(n, 0.0);
	std::vector<std::vector<unsigned>> borders(n);
	for(size_t p = 0; p < catalog.owners.size(); ++p) {
		const unsigned o = catalog.owners[p];
		if(!o || o >= n) continue;
		++provinces[o];
		if(p < catalog.province_profiles.size()) for(auto d : catalog.province_profiles[p].development) development[o] += d;
		if(p >= catalog.neighbors.size()) continue;
		for(const auto q : catalog.neighbors[p]) {
			if(q >= catalog.owners.size() || (q < catalog.water_province.size() && catalog.water_province[q])) continue;
			const unsigned other = catalog.owners[q];
			if(other && other != o && other < n && std::ranges::find(borders[o], other) == borders[o].end()) borders[o].push_back(other);
		}
	}
	unsigned emperor = 0;
	for(unsigned c = 1; c < n; ++c) if(catalog.countries[c].owned && catalog.countries[c].is_emperor) { emperor = c; break; }
	const auto hre = [&](unsigned c) {
		const auto cap = catalog.countries[c].capital;
		return cap && size_t(cap) < catalog.province_profiles.size() && catalog.province_profiles[cap].hre;
	};
	for(unsigned id = 1; id < n; ++id) {
		auto& k = catalog.countries[id];
		k.military.militarise = false;
		if(!k.owned || k.overlord || provinces[id] < 1 || provinces[id] >= 4) continue;
		// The war list (FUN_140503e70 for a war goal of type 0x165, the neighbour against us) is two lists, attackers seeded
		// with the neighbour and defenders with us (result +0x18); FUN_14011f1a0 tests the defenders. Modelled defenders: our
		// allies, and the Emperor for an HRE member attacked by anyone but the Emperor (inferred; who joins is not traced).
		k.military.militarise = std::ranges::any_of(borders[id], [&](unsigned nb) {
			auto const& c = catalog.countries[nb];
			if(std::ranges::find(k.allies, nb) != k.allies.end() || c.overlord == id) return false;
			std::vector<unsigned> side(k.allies.begin(), k.allies.end());
			if(emperor && emperor != id && emperor != nb && hre(id)) side.push_back(emperor);
			return std::ranges::all_of(side, [&](unsigned x) {
				return x == id || x == nb || x >= n || (development[x] <= 2.5 * development[nb] && development[x] <= 5.0 * development[id]);
			});
		});
	}
}
inline void preview_ai_budget_funds(preview_catalog& catalog, unsigned player, bool month_start) {
	static constexpr double share_pool = 0.35, share_land = 0.35, drip = 1.0, reserve_share = 0.25;
	static constexpr int drip_start = 5;
	if(month_start || std::ranges::none_of(catalog.countries, [](auto const& c) { return c.military.funds_days >= 0; })) preview_ai_militarise_month(catalog);
	// Each country's upkeep and regiment counts, the costly part (scans of every army and province), worked out for all
	// countries at once on all cores before the loop: they read only the country's own armies, recruitments, provinces and
	// advisors, which no other country's turn below changes, so the loop sees the values it would compute itself.
	struct inputs_t { size_t regiments = 0, fielded = 0; std::array<size_t, 3> kinds{}; double land_upkeep = 0, navy = 0, fort = 0, state = 0, salaries = 0; };
	std::vector<inputs_t> inputs(catalog.countries.size());
	{
		std::vector<unsigned> due;
		for(unsigned id = 1; id < catalog.countries.size(); ++id) {
			auto const& k = catalog.countries[id];
			if(!preview_human(catalog, id, player) && id != catalog.rolled_player && k.owned && k.economy.known && k.capital) due.push_back(id);
		}
		const int year = int((catalog.start_days + catalog.today) / 365);
		std::for_each(std::execution::par, due.begin(), due.end(), [&](unsigned id) {
			auto const& k = catalog.countries[id];
			auto& in = inputs[id];
			const auto count_kind = [&](uint16_t type) {
				auto const& kind = catalog.unit_types[type].kind;
				if(kind == "infantry"sv) ++in.kinds[0]; else if(kind == "cavalry"sv) ++in.kinds[1]; else if(kind == "artillery"sv) ++in.kinds[2];
			};
			for(auto const& army : catalog.armies)
				if(army.owner == id && !army.navy) { in.fielded += army.units.size(); for(auto const& u : army.units) count_kind(u.type); }
			in.regiments = in.fielded;
			for(auto const& r : catalog.recruitments)
				if(r.owner == id && catalog.unit_types[r.type].land()) { ++in.regiments; count_kind(r.type); }
			in.land_upkeep = preview_land_upkeep(catalog, id);
			in.navy = preview_naval_upkeep(catalog, id);
			in.fort = preview_fort_upkeep(catalog, id);
			in.state = preview_state_upkeep(catalog, id, 5632.f, 0);
			for(auto const& a : k.advisors) if(a) in.salaries += preview_advisor_salary(catalog, k, *a, year);
		});
	}
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		auto& m = k.military;
		if(preview_human(catalog, id, player) || id == catalog.rolled_player || !k.owned || !k.economy.known || !k.capital) continue;
		auto const& in = inputs[id];
		auto& f = m.funds;
		if(m.funds_days < 0) {
			f = {m.treasury * (1.0 - reserve_share), 0.0, 0.0, m.treasury * reserve_share};
			m.funds_days = 0;
		}
		++m.funds_days;
		// The savings post starts each month at the month's surplus (FUN_140121f70: +0x7c0 + +0xba0 - +0xba4; read here as
		// the treasury's change since the last budget, none before the first).
		if(month_start || m.budget_treasury < 0) {
			m.budget_saved = m.budget_treasury < 0 ? -1.0 : std::max(0.0, m.treasury - m.budget_treasury); // -1: the start month's, below
			m.budget_treasury = m.treasury;
		}
		const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, id) != w.attackers.end() || std::ranges::find(w.defenders, id) != w.defenders.end();
		});
		// The saver test (FUN_14018f1e0): fewer than 3 advisors employed, the month's balance (FUN_14033d240: regular income
		// less the running expenses) above 2 ducats, and fewer loans than FIRE_ADVISOR_LOAN_REQUIREMENT (5). A saver releases
		// its savings, gives half its navy share (and, unless it needs an army: at war or under half its force limit, half its
		// land share) to the pool, and takes money back from the navy and land funds before the pool. Not ported: the
		// meritocracy branch of the test and the threat term (FUN_140359e20) of the needs-an-army test.
		const double income_regular = std::max(0.0, k.economy.monthly_tax + k.economy.monthly_production + k.economy.monthly_gold
			+ (id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0)); // inferred: +0x770 entries
		double monthly_interest = 0;
		for(auto const& l : m.loans) monthly_interest += l.amount * l.interest / 100.0 / 12.0;
		const double month_balance = income_regular - in.land_upkeep - in.navy - in.fort - in.state - in.salaries - monthly_interest;
		const auto employed = std::ranges::count_if(k.advisors, [](auto const& a) { return a.has_value(); });
		const bool saver = employed < 3 && month_balance > 2.0 && int(m.loans.size()) < catalog.defines.get_int("NAI.FIRE_ADVISOR_LOAN_REQUIREMENT", 5);
		const bool needs_army = at_war || double(in.regiments) < 0.5 * k.economy.land_force_limit;
		// FUN_14018e7f0's bVar1: the saver test or the saving flag (+0x33c, set while a building is chosen or loans are
		// owed); it orders the take-back and moves the funds after the split. The share halving tests loans and the saver.
		const bool saving = saver || m.ai_saving;
		const bool has_loans = !m.loans.empty();
		// FUN_14018e7f0 after the split, on the funds' totals (Mercator wants no ships): a saver wanting no regiment moves the
		// land and navy funds whole into the pool; a saver wanting one splits the navy fund between land and pool; any other
		// country wanting one moves pool and navy whole into the land fund. Then (LAB_14018ef44), wanting a regiment and
		// needing an army, the land fund is topped up to its share of the three, from the navy and the pool in proportion.
		static const bool drip_moves = std::getenv("MERCATOR_DRIP_LAND_MOVE") != nullptr;
		const auto after_split = [&](double land_share, bool drip) {
			if(saving && !m.wants_regiments) { f[0] += f[1] + f[2]; f[1] = f[2] = 0.0; return; }
			if(!m.wants_regiments) return;
			if(saving) { f[1] += f[2] / 2; f[0] += f[2] / 2; f[2] = 0.0; }
			else if(drip && !drip_moves) return;
			else { f[1] += f[0] + f[2]; f[0] = f[2] = 0.0; }
			const double target = land_share * (f[0] + f[1] + f[2]);
			if(needs_army && f[1] < target && f[0] + f[2] > 0) {
				const double d = target - f[1], from_navy = d * f[2] / (f[0] + f[2]);
				f[2] -= from_navy; f[0] -= d - from_navy; f[1] = target;
			}
		};
		static const bool traced_split = std::getenv("MERCATOR_FUND_SPLIT") != nullptr;
		if(traced_split) {
			// The traced split (FUN_14018e7f0, docs/EU4_AI_TRACE.md "The fund writer found"), every second day per country.
			// f[3] is the savings (+0x38 of the AI budget object). Not ported: wanted ships (+0x334; Mercator builds none),
			// +0x288d in the savings release and FUN_140099e80's 0.40 / 0.30 / 0.30 split.
			if(m.savings_cap < 0) m.savings_cap = std::clamp(catalog.defines.get("NAI.MAX_SAVINGS", 60.0) * income_regular, 50.0, 500.0);
			if(m.funds_days >= drip_start && (id + catalog.today) % 2 == 0) {
				// Country +0xde8 is the loans list (FUN_14033d690 counts it; FUN_14011dc00 asks to repay from it): with a loan
				// the savings are released (FUN_14018e5f0) and the shares are halved towards the pool.
				double free = m.treasury - f[0] - f[1] - f[2];
				if(m.treasury < f[3] - 5.0 || at_war || has_loans || saver) f[3] = 0.0;
				else if(free - f[3] >= 5.0)
					f[3] = std::min(m.savings_cap, f[3] + (free - f[3]) * (m.wants_regiments || m.ai_saving ? catalog.defines.get("NAI.INCOME_SAVINGS_FRACTION", 0.25) : 1.0));
				double rest = free - f[3];
				if(rest <= 1.0) {
					// Take 1 back at a time until more than 1 is free: the pool, else (pool under 1) the navy, then the land
					// fund unless regiments are wanted; nothing left zeroes all three.
					while(rest <= 1.0) {
						if(!saving && f[0] >= 1.0) f[0] -= 1.0;
						else if(f[2] >= 1.0) f[2] -= 1.0;
						else if(saving && !m.wants_regiments && f[1] >= 1.0) f[1] -= 1.0;
						else if(saving && f[0] >= 1.0) f[0] -= 1.0;
						else if(!m.wants_regiments && f[1] >= 1.0) f[1] -= 1.0;
						else if(f[1] >= 1.0) f[1] -= 1.0;
						else { f[0] = f[1] = f[2] = 0.0; break; }
						rest += 1.0;
					}
				} else {
					double sp = .35, sl = .35, sn = .30;
					if(k.ai_personality == "ai_diplomat"sv) { sl = .30; sn = .35; }
					else if(k.ai_personality == "ai_militarist"sv) { sp = .30; sl = .40; }
					else if(k.ai_personality == "ai_colonialist"sv) { sp = .30; sl = .30; sn = .40; }
					if(has_loans || saver) {
						if(!needs_army) { sp += sl / 2; sl /= 2; }
						sp += sn / 2; sn /= 2;
					}
					f[0] += rest * sp; f[1] += rest * sl; f[2] += rest * sn;
					after_split(sl, false);
					const double cap = 48.0 * income_regular;
					f[1] = std::min(f[1], cap); f[2] = std::min(f[2], cap);
				}
			}
		} else {
		// The observed cycle (the drip) with the traced saver rules and fund cap: a saver's shortfall and its ducat come from
		// the navy and land funds before the pool, and half their shares go to the pool.
		if(saver || has_loans) f[3] = 0.0; // FUN_14018e5f0: a saver's or a borrower's savings are released
		double gap = m.treasury - (f[0] + f[1] + f[2] + f[3]);
		const std::array<size_t, 4> order = saving ? std::array<size_t, 4>{2, 1, 0, 3} : std::array<size_t, 4>{0, 2, 1, 3};
		for(size_t i : order) {
			if(gap >= 0) break;
			const double take = std::min(f[i], -gap);
			f[i] -= take;
			gap += take;
		}
		if(m.funds_days >= drip_start && (id + catalog.today) % 2 == 0) {
			// The ducat's source (FUN_14018e7f0's take-back): the pool, unless the country saves or its pool is under a
			// ducat; then the navy, the land fund while no regiment is wanted, the pool, the land fund; all three under a
			// ducat are emptied and split again whole.
			double out = 0;
			if(!saving && f[0] >= drip) { f[0] -= drip; out = drip; }
			else if(f[2] >= drip) { f[2] -= drip; out = drip; }
			else if(!m.wants_regiments && f[1] >= drip) { f[1] -= drip; out = drip; }
			else if(f[0] >= drip) { f[0] -= drip; out = drip; }
			else if(f[1] >= drip) { f[1] -= drip; out = drip; }
			else { out = f[0] + f[1] + f[2]; f[0] = f[1] = f[2] = 0.0; }
			const double moved = out + std::max(gap, 0.0);
			double sp = share_pool, sl = share_land, sn = 1.0 - share_pool - share_land;
			if(has_loans || saver) {
				if(!needs_army) { sp += sl / 2; sl /= 2; }
				sp += sn / 2; sn /= 2;
			}
			f[0] += moved * sp;
			f[1] += moved * sl;
			f[2] += moved * sn;
			after_split(sl, true);
			// FUN_14018e7f0's cap: the land and navy funds hold at most 48 (a literal 0x30) x the regular monthly income; the
			// excess stays free and is split again on the next turn.
			const double cap = 48.0 * income_regular;
			f[1] = std::min(f[1], cap); f[2] = std::min(f[2], cap);
		}
		}
		// Comparison runs replay the save's recruiting instead (preview_replay_recruits): this rule picks the right number
		// of recruiters (186 against the save's 189) but mostly not the same countries (41 of 189), see the AI trace.
		if(at_war || m.manpower < preview_recruit_men(catalog, 0) || !catalog.rolled_recruits.empty()) continue;
		const auto type = std::ranges::find(catalog.unit_types, k.unit_keys[0], &preview_unit_type::key);
		if(type == catalog.unit_types.end()) continue;
		double price = preview_unit_cost(k, type->kind);
		const size_t regiments = in.regiments;
		// The gate (FUN_14016ccf0, no target and no need): the army post (+0x440) less the current army's full upkeep must
		// cover the price term. Read from the running game: the posts +0x430 - +0x45c sum to the monthly income exactly, the
		// state post equals state upkeep (660 of 665), the fort post fort upkeep (106 of 154, median ratio 1), the advisor post
		// about the salaries (at least ADVISOR_BUDGET_FRACTION_MIN 0.15 x income) and the navy post about the fleet's upkeep at
		// the peacetime slider (median 0.55 of full); the army post takes the rest. Then, simulating the run's own days with
		// its own posts and upkeep, "land fund >= 8 and post - full upkeep >= 0.8 x one regiment's upkeep" picks 185 of its
		// 198 recruiters with 64 others (AUC 0.89 for the slack; the room under the force limit 0.42). The army post below
		// replaces "the rest" (comparison run, port active, slack 0.3 calibrated: 262 recruiters, 154 of the save's 189; treasury within 1: 398).
		const size_t fielded = in.fielded;
		const double trade = id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0;
		double interest = 0;
		for(auto const& l : m.loans) interest += l.amount * l.interest / 100.0 / 12.0;
		const double income = std::max(0.0, k.economy.monthly_tax + k.economy.monthly_production + k.economy.monthly_gold + trade);
		const double land_full = in.land_upkeep / std::max(.5, .5 + .5 * k.land_maintenance);
		const double per_regiment = fielded ? land_full / double(fielded)
			: price * .25 / 12.0 * std::max(.1, 1.0 + preview_start_modifier(k, "land_maintenance_modifier")) * (1.0 + .02 * k.technology_level);
		const double salaries = in.salaries;
		const double adv_post = std::max({k.advisor_budget, salaries, 0.15 * income}), navy_post = in.navy, fort_post = in.fort, state_post = in.state;
		const double post = income - interest - adv_post - navy_post - fort_post - state_post;
		// Before the first month tick the savings post starts at the start month's surplus (the start bookings' net: income less
		// upkeep, salaries and interest; inferred from +0xba0 - +0xba4 being last month's income and expenses).
		if(m.budget_saved < 0) m.budget_saved = std::max(0.0, income - interest - in.land_upkeep - navy_post - fort_post - state_post - salaries);
		// The army post itself (FUN_14011f780 and the allocation FUN_140123ae0): each month the post is set to the army's
		// full upkeep and held within [f/2, f] x available income; it gains the surplus left after the posts above it, and
		// the savings post (priority 0.5, below the army's) starts with last month's surplus. So, read against the sampled
		// run (posts on 1445.1.5; Mercator's income less the other posts matches EU4's army + savings, median 1.00):
		// army = min(f x I, max(clamp(full upkeep), I - other posts - last month's surplus)), and a militarising country's
		// f is 1 (ARMY_FRACTION_MILITARIZE x 0.6 plus FORT_FRACTION_MILITARIZE, capped at 1).
		//   f = ARMY_BUDGET_FRACTION (0.6) / the ruler personalities' building_budget_multiplier product (at least 1),
		//       x ARMY_FRACTION_MILITARIST (1.25) for ai_militarist. Not ported: ARMY_FRACTION_PEACEFUL (0.9; the
		//       peaceful test FUN_14011f650 is not reproduced) and the over-force-limit priority.
		// With this post, "post - upkeep >= 0.5 x one regiment" on the sampled day picks 193 countries, 145 of the save's
		// 189 recruiters (0.5); the daily run does best at 0.3 (calibrated).
		// building_budget_multiplier from common/ruler_personalities.
		double builder = 1;
		for(auto const& p : k.ruler_personalities)
			if(const auto b = std::ranges::find(catalog.personality_defs, p, &preview_catalog::personality_def::key); b != catalog.personality_defs.end()) builder *= b->building_budget;
		const double available = std::max(0.0, income - interest);
		auto const& d = catalog.defines;
		const double army_budget = d.get("NAI.ARMY_BUDGET_FRACTION", .6);
		const double fraction = m.militarise ? std::min(1.0, army_budget * d.get("NAIEconomy.ARMY_FRACTION_MILITARIZE", 1.5) + d.get("NAIEconomy.FORT_FRACTION_MILITARIZE", 1.33))
			: army_budget / std::max(1.0, builder) * (k.ai_personality == "ai_militarist"sv ? d.get("NAIEconomy.ARMY_FRACTION_MILITARIST", 1.25) : 1.0);
		const double low = std::min(fraction / 2, m.militarise ? .75 : .5) * available, high = fraction * available;
		double army_post = m.militarise ? std::min(post, available)
			: std::min(high, std::max(std::clamp(land_full, low, high), post - m.budget_saved));
		// The allocation itself (FUN_140122790 -> FUN_140123ae0 / FUN_140123f70), with the posts Mercator has: each post's
		// spending starts at its expense held within [minimum, maximum] x available income; a surplus goes down the posts by
		// priority, at most BUDGETING_ADJUSTMENT_STEP (0.5) x the first post's maximum each (savings takes all it can); a
		// deficit is cut from the lowest priority up by the same step. Posts: advisors [0.15, 0.35] priority 10 / (1 + loans / 4)
		// (the hire value term left out); army as above, priority (1 + spending / max) x max(1, (1.5 - regiments / FL) x 2),
		// / 3 unless militarising, / 10 over the force limit; forts [min(upkeep, max / 2), FORT_BUDGET_FRACTION 0.3 (x 1.33
		// militarising, x 1.25 ai_militarist, x 0.8 ai_capitalist)], priority (1 + spending / max) x 1.5 militarising; state
		// maintenance at its upkeep, priority 1 without loans; navy at its upkeep (the sampled run's posts); savings from 0 to
		// the treasury at last month's surplus, priority 0.5 + loans. MERCATOR_BUDGET_ALLOC=1 (under test).
		static const bool allocate = std::getenv("MERCATOR_BUDGET_ALLOC") != nullptr;
		if(allocate) {
			struct post_record { double low, high, priority, spending; bool savings; };
			const double loans = double(m.loans.size());
			const double regiment_share = k.economy.land_force_limit > 0 ? double(regiments) / k.economy.land_force_limit : 1.0;
			const double fort_upkeep = fort_post;
			const double fort_fraction = std::min(1.0, d.get("NAI.FORT_BUDGET_FRACTION", .3) * (m.militarise ? d.get("NAIEconomy.FORT_FRACTION_MILITARIZE", 1.33) :
				k.ai_personality == "ai_militarist"sv ? d.get("NAIEconomy.FORT_FRACTION_MILITARIST", 1.25) : k.ai_personality == "ai_capitalist"sv ? d.get("NAIEconomy.FORT_FRACTION_CAPITALIST", .8) : 1.0));
			std::array<post_record, 6> r{};
			r[0] = {.15 * available, .35 * available, 10.0 / (1.0 + .25 * loans), 0, false};
			r[0].spending = std::clamp(salaries, r[0].low, r[0].high);
			r[1] = {low, high, 0, std::clamp(land_full, low, high), false};
			r[1].priority = (1.0 + (high > 0 ? r[1].spending / high : 0.0)) * std::max(1.0, (1.5 - regiment_share) * 2.0) / (m.militarise ? 1.0 : 3.0) / (regiment_share > 1.0 ? 10.0 : 1.0);
			r[2] = {std::min(fort_upkeep, fort_fraction * available / 2), fort_fraction * available, 0, 0, false};
			r[2].spending = std::clamp(fort_upkeep, r[2].low, std::max(r[2].low, r[2].high));
			r[2].priority = (1.0 + (r[2].high > 0 ? r[2].spending / r[2].high : 0.0)) * (m.militarise ? 1.5 : 1.0);
			r[3] = {state_post, state_post, m.loans.empty() ? 1.0 : 0.0, state_post, false};
			r[4] = {navy_post, navy_post, 0.0, navy_post, false};
			r[5] = {0.0, std::max(0.0, m.treasury), .5 + loans, std::min(std::max(0.0, m.treasury), m.budget_saved), true};
			double balance = available;
			for(auto const& x : r) balance -= x.spending;
			std::array<size_t, 6> order{0, 1, 2, 3, 4, 5};
			std::ranges::stable_sort(order, [&](size_t a, size_t b) { return r[a].priority > r[b].priority; });
			const double step = .5 * r[order[0]].high;
			if(balance > 0) {
				for(const size_t i : order) {
					if(balance <= 0) break;
					const double room = r[i].high - r[i].spending;
					if(room <= 0) continue;
					const double add = std::min({room, balance, r[i].savings ? room : step});
					r[i].spending += add;
					balance -= add;
				}
			} else if(step > 0) {
				for(bool cut = true; balance < 0 && cut;) {
					cut = false;
					for(auto it = order.rbegin(); it != order.rend() && balance < 0; ++it) {
						const double take = std::min({step, r[*it].spending - r[*it].low, -balance});
						if(take <= 0) continue;
						r[*it].spending -= take;
						balance += take;
						cut = true;
					}
				}
			}
			army_post = r[1].spending;
		}
		if(static std::FILE* log = [] { const char* p = std::getenv("MERCATOR_FUNDS_LOG"); return p ? std::fopen(p, "w") : nullptr; }(); log && (catalog.today == 15 || catalog.today == 30 || catalog.today == 55 || f[1] >= price))
			std::fprintf(log, "%d %s %.3f %.3f %.3f %.3f %zu %zu %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %d %.3f\n", int(catalog.today), k.tag.c_str(), f[1], post,
				land_full, per_regiment, regiments, fielded, income, interest, adv_post, navy_post, fort_post, state_post, double(k.economy.land_force_limit), army_post, f[0], int(m.militarise), m.budget_saved);
		static const double gate_slack = std::getenv("MERCATOR_GATE_SLACK") ? std::atof(std::getenv("MERCATOR_GATE_SLACK")) : 0.3;
		m.wants_regiments = double(regiments) < std::floor(k.economy.land_force_limit) && army_post - per_regiment * double(regiments) >= gate_slack * per_regiment;
		m.army_post = army_post;
		if(!m.wants_regiments) continue;
		// The kind: the recruiting minister's army mix and choice (preview_ai_recruit_kind), paid from the land fund.
		const size_t kind = preview_ai_recruit_kind(catalog, id, in.kinds, preview_ai_force_shares(catalog, id, regiments, army_post), f[1], false);
		static constexpr std::array<char const*, 3> kind_names{"infantry", "cavalry", "artillery"};
		price = preview_unit_cost(k, kind_names[kind]);
		if(f[1] < price || m.manpower < preview_recruit_men(catalog, kind)) continue;
		if(preview_recruit(catalog, uint16_t(k.capital), id, kind).empty()) f[1] -= price;
	}
}
// Finished regiments join an idle army of their owner in the province, or form a new one.
inline void preview_advance_recruitment(preview_catalog& catalog) {
	for(auto& r : catalog.recruitments) if(r.days_left) --r.days_left;
	for(auto const& r : catalog.recruitments) {
		if(r.days_left) continue;
		auto const& country = catalog.countries[r.owner];
		const bool ship = !catalog.unit_types[r.type].land();
		unsigned number = 1;
		for(auto const& army : catalog.armies)
			for(auto const& unit : army.units) number += army.navy == ship && unit.home == r.province;
		preview_regiment regiment{r.type, 1.f, float(preview_max_morale(country, ship)), r.province,
			uint8_t(std::min(255u, number))};
		auto joined = std::ranges::find_if(catalog.armies, [&](auto const& a) {
			return a.owner == r.owner && a.navy == ship && a.location == r.province && !a.units.empty() && a.state == preview_army::activity::idle;
		});
		if(joined != catalog.armies.end()) { joined->units.push_back(regiment); continue; }
		preview_army army;
		army.owner = r.owner;
		army.location = r.province;
		army.navy = ship;
		auto const& names = ship ? country.fleet_names : country.army_names;
		const auto existing = size_t(std::ranges::count_if(catalog.armies, [&](auto const& a) { return a.owner == r.owner && a.navy == ship; }));
		army.name = existing < names.size() ? names[existing] : std::wstring(ship ? L"Fleet " : L"Army ") + std::to_wstring(existing + 1);
		army.units.push_back(regiment);
		catalog.armies.push_back(std::move(army));
	}
	std::erase_if(catalog.recruitments, [](auto const& r) { return !r.days_left; });
}

// Basic AI, monthly (and at peace, see "At peace" below): an idle army of a country at war (not the player's) attacks the nearest enemy army it outnumbers
// within `reach` provinces, otherwise marches on the nearest province an enemy controls, so wars progress. Armies already
// besieging stay. EU4's AI weighs much more (forts, allies, supply, war goals); this is a placeholder for it.
// The AI's army and navy maintenance sliders (eu4.exe FUN_1400b5700, ai.cpp, run on each AI tick from FUN_1400b0fa0; it
// sends the set-maintenance command FUN_14034cd10 -> FUN_1405d9880, economicalcommands.cpp, sliders at country +0xe0c /
// +0xe10). Ported:
//  - at war (+0x289b): 1.0 / 1.0;
//  - otherwise, armies under 0.9 average regiment strength (FUN_140d73790): 0.5 / 0.5, to reinforce;
//  - otherwise 0 / 0 (the constants at 0x141c32df0).
//  - rebels rising in the country (preview_catalog::rebel_target): land at least 0.5.
// Not modelled: the threat count FUN_140359e20 (country +0x1988, with the overlord's) and the date at +0x2728, which also
// give 1.0 / 1.0; small debt-free countries (0.5 / 0.5); foreign armies (land 0.5); the 0.1 variants
// (0x141c32de8). The 1445 save: 610 of 665 countries at 0 / 0, 24 at 1 / 1. Upkeep is x (0.5 + slider / 2).
inline void preview_ai_maintenance(preview_catalog& catalog, unsigned player) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		if(preview_human(catalog, id, player) || id == catalog.rolled_player || !k.owned) continue;
		const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, id) != w.attackers.end() || std::ranges::find(w.defenders, id) != w.defenders.end();
		});
		double land = 0.0, naval = 0.0;
		if(at_war) land = naval = 1.0;
		else {
			double strength = 0;
			size_t regiments = 0;
			for(auto const& army : catalog.armies)
				if(army.owner == id && !army.navy)
					for(auto const& unit : army.units) { strength += unit.strength; ++regiments; }
			if(regiments && strength / double(regiments) < 0.9) land = naval = 0.5;
			// Rebels rising in the country: land 0.5 (the exe's rebels-or-foreign-armies case; foreign armies not modelled).
			if(id < catalog.rebel_target.size() && catalog.rebel_target[id]) land = std::max(land, 0.5);
		}
		k.land_maintenance = land;
		k.naval_maintenance = naval;
	}
}
inline void preview_ai_advisors(preview_catalog& catalog, unsigned player); // eu4_preview_advisors.hpp
inline void preview_ai_merchants(preview_catalog& catalog, unsigned player, bool start); // eu4_preview_trade.hpp
inline void preview_ai_faction_boost(preview_catalog& catalog, unsigned player); // eu4_preview_events.hpp
// The AI's light ships protect trade. Observed, not traced: the 1444 save (2 days in) has no ship power in any node; the
// 1445 save (70 days) has protect_mission navies, with ship_power, for 215 of the 229 AI countries whose navies hold ships
// with trade power, mostly in the home node (209 of 228 entries). ship_power is the ships' trade power (HOL: 10 cogs, 20).
// The navies are put on the mission here, so they count in their sea zone's node.
// Left out: the 14 that do not protect (some subjects, MAM, NHX), and the AI choosing another node for an inland home
// (LIT, BUR, SAV, MAL, MED, BAL).
inline void preview_ai_protect_trade(preview_catalog& catalog, unsigned player) {
	for(auto& fleet : catalog.armies) {
		if(!fleet.navy || fleet.protect_trade || preview_human(catalog, fleet.owner, player) || fleet.owner >= catalog.countries.size() || !catalog.countries[fleet.owner].owned) continue;
		if(std::ranges::any_of(fleet.units, [&](auto const& ship) { return ship.type < catalog.unit_types.size() && catalog.unit_types[ship.type].trade_power > 0; }))
			fleet.protect_trade = true;
	}
}
inline void preview_advance_ai(preview_catalog& catalog, unsigned player, glm::vec2 map_size, size_t reach = 12) {
	{ const preview_clock_profile _p("advance_ai: protect_trade"); preview_ai_protect_trade(catalog, player); }
	{ const preview_clock_profile _p("advance_ai: faction_boost"); preview_ai_faction_boost(catalog, player); }
	{ const preview_clock_profile _p("advance_ai: maintenance"); preview_ai_maintenance(catalog, player); }
	{ const preview_clock_profile _p("advance_ai: advisors"); preview_ai_advisors(catalog, player); }
	{ const preview_clock_profile _p("advance_ai: merchants"); preview_ai_merchants(catalog, player, false); }
	const auto men = [&](preview_army const& army) {
		double total = 0;
		for(auto const& unit : army.units) total += unit.strength * 1000.0;
		return total;
	};
	// Recruiting: a country at war below its land force limit raises a regiment a month in its capital while it has the
	// manpower and ducats (EU4's AI weighs far more).
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto const& country = catalog.countries[id];
		if(preview_human(catalog, id, player) || !country.owned || !country.economy.known || !country.capital) continue;
		bool at_war = false;
		for(auto const& war : catalog.wars)
			at_war = at_war || std::ranges::find(war.attackers, unsigned(id)) != war.attackers.end() ||
				std::ranges::find(war.defenders, unsigned(id)) != war.defenders.end();
		if(!at_war) continue;
		size_t regiments = 0;
		std::array<size_t, 3> kinds{};
		const auto count_kind = [&](uint16_t type) {
			auto const& kind = catalog.unit_types[type].kind;
			if(kind == "infantry"sv) ++kinds[0]; else if(kind == "cavalry"sv) ++kinds[1]; else if(kind == "artillery"sv) ++kinds[2];
		};
		for(auto const& army : catalog.armies)
			if(army.owner == id && !army.navy) { regiments += army.units.size(); for(auto const& u : army.units) count_kind(u.type); }
		for(auto const& r : catalog.recruitments)
			if(r.owner == id && catalog.unit_types[r.type].land()) { ++regiments; count_kind(r.type); }
		if(double(regiments) < std::floor(country.economy.land_force_limit)) {
			// The kind (preview_ai_recruit_kind) under the last budget's army post, paid from the treasury at war.
			const double post = std::max(0.0, country.military.army_post);
			const size_t kind = preview_ai_recruit_kind(catalog, unsigned(id), kinds, preview_ai_force_shares(catalog, unsigned(id), regiments, post),
				country.military.treasury, true);
			(void)preview_recruit(catalog, country.capital, unsigned(id), kind);
		}
	}
	// The AI keeps its regiments together: idle land armies of one AI country in one province are merged into the first
	// (EU4's AI merges stacks; its army planner FUN_14014acc0 is not ported, so the grouping rule is inferred). Without it
	// every recruited regiment stays a one-regiment army that can never besiege (SIEGE_FORCE_NEEDED_MULTIPLIER 3 x the
	// garrison). Emptied armies stay in the list with no units, as dead ones do.
	{
		std::unordered_map<uint64_t, size_t> first;
		for(size_t i = 0; i < catalog.armies.size(); ++i) {
			auto& army = catalog.armies[i];
			if(army.navy || army.units.empty() || army.rebel_faction || preview_human(catalog, army.owner, player) || army.state != preview_army::activity::idle) continue;
			const uint64_t key = (uint64_t(army.owner) << 16) | army.location;
			const auto [it, fresh] = first.try_emplace(key, i);
			if(fresh) continue;
			auto& into = catalog.armies[it->second];
			into.units.insert(into.units.end(), army.units.begin(), army.units.end());
			if(into.general.empty() && !army.general.empty()) { into.general = army.general; into.general_pips = army.general_pips; into.leader = army.leader; }
			army.units.clear();
			army.general.clear();
			army.leader = -1;
		}
	}
	// Transports per country (one carries a regiment), for the sea crossings below, less those carrying the country's
	// regiments now (a land army at sea or with sea on its path): the free ones ferry the next detachment.
	std::vector<int> transports(catalog.countries.size(), 0);
	for(auto const& fleet : catalog.armies)
		if(fleet.navy && fleet.owner < transports.size())
			for(auto const& ship : fleet.units)
				transports[fleet.owner] += ship.type < catalog.unit_types.size() && catalog.unit_types[ship.type].kind == "transport"sv;
	const auto on_water = [&](uint16_t p) { return p < catalog.water_province.size() && catalog.water_province[p]; };
	for(auto const& army : catalog.armies)
		if(!army.navy && !army.units.empty() && army.owner < transports.size() && (on_water(army.location) || std::ranges::any_of(army.path, on_water)))
			transports[army.owner] -= int(army.units.size());
	// MERCATOR_AI_ARMY_DEBUG: once a year, each land army of a country at war (owner, location, regiments, men, state, the
	// owner's transports).
	static const bool army_debug = std::getenv("MERCATOR_AI_ARMY_DEBUG") != nullptr;
	if(army_debug && catalog.today % 365 < 31)
		for(auto const& army : catalog.armies) {
			if(army.navy || army.units.empty() || army.owner >= catalog.countries.size()) continue;
			if(!std::ranges::any_of(catalog.wars, [&](auto const& w) { return std::ranges::find(w.attackers, army.owner) != w.attackers.end() || std::ranges::find(w.defenders, army.owner) != w.defenders.end(); })) continue;
			std::fprintf(stderr, "ai army %s at %u (controller %s) regiments %zu men %.0f state %d transports %d day %d\n", catalog.countries[army.owner].tag.c_str(), unsigned(army.location < catalog.province_profiles.size() ? catalog.province_profiles[army.location].original_id : 0),
				army.location < catalog.controllers.size() && catalog.controllers[army.location] < catalog.countries.size() ? catalog.countries[catalog.controllers[army.location]].tag.c_str() : "-", army.units.size(), men(army), int(army.state),
				army.owner < transports.size() ? transports[army.owner] : 0, int(catalog.today));
		}
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto& army = catalog.armies[i];
		if(army.navy || army.units.empty() || army.rebel_faction || preview_human(catalog, army.owner, player) || army.state != preview_army::activity::idle) continue;
		const bool at_sea = army.location < catalog.water_province.size() && catalog.water_province[army.location];
		// A worn army (under half strength) waits in its own land to reinforce.
		if(men(army) < 500.0 * army.units.size() && army.location < catalog.controllers.size() && catalog.controllers[army.location] == army.owner)
			continue;
		if(std::ranges::any_of(catalog.sieges, [&](auto const& s) { return s.province == army.location && s.besieger == army.owner; })) continue;
		bool at_war = false;
		for(auto const& war : catalog.wars)
			at_war = at_war || std::ranges::find(war.attackers, army.owner) != war.attackers.end() ||
				std::ranges::find(war.defenders, army.owner) != war.defenders.end();
		// At peace (a stand-in for EU4's peacetime army planner, FUN_14014acc0, not ported): with rebels rising in the country
		// its armies hunt them and retake what they hold, in its own provinces only; otherwise an army outside the country's
		// land marches back to its nearest province.
		const bool rebels = army.owner < catalog.rebel_target.size() && catalog.rebel_target[army.owner];
		const auto owned = [&](uint16_t p) { return p < catalog.owners.size() && catalog.owners[p] == army.owner; };
		if(!at_war && !rebels && (owned(army.location) || at_sea)) continue;
		const auto allowed = [&](uint16_t p) { return at_war || owned(p); };
		double strength = men(army);
		// Rebels first, at war or at peace: the country's land armies together are weighed against them, and they converge on
		// the nearest rebel army of the country's own factions (wherever it stands), then on the provinces REB holds of it.
		const auto own_rebels = [&](preview_army const& other) {
			return other.rebel_faction && std::ranges::any_of(catalog.rebel_factions, [&](auto const& f) { return f.id == other.rebel_faction && f.country == army.owner; });
		};
		double total = 0;
		if(rebels) for(auto const& other : catalog.armies) if(other.owner == army.owner && !other.navy && !other.rebel_faction) total += men(other);
		// One shortest-path search from the army over land, by steps, out to `reach`.
		std::vector<uint16_t> steps(catalog.neighbors.size(), UINT16_MAX);
		std::vector<uint16_t> frontier{army.location};
		steps[army.location] = 0;
		for(size_t depth = 0; depth < reach && !frontier.empty(); ++depth) {
			std::vector<uint16_t> next;
			for(const auto p : frontier)
				for(const auto q : catalog.neighbors[p])
					if(steps[q] == UINT16_MAX && !catalog.impassable[q] && !catalog.water_province[q]) { steps[q] = uint16_t(depth + 1); next.push_back(q); }
			frontier = std::move(next);
		}
		uint16_t target = 0;
		unsigned best = UINT16_MAX;
		if(!at_war && !rebels) {
			for(size_t p = 1; p < steps.size(); ++p)
				if(steps[p] < best && owned(uint16_t(p))) { best = steps[p]; target = uint16_t(p); }
			if(target) preview_order_move(catalog, unsigned(i), target, map_size);
			continue;
		}
		if(rebels) {
			double foe = 0;
			for(auto const& other : catalog.armies)
				if(!other.navy && !other.units.empty() && other.location < steps.size() && steps[other.location] < best && own_rebels(other) && men(other) < total)
					{ best = steps[other.location]; target = other.location; foe = men(other); }
			// Too weak alone: join the country's largest idle land army first (idle armies in one province merge), or, being
			// the largest, wait for the others.
			if(target && strength <= foe) {
				size_t largest = SIZE_MAX;
				for(size_t j = 0; j < catalog.armies.size(); ++j) {
					auto const& other = catalog.armies[j];
					if(j == i || other.owner != army.owner || other.navy || other.units.empty() || other.rebel_faction || other.state != preview_army::activity::idle) continue;
					if(other.location < catalog.water_province.size() && catalog.water_province[other.location]) continue;
					if(other.location >= steps.size() || steps[other.location] == UINT16_MAX) continue; // over land only
					if(largest == SIZE_MAX || men(other) > men(catalog.armies[largest])) largest = j;
				}
				if(largest != SIZE_MAX && men(catalog.armies[largest]) >= strength) {
					if(catalog.armies[largest].location != army.location) preview_order_move(catalog, unsigned(i), catalog.armies[largest].location, map_size);
					continue;
				}
				if(largest != SIZE_MAX) continue;
			}
			if(!target)
				for(size_t p = 1; p < catalog.controllers.size() && p < steps.size(); ++p)
					if(steps[p] < best && steps[p] && owned(uint16_t(p)) && catalog.controllers[p] && catalog.controllers[p] == catalog.rebel_country) { best = steps[p]; target = uint16_t(p); }
			if(target == army.location) target = 0; // a battle there starts in preview_rebels_day
			if(target) {
				if(static const bool trace = std::getenv("MERCATOR_TRACE_REBELS") != nullptr; trace)
					std::fprintf(stderr, "rebels hunt day=%d %s at %u target %u\n", int(catalog.today), catalog.countries[army.owner].tag.c_str(), unsigned(army.location), unsigned(target));
				preview_order_move(catalog, unsigned(i), target, map_size);
				continue;
			}
			best = UINT16_MAX;
			if(!at_war) continue;
		}
		for(auto const& other : catalog.armies)
			if(!other.navy && !other.units.empty() && other.location < steps.size() && steps[other.location] < best && allowed(other.location) &&
					preview_armies_hostile(catalog, army.owner, other.owner) && men(other) < strength) { best = steps[other.location]; target = other.location; }
		// Siege targets next to a stronger enemy army are skipped.
		const auto threatened = [&](uint16_t p) {
			for(auto const& other : catalog.armies) {
				if(other.navy || other.units.empty() || !preview_armies_hostile(catalog, army.owner, other.owner) || men(other) <= strength) continue;
				if(other.location == p || std::ranges::find(catalog.neighbors[p], other.location) != catalog.neighbors[p].end()) return true;
			}
			return false;
		};
		if(!target)
			for(size_t p = 1; p < catalog.controllers.size() && p < steps.size(); ++p)
				if(steps[p] < best && steps[p] && catalog.controllers[p] && allowed(uint16_t(p)) && preview_armies_hostile(catalog, army.owner, catalog.controllers[p]) &&
						!threatened(uint16_t(p))) {
					best = steps[p];
					target = uint16_t(p);
				}
		// No enemy within reach over land: the regiments its country's free transports can carry (one per regiment) cross
		// the sea to the nearest enemy-held land, a stack larger than that sending a detachment of that many (its last
		// regiments) and keeping the rest (EU4's army path search through transports, FUN_14014cc10, and its army planner
		// FUN_14014acc0 are not ported: the fleets do not move and the crossing takes land speed; EU4's study save of 1450
		// has stacks larger than their country's transports, e.g. 14 regiments with 10 transports).
		bool embark = false;
		const int free_transports = army.owner < transports.size() ? transports[army.owner] : 0;
		const size_t send = at_sea ? army.units.size() : std::min(army.units.size(), size_t(std::max(free_transports, 0)));
		if(!target && send > 0) {
			if(send < army.units.size()) {
				strength = 0;
				for(size_t u = army.units.size() - send; u < army.units.size(); ++u) strength += army.units[u].strength * 1000.0;
			}
			std::vector<uint16_t> sea_steps(catalog.neighbors.size(), UINT16_MAX);
			std::vector<uint16_t> open{army.location};
			sea_steps[army.location] = 0;
			for(size_t depth = 0; depth < 4 * reach && !open.empty() && !target; ++depth) {
				std::vector<uint16_t> next;
				for(const auto p : open)
					for(const auto q : catalog.neighbors[p]) {
						if(sea_steps[q] != UINT16_MAX || catalog.impassable[q]) continue;
						sea_steps[q] = uint16_t(depth + 1);
						if(!catalog.water_province[q] && q < catalog.controllers.size() && catalog.controllers[q] && allowed(q) && preview_armies_hostile(catalog, army.owner, catalog.controllers[q]) &&
								!threatened(q) && (!target || q < target)) target = q;
						next.push_back(q);
					}
				open = std::move(next);
			}
			embark = target != 0;
		}
		// A detachment leaves only along a path (else it would merge back the next day), and takes an emptied army's slot
		// when there is one (emptied and dead armies stay in the list).
		if(embark && !at_sea && send < army.units.size() && preview_find_path(catalog, army.location, target, false, map_size, true).empty()) embark = false, target = 0;
		if(embark && !at_sea && send < army.units.size()) {
			preview_army detachment;
			detachment.owner = army.owner;
			detachment.location = army.location;
			detachment.name = army.name;
			detachment.units.assign(army.units.end() - std::ptrdiff_t(send), army.units.end());
			army.units.resize(army.units.size() - send);
			transports[detachment.owner] -= int(send);
			size_t slot = catalog.armies.size();
			for(size_t j = 0; j < catalog.armies.size(); ++j)
				if(catalog.armies[j].units.empty() && catalog.armies[j].state == preview_army::activity::idle && catalog.armies[j].battle == UINT_MAX &&
						!std::ranges::any_of(catalog.battles, [&](auto const& b) {
							return std::ranges::find(b.attacker.armies, unsigned(j)) != b.attacker.armies.end() || std::ranges::find(b.defender.armies, unsigned(j)) != b.defender.armies.end();
						})) { slot = j; break; }
			if(slot == catalog.armies.size()) catalog.armies.push_back(std::move(detachment)); // `army` is not used after this
			else catalog.armies[slot] = std::move(detachment);
			preview_order_move(catalog, unsigned(slot), target, map_size, nullptr, true);
			continue;
		}
		if(embark && !at_sea && army.owner < transports.size()) transports[army.owner] -= int(army.units.size());
		if(target) preview_order_move(catalog, unsigned(i), target, map_size, nullptr, embark);
	}
}

// One day: armies on the move advance (entering a province when their step completes) and a hostile army entering a
// province with enemies starts a battle there; then battles fight.
inline void preview_advance_military_day(preview_catalog& catalog, std::mt19937& dice, glm::vec2 map_size,
		preview_military_sim_rules const* rules_override = nullptr) {
	auto const& rules = rules_override ? *rules_override : catalog.sim_rules;
	catalog.map_size = map_size;
	// Foreign armies seen in each province today (the province history FUN_140197670 reads back 100 days).
	if(catalog.province_foreign_army.size() != catalog.owners.size()) catalog.province_foreign_army.assign(catalog.owners.size(), {0u, 0u});
	for(auto const& army : catalog.armies)
		if(army.location < catalog.owners.size() && catalog.owners[army.location] && catalog.owners[army.location] != army.owner)
			catalog.province_foreign_army[army.location] = {uint32_t(catalog.today), army.owner};
	// Attached units (preview_can_attach): followers whose leader is gone, or who retreat, are released.
	std::vector<std::pair<unsigned, unsigned>> followers; // (follower, leader)
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto& f = catalog.armies[i];
		if(f.attached_to == UINT_MAX) continue;
		auto const* leader = f.attached_to < catalog.armies.size() ? &catalog.armies[f.attached_to] : nullptr;
		if(!leader || leader->units.empty() || f.units.empty() || leader->navy != f.navy || leader->attached_to != UINT_MAX ||
				f.state == preview_army::activity::retreating || (f.state != preview_army::activity::fighting && leader->location != f.location)) {
			f.attached_to = UINT_MAX;
			continue;
		}
		followers.emplace_back(unsigned(i), f.attached_to);
	}
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto& army = catalog.armies[i];
		if(army.attached_to != UINT_MAX) continue; // moved with its leader
		if(army.state != preview_army::activity::moving && army.state != preview_army::activity::retreating) continue;
		if(army.path.empty()) { army.state = preview_army::activity::idle; continue; }
		if(army.progress == 0.f) preview_force_march_charge(catalog, army); // each step's start (FUN_140d59df0)
		double speed = preview_army_speed_factor(catalog, army, rules);
		for(auto const& [f, l] : followers) if(l == i) speed = std::min(speed, preview_army_speed_factor(catalog, catalog.armies[f], rules));
		army.progress += float(speed);
		if(army.progress < army.travel_days) continue;
		army.location = army.path.front();
		for(auto const& [f, l] : followers) if(l == i && catalog.armies[f].state != preview_army::activity::fighting) catalog.armies[f].location = army.location;
		army.path.erase(army.path.begin());
		army.progress = 0;
		const bool retreating = army.state == preview_army::activity::retreating;
		if(army.path.empty()) army.state = preview_army::activity::idle;
		else army.travel_days = preview_step_days(catalog, army.location, army.path.front(), map_size, &rules);
		if(retreating) continue;
		// Enemies here (armies meet armies, fleets meet fleets): battle.
		std::vector<unsigned> enemies;
		for(size_t j = 0; j < catalog.armies.size(); ++j) {
			auto const& other = catalog.armies[j];
			if(j != i && other.navy == army.navy && !other.units.empty() && other.location == army.location && other.state != preview_army::activity::retreating &&
					preview_armies_hostile(catalog, army.owner, other.owner)) enemies.push_back(unsigned(j));
		}
		if(enemies.empty()) continue;
		// A battle already fought here takes the arrival in as a reinforcement on the side opposite its enemies, rather than
		// a second battle over the same armies (Harbor #238: SWE then NOR reached GOT's army in one day; the second battle
		// took the defender's battle index from the first).
		{
			const auto ongoing = std::ranges::find_if(catalog.battles, [&](auto const& existing) {
				return !existing.over && existing.province == army.location && existing.naval == army.navy; });
			if(ongoing != catalog.battles.end()) {
				const auto hostile = [&](preview_catalog::battle_side const& side) {
					return std::ranges::any_of(side.armies, [&](unsigned a) { return a < catalog.armies.size() && preview_armies_hostile(catalog, army.owner, catalog.armies[a].owner); }); };
				auto* side = hostile(ongoing->defender) ? &ongoing->attacker : hostile(ongoing->attacker) ? &ongoing->defender : nullptr;
				if(!side) continue;
				const unsigned index = unsigned(ongoing - catalog.battles.begin());
				std::vector<unsigned> joining{unsigned(i)};
				for(auto const& [f, l] : followers)
					if(l == i && catalog.armies[f].state != preview_army::activity::fighting && catalog.armies[f].location == army.location) joining.push_back(f);
				for(const auto a : joining) {
					if(std::ranges::find(side->armies, a) == side->armies.end()) side->armies.push_back(a);
					catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear();
				}
				continue;
			}
		}
		preview_catalog::battle b;
		b.province = army.location;
		b.naval = army.navy;
		b.attacker.armies.push_back(unsigned(i));
		for(auto const& [f, l] : followers)
			if(l == i && catalog.armies[f].state != preview_army::activity::fighting && catalog.armies[f].location == army.location) b.attacker.armies.push_back(f);
		b.defender.armies = enemies;
		const unsigned index = unsigned(catalog.battles.size());
		for(const auto a : b.attacker.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
		for(const auto a : b.defender.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
		catalog.battles.push_back(std::move(b));
	}
	// Followers keep their leader's march.
	for(auto const& [f, l] : followers) {
		auto& follower = catalog.armies[f];
		auto const& leader = catalog.armies[l];
		if(follower.state == preview_army::activity::fighting || leader.state == preview_army::activity::fighting || follower.location != leader.location) continue;
		follower.path = leader.path;
		follower.progress = leader.progress;
		follower.travel_days = leader.travel_days;
		follower.state = leader.state == preview_army::activity::retreating ? preview_army::activity::moving : leader.state;
	}
	preview_advance_battles(catalog, dice, rules);
	preview_advance_recruitment(catalog);
}
}
}
