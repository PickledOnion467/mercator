#!/bin/bash
# The 2-day check against the 1444 save (England1444_11_13). usage: OUT=<dir> run1444.sh <name> <seed>
T=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
OUT=${OUT:?set OUT to an output directory}
ROLLS=${ROLLS:-$T/rolls_opt1444.txt}
EU4=${EU4:-"D:/SteamLibrary/steamapps/common/Europa Universalis IV"}
cd "$T/../../build-engine"
MERCATOR_STAB_LOG=1 MERCATOR_ROLLS_FILE="$ROLLS" ALICE_NO_DIALOGS=1 MERCATOR_EVENT_SEED=$2 MERCATOR_DATA_DIR=preview-test MERCATOR_DLCS="$T/meta1445.txt" MERCATOR_CLOCK_PROFILE=2 MERCATOR_UNITS_DUMP=$OUT/u44_$1.txt MERCATOR_PROVINCE_DUMP=ALL MERCATOR_ECONOMY_DUMP=$OUT/eco44_$1.txt timeout 900 ./Release/Mercator.exe --eu4-map-ui "$T/../.." "$EU4" "$OUT/clean44_$1.bmp" > $OUT/run44_$1.log 2>&1
grep -vE '^(node|np|faction|unrest|op|privileges|estates|merchant|split|gp|vals|gov|decision|mods|conq|ledger|yearledger|missionary|adv) ' $OUT/eco44_$1.txt > $OUT/econ44_$1.txt
cd "$(cygpath -u "$USERPROFILE" 2>/dev/null || echo ~)/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games"
echo "1444 $1 seed $2: $(python "$T/cmptax44.py" $OUT/econ44_$1.txt | head -1) | $(python "$T/cmpprod44.py" $OUT/econ44_$1.txt | head -1)"
echo "1444 treasury $(SAVE=England1444_11_13.eu4 python "$T/cmptreas.py" $OUT/econ44_$1.txt | head -1)"
