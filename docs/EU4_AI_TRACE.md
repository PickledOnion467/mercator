# EU4 AI in eu4.exe: trace notes

Working notes for porting EU4's AI into Mercator. Everything here comes from the Ghidra project. Addresses are eu4.exe's; fixed-point values are × 1000.

## Structure

The AI is a `CAIKing` (ai_king.cpp, `CAIKing::Start()`) with ministers. Each minister has its own source file, and asserts give the paths:

| Source file | Role (from the name and the defines it reads) |
|---|---|
| ai.cpp | AI entry points (`FUN_1400a00e0`, `FUN_1400a3620`, `FUN_1400a44f0`, `FUN_1400be370`) |
| ai_king.cpp | the per-country AI: agents, exploration, army splinters |
| ai_economy.cpp | budget (below) |
| ai_financial.cpp | loans and spending (`FUN_1401b8340` … `FUN_1401bd6c0`) |
| ai_army.cpp, ai_army_database.cpp, ai_admiral.cpp | land and naval war |
| ai_recruit.cpp | recruiting |
| ai_foreignminister.cpp | diplomacy |
| ai_strategy.cpp | strategy (wanted provinces, rivals …) |
| ai_religion.cpp, ai_personality.cpp, ai_minister.cpp | — |

The defines are in `common/defines.lua` under `NAI` (e.g. `ARMY_BUDGET_FRACTION` 0.6, `NAVY_BUDGET_FRACTION` 0.3, `ADVISOR_BUDGET_FRACTION_MIN` / `_MAX` 0.15 / 0.35, `BUDGETING_ADJUSTMENT_STEP` 0.5).

## Budget (ai_economy.cpp, 0x14011f780 – 0x140128600)

Each budget post is built by its own function. Each function fills a record and passes it to `FUN_140123a20`. The record holds:
- the post's type;
- a minimum share and a maximum share of income;
- priorities.

The functions:
- **Army** (`FUN_14011f780`, type 4): `ARMY_BUDGET_FRACTION` (0x14233d990) × a base taken from the AI personality (+0x184 of `FUN_1403d79f0`, else 0x14233d9a8, kept between 0x14233d9a0 and 0x14233d99c). Then:
  - at war: × 0x14233d994, with 0x14233d998 added;
  - at peace: divided by the product of the ruler personalities' `building_budget_multiplier` (+0x4a4 of each entry of the list at +0x1280 → +0x80; at least 1), × 0x14233d988 or, for `ai_militarist`, × 0x14233d98c (see "Militarising and the army cap" below);
  - the half-budget minimum is capped at 0.5 (0.75 in some state);
  - the priority grows with the army's size against the force limit (`FUN_140347b60`) and with the maintenance cost (`FUN_14034a7f0`, its ten parts summed into country +0x440).
- **Navy** (`FUN_1401200a0`): `NAVY_BUDGET_FRACTION` (0x14233d984), built the same way.
- **Advisors** (`FUN_1401206a0`): `ADVISOR_BUDGET_FRACTION_MIN` / `_MAX` (`_MERITOCRACY` variants when meritocracy is used).
- **Other posts** (`FUN_140120d60`, `FUN_140121220` … `FUN_140122790`): forts, state maintenance, corruption, colonies and the rest (defines 0x14233d92c – 0x14233d964).
  Named 2026-12-09 from their defines: `FUN_140121220` corruption (`CORRUPTION_BUDGET_FRACTION`, `CORRUPTION_COST`, `DEBASE_ADDED_CORRUPTION`), `FUN_140121dc0` state maintenance (`STATE_MAINTENANCE_BUDGET_FRACTION`, `EDICTS_COST_INCREASE`), `FUN_140122180` colonies (`COLONY_BUDGET_FRACTION`, `COLONIAL_MAINTENANCE_FACTOR`, `ai_colonialist`). No post is for buildings or development: they come out of what the posts leave (type 1, the savings). The spender of those savings is not found yet; Mercator's AI never spends them, which is why its treasuries reach 6–12x the EU4 study's (compare_systems.py).
- **Adjustment** (`FUN_140123ae0`, `FUN_140123f70`): `BUDGETING_ADJUSTMENT_STEP` moves each post's spending up or down on surplus or deficit.
- **Stealing** (`FUN_140124c30` … `FUN_140128420`): `BUDGET_STEAL_THRESHOLD` moves budget to a post whose priority is that many times higher.

**Why it matters for parity.** In the 1445 save, the AI's army and fleet upkeep is half of full maintenance (Mercator's is 2× the save), and its advisor spending is set by this budget.

### Allocation (`FUN_140123ae0` surplus, `FUN_140123f70` deficit)

**Spending.** The country's current spending per post is an int array at country +0x430, indexed by post type. The army post (type 4) is at +0x440, where `FUN_14011f780` also writes the army's full maintenance.

**Post record.** Six ints:
- [0] type;
- [1] minimum;
- [2] a fixed step (0: free);
- [3] maximum, the target;
- [4] priority;
- [5] the highest priority seen.

**Surplus (`FUN_140123ae0`).**
- The posts are sorted by priority (`FUN_140125080` / `FUN_1401251d0`). A copy is sorted the other way (`FUN_140124c30` / `FUN_140124f70`) to find posts to take from.
- Walking down by priority, while surplus is left, each post below its maximum gets:
  - type 1: all of the gap it can take;
  - otherwise: at most `BUDGETING_ADJUSTMENT_STEP` × the first post's maximum, and not more than the gap.
- A post with a fixed step gets the step only when the step fits.
- **Stealing.** Spending above a low post's minimum counts as available. It is released from posts whose priority × `BUDGET_STEAL_THRESHOLD` (10) is still below the post being funded.

**Deficit (`FUN_140123f70`).** The posts are sorted (`FUN_1401252d0`), and each post above its minimum is cut by the same step until the deficit is covered.

**The driver (`FUN_140122790`).** Runs per AI country, skipping rebels and countries without an AI (+0x3d0).
- **Available income.** The income table (+0x770) without its one-off entries (indices 9–11, 13, 14 and the mask 0x27200). Less three entries of the expense table `FUN_14036a540`: 6, loan interest (amount × interest / 100 / 12 per loan, the list at +0xde8); 9 (+0x810) and 11 (+0x814), not identified. The table's other entries: 0 advisor salaries, 1 a slider (+0xe14) × `FUN_14034b7a0`, 2 `FUN_14034c660` (+0xedc), 3 +0x7dc, 4 army upkeep (`FUN_14034a7f0`'s 15 parts), 5 navy upkeep (`FUN_14034b180`), 7 +0x7c8, 8 +0x7cc (the type-6 post's minimum). At least 0.
- **Posts, in order.** Each is built from that income, and its spending at +0x430[type] is clamped to its [minimum, maximum]:
  - army `FUN_14011f780`;
  - navy `FUN_1401200a0`;
  - advisors `FUN_1401206a0`;
  - `FUN_140120d60`;
  - type 3, only with colonies or colonists (+0xabc): minimum from +0x7e4, maximum `DAT_14233d954` × income, priority 10000 / (1 + loans +0xdf8);
  - `FUN_140121220`;
  - `FUN_140121dc0`;
  - type 1 (the sliders' savings, `FUN_140121f70`);
  - type 6: minimum +0x7cc, maximum `DAT_14233d938` × income, priority from the largest value of type 0x2a25 in a list × `DAT_14233d934` / (loans + 1);
  - `FUN_140122180`.
- **Allocation.** With S the summed post spending, the surplus (income − S) goes to `FUN_140123ae0`. If the spending is still above income, the excess is cut by `FUN_140123f70`. `FUN_140123190` then applies the result.
- **Spending persists** month to month at +0x430, so a post grows by steps (BUDGETING_ADJUSTMENT_STEP) while there is surplus.

**The forts post (`FUN_140120d60`, type 7).**
- **Fraction:** FORT_BUDGET_FRACTION (0.3), at most 1. It is × FORT_FRACTION_MILITARIZE (1.33) when militarising (`FUN_14011f1a0`); otherwise × FORT_FRACTION_MILITARIST (1.25) / _CAPITALIST (0.8) by personality, unless `FUN_14011f650` holds.
- **Record:**
  - minimum: min(spending +0x7dc, fraction × income / 2);
  - maximum: fraction × income;
  - step: `FUN_1403eafc0` × +0x2020.
- **Priority:** (1 + spending / max). It is × MILITARISE_FORT_BUDGET_FACTOR (1.5) when militarising, × 2 at war (+0x289b) or with `FUN_140359f20` ≥ 0.8, and × (1 + the list at +0x1fb0's size / 2). It is stored twice (priority and highest).

**The other posts, from the defines they read:**
- 3 missionaries: MISSIONARY_FRACTION 0.15.
- 6 subsidies: SUBSIDY_MAX_BUDGET_FRACTION 0.05, SUBSIDY_DESIRE_TO_PRIORITY_RATIO 0.05.
- Colonies (`FUN_140121220`): COLONY_BUDGET_FRACTION 0.4, COLONIAL_MAINTENANCE_FACTOR 8.
- `FUN_140121dc0`: STATE_MAINTENANCE_BUDGET_FRACTION 0.15 / CORRUPTION_BUDGET_FRACTION 0.25.
- Savings (`FUN_140122180`): BASE_SAVINGS_PRIORITY 0.5 (wartime 0), LOAN_REPAYMENT_SAVINGS_PRIORITY 1 per loan (wartime 0.5).

**State maintenance (`FUN_140121dc0`, traced).**
- Minimum: Σ over the states (+0x24b0) of `FUN_140abd650(state, 1)`.
- Maximum: min(Σ `FUN_140abd650(state, 0)` × (1 + `DAT_14233db10`), STATE_MAINTENANCE_BUDGET_FRACTION (0.15) × income).
- Priority: 1 (both fields) at peace with a non-negative balance (+0xba0 − +0xba4) and no loans; 0 otherwise.
- Spending is taken from +0x7c4 (expense 17) into +0x454.

**Colonies (`FUN_140122180`, partly).**
- Priority: 10000 / (colonists +0xdf8 + 1), when the country has free colonist slots in its colony list and at most 5 loans. × 2 with a personality flag (+0x145); × 2 for `ai_colonialist`.
- Maximum: COLONY_BUDGET_FRACTION (0.4) × the income from `FUN_14011f0e0`. × 1.5 with the flag. Plus +0x78c when the flag holds and there are no loans.
- COLONIAL_MAINTENANCE_FACTOR × 3 / 12 enters a per-colony term. A factor of 0.5 (1 for `ai_colonialist`) shrinks by 0.2 per loan.
- The rest is not traced.

**Corruption (`FUN_140121220`).** Its maximum is CORRUPTION_BUDGET_FRACTION (0.25) × income. Its spending comes from +0x828 (the anti-corruption expense) into +0x450. Mercator has no anti-corruption spending, so the post holds nothing there.

**The army post (`FUN_14011f780`), traced.**
- f = ARMY_BUDGET_FRACTION (0.6) × the military focus (personality +0x184, 0–1.5, default 1).
  - At peace: divided by the loans' interest factors, × ARMY_FRACTION_PEACEFUL (0.9) when `FUN_14011f650`, else × ARMY_FRACTION_MILITARIST (1.25) for `ai_militarist`.
  - At war: × ARMY_FRACTION_MILITARIZE (1.5), + FORT_FRACTION_MILITARIZE.
  - f is held to 0–1.
- Record: maximum f × income; minimum min(f / 2, 0.5, or 0.75 when militarising) × income.
- Spending: full maintenance (`FUN_14034a7f0` with slider 1), written to +0x440.
- Priority: base (1000 at peace, 500 peaceful, 2000–3000 at war) × (1 + spending / max) × max(1, (1.5 − regiments / force limit) × 2).
  - / OVER_FORCELIMIT_AVOIDANCE_FACTOR (10) over the force limit;
  - × 1.2 at war or with `FUN_140359f20` ≥ 0.8, × 1.4 more with `FUN_1403b4a60`;
  - / 3 unless militarising.
  - About 0.5 at peace, far below the advisor post's 10–20.
- Tried: holding the posts within their ranges in the advisor budget (the army reserving at least f / 2 of income). The 1445 advisor match fell from 643 to 640, so it was not kept.

**Savings (`FUN_140121f70`, type 1).**
- Priority: BASE_SAVINGS_PRIORITY (0.5) + LOAN_REPAYMENT_SAVINGS_PRIORITY (1) × loans. At war: _WARTIME (0) + 0.5 × loans.
- Maximum: the treasury (+0xba0).
- Spending (+0x434): +0x7c0 + the monthly balance (+0xba0 − +0xba4). With a priority of 0 or less, it is the savings from the sliders (full minus current army and navy maintenance).
- Correction: +0xdf8, read above as colonists, is the loan count. It is the multiplier of LOAN_REPAYMENT_SAVINGS_PRIORITY.

**What the allocation amounts to.**
- The advisor post's priority ((1 + value / 10) × 10, about 10–20) is above every other post: army about 0.5 at peace, forts 1–2, state maintenance 1, savings 0.5 + 1 per loan. Only colonies (10000 / (loans + 1) when colonising) are higher.
- So the surplus (available income − the posts' spending) goes to advisors first, up to ADVISOR_BUDGET_FRACTION_MAX. It grows by at most BUDGETING_ADJUSTMENT_STEP × that maximum a month from its spending (persistent at +0x430).
- Mercator's approximation (B = the surplus after interest, full army and navy maintenance, forts and state, between 0.15 and 0.35 of income) is that rule; the monthly step and the persistent spending are ported (`preview_country::advisor_budget`). The remaining advisor mismatch follows the income: Denmark earns 9.31 in Mercator against the save's 11.16, which is the economy, not the AI.
**The navy post (`FUN_1401200a0`, type 5), traced.**
- f = NAVY_BUDGET_FRACTION (0.3) / the loans' interest factors × the military focus. × NAVY_FRACTION_PEACEFUL (1.25) when `FUN_14011f650`, else × NAVY_FRACTION_CAPITALIST (1.25) for `ai_capitalist`. At most 1.
- f × min(1, coastal provinces (+0x1c74) / 5), and 0 without a port (`FUN_14036d0b0`).
- Maximum: f × income. When the ships (`FUN_140d722c0`) reach the naval force limit, it is lowered to the full naval maintenance (`FUN_14034b180` at slider 1).
- Minimum: maximum / 3. Spending: the full naval maintenance (+0x444). Priority: `FUN_140120480`, twice.
- Not traced line by line: the navy post (`FUN_1401200a0`, NAVY_BUDGET_FRACTION 0.3, built like the army's).

**Not ported.** Mercator's advisor budget B stays an approximation: the surplus after loan interest and army (at full, wartime maintenance, as ARMY_BUDGET_FRACTION's comment and `FUN_14011f780` have it), navy (likewise), fort and state upkeep, between 0.15 and 0.35 of income. A port needs the remaining posts (`FUN_140120d60`, `FUN_140121220`, `FUN_140121dc0`, `FUN_140122180`), `FUN_14036a540`'s expenses, and the persistent per-post spending.

**The maintenance sliders do not come from the budget.** The budget's type-1 post (`FUN_140121f70`) only reads the sliders, to price the savings.

## Maintenance sliders (ai.cpp `FUN_1400b5700`, ported)

**Where they run.** `FUN_1400b0fa0` runs the decision on each AI tick. It sends the set-maintenance command (`FUN_14034cd10`, command vtable 0x141c8dc00), and `FUN_1405d9880` (economicalcommands.cpp:717) copies land and naval into country +0xe0c / +0xe10. Upkeep is × (0.5 + slider / 2): the 1445 save has expense / full upkeep 0.5 at slider 0, 0.75 at 0.5 and 1.0 at 1.

**The decision.**
- **1.0 / 1.0** when:
  - at war (+0x289b); or
  - the threat count (`FUN_140359e20`: country +0x1988, plus the overlord's for some subjects) is above 0; or
  - a flagged condition holds (+0x5f3 with `FUN_14018e510`); or
  - the date at country +0x2728 is later than today.
- **0.5 / 0.5** when:
  - the country's armies average under 0.9 regiment strength (`FUN_140d73790`); or
  - a small country (under 5 provinces) has no loans, with the treasury condition +0xbb0 ≥ +0x5e8.
- **Otherwise, land:** 0.5 with rebels (+0x198c) or a foreign army about; else 0 (`0x141c32df0`), or 0.1 (`0x141c32de8`) in one army case.
- **Otherwise, naval:** 0.5 when +0xde0 > 0; 0 without a navy; else 1.0 (`0x141c32de4`) or 0.1, depending on ships and treasury.
- **Separate commands.** When +0xe14 or +0xedc is below 1000, the AI also sets those to 1.0.

**The two 1.0 conditions, traced.**
- **Threat count (country +0x1988).** It is set in the country refresh (`FUN_14093fe30` zeroes it, `FUN_14093f570` refills it). It sums, over the owned provinces, `FUN_1409423f0` of the province's units (+0x350): the strength of rebel armies there (owner = the rebel tag, `DAT_14233d8a4`), regiments × average strength. +0x1994 counts the provinces with any. The starting army adds `STARTING_ARMY_SIZE_REBEL_THREAT` × this count, and `FUN_1400b0890` compares 5 × it with the AI's army. Mercator has no rebel armies, so it is 0 there.
- **Date (country +0x2728).** "Preparing for war until": the prepare-for-war action (`FUN_1402a9b60`) sets it to today + `PREPARE_FOR_WAR_MONTHS`, with the target at +0x272c, and costs `PREPARE_FOR_WAR_COST` opinion. `FUN_1403e1b20` tests it. An AI preparing a war keeps full maintenance. This belongs to the AI's war planning, which is not ported.

**In the 1445 save.** 610 of 665 countries are at 0 / 0, 24 at 1 / 1, 20 at 0.5 / 0 and 7 at 0.1 / 0.

**Mercator (`preview_ai_maintenance`, run from `preview_advance_ai` each month).** It ports war → 1 / 1, armies under 0.9 strength → 0.5 / 0.5, and otherwise 0 / 0. The threat count, the +0x2728 date, the rebel and foreign-army cases and the 0.1 variants are not modelled. Against the 1445 save, scaling the start's army upkeep by the ported slider brings army upkeep within 2% for 445 of 665 countries (6 at slider 1), and fleets for 395 (386).

**Advisor hiring against the saves (2026-12-02).**
- **The hire is a budget request paid from the country's fund +0x404.** `FUN_14011dc00` passes it to the queue `FUN_14011ee10` as the allowance. Recruiting's land purchases use +0x408. No writer of these funds has been found (see Recruiting).
- **Buildings share that fund (2026-12-05).** `FUN_14011dc00` gathers the requests of `FUN_14011a4f0` (a building per province in the list at +0x1338, every 20th day by country index: cost the building's price, desire from +0x404 x 0x14233fd24 / price plus two province terms) with the advisor hire, then `FUN_14011ee10` pays them by desire from the one allowance +0x404 and drops the rest once one does not fit. Who hires therefore also depends on the building requests ahead of it.
- **Against the 1445 save (comparison mode, run GI).** 67 countries hire differently; none of them is within 1 ducat on treasury. 24 small countries (income 1.3-4.7 a month, little army upkeep) hire one skill-1 advisor where the save hires none, at an advisor budget of 1.26-1.66 just above the 1.256 a hire needs; the save's countries at the same income and surplus split both ways (Sambas 6.96 a month, surplus 0.68 of income, does not hire; Frisia 6.99, 0.69, does). Not ported: it needs the fund.
- **1444 save, two days in.** 58 countries have hired. The lowest incomes among them are 5.71 (Ava) and 6.32 (Delhi); below 4, one country in 94 has (Ashikaga, 2.79). A skill-1 advisor's salary is 1.005, so the first hire needs about salary × 1.25 ≤ 0.2 × income.
- **1445 save.** 69 hirers, none below 4.38 of income. Advisor salaries reach 0.29–0.37 of income (Brabant, Holland, Genoa, Transoxiana).
- **Mercator** (budget 0.15–0.35 × income, monthly step 0.175 × income) has 89 hirers. 23 of them have 3.5–6.6 of income; EU4 has none below 4.4.
- **Tried, not kept.** A 0.05 × income step gave 76 hirers but too little spending: Bohemia 13 against 41, salaries 168 against 293. A 0.1 step gave 88 hirers. The budget evidently depends on more than income (the posts' allocation, `FUN_140122790`).

## Advisor budget post (`FUN_1401206a0`, type 0)

- **Range.** Minimum `ADVISOR_BUDGET_FRACTION_MIN` (0.15) × available income; maximum `ADVISOR_BUDGET_FRACTION_MAX` (0.35) ×. Governments with meritocracy (`FUN_1407ac710`) use the `_MERITOCRACY` pair (0.25 / 0.5).
- **Current spending.** The advisor salaries (country +0x7bc), written into +0x430. With fewer than `FIRE_ADVISOR_LOAN_REQUIREMENT` (5) loans (the list at +0xde8), the spending is kept inside the range. With 5 or more, unless the personality test `FUN_14018f1e0` holds, the post is cut to about 0.5 × the minimum fraction.
- **Step** (the post's fixed step). The cheapest affordable next advisor:
  - the minimum, over the advisor pool (game +0x1c30), of `FUN_1401ac650`'s cost;
  - for the three hired advisors (+0x14e0 …), the extra cost of promoting one (a skill level up);
  - × (`ADVISOR_BUDGET_THRESHOLD` + 0.01), less the current spending.
- **Priority.**
  - Up: from `FUN_14011a8d0`, the value of a hire, as (1 + value / 10) × 10 (20 with meritocracy).
  - Down: from `FUN_14011acf0`, as (1 − value / 10) × 50 (100 with meritocracy).
  - Both are divided by (1 + 0.25 × loans).
- **The hire itself (`FUN_14011b2e0`).** Run on the days when the country id mod 10 differs from the day mod 10.
  - S is the hired advisors' salaries; B is the advisor post's spending (+0x430).
  - **Fire:** when S > B × `ADVISOR_BUDGET_THRESHOLD` (1.25), it fires the advisor `FUN_14011acf0` picks (command vtable 0x141c43e58).
  - **Hire or promote:** when S < B / 1.25, it takes `FUN_14011a8d0`'s best option, type 0 a hire from the pool or type 1 a promotion. The option must fit (S + its salary, or the salary rise, ≤ B / 1.25), and its price (`FUN_1401ac4c0` for a hire, `FUN_1401ad2d0` for a promotion) must be below the treasury (+0xbb0). It is then requested (`FUN_14011eda0`) with desire = country +0x404 × the option's value × `RECRUIT_ADVISOR_BASE_AI_DESIRE` (10) / price. Savers (`FUN_14018f1e0`) put in a save-up request instead.
- **In the 1445 save.** Only 69 of 666 countries spend on advisors (median 21% of income). Mercator, which has no AI hiring, already matches the other 597.
- **The value of an option (`FUN_140116b40`).** Hires are type 0 and promotions type 1; `FUN_14011a8d0` takes the highest value, and ties go to the later option. In thousandths, for skill s' in category t:
  - r × ai_will_do, with r = 1 − (rand % 200) / 1000 and the advisor type's `ai_will_do` block;
  - \+ (s' − the hired skill in t) × w[t]. w is 2 (5 with meritocracy, `FUN_1407ac710`), − the ruler's skill there / MONARCH_MAX_SKILL (6). Adm gets +0.1 and mil +0.25, with mil +0.25 more at war;
  - \+ 1 − (salary − S_last) / B. eu4.exe stores each hired seat's salary at the candidate's category, so S_last is the last hired seat's salary;
  - − price / max(1, 12 × income). Income is the income table without its one-off entries (`FUN_14033cef0`).
  - **Price.** A hire costs salary × max(1, (80 − years since the advisor's date) / 5) (`FUN_1401ac4c0`). A promotion costs PROMOTE_COST_MONTHS_ADVISOR_SALARY (60) × its present salary.
- **Options dropped:**
  - skill not above the hired one's;
  - salary above B;
  - with a seat still empty and skill above 1, salary above B / 2;
  - a hire whose price is not below the treasury;
  - a promotion: without Cradle of Civilization, at MAXIMUM_ADVISOR_SKILL (5), below ADVISOR_MIN_SKILL_RELUCTANT_FIRE (3), older than ADVISOR_PROMOTION_AGE_CUTOFF (40, counted as 30 + years since its date), or of a culture not accepted.
- **Mercator (`preview_ai_advisors`).** It ports the value and the checks above, for both hires and promotions. Approximations:
  - B is the surplus after army, navy, fort and state upkeep, kept between 0.15 and 0.35 of income (the allocation is not ported);
  - up to three changes a month, where eu4.exe runs the hire on 9 days in 10;
  - firing (`FUN_14011acf0`, ported): of the advisors hired at least a year ago (+0x56 + 1 year, with a flag at +0x5b taken as set), the one with the lowest r × ai_will_do + 1 − salary / B; none if all are newer;
  - r comes from a hash.
- **Against the 1445 save** (`MERCATOR_ESTATE_DRIFT=2`, pools filled, the save's DLCs):
  - 642 of 664 countries are right on having advisors or not;
  - 63 of the save's 69 hiring countries hire, and 16 others do;
  - of the 132 advisors those 63 countries have in the save, 89 match in category.
  - Types rarely match (20), since the pools are random.
  - Before this change: 632 of 664; 37 of the 69, and 40 of 89 in category.

**Budget status.** Traced in part (the army, advisor and type-1 posts, and allocation); not ported.

## Estate privileges (ai.cpp `FUN_1400a00e0`)

**When it runs.** On the country's day of a 64-day cycle (days since year 0 mod 64 = country id mod 64), and on the days after while its flag (+0x3a) is set. Only countries with provinces.
- Days since year 0: the date's hours less 43800000, / 24 (FUN_1400cfd70 year x 365 + FUN_1400cfe10 day of year).
- The cycle day sets the flag. A pass that grants nothing, revokes nothing and finds no interaction above
  ESTATE_INTERACTION_THRESHOLD (DAT_14233db24) clears it. One that does leaves it set, so the country runs again the
  next day. Each pass makes at most one grant and one revoke.
- The flag is taken to start set (inferred, not traced). By 1444.11.15 nearly every AI in the saves holds three
  privileges granted on consecutive days, which a pass every 64 days could not give.
- Mercator (`preview_ai_estate_pass`, daily, 2026-12-15) replaces the monthly six-round privilege pass and the daily
  interactions. Against France1445_02_02 at 83 days, privileges and land seizures are unchanged (1682 privileges
  matched; seizures 493 of 495). Countries close to the save: stability 503 -> 517, legitimacy 586 -> 588, treasury
  363 -> 356, prestige 554 -> 545. 1100 days took 84.7 s before and 71.1 s after.

**Granting.**
- For each estate (country +0x21b0, stride 0xa8) and each privilege of its type (estate type +0x528), the privilege's conditions are tested (+0x590, vtable +0x30).
- `FUN_14009b330` must hold:
  - the estate is below `min(ESTATE_MAX_PRIVILEGES` (6), the slot count `FUN_14071e9b0`)`;
  - a privilege with influence keeps the estate's influence (`FUN_14071a520`) + its influence below `ESTATE_MAX_WANTED_INFLUENCE` (73);
  - a privilege with land share keeps the estate below 73 and leaves at least `ESTATE_MIN_WANTED_CROWNLAND` (33) crownland.
- The can-grant check `FUN_14071edf0` must hold.
- **Score:** the privilege's `ai_will_do` (`FUN_14072d150`, the factor through its modifiers) × the weight `FUN_14009b410`, minus `ESTATE_PRIVILEGE_LAST_PENALTY` (3) when it would take the last slot.
- The best score above `ESTATE_PRIVILEGE_GRANT_THRESHOLD` (9.99) is granted (command vtable 0x141c38d50).

**Revoking.** A held privilege is scored by its `ai_will_do` × the same weight (`FUN_14009b410`), minus the last-slot penalty when the estate's slots are full.
- It may be revoked (`FUN_14071f430`) when held, when the estate's loyalty (+0x18) is at least its influence (clamped to 0–100; skipped with `allow_free_estate_privilege_revocation`, modifier 0x1e3), when the date stored at the grant (grant + `cooldown_years`) has passed, and when `can_revoke` holds (`FUN_14072ce60`).
- The revoke (command vtable 0x141c38df8) changes the estate's loyalty by `ESTATE_DROP_LOYALTY_IF_LOST_PRIVILEDGE` (−0.2) + `loyalty_change_on_revoked` (modifier 0x205, `FUN_14037da20`).
- The revoke is skipped when it is the privilege just granted.

The lowest-scoring privilege that may be revoked is taken. The lowest below `ESTATE_PRIVILEGE_REVOKE_THRESHOLD` (5.01) that may be revoked (`FUN_14071f430`) is revoked. Interactions follow in the same function: the one whose score (`FUN_140727e60`, list `FUN_140728430`) beats `ESTATE_INTERACTION_THRESHOLD` (49.9) is taken, which gives the saves' `recent_land_seizure` flags.

**Weight (`FUN_14009b410`).** The privilege's fields are at +0x850 loyalty, +0x854 influence, +0x858 land share, and +0x85c, added only when a game flag (game +0x2420 +0xe8) is set. The weight is:
- 1 + 2 × loyalty − influence − 2 × land share / 100 (+ 2 × the +0x85c value / 100 with the flag);
- + 5 × the privilege's `country_admin_power`, `country_diplomatic_power` and `country_military_power` (modifiers 0x124 – 0x126), each × the need for that power / 100.

**Needs (`FUN_1400ab1a0`).** Per power, (10 − the ruler's skill), plus:
- 1 + the missing ideas of each unfinished idea group of that category;
- +1 admin for `ai_militarist` / `ai_colonialist`, +1 diplomatic for `ai_diplomat` / `ai_capitalist`;
- − the months to the next technology (weighted by the stored power / its cost) / 5;
- military + 2 when that is negative;
- + the power-cost balance (`FUN_1401818f0`), rounded.

**In the saves.** By 1444.11.15 nearly every AI has granted `estate_church_clerical_oversight`, `estate_nobles_right_of_counsel` and `estate_burghers_free_enterprise` (days 1–4: their `ai_will_do` factor 10 × a weight above 1 passes 9.99).

**Mercator (ported).**
- **Definitions (`catalog.privilege_defs`).** Loaded from common/estate_privileges.
- **Granting (`preview_grant_privilege`).**
  - The estate's influence rises by 100 × `influence`.
  - Land moves from the crown to the estate by `land_share`.
  - `benefits`, `penalties` and `max_absolutism` apply as country modifiers.
  - `on_granted` runs.
  - Held privileges add 100 × `loyalty` to the estate's loyalty equilibrium.
- **The AI (`preview_ai_privileges`).** Runs from `preview_advance_ai` each month and grants until nothing scores above 9.99. It uses the score, weight, slot and influence / crownland checks above.
- **Revoking (`preview_revoke_privilege`, ported).** The grant is undone, `on_revoked` runs and the estate loses 20 loyalty. Against the 1445 save it changes nothing, since the save has no revocations in its first months.
- **Open: Makuria and Nubia take `estate_nobles_nobility_primacy` where the save has `estate_church_religious_state`.** The two compete for the same crown land.
  - Makuria's needs are admin 4.02 against military 5.05 (ruler 4/5/3). The AI personality's +1 admin (militarist or colonialist; drawn at random at the start, and not drawn in the drift runner) would tip it.
  - Nubia had no ruler skills (0/0/0). Rulers the scenario leaves at 0/0/0 now take the history's last monarch (93 countries → 13), and with that privileges are exact for 647 of 665; two countries remain on each side of this choice.
  - Nubia has no ruler skills in Mercator (0/0/0).
- **Monarch power term (ported, `preview_ai_power_needs` / `preview_privilege_weight`).** The needs, with the AI personality's +1 (the peer session's `ai_personality`), without the power-cost balance (`FUN_1401818f0`). It only decides between the land privileges that give power (they need 43% crown land), so the 1445 match is unchanged.
- **Not ported:**
  - slot modifiers;
  - conditional, land-ownership and scaled modifiers;
  - the 64-day schedule.
- **Against the 1445 save** (`MERCATOR_ESTATE_DRIFT=1`, with the save's DLCs via `MERCATOR_DLCS`): each country's privileges match exactly for 645 of 665 (594 before two trigger fixes).
  - `has_government_attribute` now also reads the reforms' flags (`heir`, `monarchy` …): `estate_church_heir_shrine`'s is_valid needs `heir`, and 43 Fetishist countries hold it.
  - Inside `calc_true_if`, an `all_<country scope>` counts each country it matches: `estate_nobles_strong_duchies` needs two or more vassals, marches or unions, and 13 countries hold it.
  - The 73 cap for a land-share privilege is on the estate's influence, not its land (`FUN_14009b330`).
  - Still missing: `estate_church_religious_state` in 8 countries. It needs 43% crown land, and the save's start shares (e.g. MAK: nobles 36.666, burghers 18.334, crown 45) don't follow Mercator's start distribution (nobles 40, burghers 20, crown 40). The start's land rule is not fully traced.
    - `FUN_14040e450` is the per-development step: t' = (t × D + s × d) / (D + d), with s = influence / (ESTATE_START_CROWNLAND_INFLUENCE (10) + all influences).
    - `FUN_14040da10` ("DistributeDevelopmentToEstates") runs it for each estate with the country's pending development (+0x9990, from `FUN_140758430`). It applies ESTATE_MIN_DISTRIBUTED_CROWNLAND (30) only while the country's development (+0xe1c) is 0.
    - In the save, KNI, WAD and KNG (crown 40, the same influences as Makuria) take no land privilege. That is consistent with the grant check crown − land share ≥ 33 and the land coming all from the crown.
    - So Makuria and the others must have started at 45 (estates × 11/12), not 40.
    - Tried and dropped: taking half from the crown and half from the other estates. It fits 5 of the save's 11 land grants from Mercator's start, but it lets KNI, WAD and KNG grant too.
- **DLCs matter.** With every installed DLC (an empty game.log), Emperor's `estate_nobles_supremacy_over_crown` and others are granted too, and the match falls to 132.

## Crown land interactions (ported)

- **Score.** `FUN_140727e60` is the interaction's `ai_will_do`: its factor × the factors of its holding modifiers.
- **Availability (`FUN_1404128b0`).** The interaction's trigger must hold, and `cooldown_months` × (1 + modifier 0x206) must have passed since its last use (country +0x21f0). An interaction never used is available.
- **Choice.** The best score above `ESTATE_INTERACTION_THRESHOLD` (49.9) is carried out.
- **Mercator** (`preview_ai_crown_land_interactions`, after the privilege grants each month). Loads `sale_of_titles`, `summon_the_diet` and `seize_land` from common/estate_crown_land. The cooldown modifier (estate_interaction_cooldown_modifier) is applied. Not here: the random seeds.
- **Against the 1445 save** (`MERCATOR_ESTATE_DRIFT=2`, the save's DLCs). No AI seizes land in the first months, and the save shows no seizure either: its 16 estates below 22 loyalty are single estates, not a whole country's. Estates within 1 loyalty: 1340 of 1556 (1247 with drift alone, before privileges).

- **Seizing land works now** (with three fixes):
  - `hidden_trigger` is evaluated (seize_land's trigger was undecided without it);
  - parameterised scripted effects run (`take_estate_land_share_massive = { estate = all }`);
  - `change_estate_land_share` with `estate = all` takes the share from the estates in proportion and gives it to the crown, and a single estate's change also moves the crown.
- The interactions also run before the month's privilege grants, since the game's daily pass seizes on 1444.11.12, before later grants.
- **1445 save:** estate land within 0.5 for 455 of 520 countries (24 before); privileges exact 646 of 665.

## Merchants (ai_financial.cpp, ported)

See also docs/EU4_AI_MERCHANTS.md (notes from the peer session that traced the same functions).

**Cadence.** `FUN_1401b82b0` runs the merchant AI (`FUN_1401bc1e0`) every `rand % 15 + 10` days (param +0x20).

**Gates (`FUN_1401bc1e0`).** It returns early:
- unless country +0x2440 +0x79 is set;
- with a pending merchant agent (+0x1758);
- in some game states (`FUN_1409d45a0`);
- without provinces;
- without the +0x400 / +0x459 flags.
- while one of its merchants is still travelling (record +0x18 = 1; 0 = free, 2 = placed).

**Country-node entry (0xc0 bytes).**
- +0x28 is the power.
- +0xac is steering (save `type=1`).
- +0xad is the home node (`has_capital`).
- +0xae means a merchant is there (`has_trader`).

**Re-steering.** The first part of `FUN_1401bc1e0` re-scores each steering merchant's outgoing links:
- The base is (power share × 1000 + 100).
- × 100 towards home; otherwise × 10 towards its collecting merchant.
- × 2 where it has the most power.
- × 2 where it has a merchant; otherwise × 1.5 when the target has a single exit.
- Halved towards some nodes when it has 10+ light ships (`FUN_140d72920`, unit type 4).

**Node value (`FUN_1401bd6c0`).** Defines: TRADE_MERCHANT_PRESENT 0.1, MERCHANT_MAX_POWER_BONUS 2, TRADE_ADDED_VALUE_MODIFER 0.05, TRADE_NON_CAPITAL_OFFICE -0.5. Constants: 1000 fixed point, 0.5, 5, 0.75, 1.5, 0.2. V is the node's value; P is the country's power.
- **Home:** V × 0.1 × (5 when inland or with fewer than 20 light ships, 2 below 40, 1 below 60, else 0.5).
- **Collecting** (at home, where its merchant collects, or when no node it collects in lies downstream): V × P / total. Away from home, also × (1.5 − (−0.5 + reduced_trade_penalty_on_non_main_tradenode)).
- **Steering:**
  - Needs an exit to home or to a node with a merchant, or to a node with a single exit leading on to one. Worth 0 with a single exit when it has power there.
  - Start from V and add Σ over incoming nodes of (power share there × that node's value).
  - × 0.5 without an exit home (0.75 with an exit to its collecting merchant).
  - × 1.5 when node +0xb4 (probably the outgoing value) is 0.
  - × (more than one exit: max(0.2, 0.05 + (P + 2) / total); one exit: 0.05).
  - × max(0.5, 1 − (total − P) / ((AI value at country +0x2440 +0x20) + 1) / 1000).

**Choice.**
- The best-valued node it can send to (`FUN_1401be790`): no merchant of its own there, in trade range (`FUN_1403532c0`), and either steering towards where it collects or with power there. It steers if any exit leads home, to its collecting merchant, or to a node it collects downstream of.
- With no free merchant, it moves the worst-valued one (`FUN_1401bd350`, skipping merchants whose node feeds another merchant's chain) when best > 1.5 × worst (`DAT_141dc1718`, a double). It recalls the worst one when its value is negative.

**Trade range (`FUN_1403532c0` → `FUN_1403520d0`).**
- The home node is always in range.
- Otherwise the distance (`FUN_1403526b0`) must be at most the range (`FUN_1403503d0`): the technology's trade_range (+0x2440 +0x54) × (1 + `trade_range_modifier`, modifier 0x91).
- The distance is the shortest from the country's provinces that have bit 0x10 of +0x958 set, and from some subjects' provinces. It is the smaller of `FUN_1402d2520` and the straight-line distance between location points, / (1 + `DAT_14233e0bc`) when `FUN_1403f14a0` holds.
- Bit 0x10 of +0x958 is 'is a city'. `FUN_14024f540` returns the owner (+0x970) only with it; `FUN_1402c6600` returns the colony's owner only without it. Counting only coastal provinces instead drops the 1445 match from 866 to 668.
- So the range counts the country's settled provinces whose list at +0x490 holds the country (probably cores). For ORL, LOR, SWI and MLW (all cities), the range does not explain the home-merchant mismatch; it lies in the valuation.
- It is a near tie. For ORL's second merchant, Saxony (steering) values 0.421 against its home Champagne's 0.414. Champagne's value is V 10.23 × 0.5 × power 41.2 / total 508. Small differences in the home node's power or value decide it.
- There is also a discovery check on the node ("TRADER_DISCOVERED").

**Open.** Some inland countries (ORL, LOR, SWI, MLW) keep a merchant collecting at home in the save, where the port steers in a second distant node. The cause is not found.

**Ported** as `preview_ai_merchants` (eu4_preview_trade.hpp), run monthly in `preview_advance_ai` for each evaluation day in the month.

Approximations:
- Trade range is the map-pixel distance from an owned province, as on the trade page.
- A trade league leader's power is not taken off the total.
- The +0xb4 × 1.5 factor is not applied.
- Caravan power does not replace the merchant bonus inland.
- The AI value at +0x2440 +0x20 is taken as 0.
- The direction score's light-ship halving is not applied.
- Merchants that feed another merchant's chain are not protected from being moved.
- The initial evaluation day comes from a country hash.

**Trade change.** `preview_compute_trade` now counts a merchant in the home node: +2 power and +10% income. In the 1445 save, RWA's max_pow of 17.32 = 4.32 + 5 + 6 + 2, and money / total is 1.196 for RWA and 1.193 for BUU.

**Check against the 1445 save** (1444.11.11 start, 2 monthly AI steps, MERCATOR_DLCS from the save's meta):
- The save has 1,062 AI merchants; the port places 1,005.
- 868 are in the same node with the same type, and 866 of those also steer along the same link.
- Home merchants: 538 in the save, 511 in the port.
- With 3 steps: 869 / 868 / 866.
- France is the save's player (it placed its own merchants).

## Recruiting (ai_recruit.cpp), started

**Observed (1445 save, 70 days).** 96 AI countries have exactly one regiment more than Mercator, at peace (Albania 6, Poland 22, Austria 18, Genoa 10). Mercator's AI recruits only at war, so EU4's peacetime recruiting is missing. Half of the 96 end at their force limit, half below it.

**The minister.** `CAIKing::Start()` (`FUN_1401484a0`) creates the ministers. The `ai_recruit.cpp:48` one is allocated with 0xab0 bytes, vtable `0x141c40438`. Its own methods, against the religion minister's vtable `0x141c40870`:
- +0x000 `FUN_140168000`: the destructor.
- +0x188 `FUN_140168040`: init. +0xa58 = 0x461c3c00 (9999.0f), +0xa5c from the game state +0x1dd0.
- +0x060 `FUN_140168070`: the update.
  - It sets +0x20 to rand % 3 + 1.
  - When the country (+0x400 or +0x459 set) passes `FUN_1400e6000`, it builds command 0x165 objects (vtables `0x141c54918` / `0x141c547c8`, subtypes 0x3000 / 0x3001) from `FUN_14016ccf0` or `FUN_140169d70` and compares them with country +0x710 / +0x70c.
  - Which country decision this is (unit type choice?) is not yet established.

`ghidra_scripts/VtableDump.java <out> <address> <count>` (in the Tools folder) prints a vtable's function pointers.
- The recruiting minister buys units. Its two helpers, `FUN_14016ccf0` (the branch where `FUN_14036d0b0` is false) and `FUN_140169d70` (the other, every second update by +0xaa8's parity), are among the 11 callers of the budget request `FUN_14011eda0`. The other nine are the advisor and budget functions at 0x140119320 – 0x14011d140.
- `FUN_14016ccf0` reads the country's provinces (+0x1338 / +0x1344, +0x1348) and builds candidate lists before requesting. Next: read it in full, and establish what +0x710 / +0x70c and command 0x165 hold.

**`FUN_14016ccf0`, the land purchase (read to line 690 of 1084).**
- **Counts.** Units of each of the 7 unit types (+0x10 of the type: 0 infantry, 1 cavalry, 2 artillery, then ships) in the country's armies (+0xd18). The land units queued in provinces of the country and its subjects (+0x1348, +0x1a18 → each province's queue +0x4d8, items of kind 2 or 3 with owner = the country) count too, per type.
- **The force limit** is `FUN_14093d750` / `FUN_140347b60`, ÷ 1000 → `FL`.
- **Regiments.** `FUN_140358c60`, + the queued → `R`.
- **Threat.** For each country in +0x1b88 (and the one at +0x5ec) that sees this country, `FUN_140a1edf0` over its provinces gives a minimum above 1 → `T` (start 1), with the province kept.
  - If `FL < T` and not `FUN_1403b4a60(country, 1, 1, 0)`, `T` = 0.
  - With `R < T` and no target from +0xcf8, that province is the target.
  - `need` = max(0, T − R), raised through the list at +0x5c0 (pairs; a step is taken when its cost × the per-regiment price fits in 10 × its share of the allowance).
- **Money.**
  - The allowance is the country's army post spending (+0x440), at least `need` × the per-regiment price (`FUN_1403c5eb0`) + the current cost `C`.
  - `C` is the 15 terms of `FUN_14034a7f0` (maintenance at slider 1) + (+0xe0c / 2 + 500) × (the unit price + the price × `FUN_14034b0a0`'s factor).
- **At or over the force limit** (`FL ≤ R`): it continues only with fewer than 6 queued and queued / FL ≤ 0.1, and when `DAT_141fd3868` (`DAT_141fd36a8` with the province flag) × +0x178 >> 15 is under the country's +0x12d8 value.
- **Gate.**
  - With no target, no `need` and the allowance − C below the price term, nothing is bought.
  - When not `FUN_1403b4a60(c, 0, 0, 0)`, the allowance must be above C.
  - Otherwise `DAT_141dc1634` × allowance must be above C. If not, it records whether the treasury (+0xbb0) is below `FUN_140348330`'s cost. With free slots, no flagged subjects (+0xde8) and treasury − 24 × allowance ≥ 10.001, it takes `FUN_14016e790`'s choice.
- **The batch.** min(max(need, FL − R), FL / 5 with no target and no need, else FL / 2), at least 1.
- **After line 690 (read).**
  - **The batch** (as above) is min(max(need, FL − R), FL / 5 with no target and no need, else FL / 2), at least 1.
  - **Mode.** At war (+0x289b), or when `FUN_140359e20(country, 1)` > 0, a flag is set; it is "urgent" when +0x98bc ≥ 500 or `FUN_140359f20` ≥ 800.
  - **Weights.** Cavalry-type weight (+0x114) × 0.1 when the country has more than 150 of something (`local_1f0`), manpower (+0xdb8) ≥ 2 and the infantry/cavalry ratio passes 0.6; divided by (`local_1f0` + 200) / 1000 when short of manpower against `FUN_14034d990`. Artillery's weight scales with R / (2 × count + 1) while R < 2 × artillery. Weights double with a target or a need.
  - **Money source.** With no target and no need, the purchase is paid from the army post's allowance (+0x408 of the budget object); otherwise from the treasury (+0xbb0).
  - **The loop** (once per regiment of the batch): `FUN_14016bd10` picks a province to recruit in (from the candidate list), `FUN_14016c6d0` checks it can be paid. Then either:
    - mercenaries (when `FUN_14016e790`'s choice is 1): it walks the available companies (`FUN_1401690a0`) and hires the first that fits the money and manpower left, as a budget request (`FUN_14011eda0`, desire 10000);
    - or a regiment: its cost (`FUN_140348330`) must be within the money left, manpower (+0xdb8) must cover it, and the unit (`FUN_14026ce40`) is queued as a budget request.
  - **Requests** go through `FUN_14011eda0`, the same queue the advisors use; they are paid when the budget's army post allows.
- **Porting plan.** Port, in order: the budget posts and their monthly allocation (`FUN_140122790`, above), the request queue `FUN_14011eda0`, then this function. The 1445 save's checks: the +1 regiment of 96 peacetime countries, and the 48 army missions (`army_size_percentage = 1`) that follow from it.
- **The request queue (traced).** `FUN_14011eda0` appends (object, cost, desire) to a list. `FUN_14011ee10(list, out, allowance)` sorts it by desire and pays requests from the top while their cost fits the allowance, then drops the rest. The recruiting minister passes country +0x408 (land) and +0x40c (navy). The paid request becomes a command (`FUN_1401dc4d0`, vtable 0x141c447f8), whose execution `FUN_1401dc570` subtracts its cost from the fund: type 0 +0x408, 1 +0x40c, 2 +0x404, 3 +0x410.
- **Open.** What fills the funds +0x404 – +0x410 is not found: no direct or indexed store besides the subtraction. `FUN_140123190`, the budget's last step, only writes a CSV debug log.

**So** peacetime recruiting goes up to the force limit in batches of FL / 5, held back by the army post's allowance. Porting it needs the army post's spending (+0x440, the budget allocation), which Mercator only approximates. The 1445 save's +1 regiment for 96 countries is this rule under that budget.

**Recruiting in the 1445 save's ledger (expense slot 11).**
- **Size.** 2,190 ducats across 189 of 665 countries in 83 days. 169 of them raised exactly one regiment (10 ducats); 50 of the 189 end at or above their force limit.
- **Timing.** The `military_construction` start dates show 6 regiments begun in November, then a steady stream from 4 December through January. Recruiting follows the first month-end, which points to a fund filled monthly.
- **What predicts it, and what doesn't.**
  - Personality: militarist 35% and diplomat 34% recruit, against balanced 21% and capitalist 22%.
  - Weak or none (AUC 0.38–0.61): army upkeep / income, force limit − regiments, regiments / force limit, income, neighbours' armies, AI threat values, and the AI block's `treasury` (a savings target capped at 500).
- **The funds +0x404 – +0x410 (country) are only ever subtracted** (`FUN_1401dc570`, and a copy at 0x1402b24d7). A program-wide search found no other store at those offsets: direct, indexed (`*0x4 + 0x40x`), 16-byte vector or LEA. They are probably written through pointers held in the budget records. Next: dump the record built by `FUN_140123a20` and follow its pointer fields.
- **Followed up (2026-12-05), still not found:**
  - `FUN_140123a20` only appends the six-int record and clamps the country's spending +0x430[type] to [minimum, maximum]; the record holds no pointer.
  - The driver `FUN_140122790` writes +0x430[type], +0x43c (from +0x7e4) and +0x448 (from +0x7cc) only. The second argument of `FUN_140123ae0` / `FUN_140123f70` is the remaining surplus or deficit (an int), not an object.
  - 8- and 16-byte stores and LEAs at +0x3f8 to +0x40c across the program are all stack-frame locals (`FUN_14011d140`, `FUN_14039d260`, `FUN_1401e5f40` …).
  - So the funds are filled some other way (a whole-object copy, or a pointer computed at run time). Runtime tracing (a write breakpoint on +0x408) remains the way to find it.


## Budget envelopes, read from a running game (2026-12-06)

**How it was read.** EU4 1.37.5, vanilla with the 1445 save's DLC set (dlc_load.json switched for the run and restored), started as `eu4.exe -skiplauncher -start_tag=FRA -auto_run=<file> -debug_mode`. `-auto_run` runs a file of console commands at startup (`FUN_14081de70`, "run_commands"); the file held `gamespeed 1` and `stop 1445.2.3`. A read-only sampler (ReadProcessMemory, no debugger) logged every country's +0x400 – +0x460 and treasury +0xbb0 each game day for 83 days, from 1444.11.12. The game date is gamestate (`DAT_14233fe78`) +0x1dd0, in hours, with years counted from -5000. The countries are `DAT_14233d8d0` +0x118 (pointer array; count, an int, at +0x120). The run's autosaves (1 December, 1 January, 1 February) were kept.

**The funds are envelopes of the treasury.**
- +0x404 (pool), +0x408 (land), +0x40c (navy) and +0x410 (reserve) sum to the treasury, to 0.001 apart from 1.0 held for a day (below).
- At the start the reserve is 25% of the treasury (12.5 of 50 for most countries) and the pool holds the rest.
- Every second day (by country), 1.0 leaves the pool. The next day it is split among pool, land and navy, together with any money the treasury gained (income on the 1st, events).
- The split is per country and changes with the monthly budget: (pool, land, navy) = (0.3, 0.4, 0.3), (0.35, 0.35, 0.3), (0.35, 0.3, 0.35), (0.4, 0.3, 0.3) are the commonest; with no fleet (0.45, 0.55, 0); before the first budget, everything back to the pool. The median land share is 0.35 (quartiles 0.30 – 0.40). It starts between 13 and 27 November, mostly 15 – 18.
- **Who writes them is still not found statically.** The executor `FUN_1401dc570` only subtracts; no store, indexed store, LEA, qword or xmmword store at +0x400 – +0x410 in the AI or country code. So the split is observed, not traced.

**Recruiting.**
- 199 countries pay for land units from +0x408 in the run. 185 recruit in its ledger, 171 of them the same as the 1445 save's 189: who recruits is mostly the same from game to game.
- About 130 of the run's recruiters paid from the land envelope; the rest paid from the pool (the traced "need" path, paid from the treasury) or before sampling began.
- **The army post decides.** Against the run's recruiters:
  - EU4's own army post per regiment (+0x440 / regiments) has AUC 0.86;
  - the room under the force limit has 0.42, and the personality only shifts the rate (militarist 35%, others about 22%; personalities are re-rolled each game);
  - post / regiments ≥ 0.32 and at least 5 ducats into the land envelope picks 207 countries, 147 of them recruiters.
- The army post sits near its maximum, ARMY_BUDGET_FRACTION × the personality factor × income (0.75 × income is common: 0.6 × ARMY_FRACTION_MILITARIST 1.25).

**Ported (`preview_ai_budget_funds`, calibrated).**
- The envelopes, with the median split (0.35 pool, 0.35 land, 0.30 navy) and the drip from day 5.
- Peacetime recruiting: when the land envelope covers one regiment, the country is below its force limit, and max(full upkeep, 0.6 × income) ≥ the per-regiment full upkeep × (regiments + 1).
- **Plain 83-day run** (seed 3, comparison inputs without the recruit lines):
  - 186 countries recruit for 2,208 ducats; the save has 189 for 2,190;
  - but only 41 of the save's 189 are among them;
  - treasury within 1 ducat 291 (495 with the replay); tax, production and unrest unchanged.
- **Comparison runs keep the replay**, and the rule is off there while recruit lines are loaded.
- The army post as 0.3 – 0.6 × income, clamped to the upkeep, gave 11 recruiters.

**Next.** To get the same countries, port:
- the army post, `FUN_14011f780` with the personality (comparison runs can take it from the save's `ai={ personality }`) and the budget steps;
- the per-country split;
- the threat "need" path of `FUN_14016ccf0`.

## Militarising and the army cap (traced 2026-12-06)

The army post's maximum is f × monthly income, and its minimum half of that (`FUN_14011f780`):
- f = `ARMY_BUDGET_FRACTION` (0.6) × military focus (default 1.0), divided by the product of the ruler's personalities' `building_budget_multiplier` (+0x4a4; the personality constructor `FUN_140ab4650` defaults 0x494 – 0x4ac to 1.0, and the keys are registered in the order enemy_strength, war_chance, easy_war_chance, different_religion_war, building_budget), floored at 1.
- Peaceful (`FUN_14011f650`): × `ARMY_FRACTION_PEACEFUL` (0.9). Otherwise `ai_militarist`: × `ARMY_FRACTION_MILITARIST` (1.25).
- Militarising (`FUN_14011f1a0`): × `ARMY_FRACTION_MILITARIZE` (0.9 total), and the minimum may reach 0.75.

**Militarising (`FUN_14011f1a0`)** is true when any of these holds:
- a government attribute (+0x188 of the reform data, between `papacy` and `nomad`) is set, for the country or its overlord; or the overlord relation's own test says so;
- the attribute at +0x1c0 is set, the country has 3+ qualifying allies (`FUN_140363c60`), it is at war (`FUN_1403b4a60`), or its rebel threat (`FUN_140359f20`) is at least `REBEL_THREAT_MILITARIZE_THRESHOLD`;
- it has no overlord and fewer than 4 provinces (+0x1344), and some land neighbour (+0x1a90) that is not excluded by `FUN_140197540` (allied, a listed relation, or a truce with more than 180 days left) has a war list (`FUN_140503e70`, type 0x165) that is empty, or in which every country other than ours has at most 2.5× that neighbour's and at most 5× our development (+0xe28: autonomy-adjusted development with subjects, `FUN_140338dd0`).

**Checked against the sampled run (posts on 1445.1.5).**
- 288 of 664 countries have an army post above the normal cap; 150 of the save's 189 recruiters are among them. With 4+ provinces only 8 of 156 are above it (+0x1344 is the province count).
- Modelled war list = the neighbour, its allies and overlord, the Emperor for an HRE neighbour, and our own allies. It predicts 247 militarising countries: 232 above the cap, 7 certainly not (capped below it), 8 unknown. It misses 56 (13 subjects, 8 with 4+ provinces).
- Inferred, not traced: which countries the war list holds.

**Why the false recruiters.** Mercator's army post (income minus the other posts) matches EU4's for the militarising countries (median ratio 1.00), and EU4 militarisers pass the recruiting gate on EU4's own numbers. Of Mercator's 249 false recruiters, 184 are countries EU4 keeps capped without militarising, at 0.3 – 0.6 × income. The posts persist from month to month and move by steps (allocation above), so a capped post sits anywhere between its minimum (0.3) and maximum (0.6). Reproducing those values needs the allocator with all ten post records, run monthly from the start date.

| Gate (Mercator's posts, first logged day) | Recruiters | Same as save's 189 | Others |
|---|---|---|---|
| Income − other posts (current) | 399 | 151 | 248 |
| Capped at 0.6 / 0.9 (militarising predicted) | 323 | 135 | 188 |
| EU4's own capped value where EU4 caps (upper bound) | 222 | 144 | 78 |

**Ported (2026-12-06, `preview_ai_militarise_month`, `preview_ai_budget_funds`).** The army post is min(f x available income, max(full upkeep held in [f/2, f] x income, income - other posts - last month's surplus)), f = 1 when militarising. Militarising uses the neighbour rule above. Inferred on top: an HRE member that borders the Emperor (and is not allied to it) militarises (+8 matched, +2 wrong on the sampled run). Not ported: ARMY_FRACTION_PEACEFUL, the over-force-limit priority, the government-attribute and overlord branches. Gate: post - upkeep >= 0.3 x one regiment (calibrated).

| 83-day run, port active (no replay) | Recruiters | Same as save's 189 | Treasury within 1 |
|---|---|---|---|
| Before (income - other posts, slack 0.8) | 401 | 152 | 285 |
| Army post, slack 0.5 | 223 | 142 | 416 |
| + slack 0.3 | 252 | 146 | 397 |
| + Emperor-border rule | 262 | 154 | 398 |

**The war list traced (2026-12-07).** `FUN_140503e70` builds two lists for the hypothetical war (war goal type 0x165) of the neighbour against us: the first seeded with the neighbour (+0x10), the second, at +0x18, with us (+0x20). `FUN_14011f1a0` tests the second, our defenders. Besides our allies, the members of an Empire that contains us (the list at empire +0x628, the Emperor first) join it, all but the attacker. So the Emperor defends an HRE member against anyone but himself, which is why HRE members bordering the Emperor militarise: the inferred Emperor-border rule is a case of the traced one, and it is replaced. Modelled defenders: our allies, and the Emperor for an HRE member when the neighbour is not the Emperor. Other members joining is not modelled (their development rarely decides it beside the Emperor's).

Against the sampled run's posts (1445.1.5; above the normal cap = militarising):

| Rule | Militarising | Above the cap in EU4 | Capped in EU4 | Missed | Army post within 0.05 of income |
|---|---|---|---|---|---|
| Neighbour's side + Emperor-border rule (before) | 293 | 199 | 35 | 28 | 404 of 663 |
| Our allies only | 346 | 203 | 75 | 24 | 387 |
| Our allies + the Emperor against anyone but himself (ported) | 305 | 203 | 37 | 24 | 408 |

83-day run: recruiters 261 -> 265, of the save's 189 154 -> 156; treasury within 1: 398 -> 397.

**The savings post before the first month (2026-12-07).** `FUN_140121f70` starts the savings post at last month's balance (+0xba0 - +0xba4). Before the first month tick Mercator had no balance and used 0, which left the whole surplus to the army post. It now uses the start month's: income less upkeep, salaries and interest (inferred from the fields). Recruiters 263 -> 261, the rest unchanged.

**The funds are not a drip (2026-12-07, the sampled run).** The pool (+0x404) does not leak into the land fund a ducat at a time. On one day it moves whole into the land fund (Riga 11.15: 35.5 -> land 36.8; Albania 11.17; Burgundy 12.4), and the country recruits 1 - 6 days later (median 2). 151 countries move their pool so in the 83 days, most in the first month (40 by day 9, 97 by day 19), which is when the save's recruiters begin (109 of 210 first recruit on days 20 - 29). Mercator's drip reaches a regiment's price only around day 50, so its recruiting is a month late: counted the save's way (below) it has 49 recruiters by January against the save's 189. Paying from the pool as well (tried) recruits on time (167 of 189 by January) but in 419 countries, and treasury within 1 fell to 248: the move is a decision, not a balance. Its code is not found (the funds' writer, above), so the decision is open.


## The fund writer found (2026-12-07, a write-watch in a running game)

**How.** `tools/eu4_parity/watchfund.py` set hardware write breakpoints (no game memory changed) on France's +0x404 / +0x408 and the land funds of Riga and Albania, 1444.12.24 – 1445.2.1, 102 writes. Apart from the known subtraction (`FUN_1401dc570`), every write is in **`FUN_14018e7f0`**, called from `FUN_1402ee280` (0x1402f05dd). Its argument is the AI budget object at country +0x3d8: +0x2c pool (country +0x404), +0x30 land, +0x34 navy, +0x38 savings (+0x410), +0x334 the ship type the AI wants (+0x70c, -1 none), +0x338 the regiment type it wants (+0x710), +0x33c a flag (+0x714), +0x210 the savings cap.
**The split (`FUN_14018e7f0`), each call:**
- **Savings cap**, set once: `MAX_SAVINGS` (60) x the monthly income (+0x770 entries 0 – 18 except 9 – 14 and 17), clamped to 50 – 500 ducats.
- **Free money** = treasury − pool − land − navy.
- **Savings.** If `FUN_14018e5f0` says to spend them, savings = 0. Otherwise new money (free − savings) of at least 5 ducats is added: all of it, or `INCOME_SAVINGS_FRACTION` (0.25) of it while the AI wants regiments or ships (+0x338 / +0x334 ≠ −1 or +0x33c), up to the cap. `FUN_14018e5f0` is true when the treasury is 5 below the savings, the country has loans (+0xde8, entries without +0x27; the loans list, see FUN_14033d690), it is at war with too few regiments (+0x288d, regiments < 0.75 x FL), it is at war (`FUN_1403b4a60`), `FUN_14018f1e0` holds (fewer than 3 advisors and `FUN_14033d240` > 2, among others), or it wants regiments while at war or threatened (+0x289b, `FUN_140359e20`).
- **Nothing left (≤ 1 ducat).** 1 ducat at a time is taken back until more than 1 is free: from the pool, or (pool under 1) from the navy then the land fund when no target holds them. Free money then waits for the next call.
- **Otherwise the rest is split** pool / land / navy: 0.35 / 0.35 / 0.30; `ai_diplomat` 0.35 / 0.30 / 0.35; `ai_militarist` 0.30 / 0.40 / 0.30; `ai_colonialist` 0.30 / 0.30 / 0.40; `FUN_140099e80` true 0.40 / 0.30 / 0.30. With a loan (+0xde8), +0x379 or `FUN_14018f1e0`, half the navy share and (unless it needs an army: at war, threatened or under half its force limit) half the land share go to the pool.
- **A wanted regiment (+0x338) and no wanted ship: the pool and navy move whole into the land fund**; a wanted ship alone moves pool and land into the navy; both split the pool between them. Land and navy are each capped at 48 x the monthly income.
- These are the observations of 2026-12-06: the 1-ducat cycle, the personality splits, the 25 % starting savings and the pool moving whole into land (Riga 1444.11.16, then a regiment).

**Who wants regiments.** +0x710 is set only by the command `FUN_1402b1d20` (`SetNeedsRegiments`, ai_strategy.cpp), which `FUN_140168070` (the AI's recruiting tick) issues with the return value of `FUN_14016ccf0`: the first unit type of its weighted list whenever the purchase passes the gate (the army post's allowance against the current cost, above), −1 otherwise. So the move into the land fund is the recruiting gate itself, not a separate decision.

**What this means for Mercator.** Mercator's drip gets the money to the land fund about a month late. With the traced split, every country that passes the gate has its pool in the land fund within two days, so the gate alone decides who recruits. Mercator's gate passes about 419 countries (the "paying from the pool" trial), against EU4's ~190, because its army post is too high for countries EU4 caps. So porting the split helps only together with the allocator's army post. The allocator's priorities could not be read: the dumper (`tools/eu4_parity/watchalloc.py`, execute breakpoints on `FUN_140123ae0` / `FUN_140123190`) was not run, because EU4 quits when a debugger attaches during loading and runtime tracing was then stopped by the user.

**The split ported, under test (`MERCATOR_FUND_SPLIT=1`; the gate's slack `MERCATOR_GATE_SLACK`, default 0.3 calibrated).** The savings, the 1-ducat take-back, the personality shares, the move into the land fund while the gate passes (`wants_regiments`, last check) and the 48 x income cap. 83-day run, seed 3:

| Funds, gate slack | Recruiters | Of the save's 189 | Ducats (save 2,190) | Treasury within 1 |
|---|---|---|---|---|
| Drip, 0.3 (default, unchanged) | 264 | 156 | 2,783 | 397 |
| Traced split, 0.3 | 289 | 162 | 4,533 | 352 |
| Traced split, 0.5 (the traced price term at slider 0) | 259 | 158 | 4,103 | 376 |
| Traced split, 1.0 | 213 | 141 | 3,387 | 397 |

Tax, production and unrest are unchanged (615 / 604 / 472–474). With the money on time, Mercator's recruiters raise several regiments each (EU4: 169 of 189 raise one), because its army post leaves room for more than one regiment of upkeep. EU4's post sits within its allocator's steps (above), whose priorities are not read. So the split stays off until the army post is ported; the drip remains the default.


## Attitudes: threat, antagonize, befriend (located)

- The saves store each AI's lists (`ai = { threat antagonize befriend conquer_prov }`). In the 1444 save, 98% of wanted provinces belong to a country the AI antagonizes (docs/EU4_DECOMPILED_RULES.md).
- **The AI strategy object's province lists.** `FUN_14017e630` adds to +0x98 (`conquer_prov`). `FUN_14017e7c0` adds to +0xb0, a second province list, for provinces whose owner is the AI or unowned. `FUN_14017f110` feeds +0x298 / +0x2b0 through `FUN_14017fa80` (culture conditions; ai_strategy.cpp:0x4e7).
- **The antagonism score** is in the foreign minister `FUN_14012e160` (ai_foreignminister.cpp:0x650, "Checking antagonism score...", 1,406 decompiled lines). It weighs:
  - the AI's opinion of the other country (+0x2380): divided by a define when negative, scaled when positive;
  - military strength (`FUN_14093d750`, modifier 0xb), and `FUN_140350150` / `FUN_1402d21e0` (an eighth of the score when the second exceeds the first);
  - the relation's flags (`FUN_140a68d50`, `FUN_140a68ba0`, `FUN_140a69930`), each adding a define.
- The logging strings "AddThreat for %s from %s, nVal %i", "AddBefriend …", "AddAntagonize %s, %s, %i" and "RebuildThreatList for %s" are in the exe, but their references did not resolve; those adders are still to be found.
- **Measured in the 1444 save.**
  - Each list is capped at 400: 340 threat, 621 antagonize and 557 befriend values sit exactly there.
  - **Antagonize follows the conquest values.** Summing an AI's `conquer_prov` values per owner:
    - a single value-1 province gives antagonize 4 (646 cases), and value 2 gives 8 (158), i.e. × 100 / 24;
    - bigger sums are not one constant per AI. France: Provence's 307 → 320, Aragon's 123 → 89, Castile's 100 → 67, Naples' 10 → 7. So other terms add in, or the conversion is not linear.
  - **Befriend and threat** are not fitted yet. France befriends England (375) while antagonizing it (400): the lists are independent sums.
- **Next:** read `FUN_14012e160` and the adders, then fit the three lists against these values.

## Naming a country field through the triggers

A country field read by a script trigger can be named:
1. List the functions that use the offset (`FuncsWithOperands.java <out> "+ 0x1fc8]"`). The trigger classes sit around 0x140bf….
2. Find the vtable that holds the trigger's evaluate function (`RefsRange.java`), and the vtable's constructor.
3. The constructor's caller is the trigger factory `FUN_140b8ba90`, a switch on the trigger token (`case 0x297c`).
4. Look the token up in the exe's token table, laid out as `token(u16) 00 00 name ` (the same layout as the modifier table).

Example: +0x1fc8 → `revolt_percentage` / `num_of_revolts`.

## Government attribute offsets (identified)

The government attribute tests (`FUN_1407ac…` / `FUN_1407ad…` / `FUN_1407ae…`) read a pointer at a fixed offset of the government data. The reform parser `FUN_1407a29e0` registers the attributes in a fixed order (tokens, names from the exe's token table). They are laid out 8 bytes apart from +0x70. This is confirmed by `can_form_trade_league` at +0x130 (`FUN_1407acd60`) and `has_devotion` at +0x1b8.

| Offset | Attribute | Test |
|---|---|---|
| +0x70 | different_religion_group_acceptance | |
| +0xb0 | republic | |
| +0xc0 | is_elective | |
| +0xe8 | has_parliament | |
| +0xf0 | has_meritocracy | |
| +0x100 | monarchy | |
| +0x108 | tribal | |
| +0x110 | boost_income (merchant republics: `merchant_republic`, `venetian_merchant_republic`, `plutocratic_reform`, `merchants_reform` …) | `FUN_1407acfa0` |
| +0x118 | monastic | |
| +0x128 | native_mechanic | |
| +0x130 | can_form_trade_league | `FUN_1407acd60` |
| +0x138 | free_city | |
| +0x140 | is_trading_city | |
| +0x170 | allow_normal_conversion | `FUN_1407ae1d0` |
| +0x178 | papacy | |
| +0x1a0 | nomad | |
| +0x1b8 | has_devotion | |
| +0x1c0 | cossacks_mechanic (tentative: the registration changes pattern after has_devotion) | `FUN_1407ac920` |

The full list is in the parser, `local_670`… onward (42 attributes in the first block).

So the wanted-province score's "revolts" term reads: when the AI is not a merchant republic (`boost_income`), the owner is one, the owner has fewer revolts than max(5, the AI's), the AI holds no core or claim and the owner's capital shares the province's +0xe8: −200,000 (−100,000 balanced, −50,000 militarist). The AI leaves merchant republics' home provinces alone.

## Corruption +2 in the 1445 save (open)

- About 40 countries have about 2.0 corruption in the 1445 save, where Mercator has 0: Albania, Epirus, Magdeburg, Mecklenburg, Nuremberg, Verden, Navarre, Mantua, Venice, Montferrat, Nogai, Sous, Mali, Kazembe, Buganda, Bunyoro and others. A few go the other way, with +0.5 or +1 in Mercator from events that did not fire in that game.
- No script grants it to so many: only eunuch agendas, parliament resets, privilege revocations and Ottoman scripted effects add 2.
- None of these countries has a loan. They all hold large treasuries (32–135 ducats), against 12–21 for controls without it.
- **Solved: it is the AI debasing its currency (traced, ported as `preview_ai_debase`).**
  - The AI tick (`FUN_1400b0fa0`) issues the `debase_currency` command (token 0x346b, vtable 0x141c8e140) on 4 days in 5. It needs all of these:
    - a treasury below `DEBASE_THRESHOLD` (10,000 thousandths: 10 ducats);
    - corruption below 0.1;
    - 12 months since the last debase;
    - two fields not identified (+0xbd8 ≥ 0 and +0xe48 = 0; taken as no loans and not at war);
    - a yearly-corruption test, not ported.
  - The command (`FUN_1405d4900`) spends charges (one per 12 months stored, up to 60). Each gives the loan size in ducats (estimated loan × 6) and `DEBASE_ADDED_CORRUPTION` (2) corruption. So the save's 2.0 is one charge, taken when the treasury fell below 10.
  - In Mercator only the Ottomans debase (wrongly), against 38 countries in the save. Mercator's AIs rarely spend below 10 ducats: treasury matches for only 100 of 664. Corruption therefore matches 607 of 664 (616 before, with seed noise). The rule will start to match once the AI's spending (budget, recruiting, advisors, buildings) is ported.
  - **Second path (same function, on the fifth day: index mod 5 equal to the day's).** It takes loans first:
    - The limit L is 6 loans, or 10 when `FUN_1403b4a60(c, 1, 0, 0)` holds; it is × `DAT_141dc1690` with a war target at +0xcf8.
    - It acts only when the country cannot pay a wanted purchase. Either +0x710 (with flag +0x716) prices above the treasury (`FUN_140348330` kind 1 or 2), or +0x70c (with flag +0x715) prices above it (kind 5).
    - With the flag +0x4bf from the list at +0x1280+0x80, it takes a loan (`FUN_14033f130`).
    - With fewer than L loans, it takes a loan when `FUN_1403b4a60(c, 0, 1, 0)`, `FUN_1403747b0` > 199 or `FUN_140359f20` > 199.
    - Otherwise, below the treasury threshold, it debases when it has fewer than ceil(1.5 × L) loans and the charge and corruption tests pass.
  - **The charge counter** +0x109c is the save's `debase_recharge_need`. A debase needs DEBASE_MAX_STORED_MONTHS (60) − it ≥ DEBASE_MONTHS_PER_CHARGE (12). After a debase it stands at 12 and falls by one a month (the 1445 save: 9 for 30 countries, 10 for 7).
  - **The payout** is floor(6 × estimated loan): Kumaon 1 (0.255), Epirus 5 (0.935), the Nogai 46 (7.82), Venice 89 (14.875). It is booked under income slot 9 (loans).
  - **Open (1445 save, 37 debasers).** Most are minors that end near 55 ducats with no hiring or recruiting. They debased in the first month (recharge 9), so their treasury (+0xbb0) was under 10 at an AI tick then, which Mercator's treasuries (50 + a month) never are. Two guesses, neither confirmed: the start gift max(2X, 50) arrives after the first AI ticks, or some start spending is not in the ledger. The first path's flag loop (+0x4bd – +0x4c1 over the list at +0x1280+0x80) is not identified.

  - **Corrected (2026-12-05): the flags and the threshold.**
    - The list at +0x1280+0x80 is the ruler's personalities. +0x4bd is `wants_debase` (the embezzler), +0x4c0 `wants_avoid_debase` (incorruptible, strict); +0x4bf and +0x4c1 are probably `wants_loans` / `wants_avoid_loans` (not checked).
    - `DEBASE_THRESHOLD` is 10,000 ducats, not 10 (defines.lua: "AI will not debase if it has more gold than this"), so the treasury gate (+0xbb0 ≥ it sets the avoid flag) almost never stops a debase.
    - A wants_debase ruler skips the yearly-corruption test and debases at the first tick: 24 of the save's 25 embezzler rulers debased.
    - Without the flag, it needs A − B < floor(`DAT_141dc1a54` = −7.833) × `DAT_14233dabc` / 1000, with A and B the `yearly_corruption` values (modifier 0xb1) in the two modifier sets of `CCountryModifiers` (+0x8 and +0xc8, from `FUN_14093d750`). Not identified. Reading it as the total yearly corruption below −0.016 made 112 countries debase (26 of 38 right), since most AIs have negative yearly corruption. That path is not ported.
    - Ported: no avoid flag, treasury < 10,000, corruption < 0.1, no loans, not at war, 12 months, and a wants_debase ruler.
    - **The non-embezzler path (2026-12-05, inferred).** The 1445 save's 13 debasers without an embezzler are 11 of its 15 countries at stability +1 (plus Albania, which debased in January: recharge 11). positive_stability carries yearly_corruption -0.02 a level, below the threshold -0.016, and +0xbd8, read before as "not identified", is stability (x 1000): the AI tick needs it at 0 or more. So A - B is read as the yearly corruption of the ruler's personalities and the stability statics. Ported that way (`preview_ai_debase`).
    - Comparison runs now replay the AI's stability buys (`stability TAG level` from `rolls_options.py`: a save stability above 0; bought on the first AI tick whose administrative power covers `preview_stability_cost`), since the AI's own buy (FUN_1400b6d00, reserve +0x3c) is not ported.
    - Comparison mode, seed 3: debasers right 24 -> 32 of 37; tax 584 -> 586, production 599 -> 600, unrest 402 -> 409, treasury within 1 ducat 280 -> 283. Plain run: treasury 270 -> 269, the rest unchanged.
    - Open: Moscow, Syria and Gujarat (stability +1, no debase in the save; all three hired advisors, unlike the debasers: +0xe48 may be that) and BRU debase in Mercator; BNY, KAT and KOC never afford the stability in Mercator (administrative power 52-85 at the end, against the 100 it costs); Venice and CNP are the remaining path.
    - Comparison mode (seed 3): debasers 24 of 25 right against the save's 38 (0 of 2 before); unrest 329 → 338, treasury 277 → 282, tax 576 → 579, production 499. The 14 still missing (Venice, Bosnia... Venice −0.57 yearly corruption, Champa incorruptible now) are the unported path or rulers who changed. Plain run: unrest 290 → 286 and treasury 272 → 262, because the embezzlers are rolled at random there.

## Missionaries (religion minister, traced 2026-12-02; ported in part as `preview_ai_missionaries`)

- **Where.** The religion minister (vtable 0x141c40870) updates through `FUN_140173180` → `FUN_140173370`.
- **Budget.** It is the missionary post's spending (country +0x43c, post type 3) less the current missionary upkeep (`FUN_14034c660`).
  - Over budget: missionaries are recalled from the lowest-scored provinces until it fits. A missionary whose base strength is below 0.005 is recalled outright.
  - Otherwise, with a free missionary: candidates from `FUN_1401738f0`, sorted by priority, highest first (the insertion sort `FUN_140176280`). Each candidate whose monthly upkeep is below the remaining budget is sent (`FUN_1401740e0`, command 0x28cb) and takes its upkeep from the budget.
- **Candidates (`FUN_1401738f0`).** Provinces the country owns and controls, with no rebels and nothing else at work (`FUN_1403548d0`, `FUN_140a1baf0`), and of another religion. The province's core list (+0x490) must hold the country. Base strength (`FUN_140355d80`) must be at least 0.010; that is `global_missionary_strength` + the province's `local_missionary_strength` + `global_heretic_/heathen_missionary_strength`, capped at 0.99, with no development term. A province is excluded when `FUN_1402ffc60` is positive and a country controls it. Byte +0x46e, the only read of it, is byte 6 of the controller tag at +0x468: the tag kind, 1 for a country. The score × a per-province factor (list +0x628, default 1) must be at least 1. Priority = score × 1000 + 0.5; cost = yearly upkeep / 12.
- **Score (`FUN_140173d30`).**
  - Base strength × 100, / (1 + `FUN_1402ffc60` / 1000) when positive. `FUN_1402ffc60` builds a tooltip breakdown for the province's religion; read as the tolerance of it, inferred.
  - × 3 when the province's +0x340 matches the capital's (taken as the area).
  - × 2 for a heathen religion (another group).
  - × 5 or × 20 for a religion with `local_missionary_strength` ≥ 1.
  - × 200 for a province in a list at country +0x590.
  - × 10 for the capital.
  - × 1.5 for each land neighbour of the country's religion.
  - × (1 − autonomy / 500).
  - Constants read from the binary: 3.0, 5.0, 20.0, 200.0, 10.0, 1.5, 500.
- **1445 save.** 37 missions, begun on 2–4 December, after the first month-end (Mercator runs the update after each month's booking).
  - Mercator, with a budget of 0.05 × income (calibrated): 38 senders, 27 of them the same countries, and 17 of those 27 to the same province.
  - The save's picks bound each budget between 0.13 and 0.9 ducats, with no fixed share of income.
  - EU4 rarely picks the capital, which Mercator puts first. Not from the +0x46e filter; the cause is not found. Next: `FUN_1402ffc60` (if it is not the tolerance, the divisor and filter change), and whether +0x340 is the area.
  - Missionary upkeep: 22.9 in Mercator against 9.0 in the save.


## Autonomy changes (traced in part, 2026-12-05; not ported)

`FUN_1400a84f0` is the AI's autonomy routine. It walks the owned provinces and issues at most one command per call: lower (0x3050, vtable 0x141cdfe00, executed by `FUN_140aaa250`) or raise (0x304f, vtable 0x141cdfea8).

- **Thresholds** (thousandths). Raising: 15 or 25 (25 when the game flag at game +0x2420 +0xe8 is set). Lowering: −5 or +5. Each is raised by 4 per government entry with flag +0x4b6. The raise threshold gains 20 for a province without the country's core (+0x490), and half of `FUN_140a091b0(province, 0)` when `FUN_140a273a0` holds. The lower threshold loses 1 per point of `FUN_140a091b0` when positive, and adds a value from list +0x2f0.
- **Lowering** needs:
  - the projected unrest (`FUN_140a07320` with +0x2de4) at or below the lower threshold;
  - autonomy (+0x2df0) above the province's minimum (+0x428), the clamped value at least DECREASE_AUTONOMY_MIN;
  - not at war (+0x289b);
  - owner and controller the country;
  - no rebels (`FUN_1409f9ae0`);
  - a check `FUN_140acccf0`.
- **Raising** needs the projected unrest at or above the raise threshold, `FUN_140a091b0` above 9 and `FUN_1403dc1c0`.
- **1445 save.** 14 provinces in 10 countries were lowered, all on 19 November 1444: England 177, Aragon 197 and 2988, Georgia 462, Vijayanagar 540, Beijing 655, Novgorod 1776, 4122 and 4256, Xiu 2633 and 2651, Ethiopia 2770, Mirebalais 4030, Muscovy 4262. All 14 have unrest at or below −5 and autonomy at least 25, but so do 173 provinces in Mercator. What decides among them (`FUN_140a091b0`, `FUN_140a07320`, the minimum autonomy at +0x428) is not identified.


## Mothballing forts (fort minister FUN_140157890; ported as an approximation, `preview_ai_mothball`)

- **Traced.**
  - Fort upkeep sums the owned forts; a mothballed fort (province +0x8f4 == 2) counts × 500 / 1000.
  - The fort budget post's spending is country +0x44c.
  - At peace, with `FORTRESS_COST` ≥ 1, the first branch allows round(country +0xe1c / AI_FORT_PER_DEV_RATIO (75)) + 1 forts (+2 for some governments, `FUN_1407acfa0` / `FUN_1407ad450`) and mothballs the lowest-scored one above that (score `FUN_1401570a0`).
  - The second branch takes the provinces within FORT_MOTHBALL_SAFETY_DISTANCE (5) of a threat (`FUN_140144a30`) and compares each fort's cost with the fort post, the capital's with 0.25 of it. It mothballs with command 0x31b8 (vtable 0x141c8d810).
  - At war nothing is mothballed.
- **1445 save.** 70 of the 154 countries with forts mothballed one, mostly minors' capitals (Visby, Riga, Hamburg, Milan, Rome, Constantinople). Their fort upkeep runs full, full, half, half through the rolling table, so the mothballing came in November, after the start bookings.
- **Mercator** (approximation; the threat distance is not ported): an AI at peace mothballs its dearest forts while fort upkeep is above 0.3 × FORT_FRACTION_MILITARIST (1.25) / _CAPITALIST (0.8) × income. It runs after the start bookings and monthly; at war its forts are maintained again. This picks the save's set for 114 of 154. Fort upkeep is 831 against 897 (983 before). Treasury within 1 ducat: 255 → 272 of 665.


**Recruiting, tested against the 1445 save (2026-12-05), no rule found.**
- **Budget slack** does not predict who recruits (AUC 0.45): the army post (0.6 × income) less the full upkeep of one more regiment, using the save's own upkeep and maintenance slider. Income gives 0.42 and the room under the force limit 0.50.
- **Mission trees** partly do. North American native trees recruit at 60–96% (southeast 24 of 25, northeast 30 of 42); Indian and Japanese trees at 2–10%; the base rate is 28%.
  - With an available mission whose trigger has `army_size_percentage`: the generic `build_army_mission` 77 of 327 (24%), `native_build_army_mission` 62 of 115 (54%), `oceania_build_army_mission` 11 of 25.
  - As a rule ("recruit when such a mission is available and the army is under the force-limit share"): recall 0.72, precision 0.30. Not usable on its own.
- Who recruits is still decided by the budget funds (+0x404 – +0x410, see above), whose writer is not found statically.
- **Comparison runs replay it (2026-12-06):** the save's `military_construction` and recruiting spending as `recruit` lines (EU4_DECOMPILED_RULES.md, "AI recruiting replayed in comparison runs"). The purchase itself is ported.
- **Further static search (2026-12-06), still no writer:**
  - The fund belongs to the country: `FUN_1401dc570` and `FUN_14011dc00` reach it through the country array (`DAT_14233d8d0` +0x118, by the country index). `FUN_14011dc00` passes a copy of +0x404 to the queue `FUN_14011ee10`, not a pointer, so the queue cannot refill it.
  - No LEA to a sub-object near the funds (base +0x3c0 to +0x3ff, then +0x14 to +0x20) in the AI and country code (0x140100000 to 0x140400000); the one hit (`FUN_1401fe8f0`, +0x3f0) builds the version string.
  - No table of the offsets (0x404, 0x408, 0x40c, 0x410 as 4- or 8-byte values) anywhere in eu4.exe.
  - The save's AI block (`ai={ ... }`) holds `treasury` and the `needs_money` flags, not the funds.
  - So the rule stays unported for plain runs; reading a running game is the remaining way, which the user has ruled out for now.


## Royal marriage acceptance (FUN_1404f0bf0, traced 2026-12-05; not ported)

The AI's willingness to accept a royal marriage (the proposer scores a marriage at DIPLOMATIC_ACTION_ROYAL_MARRIAGE_ACCEPTANCE_MULT 2.0 × this, × _NO_POWER_COST_RELATION_MULT 0.25 when it lacks a relation with a power cost) is the sum of:

- **Government.** −1000 when the target's government cannot marry (`FUN_1407abed0`).
- **Opinion.** opinion (country +0x2380, per country) / 4.
- **Attitude** (country +0x1510, 0x48 per country; virtual checks), capped below at −1000:
  - +20 (+0x30 check) and +20 (+0x38);
  - −1000 (+0x18);
  - +0x20 gives −1000 against the country at +0x18f0, else −30;
  - −20 (+0x48).
- **Same culture group** +20.
- **Same religion** +5.
- **Religious school** (both with schools): SAME_MUSLIM_SCHOOL_ALLIANCE_ACCEPTANCE when the schools match; otherwise the schools' relation × NOT_SAME_MUSLIM_SCHOOL_ROYAL_MARRIAGE_ACCEPTANCE.
- **Neighbours** (`FUN_1401292e0`) +5.
- **Personality traits** from the list at +0x1280+0x80 (`royal_marriage_acceptance`).
- **Too many relations** (`FUN_1404ebb70`): MARRIAGE_DESIRE_TOO_MANY_RELATIONS (−50) per relation over the limit.
- **Diplomatic reputation** (modifier 0x85) × 5.
- **Border distance** (+0x23b0, per country) / 10, subtracted.

Forming a marriage costs FORM_MARRIAGE_HIGHER_PRESTIGE (−2) / _LEGITIMACY (−3) legitimacy (docs/EU4_DECOMPILED_RULES.md).

**Not ported**, because the proposer is not traced:
- which diplomatic action the AI's diplomat minister picks and when;
- the AI attitudes, which Mercator does not have.

The 1445 save's 230 marriages formed in play (20 in November, 101 in December, 106 in January) are the check for a port.


## AI attitudes: what they derive from (1445 save, 2026-12-05)

The save stores each country's attitude towards every other (`active_relations` → `attitude`): neutral 96,775; friendly 1,508; rivalry 1,122; hostile 927; defensive 221; threatened 180; overlord 108; loyal 102; domineering 20; protective 7; disloyal 6. The attitude types are registered in `FUN_1400e84b0` (attitude_human, _neutral, _rivalry, _hostile, _friendly, _defensive, _protective, _domineering, _outraged, _threatened, _overlord, _loyal, _disloyal, _rebellious, _allied).

They map onto the AI block's strategy lists:
- **rivalry** = the country's rivals (`rival`): 1,122 of 1,122.
- **hostile** = in the `antagonize` list and not a rival: 927 of 927.
- **friendly** = in the `befriend` list: 1,492 of 1,508.
- **threatened** = in the `threat` list: 180 of 180.
- **overlord / loyal / disloyal** = subject relations.
- **defensive** = mostly in none of the lists (94 of 221 befriend), not identified.

So attitudes follow from the AI's strategy lists, each with a value: `befriend`, `antagonize`, `threat` and `conquer_prov`. Mercator has only `conquer_prov` (the wanted-province score) and none of the others. The next step for attitudes, royal marriages and AI diplomacy is to trace how those lists are scored.

## Open lead: the AI's administrative power spending and stability (2026-12-05)

- The daily AI pass FUN_1400b0fa0 calls FUN_1400ba2b0 (the ADM spending tree) and FUN_1400b61a0 when the country's index
  mod 15 equals a day value (FUN_1414c8120 of the date) mod 15.
- Power spending commands: vtable 141c55480, command 0x165, the spend type at +0x68. The executor is FUN_14094fcb0 (case 2:
  +1000 stability through FUN_140337a40, the stability setter on country +0xbd8, x1000). The cost is FUN_1409526d0 /
  FUN_140951980 (type 2: PS_BOOST_STABILITY, DAT_14233f620).
- FUN_1400b6d00 buys stability (type from DAT_141dc2740 = 2) when the cost is within ADM (country +0x260) less AI +0x3c.
  FUN_1400b6e60 is type 15 (DAT_141dc2750). FUN_1400be370 is type 7 (develop a province).
- The tree's opening: a capital-move target (FUN_14009e830) is handled first. Then, if the country has a coreable province
  (FUN_1400b67d0 -> FUN_1400b6430) and country +0xe48 >= 250, it cores (FUN_1400b6880). Otherwise, with
  can_increase_stability (empty in common/scripted_functions, so true): stability below 0 buys; a coreable province cores;
  stability below 1 buys. Deeper: stability below 2 or 3 buys only with ADM >= half of FUN_14037f280 (the maximum power).
- Tried with the reserve taken as 0 (every 15 days, coreable provinces skipped): 193 countries ended at +1 against the
  save's 0 (average unrest within 0.05 fell from 400 to 275). In the save only 13 countries went 0 -> 1 (Albania, Navarra,
  Mantua, Muscovy, Syria, ...), each with 35-120 less ADM than Mercator's. So the reserve at AI +0x3c decides it; its
  writer was not found (the [reg + 0x3c] stores in FUN_1400a00e0, FUN_1400b0fa0, FUN_1400b2380, FUN_1400b61a0 and
  FUN_1400b9920 are command objects). Next: find the AI object's layout (param_1 of FUN_1400b0fa0) and what fills +0x3c.

## Alliance acceptance (`FUN_14039d260`, located 2026-12-09; not ported yet)

The "will they accept an alliance" score, with its tooltip (keys `DIPLO_*`). `FUN_1405132b0` (the AI's wish to offer an
alliance) calls it (or `FUN_1403a8240` when both share an overlord, `FUN_1402f1620`), multiplies by a define at
`14233eda4`, raises a positive result to at least `14233dbe4`, adds `14233ecd8` under a condition from the relation
object, x `14233ed5c` for `ai_diplomat`, and + `DIPLOMATIC_ACTION_ALLIANCE_POWERBALANCE_FACTOR` when `FUN_1403ba140` holds
(the target against the asker's +0x738). A twin, `FUN_1403a1a60`, reads the same defines (the other direction or the
tooltip). Terms in order, plain integers (not fixed point), from the decompile (lines of the dump in parentheses):

| term (tooltip key) | value |
|---|---|
| attitude enemy towards them (`DIPLO_SET_AS_ENEMY`, relation +0x25 = 2) | -1000 |
| attitude friendly (`DIPLO_SET_AS_FRIENDLY`, +0x25 = 1) | +1000 |
| bankrupt (`DIPLO_BANKRUPT`: date within BANKRUPTCY_DURATION x 0x2238 of country +0xe00) | -50 |
| `DIPLO_TRADECITY` (country +0x1948 set and government attribute `FUN_1407acec0`) | -100 |
| `DIPLO_HEGEMON` (country +0x22a0 set) | -20 |
| attitude neutral (`DIPLO_SET_AS_NEUTRAL`, +0x25 = 4) | -1000 |
| mutual vital provinces (`FUN_140302710`) | -10 each |
| ruler personalities (`DIPLO_HAS_PERSONALITY`, each personality's field [0x8f]) | + that value |
| historical rival | -1000 |
| historical neutral | -100 |
| loyal vassal (`DIPLO_VASSAL_LOYAL`) | -1000 |
| colony without natives / trading city | -1000 each |
| dishonoured an alliance recently | -1000 |
| our vital provinces (`FUN_1403023d0` / `FUN_140302560`) | -10 each |
| blocked offensive calls | - count |
| allies of our rivals / enemies (`RIVAL_ALLIANCE_PENALTY`, `ENEMY_ALLIANCE_PENALTY`) | computed (x 2 in one branch) |
| powerful allies (`POWERFUL_ALLY_PENALTY`) | - computed |
| threatened by a rival | +20 / +20 / +10 / +10 / -20 by case |
| army size, navy size | computed |
| opinion (below `MIN_RELATIONS_TO_ALLY`: -1000) | computed |
| other religion group, other religion | computed |
| not the same league leader | -1000 |
| same Muslim school | + `SAME_MUSLIM_SCHOOL_ALLIANCE_ACCEPTANCE`; relations x `NOT_SAME_...` |
| unlawful territory | computed |
| attitude (other) | -1000 / -30 / -20 / -50 by attitude |
| royal marriage | +10 |
| at war (`DIPLO_AT_WAR`: the other attacks in a war, begun after the game start, that the asker is not in; skipped when the two are already allied, `FUN_140a68d50` at local_420, read 2026-12-11) | -1000 |
| trust | computed |
| common rivals | computed |
| diplomatic reputation | computed |
| border distance (`DIPLOMATIC_INTEREST_DISTANCE`) | - (distance - define) / 5 when positive, / 10 between allies |
| `ALLIANCE_DESIRE_TOO_MANY_RELATIONS` | applied near the end |

Next: the computed terms' formulas (vital provinces `FUN_140302710`, the power ratio built from +0x96c0 / +0x96c8 /
+0x9968, threat, army and navy, opinion, trust, distance), and the AI loop that chooses which alliance to propose.
Mercator's AI makes no alliances: on 1445.2.2, 14 of the 478 countries with allies have the save's count.

**The strength caches the acceptance compares** (`FUN_14093ca70`, results kept at country +0x96c8 without and +0x96d0 with
the flag): land = country +0xdbc x (the technology's +0x58 + modifier 0x1e0 `military_tactics`) / 1000, and a second
product counted twice in the sum (from `FUN_140347b60`; likely the navy, not identified). With the flag, subjects whose
relation object has +0x121 set count in full and allies (+0x19b8) and the +0x1948 list at half (x 500 / 1000). The sum
is floored at 1.0 and converted to a 64-bit value with 15 fraction bits (x 0x8000 / 1000). The powerful-allies term:
excess = (with-allies x 0x8000 / the world total at gamestate +0x2398) - own - `141fd2eb8`; when positive, the penalty is
min(POWERFUL_ALLY_PENALTY, 5 x (k^2 x POWERFUL_ALLY_PENALTY / 2) x excess) with k = `141fd3228` (for the asker, and with
the full define for the target). +0x96c0 (`FUN_14093c790`) and +0x9968 (`FUN_14036e7a0`) give the army / navy size ratios:
army term = min(20, ((r x 10) - 10)) and navy term = min(10, ((r' x 5) - 5)) in the 15-bit type, doubled when negative
under a relation condition.

## The foreign minister (ai_foreignminister.cpp, located 2026-12-09; not ported)

`FUN_14013b810` is the AI's diplomatic pass. Per target country it builds each diplomatic action object on the stack
(vtables in .rdata `141c7b…` – `141c80…`, with an action token) and scores it through that action's AI function, then
records it with `FUN_14012a7f0(minister, actor, target, third, token, &score)`:
- alliance: vtable `141c80720`, token 0x293d, score `FUN_1405132b0` (the offer score above, which calls the acceptance
  `FUN_14039d260`); scored when `FUN_140a68d50` holds for the relation, or on every fifth day of a hash of the minister
  (`FUN_1414c71b0(...) % 5 == 0`), or when a flag computed at the top (`local_2c4`: the date before gamestate +0x1df4) is set;
- token 0x2941 (vtable `141c7fe50`, score `FUN_1405225d0`), 0x2ddb (`141c7dd68`, `FUN_140574c50`), 0x2e09 (`141c7cea8`,
  `FUN_14057b000`), 0x3778 (`141c7d238`, `FUN_14057d060`), 0x2f0e (`141c7be38`, `FUN_14058cbd0`) and 0x3b85 (`141c7bbd8`,
  scored DIPLOMATIC_ACTION_PROPOSE_SCORE) are the other actions in this block. Their names, from the exe's token table
  (token u16, two zero bytes, the name): 0x293d allianceaction, 0x2941 guaranteeaction, 0x2ddb improve_relation,
  0x2e09 transfer_trade_power, 0x3778 steer_trade, 0x2f0e request_to_join_federation, 0x3b85 invite_to_hre (also 0x28b3
  go_bankrupt, 0x2a25 warsubsidy).
- `FUN_14012a7f0` keeps a persistent list per minister (count +0xabc, array +0x156 x 8): it finds the record for the
  same token, actor, target and third party and stores the new score; a negative score marks it for removal
  (`FUN_140596e40`). The step that carries out the best records is not traced yet.

To port AI alliances exactly: map the tokens, trace the executor of the recorded list (who sends which offer and when),
then the acceptance's computed terms (`FUN_14039d260`: vital provinces `FUN_140302710`, threat, opinion, trust, distance;
the strength caches are above).

**The executor of the wish list** (`FUN_14012b1f0`, traced in outline 2026-12-09). Records are 0x30+ bytes: actor
[0], target [1], third [2], token +0x1c, scored flag +0x24, score +0x28.
- Break-offs: a scored record whose relation's +0x30 date is past (or a gamestate flag +0x23a9) with a score below
  DIPLOMATIC_ACTION_BREAK_SCORE (30), and that `FUN_140596e40` / `FUN_140597630` accept, is carried out
  (`FUN_14012b860(minister, record, 1)`).
- Proposals: among the scored records of tokens 0x2ff6, 0x293f, 0x2a9c, 0x2ddb (improve_relation), 0x3378, 0x33f9 and
  0x3acc, the highest score is carried out when every entry of the country's list at +0x1480 → +0x18 has type 2
  (likely: every diplomat is home).
- Alliance (0x293d), guarantee (0x2941), 0x28df, 0x2940, 0x2dd6, 0x2f2e: extra tests on the two countries' counts at
  +0x98c8 / +0x1fe4 / +0x98c4 and the relation (`FUN_140a752b0`), then carried out the same way.
- The defines: DIPLOMATIC_ACTION_PROPOSE_SCORE 50 (the score an AI needs to propose), DIPLOMATIC_ACTION_RANDOM_FACTOR
  1.0 (half the score random), DIPLOMATIC_ACTION_BREAK_SCORE 30.
Still to trace for a port: `FUN_14012b860` (sending, and where the random factor applies), the counts at +0x98c8 /
+0x1fe4 / +0x98c4, and the acceptance's computed terms.

**The sender and the poster** (traced 2026-12-09). `FUN_14012b860(minister, record, propose)` builds the action object
for the record's token (alliance 0x293d, 0x293e, 0x293f, improve_relation 0x2ddb, 0x2a9c, 0x2dd6, 0x2dd7 ...), on a
proposal resets the record (`FUN_140597870` with 1,000,000 or a constant `141dc1938`), and posts it with the record's
score (DIPLOMATIC_ACTION_BREAK_SCORE when unscored) through `FUN_140129b60(minister, action, &score)`:
- unless the action's vtable +0x108 and `FUN_1404ea610` hold with the relation's +0x18 at least 10000, the score is
  scaled by a per-country history of action types (a hash map at country +0x2758, keyed by the token with FNV-1a; the
  entry's float +0x14 over country +0x2750 x `141dc17d8`): score x int(((k - used / total)^2) x `141dc1938` + `141d99d94`)
  / 1000, with k = `141dc1604` (likely 1): types used often lose score;
- below DIPLOMATIC_ACTION_PROPOSE_SCORE (50) nothing is sent;
- the action's own tests follow (vtable +0x88, +0x80 validity and cost; +0xd0 / +0xb8; a war-related exception list of
  tokens 0x2a24, 0x2dda, 0x2e0b, 0x343e, 0x35bd), and countries with +0x289b set (likely at war or in a special state)
  only send the alliance family (0x293c – 0x2944, 0x294d) and a few others.
The literals read from the exe: `141dc17d8` 4.0, `141dc1938` 1000.0, `141d99d94` 0.5, `141dc1604` 1.0, so the factor is
round(1000 x (1 - used / (4 x total))^2) / 1000, with total the country's +0x2750 count.

**Acceptance terms read in detail (2026-12-09, `FUN_14039d260`):**
- Opinion: the target's opinion of the asker (the short at country +0x2380, indexed by country). Below
  MIN_RELATIONS_TO_ALLY (-25): -1000. Otherwise + opinion / 4 (integer division toward zero).
- Attitude (the relation's attitude object, its virtual tests): +50 for one (vtable +0x30), -1000 (+0x18), -30 (+0x20),
  -20 (+0x48), -50 when +0x8 does not hold, at least -1000 in all (the tooltip line `DIPLO_ATTITUDE`).
- Unlawful territory: only when the asker is the emperor (gamestate +0x15e0): -20 for each of the target's provinces
  with province flag 0x20 that `FUN_140098840` does not accept.
- Religion: the two governments' religion attributes (`FUN_1407ad6b0`, `FUN_1407ad740`) summed for both; the group and
  religion terms follow (not yet read in detail).

What Mercator lacks for a port: the AI attitudes (and their attitude objects), trust, favours, vital provinces and
threat. Mercator has opinions, rivals (`preview_country::rivals`) and historical friends and rivals. AI alliances need
the attitudes first: in EU4 the attitude decides several -1000 terms.

## The AI's war evaluation (`FUN_14012e160`, ai_foreignminister.cpp:0x4b4 – 0x700; read in outline 2026-12-09)

This is not the antagonism score alone, as noted above: it is the foreign minister's check of a war against a target
(log lines "Checking wargoal...", "Checking war against", then in order overextension, stability, occupation status,
karma, current regiments, mercenaries, manpower, loans, validity, transport capacity, revolts, war exhaustion and the
antagonism score, ending "Returning score: "). Each check can return early (no war). Read so far:
- Skipped when gamestate +0x74de is set; when both countries have overlords (+0x18f0) that differ, only an
  `ai_militarist` personality goes on; a subject (+0x18f0 set) cannot, and the casus belli action (vtable `141c7dfd8`,
  `FUN_140576250`) must be valid.
- Truce: no war before the date at country +0x2318 → +0x2238.
- If the actor is the emperor, the two strength thresholds (param 5 and 6) are doubled when `FUN_1403b84e0` finds
  members, else halved when `FUN_1403d7f90` holds.
- **The treasury factor** (literals read from the exe): income = the sum of the country's income table (+0x770, 19
  ints) without slots 7, 9 – 14 and 17; f = min(3, (treasury / 1000) / ((income / 1000 + 5) x 120) + 1), treasury at
  +0xbb0. param_4 is the diplomacy tick's roll and param_5 / param_6 the war and war + bonus chances: roll below
  int(param_5 x f) leaves any war open, below int(param_6 x f) only an easy one, above it none (local_947 / local_948).
  So savings make a war more likely to be wanted (corrected 2026-12-11; this line first read it the other way).
- A country with `FUN_14009a4c0` and more than 25000 at +0xfc8 (likely war exhaustion x 1000 or overextension) has
  neither; at war with an ally of the target (`FUN_140a68d50` on the target's allies at +0x1b88), neither.
- The strength caches (`FUN_14093ca70`, +0x96c8 / +0x96d0) feed the comparison that follows.
Next: the karma block (KARMA_FOR_OFFENSIVE_WAR, KARMA_TOO_LOW, KARMA_JUST_RIGHT_LOW/HIGH, half-way thresholds), the
regiment, manpower and loan checks, then the caller that sends the declaration.

**The war evaluation's early exits, in order** (read 2026-12-09; each `return` means no war). "Not easy" is the flag
set when the country is not strong enough by the treasury-scaled threshold above.
- Overextension (country +0xe48 / 1000, literals 0.25 and 0.5 from the exe): above 25% the war goes on only if the
  target has provinces the actor may take (`FUN_140098840`); with a mix of provinces, above 50% no war.
- Stability (+0xbd8) below a fixed value (`FUN_1400cfb50`, not read) and not easy: no war.
- Occupation (`FUN_1403747b0`): no war while too much of the actor is occupied, unless `FUN_140129340` says the
  target is the occupier.
- Karma, for countries with the karma mechanic (`FUN_140a7e650` on +0xf30), karma = +0xfd0 + KARMA_FOR_OFFENSIVE_WAR
  (-10): by personality (`FUN_140099e80` / `FUN_140099e00` / `FUN_140129220` / `FUN_140099ec0` on +0x3d8) no war below
  KARMA_TOO_LOW, below (KARMA_JUST_RIGHT_LOW + KARMA_JUST_RIGHT_HIGH) / 2, below KARMA_JUST_RIGHT_LOW, or below
  (KARMA_TOO_LOW + KARMA_JUST_RIGHT_LOW) / 2.
- Regiments: with fewer than 20 regiments (`FUN_140d721c0` x 1000 < 20000) and not easy, no war when the army
  (`FUN_14034a0b0`) is below half the force limit (`FUN_14093d750` → `FUN_140347b60`).
- Manpower (+0xdb8 of maximum +0xdbc): at war (+0x1c80 > 0) no new war below a fraction (`FUN_1400cfb50`); never
  below 25% (0xfa / 1000) when not easy.
- Loans (`FUN_14033d690`): more than 1 loan and only "possible", or more than 4: no war.
Then validity, transport capacity, revolts, war exhaustion and the antagonism score (not yet read).

**The war evaluation's later checks and the score** (read 2026-12-09; literals read from the exe):
- No war within 5 x 24 = 120 days (`141fc232c` = 5) of the date the relation stores at +0x34 (`FUN_140a6fd50`).
- The casus belli / war goal object (`FUN_140500480`, valid by `FUN_14050a0a0`).
- Without a casus belli (`FUN_14011ed20`) both countries need ports (+0x1c74) or the target must be reachable over
  land (`FUN_140098840`, `FUN_1403819f0`, adjacency at province +0x4c0, `FUN_140a0f140`); then transport capacity:
  ships (`FUN_140d73290`) at least min(regiments of either side) / 5, clamped to 5 – 15; then a path for the army
  (`FUN_14014cc10` / `FUN_14014e3d0`).
- Revolts: no war when +0xd10 (unrest-ish x 1000) is 3000 or more, or modifier 0xb of the military cache is 3000 or
  more, unless "easy".
- Large countries (`FUN_1403d7f90`) and the emperor have extra exits; a country with +0x19e8 set (likely at war
  already) and not easy does not start another.
- **Score.** s starts from the antagonism value (the AI's hash map at +0x4e8 by target, + 200 with a war goal, + 400
  when `FUN_1403b9120` and the actor is the emperor, + 200 when the target is its overlord's... (+0x18f0)). Then:
  - if the border distance (`FUN_1402d21e0`) exceeds max(`FUN_140350150`, DIPLOMATIC_INTEREST_DISTANCE 150) / 1000,
    s /= 8 (integer);
  - without a casus belli: x 0.5 with no allies of the count tested, x 1.5 with more than one;
  - opinion o of the target: s - (o <= 0 ? o / 20 : o x 0.5) + military cache modifier 0xb / 1000 x 7.5;
  - each of the two relations: -20 (`FUN_140a68d50`), -10 (`FUN_140a68ba0`), -30 (`FUN_140a69930` with +0xe34 below
    the define at `14233dbcc`);
  - feasibility `FUN_140131340` (gives a ratio r, capped at 0.8 when above 0.8), then x `FUN_14010f1e0(2, r > 0.5 ? 2
    : 4)`;
  - religion: same religion x 0.75 (unless +0x28a8, which doubles, or the personality `FUN_140099e40`); same group with
    that personality x f (the treasury factor); different group x 2;
  - personalities: x 1.3 (`FUN_140099e40`), x 0.5 (`FUN_140099e00`), x 0.5 (`FUN_140099e80`), x f (`FUN_140099ec0` or
    a flag, with `FUN_14040d2b0`); x 3 when the target is the actor's +0x18f8 (likely its rival-or-claimed overlord).
  - Then a loop over the actor's war list (+0x1280) follows (not read).
Not yet read: the base antagonism map's filler, `FUN_140131340` (the military feasibility), and the caller that turns
the score into a declaration.

**How the war evaluation becomes a declaration** (traced 2026-12-09):
- `FUN_14013d4c0` is each AI's diplomacy tick ("Checking diplomacy for"). It sets the next tick to 10 + hash % 15 days
  (minister +0x20), then draws roll = hash % 10000 (`FUN_1414c71b0` on the minister's random state, or the
  gamestate's +0xb90 when `DAT_1423581c0` is clear) and the two war chances:
  - war = AGGRESSIVENESS (200), easy war = AGGRESSIVENESS_BONUS_EASY_WAR (300), out of 10000;
  - x 10 each when country +0x2891 is set, x 10 again when +0x1fc8 (`piVar38[0x7f2]`) is below 2 (literal 10.0);
  - with the strategy flag +0x11d: war x 0.5, bonus / 1.5;
  - `ai_diplomat`: both x 0.5; `ai_capitalist`: war / 1.5, bonus / 1.25; `ai_militarist` (and one more personality):
    x 1.5 (bonus x 1.25 for the second);
  - x the product of four country values at +0x498 / 1000 (likely the ai war modifiers of the four personality or
    idea slots, not yet named).
  It calls the pass `FUN_14013b810(minister, roll, war, war + bonus, ...)`, sorts the wish list (`FUN_140142020`),
  runs the executor `FUN_14012b1f0`, and when the minister's war flag (+0xa7d) is set and the country is not already
  preparing (+0x5f3), hands the best war target to the strategy (`FUN_14018fa00(target, easy, possible, ..., cb flag)`).
- `FUN_1401340c0` (called per target from the pass) gets the casus belli (`FUN_1403c33e0`), scales the two
  thresholds by sqrt(max(cost, 66,000) x 2^-15) (`FUN_141a4722c`, literal 3.0517578125e-05), calls the evaluation
  `FUN_14012e160`, and keeps the best positive score at minister +0xa80 with the target at +0xa76 and its flags
  (+0xa84 possible, +0xa85 easy, +0xa86, +0xa87, +0xa88).
So an AI declares on its best-scoring target when the 10000-roll falls under its war chance (2% a tick at base, ~1.5
ticks a month per the define's comment) and the target passed every exit above. Still to read for a port:
`FUN_140131340` (the military feasibility that yields the ratio r), `FUN_14018fa00` (the strategy's war preparation
and the actual declaration), and the antagonism map's filler.

**The declaration itself** (traced 2026-12-09):
- `FUN_14018fa00(strategy, target, possible, easy, ...)` only records the plan in the AI strategy (+0x214 target,
  +0x21c – +0x221 flags, +0x228 the date) and, per country with a spy network on the actor, may reveal it: revealed
  when (day hash + 2017 x tag) % (100 - SPY_NETWORK_DISCOVER_WAR) + SPY_NETWORK_DISCOVER_WAR < network / 100 (posted as
  command 0x3514 via `FUN_1400bfe50`). It declares nothing.
- The war is declared later in the diplomacy tick `FUN_14013d4c0` from the country's planned target (country +0x5ec,
  flags +0x5f3 – +0x5fa, the plan's start date +0x2728):
  - the plan is dropped when its start date is in the future, or the subject/overlord state (+0x5f9 vs the target's
    +0x18f7) changed;
  - it waits until at least 2 months (plus the days counted from a month table) have passed since the plan started;
  - it re-checks the feasibility `FUN_140131340` and drops the plan if it fails;
  - optionally, with a 1 in +0x480 chance per tick and when no army is already marked (+0x4c6), it first takes a
    different action on a province from the country's list at +0x470 (vtable `141c7ee60`, valid by `FUN_14054d2a0` /
    `FUN_14054b200`, sent when `FUN_1403ae8f0`'s score beats the literal at `141c32f60` or `141c32f7c`);
  - otherwise it builds the declaration `FUN_140500480(actor, target, 0, today, casus belli)`, and when it is valid
    (`FUN_14050a0a0`, `FUN_140508db0`) posts it (`FUN_1404e9930` → `FUN_1400bfe50`), then clears the plan.
With this, the war path is traced from the roll to the posted declaration; for a port, `FUN_140131340` (feasibility:
reads MIN/MAX_LIBERTY_DESIRE-named defines, logs "Checking easy war...", personalities) is the one large piece left,
plus the antagonism map that seeds the score.

**The declaration check** (`FUN_140508db0`, read 2026-12-11; also behind the war goal's `FUN_14050a0a0`). The posted
declaration and the war evaluation's war goal object both pass it; each refusal has a localisation key:
- CANNOT_DECLARE_WAR_FIRST_MONTH: before the game start (gamestate +0x1df4) + DAYS_TO_DECLARE_WAR (30) x 24 hours,
  unless gamestate +0x23a9. Mercator applied it to the player only; the AI declared from day 1.
- NO_WAR_WHEN_REGENCY (a regency council; exceptions behind `FUN_140a6ad70`, `FUN_1403d79f0` +0x118 and the
  government's +0x58b with `FUN_1409759c0`), IS_BANKRUPT (BANKRUPTCY_DURATION x 8760 hours after +0xe00).
- PEACE_IN_EMPIRE_NO_WAR, NO_WAR_ON_EMPIRE(_FIRST_MONTHS), ALREADY_WAR_EMPIRE: the empire's members.
- SUBJECT_TO_LOW_LIBERTY (HIGH_LIBERTY_DESIRE with MIN / MAX_LIBERTY_DESIRE), NO_WAR_WITH_SUBJECT_OF_SUBJECTS,
  WEUNCONDITIONALLYSURRENDERED (the relation's truce date +0x38), ATWARWITHUS, NO_WAR_ALLIED, NO_WAR_TRADELEAGUE_BUDDIES.
- NO_WAR_FIGHTING_WAR_TOGETHER (relation +0x1c, unless the target is the actor's overlord), NO_WAR_TRANSFER_TRADE_POWER
  and NO_WAR_STEER_TRADE (when neither is a subject), IS_GUARANTEE_NO_WAR (the actor guarantees the target).
- JOINED_RECENT_WAR: while at war (+0x289b), a war of the actor's begun after today minus one month
  (`FUN_1414c8030(date, -1)`); IS_IN_INDEPENDENCE_WAR.
- NO_WAR_TROOPS_IN_FOREIGN_AS_VASSAL, NO_WAR_ALLIED_OVERLORD (allied with the target's overlord or its top overlord),
  then `FUN_1402f1590` and `FUN_1404ebdb0` (not read).
Ported as `preview_ai_can_declare` (eu4_preview_ai_threat.hpp) for the AI's targets and its planned declarations.
Effect over ten years: 314 -> 288 declarations; 1445 still 49 against EU4's 11 (4 outside Japan's sengoku), the
first EU4 war being 1445-03-12.

**Why Mercator declares more wars** (open, 2026-12-11). EU4's study campaign starts 101 wars in 1445 - 1455 (70
cb_conquest, 17 cb_sengoku), about 10 a year; Mercator 27 a year, evenly across country sizes (attackers 0 - 4
provinces: 42 against 110; defenders 0 - 4: 86 against 243), with comparable claims (2,868 against 3,213 in 1456). The
funnel over 3.3 years: 46,336 ticks, 2,165 rolls under the war chance, 1,578 actors past the exits, 3,478 targets, 119
plans, 111 declarations. Checked and not the cause: the casus belli value that scales the thresholds (only raises
them, x int(sqrt(value)) with value at least 2.02), the plan's preparation (`FUN_14018fa00` only stores it), the
static AI flag (no country static), the maintenance slider (EU4's AI keeps 560 of 665 armies at 0 in 1446 as well).
The lead: EU4 has more alliances (336 on 1445.1.1, 432 in 1446, about 478 from 1448) than Mercator (295, 323, about
360), and every ally the declaration would call in lowers the feasibility.

**What was found (2026-12-11, later).**
- Alliances: the acceptance's DIPLO_AT_WAR -1000 (and the powerful-allies term and the distance divisor / 5) are gated
  on the two not being allied (local_420 = `FUN_140a68d50`); Mercator cancelled an alliance whenever an ally attacked
  without it (168 of 175 breaks). Fixed: about 1,100 breaks in ten years -> 23, alliances 361 -> 422 (1456).
- At war: `FUN_1401340c0` evaluates no target while the actor's at-war flag (+0x289b, the 8-byte getter
  `FUN_14009a3f0`) is set, unless the target is its +0x18f0 country; the tick drops a plan under the same test.
  Mercator let easy wars through. Ten years: 296 -> 244 declarations.
- The roll's two flags: roll < war x f leaves both clear; war x f <= roll < (war + bonus) x f sets local_947 (the
  feasibility's param 4, "Checking easy war..."); above that local_948 too (param 5: r >= 0.8 and L >= 0.7), which the
  evaluation mostly turns into a return (line 585: actor with allies at least the target's x 1.25, relation bits clear).
  The easy branch: a target among the actor's historical rivals (+0x2178) or with `FUN_14040d2b0` (DLC table, religion
  +0x58b, government attribute; not ported) that the actor lacks passes to the usual test; otherwise N >= 0.75
  (`141dc15b4`), L >= 0.5, and N >= 0.85 (`141dc15dc`) when the actor's cities (+0x1fc8: provinces with the city bit 0x10
  at +0x958, set when a colony completes) / 3 are fewer than the target's.
- The evaluation's exits are gated on local_938 (a government mechanic: `FUN_14009a4c0` with +0xfc8 >= 75000, or
  `FUN_1407ac7f0` with `FUN_140362990` < 40000), not on the roll: stability below 0, war exhaustion (+0xd10) or
  global_unrest (modifier 0xb) above 2999 thousandths, the rebel ratio `FUN_140359f20` (+0x1988 over the army) above 99
  (not ported), and - only when the actor's strength with allies (+0x96d0) is at least DAT_141fd3868 (1.25) x the
  target's (+0x96c8) - fewer than 20 regiments with an army below half the force limit, manpower below 25%, more than 4
  loans, or more than 1 loan in the easy band (Mercator had the loan test inverted).
- Fabrication: EU4's claims held by countries other than natives grow 22 (1444.12), 159 (1445.3), 289 (1445.6), 934
  (1445.12), 1,414 (1447), 1,922 (1450); the native mission native_build_army_mission (army at the force limit; a claim
  on every neighbour) adds 143 - 341 more, in Mercator as in EU4. Mercator fabricated 525 by March 1445. Fabricating is
  one of the actions the poster weighs (one per tick) and, having a power cost, it carries the usage factor; ported
  (eu4_preview_ai_claims.hpp). Mercator now: 689 fabricated by 1446, 839 by 1456 (claims 2,355; EU4 2,868).
- Spy networks (not ported): EU4's diplomats are mostly busy: the saves' diplomacy_construction missions hold 559
  spy_network and 137 improve_relation on 1444.12.1, 881 and 652 on 1445.6.1, 816 and 693 on 1446.1.1; 896 relations
  hold a spy network on 1446.1.1 (median 1,036). Mercator's diplomats are free of the first kind, so its AI sends more
  of everything else early on. Spy networks also feed SPY_NETWORK_SIEGE_EFFECT, SPY_NETWORK_AE_EFFECT and the war plan's
  reveal (SPY_NETWORK_DISCOVER_WAR).
- Ten years with all of the above: 186 declarations (EU4 101); 1449 - 1456 at 6 - 14 a year as in EU4, 1445 - 1448
  still 22 - 31 (EU4 11 - 14).

**The military feasibility `FUN_140131340`** (outline, 2026-12-09; literals read from the exe):
- It builds both sides' coalitions: the actor and the target, then every country the war-declaration object
  (vtable `141c80d90`, `FUN_140503e70`) says would be called in (`FUN_1405066c0`), adding each one's strength through
  `FUN_140130d30` / `FUN_140131220`. When the target is the actor's overlord, the actor's liberty desire
  (`FUN_1403ca1a0`, clamped to MIN_LIBERTY_DESIRE – MAX_LIBERTY_DESIRE) at the maximum sets an independence flag.
- Strengths are scaled by four per-country values at +0x494 / 1000 (as the war chances use +0x498).
- Two shares come out: L = our side / (our side + theirs) for one strength, N = the same for a second (from the
  strength cache +0x12d8 / `FUN_14093c790`); the int outputs are round(L x 1000)-style values for the caller.
- The ratio r = (4 N + L) / 5, or (9 N + L) / 10 for the emperor / independence cases; L below 0.2 fails.
- Feasible when r reaches a threshold: 0.6 (0.45 when the country is weak by force limit or manpower, a flag set
  from +0x1b7 vs half of max manpower +0xdbc and `FUN_14009a4c0` / +0xfc8 / `FUN_1407ac7f0` checks),
  -0.02 when re-checking a plan, then by personality: militarist -0.03, capitalist +0.05, diplomat +0.1; for the
  emperor or independence: -0.04 one time in 9, and for independence also -0.6 one time in 32.
- "Easy" (param 5) needs r >= 0.8 and L >= 0.7. Without a plan the "Checking easy war" branch also requires the target
  to be in the actor's list at +0x2178 (unless game rule +0x2150 → +0x34 is 2 or 3), and fails when N < 0.75 or L
  below the first threshold, or the actor's +0x1fc8 / 3 is below the target's while N < 0.85.
Remaining for a port: the strength terms inside `FUN_140130d30` (which army and navy measures count) and the
coalition rule `FUN_1405066c0`.
- `FUN_140131220(sides, country, s)` stores each country's signed strength in a map keyed by tag (FNV-1a): the
  target's side is negated (xor with the sign mask `141dc2690`), and a country already in the map keeps the value of
  larger magnitude, with an enemy entry never replaced by a friendly one.
- `FUN_140130d30(sides, country, enemy)` returns the strength as a float in XMM0, which Ghidra's decompile drops
  (shown as void); it uses the subject's liberty desire (`FUN_1403ca1a0`) against MAX_LIBERTY_DESIRE when the country
  is a subject of either side, the two border distances `FUN_1402d2250`, the country's army list (+0xde8) and
  `FUN_14033eb70`. Reading its arithmetic needs the disassembly, not the decompile.

**`FUN_140130d30` read from the disassembly (2026-12-09).** It returns a country's weight w in the war (how much of
its strength counts for its side), not a strength. Inputs: the sides record (actor A at +0, target T at +8, a flag F at
+0x10) and E (the country is counted for the enemy). Literals from the exe.
- w = 1 for A itself, and for T when F is clear.
- Base b: when the country is a subject of A or T, with liberty desire ld (`FUN_1403ca1a0`, clamped to
  MIN_LIBERTY_DESIRE – MAX_LIBERTY_DESIRE, x 1000): b = 1.3 - ld / 1000 x 0.01, then b = 0.2 if below 0.2, else
  min(1, b). Otherwise b = 0.7 when neither E nor F, else 0.9.
- Distance d: with F set, from the country's per-country ushort tables at +0x2398 / +0x23b0 (x 1000, the smaller of
  the two looks-ups for A and T); with F clear, the larger of the two border distances `FUN_1402d2250` to A's and T's
  +0x14b0. Then x = (d x 1000 / OVERSEAS_DISTANCE) / 1000 + 1 (integer division; -1 when the define is 0), and
  b = b / x for an enemy (E), b = (b / x + b) x 0.5 otherwise.
- Armies: n = the country's armies (+0xde8) without the flag +0x27; t = max(0.2, 1 - n / `FUN_14033eb70`(country)).
- w = (1 - (+0xd10 / 1000) x 0.015) x t x b; x 0.9 when +0x1988 > 0 (already at war); x 0.8 (E) or x 0.5 when +0x289b
  is set.
- Then, unless the gamestate's per-country table (+0x1d48) is non-empty with a zero for the country, or E is set:
  x 0.9, and when F is set also x 1.4.
`FUN_140131220` keeps each country's largest |w|, negated for the enemy side; the feasibility then sums the sides'
military strength weighted by these w (the shares L and N above). Left before a port: which strength measures the
sum uses (the code between the coalition loop and the shares), and the coalition rule `FUN_1405066c0`.

## The threat list (`FUN_140189e70`, ai_strategy.cpp:0xf11 "RebuildThreatList"; traced 2026-12-09)

The log strings' references resolve through `StringRefsFile.java` (strings passed in a file; the batch file eats `%s`
on the command line). Adders: threat in `FUN_140189e70`, befriend `FUN_14017ecb0` (line 0x4c2), antagonize
`FUN_14017f220` (line 0x4fe); all three post through `FUN_14017fa80(strategy, +200, +0xe0, country, value)`. The threat
list is rebuilt from CalcObjectives `FUN_140184360` (line 0x9f9). For the AI country A (n_A provinces, +0x1344) and each
other living country B with provinces (or of type 7), not A, not the rebels / natives tags:
- **Skips:** B's relation with A (A +0x1510 + B x 0x48) holding the `FUN_140a6ade0` condition and an attitude object
  with +0x118 / +0x11b unset, +0x11a set, A's opinion of B negative and B's +0x1fc8 above A's; B in a list at +0x2148
  holding A (unless gamestate +0x2150 +0x34 is 2 or 3); n_A / n_B above 3.0 while B's strength ratio is below
  `141fd3a98`.
- **Strength ratio:** r = (B's strength +0x96c0 + 1) / (max(A's strength, `1423582d0`) + 1), in 15-bit fixed point,
  capped at 4.0 (0x20000); factor = r x `141dc14cc` x 1000 + 0.5 (floored when negative), applied x / 1000.
- **Base:** `FUN_14018f0b0` (+50,000 when B is the emperor at gamestate +0x1b50); +100,000 when the relation's flag
  0x45 bit 8 is set. Then minus the opinion `FUN_140383db0(A, B, modifier 400 of the static table)` x 1000 x
  (`141c332d8` for the emperor, else `141c3331c`) / 1000, doubled and + n_B x 1000 when B borders A (the gamestate
  border table +0x1d48 non-empty and B's entry non-zero).
- **Adds:** +50,000 same religion group (+0x1228), +25,000 same group's +0x88, +40,000 different religion (+0xf30 +0xd8)
  not accepted by `FUN_14036e300`; +50,000 x min(n_B, 4) when A has a claim-like condition on B (`FUN_14036e510`) and
  not the reverse; when bordering and the date gap to the relation's +0x34 is below 100 days: x (1 + (100 - gap) / 100).
- **Coalition branch:** when B's opinion entry of A (+0x23b0, x 1000) is at most the define `14233dbc8` / 2 (and both
  have +0x1c74 above 0): + 25 x A's +0x1c38[B] + 100,000, x 1.5 for a province of B in A's +0x338 list and x 1.5 when
  `FUN_140a1def0` holds. Otherwise the score is scaled by (cap - opinion) / cap with cap = min(7 x n_A, 300) x 1000,
  only when n_A < n_B and B is stronger, else 0.
- **Post:** values above 1,000 are added (rounded to the nearest 1,000, / 1000) and summed for the log.
Constants read (2026-12-09): `141dc14cc` = 1/32768 (the fixed-point to float step, so factor = r x 1000 + 0.5 with r
the real ratio); `141fd3a98` = 0.5 (16384 in 15 bits); emperor opinion weight `141c332d8` = 5000 (x 5), otherwise
`141c3331c` = 1000 (x 1); `1423582d0` is a runtime minimum strength, 0 in the static image. `FUN_14018f0b0` is noise:
0 unless gamestate +0x23a3 is set, then (rand % 400 - rand % 400) x 1000 from `FUN_1414c7420`, so with that flag off
the threat list is deterministic. `14233dbc8` is DIPLOMATIC_INTEREST_DISTANCE. Still to read for a port: the opinion
call `FUN_140383db0` with static modifier 400, the strength cache `FUN_14093c790`, and the befriend and antagonize
adders, which follow the same shape.

**The threat list's two inputs (read 2026-12-09).**
- `FUN_140383db0(A, B, modifier)` returns the current value / 1000 of one opinion modifier in A's relation with B (the
  relation's modifier list at +0x308 / +0x318, matched by the modifier pointer at +0x10, value at +0x20). The pointer is
  field +400 (bytes) of the static object at `14233ff08`; since the term is opinion x -weight, a negative modifier raises
  threat, so this is likely aggressive expansion (`aggressive_expansion`, opinion -1 per point, in
  00_opinion_modifiers.txt). The save stores AE as the `aggressive_expansion` entries of each `active_relations`.
- `FUN_14093c790` (the strength cache +0x96c0): the sum over the country's armies (+0xd18) of each army's strength
  (`FUN_140d46800`), kept only while the running sum stays above `1423582d0`. An army whose unit type (`+0x220`) was
  unlocked fewer than `14233fba8` months ago (the gamestate date in months minus the technology's date, via the month
  table `141c3a5c8`) counts x (0.25 + 0.75 x months / define). The defines map names `14233fba8`
  CONDOTTIERI_MIN_DURATION, which is doubtful for this use; to be checked before a port.
Port order: army strength `FUN_140d46800`, then the threat list, checked against the saves' `threat` values (capped at
400); befriend and antagonize after.

**Army strength (`FUN_140d46800`) and regiment strength (`FUN_140ae0f00`), read 2026-12-09.** All fixed point x 1000.
- Regiment: s = men (+0x28) x M x D x Dr x U, each factor floored at 0:
  - M = MORALE_STRENGTH_FACTOR_POW0 (6.233) + POW1 (2.057) x (m - 4) + POW2 (0.082) x (m - 4)^2, m the country's max
    morale (+0x9878), or with the flag param_5 the larger of 5% of it and the regiment's current morale (+0x2c);
    TAYLOR_ORIGIN 4;
  - D = DAMAGE_STRENGTH_FACTOR polynomial (1 + 0.34 x (x - 1) - 0.112 x (x - 1)^2) inside `FUN_140ae01d0`, cached
    per unit type (not read in detail);
  - Dr (only when `FUN_140adcb50` holds, likely the drill mechanic): 1.064 + 0.138 x (d - 0.5) + 0.022 x (d - 0.5)^2
    with d = drill (+0x30) / ARMY_DRILL_MAX (100); DRILL_STRENGTH_FACTOR_*;
  - U = `FUN_140ae1330`, a per-unit-type factor, cached (not read).
- Army: the sum of its regiments (x 0x8000 / 1000 into 15 bits). When the army stands in a province whose supply
  (`FUN_140d40790` with 299) falls short of the share of men in units of category 1, the sum is scaled by
  1 + (share - supply) x INSUFFICIENT_SUPPORT (-1.0). The leader (+0xd8) only feeds param_6 (the best pips). With
  param_5 attached armies in the same province are added.
- The months define `14233fba8` really is CONDOTTIERI_MIN_DURATION (18) by address; whether the exe reuses it here
  for "new unit type" or the map is off by one entry is left open (a value check against a save would settle it).
Still to read for the threat port: `FUN_140ae01d0` and `FUN_140ae1330` (both per unit type).

**The per-unit-type strength factors (read in outline 2026-12-09).**
- `FUN_140ae01d0` (D in the regiment formula, cached per unit type): two pip sums from the unit type, fire
  ((+0x24 + +0x28) x FIRE_PIP_MULT) and shock ((+0x2c + +0x30) x SHOCK_PIP_MULT), each with morale pips
  ((+0x1c + +0x20) x MORALE_PIP_MULT) added, converted by `FUN_140aeddf0` and rounded (x / 32768 x 1000 + 0.5). Then the
  damage polynomial (DAMAGE_STRENGTH_FACTOR_*, origin 1) of (1 + fire_damage 0x106) / (1 + fire_damage_received 0x108)
  scales the fire part, and the same of shock_damage 0x107 over shock_damage_received 0x109 the shock part; for nomads
  NOMAD_PLAINS_SHOCK_BONUS / NOMAD_NON_PLAINS_SHOCK_PENALTY by terrain. Per category it then applies
  infantry_fire 0x178 / infantry_shock 0x17b, cavalry_fire 0x179 / cavalry_shock 0x17c, artillery_fire 0x17a /
  artillery_shock 0x17d (with backrow_artillery_damage 0x11b), and morale_damage 0x1df over morale_damage_received
  0x1d5; native ferocity (NATIVE_FEROCITY_IMPACT) for natives.
- `FUN_140ae1330` (U): the same morale and damage ratios without the pips.
- `FUN_140adcb50` (gates Dr): false unless the regiment type's virtual +0x60 holds and the drill mechanic is enabled
  (`14233ff24`, a DLC or rule flag); true for non-category-1 units, otherwise a further test.
Mercator has all inputs (unit pips, these modifiers, max morale, drill), so this chain is portable; it is the next
code step for the threat list, then the threat list itself checked against the saves' `threat` values.

**D in full (`FUN_140ae01d0`, read 2026-12-09).** defines.lua documents the idea (the comment above
COMBAT_PIP_IMPORTANCE): fire_phase = COMBAT_PIP_IMPORTANCE (1.04573) ^ (FIRE_PIP_MULT (3) x (offensive_fire +
defensive_fire) + MORALE_PIP_MULT (2) x (offensive_morale + defensive_morale)), the same for shock with SHOCK_PIP_MULT.
`FUN_140aeddf0` is that power, an integer exponent by repeated squaring in 15-bit fixed point (the base at
`142357d68`, filled at run time from the define); each phase is rounded to thousandths (x / 32768 x 1000 + 0.5).
- fire_phase x= damage poly of (1 + fire_damage) / (1 + fire_damage_received); shock_phase x= damage poly of
  (1 + shock_damage) / (1 + shock_damage_received), x the nomad terrain term when it applies; both x the morale poly of
  (1 + morale_damage) / (1 + morale_damage_received) (the poly is DAMAGE_STRENGTH_FACTOR_*, origin 1, floored at 0).
- The unit's category (+0x10: 0 infantry, 1 cavalry, 2 artillery) picks the fire and shock values: the technology's
  base (country +0x2440: infantry +0x38 / +0x44, cavalry +0x3c / +0x48, artillery +0x40 / +0x4c) + the modifier
  (infantry_fire / _shock, cavalry_fire / _shock, artillery_fire / _shock); artillery's are x (1 + backrow_artillery_damage).
- D = shock x shock_phase + fire x fire_phase, then x `FUN_140adb070` (a per-unit-type factor, not read) and a call
  `FUN_1403c77c0` at the end (not read).
- `FUN_140adb070`: x (1 + the category's combat ability: infantry_power 0x46, cavalry_power 0x47, artillery_power
  0x48; ships 0x49 - 0x4c). `FUN_1403c77c0` at the end is a trade-value tooltip call (TRADE_BASE_VALUE) whose result
  does not feed the strength. The strength chain is now read in full; the port goes into
  eu4_preview_military_sim.hpp beside `preview_navy_strength`, using the military modifiers already built in
  eu4_preview_military.hpp. Its only check is end to end, through the saves' `threat` values.

**Threat list inputs identified (2026-12-09).** The army strength chain is ported as `preview_ai_land_strength`
(eu4_preview_military_sim.hpp, dumped as `ai_land_strength`). The rest, from the docs and new decompiles:
- +0x1228 is the religion and +0x1228 +0x88 its group: +50,000 same religion, +25,000 same group. +0xf30 +0xd8 is the
  culture group; +40,000 when they differ and `FUN_14036e300` (accepted culture, through either side's secondary
  culture) fails. (Correcting the reading above: "religion" there was the culture group.)
- +0x2148 is the historical friends list (`FUN_1403c4e90`): B skips A when A is its historical friend.
- +0x1fc8 is the number of revolts (the skip compares revolts).
- `FUN_14036e510(A, B)`: B holds a usable casus belli on A. It reads B's relation to A (+0x1510 [A]) and its CB list
  (+0x50); a CB whose +0x230 is set counts outright, and otherwise when A's provinces are at most MAX_ANNEX_SIZE or the
  war-goal estimate (`FUN_140975d40` / `FUN_140979060`) is at most MAX_WARSCORE. With the null tag `---` it returns 0,
  so the opening skip test is always true. Term: +50,000 x min(n_B, 4) when B has a CB on A and A has none on B.
- +0x2398 / +0x23b0 are the per-country distance tables (ushort, x 1000): the "coalition branch" above is the
  near-country branch. With both countries coastal (+0x1c74 > 0) the reach is DIPLOMATIC_INTEREST_DISTANCE / 2,
  otherwise 0 (bordering only). Near: + 25 x A's +0x1c38[B] + 100,000 (x 1.5 twice, below). Far: x (cap - d) / cap,
  cap = min(7 x n_A, 300) x 1000, only when n_A < n_B and B is the stronger; else 0.
- `FUN_140a1def0(A +0x14b0, B)`: B owns a province adjacent (the +0x168 neighbour list, type 3 excluded) to the province
  at A's +0x14b0 (likely the capital): x 1.5.
Still unidentified: A's +0x1c38[B] (an int per country), A's +0x14b0 +0x338 list, the relation flag 0x45 bit 8
(+100,000), `FUN_140a6ade0` (a relation test in the first skip) and the gamestate per-country table +0x1d48 (the border
doubling and the date term).
- +0x1c38 identified (`FUN_14040e770(country, province)`, the per-province neighbour pass; arrays sized per country in
  `FUN_1402e3ac0`): for each neighbour (province +0x28 +0x168 list) of an owned province whose owner (+0x468, else +0x488)
  is another country X, +0x1c38[X] += 1000. So it counts province-to-province borders with X, and the near term is
  25,000 per shared border + 100,000. The same pass fills the neighbour list +0x1a90 (bitset +0x1af0) and +0x1c50[X] +=
  the bordering province's development (+0x3e4, plus a native tribe's administrative development at its capital).
- Gamestate +0x1d48 (one int per country, cleared by `FUN_14076b300`): every reader tests "the table is non-empty and
  the country's entry is 0" (`FUN_14075cb10`, `FUN_1402cd5a0`, `FUN_140289670`), a country predicate used as a gate.
  Likely "is a human player" (0 for players). In the threat list the opinion term is doubled (plus n_B) and the date
  term applies only when B is not such a country; in an observer run no country is, so both apply to everyone. To be
  confirmed against the England1444 save (England played): England's threat values should then differ in shape.
- Country +0x14b8 is the capital's id (compared with a province id in `FUN_14040e770`), so +0x14b0 is the capital's
  province object. Its +0x338 holds a list of objects each naming a country (virtual +8); the capital's owner always
  appears there (`FUN_1403771b0` returns no start army without it), so likely the cores on the capital. Threat x 1.5
  when B holds a core (likely) on A's capital, x 1.5 when B borders A's capital (`FUN_140a1def0`).
Still unidentified: the relation flag 0x45 bit 8 (+100,000) and `FUN_140a6ade0` (a relation test in the first skip).
- Relation flag +0x45 bit 8 is "owns core provinces": the diplomacy tooltip `FUN_14038e6e0` prints
  `DIPLO_OWNS_CORE_PROVINES` when it is set on a country's relation to another (also read by the trigger
  `FUN_140c686f0`, triggerimplementation.cpp:0x4f4d). Threat +100,000 when B's relation to A carries it; which side owns
  the other's cores is to be settled against the saves (A owning cores of B is the likelier reading).
- `FUN_140a6ade0(relation)`: a subject link. It looks the relation's target up in a map at +0x128 and checks the entry's
  +0x18 country; its callers sit beside the subject-cancelling texts (`CANCELVASSALNOPOSSPRES`, `VASSAL`). In the threat
  list's first skip, A's relation to B being such a link (likely B is A's subject or overlord), with the attitude
  object's flags, A's negative opinion of B and B's revolts above A's, skips B.
All the threat list's inputs are now identified; the port (with `preview_ai_land_strength`) is the next code step,
checked against the saves' `threat` values (cap 400).

**The border distance tables (+0x2398 / +0x23b0), traced 2026-12-09.** Written only by `FUN_1402d2120(country, other, d1,
d2)`, which `FUN_1402d0b30` calls both ways with the same pair (symmetric); read by `FUN_1402d21e0(country, &out, other,
which)` as ushort x 1000 (0 when the tables are empty). `FUN_1402d0b30` takes the minimum over pairs of provinces of the
two countries (each side's own provinces +0x1338 and those of its subjects in +0x1a18 whose relation object has +0x151
set): 0 when the provinces are neighbours (the province's neighbour hash set +0x28 +0x180), else the map distance
`FUN_14088a1a0` / 1000 (integer). d2 (+0x23b0) is the minimum over all pairs; d1 (+0x2398) only over pairs where neither
province fails the capital-reach test `FUN_1409fabe0(province, capital, 1)` (an overseas test). The threat list reads
d2. To port: `FUN_14088a1a0`'s metric against Mercator's `preview_province_distance`, and when `FUN_1402d0b30` runs.
- `FUN_14088a1a0` (the map distance): 0 for the same province; otherwise, on the flat map (map +0x31 clear),
  `FUN_14088a390` gives dx^2 + dy^2 between the packed short positions at the province table (+0x6c0, stride 0x230,
  +0x7c), dx wrapping at the map width (+0x28: dx = width - |dx| when |dx| > width / 2), and `FUN_14088a230` returns
  int(float(sqrt(d2)) x 1000 + 0.5). (The spherical branch, map +0x31 = 1, is a great-circle distance.) So the border
  distance is the whole-pixel distance between the nearest provinces, truncated. Which positions the +0x7c table holds
  is the open question already noted for the merchants (EU4_AI_MERCHANTS.md); Mercator's closest is its unit positions
  (`army_positions`, positions.txt).

**Threat list ported for checking (2026-12-09).** `preview_ai_threat_list` (eu4_preview_ai_threat.hpp) with
`preview_ai_land_strength`; MERCATOR_THREAT_DUMP=1 writes `t A B threat V` and its terms into the exactness dump, and
tools/eu4_parity/threat_check.py compares with a save. Not yet used by the AI.
- The gamestate table +0x1d48 reads the other way round: non-zero marks a human player (the fit gave the n_B term no
  weight for AI countries, and the 0.75 maintenance floor for entries of 0 is then the AI's). The doubled AE + n_B term
  applies only to a human B.
- England1444_11_13 (day 2): 3,160 pairs in both lists, 281 exact (with the save's cap of 400), 312 within 1; 493 save-
  only, 96 Mercator-only; Mercator's values a median 1.35x the save's. The excess varies by AI (France x 2.3, Austria
  x 2.4, small countries about x 1), uncorrelated with the AI's own strength (-0.15). Candidates: the near term
  (100,000 + 25,000 per border) where many borders, the positions behind the distance table, the strength chain's
  unmodelled terms, and the religion and culture-group tests (Savoy counts as another culture group for France).
- Tests against England1444_11_13 (recomputing from the dumped terms, readings from the code only):
  - the additive terms are right as read: dropping the culture term (275 exact), the near term (75), the religion
    terms (237), the CB term (280), or flattening the near term to 100,000 (219) all lose matches against 281;
  - the strength ratio is where the excess lies: with r = 1 for everyone only 76 match. Solving every pair at once for
    each country's implied strength (log r = s_B - s_A, 608 countries) shows the save's strengths compressed against
    Mercator's: mid-size armies (Denmark 29.5 -> 8.5, Portugal 30.3 -> 9.5, Lithuania 50.4 -> 17.8) about 3x lower,
    one-province countries (Pskov 5.8 -> 19.2, the Irish minors, North American natives) about 2.7x higher. The implied
    strength follows the regiment count (log correlation 0.58) a little better than Mercator's (0.49).
  - So the strength chain is the next thing to check. Unmodelled parts that could compress it: the 18-month discount for a
    newly unlocked unit type (x 0.25 at month 0, applied per army through the country's list at +0x17a0, whose key is
    not identified), the supply term, and the base the threat reads (+0x96c0 is a cache; when it is refreshed is not
    traced, and a cache filled before the start armies would explain small countries counting for more).
- Correction to the implied-strength reading: the pairs link mostly neighbours, so weakly connected regions (Ireland,
  North America) float against Europe and their levels are not comparable. Within Europe Mercator's strengths stand at a
  steady ~0.3x the implied ones (Denmark, Portugal, Aragon, Hungary, Lithuania), so the relative strengths there may be
  right, and the per-AI excess (France x 2.3, Austria x 2.4, Granada x 4, Bourbonnais x 3.5) is still unexplained.
- The strength cache: written only through the military sub-object (country +0x28c0, field +0x6e00) by
  `FUN_1402ee280` (the per-country update that `FUN_14075b0d0` runs for every country), gated on gamestate +0x7484,
  and by `FUN_140773b20` / `FUN_1407760b0` (game setup, called from the loading code `FUN_14081ab20` / `FUN_140776b90`).
  The constructor `FUN_14093c5e0` sets it to -1.0 (invalid; readers then compute it fresh). Which of these last
  wrote it before the 1444.11.13 save, and what +0x7484 is, are not traced.
- Per-AI factor, pair by pair (save / Mercator): Bourbonnais 0.25 - 0.30 on all four pairs (Nevers, Armagnac,
  Auvergne, Burgundy), so a single factor on the AI's side, not a term; Granada 0.23, France 0.43, Austria 0.42; Savoy
  0.36 - 0.68 (not constant). Bourbonnais is a French appanage and France and Austria hold subjects, so the next lead
  is the AI's own strength: whether the army list at country +0xd18 that `FUN_14093c790` sums also holds armies under
  the country's command (subjects', the overlord's) that Mercator's per-owner sum leaves out.
  Tested against the save's subject links: adding the subjects' strength to the AI's leaves 281 exact, adding the
  overlord's drops it to 241, and Granada has no overlord. Ruled out.
- **Found: the per-AI factor is a rescale, not a cap.** `FUN_140184360` (CalcObjectives) passes the fresh list to
  `FUN_14017fc00`, which, when the top entry exceeds 400, sets it to 400 and scales every other entry by k = top x 1e6
  / 400000 (round, then truncate /1000). And the subject skip goes one way: it reads A's own relation record about B
  (A +0x1510[B]), so only A's subjects are skipped; subjects list their overlord (63 of 63 vassal pairs in the save).
  With both: 3,252 shared pairs, 314 exact, 362 within 1, median ratio 0.988 (was 1.35); Granada and Bourbonnais
  match. Still off: France, Austria and England high by about 2x before the rescale, and far partners (Denmark's
  Scotland and Novgorod) missing. Two-way fit of what is left: the AI's side explained most of the error before
  the rescale.
- What is left after the rescale is a per-AI factor that grows with the AI's size. Solving the own-strength multiplier
  that fits each unrescaled save list (203 AIs) gives about 0.5 for one-to-three-province Asian minors (Maguindanao,
  Beiyang, Sulu) and 2.2 - 2.6 for France, Austria and England; log correlation 0.60 with development, 0.54 with max
  manpower, 0.53 with income, 0.51 with Mercator's land strength. Adding subjects' or allies' strength to either side
  loses matches (313 / 297 / 295 against 314). Every army scores about 2.0 strength per regiment in Mercator, so the
  missing part is not in the armies themselves. Both strengths in FUN_140189e70 come from the cache +0x96c0, so what
  the cache held when the list was built (its refresh, FUN_1402ee280 under gamestate +0x7484, and any term added
  there) is the open question; no term is fitted.
- FUN_14093c790 reread in full: the cache is the sum over the land armies of +0xd18 (vfunc +0x80 filter) of
  FUN_140d46800, with only the newly-unlocked-unit discount besides; nothing grows with development. The save's
  regiments all stand at full strength and full morale, so the strength inputs agree with Mercator's. The size factor
  therefore points at when the lists were built (an older cached strength or army set than the save shows), which one
  save cannot settle: comparing two saves of the same game a month apart, or a run of eu4.exe, would.
- Correction: the size factor is not a timing artefact. In France1445_02_02 (83 days on the save's rolls; 3,254
  shared pairs, 102 exact, median 1.14) the same pattern holds and is larger: one-province Asian minors about 0.5,
  Austria 4.1, England 3.5, Poland 3.6 (log correlation 0.57 with development). CalcObjectives clears the list and its
  hash first (FUN_14017b1a0: FUN_140191010(+200), FUN_14008eb80(+0xe0)), so nothing accumulates across rebuilds. The
  factor is therefore in the formula, for a term that grows with A's size, and is still unidentified.
- Not strength: fitting log(Mercator/save) = alpha_A + beta_B over the unrescaled 1444 lists, the 256 countries in both
  roles give corr(alpha, beta) = +0.24 (a strength error enters as S_B / S_A and would give about -1). Big countries
  run high on both sides. The border term reads right: +0x1c38 as 1 per province (x 25) loses matches in both saves
  (279 vs 314 in 1444, 49 vs 102 in 1445). FUN_140189e70 lines reread against the port: AE term, human-only date
  boost (relation +0x34 within 100 days), the reach DAT_14233dbc8 / 2 on both +0x1c74 >= 1, the near distance from B's
  table and the far one from A's all agree. Open: the size-correlated term on both sides; untested inputs are
  +0x1c74 (taken as coastal provinces) and the distance table +0x23b0 (the province positions +0x7c).
- Split by pair kind (1444, unrescaled lists): bordering pairs median 1.06x the save, non-bordering pairs within the
  reach 1.30x, far pairs 0.83x. The excess on non-bordering near pairs holds at every distance from 10 to 70 (no
  trend), and the save falls between the value with and without the 100,000 near term; the near term the save implies
  spreads widely (quartiles 40k / 59k / 115k), so it is not one wrong constant. Big countries have many such pairs,
  which is where the size correlation comes from. Next: which countries eu4.exe counts as near without a border.
- Term combinations retested with the rescale (exact in 1444 / 1445): as ported 314 / 102; without the culture term
  326 / 97; without religion terms 255 / 61; without the border term 279 / 49. The culture test is read right
  (FUN_14036e300: primary culture +0xf30, its group at +0xd8, accepted cultures and accepted group via FUN_1403ec320 /
  FUN_1403ec3c0) and Mercator's groups match common/cultures (piedmontese is Latin, so Savoy differs from France). The
  culture term stays: dropping it is not eu4.exe's rule and loses in 1445. France's own list fits
  (100,000 + cores) x r for Castile, Venice, Genoa and Aragon (116 / 69 / 35 / 73 against 114 / 71 / 36 / 72), as if its
  near term applied but not its religion, culture and border terms; no reading of the code gives that yet.
- The +100,000 term's flag (B's relation about A, +0x45 bit 3) is loaded by FUN_140a65920 from a yes/no key (token
  0x2eab); the save's relation keys are has_culture_group_claim, has_changed, has_core_claim, has_claim and a few more.
  Using the save's has_core_claim in place of Mercator's term: 325 exact (1444) against 320; has_claim 318, none 320.
  Mercator had the direction reversed (A's cores on B's land); now B's cores on land A owns: 1444 324 exact (was 314),
  1445 95 (was 102, after 83 simulated days). Kept for the same-state save; the token-to-key mapping is inferred, not
  read from a token table.
- Tested: the near test on capital-to-capital distance instead of the border distance (a diagnostic dump, removed).
  France's split matches it (England 69 and Burgundy 52 within the reach of 75; Castile 196, Venice 165, Genoa 136,
  Aragon 138 beyond), but over all pairs it loses badly: 208 exact with 1,219 save pairs missing (capital distance),
  303 with 749 missing (bordering or capital), against 324 with 330 missing (border distance, as ported). The far
  branch's conditions (n_A < n_B, B stronger) zero the pairs the save lists, so the border distance stays.
  Also tested with no far zeroing (the near bonus only within a capital distance of 75, otherwise the base terms
  alone): 235 exact; bordering or capital within 75: 313; bordering only: 279; all against 324 as ported. The near
  bonus does reach non-bordering pairs in eu4.exe; the port's reading stays.
- Province positions ruled out: recomputing every pair's border distance from each of map/positions.txt's six
  position slots (save owners, x wrapped at 5,632, neighbours kept at 0, eu4.exe's rounding) gives 318 / 322 / 315 /
  318 / 318 / 323 exact against 324 with Mercator's positions.
- **Found: subjects' land counts in the border distance.** FUN_1402d0b30 builds each side's province set from its own
  provinces (+0x2338), its tribe's land (+0x9a78 +0x28) and the provinces of each subject (+0x1a18) whose subject type
  has +0x151 set: common/subject_types `counts_for_borders` (default yes; no for tributary_state, trade_protectorate,
  cultural_sphere_of_influence_subject). It keeps two minima per pair: +0x2398 skips pairs FUN_1409fabe0 calls
  overseas (different continent and beyond a define), +0x23b0 (the threat's) takes all pairs; FUN_1402d2120 stores
  both, for both countries. Ported (the tribe's land not yet): 1444 345 exact of 3,407 shared pairs (was 324 of
  3,252), save-only pairs 246 (was 401); 1445 95 exact of 3,414 (was 95 of 3,254), save-only 54 (was 214).
- After the subject fix (1444, unrescaled lists, Mercator / save): bordering pairs 1.06 (854), non-bordering within
  reach 1.27 (355), distance 0 through a subject but no own border 1.48 (56), far 2.2 (7). Lowest: Malay island states
  (Brunei / Pagarruyung 146 vs 364, Maguindanao / Butuan 83 vs 201, Gurkha / Lohit 125 vs 311), which points at the
  border count: FUN_14040e770 walks the province's adjacency list +0x168 (0x24-byte entries) and, for an unowned
  neighbour, falls back to +0x488 (likely the native tribe). Whether +0x168 holds strait adjacencies
  (map/adjacencies.csv), which Mercator's borders may lack, is the next check.
- The low pairs are same-culture rival neighbours: Barus / Pagarruyung (Sumatran, attitude_rivalry), Maguindanao /
  Butuan (Filipino, hostile), Gurkha / Lohit (Nepali, rivalry), all with has_culture_group_claim both ways. Each needs
  about 180,000 - 186,000 more score than Mercator gives (125,000 near, no other terms; strengths agree within 20%).
  Only FUN_140189e70 writes the threat list (+200): the other AddCountryValue callers fill the access (+0x1b8),
  antagonize (+0xf0), rival (+0x2c0), befriend (+0x118), protect (+0x140), force-convert (+0x298), vassal (+0x168) and
  tributary (+400) lists. Candidate: the two x1.5 near multipliers (A's capital province list +0x338 holding B, and
  FUN_140a1def0: B next to A's capital), which Mercator leaves at 0 here; both would give 330 for Barus / Pagarruyung
  against 364. What +0x338 holds is the next check.
  Tested meanings for the first x1.5 (A's capital list +0x338 holding B), using the save's relation flags: B's
  culture-group claim on A 322 exact, B rival or hostile 320, B's core claim 340, against 345 as ported (B has a core
  on A's capital). The port's reading stays; the same-culture rival excess is still open.
- The strength cache at a new game: FUN_140773b20 ("Initializing new game") loops over the countries in order and, for
  each, runs FUN_140772770 (refresh its provinces FUN_1409f9500, recompute its modifiers FUN_140327dc0, the start
  manpower draw FUN_1402e8ed0) and then stores FUN_14093c790 into +0x96c0 (and FUN_14093ca70 into +0x96c8 / +0x96d0).
  So the cache holds each country's finished start state; a stale cache does not explain the minors' ratios
  (Barus / Pagarruyung behave as about 1 : 3 though their armies are 5 and 6 regiments). FUN_1407760b0 ("Recalculating
  cached data", the load path) writes it the same way.
- Merchant-republic goods bonus (production): the static modifiers bonus_from_merchant_republics (trade_goods_size
  0.5) and bonus_from_merchant_republics_for_trade_league_member (1.0) are registered by FUN_1408ed850 at static
  modifier table +0x930 / +0x940. The only caller of the league member test FUN_140b464b0 is the sell-province
  diplomacy FUN_140550d20, not the goods code. LEA +0x930 / +0x940 elsewhere is UI or destructors (FUN_140ef8bb0,
  FUN_1409d6590), so the scaling code reads the table through its global pointer; not yet found.
- Found the merchant-republic goods bonus: FUN_14095e190 (province modifier update) loops over gamestate +0x1d30,
  skips the province owner, sums FUN_140b573a0(node, country) = clamp((min(max(0, f4c x f44 / 1000), f48) + f54 -
  f50) x 1000 / node +0xc8, 0, 1000), then applies static +0x940 (league member) or +0x930 x that sum.
- The merchant AI's x1.5 (FUN_1401bd6c0, DAT_141dc1670 = 1.5; 0.75 = DAT_141dc15b4, 0.2 = DAT_141dc1540) tests +0xb4 of
  the node, not of a country entry: the node update FUN_140b51500 (the one that special-cases PIR) sums, over the
  node's provinces with +0x46f set, FUN_140a13fd0 (a province value x (1 + its goods size modifier, within 0.01 and
  2), fifth argument a tooltip) into +0xb0 and +0xb4, then x 1000 / 12000 (monthly). The two sums are seeded with
  different province values that Ghidra's stack-slot reuse hides; so which node has +0xb4 = 0 (and gets x1.5 on its
  steering value) is not settled. The save's steer_power (0, 1, 2 on merchant entries) is a separate, per-country field.
  Settled from the disassembly: the two sums are seeded at 140b51b68 / 140b51c1a with modifier 0xb7,
  privateer_efficiency, of two objects, so node +0xb0 / +0xb4 are the node's privateering sums and the x1.5 applies to
  steering in a node without privateers (every node at the start). Tried in Mercator (always x1.5): worse, merchant
  nodes differing from the 1445 save 163 -> 171, trade income exact 77 -> 76 (within 1% 117 -> 106), production 369 ->
  366; reverted. Mercator's other merchant approximations (range, caravan power, the AI term at +0x2440 +0x20) likely
  interact; to be redone with them.
- Country +0x2440 is the technology level object (FUN_140b6b000; parser FUN_140b6ec10 in technology.cpp). Tokens:
  0x2873 trade_efficiency +0x20, 0x2874 production_efficiency +0x24, 0x2a92 trade_range +0x54, 0x2a77
  military_tactics +0x58, 0x29b1 artillery_shock +0x4c, 0x2a4a global_colonial_growth +0x30. Token names come from the
  exe's `token(u16) 00 00 name` string entries.
- FUN_1403771b0 (start regiments): count n from STARTING_ARMY_SIZE (or _AT_WAR, + _REBEL_THREAT x country +0x1988)
  x force limit (FUN_140347b60), clamped to [1, floor(limit)]; the loop creates infantry / cavalry / artillery by the
  shares FUN_140348330 gives and adds 400 to the returned count for each. FUN_1402e8ed0 draws count x 500 / 1000.
- Searched for the "local_sailors set to 0 by code if not port" rule via stores to the modifier slot +0x18c: the only
  zero store outside library code (FUN_14075d690, 14075e017) is on gamestate +0x1e30 list entries (a +0x188 / +0x18c
  pair), not provinces. Still open why American and Aboriginal ports give no sailors.
- Port rule for local_sailors, further leads ruled out: no instruction stores or compares modifier index 0x31 in the
  province code; the +0x550 port tests in the 0x1409.. range are triggers and pathing (FUN_140a200e0); static
  modifier names are neither tokens (bonus_from_merchant_republics has none) nor referenced from the registration
  FUN_1408ed850 (it calls FUN_1408f42b0 per entry); predicting slots from file order (+0x930 = entry 155, stride
  0x10: development +0x1d0, local_autonomy_multiplicative +0x3f0) finds no province-code reader. Open.
- DLC flags (FUN_140cc5ba0, a strcmp chain over the enabled DLC names): bits of +0x68 on the DLC-set object.
  Conquest of Paradise 0x1, Wealth of Nations 0x2, Res Publica 0x4, Art of War 0x8, El Dorado 0x10, Common Sense
  0x20, The Cossacks 0x40, Mare Nostrum 0x80, Rights of Man 0x100, Mandate of Heaven 0x200, Third Rome 0x400, Cradle
  of Civilization 0x800, Rule Britannia 0x1000, Lions of the North 0x40000, Domination 0x80000, King of Kings
  0x100000, Winds of Change 0x200000, American Dream 0x400000 ... (0x2000-0x20000 not parsed). No instruction tests
  0x200000 on +0x68 directly, so checks go through a helper not yet found. FUN_1407495e0 (seen at the top of
  CalcMaxSailors) is CheckAllowedToModifyPersistedGameState, not a DLC test.
  Follow-up: FUN_140cc5ba0 is only reached through a vtable; the whole exe has 14 immediate tests of a +0x68 field
  (none with the Winds of Change bit, which would be TEST byte [+0x6a],0x20) and no register-indexed BT/AND on it. So
  gameplay DLC gates likely read another structure; not found.

**Toward the AI war port (2026-12-10).** State of each input:
- Feasibility `FUN_140131340`: the sums are, per coalition member with weight w (`FUN_140130d30`) and sign by side,
  land strength (+0x96c0, `FUN_14093c790`) and naval strength (+0x9968, `FUN_14036e7a0`), each x DAT_141dc14cc;
  L = ours / (ours + theirs) on the land sum against the actor's own +0x12d8 value; both are already ported in
  eu4_preview_military_sim.hpp. So feasibility is portable once the coalition is.
- Coalition `FUN_1405066c0(sides, candidate, actor, ...)`: a candidate counts when the call-to-arms action built by
  `FUN_140506290` is valid (vtable +0x120 > 0); a quick exit refuses when the candidate's capital (+0x14b0) has the
  flag 0x10 at +0x959 and the actor's province is not discovered by it (+0x5e0 bits). Mercator calls no allies into
  wars yet (preview_declare_war), so calls to arms are the prerequisite.
- Antagonism: the AI strategy keeps antagonize and vassal lists (`FUN_14017f220` "AddVassalScore" / "AddAntagonize",
  ai_strategy.cpp:0x4ed – 0x4fe; `FUN_14017e970` "Adding %i antagonize between"); list length capped by personality
  (capitalist 1, others 2, diplomat 3, +2 below -25 of the trade-state value `FUN_140b6e880` unless militarist).
  The score's source map (+0x4e8) filler is next.

**Calls to arms: the AI's answer (traced 2026-12-10).** The call action's vtable is `141c800b0` (vtables here are
0x130 apart; constructors load `141c7e108` ... `141c80ff0`). Its validity (`FUN_1405426d0`, "AI_WILL_NOT_ACCEPT_CALL")
needs the score at slot +0x120, `FUN_140542b00`, above 0:
- 99999 for the player's own country in some multiplayer setting (+0x23a1); 1000 for action kind 7.
- A subject of the caller whose subject type has +0x123 (must join) gives 1000, or -1000 when it has a price
  (`FUN_140541e30`) above its opinion of the caller (country +0x2380, "DIPLO_NOT_ENOUGH_OPINION_FOR_SUBJECT").
- Otherwise the score is `FUN_140395c70(called, caller, enemy, enemy list, ...)` (2,800 lines, ~45 tooltip terms). The
  tail, read: attitude of the called country toward the caller (vtable predicates on the AI attitude object
  `FUN_140a67200`: +10 / -30 / -20 / -120, -100 more when `FUN_1403d2d00`); trust (`FUN_1400e6690`) (t - 50) / 2, or
  t - 50 with -1000 below 31 under a rule (`FUN_140975110`); 5 x modifier 0x85 (diplomatic reputation); army size
  a = army / force limit (per mille) below 500 costs (DAT_141d99d94 - a) x DAT_141dc1844, /3 in one case, x2 below
  250; manpower (pool + 10) / (max + 10) below 750 the same way, x2 below 500 and 250; loans 10 each, /3, above 10
  3x - 20; bankrupt -1000; +10 in a crusade of the same curia; occupation (`FUN_1403747b0`) x DAT_141dc18c8; opinion of
  the caller when negative; per enemy: -1000 when allied, guaranteed or similar to it (`FUN_140a68d50`,
  `FUN_140a6ae50`, `FUN_140a6f530`), the attitude toward the enemy (-10/-30, -10/-30, +20, +20) and -opinion / 10
  of the enemy (`FUN_140383db0`), divided by the enemy count; finally war exhaustion x 5 (x 2 above 50).
  The head (lines 260 – 2070) holds the vetoes: truce, alliance breaking, subject primitive calls, coalitions, old
  war, offensive-call limits, favours, wanted provinces, distance, other wars, stability hit, empire, defensive +30.
Port order this implies: trust and the AI attitudes first (Mercator has neither; the score's largest terms need
them), then this score, then calls to arms in preview_declare_war, then the war feasibility, then war declaration.

**Trust (traced 2026-12-10).** Trust is a byte at relation +0x1e (relation tables at country +0x1510, 0x48 a pair),
set to 50 when a relation is created (`FUN_14028a670`, `FUN_14028e860`, `FUN_140a65720`); the save stores it as
`active_relations.<TAG>.trust_value` when it differs. Its drift `FUN_1402f9c50` runs from MonthlyUpdateSerial
(`FUN_1402f36c0`, country.cpp) once a year per country, in the month equal to the country's tag index mod 12, over
its relations:
- the equilibrium is NORMAL_TRUST_EQUILIBRIUM (50), RIVAL_TRUST_EQUILIBRIUM (30) when the other is in the country's
  rival list (+0x2248), SUBJECT_TRUST_EQUILIBRIUM (70) between overlord and subject unless the attitude object's
  predicate +0x20 holds;
- below it: +1 when year % k == 0, k = 5 (3 when below 60% of the equilibrium; 4 and 2 when the two share a rival),
  the "roll" being the current year (`FUN_1400cfd70` turns the date in hours into the year); a special case for
  countries whose strength ratio caps k at 5;
- above it: a rival's trust is first capped at 40, then -1 in even years.
Start values in the 1444 save (11,724 relations): rivals 40 (1,000) or 38 (107), subjects 85 (50 +
trust_on_start 35 from common/subject_types), overlords 75 or 85, tributaries 70 (trust_on_start 20), past wars 45,
historical rivals 25, historical friends 60, co-belligerents 55, some core-claim targets 40. The rule writing those
start values is not found yet (the 38/40 split does not follow the yearly drift); trust is not modelled in Mercator.

**AI attitudes (traced 2026-12-10).** `CAIStrategy::CalcAttitudes` (`FUN_140184180`, ai_strategy.cpp:0x9dc) sets each
relation's attitude (relation +0x28) to `FUN_140a67390(relation)`: neutral-default (registry +0x40) unless some type
scores higher; every registered type (registry +0x10 list, `FUN_1400e84b0`) is asked through vtable +0x70 for an int
score, the current attitude's score x 1.5 (0x5dc / 1000), and the highest positive wins. Countries without land or
undiscovered capitals get the "no attitude" object `DAT_142357b98`. The save stores the result as
`active_relations.<TAG>.attitude` (1444 save: 101,075; neutral 96,813, friendly 1,660, rivalry 1,159, hostile 839,
threatened 174, overlord 138, allied 132, loyal 125, domineering 18, disloyal 11, protective 5) - an exactness target.
Score functions (vtable -> +0x70): human `141c3bb08` -> `FUN_1400e66b0`; neutral `141c3bb80` -> `FUN_1400e66c0`;
rivalry `141c3ba90` -> `FUN_1400e67f0`; hostile `141c3ba18` -> `FUN_1400e6850`; friendly `141c3b838` -> `FUN_1400e7310`;
defensive `141c3b9a0` -> `FUN_1400e71c0`; protective `141c3b8b0` -> `FUN_1400e7b10`; domineering `141c3b658` ->
`FUN_1400e7cd0`; outraged `141c3b928` -> `FUN_1400e6c00`; threatened `141c3b6d0` -> `FUN_1400e7730`; and five more
(`141c3b4f0`, `141c3b568`, `141c3b5e0`, `141c3b748`, `141c3b7c0` -> `FUN_1400e6dd0`, `FUN_1400e80c0`, `FUN_1400e8210`,
`FUN_1400e7f80`, `FUN_1400e7e50`) for overlord, loyal, disloyal, rebellious and allied.
- Neutral: 750, or 1 for a rival (country +0x2248 list), overlord or subject, ally (`FUN_140a68d50`) or when
  `FUN_1403b9120`; 20,000,000 when relation flag 4 (`FUN_140a759a0`).
- Hostile: 0 for a rival, overlord or subject; 20,000,000 with relation flag 2; 1,000,000 when `FUN_1403b9120`;
  otherwise it needs an antagonism entry (strategy map +0x4e8) above 24 and the two AI desire values
  (`FUN_14017d790` / `FUN_14017d7f0`) below 100 and opinion below 100: base 1000 (2000 when the other has flag on us),
  /2 under 100 antagonism, x2 / x4 / x8 from 200 / 300 / 400; x2 ... x10 for opinion below 0 / -50 / -100 / -150 /
  -200, /2 from 50; times min(3000, the relative strength `FUN_1403ae8f0` (Country::GetRelativeStrength; first read as a province-wanting score)) / 1000.
So attitudes need the AI strategy's antagonism map first; that map is the next piece to port.

**The antagonism map (read 2026-12-10).** The AI strategy sits at country +0x3d8, so the map the war score and the
hostile attitude read (country +0x4e8) is strategy +0x110: an FNV-keyed map of target -> int, fed by
`FUN_14017e970(strategy, target, n, source)` ("From %s - Adding %i antagonize between", ai_strategy.cpp:0x4a7; it
adds n through `FUN_14017fa80` and keeps a log of the last 20 at +0xf0). It is not in the save (the ai file's ai_data
is empty), so it can only be checked through attitudes. 25 call sites; the main one is RebuildEnemyList
(`FUN_14018b370`, ai_strategy.cpp:0x103f), which per other country (not the actor, not a primitive or
undiscovered one) computes v (x 1000):
- threat: s = the summed entries of the strategy's threat list (+0x98) that are the country or its subjects (each
  x 1000; flags at 200 and 400), d = the country's development (+0x1344) plus its subjects' (and its overlord's
  when `FUN_1402f1590`), D = clamp(d x 1000 / 5000 + 1000, ..., 5000); v = min(400000, 5 s x 1000 / D) + 100000
  if any entry >= 200, + 200000 if >= 400;
- zeroed when both are subjects of the same overlord with attitude predicate +0x18; + 1000000 for a same-continent
  (+0x560) target the country may claim (`FUN_1403c8bd0`, `FUN_1407ac1a0`, not `FUN_1403739f0`, relation bit 0x45&1);
  - 200000 for a member of the strategy's +0x360 league side unless it has a truce; + the opinion modifier entry
  `DAT_14233ff08 + 0x50` / 1000 x 1000 when the actor is the curia controller (+0x15e0);
- when v > 0: + 200000 for a target in +0x2178 (game rule +0x2150+0x34 not 2 or 3) not its subject; trust:
  - (trust - 50) x 2000 when the target is an ally (relation list +0x80); otherwise +25000 / -200000 / -100000 by
  the two countries' coalition-or-league objects (+0x1948); - 120000 for targets with opinion-modifier
  `DAT_14233ff08 + 0xa00` or in the +0x2148 / +0x2160 lists, unless relation bit 0x45&8; + 25000 when
  `FUN_14036e300` (religion) fails; + 50000 for a different culture group (+0xf30 -> +0xd8); x (1 + (100 - years since
  the relation's date +0x34) / 100) within 100 years; - 100000 / + 100000 by the defender-of-the-faith
  checks (`FUN_140180f70`);
- adds round(v / 1000) when v >= 1000 (ai_strategy.cpp:4368).
Then a border-distance term (vBorderDist from the ushort table +0x23b0, scaled by the stability-like +0x1fc8 and
DAT_14233dbc8, x 0.66 for coastal pairs and for the +0x360 target) and vRivalScore terms follow (not yet read).
- The rest of RebuildEnemyList scores rival candidates, not antagonism: vBorderDist (the ushort distance table
  +0x23b0 x 1000, x (1 + (10 - s) / 5) below s = 10 or x (1 - (s - 20) x 0.02) above 20 for s = min(50, +0x1fc8);
  / 2 when both have ports; x 0.66 for the curia pair or the +0x360 target), r = (DAT_14233dbc8 - d) x 1.33 when within
  that distance; - opinion x 250; + 200000 for a same-continent claim target; + 400000 / - 200000 by `FUN_1403c4e40` /
  `FUN_1403c4ee0`; + 50000 for an ally entry; + 50000 with relation bit 0x45&8; scaled by min(3000, the
  province-wanting score) (/ 1000 above 1000, x below); x 1.75 (1.25 for a country in the gamestate table +0x1d48)
  when already a rival; kept as a rival candidate (`FUN_14017eb30`, value / 1000) when at least 50000. So the
  antagonism map gets one term per country from RebuildEnemyList; the other 24 sources are wars, peace, insults,
  events and the like.

**Attitude predicates (vtable slots, 2026-12-10; 1 = `FUN_14008f440`, 0 = `FUN_14008f450`).**
| vtable | attitude | +0x18 | +0x20 | +0x28 | +0x30 | +0x38 | +0x40 |
|---|---|---|---|---|---|---|---|
| 141c3b4f0 | (unnamed) | 0 | 0 | 0 | 1 | 1 | 0 |
| 141c3b568 | (unnamed) | 0 | 1 | 0 | 0 | 0 | 0 |
| 141c3b5e0 | (unnamed) | 1 | 1 | 0 | 0 | 0 | 0 |
| 141c3b658 | domineering | 1 | 0 | 1 | 0 | 1 | 0 |
| 141c3b6d0 | threatened | 0 | 1 | 0 | 1 | 1 | 0 |
| 141c3b748 | (unnamed) | 0 | 0 | 0 | 1 | 1 | 0 |
| 141c3b7c0 | (unnamed) | 0 | 0 | 1 | 1 | 1 | 1 |
| 141c3b838 | friendly | 0 | 0 | 0 | 1 | 1 | 0 |
| 141c3b8b0 | protective | 0 | 0 | 1 | 1 | 1 | 1 |
| 141c3b928 | outraged | 1 | 1 | 0 | 0 | 0 | 0 |
| 141c3b9a0 | defensive | 0 | 0 | 0 | 1 | 1 | 0 |
| 141c3ba18 | hostile | 1 | 0 | 0 | 0 | 0 | 0 |
| 141c3ba90 | rivalry | 1 | 1 | 0 | 0 | 0 | 0 |
| 141c3bb08 | human | 0 | 0 | 0 | 0 | 0 | 0 |
| 141c3bb80 | neutral | 0 | 0 | 0 | 0 | 0 | 0 |
The five unnamed ones are overlord, loyal, disloyal, rebellious and allied (by elimination; which is which is not
read: 141c3b7c0 behaves like protective and is likely allied, 141c3b5e0 like rivalry and likely rebellious).
In the call-to-arms score the attitude toward the caller gives +10 with +0x40 (in one call kind), -30 without
+0x30 or with +0x28 (not in that kind), -20 / -120 for each of +0x18 and +0x20 (with relation conditions), -100 when
`FUN_1403d2d00`. Toward each enemy: -10 / -30 for +0x38 and +0x30, +20 for +0x18 and +0x20.

**Call-to-arms score, head (read 2026-12-10, `FUN_140395c70` lines 1 - 700).** Arguments: called country c, caller
k, enemy e, the enemy list, and flags. In order:
- -1000 when e is c itself.
- 1000 when k is c's overlord holding the relation flag at +0x168 (or both share c's overlord with flag +0x78) and
  the pair has neither relation bit 0x45&1 nor a truce counter (+0x1c); otherwise -1000 for those subject pairs
  (DIPLO_ALLIANCE / DIPLO_HAS_TRUCE_WITH / DIPLO_ALLIANCE_IS_BREAKING tooltips).
- For a player's country (`FUN_14075cb10`): -1000 when k is in its +0x2230 list (player AI preferences).
- The "no war yet" flag p (used by the tail's `param_8`) starts true when the enemy list is empty and param 5 is clear;
  it turns false when c has a war relation with an enemy (`FUN_14028d990` on relation +0x48).
- Religion (unless param 14): same religion as the enemy (+0xf30) -1000 (SAME_RELIGION_AS_OPPOSITION); same group as the
  enemy but not as the caller -100.
- Empire: -1000 when c is in an empire (`FUN_1403d79f0`) whose rule `FUN_140b226b0` forbids fighting the caller.
- -20 per general of c with the trait flag +0x4c5 (DIPLO_HAS_PERSONALITY).
- DAT_14233de88 when c's overlord is the caller and the enemy's +0x18f8 is the caller (coalition against a subject,
  DIPLO_COALITION_VS_SUBJECT).
Further vetoes follow per enemy (war not active, war score below the define pair DAT_14233de80/84, old war over half
of DAT_14233dfa4 months, emperor and emperor-ally cases), then the offensive-call limits (DAT_14233de7c),
favours (DAT_14233dbb8), wanted provinces (+20), preparing for war (+20), enemies too far (-distance), coalition
(+100), player keep-ally (+100), escalated colonial war, multiple wars (-1000, -30, -50), stability hit (-50 per
point), part of the empire (+50) and defensive war (+30); then the tail recorded above.

**Attitudes ported (2026-12-10, src/extension/eu4_preview_ai_attitude.hpp).** Rivalry, overlord, and towards the
overlord loyal / disloyal / rebellious by liberty desire against HIGH_LIBERTY_DESIRE (50) and 100 (FUN_1400e7f80,
FUN_1400e80c0, FUN_1400e8210, FUN_1400e7e50). The exact dump writes them as "a TAG OTHER attitude" and exact_check.py
compares them with the save's active_relations. 1445 save: rivalry 1,078 of 1,078, loyal 33 of 33, overlord 34 of 34
decided, all exact. 1444 save: overlord 92 of 92; rivalry 667 of 1,078 because the rolls file's rivals overlap the
save's on 677 pairs only (the input, not the rule); loyal is undecided two days in, before the first month's liberty
desire. The other nine types need the antagonism map.

**AI strategy maps and the friendly attitude (read 2026-12-10).** The strategy (country +0x3d8) keeps FNV maps of
target -> int: +0x110 antagonize (`FUN_14017e970`, "Adding %i antagonize"), +0x138 befriend (`FUN_14017d6d0` reads;
`FUN_14017ecb0` "AddBefriend for %s from %s, nVal %i" writes), +0x188 (`FUN_14017d790`), +0x1b0 (`FUN_14017d7f0`, 0
when trust (relation +0x1e) is below DAT_14233dbb4 with param 3, when `FUN_1401292e0` fails, or with param 4 for the
+0x360 target or when `FUN_1403f6f00`), and +0xc8 (read by `FUN_14017d670`). AddProtect is `FUN_14017eee0`,
AddVassalScore `FUN_14017f220`.
- Friendly (`FUN_1400e7310`): 0 for a rival; 20,000,000 with relation state 1 (+0x25) towards an overlord; 1,000,000
  when `FUN_1403b8fe0`, or for two subjects of one overlord with liberty desire >= HIGH_LIBERTY_DESIRE and
  `FUN_1402f1ae0`; otherwise it needs +0x188 < 100, befriend > 24 and trust > 29, and not opinion < -25 (opinion table
  +0x2380), and +0x1b0 < 200: base 500 / 1000 / 2000 / 4000 / 8000 by befriend < 100 / 200 / 300 / 400 / more; trust
  < 40 halves it, 60..69 x 1.5, 70..79 x 2, 80..89 x 2.5, 90+ x 3; opinion < 0 halves it, 100..199 x 2, 200+ x 4.
- Befriend's main builder is `FUN_14018c8f0` (its add at 14018dcbf; other writers are script effects
  `FUN_140c9e860` ... `FUN_140ca41f0`): per country it skips primitives, rule-gated +0x2178 targets and subjects of
  others; same tech-group and government type checks (`FUN_1407ac920`, `FUN_14040d2b0`); a shared modifier type 0x1a
  adds 1000 antagonize and vassal score unless trust >= 80; then the border distance (DAT_14233dbc8 / 2 when both have
  coasts), antagonize > 200 and threat-list membership, the subject and culture-group checks, `FUN_1403ae8f0` >= 3000,
  army strength (+0x96c0) and opinion x 500 (+ the zero noise `FUN_14018f0b0`), and every +0xc8 entry's mutual values.
Porting friendly therefore needs the threat list exact, the antagonism map, trust and opinion first; none of these
maps is in the save, so each is checked only through the attitudes.

**Rival trust 38 vs 40 (tested 2026-12-10).** In the 1444 save 38 occurs only between mutual rivals (84 relations;
mutual pairs also hold 40 in 749), mostly one-sided (38 one way, 40 back). Not explained by the drift month (tag index
mod 12, either side), the setup's two month ticks, shared rivals, spy networks, country order, or the rival dates (all
1444.11.11). The 40 itself is the drift's rival cap (FUN_1402f9c50); the extra -2 has another writer.

**Trust drift, not checkable from the reference saves (2026-12-10).** Comparing each relation's trust between
England1444_11_13 and France1445_02_02 (same country order, 1,380 countries) shows +-10 / -35 / +25 jumps where the two
games' AIs chose different rivals and subjects: the saves are separate games, not one game at two dates. The +-1 steps
(rivals 40 -> 39 / 41, 50 -> 51) fall on countries of every drift month (save index mod 12), while only about three
months pass in 83 days, so they cannot be matched to the yearly drift FUN_1402f9c50 either. Checking the drift needs
two saves of one game a year or more apart (an EU4 run). The drift stays unported; start trust is ported (2552f93).

**Start trust from history (1444 save, 2026-12-10).** Historical friends (history `historical_friend`, the save's
historical_friends) hold +10: 27 of 34 at 60, two at 95 (subject 85 + 10), two at 55 (45 + 10); every 60 that is not a
subject or war value is a historical friend (27 of 35). Historical rivals hold -25: all 13 trust-25 relations, and 17
more at 15 (25 with a further -10). Their writer is not found: no define holds 10 or 25 for trust; common/opinion_modifiers
historical_friend / historical_rival are opinion (+25 / -25), not trust; the two exe users of the constant -25
(FUN_140ae9760, FUN_140eeb500) are text formatting. 188 instructions write the trust byte (+0x1e); not narrowed further.
Not ported (the numbers would be fitted).
- The history strings ("historical_friends" 142169d34, "historical_rivals" 14216a144, "add_historical_friend"
  14205f59c) have no direct instruction references (reached through data tables), so they do not lead to the list's
  offset or to the trust writer. Time-boxed.
- Trust setters: AddTrust `FUN_1402a09b0(relation, n)` and RemoveTrust `FUN_1402c5980(relation, n)`, both clamped to
  0..100. Their only non-inlined caller is the call-to-arms answer `FUN_14053e100`: joining gives the caller +10
  (unless `FUN_140975110`), refusing removes DISHONOR_CALL_TRUST_CALLER (20) from the caller and DISHONOR_CALL_TRUST (5)
  from the others, and a defender of the faith that refuses loses DEFENDER_OF_FAITH_TRUST_LOSS. The start writer for
  historical friends and rivals is inlined elsewhere (not found).

**Call-to-arms score, exact tail terms (read 2026-12-10, `FUN_140395c70` lines 1860 - 2793).** `param_8` is the
defensive-call flag (its branch carries DIPLO_DEFENSIVE_WAR, and it cuts the size terms to a third). Fixed point
x 1000; constants read from the exe: DAT_141d99d94 = 0.5, DAT_141dc1844 = 20.0, DAT_141dc18c8 = 100.0.
- Offensive call (`param_8` clear): -1000 when the called country is already in more than one war with these enemies
  (`local_77c`, count > 1); -30 / -50 / -1000 by its existing wars (`FUN_14009a3f0`, `FUN_1403b3030`); -50 per point of
  the stability cost above 0 (`local_778`).
- Defensive call: +50 when `FUN_1400985b0` and `FUN_140098810` (the caller's +0x14b0 data), then +30.
- Army: a = `FUN_140358c60` (army) x 1000 / `FUN_140347d90` (force limit); a < 500: -(0.5 - a) x 20, / 3 defensive,
  x 2 when a < 250.
- Manpower: m = (pool +0xdb8 + 10) x 1000 / (max +0xdbc + 10); m < 750: -(0.75 - a) x 20 (the exe uses the army ratio
  a here, not m), / 3 defensive, x 2 when m < 500, x 2 again when m < 250.
- Loans (only for a human player's country, `FUN_14075cb10`): 10 per loan (`FUN_14033d690`), / 3 defensive, then
  3x - 20 above 10.
- Bankrupt (`FUN_14033b350`): -1000.
- Per enemy (attitude toward the enemy via `FUN_140a67200` slots): +0x38 -10 (-30 offensive), +0x30 -10 (-30
  offensive), +0x18 +20, +0x20 +20; - opinion of the enemy / 10 (`FUN_140383db0`, truncated); divided by the enemy
  count when several.
- War exhaustion (`FUN_14009a400`): doubled above 50, then x 5, subtracted.
Accepted when the total is above 0 (`FUN_1405426d0`).

**Antagonism map sources (read 2026-12-10).** `FUN_14017fa80` ("AddCountryValue") adds n to the entry for the target
in an FNV map, creates it when n > 0, removes it when it falls below 1; it has no cap. The 25 call sites of the
antagonize adder `FUN_14017e970` include:
- `FUN_14017f590` (AddTributaryScore, ai_strategy.cpp:1300): antagonize by the same n when the relation byte +0x1e is
  below the define at `14233dbb4` and the rule `FUN_140b22380` holds;
- `FUN_14018b370` (RebuildEnemyList, ai_strategy.cpp:4368), recorded above;
- `FUN_14018c8f0` (the vassal-score builder): +1000 at ai_strategy.cpp:4536 (an effect of type 0x1a on a province,
  relation byte +0x1e at most 0x4f), and at :4664 the vassal score ((cap + 2) x 50 - border distance) x 2, zeroed one
  time in (personality +0x178 x 2 + 5) when the relation test fails;
- `FUN_140501290` (the declaration, diplomaticaction.cpp:5133): +200 to the target's map for the attacker, and every
  province of the target's overlord's ... list into its conquer_prov at 100, under `FUN_1400985b0`;
- the rest in diplomacy and effect code (`1404ed640`, `14050f790`, `14051d810`, `140567ce0`, `14056aa30`, `1405a52f0`,
  `140c10c30` ... `140ca41f0`).
The save's ai antagonize values (England1444_11_13: 3,213 entries) are not the RebuildEnemyList threat term of the
save's own threat values (1,416 antagonized countries are in no threat list), and match min(400, conquest sum x 100 /
24) for 1,496 of 3,251 pairs only. So the 1444 values come from several of these sources and from what the save writer
does (the 400 ceiling is not in the adder); the writer is not found. Left open.

**RebuildEnemyList's antagonism term, corrected and checked (2026-12-10).** The save writer `FUN_14017ca00` writes the
strategy's +0x98 list under token 0x2cea (conquer_prov) and +0xf0 under 0x2cf0 (antagonize); the entry writer
(vtable `141c41560`, `FUN_140d7baa0`) writes the raw int, with no clamp. So s in RebuildEnemyList sums the **conquer_prov**
values (not the threat list, as written above) of provinces owned by the target or its subjects, and D counts provinces
(+0x1344), not development. The +0xf30 -> +0xd8 term is the religion group (+0xf30 is the religion), not culture.
Checked with the save's own conquer_prov (England1444_11_13, 3,256 pairs): base and rounding 1,790 exact; with + 25
for a different religion and + 50 for a different religion group 1,859 exact, and the save above the prediction for
31 only. The remaining gaps are downward: ratios of 2/3 (208 pairs, applied after the 400 cap), 0.8, 0.83 and 0.5,
and fixed steps (-75, -133, -100), i.e. the alliance, coalition and historical-list terms and a factor not located.

**The strategy lists' merge `FUN_14017fc00` (read 2026-12-10).** Run on each sorted list: when the first (largest)
entry is above 400 it becomes 400, and every other v becomes round(v x 1000 / f) with f = top x 1000 x 1000 / 400000
(integer). This is the save's 400 ceiling for threat, antagonize and befriend, and the 2/3, 4/5, 5/6, 1/2 ratios seen
above. With it, RebuildEnemyList's term on the save's own conquer_prov is exact for 2,179 of 3,256 antagonize entries
(1,859 before); the rest are mostly lowered further, i.e. other sources raise the top entry before the merge.

**Historical friends and rivals located (2026-12-10).** Through the token table (each key string is preceded by its
token id; 0x2d16 historical_friend, 0x2d17 historical_friends, 0x2d18 historical_rival, 0x2d19 historical_rivals): the
country save writer `FUN_1402dc6b0` writes country +0x2148 as historical_friends and +0x2178 as historical_rivals. So
the lists RebuildEnemyList reads are these: + 200000 antagonism for a historical rival that is not the actor's subject,
- 120000 for a historical friend (or the +0x2160 list) unless relation bit 0x45 & 8; and the war evaluation's "easy
war" branch needs the target among the actor's historical rivals. The history entry classes (vtables 141c50938 /
141c50a08) apply by adding the tag to the history object's list (+0x1d8, `FUN_14029d870`), not to trust. The readers of
+0x2148 (`FUN_1402e1a30` reset, `FUN_1402d2fc0` load, `FUN_1403d1e00` a diplomacy predicate, AI and UI code) set no
trust, so the +10 / -25 start trust's writer is still not found.

## War and peace (2026-12-10)

**War enthusiasm (`FUN_140370bb0`, CWarEnthusiasm: tooltip keys DIPLO_WAR_EXHAUSTION, DIPLO_WAR_DESPERATION,
DIPLO_WAR_REBELS, DIPLO_WAR_CB, DIPLO_WAR_BASE_RELUCTANCE, DIPLO_WAR_BATTLE_RELUCTANCE, DIPLO_CALL_FOR_PEACE,
DIPLO_PLAYER_AI_PREFS_FIGHT_TO_DEATH).** Inputs found by the define reads (`AllInsnRegex` on 0x14233df9x / dfax):
- force balance: the two sides' land strength (+0x96c0, `FUN_14093c790`) and navy strength (+0x9968, `FUN_14036e7a0`),
  each sum from 1.0 (0x8000), plus the strengths of the countries in the at-war lists (+0x1b88) of the country and of
  the enemy leader that are not on its side, x PEACE_OTHER_WAR_FORCE_BALANCE_MULT; L = ours / theirs in [0, 3], N in
  [0.2, 2]; 0.25 N + 0.75 L (2^15 constants 141fd2e18 = 8192, 141fd2e68 = 24576); term (x - 1) x 100 x
  PEACE_FORCE_BALANCE_FACTOR;
- war score of the side (`FUN_140d91d70`), war direction (war +400, negated for the defender) x PEACE_WAR_DIRECTION_FACTOR,
  x PEACE_WAR_DIRECTION_WINNING_MULT when positive;
- months since the war's start (`FUN_140d8fee0`), at most PEACE_TIME_MAX_MONTHS; (PEACE_TIME_MONTHS - months) x
  EARLY (>= 0) or LATE factor; applied last: S - max(t, 0) when S >= 1, S - t when S <= t, else 1;
- war exhaustion (+0xd10) with the high threshold; desperation (`FUN_1403747b0`) x 40; rebels (`FUN_140359f20` when
  +0x1988 > 0, at most 1000) x 20; the CB type's ai_peace_desire (+0x160); the call for peace (+0xbb4) x
  DAT_14233dfcc; capital controlled x PEACE_CAPITAL_FACTOR; manpower (`FUN_14034a0b0` / `FUN_140347b60`) and sailors
  (+0xdb8 / +0xdbc) x PEACE_MILITARY_STRENGTH_FACTOR (per ratio: r/100 - 5, x 2 below 250);
- `FUN_140d94740` (coalition war, inferred): coalition x PEACE_COALITION_FACTOR, and exhaustion / desperation / rebels
  / 10 instead of the war leader's / 2;
- an ally: the ALLY multipliers, - 10 and - its side's war score x 0.5 (PEACE_ALLY_WARSCORE_MULT);
- `FUN_140d95b20` labels it WAR_ENTHUSIASM_HIGH / MEDIUM / LOW for the UI.

**The AI's peace (`FUN_140132c40`).** For each war of a country at war (+0x289b): unless a leader's war score is at
100, it acts only when (a hash + 365 x year + day + the two ids) % 14 <= 3. Above 100 - 5, or when a province of the
enemy is held (the +0x1338 list check), it builds a deal (`FUN_14098c0e0`) worth what the other side would accept
(`FUN_1401bf150`, 1 - the acceptance of an empty deal), at most 100; with |war score| under PEACE_INCONCLUSIVE_THRESHOLD
only a white peace, when both leaders' enthusiasm is above 0. The acceptance `FUN_1401bf150` adds: DIPLO_WAR_SCORE (the
recipient's war score, negated), DIPLO_PEACEOFFER_VALUE (the deal's cost `FUN_140979060`, at most 100), the enthusiasm,
DIPLO_WAR_INCONCLUSIVE (-1000 below 10), DIPLO_HIGH_DEMANDS (`FUN_1401bec40`), DIPLO_OCCUPYING_WARLEADER (-100),
DIPLO_NON_BELLIGERENT (+10), personalities, annexation, gold, and DIPLO_BEST_POSSIBLE_PEACE_OFFER.

Ported as preview_ai_war_enthusiasm / preview_ai_peace_day (eu4_preview_ai_threat.hpp); the terms not ported are listed
there.

## The province score FUN_140187c00, predicates identified (2026-12-10)

conquer_prov is built by `FUN_140187ad0`: `FUN_140191f30` runs the lambda in vtable `141c414e8` (slot 2,
`FUN_140194400`) over every province; each score `FUN_140187c00(ai, province)` above 0 is added with `FUN_14017e630`.
Its other adders: the declaration `FUN_140501290`, and the mission condition handlers `FUN_140be79a0` /
`FUN_140be93e0` (mission term, ported), plus `FUN_140c09a60` / `FUN_140c0b6a0` (effects).

Helpers (decompiled):
- `FUN_140099e40` ai_militarist, `FUN_140129220` ai_balanced, `FUN_140099e80` ai_capitalist, `FUN_140099ec0`
  ai_colonialist, `FUN_140099e00` ai_diplomat (strcmp on the strategy's personality, `FUN_14018fe70`);
- `FUN_140098840(province, c)`: c is in the province's cores (+0x490); province +0x4c0 is the claims list;
- `FUN_140a1def0(province, c)`: a neighbour (province +0x28 +0x168, 0x24-byte entries, type +0x1c != 3) is owned by c;
- `FUN_1409fabe0(p, q, 1)` / `FUN_1409facc0(p, c, 1)`: true when p and q (or c's capital) are on different continents
  (+0x560), not in the same or a linked super-area (+0x340, list +0x20 / next +0x18), and at least a distance from
  DAT_14233dbc4 apart (`FUN_140a14870`);
- `FUN_1402fc3e0(country, node)`: the node is the country's home trade node (+0x1228), in its list +0x1230, or the
  node of `FUN_1402fc810`;
- `FUN_1409f8450`: HRE flags (the province's +0x8a0 membership vtable +0x40; the emperor's religion branch);
- `FUN_1403739f0(country, x)`: x is an ally or a friendly relation (relation list +0x80, or `FUN_140373dc0`, or
  the same +0x1948 group);
- `FUN_140180f70`: the country is the HRE emperor, or an elector-like case (+0x14b0 +0x958 & 0x20 with development
  +0xe1c >= 200).
Structure (score x 1000; value = round(total / 1000), at least 0):
- exits 0: no +0x338, owned by the AI, not a land province (+0x28 +0x228 bit 3), undiscovered, curia cases, both in
  `FUN_1403d7f90`; flat 200 under the rule `DAT_14233ff30`;
- 500000 for province 1020 (Rome) under religion tests; 300000 on the culture group's list (+0xf30 +0x590) with a
  different group; core of the AI: +100000 (+150000 militarist / balanced); -50000 per other core holder that is the
  AI's ally; 0 when `FUN_1403c4e90(ai, owner)` (the owner on a protected list);
- HRE: +50000 / -30000 (with exits);
- border: own neighbours (count `local_1c4`, their super-areas collected): +20000 (+40000 militarist), +20000 if one
  is in the capital's super-area; more than one super-area +50000 (+500000 for the capital's when the owner is not the
  AI's overlord);
- trade node of the AI's capital: +30000 (+60000 colonialist / capitalist), more for a centre of trade;
- claims: +40000 (+60000 militarist), not for capitalist / diplomat or the AI's allies;
- militarist / colonialist overseas terms; capital-province terms (-10000 / -40000 / -100000 for elector / emperor
  owners); coast +10000 / +20000;
- rivals (+0x2248) +20000 (+40000 militarist / balanced); same religion group +20000 (+40000 militarist);
- overseas from both capitals: (s - 50000) / 10;
- border tail: +20000 per bordering land neighbour of type 1, trade value x 5 (x 10 capitalist), development x 2;
- x 0.5 (x 1.5 under the game's per-country flag table +0x2220);
- minus a core-creation cost (autonomy +0x520 and modifier 0x100) x DAT_141dc188c when not a core;
- -50000 / -100000 / -200000 against a stronger owner in the same area; -50000 and the relation byte x 3 (x 2
  militarist; x 4 - 200 for diplomat / capitalist) above 50 for an ally; -100 x the truce term.
Prototype: tools/eu4_ai_prototype (its options are fitted; a port must follow this structure).


## The province score ported (2026-12-10)

`preview_ai_province_score` (eu4_preview_events.hpp) ports FUN_140187c00's identified terms: core, border, the capital's
area and the multi-area term, claim, the personality terms, subjects' cores and claims, the rival term, the
religion-group term, far from both capitals, base tax x 2, and x 1.5. The 400 merge (FUN_14017fc00) applies to the
scored provinces only; the mission entries keep their 1 and 2.
Checked against England1444_11_13's conquer_prov:
- before: 1,791 of 5,534 exact;
- after: 1,924 (province-score entries 63 -> 196; mission entries unchanged).
Corrections found on the way:
- FUN_140a0d6b0 is the base tax, not the development (a 3-development province gives 2000).
- +0x440 is not the trade node: as the trade node, 224 values were 30000 too high.
- The coastal term's gate FUN_140b593b0 is taken as closed: open, it made 236 values 20000 too high.
- The 1444 rolls file carried the 1445 game's AI personalities (372 of 665 wrong); it now has the 1444 save's own. No
  checked value moved.
A gate is still missing: in the save England scores none of its bordering provinces, and Mercator lists 1,878 entries
the save lacks. Fed to the war targets, the score made KAR declare on RAM within the France1445_02_02 83 days, which EU4
did not, so the scored list (country `ai_scored`) is dumped for the comparison but does not feed the war targets yet.

**Correction (2026-12-11): the score feeds the war targets.** England is the human player in England1444_11_13, so its
AI lists were never built; that is why the save scores none of its bordering provinces, not a missing gate. In
France1445_02_02 the AI England has 19 scored entries. Over the 632 AIs of that save at day 83, the save has 3,590
scored entries (value above 2) and Mercator 4,417. 2,757 of the save's are in Mercator's lists. The median is 4 a
country in the save and 6 in Mercator; 78 AIs have none in the save and 44 in Mercator. RebuildEnemyList sums the
whole conquer_prov list, so `preview_ai_enemy_antagonism` now takes `ai_scored` with `ai_wanted`.
`MERCATOR_AI_MISSION_TARGETS_ONLY=1` restores the mission-only list for comparison. A single war that EU4 did not
declare in one 83-day game (KAR on RAM) is an outcome, not evidence against the rule. Over 400 days, war candidates
went from 151 to 1,535 and feasible ones from 35 to 210.

**The 33-year campaigns with the scored targets (2026-12-11).** Four runs from 1444.11.11, against the EU4 study
(full_run_1, `war_stats.py --eu4 ... --until 1480`) and d3, the mission-only targets. Per decade, 1440s / 1450s /
1460s / 1470s:

| Run | Wars started | Provinces moved | Countries gone | Countries 1476 | Alliances 1476 |
|---|---|---|---|---|---|
| EU4 study | 54 / 71 / 50 / 41 | 87 / 208 / 213 / 222 | 29 / 77 / 60 / 35 | | |
| d3 (mission targets) | 48 / 31 / 20 / 16 | 44 / 52 / 35 / 32 | 18 / 42 / 21 / 9 | 577 | 511 |
| m2 (scored, core_claim bug) | 181 / 218 / 176 / 130 | 236 / 278 / 229 / 182 | 60 / 77 / 38 / 19 | 476 | |
| m3 (core fixed, war without CB) | 164 / 218 / 142 / 89 | 219 / 330 / 201 / 161 | 60 / 84 / 33 / 20 | 472 | |
| m5 (claim fixed, CB required) | 160 / 240 / 148 / 105 | 199 / 340 / 270 / 218 | 45 / 87 / 36 / 13 | 490 | 317 |
| m6 (+ war exits, treasury factor, deal builder) | 171 / 210 / 149 / 71 | 157 / 189 / 157 / 84 | 51 / 72 / 50 / 6 | 487 | 393 |
| aiwar_game5 (2026-12-14, 00f955a) | 70 / 70 / 39 / 20 | 71 / 103 / 62 / 61 | 32 / 71 / 25 / 5 | 534 | 443 |

**aiwar_game5 (2026-12-14).** The same campaign on build 00f955a with `MERCATOR_WAR_LOG` and `MERCATOR_AI_WAR_DEBUG`
(`D:/mercator_runs/aiwar_game5`). Countries follow the EU4 study until about 1465 (EU4 / Mercator: 637 / 629 in 1450,
566 / 561 in 1460), then stall (494 / 532 in 1477). Wars started per year after 1465 are 1 - 4 (EU4 3 - 6). The
decision stages, per six years from 1444 to 1474:

| Years | Rolled | Candidates | Feasible | Declared |
|---|---|---|---|---|
| 1444-1450 | 3,901 | 4,605 | 98 | 93 |
| 1450-1456 | 3,665 | 4,581 | 42 | 39 |
| 1456-1462 | 3,364 | 4,169 | 32 | 28 |
| 1462-1468 | 3,307 | 4,545 | 21 | 22 |
| 1468-1474 | 3,420 | 4,695 | 22 | 23 |

Candidates do not fall; feasibility does. After 1466, 81 of 8,234 candidates are possible, and the median land share L
is 0.26. Every feasible plan is declared, so the declaration gate is not the cause. Next: log the components of r for
refused candidates (our side, their side with allies, the weak test) to see which term grows. The `morale 0.00` in
the candidate lines is maximum morale x the maintenance slider, 0 in peace as FUN_1400b5700 sets it: not a fault.

The EU4 study's own year table (study/eu4-years.txt) for 1475: 499 countries, 475 alliances, 9 active wars, treasury
74k, development 20,184, 3,750 regiments; m6 1475: 487, 393, 47, 220k, 22,948, 4,299. Countries now follow EU4's
curve; the war count does not (EU4 starts 11 - 14 wars a year in 1446 - 1449, m6 29 - 53).
- m6 after the deal builder: 729 peaces, 269 white, 1.3 provinces per non-white peace (EU4 about 3). The AI now asks
  only for provinces it values (NO_INTEREST_MULT 0 leaves out provinces without core, claim or interest), so deals
  are small and accepted sooner; active wars fell from 78 to 47 in 1475, transfers fell below EU4's after 1460.
- Open: EU4's lower declaration rate. The score's last factors (the war-list loop over +0x1280's +0x80 entries, the
  +0x738 relation and the param_10 factor DAT_141dc1548) only scale the ranking and cannot gate a war. The gate must be
  earlier: candidates (the scored list gives Mercator about 10x more) or feasibility (35 -> 210 feasible in 400 days).
- Performance: the peace pass cost 4.7 s per 400 days, 3.7 s of it the map's border strips rebuilt once per province
  a treaty moves (world_preview_boundaries.hpp update_province_owner). They are now rebuilt at the next draw; the war
  score inputs are cached for the pass (preview_war_cost_cache, the same sums in the same order: identical runs). The
  pass now costs 0.9 s per 400 days.

- **Two script bugs hid every conquest casus belli.** `core_claim` counted claims (m2: 631 of 703 wars cb_core), and
  `claim = FROM` was undecided: the scope-word catch-all returned before the claim trigger read FROM. So cb_conquest
  never held, and m3's AI went to war without one (361 of 433 "none"). m5's mix: cb_conquest 755 of 835, cb_core 48,
  tribal feud 9; EU4 1444-1480: cb_conquest 147 of 232, sengoku 33, flower wars 16, cb_core 10.
- **Candidates, declarations, outcomes.** With the scored list the AI has about ten times the war candidates (400
  days: 151 -> 1,535; feasible 35 -> 210). Declarations are now about three times EU4's (m5 about 15 - 24 a year, EU4
  5 - 7), but transfers per decade are close from the 1450s on, and 1.6 provinces move per peace against EU4's about 3:
  the AI makes many small wars. Active wars at once: m5 47 - 87, EU4 9 - 16; wars last 3.1 years against 2.5.
- **What that points to.** The peace side was a stand-in (only the enemy leader's provinces, dearest first), and the
  war evaluation lacked exits EU4 has; both are ported next (m6): the treasury factor on the roll (savings make a war
  more likely to be wanted; the earlier reading of the outline was backwards), the war exhaustion and regiment exits,
  and the deal builder below.


## The AI's monarch-power spending tree (`FUN_1400ba2b0`, traced 2026-12-10; not ported)

Mercator's AI never researches technology, takes ideas or develops provinces (only the player does), and its development
stays at 18,523 for the whole game against the EU4 study's 19,341 -> 52,522 by 1760. All of these are this one tree,
run per AI on its 15-day slot (see "Open lead: the AI's administrative power spending" above). Decompile:
ghidra_out/devspend.txt (the tree and `FUN_1400be370`), devspend2.txt, devpick.txt, treehelpers.txt.
- **Setup.** The three technology levels (country +0x2440 → +0x128, indexed by the tree objects at AI +0x48 / +0x50 /
  +0x58): ADM behind (cVar4) when MIL - DIP >= 3 and ADM >= DIP ... (exact comparisons in devspend.txt lines 305-370),
  flags for each tree at its last level, the next ADM technology's ahead-of-time months (its year +0x14 - today's year,
  999 at the last level), and `local_2d4`, the technology cost modifier (modifier at +0x3508 of the tree) plus
  ahead-of-time months x `DAT_14233daa4`, and half of `FUN_140b6d970` when ADM is not behind.
- **Buy technology** `FUN_1400b7000(ai, tree, force)`: spend type 1, cost `FUN_1409526d0`. Bought when cost <= power
  and (force, or power - reserve >= cost, or power >= the maximum); the reserve is AI +0x3c + 4 x tree (its writer is
  not found: the same reserve that holds back stability).
- **Maximum power** `FUN_14037f280(country, type)`: POWER_MAX (999) x (1 + modifier 0x96) x (1 + the type's modifier),
  and never below the country's largest current power.
- **Develop** `FUN_1400be370(ai, province, type)`: spend type 7 with the power type, when the cost is within the power.
  The DIP and MIL wrappers (`FUN_1400be860` / `FUN_1400be950`) need power >= maximum / 2, the AI's "already spent this
  pass" flag (+0x82) clear, and a hash of the date or the AI's random state % 3 == 1. The ADM tree inlines the same.
  Each tree tries thresholds 2000 first, then (after technology, ideas and stability) 1000, 660 and 330 last.
- **The province pick** `FUN_1400bde10` → `FUN_1400bcb50(country, country, threshold T, type k)`, over the owned
  provinces (+0x1378):
  - skipped when the autonomy (min(max(+0x2df0, +0x428), +0x2df4), x 1000) is above 50, or with no +0x2e0;
  - with T > 0, skipped when development >= cap x 1000 / T, cap = max(DEVELOPMENT_CAP_BASE (10), DEVELOPMENT_CAP_MULT (2)
    x the original development +0x3f4); so T 2000 wants development under half the cap, 330 under three caps;
  - `FUN_1403e6ec0` (can develop) must hold;
  - s = PS_IMPROVE_PROVINCE_BASE x 1000 / (cost `FUN_1403e9a20` x 1000 / 1000, or / 2000 with a flagged building);
    x DEVELOP_IN_SUBJECTS_PREFERENCE for a subject's province of another overlord's region (+0x560);
    x 1.25 when an estate flag holds (+0x22a0 / +0xd0 < 100), else x 0.5;
    another culture: x 2/3 in the same group, x 0.5 otherwise; another religion: the same by religion group;
    x 1000 / 900 and x 4/3 by two building flags; then dropped when below T;
  - value = (1 - autonomy) x ((`FUN_140a0d180` + 10000) x (the largest building-table value) / 1000) x s; x a constant
    for the capital and for the home trade node;
  - the type's balance: ADM (base tax `FUN_140a0d6b0`): skipped when tax > 3 x manpower or 3 x production, x 0.25 unless
    tax <= 2 x both, x 0.75 when tax is above both; DIP (production `FUN_140a0dff0`, with a gold-mine depletion factor
    from GOLD_MINE_DEPLETION_THRESHOLD / CHANCE) and MIL (manpower `FUN_140a0db50`) the same with their own part;
  - x 0.75 when `FUN_140a1d200`; the highest value wins.
To port: the reserve (AI +0x3c), the ideas branch (`FUN_1400a5480` / `FUN_1400b7ea0` / `FUN_1400b8490` / `FUN_1400b8850`
are the other spends; not yet named), the building-table value and `FUN_140a0d180`.


## The spending tree ported, first part (2026-12-10)

`eu4_preview_ai_spending.hpp` (`preview_ai_spend_power`, each AI on its 15-day slot, own dice MERCATOR_AI_SPEND_SEED):
technology (`FUN_1400b7000`) and development (`FUN_1400be370` with the pick `FUN_1400bcb50`) in the order of the tree's
military block, applied to all three powers. 12 years from France1445_02_02: 1,287 technologies bought, 3,036
developments (2,015 administrative). Not ported yet, and why development runs about 3 times EU4's rate: ideas (Mercator's
AIs choose no idea groups), the administrative tree's stability and coring branches, and the reserve at AI +0x3c.
Also fixed: `preview_change_development` now keeps the province totals (`catalog.development`, read by the yearly log and
the province window) current; they had been set only at the import.


## Ideas, the short-term pool and stability in the spending tree (2026-12-10)

**Idea-group choice (`FUN_14009dcf0`).** Called every day by the daily AI pass `FUN_1400b0fa0` (after the 15-day
spending slot); returns while the chosen non-national groups fill the slots (technology object +0x18). With
AI_USES_HISTORICAL_IDEA_GROUPS = 0 the historical branch is skipped. Every group (the list `FUN_140850750`) that is not
national (+0x568), not chosen (country +0x10a0 by group index +0x5b4), whose trigger holds (vtable +0x10) and that the
same-category cap allows (`FUN_14084f430`: chosen groups of the category x 1000 / all chosen above
MAX_IDEA_GROUPS_FROM_SAME_CATEGORY 0.5 blocks; the CANT_PICK_IDEA_GROUP_TOO_MANY_IN_SAME message) is valued in 17.15 fixed
point: ai_will_do (`FUN_14084f0d0`: base x each modifier whose triggers hold / 1000, 0 stops, bound 300,000,000) / 10;
x 0.1 when its category already has more groups than another (unless its technology leads by 2+; military also when no
administrative or diplomatic group is chosen); in the leading technology's category x (0.8 + 0.4 x lead), x (lead - 1)
beyond 3; x 2 for the country's historical_idea_groups (`FUN_1403d8080`, not in custom or random setups); then
rand % int(v) when int(v) > 0. The highest wins.

**Idea purchase (`FUN_1400b71c0(tree, finish)`).** The chosen group of that category with ideas left and the highest
(k + 1) x 1000, k = ideas taken (finish) or rand % 5 per group; bought when the cost (`FUN_1409526d0`) is within the power
less the pool.

**The spending tree's idea steps.** Per category the tree counts the ideas left, a group with fewer than 2 taken, a group
with one left, and unfinished groups chosen after the first unfinished group of the category (group +0x5b0 unknown).
Administrative: after the technology steps at d <= -101 / behind d <= 99, the flags buy (finishing); after d <= -51 /
behind d <= 199, ideas left buy (drawn). Diplomatic: flags; then more than 4 left; then any left. Military: flags after
war d < 150; ideas left after war d < 250. Each idea step ends the block whether or not the idea is affordable, so a
country with ideas left saves for them instead of developing.

**The short-term pool (AI +0x3c / +0x40 / +0x44).** The AI constructor `FUN_14009bc20` sets each to min(power / 3,
power, PS_SHORT_TERM_POOL 100), at least 0. The game setup (`FUN_1402e64f0`) adds the month's gain with the 12 months of
power; the monthly update (`FUN_1402f36c0`) adds gain / 3 (at least 1), both through `FUN_1400bcae0` (pool + add, at most
the power and 100, at least 0). `FUN_14094fad0` takes a spend off it. Technology needs the cost within the power above
the pool (or the power at its maximum) unless forced; ideas and stability need it within the power above the pool; each
block runs only when the power above the pool exceeds 10 + a country value (+0x3e8 / +0x3ec / +0x3f0, not identified,
taken as 0). Developing needs only the cost within the power (and the power at half the maximum).

**Stability.** The administrative block's opening buys stability below 0 and below 1 (`FUN_1400b6d00`, within the power
above the pool); its development chain buys below 2 after the 1000 threshold and below 3 after 660, both at half the
maximum power. Coring (`FUN_1400b67d0` / `FUN_1400b6880`) is not ported.

Five years from 1444 without comparison rolls: 939 stability purchases, 228 developments (689 without stability),
no idea groups yet (the first slot is administrative technology 5, 1466) and no technology (the next levels are 8+ years
ahead, d above every threshold). EU4's study: +109 development 1445 -> 1450.

**Coring (`FUN_1400b67d0` / `FUN_1400b6430` / `FUN_1400b6880`, ported 2026-12-10).** The administrative opening, in
order: a coreable province and overextension (+0xe48, read by `FUN_1403cf2e0`) at 250 or more cores; stability below 0
buys; a coreable province cores; stability below 1 buys; then variant 1 (`FUN_140a284e0`, not ported). A province is
coreable (variant 0) when it is owned, not being cored (+0x6d8), not yet a core, passes `FUN_1403819f0` and not
`FUN_14009fdf0`, and is not left to a colonial subject of its region or a trade company. The corer lists them by the
cost (`FUN_1409526d0` type 0x11) x 1000, halved by `FUN_1409fabe0` with the capital and doubled for the primary
culture's group, sorts them and requests each whose cost is within the administrative power above the pool.

**The building spender is `FUN_140119320` (found 2026-12-10; an earlier note here called it the papacy request).**
`FUN_14011a4f0` (in the budget's request gathering `FUN_14011dc00`) is the centre-of-trade upgrade (province +0x960, the
UPGRADE_CENTER_OF_TRADE defines); `FUN_14011ca10` / `FUN_140119c80` / `FUN_14011ba80` / `FUN_14011bd70` /
`FUN_14011c3b0` / `FUN_14011c780` are the other requests (papacy, loans, trade companies), `FUN_14011d140` great projects
(GREAT_PROJECT_DESIRE_* defines). "AI Building Eval" is only a script-function name (`FUN_140822580`). See "The AI
building spender" below.

**Why Mercator's AI starts fewer wars (five years without rolls, 2026-12-10, MERCATOR_AI_WAR_DEBUG).** 71,290 diplomacy
ticks, 3,103 rolled a war wish (the AGGRESSIVENESS draw, as expected), 2,462 passed the actor's exits, 677 targets
scored, 29 were feasible, 27 declared. Of the 677, 96 have r = 0.500 exactly: both sides alone and of equal strength
(N = L), below the 0.6 threshold. In EU4 the actor's allies enter N (`FUN_140131340` through `preview_war_sides`), so
without AI alliances (Mercator keeps the save's 14) far fewer wars are feasible. The whole-game runs have no player
(`campaign_country` stays 0 in the headless clock profile), so the peace AI's player exclusion is not the cause.
The road to AI alliances is the one recorded above: the threat list and antagonism / befriend maps (RebuildEnemyList
`FUN_14018b370`, `FUN_14018c8f0`), then the nine remaining attitudes, the acceptance `FUN_14039d260` and the foreign
minister's alliance offers.

**The save's AI strategy lists (2026-12-10).** Besides `antagonize` (3,213) and `conquer_prov` (5,534), the 1444
gamestate's per-country `ai` blocks hold `befriend` (4,183), `protect` (107), `rival` (rival candidates with scores,
not the chosen rivals) and `military_access` entries, each `{ id value }`. So the befriend map (strategy +0x138) can be
checked against the save like the antagonize map. Its builder `FUN_14018c8f0` (about 700 decompiled lines) needs the
relative strength `FUN_1403ae8f0` (GetRelativeStrength), the threat list, the distance table +0x23b0 and the +0xc8 mutual values first;
not ported. Friendly attitude and alliance acceptance follow from it.

**Reducing inflation (`FUN_1400b6e60`, ported 2026-12-10).** Two administrative steps: after the idea flags, inflation
(country +0xbd4, x 1000) of at least INFLATION_ACTION_REDUCTION x 5000 (10%); after the drawn idea, above x 1000 (2%).
The precondition `FUN_14038d5a0`: no `may_not_reduce_inflation` (modifier 0xf0), inflation above 0, the cost within
the power, and a script check (`FUN_140accac0`, taken as passing). The cost is `FUN_1409526d0` case 0xf: PS_REDUCE_INFLATION
(75) x (1 + `inflation_action_cost`, modifier 0xa9; the modifier index table's "subject_cant_" for 0xa9 is a misread,
token 0x2e74 is `inflation_action_cost`); the executor `FUN_14094fcb0` case 0xf takes 2 off, not below 0.

**The AI building spender (`FUN_140119320`, ai_economy, mapped 2026-12-10; not ported).** Found through the building
check `FUN_14032b600` (it calls the `BUILDING_NOT_IN_GOLD_PROVINCE` test `FUN_1401ec840`).
- Schedule: the budget's request gathering `FUN_14011dc00` draws k = 1 + rand % 3 (`FUN_1414c71b0`) and runs the
  building, `FUN_14011ca10` and `FUN_140119c80` requests when (minister +0xa40 -> +0x14) % 28 lies in
  [gamestate +0x1de4, +0x1de4 + k); every other request runs each time. All requests are paid by `FUN_14011ee10` from the
  pool fund (+0x404): sorted by desire (`FUN_140124a80`), paid from the top while the cost fits, stopping at the first
  that does not.
- Gates: `FUN_1400e6000`, no modifier 1 (`FUN_1408e7b60`), not `FUN_14018f170` (strategy), +0x289b clear, and the
  constructions in progress (+0xde8 list: each +0x2c x 1000 + `FUN_14086b4b0`) not above 60 x the sum of 13 budget
  fields of `FUN_14036a280`.
- Choice: kept between calls (+0xa50 building, +0xa58 upgrade, +0xa68 province) while `FUN_14032b600` still allows it;
  otherwise the threshold +0xa60 = 0.01 + (`FUN_14033e390` / 100) x round(1000 x (constructions / (`FUN_14033eb70` x
  max(1, +0x1105 x +0xe3c / 1000)) + 1)) / 1000, and `FUN_140118d20` (own provinces; then subjects in an empire with
  +0x121 and liberty desire at most HIGH_LIBERTY_DESIRE + 10, unless `FUN_1400b5530`) keeps the best building whose
  value / max(1000, cost) beats it (x 0.5 in a subject, x `141dc15c8` for a strategy-flagged building).
- Value `FUN_140118470`: 0 for a province not cored by the builder or a fort ("Forts are handled separately");
  else the building's modifiers (`FUN_1401e9f70`) valued by `FUN_1401164b0` against the strategy weights
  (`FUN_140181140` on the strategy, country +0x3d8; which term is which is not read yet), times the
  scripted factor (`FUN_1401e3850`, the building's ai_will_do), cost `FUN_14032a420`.
- Request: cost = the building's price (+0x740, less a replaced building's) x max(100, 1000 + build_cost (modifier 6) +
  the province's local_build_cost (7)) / 1000, desire = +0xa60 x `141dc18c8`, through `FUN_14011eda0`; an upgrade in
  place (+0xa58) is sent directly as command 0x2d81. Before it, command 0x3002 switches +0x714 (likely "needs
  buildings", the save's `needs_buildings`).
Porting it needs, in order: `FUN_140181140`, `FUN_1401e9f70`, `FUN_1401164b0` (fixed point, 15 fraction bits), the
scripted factor, `FUN_14032acb0`, the cost, the queue (`FUN_14011ee10`) on the pool fund and the schedule. Mercator's
pool fund is never spent today, which is why its treasuries grow without bound in whole games.

**The AI building spender ported (2026-12-10, src/extension/eu4_preview_ai_buildings.hpp).** Read further for the port:
- Correction to the map above: the +0xde8 list is the country's loans (amount +0x2c x 1000 plus `FUN_14086b4b0`, the
  interest still to pay), not constructions. The gate stops the spender when loans and interest exceed 60 x the monthly
  income slots of `FUN_14036a280`; the threshold's ratio is the loans over (`FUN_14033eb70` x the loan size).
  `FUN_14033e390` is the interest: BASE_INTERESTS (4) + modifier `interest` (0x1e), at least MINIMUM_INTERESTS (1); its
  /100 x 1000 is the yearly rate. `FUN_14033eb70` = max(3, floor(income / one loan's monthly interest) + 1): the loan's
  yearly interest / 12 (the multiply by -0x513cc1e098ead65b and >> 13 divides by 12000), income the +0x770 slots less
  7, 9-11, 13, 14, 17.
- `FUN_140181140` (the evaluator calls it with the flag set): w0 = 1.0 x (1 + 0.5 x loans +0xdf8) / (treasury +0xbb0 /
  (100 x income) + 1) (flag clear: 2.0 and 4); w1 = 0.05 (0.03) x (1 - min(0.9, manpower +0xdb8 / max(1, max manpower
  +0xdbc)))^2 (^3), each power product cut to 0.001 (`FUN_140194c40`); w2 = 0.5 (0.3) x the same for sailors
  (+0xdc0 / +0xdc4); w3-w7 = 0.1 x income (+0x770..+0x780: tax, production, trade, gold, tariffs), w4 x 0.8, w7 x 1.5
  with strategy +0x374 > 0; the power-type loop (pairs (3,0), (4,1), (5,2) at `141dc2120`) changes w3-w5 only, which the
  building value does not read; all are divided by w0 at the end.
- `FUN_1401164b0` with param_7 set (the evaluator's call): L = 0.01 (0x148) with no building in the province, 0.2
  (0x199a) with one, else 1.0, multiplying the manpower, sailor and force-limit terms. Sailors: w2 x d1 x L / MAX_SAILORS;
  manpower: w1 x d0 x L / MAX_MANPOWER; +1.0 when province +0x2de0 > 0 and local_defensiveness or
  local_hostile_attrition rise; hostile_disembark_speed: +0.25 on a coast (+0x22a bit 2) and +0.25 unless listed in the
  country's +0x14b0 -> +0x340 list; governing (local_governing_cost + statewide_governing_cost, only when the change is
  positive and used / capacity >= 0.8): + change x development / 10; land force limit: w6 x d7 x L when
  `FUN_14034a0b0` >= `FUN_140347b60` / 2; naval: w7 x d8 x L unless the navy (`FUN_140d722c0`) is below 3/4 of the
  naval force limit; money: (state maintenance saved + production + tax, and with trade power in the node: trade value x
  share + node value x trade power x (1 - share) / node power) x w0 x 12 + 0.01 (0x147 / 2^15); the result in
  thousandths, rounded half up.
- The delta vector's modifiers: local_manpower 0x2c, local_manpower_modifier 0x2e, local_sailors 0x31,
  local_sailors_modifier 0x33, tax_income 0x17, local_tax_modifier 0x19, local_production_efficiency 0x13,
  trade_goods_size 0x14, trade_goods_size_modifier 0x15, trade_value 0x65, trade_value_modifier 0x70,
  province_trade_power_value 0xf, province_trade_power_modifier 0x10, global_prov_trade_power_modifier 0x11,
  local_state_maintenance_modifier 0x62, land_forcelimit 0x36, naval_forcelimit 0x37, local_governing_cost 0x19f,
  statewide_governing_cost 0x1a2, local_defensiveness 0x80, local_hostile_attrition 0x55, hostile_disembark_speed 0x156,
  global_trade_goods_size_modifier 0xb8 (a term over all the country's provinces). Each is the province's value
  recomputed with the building's modifiers (base, +0x1e0 for its manufactory goods, +0x350 for the +0x768 goods) less the
  replaced building's, minus the value now.
- The scripted factor `FUN_1401e3850`: the ai_will_do base factor x 1000 times each modifier whose triggers all hold
  (x factor / 1000, truncated), stopping at 0, capped at 300000.
- Mercator: the province values come from its own exact-matched province functions (tax, production, goods, trade power,
  state maintenance); the value is computed in doubles at EU4's rounding points rather than in 15-bit fixed point. Left
  out: the gates `FUN_1400e6000`, `FUN_1408e7b60`, `FUN_14018f170` and +0x289b; the x 0.8 strategy flag; replacing a
  building when the slots are full (`FUN_140118160`); building in subjects; the +1.0 defensiveness term (+0x2de0 not
  identified); the remaining-interest part of `FUN_14086b4b0` (taken as amount x rate x months / 12); and the other
  requests in the pool queue. The schedule's day of the month is taken as 0-based.
- What limits it in Mercator: most countries start a level below the first buildings (temple and marketplace need
  technology 4; Castile is still at administrative 3 in 1449), and Mercator's default pool fund (the calibrated drip,
  1 ducat every second day) stays far below 100 ducats: Castile's pool is 2.4 ducats with 790 in the treasury after five
  years. Under the traced split (MERCATOR_FUND_SPLIT) large pools build up (Ming 297 ducats in 1446). The pool model,
  not the spender, decides how much the AI builds.

**The befriend and antagonize scores (`FUN_14018c8f0`, ai_strategy.cpp ~0x11b0 - 0x1240, read 2026-12-10).** The adder
`FUN_14017ecb0` posts to the befriend list (strategy +0x118, map +0x130) and trims it to 2 x `diplomatic_upkeep` (modifier
0x9f) entries; its callers are `FUN_14018c8f0` and seven effect handlers (`FUN_140c325e0`, `FUN_140c9e860` ...). For the AI
country A and each living country B (not A, not the rebel / native tags, not A's overlord's other subject, skipped while
B is in A's +0x2178 list unless gamestate +0x2150 +0x34 is 2 or 3):
- B with a province holding A's core-like flag (province entry 0x1a, and A's relation byte +0x1e below 80): antagonize
  1000 and conquer 1000, done.
- Antagonize: (border distance test, -1000 when B's opinion of A is below -24, when A has 3+ subjects with +0x14a, when
  `FUN_1403dd0c0`, or when the government tests `FUN_1407abed0` / `FUN_1407ac1a0` both fail) else ((n_B + 2) x 50 -
  distance) x 2 (the "Border Distance %d" log), set to 0 by a random draw rand % (strategy +0x178 x 2 + 5) above the
  befriend flag unless the relation's attitude object allows it; also posted to the rival list (`FUN_14017e970`) when
  positive and A is not a befriender of B.
- Befriend value (thousandths): A's opinion of B x 0.5 (+ the `FUN_14018f0b0` noise, 0 normally); + for each entry T of
  A's threat list (+200), when B is near T (distance at most DIPLOMATIC_INTEREST_DISTANCE / 2), B's threat value for T
  at least half A's, and T is not B's overlord: T's threat value x min(B strength / T strength, `141fd3658`); + A's
  threat of B / 4 (/ 2 with `FUN_140099e00`) x 1000; + 1,000,000 when A is small (+0x1fc8 < 4), not a great power
  (+0x958 bit 0x20), B is the emperor of A's religion group and A is an HRE member; + 1,000,000 for two subjects of the
  same overlord; + 100,000 for B in the same religion with +0x288b (defender of the faith) when A is not; - 100,000
  when both are `FUN_140180f70`; - 120,000 with `FUN_1403c4ee0`; + 400,000 with `FUN_1403c4e90` unless A's relation
  flag 8; + 100,000 with `FUN_140383e50` (opinion modifier `14233ff08` +0xa00); - 25,000 / - 50,000 for B's religion
  not accepted (same group / other); then above 25,000: + 50,000 same culture (+0x1228; + 25,000 same culture group),
  + 50,000 same religion (+ 25,000 same group or accepted), + 50,000 with `FUN_1403739f0` (likely a royal marriage).
  Posted as (value + 500) / 1000 when at least 1000.
A port needs Mercator's threat list (345 of 3,407 pairs exact) and strength caches, so the befriend list can only be as
close as the threat list; the save's 4,183 befriend entries are the check.

## The alliance AI ported (2026-12-10)

**Offer (FUN_1405132b0, the allianceaction score).** 0 when the actor's attitude has +0x18 (hostile, rivalry);
the actor's own acceptance of the target (FUN_14039d260) x DIPLOMATIC_ACTION_ALLIANCE_ACCEPTANCE_MULT (3, 14233eda4),
a positive result raised to DIPLOMATIC_ACTION_BREAK_SCORE (30, 14233dbe4); + DIPLOMATIC_ACTION_IMPROVE_RELATIONS_VASSALIZE_FACTOR
(14233ecd8) with attitude +0x28; x DIPLOMATIC_ACTION_PERSONALITY_MULT (1.5, 14233ed5c) for ai_diplomat;
+ DIPLOMATIC_ACTION_ALLIANCE_POWERBALANCE_FACTOR (50, 14233ef94) when FUN_1403ba140(target, actor +0x738) (not ported).
Subjects of one overlord with FUN_1402f1620 use FUN_1403a8240 instead of the acceptance; a human target of the
gamestate's +0x1e60 gives 99999; empty relation lists give 100000 (multiplayer cases, not ported).

**Acceptance (FUN_14039d260)**, in order: player-set stances (+0x25 = 2 / 1 / 4, both ways); bankrupt within
BANKRUPTCY_DURATION (5, 14233e160) years -50; trade city -100; hegemon -20; personalities' field [0x8f]; +0x2178
historical rival -1000 (returns); +0x2160 -100; subject -1000; unlawful territory; dishonoured alliance; the strength
ratio r = mean(B/A) over the caches +0x96c0 / +0x96c8, -(110 or 10 + 10r) when B blocked offensive calls, army term
min(20, floor(10r - 10)) and navy term min(10, floor(5n - 5)), both doubled when negative under the attitude's +0x48 or
without +0x8; allies of rivals -RIVAL_ALLIANCE_PENALTY (50, 14233de74), of enemies -ENEMY_ALLIANCE_PENALTY (25,
14233de78), both ways; POWERFUL_ALLY_PENALTY (50, 14233dea4) twice; a common threat +20; HRE +20/+10/+10 or -20;
opinion (+0x2380) below MIN_RELATIONS_TO_ALLY (-25, 14233dea8) -1000, else + opinion / 4; government religion
attributes (FUN_1407ad6b0 / FUN_1407ad740, default -10 under game rule +0x2420 +0xe9) when the religion is not
accepted; Muslim schools (SAME_/NOT_SAME_MUSLIM_SCHOOL_ALLIANCE_ACCEPTANCE 15, 14233dea0 / 14233de9c); the attitude
terms (+0x30 +50, +0x18 -1000, +0x20 -30, +0x48 -20, +0x8 false -50; at least -1000); emperor's territory -20 each;
royal marriage +10; B attacking -1000; trust (+0x1e) below 31 -1000, below 50 2t - 100, else t - 50; common rivals
min(10, months / 2); too many relations (FUN_1404ebb70) ALLIANCE_DESIRE_TOO_MANY_RELATIONS (-20, 14233de98) x
(over + 1); diplomatic_reputation x 5 / 1000 in thousandths; distance beyond DIPLOMATIC_INTEREST_DISTANCE: - over / 5
(/ 10 for a royal-marriage relation).

**Attitude vtable slots +0x8 and +0x48** (read 2026-12-10): +0x8 is FUN_14008f440 (true) for neutral, friendly,
rivalry, hostile, threatened and defensive; +0x48 is true only for neutral.

**The befriend list's historical rival** is FUN_1403c4e40 (+0x2178): such a country is skipped in the befriend
scan; the -120000 belongs to +0x2160 (FUN_1403c4ee0). The condition on T reads T's strategy lookup of B (T's threat
value for B at least half A's for T), not B's of T as written earlier.

**Ported** (src/extension/eu4_preview_ai_alliances.hpp): the offer and the acceptance terms Mercator has inputs for
(listed in the header); attitudes taken as rivalry (preview_ai_attitude), friendly (B in A's befriend list) or neutral.
Schedule not traced: CAIStrategy::Recalculate (FUN_140182580, which rebuilds the threat list FUN_140184360) has about 20
event-driven callers, so the threat and befriend lists are rebuilt every 30 days, and each AI country makes its best
offer every 28 days (country index mod 28) to its befriend list and land neighbours. Results, 1444 start: the save
has 52 new alliances in its first two days (16 from history); Mercator forms about 150 pairs by 1445.1.1 against
EU4's 320 and about 250 pairs by 1450 against 478 (the year log's alliances column counts each pair twice).
The befriend dump is unchanged by the faster threat and opinion code (3,508 threat and 5,114 befriend lines
byte-identical); a pair two army positions apart by less than a texel has distance 0 like an adjacent one.

## Diplomatic annexation (2026-12-10)

The annexation action's vtable is 141c816d8 (the integration one 141cde020 shares its functions).
- **Progress (FUN_140a71f30, vtable +0x78)**, whole points a month: 0 while the subject is at war with one of its own
  provinces held by another, or when the overlord has under 1 diplomatic power (+0x264); 0 at liberty desire at least
  DIPLOANNEX_LIBERTY_THRESHOLD (50, 14233f8b4); else 2 + same religion (+0xf30 +0xd8) + same culture group (+0x1228 +0x88)
  + round(diplomatic_reputation, modifier 0x85).
- **Tick (FUN_140a716d0, +0x70)**: adds min(progress, what remains) x 1000 to +0x40 and charges the overlord that much
  diplomatic power (FUN_14037f500(country, 1, -p)).
- **Cost (FUN_140a71400)**: max(100, (1 + diplomatic_annexation_cost 0xc7) x (1 - administrative efficiency FUN_1403fa4b0,
  at most 900) x (1 + all_power_cost 0x96) x annex_cost_per_development (subject type +0x19c)) x development
  (FUN_1403394b0: per province, skipping the overlord's cores (+0x490), base tax + production + manpower, halved when
  +0x2e0 is empty, x (1 + local_core_creation 0x100 + FUN_140179490)) / 1e6.
- **Validity (FUN_140a72e10)**: can_be_annexed (+0x13f), no other overlord, religion when +0x163, progress below cost.
- **Start**: INTEGRATE_VASSAL_MIN_YEARS (10, 14233f96c; ANNEXINVALID in FUN_140519430). The AI's score FUN_14051b090
  weighs its free diplomats (+0x1ffc - +0x754), its monthly diplomatic power (FUN_14037f5f0, which caps the progress
  it counts), the months the annexation takes (none above 600; halved above 300 and again above 150) and its wish for
  the subject's provinces (+0x470) x DIPLOMATIC_ACTION_ANNEX_DEVELOPMENT_FACTOR / _INTEGRATE_; not ported.
- **EU4 study saves**: from 1445 to 1500, 225 countries vanish: 112 independents conquered, 65 subjects taken by their
  overlord, 48 subjects taken by others. Annexations start from 1449 (8 in 1454, ten years after the start). The
  1460 save's DAN -> SHL advances 4 a month (64 in 16 months), as the formula gives.

## Call for peace and the transport check (2026-12-10)

- **Call for peace.** The country's months of call for peace are at +0xbb4 (saved as `call_for_peace`). Each month
  (FUN_1402f36c0) the count grows by one while FUN_1403c5200 is positive, else it returns to 0 (unconditional surrender
  adds 3 a month after UNCONDITIONAL_SURRENDER_MONTHS). FUN_1403c5200: while at war (+0x289b), for each war whose start
  (no earlier than the game start) is more than TRUCE_YEARS x 12 months back and whose war score for the country's side
  (FUN_140d91d70, leader against leader) is at least 2/3 of MAX_WARSCORE. The static modifier `call_for_peace`
  (war_exhaustion +0.005) applies scaled by the count (FUN_140936480, static slot +0xae0). The war enthusiasm's term
  (count x PEACE_CALL_FOR_PEACE_FACTOR 3) counts only for the leader of an independence war (FUN_140d94740: the war
  goal's +0x169 and the overlord field +0x18f8); others have it zeroed. The EU4 study saves show it rarely
  (21 country-years over the whole game).
- **Transport capacity** (FUN_14012e160, "Checking transport capacity..."): for a target whose border distance entry
  (+0x23b0, FUN_14011ed20) is not 0, both need cored coastal provinces (+0x1c74) and the actor's fleets need transports
  (FUN_140d73290; FUN_140ae1a40 gives 1 for ship category 6) at least min(regiments of both, FUN_140d721c0) / 5 within
  5 - 15. Skipped for the overlord (+0x165), emperor (+0x166) and independence (+0x169) cases. War goal types 1 and 3
  (FUN_140d9b890) instead need a target province next to the actor; then the army path (FUN_14014cc10 /
  FUN_14014e3d0).

## The army AI (ai_army.cpp / ai_king.cpp), mapped (2026-12-10)

Mercator's AI army movement (`preview_advance_ai` in eu4_preview_military_sim.hpp) is a placeholder: armies search 12
land steps for a weaker enemy army or the nearest enemy-held province and never use fleets. eu4.exe's is an agent
system under CAIKing (ai_king.cpp): agents "Hunter-Killer", "Invading" (FUN_140108f70), "Gathering for offensive /
defensive", "Consolidating", "Splinter", "Exploration", "Attached", with plans _CAI_PLAN_TRANSPORT_, _INVASION_,
_LANDATTACK_, _GATHERARMIES_ and others.
- **Province score for an army: FUN_1400f8ea0** (about 4,300 decompiled lines, floats; lower is better; the log
  strings are its terms). Branches: "Fight branch", "Hunter:", "Supply check branch:", "Peace:", "Peaceful/Siege
  branch:"; early exits ("No Access", "Exiled and not home", "ShouldAvoidStrongNatives", "Winning too much", "Wait for
  synchronized force", "Unacceptable threat from province").
- **Siege branch base** (lines ~2570): 200 + d(army, province) / ARMY_DISTANCE_SCORE_IMPACT (0.5) +
  BORDER_DISTANCE_SCORE_IMPACT (3.0) x the province's distance from the country's nearest border province
  (FUN_1402d2250 over the country's +0x2338 list; 0 for its own provinces); distances are FUN_14088a1a0 / FUN_14088a390
  map distances between province positions (+0x6c0 table, +0x7c), sqrt x 1000, used / 1000. Current location: -50.
- **Siege branch terms** (constants read from .rdata): terrain -T (x 10 with border priority, x 250 for a fort);
  very wrong region +90000, wrong region (not owner) +9000, wrong region +4000 (region test FUN_14015e4a0 against the
  agent's region); ordered to stay home +101000; not friendly province +1000; not important +75; not my province
  +500; ordered to siege forts and protected by fort (FUN_140a273a0, a fort of the same owner nearby) +10000 each; not
  enough troops +90000 (the army's regiments, FUN_140d4cca0 / FUN_140d4c1b0, below the siege need FUN_140a1edf0);
  rebels +100. Then minus V x factor, V = FUN_1400f8d80 (province +0x404 / 1000 + 1, or + 3 for the agent's focal
  province, x 0.1 when the province has no fort level +0x2de0, x 1 / ((distance + 0.3) x weight + 1), / (sqrt of the
  fort's defenders + 1)): border priority 500, next to friendly 250, next to siege force 1000, war leader 500, objective
  (important, next to friendly) 20000 + 10000, objective (important) 10000, objective (vassal) fVar36, important
  defensive 5000, claim 500, core 750, friend's province 500, my province 250, my capital 250.
- Not read yet: the fight / hunter branches, the supply check, the agents' region and focal province choice, and the
  transport and invasion plans (ai_admiral.cpp FUN_1400d63e0).

## Colonisation, mapped (2026-12-10)

Mercator has no colonisation. EU4 grows from 2,472 owned provinces (1445) to 3,272 (1800) in the study, mostly by
colonies (594 in progress in 1600, 864 in 1700), which is most of the development gap (EU4 61k against 44.7k in 1820).
- **The colonist** is an action object, vtable 141c4b5f0 (built by FUN_140254860 / FUN_1402548e0 / FUN_140254b40; the
  first called from FUN_1409d8fc0, likely the send-colonist command). Its update (slot +0x90, FUN_140254df0): while
  travelling (state 1) its progress is days since sent / travel days (FUN_140352c10, COLONIST_TIME 0.3 and
  COLONIST_DISTANCE_DIVISOR 1000); on arrival (state 2) it founds the colony with INITIAL_REGULAR_COLONY (10) settlers
  (FUN_140a242b0).
- **The province tick** (FUN_1409f35c0): a colony's settlers are at +0x3f8 (thousandths; complete at 999,999 by
  FUN_140a09410). With a colonist present (action type 10 in +0x4d8) a roll (province.cpp:0x1571, % 1000) below the
  settler chance adds REGULAR_COLONY_GROWTH (25) settlers. The regular growth (FUN_1409f8720, applied by
  FUN_14024f500): global_colonial_growth (modifier 0x7a; technologies' `global_colonial_growth`) + the tech value
  (+0x2440 +0x30, "FROM_TECH") + COLONIAL_CLAIM_BONUS (10) / COLONIAL_CLAIM_VIOLATION (-20) (FUN_1409f8450), split by the
  colonial maintenance setting (+0xe14, 0 - 1000: above 500 the share x 2 goes to growth), plus local_colonial_growth
  (0x7b), minus COLONIAL_GROWTH_PENALTY (100) x the shortfall below 500, BANKRUPTCY_COLONIAL_GROWTH_PENALTY (-200) while
  bankrupt; personality flag +0x145 scales by 14233f560.
- Not traced: colonial range, the native interactions (native_size, ferocity, uprisings), the colony's cost, and the
  AI's choice of where to send colonists (the colonies budget post FUN_140122180 and the planner above FUN_1409d8fc0).

## Colonisation, ported (2026-12-10, src/extension/eu4_preview_colonies.hpp)

- **Range** (FUN_1403518f0, localisation DISTANCE_TO_COLONY): the target's distance from the nearest province the
  country owns, controls and cores, coastal with a port (+0x958 & 0x10, +0x550, core list +0x490), not blockaded
  (+0x958 & 0x40), must be within the colonial range. The distance is FUN_1402d2520; Mercator uses the distance
  between the provinces' unit positions (the same map pixels). Colonial subjects' ports (+0x1a18, flag +0x145) also
  count in eu4.exe; counted since 2026-12-10 (colonial nations exist now).
- **Colonial range** (FUN_140350150): the technology's `range` (+0x2440 + 0x50: the dip levels' values, which add
  up: 60 at 0, 160 at 3, 275 at 7 ...) x (1000 + modifier 0x79, the percentage `range` of ideas, e.g. Exploration
  +0.5) / 1000, in integers.
- **Travel** (FUN_140352c10, fixed point in thousandths): COLONIST_TIME (0.3) x (distance + 1) x max(0.1, 1 +
  modifier 0xb9 `envoy_travel_time`), truncated, + 1 days. On arrival a colony of INITIAL_REGULAR_COLONY (10).
- **Growth** (FUN_1409f35c0, called each month for every province by FUN_14075d690; FUN_14024f500 adds and clamps to
  0..1,000,000): + global_colonial_growth (technology included) + local; while the colonist works, a roll (% 1000)
  below the settler chance adds REGULAR_COLONY_GROWTH (25). Complete at 999,999 (FUN_140a09410).
- **Discovery**: history `discovered_by` (unowned provinces are now read too), the land next to owned provinces,
  and, standing in for explorers (not traced), the coast for a country with `may_explore`.
- **Not traced**: the AI's choice of target (Mercator: the nearest province in range), natives (size, ferocity,
  uprisings), the colony's monthly cost, colonial nations, and the province's ownership while the colony grows
  (Mercator hands it over at completion).

## Colonial nations (2026-12-10, src/extension/eu4_preview_colonies.hpp)

- **When** (FUN_1403c8260, for a country whose capital is not in a colonial region): per colonial region, its
  provinces there that are cities, owned and controlled, and overseas from its capital (FUN_1409fabe0: another
  continent +0x560, not the same landmass +0x340, at least OVERSEAS_DISTANCE 150 away) are listed, and the cored
  ones counted. With a colonial nation of its own in the region, the listed provinces go to it; otherwise, with more
  than MAX_CROWN_COLONIES (4) cored, FUN_140483c70 makes one.
- **Making one** (FUN_140483c70: the first dynamic tag with no provinces; FUN_140481050 type 1, dynamiccountries.cpp):
  government `republic` with `colonial_government` (whose effect swaps in crown_colony_government for a crown colony);
  the overlord's technology group (+0x2448); culture FUN_140485090 and religion FUN_1404853c0 (the commonest among the
  new country's provinces of those found on the overlord's capital's continent, ties to the higher id, else the
  overlord's); each province moves to it, and where the overlord had a core the core moves too (FUN_140a06100,
  FUN_140a062d0); the capital is the most developed province, starting from the last (FUN_140a0d180).
- **Colonists**: none of their own. The study's colonial nations are crown colonies (crown_colony_subject: colonial
  growth +10, autonomy -0.1) and colonise with Expansion's colonists (C00 in 1600: expansion_ideas 7, two colonists).
- **Mercator**: 75 dormant slots C00..C74 (MAX_COLONIAL_NATIONS) are added at import. Not modelled: the landmass and
  distance parts of FUN_1409fabe0 (continent only), colonial nation colours (the overlord's), names, and
  colonial_ideas' display texts.

## Colony budget, upkeep and the exploration plan (2026-12-10, mapped, not ported)

- **Budget line 2, colonies** (FUN_140122180, the AI budget allocator): the share is COLONY_BUDGET_FRACTION (0.4) x
  the income term (FUN_14011f0e0) / 1000, x 1.5 for a colonial subject (+0x145), + the +0x78c term when the country
  has no colonial subject; x a factor of 500, 1000 for the `ai_colonialist` personality, less 20% per colonial
  subject (+0xde8 list, flag +0x27). It is capped by COLONIAL_MAINTENANCE_FACTOR x 3 / 12 x 1.2 per colonist (free ones
  and the whole count) and kept within 1.2 x of last month's +0x7e0. The result is written to +0x430 + 2 x 4.
- **Upkeep** (FUN_14034b7a0, COLONY_MAINTENANCE_COST): each colony in progress (settlers +0x3f8 > 0, not a city)
  costs COLONIAL_MAINTENANCE_FACTOR x 3 x (1000 + modifier 0x177 when it has natives (+0x970) + (n - colonists)^2 x
  1000 for the n-th colony over the colonist count) / 1000, per month (the / 12 division). The decompiled product
  reuses a register for its last factor, so the exact form is not certain; not ported.
- **Exploration plan** (FUN_140149880, ai_plan_exploration.h): a country with modifier 0xe3 (may_explore) picks, from
  its province list +0x640 (else every province, list DAT_14233fed8 + 0x440), provinces it has not discovered (+0x5e0
  bit per country) within 1.25 x its colonial range (FUN_1403518f0 with 1250); the score (FUN_1401b3a30) counts the
  target's undiscovered or unowned-native neighbours, adds a random part, and divides by the distance. The best is
  given to an explorer. This explains EU4's discovery; Mercator's stand-in (the coast within range is known) is
  close to it but instant.
- **Still not found**: where the AI chooses a colonist's target (the command factory above FUN_1409d8fc0).
- **Found: the AI colonisation plan** (FUN_1401b44b0, ai_expansion.h): skipped for a country with no provinces or
  no colonists; collects its colonists' current targets and its colonies in progress; a colony at or below
  ABANDON_COLONY_SIZE_THRESHOLD x 1000 settlers gets an abandon action (vtable 141c642a0). With a free colonist and
  the upkeep with one more colony (FUN_14034b7a0 with 1000 extra) below the colony budget (+0x438, from line 2 of
  FUN_140122180), FUN_1401b5170 lists candidates with weights, and the one with the highest (random % w + 2w) gets
  the colonist. FUN_1401b5170's weight lines did not decompile (an elided call, FUN_140262060), and the budget needs
  the allocator's income term (FUN_14011f0e0, not ported), so this brake is not ported: Mercator's AI sends a free
  colonist to the nearest province in range without a budget.

## Invasions, entry points (2026-12-10, mapped, not ported)

- **The per-country military plan update** is FUN_14014acc0 (the CAIKing agent's tick). In order it runs the agent
  housekeeping, FUN_1401574b0, FUN_140157890, FUN_140148f10, FUN_140148b50, the exploration plan FUN_140149880 (or
  FUN_1401493a0 in multiplayer), FUN_14014a2e0, FUN_140158d20, FUN_140154f00, FUN_140155420, FUN_140154620, then
  FUN_140154140 / FUN_140155f10, and builds the invasion target list with FUN_14014d8a0.
- **Invasion targets** (FUN_14014d8a0; the console command `invasion <province>`, FUN_140e77890, forces one through
  gamestate +0x74d4, negative = none): for each landmass group in the country's list +0x13f0 with units, a weight of
  clamp(n, 1, 10) x 20, + 200 when it is the capital's (+0x338), + 100 when not overseas (FUN_1409fabe0), object type
  0x165 (vtable 141c3ae70) posted through FUN_140159a70; and for each enemy in the war list +0x1548 (with the
  rebels / natives / pirates tags DAT_14233d8a4 / d8d8 / d8dc), FUN_14014cc10 adds that enemy's targets, after the
  FUN_1403c5bd0 test. The decompile drops several lines here (elided calls), so the exact conditions are not read.
- **What porting needs**: Mercator's armies do not board fleets (preview_advance_ai moves 12 land steps); invasions
  need naval transport (embark, sail, land, the transport capacity), which the military simulation lacks, before
  this target list can be used.

## Colony upkeep and the AI's colony budget, ported (2026-12-10)

- Upkeep (FUN_14034b7a0, the 14034bc40 - 14034c160 sequence): base COLONIAL_MAINTENANCE_FACTOR x 3; factor 1000 + ((n - colonists) x 1000)^2 / 1e6 past the colonist count (country +0x3f8), floored at 0; then x (1000 + colony_cost_modifier (0x25f) + local_colony_cost_modifier (0x260)) / 1000; monthly /12. Not ported: the natives term (modifier 0x177 path) and the local modifier (no province source).
- The monthly budget FUN_140122790: income term (FUN_14011f0e0) = sum of the income slots +0x770 except 9, 10, 11, 13, 14 (and 7 on request) less FUN_14036a540's [6] (loan interest), [9] (+0x810) and [11] (+0x814), floored at 0. It then fills the lines through FUN_14011f780, FUN_1401200a0, FUN_1401206a0, FUN_140120d60, missionaries (MISSIONARY_FRACTION), FUN_140121220, FUN_140121dc0, FUN_140121f70, subsidies (SUBSIDY_MAX_BUDGET_FRACTION, SUBSIDY_DESIRE_TO_PRIORITY_RATIO) and colonies (FUN_140122180), each clamped to [min, max]; the surplus goes out through FUN_140123ae0 and an overspend is taken back through FUN_140123f70.
- Ported in eu4_preview_colonies.hpp: upkeep paid monthly (expense slot 9) and the plan's test that one more colony's upkeep stays below the colony line, with the line at its maximum. Effect over 1444 - 1598: 167 colonies (133 before the change; EU4 330). The brake seldom binds because Mercator's countries have few colonists, not too much money.

## Undecided triggers in the AI's weights: religious_unity and personality (2026-12-10)

The idea-group choice (FUN_14009dcf0) multiplies ai_will_do; a modifier whose trigger is undecided keeps factor 1. religious_ideas' weights test religious_unity (x 0.25 at 0.95) and personality = ai_diplomat (x 0.75); neither was a trigger key in Mercator, so religious ideas went unpenalised: 183 picks in the first 130 game years against 40 groups held in EU4's 1600 save. Both are now triggers: religious_unity as the unity the cardinal weights use (+0xee0 share of counted development plus the modifier, within 0 and 1), personality as the country's AI personality. After: religious ideas leave the top six; spy, offensive and administrative lead (EU4 1600: offensive 293, spy 242, defensive 202, administrative 153). The MERCATOR_UNDECIDED_DUMP list (83 days, 1445) still shows coalition_target, num_of_powerful_estates, has_disaster_progress, is_hegemon and others at the top.

## claim = <country> in country scope (2026-12-10)

cb_conquest's prerequisite (common/cb_types/00_cb_types.txt, "claim = FROM") was undecided (MERCATOR_UNDECIDED_TRACE=claim), so the claim casus belli was never available. Now true when the scope country claims any province the named country owns. num_of_powerful_estates (45,240 undecided in 83 days) is not ported: its name string at 14213ce24 has no code or data reference in the headless analysis (three searches), so its threshold is not read; coalition_target needs coalitions, which Mercator does not model.

## The AI cancels alliances (2026-12-10)

- The alliance action (vtable 141c80720) serves both offer and cancel: byte +0x38 is 1 for an offer ("ALLIANCE", FUN_140513240) and 0 for a cancel ("CANCELALIANCE"; CANCELALLIANCEDESC in FUN_140512c70). The wish dispatcher FUN_14012b860(minister, wish, cancel) builds it with +0x38 = !cancel; the alliance wish is type 0x293d (FUN_140596e40 tests the relation with FUN_140a68d50).
- The executor FUN_14012b1f0's first loop sends a cancel for every wish (minister +0xab0) with a score (+0x24) whose relation's +0x30 date has passed and whose score (+0x28) is below DIPLOMATIC_ACTION_BREAK_SCORE (30, 14233dbe4), when FUN_140596e40 and FUN_140597630 hold.
- The score is the offer's (FUN_1405132b0); a target in the relation's +0x170 list with acceptance above -10 keeps at least 30 (the list is taken as the current allies: inferred).
- Two acceptance terms for a current ally: the attitude is allied (+0x30, +50), and FUN_1404ebb70 (too many relations) returns 0 when A already has a relation with B (FUN_140a752b0).
- Ported in preview_ai_alliance_day: each due AI country at peace re-scores its allies that are among its candidates (the wish list: befriend list and land neighbours, inferred) and cancels below 30. 1445 check: num_of_allies 124 -> 125 matches; one wrong break left (TDO - MNA, a -1000 term).

## AI armies: merged stacks and sea crossings (2026-12-10)

Why wars did not end: the yearly war log (MERCATOR_AI_PEACE_DEBUG) showed many wars at war score 0 for years with both enthusiasms below 0 (the time term, PEACE_TIME_MONTHS 60 then +1 a month, is eu4.exe's: a stalemate ends only after about nine years). Most were wars across water (TUR - FEO, ENG - ULS, ENG - TYR): Mercator's armies could not cross the sea, so no battle or siege ever happened. Changes in preview_advance_ai (monthly; EU4's army planner FUN_14014acc0 and its path search FUN_14014cc10 are not ported, so both rules are stand-ins):
- idle land armies of one AI country in one province are merged (EU4's AI moves in stacks; one-regiment armies cannot besiege at SIEGE_FORCE_NEEDED_MULTIPLIER 3);
- an army with no enemy-held land reachable over land, whose country has a transport per regiment, takes a path through sea zones to the nearest enemy-held land (preview_find_path with embark); the fleets do not move and the crossing takes land speed. An army left idle at sea always takes this path.
30 years (1444 - 1474): 110 peaces (91 before), 75 taking provinces (60); countries 579 (591; EU4 502).
MERCATOR_AI_ARMY_DEBUG prints each land army of a country at war once a year.

## Discovery spreads (2026-12-10)

- Province +0x5a8 holds, per technology group, the date (hours) a country of that group first discovered it; +0x5c0 the same per religion.
- FUN_1409d56a0 (per province) gives the province to every country that has not discovered it (bitset +0x5e0; rebels, natives and pirates excluded) once group date + PROVINCE_DISCOVERY_YEARS_TECHNOLOGY (50, 14233f5c4) x 8,760 hours is past, or religion date + PROVINCE_DISCOVERY_YEARS_RELIGION (100, 14233f5c8) x 8,760 is past; the religion path is skipped when FUN_14040d2b0 holds (a check needing a full DLC set and a government or religion attribute; taken as false).
- FUN_140a0b2c0 applies it: a country reached through its group lowers its religion's date (FUN_1409d5450: group date + 50 years, with a random term inside the first 100 years), one reached through its religion lowers its group's date to religion date + 100 years.
- Ported (eu4_preview_colonies.hpp, preview_discovery_month and preview_discovery_spread) for the colonisable provinces (unowned land), monthly: dates are the first month a country knows a province itself (history discovered_by, a neighbouring owned province, or the explorer stand-in) or through the spread; the cross update gives the reached country's group and religion that month (the random term is left out).
- So any country with a colonist can colonise what its technology group found 50 years earlier, within its colonial range.

## Battles where one side cannot fight (2026-12-10)

A land battle whose side had no regiment able to fight on its first day (every regiment under 1 man or 0.01 morale, as
after a lost battle) was marked over without resetting the armies: both sides stayed "fighting" for good, so they never
moved, besieged or met another army, and their war stood at war score 0 for years (MERCATOR_AI_ARMY_DEBUG showed Hesse's
and Frankfurt's armies together in one province, one idle and one "fighting"). Now such a side loses at once and
retreats like any beaten side, as in eu4.exe, where a regiment under 0.01 morale leaves the battle (combat.cpp) and a side
with none left is beaten. 30 years: countries 579 -> 568 (EU4 502), wars running in 1474 9 -> 5 (EU4 9).

## Calls to arms: enemies too far away (2026-12-11)

FUN_140395c70 (the call-to-arms score) subtracts min(1000, d - CONQUEST_INTEREST_DISTANCE) when d, the called
country's border distance (FUN_1402d21e0, its own and its subjects' provinces) to its nearest enemy, is above
CONQUEST_INTEREST_DISTANCE (100, DAT_14233e540; DIPLO_ENEMIES_TOO_FAR_AWAY). The test runs when the call action's flag
+0x48 is set: the declaration's calls (FUN_140502e80) and the AI's (FUN_140133b70) set it; the coalition call
(FUN_140506290) sets it to the negation of its parameter. Ported in preview_call_to_arms_score / preview_war_sides
(also the AI's feasibility coalition). Not ported: the exemption when the enemy is in the called country's
FUN_1400e66a0 list, the rival variant (FUN_1403d2d00, DIPLO_RIVAL_ENEMIES_TOO_FAR_AWAY), and the other-war vetoes of
the same function (DIPLO_MULTI_WARS -1000, DIPLO_FIGHTING_OTHER_WAR -30 / -50 / -1000), whose conditions (local
flags and FUN_1403b3030 comparisons) are not read yet. 55 years: wars started 101 -> 97; most allies are neighbours.

## Fabricating claims (2026-12-11)

The fabricate-claim action's vtable is 141c7dfd8 (the object FUN_140586450 builds; 141c7dfe0, read earlier, is 8 bytes
in, so the offsets below were first noted 8 lower): +0xc8 the AI's score FUN_140576a40, +0x118 the cost FUN_140577350,
+0x108 1 (`mov al,1`: the cost is paid in spy network), +0x100 0 (`xor al,al`: no diplomat), +0x48 the execution FUN_140575490 (pays, then FUN_140a069c0 adds the claim at once), validity FUN_140576250
(FABRICATECLAIMDESC_AT_WAR, IS_SUBJECT_OF, NATIVES_CANT_FABRICATE).
- Score (thousandths): 0 for a province the actor claims or cores, of its overlord or an ally; v = the province's
  conquest value (+0x470, conquer_prov), 0 below PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD (1; loaded by FUN_1414a7650,
  the whole-number loader that also reads CLAIM_LOSE, unlike FUN_1414a6e90 for fixed point); (BASE_FACTOR 25 + v x
  STRATEGY_FACTOR 0.5) x OTHER_CB_FACTOR (0) with another usable casus belli (FUN_140d9c8d0) x NOT_ADJACENT_FACTOR
  (0.5) x HRE_EMPEROR_FACTOR (0.5) or HRE_FACTOR (0.75). Further terms not read: the personality multiplier, the
  FUN_140aefd80 divisor and the +0x13a0 count, the human-target difficulty scaling, and the subject path
  (VASSAL_FABRICATE_CLAIMS).
- Attitude and antagonism (read 2026-12-11, ported): for an independent actor, an attitude without predicate +0x18
  (rival, hostile, outraged, domineering, rebellious) scores 0, so only those targets are fabricated on. A domineering
  attitude (+0x28 and +0x18) scores 0 when the actor already claims one of the target's provinces, else v = 400 for any
  of its provinces, on the conquest list or not. The value is then x (100 + the antagonism entry +0x4e8) x 1000 /
  100000 (with 100 when there is no entry) before the multipliers.
- The hostile attitude (FUN_1400e6850) is ported with it (`preview_ai_hostile_score`): 0 for a rival, overlord or
  subject; needs an antagonism entry above 24, vassal score (FUN_14017d790) and opinion below 100; 1000, / 2 under 100
  antagonism, x 2 / 4 / 8 from 200 / 300 / 400; x 2 / 4 / 6 / 8 / 10 for opinion below 0 / -50 / -100 / -150 / -200,
  / 2 from 50; x min(3000, relative strength) / 1000. It beats neutral's 750 with the x 1.5 for the current attitude.
  The antagonism list is kept per country (`ai_antagonism`) from the 30-day pass. Not ported: relation flag 2
  (20,000,000), FUN_1403b9120 (1,000,000), the other's flag doubling the base, FUN_14017d7f0's second desire value.
  Ten-year run: 879 hostile attitudes in 1456 (the 1444 save holds 839).
- Cost: FABRICATE_CLAIM_COST (20) x (1 + fabricate_claims_cost (modifier 0xa2) + 0.5 when both are in the HRE + 0.25 x
  the actor's claims on the target's provinces), at least x 0.1, rounded, at most 90.
- Paid in spy network, not power (corrected 2026-12-11): the common check FUN_1404e9d00 fails with SPYNETWORKTOOSMALL
  when the actor's network in the owner (relation +0x18, hundredths, x 10) is below the cost (thousandths), and asks for
  no diplomat (NODIPLOMATS / ENROUTE follow +0x100); the send FUN_1404ea820 takes round(cost x 100 / 1000) hundredths
  off the network (the owner's, or its overlord's for a subject: FUN_1403b9fa0) and counts the action in the usage map.
  The localisation agrees (FABRICATE_CLAIM_SELECT_DESC: "will reduce the size of our Spy Network by $COST$"), and the
  study saves hold no fabrication in progress. Earlier versions charged diplomatic power and sent a diplomat (inferred
  travel); both are gone. The claim is made at once.
- The AI's choice: one action per diplomacy tick among all its diplomatic actions (eu4_preview_ai_alliances.hpp); see
  "Spy networks" below for how networks are built. EU4's 1450 save holds about 2,260 claims, 1460 about
  3,000; Mercator fabricates about 180 a year.
- 55 years: wars started 97 -> 147 (EU4 247 in 1445 - 1494), wars running 3 - 6 -> 10 - 16 (EU4 11 - 13); countries in
  1474 578 (EU4 502).

## Favours and trust (2026-12-11)

**Why it matters.** An AI ally answers an offensive call with `preview_call_to_arms_score`: with trust at 50 and a full
army the score is 0 and the call is refused (it must be above 0). Mercator's trust stayed at its start value, so no AI
ally ever joined an attack: in a 1444-1477 run 107 of 121 declarations faced a lone defender and the attackers' side
grew only through subjects. In the study's EU4 game (1445-1490, 246 wars), 141 attackers had company and 139
defenders had allies; allied pairs in the 1475 save hold trust 75 (median; deciles 55-85) and 2-11 favours.

**Monthly favour gain (`FUN_1402f8900`).** Tooltip strings FAVOR_ALLIANCE_TT, FAVOR_ALLIANCE_BLOCKED_TT,
FAVOR_LACK_OF_ALLIANCE_TT (StringRefs). In A's relation record about B (table +0x1510, stride 0x48; favours at +0x20 in
thousandths, trust the byte +0x1e):
- r = round(strength(B) / strength(A) x 1000), the strengths the caches +0x96c8 (`FUN_14093ca70`, manpower strength);
- allied (B's relation list +0x158 holds A) and not blocked (`FUN_140411bf0`, the refused-offensive-wars flag): +
  (1000 + r) / 12 a month (magic -0x513cc1e098ead65b, >> 13: / 12000);
- blocked, or not allied: -83 a month;
- the curry-favours terms (diplomatic reputation, opinion x 10, a modifier clamp) need a diplomat sent to curry favours.
Checked against the saves (31 yearly saves 1445-1475): Poland's record on Riga gains 1.25 a year, Portugal's on England
2.8 and England's on Portugal 1.5 (1 + r and 1 + 1/r for r = 0.55).

**Spending.** INCREASE_TRUST_COST (DAT_14233db7c, 10), INCREASE_TRUST_AMOUNT (DAT_14233db80, 5) and
MIN_FAVOURS_FOR_ADDING_TRUST (DAT_14233db84, 100) are read by the AI tick `FUN_14013d4c0` (at 14013f10b: for each
country in the list +0x19b8, favours >= DAT_14233db84 x 1000 and trust < 100 issue the action, vtable 141c54e98, with
amount and cost), the trade-favours window `FUN_140eebc20` (the amount bought: min(favours / cost, (amount - trust +
100) / amount) steps) and the command factory `FUN_14035d210`. The saves show each allied record spending 10 for +5 as
soon as it holds 10 (Castile-Austria 9.5 on 1448.1.1, trust 55 and 2.6 favours on 1449.1.1; Hungary-Ragusa 9.5 -> 0.8
and +5 in 1452; Portugal-England +5 every 2-3 years, 60 -> 100 by 1475); the scale of the 100 threshold is not
identified, so the purchase is made at the cost.

Ported in src/extension/eu4_preview_ai_favors.hpp (monthly), with trust bought added to `preview_start_trust`.


## The AI's peace deal (`FUN_14098c0e0` / `FUN_14098b670` / `FUN_140979a40`, ported 2026-12-11)

Decompile: ghidra_out/peacedeal.txt; the province item's AI value `FUN_1409a8760` in po_cede.txt (vtable of
`CededProvinceTreaty` around 141cd4f00, after its class-name strings); define addresses from the loader `FUN_14048c940`
(ghidra_scripts/DefineTable.java -> ghidra_out/define_table.txt, 2,416 names).
- **The builder.** `FUN_14098c0e0` calls `FUN_14098b670` up to 1,000 times; each call adds, of the candidate items
  (offer +0x88) whose war score cost with the deal stays at or below the cap (the war score, at most MAX_WARSCORE),
  the one with the highest deal value, and the loop stops when the cost reaches the war score or nothing changed.
  Items of the losing participants that have none yet (types 3 and 5) come first.
- **The value** `FUN_140979a40`: the item's AI value (vtable +0x110), x PEACE_TERMS_CB_MULT when the war goal allows
  the item, a minimum per country (`FUN_140374650`) except for gold (type 0) and types 7 and 11, and a random part
  PEACE_RANDOM_FACTOR when asked (not in the builder's call).
- **Gold** (type 0): the loser's income (+0xe3c, x a byte at +0x1105) in thousands, at least 1, x PEACE_COST_GOLD_MAX,
  stepped by PEACE_COST_GOLD_STEP. Not ported.
- **A province** (`FUN_1409a8760`): see `preview_ai_province_term_value` (eu4_preview_ai_threat.hpp) for the order
  of the PEACE_TERMS_PROVINCE_* factors and what is left out.
- **Ported:** `preview_ai_peace_terms` builds the deal from the occupied provinces of every country of the losing side;
  the province's owner loses the prestige and gains the revanchism. Annexation follows when a country loses its last
  province. Not yet ported: gold, vassalization (po_become_vassal), release and return of cores, and receivers other
  than the winning leader.
- **Vassalization** (`FUN_1409afa30`, the slot two before `FUN_14099d3b0` in the vtables at 141cd1cd0 / 141cd4a78,
  whose name function writes ENFORCED_VASSALAGE; decompile ghidra_out/po_vval.txt): v = PEACE_TERMS_VASSAL_BASE_MULT
  (500, "only applied if the AI has vassalize priority") x PEACE_TERMS_BASE_SCORE, against about 10 - 90 for a
  province, so a valid vassalization outweighs any deal of provinces. It is 0 when: the item is for a third country;
  `FUN_1403ae8f0(target, ..., receiver)` (not identified) is above 330 (660 when the receiver's government passes
  `FUN_1407ac920`) unless the receiver's religion flag +0x589 and `FUN_1409759c0` hold; both governments pass
  `FUN_1407ac920`; the receiver already has more than 2 subjects of the kind flagged at +0x14a (6 when
  `FUN_14009a4c0`); otherwise also when the target's opinion of the receiver is below -100, or when neither the
  interest test (+0x140) nor the casus belli object's +0x28 holds. Not ported: three of these tests are not
  identified, and a guess would decide every war that qualifies.
- **Annexation** (`FUN_1409b2bf0`, vtable at 141cd4e58, PEACE_CANNOT_ANNEX_COST in its tooltip): begins with the
  capital's pillage value x PEACE_TERMS_PILLAGE_CAPITAL_MULT (`FUN_1409b0e00`); read no further.

## Why the AI's treasury grows: no buildings (measured 2026-12-11)

The 10-year ledger (MERCATOR_ECONOMY_DUMP `ledger` lines, divided by the 10.2 years they cover) against the EU4 study's
1455 save (`lastyearincome` / `lastyearexpense`, tools: cmpledger.py with the save path):
- income matches: tax 13.8k / 13.4k, production 3.6k / 3.5k, trade 4.5k / 4.5k (Mercator / EU4, per year);
- upkeep matches: army 8.6k / 7.9k, fleet 0.94k / 0.94k, forts 2.6k / 2.5k, state 1.26k / 1.19k;
- missing: buildings 0 / 5.0k (46 EU4 countries), fort construction 0 / 1.4k, peace payments 0 / 0.3k, spoils 0 /
  0.4k income; higher: raising armies 1.4k / 0.85k, advisor hiring 0.32k / 0.05k.
The missing 6.4k a year of buildings and forts is about the treasury surplus (1455: 101k / 57k).

The building spender (`preview_ai_buildings_day`, FUN_140119320) runs but never pays. MERCATOR_AI_SPEND_DEBUG now
prints its gate counts every 30 days: in 400 days 16,481 turns, 3,079 choices, 0 funded. Two causes:
- **Technology.** Established countries have nothing to choose. At the start France can build only `fort_15th`:
  temple and marketplace need level 4, workshop 6, and France is at 3. Level 4 costs 1,036 - 1,144 administrative
  power before 1449 (the ahead-of-time penalty until its year, 1453), above the 999 cap, and France spends its power
  on stability and cores (60 - 125 held). Over 10 years the AI made 319 technology purchases; in EU4's 1455 save 302
  countries are at administrative 4 or 5, and France, the Ottomans, Poland, Burgundy and Ming are at 4/4/4.
- **The pool fund.** The default split (`preview_ai_budget_funds` without MERCATOR_FUND_SPLIT) drips 1 ducat out of
  the pool every other day and returns 35% of new money, so a country earning under about 28 a month keeps a pool
  of 0: the natives that do choose a building are never funded. With the traced split (MERCATOR_FUND_SPLIT=1,
  FUN_14018e7f0) 8 buildings were funded in 10 years.
Next: the technology choice against EU4's research rate (the reserve, the stability and coring order), then the
pool under the traced split, then the ledger again.

## Technology, development and the pool fund (2026-12-11)

**The development score was 1,000 times too large.** In the development pick (`FUN_1400bcb50`) the score is
PS_IMPROVE_PROVINCE_BASE x 1000 (fixed point) x 1000 / the cost in fixed point: 1000 (1.0) when a point costs the base,
then x 0.5. The spending tree's thresholds 2000 / 1000 / 660 / 330 therefore ask for a point at 1/4, 1/2, 3/4 and 1.5 x
the base. Mercator multiplied by another 1000, so every owned province passed the 2000 threshold. The tree ends its
block once a province passes, so at peace the AI never reached the technology steps below it. Also restored: the at-war
flag (country +0x289b) skips every development call above 330. The defines (`NCountry.PS_IMPROVE_PROVINCE_BASE`,
`NAI.DEVELOPMENT_CAP_BASE` / `_MULT`) are now read through the mod overlay, the development cost included.
- 10 years from 1444, development +531 (EU4's study +248; before the fix +1,532). Military development dominates (401
  purchases); stability (1,370) is the largest administrative sink.
- Technology: 294 purchases among surviving countries, 1445 - 1455 (EU4 688). Administrative 4 is reached by 14 countries
  by 1453 and 117 by 1455 (EU4 153 and 288): about 1.5 - 2 years behind. Monthly power income matches EU4 (median 8 / 5 /
  5 against 7 / 5 / 5), and countries still at level 3 hold the same power in both (median about 600). The gap is the
  stability spending (Mercator 1,095 purchases to +1, against about 600 countries that start at 0 in EU4). Of 603
  stability losses, 145 are rulers' deaths and 453 event effects (random events 5060 comet, 713, 5055, 5045, 726 ...).
  Whether these events fire more often than in EU4 is not settled (EU4's saves do not record fired events).
- MERCATOR_STAB_DEBUG prints each stability loss with its source (death, the event id, no casus belli). The economy dump
  now writes `tech TAG adm dip mil power_adm power_dip power_mil gain_adm gain_dip gain_mil`.

**The pool fund, and why the AI did not build.** EU4 spends about 5,000 ducats a year on buildings from 1450 (30 - 59
countries a year, each one building of 90 - 200), and 1,100 - 3,000 on forts; Mercator spent nothing. Buildings are paid
from the pool fund (country +0x404, confirmed in `FUN_14011dc00`: the request queue `FUN_14011ee10` gets a copy of it as
its allowance). The funds are filled by `FUN_14018e7f0`, now read fully:
- **The saver test `FUN_14018f1e0`:** fewer than 3 advisors employed, the month's balance (`FUN_14033d240`: the regular
  income slots of +0x770 less the running expense slots of +0x7bc) above 2 ducats, and fewer loans than
  FIRE_ADVISOR_LOAN_REQUIREMENT (5). A first branch for meritocracy governments (modifier 0x128 below 0 and an empty or
  low-skill advisor slot) is not ported.
- A saver's savings are released; its take-back takes from the navy, then the land fund (no regiment wanted), then the
  pool; half its navy share and (unless it needs an army: at war, threatened, or under half its force limit) half its
  land share go to the pool.
- **After the split, on the funds' totals:** a saver wanting no regiment and no ship moves the land and navy funds whole
  into the pool; a saver wanting a regiment splits the navy fund between land and pool; any other country wanting a
  regiment moves pool and navy whole into the land fund. Wanting a regiment and needing an army, the land fund is then
  topped up to its share of the three, from navy and pool in proportion (LAB_14018ef44). Land and navy are capped at
  48 x the regular income (a literal 0x30).
- A non-saver's take-back takes from the pool while it holds a ducat, else the navy, the land fund (no regiment
  wanted), the pool, the land fund; all three under a ducat are emptied and split again whole.

Ported into both paths: the traced split (MERCATOR_FUND_SPLIT=1) and the default cycle (the observed 1-ducat drip, now
taking its ducat by the traced order, with the saver rules and the cap). The non-saver's move into the land fund stays
out of the default cycle (MERCATOR_DRIP_LAND_MOVE=1 adds it): the drip is the stand-in for the army post's timing.
- 10 years: buildings funded 0 -> 49; treasury 1455 100.8k -> 94.0k (EU4 57.3k); regiments 4,439 -> 4,475 (EU4 3,932).
- 83-day exactness against pq45: army upkeep (expense_6) 473 -> 467 exact; everything else unchanged. Guard: 613 / 606
  / 472, recruiters 252 (153 of the save's 189), treasury within 1: 405 (401 before).
- **Open:** EU4's builders include small countries (income 20 - 50 a year) that cannot pass the saver test; their pool
  should stay near 0 under these rules, as Mercator's do (their money sits in the land fund up to its cap). Some rule
  that fills a small non-saver's pool is still missing. Fort construction (`FUN_14011ca10`, the next requester after the
  building spender) is not ported.

## Where the AI builds forts (located 2026-12-11, ported the same day)

EU4 spends 1,100 - 3,000 ducats a year on fort construction from 1447 (expense slot 13). The requesters in the pool
fund's queue (`FUN_14011dc00`) are not it: `FUN_14011ca10` is monuments (`FUN_14011d140`, great projects, skipped
with any loan), `FUN_140119c80` trade-company investments (TRADE_COMPANY_INVESTMENT_COST_THRESHOLD),
`FUN_14011a4f0` centres of trade, `FUN_14011b2e0` advisors, `FUN_14011ba80` loan repayment, `FUN_14011bd70` Defender
of the Faith, `FUN_14011c3b0` cardinals, `FUN_14011c780` indulgences. The fort minister `FUN_140157890` only mothballs.
The only reader of FORT_CAPITAL_DESIRE is **`FUN_1401174d0`**, which writes the building spender's choice
(+0xa50 building, +0xa60 value per ducat, +0xa68 province): forts compete with buildings in the same choice.
- Allowed forts n = round(the country's development +0xe1c / AI_FORT_PER_DEV_RATIO 75) + 1 (+2 with
  `FUN_1407ac110` on the government), at most the province count; half = n / 2. The current count is the provinces
  holding a fort building (province modifier entry 0x28c7 whose building has the fort flag +0x778); the level wanted
  (`local_154`) is the fort building's `fort_level` (modifier 0x66) of the country's fort type (+0x2028).
- Per province, a need value: its development (three parts) x three unidentified factors (no core +0x42c, `FUN_140a1d200`,
  `FUN_140197670`) / 30; x 3 when a neighbour belongs to a country on the AI's threat list (`FUN_14017d670`), x 1.5
  when it is foreign. The highest fort level among the neighbours is kept (+0x18).
- Candidates (`FUN_14032acb0`, can build): a new fort only while under n, an upgrade only from half on. Target level =
  the wanted level + 1 in the capital (`FUN_140a05400`); the capital adds gain x FORT_CAPITAL_DESIRE. The value sums
  the uncovered levels over the province and its neighbours (`FUN_1400d0070` on the need map), x (2 x an area value
  +0xd4 + 1) x the building's scripted factor (`FUN_1401e3850`) x target / gain, / a float constant
  (DAT_141dc17c0), / (`FUN_14033d690` x c + 1); then x FORT_ON_BORDER_MULT on the border, x FORT_NEXT_TO_FORT_MULT
  next to another fort, and a term for the fort count against half and n. It replaces the building choice when larger.
- Read later the same day (`preview_ai_fort_choice`, eu4_preview_ai_buildings.hpp): the constants are 0.9
  (141dc15e0, no local autonomy: +0x42c is local autonomy, clamped to 0 - 100,000 and raised by bankruptcy), 0.8
  (141dc15c8, `FUN_140a1d200` false: no neighbour of another owner, i.e. off the border) and 0.5 (141d99d94,
  `FUN_140197670` false: the province history shows no enemy, rebel or non-allied country in the last 100 days); 1.0,
  1000.0 and 200.0 (141dc1604, 1938, 17c0). `FUN_1400d0070` is a thousandths product, `FUN_1400cfcd0` / 1000,
  `FUN_140a05400` the capital test, `FUN_14033d690` the loan count, and the "area field" is the terrain object
  (province +0x28 -> +0x30, read with NOMAD_NON_PLAINS_SHOCK_PENALTY elsewhere): +0xd4 is taken as its `defence`.
  The count starts from +0x1fd4, the provinces holding a fort building (the country cache, FUN_140940...), and adds the
  forts under construction (entries 0x28c7). The count term below half is (half - ncap) x 2 / half + 1 as the
  disassembly reads (0x14011805b: EDX = half, [RBP + 0xb8] = ncap), negative, so no country below half its allowance
  starts a fort.
- **Why no capital was fortified.** AI_FORT_PER_DEV_RATIO and FORT_CAPITAL_DESIRE are registered with `FUN_1414a7650`,
  whose value is `(longlong)` of the lua number (`FUN_1417eb890`), so FORT_CAPITAL_DESIRE 0.5 is 0 and the capital term
  vanishes; the capital keeps only its higher target (wanted level + 1).
- Assumed: the country's fort type (+0x2028) is the unlocked `influencing_fort` building with the highest fort_level.
  Not ported: the +2 allowance for governments with `FUN_1407ac110`; the lower fort type below half (never chosen).

## Saving for a chosen building (2026-12-11)

**The gap.** In 1454 EU4 spends 5,095 ducats on buildings across 47 countries; Mercator spent 4,976 in ten years across 22.
The 1454 builders are mostly small (median income 2.9 a month, others 2.0); only 13 - 15 of 50 pass the saver test in the
save's last-month tables (others 54 of 555), and their treasuries hold 53 - 68 months of income, under the 96 that the
48 x income caps on land and navy would need before new money reaches the pool. Yet the request queue (`FUN_14011ee10`)
pays only while the pool (+0x404) covers the cost. In Mercator, of 146,000 building turns 31,700 chose a building and 49
were funded: small countries' land funds sat at the cap (RIG: pool 1.5, land 113.7, income 2.37).

**The rule.** Country +0x714 (the budget's +0x33c) is written only by command 0x3002 (0x1402b2102), issued by
`FUN_14011dc00` (set when the country has loans, +0xde8) and by the building spender `FUN_140119320` (set while it has a
choice, +0xa50 / +0xa68, cleared on a turn without one). `FUN_14018e7f0` treats the flag like the saver test (its bVar1):
the take-back starts from the navy and land funds, after the split a country wanting no regiment and no ship moves land
and navy whole into the pool, and new savings take INCOME_SAVINGS_FRACTION. So a country saves its treasury for the
building it chose. Ported as `ai_saving` (both the default cycle and `MERCATOR_FUND_SPLIT`).

**Loans, not subjects.** `FUN_14018e5f0`'s and the share halving's +0xde8 test is the loans list (`FUN_14033d690`
counts it, `FUN_14011dc00` repays from it); the port had read it as subjects. Fixed in both cycles.

**Loan repayment (ported 2026-12-14).** (`FUN_14011ba80`, one of the pool fund's requesters in `FUN_14011dc00`, every pass): one
request per loan (country +0xde8, n = +0xdf8 loans), cost = the amount (+0x2c) plus the interest still due
(`FUN_14086b4b0`: the months left to the due date, then `FUN_14086b690` = amount x months / 100 x interest / 12 in
Q15 fixed point, at least 0), desire = REPAY_LOAN_BASE_AI_DESIRE (5) x n / cost. The
queue `FUN_14011ee10` sorts every request of the pass by desire and pays from the highest while the cost fits a copy
of the pool fund (+0x404), stopping at the first that does not. A building's desire is its value per ducat (+0xa60)
x 100 (`141dc18c8`), so a chosen building normally comes first. Not ported: the gate (+0x710 == -1, or +0x289b clear
and `FUN_140359e20(country, 1) == 0`; not identified, taken as passing) and the single request (command 0x28b3)
made with 1000 loans or more. `preview_ai_loan_requests` / `preview_ai_pay_requests` in
`src/extension/eu4_preview_ai_buildings.hpp`, tests in eu4_sim_tests.cpp.

**Forts in the same choice.** The EU4 saves (1446 - 1455) show 1 - 5 new forts a year; every builder had at least half
its allowance (round(development / 75) + 1) built already, as `FUN_1401174d0`'s count term requires (negative below
half). No capital was fortified in 1447 - 1449 although 549 capitals have only `capital_city`'s level 1: the capital
desire define is read as a whole number, 0 (see "Where the AI builds forts"); the selector is now ported.

## Why Mercator declares 3 - 4 times as many wars (measured 2026-12-11)

**Declarations, 1445 - 1455.** EU4 (the study's 1456 save, war histories): 101 wars, 70 `cb_conquest`, 17 `cb_sengoku`,
6 `cb_flower_wars`, 3 `cb_core`; the median attacker held 6 provinces, the median defender 2. Mercator (war log, same
years): 328, of which 291 `cb_conquest` and 20 `cb_core`; no sengoku or flower wars.
**Claims.** EU4 holds 27 claims on 1 December 1444, 63 in January 1445, 503 in June 1445, 1,687 in 1447, 2,263 in 1450
and 2,647 in 1453. Mercator starts with 47 and holds 2,894 in January 1447 (1,660 of them fabricated). Conquest wars per
claim and year: EU4 about 0.0035, Mercator about 0.0097, on 1.5 - 1.7 times the claims.
**Mercator's funnel, two years (MERCATOR_AI_WAR_DEBUG):** 29,902 diplomacy ticks, 1,304 rolls under the war chance
(4.4%: AGGRESSIVENESS 200 + 300 of 10,000), 976 actors past the exits, 2,549 targets with a casus belli, 105 feasible,
105 plans, 89 declared (EU4 about 22).
**Read this pass and ruled out as the cause:** the stability exit is stability below 0.0 (`XORPS XMM1` before
`FUN_1400cfb50` at 0x14012f0f7; ported); `FUN_1401340c0` multiplies both war thresholds by (int) sqrt(max(x, 66,120) x
2^-15), at least 1, so it can only raise the chance (not ported, x comes from `FUN_1403c33e0`); the four values at
+0x498 come from the list at country +0x1280 (+0x80), most likely the ruler's personalities, whose files carry
`war_chance_multiplier` (calm 0.5, careful 0.4, well advised 0.6, conqueror 1.75, ...): too few rulers for a factor of 3.
**Left:** the feasibility (`FUN_140131340`, 4% of Mercator's candidates pass), how many claims the AI fabricates (EU4's
saves do not mark fabricated claims), and the unported exits (occupation, revolts, the 120-day relation wait, +0xfc8).

## Where the extra claims came from: the mission trees (2026-12-11)

`MERCATOR_CLAIM_DEBUG` prints each claim a script adds (`claim+ TAG province source`, the event or mission), each
completed mission (`mission TAG key day regiments force_limit`) and, yearly, the countries by force limit less
regiments (`gap YEAR 0 1 2 3 4 5 6+`); the state dump's `claims` line adds the completed missions.
- **Before:** 1,340 scripted claims by January 1447, 1,168 of them from the generic `build_army_mission` (reward: a claim
  on every neighbouring province not owned, cored or permanently claimed). 211 countries completed it; EU4 40.
- **Not the trigger, not the armies.** `army_size_percentage = 1` holds at regiments >= force limit in EU4 too (France1445:
  3 countries at the limit with the mission open, 325 below). EU4 has as many countries at their limit (242 in 1446 and
  252 in 1447 against the 1444 force limits; Mercator 190 and 291).
- **The trees.** Only 141 living countries hold `military_missions` in EU4's 1445 save. Mercator gave it to almost every
  country because (1) generic series were taken in file order, so `00_Generic_missions.txt` beat every regional
  series; (2) a scripted trigger in a potential (`has_new_aztec_inca_maya_mission_trigger`, `is_iroquois`) left the
  New World natives' series undecided, so 134 natives fell back to the generic tree; (3) `is_emperor` was unknown.
- **Fixed** (`preview_select_missions`, `read_preview_start_condition`): generic series last-loaded first, each only
  outside the span of the rows already in the slot; `name = yes / no` resolved through `common/scripted_triggers`;
  `is_emperor` from `history/diplomacy`. Living countries whose every slot matches the save: 251 -> 635 of 665.
- **Ten years with the fix (mt10, 1444.11.11 - 1456.1.1)** against the earlier run (wl1) and EU4's study:
  - `build_army_mission` completed 102 times by 1451 (EU4 about 43 by 1450); its claims 453 (before 1,168 by 1447);
  - wars started 1445 - 1454: 337 (wl1 328, EU4 94); claims in 1456 3,693, of them 2,199 fabricated, 468 held by dead
    countries and 204 on the claimant's own provinces (EU4 2,647 in 1453);
  - 1456: countries 552 (EU4 595), alliances 426 (475), treasury 71.1k (54.4k), regiments 4,406 (3,862).
  The mission trees are right now, but the war count did not move: claims are not what limits Mercator's
  declarations. Next: the declaration funnel itself (105 feasible of 2,549 candidates in two years, 89 declared against
  EU4's ~22).

## The war evaluation's truce wait and the hypothetical war list (2026-12-11)

- **Corrected: no "120-day relation wait".** `FUN_140a6fd50` is the truce's end: the relation's last peace date
  (+0x34) plus (TRUCE_YEARS + SCALED_TRUCE_YEARS x the war score at +0x24 / 100) x 12 months, rounded up (Mercator's
  `preview_truce_months`). The evaluation then waits `NAI.MIN_DAYS_AFTER_TRUCE_ENDS` (5; `141fc232c` x 24 hours) more:
  ported in `preview_ai_war_day`, read from the defines.
- **Who the AI's feasibility counts as defenders.** `FUN_140131340` builds the hypothetical war list `FUN_140503e70`
  (war goal type 0x165) and counts each defender entry whose call to arms `FUN_1405066c0` would accept (the call's AI
  score, vtable +0x120, above 0), or unconditionally when the entry's +0x14 flag is set.
- **Corrected: `FUN_140a7f470` is "leads the empire"**, not membership: for the HRE (`FUN_140099b60` +0x60) it compares
  with the Emperor at gamestate +0x15e0, otherwise with the first entry of the empire's +0x628 list. So the list at
  +0x628 is added (reason 0x11, flag set, all but the attacker) when the *defender is the empire's leader*. The note
  of 2026-12-07 ("the Emperor defends an HRE member against anyone but himself") read this the other way; the
  militarise rule built on it still matches the sampled posts, but its source is not this block. Where a member's
  defence by the Emperor enters the AI's estimate (if it does) is not found.
- **Why it matters.** Mercator 1445 - 1455: 103 wars by western-technology attackers, many between HRE members (Hansa on
  Lauenburg, Saxony on Anhalt, Bohemia on Passau, Milan on Mantua); EU4: 9. EU4's wars are led by Indian (28), Chinese
  (26) and Muslim (15) attackers; Mercator's by western (103), Indian (63) and Muslim (46).

## Alliances: the diplomacy tick, one offer per tick, acceptance terms (2026-12-11)

Measured first: on the 1445 study save 65 of 78 HRE members have an ally (42 alliances inside the Empire); Mercator had 9 of
78 at day 50. Traced and ported:

- **The tick** (`preview_ai_diplomacy_schedule`). The base AI module (`FUN_1400e4050`) starts each module's countdown
  (+0x20) at 0; the daily slot `FUN_1400e4890` lowers it when the module is active (vtable +0x50, `FUN_1400e6000`) and
  runs the tick (vtable +0x60, `FUN_14013d4c0`) at 0. The diplomat minister (vtable 0x141c3df20, constructor
  `FUN_1401296a0`) is activated by `FUN_140129b00`: countdown 1 + roll % 5; each tick resets it to 10 + roll % 15.
  The war evaluation runs on the same tick (it had its own guessed 25-day cycle).
- **The pass** `FUN_14013b810`. Every country whose capital A has discovered is a candidate; an existing alliance is
  always scored, anything else on a 1-in-5 roll, except in the first six months after the start date (gamestate
  +0x1df4, `FUN_1414c8030`) when every candidate is scored. Nothing is scored while A is in a league or coalition.
- **Wishes** `FUN_14012a7f0`: a record is created at score >= `DIPLOMATIC_ACTION_PROPOSE_SCORE` (or for an existing
  relation), updated afterwards, dropped when negative.
- **One action per tick**: the poster `FUN_140129b60` keeps only the best-scoring action (minister +0xa70), after
  the random term `score + (roll % (score x DIPLOMATIC_ACTION_RANDOM_FACTOR / 1000 / 1000)) x 1000` (applies to every score: the scores are in thousandths, see "The poster" below)
  and the per-action-type usage factor (1 - uses / (country +0x2750 x k))^2 (not ported: alliances are the only
  action posted today). The executor `FUN_14012b1f0` offers a record only after the relation's cooldown
  (`DIPLOMAT_COOLDOWN_TIME`, 1 month) and holds an AI back when it has at most one free relation and no relation
  with the target, unless the target has fewer than 2 allies and A a free slot, or A has no ally (both ways).
- **Acceptance** `FUN_14039d260`, terms added: both AI and A without allies +20, B without allies +10 (the
  gamestate +0x1d48 human table; towards a human, a game rule +0x2150 gives +10 or -20 unless neighbours); army
  min(20, floor(10 r - 10)) with r the mean of the two strength ratios (+0x96c0 army, +0x96c8 manpower strength,
  17.15 with the +1.0 offset DAT_141fd3b38), navy min(10, floor(5 n - 5)) with n the naval strength ratio
  (+0x9968), both doubled when negative under a neutral attitude or one without +0x8. The attitude term now reads
  the rivalry attitude by its real name (`attitude_rivalry`; the old test never matched).
- **The friendly attitude** `FUN_1400e7310`: 0 for a rival; befriend > 24, trust > 29, opinion >= -25; base 500 /
  1000 / 2000 / 4000 / 8000 by befriend < 100 / 200 / 300 / 400 / more; trust < 40 halves it, 60 - 69 x1.5, 70 -
  79 x2, 80 - 89 x2.5, 90+ x3; opinion < 0 halves it, 100 - 199 x2, 200+ x4; it must beat neutral's 750, the
  current attitude counting x1.5.
- **The wish opinion** `FUN_140426b40` (`want_your_provinces` and its two siblings): per wanted province, scaled by
  the strength factor, instead of an assumed -200 for every neighbour; HRE pair opinions went from -75 to +25.

Results: HRE members with an ally at day 50: 9 -> 44 (EU4 65); all alliances at day 50: 440 (EU4 336); at day 2 on
the 1444 save: 208 (EU4 53). Exact ally counts on the France 1445 check: 125 -> 197 of 478.

Still missing, and why the counts run high early: the AI picks no rivals in play (EU4 has about 1,160 rivalries at
the start), so there are no rivalry or hostile attitudes and no threatened-by-rival +20 (a rival R of A that B's
strategy value FUN_14017d670 rates >= 100, B not allied with R, and B's relative strength FUN_1403ae8f0 (GetRelativeStrength) against R
below 500); and alliances are the only diplomatic action, so every tick that EU4 spends on a royal marriage,
improved relations or military access becomes an alliance offer in Mercator. Unported acceptance terms: vital
provinces (-10 each, FUN_1403023d0), blocked offensive calls, POWERFUL_ALLY_PENALTY (from the gamestate +0x2398
mean strength, squared factor DAT_141fd3228), personalities, trade city, hegemon, league leaders.

Performance: the candidate scores run on all cores (serial under MERCATOR_SERIAL_AI, the same result), the
relations count and naval strengths are kept for the day instead of recounted per pair: the pass costs 2.9 s over
250 days (7.7 s over 400 before).

## Rivals: the candidate list, the first picks and the diplomat's tick (2026-12-11)

Correction to the alliance commit (fba4f25): its message reads the state dump's "dead 370 (468 before)" as countries
dead. That count is claims held by countries that no longer exist, not eliminated countries.

Correction: `FUN_1403ae8f0` is Country::GetRelativeStrength, not a province-wanting score. Each side is 1.0
(DAT_141fd3b38) + the manpower strength +0x96c8 (with p8) or the army strength +0x96c0, + the navy +0x9968 with p4 /
p12; with p6 the subjects of flagged subject types (+0x121) at 0.75 when not overseas; unless p9, A's allies (+0x19b8)
and league (+0x1948) at 0.5 for strength and development (FUN_1403ae740); with p7, B's allies and overlord.
mil = round(1000 x A / B), dev = (A +0xe28 + 1000) x 1000 / (B +0xe28 + 1000), result (mil + dev) / 2. +0xe28 is
CalcPotentialDevelopment `FUN_140338dd0`: development x (1 - autonomy) per province, plus subjects of +0x149 types.

Ported in `src/extension/eu4_preview_ai_rivals.hpp`:
- **Candidates** (the end of RebuildEnemyList `FUN_14018b370`, posted by AddRivalScore `FUN_14017eb30`, the save's
  `ai = { rival = { id value } }`). For each B that A's capital-discovery knows and that passes validity: the border
  distance x 1000, stretched x (1 + (10 - s) / 5) for s < 10 and shrunk x (1 - (s - 20) x 0.02) for s > 20 with
  s = min(50, A +0x1fc8), halved when both have cored ports; dropped beyond DIPLOMATIC_INTEREST_DISTANCE; v =
  (DIST - d) x 1.33 - opinion x 250 + 400000 for a historical rival; x k below 1000 or / k above, k = clamp(330,
  3000, GetRelativeStrength with allies); x 1.25 when already a rival (x 1.75 for a human); kept from 50000 as
  (v + 500) / 1000. CalcObjectives `FUN_140184360` then rescales the list with `FUN_14017fc00` (top 400).
- **+0x1fc8 read as the number of cities.** The docs identified it as the revolt count from the num_of_revolts /
  revolt_percentage triggers; revolt_percentage needs the city count as its divisor, and the revolt reading gives
  every country the same x 3 stretch at the start. Against England1444_11_13's candidate values the city count
  matches 914 pairs within 10% (668 as revolts), better in every size class. Inferred, not traced to the writer.
- **Validity** `FUN_1403d1c30` / `FUN_1403d1e00`: capitals known both ways; no historical friend unless it rivals A
  back; a subject's type must allow the other side through the subject types' `can_rival` (independent_nations,
  same_overlord, other_overlord; `FUN_1402f1ae0`), checked both ways and loaded through the mod overlay with
  copy_from; may rival back a country that rivals it; else the strength window `FUN_1403d2080` / `FUN_1403d2220`:
  GetRelativeStrength without allies x 1.5^(embraced institutions difference) within 330 - 3000 for neighbours,
  400 - 2500 for capitals on one continent, 500 - 2000 otherwise. Save check: of the save's subject pairs, only
  tributaries (independent_nations = yes) and fellow daimyo vassals / appanages / tributaries appear, as their
  can_rival blocks say; vassals and unions rival no one.
- **First rivals** `FUN_1402eda50` (once, `initialized_rivals`): slots = half the candidates (at least 1 with any
  candidate or rivaller, at most NUM_POSSIBLE_RIVALS); each pick rolls rand % (5 v) + v over the candidates, v x 3
  when B rivals A, x 2 for a human with fewer than 3 rivallers, / 10 for an ally (`FUN_140a68d50`), and by B's rivaller count
  (>= 5 / 10, 4 / 5, 3 / 2, < 2 x 2).
- **The diplomat's tick** `FUN_14013f5e0`, before the alliance pass in `FUN_14013d4c0`: the weakest removable rival
  (CHANGE_RIVAL_YEARS x (1 + rival_change_cost, modifier 0x117) whole years after it was chosen, `FUN_1403d2970`)
  by `FUN_14013f200`; the best candidate by the same score rolled s + 2 (rand % s); drop the worst when nothing
  scores and it is <= 0, add when below the slots, swap when the newcomer beats 4 x the worst. Score
  `FUN_14013f200`: the candidate value + (50 - trust) x 2 below trust 80; x 1.5 when B rivals A or opinion < -50;
  / 1.5 above 49 and again above 99; / 2 for an ally; / B's rivaller count x 2 from 3 rivallers.

Checks, England1444_11_13 (day 2, the save's rivals loaded):
- candidates: 2,830 of the save's 3,415 found, 289 not in the save; median value ratio 0.95, 1,175 within 10%;
- first picks without the save's rivals: 1,120 rivalries (EU4 1,122), 655 the same pairs; countries with 1 / 2 / 3
  rivals 182 / 145 / 216 (EU4 202 / 127 / 222). The picks are random in EU4 too.
- France 1445 (83 days): 1,177 rivalries against the save's 1,122. EU4 keeps every AI at its slot count (1,365 of
  1,379 in the save), so the extra are countries whose Mercator list is longer than EU4's.

Left out (not identified): the subject flags +0x121 / +0x149 in the strength and development; leagues; the curia
and strategy-target distance x 0.66; the +200000 same-continent government term (FUN_1403c8bd0 / FUN_1407ac1a0);
the relation flags +0x50 / +0x45 & 8; the +0x2160 list; the A +0x738 target x 2; FUN_14040d2b0 and the emperor
exclusion; the +0x1548 floor of 100; the tick's skip flag (+0x2458 / +0x4c).

Ten years (1445 - 1456, same seed as the alliance build): alliances 468 -> 332 at 1456 (rivalry attitudes and the
rival / enemy alliance penalties now apply); wars started 1445 - 54: 276 (265 before; EU4 94); owned countries 567
(567). The rival passes cost about 0.5 s per game year (5.7 s over twelve years). Serial and parallel runs give the
same state.

## Royal marriages, improving relations and the diplomatic pass's gates (2026-12-11)

The minister's pass FUN_14013b810 goes over every country whose capital the AI has discovered. Outside the first six
months a candidate is skipped unless rand % 4 == 0 (the `& 0x80000003` idiom), and then by distance: with q = the
candidate's border distance (+0x23b0) / FOREIGN_MINISTER_IGNORE_DISTANCE_BASE (8), a candidate with q >= 1 is scored
only when rand % q^2 <= (its provinces + FOREIGN_MINISTER_BASE_PROVINCE_COUNT (2)) x (the AI's + 2). The earlier port
used a single 1-in-5 roll; the 1-in-5 is the alliance action's own roll inside the gate (skipped for an ally or in the
first months). Each candidate's actions are scored and recorded with FUN_14012a7f0: royal marriage (token 0x28df,
FUN_1404f0920), improve relation (0x2ddb, FUN_140574c50), alliance (0x293d, FUN_1405132b0), guarantee, trade-power
transfer and others. The poster keeps only the best action of the tick, so one action goes out with a free diplomat.

**Royal marriage score FUN_1404f0920.** 0 unless both governments allow marriage (FUN_1407abed0) and the subject types'
can_marry allows the pair (FUN_1402f1a30); 1,000,000 for an existing marriage (kept). Otherwise the target's acceptance
x DIPLOMATIC_ACTION_ROYAL_MARRIAGE_ACCEPTANCE_MULT (2.0), x _NO_POWER_COST_RELATION_MULT (0.25) without a relation that
costs a slot (FUN_140a752b0: alliance, marriage, guarantee), + IMPROVE_RELATIONS_VASSALIZE_FACTOR with the vassalize
attitude (not modelled), x PERSONALITY_MULT for ai_diplomat, and at least BREAK_SCORE while the acceptance is above -25.

**Acceptance FUN_1404f0bf0** (evaluator e, asker o): -1000 if a government cannot marry; e's opinion of o / 4; the
attitude (rivalry -1000, friendly +20, neutral -20, towards a disloyal / rebellious overlord -1000, floor -1000); same
culture group +20; same religion +5; neighbours +5; e's ruler personalities' royal_marriage_acceptance; too many
relations (MARRIAGE_DESIRE_TOO_MANY_RELATIONS -50 each); o's diplomatic reputation (modifier 0x85) x 5; - border
distance / 10. Not ported: the Muslim school terms and the +0x38 attitude's +20. A comparison run (rolls file)
replays the save's marriages and proposes none of its own.

**Improve relation score FUN_140574c50** (A towards B): 0 when B is another's subject, B's opinion of A is 200+, A's
attitude is rivalry, or B already holds 75 improved_relation of A (175 for A's subject, FUN_140383e50). For an ally
3 / 2 / 1 x IMPROVE_RELATIONS_ALLY_FACTOR (50) by B's opinion of A (below 25 / 50 / 100); friendly without an alliance
the ally factor, doubled when B dislikes A while A likes B; x PERSONALITY_MULT for ai_diplomat. Not ported: the
befriend (+0x38), vassalize (+0x28), subject annex (ANNEX_DEVELOPMENT_FACTOR), join-the-HRE (500), supporting-heir
and government terms, and a subject's liberty-desire branch.

**The mission.** FUN_140a73540 starts it: both directions' improved_relation entries are made with the delayed-decay
flags (+0x24 = 0x101), then the first step FUN_140a73ad0(mission, 1). Each step takes the rate FUN_140a73ec0 in
thousandths, (1000 + improve_relation_modifier x 1000) x (min(5000, 200000 / (|opinion| + 1)) / 2 + reputation x 50 +
500) / 1000, rounds it UP to a whole point, adds it to the target's entry (cap: the modifier's max 100, max_vassal 200
towards its overlord) and half of it to the improver's entry (cap: max_in_other_direction 50). On the first step
there is no gain when the target's entry already holds as much. The mission's monthly update calls the step with 0;
it ends at the cap (STOPIMPROVERELATIONSMAXOPINION). The round-up explains the 1445 save's values: a reputation of 1
makes the 3.05 rate a gain of 4, and its 881 entries sit at 4 / 6 / 8 / 12 / 16 (gains of 4, halves of 2-3).
IMPROVE_RELATION_MAX / _SPEED are read only by the defines loader FUN_14048c940. Mercator runs every mission's
step on the 1st of the month (eu4.exe staggers the country updates) and holds the yearly decay of an entry while its
mission runs (when the flag clears is not traced).

**The poster FUN_140129b60** (one action per tick). The usage factor is (1 - uses / (4 x n))^2 (the floats at
141dc17d8 = 4, 141dc1604 = 1, x 1000 + 0.5), with n the number of action types in the country's usage map (+0x2748,
size +0x2750) and uses the action's count (+0x14). FUN_1404ea820 (an action sent) adds 1 to the action's count and
scales every count by 4n / (4n + 1), but only for an action with a power cost (vtable +0x108 and FUN_1404ea610 > 0),
so alliances, marriages and improving relations never count; nor does the factor apply when the map is empty. The
random term adds rand % (score x DIPLOMATIC_ACTION_RANDOM_FACTOR / 1000 / 1000) x 1000 to the score in thousandths.
Whole-number defines are stored x 1000 (FUN_1403e3940 adds DIPLOMATIC_ACTION_COALITION_DISTANCE_FACTOR to a distance
x 1000 and caps cities x 1000 at SIZE_FACTOR_MAX), so PROPOSE_SCORE is 50000 and every score s becomes s + [0, s)
("1.0 = half random"); the earlier reading (only from 1000) took the scores as whole points. Ported in the pick. A (target, action) cooldown list (+0xae0) blocks a repeat until its date, except for tokens
0x293c and 0x2de0; Mercator keeps one cooldown per target.

**Checks.** 83 days from the 1444 start without the rolls file (with the random term: 162 marriages, 874 entries,
319 alliances): 171 royal marriages (the 1445 save has 230, 6 at the
start), 914 improved_relation entries (881), with the same spread of values (4: 172 / 121, 6: 145 / 197, 8: 123 /
126, 12: 87 / 144, 16: 8 / 40); 310 alliances (350). Exactness at 83 days (rolls file) moves by a few countries each
way: unrest +5, legitimacy +3, stability -5, prestige -5, allies -3 (the alliance roll stream changed). Guard: tax 615,
production 607, unrest 470, within 1: 395, within 5: 478. Serial equals parallel.

Ten years (Mercator_rm3, to 1456): alliances 351 (before 332), wars started 305 (312), owned countries 567 (567);
improve_relations_month costs 1.8 s over twelve years, the year time is unchanged within the machine's noise.

## Coalitions (2026-12-11)

**Membership.** A member's +0x18f8 names its target (valid flag +0x18ff); the target keeps its members in joining order
(+0x1910 list, count +0x1920), the first leading (leads_coalition, FUN_140cbf020). FUN_140373880 joins (removing the
country from a previous target's list; +0x1940 = today + 0x4470 hours, two years: the save's coalition_date, whose
reader is not traced), FUN_1402c6300 leaves, and a coalition left with one member loses it too. Triggers:
is_in_coalition (FUN_140cbdc10: a target whose count is above 0), coalition_target = X (FUN_140c86140: +0x18f8 is X),
leads_coalition, a coalition war (FUN_140d94740: the war's casus belli has the coalition flag +0x169 and the country's
target leads the other side). num_of_coalition_members' code was not located (token 0x2e75); Mercator counts the
coalition the scope is in, else the one against it.

**The preferred target FUN_1403e3940** (called from FUN_1402ee280; the save's preferred_coalition_target / _score,
+0x1900 / +0x1908; the targets' +0x1928 list, preferred_coalition_against_us). For each country T: a candidate when the
attitude towards T has the +0x50 flag (the outraged attitude, vtable 141c3b928, sets it), or when the opinion of T is at
most -100 with an aggressive expansion opinion (the static opinion modifier DAT_14233ff08 + 400) below
AE_COALITION_THRESHOLD (-50); towards the current coalition target 0 and -10. Not an overlord or subject either way
(FUN_1402f1590, read as the overlord tie). Score in thousandths: 200000 (100000 when the distance +0x23b0 is not 0 and
either country has no port on its capital's continent, +0x1c70) - (opinion x 1000 + 100000) x
DIPLOMATIC_ACTION_COALITION_RELATIONS_FACTOR + the threat score (the country's +0x4c0 map) x _THREAT_FACTOR, at least
DIPLOMATIC_ACTION_PROPOSE_SCORE; + max(0, _DISTANCE_FACTOR - distance x 1000); + min(+0x1fc8 x 1000 x _SIZE_FACTOR,
_SIZE_FACTOR_MAX); x 1.5 for the target already preferred. The define's comment ("based on number of cities") supports
reading +0x1fc8 as the city count, as the rival port does. The whole-number defines are stored x 1000 here (distance
x 1000 against the distance factor), which also settles the poster's random term.

**The outraged attitude FUN_1400e6c00**: 0 for a country in the relation lists +0x2248 or +0x80 or with an overlord
tie; else the aggressive expansion opinion must be at most AE_COALITION_THRESHOLD (below 0 towards the current
coalition target) and the opinion below 0 (below 50 towards the current target): 100000, or 10000000 when
FUN_1403b9120 holds. The 1450 study save's coalition against AMA: twelve Japanese members with opinions and AE of -49
to -56, the attitude outraged.

**The action (token 0x2de0 form_coalition)**, scored in the diplomatic pass for each candidate (FUN_14013afb0).
Allowed (FUN_14058a1d0, join): both exist, no overlord tie either way, not allied, the asker not in a coalition that
has members (FORMCOALITION_TARGETINOTHER), not at war (FORMCOALITION_HASWAR), no truce (NO_TRUCE_COALITION); leaving:
the asker's target is B and not at war with it. Score FUN_14058aa00: 1,000,000 when B is the asker's preferred
target, the asker is not at war (+0x289b, the at-war byte) unless B is its current target, its aggressive expansion opinion of B is at most AE_COALITION_THRESHOLD / 2 (x 500 / 1000), and FUN_1403b0220
finds the would-be coalition above 0.749 of B's strength with more than 2 others counted; else 0.
FUN_1403b0220: the asker's side is its land strength (+0x96c0) + 1.0 (DAT_141fd3b38), its subjects, B's coalition
members and the countries preferring a coalition against B (each counted, without a truce with B) with their
subjects, and B's enemies (+0x1b88, read as the enemies at war); B's side is B + 1.0, its subjects, the asker's
enemies and B's +0x19b8 list (read as its allies) at half strength (DAT_141fd3a98 = 0.5). A member also posts a
leave (1,000,000) when its own coalition's score x (1 + DIPLOMATIC_ACTION_RANDOM_FACTOR) falls below the candidate's
join score (1000 when that is not allowed), i.e. when its coalition no longer scores.

**Four countries.** FUN_1403b0220's dedupe list starts with the asker and B, so "more than 2 counted" is three other
countries, members or wanting a coalition against B (preferred target), without a truce with B: a coalition needs four
interested countries. The same test runs for every member on every pass (its own coalition's score), so a coalition
whose interested countries fall to three loses its members one by one and dissolves (FUN_1402c6300 cascade at one).
Members still join one at a time: the study run's coalition_date (join + 2 years) gives AMA's members OUC 1449.5.7, ODA
5.14, TKI 5.28, SHN 6.12, TTI 7.1 ... HTK 9.14 (twelve by 1450), AYU's MYA 1468.5.10, HSE 5.13, KAL 5.17, MKA and HSI 7.4,
MNI 7.22; every coalition in the five-yearly saves has at least four members (AMA 12, AYU 5-7, OUC 4, BNG 7, TRS 5,
GBR 4, THU 5, HUN 22, POL 22).

**The coalition war.** cb_super_badboy (coalition = yes; prerequisites num_of_coalition_members = 3, coalition_target
= FROM, FROM not is_in_coalition_war; war goal superiority_punitive). Mercator reads the cb's coalition flag; a member
declares with it when it holds it (the AI's casus belli choice is not traced), the coalition's members join the
attacker with their subjects and the attacker calls no allies (inferred), and the war AI's feasibility counts the
coalition the same way.

**Who takes aggressive expansion (read 2026-12-11).** The peace treaty's AE loop (FUN_1409cbeb0, and its twin
FUN_1409c0ee0) runs over all countries but skips an observer whose capital (country +0x14b0) tracks discovery
(+0x959 & 0x10) and lacks the conqueror in its discovered-by bits (+0x5e0): only countries whose capital the conqueror
has discovered take AE. Mercator had every country observe: after ten years (1444-1456) 9,548 AE entries (sum -20,047)
from 69 conquerors, each seen by about 565 countries, against the study run's 865 entries (sum -4,644) from 27
conquerors, the widest seen by 127 (POL; ORI 125, CAS 119). The heavy entries were close (63 at or below -25 against
49), so coalitions were not starved by this, but threat, attitudes and opinion everywhere carried the spread.
Mercator now tests the conqueror's knowledge of the observer's capital (preview_knows_province, as the rival and
alliance lists do).

## Vassalization in peace: the domineering attitude and the vassal score (read 2026-12-11, ported)

The study run makes 12 new vassals (vassal, march, daimyo_vassal) by 1456, all by monarchies (TUR, ENG x2, POL, SRV,
AZT, ASK x2, MLC, VIJ, JNP, OTO x4); Mercator makes none (its peace takes provinces only).

**The peace option** (FUN_1409afa30, ENFORCED_VASSALAGE). Value PEACE_TERMS_VASSAL_BASE_MULT x PEACE_TERMS_BASE_SCORE
(5000 points against a province's 10 - 90) when: FUN_1403ae8f0 (GetRelativeStrength) of the target against the
receiver is at most 330 (660 when the receiver's government is nomad, +0x1c0) unless the receiver's religion flag
+0x589 and a DLC hold; not both governments nomad; the item is the receiver's own; the receiver has at most 2 subjects
whose type has the +0x14a flag (6 with FUN_14009a4c0); the target's opinion of the receiver is not below -100; and
either the option is the war goal's (vtable +0x140; po_become_vassal in the war goal's peace_options) or the
receiver's attitude towards the target has the +0x28 flag (the domineering attitude, vtable 141c3b658). Cost
(FUN_1409af770): PEACE_COST_BECOME_VASSAL x the target's whole-country value (+0x188, or +0x184 as the war goal's
option). Prestige (FUN_1409aed40): PO_BECOME_VASSAL_PRESTIGE x the target's +0xe24 (x the war goal's prestige factor
+0x17c as its option), at most DAT_14233f920, x (1 - a strength ratio). Execution FUN_1409cbeb0 reads
PO_BECOME_VASSAL_AE x +0xe24 / 2 ("AddBadBoy") and runs the observer loop that only reaches countries whose capital
the overlord has discovered; the sign handling of its two branches is still to be read.

**Domineering** (FUN_1400e7cd0): 0 for a rival (+0x2248) and with an overlord tie either way; else 50000 when the AI
strategy's vassal score of the target (+0x188 map, FUN_14017d790) or the +0x1b0 map (FUN_14017d7f0, 0 below a trust
define) is at least 100, and the antagonize map (+0x110) holds more than 99 or the +0x1b0 value is above 99.

**The vassal score** (AddVassalScore FUN_14017f220 into the +0x188 map through FUN_14017fa80: adds to an entry, drops
it below 1, inserts only positive values; a log +0x168 keeps the last-updated 1 (ai_capitalist), 2, or 3
(ai_diplomat) targets, + 2 in a +0x2440 case not identified, and drops the oldest from the map). Written by the
befriend builder FUN_14018c8f0 for A and each B that A knows, not A's subject, not in A's historical rivals, of the
same nomad status: -1000 (removing) when A has an overlord, B is a historical rival, B's opinion of A is below -24, A
has more than 2 subjects of the +0x14a kind, FUN_1403dd0c0 (a country whose provinces cost at most 100 war score) holds
for A, or A's government is neither a royal-marriage nor a monarchy government (FUN_1407abed0 +0x1b8 / FUN_1407ac1a0
+0xf0, identified by behaviour: the marriage hint HINT_GOVTYPE and the ruler's dynasty; the parse-order offset table
above disagrees for these two), or neither route holds:
- bVar6: neighbours (FUN_1401292e0), B would accept vassalization by A (FUN_14038e6e0, the diplomatic acceptance:
  DIPLO_ATTITUDE, _BASE_TAX, _MILITARY_POWER, _TRUST ..., VASSALIZE_BASE_DEVELOPMENT_CAP) at 1 or more, same religion
  group (+0xf30 +0xd8), no relation flag 8, and same culture group (+0x1228 +0x88) unless bordering;
- bVar7: neighbours, same religion group, no flag 8, border distance at most DIPLOMATIC_INTEREST_DISTANCE / 2 (0
  without ports on both sides), B's provinces cost A at most 100 war score (FUN_1403dd0c0) and A at least 3x B's
  strength (FUN_1403ae8f0 >= 3000); not when bVar5 (B near, antagonize above 200, owning a province A wants) or allied.
Otherwise the value is ((B's provinces +0x1344 + 2) x 50 - border distance) x 2, set to 0 unless a draw rand % (2 x
log size + 5) is at most bVar6 or the attitude is already domineering; on the bVar7 route it is also added to the
antagonize map, so the target's antagonize passes 99 with it.

**The AE estimate** (FUN_1409aef20, the option's AE for the peace screen and the AI): PO_BECOME_VASSAL_AE x the
target's +0xe24 / 1000, x the war goal's badboy factor (+0x178) when vassalization is the war goal's option, else x 1
(DEFENDER_AE_MULT for a defender's demand), x ALLY_AE_MULT for a case in the +0x1510 list not identified, at most
MAX_PEACE_TREATY_AE.

**Ported** (`eu4_preview_ai_vassalize.hpp`, `eu4_preview_ai_threat.hpp` preview_ai_vassal_term_value,
`eu4_preview_war.hpp` preview_peace_vassal_cost and preview_enforce_peace). The vassal score runs in the 30-day AI
cache for every AI country through the bVar7 route only, and a positive value is also added to the antagonize list
after RebuildEnemyList's merge (FUN_14018c8f0 -> FUN_14017e970 at ai_strategy.cpp:4664; the capital-flag exception
not identified), which is what turns the AI's wars towards the target; the domineering attitude is an entry of at least 100 that is
not a rival, overlord tie or outraged target. The AI's peace demand adds one vassalize item per independent country of
the losing side with the value above; a country vassalized gives no province and a country losing a province is not
vassalized (inferred: eu4.exe's deal excludes them through the option's conflict check, not read). Cost: the whole
value is read as the sum of the country's provinces' war score values before PEACE_COST_DEMAND_PROVINCE. Execution:
prestige and AE as above with +0xe24 read as total development; the AE is spread from the vassal's capital with the
observers' province factors (inferred); the subject type is `vassal` (the first subject type when a mod has none). Not
ported: bVar6 (the diplomatic acceptance route), the strength ratio in the prestige, the ALLY_AE_MULT case, FUN_1409cbeb0's
/ 2 branch, and the war goals that grant po_become_vassal are only read for the receiver's demand (vassalization as
the defender's demand needs the domineering attitude). `mercator_sim_overrides` checks a modded
PEACE_TERMS_VASSAL_BASE_MULT.

## Spy networks (2026-12-11)

The build-spy-network action (token 0x3378, vtable 141c7cc48, eu4_preview_spy_networks.hpp):
- Validity FUN_1405856a0: not in another's subject (BUILDSPYNETWORK_NO_SUBJECTS), not while one is being built there
  (relation +0x46 bit 8, IS_NOT_BUILDSPYNETWORK), not soon after being discovered (BUILDSPYNETWORK_DISCOV; no discovery
  here). It takes a diplomat, who stays.
- Growth FUN_140af0880 (monthly): + round(rate x 100 / 1000) hundredths, at most 10000 (100). The rate FUN_1403f1dd0, in
  thousandths: 1000 + spy_offence (modifier 0x64) - the target's global_spy_defence (0x63) + RIVAL_SPY_OFFENCE (0.25)
  against a rival + COUNTERESPIONAGE_NETWORK_IMPACT (not modelled) + the trade policy's spy offence FUN_140b4e060 (not
  modelled), x BUILD_SPY_NETWORK_SPEED (1.5), x 1000 / (d + 1000) with d = (capital distance x 1000 / 1000000) x
  SPY_NETWORK_DISTANCE_EFFECT, the distance in whole pixels (so d is 0 at map distances). Decay FUN_140a67550: a network
  nobody builds loses round(SPY_NETWORK_DECAY x 100) a month.
- Checks against the study campaign: networks begun on 1444.11.12 hold 590 - 600 on 1445.3.1 (four steps of 150); SCO's
  network in its rival DAN (arrived 1445.1.31) holds 2147 on 1446.1.1 (eleven steps of 188: 2068). No network reaches
  20 (the claim cost) before 1445.9 (230 do on 1445.9.1), which is why EU4 fabricates few claims in its first year
  (non-native claims 22, 159, 289, 441, 934 on 1444.12, 1445.3, .6, .9, .12: the early ones come from missions and events).
- AI score FUN_140586450 (thousandths): the best fabricate score (FUN_140576a40) among the target's provinces on the
  conquest list (+0x470) that the actor holds no core or claim on and may fabricate on, + RIVAL_FACTOR (50) for a rival
  at border distance 0 (+0x23b0), + 1000000 for the planned war's target (+0x5f0 with +0x5f3) unless the country builds
  a network elsewhere (then 0). The subject branch (its overlord at max liberty desire; for the overlord below
  HIGH_LIBERTY_DESIRE) is left out: subjects run no diplomatic pass here.
- The executor FUN_14012b1f0: the records are kept like the others; its first loop recalls a mission (support heir,
  annex, integrate, improve relation, spy network, counterespionage, curry favours) whose record has fallen below
  DIPLOMATIC_ACTION_BREAK_SCORE once the relation's cooldown has passed (ported for spy networks only); its second loop
  recalls the lowest-scored such mission when every envoy is out (not ported).
- The AI's strategy lists exist from the start: England1444_11_13 (day 2) holds conquer_prov for 593 AIs, so Mercator
  now makes every AI's lists on the first day instead of waiting for each country's monthly turn.
- Mercator against EU4 (networks being built / improving relations): day 110 760 / 445 (1445.3: about 880 / 560), day
  230 863 / 647 (1445.6: 881 / 652), day 415 896 / 710 (1446.1: 816 / 693). Network sizes on day 300 (p10 / p40 / p70):
  894 / 1432 / 1677, EU4 on 1445.9.1 1434 / 1764 / 1971: Mercator's networks run one to two months behind (EU4 had 559
  networks on 1444.12.1, Mercator 269 on day 20).
- Not modelled: what else a network does (SPY_NETWORK_SIEGE_EFFECT, SPY_NETWORK_AE_EFFECT, the tech effect, the war
  plan's discovery SPY_NETWORK_DISCOVER_WAR, the other covert actions), counterespionage, discovery.

## Offensive calls and the AI's peace demands (2026-12-11, later)

**Offensive calls** (`FUN_140395c70`, decompile ghidra_out/join.txt; callers ghidra_out/cta3.txt). Both AI callers
build the call action with +0x52 and +0x53 set and +0x54 clear (the declaration `FUN_140502e80`, cases 2 and 3/5/6;
the tick `FUN_140133b70`, +0x54 set only for a human caller towards an AI). For an offensive call (param_8 clear):
- DIPLO_RECENT_OFFENSIVE_CALL -1000: the relation's last offensive call + OFFENSIVE_WAR_COOLDOWN years (x 2 for a
  human caller) after today;
- with +0x53 set: DIPLO_NOT_ENOUGH_FAVORS -1000 when the called country's favours with the caller (relation +0x20)
  are below CALL_TO_ARMS_COST; the promising-territory branch (+0x53 clear: DIPLO_WANTS_PROVINCES +20 from
  `FUN_140302220` / `FUN_1403022d0`, else DIPLO_NOT_WANT_PROVINCES -1000) is the human's choice.
Ported in preview_call_to_arms_score; joining pays the favours and starts the cooldown (whether the date is set on
the call or on joining is not traced). EU4 study check (1445-1455, 101 wars): 87 had no attacker co-belligerent but
the leader's subjects at the start; favours of 10 or more exist in 5 relations on 1446.1.1 and 243 on 1450.1.1.
c34 (33 years): wars 1445-1455 102 (EU4 101).

**The winner's demand** (`FUN_140132c40` with `FUN_1401bf150`, decompiles ghidra_out/pcallers.txt and accept.txt).
The acceptance returns, for the receiving side (deal +0x20 clear), cost - min(war score - enthusiasm', 101), and for
the giving side min(war score + enthusiasm', 101) - cost, enthusiasm' being `FUN_140370bb0` less the -1000 terms
(DIPLO_UNREASONABLE_DEMANDS above MAX_WARSCORE, DIPLO_WAR_UNOCCUPIED_FORTS, DIPLO_WAR_INCONCLUSIVE). The peace pass
sizes the deal by 1 - the winner's acceptance of an empty one (below PEACE_INCONCLUSIVE_THRESHOLD: 0; at most 100),
builds it to that cap (`FUN_14098c0e0`), and sends it when both accept; the winner accepts a deal that cannot grow
(DIPLO_BEST_POSSIBLE_PEACE_OFFER). Ported as preview_ai_peace_cap.

**Which provinces** (`FUN_14097c300`, ghidra_out/cand1.txt): the losing war leader's provinces whatever their
controller (unless a country outside the war holds them, PEACE_PROVINCE_OCCUPIED_IN_OTHER_WAR); a secondary
participant's only when occupied (PEACE_NEED_TO_CONTROL_PROVINCE). PEACE_COST_DEMAND_NON_OCCUPIED_PROVINCE_MULT is
referenced only by the define loader (RefsRange over 14233f9d0), so unoccupied provinces cost the same.

**Unoccupied forts** (`FUN_1409829d0` -> `FUN_14036eb10`, ghidra_out/fortocc*.txt, fvt*.txt): for each demanded
province of the AI giver, a search over the giver's own land from it (`FUN_14042c9c0` with the classifier
`FUN_14036e950`) sums the fort levels (+0x2de0) its enemies control and those its own side controls; with forts and
none taken the giver refuses (-1000). After the deal is built, a war older than 5 years (start + 0xab18 hours, a code
constant) has those provinces removed (`FUN_14097a8d0`) and the loser's acceptance recomputed; a younger war's offer
is refused. Ported as preview_unoccupied_forts in preview_ai_peace_day.

Not ported: the refused-offer cooldown list (country +0xac0, a few days), the both-sides-want branch, the
fully-occupied enemy branch (bVar4) and the occupied-non-leader cases.

Measured (20 years, pc1 before, pc4 after; EU4 study by peace): provinces moved by peace 1450s 47 -> 90 (EU4 163,
tools: scratchpad provsrc.py classifying the study's owner changes as peace / subject annexed / other: 1440s 69/5/13,
1450s 163/36/9, 1460s 119/76/17), countries gone 52 -> 60 (77), mean war years 2.5 -> 3.0 (2.0), white peaces 39 -> 38
of 127.

## The poster's usage factor and full spy networks (2026-12-12)

`FUN_140129b60` (ghidra_out/fm_post.txt, lines 48-99) applies the usage factor (1 - uses / (4 n))^2 only when the
action is not paid in spy network (+0x108 false), its cost (`FUN_1404ea610`) is below 1, or the actor's relation +0x18
(the spy network, hundredths) with the action's target (+0x20) is below 10000. A fabrication with a full network is
scored without it. Mercator applied it always, and with fabricating the only counted action the factor tends to 0
(uses -> 4n), so fabrication stopped once the first claims were made. The usage map (+0x2748) has no decay: its other
references are the save writer `FUN_14074fa90` (token 0x33cd, a debug section) and the teardown `FUN_1402cbf20`.

Measured (33 years, MERCATOR_AI_CLAIM_DEBUG day field): fabrications per year after 1448 from 2-19 to 5-39; wars
declared per decade 70/53/18/19 -> 70/63/29/20 (EU4 study 54/71/50/26 to 1477), countries gone in the 1470s 4 -> 11
(EU4 21). MERCATOR_AI_POSTER_DEBUG counts the poster's turns: from the fourth year about 900 affordable fabrication
picks a year, about 10 reaching DIPLOMATIC_ACTION_PROPOSE_SCORE (50). The pick's score (FUN_140576a40 port) is 0 for an
owner the actor already holds a casus belli on (DIPLOMATIC_ACTION_FABRICATE_CLAIM_OTHER_CB_FACTOR 0) and scales with
antagonism + 100; EU4's study adds 130 - 360 claims per three years after 1460 (all sources, not only fabrication).

EU4 study war sides (scratchpad defsub.py): defenders have a non-subject co-belligerent at the start in 51 of 101 wars
(1445-1455) and 52 of 107 (1456-1477); Mercator 24 of 98 and 19 of 62. Attackers: 15 of 101 and 26 of 107 in EU4.
EU4 country counts 665 / 604 / 537 / 496 (1445 / 1455 / 1465 / 1476), Mercator 665 / 606 / 568 / 555 (c35).

## Call-to-arms attitude and aggressive expansion terms (2026-12-12)

`FUN_140395c70` (ghidra_out/join.txt 2085-2160, 2690-2735), after DIPLO_DEFENSIVE_WAR; param_8 is the defensive flag
(the offensive branch at line 1300 runs when it is clear):
- towards the caller (DIPLO_ATTITUDE): +10 with predicate +0x40 when defensive; -30 without +0x30 or with +0x28 when
  offensive; -20 (defensive) / -120 for each of +0x18 and +0x20 unless FUN_140a69f90 / FUN_140a6a150 hold on a
  defensive call (not identified); -100 when FUN_1403d2d00;
- per enemy (DIPLO_WANT_WAR): -10 / -30 for each of +0x38 and +0x30, +20 for each of +0x18 and +0x20, and
  - (aggressive expansion opinion of the enemy) / 5 (FUN_140383db0 with the static modifier DAT_14233ff08 + 400; the
  x -0x66666667 >> 33 is division by -5 towards zero); divided by the number of enemies unless the enemy is the first
  (FUN_1400d00a0 returns "tags differ").
The vtable 141c3b7c0 is overlord (its score +0x70 is FUN_1400e7e50), so allied is 141c3b4f0 (+0x30, +0x38): an ally
adds nothing towards its caller. The study saves hold attitude_allied in 953 of 956 alliance directions (1450) and 947
of 950 (1465); Mercator now gives allies that attitude (preview_ai_attitude_flags).

Measured (33 years): wars declared per decade 70/63/29/20 -> 70/57/38/25 (EU4 study 54/71/50/26), provinces moved by
peace in the 1460s 33 -> 60 (EU4 119), mean war years in the 1460s 4.3 -> 3.5 (EU4 2.4).

Checked and not the cause of the defenders' missing help (EU4: 68% of defenders allied when the war began, 70% of
those helped; Mercator about 45% helped): capital distance of new alliances (median 108 vs EU4 89), trust between
allies (EU4 mean 50.6 / 51.7 / 60.8 / 68.3 in 1446 / 1450 / 1460 / 1470, in steps of 5: the favours-for-trust purchase
Mercator ports), regiments (4,275 vs 3,892 in 1477) and treasuries (122,830 vs 125,334 in 1477).

**Interest lists and empty peace deals (2026-12-12).** MERCATOR_AI_PEACE_DEBUG now lists a deal left empty although
the winner occupies land, with each candidate's core, claim, adjacency and value: the 25-year run's empty deals are
provinces with neither core, claim, adjacency nor interest (PEACE_TERMS_PROVINCE_NO_INTEREST_MULT 0), as eu4.exe
values them. MERCATOR_CONQ_DUMP writes each AI's wanted and scored provinces into the state dump (`conq TAG
id:value`). Against the study's 1446.1.1 save (628 countries in both): 4,551 entries common, 2,705 EU4 only, 1,950
Mercator only; with the mission entries counted the totals are close (6,501 vs 7,256). 445 of the EU4-only entries are
at the 400 ceiling, mostly unowned land (France: 31 North American provinces, 2568 - 2598), which Mercator's list
leaves out; they bear on colonization, not on war.

## Subjects' wars and cb_sengoku (2026-12-12)

EU4's study game, wars declared 1445 - 1477 by attacker: independent 156, a subject against another subject of the same
overlord 40 (mostly the Japanese daimyos under the shogun), a subject against others 6, a subject against its own
overlord 6. The daimyos' wars: cb_sengoku 31, cb_conquest 7, cb_super_badboy 2, others 3. Mercator's war day skipped
every subject, so its daimyos stayed at 28 - 29 through 1477 (EU4 29, 21, 13, 9, 8 at 1450 - 1477).

- Subjects now evaluate wars. FUN_14012e160's first test: when actor and target both have an overlord and the two
  differ, only an ai_militarist actor goes on. The subject type's can_fight (common/subject_types through the mod
  overlay) limits the targets in preview_ai_can_declare; the subject's own overlord is not a target here.
- valid_for_subject is no longer read as a rule on the holder: cb_sengoku sets it to no and requires is_subject = yes.
  Its reader in eu4.exe is not traced (keys are reached through the binary-save token table; the token precedes each
  key string, e.g. 0x30cf for valid_for_subject).

33-year run (sw2): daimyos 29, 20, 16, 15, 13, 12 (1444 - 1474); 27 cb_sengoku wars; wars started per decade 79, 83,
35, 31 (EU4 54, 71, 50, 33); countries gone 30, 75, 21, 12 (EU4 29, 77, 60, 26).

War length: of the peaces after 1455, Mercator has 50 wars of 4 - 8 years (mean war score -9, 33 white), EU4 12. The
war enthusiasm leaves out war direction (war +0x190 war_direction_quarter, +0x194 the year's, +0x198 / +0x19c the
war score at the last quarter / year, +0x1a0 stalled_years, +0x1a4 / +0x1a8 the next updates; the save reader
FUN_140d88520, tokens 0x2e24 - 0x2e29, 0x2e3a): x PEACE_WAR_DIRECTION_FACTOR, x PEACE_WAR_DIRECTION_WINNING_MULT when
positive, subtracted in FUN_140370bb0.

## War direction and gold in the AI's peace (2026-12-12)

- War direction (FUN_140d91a10, war +0x190 - +0x1a8): ported as preview_war_direction_day; the enthusiasm subtracts the
  quarter's direction x PEACE_WAR_DIRECTION_FACTOR (x PEACE_WAR_DIRECTION_WINNING_MULT when positive). An ally's terms
  now use the PEACE_ALLY_*_MULT defines instead of a fixed 0 for force balance. PEACE_STALLED_WAR_TIME_FACTOR is read by
  no code (only its loader).
- Gold (deal item type 0 in FUN_14098b670; value FUN_1409b4500 = PEACE_TERMS_BASE_SCORE x PEACE_TERMS_GOLD_BASE_MULT,
  x PEACE_TERMS_CB_MULT for a po_gold war goal; cost FUN_1409b41b0 = ceil(PEACE_COST_GOLD_STEP x gold / loan) x the
  goal's peace_cost_factor when po_gold; at most PEACE_COST_GOLD_MAX loans, raised one point a round). Concede defeat
  (FUN_1409bce30: BASE_SCORE x PEACE_TERMS_CONCEDE_DEFEAT_BASE_MULT) and humiliate (FUN_1409bc8b0: BASE_SCORE x
  HUMILIATE_BASE_MULT x min(prestige x HUMILIATE_VALUE_MULT, HUMILIATE_VALUE_MAX)) are read but not built: which items
  the deal lists (+0x88) and their validity (vtable +0x80) are not traced.

33-year run (gd1): peaces after 1455 by type: provinces 133, gold 43, white 11 (wd1: white 64). War length is not
shorter (4 - 8 years: 39; mean war score 8): the long wars are stalemates, many over water (DAN - GOT, SCO - NOR,
POR - SOS: nothing occupied for 8 - 9 years, the defender's war goal ticking to 25); the AI's armies cross only when
the country's transports carry the whole stack.

## Sea crossings by detachment (2026-12-12)

Mercator's AI merges a country's idle regiments into one stack and crossed the sea only when the country's transports
carried the whole stack, so DAN (19 regiments, 10 transports), SCO (20, 8) and POR (20, 11) never invaded: their wars
with GOT, NOR and SOS ran 8 - 9 years with nothing occupied. EU4's study save of 1450 has the same kind of stacks
(DAN 14 regiments, 10 transports; SCO 10, 8), so its AI carries part of a stack. Now an idle stack with no enemy over
land sends a detachment of as many regiments as the country's free transports carry (less those carrying regiments
at sea or on a sea path), along a path, reusing an emptied army slot. EU4's transport path search (FUN_14014cc10) and
army planner (FUN_14014acc0) remain unported: the fleets do not move.

33-year run (nt2): DAN - GOT ends in 1.5 years, SCO - NOR in 2.3; peaces after 1455 lasting 4 - 8 years 38 (gd1 39 with
more than 8 years 11, now 4); mean war years per decade 1.6, 2.8, 3.4, 3.1 (EU4 1.4, 2.0, 2.4, 2.1); countries gone 31,
73, 32, 9 (EU4 29, 77, 60, 26). Memory grows to about 3.8 GB by 1470 in this build and the last committed one alike
(2.1 - 2.7 GB by 1457 - 1459): a growth that predates this change, not yet traced.
