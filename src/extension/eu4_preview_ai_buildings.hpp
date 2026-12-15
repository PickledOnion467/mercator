#pragma once
// The AI's building spender (eu4.exe FUN_140119320, ai_economy; docs/EU4_AI_TRACE.md "The AI building spender").
// On its schedule days a country keeps its chosen building while it can still be built (FUN_14032b600), otherwise it
// values every building it can start in its own provinces (FUN_140118d20) and keeps the best value per ducat above a
// threshold. The choice is a request on the pool fund (country +0x404, catalog military.funds[0]); requests are paid
// from the top while the fund lasts (FUN_14011ee10).
//
// Ported from the decompiles:
//  - schedule (FUN_14011dc00): k = 1 + rand % 3 each pass; the building request runs when the country index % 28 lies in
//    [day of the month, day of the month + k) (gamestate +0x1de4, the day of the month FUN_1414c8120, 0-based);
//  - gates: loans and their interest above 60 x the monthly income terms (FUN_14036a280 slots) stop it;
//  - threshold (+0xa60): 0.01, plus with loans interest / 100 x (loans / (FUN_14033eb70 x loan size) + 1), where
//    FUN_14033eb70 = max(3, floor(income / one loan's monthly interest) + 1) and the interest is BASE_INTERESTS (4)
//    + the `interest` modifier, at least MINIMUM_INTERESTS (1);
//  - weights (FUN_140181140, called with its flag set): money 1 x (1 + 0.5 x loans) / (treasury / (100 x income) + 1);
//    manpower 0.05 x (1 - min(0.9, manpower / max manpower))^2 (FUN_140194c40, each product cut to 0.001); sailors
//    0.5 x the same for sailors; land and naval force limit 0.1 x income (x 1.5 with a naval strategy, +0x374, not
//    tracked); all divided by the money weight. Income is the +0x770..+0x780 slots: tax, production, trade, gold;
//  - value (FUN_1401164b0 with param_7 set): L = 0.01 with no building in the province, 0.2 with one, else 1;
//    sailors' change x w_sailors x L / MAX_SAILORS (10) + max manpower's change (thousands) x w_manpower x L /
//    MAX_MANPOWER (10) + 0.25 + 0.25 for hostile_disembark_speed on a coast + land force limit x w_land x L when the
//    army is at least half the land force limit + naval force limit x w_naval x L when the navy is at least 3/4 of
//    the naval force limit + 12 x (monthly tax + production + state maintenance saved + with trade power in the node:
//    trade value x share + node value x trade power x (1 - share) / node power) + 0.01;
//    the changes are the province's values recomputed with the building's modifiers less a replaced building's
//    (FUN_1401e9f70, FUN_1401e7a10);
//  - scripted factor (FUN_1401e3850): ai_will_do's factor x each passing modifier's, in thousandths (province scope,
//    FROM the country); value = trunc(round(factor x 1000) x value / 1000);
//  - cost (FUN_14032a420): price less a replaced building's x max(100, 1000 + build_cost + local_build_cost) / 1000;
//  - choice (FUN_140118d20): value / max(1, cost), the largest strictly above the threshold.
// Approximated or left out (named in docs/EU4_AI_TRACE.md): the fixed-point Q15 rounding of the weights and value
// (doubles here); the gates FUN_1400e6000, FUN_1408e7b60, FUN_14018f170 and country +0x289b; the x 0.8 for a building
// flagged by the country's strategy; replacing a building when the slots are full (FUN_140118160); building in
// subjects (x 0.5); the +1.0 defensiveness term (province +0x2de0 unknown); the governing cost term (no vanilla
// building raises local governing cost); the loans' remaining interest (taken as amount x interest x months / 12);
// the other requests sharing the pool fund queue.
#include "world_preview_catalog.hpp"
#include "eu4_preview_buildings.hpp"
#include "eu4_preview_trade.hpp"
#include "eu4_preview_war.hpp"
#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_map>

