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
inline int preview_ruler_death_chance(preview_country const& c, int age) {
	const int factor = age > 90 ? 1000 : age > 80 ? 300 : age > 70 ? 50 : age > 60 ? 10 : age > 50 ? 4 : age > 40 ? 2 : 1;
	const long long base = 4LL * factor * 1000;
	const int lifespan = int(std::lround(preview_country_modifier(c, "monarch_lifespan") * 1000));
	const int scale = std::max(1000 - lifespan, 100);
	return int(base * scale / 1000 / 1000);
}
// The heir's daily death roll (FUN_140308420): HEIR_DEATH (1) x the age factor (under 20: 0, 20-30: 1, 31-50: 2,
// 51-60: 4, 61-70: 10, 71-80: 50, 81-90: 300, 91+: 1000) out of 91250 (365 x 250). No lifespan modifier applies.
inline int preview_heir_death_chance(int age) {
	return age > 90 ? 1000 : age > 80 ? 300 : age > 70 ? 50 : age > 60 ? 10 : age > 50 ? 4 : age > 30 ? 2 : age >= 20 ? 1 : 0;
}
// The heir-birth chance out of 182500 a day (FUN_140308570): BASE_HEIR_BIRTH (120) / the fertility divisor, x
// (1 + heir_chance). The divisor goes by the years since the ruler's inauguration (not the ruler's age) and is tested
// in the game's order: a male ruler gets MALE_FERTILITY_GOOD_DIVISOR (2) from GOOD_THRESHOLD (30) years on, else
// OK_DIVISOR (4) from OK_THRESHOLD (40), else BAD_DIVISOR (10) from BAD_THRESHOLD (50), else 1; since the good
// threshold is the lowest, the later tests never apply: 1 before 30 years, 2 after. A female ruler likewise gets 2 from
// 20 years on (thresholds 20 / 30 / 40, divisors 2 / 4 / 1000). heir_chance of 2 or more makes the birth certain.
inline int preview_heir_birth_chance(preview_catalog const& catalog, preview_country const& c) {
	const int years = preview_years_since(catalog, c.ruler_inauguration);
	int divisor = 1;
	if(!c.ruler_female) divisor = years >= 30 ? 2 : years >= 40 ? 4 : years >= 50 ? 10 : 1;
	else divisor = years >= 20 ? 2 : years >= 30 ? 4 : years >= 40 ? 1000 : 1;
	const long long modifier = std::lround(preview_country_modifier(c, "heir_chance") * 1000);
	if(modifier >= 2000) return INT_MAX;
	const long long chance = (120 / divisor) * 1000LL * (modifier + 1000) / 1000;
	return int(chance / 1000);
}

