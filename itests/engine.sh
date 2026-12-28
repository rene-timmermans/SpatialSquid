#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs enginetest in a separate PipeWire instance. A stand-in for systemctl
# starts and stops the filter, so the user's session is not touched.
set -u
enginetest=$1
for tool in pipewire wireplumber pw-cli pw-dump pw-metadata; do
    command -v "$tool" >/dev/null || { echo "skipped: $tool is missing"; exit 77; }
done
[ -e /usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa ] || { echo "skipped: no profile"; exit 77; }

work=$(mktemp -d)
mkdir -m 700 "$work/run"; mkdir "$work/bin" "$work/unit"
export HOME=$work XDG_RUNTIME_DIR=$work/run XDG_STATE_HOME=$work/state XDG_CONFIG_HOME=$work/config WORK=$work
unset PIPEWIRE_REMOTE PIPEWIRE_RUNTIME_DIR DBUS_SESSION_BUS_ADDRESS
cat >"$work/bin/systemctl" <<'S'
#!/usr/bin/env bash
stop() { [ -e "$WORK/filter.pid" ] && { kill "$(cat "$WORK/filter.pid")" 2>/dev/null; rm -f "$WORK/filter.pid"; sleep 0.3; }; }
case $2 in
    restart) stop; [ -e "$WORK/broken" ] && { echo "no such module" >"$WORK/filter.log"; exit 0; }; pipewire -c "$WORK/filter-chain.conf" >"$WORK/filter.log" 2>&1 & echo $! >"$WORK/filter.pid" ;;
    stop) stop ;;
    is-enabled) exit 1 ;;
esac
exit 0
S
printf '#!/bin/sh\ntail -n 6 "$WORK/filter.log"\n' >"$work/bin/journalctl"
chmod +x "$work/bin/"*
export PATH=$work/bin:$PATH
pids=()
cleanup() {
    systemctl --user stop
    [ ${#pids[@]} -gt 0 ] && kill "${pids[@]}" 2>/dev/null
    wait 2>/dev/null
    rm -rf "$work"
}
trap cleanup EXIT
pipewire >/dev/null 2>&1 & pids+=($!)
for _ in $(seq 40); do pw-cli info 0 >/dev/null 2>&1 && break; sleep 0.1; done
wireplumber -p policy >/dev/null 2>&1 & pids+=($!)
sleep 1
for name in speakers headphones; do
    pw-cli create-node adapter "{ factory.name=support.null-audio-sink node.name=$name media.class=Audio/Sink object.linger=true audio.position=[FL FR] }" >/dev/null
done
pw-metadata 0 default.configured.audio.sink '{ "name": "headphones" }' Spa:String:JSON >/dev/null
sleep 0.5
"$enginetest" "$work" "$work/unit"
