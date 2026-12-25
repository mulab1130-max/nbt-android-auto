#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
sh -n nbt-aa-boot.sh
t=$(mktemp -d)
trap 'cd /; rm -f "$t"/{functions,most_dde,most2.on,service.lock,f11-most-retry,f11-most-live.log,f11-most-live.prev.log,f11-probe-pause,f11-probe-paused,starts,owner,supervisor}; rmdir "$t"' EXIT
sed -n '/^    run_reader() {/,/^    }$/p; /^    run_most2_retry() {/,/^    }$/p' nbt-aa-boot.sh | sed 's|/fs/ram3/|./|g' > "$t/functions"
sed -n '/^    tick=0; oldest=/,/^    echo "diagd supervisor ended/p' nbt-aa-boot.sh | sed 's|/fs/ram3/|./|g' > "$t/supervisor"
cd "$t"
cat > most_dde <<'EOF'
#!/bin/sh
echo start >> starts
exec sleep 45
EOF
chmod +x most_dde
P=. R=. S=. service_pid=$$ lease=owner probe_pause=./f11-probe-pause probe_paused=./f11-probe-paused most_test=2 diagd=./absent
pidin() { return 1; }
. ./functions
touch most2.on service.lock f11-probe-pause f11-probe-paused owner f11-most-retry
set +e
( . ./supervisor ) &
super=$!
sleep 2
if test -f starts; then kill "$super"; exit 2; fi
rm owner
for i in {1..30}; do test -s starts && break; sleep 1; done
test -s starts || { kill "$super"; exit 3; }
touch f11-most-retry
for i in {1..30}; do test "$(wc -l < starts)" -ge 2 && break; sleep 1; done
touch f11-probe-pause
for i in {1..30}; do test -e f11-probe-paused && break; sleep 1; done
kill "$super" 2>/dev/null
wait "$super" 2>/dev/null
sleep 2
set -e
test "$(wc -l < starts)" -eq 2
test -f f11-probe-paused
test ! -f f11-most-retry
echo PASS
