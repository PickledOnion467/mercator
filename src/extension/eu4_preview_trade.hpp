#pragma once
// EU4's trade, as recovered from eu4.exe and checked against the 1444 save (docs/EU4_TRADE_FINDINGS.md). Monthly:
//  - a node's local value is its provinces' goods x price / 12;
//  - a country's power in a node is its provinces' trade power there (0.2 x development + centre of trade, x (1 + coastal
//    25% + mercantilism 2% a point), autonomy not modelled), plus TRADE_CAPITAL_POWER (5) and caravan power (development / 3,
//    2-50) in the node of its capital;
//  - countries collect in their home node (their capital's); with no merchants placed (the start), that is all;
//  - a node keeps collectors' power / (collectors' + pull power) of its total (local + incoming), where pull power is the
//    power of non-collectors whose home node lies downstream; the rest is split evenly over its outgoing links;
//  - each collector takes its power share of what is kept, x (1 + trade efficiency), where trade efficiency is the
//    country's modifier (technology included) plus the Burghers' 20% x their influence;
//  - a merchant outside the home node adds MERCHANT_MAX_POWER_BONUS (2) power. Collecting there halves the country's power
//    (TRADE_NON_CAPITAL_OFFICE -0.5) and adds TRADE_MERCHANT_PRESENT (10%) to its income there; steering counts its power
//    as pull and sends the outgoing value along its link, the links sharing in proportion to the steering power (evenly
//    when nobody steers), with TRADE_ADDED_VALUE_MODIFER (5%) added to steered value.
// Not modelled: light ships protecting trade, trade companies, goods' trade power modifiers, merchant travel time.
#include <queue>

