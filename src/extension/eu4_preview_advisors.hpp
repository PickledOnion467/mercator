#pragma once
// Advisors: types (common/advisortypes), the pool, hiring and firing, salary (eu4.exe FUN_1401ac650) and the monarch power
// they give (FUN_14037f5f0: the employed advisor of a category adds its skill to that category's monthly power).
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <cmath>

namespace extension {
namespace {
inline preview_catalog::advisor_type const* preview_advisor_type(preview_catalog const& catalog, std::string_view key) {
	for(auto const& t : catalog.advisor_types) if(t.key == key) return &t;
	return nullptr;
}
// Monthly salary: skill^2 x ADVISOR_COST (1) x (1 + ADVISOR_COST_INCREASE_PER_YEAR 0.005 per year since 1444)
// x max(0, 1 + advisor_cost + adm/dip/mil_advisor_cost + same_culture_advisor_cost (advisor of the ruler's culture; the
// primary culture here) + same_religion_advisor_cost (of the ruler's religion; the state religion here)), x 0.5 for an
// advisor scripted with discount = yes (SCRIPTED_ADVISOR_DISCOUNT).
inline double preview_advisor_salary(preview_catalog const& catalog, preview_country const& c, preview_country::advisor const& a, int year) {
	static constexpr std::array<char const*, 3> category{"adm_advisor_cost", "dip_advisor_cost", "mil_advisor_cost"};
	double modifiers = preview_country_modifier(c, "advisor_cost") + preview_country_modifier(c, category[std::min<size_t>(2, a.category)]);
	if(!a.culture.empty() && a.culture == c.culture_key) modifiers += preview_country_modifier(c, "same_culture_advisor_cost");
	if(!a.religion.empty() && a.religion == c.religion_key) modifiers += preview_country_modifier(c, "same_religion_advisor_cost");
	const double base = double(a.skill * a.skill) * (1.0 + 0.005 * double(std::max(0, year - 1444)));
	(void)catalog;
	return base * std::max(0.0, 1.0 + modifiers) * (a.discount ? 0.5 : 1.0);
}
// Hiring: an advisor from the pool takes its category's seat (replacing the one there); its type's modifiers apply.
inline void preview_apply_advisor(preview_catalog const& catalog, preview_country& c, preview_country::advisor const& a, double sign) {
	if(const auto* t = preview_advisor_type(catalog, a.type))
		for(auto const& [key, value] : t->modifiers) c.start_modifiers[key] += sign * value;
}
inline void preview_fire_advisor(preview_catalog const& catalog, preview_country& c, size_t category) {
	if(category > 2 || !c.advisors[category]) return;
	preview_apply_advisor(catalog, c, *c.advisors[category], -1.0);
	c.advisors[category].reset();
}
inline bool preview_hire_advisor(preview_catalog const& catalog, preview_country& c, size_t pool_index, uint16_t today) {
	if(pool_index >= c.advisor_pool.size()) return false;
	auto a = c.advisor_pool[pool_index];
	c.advisor_pool.erase(c.advisor_pool.begin() + std::ptrdiff_t(pool_index));
	preview_fire_advisor(catalog, c, a.category);
	a.hired = today;
	preview_apply_advisor(catalog, c, a, 1.0);
	c.advisors[a.category] = std::move(a);
	return true;
}
// Historical advisors (history/advisors) join their location owner's pool once their date has come, unless already dead;
// culture and religion default to the province's. Called at the start and monthly.
inline void preview_place_historical_advisors(preview_catalog& catalog, int today) {
	for(auto& h : catalog.historical_advisors) {
		if(h.placed || h.from > today || h.until <= today) continue;
		if(h.province >= catalog.owners.size() || !catalog.owners[h.province]) continue;
		h.placed = true;
		auto a = h.advisor;
		a.since = h.from;
		a.until = h.until;
		auto const& profile = catalog.province_profiles[h.province];
		if(a.culture.empty()) a.culture = profile.culture_key;
		if(a.religion.empty()) a.religion = profile.religion_key;
		catalog.countries[catalog.owners[h.province]].advisor_pool.push_back(std::move(a));
	}
}
// A country's monthly ledger as Mercator's monthly update pays it: income (taxation, production, trade) and expenses
// (advisors, state, interest, forts, missionaries, rooting out corruption, army, fleet). Events, loans and one-off costs
// are not part of it.
struct preview_ledger { double tax = 0, production = 0, gold = 0, trade = 0, advisors = 0, state = 0, interest = 0, forts = 0, missionaries = 0, root_out = 0, army = 0, fleet = 0;
	double income() const { return tax + production + gold + trade; }
	double expenses() const { return advisors + state + interest + forts + missionaries + root_out + army + fleet; } };
inline preview_ledger preview_monthly_ledger(preview_catalog const& catalog, unsigned id) {
	preview_ledger l;
	if(!id || id >= catalog.countries.size()) return l;
	auto const& c = catalog.countries[id];
	const int year = (catalog.start_days + catalog.today) / 365;
	l.tax = c.economy.monthly_tax;
	l.production = c.economy.monthly_production;
	l.gold = c.economy.monthly_gold;
	l.trade = id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0;
	for(auto const& a : c.advisors) if(a) l.advisors += preview_advisor_salary(catalog, c, *a, year);
	l.state = preview_state_upkeep(catalog, id, 5632.f, 0u);
	l.interest = preview_monthly_interest(c);
	l.forts = preview_fort_upkeep(catalog, id);
	for(auto const& m : catalog.missionaries) if(m.country == id) l.missionaries += preview_missionary_maintenance(catalog, id, m.province);
	l.root_out = preview_root_out_cost(catalog, id);
	l.army = preview_land_upkeep(catalog, id);
	l.fleet = preview_naval_upkeep(catalog, id);
	return l;
}
// Monthly: the employed advisors' salaries are paid from the treasury.
inline void preview_pay_advisors(preview_catalog& catalog, int year) {
	for(auto& c : catalog.countries)
		for(auto const& a : c.advisors)
			if(a) c.military.treasury -= preview_advisor_salary(catalog, c, *a, year);
}
// Advisors die (the advisor pool's monthly update FUN_1401b6650, which covers the employed too; FUN_1401ad370 is the
// same test): MINIMUM_ADVISOR_DURATION (10) years after the advisor's date, each update draws (years - 10) out of
// 12 x MINIMUM_ADVISOR_DURATION_CHANCE_VALUE (15) = 180; a death takes it from its seat (its modifiers go) or the pool.
// An advisor without a known date does not roll. A historical advisor also dies on the history's death date.
inline void preview_advisors_month(preview_catalog& catalog, int today, std::mt19937& dice) {
	std::uniform_int_distribution<int> roll(0, 179);
	const auto dies = [&](preview_country::advisor const& a) {
		if(today >= a.until) return true; // the history's death date
		if(a.since == INT_MIN) return false;
		const int years = (today - a.since) / 365 - 10;
		return years > 0 && roll(dice) < years;
	};
	for(auto& c : catalog.countries) {
		std::erase_if(c.advisor_pool, dies);
		for(size_t seat = 0; seat < c.advisors.size(); ++seat)
			if(c.advisors[seat] && dies(*c.advisors[seat])) preview_fire_advisor(catalog, c, seat);
	}
}
// Promoting a hired advisor (the AI's evaluation FUN_140116b40 and the cost FUN_1401ad2d0 give the checks): Cradle of
// Civilization (DLC flag 0x14233ff24, mask bit 0x800), skill below MAXIMUM_ADVISOR_SKILL (5), the advisor's culture
// accepted by the country (FUN_1402fc3e0, with cultural union), and PROMOTE_COST_MONTHS_ADVISOR_SALARY (60) months of
// its current salary from the treasury; the skill rises by one.
inline double preview_promote_cost(preview_catalog const& catalog, preview_country const& c, preview_country::advisor const& a, int year) {
	return 60.0 * preview_advisor_salary(catalog, c, a, year);
}
inline bool preview_can_promote(preview_catalog const& catalog, preview_country const& c, size_t category, int year) {
	if(category > 2 || !c.advisors[category]) return false;
	if(std::ranges::find(catalog.active_dlcs, std::string("Cradle of Civilization")) == catalog.active_dlcs.end()) return false;
	auto const& a = *c.advisors[category];
	if(a.skill >= 5 || !preview_culture_accepted(catalog, c, a.culture)) return false;
	return c.military.treasury >= preview_promote_cost(catalog, c, a, year);
}
inline bool preview_promote_advisor(preview_catalog const& catalog, preview_country& c, size_t category, int year) {
	if(!preview_can_promote(catalog, c, category, year)) return false;
	auto& a = *c.advisors[category];
	c.military.treasury -= preview_promote_cost(catalog, c, a, year);
	++a.skill;
	return true;
}
}
}