// A new heir (FUN_14030d200 -> FUN_140a54670): born `age` years ago (0 for a birth), of the ruler's dynasty.
// - Skills (FUN_140a4b6a0): base = MONARCH_MIN_SKILL (0) + floor(monarch_admin/diplomatic/military_power); below
//   MONARCH_MAX_SKILL (6) it gains rand % (span/2 + 1) + rand % (span - span/2 + 1), span = 6 - base; then 0..6.
//   (A +0/1 bonus for some governments and two unidentified country flags is not ported.)
// - Name and sex (FUN_140a55cf0 -> FUN_140da9880): a weighted draw from the country's monarch_names, male names at
//   their weight and female names (negative weights) at |weight| x (1 + female_advisor_chance), the modifier the game
//   reads here (index 0x75). Without names the heir is "-" (the culture's name lists are not loaded).
// - Claim (FUN_140a54bc0): rand % 1000 / 1000 x the range, + half the legitimacy, clamped to 0..MAX_HEIR_CLAIM (100).
//   With Leviathan the range grows with the heir's age from NEW_HEIR_CLAIM_MAX_LEVIATHAN (25) to NEW_HEIR_CLAIM_MAX
//   (75) at NEW_HEIR_PEAK_LEGITIMACY_CHANCE_AGE (15) and starts at range - 25; without it the range is 75.
//   A replacement heir whose predecessor had a claim (`claim_from` > 0) takes claim_from x new age / old age - 1.
inline void preview_create_heir(preview_catalog& catalog, unsigned country, int age, std::mt19937& dice, double claim_from = 0, int old_age = 0) {
	auto& c = catalog.countries[country];
	std::array<int, 3> skills{};
	static constexpr std::array<char const*, 3> bonus_keys{"monarch_admin_power", "monarch_diplomatic_power", "monarch_military_power"};
	for(size_t k = 0; k < 3; ++k) {
		int skill = std::max(0, int(preview_country_modifier(c, bonus_keys[k])));
		if(skill < 6) {
			const int span = 6 - skill, half = span / 2;
			skill += preview_random(dice) % (half + 1) + preview_random(dice) % (span - half + 1);
		}
		skills[k] = std::clamp(skill, 0, 6);
	}
	std::wstring name = L"-";
	bool female = false;
	{
		const long long female_weight = 1000 + std::lround(preview_country_modifier(c, "female_advisor_chance") * 1000);
		long long total = 0;
		for(auto const& [n, w] : c.monarch_names) total += w >= 0 ? 1000LL * w : std::max(0LL, female_weight) * -w;
		if(total > 0) {
			long long pick = std::uniform_int_distribution<long long>(0, total - 1)(dice);
			for(auto const& [n, w] : c.monarch_names) {
				pick -= w >= 0 ? 1000LL * w : std::max(0LL, female_weight) * -w;
				if(pick < 0) { name = n; female = w < 0; break; }
			}
		}
	}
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
	c.heir_dynasty = c.ruler_dynasty;
	c.heir_skills = skills;
	c.heir_birth = int(catalog.today) - age * 365;
	c.heir_age = age;
	c.heir_female = female;
	c.heir_claim = std::clamp(claim, 0.0, 100.0);
}

// One day of succession for every country with a ruler.
inline void preview_advance_rulers(preview_catalog& catalog, std::mt19937& dice) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || !c.gov_known) continue;
		// The ruler (FUN_14031c890). Only monarchies are succeeded here: a republic's or theocracy's election is not ported.
		if(!c.ruler.empty() && !c.regency && c.ruler_birth != INT_MIN && !preview_immortal(c.ruler_personalities)) {
			const int age = preview_years_since(catalog, c.ruler_birth);
			const bool dies = preview_random(dice) % 182500 < preview_ruler_death_chance(c, age);
			if(dies && c.gov_monarchy &&
					(c.ruler_inauguration == INT_MIN || int(catalog.today) >= c.ruler_inauguration + 365))
				preview_kill_ruler(catalog, id);
		}
		// The heir (FUN_140308570): governments with heirs that are not elective (the elective and harem branches are
		// not ported).
		if(!c.gov_heir || c.gov_elective) continue;
		if(c.heir.empty()) {
			if(c.ruler.empty() || c.regency || !c.gov_monarchy || c.gov_harem) continue;
			const int chance = preview_heir_birth_chance(catalog, c);
			if(chance == INT_MAX || preview_random(dice) % 182500 < chance) preview_create_heir(catalog, id, 0, dice);
		} else if(c.heir_birth != INT_MIN) {
			const int age = preview_years_since(catalog, c.heir_birth);
			if(preview_random(dice) % 91250 >= preview_heir_death_chance(age)) continue;
			// The heir dies (FUN_140309720). Without a harem: rand % 100 x (1 + heir_chance), rounded, above
			// NEW_HEIR_CHANCE_THRESHOLD (66) brings a replacement aged rand % (the dead heir's age) years.
			const double old_claim = c.heir_claim;
			c.heir.clear();
			c.heir_birth = INT_MIN;
			c.heir_claim = 0;
			if(c.gov_harem) continue;
			const double roll = std::round((preview_random(dice) % 100) * (1.0 + preview_country_modifier(c, "heir_chance")));
			if(roll > 66) {
				const int new_age = age > 0 ? preview_random(dice) % age : 0;
				preview_create_heir(catalog, id, new_age, dice, old_claim >= 0.001 ? old_claim : 0, age);
			}
		}
	}
}
}
}
