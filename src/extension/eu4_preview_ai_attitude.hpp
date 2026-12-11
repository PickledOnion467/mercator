#pragma once
#include "eu4_preview_military_sim.hpp"

// The AI's attitude of one country towards another (eu4.exe CAIStrategy::CalcAttitudes FUN_140184180 -> FUN_140a67390;
// docs/EU4_AI_TRACE.md "AI attitudes"). eu4.exe asks each of the 15 attitude types for a score (vtable +0x70), counts
// the current attitude's x 1.5 and keeps the highest positive one; the save stores it as active_relations.<TAG>.attitude.
// Ported here are the types whose score Mercator has the inputs for; the rest (neutral, friendly, hostile, threatened,
// protective, defensive, domineering, outraged, allied) need the AI strategy's antagonism map and are not decided (empty).
// - rivalry: every rival pair in the 1444 save holds it (1,159 of 1,160); the neutral, hostile and subject scores all
//   give a rival 0 or 1 (FUN_1400e66c0, FUN_1400e6850, FUN_1400e7e50 ...), its own score FUN_1400e67f0 is not decompiled.
// - overlord (vtable 141c3b7c0, FUN_1400e7e50): 50000 towards a subject, nothing for a rival.
// - towards the overlord, by the subject's liberty desire ld (FUN_1403ca1a0, kept within MIN/MAX_LIBERTY_DESIRE):
//   loyal (141c3b748, FUN_1400e7f80) 50000 below HIGH_LIBERTY_DESIRE (50); disloyal (141c3b568, FUN_1400e80c0) 50000 from
//   50 below 100; rebellious (141c3b5e0, FUN_1400e8210) 50000 at 100. The relation's +0x25 state (1: loyal and 2:
//   rebellious at 20,000,000) is not modelled.
// The scores beat neutral's 750 and are only outbid by the 20,000,000 / 1,000,000 cases, which these pairs do not reach
// in the scores read.
namespace extension {
inline std::string_view preview_ai_attitude(preview_catalog const& catalog, unsigned a, unsigned b) {
	const double high_liberty_desire = catalog.defines.get("NCountry.HIGH_LIBERTY_DESIRE", 50.0);
	if(!a || !b || a == b || a >= catalog.countries.size() || b >= catalog.countries.size()) return {};
	auto const& ka = catalog.countries[a];
	auto const& kb = catalog.countries[b];
	const int today = int(catalog.today);
	for(auto const& [rival, day] : ka.rivals)
		if(rival == b && day <= today) return "attitude_rivalry";
	if(kb.overlord == a) return "attitude_overlord";
	if(ka.overlord == b) {
		if(ka.liberty_desire < 0) return {};
		const double ld = std::clamp(ka.liberty_desire, 0.0, 100.0);
		if(ld < high_liberty_desire) return "attitude_loyal";
		return ld < 100.0 ? "attitude_disloyal" : "attitude_rebellious";
	}
	return {};
}
// Trust of a towards b at the start (relation byte +0x1e, docs/EU4_AI_TRACE.md "Trust"), the parts with a traced source:
// - 50 for every new relation (FUN_14028a670, FUN_14028e860, FUN_140a65720);
// - overlord and subject: + the subject type's trust_on_start each way (common/subject_types, "Overlord and subject will
//   each get this much extra trust with each other at game start");
// - a rival (in a's rival list): at most 40, the cap the yearly drift FUN_1402f9c50 puts on a rival's trust.
// Not counted (writers not found): allies 60, past wars and truces 45 / 55, historical friends 60 and rivals 25, core
// claimants 40, and the 84 mutual-rival relations at 38 in the 1444 save.
inline double preview_start_trust(preview_catalog const& catalog, unsigned a, unsigned b) {
	if(!a || !b || a == b || a >= catalog.countries.size() || b >= catalog.countries.size()) return 50.0;
	auto const& ka = catalog.countries[a];
	auto const& kb = catalog.countries[b];
	double trust = 50.0;
	const auto subject_type = kb.overlord == a ? kb.subject_type : ka.overlord == b ? ka.subject_type : std::string{};
	if(!subject_type.empty())
		if(const auto found = catalog.subject_trust_on_start.find(subject_type); found != catalog.subject_trust_on_start.end()) trust += found->second;
	for(auto const& [rival, day] : ka.rivals)
		if(rival == b && day <= int(catalog.today)) trust = std::min(trust, 40.0);
	// Trust bought with favours (eu4_preview_ai_favors.hpp), at most 100.
	for(auto const& r : ka.favor_relations)
		if(r.target == b) { trust = std::min(100.0, trust + r.trust_bought); break; }
	return trust;
}
}
