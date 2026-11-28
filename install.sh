#!/bin/bash
# Installs the newest VioLogic into the Programs folder. Run it with:
#
#   curl -fsSL https://raw.githubusercontent.com/XLeathnex/VioLogic/main/install.sh | bash
#
# It only uses tools that are part of macOS. Files loaded in the Terminal are not
# marked as "from the internet", so macOS does not block the app afterwards.
set -euo pipefail

URL="https://github.com/XLeathnex/VioLogic/releases/latest/download/ViolinMIDI-macOS.zip"
INNER="ViolinMIDI.app"      # name inside the download (kept for the updater of older versions)
NAME="VioLogic.app"         # name in the Programs folder
OLD_NAMES=("ViolinMIDI.app" "Archet.app")   # names used until 1.1 and from 1.2 to 1.5

fail() {
    echo
    echo "Fehler: $1"
    exit 1
}

[ "$(uname -s)" = "Darwin" ] || fail "Diese Installation ist nur für den Mac."

# The Programs folder if it can be written to, otherwise the user's own one.
TARGET_DIR="/Applications"
if [ ! -w "$TARGET_DIR" ]; then
    TARGET_DIR="$HOME/Applications"
    mkdir -p "$TARGET_DIR"
fi
APP="$TARGET_DIR/$NAME"

if pgrep -x ViolinMIDI >/dev/null 2>&1; then
    fail "VioLogic (oder eine frühere Version) läuft gerade. Bitte die App beenden und die Zeile noch einmal ausführen."
fi

# Leftovers of an earlier replacement that was cut short (by this script or by the app itself).
rm -rf "$TARGET_DIR"/.VioLogic-incoming-*.app "$TARGET_DIR"/.VioLogic-old-*.app 2>/dev/null || true

WORK="$(mktemp -d)"
STAGE="$TARGET_DIR/.VioLogic-incoming-$$.app"
cleanup() {
    rm -rf "$WORK"
    rm -rf "$STAGE" 2>/dev/null || true
}
trap cleanup EXIT

echo "VioLogic wird geladen ..."
curl -fL --progress-bar -o "$WORK/download.zip" "$URL" \
    || fail "Der Download hat nicht geklappt. Besteht eine Internetverbindung?"

echo "Die App wird entpackt und geprüft ..."
ditto -x -k "$WORK/download.zip" "$WORK/unpacked" || fail "Das Archiv ließ sich nicht entpacken."
NEW="$WORK/unpacked/$INNER"
[ -x "$NEW/Contents/MacOS/ViolinMIDI" ] || fail "Das Archiv enthält keine VioLogic-App."
codesign --verify --deep --strict "$NEW" 2>/dev/null || fail "Die geladene App ist beschädigt."
xattr -dr com.apple.quarantine "$NEW" 2>/dev/null || true
VERSION="$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$NEW/Contents/Info.plist" 2>/dev/null || echo "?")"

OLD_COPY=""

# The new app is copied beside the old one first, so the Programs folder never holds a half
# copy and never no app at all: the old one goes only once the new one is complete.
ditto "$NEW" "$STAGE" || fail "Die App ließ sich nicht nach $TARGET_DIR kopieren."

if [ -e "$APP" ]; then
    echo "Die vorhandene App wird ersetzt ..."
    OLD="$TARGET_DIR/.VioLogic-old-$$.app"
    if ! mv "$APP" "$OLD" 2>/dev/null; then
        fail "macOS lässt das Ersetzen vom Terminal aus nicht zu. Bitte die alte VioLogic-App im Ordner Programme in den Papierkorb legen und die Zeile noch einmal ausführen."
    fi
    if ! mv "$STAGE" "$APP" 2>/dev/null; then
        mv "$OLD" "$APP" 2>/dev/null || true
        fail "Die App ließ sich nicht nach $TARGET_DIR kopieren."
    fi
    # An app owned by another user cannot be deleted from here: then it goes to the Trash.
    rm -rf "$OLD" 2>/dev/null || mv "$OLD" "$HOME/.Trash/VioLogic (alt $$).app" 2>/dev/null || true
    [ -e "$OLD" ] && OLD_COPY="$OLD"
else
    mv "$STAGE" "$APP" || fail "Die App ließ sich nicht nach $TARGET_DIR kopieren."
fi

# The terminal line means "the newest": a version chosen earlier under the update button no
# longer runs in its place. (Reinstalling the same release keeps the files' times, so the app
# could not tell by itself.)
"$APP/Contents/MacOS/ViolinMIDI" --select-version none >/dev/null 2>&1 || true

# The app under its earlier names is no longer needed; settings and presets stay.
OLD_HINT=""
for OLD_NAME in "${OLD_NAMES[@]}"; do
    for OLD in "/Applications/$OLD_NAME" "$HOME/Applications/$OLD_NAME"; do
        if [ -e "$OLD" ]; then
            rm -rf "$OLD" 2>/dev/null || true
            [ -e "$OLD" ] && OLD_HINT="$OLD_HINT $OLD"
        fi
    done
done

echo
echo "Fertig. VioLogic $VERSION liegt in $TARGET_DIR."
echo "Beim ersten Start fragt macOS nach dem Mikrofon – bitte erlauben."
if [ -n "$OLD_COPY" ]; then
    echo "Die alte App ließ sich nicht löschen; sie liegt versteckt als $OLD_COPY und kann weg."
fi
if [ -n "$OLD_HINT" ]; then
    echo "Die alte App unter dem früheren Namen kann in den Papierkorb:$OLD_HINT"
fi

# VIOLINMIDI_NO_OPEN=1 installs without starting the app (used by the automatic test).
if [ -z "${VIOLINMIDI_NO_OPEN:-}" ]; then
    open "$APP"
fi
