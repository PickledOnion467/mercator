#pragma once
#include <algorithm>
#include <charconv>
#include <map>
#include "eu4_ui_layout.hpp"
#include "mercator/eu4/script.hpp"
#include "eu4_preview_defines.hpp"
#include <climits>
#include <optional>
#include <set>
#include <array>
#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace extension {
// Days since the start date. 32 bits like sys::date: 16 bits ran out 179 years after 1444.
using preview_day = uint32_t;
struct preview_national_idea {
	std::wstring name, effect;
	std::wstring picture; // gfx/interface/ideas_EU4/<first modifier>.dds
};
// A technology level as the technology page shows it.
struct preview_technology_level {
	std::wstring name;
	int year = 0;
	std::vector<std::pair<std::string, double>> modifiers;
	std::vector<std::pair<std::string, double>> expects_institution; // cost penalty while the institution is not embraced
	std::vector<std::string> enables; // units the level unlocks (`enable = <unit>`), in file order
	std::vector<std::string> unlocks; // `<key> = yes`: buildings, governments and may_* flags the level allows, in file order
};

// One mission of a starting mission tree: column (slot 1-5), row, name, icon sprite and prerequisites.
struct preview_mission_cell {
	unsigned slot = 0, row = 0;
	std::wstring name, required;
	std::string icon;
	bool shield = false; // the series has has_country_shield
	std::string key; // the mission's key, its prerequisites' keys, and its trigger and effect (event_documents[document])
	std::vector<std::string> required_keys;
	uint32_t document = 0, trigger = 0, effect = 0, ai_weight = 0;
	bool completed = false;
};

