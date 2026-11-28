#pragma once
#include <queue>
#include <random>

// Daily army movement and land battles on the EU4 model. Rules from the installed defines are cited; the constants EU4
// compiles into the game are approximations and say so.
namespace extension {
namespace {
struct preview_military_sim_rules {
	unsigned days_per_phase = 3;      // NMilitary.DAYS_PER_PHASE: fire and shock alternate every 3 days
	int dice_sides = 10;              // NMilitary.COMBAT_DICE_SIDE
	double daily_morale_damage = .01; // NMilitary.BATTLE_DAILY_MORALE_DAMAGE: deployed troops lose 1% of max morale a day
	double war_length_damage = .01;   // NMilitary.WAR_LENGTH_DAMAGE_MODIFIER: damage dealt grows 1% for each day of the battle
	double low_morale = .5;           // NMilitary.LOW_MORALE_THRESHOLD: below half morale a beaten army retreats shattered
	double unit_speed = .7;           // NMilitary.INFANTRY_SPEED / CAVALRY_SPEED / ARTILLERY_SPEED
	// Approximation: days to cross one map texel at speed 1. EU4's distance scale is compiled in; this gives about
	// 10-15 days between neighbouring provinces as in play.
	double days_per_texel_at_speed_one = .35;
};

inline bool preview_at_war(preview_catalog const& catalog, unsigned a, unsigned b) {
	if(!a || !b || a == b) return false;
	for(auto const& war : catalog.wars) {
		const bool a_att = std::ranges::find(war.attackers, a) != war.attackers.end(), a_def = std::ranges::find(war.defenders, a) != war.defenders.end();
		const bool b_att = std::ranges::find(war.attackers, b) != war.attackers.end(), b_def = std::ranges::find(war.defenders, b) != war.defenders.end();
		if((a_att && b_def) || (a_def && b_att)) return true;
	}
	return false;
}

inline float preview_province_distance(preview_catalog const& catalog, uint16_t a, uint16_t b, glm::vec2 map_size) {
	if(a >= catalog.army_positions.size() || b >= catalog.army_positions.size()) return 1.f;
	return glm::distance(catalog.army_positions[a] * map_size, catalog.army_positions[b] * map_size);
}

// Shortest route by distance between army positions; armies keep to land, fleets to water. Empty when unreachable.
inline std::vector<uint16_t> preview_find_path(preview_catalog const& catalog, uint16_t from, uint16_t to, bool navy, glm::vec2 map_size) {
	const size_t n = catalog.neighbors.size();
	if(from >= n || to >= n || from == to) return {};
	const auto allowed = [&](uint16_t p) {
		if(catalog.impassable[p]) return false;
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

inline void preview_order_move(preview_catalog& catalog, unsigned army_index, uint16_t target, glm::vec2 map_size,
		preview_military_sim_rules const& rules = {}) {
	auto& army = catalog.armies.at(army_index);
	if(army.state == preview_army::activity::fighting) return;
	army.path = preview_find_path(catalog, army.location, target, army.navy, map_size);
	army.progress = 0;
	army.travel_days = army.path.empty() ? 0.f : float(preview_province_distance(catalog, army.location, army.path.front(), map_size) *
		rules.days_per_texel_at_speed_one / rules.unit_speed);
	army.state = army.path.empty() ? preview_army::activity::idle : preview_army::activity::moving;
}

// One regiment's daily damage to its opponent, after EU4's structure: 15 + 5 x (die + attacker's offensive pip - the
// defender's defensive pip for the phase), times the attacker's strength, its damage multiplier for the phase, and
// discipline over the defender's military tactics. Morale damage scales with the attacker's maximum morale.
struct preview_hit { double men = 0, morale = 0; };
inline preview_hit preview_regiment_hit(preview_unit_type const& attacker, preview_regiment const& from, preview_country const& attacker_country,
		preview_unit_type const& defender, preview_country const& defender_country, bool shock, int die) {
	const size_t kind = attacker.kind == "cavalry" ? 1 : attacker.kind == "artillery" ? 2 : 0;
	const float offensive = shock ? attacker.pips[5] : attacker.pips[3];
	const float defensive = shock ? defender.pips[6] : defender.pips[4];
	const double base = std::max(0.0, 15.0 + 5.0 * (die + offensive - defensive));
	const double multiplier = shock ? attacker_country.military.shock[kind] : attacker_country.military.fire[kind];
	const double tactics = std::max(.25, defender_country.military.military_tactics);
	preview_hit hit;
	hit.men = base * from.strength * multiplier * attacker_country.military.discipline / tactics;
	hit.morale = base * from.strength * multiplier * attacker_country.military.land_morale / 540.0;
	return hit;
}

inline void preview_advance_battles(preview_catalog& catalog, std::mt19937& dice, preview_military_sim_rules const& rules) {
	for(auto& b : catalog.battles) {
		if(b.over) continue;
		const bool shock = (b.days / rules.days_per_phase) % 2 == 1;
		const bool new_phase = b.days % rules.days_per_phase == 0;
		static thread_local int attacker_die = 0, defender_die = 0;
		if(new_phase) {
			std::uniform_int_distribution<int> roll(0, rules.dice_sides - 1);
			attacker_die = roll(dice);
			defender_die = roll(dice);
		}
		// Each side's front line: up to the combat width of regiments with strength left, infantry and cavalry first.
		const auto front = [&](preview_catalog::battle_side const& side, unsigned width) {
			std::vector<std::pair<unsigned, unsigned>> line; // (army, regiment)
			for(const auto a : side.armies)
				for(unsigned r = 0; r < catalog.armies[a].units.size(); ++r)
					if(catalog.armies[a].units[r].strength > 0.f) line.emplace_back(a, r);
			std::ranges::stable_sort(line, {}, [&](auto const& u) {
				return catalog.unit_types[catalog.armies[u.first].units[u.second].type].kind == "artillery";
			});
			if(line.size() > width) line.resize(width);
			return line;
		};
		const auto width_of = [&](preview_catalog::battle_side const& side) {
			return side.armies.empty() ? 15u : unsigned(std::max(1.0, catalog.countries[catalog.armies[side.armies.front()].owner].military.combat_width));
		};
		auto attackers = front(b.attacker, width_of(b.attacker)), defenders = front(b.defender, width_of(b.defender));
		if(attackers.empty() || defenders.empty()) { b.over = true; continue; }
		const auto strike = [&](auto const& from_line, auto const& to_line, int die, double& losses) {
			for(size_t i = 0; i < from_line.size(); ++i) {
				auto const& from_army = catalog.armies[from_line[i].first];
				auto const& from = from_army.units[from_line[i].second];
				auto const& target_ref = to_line[i % to_line.size()];
				auto& target_army = catalog.armies[target_ref.first];
				auto& target = target_army.units[target_ref.second];
				const auto hit = preview_regiment_hit(catalog.unit_types[from.type], from, catalog.countries[from_army.owner],
					catalog.unit_types[target.type], catalog.countries[target_army.owner], shock, die);
				const double lengthening = 1.0 + rules.war_length_damage * b.days;
				const float lost = float(std::min<double>(target.strength, hit.men * lengthening / 1000.0));
				target.strength -= lost;
				losses += lost * 1000.0;
				target.morale = float(std::max(0.0, target.morale - hit.morale * lengthening));
			}
		};
		strike(attackers, defenders, attacker_die, b.defender.losses);
		strike(defenders, attackers, defender_die, b.attacker.losses);
		// Everyone deployed loses BATTLE_DAILY_MORALE_DAMAGE of their maximum morale each day.
		for(auto const* side : {&b.attacker, &b.defender})
			for(const auto a : side->armies) {
				auto& army = catalog.armies[a];
				const auto max_morale = catalog.countries[army.owner].military.land_morale;
				for(auto& unit : army.units) unit.morale = float(std::max(0.0, unit.morale - rules.daily_morale_damage * max_morale));
			}
		++b.days;
		// A side whose morale or men are gone loses; its armies retreat (EU4 keeps the first days locked; not modelled).
		const auto beaten = [&](preview_catalog::battle_side const& side) {
			double morale = 0, strength = 0;
			unsigned count = 0;
			for(const auto a : side.armies)
				for(auto const& unit : catalog.armies[a].units) { morale += unit.morale; strength += unit.strength; ++count; }
			return !count || strength <= .01 || morale / count <= .01;
		};
		const bool attacker_lost = beaten(b.attacker), defender_lost = beaten(b.defender);
		if(!attacker_lost && !defender_lost) continue;
		b.over = true;
		auto& loser = attacker_lost ? b.attacker : b.defender;
		auto& winner = attacker_lost ? b.defender : b.attacker;
		b.result = std::wstring(attacker_lost ? L"Defender" : L"Attacker") + L" won";
		for(const auto a : winner.armies) { catalog.armies[a].state = preview_army::activity::idle; catalog.armies[a].battle = UINT_MAX; }
		for(const auto a : loser.armies) {
			auto& army = catalog.armies[a];
			army.battle = UINT_MAX;
			std::erase_if(army.units, [](auto const& unit) { return unit.strength <= .001f; });
			// Retreat to the first neighbour the enemy does not hold.
			uint16_t refuge = 0;
			for(const auto q : catalog.neighbors[army.location])
				if(!catalog.water_province[q] && !catalog.impassable[q] && (q >= catalog.owners.size() ||
						!preview_at_war(catalog, army.owner, catalog.owners[q]))) { refuge = q; break; }
			army.path.clear();
			if(refuge) {
				army.path.push_back(refuge);
				army.progress = 0;
				army.travel_days = 4.f;
				army.state = preview_army::activity::retreating;
			} else army.state = preview_army::activity::idle;
		}
	}
	// Destroyed armies keep their slot (battles and the selection refer to armies by index); they have no units.
}

// One day: armies on the move advance (entering a province when their step completes) and a hostile army entering a
// province with enemies starts a battle there; then battles fight.
inline void preview_advance_military_day(preview_catalog& catalog, std::mt19937& dice, glm::vec2 map_size,
		preview_military_sim_rules const& rules = {}) {
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto& army = catalog.armies[i];
		if(army.state != preview_army::activity::moving && army.state != preview_army::activity::retreating) continue;
		if(army.path.empty()) { army.state = preview_army::activity::idle; continue; }
		army.progress += 1.f;
		if(army.progress < army.travel_days) continue;
		army.location = army.path.front();
		army.path.erase(army.path.begin());
		army.progress = 0;
		const bool retreating = army.state == preview_army::activity::retreating;
		if(army.path.empty()) army.state = preview_army::activity::idle;
		else army.travel_days = float(preview_province_distance(catalog, army.location, army.path.front(), map_size) *
			rules.days_per_texel_at_speed_one / rules.unit_speed);
		if(army.navy || retreating) continue;
		// Enemies here: battle.
		std::vector<unsigned> enemies;
		for(size_t j = 0; j < catalog.armies.size(); ++j) {
			auto const& other = catalog.armies[j];
			if(j != i && !other.navy && other.location == army.location && other.state != preview_army::activity::retreating &&
					preview_at_war(catalog, army.owner, other.owner)) enemies.push_back(unsigned(j));
		}
		if(enemies.empty()) continue;
		preview_catalog::battle b;
		b.province = army.location;
		b.attacker.armies.push_back(unsigned(i));
		b.defender.armies = enemies;
		const unsigned index = unsigned(catalog.battles.size());
		for(const auto a : b.attacker.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
		for(const auto a : b.defender.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
		catalog.battles.push_back(std::move(b));
	}
	preview_advance_battles(catalog, dice, rules);
}
}
}
