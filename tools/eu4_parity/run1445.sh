#!/bin/bash
# Mercator's 83-day France1445_02_02 comparison run and its scores.
# usage: OUT=<dir> [ROLLS=<rolls file>] bash run1445.sh <name> <seed>
# Writes $OUT/eco_<name>.txt (economy dump with the ledger), $OUT/flog_<name>.txt (AI budget log) and prints
# tax, production, unrest, recruiting and treasury scores. The ledger: python cmpledger.py $OUT/eco_<name>.txt
T=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
OUT=${OUT:?set OUT to an output directory}
ROLLS=${ROLLS:-$T/rolls_France1445_02_02_norec.txt}
EU4=${EU4:-"D:/SteamLibrary/steamapps/common/Europa Universalis IV"}
cd "$T/../../build-engine"
MERCATOR_FUNDS_LOG=$OUT/flog_$1.txt MERCATOR_STAB_LOG=1 MERCATOR_ROLLS_FILE="$ROLLS" ALICE_NO_DIALOGS=1 MERCATOR_EVENT_SEED=$2 \
MERCATOR_DATA_DIR=preview-test MERCATOR_DLCS="$T/meta1445.txt" MERCATOR_CLOCK_PROFILE=83 MERCATOR_UNITS_DUMP=$OUT/u_$1.txt \
MERCATOR_PROVINCE_DUMP=ALL MERCATOR_ECONOMY_DUMP=$OUT/eco_$1.txt timeout 900 ./Release/Mercator.exe --eu4-map-ui "$T/../.." "$EU4" "$OUT/clean_$1.bmp" > $OUT/run_$1.log 2>&1
grep -vE '^(node|np|faction|unrest|op|privileges|estates|merchant|split|gp|vals|gov|decision|mods|conq|ledger|missionary|adv) ' $OUT/eco_$1.txt > $OUT/econ_$1.txt
echo "$1 seed $2: $(python $T/cmptax.py $OUT/econ_$1.txt | head -1) | $(python $T/cmpprod.py $OUT/econ_$1.txt | head -1) | $(python $T/cmpunrest.py $OUT/eco_$1.txt 0 | head -1)"
python $T/recpf.py $OUT/eco_$1.txt | head -1
LEDGER=yearledger python $T/recpf.py $OUT/eco_$1.txt | head -1 | sed "s/^/year table: /"
python $T/cmptreas.py $OUT/eco_$1.txt | head -1
