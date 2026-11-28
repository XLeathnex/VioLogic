#!/bin/bash
# Exercises the updater on a real Mac, without the network (2.1, spec 1.1: never fall
# back to an older version). An "installed" copy of the build plays the app in the
# Programs folder; copies with other version numbers play the downloaded versions.
#
# usage: update-test.sh path/to/ViolinMIDI.app
set -euo pipefail

APP="$1"
T="${RUNNER_TEMP:-/tmp}/violinmidi-update-test"
VERSIONS="$HOME/Library/Application Support/ViolinMIDI/Versions"
SLEEPER_PID=""

# Later steps of the build (the install script starts the real app) must find no test state.
cleanup() {
    [ -n "$SLEEPER_PID" ] && kill "$SLEEPER_PID" 2>/dev/null || true
    chmod -R u+w "$T" 2>/dev/null || true
    rm -rf "$T" "$VERSIONS"
}
trap cleanup EXIT

rm -rf "$T" "$VERSIONS"
mkdir -p "$T/inst" "$T/v"

INST="$T/inst/ViolinMIDI.app"
ditto "$APP" "$INST"
BIN="$INST/Contents/MacOS/ViolinMIDI"
BASE=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$INST/Contents/Info.plist")
echo "installed version: $BASE"

fail() {
    echo "FAILED: $1"
    exit 1
}

expect() {
    if [ "$2" = "$3" ]; then
        echo "ok: $1 -> '$2'"
    else
        fail "$1: got '$2', expected '$3'"
    fi
}

# A copy of the build that claims to be version $1, signed again, and zipped as a release is.
make_version() {
    local dir="$T/v/$1"
    mkdir -p "$dir"
    ditto "$APP" "$dir/ViolinMIDI.app"
    /usr/libexec/PlistBuddy -c "Set :CFBundleShortVersionString $1" "$dir/ViolinMIDI.app/Contents/Info.plist"
    codesign --force --deep --sign - "$dir/ViolinMIDI.app" 2>/dev/null
    ditto -c -k --keepParent "$dir/ViolinMIDI.app" "$T/v/$1.zip"
}