namespace extension {
namespace {
// FUN_140194c40: x^n in thousandths, each product truncated.
inline double preview_fixed_pow(double x, unsigned n) {
	const long long v = std::llround(x * 1000.0);
	long long r = v;
	for(unsigned i = 1; i < n; ++i) r = r * v / 1000;
	return double(r) / 1000.0;
}
inline double preview_ai_monthly_income(preview_catalog const& catalog, unsigned id) {
	auto const& k = catalog.countries[id];
	return k.economy.monthly_tax + k.economy.monthly_production + k.economy.monthly_gold +
		(id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0);
}
struct preview_building_weights { double manpower = 0, sailors = 0, land = 0, naval = 0; };
inline preview_building_weights preview_ai_building_weights(preview_catalog const& catalog, unsigned id) {
	auto const& k = catalog.countries[id];
	const double income = preview_ai_monthly_income(catalog, id);
	double money = 1.0 + 0.5 * double(k.military.loans.size());
	const double divisor = income != 0.0 ? 100.0 * income : 1.0;
	money /= std::trunc(k.military.treasury * 1000.0 / divisor) / 1000.0 + 1.0;
	if(money == 0.0) money = 1.0;
	const auto pool = [](double now, double max) {
		const double ratio = std::min(0.9, std::trunc(now * 1000.0 / std::max(1.0, max)) / 1000.0);
		return preview_fixed_pow(1.0 - ratio, 2);
	};
	preview_building_weights w;
	w.manpower = 0.05 * pool(k.military.manpower / 1000.0, k.economy.max_manpower / 1000.0) / money;
	w.sailors = 0.5 * pool(k.military.sailors, k.economy.max_sailors) / money;
	w.land = 0.1 * income / money;
	w.naval = 0.1 * income / money;
	return w;
}
inline double preview_building_modifier(preview_catalog::building_def const* def, std::string_view key) {
	double v = 0;
	if(def) for(auto const& [k, value] : def->modifiers) if(k == key) v += value;
	return v;
}
// The building a new one replaces in this province (its make_obsolete, when built), or null.
inline preview_catalog::building_def const* preview_replaced_building(preview_catalog const& catalog, uint16_t p, preview_catalog::building_def const& def) {
	if(def.make_obsolete.empty()) return nullptr;
	auto const& built = catalog.province_profiles[p].buildings;
	if(std::ranges::find(built, def.make_obsolete) == built.end()) return nullptr;
	return preview_building(catalog, def.make_obsolete);
}
// The scripted factor (FUN_1401e3850) in thousandths.
inline long long preview_ai_building_factor(preview_catalog const& catalog, unsigned id, uint16_t p, preview_catalog::building_def const& def, uint32_t block, int year) {
	if(!block || !def.document || def.document >= catalog.event_documents.size() || !catalog.event_documents[def.document]) return 1000;
	auto const& doc = *catalog.event_documents[def.document];
	const preview_trigger_scope scope{&catalog, id, year, p, id, id};
	long long f = 1000;
	for(auto n = doc.nodes[block].first_child; n; n = doc.nodes[n].next_sibling) {
		auto const& node = doc.nodes[n];
		if(!node.block && node.key == "factor") f = std::llround(std::atof(node.value.c_str()) * 1000.0);
		else if(node.block && node.key == "modifier") {
			long long m = 1000;
			for(auto c = node.first_child; c; c = doc.nodes[c].next_sibling)
				if(doc.nodes[c].key == "factor") m = std::llround(std::atof(doc.nodes[c].value.c_str()) * 1000.0);
			if(preview_eval_trigger(doc, n, scope) == true) f = f * m / 1000;
		}
		if(f == 0) return 0;
		if(f + 300000 > 300300000) return 300000000;
	}
	return f;
}
struct preview_building_value { double value = 0, cost = 0; };
inline preview_building_value preview_ai_building_value(preview_catalog const& catalog, unsigned id, uint16_t p, size_t b,
		preview_building_weights const& w, double share, double node_value, double node_power, int year) {
	auto const& def = catalog.building_defs[b];
	auto const& profile = catalog.province_profiles[p];
	auto const& k = catalog.countries[id];
	const auto* old = preview_replaced_building(catalog, p, def);
	const auto delta = [&](std::string_view key) { return preview_building_modifier(&def, key) - preview_building_modifier(old, key); };
	const bool capital = k.capital == p;
	const double kept = 1.0 - (capital ? 0.0 : preview_effective_autonomy(catalog, p)) / 100.0;
	const auto at = [](std::vector<double> const& v, size_t i) { return i < v.size() ? v[i] : 0.0; };
	// Manpower (FUN_1401e7b00 via FUN_140a0b740), in thousands: 125 men per base manpower point per local_manpower_modifier,
	// local_manpower in thousands.
	const double manpower = (profile.development[2] * 125.0 * delta("local_manpower_modifier") + 1000.0 * delta("local_manpower")) * kept / 1000.0;
	// Sailors (FUN_140a0c6d0): 60 per development point on a coast.
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	const double sailors = profile.coastal ? (development * 60.0 * delta("local_sailors_modifier") + delta("local_sailors")) * kept : 0.0;
	// Tax (FUN_1401e7ca0 via FUN_140a10480), monthly.
	const double tax = (profile.development[0] * delta("local_tax_modifier") + delta("tax_income")) * kept / 12.0;
	// Production and goods (FUN_1401e7e80 via FUN_140a12db0), monthly.
	const double raw = at(catalog.province_raw_goods, p);
	const double tvm = at(catalog.province_trade_value_modifier, p);
	const double goods_now = profile.goods_base_price > 0 ? at(catalog.province_trade_value, p) / (profile.goods_base_price * (1.0 + tvm)) : 0.0;
	const double factor = raw > 0 ? goods_now / raw : 1.0;
	const double goods_new = (raw + delta("trade_goods_size")) * (factor + delta("trade_goods_size_modifier"));
	const double efficiency = 1.0 + preview_country_modifier(k, "production_efficiency") + at(catalog.province_local_efficiency, p);
	const double production = profile.goods_key == "gold" ? 0.0 :
		(goods_new * (efficiency + delta("local_production_efficiency")) - goods_now * efficiency) * profile.goods_base_price * kept / 12.0;
	// Trade value (FUN_1401e80f0), monthly, and trade power (FUN_1401e8370).
	const double trade_value = (goods_new * (1.0 + tvm + delta("trade_value_modifier")) - goods_now * (1.0 + tvm)) * profile.goods_base_price / 12.0 + delta("trade_value");
	const double trade_power = preview_province_trade_power(catalog, p, delta("province_trade_power_value"),
		delta("province_trade_power_modifier") + delta("global_prov_trade_power_modifier")) - preview_province_trade_power(catalog, p);
	// State maintenance saved (FUN_140a27d90): 0.007 x development x the local modifier's change.
	const double state = -0.007 * development * delta("local_state_maintenance_modifier");
	// FUN_1401164b0.
	const size_t count = profile.buildings.size();
	const double L = count == 0 ? 0.01 : count == 1 ? 0.2 : 1.0;
	double value = sailors * w.sailors * L / 10.0 + manpower * w.manpower * L / 10.0; // MAX_SAILORS, MAX_MANPOWER
	if(delta("hostile_disembark_speed") > 0) value += (profile.coastal ? 0.25 : 0.0) + 0.25;
	size_t regiments = 0, ships = 0;
	for(auto const& army : catalog.armies) if(army.owner == id) (army.navy ? ships : regiments) += army.units.size();
	if(double(regiments) >= std::trunc(k.economy.land_force_limit) / 2.0) value += delta("land_forcelimit") * w.land * L;
	if(double(ships) >= double(int(std::trunc(k.economy.naval_force_limit)) * 3 / 4)) value += delta("naval_forcelimit") * w.naval * L;
	double money = production + tax + state;
	if(share > 0) money += trade_value * share + (node_power > 0 ? node_value * trade_power * (1.0 - share) / node_power : -0.001);
	value += money * 12.0 + 0.01;
	value = std::round(value * 1000.0) / 1000.0;
	const long long scripted = preview_ai_building_factor(catalog, id, p, def, def.ai_will_do, year);
	value = std::trunc(double(scripted) * value) / 1000.0;
	// FUN_14032a420.
	const double local = profile.local_build_cost;
	const double price = def.cost - (old ? old->cost : 0.0);
	const double cost = std::trunc(price * std::max(100.0, std::round(1000.0 * (1.0 + preview_country_modifier(k, "build_cost") + local))) / 1000.0);
	return {value, cost};
}
// The building spender for one country on one day; true when a building was started.
// Where the AI builds forts (eu4.exe FUN_1401174d0, called first by FUN_140118d20 for the country's own provinces; the
// buildings are valued after it against the same best value, +0xa60). docs/EU4_AI_TRACE.md "Where the AI builds forts".
//  - n = round(development (+0xe1c) / AI_FORT_PER_DEV_RATIO) + 1, ncap = min(n, provinces), half = n / 2;
//    AI_FORT_PER_DEV_RATIO and FORT_CAPITAL_DESIRE are read by the whole-number loader FUN_1414a7650 (lua number cast
//    to an integer, FUN_1417eb890), so the base game's FORT_CAPITAL_DESIRE 0.5 counts as 0;
//  - count = provinces with a fort building (+0x1fd4) + fort buildings under construction;
//  - the fort building is the country's (+0x2028; here the unlocked `influencing_fort` building with the highest
//    fort_level) and its fort_level is the level wanted;
//  - need per owned province: development (thousandths) x 0.9 with no local autonomy (+0x42c < 1) x 0.8 off the border
//    (FUN_140a1d200: no neighbour of another owner) x 0.5 without a foreign army in the last 100 days (FUN_140197670,
//    an enemy, rebel or any non-allied country), / 30; x 3 when a neighbour's owner (or its overlord) is on the AI's
//    threat list (FUN_14017d670), else x 1.5 when a neighbour is foreign (not under the same overlord). The cover is the
//    highest fort level of the province and its own fortified neighbours (and their forts under construction);
//  - a province without a fort is a candidate while count < ncap, one with a fort while count >= half; the target is the
//    wanted level + 1 in the capital (FUN_140a05400), gain = target - its level (> 0); the sum is gain x
//    FORT_CAPITAL_DESIRE x 1000 in the capital + need x max(0, target - cover) over the province and its own neighbours;
//  - value = (2 x terrain defence (+0x30 -> +0xd4) + 1) x the scripted factor (FUN_1401e3850) x sum / 1000 x target /
//    gain / 200 / (loans (FUN_14033d690) x 0.5 + 1); without a fort x FORT_ON_BORDER_MULT next to another owner, x
//    FORT_NEXT_TO_FORT_MULT when the cover is above 1, and x (ncap - count) / (ncap - half + 1) from half on, else
//    x ((half - ncap) x 2 / half + 1) (negative: no new fort below half). The float constants are eu4.exe's
//    (141dc15e0 0.9, 141dc15c8 0.8, 141d99d94 0.5, 141dc1604 1.0, 141dc17c0 200.0).
// Not ported: the +2 forts for governments with FUN_1407ac110, and the lower fort type used below half.
inline void preview_ai_fort_choice(preview_catalog const& catalog, unsigned id, int year, double& best, int& chosen_b, uint16_t& chosen_p) {
	auto const& k = catalog.countries[id];
	auto const& d = catalog.defines;
	const size_t np = std::min(catalog.owners.size(), catalog.province_profiles.size());
	std::vector<uint16_t> owned;
	int64_t development = 0;
	int count = 0;
	const auto is_fort_building = [&](std::string_view key) { const auto* b = preview_building(catalog, key); return b && b->influencing_fort; };
	for(size_t p = 1; p < np; ++p) {
		if(catalog.owners[p] != id) continue;
		owned.push_back(uint16_t(p));
		auto const& prof = catalog.province_profiles[p];
		development += prof.development[0] + prof.development[1] + prof.development[2];
		if(std::ranges::any_of(prof.buildings, is_fort_building)) ++count;
	}
	if(owned.empty()) return;
	for(auto const& c : catalog.constructions)
		if(c.country == id && c.building < catalog.building_defs.size() && catalog.building_defs[c.building].influencing_fort) ++count;
	const int64_t ratio = int64_t(d.get("NAI.AI_FORT_PER_DEV_RATIO", 75.0));
	const int64_t scaled = ratio == 0 ? -1 : development * 1000 / ratio;
	const int n = int((scaled < 0 ? scaled - 500 : scaled + 500) / 1000) + 1;
	const int ncap = std::min(n, int(owned.size())), half = n / 2;
	// The country's fort building.
	int fort_b = -1;
	double wanted_level = 0;
	for(size_t b = 0; b < catalog.building_defs.size(); ++b) {
		auto const& def = catalog.building_defs[b];
		if(!def.influencing_fort || def.unlock_tree < 0 || def.cost <= 0 || k.tech[size_t(def.unlock_tree)] < def.unlock_level) continue;
		const double level = preview_building_modifier(&def, "fort_level");
		if(fort_b < 0 || level > wanted_level) { fort_b = int(b); wanted_level = level; }
	}
	if(fort_b < 0) return;
	const int wanted = int(wanted_level);
	auto const& fort_def = catalog.building_defs[size_t(fort_b)];
	const auto level_of = [&](uint16_t p) { return int(catalog.province_profiles[p].fort_level); };
	const auto foreign_owner = [&](unsigned o) {
		if(!o || o == id) return false;
		auto const& co = catalog.countries[o];
		if(co.overlord == id) return false;
		return !k.overlord || k.overlord != co.overlord;
	};
	const auto threat = [&](unsigned o) { return o && std::ranges::find(k.ai_threats, o) != k.ai_threats.end(); };
	const auto allied = [&](unsigned a, unsigned b) {
		auto const& ca = catalog.countries[a];
		return ca.overlord == b || catalog.countries[b].overlord == a || std::ranges::find(ca.allies, b) != ca.allies.end();
	};
	// Need and cover per owned province.
	std::unordered_map<uint16_t, std::pair<int64_t, int>> map; // province -> (need in thousandths, cover)
	map.reserve(owned.size());
	for(const auto p : owned) {
		auto const& prof = catalog.province_profiles[p];
		int64_t need = int64_t(prof.development[0] + prof.development[1] + prof.development[2]) * 1000;
		if(std::llround(prof.local_autonomy * 1000.0) < 1) need = need * 900 / 1000;
		bool border = false, foreign = false, threatened = false;
		int cover = level_of(p);
		if(p < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[p]) {
				if(q >= np) continue;
				const unsigned o = catalog.owners[q];
				if(o && o != id) border = true;
				if(o == id) {
					if(level_of(q) > 0) cover = std::max(cover, level_of(q));
					for(auto const& c : catalog.constructions)
						if(c.province == q && c.building < catalog.building_defs.size() && catalog.building_defs[c.building].influencing_fort)
							cover = std::max(cover, int(preview_building_modifier(&catalog.building_defs[c.building], "fort_level")));
				} else if(o && foreign_owner(o)) {
					foreign = true;
					if(threat(o) || (catalog.countries[o].overlord && threat(catalog.countries[o].overlord))) threatened = true;
				}
			}
		if(!border) need = need * 800 / 1000;
		bool recent = false;
		if(p < catalog.province_foreign_army.size()) {
			auto const& [day, who] = catalog.province_foreign_army[p];
			if(who && who < catalog.countries.size() && uint32_t(catalog.today) <= day + 100u) {
				auto const& tag = catalog.countries[who].tag;
				recent = preview_at_war(catalog, id, who) || tag == "REB" || tag == "PIR" || tag == "NAT" || !allied(id, who);
			}
		}
		if(!recent) need = need * 500 / 1000;
		need = need * 1000 / 30000;
		if(threatened) need *= 3;
		else if(foreign) need = need * 1500 / 1000;
		map[p] = {need, cover};
	}
	const int64_t capital_desire = int64_t(d.get("NAI.FORT_CAPITAL_DESIRE", 0.5));
	const double border_mult = d.get("NAI.FORT_ON_BORDER_MULT", 0.75), next_mult = d.get("NAI.FORT_NEXT_TO_FORT_MULT", 0.75);
	const double loans = double(k.military.loans.size());
	for(const auto p : owned) {
		if(!preview_can_build(catalog, p, id, size_t(fort_b))) continue;
		const bool has_fort = level_of(p) > 0;
		if(has_fort ? count < half : count >= ncap) continue;
		const bool capital = p == k.capital;
		const int target = wanted + (capital ? 1 : 0);
		if(level_of(p) >= target) continue;
		const int gain = target - level_of(p);
		int64_t sum = capital ? int64_t(gain) * capital_desire * 1000 : 0;
		auto const& here = map[p];
		sum += here.first * int64_t(std::max(0, target - here.second));
		bool border = false;
		if(p < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[p]) {
				if(q >= np) continue;
				const unsigned o = catalog.owners[q];
				if(o != id) { if(o) border = true; continue; }
				auto const& there = map[q];
				sum += there.first * int64_t(std::max(0, target - there.second));
			}
		const double factor = double(preview_ai_building_factor(catalog, id, p, fort_def, fort_def.ai_will_do, year)) / 1000.0;
		double value = (2.0 * catalog.province_profiles[p].terrain_defence + 1.0) * factor * (double(sum) / 1000.0) * (double(target) / double(gain)) / 200.0;
		value /= loans * 0.5 + 1.0;
		if(!has_fort) {
			if(border) value *= border_mult;
			if(here.second > 1) value *= next_mult;
			if(count < half) value *= 2.0 * double(half - ncap) / double(half) + 1.0;
			else value *= double(ncap - count) / double(ncap - half + 1);
		}
		if(value > best) { best = value; chosen_b = fort_b; chosen_p = p; }
	}
}
// A request on the pool fund (FUN_14011eda0: object, cost, desire). loan >= 0 is a repayment of that loan; -1 the
// building spender's choice.
struct preview_ai_request { double desire = 0, cost = 0; int loan = -1; };
// FUN_14011ba80, the loan repayment requests, on every pass of FUN_14011dc00: one per loan (country +0xde8, n = +0xdf8),
// cost = the loan's amount (+0x2c) + its interest still to pay (FUN_14086b4b0 / FUN_14086b690: amount x months left /
// 100 x interest / 12, in Q15 fixed point there), desire = REPAY_LOAN_BASE_AI_DESIRE x n / cost. With 1000 loans or more a single request of another
// kind (command 0x28b3) is made instead; not ported. Not ported either: its gate (+0x710 == -1, or +0x289b clear and
// FUN_140359e20(country, 1) == 0), not identified, taken as passing.
inline std::vector<preview_ai_request> preview_ai_loan_requests(preview_catalog const& catalog, unsigned id) {
	std::vector<preview_ai_request> out;
	auto const& loans = catalog.countries[id].military.loans;
	if(loans.empty() || loans.size() >= 1000) return out;
	const double base = catalog.defines.get("NAI.REPAY_LOAN_BASE_AI_DESIRE", 5.0) * double(loans.size());
	for(size_t i = 0; i < loans.size(); ++i) {
		auto const& l = loans[i];
		const double cost = l.amount + l.amount * l.interest / 100.0 * double(l.months) / 12.0;
		out.push_back({cost > 0 ? base / cost : -1.0, cost, int(i)});
	}
	return out;
}
// FUN_14011ee10: the requests sorted by desire are paid from the highest while their cost fits the allowance (a copy
// of the pool fund +0x404); the first that does not fit ends the pass and the rest are dropped. A repayment pays the
// loan's amount from the treasury (expense slot 16). Returns whether the building request (`building_cost`, loan -1)
// was paid; the caller starts it.
inline bool preview_ai_pay_requests(preview_catalog& catalog, unsigned id, std::vector<preview_ai_request>& requests, double building_cost = -1) {
	auto& m = catalog.countries[id].military;
	std::stable_sort(requests.begin(), requests.end(), [](auto const& a, auto const& b) { return a.desire > b.desire; });
	double allowance = m.funds[0];
	bool building = false;
	std::vector<int> repaid;
	for(auto const& r : requests) {
		if(r.cost > allowance) break;
		if(r.loan < 0) {
			if(m.treasury < building_cost) break;
			building = true;
		} else {
			const double amount = m.loans[size_t(r.loan)].amount;
			if(m.treasury < amount) break;
			m.treasury -= amount;
			m.expense_book[16] += amount;
			m.funds[0] = std::max(0.0, m.funds[0] - amount);
			repaid.push_back(r.loan);
		}
		allowance -= r.cost;
	}
	std::sort(repaid.rbegin(), repaid.rend());
	for(const int i : repaid) m.loans.erase(m.loans.begin() + i);
	if(!repaid.empty()) {
		static const bool debug = std::getenv("MERCATOR_AI_SPEND_DEBUG") != nullptr;
		if(debug) std::fprintf(stderr, "ai spend %s repaid %zu loans\n", catalog.countries[id].tag.c_str(), repaid.size());
	}
	return building;
}
inline bool preview_ai_buildings_day(preview_catalog& catalog, unsigned id, int year, std::mt19937& dice) {
	auto& k = catalog.countries[id];
	if(!k.owned || !k.capital || !k.economy.known) return false;
	// FUN_14011dc00: a country with loans sets the saving flag (command 0x3002) every pass.
	if(!k.military.loans.empty()) k.military.ai_saving = true;
	// FUN_14011dc00's schedule.
	const unsigned span = 1u + unsigned(dice() % 3u);
	// The pool fund's requests of this pass (FUN_14011eda0): the loan repayments of FUN_14011ba80 on every pass, the
	// building spender's on its days. Paid by preview_ai_pay_requests (FUN_14011ee10).
	std::vector<preview_ai_request> requests = preview_ai_loan_requests(catalog, id);
	static constexpr std::array<int, 12> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	const int of_year = int((catalog.start_days + catalog.today) % 365);
	int month = 0;
	while(month < 11 && of_year >= before[size_t(month + 1)]) ++month;
	const unsigned dom = unsigned(of_year - before[size_t(month)]);
	const unsigned slot = id % 28u;
	if(slot < dom || slot >= dom + span) return preview_ai_pay_requests(catalog, id, requests);
	// MERCATOR_AI_SPEND_DEBUG: how far the scheduled turns get (turns, past the loans gate, with a choice, funded),
	// written every 30 days.
	static const bool gate_debug = std::getenv("MERCATOR_AI_SPEND_DEBUG") != nullptr;
	static std::array<long, 4> gates{};
	static uint32_t gates_day = 0;
	if(gate_debug && catalog.today >= gates_day + 30) {
		gates_day = uint32_t(catalog.today);
		std::fprintf(stderr, "ai build gates: turns %ld loans-ok %ld chosen %ld funded %ld\n", gates[0], gates[1], gates[2], gates[3]);
	}
	++gates[0];
	auto& m = k.military;
	// Loans gate.
	double owed = 0;
	for(auto const& loan : m.loans) owed += loan.amount + loan.amount * loan.interest / 100.0 * double(loan.months) / 12.0;
	const double income = preview_ai_monthly_income(catalog, id);
	if(owed > 60.0 * income) return preview_ai_pay_requests(catalog, id, requests);
	++gates[1];
	auto& chosen_b = m.ai_build_building;
	auto& chosen_p = m.ai_build_province;
	const bool keep = chosen_b >= 0 && chosen_p && preview_can_build(catalog, chosen_p, id, size_t(chosen_b));
	if(!keep) {
		chosen_b = -1; chosen_p = 0;
		const double interest = preview_interest_rate(catalog, k);
		double threshold = 0.01;
		if(owed > 0) {
			const double loan = std::floor(preview_loan_size(catalog, id));
			const double monthly_interest = loan * interest / 100.0 / 12.0;
			const double years = monthly_interest > 0 ? std::max(3.0, std::floor(income / monthly_interest) + 1.0) : 3.0;
			const double ratio = std::round((owed / (years * std::max(1.0, loan)) + 1.0) * 1000.0);
			threshold += std::trunc(std::trunc(interest * 10.0) * ratio / 1000.0) / 1000.0;
		}
		const auto w = preview_ai_building_weights(catalog, id);
		double best = threshold;
		// Forts first (FUN_140118d20 calls FUN_1401174d0 when valuing the country's own provinces).
		{
			uint16_t fort_p = 0;
			int fort_b = -1;
			preview_ai_fort_choice(catalog, id, year, best, fort_b, fort_p);
			if(fort_b >= 0) { chosen_b = fort_b; chosen_p = fort_p; }
		}
		for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
			if(catalog.owners[p] != id) continue;
			auto const& profile = catalog.province_profiles[p];
			// The country's share of the node's power and the node's value (+0xb4 local + incoming).
			double share = 0, node_value = 0, node_power = 0;
			if(const auto node = profile.trade_node_index; node && node < catalog.trade_node_power.size()) {
				for(auto const& [c, power] : catalog.trade_node_power[node]) node_power += power;
				if(const auto found = catalog.trade_node_power[node].find(id); found != catalog.trade_node_power[node].end() && node_power > 0)
					share = std::trunc(found->second * 1000.0 / node_power) / 1000.0;
				if(node < catalog.trade_node_value.size()) node_value = catalog.trade_node_value[node];
			}
			if(!std::ranges::any_of(profile.core_countries, [&](auto c) { return c == id; })) continue; // FUN_140118470: not core
			for(size_t b = 0; b < catalog.building_defs.size(); ++b) {
				if(!preview_can_build(catalog, uint16_t(p), id, b)) continue;
				// FUN_140118470: buildings with the fort flag (+0x778, `influencing_fort`) are not valued here; forts are chosen
				// by FUN_1401174d0 (preview_ai_fort_choice, above).
				if(catalog.building_defs[b].influencing_fort) continue;
				const auto v = preview_ai_building_value(catalog, id, uint16_t(p), b, w, share, node_value, node_power, year);
				const double ratio = v.value / std::max(1.0, v.cost);
				if(ratio > best) { best = ratio; chosen_b = int(b); chosen_p = uint16_t(p); }
			}
		}
		m.ai_build_ratio = best;
	}
	// FUN_140119320: the saving flag (command 0x3002) follows the choice, so the fund split saves the treasury for it.
	m.ai_saving = chosen_b >= 0 && chosen_p;
	if(chosen_b < 0 || !chosen_p) return preview_ai_pay_requests(catalog, id, requests);
	++gates[2];
	// The request on the pool fund (FUN_14011eda0 / FUN_14011ee10): desire = the value per ducat (+0xa60) x 100
	// (141dc18c8). It goes into the queue with the loan repayments; this pass pays what fits before it.
	const double cost = preview_building_cost(catalog, id, size_t(chosen_b), chosen_p);
	requests.push_back({m.ai_build_ratio * 100.0, cost, -1});
	if(!preview_ai_pay_requests(catalog, id, requests, cost)) {
		if(static long shown = 0; gate_debug && m.treasury >= cost && !catalog.primitive_tech_groups.contains(k.technology_group_key) && shown++ < 60)
			std::fprintf(stderr, "ai build unfunded %s %s cost %.1f pool %.1f land %.1f navy %.1f savings %.1f cap %.1f wants %d treasury %.1f income %.2f\n", k.tag.c_str(),
				catalog.building_defs[size_t(chosen_b)].key.c_str(), cost, m.funds[0], m.funds[1], m.funds[2], m.funds[3], m.savings_cap, int(m.wants_regiments), m.treasury, income);
		return false;
	}
	++gates[3];
	if(!preview_start_building(catalog, chosen_p, id, size_t(chosen_b))) return false;
	m.funds[0] -= cost;
	static const bool debug = std::getenv("MERCATOR_AI_SPEND_DEBUG") != nullptr;
	if(debug) std::fprintf(stderr, "ai spend %s building %s in %u cost %.1f\n", k.tag.c_str(), catalog.building_defs[size_t(chosen_b)].key.c_str(), unsigned(chosen_p), cost);
	chosen_b = -1; chosen_p = 0;
	return true;
}
}
}
