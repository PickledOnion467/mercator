#pragma once
// Natural ruler death, heir death and heir birth, rolled every day for every country by the country day update
// (eu4.exe FUN_1402ee280, through FUN_14031a2d0 -> FUN_14031c890 for the ruler and FUN_140308570 "UpdateHeir").
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <climits>
#include <cmath>
#include <random>

namespace extension {
namespace {
// The year number of a day relative to the start (FUN_1400cfd70: floor(days / 365) on the game's 365-day calendar).
// An unknown day (INT_MIN) is the game's default date 1.1.1, year 1.
inline int preview_year_number(preview_catalog const& catalog, int day) {
	if(day == INT_MIN) return 1;
	const int days = catalog.start_days + day;
	return days >= 0 ? days / 365 : -((-days + 364) / 365);
}
inline int preview_years_since(preview_catalog const& catalog, int day) {
	return preview_year_number(catalog, int(catalog.today)) - preview_year_number(catalog, day);
}
inline int preview_random(std::mt19937& dice) { return std::uniform_int_distribution<int>(0, INT_MAX)(dice); }
inline bool preview_immortal(std::vector<std::string> const& personalities) {
	return std::ranges::find(personalities, std::string("immortal_personality")) != personalities.end();
}

// The ruler's daily death roll (FUN_14031c890). Per day the chance is N / 182500 (182500 = 365 x 500) with
// N = MONARCH_DEATH (4) x the age factor (age <= 40: 1, 41-50: 2, 51-60: 4, 61-70: 10, 71-80: 50, 81-90: 300, 91+: 1000)
// x max(1 - monarch_lifespan, MONARCH_DEATH_MIN_CHANCE_MODIFIER 0.1), in the game's thousandths. A ruler with the
// immortal personality never dies, and a death in the year after the inauguration is not applied.
inline int preview_ruler_death_chance(preview_catalog const& catalog, preview_country const& c, int age) {
	const int factor = age > 90 ? 1000 : age > 80 ? 300 : age > 70 ? 50 : age > 60 ? 10 : age > 50 ? 4 : age > 40 ? 2 : 1;
	const long long base = std::llround(catalog.defines.get("NCountry.MONARCH_DEATH", 4.0) * 1000.0) * factor;
	const int lifespan = int(std::lround(preview_country_modifier(c, "monarch_lifespan") * 1000));
	const int scale = std::max(1000 - lifespan, int(std::lround(catalog.defines.get("NCountry.MONARCH_DEATH_MIN_CHANCE_MODIFIER", 0.1) * 1000.0)));
	return int(base * scale / 1000 / 1000);
}
// The heir's daily death roll (FUN_140308420): HEIR_DEATH (1) x the age factor (under 20: 0, 20-30: 1, 31-50: 2,
// 51-60: 4, 61-70: 10, 71-80: 50, 81-90: 300, 91+: 1000) out of 91250 (365 x 250). No lifespan modifier applies.
inline int preview_heir_death_chance(preview_catalog const& catalog, int age) {
	const int factor = age > 90 ? 1000 : age > 80 ? 300 : age > 70 ? 50 : age > 60 ? 10 : age > 50 ? 4 : age > 30 ? 2 : age >= 20 ? 1 : 0;
	return int(std::lround(catalog.defines.get("NCountry.HEIR_DEATH", 1.0) * factor));
}
// The heir-birth chance out of 182500 a day (FUN_140308570): BASE_HEIR_BIRTH (120) / the fertility divisor, x
// (1 + heir_chance). The divisor goes by the years since the ruler's inauguration (not the ruler's age) and is tested
// in the game's order: a male ruler gets MALE_FERTILITY_GOOD_DIVISOR (2) from GOOD_THRESHOLD (30) years on, else
// OK_DIVISOR (4) from OK_THRESHOLD (40), else BAD_DIVISOR (10) from BAD_THRESHOLD (50), else 1; since the good
// threshold is the lowest, the later tests never apply: 1 before 30 years, 2 after. A female ruler likewise gets 2 from
// 20 years on (thresholds 20 / 30 / 40, divisors 2 / 4 / 1000). heir_chance of 2 or more makes the birth certain.
inline int preview_heir_birth_chance(preview_catalog const& catalog, preview_country const& c) {
	const int years = preview_years_since(catalog, c.ruler_inauguration);
	// Tested good, ok, bad in that order (the game's order), each from its threshold on.
	auto const& d = catalog.defines;
	const char* sex = c.ruler_female ? "FEMALE" : "MALE";
	const auto get = [&](char const* what, double fallback_male, double fallback_female) {
		return d.get(std::string("NCountry.") + sex + "_FERTILITY_" + what, c.ruler_female ? fallback_female : fallback_male);
	};
	int divisor = 1;
	if(years >= get("GOOD_THRESHOLD", 30, 20)) divisor = int(get("GOOD_DIVISOR", 2, 2));
	else if(years >= get("OK_THRESHOLD", 40, 30)) divisor = int(get("OK_DIVISOR", 4, 4));
	else if(years >= get("BAD_THRESHOLD", 50, 40)) divisor = int(get("BAD_DIVISOR", 10, 1000));
	divisor = std::max(1, divisor);
	const long long modifier = std::lround(preview_country_modifier(c, "heir_chance") * 1000);
	if(modifier >= 2000) return INT_MAX;
	const long long chance = (int(std::lround(catalog.defines.get("NCountry.BASE_HEIR_BIRTH", 120.0))) / divisor) * 1000LL * (modifier + 1000) / 1000;
	return int(chance / 1000);
}

// A new heir (FUN_14030d200 -> FUN_140a54670): born `age` years ago (0 for a birth), of the ruler's dynasty (below), with
// the generated skills and a name and sex drawn from monarch_names, both sexes (preview_generate_skills,
// preview_draw_monarch_name; without names the heir is "-").
// - Claim (FUN_140a54bc0): rand % 1000 / 1000 x the range, + half the legitimacy, clamped to 0..MAX_HEIR_CLAIM (100).
//   With Leviathan the range grows with the heir's age from NEW_HEIR_CLAIM_MAX_LEVIATHAN (25) to NEW_HEIR_CLAIM_MAX
//   (75) at NEW_HEIR_PEAK_LEGITIMACY_CHANCE_AGE (15) and starts at range - 25; without it the range is 75.
//   A replacement heir whose predecessor had a claim (`claim_from` > 0) takes claim_from x new age / old age - 1.
inline void preview_create_heir(preview_catalog& catalog, unsigned country, int age, std::mt19937& dice, double claim_from = 0, int old_age = 0) {
	auto& c = catalog.countries[country];
	const auto skills = preview_generate_skills(catalog, c, dice);
	std::wstring name = L"-";
	bool female = false;
	preview_draw_monarch_name(c, dice, false, name, female);
	double claim;
	if(claim_from > 0) {
		claim = old_age > 0 ? claim_from * age / old_age - 1.0 : (preview_random(dice) % 1000) * claim_from / 1000.0 - 1.0;
	} else {
		const bool leviathan = std::ranges::find(catalog.active_dlcs, std::string("Leviathan")) != catalog.active_dlcs.end();
		int range = 75, offset = 0;
		if(leviathan) {
			const int share = age < 15 ? int(double(age) / 15.0 * 1000.0 + 0.5) : 1000;
			range = int(75LL * share / 1000) + int((1000LL - share) * 25 / 1000);
			offset = range - 25;
		}
		claim = (preview_random(dice) % 1000) * range / 1000.0 + offset + c.legitimacy / 2.0;
	}
	c.heir = name;
	// The heir's dynasty (FUN_140a54670): the ruler's, when there is a ruler who is not a regent and has a dynasty;
	// otherwise preview_draw_dynasty.
	c.heir_dynasty = !c.ruler.empty() && !c.regency && !c.ruler_dynasty.empty() ? c.ruler_dynasty : preview_draw_dynasty(catalog, c, dice);
	c.heir_skills = skills;
	c.heir_birth = int(catalog.today) - age * 365;
	c.heir_age = age;
	c.heir_female = female;
	c.heir_claim = std::clamp(claim, 0.0, 100.0);
	preview_fire_on_action(catalog, "on_new_heir", country, &dice); // FUN_14030d200
}

// The term in years (FUN_14040bf10): the government's duration + election_cycle, rounded half away from zero.
inline int preview_term_years(preview_country const& c) {
	const double cycle = preview_country_modifier(c, "election_cycle");
	return c.gov_term_years + int(cycle < 0 ? -std::floor(-cycle + 0.5) : std::floor(cycle + 0.5));
}

// One day of succession for every country with a ruler.
inline void preview_advance_rulers(preview_catalog& catalog, std::mt19937& dice) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || !c.gov_known) continue;
		// A personal-union junior has no rolls of its own (FUN_14031c890 and UpdateHeir return early for it): it shares
		// the senior's ruler, heir and consort, and the senior's successions run for it (preview_fire_succession).
		const auto junior = [&](preview_country const& k) {
			return k.subject_type == "personal_union" && k.overlord && k.overlord < catalog.countries.size() && catalog.countries[k.overlord].owned;
		};
		if(junior(c)) continue;
		// A monarchy's ruler without a dynasty gets one (FUN_1402ee280, before the heir update): preview_draw_dynasty.
		if(c.gov_monarchy && !c.ruler.empty() && c.ruler_dynasty.empty()) c.ruler_dynasty = preview_draw_dynasty(catalog, c, dice);
		// The ruler (FUN_14031c890), every government; succession in preview_kill_ruler.
		bool died = false;
		if(!c.ruler.empty() && !c.regency && c.ruler_birth != INT_MIN && !preview_immortal(c.ruler_personalities)) {
			const int age = preview_years_since(catalog, c.ruler_birth);
			// Comparison runs that replay the save's deaths still draw the roll (keeping the dice stream) but ignore it.
			const bool dies = preview_random(dice) % 182500 < preview_ruler_death_chance(catalog, c, age) && !catalog.replay_deaths;
			if(dies && (c.ruler_inauguration == INT_MIN || int(catalog.today) >= c.ruler_inauguration + 365)) {
				preview_kill_ruler(catalog, id, &dice);
				died = true;
			}
		}
		// Elections (FUN_14031a2d0). After a death there is an election (on_death_election) for has_term_election, for
		// the engine's election_on_death (no vanilla reform sets it; the reforms' election_on_death is a custom
		// attribute) and, with the DLC flag at 0x14233fed4 (Res Publica: FUN_140cc6140 sets it from the DLC mask bit 0x4),
		// for a dictatorship with republican tradition of DICTATORSHIP_TRADITION_FOR_REPUBLIC (50) or more. Otherwise
		// has_term_election holds one when the last election is the term (preview_term_years) years ago
		// (on_new_term_election). Either way the last election becomes today. Not ported: a DLC-gated government value
		// that holds term elections back (FUN_1403d84e0, with a country counter at 0x2278).
		const bool res_publica = std::ranges::find(catalog.active_dlcs, std::string("Res Publica")) != catalog.active_dlcs.end();
		if(died && (c.gov_term_election || (res_publica && c.gov_dictatorship && c.republican_tradition >= catalog.defines.get("NCountry.DICTATORSHIP_TRADITION_FOR_REPUBLIC", 50.0)))) {
			c.last_election = int(catalog.today);
			preview_fire_on_action(catalog, "on_death_election", id, &dice);
		} else if(c.gov_term_election && !died && c.last_election + preview_term_years(c) * 365 <= int(catalog.today)) {
			c.last_election = int(catalog.today);
			preview_fire_on_action(catalog, "on_new_term_election", id, &dice);
		}
		// A consort regent with no heir left takes power (FUN_14031a2d0, the CONSORT_REGENT_TAKEOVER message): the regency
		// ends and legitimacy changes by CONSORT_TAKEOVER_LEGITIMACY_HIT (-25).
		if(c.regency && c.consort_regent && c.heir.empty() && !c.ruler.empty()) {
			c.regency = false;
			c.consort_regent = false;
			c.legitimacy = std::clamp(c.legitimacy + catalog.defines.get("NCountry.CONSORT_TAKEOVER_LEGITIMACY_HIT", -25.0), 0.0, 100.0);
		}
		// A regency ends when the heir comes of age (AGE_OF_ADULTHOOD 15; the code that ends it is not traced).
		if(c.regency && !c.heir.empty() && c.heir_birth != INT_MIN && preview_years_since(catalog, c.heir_birth) >= catalog.defines.get("NCountry.AGE_OF_ADULTHOOD", 15.0))
			preview_crown_heir(catalog, id, &dice);
		// The heir (FUN_140308570): governments with heirs that are not elective (the elective and harem branches are
		// not ported).
		if(!c.gov_heir || c.gov_elective) continue;
		if(c.heir.empty()) {
			if(c.ruler.empty() || c.regency || !c.gov_monarchy || c.gov_harem) continue;
			const int chance = preview_heir_birth_chance(catalog, c);
			if(chance == INT_MAX || preview_random(dice) % 182500 < chance) preview_create_heir(catalog, id, 0, dice);
		} else if(c.heir_birth != INT_MIN) {
			const int age = preview_years_since(catalog, c.heir_birth);
			if(preview_random(dice) % 91250 >= preview_heir_death_chance(catalog, age)) continue;
			// The heir dies (FUN_140309720). Without a harem: rand % 100 x (1 + heir_chance), rounded, above
			// NEW_HEIR_CHANCE_THRESHOLD (66) brings a replacement aged rand % (the dead heir's age) years.
			const double old_claim = c.heir_claim;
			c.heir.clear();
			c.heir_birth = INT_MIN;
			c.heir_claim = 0;
			preview_fire_on_action(catalog, "on_heir_death", id, &dice);
			const double roll = c.gov_harem ? 0.0 : std::round((preview_random(dice) % 100) * (1.0 + preview_country_modifier(c, "heir_chance")));
			if(roll > catalog.defines.get("NCountry.NEW_HEIR_CHANCE_THRESHOLD", 66.0)) {
				const int new_age = age > 0 ? preview_random(dice) % age : 0;
				preview_create_heir(catalog, id, new_age, dice, old_claim >= 0.001 ? old_claim : 0, age);
			}
			// No replacement during a regency: the regency ends in a succession (FUN_14031c890 forced), a new monarch.
			if(c.heir.empty() && c.regency && c.ruler.empty() && !c.gov_harem) preview_new_monarch(catalog, id, dice);
		}
	}
	// The juniors' shared ruler, heir and consort, after the seniors' updates of the day.
	for(auto& c : catalog.countries)
		if(c.owned && c.subject_type == "personal_union" && c.overlord && c.overlord < catalog.countries.size() && catalog.countries[c.overlord].owned)
			preview_copy_ruler(catalog.countries[c.overlord], c);
}
// Leader death, rolled every day for every leader by the country day update (eu4.exe FUN_1402ee280 "Updating leaders",
// the roll FUN_140868e80):
//  - working years = this year - the activation year (roster recruited); under 5 there is no roll;
//  - the chance is max(0, (years - 20) / NMilitary.LEADER_WORK_YEARS_DEATH_FACTOR) + 1, plus 1 while leading a unit or
//    6 instead while that unit is in battle;
//  - the leader dies when random % 18250 < chance (18250 = 365 x 50, per day). The dead leader is removed
//    (FUN_1402f0e30): its army loses its general, and its registry entry keeps today as its death.
// Not ported: a ruler, heir or consort leader's age term (LEADER_AGE_DEATH_FACTOR) and flags (Mercator has none),
// and the exe's exemption list (+0x80 of the country's list, which skips the +1).
// The roll's number is Mercator's (a hash of the day, country, leader and seed), not the exe's global dice, so the
// other streams are untouched.
// History leaders also die on their recorded death_date. EU4 keeps it on each leader in saves (death_date beside
// activation); the exe's check is not located.
inline uint64_t preview_leader_hash(uint64_t x) {
	x += 0x9e3779b97f4a7c15ull;
	x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
	x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
	return x ^ (x >> 31);
}
inline void preview_advance_leaders(preview_catalog& catalog) {
	const int now = catalog.start_days + int(catalog.today);
	const int year = now >= 0 ? now / 365 : -((-now + 364) / 365);
	const int factor = std::max(1, int(catalog.defines.get("NMilitary.LEADER_WORK_YEARS_DEATH_FACTOR", 2.0)));
	const auto retire = [&](size_t country, size_t index) {
		const uint8_t person = catalog.management[country].roster[index].person;
		catalog.management[country].roster[index].death = now;
		for(auto& army : catalog.armies)
			if(army.owner == country && army.leader == int(index)) { army.general.clear(); army.general_pips = {}; army.leader = -1; }
		// A ruler or heir leading as general dies with the general (preview_convert_monarch_to_general): the ruler's death
		// succeeds as a natural one (with dice from the leader hash), the heir is gone.
		if(person == 1) {
			std::mt19937 succession(uint32_t(preview_leader_hash(uint64_t(uint32_t(now)) << 32 ^ uint64_t(country) << 8 ^ 0x5eu) + preview_seed_salt));
			preview_kill_ruler(catalog, unsigned(country), &succession);
		} else if(person == 2) {
			auto& c = catalog.countries[country];
			catalog.management[country].roster[index].person = 0;
			c.heir.clear(); c.heir_birth = INT_MIN; c.heir_claim = 0; c.heir_personalities.clear();
		}
	};
	for(size_t id = 1; id < catalog.countries.size() && id < catalog.management.size(); ++id) {
		if(!catalog.countries[id].owned) continue;
		auto& roster = catalog.management[id].roster;
		for(size_t l = 0; l < roster.size(); ++l) {
			auto const& entry = roster[l];
			if(entry.death < now) continue;
			if(entry.death == now) { retire(id, l); continue; } // the recorded death date
			const int since = entry.recruited >= 0 ? entry.recruited / 365 : -((-entry.recruited + 364) / 365);
			const int years = year - since;
			if(years < 5) continue;
			const int base = std::max(0, (years - 20) / factor) + 1;
			const int roll = int(preview_leader_hash((uint64_t(uint32_t(now)) << 32 ^ uint64_t(id) << 16 ^ l) + preview_seed_salt) % 0x7fffffffu) % 18250;
			if(roll >= base + 6) continue; // leading a unit in battle adds at most 6
			int chance = base;
			if(const size_t army = preview_leader_army(catalog, unsigned(id), int(l)); army != SIZE_MAX)
				chance += catalog.armies[army].battle != UINT_MAX || catalog.armies[army].state == preview_army::activity::fighting ? 6 : 1;
			if(roll < chance) retire(id, l);
		}
	}
}
}
}
