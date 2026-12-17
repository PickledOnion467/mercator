#pragma once
// EU4's parliament (source/parliament.cpp in eu4.exe; the window parliament.gui, filled by FUN_1412c1520).
//
// Traced:
//  - A seat backs the debated issue when a roll of 0-99 is below the backing chance (FUN_140964e70, run for every seat
//    when a debate starts): the issue's backing_percentage (default NCountry.PARLIAMENT_BACKING_PERCENTAGE, 25) +
//    the country's parliament_backing_chance (modifier 0x24a) x 100, at least 1.
//  - The chance to win (FUN_140962fe0): min(100, backing seats x 150 / seats), seats at least 1.
//  - The debate runs max(1, the issue's debate duration (PARLIAMENT_DEBATE_DURATION, 5) + parliament_debate_duration
//    (0x24c)) years from its start (FUN_140962ee0, 8760 hours a year); after that it may end each month with
//    max(1, PARLIAMENT_CHANCE_OF_DECISION (10) + parliament_chance_of_decision (0x24d) x 100) percent (FUN_140968800).
//  - Losing costs PARLIAMENT_PRESTIGE_HIT (-20) prestige (the define's comment); winning enacts the issue's modifier for
//    its effect_duration (default PARLIAMENT_EFFECT_DURATION, 10) + parliament_effect_duration (0x24b) years.
// Not traced (Mercator's choices, noted as approximations):
//  - The offered list is never cleared (eu4.exe tops it up at a debate's start (FUN_140963f10) and end (FUN_1409644c0)
//    and monthly (FUN_140965970)). Not traced: whether the monthly check drops an offered issue whose allow fails.
//  - The order the seats are listed in (province id).
//  - The month the end roll happens on (Mercator's monthly tick) and the dice (event_dice).
//  - Bribes, Reset, on_issue_taken and the issues' effect blocks are not run; influence_scaled_modifier is not applied.
#include "eu4_preview_events.hpp"