installed_version() { /usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$INST/Contents/Info.plist"; }
break_version()     { : > "$VERSIONS/$1/ViolinMIDI.app/Contents/MacOS/ViolinMIDI"; }
selected()          { plutil -extract selected raw -o - "$VERSIONS/state.json" 2>/dev/null || true; }
promotion_of()      { sed -n 3p "$T/$1.txt" | tr -d '\r' | sed 's/^promotion: //'; }

# Waits until no copy of the app runs any more (each start has to end before the next one:
# the single-instance lock would end the next start at once).
settle() {
    local copies="$T/inst/ViolinMIDI.app/Contents/MacOS/|Versions/[0-9.]+/ViolinMIDI.app/Contents/MacOS/"
    for _ in $(seq 1 150); do
        pgrep -f "$copies" >/dev/null 2>&1 || return 0
        sleep 0.2
    done
    fail "a copy of the app did not end"
}

# Starts the installed app and prints which version came up (line 1 of its report;
# line 2 is the bundle it ran from, line 3 "promotion: ...").
came_up() {
    local name="$1"; shift
    local out="$T/$name.txt"
    rm -f "$out"
    "$BIN" --write-version-to "$out" "$@" || true
    for _ in $(seq 1 150); do
        [ -s "$out" ] && break
        sleep 0.2
    done
    [ -s "$out" ] || { echo "FAILED: no version reported in ($name)" >&2; exit 1; }
    settle
    head -n 1 "$out" | tr -d '\r'
}

# Starts the installed app and makes sure no version reports in.
fails_to_come_up() {
    local name="$1"; shift
    local out="$T/$name.txt"
    rm -f "$out"
    "$BIN" --write-version-to "$out" "$@" || true
    sleep "${WAIT:-4}"
    settle
    [ ! -s "$out" ] || fail "($name) should not have come up, but $(head -n 1 "$out") did"
}

no_leftovers() {
    if ls -A "$VERSIONS" 2>/dev/null | grep -E '^(download-|incoming-)'; then
        fail "$1: an update left files behind"
    fi
}

for v in 0.9.0 9.0.5 9.1.0 9.2.0 9.3.0 9.4.0; do
    make_version "$v"
done

# 1
expect "1 nothing selected" "$(came_up a)" "$BASE"

# 2, 3: an older version chosen by hand runs, but never replaces the installed app
"$BIN" --install-zip "$T/v/0.9.0.zip" --select
codesign --verify --deep --strict "$VERSIONS/0.9.0/ViolinMIDI.app"
expect "2 an older version selected" "$(came_up b)" "0.9.0"
grep -q "/Versions/0.9.0/ViolinMIDI.app" "$T/b.txt" || fail "2 the selection did not run from the versions folder: $(cat "$T/b.txt")"
expect "2 an older version never replaces the installed app" "$(installed_version)" "$BASE"
expect "2 promotion of an older version" "$(promotion_of b)" "notDue"
expect "3 the next start stays on it" "$(came_up c)" "0.9.0"

# 4, 5: back and forth
"$BIN" --select-version none
expect "4 back to the installed version" "$(came_up d)" "$BASE"
"$BIN" --select-version 0.9.0
expect "5 forward to the selection again" "$(came_up e)" "0.9.0"
"$BIN" --select-version none

# 6: a cancelled update changes nothing
cp "$VERSIONS/state.json" "$T/state-6.json"
if "$BIN" --switch-to-zip "$T/v/9.1.0.zip" --cancel-at 50; then
    fail "6 a cancelled switch reported success"
fi
cmp -s "$VERSIONS/state.json" "$T/state-6.json" || fail "6 a cancelled update changed state.json"
expect "6 the selection after a cancel" "$(selected)" ""
[ ! -e "$VERSIONS/9.1.0" ] || fail "6 a cancelled update left Versions/9.1.0"
no_leftovers "6"
expect "6 a cancelled update changes nothing" "$(came_up f)" "$BASE"

# 7: a broken download changes nothing
head -c 200000 "$T/v/9.1.0.zip" > "$T/bad.zip"
cp "$VERSIONS/state.json" "$T/state-7.json"
if "$BIN" --switch-to-zip "$T/bad.zip"; then
    fail "7 a broken archive reported success"
fi
cmp -s "$VERSIONS/state.json" "$T/state-7.json" || fail "7 a failed update changed state.json"
[ ! -e "$VERSIONS/9.1.0" ] || fail "7 a failed update left Versions/9.1.0"
no_leftovers "7"
expect "7 a failed update changes nothing" "$(came_up g)" "$BASE"

# 8: a version that never comes up falls back, and the fallback is kept
"$BIN" --install-zip "$T/v/9.2.0.zip" --select
break_version 9.2.0
WAIT=25 fails_to_come_up h
expect "8 a broken version replaces nothing" "$(installed_version)" "$BASE"
expect "8 fallback after a failed start" "$(came_up i)" "$BASE"
expect "8 the fallback is kept" "$(came_up j)" "$BASE"

# 9: never while a process runs from the installed app
printf '#include <unistd.h>\nint main (void) { sleep (120); return 0; }\n' > "$T/sleeper.c"
cc -o "$INST/Contents/Resources/sleeper" "$T/sleeper.c"
"$INST/Contents/Resources/sleeper" &
SLEEPER_PID=$!
"$BIN" --install-zip "$T/v/9.1.0.zip" --select
expect "9 the newer version runs" "$(came_up k)" "9.1.0"
expect "9 promotion while the installed app runs" "$(promotion_of k)" "installedRunning"
expect "9 never while the installed app runs" "$(installed_version)" "$BASE"
kill "$SLEEPER_PID" 2>/dev/null || true
wait "$SLEEPER_PID" 2>/dev/null || true
SLEEPER_PID=""
rm -f "$INST/Contents/Resources/sleeper"

# 10, 11: a newer version that started well replaces the installed app
expect "10 the newer version runs again" "$(came_up l)" "9.1.0"
expect "10 promotion of a newer version that started well" "$(promotion_of l)" "due"
expect "10 it replaced the installed app" "$(installed_version)" "9.1.0"
codesign --verify --deep --strict "$INST" || fail "10 the replaced app is not intact"
expect "10 nothing left beside it" "$(ls -A "$T/inst")" "ViolinMIDI.app"
[ -x "$VERSIONS/9.1.0/ViolinMIDI.app/Contents/MacOS/ViolinMIDI" ] || fail "10 the downloaded copy is gone"
expect "11 now runs from the Programs folder" "$(came_up m)" "9.1.0"
grep -q "/inst/ViolinMIDI.app" "$T/m.txt" || fail "11 did not run from the installed app: $(cat "$T/m.txt")"
expect "11 the installed app promotes nothing" "$(promotion_of m)" "notDue"

# 12, 13: a newly installed app drops an older selection
"$BIN" --select-version 0.9.0
expect "12 an older version selected under the new app" "$(came_up n)" "0.9.0"
rm -rf "$INST"
ditto "$T/v/9.0.5/ViolinMIDI.app" "$INST"
expect "13 a newly installed app drops an older selection" "$(came_up o)" "9.0.5"

# 14: same version, other app (the identity changed): the selection is dropped
"$BIN" --select-version 0.9.0
expect "14 selected under 9.0.5" "$(came_up p)" "0.9.0"
touch -t 202001010000 "$BIN"
expect "14 same version, other app: the selection is dropped" "$(came_up q)" "9.0.5"

# 15: a Programs folder that cannot be written keeps the installed app
chmod a-w "$T/inst"
"$BIN" --install-zip "$T/v/9.3.0.zip" --select
expect "15 the newer version runs" "$(came_up r)" "9.3.0"
expect "15 promotion into a read-only folder" "$(promotion_of r)" "notWritable"
expect "15 the installed app stays" "$(installed_version)" "9.0.5"

# 16, 17: one crash during a start is retried; two in a row fall back
fails_to_come_up s --test-abort-start
expect "16 one crash during a start is not a failed start" "$(came_up t)" "9.3.0"
fails_to_come_up u --test-abort-start
fails_to_come_up v --test-abort-start
expect "17 two in a row: back to the version that worked before" "$(came_up w)" "9.0.5"

# 18: the fallback goes to the version that worked last, not to the older installed app
"$BIN" --select-version 9.1.0
expect "18 9.1.0 selected" "$(came_up x)" "9.1.0"
"$BIN" --install-zip "$T/v/9.4.0.zip" --select
break_version 9.4.0
WAIT=25 fails_to_come_up y
expect "18 back to the one that worked last, not to the older installed app" "$(came_up z)" "9.1.0"
expect "18 and it stays" "$(came_up z2)" "9.1.0"
expect "18 the installed app is still 9.0.5" "$(installed_version)" "9.0.5"

echo "UPDATE TEST OK"
