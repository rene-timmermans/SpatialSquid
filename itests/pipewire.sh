#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs generated configurations in a separate PipeWire instance with a null
# sink as headphones, and measures what arrives at each ear.
set -u
writeconfig=$1
layout=$2
profile=/usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa
for tool in pipewire wireplumber pw-cli pw-dump pw-play pw-record python3; do
    command -v "$tool" >/dev/null || { echo "skipped: $tool is missing"; exit 77; }
done
[ -e "$profile" ] || { echo "skipped: no profile"; exit 77; }

work=$(mktemp -d)
mkdir -m 700 "$work/run"
export XDG_RUNTIME_DIR=$work/run XDG_STATE_HOME=$work/state XDG_CONFIG_HOME=$work/config
unset PIPEWIRE_REMOTE PIPEWIRE_RUNTIME_DIR
pids=()
cleanup() {
    [ ${#pids[@]} -gt 0 ] && kill "${pids[@]}" 2>/dev/null
    wait 2>/dev/null
    rm -rf "$work"
}
trap cleanup EXIT

# id of a node by name, waiting up to 8 seconds for it.
node() {
    for _ in $(seq 40); do
        id=$(pw-dump --no-colors 2>/dev/null | python3 -c '
import json, sys
try: objects = json.load(sys.stdin)
except ValueError: objects = []
for o in objects:
    if ((o.get("info") or {}).get("props") or {}).get("node.name") == sys.argv[1]: print(o["id"]); break' "$1")
        [ -n "$id" ] && { echo "$id"; return 0; }
        sleep 0.2
    done
    echo "node $1 did not appear" >&2
    return 1
}

pipewire >"$work/pipewire.log" 2>&1 & pids+=($!)
for _ in $(seq 40); do pw-cli info 0 >/dev/null 2>&1 && break; sleep 0.1; done
wireplumber -p policy >"$work/wireplumber.log" 2>&1 & pids+=($!)
sleep 1
pw-cli create-node adapter '{ factory.name=support.null-audio-sink node.name=headphones media.class=Audio/Sink object.linger=true audio.position=[FL FR] }' >/dev/null
node headphones >/dev/null || exit 1

python3 - "$work" <<'P'
import random, struct, sys, wave
random.seed(1)
noise = [random.randint(-3000, 3000) for _ in range(72000)]
for channels in (2, 6, 8, 12):
    w = wave.open(f"{sys.argv[1]}/{channels}.wav", "wb")
    w.setparams((channels, 2, 48000, 0, "NONE", ""))
    w.writeframes(b"".join(struct.pack("<h", n) + bytes(2 * (channels - 1)) for n in noise))
P

# Prints the levels of both ears while the first channel (front left) plays.
measure() {
    timeout 3 pw-record --target headphones -P '{ stream.capture.sink=true }' "$work/out.wav" & local rec=$!
    sleep 0.5
    timeout 2.3 pw-play --target spatialsquid_sink --channel-map "$2" "$work/$1.wav"
    wait $rec
    python3 - "$work/out.wav" <<'P'
import array, sys, wave
w = wave.open(sys.argv[1])
a = array.array("h", w.readframes(w.getnframes()))
print(*(round(sum(v * v for v in a[c::2]) ** 0.5) for c in (0, 1)))
P
}

failed=0
check() { # description, left, right, louder side
    if { [ "$4" = left ] && [ "$2" -gt $(($3 * 3 / 2)) ]; } || { [ "$4" = right ] && [ "$3" -gt $(($2 * 3 / 2)) ]; }; then
        echo "ok: $1 (left $2, right $3)"
    else
        echo "FAILED: $1 (left $2, right $3, expected louder $4)"; failed=1
    fi
}

case $layout in
    stereo) channels=2 map=FL,FR ;;
    5.1) channels=6 map=FL,FR,FC,LFE,RL,RR ;;
    7.1) channels=8 map=FL,FR,FC,LFE,RL,RR,SL,SR ;;
    7.1.4) channels=12 map=FL,FR,FC,LFE,RL,RR,SL,SR,TFL,TFR,TRL,TRR ;;
    *) echo "unknown layout $layout"; exit 1 ;;
esac
"$writeconfig" "$layout" "$profile" headphones >"$work/filter.conf" || exit 1
pipewire -c "$work/filter.conf" >"$work/filter.log" 2>&1 & pids+=($!)
id=$(node spatialsquid_sink) || { cat "$work/filter.log"; exit 1; }
sleep 0.5
read -r l r <<<"$(measure "$channels" "$map")"
check "$layout front left" "$l" "$r" left
pw-cli set-param "$id" Props "$("$writeconfig" "$layout" "$profile" headphones 270)" >/dev/null
read -r l r <<<"$(measure "$channels" "$map")"
check "$layout moved to the right while running" "$l" "$r" right
exit $failed
