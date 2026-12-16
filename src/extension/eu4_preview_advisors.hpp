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
	// The religion's own country block (Theravada advisor_cost -0.1: the 1445 save's AYU, KHM, LXA and AVA pay 0.9 x).
	modifiers += preview_religion_modifier(catalog, c, "advisor_cost") + preview_religion_modifier(catalog, c, category[std::min<size_t>(2, a.category)]);
	const double base = double(a.skill * a.skill) * catalog.defines.get("NEconomy.ADVISOR_COST", 1.0) *
		(1.0 + catalog.defines.get("NCountry.ADVISOR_COST_INCREASE_PER_YEAR", 0.005) * double(std::max(0, year - 1444)));
	return base * std::max(0.0, 1.0 + modifiers) * (a.discount ? catalog.defines.get("NCountry.SCRIPTED_ADVISOR_DISCOUNT", 0.5) : 1.0);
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
// The price of hiring (FUN_1401ac4c0): the salary x max(1, (80 - years since the advisor's date) / 5), paid from the
// treasury on hiring. The 1445 save books it under expense entry 18 (totalexpensetable): the 69 countries with advisors
// are the 69 with that entry (TUR 54.6, HAB 64.0, ENG 72.7 in the first 83 days).
inline double preview_hire_price(preview_catalog const& catalog, preview_country const& c, preview_country::advisor const& a, int year) {
	const int since = a.since == INT_MIN ? year : int((catalog.start_days + std::max(-int(catalog.start_days), a.since)) / 365);
	return preview_advisor_salary(catalog, c, a, year) * std::max(1.0, (80.0 - double(year - since)) / 5.0);
}
inline bool preview_hire_advisor(preview_catalog const& catalog, preview_country& c, size_t pool_index, preview_day today, double price = 0) {
	if(pool_index >= c.advisor_pool.size()) return false;
	c.military.treasury -= price;
	c.military.expense_book[18] += price;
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
		if(catalog.countries[catalog.owners[h.province]].pool_from_rolls) continue; // comparison mode: in the rolls file's pool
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
			if(a) { const double s = preview_advisor_salary(catalog, c, *a, year); c.military.treasury -= s; c.military.expense_book[0] += s; }
}
// Advisors die (the advisor pool's monthly update FUN_1401b6650, which covers the employed too; FUN_1401ad370 is the
// same test): MINIMUM_ADVISOR_DURATION (10) years after the advisor's date, each update draws (years - 10) out of
// 12 x MINIMUM_ADVISOR_DURATION_CHANCE_VALUE (15) = 180; a death takes it from its seat (its modifiers go) or the pool.
// An advisor without a known date does not roll. A historical advisor also dies on the history's death date.
inline void preview_advisors_month(preview_catalog& catalog, int today, std::mt19937& dice) {
	const int min_years = catalog.defines.get_int("NCountry.MINIMUM_ADVISOR_DURATION", 10);
	std::uniform_int_distribution<int> roll(0, std::max(0, 12 * catalog.defines.get_int("NCountry.MINIMUM_ADVISOR_DURATION_CHANCE_VALUE", 15) - 1));
	const auto dies = [&](preview_country::advisor const& a) {
		if(today >= a.until) return true; // the history's death date
		if(a.since == INT_MIN) return false;
		const int years = (today - a.since) / 365 - min_years;
		return years > 0 && roll(dice) < years;
	};
	for(auto& c : catalog.countries) {
		std::erase_if(c.advisor_pool, dies);
		for(size_t seat = 0; seat < c.advisors.size(); ++seat)
			if(c.advisors[seat] && dies(*c.advisors[seat])) preview_fire_advisor(catalog, c, seat);
	}
}
// Comparison mode: each "hire" line's advisor is hired on its day from the country's pool (the rolls file's advisors, so it
// is there once it has appeared; a hire waits until then: Mercator fills the pools monthly, so the start's advisors are
// not there on the first days), at the usual price; a pool advisor of the same type and skill, else of the same type.
inline void preview_replay_hires(preview_catalog& catalog) {
	const int year = int((catalog.start_days + catalog.today) / 365);
	for(auto& h : catalog.rolled_hires) {
		if(h.done || h.day > int(catalog.today) || h.country >= catalog.countries.size()) continue;
		auto& c = catalog.countries[h.country];
		if(!c.owned) continue;
		size_t pick = c.advisor_pool.size();
		for(size_t i = 0; i < c.advisor_pool.size(); ++i)
			if(c.advisor_pool[i].type == h.type && (pick == c.advisor_pool.size() || c.advisor_pool[i].skill == h.skill)) pick = i;
		if(pick >= c.advisor_pool.size()) continue;
		// The AI hires only when the price is below the treasury (+0xbb0, FUN_14011b2e0); otherwise the hire waits.
		const double price = preview_hire_price(catalog, c, c.advisor_pool[pick], year);
		if(price < c.military.treasury) h.done = preview_hire_advisor(catalog, c, pick, catalog.today, price);
	}
}
// The AI's advisors (eu4.exe FUN_14011b2e0, ai_economy.cpp). With S the hired advisors' salaries and B the budget
// post's spending: above B x ADVISOR_BUDGET_THRESHOLD (1.25) it fires one (FUN_14011acf0 picks), below
// B / 1.25 it hires or promotes FUN_14011a8d0's best choice when the salary still fits under B / 1.25. Approximations:
// B is the post's minimum, ADVISOR_BUDGET_FRACTION_MIN (0.15) x monthly income (the budget allocation is not ported);
// the firing choice is below; a hire pays preview_hire_price. The choice is below
// (preview_ai_advisors). The 1445 save: 69 of 666 countries pay advisors.
// Promoting a hired advisor (the AI's evaluation FUN_140116b40 and the cost FUN_1401ad2d0 give the checks): Cradle of
// Civilization (DLC flag 0x14233ff24, mask bit 0x800), skill below MAXIMUM_ADVISOR_SKILL (5), the advisor's culture
// accepted by the country (FUN_1402fc3e0, with cultural union), and PROMOTE_COST_MONTHS_ADVISOR_SALARY (60) months of
// its current salary from the treasury; the skill rises by one.
inline double preview_promote_cost(preview_catalog const& catalog, preview_country const& c, preview_country::advisor const& a, int year) {
	return catalog.defines.get("NCountry.PROMOTE_COST_MONTHS_ADVISOR_SALARY", 60.0) * preview_advisor_salary(catalog, c, a, year);
}
inline bool preview_can_promote(preview_catalog const& catalog, preview_country const& c, size_t category, int year) {
	if(category > 2 || !c.advisors[category]) return false;
	if(std::ranges::find(catalog.active_dlcs, std::string("Cradle of Civilization")) == catalog.active_dlcs.end()) return false;
	auto const& a = *c.advisors[category];
	if(a.skill >= catalog.defines.get_int("NCountry.MAXIMUM_ADVISOR_SKILL", 5) || !preview_culture_accepted(catalog, c, a.culture)) return false;
	return c.military.treasury >= preview_promote_cost(catalog, c, a, year);
}
inline bool preview_promote_advisor(preview_catalog const& catalog, preview_country& c, size_t category, int year) {
	if(!preview_can_promote(catalog, c, category, year)) return false;
	auto& a = *c.advisors[category];
	c.military.expense_book[18] += preview_promote_cost(catalog, c, a, year);
	c.military.treasury -= preview_promote_cost(catalog, c, a, year);
	++a.skill;
	return true;
}
// The AI's advisor choice (FUN_14011a8d0, each option valued by FUN_140116b40; hires type 0, promotions type 1). The value
// of an option with skill s' in category t (thousandths in eu4.exe; units here):
//   r x ai_will_do + (s' - the hired skill in t) x w[t] + (1 - (salary - S_last) / B) - price / max(1, 12 x income)
// - r = 1 - (rand % 200) / 1000 (0.8-1.0, from the AI's random source);
// - w[t] = 2 (5 with meritocracy), adm + 0.1, mil + 0.25 (+0.25 more at war), each - the ruler's skill there / MONARCH_MAX_
//   SKILL (6);
// - S_last = the salary of the last hired advisor in seat order (eu4.exe stores each seat's salary at the candidate's
//   category, so the last one wins);
// - B = the advisor budget post; price: a hire's is its salary x max(1, (80 - years since its date) / 5) (FUN_1401ac4c0),
//   a promotion's PROMOTE_COST_MONTHS_ADVISOR_SALARY (60) x its present salary; income: tax, production, trade, gold (the
//   income table without its one-off entries, FUN_14033cef0).
// An option is dropped when its skill is not above the hired one, its salary is above B, or with a seat still empty and
// skill above 1 when its salary is above B / 2; a hire when its price is not below the treasury; a promotion without
// Cradle of Civilization, at MAXIMUM_ADVISOR_SKILL (5), below ADVISOR_MIN_SKILL_RELUCTANT_FIRE (3), older than
// ADVISOR_PROMOTION_AGE_CUTOFF (40, counted as 30 + years since its date), of a culture not accepted or dearer than the
// treasury. Ties go to the later option.
inline double preview_land_upkeep(preview_catalog const& catalog, unsigned owner); // eu4_preview_military_sim.hpp
inline double preview_naval_upkeep(preview_catalog const& catalog, unsigned owner);
inline double preview_fort_upkeep(preview_catalog const& catalog, unsigned owner);
inline double preview_state_upkeep(preview_catalog const& catalog, unsigned owner, float map_width, uint32_t only_area);
inline void preview_ai_advisors(preview_catalog& catalog, unsigned player) {
	if(!catalog.rolled_hires.empty()) return; // comparison mode: the save's hires are replayed (preview_replay_hires)
	const int year = int((catalog.start_days + catalog.today) / 365);
	const auto years_since = [&](int since) { return since == INT_MIN ? 0 : year - int((catalog.start_days + std::max(-int(catalog.start_days), since)) / 365); };
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(preview_human(catalog, id, player) || !c.owned || !c.economy.known) continue;
		// eu4.exe runs the hire on 9 days in 10 (FUN_14011b2e0); a month here allows up to three changes.
		for(int round = 0; round < 3; ++round) {
		const double trade = id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0;
		const double income = std::max(0.0, c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade);
		// B: the advisor post gets what the other posts leave, between ADVISOR_BUDGET_FRACTION_MIN (0.15) and _MAX (0.35) of
		// income (an approximation of the allocation, FUN_140123ae0 / FUN_140123f70: the surplus after army, navy, fort and
		// state upkeep).
		// Loan interest comes off first (FUN_140122790 subtracts FUN_14036a540's entry 6: amount x interest / 100 / 12 per loan).
		double interest = 0;
		for(auto const& l : c.military.loans) interest += l.amount * l.interest / 100.0 / 12.0;
		// The army and navy posts are priced at full (wartime) maintenance whatever the sliders (ARMY_BUDGET_FRACTION: "based
		// off wartime costs"; FUN_14011f780 writes the full maintenance into +0x440), so their upkeep counts at slider 1 here.
		const double land_full = preview_land_upkeep(catalog, id) / std::max(.5, .5 + .5 * c.land_maintenance);
		const double naval_full = preview_naval_upkeep(catalog, id) / std::max(.5, .5 + .5 * c.naval_maintenance);
		const double surplus = income - interest - land_full - naval_full - preview_fort_upkeep(catalog, id) - preview_state_upkeep(catalog, id, 5632.f, 0);
		// The post's spending persists (+0x430) and moves toward the surplus by at most BUDGETING_ADJUSTMENT_STEP (0.5) x its
		// maximum a month (FUN_140123ae0 / FUN_140123f70); it starts at the salaries, within the post's range.
		// With meritocracy the range is ADVISOR_BUDGET_FRACTION_MERITOCRACY_MIN / _MAX (defines.lua: "If the AI has
		// meritocracy enabled").
		const double lo = c.gov_meritocracy ? catalog.defines.get("NAI.ADVISOR_BUDGET_FRACTION_MERITOCRACY_MIN", 0.25) : catalog.defines.get("NAI.ADVISOR_BUDGET_FRACTION_MIN", 0.15);
		const double hi = std::max(lo, c.gov_meritocracy ? catalog.defines.get("NAI.ADVISOR_BUDGET_FRACTION_MERITOCRACY_MAX", 0.5) : catalog.defines.get("NAI.ADVISOR_BUDGET_FRACTION_MAX", 0.35));
		const double target = std::clamp(surplus, lo * income, hi * income);
		if(c.advisor_budget < 0) {
			double paid = 0;
			for(auto const& a : c.advisors) if(a) paid += preview_advisor_salary(catalog, c, *a, year);
			c.advisor_budget = std::clamp(paid, lo * income, hi * income);
		}
		const double step = catalog.defines.get("NAIEconomy.BUDGETING_ADJUSTMENT_STEP", 0.5) * hi * income;
		if(round == 0) c.advisor_budget = std::clamp(std::clamp(target, c.advisor_budget - step, c.advisor_budget + step), lo * income, hi * income);
		const double budget = c.advisor_budget;
		const double threshold = std::max(0.001, catalog.defines.get("NAI.ADVISOR_BUDGET_THRESHOLD", 1.25));
		double salaries = 0, last = 0;
		size_t filled = 0;
		for(size_t seat = 0; seat < c.advisors.size(); ++seat)
			if(c.advisors[seat]) {
				const double salary = preview_advisor_salary(catalog, c, *c.advisors[seat], year);
				salaries += salary;
				last = salary;
				++filled;
			}
		if(salaries > budget * threshold) {
			// Which one (FUN_14011acf0 -> FUN_140116b40 type 2): of the advisors hired at least a year ago (+0x56 + 1 year;
			// eu4.exe also needs the advisor's flag at +0x5b, taken as set), the one with the lowest r x ai_will_do + 1 -
			// salary / B; none when every one is newer.
			const preview_trigger_scope fire_scope{&catalog, id, year, 0, id};
			size_t worst = 3;
			double worst_value = 0;
			for(size_t seat = 0; seat < c.advisors.size(); ++seat) {
				if(!c.advisors[seat] || int(catalog.today) < int(c.advisors[seat]->hired) + 365) continue;
				auto const& a = *c.advisors[seat];
				double will = 1;
				if(const auto* type = preview_advisor_type(catalog, a.type); type && type->ai_will_do)
					will = preview_ai_will_do(*catalog.event_documents[type->document], type->ai_will_do, fire_scope);
				const unsigned h = (id * 2654435761u + unsigned(catalog.today) * 40503u + unsigned(seat) * 97u) * 1664525u + 1013904223u;
				const double r = 1.0 - double((h >> 8) % 200u) / 1000.0;
				const double v = r * will + 1.0 - preview_advisor_salary(catalog, c, a, year) / std::max(1e-9, budget);
				if(worst == 3 || v <= worst_value) { worst = seat; worst_value = v; }
			}
			if(worst < 3) preview_fire_advisor(catalog, c, worst);
			break;
		}
		if(salaries >= budget / threshold || budget <= 0) break;
		bool at_war = false;
		for(auto const& war : catalog.wars)
			at_war = at_war || std::ranges::find(war.attackers, id) != war.attackers.end() || std::ranges::find(war.defenders, id) != war.defenders.end();
		std::array<double, 3> weight{};
		for(size_t t = 0; t < 3; ++t) weight[t] = (c.gov_meritocracy ? 5.0 : 2.0) - (c.ruler.empty() ? 0 : c.ruler_skills[t]) / 6.0;
		weight[0] += .1;
		weight[2] += .25 + (at_war ? .25 : 0.0);
		const preview_trigger_scope scope{&catalog, id, year, 0, id};
		unsigned draw = id * 2654435761u + unsigned(catalog.today) * 40503u;
		// Returns the value, or nothing when the option is dropped.
		const auto value = [&](preview_country::advisor const& a, int skill, double salary, double price) -> std::optional<double> {
			const size_t t = std::min<size_t>(2, a.category);
			const int hired = c.advisors[t] ? c.advisors[t]->skill : 0;
			if(skill <= hired || salary > budget) return std::nullopt;
			if(filled + (c.advisors[t] ? 0 : 1) < 3 && skill > 1 && budget / 2 < salary) return std::nullopt;
			double will = 1;
			if(const auto* type = preview_advisor_type(catalog, a.type); type && type->ai_will_do)
				will = preview_ai_will_do(*catalog.event_documents[type->document], type->ai_will_do, scope);
			draw = draw * 1664525u + 1013904223u;
			const double r = 1.0 - double((draw >> 8) % 200u) / 1000.0;
			return r * will + double(skill - hired) * weight[t] + (1.0 - (salary - last) / budget) - price / std::max(1.0, 12.0 * income);
		};
		std::optional<double> best_value;
		size_t best = c.advisor_pool.size();
		double best_price = 0;
		bool promote = false;
		for(size_t i = 0; i < c.advisor_pool.size(); ++i) {
			auto const& a = c.advisor_pool[i];
			if(a.category > 2) continue;
			const double salary = preview_advisor_salary(catalog, c, a, year);
			const double price = preview_hire_price(catalog, c, a, year);
			if(price >= c.military.treasury) continue;
			if(salaries - (c.advisors[a.category] ? preview_advisor_salary(catalog, c, *c.advisors[a.category], year) : 0.0) + salary > budget / threshold) continue;
			const auto v = value(a, a.skill, salary, price);
			if(v && (!best_value || *v >= *best_value)) { best_value = v; best = i; promote = false; best_price = price; }
		}
		for(size_t t = 0; t < 3; ++t) {
			if(!preview_can_promote(catalog, c, t, year)) continue;
			auto const& a = *c.advisors[t];
			if(a.skill < 3 || 30 + years_since(a.since) > 40) continue;
			auto next = a;
			++next.skill;
			const double salary = preview_advisor_salary(catalog, c, next, year), now = preview_advisor_salary(catalog, c, a, year);
			if(salaries - now + salary > budget / threshold) continue;
			const auto v = value(a, a.skill + 1, salary, preview_promote_cost(catalog, c, a, year));
			if(v && (!best_value || *v >= *best_value)) { best_value = v; best = t; promote = true; }
		}
		if(!best_value) break;
		if(promote) preview_promote_advisor(catalog, c, best, year);
		else preview_hire_advisor(catalog, c, best, preview_day(catalog.today), best_price);
		}
	}
}
}
}
