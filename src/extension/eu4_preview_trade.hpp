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
//  - a merchant adds MERCHANT_MAX_POWER_BONUS (2) power, and collecting TRADE_MERCHANT_PRESENT (10%) to the income there
//    (in the home node too). Collecting away from home halves the country's power (TRADE_NON_CAPITAL_OFFICE -0.5); steering counts its power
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
	std::vector<std::vector<double>> node_split; // per node: the share of its outgoing value sent along each link
	std::vector<std::unordered_map<unsigned, double>> power; // per node: country -> trade power
	// For the trade view's node rows (countrytradeview trade_node_item, FUN_14101d7c0): per node, what each collecting
	// country earns there (FUN_140b58e90) and what each country pulling trade out of it sends on (FUN_140b5b4b0: its power
	// / the node's pulling power x the value leaving the node).
	std::vector<std::unordered_map<unsigned, double>> node_collected, node_steered;
};

// The country a province's trade power counts for: its controller when another country occupies it, else its owner.
inline unsigned preview_trade_power_holder(preview_catalog const& catalog, size_t p) {
	const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	const unsigned controller = p < catalog.controllers.size() ? catalog.controllers[p] : 0u;
	return owner && controller && controller != owner && controller < catalog.countries.size() ? controller : owner;
}
inline double preview_province_trade_power(preview_catalog const& catalog, uint16_t p, double extra_flat = 0.0, double extra_modifier = 0.0) {
	if(p >= catalog.province_profiles.size()) return 0;
	auto const& profile = catalog.province_profiles[p];
	if(profile.kind != preview_province_kind::land) return 0;
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	static constexpr std::array<double, 4> center{0, 5, 10, 25}; // common/centers_of_trade levels 1-3
	// province_trade_power_value (trade company investments): a flat term added to the base (inferred, like EU4's tooltip).
	double flat = p < catalog.province_trade_power_value.size() ? catalog.province_trade_power_value[p] : 0.0;
	// The history's permanent province modifiers: the estuaries' province_trade_power_value 10 (elbe_estuary_modifier ...).
	// 1445 save: all 49 estuary provinces have it (Hamburg 41.65 = (0.2 x 19 + 10 + 10) x 1.75), and none had it here.
	double history_modifier = 0;
	for(auto const& name : profile.modifiers)
		if(const auto found = catalog.named_modifiers.find(name); found != catalog.named_modifiers.end())
			for(auto const& [key, value] : found->second) {
				if(key == "province_trade_power_value") flat += value;
				else if(key == "province_trade_power_modifier") history_modifier += value;
			}
	const double base = .2 * development + center[std::min<size_t>(3, profile.center_of_trade)] + flat + extra_flat + profile.goods_trade_power_value;
	// The owner's mercantilism (history; 10 by default): global_prov_trade_power_modifier 2.0 x mercantilism%. 1445 save:
	// Memmingen (25) has 3.900 = 0.2 x 13 x 1.5.
	const unsigned holder = preview_trade_power_holder(catalog, p);
	const double mercantilism = holder && holder < catalog.countries.size() ? catalog.countries[holder].mercantilism : 10.0;
	// The trade good's province block: province_trade_power_modifier (fur, tobacco, dyes +0.1, cloves +0.2) and
	// province_trade_power_value (silk +2). 1445 save: Swedish fur provinces 0.767, 8% above Mercator without it.
	double modifier = 1.0 + (profile.coastal ? .25 : 0.0) + .02 * mercantilism + profile.goods_trade_power_modifier + history_modifier + extra_modifier;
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
	// The capital (autonomy 0) is the owner's, also while another country occupies it.
	const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	const bool capital = owner && owner < catalog.countries.size() && catalog.countries[owner].capital == p;
	// The static modifiers occupied (-0.5) and under_siege (-0.25) add their province_trade_power_modifier to the sum, like
	// every local modifier. An occupied province counts for its controller, with the controller's modifiers. Live
	// observations in original EU4 1446 (Harbor #275, #277, #278; the code is not traced): KAZ occupying PRM's capital Perm
	// (dev 8, centre 1, KAZ mercantilism 9) gains 6.6 x (1 + 0.18 - 0.5) = 4.488 and PRM loses its 7.920; four besieged
	// provinces lose exactly 0.25 x their base (Novgorod, dev 20 and a level-2 centre: 0.25 x (4 + 10) = 3.5). The
	// static modifier blockaded (-1, preview_update_blockades) adds the same way (inferred from the other two; not
	// observed live), so a blockaded port with no other modifiers has none.
	if(holder && holder != owner) modifier += catalog.occupied_trade_power;
	if(std::ranges::any_of(catalog.sieges, [&](auto const& s) { return s.province == p; })) modifier += catalog.under_siege_trade_power;
	if(p < catalog.province_blockaded.size() && catalog.province_blockaded[p]) modifier += catalog.blockaded_trade_power;
	return base * std::max(0.0, modifier) * (1.0 - 0.5 * (capital ? 0.0 : preview_effective_autonomy(catalog, p)) / 100.0);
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
	result.node_collected.assign(nodes, {});
	result.node_steered.assign(nodes, {});
	result.node_split.assign(nodes, {});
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
		if(const unsigned holder = preview_trade_power_holder(catalog, p); holder && holder < countries) power[node][holder] += preview_province_trade_power(catalog, uint16_t(p));
	}
	// Upstream propagation (FUN_140b5fd20): a country's province trade power in a node / TRADE_PROPAGATE_DIVIDER (5) is added
	// to each node that sends trade into it, when at least TRADE_PROPAGATE_THRESHOLD (2); only province power propagates,
	// not again from upstream (1445 save: the Aztecs' 21.181 in Mexico gives 4.236 in Rio Grande; 221 of 230 such entries).
	// Only along an active link (FUN_140b4dd80 sets node U's byte for its link U -> N): a country with power in N has
	// discovered U's location province (its discovered-by mask, when the province tracks discovery). 1445 save: none
	// propagates along 20 links such as the Caribbean or Ivory Coast into Sevilla, Bordeaux and the English Channel.
	// Mercator's test: owning the province, or the province's history discovered_by naming the country's tag or
	// technology group (discovery during play is not modelled); the countries with province power in N stand in for
	// "power in N".
	{
		const auto province_power = power;
		std::unordered_map<uint16_t, uint16_t> compact_of;
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p) compact_of.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
		const auto knows = [&](unsigned c, size_t u) {
			if(u >= catalog.trade_node_location.size() || c >= countries) return true;
			const auto found = compact_of.find(catalog.trade_node_location[u]);
			if(found == compact_of.end()) return true;
			const auto p = found->second;
			if(p < catalog.owners.size() && catalog.owners[p] == c) return true;
			auto const& k = catalog.countries[c];
			return std::ranges::any_of(catalog.province_profiles[p].discovered_by, [&](std::string const& d) { return d == k.tag || d == k.technology_group_key; });
		};
		for(size_t u = 1; u < nodes; ++u)
			for(const auto n : catalog.trade_outgoing[u]) {
				if(n >= nodes) continue;
				const bool active = std::ranges::any_of(province_power[n], [&](auto const& e) { return e.second > 0 && knows(e.first, u); });
				if(!active) continue;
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
		power[node][unsigned(c)] += catalog.defines.get("NEconomy.TRADE_CAPITAL_POWER", 5.0) + caravan;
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
	std::vector<uint8_t> home_merchant(countries, 0);
	for(size_t c = 1; c < countries; ++c)
		for(auto const& m : catalog.countries[c].merchants_placed) {
			if(!m.node || m.node >= nodes || m.days_left) continue;
			// MERCHANT_MAX_POWER_BONUS (2) + the country's placed_merchant_power (arabic_plutocracy_reform 5: the 1445 save's
			// ORM and OMA steering merchants carry 5 more than the rest).
			{
				double bonus = catalog.defines.get("NEconomy.MERCHANT_MAX_POWER_BONUS", 2.0);
				if(const auto f = catalog.countries[c].start_modifiers.find("placed_merchant_power"); f != catalog.countries[c].start_modifiers.end()) bonus += f->second;
				power[m.node][unsigned(c)] += bonus;
			}
			// A merchant in the home node collects there anyway; it adds the power bonus and TRADE_MERCHANT_PRESENT (1445
			// save: RWA max_pow 17.32 = province 4.32 + capital 5 + caravan 6 + 2; money / total 1.196 for RWA, 1.193 BUU).
			if(m.node == home[c]) { home_merchant[c] = 1; continue; }
			if(m.steer) {
				steering[m.node][unsigned(c)] = m.direction;
				// A steering merchant also brings the country's caravan power (development / 3, 2-50, x (1 + caravan_power))
				// when the node or the country's home node is inland. Inferred from the 1445 save, not traced: max_pow - province
				// - ship - transfers - 2 - upstream propagation is the caravan power for 468 of 499 steering merchants (ENG in
				// Champagne, VEN in Wien and LIT in Crimea 50, TIM in Samarkand 47.33, BOH in Wien 39.67), and 0 when both nodes
				// are at sea (AYU in Burma, HSA in Lubeck). Collecting merchants get none (17 of 25 would otherwise be wrong).
				const bool inland_here = m.node < catalog.trade_node_inland.size() && catalog.trade_node_inland[m.node];
				const bool inland_home = home[c] && home[c] < catalog.trade_node_inland.size() && catalog.trade_node_inland[home[c]];
				if(inland_here || inland_home) {
					double caravan = std::clamp(development[c] / 3.0, 2.0, 50.0);
					if(const auto found = catalog.countries[c].start_modifiers.find("caravan_power"); found != catalog.countries[c].start_modifiers.end()) caravan *= 1.0 + found->second;
					power[m.node][unsigned(c)] += caravan;
				}
			} else collecting[m.node][unsigned(c)] = true;
		}
	// Trade power modifiers on all of a country's power in a node (the save's val = max_pow x max_demand): x (1 +
	// global_trade_power (prestige, ideas ...) + the home bonus in its home node). The halving away from home when collecting
	// is applied below (effective).
	// The home bonus (FUN_1402f2610, the TRADEPOWERBONUS tooltip): none when any of the country's placed merchants collects
	// away from home (TRADEPOWERBONUS_NONE); otherwise TRADE_POWER_HOME_BONUS (0.1) per placed merchant that steers, at most
	// TRADE_POWER_HOME_BONUS_MAX (1). 1445 save, home demand less the country's demand elsewhere: 0 for 309 countries with
	// a home merchant and no steering one, 0.1 for 167 with one steering, 0.2 for 107 + 40 with two.
	std::vector<double> home_bonus(countries, 0.0);
	for(size_t c = 1; c < countries; ++c) {
		int steer = 0;
		bool away_collector = false;
		for(auto const& m : catalog.countries[c].merchants_placed) {
			if(!m.node || m.node >= nodes || m.days_left || m.node == home[c]) continue;
			if(m.steer) ++steer;
			else away_collector = true;
		}
		home_bonus[c] = away_collector ? 0.0 : std::min(1.0, 0.1 * steer);
	}
	for(size_t n = 1; n < nodes; ++n)
		for(auto& [c, value] : power[n]) {
			if(c >= countries) continue;
			auto const& modifiers = catalog.countries[c].start_modifiers;
			const auto found = modifiers.find("global_trade_power");
			const double factor = 1.0 + (found != modifiers.end() ? found->second : 0.0) + (home[c] == n ? home_bonus[c] : 0.0);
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
		// Comparison runs: a transfer the save's AI agreed after the start, from its date (1445 save: BLM to SUN, MNA to MGD ...;
		// their provinces' goods were 21-24% low without it, through bonus_from_merchant_republics' node share).
		if(!receiver[c] && k.transfer_trade_to && k.transfer_trade_to < countries && int(catalog.today) >= k.transfer_trade_day) receiver[c] = k.transfer_trade_to;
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
			result.node_split[n].assign(out.size(), 0.0);
			for(size_t k = 0; k < out.size(); ++k) {
				result.node_split[n][k] = steered > 0 ? steer[k] / steered : 1.0 / double(out.size());
				if(out[k] < nodes)
					incoming[out[k]] += steered > 0 ? sent * steer[k] / steered * 1.05 : sent / double(out.size());
			}
		}
		for(auto const& [c, value] : power[n])
			if(collects(n, c)) {
				const double earned = collectors > 0 ? effective(n, c, value) / collectors * kept *
					(1.0 + preview_trade_efficiency(catalog.countries[c]) + (home[c] != n || home_merchant[c] ? .1 : 0.0)) : 0.0;
				result.income[c] += earned;
				result.node_collected[n][c] = earned;
			} else if(pull > 0 && value > 0 && (steering[n].contains(c) || (home[c] && downstream[n][home[c]])))
				result.node_steered[n][c] = value / pull * (total - kept);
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
	catalog.trade_node_split = result.node_split;
	catalog.trade_node_value = std::move(result.node_value);
	catalog.trade_node_power = std::move(result.power);
	catalog.trade_node_collected = std::move(result.node_collected);
	catalog.trade_node_steered = std::move(result.node_steered);
}
// The AI's merchants (eu4.exe ai_financial.cpp: FUN_1401b82b0 -> FUN_1401bc1e0). Each AI country re-evaluates every 10 + rand
// % 15 days: it values every trade node (FUN_1401bd6c0, below), takes the best one it can send a merchant to (FUN_1401be790:
// no merchant of its own there yet, in trade range, and either a steering target or trade power there), and sends a free
// merchant there; with none free it moves its worst-valued merchant (FUN_1401bd350) when the best node is worth more than
// 1.5 x (DAT_141dc1718) that one, and recalls it when its value is negative. Nothing is sent while one of its merchants is
// still travelling. Country-node entry fields (0xc0 bytes): +0xac steering (save type=1), +0xad home (has_capital), +0xae
// a merchant there (has_trader).
// Node value for country c (FUN_1401bd6c0), V = the node's value (local + incoming), the country's power P (0 without):
//  - in its home node (entry +0xad): V x TRADE_MERCHANT_PRESENT (0.1) x (5 inland or with
//    fewer than 20 light ships, 2 below 40, 1 below 60, else 0.5); then as when collecting:
//  - collecting (c collects there, or no node where c collects lies downstream): nothing without power; V x P / total
//    power, and away from home x (1.5 - (TRADE_NON_CAPITAL_OFFICE (-0.5) + reduced_trade_penalty_on_non_main_
//    tradenode));
//  - steering (a node where c collects lies downstream): only when an outgoing link leads to its home or a node where it has
//    a merchant, or to a node with one exit that leads on to where it collects; nothing with a single exit and power of its
//    own. V plus, for each node sending into it, c's power share there x that node's value; x 0.5 when no outgoing link
//    leads home (0.75 when one leads to its collecting merchant); x (more than one exit: max(0.2, TRADE_ADDED_VALUE_
//    MODIFER (0.05) + (P + MERCHANT_MAX_POWER_BONUS (2)) / total), else 0.05) x max(0.5, 1 - (total - P) / 1000).
// The steering direction (the first part of FUN_1401bc1e0): per outgoing link, (c's power share there x 1000 + 100) x 100
// to its home (else x 10 to its collecting merchant) x 2 where c has the most power x 2 where it has a merchant,
// or x 1.5 where the target has a single exit. Approximated or left out: trade range (the distance in map pixels from an owned
// province to the node's location, as the trade page), a trade league leader's power taken off the total, the node flag
// (+0xb4) that multiplies the steering value by 1.5, caravan power replacing the power bonus inland, the light-ship halving of the direction score and the protection of
// merchants that feed another merchant from being moved.
// The trade range (FUN_1403503d0): the diplomatic technology's trade_range (country +0x2440 +0x54) x (1 +
// trade_range_modifier).
inline double preview_trade_range(preview_catalog const& catalog, preview_country const& k) {
	double range = 0;
	if(catalog.technologies.size() > 1)
		for(size_t i = 0; i <= k.tech[1] && i < catalog.technologies[1].size(); ++i)
			for(auto const& [name, value] : catalog.technologies[1][i].modifiers) if(name == "trade_range") range += value;
	return range * (1 + k.trade_range_bonus);
}
// Whether country c may reach node n (FUN_1403532c0's TRADER_NOT_DISCOVERED and TRADER_IN_RANGE): its home node or a node
// holding one of its provinces always; otherwise the node's location province must be discovered by c and lie within
// the range of one of c's provinces (map pixels). `own`: c's province positions in pixels; `compact_of`: original ids.
inline bool preview_trade_node_reachable(preview_catalog const& catalog, unsigned c, size_t n, size_t home, double range,
		std::vector<glm::vec2> const& own, std::unordered_map<uint16_t, uint16_t> const& compact_of) {
	if(n == home) return true;
	for(const size_t p : preview_provinces_of(catalog.owners, c, catalog.province_profiles.size()))
		if(catalog.owners[p] == c && catalog.province_profiles[p].trade_node_index == n) return true;
	const auto found = n < catalog.trade_node_location.size() ? compact_of.find(catalog.trade_node_location[n]) : compact_of.end();
	if(found == compact_of.end() || found->second >= catalog.army_positions.size() || catalog.army_positions[found->second].x < 0.f) return false;
	// Discovery is taken from the history's discovered_by (technology group or tag) or ownership; discovery during play
	// is not modelled.
	auto const& loc = catalog.province_profiles[found->second];
	auto const& k = catalog.countries[c];
	const bool known = (found->second < catalog.owners.size() && catalog.owners[found->second] == c) ||
		std::ranges::any_of(loc.discovered_by, [&](std::string const& d) { return d == k.tag || d == k.technology_group_key; });
	if(!known) return false;
	const auto at = glm::vec2(catalog.army_positions[found->second].x * 5632.f, catalog.army_positions[found->second].y * 2048.f);
	return std::ranges::any_of(own, [&](glm::vec2 o) { return glm::distance(o, at) <= range; });
}
inline void preview_ai_merchants(preview_catalog& catalog, unsigned player, bool start) {
	const size_t nodes = catalog.trade_outgoing.size(), countries = catalog.countries.size();
	if(nodes < 2 || catalog.trade_node_value.size() < nodes || catalog.trade_node_power.size() < nodes) return;
	const int month_end = int(catalog.today) + 30;
	const double merchant_bonus = catalog.defines.get("NEconomy.MERCHANT_MAX_POWER_BONUS", 2.0);
	const double added_value = catalog.defines.get("NEconomy.TRADE_ADDED_VALUE_MODIFER", 0.05);
	std::vector<std::vector<uint16_t>> incoming(nodes);
	for(size_t u = 1; u < nodes; ++u) for(const auto n : catalog.trade_outgoing[u]) if(n < nodes) incoming[n].push_back(uint16_t(u));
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
	std::vector<double> total(nodes, 0.0);
	for(size_t n = 1; n < nodes; ++n) for(auto const& [k, v] : catalog.trade_node_power[n]) total[n] += v;
	std::unordered_map<uint16_t, uint16_t> compact_of;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) compact_of.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
	const auto pixels = [&](size_t p) { const auto at = catalog.army_positions[p]; return glm::vec2(at.x * 5632.f, at.y * 2048.f); };
	std::vector<std::vector<glm::vec2>> own(countries);
	std::vector<double> light_ships(countries, 0.0);
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.army_positions.size(); ++p)
		if(catalog.owners[p] < countries && catalog.army_positions[p].x >= 0.f) own[catalog.owners[p]].push_back(pixels(p));
	for(auto const& fleet : catalog.armies)
		if(fleet.navy && fleet.owner < countries)
			for(auto const& ship : fleet.units) if(ship.type < catalog.unit_types.size() && catalog.unit_types[ship.type].trade_power > 0) light_ships[fleet.owner] += 1;
	bool changed = false;
	for(size_t c = 1; c < countries; ++c) {
		auto& k = catalog.countries[c];
		if(preview_human(catalog, c, player) || !k.owned || !k.capital || k.capital >= catalog.province_profiles.size()) continue;
		if(k.merchant_ai_next < 0) k.merchant_ai_next = int(catalog.today) + int((c * 7919u + catalog.today) % 25u);
		if(!start && k.merchant_ai_next >= month_end) continue;
		const uint16_t home = catalog.province_profiles[k.capital].trade_node_index;
		if(!home || home >= nodes) continue;
		const double range = preview_trade_range(catalog, k);
		double tech_efficiency = 0;
		for(size_t i = 0; i <= k.tech[1] && i < catalog.technologies[1].size(); ++i)
			for(auto const& [name, value] : catalog.technologies[1][i].modifiers) if(name == "trade_efficiency") tech_efficiency += value;
		double reduced_penalty = 0;
		if(const auto f = k.start_modifiers.find("reduced_trade_penalty_on_non_main_tradenode"); f != k.start_modifiers.end()) reduced_penalty = f->second;
		int start_passes = start ? 1 : 0;
		while(start ? start_passes-- > 0 : k.merchant_ai_next < month_end) {
			if(!start) k.merchant_ai_next += 10 + int((c * 2654435761u + unsigned(k.merchant_ai_next)) % 15u);
			const auto merchant_at = [&](size_t n) { return std::ranges::find(k.merchants_placed, uint16_t(n), &preview_country::merchant::node); };
			const auto has_merchant = [&](size_t n) { return merchant_at(n) != k.merchants_placed.end(); };
			const auto collects = [&](size_t n) { const auto m = merchant_at(n); return n == home || (m != k.merchants_placed.end() && !m->steer); };
			// A node where c collects lies downstream (eu4.exe's per-country node tables at game +0x2228 / +0x2230).
			const auto feeds = [&](size_t n) {
				if(collects(n)) return false;
				for(size_t m = 1; m < nodes; ++m) if(downstream[n][m] && collects(m)) return true;
				return false;
			};
			const auto power = [&](size_t n) { const auto f = catalog.trade_node_power[n].find(unsigned(c)); return f != catalog.trade_node_power[n].end() ? f->second : 0.0; };
			const auto& out_of = catalog.trade_outgoing;
			const auto value = [&](size_t n) -> double {
				double v = catalog.trade_node_value[n], upstream = 0;
				for(const auto u : incoming[n]) upstream += catalog.trade_node_value[u];
				if(v == 0 && upstream == 0) return 0;
				const double P = power(n), all = std::max(1.0, total[n]);
				if(n == home) {
					const double ships = light_ships[c];
					const bool inland = n < catalog.trade_node_inland.size() && catalog.trade_node_inland[n];
					v *= .1 * (inland || ships < 20 ? 5.0 : ships < 40 ? 2.0 : ships < 60 ? 1.0 : 0.5);
				}
				if(collects(n) || !feeds(n)) {
					if(P < .001) return 0;
					v *= P / all;
					if(n != home) v *= 1.5 - (-0.5 + reduced_penalty);
					return v;
				}
				bool target = false;
				for(const auto t : out_of[n])
					if(t < nodes && (t == home || has_merchant(t) || (out_of[t].size() == 1 && feeds(t)))) target = true;
				if(!target) return 0;
				if(out_of[n].size() == 1 && P >= .001) return 0;
				const double share = total[n] < 1 ? 1.0 : (P + merchant_bonus) / all;
				for(const auto u : incoming[n]) v += power(u) / std::max(1.0, total[u]) * catalog.trade_node_value[u];
				bool to_collector = false, to_steerer = false;
				for(const auto t : out_of[n]) {
					if(t >= nodes) continue;
					if(t == home) to_collector = true;
					else if(collects(t)) to_steerer = true;
				}
				if(!to_collector) v *= to_steerer ? .75 : .5;
				const double added = out_of[n].size() > 1 ? std::max(.2, added_value + share) : added_value;
				// The crowding term's divisor is 1 + the diplomatic technology's trade_efficiency (country +0x2440 +0x20,
				// token 0x2873 in technology.cpp's parser FUN_140b6ec10), summed over the levels as trade_range.
				return v * added * std::max(.5, 1.0 - (total[n] - P) / (1000.0 * (1.0 + tech_efficiency)));
			};
			const auto in_range = [&](size_t n) { return preview_trade_node_reachable(catalog, unsigned(c), n, home, range, own[c], compact_of); };
			// Sendable (FUN_1401be790): steering when a link leads on to where c collects, else collecting with power there.
			const auto steer_target = [&](size_t n) {
				if(collects(n) || !feeds(n)) return false;
				for(const auto t : out_of[n]) if(t < nodes && (collects(t) || feeds(t))) return true;
				return false;
			};
			const auto sendable = [&](size_t n) { return !has_merchant(n) && in_range(n) && (steer_target(n) || power(n) >= .001); };
			size_t best = 0;
			double best_value = 0;
			for(size_t n = 1; n < nodes; ++n) {
				const double v = value(n);
				if(best_value < v && sendable(n)) { best = n; best_value = v; }
			}
			size_t worst = k.merchants_placed.size();
			double worst_value = 0;
			for(size_t i = 0; i < k.merchants_placed.size(); ++i) {
				const double v = value(k.merchants_placed[i].node);
				if(worst == k.merchants_placed.size() || v < worst_value) { worst = i; worst_value = v; }
			}
			// One merchant on its way at a time (FUN_1401bc1e0 returns while a record is travelling, +0x18 = 1).
			if(std::ranges::any_of(k.merchants_placed, [](auto const& t) { return t.days_left > 0; })) continue;
			const bool free = double(k.merchants_placed.size()) + 1 <= k.merchants;
			if(start && (!free || !best)) break;
			if(!free && worst < k.merchants_placed.size()) {
				if(worst_value < 0) { k.merchants_placed.erase(k.merchants_placed.begin() + worst); changed = true; continue; }
				if(!best || k.merchants_placed[worst].node == best || best_value <= worst_value * 1.5) continue;
				k.merchants_placed.erase(k.merchants_placed.begin() + worst);
			} else if(!free || !best) continue;
			// At the start (start = true) each AI country's first merchant is in place at once (inferred, not traced: the 1444 save,
			// two days in, has 797 merchants placed by 662 countries, Venice's in Wien and Ragusa and Ming's in Xi'an among them,
			// 4-7 days' travel away; 245 more are still travelling). Placing all of them at once over-places (1024; 633 matching),
			// placing the first matches 444 at day 2 (none before). The rest follow from the regular evaluation.
			preview_country::merchant m{uint16_t(best), steer_target(best), 0, start ? uint16_t(0) : preview_merchant_days(catalog, unsigned(c), uint16_t(best))};
			if(m.steer) {
				double top = -1;
				for(size_t i = 0; i < out_of[best].size(); ++i) {
					const auto t = out_of[best][i];
					if(t >= nodes) continue;
					double score = power(t) / std::max(1.0, total[t]) * 1000.0 + 100.0;
					if(t == home) score *= 100;
					else if(collects(t)) score *= 10;
					unsigned leader = 0;
					double most = -1;
					for(auto const& [who, v] : catalog.trade_node_power[t]) if(v > most) { most = v; leader = who; }
					if(leader == c) score *= 2;
					if(has_merchant(t)) score *= 2;
					else if(out_of[t].size() == 1) score *= 1.5;
					if(score > top) { top = score; m.direction = uint16_t(i); }
				}
			}
			k.merchants_placed.push_back(m);
			changed = true;
		}
	}
	if(changed) preview_refresh_trade(catalog);
}

