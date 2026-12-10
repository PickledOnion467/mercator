#!/bin/bash
# Exactness check against a save: runs Mercator for the days the save is past the 1444.11.11 start, with the save's DLCs
# and its replayed rolls, writes MERCATOR_EXACT_DUMP and compares it (exact_check.py).
# DLCS=meta1444.txt runs with the 1444 save's own DLCs (default: the 1445 save's, which the baselines use).
# usage: OUT=<dir> bash exact_check.sh <name> <days> <save file name> [rolls file]
#   1444 start: bash exact_check.sh s44 2 England1444_11_13.eu4 rolls_opt1444.txt
#   1445:       bash exact_check.sh s45 83 France1445_02_02.eu4 rolls_France1445_02_02_norec.txt
T=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
OUT=${OUT:?set OUT to an output directory}
EU4=${EU4:-"D:/SteamLibrary/steamapps/common/Europa Universalis IV"}
SAVES="$(cygpath -u "$USERPROFILE" 2>/dev/null || echo ~)/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games"
EXE=${EXE:-./Release/Mercator.exe}
ROLLS_ENV=()
[ -n "$4" ] && ROLLS_ENV=(MERCATOR_ROLLS_FILE="$T/$4")
cd "$T/../../build-engine"
env "${ROLLS_ENV[@]}" ALICE_NO_DIALOGS=1 MERCATOR_DATA_DIR=preview-test MERCATOR_DLCS="$T/${DLCS:-meta1445.txt}" MERCATOR_PARITY_SIZE=640x360 \
  MERCATOR_CLOCK_PROFILE=$2 MERCATOR_EXACT_DUMP=$OUT/exact_$1.txt timeout 900 $EXE --eu4-map-ui "$T/../.." "$EU4" "$OUT/exact_$1.bmp" > $OUT/exact_$1.log 2>&1
python "$T/exact_check.py" "$SAVES/$3" $OUT/exact_$1.txt ${5:+--worst $5}