struct preview_country {
	dcon::nation_id nation{};
	std::wstring label, name, profile;
	std::string tag;
	std::filesystem::path flag;
	uint16_t capital = 0;
	glm::vec2 position{};
	glm::vec2 label_anchor{};
	bool has_label_anchor = false;
	unsigned owned = 0;
	int64_t total_development = 0;
	// Province name sets this country uses, in EU4's order: its tag's, its primary culture's, its culture group's
	// (indices into preview_catalog::province_name_sets; UINT32_MAX when absent).
	std::array<uint32_t, 3> province_name_sets{UINT32_MAX, UINT32_MAX, UINT32_MAX};
	// Selected-nation facts for the country selection screen (history and installed definitions).
	std::wstring government, religion, culture, technology_group, ruler, heir, national_ideas;
	// The national idea group's script key (FRA_ideas, a generic group such as western_ideas, ...; empty when none): the
	// save's active_idea_groups entry (Harbor #550).
	std::string national_ideas_key;
	std::wstring culture_group; // the primary culture's group, localised ("French")
	std::wstring adjective; // <TAG>_ADJ ("French"), as EU4 titles the missions view
	std::array<int, 3> ruler_skills{};
	// Court page: dynasties, heir skills and ages at the scenario start (-1 when no birth date is recorded).
	std::wstring ruler_dynasty, heir_dynasty;
	std::array<int, 3> heir_skills{};
	int ruler_age = -1, heir_age = -1;
	// Birth days relative to the start (negative: before it), for ages that advance with the date; INT_MIN when unknown.
	int ruler_birth = INT_MIN, heir_birth = INT_MIN, consort_birth = INT_MIN;
	bool heir_female = false;
	double heir_claim = 0;
	// The ruler's inauguration (history: the date of the last `monarch` entry; succession), a day relative to the start.
	int ruler_inauguration = INT_MIN;
	// Government attributes the succession rules read (eu4.exe government accessors at offsets 0xb8 heir, 0xf0 monarchy,
	// 0xa8 is_elective, 0x178 has_harem): the reforms' top-level `heir = yes` etc. over defaults_reform, the basic reform
	// first; is_elective and has_harem only with their DLC conditionals.
	bool gov_heir = false, gov_monarchy = false, gov_elective = false, gov_harem = false, gov_known = false;
	bool gov_devotion = false; // a reform with has_devotion = yes (uses_devotion: theocracies)
	// Further attributes (offsets 0x90 religion, 0x98 republic, 0xa0 dictatorship, 0xd0 has_meritocracy, 0x170 papacy).
	bool gov_religion = false, gov_republic = false, gov_dictatorship = false, gov_meritocracy = false, gov_papacy = false, gov_maintain_dynasty = false;
	// Term elections (has_term_election, the reform's duration in years; the last election, days from the start: the
	// start date for every country, as EU4's saves show).
	// Opinion modifiers this country holds towards others (add_opinion; eu4_preview_events.hpp): the value now, and the
	// day it expires (INT_MAX: when it has decayed to 0, or never).
	struct opinion { unsigned target = 0; std::string modifier; double value = 0; int expires = INT_MAX; };
	std::vector<opinion> opinions;
	std::string personal_deity; // common/personal_deities key (change_personal_deity), empty when none
	// Casus belli scripts gave this country (add_casus_belli): against whom, the common/cb_types key, and the day it
	// expires (INT_MAX: never).
	struct casus_belli { unsigned target = 0; std::string type; int until = INT_MAX; };
	std::vector<casus_belli> casus_belli;
	double splendor = 0; // ages' splendor (country +0x48): monthly_splendor a month with Mandate of Heaven; add_splendor
	// Dynamic power projection (add_power_projection): type -> current value (eu4_preview_events.hpp).
	std::vector<std::pair<std::string, double>> power_projection;
	// Rivals (country, day chosen): comparison runs read them from the save (MERCATOR_ROLLS_FILE "rival A B date").
	std::vector<std::pair<unsigned, int>> rivals;
	// This country's relation records that hold favours or bought trust (relation +0x20 favours and +0x1e trust, both in
	// eu4.exe's table at +0x1510; eu4_preview_ai_favors.hpp): target, favours in thousandths, trust bought with favours.
	// offensive_call_day: when this country last joined B's offensive war at B's call (relation date read against
	// OFFENSIVE_WAR_COOLDOWN; eu4_preview_events.hpp preview_call_to_arms_score).
	struct favor_relation { unsigned target = 0; int favors = 0; int trust_bought = 0; int offensive_call_day = INT_MIN; };
	std::vector<favor_relation> favor_relations;
	// The AI's diplomatic wishes and cooldowns (eu4_preview_ai_alliances.hpp): the minister's alliance wish records
	// (minister +0xab0: target, score) and the relations' cooldown ends (relation +0x30: target, day).
	std::vector<std::pair<unsigned, int>> ai_alliance_wishes;
	// The minister's royal marriage (token 0x28df) and improve relation (0x2ddb) wish records: target, score.
	std::vector<std::pair<unsigned, int>> ai_marriage_wishes, ai_improve_wishes;
	// Diplomats improving relations (eu4_preview_ai_alliances.hpp): the targets, one diplomat each, until the target's
	// improved_relation opinion of this country reaches its max.
	std::vector<unsigned> improving;
	// Spy networks (eu4_preview_spy_networks.hpp): the size of this country's network in each target, in hundredths
	// (relation +0x18, 0 - 10000), the targets a diplomat is building one in (relation +0x46 bit 8), and the minister's
	// spy network wish records (token 0x3378): target, score.
	std::vector<std::pair<unsigned, int>> spy_networks;
	std::vector<unsigned> spying;
	std::vector<std::pair<unsigned, int>> ai_spy_wishes;
	// Coalitions (eu4_preview_ai_coalitions.hpp): the country this one is in a coalition against (+0x18f8, 0: none), the
	// members of the coalition against this one in joining order, the first leading (+0x1910 / +0x1920), and the AI's
	// preferred coalition target and score (+0x1900 / +0x1908, the save's preferred_coalition_target / _score).
	unsigned coalition_target = 0;
	std::vector<unsigned> coalition_members;
	unsigned preferred_coalition_target = 0;
	int preferred_coalition_score = 0;
	std::vector<std::pair<unsigned, int>> diplomat_cooldowns;
	// The poster's usage map (country +0x2748): each power-costing diplomatic action's count (eu4_preview_ai_claims.hpp).
	std::vector<std::pair<std::string, float>> ai_action_uses;
	std::vector<unsigned> ai_friendly; // the countries this AI's attitude is friendly towards (preview_ai_alliance_day)
	// The AI strategy's rival candidates (+0x3d8 +0x2c0, the save's ai rival = { id value }) and whether the first rivals
	// were chosen (+0x2896, the save's initialized_rivals) (eu4_preview_ai_rivals.hpp).
	std::vector<std::pair<unsigned, int>> ai_rival_candidates;
	// The AI strategy's vassal score (+0x188 map; AddVassalScore FUN_14017f220, eu4_preview_ai_vassalize.hpp), in the
	// order of the last update (the +0x168 log, oldest first), and the targets of its domineering attitude.
	std::vector<std::pair<unsigned, int>> ai_vassal_score;
	std::vector<unsigned> ai_domineering;
	// The befriend builder's antagonize from the vassal score's conquest route (FUN_14018c8f0 -> FUN_14017e970,
	// ai_strategy.cpp:4664), from the last 30-day pass; preview_ai_enemy_antagonism adds it after its merge.
	std::vector<std::pair<unsigned, int>> ai_vassal_antagonize;
	// The antagonism list (strategy +0x110, read through country +0x4e8) from the last 30-day pass, and the countries
	// this AI's attitude is hostile towards (FUN_1400e6850; eu4_preview_ai_vassalize.hpp preview_ai_hostile_score).
	std::vector<std::pair<unsigned, int>> ai_antagonism;
	std::vector<unsigned> ai_hostile;
	std::vector<unsigned> ai_threats; // the countries on this AI's threat list (+0xc8 map, read by FUN_14017d670) from the 30-day pass
	bool rivals_initialized = false;
	bool gov_term_election = false;
	bool gov_foreign_slave_rulers = false, gov_royal_marriage = true; // defaults_reform: royal_marriage = yes
	// Reform flags nomad (is_nomad), native_mechanic (is_native_tribe) and allow_migration (is_migratory_tribe).
	bool gov_nomad = false, gov_native = false, gov_migratory = false;
	bool gov_tribal = false; // reform flag tribal (attribute offset 0xf8, FUN_1407ac310)
	// A native tribe's administrative, diplomatic and military development in thousandths (eu4.exe tribe object, country
	// +0x9a78, fields +0x1c / +0x20 / +0x24). FUN_1404202d0 starts each at NCountry.TRIBE_STARTING_DEV (3) x 1000 / 3.
	std::array<int32_t, 3> tribe_development{1000, 1000, 1000};
	int gov_term_years = 0, last_election = 0;
	// common/countries monarch_names: name (regnal number dropped) and weight; a negative weight is a female name.
	std::vector<std::pair<std::wstring, int>> monarch_names;
	// common/countries historical_idea_groups (FUN_1403d8080's list; the AI's idea-group weight x 2 for these).
	std::vector<std::string> historical_idea_groups;
	// The AI's short-term power pool (AI +0x3c / +0x40 / +0x44, whole points): its spending tree uses only the power above it.
	std::array<int, 3> ai_pool{};
	// The consort (history `queen`, define_consort).
	bool has_consort = false, consort_female = true;
	std::wstring consort_name, consort_dynasty;
	std::array<int, 3> consort_skills{};
	std::string consort_country;
	// Advisors: one seat per category (0 adm, 1 dip, 2 mil) and the pool to hire from (eu4_preview_advisors.hpp).
	struct advisor {
		std::wstring name;
		std::string type, culture, religion;
		unsigned category = 0;
		int skill = 1;
		bool female = false, discount = false;
		preview_day hired = 0;
		int since = INT_MIN; // the advisor's date (+0x2a8: history date, or when it entered the pool), for its death roll
		int until = INT_MAX; // the history's death date (history/advisors death_date)
	};
	std::array<std::optional<advisor>, 3> advisors;
	std::vector<advisor> advisor_pool;
	bool pool_from_rolls = false; // comparison mode: the pool comes from the rolls file's advisors, not Mercator's roll
	std::string cult; // the fetishist cult or dreamtime story held (comparison runs: the save's, "cult" lines)
	// Subjects at the start date (history/diplomacy): country index and localised subject type.
	std::vector<std::pair<unsigned, std::wstring>> subjects;
	bool is_emperor = false; // the Holy Roman Emperor at the start (history/diplomacy)
	bool lucky = false; // a lucky nation (preview_choose_lucky_nations)
	double setup_manpower = 0; // the pool after the start draw, before the setup's two monthly updates (eu4_preview_military.hpp)
	bool is_elector = false; // an elector at the start (country history)
	bool regency = false; // a regency council (history: the monarch has regent = yes)
	bool war_taxes = false; // war taxes raised (country +0xd08; preview_set_war_taxes)
	bool consort_regent = false; // the regency is the former consort's (has_consort_regency)
	// War exhaustion (country +0xd10; 0 at the start, MAX_WAR_EXHAUSTION 20) and whether enemies have held its provinces
	// (occupation adds war exhaustion in EU4 in a way not traced, so the value is then only a lower bound).
	double war_exhaustion = 0;
	double revanchism_applied = 0; // the share of recovery_motivation now in start_modifiers
	double corruption_applied = 0, tech_lag_corruption = 0; // the share of the corruption static modifier, the lagging tech term
	// The neighbour technology bonus (preview_neighbor_tech_month): each category's lead (levels another country is
	// ahead, country +0x96d8 -> +8), the cost modifiers and yearly corruption now applied, and the months since computed.
	std::array<uint8_t, 3> neighbor_tech_lead{};
	std::array<double, 3> neighbor_tech_applied{};
	double neighbor_corruption_applied = 0;
	int neighbor_tech_months = -1; // -1: never computed
	// Active policies (common/policies), in the order enacted: the policy (index into preview_catalog::policies), its
	// power category (0 adm, 1 dip, 2 mil) and the day it was enacted (preview_catalog::today).
	struct active_policy { uint16_t policy = 0; uint8_t category = 0; int32_t day = 0; };
	std::vector<active_policy> active_policies;
	// Root out corruption: the budget slider (0-1, the player's) and the share of root_out_corruption now applied.
	double root_out_slider = 0, root_out_applied = 0;
	// The army and navy maintenance sliders (country +0xe0c / +0xe10, 0-1; the player's): upkeep x (0.5 + slider / 2),
	// maximum morale x slider (eu4_preview_military_sim.hpp preview_max_morale).
	double land_maintenance = 1, naval_maintenance = 1;
	// The shares of the static modifiers prestige (prestige / 100) and num_of_marriages (royal marriages) in start_modifiers.
	double prestige_applied = 0, marriages_applied = 0;
	double navy_tradition = 0; // country +0xe44, 0-100 (army tradition is military.army_tradition, +0xe40)
	double absolutism = 0; // country +0x4c, 0 to max_absolutism
	// The scale of each level-scaled static modifier (legitimacy, horde_unity ...) now in start_modifiers.
	std::unordered_map<std::string, double, preview_fast_hash, std::equal_to<>> static_scale_applied;
	double revanchism = 0; // 0..100 (eu4_preview_war.hpp preview_enforce_peace, eu4_preview_events.hpp preview_revanchism_month)
	bool war_exhaustion_lower_bound = false;
	double war_exhaustion_applied = 0; // the war exhaustion whose static modifier is in start_modifiers
	double reform_progress = 0; // government reform progress (eu4_preview_events.hpp preview_reform_progress_month)
	double republican_tradition_applied = 0; // the republican tradition whose static modifier is in start_modifiers
	double over_capacity_applied = 0; // the over-capacity share whose static modifier is in start_modifiers
	// Government and religious values events change. Start values as the 1444 save shows them: mercantilism 10 (or the
	// history's), republican tradition 100 for republics, horde unity 100 for steppe hordes, piety and army
	// professionalism from the history, the rest 0. Ranges: piety -1..1, army professionalism 0..1, others 0..100
	// (papal influence and church power not below 0).
	double mercantilism = 10, republican_tradition = 0, piety = 0, devotion = 0, papal_influence = 0, horde_unity = 0,
		army_professionalism = 0, meritocracy = 0, church_power = 0;
	std::vector<std::string> ruler_modifiers; // add_ruler_modifier names for the current ruler (history and events)
	std::vector<std::pair<uint16_t, int>> ai_wanted; // the AI's wanted provinces (compact id, value): eu4.exe conquer_prov, mission term (preview_ai_mission_wants)
	// The province score's part of conquer_prov (preview_ai_province_score), kept apart from ai_wanted: its gate is missing,
	// so it lists provinces the save does not, and fed to the war targets it starts wars EU4 does not (KAR on RAM by
	// France1445_02_02). Dumped with ai_wanted (MERCATOR_PROVINCE_DUMP=ALL) for the conquer_prov comparison.
	std::vector<std::pair<uint16_t, int>> ai_scored;
	std::unordered_map<std::string, preview_day> flag_dates; // day each country flag was set (had_country_flag)
	// Disasters (eu4_preview_disasters.hpp), by catalog.disasters index: progress in thousandths (100000 starts it),
	// whether it is moving (FUN_1403e0c30's +0xcc8), and the disasters running.
	std::vector<int> disaster_progress;
	std::vector<uint8_t> disaster_moving;
	std::vector<uint16_t> active_disasters;
	std::vector<std::pair<int, std::string>> disaster_modifiers; // add_disaster_modifier: (disaster, country modifier) gone at its end
	// Start-date relations (history/diplomacy) and the subject relation.
	std::vector<unsigned> allies, royal_marriages, guaranteed_by;
	unsigned overlord = 0;
	unsigned trade_league_leader = 0; // the trade league this country is a member of (its leader), 0: none
	unsigned transfer_trade_to = 0; // comparison runs: the country the save's AI agreed to transfer trade power to, from transfer_trade_day
	int transfer_trade_day = 0;
	std::string subject_type; // common/subject_types key when a subject
	double liberty_desire = -1; // a subject's liberty desire, computed monthly (preview_update_liberty_desire); -1 when not computed
	int subject_since = 0; // calendar days (catalog.start_days scale) the subject relation began (history start_date)
	std::string colonial_nation_region; // a colonial nation: its colonial region's key (common/colonial_regions)
	int call_for_peace = 0; // months of call for peace (country +0xbb4, FUN_1402f36c0 / FUN_1403c5200)
	unsigned annexing = 0; int annex_progress = 0; // diplomatic annexation of a subject in progress (eu4_preview_ai_annex.hpp), progress in thousandths
	preview_day annex_started = 0; // the day (catalog.today) the annexation began, for native saves (diplomacy annexation start_date); 0 with none
	std::array<unsigned, 3> tech{}; // administrative, diplomatic, military technology levels
	std::vector<std::string> institutions; // embraced institutions (common/institutions keys)
	std::vector<std::string> accepted_culture_keys; // the history's accepted cultures (keys)
	std::string ruler_culture_key; // the ruler's culture when it is not the primary culture (history `monarch` culture)
	// The ruler's and heir's religions when not the state religion, and the heir's culture when not the primary culture
	// (history monarch/heir religion and culture, define_ruler/define_heir, set_ruler_religion, set_heir_religion,
	// set_heir_culture); empty: they follow the state religion / primary culture. change_religion converts both.
	std::string ruler_religion_key, heir_religion_key, heir_culture_key;
	// Idea groups chosen (catalog.idea_groups index) with the ideas taken, in slot order (eu4_preview_ideas.hpp), and the
	// national ideas' modifiers, unlocked one per 3 ideas taken.
	struct idea_choice { uint16_t group = 0; uint8_t taken = 0; };
	std::vector<idea_choice> idea_choices;
	std::vector<std::vector<std::pair<std::string, double>>> national_idea_modifiers;
	std::vector<std::pair<std::string, double>> national_ambition;
	std::vector<std::pair<std::string, double>> national_traditions; // the national ideas' traditions (in start_modifiers)
	// Nation formation (change_tag): the slot that now holds the tag this country had (for swap_non_generic_missions),
	// and the tag's own name kept while override_country_name shows another (restore_country_name).
	unsigned formed_from = 0;
	// The tag this slot had when the catalog was built; never changes (change_tag swaps `tag`), so saves can map slots
	// to their starting identity across formations.
	std::string start_tag;
	// The tag whose mission tree this slot holds: start_tag until swap_non_generic_missions swaps it with the trees
	// (change_tag alone keeps the old tree), so mission state can be keyed by the tree's own tag.
	std::string mission_start_tag;
	std::wstring default_name;
	unsigned national_ideas_unlocked = 0;
	// Overextension as a fraction (0.496 = 49.6%), and the share of the over_extension static modifier now in
	// start_modifiers (eu4_preview_economy.hpp, preview_update_overextension).
	double overextension = 0, overextension_applied = 0;
	std::vector<std::pair<std::string, double>> monument_applied; // the great projects' country_modifiers now in start_modifiers
	struct coring_entry { uint16_t province = 0, months_left = 0; };
	std::vector<coring_entry> coring; // provinces being made cores (eu4_preview_cores.hpp)
	// The realm's standing at the start date, as in the 1444 save: stability 0 for every country (England's 1 comes from
	// an event), corruption 0, legitimacy 100 for monarchies (republican tradition and devotion are not modelled), and
	// prestige +5 for independent countries and -5 for subjects (598 of 665 countries; the rest moved by events).
	bool monarchy = false;
	// Event state: country flags (set_country_flag) and timed country modifiers (add_country_modifier with a duration;
	// until 0 = permanent), whose effects are in start_modifiers while they last (eu4_preview_events.hpp).
	std::vector<std::string> flags;
	// Script variables (set_variable, change_variable ...) in thousandths: EU4's fixed point (eu4_preview_events.hpp).
	// Ordered, so walking them is the same on every machine.
	std::map<std::string, int64_t, std::less<>> variables;
	// Script keys for triggers evaluated during play (eu4_preview_events.hpp).
	std::string religion_key, religion_group_key, culture_key, culture_group_key, government_key, technology_group_key;
	std::vector<std::string> reform_keys;
	// Reform levels left empty at the start: a dropped reform (potential failed) with lock_level_when_selected keeps its
	// level as "" in EU4's reform stack, still counted as filled (preview_reform_levels_filled).
	std::vector<size_t> vacant_reform_levels;
	std::vector<std::string> historical_friends, historical_rivals; // tags from the country history
	std::string secondary_religion_key; // the history's secondary_religion (syncretic faith), empty when none
	std::vector<std::string> privilege_keys; // estate privileges held (the history's set_estate_privilege)
	std::unordered_map<std::string, int> privilege_granted; // privilege -> the day it was granted (absent: at the start)
	std::unordered_map<std::string, int> interaction_ready; // crown land interactions: the day each may be used again
	// The AI's estate pass flag (AI object +0x3a, FUN_1400a00e0): set on the country's day of the 64-day cycle, kept while
	// a pass grants, revokes or finds an interaction. Taken to start set: by 1444.11.15 nearly every AI in the saves has
	// granted three privileges, one a day, which a pass only every 64 days could not do.
	bool estate_pass_active = true;
	// Estate agendas (common/estate_agendas): the agenda generate_estate_agenda drew for each estate (index into
	// preview_catalog::estate_agendas), the active one (-1: none) and the agendas completed per estate.
	std::unordered_map<std::string, int> agenda_cache;
	int active_agenda = -1;
	std::unordered_map<std::string, int> agendas_completed;
	struct timed_modifier { std::string name; preview_day until = 0; };
	std::vector<timed_modifier> timed_modifiers;
	bool free_city = false; // a starting reform with free_city = yes
	bool ruler_female = false; // from the country history's monarch (female = yes)
	std::vector<std::string> ruler_personalities; // add_ruler_personality in the history since the ruler took the throne
	std::unordered_map<std::string, double> personality_applied; // the ruler personalities' modifiers in start_modifiers
	bool personalities_rolled = false; // the ruler's personalities are complete (preview_ruler_personalities_month)
	std::string ai_personality; // common/ai_personalities key drawn at the start (preview_start_ai_personalities)
	// The AI's diplomacy tick (preview_ai_diplomacy_schedule): the next tick's day and whether it runs today; the war plan
	// (preview_ai_war_day): the planned war's target and start.
	preview_day ai_diplomacy_next = 0, ai_war_plan_day = 0;
	unsigned ai_war_plan = 0;
	bool ai_diplomacy_due = false;
	bool rank_defaulted = false; // the history sets no government_rank at the start (the default applies)
	int focus_changed = INT_MIN; // the day the player last changed national focus (catalog.start_days scale; INT_MIN: never)
	// Factions (common/factions) of the government's reforms, with their influence; the top one's modifier is applied
	// (preview_sync_factions) and recorded in faction_applied.
	std::vector<std::pair<std::string, double>> factions;
	std::string faction_applied;
	// When the country's last war ended (calendar days; INT_MIN: never, the save's 1.1.1). Unknown for countries whose
	// history/wars only has wars after the start (the 1444 save gives them later dates by a rule not identified).
	int last_war_ended = INT_MIN; bool last_war_known = true;
	// set_heir_flag: flags of the heir they were set for (its name and birth day); a new heir starts without any.
	std::vector<std::string> heir_flags; std::wstring heir_flags_of; int heir_flags_birth = INT_MIN;
	// The day each heir flag was set, beside heir_flags (catalog.today's scale, negative before the start; INT_MIN unknown).
	std::vector<int> heir_flag_days;
	bool ruler_leader = false;
	double patriarch_authority = 0, patriarch_applied = 0; // 0-1; the share of patriarch_authority_global applied
	// Government mechanic powers ("mechanic|power" -> value; absent: the power's default), frozen ones, the scaled
	// modifiers' applied shares ("mechanic|power|i"), and the ruler they were last seen under (reset_on_new_ruler).
	std::unordered_map<std::string, double> gov_powers, gov_power_applied;
	std::unordered_set<std::string> gov_powers_frozen;
	std::wstring gov_power_ruler; // the ruler leads armies (a history monarch with a leader block; cleared with a new ruler)
	std::vector<std::string> heir_personalities, consort_personalities; // rolled by age (preview_ruler_personalities_month)
	std::vector<int> ruler_flag_days; // the day each ruler flag was set, beside ruler_flags (as heir_flag_days)
	std::vector<std::string> ruler_flags; // set_ruler_flag (history and events) for the current ruler
	// Start-date facts for triggers during play: the start conditions' country facts (is_part_of_hre, dominant_religion
	// ...), the capital's area / region / superregion / continent, and the starting reforms' custom attributes.
	std::unordered_map<std::string, std::string> start_facts, start_capital;
	std::vector<std::string> government_attributes;
	bool government_attributes_known = false;
	bool trade_posts = false; // a reform with can_use_trade_post (merchant republics, plutocracies): start fleets keep light ships
	double stability = 0, corruption = 0, legitimacy = 0, prestige = 0;
	std::vector<std::string> subject_sprites; // per subject: its subject type's `sprite` (common/subject_types)
	// Trade page: merchants and non-technology trade efficiency/range (base_values + national traditions).
	double merchants = 0, trade_efficiency_bonus = 0, trade_range_bonus = 0;
	double diplomats = 0, missionaries = 0, colonists = 0; // envoys: base_values + religion + national traditions
	// Government page: starting reforms (name, effects, icon sprite) and cultures by acceptance, with the
	// development and province count of the nation's provinces of each culture.
	struct reform { std::wstring name, effect, icon; };
	std::vector<reform> reforms;
	struct culture_share { std::wstring name; int64_t development = 0; unsigned provinces = 0; std::string key; };
	std::vector<culture_share> accepted_cultures, other_cultures;
	// Estates the nation has at the start date (name, GFX_estates_icons frame); `estates_known` is false when
	// a trigger could not be decided, so the page explains instead of listing a partial set.
	std::vector<std::pair<std::wstring, int>> estates;
	// Per estate (same order): its start-date influence (percent) and land share (percent of development), and whether every
	// influence condition could be decided (otherwise the influence is a lower bound and the shares are approximate).
	std::vector<std::string> estate_keys; // common/estates keys of `estates`, same order
	std::unordered_map<std::string, double> estate_modifier_applied; // "estate|key" -> the estate country modifier amount applied
	// Merchants the player has placed: the node, and whether it collects there or steers trade to outgoing link `direction`.
	struct merchant { uint16_t node = 0; bool steer = false; uint16_t direction = 0; uint16_t days_left = 0; }; // days_left: still travelling
	std::vector<merchant> merchants_placed;
	int merchant_ai_next = -1; // the AI's next merchant evaluation day (eu4.exe: every 10-24 days)
	double advisor_budget = -1; // the AI's advisor budget post (+0x430[0]), kept month to month; -1: not set yet
	int last_debase = INT_MIN; // the day of the last debase_currency (the AI's test, preview_ai_debase)
	int debase_months = 0; // months of debase charges in use (country +0x109c): + DEBASE_MONTHS_PER_CHARGE a charge, - 1 a month
	int last_bankruptcy = INT_MIN; // the day the country last went bankrupt (country +0xe00, GoBankrupt FUN_14033b770)
	std::vector<double> estate_influence, estate_land;
	// Per estate (same order): loyalty (ESTATE_DEFAULT_LOYALTY 30 at the start; no drift toward an equilibrium yet) and
	// timed influence modifiers from events (estate index, desc key, influence, until day; 0 = permanent).
	std::vector<double> estate_loyalty;
	// History effects run at load (preview_country_record::effects) in event_documents[history_effects_document].
	uint32_t history_effects_document = 0;
	std::vector<uint32_t> history_effects;
	struct estate_influence_modifier { size_t estate = 0; std::string desc; double influence = 0; preview_day until = 0; };
	std::vector<estate_influence_modifier> estate_influence_modifiers;
	bool estate_influence_known = false;
	double crown_land = 100;
	bool estates_known = false;
	unsigned rank = 0, religion_icon = 0, technology_level = 0, forts = 0;
	double fort_level_total = 0; // the fort_level of its provinces summed (the country selection's FRONTEND_COUNTRY_FORTS)
	unsigned history_accepted_cultures = 0; // add_accepted_culture left standing in the history at the start date
	double tolerance_legitimacy_scale = -1; // the legitimacy static's scale as tolerance (unrest) sees it, refreshed yearly; < -0.5: none yet
	double uncontested_core_prestige = 0; // the static uncontested_cores x its cores on provinces others own (yearly prestige)
	// The newest unit of each kind the start technology has unlocked, as EU4's military and technology views list
	// them: infantry, cavalry, artillery, heavy ship, light ship, galley, transport (empty when none).
	std::array<std::wstring, 7> units;
	// National ideas (common/ideas): traditions and ambition as effect text, then the seven ideas.
	std::wstring traditions, ambition;
	// The window's summary row: first and second tradition, then the ambition (icon and value).
	std::array<std::wstring, 3> idea_summary_pictures, idea_summary_values;
	// Religion page: group, and tolerance (own, heretic, heathen) and missionary strength from the
	// base_values static modifier, the state religion's country modifiers and the national traditions.
	std::wstring religion_group;
	std::array<double, 3> tolerance{};
	double missionary_strength = 0;
	bool religion_known = false;
	// Starting mission tree (missions/*.txt series valid at the scenario start), row-major.
	std::vector<preview_mission_cell> missions;
	unsigned mission_rows = 0;
	// Prerequisite arrows per tier and slot (preview_mission_arrow bits).
	std::vector<std::array<uint16_t, 5>> mission_arrows;
	std::vector<preview_national_idea> ideas;
	uint32_t color = 0;
	uint32_t first_path = 0, last_path = 0;
	// Start-date country modifiers (base_values, national traditions, government reforms, technology) summed by key,
	// and the monthly economy and military values derived from them (eu4_preview_economy.hpp). Only looked up (the
	// province dump lists it), so it takes preview_fast_hash: the lookups were about 5% of the simulation's time.
	std::unordered_map<std::string, double, preview_fast_hash, std::equal_to<>> start_modifiers;
	std::array<glm::vec3, 3> unit_colors{glm::vec3(1.f), glm::vec3(1.f), glm::vec3(1.f)}; // common/country_colors color1-3
	std::array<std::string, 7> unit_keys;        // the unit type keys behind `units` (common/units file stems)
	std::string unit_type_key;                   // the land units' unit type (history unit_type, else the technology group)
	std::vector<std::string> historical_units;   // common/countries historical_units (country +0xd80; preview_ai_pick_units)
	std::vector<std::wstring> army_names, fleet_names; // common/countries army_names / fleet_names
	std::vector<std::wstring> leader_names; // common/countries leader_names (surnames for generated people such as envoys)
	// Land and naval quality at the start date (eu4_preview_military.hpp).
	struct military_values {
		bool known = false;
		double discipline = 1, land_morale = 0, naval_morale = 0, military_tactics = 0, combat_width = 0;
		double army_tradition = 0;
		// The manpower pool. EU4's 1444 pools come from its generated armies (15-93% of the maximum in the save); Mercator
		// starts it full, an approximation, and refills it monthly with the recovery.
		double manpower = 0;
		// Ducats. The start treasury is EU4's max(2 x monthly tax, 50) (docs/EU4_DECOMPILED_RULES.md). It grows by tax and
		// production and pays land, naval, fort and state upkeep monthly: trade and advisors are not modelled.
		double treasury = 0;
		// The AI's budget envelopes (eu4.exe country +0x404 pool, +0x408 land, +0x40c navy, +0x410 reserve), which always sum
		// to the treasury (preview_ai_budget_funds). funds_days counts the days since they were set up.
		std::array<double, 4> funds{};
		int funds_days = -1;
		// The monthly budget's inputs for the army post (preview_ai_budget_funds): the treasury when the last budget ran, the
		// savings post's starting value (last month's surplus) and whether the country militarises (FUN_14011f1a0).
		double budget_treasury = -1, budget_saved = 0;
		bool militarise = false;
		// The army post (+0x440) of the last monthly budget, which the recruiting minister's army mix reads
		// (preview_ai_force_shares); -1 before the first.
		double army_post = -1;
		// The traced fund split (FUN_14018e7f0, MERCATOR_FUND_SPLIT): the savings cap (+0x210, set once; -1 unset) and whether the
		// recruiting gate passed on the last check (SetNeedsRegiments, country +0x710 != -1).
		double savings_cap = -1;
		bool wants_regiments = false;
		// The AI building spender's kept choice (eu4.exe FUN_140119320: minister +0xa50 building, +0xa68 province; -1 / 0 none).
		int ai_build_building = -1; uint16_t ai_build_province = 0;
		// Country +0x714 (the AI budget's +0x33c), command 0x3002: set while the building spender has a choice (FUN_140119320)
		// or the country has loans (FUN_14011dc00), cleared on a building turn without a choice. The fund split
		// (FUN_14018e7f0) then treats the country as a saver.
		bool ai_saving = false;
		double ai_build_ratio = 0; // the building spender's value per ducat (+0xa60), the request's desire / 100
		// The ledger since the start, in eu4.exe's slots (income FUN_140af28a0: 0 tax, 1 production, 2 trade, 3 gold, 9 loans
		// (debasing books here too), 11 events, 12 spoils of war; expenses FUN_140af29f0: 0 advisor salaries, 1 interest, 2 state,
		// 6 army, 7 fleet, 8 forts, 10 missionaries, 11 raising armies, 12 building fleets, 14 buildings, 16 repaid loans, 18
		// hiring advisors, 19 events, 27 rooting out corruption, 28 embracing institutions, 31 trade company investments), to
		// compare with a save's lastyearincome / lastyearexpense. Booked where the treasury changes; not read by the rules.
		std::array<double, 19> income_book{};
		std::array<double, 38> expense_book{};
		// EU4's rolling table (lastyearincome / lastyearexpense) as a save shows it: the 1445 save holds both start bookings and
		// everything up to and including the 1 January month tick, but no construction begun in January and not the 1 February
		// tick (docs/EU4_DECOMPILED_RULES.md "Ledger slots outside 10%"; inferred: a month's table closes into the year table
		// one month tick late). So: the ledger at the end of the month tick before last, plus the start bookings once more.
		std::array<double, 19> income_tick{}, income_closed{}, income_start{};
		std::array<double, 38> expense_tick{}, expense_closed{}, expense_start{};
		// Bank loans (eu4_preview_war.hpp preview_advance_loans): amount, yearly interest in percent, months left.
		struct loan { double amount = 0, interest = 4; unsigned months = 60; };
		std::vector<loan> loans;
		double inflation = 0; // percent: INFLATION_FROM_LOAN (0.1) per loan taken
		// Monarch power (administrative, diplomatic, military). Each month: BASE_POWER_INCREASE (3) + the ruler's skill,
		// +2 in the national focus and -1 in the other two (no focus at the start), up to POWER_MAX (999). The start
		// is 14 months of that gain (matches 592 of 737 countries in the 1444 save; the rest had spent or had advisors).
		std::array<double, 3> power{};
		int focus = -1; // national focus: 0 adm, 1 dip, 2 mil, -1 none
		double sailors = 0; // the sailor pool; starts full like manpower (approximate)  // 0-100; the start value is 5 + 2 x the ruler's military skill
		// Damage multipliers: infantry, cavalry, artillery x fire, shock (technology plus modifiers).
		std::array<double, 3> fire{}, shock{};
	} military;
	struct economy_values {
		bool known = false;
		double monthly_tax = 0, monthly_production = 0;        // ducats per month
		double monthly_gold = 0; // gold mines: goods produced x GOLD_MINE_SIZE (40) x (1 - autonomy) a year, /12
		double max_manpower = 0, monthly_manpower = 0;         // men
		double max_sailors = 0, monthly_sailors = 0;           // sailors
		double land_force_limit = 0, naval_force_limit = 0;    // regiments, ships
	} economy;
};
// Administrative power to boost stability by one: PS_BOOST_STABILITY (100) x (1 + stability_cost_modifier).
inline double preview_stability_cost(preview_defines const& defines, preview_country const& country) {
	const auto found = country.start_modifiers.find("stability_cost_modifier");
	return defines.get("NCountry.PS_BOOST_STABILITY", 100.0) * std::max(0.0, 1.0 + (found == country.start_modifiers.end() ? 0.0 : found->second));
}
// A month's monarch power of one kind (0 adm, 1 dip, 2 mil), as eu4.exe FUN_14037f5f0 sums it: BASE_POWER_INCREASE (3) +
// the ruler's skill + the employed advisor's skill in that category + the national focus (+2 in it, -1 in the others)
// + the country_admin/diplomatic/military_power modifier (whole points). Not modelled: +1 at current_power_projection 50
// (power projection is not simulated; no country nears 50 at the start) and a cached country term.
// Free and possible policies of a category (eu4.exe FUN_140959d30 and FUN_140959a80): NCountry.BASE_FREE_POLICIES +
// free_<category>_policy, and NCountry.BASE_POSSIBLE_POLICIES + possible_policy + possible_<category>_policy.
inline int preview_policies_free(preview_defines const& defines, preview_country const& country, size_t kind) {
	static constexpr std::array<char const*, 3> keys{"free_adm_policy", "free_dip_policy", "free_mil_policy"};
	const auto found = kind < 3 ? country.start_modifiers.find(keys[kind]) : country.start_modifiers.end();
	return int(defines.get("NCountry.BASE_FREE_POLICIES", 1) + (found == country.start_modifiers.end() ? 0.0 : found->second));
}
inline int preview_policies_possible(preview_defines const& defines, preview_country const& country, size_t kind) {
	static constexpr std::array<char const*, 3> keys{"possible_adm_policy", "possible_dip_policy", "possible_mil_policy"};
	double extra = 0;
	if(const auto found = country.start_modifiers.find("possible_policy"); found != country.start_modifiers.end()) extra += found->second;
	if(kind < 3) if(const auto found = country.start_modifiers.find(keys[kind]); found != country.start_modifiers.end()) extra += found->second;
	return int(defines.get("NCountry.BASE_POSSIBLE_POLICIES", 3) + extra);
}
inline int preview_policies_active(preview_country const& country, size_t kind) {
	int n = 0;
	for(auto const& p : country.active_policies) n += p.category == kind;
	return n;
}
// The month's power cost of a category's policies (FUN_14095a000): the active ones beyond the free, times
// NCountry.POLICY_COST; part of the monthly power costs (FUN_140384a60) taken after the gain.
inline double preview_policy_cost(preview_defines const& defines, preview_country const& country, size_t kind) {
	return std::max(0, preview_policies_active(country, kind) - preview_policies_free(defines, country, kind)) * defines.get("NCountry.POLICY_COST", 1.0);
}
inline double preview_monthly_power(preview_defines const& defines, preview_country const& country, size_t kind) {
	double gain = defines.get("NCountry.BASE_POWER_INCREASE", 3.0) + (country.ruler.empty() ? 0 : country.ruler_skills[kind]);
	if(kind < 3 && country.advisors[kind]) gain += country.advisors[kind]->skill;
	if(country.military.focus >= 0) // NCountry.NAT_FOCUS_INCREASE (2) in the focus, NAT_FOCUS_DECREASE (-1) in the others
		gain += int(kind) == country.military.focus ? defines.get("NCountry.NAT_FOCUS_INCREASE", 2.0) : defines.get("NCountry.NAT_FOCUS_DECREASE", -1.0);
	static constexpr std::array<char const*, 3> keys{"country_admin_power", "country_diplomatic_power", "country_military_power"};
	if(kind < 3) if(const auto found = country.start_modifiers.find(keys[kind]); found != country.start_modifiers.end()) gain += std::floor(found->second);
	return std::max(0.0, gain);
}
// The AI's short-term pool (FUN_1400bcae0): pool + add, at most the power held and PS_SHORT_TERM_POOL (100), at least 0.
inline void preview_ai_pool_add(preview_defines const& defines, preview_country& country, size_t kind, int add) {
	int pool = country.ai_pool[kind] + add;
	pool = std::min(pool, int(std::floor(country.military.power[kind])));
	pool = std::min(pool, defines.get_int("NAI.PS_SHORT_TERM_POOL", 100));
	country.ai_pool[kind] = std::max(pool, 0);
}
// The monthly update's addition (FUN_1402f36c0): a third of the month's gain, at least 1 when there is a gain.
inline void preview_ai_pool_month(preview_defines const& defines, preview_country& country, size_t kind, double gain) {
	int add = int(gain) / 3;
	if(add < 1 && int(gain) > 0) add = 1;
	preview_ai_pool_add(defines, country, kind, add);
}

