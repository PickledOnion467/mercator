# EU4 AI wanted-province score prototype

Python model of eu4.exe's `FUN_140187c00` (the AI's per-province conquest score), fitted against the saves' `ai = { conquer_prov = { id value } }` lists before porting it to C++. See docs/EU4_DECOMPILED_RULES.md (CalcObjectives).

1. Run Mercator once with `MERCATOR_MAP_DUMP=map.txt` (province areas, regions, trade nodes, coastal/HRE/water flags, neighbours).
2. From the save-games folder: `python wpdata.py England1444_11_13.eu4 map.txt wp1444.json` (provinces, countries, AI personalities, conquer_prov).
3. `python wpmodel.py wp1444.json` scores every listed (country, province) pair and counts exact matches. Unidentified predicates are options in `opts`.

Mission term: `python wpmis.py wp1444.json mis1444.json` (needs the save; collects each AI's mission-target provinces), then `python wpmodel.py wp1444.json mis1444.json`.

Status: 1,952 of 5,507 entries exact (with sea adjacency enabling the coastal term; 1,898 before; 285 before the mission term). Known gaps: the tail's (score - 50000) / 10 step (the 1,698 entries of value 1), the religion-count and trade terms, HRE, owner and truce terms.