namespace extension {
namespace {
struct preview_trade_result {
	std::vector<double> income;        // per country, ducats a month
	std::vector<double> node_value;    // per node: local + incoming
	std::vector<double> node_retained; // per node: what its collectors share
	std::vector<std::unordered_map<unsigned, double>> power; // per node: country -> trade power
};

inline double preview_province_trade_power(preview_catalog const& catalog, uint16_t p) {
	if(p >= catalog.province_profiles.size()) return 0;
	auto const& profile = catalog.province_profiles[p];
	if(profile.kind != preview_province_kind::land) return 0;
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	static constexpr std::array<double, 4> center{0, 5, 10, 25}; // common/centers_of_trade levels 1-3
	// province_trade_power_value (trade company investments): a flat term added to the base (inferred, like EU4's tooltip).
	const double flat = p < catalog.province_trade_power_value.size() ? catalog.province_trade_power_value[p] : 0.0;
	const double base = .2 * development + center[std::min<size_t>(3, profile.center_of_trade)] + flat + profile.goods_trade_power_value;
	// The owner's mercantilism (history; 10 by default): global_prov_trade_power_modifier 2.0 x mercantilism%. 1445 save:
	// Memmingen (25) has 3.900 = 0.2 x 13 x 1.5.
	const unsigned holder = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	const double mercantilism = holder && holder < catalog.countries.size() ? catalog.countries[holder].mercantilism : 10.0;
	// The trade good's province block: province_trade_power_modifier (fur, tobacco, dyes +0.1, cloves +0.2) and
	// province_trade_power_value (silk +2). 1445 save: Swedish fur provinces 0.767, 8% above Mercator without it.
	double modifier = 1.0 + (profile.coastal ? .25 : 0.0) + .02 * mercantilism + profile.goods_trade_power_modifier;
	// The owner's other global_prov_trade_power_modifier (ideas, reforms ...).
	if(holder && holder < catalog.countries.size())
		if(const auto found = catalog.countries[holder].start_modifiers.find("global_prov_trade_power_modifier"); found != catalog.countries[holder].start_modifiers.end())
			modifier += found->second;
	// A province in a trade company has the static modifier in_trade_company (province_trade_power_modifier +1.0 in
	// common/static_modifiers), added with the other trade power modifiers.
	if(p < catalog.in_trade_company.size() && catalog.in_trade_company[p])
		for(auto const& [key, value] : catalog.in_trade_company_modifiers)
			if(key == "province_trade_power_modifier") modifier += value;
	// local_autonomy_multiplicative's province_trade_power_modifier (-0.5): x (1 - 0.5 x autonomy), a capital at 0.
	const bool capital = holder && holder < catalog.countries.size() && catalog.countries[holder].capital == p;
	return base * modifier * (1.0 - 0.5 * (capital ? 0.0 : profile.local_autonomy) / 100.0);
}

inline double preview_trade_efficiency(preview_country const& country) {
	double efficiency = 0;
	if(const auto found = country.start_modifiers.find("trade_efficiency"); found != country.start_modifiers.end()) efficiency += found->second;
	// The burghers' trade efficiency comes in with the estates' country modifiers (preview_sync_estate_modifiers).
	return efficiency;
}

inline preview_trade_result preview_compute_trade(preview_catalog const& catalog) {
	preview_trade_result result;
	const size_t nodes = catalog.trade_outgoing.size(), countries = catalog.countries.size();
	result.income.assign(countries, 0.0);
	result.node_value.assign(nodes, 0.0);
	result.node_retained.assign(nodes, 0.0);
	if(nodes < 2) return result;
	std::vector<double> local(nodes, 0.0);
	// power[node][country]
	std::vector<std::unordered_map<unsigned, double>> power(nodes);
	std::vector<double> development(countries, 0.0);
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
		auto const& profile = catalog.province_profiles[p];
		const auto node = profile.trade_node_index;
		const auto owner = catalog.owners[p];
		if(owner < countries) development[owner] += profile.development[0] + profile.development[1] + profile.development[2];
		if(!node || node >= nodes) continue;
		if(p < catalog.province_trade_value.size()) local[node] += catalog.province_trade_value[p] / 12.0;
		if(owner && owner < countries) power[node][owner] += preview_province_trade_power(catalog, uint16_t(p));
	}
	// Upstream propagation (FUN_140b5fd20): a country's province trade power in a node / TRADE_PROPAGATE_DIVIDER (5) is added
	// to each node that sends trade into it, when at least TRADE_PROPAGATE_THRESHOLD (2); only province power propagates,
	// not again from upstream (1445 save: the Aztecs' 21.181 in Mexico gives 4.236 in Rio Grande; 221 of 230 such entries).
	{
		const auto province_power = power;
		for(size_t u = 1; u < nodes; ++u)
			for(const auto n : catalog.trade_outgoing[u]) {
				if(n >= nodes) continue;
				for(auto const& [c, value] : province_power[n])
					if(value / 5.0 >= 2.0) power[u][c] += value / 5.0;
			}
	}
	std::vector<uint16_t> home(countries, 0);
	for(size_t c = 1; c < countries; ++c) {
		auto const& country = catalog.countries[c];
		if(!country.capital || country.capital >= catalog.province_profiles.size() || country.capital >= catalog.owners.size() ||
				catalog.owners[country.capital] != c) continue;
		const auto node = catalog.province_profiles[country.capital].trade_node_index;
		if(!node || node >= nodes) continue;
		home[c] = node;
		// TRADE_CAPITAL_POWER (5) in the home node, and caravan power only in an inland node (common/tradenodes inland =
		// yes; 1445 save: Mewar's home Gujarat has its province power + 5, Rwanda's inland African Great Lakes + 5 + 6).
		double caravan = node < catalog.trade_node_inland.size() && catalog.trade_node_inland[node] ? std::clamp(development[c] / 3.0, 2.0, 50.0) : 0.0;
		if(const auto found = country.start_modifiers.find("caravan_power"); found != country.start_modifiers.end()) caravan *= 1.0 + found->second;
		power[node][unsigned(c)] += 5.0 + caravan;
	}
	// Light ships protecting trade (TP_SHIP_POWER): each ship's trade_power x its hull strength, in the node of its sea zone.
	for(auto const& fleet : catalog.armies) {
		if(!fleet.navy || !fleet.protect_trade || fleet.owner >= countries || fleet.location >= catalog.province_profiles.size()) continue;
		const auto node = catalog.province_profiles[fleet.location].trade_node_index;
		if(!node || node >= nodes) continue;
		double ships = 0;
		for(auto const& ship : fleet.units) ships += catalog.unit_types[ship.type].trade_power * ship.strength;
		if(ships > 0) power[node][fleet.owner] += ships;
	}
	// Event trade modifiers (add_trade_modifier): their power in the node while they last (counted as flat power, as the
	// caravans; whether trade power modifiers scale them is not traced).
	for(auto const& m : catalog.trade_modifiers)
		if(m.node && m.node < nodes && m.country < countries && m.until > int(catalog.today)) power[m.node][m.country] += m.power;
	// Merchants: (country, node) -> collecting outside home, and steering power per node and link.
	std::vector<std::unordered_map<unsigned, bool>> collecting(nodes);
	std::vector<std::unordered_map<unsigned, uint16_t>> steering(nodes);
	for(size_t c = 1; c < countries; ++c)
		for(auto const& m : catalog.countries[c].merchants_placed) {
			if(!m.node || m.node >= nodes || m.node == home[c] || m.days_left) continue;
			power[m.node][unsigned(c)] += 2.0;
			if(m.steer) steering[m.node][unsigned(c)] = m.direction;
			else collecting[m.node][unsigned(c)] = true;
		}
	// Trade power modifiers on all of a country's power in a node (the save's val = max_pow x max_demand): x (1 +
	// global_trade_power (prestige, ideas ...) + TRADE_POWER_HOME_BONUS (0.1) in its home node). 1445 save: Sweden 0.996
	// everywhere and 1.096 at home, Denmark 1.011 / 1.111, England 1.067 / 1.167. The halving away from home when collecting
	// is applied below (effective). Not traced.
	for(size_t n = 1; n < nodes; ++n)
		for(auto& [c, value] : power[n]) {
			if(c >= countries) continue;
			auto const& modifiers = catalog.countries[c].start_modifiers;
			const auto found = modifiers.find("global_trade_power");
			const double factor = 1.0 + (found != modifiers.end() ? found->second : 0.0) + (home[c] == n ? 0.1 : 0.0);
			value *= std::max(0.0, factor);
		}
	// Enforced trade power transfers (the 1444 save's transfer_trade_power entries, amount 0.5, made on the start day): a
	// trade league member to its leader, and a subject whose type has transfer_trade_power, or transfer_trade_if_merchant_
	// republic with a merchant republic overlord (vassals Naxos -> Venice, Sofala -> Kilwa), to its overlord. Half the
	// country's power moves in every node where it has power (1445 save: HAM 37.640 of 75.381 to HSA in Lubeck; Naxos to
	// Venice in Crimea, where Venice has no power of its own). The transfer mechanics are not traced.
	const auto is_merchant_republic = [&](unsigned c) {
		return std::ranges::any_of(catalog.countries[c].reform_keys, [&](std::string const& r) {
			const auto found = catalog.reform_data_by_key.find(r);
			return found != catalog.reform_data_by_key.end() && std::ranges::find(found->second.attributes, std::string("is_merchant_republic")) != found->second.attributes.end();
		});
	};
	std::vector<unsigned> receiver(countries, 0);
	for(unsigned c = 1; c < countries; ++c) {
		auto const& k = catalog.countries[c];
		if(k.trade_league_leader && k.trade_league_leader < countries) receiver[c] = k.trade_league_leader;
		else if(k.overlord && k.overlord < countries)
			if(const auto t = catalog.subject_trade_transfer.find(k.subject_type); t != catalog.subject_trade_transfer.end())
				if(t->second.first || (t->second.second && is_merchant_republic(k.overlord))) receiver[c] = k.overlord;
	}
	for(size_t n = 1; n < nodes; ++n) {
		std::vector<std::pair<unsigned, double>> moves;
		for(auto const& [c, value] : power[n]) if(c < countries && receiver[c] && value > 0) moves.emplace_back(c, value * .5);
		for(auto const& [c, amount] : moves) { power[n][c] -= amount; power[n][receiver[c]] += amount; }
	}
	const auto collects = [&](uint16_t n, unsigned c) { return home[c] == n || collecting[n].contains(c); };
	const auto effective = [&](uint16_t n, unsigned c, double value) { return home[c] != n && collecting[n].contains(c) ? value * .5 : value; };
	// Downstream reachability, for pull power.
	std::vector<std::vector<uint8_t>> downstream(nodes, std::vector<uint8_t>(nodes, 0));
	for(size_t n = 1; n < nodes; ++n) {
		std::vector<uint16_t> stack(catalog.trade_outgoing[n].begin(), catalog.trade_outgoing[n].end());
		while(!stack.empty()) {
			const auto m = stack.back();
			stack.pop_back();
			if(m >= nodes || downstream[n][m]) continue;
			downstream[n][m] = 1;
			for(const auto next : catalog.trade_outgoing[m]) stack.push_back(next);
		}
	}
	// Upstream before downstream (Kahn's order).
	std::vector<unsigned> incoming_links(nodes, 0);
	for(size_t n = 1; n < nodes; ++n)
		for(const auto m : catalog.trade_outgoing[n]) if(m < nodes) ++incoming_links[m];
	std::queue<uint16_t> ready;
	for(size_t n = 1; n < nodes; ++n) if(!incoming_links[n]) ready.push(uint16_t(n));
	std::vector<double> incoming(nodes, 0.0);
	while(!ready.empty()) {
		const auto n = ready.front();
		ready.pop();
		double collectors = 0, pull = 0;
		const auto& out = catalog.trade_outgoing[n];
		std::vector<double> steer(out.size(), 0.0);
		for(auto const& [c, value] : power[n]) {
			if(collects(n, c)) collectors += effective(n, c, value);
			else if(const auto s = steering[n].find(c); s != steering[n].end()) {
				pull += value;
				if(s->second < steer.size()) steer[s->second] += value;
			} else if(home[c] && downstream[n][home[c]]) pull += value;
		}
		const double total = local[n] + incoming[n];
		const double retention = out.empty() ? 1.0 : collectors + pull > 0 ? collectors / (collectors + pull) : 0.0;
		const double kept = total * retention;
		result.node_value[n] = total;
		result.node_retained[n] = kept;
		if(!out.empty()) {
			const double sent = total * (1.0 - retention);
			double steered = 0;
			for(const auto v : steer) steered += v;
			for(size_t k = 0; k < out.size(); ++k)
				if(out[k] < nodes)
					incoming[out[k]] += steered > 0 ? sent * steer[k] / steered * 1.05 : sent / double(out.size());
		}
		if(collectors > 0)
			for(auto const& [c, value] : power[n])
				if(collects(n, c))
					result.income[c] += effective(n, c, value) / collectors * kept *
						(1.0 + preview_trade_efficiency(catalog.countries[c]) + (home[c] != n ? .1 : 0.0));
		for(const auto m : out)
			if(m < nodes && --incoming_links[m] == 0) ready.push(m);
	}
	result.power = std::move(power);
	return result;
}
// Days a merchant takes from the capital to a node (eu4.exe FUN_14025c560): the great-circle distance in map pixels between
// the capital and the node's location / MERCHANT_SPEED (20), x (1 + envoy travel time), at least 1 and at most 100.
inline uint16_t preview_merchant_days(preview_catalog const& catalog, unsigned country, uint16_t node) {
	if(country >= catalog.countries.size() || node >= catalog.trade_node_location.size()) return 1;
	const auto capital = catalog.countries[country].capital;
	uint16_t target = 0;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
		if(catalog.province_profiles[p].original_id == catalog.trade_node_location[node]) { target = uint16_t(p); break; }
	if(!capital || !target || capital >= catalog.army_positions.size() || target >= catalog.army_positions.size()) return 1;
	const auto where = [&](uint16_t p) {
		const auto at = catalog.army_positions[p];
		return glm::vec2(glm::radians(72.f - at.y * 132.f), glm::radians(at.x * 360.f - 180.f));
	};
	const auto a = where(capital), b = where(target);
	const double h = std::pow(std::sin((b.x - a.x) / 2.0), 2.0) + std::cos(a.x) * std::cos(b.x) * std::pow(std::sin((b.y - a.y) / 2.0), 2.0);
	const double pixels = 2.0 * std::asin(std::sqrt(std::clamp(h, 0.0, 1.0))) * 5632.0 / (2.0 * 3.14159265358979323846);
	double modifier = 0;
	if(const auto found = catalog.countries[country].start_modifiers.find("envoy_travel_time"); found != catalog.countries[country].start_modifiers.end())
		modifier = found->second;
	return uint16_t(std::clamp(pixels / 20.0 * (1.0 + modifier), 1.0, 100.0));
}
// Stores this month's trade in the catalog (income per country, node values, power per node).
// Trading bonus (FUN_14037ee90): a country has it in a good when its traded amount of the good (country +0xc8) is at
// least TRADED_FRACTION_FOR_BONUS (20%) of the world's (the good's record in the trade goods manager, game +0x25d0); a
// country that has it keeps it down to 75% of that (15%). How the traded amount is filled is not traced. Approximation
// (not eu4.exe's): the sum over trade nodes of the country's share of the node's trade power x the node's local value
// of the good (its provinces' goods produced x price). Against the 1445 save, which has Ming at 34% in tea and chinaware
// and Sunda at 20% in cloves and nobody else at 20%: chinaware Ming 34%, tea Ming 40%, cloves Sunda 27% - and Majapahit
// 26% in cloves, which the save does not have.
inline void preview_trading_bonus_month(preview_catalog& catalog) {
	const auto trade = preview_compute_trade(catalog);
	std::vector<std::unordered_map<std::string, double>> node_goods(trade.power.size());
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.province_trade_value.size(); ++p) {
		auto const& pr = catalog.province_profiles[p];
		if(pr.trade_node_index && pr.trade_node_index < node_goods.size() && !pr.goods_key.empty())
			node_goods[pr.trade_node_index][pr.goods_key] += catalog.province_trade_value[p];
	}
	catalog.trade_power_share.assign(trade.power.size(), {});
	for(size_t n = 1; n < trade.power.size(); ++n) {
		double total = 0;
		for(auto const& [k, v] : trade.power[n]) total += v;
		if(total > 0) for(auto const& [k, v] : trade.power[n]) catalog.trade_power_share[n][k] = v / total;
	}
	std::unordered_map<std::string, std::unordered_map<unsigned, double>> traded;
	std::unordered_map<std::string, double> world;
	for(size_t n = 1; n < trade.power.size(); ++n) {
		double total = 0;
		for(auto const& [k, v] : trade.power[n]) total += v;
		for(auto const& [g, v] : node_goods[n]) {
			world[g] += v;
			if(total > 0) for(auto const& [k, power] : trade.power[n]) traded[g][k] += v * power / total;
		}
	}
	std::unordered_map<std::string, std::vector<unsigned>> holders;
	catalog.traded_share.clear();
	for(auto const& [g, by_country] : traded) {
		if(world[g] <= 0) continue;
		for(auto const& [k, v] : by_country) catalog.traded_share[g][k] = v / world[g];
		auto const& before = catalog.trading_bonus[g];
		for(auto const& [k, v] : by_country) {
			const bool had = std::ranges::find(before, k) != before.end();
			if(v / world[g] >= (had ? .15 : .20)) holders[g].push_back(k);
		}
	}
	catalog.trading_bonus = std::move(holders);
	catalog.trading_bonus_ready = true;
}
inline void preview_refresh_trade(preview_catalog& catalog) {
	auto result = preview_compute_trade(catalog);
	catalog.country_trade_income = std::move(result.income);
	catalog.trade_node_retained = result.node_retained;
	catalog.trade_node_value = std::move(result.node_value);
	catalog.trade_node_power = std::move(result.power);
}
}
}
