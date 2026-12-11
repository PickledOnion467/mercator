-- Synthetic base-game defines (a subset of the layout of EU4's common/defines.lua).
NDefines = {

NGame = {
	START_DATE = "1444.11.11",
	END_DATE = "1821.1.2",
	MAX_GOVERNMENT_REFORMS_PER_TIER = 16, -- comment after a value
},

NDiplomacy = {
	INCREASE_TRUST_COST = 10,						-- Cost in favors to increase trust
	NUM_POSSIBLE_RIVALS = 3,						-- the AI keeps at most this many rivals
	AE_COALITION_THRESHOLD = -50,
	INCREASE_TRUST_AMOUNT = 5,
	FABRICATE_CLAIM_COST = 20,
	--[[ a block comment with FABRICATE_CLAIM_COST = 999 inside ]]
	FABRICATE_CLAIM_COST_MODIFIER_PER_CLAIM = 0.25,
	SOME_LIST = { 1, 2, 3 },
	AFTER_LIST = -7.5,
},

NAI = {
	AGGRESSIVENESS = 200,
	DIPLOMATIC_INTEREST_DISTANCE = 150,
	DIPLOMATIC_ACTION_ROYAL_MARRIAGE_ACCEPTANCE_MULT = 2.0,
	DIPLOMATIC_ACTION_ROYAL_MARRIAGE_NO_POWER_COST_RELATION_MULT = 0.25,
},

}
