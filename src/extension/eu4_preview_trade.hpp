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
//    country's modifier (technology included) plus the Burghers' 20% x their influence.
// Not modelled: merchants and steering, light ships protecting trade, trade companies, goods' trade power modifiers.
#include <queue>

namespace extension {
namespace {
struct preview_trade_result {
	std::vector<double> income;        // per country, ducats a month
	std::vector<double> node_value;    // per node: local + incoming
	std::vector<double> node_retained; // per node: what its collectors share
};

inline double preview_province_trade_power(preview_catalog const& catalog, uint16_t p) {
	if(p >= catalog.province_profiles.size()) return 0;
	auto const& profile = catalog.province_profiles[p];
	if(profile.kind != preview_province_kind::land) return 0;
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	static constexpr std::array<double, 4> center{0, 5, 10, 25}; // common/centers_of_trade levels 1-3
	const double base = .2 * development + center[std::min<size_t>(3, profile.center_of_trade)];
	const double mercantilism = 10.0; // every country starts at 10: global_prov_trade_power_modifier 2.0 x 10%
	return base * (1.0 + (profile.coastal ? .25 : 0.0) + .02 * mercantilism);
}

inline double preview_trade_efficiency(preview_country const& country) {
	double efficiency = 0;
	if(const auto found = country.start_modifiers.find("trade_efficiency"); found != country.start_modifiers.end()) efficiency += found->second;
	for(size_t e = 0; e < country.estate_keys.size() && e < country.estate_influence.size(); ++e)
		if(country.estate_keys[e] == "estate_burghers") efficiency += .2 * country.estate_influence[e] / 100.0;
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
	std::vector<uint16_t> home(countries, 0);
	for(size_t c = 1; c < countries; ++c) {
		auto const& country = catalog.countries[c];
		if(!country.capital || country.capital >= catalog.province_profiles.size() || country.capital >= catalog.owners.size() ||
				catalog.owners[country.capital] != c) continue;
		const auto node = catalog.province_profiles[country.capital].trade_node_index;
		if(!node || node >= nodes) continue;
		home[c] = node;
		double caravan = std::clamp(development[c] / 3.0, 2.0, 50.0);
		if(const auto found = country.start_modifiers.find("caravan_power"); found != country.start_modifiers.end()) caravan *= 1.0 + found->second;
		power[node][unsigned(c)] += 5.0 + caravan;
	}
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
		for(auto const& [c, value] : power[n]) {
			if(home[c] == n) collectors += value;
			else if(home[c] && downstream[n][home[c]]) pull += value;
		}
		const double total = local[n] + incoming[n];
		const auto& out = catalog.trade_outgoing[n];
		const double retention = out.empty() ? 1.0 : collectors + pull > 0 ? collectors / (collectors + pull) : 0.0;
		const double kept = total * retention;
		result.node_value[n] = total;
		result.node_retained[n] = kept;
		if(!out.empty()) {
			const double share = total * (1.0 - retention) / double(out.size());
			for(const auto m : out) if(m < nodes) incoming[m] += share;
		}
		if(collectors > 0)
			for(auto const& [c, value] : power[n])
				if(home[c] == n) result.income[c] += value / collectors * kept * (1.0 + preview_trade_efficiency(catalog.countries[c]));
		for(const auto m : out)
			if(m < nodes && --incoming_links[m] == 0) ready.push(m);
	}
	return result;
}
}
}