namespace extension {

// A country whose reforms carry has_parliament (the trigger has_parliament's rule, eu4_preview_events.hpp).
inline bool preview_has_parliament(preview_catalog const& catalog, unsigned country) {
	if(!country || country >= catalog.countries.size()) return false;
	for(auto const& reform : catalog.countries[country].reform_keys) {
		const auto found = catalog.reform_data_by_key.find(reform);
		if(found != catalog.reform_data_by_key.end() && std::ranges::find(found->second.attributes, std::string("has_parliament")) != found->second.attributes.end())
			return true;
	}
	return false;
}
inline std::vector<uint16_t> preview_parliament_seats(preview_catalog const& catalog, unsigned country) {
	std::vector<uint16_t> seats;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(catalog.owners[p] == country && catalog.province_profiles[p].parliament) seats.push_back(uint16_t(p));
	return seats;
}
inline double preview_parliament_modifier(preview_catalog const& catalog, unsigned country, std::string const& key) {
	auto const& m = catalog.countries[country].start_modifiers;
	const auto found = m.find(key);
	return found == m.end() ? 0.0 : found->second;
}
// A 365-day calendar day as "11 November 1469" (EU4's month names, localised when registered).
inline std::wstring preview_format_date(preview_catalog const& catalog, int days) {
	static constexpr std::array<int, 13> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
	static constexpr std::array<char const*, 12> months{"January", "February", "March", "April", "May", "June",
		"July", "August", "September", "October", "November", "December"};
	const int year = days / 365, day_of_year = days % 365;
	size_t m = 0;
	while(m < 11 && day_of_year >= before[m + 1]) ++m;
	const auto found = catalog.event_texts.find(months[m]);
	const std::wstring month = found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(months[m]);
	// FUN_1406e5830 writes the day with two digits ("01 July 1455", the owner's day-zero capture of the reform view).
	const int day = day_of_year - before[m] + 1;
	return (day < 10 ? L"0" : L"") + std::to_wstring(day) + L" " + month + L" " + std::to_wstring(year);
}
inline preview_catalog::parliament_issue const* preview_parliament_issue(preview_catalog const& catalog, std::string_view key) {
	const auto found = std::ranges::find(catalog.parliament_issues, key, &preview_catalog::parliament_issue::key);
	return found == catalog.parliament_issues.end() ? nullptr : &*found;
}
inline int preview_parliament_chance_to_win(preview_catalog::parliament_state const& state) {
	if(state.issue.empty()) return 0;
	const int seats = std::max<int>(1, int(state.backing.size()));
	int backing = 0;
	for(auto const& [province, backs] : state.backing) backing += backs;
	return std::min(100, backing * 300 / 2 / seats);
}
// The day (catalog.today) after which the debate may end.
inline int preview_parliament_debate_end(preview_catalog const& catalog, unsigned country, preview_catalog::parliament_state const& state) {
	const auto* issue = preview_parliament_issue(catalog, state.issue);
	const int base = issue && issue->debate_duration > 0 ? issue->debate_duration : catalog.defines.get_int("NCountry.PARLIAMENT_DEBATE_DURATION", 5);
	const int years = std::max(1, base + int(preview_parliament_modifier(catalog, country, "parliament_debate_duration")));
	return state.debate_start + years * 365;
}
inline int preview_parliament_chance_to_end(preview_catalog const& catalog, unsigned country) {
	return std::max(1, catalog.defines.get_int("NCountry.PARLIAMENT_CHANCE_OF_DECISION", 10) +
		int(preview_parliament_modifier(catalog, country, "parliament_chance_of_decision") * 100.0));
}
// The issues offered (FUN_140965d80, "CalculatePossibleIssues"): issues are added one at a time while fewer are offered
// than num_of_parliament_issues (modifier 0x24e; base_values gives 10, NUM_PARLIAMENT_ISSUES is not read). Each pass
// scores every issue not yet offered whose allow holds and whose modifier the country does not hold (the issue in
// effect): its `chance` (ai_will_do-style) in thousandths, capped at 300000000, halved when its category was already
// added in this call, then rand % (score x 100 / 1000) x 1000 + 1000 when that is positive. The best score is added.
inline void preview_parliament_offer(preview_catalog& catalog, unsigned country, std::mt19937& dice) {
	auto& state = catalog.parliaments[country];
	const int limit = int(preview_parliament_modifier(catalog, country, "num_of_parliament_issues"));
	const preview_trigger_scope scope{&catalog, country, int((catalog.start_days + catalog.today) / 365)};
	std::vector<int> categories;
	while(int(state.offered.size()) < limit) {
		int best = -1;
		int64_t best_score = 0;
		for(size_t i = 0; i < catalog.parliament_issues.size(); ++i) {
			auto const& issue = catalog.parliament_issues[i];
			if(std::ranges::find(state.offered, issue.key) != state.offered.end()) continue;
			if(issue.key == state.enacted && int(catalog.today) < state.enacted_until) continue;
			auto const& doc = *catalog.event_documents[issue.document];
			if(issue.allow && preview_eval_trigger(doc, issue.allow, scope) != true) continue;
			int64_t score = issue.chance ? std::llround(std::max(0.0, preview_ai_will_do(doc, issue.chance, scope)) * 1000.0) : 1000;
			if(score + 300000 > 0x3b9f5de0) score = 300000000;
			if(std::ranges::find(categories, issue.category) != categories.end()) score = score * 1000 / 2000;
			if(const int64_t span = score * 100 / 1000; span > 0) score = std::uniform_int_distribution<int64_t>(0, span - 1)(dice) * 1000 + 1000;
			if(score > best_score) { best_score = score; best = int(i); }
		}
		if(best < 0) break;
		state.offered.push_back(catalog.parliament_issues[size_t(best)].key);
		categories.push_back(catalog.parliament_issues[size_t(best)].category);
	}
}
// Whether a new debate may start (FUN_140960a00): no debate under way, and the enacted issue's effect years
// (FUN_140968750) have run since it was taken. Mercator keeps the end day (enacted_until) rather than recomputing
// the years from the current modifier.
inline bool preview_parliament_can_start(preview_catalog const& catalog, preview_catalog::parliament_state const& state) {
	return state.issue.empty() && (state.enacted.empty() || int(catalog.today) >= state.enacted_until);
}
// Whether the debate may be reset (FUN_140964260): a debate is under way and the country's reset cooldown (entry
// 0x3e06, set by FUN_1402a4c40 to today + PARLIAMENT_RESET_COOLDOWN years) has passed.
inline bool preview_parliament_can_reset(preview_catalog const& catalog, preview_catalog::parliament_state const& state) {
	return !state.issue.empty() && int(catalog.today) >= state.reset_until;
}
// Reset (FUN_1402a4c40): the debate is dropped with no prestige cost (FUN_1409644c0 result 2, which fires
// on_parliament_debate_reset), and the next reset waits PARLIAMENT_RESET_COOLDOWN years. Not done: the confirm dialog
// (CONFIRM_RESET_DEBATE) and the backing re-roll after a debate ends (FUN_140964e70, FUN_140965d80).
inline bool preview_parliament_reset(preview_catalog& catalog, unsigned country, std::mt19937& dice) {
	auto& state = catalog.parliaments[country];
	if(!preview_parliament_can_reset(catalog, state)) return false;
	state.issue.clear();
	state.backing.clear();
	state.reset_until = int(catalog.today) + catalog.defines.get_int("NCountry.PARLIAMENT_RESET_COOLDOWN", 20) * 365;
	preview_fire_on_action(catalog, "on_parliament_debate_reset", country, &dice);
	return true;
}
// A copy of an effect block with every scripted-effect call inlined (common/scripted_effects), for the parliament
// bribes' bribe_effect_scaling_with_estate_loyalty: each $param$ takes the call's value, and a bare $param$ whose
// value is a whole statement ("adm_power_cost = 16") becomes that statement. [[name] ... ] keeps its content when
// the call passes name, [[!name] ... ] when it does not. The copy's node 1 is the block.
inline std::shared_ptr<mercator::eu4::script::Document> preview_expand_scripted_effects(preview_catalog const& catalog,
		mercator::eu4::script::Document const& doc, uint32_t block) {
	using params_t = std::vector<std::pair<std::string, std::string>>;
	auto copy = std::make_shared<mercator::eu4::script::Document>();
	auto& out = *copy;
	out.nodes.emplace_back();
	const auto substitute = [](std::string text, params_t const& params) {
		for(auto const& [name, v] : params)
			for(size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + v.size())) text.replace(at, name.size(), v);
		return text;
	};
	const auto append = [&](uint32_t parent, mercator::eu4::script::Node node) {
		const auto at = uint32_t(out.nodes.size());
		node.parent = parent; node.first_child = 0; node.next_sibling = 0;
		out.nodes.push_back(std::move(node));
		if(!out.nodes[parent].first_child) out.nodes[parent].first_child = at;
		else {
			auto last = out.nodes[parent].first_child;
			while(out.nodes[last].next_sibling) last = out.nodes[last].next_sibling;
			out.nodes[last].next_sibling = at;
		}
		return at;
	};
	std::function<void(mercator::eu4::script::Document const&, uint32_t, uint32_t, params_t const&, unsigned)> children;
	std::function<void(mercator::eu4::script::Document const&, uint32_t, uint32_t, params_t const&, unsigned)> clone =
		[&](mercator::eu4::script::Document const& source, uint32_t from, uint32_t parent, params_t const& params, unsigned depth) {
		auto node = source.nodes[from];
		node.key = substitute(node.key, params);
		node.value = substitute(node.value, params);
		// A statement passed as a value: split it into key and value.
		if(!node.block && node.key.empty()) {
			if(const auto eq = node.value.find('='); eq != std::string::npos) {
				const auto trim = [](std::string t) {
					while(!t.empty() && (t.front() == ' ' || t.front() == '"')) t.erase(0, 1);
					while(!t.empty() && (t.back() == ' ' || t.back() == '"')) t.pop_back();
					return t;
				};
				node.key = trim(node.value.substr(0, eq));
				node.value = trim(node.value.substr(eq + 1));
				node.operation = mercator::eu4::script::Operation::assign;
			}
		}
		const auto scripted = catalog.scripted_effects.find(node.key);
		if(scripted != catalog.scripted_effects.end() && depth < 8 && (node.block || node.value == "yes")) {
			params_t inner;
			if(node.block)
				for(auto part = source.nodes[from].first_child; part; part = source.nodes[part].next_sibling)
					if(!source.nodes[part].block) inner.emplace_back("$" + substitute(source.nodes[part].key, params) + "$", substitute(source.nodes[part].value, params));
			children(*catalog.event_documents[scripted->second.first], scripted->second.second, parent, inner, depth + 1);
			return;
		}
		const auto at = append(parent, std::move(node));
		children(source, from, at, params, depth);
	};
	children = [&](mercator::eu4::script::Document const& source, uint32_t from, uint32_t parent, params_t const& params, unsigned depth) {
		std::vector<bool> keep;
		for(auto child = source.nodes[from].first_child; child; child = source.nodes[child].next_sibling) {
			auto const& c = source.nodes[child];
			if(!c.block && c.key.empty() && c.value.starts_with("[[") && c.value.ends_with("]")) {
				std::string name = c.value.substr(2, c.value.size() - 3);
				const bool negate = !name.empty() && name.front() == '!';
				if(negate) name.erase(0, 1);
				const bool given = std::ranges::any_of(params, [&](auto const& pr) { return pr.first == "$" + name + "$"; });
				keep.push_back(given != negate);
				continue;
			}
			if(!c.block && c.key.empty() && c.value == "]" && !keep.empty()) { keep.pop_back(); continue; }
			if(std::ranges::all_of(keep, [](bool k) { return k; })) clone(source, child, parent, params, depth);
		}
	};
	auto root = doc.nodes[block];
	append(0, std::move(root));
	children(doc, block, 1, {}, 0);
	return copy;
}
// Each seat's bribe (FUN_140965100, for every seat whenever backing is rolled): of the bribes whose trigger holds,
// each draws 1 + rand % (chance weight x 100) and the highest draw wins (the first on a tie); a weight of 0 never wins.
// The trigger is evaluated in the country's scope (the seat's province is also in eu4.exe's context; not used here).
inline int preview_parliament_pick_bribe(preview_catalog const& catalog, unsigned country, std::mt19937& dice) {
	const preview_trigger_scope scope{&catalog, country, preview_calendar_year(catalog)};
	int best = -1, best_roll = 0;
	for(size_t b = 0; b < catalog.parliament_bribes.size(); ++b) {
		auto const& bribe = catalog.parliament_bribes[b];
		auto const& doc = *catalog.event_documents[bribe.document];
		if(bribe.trigger && preview_eval_trigger(doc, bribe.trigger, scope) != true) continue;
		const double weight = bribe.chance ? preview_ai_will_do(doc, bribe.chance, scope) : 1.0;
		const int span = int(weight * 100.0);
		if(span <= 0) continue;
		const int roll = 1 + std::uniform_int_distribution<int>(0, span - 1)(dice);
		if(roll > best_roll) { best_roll = roll; best = int(b); }
	}
	return best;
}
// Bribing a seat that opposes the debated issue (command 0x31d0: check 0x1402a4880, execute FUN_1402a4250). The check
// asks only that the seat oppose the issue and hold a bribe - no price test. The seat backs the issue
// (FUN_140966ea0), the bribe's effect runs, and when the backing reaches a 100% chance to win the debate resolves at
// once (FUN_140963020). Not handled: national bribes' back_seats_of_bribe_type (40+ seats).
inline void preview_parliament_resolve(preview_catalog& catalog, unsigned country, std::mt19937& dice);
inline bool preview_parliament_bribe(preview_catalog& catalog, unsigned country, size_t seat_row, std::mt19937& dice) {
	auto& state = catalog.parliaments[country];
	if(state.issue.empty() || seat_row >= state.backing.size() || state.backing[seat_row].second) return false;
	if(seat_row >= state.bribes.size() || state.bribes[seat_row] < 0) return false;
	state.backing[seat_row].second = true;
	auto const& bribe = catalog.parliament_bribes[size_t(state.bribes[seat_row])];
	if(bribe.effect) {
		const auto expanded = preview_expand_scripted_effects(catalog, *catalog.event_documents[bribe.document], bribe.effect);
		preview_effect_context ctx;
		ctx.catalog = &catalog;
		ctx.country = country;
		ctx.today = catalog.today;
		ctx.year = preview_calendar_year(catalog);
		ctx.random = &dice;
		preview_run_effects(*expanded, 1, ctx);
	}
	if(preview_parliament_chance_to_win(state) >= 100) preview_parliament_resolve(catalog, country, dice);
	return true;
}
// The bribe button's tooltip: SEAT_BRIBE2 with the seat's name, then the effect's lines.
inline std::wstring preview_parliament_bribe_text(preview_catalog const& catalog, unsigned country, int bribe_index, std::wstring const& seat_name) {
	if(bribe_index < 0 || size_t(bribe_index) >= catalog.parliament_bribes.size()) return {};
	auto const& bribe = catalog.parliament_bribes[size_t(bribe_index)];
	const auto found = catalog.event_texts.find("SEAT_BRIBE2");
	std::wstring text = found != catalog.event_texts.end() && !found->second.empty() ? found->second :
		std::wstring(L"$NAME$ is currently opposing this issue. You can bribe them to back the issue, but that will have the following effects:\n");
	if(const auto at = text.find(L"$NAME$"); at != std::wstring::npos) text.replace(at, 6, seat_name);
	for(size_t at = text.find(L"\\n"); at != std::wstring::npos; at = text.find(L"\\n", at)) text.replace(at, 2, L"\n");
	if(bribe.effect) {
		const auto expanded = preview_expand_scripted_effects(catalog, *catalog.event_documents[bribe.document], bribe.effect);
		preview_describe_effects(catalog, *expanded, 1, country, preview_calendar_year(catalog), 0, text);
	}
	return text;
}
// One seat's roll in the debate under way (FUN_140965100): its bribe, then whether it backs the issue (the issue's
// backing_percentage or PARLIAMENT_BACKING_PERCENTAGE, plus parliament_backing_chance).
inline void preview_parliament_roll_seat(preview_catalog& catalog, unsigned country, uint16_t seat, std::mt19937& dice) {
	auto& state = catalog.parliaments[country];
	const auto* issue = preview_parliament_issue(catalog, state.issue);
	if(!issue) return;
	const int base = issue->backing_percentage >= 0 ? issue->backing_percentage : catalog.defines.get_int("NCountry.PARLIAMENT_BACKING_PERCENTAGE", 25);
	const int chance = std::max(1, base + int(preview_parliament_modifier(catalog, country, "parliament_backing_chance") * 100.0));
	state.bribes.push_back(preview_parliament_pick_bribe(catalog, country, dice));
	state.backing.emplace_back(seat, std::uniform_int_distribution<int>(0, 99)(dice) < chance);
}
// A debate on `key` begins: each seat rolls whether it backs the issue (FUN_140964e70).
inline bool preview_parliament_start_debate(preview_catalog& catalog, unsigned country, std::string const& key, std::mt19937& dice) {
	auto& state = catalog.parliaments[country];
	const auto* issue = preview_parliament_issue(catalog, key);
	if(!issue || !preview_parliament_can_start(catalog, state) || std::ranges::find(state.offered, key) == state.offered.end()) return false;
	state.issue = key;
	state.debate_start = int(catalog.today);
	state.backing.clear();
	state.bribes.clear();
	for(const auto seat : preview_parliament_seats(catalog, country)) preview_parliament_roll_seat(catalog, country, seat, dice);
	// ActivateParliamentIssue (FUN_140963f10) keeps the offered list (topping it up, FUN_140965d80) and resolves at once
	// when the seats' roll already gives a 100% chance to win (FUN_140963df0).
	preview_parliament_offer(catalog, country, dice);
	if(preview_parliament_chance_to_win(state) >= 100) preview_parliament_resolve(catalog, country, dice);
	return true;
}
// The AI's debate choice (eu4.exe FUN_1400a7710, run on every pass of the daily AI tick FUN_1400b0fa0): with a
// parliament (FUN_1409623a0) and no debate under way that may start (FUN_140960a00), every offered issue whose allow
// still holds (FUN_140966730) scores its ai_will_do weight w (fixed point: the factor, times each modifier's factor
// whose triggers hold, stopping at zero) plus a random whole number below w (rand % (w / 1000) x 1000); the highest
// score above zero is debated (command 0x31cf), the first on a tie. The offered list (CalculatePossibleIssues,
// FUN_140965d80) is filled here too when empty (a fresh parliament); eu4.exe fills it at a debate's start and end and monthly.
// The same pass first adds a seat (preview_parliament_seat_target / _pick_seat) and, during a debate, may bribe
// (preview_parliament_ai_bribe).
// Whether the AI's debate choice has anything to do for the country (cheap; checked before drawing any dice).
inline bool preview_parliament_ai_due(preview_catalog const& catalog, unsigned country) {
	return country < catalog.countries.size() && catalog.countries[country].owned && preview_has_parliament(catalog, country);
}
// The number of seats the AI works toward (FUN_140962440): num_owned_home_cores / 5, at least 1, and at most
// max_possible_parliament_seats when that modifier is 1 or more. Home cores: owned cores not overseas (on the capital's
// continent; eu4.exe's own count at country +0x200c is not traced further).
inline int preview_parliament_seat_target(preview_catalog const& catalog, unsigned country) {
	int home_cores = 0;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(catalog.owners[p] == country && preview_has_core(catalog, uint16_t(p), country) && !preview_province_overseas(catalog, uint16_t(p), country)) ++home_cores;
	const int base = std::max(1, home_cores / 5);
	const int cap = int(preview_parliament_modifier(catalog, country, "max_possible_parliament_seats"));
	return cap >= 1 ? std::min(base, cap) : base;
}
// The province the AI gives a seat (FUN_140962540): an owned core in a state without a seat for which the
// scripted function can_add_seat_in_parliament holds (empty in vanilla). Weight: its development, x10 for the capital, x3 of the
// primary culture (x2 of its group), x3 of the state religion (x2 of its group), /10 off the capital's continent,
// halved for each seat the country holds; plus a random whole number below it. The best is taken.
inline uint16_t preview_parliament_pick_seat(preview_catalog const& catalog, unsigned country, std::mt19937& dice) {
	auto const& c = catalog.countries[country];
	const auto seats = preview_parliament_seats(catalog, country);
	const auto culture_group = catalog.culture_group_of(c.culture_key);
	const auto religion_group = catalog.religion_group_of(c.religion_key);
	uint16_t best = 0;
	int64_t best_score = -1000;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		if(catalog.owners[p] != country) continue;
		auto const& prof = catalog.province_profiles[p];
		if(prof.parliament || !preview_has_core(catalog, uint16_t(p), country)) continue;
		if(!catalog.states.contains(prof.area_key + "|" + std::to_string(country))) continue;
		if(!preview_scripted_function_province(catalog, "can_add_seat_in_parliament", uint16_t(p), country, nullptr)) continue;
		auto const& d = prof.development;
		int64_t w = int64_t(d[0] + d[1] + d[2]) * 1000;
		if(p == c.capital) w *= 10;
		if(prof.culture_key == c.culture_key) w *= 3;
		else if(!prof.culture_key.empty() && catalog.culture_group_of(prof.culture_key) == culture_group) w *= 2;
		if(prof.religion_key == c.religion_key) w *= 3;
		else if(!prof.religion_key.empty() && catalog.religion_group_of(prof.religion_key) == religion_group) w *= 2;
		if(preview_province_overseas(catalog, uint16_t(p), country)) w = w * 1000 / 10000;
		for(size_t k = 0; k < seats.size(); ++k) w = w * 1000 / 2000;
		if(w / 1000 > 0) w += std::uniform_int_distribution<int64_t>(0, w / 1000 - 1)(dice) * 1000;
		if(w > best_score) { best_score = w; best = uint16_t(p); }
	}
	return best;
}
// A seat is given (the add-seat command, FUN_1402a3c10 -> FUN_140960ae0): with a debate under way the seat rolls its
// backing and bribe (FUN_140965100), and the age's manual_seat_in_parliament absolutism applies. Not modelled: the
// NEWSEATINPARLIAMENT message.
inline void preview_parliament_add_seat(preview_catalog& catalog, unsigned country, uint16_t province, std::mt19937& dice,
		std::string_view absolutism_action = "manual_seat_in_parliament") {
	if(province >= catalog.province_profiles.size() || catalog.province_profiles[province].parliament) return;
	catalog.province_profiles[province].parliament = true;
	preview_absolutism_action(catalog, country, absolutism_action, province);
	auto& state = catalog.parliaments[country];
	if(!state.issue.empty()) preview_parliament_roll_seat(catalog, country, province, dice);
}
// The AI's bribe during a debate (FUN_1400a7710): only while the chance to win is 0 (eu4.exe compares the whole percent
// x 1000 with 750), with 100 x seats in 10000 a day, divided by the whole years until the debate may end when that is
// positive. Then among opposing seats with a bribe whose trigger holds, each scores the bribe's ai_will_do x 100 plus
// a random whole number below it; the best above zero is bribed.
inline bool preview_parliament_ai_bribe(preview_catalog& catalog, unsigned country, std::mt19937& dice) {
	auto& state = catalog.parliaments[country];
	if(state.issue.empty() || preview_parliament_chance_to_win(state) * 1000 >= 750) return false;
	int chance = 100 * int(state.backing.size());
	const int years_left = (preview_parliament_debate_end(catalog, country, state) + int(catalog.start_days)) / 365 -
		int((catalog.start_days + catalog.today) / 365);
	if(years_left > 0) chance /= years_left;
	if(std::uniform_int_distribution<int>(0, 9999)(dice) >= chance) return false;
	const preview_trigger_scope scope{&catalog, country, int((catalog.start_days + catalog.today) / 365)};
	int best_row = -1;
	int64_t best_score = 0;
	for(size_t row = 0; row < state.backing.size() && row < state.bribes.size(); ++row) {
		if(state.backing[row].second || state.bribes[row] < 0) continue;
		auto const& bribe = catalog.parliament_bribes[size_t(state.bribes[row])];
		auto const& doc = *catalog.event_documents[bribe.document];
		if(bribe.trigger && preview_eval_trigger(doc, bribe.trigger, scope) != true) continue;
		const int64_t weight = bribe.ai_will_do ? std::llround(std::max(0.0, preview_ai_will_do(doc, bribe.ai_will_do, scope)) * 1000.0) : 1000;
		int64_t score = weight * 100;
		if(weight + 300000 > 0x3b9f5de0) continue; // eu4.exe scores these below zero
		if(score / 1000 > 0) score += std::uniform_int_distribution<int64_t>(0, score / 1000 - 1)(dice) * 1000;
		if(score > best_score) { best_score = score; best_row = int(row); }
	}
	return best_row >= 0 && preview_parliament_bribe(catalog, country, size_t(best_row), dice);
}
inline bool preview_parliament_ai_day(preview_catalog& catalog, unsigned country, std::mt19937& dice) {
	if(!preview_parliament_ai_due(catalog, country)) return false;
	bool acted = false;
	// First a seat, while below the target.
	if(int(preview_parliament_seats(catalog, country).size()) < preview_parliament_seat_target(catalog, country))
		if(const auto province = preview_parliament_pick_seat(catalog, country, dice)) { preview_parliament_add_seat(catalog, country, province, dice); acted = true; }
	auto& state = catalog.parliaments[country];
	if(!state.issue.empty()) return preview_parliament_ai_bribe(catalog, country, dice) || acted;
	if(!preview_parliament_can_start(catalog, state)) return acted;
	if(state.offered.empty()) preview_parliament_offer(catalog, country, dice);
	const preview_trigger_scope scope{&catalog, country, int((catalog.start_days + catalog.today) / 365)};
	std::string best;
	int64_t best_score = 0;
	for(auto const& key : state.offered) {
		const auto* issue = preview_parliament_issue(catalog, key);
		if(!issue) continue;
		auto const& doc = *catalog.event_documents[issue->document];
		if(issue->allow && preview_eval_trigger(doc, issue->allow, scope) != true) continue;
		const int64_t weight = issue->ai_will_do ? std::llround(std::max(0.0, preview_ai_will_do(doc, issue->ai_will_do, scope)) * 1000.0) : 1000;
		int64_t score = weight;
		if(weight + 300000 > 0x3b9f5de0) score = 300000000; // eu4.exe's cap
		else if(weight / 1000 > 0) score += std::uniform_int_distribution<int64_t>(0, weight / 1000 - 1)(dice) * 1000;
		if(score > best_score) { best_score = score; best = key; }
	}
	return (!best.empty() && preview_parliament_start_debate(catalog, country, best, dice)) || acted;
}
// The debate's outcome (FUN_140963020): won when a roll of 0-99 is below the chance to win. A won issue's modifier runs
// for its effect duration; a lost one costs PARLIAMENT_PRESTIGE_HIT prestige.
inline void preview_parliament_resolve(preview_catalog& catalog, unsigned country, std::mt19937& dice) {
	auto& state = catalog.parliaments[country];
	if(state.issue.empty() || country >= catalog.countries.size()) return;
	const bool won = std::uniform_int_distribution<int>(0, 99)(dice) < preview_parliament_chance_to_win(state);
	const auto* issue = preview_parliament_issue(catalog, state.issue);
	if(won && issue) {
		if(!state.enacted.empty()) preview_remove_country_modifier(catalog, country, "parliament_issue_" + state.enacted);
		const int years = (issue->effect_duration > 0 ? issue->effect_duration : catalog.defines.get_int("NCountry.PARLIAMENT_EFFECT_DURATION", 10)) +
			int(preview_parliament_modifier(catalog, country, "parliament_effect_duration"));
		preview_add_country_modifier(catalog, country, "parliament_issue_" + issue->key, catalog.today, std::max(1, years) * 365);
		state.enacted = issue->key;
		state.enacted_until = int(catalog.today) + std::max(1, years) * 365;
	} else if(!won) {
		catalog.countries[country].prestige = std::clamp(catalog.countries[country].prestige + catalog.defines.get("NCountry.PARLIAMENT_PRESTIGE_HIT", -20.0), -100.0, 100.0);
	}
	state.last_result = won ? 1 : -1;
	// FUN_1409644c0: result 1 fires on_parliament_debate_succeeded, 0 on_parliament_debate_failed.
	preview_fire_on_action(catalog, won ? "on_parliament_debate_succeeded" : "on_parliament_debate_failed", country, &dice);
	state.issue.clear();
	state.backing.clear();
	// DropParliamentIssue (FUN_1409644c0) then tops the offered issues up (FUN_140965d80); the list is never cleared.
	preview_parliament_offer(catalog, country, dice);
}
// Automatic seats, monthly for every country with a parliament, the player's too (FUN_14037a6a0 from the monthly
// country update FUN_1402f36c0): a capital without a seat gets one at once; otherwise, below the seat target, a seat
// comes with a 1-in-4 roll while under half the target, else (or when that roll fails) a 1-in-12 roll, on the
// province preview_parliament_pick_seat chooses (FUN_140962540 with the game's random generator). Each costs or gives
// the age's automatic_seat_in_parliament absolutism. Not modelled: what FUN_140963df0 / FUN_140965970 do after it.
inline void preview_parliament_automatic_seats(preview_catalog& catalog, std::mt19937& dice) {
	for(unsigned country = 1; country < catalog.countries.size(); ++country) {
		auto const& c = catalog.countries[country];
		if(!c.owned || !preview_has_parliament(catalog, country)) continue;
		uint16_t province = 0;
		if(c.capital && c.capital < catalog.province_profiles.size() && c.capital < catalog.owners.size() && catalog.owners[c.capital] == country &&
				!catalog.province_profiles[c.capital].parliament) {
			province = uint16_t(c.capital);
		} else {
			const int seats = int(preview_parliament_seats(catalog, country).size()), target = preview_parliament_seat_target(catalog, country);
			if(seats >= target) continue;
			bool roll = seats * 2 < target && std::uniform_int_distribution<int>(0, 3)(dice) == 1;
			if(!roll) roll = std::uniform_int_distribution<int>(0, 11)(dice) == 1;
			if(!roll) continue;
			province = preview_parliament_pick_seat(catalog, country, dice);
		}
		if(province) preview_parliament_add_seat(catalog, country, province, dice, "automatic_seat_in_parliament");
	}
}
// Monthly (FUN_140963df0): a debate at a 100% chance to win resolves; otherwise one past its end day resolves with
// PARLIAMENT_CHANCE_OF_DECISION percent. Then the offered issues are topped up (FUN_140965970 -> FUN_140965d80).
inline void preview_parliament_month(preview_catalog& catalog, std::mt19937& dice) {
	preview_parliament_automatic_seats(catalog, dice);
	std::vector<unsigned> ending;
	for(auto& [country, state] : catalog.parliaments) {
		if(state.issue.empty() || country >= catalog.countries.size()) continue;
		if(preview_parliament_chance_to_win(state) < 100) {
			if(int(catalog.today) < preview_parliament_debate_end(catalog, country, state)) continue;
			if(std::uniform_int_distribution<int>(0, 99)(dice) >= preview_parliament_chance_to_end(catalog, country)) continue;
		}
		ending.push_back(country);
	}
	for(const auto country : ending) preview_parliament_resolve(catalog, country, dice);
	for(unsigned country = 1; country < catalog.countries.size(); ++country)
		if(catalog.countries[country].owned && preview_has_parliament(catalog, country)) preview_parliament_offer(catalog, country, dice);
}

} // namespace extension