struct preview_label_path {
	glm::vec2 interior{};
	uint32_t first_point = 0, point_count = 0, land_texels = 0;
	// An arc over all of a country's territory (EU4 writes Aragon from its mainland across the sea to Sardinia): its
	// largest line height in map texels, set by the territory's width across the arc, and where along the arc
	// (0-1) the weight of the land lies, where the name is centred.
	bool whole_country = false;
	float max_line = 0.f, centre_share = .5f;
};

// sprawl: the houses and development buildings around a city; flag: the owner's flagpole at the city, with the
// owner's catalog country id in `level`; crown: the capital indicator above a capital's flag (all models only; no marker).
// A unit type from common/units: its kind, pips (maneuver, offensive/defensive morale, fire, shock) and ship values.
struct preview_unit_type {
	std::string key, kind, unit_type;
	std::wstring name;
	std::array<float, 7> pips{};
	float hull_size = 0, base_cannons = 0, sail_speed = 0;
	float trade_power = 0; // light ships: trade power when protecting trade (common/units)
	float blockade = 0; // ships: blockade power (common/units)
	bool land() const { return kind == "infantry" || kind == "cavalry" || kind == "artillery"; }
};
// One regiment (1,000 men at full strength) or ship.
struct preview_regiment {
	uint16_t type = 0;      // index into preview_catalog::unit_types
	float strength = 1.f;   // regiments: fraction of 1,000 men; ships: hull
	float morale = 0.f;     // current morale
	uint16_t home = 0;      // the province it was raised in (EU4 names regiments "<home>'s 1st Regiment")
	uint8_t number = 0;     // its ordinal among that province's regiments (1 for "1st")
};
// An army or fleet: its owner, where it stands and where it is going (compact province ids).
struct preview_army {
	unsigned owner = 0;
	uint16_t location = 0;
	bool navy = false;
	std::wstring name;
	std::vector<preview_regiment> units;
	std::vector<uint16_t> path;     // provinces still to enter, next first
	float progress = 0.f;           // days spent toward path.front()
	float travel_days = 0.f;        // days the current step takes
	enum class activity : uint8_t { idle, moving, fighting, retreating } state = activity::idle;
	unsigned battle = UINT_MAX;     // index into preview_catalog::battles while fighting
	std::wstring general;           // its general (an admiral for a fleet), empty when none
	std::array<int, 4> general_pips{}; // fire, shock, maneuver, siege
	int leader = -1;                // the general's index in catalog.management[owner].leaders, -1 when none or unknown
	float attrition = 0.f;          // last month's attrition, percent of strength
	bool forced_march = false;      // on forced march (eu4.exe army +0x201, eu4_preview_military_sim.hpp)
	bool protect_trade = false;     // a fleet on EU4's protect-trade mission in the node of its sea zone
	unsigned attached_to = UINT_MAX; // the army it follows (EU4's attach, eu4_preview_military_sim.hpp), UINT_MAX when none
	bool allow_attach = false;      // other countries' units may attach to it (the unit panel's allow-attach toggle)
	int rebel_faction = 0;          // a rebel army's faction id (preview_catalog::rebel_factions), 0 for a country's army
};
enum class preview_site_type : unsigned { city = 2, port, fort, sprawl, flag, crown };
struct preview_site {
	glm::vec2 position;
	unsigned original_id;
	preview_site_type type;
	unsigned level = 0, model = UINT_MAX;
	float rotation = 0.f;
};
// A province's name placement from map/positions.txt (the third, text slot): map texels from the top, the
// rotation in radians as authored (counter-clockwise on the map), and the authored height entry.
struct preview_province_text {
	glm::vec2 position{};
	float rotation = 0.f, height = 1.f;
	bool authored = false;
};
struct preview_model {
	std::filesystem::path path, asset_path;
	float scale;
	bool cutout = false;
	bool alpha_test = false;              // discard texels under half alpha (map items such as the selection ring)
	std::filesystem::path pose_animation; // a skinned map item is posed through this clip (frames sampled at load)
	float lift = 0.f;                     // model units added to every vertex height (the crown sits on the flagpole)
	// Animated units: named state clips (idle, walk, attack, retreat) and meshes attached at locators (weapons).
	std::vector<std::pair<std::string, std::filesystem::path>> clips;
	struct attachment { std::string locator; std::filesystem::path mesh; float scale = 1.f; };
	std::vector<attachment> attachments;
};

struct preview_ground_object {
	glm::vec2 position;
	unsigned model, original_id;
	float scale, lift, yaw;
	bool operator==(preview_ground_object const&) const = default;
};

struct preview_sprite {
	std::filesystem::path path;
	unsigned frames = 1;
	int border_x = 0, border_y = 0;
	std::string clicksound; // a button sprite's sound (interface/*.gfx clicksound), used when the button names none
};
enum class preview_map_mode : unsigned {
	political, terrain, province_ids, countries, cultures, religions, development, goods, areas, regions,
	superregions, continents, trade, impassable, administrative, diplomatic, military, terrain_types,
	climate, winter, monsoon, empire, relations, coalition, institutions, dynasty, devastation, local_autonomy, fort_level, unrest, supply_limit, states, manpower, trade_value, rivals, truce, opinion, great_powers, government, accepted_cultures, overseas, military_access, great_projects, count
};
inline constexpr std::array preview_map_mode_names{
	L"Political", L"Terrain", L"Province IDs", L"Countries", L"Culture", L"Religion", L"Development", L"Trade goods",
	L"Areas", L"Regions", L"Superregions", L"Continents", L"Trade nodes", L"Impassable terrain",
	L"Administrative development", L"Diplomatic development", L"Military development", L"Terrain categories",
	L"Climate", L"Winter severity", L"Monsoon severity", L"Empire", L"Diplomacy", L"Coalition", L"Institutions", L"Dynasty", L"Devastation", L"Local autonomy", L"Fort level", L"Unrest", L"Supply limit", L"States and territories", L"Manpower", L"Trade value", L"Rivals", L"Truce", L"Opinion", L"Great powers", L"Government", L"Accepted cultures", L"Overseas", L"Military access", L"Great projects"};
static_assert(preview_map_mode_names.size() == unsigned(preview_map_mode::count));
enum class preview_management_page : unsigned { inspector, government, diplomacy, economy, military, technology, ideas, religion, missions, court, subjects, trade, stability, decisions, estates, count };
inline constexpr std::array management_page_labels{L"", L"Government", L"Diplomacy", L"Economy", L"Military", L"Technology", L"Ideas", L"Religion", L"Missions", L"Court", L"Subjects", L"Trade", L"Stability", L"Decisions", L"Estates"};
static_assert(management_page_labels.size() == unsigned(preview_management_page::count));

// A diplomatic action listed under one of the diplomacy view's eight categories. `hidden` marks the countries for
// which its installed is_visible condition is false at the start date (scripted actions only).
struct preview_diplomatic_action {
	unsigned category = 0;
	std::wstring name;
	std::vector<uint8_t> hidden;
	std::string key; // the localisation key of a built-in action (ALLIANCETITLE ...) or a scripted action's name
};
// One row of the diplomacy view: EU4's row sprite, its label, and the other countries in it.
struct preview_diplomacy_row {
	std::string sprite;
	std::wstring label;
	std::vector<unsigned> countries;
	bool progress = false; // subjects: countrydiplomacyview_shieldprogressitem (32 wide, shield at y 0) rather than shielditem
};
struct preview_historical_management {
	std::wstring government;
	std::vector<std::wstring> relations, wars, leaders;
	// Per leader record: 1-based frames of EU4's GFX_leader_types (general, admiral, conquistador, explorer) and
	// GFX_stars_small (pips + 1) for fire, shock, maneuver and siege.
	std::vector<std::array<uint8_t, 5>> leader_frames;
	// The leader registry, parallel to leaders and leader_frames (same index; entries are never removed, so an index
	// is stable and preview_army::leader refers to it). For native saves (Harbor #107):
	//  - id: unique in the catalog (preview_catalog::next_leader_id), so duplicate names are distinct;
	//  - type: as leader_frames[0] (1 general, 2 admiral, 3 conquistador, 4 explorer);
	//  - name: the raw name without the type prefix;
	//  - pips: fire, shock, maneuver, siege, unshifted and unclamped;
	//  - recruited and death: 365-day calendar days (catalog.start_days scale); death INT_MAX for none.
	struct leader_record {
		uint32_t id = 0;
		uint8_t type = 1;
		std::wstring name;
		std::array<int, 4> pips{};
		int recruited = 0;
		int death = INT_MAX;
		uint8_t person = 0; // 1: the ruler as general, 2: the heir as general (preview_convert_monarch_to_general)
	};
	std::vector<leader_record> roster;
	std::array<int64_t, 3> development{};
	// Start-date relations grouped as EU4's diplomacy view lists them, and the countries this one is at war with.
	std::vector<preview_diplomacy_row> diplomacy;
	std::vector<unsigned> enemies;
};

enum class preview_province_kind : uint8_t { land, impassable, sea, lake };

struct preview_province_profile {
	uint16_t original_id = 0;
	preview_province_kind kind{};
	std::array<int, 3> development{};
	uint32_t terrain = 0, terrain_key = 0, area = 0, region = 0, culture = 0, religion = 0, goods = 0, cores = 0, claims = 0;
	uint32_t continent = 0; // map/continent.txt key (interned label), 0 when none
	float movement_cost = 1.f, terrain_supply = 5.f; // map/terrain.txt: the terrain's movement_cost and supply_limit
	// 1-based frames in the installed religion and trade-good icon strips; 0 when unknown.
	unsigned religion_icon = 0, goods_icon = 0;
	// From the dated province history (start date): the capital city's name, the trade node,
	// installed building keys in their common/buildings declaration order, and their labels.
	uint32_t capital_name = 0, trade_node = 0;
	// The capital's name from history, kept when rename_capital changes capital_name (saves compare against it).
	uint32_t start_capital_name = 0;
	unsigned center_of_trade = 0;
	std::vector<std::string> latent_goods; // history latent_trade_goods, in file order
	double local_autonomy = 0; // percent, from history (add_local_autonomy)
	int terrain_defence = 0; // map/terrain.txt: the terrain's defence (eu4.exe's terrain object +0xd4, read by the fort AI)
	bool parliament = false, coastal = false;
	bool hre = false; // in the Holy Roman Empire (province history `hre = yes` at the start)
	std::vector<std::string> discovered_by; // technology groups or tags that know the province at the start (history)
	int native_size = 0, native_ferocity = 0, native_hostileness = 0; // natives (history; uncolonised provinces)
	bool inland_sea = false; // a sea zone of an inland_sea terrain (map/terrain.txt terrain_override): galley waters
	bool inland_port = false; // a land province bordering an inland sea zone
	uint16_t trade_node_index = 0; // index into preview_catalog::trade_outgoing (0: none)
	std::vector<std::string> buildings;
	std::vector<uint32_t> building_names;
	// Country indices holding a core or claim, in history order.
	std::vector<unsigned> core_countries, claim_countries;
	std::vector<unsigned> permanent_claim_countries; // claims from add_permanent_claim (also in claim_countries); none in history
	// Permanent province modifiers from history: localized names and their picture textures.
	std::vector<std::string> modifiers, modifier_pictures;
	std::vector<uint32_t> modifier_names;
	bool city = false, river = false; // river: map/rivers.bmp water pixels lie inside the province
	// Derived from installed definitions (common/buildings, static_modifiers, event_modifiers, prices).
	double fort_level = 0, fort_buildings = 0, fort_capital = 0, fort_modifiers = 0;
	int building_slots = 0, next_slot_development = 0;
	double goods_base_price = 0;
	double goods_land_forcelimit = 0, goods_naval_forcelimit = 0; // the trade good's province block
	double goods_trade_power_modifier = 0, goods_trade_power_value = 0; // the trade good's province block (fur, dyes +0.1; silk +2)
	double local_state_maintenance = 0; // local_state_maintenance_modifier from the good's province block, buildings and province modifiers
	double local_development_cost = 0; // terrain + climate + buildings / province modifiers local_development_cost
	// The province's own cost modifiers from its buildings and province modifiers (local_build_cost, local_build_time,
	// local_development_cost_modifier, local_core_creation).
	double local_build_cost = 0, local_build_time = 0, local_development_cost_modifier = 0, local_core_creation = 0;
	double local_great_project_upgrade_cost = 0, local_great_project_upgrade_time = 0; // modifier indexes 0x1ac, 0x1f3
	std::vector<std::string> triggered_modifiers; // province triggered modifiers added (history, add_province_triggered_modifier)
	std::map<std::string, int64_t, std::less<>> variables; // province script variables, as the country's
	// Great projects here (common/great_projects) and their tier, placed at the start (eu4_preview_import.hpp).
	std::vector<std::pair<std::string, int>> great_projects;
	std::vector<std::pair<std::string, double>> monument_applied; // the great projects' province, area and region modifiers now applied here
	std::vector<std::string> triggered_active; // those whose modifiers are applied now (preview_triggered_modifiers_month)
	std::string culture_key; // the province's culture at the start (common/cultures key)
	std::string goods_key; // the province's trade good (common/tradegoods key)
	std::string religion_key; // the province's religion at the start
	// Location keys (map/area.txt, region.txt, superregion.txt, continent.txt, climate.txt, terrain) for triggers.
	std::string area_key, region_key, superregion_key, continent_key, climate_key, terrain_name;
	// Event state: province flags (with the day set) and timed province modifiers (until 0 = permanent).
	std::unordered_map<std::string, preview_day> flags;
	struct timed_modifier { std::string name; preview_day until = 0; };
	std::vector<timed_modifier> event_modifiers;
	double garrison = 0; // fort level x GARRISON_SIZE, before garrison modifiers
};

