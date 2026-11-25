#!/bin/bash
# Runs the website and, as soon as there is a scenario, the game; starts the game again whenever it ends.
set -u
data="${DATA:-/data}"
win_data="${WIN_DATA:-Z:\\data}"
run() { wine "$@"; }

newest() { # newest .bin file in a folder, name only
	find "$1" -maxdepth 1 -type f -name '*.bin' -printf '%T@ %f\n' 2>/dev/null | sort -rn | head -n 1 | cut -d' ' -f2-
}
checksum() { # scenarios and saves both carry the scenario's checksum here
	tail -c +21 "$1" 2>/dev/null | head -c 64 | sha256sum
}
matching_save() { # newest save of a scenario, and newer than the choice of how to begin, if there is one
	local wanted name newer=()
	[ -n "${2:-}" ] && newer=(-newer "$data/start.txt")
	wanted="$(checksum "$data/scenarios/$1")"
	find "$data/saved games" -maxdepth 1 -type f -name '*.bin' ! -name 'bookmark_*' "${newer[@]}" -printf '%T@ %f\n' 2>/dev/null | sort -rn | cut -d' ' -f2- |
		while IFS= read -r name; do
			if [ "$(checksum "$data/saved games/$name")" = "$wanted" ]; then
				printf '%s\n' "$name"
				break
			fi
		done
}

mkdir -p "$data/scenarios" "$data/saved games" "$data/mod" "$data/client" && touch "$data/server.log" ||
	{ echo "The data folder is not writable for user 1000 (sudo chown -R 1000:1000 data)."; exit 1; }
tail -n 0 -F "$data/server.log" 2>/dev/null &
alice-gateway &
gateway=$!

server=
stopping=
stop() {
	stopping=1
	if [ -n "$server" ] && kill -0 "$server" 2>/dev/null; then
		echo "Saving and stopping..."
		alice-ctl autosave
		alice-ctl quit
		for _ in $(seq 20); do
			kill -0 "$server" 2>/dev/null || break
			sleep 1
		done
		kill "$server" 2>/dev/null
	fi
	kill "$gateway" 2>/dev/null
}
trap stop TERM INT

waiting=
while [ -z "$stopping" ]; do
	kill -0 "$gateway" 2>/dev/null || { echo "The website has stopped."; stop; exit 1; }
	scenario="$(cat "$data/active.txt" 2>/dev/null)"
	[ -f "$data/scenarios/$scenario" ] || scenario=
	[ -n "$scenario" ] || scenario="${SCENARIO:-$(newest "$data/scenarios")}"
	if [ -z "$scenario" ] || [ ! -f "$data/scenarios/$scenario" ] || [ ! -f "$data/client/AliceEngine.exe" ]; then
		[ -n "$waiting" ] || echo "Waiting for Alice and a scenario: run publish.ps1 on the Windows PC."
		waiting=1
		sleep 3 & wait $!
		continue
	fi
	printf '%s' "$scenario" > "$data/active.txt"
	args=("$scenario" -server -port 19840 -control 29850 -autosave "${AUTOSAVE:-monthly}" -log "$win_data\\server.log")
	[ -n "${PASSWORD:-}" ] && args+=(-password "$PASSWORD")
	# What the owner chose on the website counts until the game has been saved after that.
	start="$(cat "$data/start.txt" 2>/dev/null)"
	if [ -z "$start" ] || [ "$start" = latest ]; then
		save="$(matching_save "$scenario")"
	else
		save="$(matching_save "$scenario" newer)"
		if [ -z "$save" ] && [ "$start" != new ] && [ "$(checksum "$data/saved games/$start")" = "$(checksum "$data/scenarios/$scenario")" ]; then
			save="$start"
		fi
	fi
	[ -n "$save" ] && args+=(-save "$save")
	echo "Scenario: $scenario   save: ${save:-none, a new game}"

	ALICE_ENGINE_DATA_DIR="$win_data" run "$data/client/AliceEngine.exe" "${args[@]}" &
	server=$!
	# a signal ends "wait" early, so look whether the game has really ended
	while kill -0 "$server" 2>/dev/null && [ -z "$stopping" ]; do wait "$server"; done
	server=
	[ -n "$stopping" ] || { sleep 3 & wait $!; }
done
