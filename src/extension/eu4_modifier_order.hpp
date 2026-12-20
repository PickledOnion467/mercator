#pragma once
#include <array>
#include <optional>
#include <string_view>

namespace extension {

// eu4.exe's country modifier indexes in order (registered near 0x1408db7aa: index, then the name's token): the order
// EU4 lists a modifier block's entries in, e.g. a government reform's modifier icons in the reform view
// (FUN_141058c10). Modifiers made at load (estate influence and loyalty, per-category costs) come after these.
inline constexpr std::array<std::string_view, 646> eu4_modifier_order{
	"can_not_build_colonies", "can_not_build_buildings", "can_not_build_missionaries", "can_not_declare_war", "can_not_send_merchants", "capped_by_forcelimit",
	"build_cost", "local_build_cost", "build_time", "local_build_time", "local_unrest", "global_unrest",
	"development_cost", "local_development_cost", "trade_efficiency", "province_trade_power_value", "province_trade_power_modifier", "global_prov_trade_power_modifier",
	"production_efficiency", "local_production_efficiency", "trade_goods_size", "trade_goods_size_modifier", "raze_power_gain", "tax_income",
	"global_tax_income", "local_tax_modifier", "global_tax_modifier", "stability_cost_modifier", "inflation_reduction", "inflation_reduction_local",
	"interest", "colonists", "missionaries", "merchants", "diplomats", "global_trade_power",
	"global_foreign_trade_power", "global_own_trade_power", "colonist_placement_chance", "local_colonist_placement_chance", "global_missionary_strength", "local_missionary_strength",
	"land_morale", "naval_morale", "local_manpower", "global_manpower", "local_manpower_modifier", "global_manpower_modifier",
	"manpower_recovery_speed", "local_sailors", "global_sailors", "local_sailors_modifier", "global_sailors_modifier", "sailors_recovery_speed",
	"land_forcelimit", "naval_forcelimit", "land_forcelimit_modifier", "naval_forcelimit_modifier", "land_maintenance_modifier", "naval_maintenance_modifier",
	"merc_maintenance_modifier", "fort_maintenance_modifier", "mercenary_cost", "infantry_cost", "cavalry_cost", "artillery_cost",
	"heavy_ship_cost", "light_ship_cost", "galley_cost", "transport_cost", "infantry_power", "cavalry_power",
	"artillery_power", "heavy_ship_power", "light_ship_power", "galley_power", "transport_power", "attrition",
	"hostile_attrition", "land_attrition", "naval_attrition", "disk", "supply_limit", "war_exhaustion",
	"war_exhaustion_cost", "local_hostile_attrition", "army_tradition", "navy_tradition", "army_tradition_decay", "navy_tradition_decay",
	"leader_land_fire", "leader_land_shock", "leader_naval_fire", "leader_naval_shock", "leader_siege", "leader_naval_manuever",
	"leader_land_manuever", "state_maintenance_modifier", "local_state_maintenance_modifier", "global_spy_defence", "spy_offence", "trade_value",
	"fort_level", "blockade_efficiency", "ship_recruit_speed", "regiment_recruit_speed", "global_ship_recruit_speed", "global_regiment_recruit_speed",
	"prestige", "prestige_decay", "prestige_from_land", "prestige_from_naval", "trade_value_modifier", "garrison_growth",
	"global_garrison_growth", "advisor_cost", "advisor_pool", "female_advisor_chance", "technology_cost", "discipline",
	"reinforce_speed", "desc_", "global_colonial_growth", "local_colonial_growth", "tolerance_own", "tolerance_heretic",
	"tolerance_heathen", "defensiveness", "local_defensiveness", "global_ship_cost", "global_ship_repair", "global_regiment_cost",
	"global_tariffs", "diplomatic_reputation", "papal_influence", "devotion", "legitimacy", "horde_unity",
	"republican_tradition", "monthly_splendor", "local_ship_cost", "local_ship_repair", "local_regiment_cost", "local_friendly_movement_speed",
	"local_hostile_movement_speed", "trade_range_modifier", "global_heretic_missionary_strength", "global_heathen_missionary_strength", "improve_relation_modifier", "trade_steering",
	"all_power_cost", "core_creation", "enemy_core_creation", "free_leader_pool", "idea_cost", "heir_chance",
	"embargo_efficiency", "recover_army_morale_speed", "recover_navy_morale_speed", "diplomatic_upkeep", "unjustified_demands", "mercenary_manpower",
	"fabricate_claims_cost", "claim_duration", "justify_trade_conflict_cost", "rebel_support_efficiency", "discovered_relations_impact", "vassal_income",
	"religious_unity", "subject_cant_", "settle_cost", "migration_cost", "add_tribal_land_cost", "monthly_fervor_increase",
	"monthly_piety", "monthly_karma", "caravan_power", "yearly_corruption", "min_autonomy", "global_autonomy",
	"min_local_autonomy", "local_autonomy", "siege_ability", "privateer_efficiency", "global_trade_goods_size_modifier", "envoy_travel_time",
	"imperial_authority", "imperial_authority_value", "imperial_mandate", "ae_impact", "province_warscore_cost", "supply_limit_modifier",
	"global_supply_limit_modifier", "vassal_forcelimit_bonus", "years_of_nationalism", "local_years_of_nationalism", "num_accepted_cultures", "culture_conversion_cost",
	"local_culture_conversion_cost", "diplomatic_annexation_cost", "ship_durability", "liberty_desire", "reduced_liberty_desire", "allowed_num_of_buildings",
	"allowed_num_of_manufactories", "church_power_modifier", "garrison_size", "loot_amount", "embracement_cost", "local_institution_spread",
	"global_institution_spread", "native_uprising_chance", "native_assimilation", "may_recruit_female_generals", "block_introduce_heir", "possible_condottieri",
	"global_ship_trade_power", "local_naval_engagement_modifier", "global_naval_engagement_modifier", "can_transfer_vassal_wargoal", "can_chain_claim", "free_maintenance_on_expl_conq",
	"colony_development_boost", "socks4a", "can_bypass_forts", "ignore_coring_distance", "force_march_free", "may_explore",
	"sea_repair", "cb_on_government_enemies", "cb_on_primitives", "no_religion_penalty", "auto_explore_adjacent_to_colony", "reduced_stab_impacts",
	"extra_manpower_at_religious_war", "idea_claim_colonies", "may_establish_frontier", "can_fabricate_for_vassals", "cb_on_overseas", "reduced_native_attacks",
	"may_not_reduce_inflation", "no_cost_for_reinforcing", "may_build_supply_depot", "may_refill_garrison", "may_return_manpower_on_disband", "may_not_convert_territories",
	"allow_client_states", "block_slave_raid", "may_perform_slave_raid", "may_perform_slave_raid_on_same_religion", "cavalry_flanking", "movement_speed",
	"capture_ship_chance", "sunk_ship_morale_hit_recieved", "naval_tradition_from_battle", "army_tradition_from_battle", "local_core_creation", "immortal",
	"amount_of_banners", "local_amount_of_banners", "has_banners", "local_has_banners", "fire_damage", "shock_damage",
	"fire_damage_received", "shock_damage_received", "reinforce_cost_modifier", "local_religious_conversion_resistance", "global_religious_conversion_resistance", "placed_merchant_power",
	"ship_power_propagation", "institution_spread_from_true_faith", "prestige_per_development_from_conversion", "administrative_efficiency", "yearly_absolutism", "max_absolutism",
	"core_decay_on_your_own", "autonomy_change_time", "expand_administration_cost", "rival_change_cost", "rival_border_fort_maintenance", "harsh_treatment_cost",
	"reduced_liberty_desire_on_same_continent", "backrow_artillery_damage", "enforce_religion_cost", "liberty_desire_from_subject_development", "monarch_admin_power", "monarch_diplomatic_power",
	"monarch_military_power", "local_heir_adm", "local_heir_dip", "local_heir_mil", "country_admin_power", "country_diplomatic_power",
	"country_military_power", "artillery_levels_available_vs_fort", "meritocracy", "yearly_harmony", "harmonization_speed", "cav_to_inf_ratio",
	"local_monthly_devastation", "war_taxes_cost_modifier", "siege_blockade_progress", "warscore_cost_vs_other_religion", "mercenary_discipline", "sailor_maintenance_modifer",
	"yearly_army_professionalism", "general_cost", "reserves_organisation", "drill_gain_modifier", "drill_decay_modifier", "same_culture_advisor_cost",
	"promote_culture_cost", "own_coast_naval_combat_bonus", "institution_growth", "innovativeness_gain", "possible_policy", "free_policy",
	"possible_adm_policy", "possible_dip_policy", "possible_mil_policy", "free_adm_policy", "free_dip_policy", "free_mil_policy",
	"adm_advisor_cost", "dip_advisor_cost", "mil_advisor_cost", "reform_progress_growth", "reform_progress_growth_building", "monthly_reform_progress",
	"monthly_reform_progress_modifier", "monthly_reform_progress_building", "min_autonomy_in_territories", "reelection_cost", "leader_cost", "candidate_random_bonus",
	"election_cycle", "monthly_support_heir_gain", "power_projection_from_insults", "local_religious_unity_contribution", "trade_company_investment_cost", "blockade_force_required",
	"hostile_disembark_speed", "hostile_fleet_attrition", "allowed_marine_fraction", "global_rebel_suppression_efficiency", "global_allowed_num_of_buildings", "number_of_cannons_flagship_modifier",
	"number_of_cannons_flagship", "flagship_morale", "naval_maintenance_flagship_modifier", "trade_power_in_fleet_modifier", "flagship_naval_engagement_modifier", "blockade_impact_on_siege_in_fleet_modifier",
	"movement_speed_in_fleet_modifier", "flagship_durability", "morale_in_fleet_modifier", "exploration_mission_range_in_fleet_modifier", "barrage_cost_in_fleet_modifier", "naval_attrition_in_fleet_modifier",
	"cannons_for_hunting_pirates_in_fleet", "movement_speed_onto_off_boat_modifier", "admiral_skill_gain_modifier", "privateering_efficiency_in_fleet_modifier", "prestige_from_battles_in_fleet_modifier", "naval_tradition_in_fleet_modifier",
	"landing_penalty", "establish_order_cost", "treasure_fleet_income", "global_naval_barrage_cost", "center_of_trade_upgrade_cost", "missionary_maintenance_cost",
	"local_missionary_maintenance_cost", "naval_tradition_from_trade", "admiral_cost", "expel_minorities_cost", "infantry_fire", "cavalry_fire",
	"artillery_fire", "infantry_shock", "cavalry_shock", "artillery_shock", "curia_treasury_contribution", "cb_on_religious_enemies",
	"yearly_patriarch_authority", "yearly_karma_decay", "available_province_loot", "relation_with_heretics", "stability_cost_to_declare_war", "special_unit_forcelimit",
	"curia_powers_cost", "appoint_cardinal_cost", "papal_influence_from_cardinals", "unrest_catholic_provinces", "imperial_reform_catholic_approval", "disengagement_chance",
	"manpower_in_true_faith_provinces", "manpower_in_own_culture_provinces", "manpower_in_culture_group_provinces", "manpower_in_accepted_culture_provinces", "free_city_imperial_authority", "imperial_mercenary_cost",
	"max_free_cities", "max_electors", "manpower_against_imperial_enemies", "monarch_lifespan", "max_revolutionary_zeal", "yearly_revolutionary_zeal",
	"flagship_cost", "governing_capacity", "governing_capacity_modifier", "governing_cost", "trade_company_governing_cost", "territories_governing_cost",
	"state_governing_cost", "local_governing_cost", "local_governing_cost_increase", "state_governing_cost_increase", "statewide_governing_cost", "legitimate_subject_elector",
	"accept_vassalization_reasons", "transfer_trade_power_reasons", "local_warscore_cost_modifier", "mercantilism_cost", "tribal_development_growth", "monthly_federation_favor_growth",
	"monthly_heir_claim_increase", "great_project_upgrade_cost", "local_great_project_upgrade_cost", "colonial_type_change_cost_modifier", "colonial_subject_type_upgrade_cost_modifier", "monthly_heir_claim_increase_modifier",
	"yearly_doom_reduction", "global_monthly_devastation", "global_prosperity_growth", "local_prosperity_growth", "monthly_favor_modifier", "monthly_gold_inflation_modifier",
	"gold_depletion_chance_modifier", "local_gold_depletion_chance_modifier", "tolerance_of_heretics_capacity", "tolerance_of_heathens_capacity", "move_capital_cost_modifier", "amount_of_cawa",
	"local_amount_of_cawa", "yearly_authority", "overlord_naval_forcelimit", "all_estate_loyalty_equilibrium", "cawa_cost_modifier", "hussars_cost_modifier",
	"amount_of_hussars", "local_amount_of_hussars", "relation_with_heathens", "relation_with_same_religion", "monthly_piety_accelerator", "overlord_naval_forcelimit_modifier",
	"no_stability_loss_on_monarch_death", "free_land_leader_pool", "free_navy_leader_pool", "relation_with_same_culture", "relation_with_same_culture_group", "relation_with_accepted_culture",
	"relation_with_other_culture", "local_own_coast_naval_combat_bonus", "has_carolean", "local_has_carolean", "amount_of_carolean", "local_amount_of_carolean",
	"can_recruit_hussars", "morale_damage_received", "national_focus_years", "transport_attrition", "local_garrison_size", "local_fort_maintenance_modifier",
	"local_center_of_trade_upgrade_cost", "regiment_disembark_speed", "regiment_manpower_usage", "all_estate_influence_modifier", "max_hostile_attrition", "morale_damage",
	"military_tactics", "development_cost_modifier", "local_development_cost_modifier", "allow_free_estate_privilege_revocation", "monthly_karma_accelerator", "monthly_church_power",
	"global_defender_dice_roll_bonus", "local_defender_dice_roll_bonus", "global_attacker_dice_roll_bonus", "local_attacker_dice_roll_bonus", "own_territory_dice_roll_bonus", "global_trade_goods_size",
	"reasons_to_elect", "years_to_integrate_personal_union", "culture_conversion_time", "local_culture_conversion_time", "same_religion_advisor_cost", "artillery_barrage_cost",
	"great_project_upgrade_time", "local_great_project_upgrade_time", "warscore_from_battles_modifier", "yearly_innovativeness", "enable_forced_march", "reverse_relation_with_same_religion",
	"janissary_cost_modifier", "yearly_government_power", "number_of_cannons_modifier", "hull_size_modifier", "max_flagships", "heavy_ship_hull_size_modifier",
	"light_ship_hull_size_modifier", "galley_hull_size_modifier", "transport_hull_size_modifier", "heavy_ship_number_of_cannons_modifier", "light_ship_number_of_cannons_modifier", "galley_number_of_cannons_modifier",
	"transport_number_of_cannons_modifier", "loyalty_change_on_revoked", "estate_interaction_cooldown_modifier", "all_estate_possible_privileges", "can_recruit_janissaries", "allow_janissaries_from_own_faith",
	"vassal_naval_forcelimit_bonus", "vassal_manpower_bonus", "vassal_sailors_bonus", "annexation_relations_impact", "monarch_power_tribute", "tributary_conversion_cost_modifier",
	"global_allowed_num_of_manufactories", "can_claim_states", "free_concentrate_development", "expand_infrastructure_cost_modifier", "max_absolutism_effect", "garrison_damage",
	"local_garrison_damage", "assault_fort_cost_modifier", "local_assault_fort_cost_modifier", "assault_fort_ability", "local_assault_fort_ability", "can_recruit_cawa",
	"can_recruit_cossacks", "can_recruit_rajputs", "can_recruit_revolutionary_guards", "allow_mercenary_drill", "merc_leader_army_tradition", "merc_independent_from_trade_range",
	"allow_mercenaries_to_split", "chance_to_inherit", "allowed_tercio_fraction", "amount_of_tercio", "local_has_tercio", "allowed_musketeer_fraction",
	"amount_of_musketeers", "local_has_musketeers", "allowed_samurai_fraction", "amount_of_samurai", "local_has_samurai", "allowed_geobukseon_fraction",
	"amount_of_geobukseon", "local_has_geobukseon", "allowed_man_of_war_fraction", "amount_of_man_of_war", "local_has_man_of_war", "allowed_galleon_fraction",
	"amount_of_galleon", "local_has_galleon", "allowed_galleass_fraction", "amount_of_galleass", "local_has_galleass", "allowed_caravel_fraction",
	"amount_of_caravel", "local_has_caravel", "allowed_voc_indiamen_fraction", "amount_of_voc_indiamen", "local_has_voc_indiamen", "number_of_cannons",
	"hull_size", "global_naval_engagement", "engagement_cost", "engagement_cost_modifier", "ship_trade_power", "ship_trade_power_modifier",
	"can_transport_units", "special_unit_cost_modifier", "special_unit_manpower_cost_modifier", "can_revoke_parliament_seats", "parliament_backing_chance", "parliament_effect_duration",
	"parliament_debate_duration", "parliament_chance_of_decision", "num_of_parliament_issues", "max_possible_parliament_seats", "centralize_state_cost", "local_centralize_state_cost",
	"land_morale_constant", "naval_morale_constant", "max_general_shock", "max_general_fire", "max_general_maneuver", "max_general_siege",
	"max_admiral_shock", "max_admiral_fire", "max_admiral_maneuver", "max_admiral_siege", "coast_raid_range", "development_cost_in_primary_culture",
	"reduced_trade_penalty_on_non_main_tradenode", "colony_cost_modifier", "local_colony_cost_modifier", "spy_action_cost_modifier", "placed_merchant_power_modifier", "reduced_liberty_desire_on_other_continent",
	"overextension_impact_modifier", "artillery_level_modifier", "local_tolerance_of_heretics", "local_tolerance_of_heathens", "has_tercio", "has_musketeer",
	"has_samurai", "has_geobukseon", "has_man_of_war", "has_galleon", "has_galleass", "has_caravel",
	"has_voc_indiamen", "no_claim_cost_increasement", "flagship_light", "naval_morale_damage_received", "has_streltsy", "allowed_streltsy_fraction",
	"amount_of_streltsy", "local_has_streltsy", "allowed_cossack_fraction", "allowed_rev_guard_fraction", "allowed_rajput_fraction", "has_qizilbash",
	"allowed_qizilbash_fraction", "amount_of_qizilbash", "local_has_qizilbash", "has_mamluks", "allowed_mamluks_fraction", "amount_of_mamluks",
	"local_has_mamluks", "has_marines", "reverse_relation_with_heretic_religion", "reverse_relation_with_heathen_religion",
};

// Each modifier's display flags as eu4.exe registers them (FUN_1408d84a0 -> FUN_1408f0810 and its variants; the bits
// OR-ed through FUN_1407247c0), in eu4_modifier_order's order: 0x01 a percentage (FUN_1408e6c70 writes value x 100 with
// one decimal and a percent sign), 0x02 positive is good (green above zero, red below; without it the reverse), 0x20
// neutral (yellow either way), 0x40 no value shown (yes/no modifiers such as has_banners).
inline constexpr std::array<unsigned char, 646> eu4_modifier_flags{
	0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x95, 0x81, 0x95, 0x81, 0x00, 0x14, 0x81, 0x81, 0x13, 0x02,
	0x83, 0x87, 0x87, 0x83, 0x12, 0x83, 0x87, 0x02, 0x06, 0x83, 0x97, 0x85, 0x06, 0x03, 0x04, 0x06,
	0x06, 0x06, 0x06, 0x87, 0x87, 0x87, 0x07, 0x03, 0x07, 0x03, 0x97, 0x87, 0x02, 0x06, 0x83, 0x87,
	0x87, 0x02, 0x06, 0x83, 0x87, 0x87, 0x02, 0x02, 0x87, 0x87, 0x85, 0x85, 0x85, 0x85, 0x85, 0x85,
	0x85, 0x85, 0x85, 0x85, 0x85, 0x85, 0x87, 0x87, 0x87, 0x87, 0x87, 0x87, 0x87, 0x00, 0x06, 0x85,
	0x85, 0x00, 0x86, 0x04, 0x85, 0x02, 0x06, 0x06, 0x85, 0x85, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x85, 0x81, 0x97, 0x87, 0x02, 0x02, 0x87, 0x81, 0x81, 0x85, 0x85, 0x06, 0x05, 0x87, 0x87,
	0x83, 0x83, 0x87, 0x85, 0x06, 0x87, 0x85, 0x87, 0x87, 0x07, 0x06, 0x02, 0x16, 0x06, 0x06, 0x87,
	0x83, 0x85, 0x87, 0x85, 0x87, 0x16, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x81, 0x83, 0x91, 0x83,
	0x81, 0x87, 0x07, 0x07, 0x97, 0x87, 0x85, 0x85, 0x87, 0x06, 0x85, 0x97, 0x87, 0x87, 0x87, 0x06,
	0x85, 0x87, 0x85, 0x87, 0x85, 0x87, 0x85, 0x87, 0x07, 0x85, 0x85, 0x85, 0x85, 0x06, 0x24, 0x24,
	0x87, 0x14, 0x04, 0x04, 0x00, 0x00, 0x87, 0x87, 0x97, 0x85, 0x97, 0x06, 0x06, 0x85, 0x85, 0x03,
	0x07, 0x87, 0x04, 0x00, 0x06, 0x85, 0x81, 0x85, 0x87, 0x05, 0x17, 0x02, 0x02, 0x87, 0x87, 0x87,
	0x85, 0x83, 0x87, 0x85, 0x87, 0x42, 0x40, 0x87, 0x87, 0x83, 0x87, 0x42, 0x42, 0x42, 0x06, 0x02,
	0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42,
	0x40, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x42, 0x87, 0x87, 0x07, 0x05, 0x87, 0x87,
	0x81, 0x01, 0x87, 0x83, 0x46, 0x42, 0x07, 0x07, 0x05, 0x05, 0x85, 0x83, 0x87, 0x06, 0x87, 0x87,
	0x86, 0x87, 0x06, 0x06, 0x85, 0x85, 0x85, 0x85, 0x85, 0x85, 0x17, 0x87, 0x85, 0x85, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x87, 0x87, 0x00, 0x85, 0x06, 0x85,
	0x87, 0x85, 0x07, 0x85, 0x87, 0x87, 0x85, 0x85, 0x85, 0x06, 0x82, 0x87, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x85, 0x85, 0x85, 0x87, 0x83, 0x06, 0x87, 0x06, 0x05, 0x85, 0x85, 0x06,
	0x24, 0x06, 0x87, 0xa1, 0x85, 0x83, 0x87, 0x02, 0x87, 0x07, 0x06, 0x83, 0x02, 0x83, 0x00, 0x02,
	0x02, 0x02, 0x06, 0x83, 0x83, 0x02, 0x81, 0x81, 0x87, 0x03, 0x83, 0x83, 0x83, 0x83, 0x00, 0x85,
	0x87, 0x81, 0x85, 0x85, 0x81, 0x87, 0x85, 0x85, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0xa5, 0x42,
	0x86, 0x86, 0x87, 0x06, 0x04, 0x87, 0x85, 0x85, 0x87, 0x14, 0x02, 0x87, 0x87, 0x87, 0x87, 0x87,
	0x87, 0x85, 0x06, 0x06, 0x06, 0x87, 0x06, 0x06, 0x85, 0x06, 0x87, 0x85, 0x85, 0x85, 0x85, 0x81,
	0x00, 0x00, 0x81, 0x06, 0x06, 0x06, 0x81, 0x85, 0x06, 0x06, 0x06, 0x85, 0x81, 0x85, 0x85, 0x06,
	0x06, 0x04, 0x06, 0x02, 0x07, 0x05, 0x05, 0x01, 0x06, 0x06, 0x05, 0x86, 0x82, 0x06, 0x02, 0x07,
	0x05, 0x05, 0x06, 0x02, 0x06, 0x06, 0x24, 0x03, 0x42, 0x02, 0x02, 0x06, 0x06, 0x06, 0x06, 0x02,
	0x46, 0x42, 0x87, 0x82, 0x46, 0x85, 0x04, 0x85, 0x83, 0x81, 0x81, 0x87, 0x85, 0x25, 0x06, 0x87,
	0x86, 0x81, 0x81, 0x42, 0x24, 0x06, 0x06, 0x02, 0x06, 0x02, 0x06, 0x06, 0x06, 0x04, 0x85, 0x81,
	0x85, 0x85, 0x85, 0x81, 0x07, 0x06, 0x42, 0x06, 0x05, 0x06, 0x87, 0x87, 0x06, 0x87, 0x87, 0x87,
	0x87, 0x87, 0x87, 0x87, 0x87, 0x07, 0x05, 0x06, 0x46, 0x46, 0x87, 0x87, 0x87, 0x85, 0x06, 0x85,
	0x06, 0x40, 0x40, 0x85, 0x87, 0x87, 0x83, 0x85, 0x81, 0x87, 0x81, 0x46, 0x46, 0x46, 0x46, 0x46,
	0x87, 0x46, 0x46, 0x07, 0x87, 0x86, 0x42, 0x87, 0x86, 0x42, 0x87, 0x86, 0x42, 0x87, 0x86, 0x42,
	0x87, 0x86, 0x42, 0x87, 0x86, 0x42, 0x87, 0x86, 0x42, 0x87, 0x86, 0x42, 0x87, 0x86, 0x42, 0x02,
	0x06, 0x06, 0x06, 0x87, 0x02, 0x83, 0x42, 0x85, 0x85, 0x42, 0x87, 0x24, 0x06, 0x87, 0x06, 0x06,
	0x85, 0x81, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x85, 0x87, 0x85,
	0x81, 0x85, 0x87, 0x87, 0x85, 0x06, 0x82, 0x82, 0x46, 0x46, 0x46, 0x46, 0x46, 0x46, 0x46, 0x46,
	0x46, 0x42, 0x87, 0x85, 0x46, 0x87, 0x86, 0x42, 0x87, 0x87, 0x87, 0x46, 0x87, 0x86, 0x42, 0x46,
	0x87, 0x86, 0x42, 0x46, 0x06, 0x06,
};
inline constexpr unsigned char eu4_modifier_percent = 0x01, eu4_modifier_good = 0x02, eu4_modifier_neutral = 0x20,
	eu4_modifier_hidden = 0x40;

// A modifier's place in eu4_modifier_order; the rest after them, in the order given.
inline size_t eu4_modifier_rank(std::string_view key) {
	for(size_t i = 0; i < eu4_modifier_order.size(); ++i)
		if(eu4_modifier_order[i] == key) return i;
	return eu4_modifier_order.size();
}

} // namespace extension

namespace extension {
// A modifier's eu4.exe display flags, or nullopt for one eu4.exe makes at load (estate influence and loyalty, ...).
inline std::optional<unsigned char> eu4_modifier_flags_of(std::string_view key) {
	const size_t rank = eu4_modifier_rank(key);
	if(rank >= eu4_modifier_flags.size()) return std::nullopt;
	return eu4_modifier_flags[rank];
}
} // namespace extension