// The military simulation's rules (eu4_preview_military_sim.hpp), from NMilitary defines.
struct preview_military_sim_rules {
	unsigned days_per_phase = 3;      // NMilitary.DAYS_PER_PHASE: fire and shock alternate every 3 days
	int dice_sides = 10;              // NMilitary.COMBAT_DICE_SIDE
	double daily_morale_damage = .01; // NMilitary.BATTLE_DAILY_MORALE_DAMAGE: deployed troops lose 1% of max morale a day
	double war_length_damage = .01;   // NMilitary.WAR_LENGTH_DAMAGE_MODIFIER: damage dealt grows 1% for each day of the battle
	double monthly_reinforce = .1;    // NMilitary.MONTHLY_REINFORCE: share of a regiment's strength refilled each month
	double morale_recovery = .15;     // NMilitary.MORALE_RECOVERY_SPEED: share of maximum morale recovered each month
	double morale_recovery_home = .05;// NMilitary.MORALE_RECOVERY_SPEED_OWN_TERRITORY: extra in controlled territory
	unsigned siege_phase_days = 30;   // NMilitary.DAYS_PER_SIEGE_PHASE
	int siege_win = 20;               // NMilitary.SIEGE_WIN: a phase roll plus bonuses reaching this takes the fort
	double garrison_size = 1000;      // NMilitary.GARRISON_SIZE: men per fort level
	double siege_force_needed = 3;    // NMilitary.SIEGE_FORCE_NEEDED_MULTIPLIER: besiegers needed per defender
	double garrison_surrender = 100;  // NMilitary.SIEGE_GARRISON_SURRENDER
	double siege_disease = .05;       // NMilitary.SIEGE_DISEASE_IMPACT: besiegers lost to a disease outbreak
	int max_breach = 3;               // NMilitary.MAX_BREACH
	double siege_attrition = .01;     // NMilitary.SIEGE_ATTRITION: 1% of the besiegers a month
	double low_morale = .5;           // NMilitary.LOW_MORALE_THRESHOLD: below half morale a beaten army retreats shattered
	double unit_speed = .7;           // NMilitary.INFANTRY_SPEED / CAVALRY_SPEED / ARTILLERY_SPEED
	// Days to cross one map texel at speed 1, times the destination terrain's movement_cost (map/terrain.txt). Fitted to
	// the live game's arrival dates for the Armée royale (infantry speed 0.7) leaving Paris: Chartres (farmlands, 16.3
	// texels) and Nemours (grasslands, 15.6) in 6 days, Reims (farmlands, 22.5) in 9. EU4's distance scale is compiled in.
	double days_per_texel_at_speed_one = .253;
	double reserve_morale_damage = .02; // NMilitary.RESERVE_DAILY_MORALE_DAMAGE: troops in the reserve
	double battle_score_max = 40;       // NMilitary.WARSCORE_MAX_FROM_BATTLES
	// The rules from the resolved defines (the values above when a define is missing).
	static preview_military_sim_rules from(preview_defines const& d) {
		preview_military_sim_rules r;
		r.days_per_phase = unsigned(std::max(1, d.get_int("NMilitary.DAYS_PER_PHASE", int(r.days_per_phase))));
		r.dice_sides = std::max(1, d.get_int("NMilitary.COMBAT_DICE_SIDE", r.dice_sides));
		r.daily_morale_damage = d.get("NMilitary.BATTLE_DAILY_MORALE_DAMAGE", r.daily_morale_damage);
		r.war_length_damage = d.get("NMilitary.WAR_LENGTH_DAMAGE_MODIFIER", r.war_length_damage);
		r.monthly_reinforce = d.get("NMilitary.MONTHLY_REINFORCE", r.monthly_reinforce);
		r.morale_recovery = d.get("NMilitary.MORALE_RECOVERY_SPEED", r.morale_recovery);
		r.morale_recovery_home = d.get("NMilitary.MORALE_RECOVERY_SPEED_OWN_TERRITORY", r.morale_recovery_home);
		r.siege_phase_days = unsigned(std::max(1, d.get_int("NMilitary.DAYS_PER_SIEGE_PHASE", int(r.siege_phase_days))));
		r.siege_win = d.get_int("NMilitary.SIEGE_WIN", r.siege_win);
		r.garrison_size = d.get("NMilitary.GARRISON_SIZE", r.garrison_size);
		r.siege_force_needed = d.get("NMilitary.SIEGE_FORCE_NEEDED_MULTIPLIER", r.siege_force_needed);
		r.garrison_surrender = d.get("NMilitary.SIEGE_GARRISON_SURRENDER", r.garrison_surrender);
		r.siege_disease = d.get("NMilitary.SIEGE_DISEASE_IMPACT", r.siege_disease);
		r.max_breach = d.get_int("NMilitary.MAX_BREACH", r.max_breach);
		r.siege_attrition = d.get("NMilitary.SIEGE_ATTRITION", r.siege_attrition * 100.0) / 100.0; // the define is in percent
		r.low_morale = d.get("NMilitary.LOW_MORALE_THRESHOLD", r.low_morale);
		r.unit_speed = std::max(1e-3, d.get("NMilitary.INFANTRY_SPEED", r.unit_speed));
		r.reserve_morale_damage = d.get("NMilitary.RESERVE_DAILY_MORALE_DAMAGE", r.reserve_morale_damage);
		r.battle_score_max = d.get("NMilitary.WARSCORE_MAX_FROM_BATTLES", r.battle_score_max);
		return r;
	}
};
// A value of a type defined after the catalog (an AI module's state), owned by and copied with the catalog. The type is
// fixed by the first get<T>(), which also records how to copy and destroy it, so the catalog needs no definition of T.
class preview_opaque_state {
	void* value = nullptr;
	void* (*clone)(void const*) = nullptr;
	void (*destroy)(void*) = nullptr;
public:
	preview_opaque_state() = default;
	preview_opaque_state(preview_opaque_state const& o) : value(o.value ? o.clone(o.value) : nullptr), clone(o.clone), destroy(o.destroy) { }
	preview_opaque_state(preview_opaque_state&& o) noexcept : value(std::exchange(o.value, nullptr)), clone(o.clone), destroy(o.destroy) { }
	preview_opaque_state& operator=(preview_opaque_state o) noexcept { std::swap(value, o.value); std::swap(clone, o.clone); std::swap(destroy, o.destroy); return *this; }
	~preview_opaque_state() { if(value) destroy(value); }
	template<class T>
	T& get() {
		if(!value) {
			value = new T();
			clone = [](void const* v) -> void* { return new T(*static_cast<T const*>(v)); };
			destroy = [](void* v) { delete static_cast<T*>(v); };
		}
		return *static_cast<T*>(value);
	}
	template<class T>
	T const* find() const { return static_cast<T const*>(value); }
	void reset() { if(value) destroy(value); value = nullptr; }
};
// Whether a war side (or another short list of countries) holds `who`: a plain loop, cheaper than the library's vectorised
// search on the few entries these lists have.
inline bool preview_list_has(std::vector<unsigned> const& list, unsigned who) {
	for(const unsigned x : list) if(x == who) return true;
	return false;
}
// The provinces `owner` owns in ascending order, below every given limit: what `for(size_t p = 1; p < limit; ++p)
// if(owners[p] == owner)` visits. The search for the next one is vectorised (std::find over the owners), so a country's
// few provinces cost far less than a test of every province on the map. It reads the owners as the loop advances, so a
// body that changes ownership sees what the plain loop would.
struct preview_owned_range {
	unsigned const* first;
	unsigned const* last;
	unsigned owner;
	struct iterator {
		unsigned const* at;
		preview_owned_range const* range;
		size_t operator*() const { return size_t(at - range->first); }
		iterator& operator++() { at = std::find(at + 1, range->last, range->owner); return *this; }
		bool operator!=(iterator const& other) const { return at != other.at; }
	};
	iterator begin() const { return {first == last ? last : std::find(first + 1, last, owner), this}; }
	iterator end() const { return {last, this}; }
};
template<typename... Limits>
preview_owned_range preview_provinces_of(std::vector<unsigned> const& owners, size_t owner, Limits... limits) {
	size_t limit = owners.size();
	((limit = std::min(limit, size_t(limits))), ...);
	return {owners.data(), owners.data() + limit, unsigned(owner)};
}
struct preview_catalog {
	// common/dynasty_colors through the mod overlay, in load order (the dynasty map mode's palette, FUN_1405b9980).
	std::vector<std::array<int, 3>> dynasty_colors;
	// common/defines.lua with common/defines/ overrides, through the mod overlay (eu4_preview_definitions.hpp read_preview_defines).
	preview_defines defines;
	std::filesystem::path root, development_sprite, ui_date_font;
	std::function<std::filesystem::path(std::filesystem::path const&)> asset;
	preview_sprite government_sprite, ui_campaign_button;
	// The age in effect at the scenario date (common/ages `start`), localized, and its 1-based order.
	std::wstring current_age;
	std::wstring bookmark_name, bookmark_description; // common/bookmarks at the scenario date, localised
	struct bookmark_entry { std::wstring name, date; bool at_start = false; }; // at_start: on the imported scenario's date
	std::vector<bookmark_entry> bookmarks;
	// The start bookmark's `country` entries in file order, `easy` for those it also names as `easy_country` (eu4.exe
	// BOOKMARK_COUNTRY_EASY): the lobby's shield row above the scenario description.
	struct bookmark_country { unsigned id = 0; bool easy = false; };
	std::vector<bookmark_country> bookmark_countries;
	// The start bookmark's `center` province's city (map/positions.txt), normalized; where the country selection looks.
	std::optional<glm::vec2> bookmark_center;
	unsigned current_age_index = 0;
	// common/ages in file order (the order eu4.exe advances through): key, title, can_start (event_documents index and
	// node; 0: none) and whether it has an absolutism block (which enables absolutism), and the progress towards the next
	// age (game +0x2428, 0-100).
	struct age_def { std::string key; std::wstring title; uint32_t document = 0, can_start = 0; bool absolutism = false;
		std::vector<std::pair<std::string, int64_t>> absolutism_actions; // the absolutism block: action -> change, thousandths
	};
	std::vector<age_def> age_defs;
	double age_progress = 0;
	// The great powers (eu4_preview_events.hpp preview_rank_great_powers), best first; empty until first ranked.
	std::vector<unsigned> great_powers;
	// common/ruler_personalities: event_documents index, ruler_allow's allow and chance, and the general chance.
	struct personality_def { std::string key; uint32_t document = 0, ruler_allow = 0, ruler_chance = 0, chance = 0,
		heir_allow = 0, heir_chance = 0, consort_allow = 0, consort_chance = 0, allow = 0;
		std::vector<std::pair<std::string, double>> modifiers; // the country modifiers a ruler with it gives
		bool wants_debase = false, wants_avoid_debase = false; // the AI flags the debase tick reads (+0x4bd, +0x4c0)
		int royal_marriage_acceptance = 0; // the ruler's term in a royal marriage's acceptance (FUN_1404f0bf0)
		double building_budget = 1.0; }; // building_budget_multiplier (the AI's army budget, preview_ai_recruit_month)
	std::vector<personality_def> personality_defs;
	// common/ai_personalities: event_documents index and the chance block (factor and modifier blocks).
	struct ai_personality_def { std::string key; uint32_t document = 0, chance = 0; int icon = 0; }; // icon: GFX_personality_icons_strip frame
	std::vector<ai_personality_def> ai_personality_defs;
	// common/factions: monarch power (0 adm, 1 dip, 2 mil) and the modifier of the faction in power.
	struct faction_def { int power = 0; std::vector<std::pair<std::string, double>> modifiers; };
	std::unordered_map<std::string, faction_def> faction_defs;
	// common/government_mechanics powers: limits, monthly growth, reset on a new ruler and the scaled modifiers
	// (start_value..end_value in power units; reverse ones scale with 1 - the share). `available` is a trigger (document).
	struct gov_power_def {
		std::string mechanic, power;
		double min = 0, max = 100, start = 0, growth = 0;
		bool reset_on_new_ruler = false;
		uint32_t document = 0, available = 0;
		struct scaled { std::vector<std::pair<std::string, double>> modifiers; double from = 0, to = 100; bool reverse = false, extend = true; };
		std::vector<scaled> scaled_modifiers;
	};
	std::vector<gov_power_def> gov_power_defs;
	std::unordered_map<std::string, size_t> gov_power_index; // "mechanic|power" -> gov_power_defs index
	// common/province_triggered_modifiers: potential and trigger (event_documents index and nodes).
	struct triggered_modifier_def { uint32_t document = 0, potential = 0, trigger = 0, on_activation = 0, on_deactivation = 0; std::vector<std::pair<std::string, double>> modifiers; };
	std::unordered_map<std::string, triggered_modifier_def> province_triggered_modifiers;
	// Trading bonus holders per trade good (eu4_preview_trade.hpp preview_trading_bonus_month); unset until computed.
	std::unordered_map<std::string, std::vector<unsigned>> trading_bonus;
	bool trading_bonus_ready = false;
	// Per trade good: each country's share of the world's traded amount (the trading bonus approximation's).
	std::unordered_map<std::string, std::unordered_map<unsigned, double>> traded_share;
	// Per trade node: each country's share of the node's trade power (0-1), refreshed with the trading bonus.
	std::vector<std::unordered_map<unsigned, double>> trade_power_share;
	// The Curia's active cardinals: their provinces (eu4_preview_events.hpp preview_start_cardinals); placed at the start.
	std::vector<uint16_t> cardinals;
	// The Papacy's reform desire (+0xe4, 0-2; 0 in the constructor FUN_140db54a0) and its yearly scale (+0xe8, 1).
	double reform_desire = 0, reform_desire_scale = 1;
	bool cardinals_placed = false;
	std::array<std::vector<preview_technology_level>, 3> technologies; // adm, dip, mil
	std::unordered_map<std::string, double> country_base_values; // base_values static modifier and base defines
	// common/event_modifiers and static_modifiers by name, for modifiers added during play (events, decisions).
	std::unordered_map<std::string, std::vector<std::pair<std::string, double>>> named_modifiers;
	std::vector<std::string> active_dlcs; // the DLC names has_dlc tests (quotes stripped)
	// The Celestial Empire (Mandate of Heaven): the Emperor of China (0: none; history/diplomacy/celestial_empire.txt's last
	// celestial_emperor at the start), its Mandate (a new emperor's NDiplomacy.CELESTIAL_EMPIRE_DEFAULT_INFLUENCE, 80; the
	// save's imperial_influence) and its active decree (empty: none). Not modelled: the yearly Mandate change and decrees.
	// Great project definitions (common/great_projects) by key, read as eu4.exe's tier parser FUN_1407d3bd0 does: the
	// script blocks (province scope, in event_documents[document]; 0: none) and per tier (tier_0 .. tier_3, records of
	// 0x690 bytes from the definition's +0x2e8) its upgrade_time in days (+0x10), cost_to_upgrade factor (+0x48),
	// province_modifiers (+0x80), area_modifier (+0x1f0), region_modifier (+0x360), country_modifiers (+0x4d0),
	// conditional_modifier entries (+0x640: a trigger and a modifier, added to the country's set while it holds) and
	// on_upgraded (+0x658).
	struct great_project_conditional { uint32_t trigger = 0; std::vector<std::pair<std::string, double>> modifiers; };
	struct great_project_def {
		uint32_t document = 0, can_use = 0, can_upgrade = 0, keep = 0, build_trigger = 0, on_built = 0, on_destroyed = 0;
		std::string type;              // monument, canal ...
		double build_cost = 0, build_days = 0;
		int starting_tier = 0;
		std::array<std::vector<std::pair<std::string, double>>, 4> province_modifiers, area_modifiers, region_modifiers, country_modifiers;
		std::array<std::vector<great_project_conditional>, 4> conditional_modifiers;
		std::array<double, 4> upgrade_days{}, upgrade_cost{};
		std::array<uint32_t, 4> on_upgraded{};
	};
	// A great project upgrade under way (an EU4 construction of kind 1, constructioncommands.cpp): started by its owner on
	// `start`, it raises the tier on `end`, which the boosts bring forward.
	struct great_project_upgrade { uint16_t province = 0; std::string key; int to_tier = 0; int start = 0, end = 0; unsigned country = 0; double paid = 0; }; // days from the start date; a boost can move them before it
	std::vector<great_project_upgrade> great_project_upgrades;
	std::unordered_map<std::string, great_project_def> great_project_defs;
	unsigned celestial_emperor = 0;
	double celestial_mandate = 80;
	std::string celestial_decree;
	// events/*.txt, parsed: each country event's id, its document and node, whether it only fires when triggered,
	// and its mean_time_to_happen in months (0 when it has none).
	std::vector<std::shared_ptr<mercator::eu4::script::Document>> event_documents;
	// once: fire_only_once = yes (eu4.exe event +0xa5f, parsed by FUN_1406ee910 from token 0x2afd).
	struct event_entry { std::string id; uint32_t document = 0, node = 0, trigger = 0; bool triggered_only = false; double mtth_months = 0; bool province = false, once = false, hidden = false; };
	std::vector<event_entry> country_events;
	// Each event id's first position in country_events, filled by the import (preview_find_event checks the entry and
	// scans when the id is missing or the vector was changed since).
	std::unordered_map<std::string, uint32_t, preview_fast_hash, std::equal_to<>> country_event_index;
	// decisions/*.txt country_decisions, in load order (the AI takes the first that qualifies): the blocks' node indexes in
	// event_documents[document], 0 when absent.
	struct decision_entry { std::string key; uint32_t document = 0, potential = 0, allow = 0, effect = 0, ai_will_do = 0; std::wstring title; bool major = false; std::optional<std::array<int, 3>> color; };
	std::vector<decision_entry> decisions;
	// common/policies: each policy's power category, triggers, modifiers (every plain numeric entry) and effects.
	struct policy_entry {
		std::string key;
		uint32_t document = 0, potential = 0, allow = 0, effect = 0, removed_effect = 0, ai_will_do = 0;
		uint8_t category = 0;
		std::vector<std::pair<std::string, double>> modifiers;
		std::wstring title, effect_text; // the modifiers as the idea view writes them
	};
	std::vector<policy_entry> policies;
	// common/disasters (eu4_preview_disasters.hpp): the blocks of each disaster (event_documents[document] nodes),
	// progress/down_progress as (factor, trigger block) in thousandths, the modifier while it runs, and its events.
	struct disaster_entry {
		std::string key;
		uint32_t document = 0, potential = 0, can_start = 0, can_stop = 0, can_end = 0, on_monthly = 0, on_start_effect = 0, on_progress_effect = 0;
		std::vector<std::pair<int, uint32_t>> progress, down_progress;
		int down_base = 0; // down_progress's own factor (FUN_14047c240's +0x4f8)
		bool reset_on_stop = true; // no down_progress block (+0x520): can_stop resets the progress to 0
		bool ended_by_rebels = true, stability_hit_on_war = true; // ended_by_country_breaking_to_rebels, stability_hit_on_war
		std::vector<std::pair<std::string, double>> modifiers;
		std::string on_start, on_end;
	};
	std::vector<disaster_entry> disasters;
	// common/rebel_types (eu4_preview_rebels.hpp): the unit mix, morale and the script blocks of each rebel type.
	struct rebel_type_entry {
		std::string key;
		uint32_t document = 0, movement_evaluation = 0, siege_won_trigger = 0, siege_won_effect = 0, demands_enforced_effect = 0, can_enforce_trigger = 0;
		double infantry = 1, cavalry = 0, artillery = 0, morale = 1;
		std::string area = "nation";
		bool resilient = true, general = true, will_relocate = false;
		// spawn_chance (GetMostLikelyRebel FUN_140a93950); `defection` sets how provinces group into factions
		// (FUN_14076bfc0: none 0, one per country; nation_rebel_tag 1, one per target tag; religion 2, one per religion);
		// independence = nation_rebel_tag needs a target tag (CalcNationalismTag FUN_140a91470).
		uint32_t spawn_chance = 0;
		uint8_t defection = 0;
		bool nationalist = false;
	};
	std::vector<rebel_type_entry> rebel_types;
	// common/revolt_triggers: tag -> (event document, trigger node). A tag with one is a nationalism target only for
	// provinces where it holds (country +0x2190, CalcNationalismTag FUN_140a91470); the first of duplicates is kept.
	std::unordered_map<std::string, std::pair<uint32_t, uint32_t>> revolt_triggers;
	// A rebel faction raised by spawn_rebels: its type, the country it rises in, the province it rose in, its culture
	// and religion. It lasts while it has an army.
	struct rebel_faction_entry { int id = 0; uint16_t type = 0; unsigned country = 0; uint16_t province = 0; std::string culture, religion; bool alive = true; };
	std::vector<rebel_faction_entry> rebel_factions;
	int next_rebel_faction = 1;
	// Rebel factions brewing in a country from its provinces' unrest (eu4_preview_rebels.hpp, rebelfaction.cpp): the type,
	// the country, the grouping key (target tag or religion, empty for one per country), progress in thousandths of a
	// percent (0..100000, faction +0x148) and the provinces in it. province_revolt_faction: per province, the index of
	// its faction + 1 (0 for none).
	struct revolt_faction_entry { uint16_t type = 0; unsigned country = 0; std::string key; int progress = 0; std::vector<uint16_t> provinces; };
	std::vector<revolt_faction_entry> revolt_factions;
	std::vector<uint32_t> province_revolt_faction;
	std::vector<uint32_t> uprisings; // per country: factions risen so far (the player hears "revolt", preview_state_sound)
	// The players' message log (interface/messagetypes.txt types with log = yes; menubar.gui messagelog), oldest first, at
	// most preview_message_log_cap entries. `country` is the human the message is for.
	struct log_message {
		int day = 0; unsigned country = 0; std::string type; std::wstring text; uint16_t province = 0;
		std::vector<std::pair<std::wstring, std::wstring>> tokens; // $TOKEN$ -> value, for the popup's lines
		unsigned other = 0; // the other country of the message (the popup's right shield), 0 for none
	};
	std::vector<log_message> message_log;
	// Messages waiting as EU4's DefaultPopup (eu3dialog.gui) for a human: types with popup = yes in
	// interface/messagetypes.txt and a <TYPE>_1 line. The oldest is shown; its OK removes it.
	std::vector<log_message> message_popups;
	// "Show on map" (messagetypes.txt onmap): <TYPE>_MAP texts ("Revolt!") over the message's province, the last 16 kept;
	// map_message_count counts all, so the view can tell which are new.
	std::vector<log_message> map_messages;
	uint32_t map_message_count = 0;
	uint32_t pause_popups = 0; // popups queued whose type pauses (pausepopup / "Popup and Pause"); the clock pauses when it grows
	// interface/messagetypes.txt: per type, whether any of its blocks (to_me, from_me, ...) has log = yes, its category
	// and icon type. Empty when the file is missing: every message is logged.
	// log, popup, onmap, pausepopup and icon: any of the type's blocks (to_me, from_me...) set to yes. The player's
	// message settings window edits them; Mercator acts on log and popup only.
	struct message_type { bool log = false, popup = false; std::string category, icon; bool onmap = false, pause = false, map_icon = false; };
	std::unordered_map<std::string, message_type> message_types;
	// What preview_log_state_messages saw for each human the day before: stability and the wars (name, the other side's
	// leader). `known` is false until the first look.
	struct log_war { std::wstring name; unsigned other = 0; std::vector<unsigned> side; }; // other: the other side's leader
	struct log_memory { bool known = false; double stability = 0; std::vector<log_war> wars; };
	std::unordered_map<unsigned, log_memory> message_memory;
	unsigned rebel_country = 0; // the REB country (controller of rebel-held provinces, owner of rebel armies); 0 when missing
	// Per country, 1 while rebels rise in it (a rebel army of its faction, or a province of its held by REB): its armies
	// and the rebels' are hostile (preview_armies_hostile) without a war between them.
	std::vector<uint8_t> rebel_target;
	std::vector<std::pair<unsigned, size_t>> decisions_taken; // (country, decision index), in order, for MERCATOR_PROVINCE_DUMP
	// Per country event (same order), the tag its trigger requires at the top level (`tag = X`), empty when none: a
	// filter that skips the trigger for every other country (filled on first use).
	std::vector<std::string> event_required_tags;
	std::vector<double> event_min_months; // per country event: the lowest mean time to happen its modifiers allow (preview_event_min_months)
	// The player's events waiting: id, FROM (the country of the event that fired it), the province of a province event,
	// and the day it is due (country_event = { id days = N }).
	struct pending_event {
		std::string id;
		unsigned from = 0;
		uint16_t province = 0; preview_day day = 0;
		unsigned country = 0; // the country the event is for (ai_events; the player's are in pending_events)
		pending_event(std::string i = {}, unsigned f = 0, uint16_t p = 0, preview_day d = 0) : id(std::move(i)), from(f), province(p), day(d) {}
	};
	std::vector<pending_event> pending_events;
	std::vector<pending_event> ai_events; // other countries' events, chosen by the AI when due (eu4_preview_events.hpp)
	std::vector<pending_event> seat_events; // other human seats' events (catalog.humans), answered by their players
	size_t ai_events_run = 0, ai_events_unhandled = 0; // counts, for studies
	// Event targets (save_event_target_as / save_global_event_target_as): a country, or a province (country 0).
	std::unordered_map<std::string, std::pair<unsigned, uint16_t>> event_targets;
	// common/scripted_effects: name -> (document in event_documents, the effect's block).
	std::unordered_map<std::string, std::pair<uint32_t, uint32_t>> scripted_effects;
	// common/on_actions blocks by name (on_monarch_death, on_new_monarch ...): (document in event_documents, block), in
	// file order; fired by preview_fire_on_action.
	std::unordered_map<std::string, std::vector<std::pair<uint32_t, uint32_t>>> on_actions;
	std::unordered_map<std::string, unsigned> on_actions_fired; // times each on_action fired (studies)
	std::unordered_map<std::string, std::pair<uint32_t, uint32_t>, preview_fast_hash, std::equal_to<>> scripted_triggers; // common/scripted_triggers, the same way
	std::unordered_map<std::string, std::wstring> event_texts;
	// common/ideas groups with a category (the idea groups a country chooses): power category 0 adm, 1 dip, 2 mil.
	struct idea_group_def {
		std::string key;
		std::wstring name;
		unsigned category = 0;
		std::vector<std::wstring> idea_names, idea_effects;
		std::vector<std::string> idea_keys;
		std::vector<std::vector<std::pair<std::string, double>>> idea_modifiers;
		std::vector<std::pair<std::string, double>> bonus;
		std::wstring bonus_effect;
		uint32_t document = 0, trigger = 0; // the trigger block in event_documents, 0 when none
		uint32_t ai_will_do = 0; // the AI's weight block (FUN_14084f0d0), 0 when none
	};
	std::vector<idea_group_def> idea_groups;
	// common/buildings a country can build (eu4_preview_buildings.hpp). A manufactory takes the `manufactory` building's
	// cost, time and modifiers with its own.
	struct building_def {
		std::string key, make_obsolete;
		std::wstring name, effect;
		double cost = 0, months = 0;
		std::vector<std::pair<std::string, double>> modifiers;
		std::vector<std::string> manufactory_goods; // empty: not a manufactory
		bool needs_port = false;
		bool influencing_fort = false; // `influencing_fort = yes`: a fort (eu4.exe's building flag +0x778, read by the AI)
		uint32_t document = 0, build_trigger = 0; // the build_trigger block in event_documents, 0 when none
		uint32_t on_built = 0, on_obsolete = 0, on_destroyed = 0, ai_will_do = 0; // their effect blocks in the same document (0: none)
		int unlock_tree = -1; unsigned unlock_level = 0; // the technology that allows it; -1: none found (not buildable)
	};
	std::vector<building_def> building_defs;
	// common/advisortypes: category (monarch_power) and the type's modifiers (skill_scaled_modifier blocks, which depend on
	// conditions, are not applied).
	struct advisor_type { std::string key; unsigned category = 0; std::vector<std::pair<std::string, double>> modifiers; std::wstring name, effect;
		uint32_t document = 0, chance = 0, ai_will_do = 0; }; // chance / ai_will_do: those blocks in event_documents (0: none)
	std::vector<advisor_type> advisor_types;
	// common/fetishist_cults (fetishist cults and the dreamtime stories): each one's country modifiers.
	std::map<std::string, std::vector<std::pair<std::string, double>>> cults;
	// Comparison mode (MERCATOR_ROLLS_FILE "advisor" lines): a reference save's advisors, each joining its country's pool on
	// its appear day (days since the start).
	struct rolled_advisor { unsigned country = 0; int appear = 0; bool added = false; preview_country::advisor a; };
	std::vector<rolled_advisor> rolled_advisors;
	// Comparison mode ("hire TAG type skill date"): the advisors in the save's seats, hired on the save's hire_date in place of
	// the AI's choice (preview_ai_advisors stays off while any is given: the AI's advisor budget post is not traced).
	struct rolled_hire { unsigned country = 0; int day = 0; std::string type; int skill = 1; bool done = false; };
	std::vector<rolled_hire> rolled_hires;
	struct rolled_recruit { unsigned country = 0; uint16_t province = 0; int day = 0; std::string unit; bool done = false; };
	std::vector<rolled_recruit> rolled_recruits; // comparison mode: the save's AI recruiting (preview_replay_recruits)
	struct rolled_autonomy { unsigned country = 0; uint16_t province = 0; int day = 0; bool done = false; };
	std::vector<rolled_autonomy> rolled_autonomy_cuts;
	// "Trading in" a good: each good's `modifier` block (common/tradegoods; tea advisor_cost -0.1, wine global_unrest -1)
	// and the country it is applied to now (the good's production leader, preview_aggregate_economy).
	std::unordered_map<std::string, std::vector<std::pair<std::string, double>>> goods_trading_bonus;
	std::unordered_map<std::string, unsigned> trading_bonus_holder;
	bool start_armies_raised = false; // the start armies are raised (world_preview_win.cpp): trading bonuses apply from then on
	std::set<unsigned> rolled_debasers;
	// comparison mode: EU4's cached liberty desire of a subject on a day (MERCATOR_ROLLS_FILE "liberty TAG date value"; the
	// reference saves' cached_liberty_desire), read between its points by preview_rolled_liberty. Liberty desire is not computed.
	struct rolled_liberty_point { unsigned country = 0; int day = 0; double value = 0; };
	std::vector<rolled_liberty_point> rolled_liberty;
	// comparison mode: event modifiers the save's countries hold (random events' dice), with their end day (-1: none)
	struct rolled_event_modifier { unsigned country = 0; std::string name; int until = -1; bool done = false; };
	std::vector<rolled_event_modifier> rolled_event_modifiers;
	std::set<std::string> event_source_modifiers; // comparison mode: modifiers events give (eventsource lines)
	std::set<uint16_t> rolled_mothballed; // comparison mode: the forts the save holds mothballed (mothball_status 2)
	// Each country's provinces (every kind), set only while a pass that never changes ownership runs (preview_owner_index
	// below); null otherwise. The claim and core_claim triggers walk the country's own provinces through it.
	std::vector<std::vector<uint16_t>> const* owner_index = nullptr;
	unsigned rolled_player = 0; // comparison mode: the save's player country (no AI privilege grants or maintenance cuts) // comparison mode: the countries the save shows debasing (debase_recharge_need)
	std::map<std::pair<unsigned, std::string>, size_t> rolled_event_options;
	// Comparison runs: the save's estate agenda per country ("agenda TAG key auto": key "-" when the save does not name it;
	// auto: summon_the_diet gave the auto-completion flag).
	struct rolled_agenda { std::string key; bool auto_complete = true; };
	std::map<unsigned, rolled_agenda> rolled_agendas;
	struct rolled_marriage { unsigned first = 0, second = 0; int day = 0; };
	std::vector<rolled_marriage> rolled_marriages; // comparison runs: the save's royal marriages, replayed on their dates
	// Comparison runs ("death" lines): the save's ruler deaths, each on its day, with the new ruler's skills (adm, dip, mil;
	// -1 to keep Mercator's draw); heirless: the heir died first; personalities: the "ruler" line's, which are the new
	// ruler's. With any such line, the daily natural-death roll of rulers is off.
	struct rolled_death { unsigned country = 0; int day = 0; std::array<int, 3> skills{-1, -1, -1}; bool heirless = false; std::vector<std::string> personalities; };
	std::vector<rolled_death> rolled_deaths;
	// Comparison runs ("stability TAG level"): the stability the save's AI bought with administrative power; bought here on
	// the first AI tick whose power covers the cost (the AI's own rule, FUN_1400b6d00 with an unidentified reserve, is not ported).
	std::map<unsigned, double> rolled_stability;
	std::map<unsigned, double> rolled_stability_loss; // comparison mode: a negative stability the save holds (random events, not dated)
	bool replay_deaths = false;
	std::map<unsigned, std::string> rolled_deities; // comparison runs: country -> the save's personal_deity // comparison runs: (country, event id) -> the AI's option
	// history/advisors: each joins the pool of its location's owner from its date until its death_date (days since the start).
	struct historical_advisor { preview_country::advisor advisor; uint16_t province = 0; int from = 0, until = INT_MAX; bool placed = false; };
	std::vector<historical_advisor> historical_advisors;
	struct construction { uint16_t province = 0; uint16_t building = 0; uint16_t months_left = 0; unsigned country = 0; };
	// The last day an army of another country stood in each province, and whose (the province history FUN_140197670
	// reads for the fort AI; eu4_preview_ai_buildings.hpp preview_ai_fort_choice).
	std::vector<std::pair<uint32_t, unsigned>> province_foreign_army;
	std::vector<construction> constructions;
	double manufactory_goods_factor = 2.0; // trade goods per manufactory trade_goods_size (eu4_preview_economy.hpp)
	std::vector<std::string> institution_keys; // common/institutions in file order
	std::vector<std::wstring> institution_names; // their localised names, same order
	// Institution spawning and spread (eu4_preview_institutions.hpp), in institution_keys order: the script blocks in
	// event_documents (0 when absent), start_chance, the on_start event and the embracement_speed modifiers.
	struct institution_def {
		uint32_t document = 0, history = 0, can_start = 0, can_embrace = 0;
		int start_chance = 0;
		double trade_company_efficiency = 0; // what trade companies of a country that embraced it give (FUN_140b60340)
		std::string on_start;
		struct speed_modifier { double factor = 0; bool scale = false; uint32_t potential = 0, block = 0; };
		std::vector<speed_modifier> speed;
		std::vector<std::pair<std::string, double>> bonus; // the country modifiers of embracing it
		uint32_t effect = 0; // `effect` run when a country embraces it
		uint32_t ai_will_do = 0; // the AI's weight: the cost must be under it x last month's regular income (FUN_14009d370)
		int historical_start_days = INT_MAX; // historical_start_date as 365-day calendar days (INT_MAX: none)
		int historical_start_province = 0; // its province id (map id, as in the files)
	};
	std::vector<institution_def> institutions;
	std::vector<std::vector<float>> province_institutions; // per province, per institution: presence 0..100
	std::vector<uint8_t> institution_spawned; // per institution
	std::vector<uint16_t> institution_origin; // per institution: the province it spawned in (0: history or none)
	bool institutions_started = false; // province presence filled from the `history` triggers
	bool startup_fired = false; // on_startup has fired for every country (the first day)
	bool history_effects_run = false; // the country histories' effects have run (preview_run_history_effects)
	std::unordered_map<std::string, bool, preview_fast_hash, std::equal_to<>> states; // area_key + "|" + owner index: the areas that are states
	// Prosperity (preview_prosperity_month): per state (the same keys), 0..100; 100 is prosperous. prosperity_applied:
	// per province, whether the prosperity static modifier's terms are applied to it.
	std::unordered_map<std::string, double> state_prosperity;
	std::vector<uint8_t> prosperity_applied;
	std::vector<std::pair<std::string, double>> prosperity_modifiers;
	std::unordered_map<std::string, preview_day> global_flags; // set_global_flag, with the day set
	std::unordered_map<std::string, unsigned> tag_index; // country tag -> index
	std::unordered_map<std::string, std::string> culture_groups, religion_groups; // culture -> group, religion -> group
	std::unordered_map<std::string, std::string> culture_primary_tags; // culture -> its `primary` tag (common/cultures)
	std::string culture_group_of(std::string const& culture) const { const auto f = culture_groups.find(culture); return f == culture_groups.end() ? std::string{} : f->second; }
	std::string religion_group_of(std::string const& religion) const { const auto f = religion_groups.find(religion); return f == religion_groups.end() ? std::string{} : f->second; }
	// common/opinion_modifiers (eu4.exe FUN_140948b10 reads them; defaults from the loader FUN_14094d020): opinion,
	// months (years x 12; -1: no expiry), yearly_decay, min (-200), max (200), max_vassal (0: max applies),
	// max_in_other_direction (the cap of the improver's own half, FUN_140a73ad0).
	struct opinion_modifier { int opinion = 0, months = -1, min = -200, max = 200, max_vassal = 0, max_in_other_direction = 0; double decay = 0; };
	std::unordered_map<std::string, opinion_modifier, preview_fast_hash, std::equal_to<>> opinion_modifiers;
	std::unordered_map<std::string, bool> personal_union_groups;
	// common/cb_types: each type's default months (0: none) and whether only scripts grant it (is_triggered_only).
	struct cb_type { int months = 0; bool triggered_only = false, valid_for_subject = true;
		bool coalition = false; // coalition = yes: the attacker's coalition fights the war (cb_super_badboy)
		uint32_t document = 0, prerequisites_self = 0, prerequisites = 0;
		std::string war_goal; int ai_peace_desire = 0; };
	std::vector<std::string> cb_order; // cb_types keys in file order
	// common/wargoal_types: the attacker's factors and allowed_provinces (event_documents index and node; 0: any).
	struct wargoal_type { double badboy_factor = 1, prestige_factor = 1, peace_cost_factor = 1; uint32_t document = 0, allowed_provinces = 0;
		bool demand_provinces = false; bool become_vassal = false, gold = false; std::string type; }; // peace_options po_demand_provinces / po_become_vassal / po_gold
	std::unordered_map<std::string, wargoal_type> wargoal_types;
	std::unordered_map<std::string, cb_type> cb_types;
	// common/powerprojection: power, min, max and yearly_decay of each type (no min/max: unbounded; decay = no: 0).
	struct power_projection_def { double power = 0, min = -1e9, max = 1e9, decay = 0; };
	std::unordered_map<std::string, power_projection_def> power_projection_defs;
	// common/personal_deities: each deity's country modifiers (its numeric top-level keys but `sprite`).
	std::unordered_map<std::string, std::vector<std::pair<std::string, double>>> deity_modifiers;
	// Each deity's definition in file order: key, its event_documents index and node (potential, ai_will_do).
	struct deity_def { std::string key; uint32_t document = 0, node = 0; };
	std::vector<deity_def> deity_defs;
	// Government reforms for changes during play (add_government_reform; eu4_preview_government.hpp): each reform's
	// modifiers, top-level attributes (heir, monarchy ...), duration, custom attributes (the DLC-conditional ones that hold
	// with the installed DLCs included) and its page entry; each government's basic reform and reform levels.
	struct reform_data {
		std::vector<std::pair<std::string, double>> modifiers;
		std::vector<std::pair<std::string, bool>> flags;
		int duration = -1;
		int fixed_rank = 0; // fixed_rank (0: none)
		std::vector<std::string> attributes;
		std::wstring name, effect, icon;
	};
	std::unordered_map<std::string, reform_data> reform_data_by_key;
	std::unordered_map<std::string, std::string> basic_reform_of; // government -> basic reform
	std::unordered_map<std::string, std::vector<std::vector<std::string>>> reform_levels; // government -> levels -> reforms
	std::unordered_map<std::string, std::vector<std::wstring>> reform_level_names; // government -> level names (localised)
	// Each reform's `potential` and `trigger` blocks (event_documents index and nodes; 0 when absent).
	struct reform_conditions { uint32_t document = 0, potential = 0, trigger = 0, ai = 0; };
	std::unordered_map<std::string, reform_conditions> reform_condition_nodes;
	// Religions for change_religion: the localised names of religions and groups, and each religion's `country` modifiers.
	std::unordered_map<std::string, std::wstring> religion_names;
	std::unordered_map<std::string, std::wstring> culture_labels; // culture key -> localised name (change_culture)
	std::unordered_map<std::string, bool> religion_enabled; // false for a dated religion no one has held yet
	struct religion_entry { std::string key, group; unsigned icon = 0; bool schools = false; };
	std::vector<religion_entry> religion_order; // the religion database in order (the religion view walks it)
	struct religion_modifier_row { std::wstring picture, text; };
	std::unordered_map<std::string, std::vector<religion_modifier_row>> religion_modifier_rows;
	// common/defender_of_faith: each tier's level and range_from (countries of the faith), for the religion view.
	std::vector<std::pair<int, double>> defender_tiers;
	// common/professionalism: each shown level's army_professionalism and marker_sprite (the military view's markers).
	std::vector<std::pair<double, std::string>> professionalism_markers;
	std::unordered_set<std::string, preview_fast_hash, std::equal_to<>> religion_misguided; // religions with misguided_heretic = yes
	std::vector<std::string> tech_group_order; // common/technology.txt groups in file order (GFX_tech_group_strip frame = index + 1)
	std::unordered_set<std::string> primitive_tech_groups; // common/technology.txt groups with is_primitive = yes
	std::unordered_set<std::string> religion_uses; // "religion:uses_X" for each uses_X = yes in common/religions
	// Trade goods on the map, filled when first asked. Triggers run on all cores, so it is filled under
	// preview_eval_cache_mutex and goods_keys_ready (atomic_ref) is set after it.
	mutable std::unordered_set<std::string> goods_keys_seen;
	mutable int goods_keys_ready = 0;
	// Each area's, region's, superregion's and continent's provinces in ascending order, for the place-scope triggers.
	// Filled when first asked, under preview_eval_cache_mutex, with places_ready (atomic_ref) set after it. It belongs to
	// this catalog, so another catalog (the interface's copy, a study's) never rebuilds it under a reader.
	mutable std::unordered_map<std::string, std::vector<uint16_t>, preview_fast_hash, std::equal_to<>> places;
	// Filled with it: the province of each EU4 province id (0: none), and for each of preview_trigger_keys whether no scripted
	// trigger or advisor type has that name.
	mutable std::vector<uint16_t> province_of_id;
	mutable std::vector<char> plain_trigger_keys;
	mutable int places_ready = 0;
	// Countries each country borders by land (owned provinces adjacent), rebuilt once a day when asked (has_opinion).
	mutable std::vector<std::vector<unsigned>> border_countries;
	mutable int border_countries_day = -1;
	// Religions with a papacy: whether it is active (save religion data `papacy_active`; on at the start,
	// set_religion_papacy_active switches it).
	std::unordered_map<std::string, bool> papacy_active;
	std::unordered_map<std::string, std::vector<std::pair<std::string, double>>> religion_country_modifiers; // religion groups with can_form_personal_unions
	// Subject types (common/subject_types) for subjects made during play: localized title, sprite, static modifiers.
	struct subject_type_info { std::wstring title; std::string sprite; std::vector<std::pair<std::string, double>> modifiers; };
	std::unordered_map<std::string, subject_type_info> subject_types;
	// Colonial subject types (is_colony_subtype = yes, in file order): NewColonialCountryPopup's subject_types list.
	std::vector<std::string> colonial_subject_types;
	// Each subject type's modifier_overlord names (copy_from and clear applied; conditional ones left out).
	std::unordered_map<std::string, std::vector<std::string>> subject_overlord_modifiers;
	// common/colonial_regions names = { trigger name }: a new colonial nation's name, the first whose trigger holds for
	// the overlord (trigger 0: none) in event_documents[document].
	struct colonial_name { uint32_t document = 0, trigger = 0; std::string key; };
	std::unordered_map<std::string, std::vector<colonial_name>> colonial_region_names;
	// Colonial nations formed for a human overlord, waiting for its NewColonialCountryPopup (name and subject type).
	std::vector<unsigned> new_colonial_popups;
	// Subject types' trade power transfer (common/subject_types, copy_from applied): transfer_trade_power, and
	// transfer_trade_if_merchant_republic (the overlord a merchant republic).
	std::unordered_map<std::string, std::pair<bool, bool>> subject_trade_transfer;
	std::unordered_map<std::string, double> subject_forcelimit_share; // common/subject_types forcelimit_to_overlord (copy_from applied in order)
	std::unordered_map<std::string, int> subject_max_rank; // common/subject_types max_government_rank (0: no limit; copy_from applied in order)
	std::unordered_map<unsigned, std::vector<std::pair<std::string, double>>> rank_modifiers; // common/government_ranks: rank -> its modifiers
	// common/subject_types trust_on_start: extra trust overlord and subject each get with the other at the game start
	// (copy_from applied in order).
	std::unordered_map<std::string, double> subject_trust_on_start;
	std::unordered_map<std::string, bool> subject_takes_diplo_slot; // common/subject_types takes_diplo_slot
	// common/subject_types diplomacy_overlord_sprite / diplomacy_subject_sprite: the diplomacy view row the overlord / subject sees.
	std::unordered_map<std::string, std::pair<std::string, std::string>> subject_diplomacy_sprites;
	// common/subject_types joins_overlords_wars (default block: yes; copy_from applied in order): the subject joins its
	// overlord's wars on the overlord's side.
	std::unordered_map<std::string, bool> subject_joins_overlord_wars;
	std::unordered_map<std::string, bool> subject_military_focus; // common/subject_types uses_military_focus (copy_from applied)
	std::unordered_map<std::string, double> subject_pays_overlord; // common/subject_types pays_overlord (vassal 1, march 0; copy_from applied)
	// Subject types' liberty desire parameters (common/subject_types, copy_from applied): base_liberty_desire,
	// liberty_desire_development_ratio, liberty_desire_same_dynasty, liberty_desire_negative_prestige, relative_power_class.
	struct subject_liberty_info { double base = 0, development_ratio = 0, same_dynasty = 0, negative_prestige = 0; int power_class = 1; };
	std::unordered_map<std::string, subject_liberty_info> subject_liberty;
	std::unordered_map<std::string, std::string> subject_copy_from; // each subject type's copy_from (mods' types built on vassal ...)
	// common/subject_types can_fight / can_rival / can_ally / can_marry (copy_from applied): whom a subject of the type may
	// fight, rival, ally or marry: independent nations (independent_nations = yes), subjects of its own overlord whose type
	// is listed in same_overlord, and subjects of another overlord listed in other_overlord ("all" for any type).
	struct subject_relation_rule { bool independent = false; std::vector<std::string> same, other; };
	struct subject_relation_rules { subject_relation_rule fight, rival, ally, marry; };
	std::unordered_map<std::string, subject_relation_rules> subject_relations_allowed;
	// common/subject_types can_be_annexed and annex_cost_per_development (copy_from applied; default: no, 8).
	std::unordered_map<std::string, std::pair<bool, double>> subject_annex;
	// common/cultures name lists, in file order: per culture and per culture group.
	struct name_lists { std::vector<std::wstring> male, female, dynasty; };
	std::unordered_map<std::string, name_lists> culture_names, culture_group_names;
	unsigned player = 0; // the player's country (ai = no), set when a country is played
	std::vector<uint8_t> humans; // per country: another human seat (multiplayer), treated as the player by every AI pass
	std::unordered_map<unsigned, uint16_t> province_by_original; // EU4 province id -> index (preview_ai_mission_wants)
	preview_day today = 0; // days since the start, for flags' ages (had_country_flag ...)
	int start_days = 0; // the start date as 365-day calendar days (year x 365 + day of year), for year numbers
	uint32_t next_leader_id = 1; // the next preview_historical_management::leader_record id
	std::string current_age_key; // common/ages key of the age in effect
	unsigned institutions_undecided = 0; // countries whose start institutions could not be decided
	// common/government_names, in file order: the first entry whose trigger holds names the ruler's title by rank.
	struct government_name {
		uint32_t document = 0, trigger = 0;
		std::array<std::string, 4> rank, ruler_male, ruler_female, heir_male, heir_female, consort_male, consort_female;
	};
	std::vector<government_name> government_names;
	// common/event_modifiers: the localised name and the effect lines ("Production Efficiency +10%"), for tooltips.
	std::unordered_map<std::string, std::pair<std::wstring, std::wstring>> modifier_texts; // English localisation of event titles, descriptions, options
	// fire_only_once events that have fired: eu4.exe's fired set (gamestate +0x1e70, the save's fired_events), added to when
	// TriggerEvent (FUN_1406f4f40) has run the event (preview_apply_event_option).
	std::vector<std::string> fired_once;
	std::unordered_set<std::string, preview_string_hash, std::equal_to<>> once_only_events; // the ids of fire_only_once events
	// common/on_actions pulses: every `months` (12 yearly ... 60 five-yearly), the `events` whose trigger holds fire and
	// one of `random_events` (weight, id) is picked among those whose trigger holds.
	struct pulse { unsigned months = 12; std::vector<std::string> events; std::vector<std::pair<double, std::string>> random_events; };
	std::vector<pulse> pulses;
	std::unordered_map<std::string, preview_ui_document> interface_layouts;
	std::unordered_map<std::string, preview_sprite> interface_sprites;
	std::unordered_map<std::string, preview_sound> sounds; // by name, later declarations winning (sound/*.asset)
	// Music (music/*.asset: music = { name file }; music/*.txt: song = { name chance = { modifier = { factor ... } } }):
	// each song with a file, its chance block in event_documents[document] (0: none, weight 1).
	struct song { std::string name; std::filesystem::path file; uint32_t document = 0, chance = 0; };
	std::vector<song> songs;
	std::unordered_map<std::string, preview_masked_shield> interface_shields;
	std::vector<std::string> interface_diagnostics;
	std::vector<preview_country> countries{1};
	std::vector<preview_historical_management> management;
	// The diplomacy view's action categories (alliance, influence, relation, dynasty, covert, economy, access,
	// great powers), localized, and the actions under them.
	std::array<std::wstring, 9> diplomatic_categories;
	std::vector<preview_diplomatic_action> diplomatic_actions;
	std::vector<preview_label_path> label_paths;
	std::vector<glm::vec2> label_points;
	std::vector<unsigned> owners{0}, controllers{0};
	std::vector<size_t> owner_text_offsets{0};
	std::vector<uint8_t> lakes{0}, paintable_land{0};
	std::vector<uint16_t> areas; // EU4 area (state) index per compact province, 0 for none
	std::vector<preview_unit_type> unit_types;
	std::vector<preview_army> armies;
	// Province graph (compact ids) for movement: land neighbours exclude wasteland; sea zones link to sea zones and
	// to the coastal land they touch. water: sea or lake.
	std::vector<std::vector<uint16_t>> neighbors;
	// Every province each province touches, wasteland and water included: the adjacency list EU4's fog of war reveals
	// around owned provinces and units (province +0x28 -> +0x168, read by FUN_1408275e0).
	std::vector<std::vector<uint16_t>> sight_neighbors;
	// Each country's cores in the order EU4's setup adds them (the country's core list, which the diplomacy view's
	// "Provinces of Interest" walks): every province's undated history by province id, then dated entries up to the start in
	// date order. Indexed by country; compact province ids. Filled for the interface only.
	std::vector<std::vector<uint16_t>> core_order;
	std::vector<int> original_development; // each province's development when first read by the AI (eu4.exe province +0x3f4)
	std::vector<uint8_t> water_province, impassable;
	// Wars at the start date and declared in play: each side's country indices.
	// battle_score: war score from land battles, for the attackers (negative favours the defenders), within
	// +-WARSCORE_MAX_FROM_BATTLES (40); eu4_preview_military_sim.hpp.
	// goal_province: the war goal's province (original id, history/wars `war_goal = { province = N }`; 0 when none), and
	// each side's ticking war score (0-25, eu4_preview_war.hpp).
	struct war { std::vector<unsigned> attackers, defenders; std::wstring name; double battle_score = 0;
		uint16_t goal_province = 0; double attacker_ticking = 0, defender_ticking = 0;
		bool superiority = false; // a superiority war goal (fallback_wargoal: wars declared without a casus belli)
		// The attacker's casus belli and its war goal (eu4_preview_events.hpp preview_declare_war): the goal's factors
		// for the provinces its allowed_provinces names (sorted; computed at the declaration).
		std::string casus_belli, war_goal;
		double goal_badboy = 1, goal_peace_cost = 1, goal_prestige = 1;
		std::vector<uint16_t> goal_provinces;
		preview_day start = 0; // the day it was declared (catalog.today; 0 for the history's wars)
		// War direction (eu4.exe war +0x190 - +0x1a8, saved as war_direction_quarter, last_warscore_quarter,
		// next_quarter_update, next_year_update, stalled_years; FUN_140d91a10): the leaders' war score's change over the
		// last quarter and year, the score and day at the last updates, and the years the war has been stalled.
		// next_quarter INT_MIN: not set yet.
		int direction_quarter = 0, direction_year = 0, score_quarter = 0, score_year = 0, stalled_years = 0;
		int next_quarter = INT_MIN, next_year = INT_MIN;
		// Each party's losses in this war (the save's participants = { losses = { members = { 21 values } } }), attackers
		// then defenders in side order (preview_war_sync_participants): 7 unit kinds (infantry, cavalry, artillery,
		// heavy, light, galley, transport) x (battle, attrition, captured); men for regiments, ships for fleets. Kept
		// unrounded; a writer rounds.
		struct participant { unsigned country = 0; std::array<double, 21> losses{}; };
		std::vector<participant> participants; };
	std::vector<war> wars;
	// The history wars' files (history/wars): by the war's name, the first day of its first add_attacker / add_defender
	// (calendar days) and its war_goal's casus_belli and type, for the war overview of the wars running at the start.
	struct history_war { int start_days = 0; std::string casus_belli, war_goal; };
	std::unordered_map<std::wstring, history_war> history_wars;
	// common/parliament_issues (eu4_preview_parliament.hpp): blocks in event_documents[document], 0 when absent;
	// backing_percentage -1 and the durations 0 take the NDiplomacy defaults. Each issue's `modifier` is registered as
	// the named modifier parliament_issue_<key>.
	struct parliament_issue { std::string key; uint32_t document = 0, allow = 0, chance = 0, effect = 0, ai_will_do = 0; int category = 0, backing_percentage = -1, effect_duration = 0, debate_duration = 0; std::wstring title; };
	std::vector<parliament_issue> parliament_issues;
	// common/parliament_bribes: each bribe's trigger, effect and chance blocks (event_documents[document]); a later
	// file's bribe of the same key replaces the earlier one.
	struct parliament_bribe { std::string key; uint32_t document = 0, trigger = 0, effect = 0, chance = 0, ai_will_do = 0; std::wstring name; };
	std::vector<parliament_bribe> parliament_bribes;
	// common/scripted_functions: the hard-coded checks made scriptable (can_add_seat_in_parliament, can_increase_stability,
	// ...). Each is a list of conditions (potential, allow, tooltip) in event_documents[document]; a later file's
	// function of the same name replaces the earlier one (mods).
	struct scripted_function_condition { uint32_t potential = 0, allow = 0; std::string tooltip; };
	struct scripted_function { uint32_t document = 0; std::vector<scripted_function_condition> conditions; };
	std::unordered_map<std::string, scripted_function> scripted_functions;
	// A country's parliament: the issues on offer, the debated issue (its start day and each seat's backing), the issue
	// last enacted and the last debate's result (1 won, -1 lost, 0 none).
	struct parliament_state { std::vector<std::string> offered; std::string issue; int debate_start = 0; std::vector<std::pair<uint16_t, bool>> backing; std::string enacted; int enacted_until = 0; int last_result = 0; int reset_until = 0;
		std::vector<int> bribes; /* per backing entry: its parliament_bribes index, -1 none (FUN_140965100) */ };
	std::map<unsigned, parliament_state> parliaments;
	preview_military_sim_rules sim_rules; // resolved from the defines at the import
	// Provinces ceded by event effects (cede_province), applied after the day's events (the window redraws the owners).
	std::vector<std::pair<uint16_t, unsigned>> pending_cessions;
	unsigned emperor_bonus_holder = 0; double emperor_bonus_states = 0, emperor_bonus_free = 0; // states_in_hre / free_cities_in_hre applied
	double imperial_authority = 20; // the HRE's imperial authority (the 1444 save: 20.000; its source is not traced)
	// add_trade_modifier: trade power for a country in a trade node until a day (catalog.today units), under a key.
	struct trade_modifier { uint16_t node = 0; unsigned country = 0; double power = 0; int until = 0; std::string key; };
	std::vector<trade_modifier> trade_modifiers;
	// Static local_tax_modifier terms (city, core, same_culture_group, non_accepted_culture), read at the economy import.
	double city_tax_term = 0.25, core_tax_term = 0.75, same_group_tax_term = -0.15, other_culture_tax_term = -0.33;
	// Static local_manpower_modifier terms (land_province, core, same_culture_group, non_accepted_culture), likewise.
	double land_manpower_term = 0.25, core_manpower_term = 0.75, same_group_manpower_term = -0.15, other_culture_manpower_term = -0.33;
	// common/estates country_modifier_happy / _neutral / _angry per estate key (index 0 happy, 1 neutral, 2 angry).
	std::unordered_map<std::string, std::array<std::vector<std::pair<std::string, double>>, 3>> estate_country_modifiers;
	std::unordered_map<std::string, std::array<int, 3>> estate_colors; // common/estates `color` per estate key
	std::unordered_map<std::string, std::array<int, 3>> government_colors; // common/governments `color` per government key
	// An estate's loyalty equilibrium terms: estates_preload loyalty modifier definitions (a country modifier x 100 when the
	// trigger holds) and the estate's loyalty_modifier blocks (flat loyalty when the trigger holds). trigger 0: always.
	struct estate_loyalty_term { uint32_t document = 0, trigger = 0; std::string modifier; double loyalty = 0; };
	std::unordered_map<std::string, std::vector<estate_loyalty_term>> estate_loyalty_terms;
	// Estate privileges (common/estate_privileges): the estate is the key's prefix; nodes in event_documents[document].
	struct privilege_def {
		std::string key, estate, icon; // icon: the privilege's sprite in the estates view (privilege_french_strong_duchies)
		uint32_t document = 0, is_valid = 0, can_select = 0, ai_will_do = 0, on_granted = 0, can_revoke = 0, on_revoked = 0;
		double loyalty = 0, influence = 0, land_share = 0, cooldown_years = 0;
		std::vector<std::pair<std::string, double>> modifiers; // benefits, penalties and max_absolutism
	};
	std::vector<privilege_def> privilege_defs;
	// Crown land interactions (common/estate_crown_land: sale_of_titles, summon_the_diet, seize_land).
	struct crown_land_interaction { std::string key; uint32_t document = 0, trigger = 0, effect = 0, ai_will_do = 0; int cooldown_months = 0; };
	std::vector<crown_land_interaction> crown_land_interactions;
	// common/alerts.txt (eu4_preview_alerts.hpp): each alert id's category (0 HIGH, 1 MEDIUM, 2 LOW, 3 DISABLED, the
	// default for one the file leaves out), and each category's banner sprite and sound.
	std::array<uint8_t, 114> alert_categories = [] { std::array<uint8_t, 114> a{}; a.fill(3); return a; }();
	std::array<std::string, 3> alert_banners{"GFX_alerticon_banner", "GFX_alerticon_banner_med", "GFX_alerticon_banner_low"};
	std::array<std::string, 3> alert_sounds{"new_alert", "new_alert", "new_alert"};
	// Estate agendas (common/estate_agendas): the estate is the key's estate_* prefix.
	struct estate_agenda { std::string key, estate; uint32_t document = 0, can_select = 0, selection_weight = 0, pre_effect = 0, task_requirements = 0, task_completed_effect = 0; };
	std::vector<estate_agenda> estate_agendas;
	// Crown land bonuses (common/estate_crown_land: bonus = { key range_from range_to modifier }): the country modifier of
	// the level the crown's land share falls in (crown_land_level_4, 20-30%: global_tax_modifier -0.1 ...).
	struct crown_land_bonus { double from = 0, to = 0; std::vector<std::pair<std::string, double>> modifiers; };
	std::vector<crown_land_bonus> crown_land_bonuses;
	// common/tradegoods: each good's start `chance` block (event_documents index, node), base price and province block's
	// force limits, for provinces whose history gives `trade_goods = unknown` (rolled at the start).
	struct goods_chance { std::string key; uint32_t document = 0, chance = 0; double price = 0, land_forcelimit = 0, naval_forcelimit = 0; };
	std::vector<goods_chance> goods_chances;
	std::unordered_map<std::string, goods_chance> goods_defs; // every good of common/tradegoods (chance 0 when it has none)
	std::unordered_map<std::string, std::wstring> goods_labels; // good key -> localised name
	std::vector<double> province_base_unrest; // per province: add_unrest's base unrest (+0x408), -UNREST_DECAY/12 a month
	// Countries that have been in a war that ended (war exhaustion, not modelled, may have grown) and countries that took
	// provinces in a peace (aggressive expansion, not modelled, may count against them).
	std::unordered_set<unsigned> war_veterans, conquerors;
	double peace_war_exhaustion = -0.1; // the static modifier `peace`'s war_exhaustion
	double uncontested_cores_prestige = -0.1; // the static modifier `uncontested_cores`'s prestige, per core
	double peace_global_autonomy = -0.1; // the static modifier `peace`'s global_autonomy (monthly autonomy change)
	double call_for_peace_war_exhaustion = 0.005; // the static modifier call_for_peace's war_exhaustion, per month of call for peace
	double total_occupation_war_exhaustion = 0.005; // the static modifier total_occupation's war_exhaustion, per occupied percent
	double total_blockaded_war_exhaustion = 0.1; // the static modifier total_blockaded's war_exhaustion, fully blockaded
	std::vector<bool> province_blockaded; // ports fully blockaded by hostile fleets (preview_update_blockades)
	std::vector<uint16_t> port_sea; // per province: the sea zone its port opens on (map/positions.txt port position), 0 when unknown
	std::vector<std::string> trade_company_region; // per province: its trade company region (common/trade_companies), empty when none
	std::vector<bool> in_trade_company; // per province: its owner has put it in a trade company
	std::vector<bool> in_colonial_region; // per province: listed in common/colonial_regions
	std::vector<std::string> colonial_region_key; // per province: that colonial region's key (empty when none)
	std::vector<std::pair<std::string, double>> in_trade_company_modifiers; // the static modifier in_trade_company
	std::vector<std::pair<std::string, double>> trade_company_strong_modifiers, trade_company_bonus_modifiers; // static modifiers
	std::vector<double> trade_company_bonus_applied;  // per province: the trade_goods_size_modifier now added from trade_company_bonus
	std::vector<double> trade_company_strong_applied; // per country: the merchants now added from strong trade companies
	std::vector<uint16_t> strong_trade_companies;     // per country: its strong trade companies (preview_trade_companies_month)
	// Trade company investments (common/tradecompany_investments, eu4_preview_events.hpp preview_make_investment): each
	// definition in file order, with its `allow` (event_documents index and node) and its modifier blocks.
	struct trade_investment_def {
		std::string key, category, upgrades_to, sprite;
		std::wstring name, category_name, effects; // localised name and category; the bonuses, one per line
		double cost = 0;
		uint32_t document = 0, allow = 0;
		std::vector<std::pair<std::string, double>> company_area, area, company_region, owner_company_region, owner;
	};
	std::vector<trade_investment_def> trade_investments;
	struct trade_investment { std::string area; unsigned country = 0; uint16_t def = 0; }; // made investments
	std::vector<trade_investment> investments_made;
	std::vector<std::vector<std::pair<std::string, double>>> investment_province_applied; // per province: applied terms
	std::vector<double> province_trade_power_value; // per province: flat province_trade_power_value from modifiers
	double trade_company_strong_limit = 0.51;         // NEconomy.TRADE_COMPANY_STRONG_LIMIT
	size_t port_sea_matched = 0, port_sea_ports = 0; // ports whose position lies on an adjacent sea zone, of all ports
	std::vector<std::pair<std::string, double>> war_exhaustion_modifiers; // the static modifier `war_exhaustion`, per point
	std::vector<std::pair<std::string, double>> republican_tradition_modifiers, prestige_static_modifiers, marriages_static_modifiers;
	// Static modifiers scaled by a country value (legitimacy, horde_unity, devotion, meritocracy, low_meritocracy,
	// army_tradition, navy_tradition), by name.
	std::unordered_map<std::string, std::vector<std::pair<std::string, double>>> level_static_modifiers; // the static modifier `republican_tradition` at 100
	// Truces after a peace: the two countries and the date (sys::date value) until which neither may declare war.
	struct truce { unsigned first = 0, second = 0; preview_day until = 0; };
	std::vector<truce> truces;
	// Battles in progress (eu4_preview_military_sim.hpp).
	struct battle_side { std::vector<unsigned> armies; double start_strength = 0; double losses = 0; };
	struct battle { uint16_t province = 0; battle_side attacker, defender; unsigned days = 0; bool over = false; bool naval = false; std::wstring result;
		int attacker_die = 0, defender_die = 0; }; // the dice rolled for the current phase (0-9)
	std::vector<battle> battles;
	// A siege: the besieging side's owner, days in the current phase, the accumulated status bonus and breaches, and the
	// garrison (men).
	struct siege { uint16_t province = 0; unsigned besieger = 0; unsigned days = 0, phases = 0; int bonus = 0, breaches = 0; double garrison = 0; bool assaulting = false; int last_roll = 0; int started = 0; bool stormed = false;
		int garrison_morale = 0; int assault_day = -1; int attacker_die = 0, defender_die = 0; }; // morale in thousandths (siege +0x50); assault phase day (+0x38) and dice (sides +0x18)
	std::vector<siege> sieges;
	// A colony in progress (eu4_preview_colonies.hpp): its colonist travels, then settlers grow (thousandths; complete
	// at 1,000 settlers).
	struct colony { uint16_t province = 0; unsigned owner = 0; int travel_days = 0; int settlers = 0; };
	std::vector<colony> colonies;
	// Fabricated claims (eu4_preview_ai_claims.hpp): diplomats on the way (arrival day) and the claims made (day made).
	struct fabrication { uint16_t province = 0; unsigned country = 0; uint32_t day = 0; };
	std::vector<fabrication> fabrications, fabricated_claims;
	// Whether every AI's strategy lists (conquer_prov: ai_wanted / ai_scored) have been made at the start.
	bool ai_wants_started = false;
	glm::vec2 map_size{}; // map texels, set by the daily simulation (the AI's border distances outside it)
	// Discovery spread (eu4.exe province +0x5a8 / +0x5c0): per province, the day each technology group and each religion
	// first discovered it (preview_discovery_month).
	std::vector<std::unordered_map<std::string, int, preview_fast_hash, std::equal_to<>>> discovery_group_day, discovery_religion_day; // only looked up, never iterated
	// Colonial nations (eu4_preview_colonies.hpp): the dormant country slots C00.. (MAX_COLONIAL_NATIONS) they are made
	// in, and what a new one starts with: the republic's basic reform, crown_colony_government and rank 1's modifiers,
	// and the colonial_ideas national ideas.
	std::vector<unsigned> colonial_nation_slots;
	std::vector<std::pair<std::string, double>> colonial_nation_start, colonial_nation_traditions;
	std::vector<std::vector<std::pair<std::string, double>>> colonial_nation_ideas;
	std::vector<std::wstring> colonial_nation_idea_names;
	// A regiment being recruited: where, for whom, its unit type and the days left.
	struct recruitment { uint16_t province = 0; unsigned owner = 0; uint16_t type = 0; unsigned days_left = 0; };
	std::vector<recruitment> recruitments;
	std::vector<uint8_t> fort_levels; // per compact province: 0 none, 1-4 fort_15th-fort_18th
	std::vector<uint8_t> fort_mothballed; // per compact province: the fort is mothballed (half maintenance; preview_ai_mothball)
	// Per compact province, from the start economy: yearly tax and production before the country's flat terms, and the
	// men and sailors it adds to its owner's maximum (the province view's income and military values).
	std::vector<double> province_tax, province_production, province_manpower, province_sailors;
	// The owner-independent parts of each province's economy (eu4_preview_economy.hpp), kept so the countries' totals
	// can be recomputed when provinces change hands: local tax modifier, goods before the owner's goods-size modifiers,
	// local goods-size modifier, local production efficiency.
	std::vector<double> province_local_tax, province_raw_goods, province_local_goods, province_local_efficiency;
	// Each province's local_manpower_modifier from buildings, province modifiers and devastation (not the statics above).
	std::vector<double> province_local_manpower;
	std::vector<double> province_trade_value_modifier; // the province's trade_value_modifier (incense +0.1, modifiers)
	std::vector<double> province_land_forcelimit, province_naval_forcelimit; // the province's own force limit terms (goods, buildings)
	// Separatism: the calendar year a province changed owner in a peace (INT_MIN: never), and the nationalism static
	// modifier's local_unrest a year of separatism (eu4_preview_events.hpp preview_separatism_years).
	// Missionaries at work (eu4_preview_events.hpp preview_send_missionary) and each province's conversion progress, %.
	// sent: the day it was dispatched, on catalog.today's scale (days since the start), for native saves.
	struct missionary { uint16_t province = 0; unsigned country = 0; preview_day sent = 0; };
	std::vector<missionary> missionaries;
	std::vector<double> province_conversion_progress;
	// Devastation (eu4_preview_events.hpp preview_devastation_month): per province 0..100, the share of the devastation
	// static modifier now applied, the modifier's terms, and the local_monthly_devastation of occupied / under_siege /
	// blockaded.
	std::vector<double> province_devastation, devastation_applied;
	// Looting (preview_loot_month): each province's loot left (0..1 of its development, +0x8c8) and the day it was last
	// looted (+0x8cc; INT_MIN never).
	std::vector<double> province_loot_left;
	std::vector<int> province_last_looted;
	std::vector<std::pair<std::string, double>> devastation_modifiers, recovery_motivation_modifiers, corruption_modifiers, root_out_modifiers;
	// Historical lucky nations (common/historial_lucky.txt, the default game rule): the candidates in file order with their
	// triggers, the static modifier luck, and the start year the triggers are read at. Chosen at the start, once the
	// player is known (preview_choose_lucky_nations).
	mercator::eu4::script::Document lucky_doc;
	std::vector<std::pair<std::string, uint32_t>> lucky_candidates; // tag, trigger node in lucky_doc
	std::vector<std::pair<std::string, double>> luck_modifiers;
	std::vector<std::string> papal_tags; // common/religions papacy papal_tag (vanilla: PAP)
	int start_year = 0;
	double occupied_devastation = .2, siege_devastation = .1, blockade_devastation = .25;
	std::vector<int> province_conquered_year;
	double nationalism_unrest = .5;
	std::vector<double> province_local_unrest; // local_unrest of buildings and province modifiers (eu4_preview_events.hpp preview_province_unrest)
	std::vector<double> province_governing_local, province_governing_increase; // local_governing_cost and _increase (buildings, modifiers)
	std::vector<std::pair<std::string, double>> over_governing_capacity_modifiers; // the static modifier at 100% over capacity
	double in_capital_state_governing = -1.0; // the static modifier in_capital_state's local_governing_cost
	double territory_governing = -0.75; // the static modifiers territory_core / territory_non_core's local_governing_cost
	double territory_core_min_autonomy = 90, territory_non_core_min_autonomy = 90; // their min_local_autonomy
	double occupied_trade_power = -0.5, under_siege_trade_power = -0.25, blockaded_trade_power = -1.0; // the static modifiers' province_trade_power_modifier
	double merchant_republic_state_cost = 0.25; // merchant_republic_mechanics_modifier's state_governing_cost
	struct economy_constants {
		double development_land = 0, development_naval = 0, vassal_land = 0, subject_naval = 0;
		std::vector<unsigned> vassal_counts;
		std::vector<bool> is_subject;
	} economy_constants;
	std::vector<double> province_trade_value; // goods produced x base price, yearly (the province's local trade value x 12)
	std::vector<double> province_goods_produced; // goods produced (before price), as the economy pass works them out
	// The trade network (common/tradenodes): each node's outgoing nodes (index 0 unused), and its name.
	std::vector<std::vector<uint16_t>> trade_outgoing;
	std::vector<std::wstring> trade_node_names;
	std::vector<uint16_t> trade_node_location; // per node: its location province, original id (common/tradenodes)
	std::vector<char> trade_node_inland; // per node: common/tradenodes inland = yes (caravan power applies)
	// static_modifiers positive_stability and negative_stability: applied once per point of stability above or below 0.
	std::vector<std::pair<std::string, double>> positive_stability, negative_stability;
	std::vector<std::pair<std::string, double>> inflation_terms; // static_modifiers inflation: applied once per point of inflation
	bool start_tick_done = false; // preview_start_month_tick has run
	bool estate_start_day_done = false; // the first simulated day has run the start day's estate loyalty pass
	uint64_t campaign_tick = 0; // days simulated since the campaign began (world_preview_campaign.hpp)
	// The AI's strategy lists (preview_alliance_cache, eu4_preview_ai_alliances.hpp): campaign state, since they are rebuilt
	// every 30 days and a resumed game must use the lists of the day they were built. Not published to the interface.
	preview_opaque_state ai_lists;
	double ai_nation_diplomats = 0; // static_modifiers ai_nation: the AI's extra diplomat (removed from the player's country)
	double ai_nation_leader_pool = 0; // static_modifiers ai_nation: free_leader_pool, the AI's only
	// static_modifiers land_forcelimit / naval_forcelimit: free_land_leader_pool / free_navy_leader_pool per 100 force limit
	double forcelimit_land_leader_pool = 0, forcelimit_navy_leader_pool = 0;
	std::vector<double> country_trade_income; // per country, ducats a month (eu4_preview_trade.hpp), refreshed monthly
	std::vector<double> trade_node_value;      // per node: local + incoming, ducats a month
	std::vector<double> trade_node_retained;   // per node: the part its collectors keep
	std::vector<std::vector<double>> trade_node_split; // per node: the share of the outgoing value along each link
	std::vector<std::unordered_map<unsigned, double>> trade_node_power; // per node: country -> trade power
	// per node: country -> ducats a month it collects there / sends on from there (the trade view's node rows)
	std::vector<std::unordered_map<unsigned, double>> trade_node_collected, trade_node_steered;
	std::vector<glm::vec2> army_positions; // per compact province: where its army stands (map/positions.txt), normalized
	std::vector<unsigned> country_army_model; // per country: its infantry unit model (UINT_MAX when none)
	std::vector<unsigned> unit_type_model;    // per unit type: its ship model (UINT_MAX for land units or none)
	std::vector<glm::vec2> port_positions;    // per compact province: its port (positions.txt), normalized; -1 when none
	// per source province: its trade-node slot (positions.txt's fifth pair), map texels from the top; -1 when none.
	std::vector<glm::vec2> trade_positions;
	// Each trade link EU4 draws an arrow along (common/tradenodes outgoing with a control list): the source provinces
	// of its two nodes' locations and its control points, map texels from the top.
	// links: the source node's outgoing link count (its trade boats per route, FUN_1413f6bf0); flag_sources: where those
	// boats take their flags, original province ids, one list per candidate (each upstream node's members, or the source
	// node's own members one by one when nothing flows into it).
	struct trade_route_curve {
		uint32_t from = 0, to = 0; std::vector<glm::vec2> control;
		unsigned links = 0; std::vector<std::vector<uint32_t>> flag_sources;
	};
	std::vector<trade_route_curve> trade_route_curves;
	std::map<std::string, uint32_t, std::less<>> goods_colors; // common/tradegoods colour per good (mod overlay)
	std::map<std::string, uint32_t, std::less<>> religion_colors; // common/religions colour per religion (the religion map mode)
	std::array<std::string, 3> trade_route_textures; // the tradeRouteType "traderoute" textureFile, textureFile2, textureFile3
	unsigned flag_model = UINT_MAX; // the flag map item's model, drawn with the owner's flag
	std::array<unsigned, 2> trade_boat_models{UINT_MAX, UINT_MAX}; // westerngfx_traderoute_naval and _land (mapitems.gfx)
	std::array<unsigned, 2> trade_node_models{UINT_MAX, UINT_MAX}; // "tradenode" (a buoy, at sea) and "tradenode_terrain"
	std::array<unsigned, 2> selection_models{UINT_MAX, UINT_MAX}; // EU4's "selection" and "selection_navy" rings
	std::vector<uint32_t> political_colors, occupation_colors;
	unsigned occupations = 0, unresolved_controllers = 0;
	std::vector<std::wstring> names{L""};
	std::vector<preview_province_profile> province_profiles{1};
	std::vector<std::wstring> province_labels{1};
	// Indexed by compact province id.
	std::vector<preview_province_text> province_texts;
	// common/province_names files, keyed by original province id, and each compact province's original id.
	std::vector<std::unordered_map<uint16_t, std::wstring>> province_name_sets;
	std::vector<uint16_t> source_ids;
	// per source province: EU4's map anchor (provincetemplate FUN_140a40d10, +0x7c/+0x7e): the integer mean of its pixels,
	// with rows counted from the bottom; stored as map texels from the top like positions.txt points. -1 when none.
	std::vector<glm::vec2> province_centroids;
	unsigned province_map_width = 0; // provinces.bmp width, for distances that wrap east-west
	// The province's name as its owner calls it (EU4: the owner's tag file, then its primary culture's, then its
	// culture group's), or its localized name.
	std::vector<std::wstring> province_name_overrides; // change_province_name (compact id; empty: none)
	std::wstring const& province_name(size_t id) const {
		if(id < province_name_overrides.size() && !province_name_overrides[id].empty()) return province_name_overrides[id];
		if(id < owners.size() && id < source_ids.size() && owners[id] < countries.size())
			for(const auto set : countries[owners[id]].province_name_sets)
				if(set < province_name_sets.size())
					if(const auto found = province_name_sets[set].find(source_ids[id]); found != province_name_sets[set].end())
						return found->second;
		return names.at(id);
	}
	std::vector<int64_t> development{0};
	std::vector<preview_site> sites;
	// Ports of coastal provinces nobody owns at the start (no port model drawn): (source id, normalized position), so
	// a colony's fleets still dock at its port.
	std::vector<std::pair<unsigned, glm::vec2>> unowned_ports;
	std::vector<preview_ground_object> ground_objects;
	std::vector<preview_model> models;
	std::vector<preview_foliage> foliage;
	preview_foliage_tiles foliage_tiles;
	preview_foliage_calendar foliage_calendar;
	preview_seasons seasons;
	std::vector<uint8_t> climate_zones{0}, winter_zones{0}, monsoon_zones{0};
	// map/region.txt monsoon seasons: region key -> (first, last) day of the year (0-364), one pair per `monsoon` block.
	std::unordered_map<std::string, std::vector<std::pair<int, int>>> monsoon_seasons;
	bool winter_season = false; // map/seasons.txt winter (1 December - 28 February), set by the calendar
	std::array<std::vector<uint32_t>, unsigned(preview_map_mode::count) - 2> palettes;
};
// Where an army or fleet stands in a province (normalized map position, x < 0 when none): an army at the province's
// unit position; a fleet docked in a land province at its port, at sea at the sea zone's unit position.
inline glm::vec2 preview_army_anchor(preview_catalog const& catalog, preview_army const& army, uint16_t province) {
	if(army.navy && province < catalog.port_positions.size() && catalog.port_positions[province].x >= 0.f &&
			(province >= catalog.water_province.size() || !catalog.water_province[province]))
		return catalog.port_positions[province];
	return province < catalog.army_positions.size() ? catalog.army_positions[province] : glm::vec2(-1.f);
}
// Stacks standing in the same province sit side by side, as in EU4: each stationary army or fleet's place in its
// province (0 for the first), in army order.
inline std::vector<uint8_t> preview_army_slots(preview_catalog const& catalog) {
	std::vector<uint8_t> slots(catalog.armies.size(), 0);
	std::unordered_map<uint16_t, uint8_t> used;
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto const& army = catalog.armies[i];
		if(army.units.empty() || army.state == preview_army::activity::moving || army.state == preview_army::activity::fighting) continue;
		slots[i] = used[army.location]++;
	}
	return slots;
}
// A monarch's age in years when the game sets the birth date (FUN_140a48750, used when a history monarch has no
// birth_date and for new monarchs): papacy 45 + r % 17; republics and dictatorships without meritocracy, and religious
// governments, 30 + r % 30; others 18 + r % 4. The birth is that many whole years before the inauguration (the current
// ruler) or today, on the same day.
inline int preview_monarch_age_years(preview_country const& c, int roll) {
	roll = roll < 0 ? -roll : roll;
	if(c.gov_papacy) return 45 + roll % 17;
	if((!c.gov_meritocracy && (c.gov_dictatorship || c.gov_republic)) || c.gov_religion) return 30 + roll % 30;
	return 18 + roll % 4;
}
inline constexpr float preview_army_slot_texels = 3.f; // spacing between stacks in one province, map texels
// Whether a country is played by a human: the given player (the local seat or the day's player) or another seat marked
// in catalog.humans. Every AI pass skips humans through this; with no other seats it is id == player.
inline bool preview_human(preview_catalog const& catalog, size_t id, size_t player) {
	return id && (id == player || (id < catalog.humans.size() && catalog.humans[id]));
}
// Message log helpers. Localised text by key ("" when missing); every occurrence of a $TOKEN$ replaced.
inline std::wstring preview_localised(preview_catalog const& catalog, std::string const& key) {
	const auto found = catalog.event_texts.find(key);
	return found == catalog.event_texts.end() ? std::wstring{} : found->second;
}
inline void preview_replace_token(std::wstring& text, std::wstring_view token, std::wstring const& value) {
	for(size_t at = text.find(token); at != std::wstring::npos; at = text.find(token, at + value.size())) text.replace(at, token.size(), value);
}
inline constexpr size_t preview_message_log_cap = 200;
inline constexpr size_t preview_message_popup_cap = 20;
inline void preview_log_message(preview_catalog& catalog, unsigned country, std::string type, std::wstring text, uint16_t province,
		std::vector<std::pair<std::wstring, std::wstring>> tokens = {}, unsigned other = 0) {
	for(auto const& [token, value] : tokens) preview_replace_token(text, token, value);
	bool log = true;
	if(!catalog.message_types.empty()) { // EU4's default settings: log = no types stay out of the log; popup = yes ones pop up
		const auto found = catalog.message_types.find(type);
		if(found != catalog.message_types.end()) {
			log = found->second.log;
			if(found->second.onmap && province) {
				std::wstring on_map = preview_localised(catalog, type + "_MAP");
				for(auto const& [token, value] : tokens) preview_replace_token(on_map, token, value);
				if(!on_map.empty()) {
					catalog.map_messages.push_back({int(catalog.today), country, type, std::move(on_map), province, {}, other});
					if(catalog.map_messages.size() > 16) catalog.map_messages.erase(catalog.map_messages.begin());
					++catalog.map_message_count;
				}
			}
			if((found->second.popup || found->second.pause) && !preview_localised(catalog, type + "_1").empty() && catalog.message_popups.size() < preview_message_popup_cap)
			{
				catalog.message_popups.push_back({int(catalog.today), country, type, text, province, tokens, other});
				if(found->second.pause) ++catalog.pause_popups;
			}
		}
	}
	if(text.empty() || !log) return;
	catalog.message_log.push_back({int(catalog.today), country, std::move(type), std::move(text), province, std::move(tokens), other});
	if(catalog.message_log.size() > preview_message_log_cap) catalog.message_log.erase(catalog.message_log.begin());
}
// "We $RESULT$ the $NAME$." (LANDBATTLEOVER_LOG, NAVALBATTLEOVER_LOG, SIEGEOVER_LOG) for each human among `owners`:
// RESULT_WON or RESULT_LOSS as `won` says. The names are Mercator's ("Battle of <province>", as its battle view).
inline void preview_log_result(preview_catalog& catalog, std::string const& type, std::vector<unsigned> const& owners, bool won, std::wstring const& name, uint16_t province,
		std::vector<std::pair<std::wstring, std::wstring>> const& extra = {}, unsigned other = 0) {
	std::vector<unsigned> told;
	for(const auto id : owners) {
		if(!preview_human(catalog, id, catalog.player) || std::ranges::find(told, id) != told.end()) continue;
		told.push_back(id);
		std::wstring text = preview_localised(catalog, type + "_LOG");
		std::vector<std::pair<std::wstring, std::wstring>> tokens{{L"$RESULT$", preview_localised(catalog, won ? "RESULT_WON" : "RESULT_LOSS")}, {L"$NAME$", name}};
		tokens.insert(tokens.end(), extra.begin(), extra.end());
		preview_log_message(catalog, id, type, std::move(text), province, std::move(tokens), other);
	}
}
// A message about a province ($PROV$) for `country` when it is human: <type>_LOG.
inline void preview_log_province(preview_catalog& catalog, std::string const& type, unsigned country, uint16_t province) {
	if(!country || !preview_human(catalog, country, catalog.player)) return;
	std::wstring text = preview_localised(catalog, type + "_LOG");
	preview_log_message(catalog, country, type, std::move(text), province, {{L"$PROV$", province < catalog.names.size() ? catalog.names[province] : std::wstring{}}});
}
// A country's states in areas where it no longer owns a province are dropped (inferred: EU4 saves' map_area_data lists a
// state only with an owned province of its country; Harbor #266). Called for the countries that lose provinces.
inline void preview_drop_stale_states(preview_catalog& catalog, unsigned country) {
	if(!country || catalog.states.empty()) return;
	std::unordered_set<std::string_view> owned;
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size()))
		if(catalog.owners[p] == country) owned.insert(catalog.province_profiles[p].area_key);
	const std::string suffix = "|" + std::to_string(country);
	std::erase_if(catalog.states, [&](auto const& entry) {
		auto const& key = entry.first;
		return key.size() > suffix.size() && key.ends_with(suffix) && !owned.contains(std::string_view(key).substr(0, key.size() - suffix.size()));
	});
}
// The autonomy a province's yields are cut by: its local autonomy, at least the static modifier territory_core /
// territory_non_core's min_local_autonomy (90) in a territory (an area that is not a state of its owner; EU4 saves keep the
// raw value, Harbor #236: 9.6 raw, trade power as at 90). Before the start's states are registered nothing is a territory.
// Not here: colonial_core's 50 and other min_local_autonomy modifiers; the capital's 0 is the callers'.
inline double preview_effective_autonomy(preview_catalog const& catalog, size_t p) {
	auto const& profile = catalog.province_profiles[p];
	double autonomy = profile.local_autonomy;
	const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	const auto is_state = [&] { // the key "area|owner", built in a buffer each thread keeps
		thread_local std::string key;
		char number[12];
		key.assign(profile.area_key);
		key += '|';
		key.append(number, std::to_chars(number, number + sizeof(number), owner).ptr);
		return catalog.states.contains(key);
	};
	if(owner && !catalog.states.empty() && !profile.area_key.empty() && !is_state()) {
		const bool core = std::find(profile.core_countries.begin(), profile.core_countries.end(), owner) != profile.core_countries.end();
		autonomy = std::max(autonomy, core ? catalog.territory_core_min_autonomy : catalog.territory_non_core_min_autonomy);
	}
	return std::clamp(autonomy, 0.0, 100.0);
}
// A modifier key summed over a province's timed modifiers (events, scorched earth, autonomy changes).
inline double preview_province_timed_modifier(preview_catalog const& catalog, uint16_t p, std::string_view key) {
	if(p >= catalog.province_profiles.size()) return 0.0;
	double sum = 0;
	for(auto const& m : catalog.province_profiles[p].event_modifiers)
		if(const auto found = catalog.named_modifiers.find(m.name); found != catalog.named_modifiers.end())
			for(auto const& [k, v] : found->second) if(k == key) sum += v;
	return sum;
}
}
