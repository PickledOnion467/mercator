#!/bin/bash
# Day-zero check: lays an EU4 save's inputs over Mercator's start (save_state.py -> MERCATOR_IMPORT_STATE), recomputes
# without advancing time and compares the derived values with the save's, subsystem by subsystem (day0_report.py), then
# splits production (production_check.py) and trade power (trade_check.py).
# usage: OUT=<dir> bash day0_check.sh <name> <save file name> [rolls file]
#   DLCS=meta1444.txt for the 1444 save (default meta1445.txt); NO_TRADE_POWER=1 lets production use Mercator's own node powers.
#   bash day0_check.sh d45 France1445_02_02.eu4 rolls_France1445_02_02_norec.txt
#   DLCS=meta1444.txt bash day0_check.sh d44 England1444_11_13.eu4 rolls_opt1444.txt
T=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
OUT=${OUT:?set OUT to an output directory}
EU4=${EU4:-"D:/SteamLibrary/steamapps/common/Europa Universalis IV"}
SAVES="$(cygpath -u "$USERPROFILE" 2>/dev/null || echo ~)/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games"
EXE=${EXE:-./Release/Mercator.exe}
SAVE="$SAVES/$2"
[ -f "$SAVE" ] || SAVE="$2"
python "$T/save_state.py" "$SAVE" "$OUT/state_$1.txt" ${NO_TRADE_POWER:+--no-trade-power} || exit 1
ROLLS_ENV=()
[ -n "$3" ] && ROLLS_ENV=(MERCATOR_ROLLS_FILE="$T/$3")
cd "$T/../../build-engine"
env "${ROLLS_ENV[@]}" ALICE_NO_DIALOGS=1 MERCATOR_DATA_DIR=preview-test MERCATOR_DLCS="$T/${DLCS:-meta1445.txt}" MERCATOR_PARITY_SIZE=640x360 \
  MERCATOR_IMPORT_STATE="$OUT/state_$1.txt" MERCATOR_TRADE_DUMP=1 MERCATOR_EXACT_DUMP="$OUT/day0_$1.txt" \
  timeout 900 $EXE --eu4-map-ui "$T/../.." "$EU4" "$OUT/day0_$1.bmp" > "$OUT/day0_$1.log" 2>&1
rm -f "$OUT/day0_$1.bmp"
grep MERCATOR_IMPORT_STATE "$OUT/day0_$1.log"
python "$T/day0_report.py" "$SAVE" "$OUT/day0_$1.txt" ${WORST:+--worst $WORST}
python "$T/production_check.py" "$SAVE" "$OUT/day0_$1.txt"
python "$T/trade_check.py" "$SAVE" "$OUT/day0_$1.txt"