// The player's merchant commands, as EU4's send_merchant_window offers them (interface/countrytradeview.gui: the node
// row's Send button opens it, with office_list to Collect from Trade, transit_list to Transfer Trade Power toward each
// downstream node, Cancel and Recall). Their availability is FUN_14101ccf0 over FUN_1403532c0. A merchant is never
// taken from another node: with none free the send is refused ("Must have an available Merchant").
enum class preview_merchant_refusal : uint8_t { none, no_country, home_transfer, already_collecting, already_transferring, only_one, no_free, unreachable, no_link };
// The refusal's text, from EU4's localisation keys of the same checks.
inline std::wstring_view preview_merchant_refusal_text(preview_merchant_refusal r) {
	switch(r) {
	case preview_merchant_refusal::none: return L"";
	case preview_merchant_refusal::no_country: return L"Cannot send merchant here."; // NO_MERCHANT
	case preview_merchant_refusal::home_transfer: return L"Your home node is permanently Collecting from Trade, you can't Transfer Trade Power from it."; // TRADE_TRANSIT_NODE_CAPITAL
	case preview_merchant_refusal::already_collecting: return L"Your merchant is already collecting from trade here."; // TRADE_MERCHANT_ALREADY_COLLECTING
	case preview_merchant_refusal::already_transferring: return L"Your merchant is already transferring Trade Power here."; // TRADE_MERCHANT_ALREADY_TRANSFERRING
	case preview_merchant_refusal::only_one: return L"Only one Merchant allowed at any node."; // TRADER_ALLREADY_THERE
	case preview_merchant_refusal::no_free: return L"Must have an available Merchant."; // TRADER_FREE_ENVOY
	case preview_merchant_refusal::unreachable: return L"Trade node is not discovered or not in range."; // TRADER_NOT_DISCOVERED / TRADER_IN_RANGE
	case preview_merchant_refusal::no_link: return L"Unable to send Merchant."; // TRADE_MERCHANT_UNABLE
	}
	return L"";
}
// Why country c cannot have its merchant at `node` collect (transfer = false) or transfer toward outgoing link `link`
// (transfer = true); none when it can. A merchant already in the node may switch to the other task (FUN_14101ccf0: the
// button of the task it already does is the one refused).
inline preview_merchant_refusal preview_merchant_command_refusal(preview_catalog const& catalog, unsigned c, uint16_t node, bool transfer, size_t link = 0) {
	if(!c || c >= catalog.countries.size() || !node || node >= catalog.trade_outgoing.size() || !catalog.countries[c].owned) return preview_merchant_refusal::no_country;
	auto const& k = catalog.countries[c];
	const size_t home = k.capital && k.capital < catalog.province_profiles.size() ? catalog.province_profiles[k.capital].trade_node_index : 0;
	if(transfer && node == home) return preview_merchant_refusal::home_transfer;
	if(transfer && link >= catalog.trade_outgoing[node].size()) return preview_merchant_refusal::no_link;
	const auto here = std::ranges::find(k.merchants_placed, node, &preview_country::merchant::node);
	if(here != k.merchants_placed.end()) {
		if(!transfer && !here->steer) return preview_merchant_refusal::already_collecting;
		if(transfer && here->steer && here->direction == link) return preview_merchant_refusal::already_transferring;
		return preview_merchant_refusal::none;
	}
	if(double(k.merchants_placed.size()) + 1 > k.merchants) return preview_merchant_refusal::no_free;
	std::unordered_map<uint16_t, uint16_t> compact_of;
	std::vector<glm::vec2> own;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		compact_of.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
		if(p < catalog.owners.size() && catalog.owners[p] == c && p < catalog.army_positions.size() && catalog.army_positions[p].x >= 0.f)
			own.emplace_back(catalog.army_positions[p].x * 5632.f, catalog.army_positions[p].y * 2048.f);
	}
	if(!preview_trade_node_reachable(catalog, c, node, home, preview_trade_range(catalog, k), own, compact_of)) return preview_merchant_refusal::unreachable;
	return preview_merchant_refusal::none;
}
// Sends (or re-tasks) c's merchant at `node`; a new one travels from the capital (preview_merchant_days).
inline preview_merchant_refusal preview_merchant_command(preview_catalog& catalog, unsigned c, uint16_t node, bool transfer, size_t link = 0) {
	const auto refusal = preview_merchant_command_refusal(catalog, c, node, transfer, link);
	if(refusal != preview_merchant_refusal::none) return refusal;
	auto& placed = catalog.countries[c].merchants_placed;
	auto here = std::ranges::find(placed, node, &preview_country::merchant::node);
	if(here == placed.end()) {
		placed.push_back({node, false, 0, preview_merchant_days(catalog, c, node)});
		here = placed.end() - 1;
	}
	here->steer = transfer;
	here->direction = transfer ? uint16_t(link) : 0;
	preview_refresh_trade(catalog);
	return refusal;
}
// Recall (send_merchant_window's recall_button): the merchant leaves the node and is free again.
inline bool preview_merchant_recall(preview_catalog& catalog, unsigned c, uint16_t node) {
	if(!c || c >= catalog.countries.size()) return false;
	auto& placed = catalog.countries[c].merchants_placed;
	const auto here = std::ranges::find(placed, node, &preview_country::merchant::node);
	if(here == placed.end()) return false;
	placed.erase(here);
	preview_refresh_trade(catalog);
	return true;
}
}
}
