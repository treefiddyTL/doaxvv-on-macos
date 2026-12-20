#!/bin/bash
set -euo pipefail

if [ "$#" -ne 1 ] || [ "${1#/}" = "$1" ] || [ -e "$1" ] || [ -L "$1" ]; then
    echo "Usage: bash tests/setup-audio.sh /absolute/path/to/new-test-directory" >&2
    exit 1
fi

project="$(cd "$(dirname "$0")/.." && pwd -P)"
root="$1"
wrapper="$root/Test.app"
game="$root/game path"
prefix="$wrapper/Contents/SharedSupport/prefix"
wine_dll="$wrapper/Contents/SharedSupport/wine/lib/wine/x86_64-windows/mfplat.dll"
destination="$prefix/drive_c/DOAXVVFix"

mkdir -p "$prefix/drive_c" "$(dirname "$wine_dll")" "$game"
touch "$game/DOAX_VV.exe"
game="$(cd "$game" && pwd -P)"
/usr/libexec/PlistBuddy -c 'Add ":Program Name and Path" string /original.bat' \
    "$wrapper/Contents/Info.plist" >/dev/null

printf '%s\n' "existing file" > "$game/mfplat.dll"
zsh "$project/setup.sh" "$wrapper" "$game"
grep -Fxq "address=\"Z:$game\"" "$destination/config.ini"
test "$(cat "$game/mfplat.dll")" = "existing file"
grep -q "Wine's 64-bit mfplat.dll was not found or accessible" "$destination/last-run.log"
grep -Eq '^\[[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z\] WARNING:' "$destination/last-run.log"
test ! -e "$destination/setup.log"
test ! -e "$destination/audio-unavailable"

printf 'address=\n' > "$destination/config.ini"
zsh "$project/setup.sh" "$wrapper" "$game"
grep -Fxq "address=\"Z:$game\"" "$destination/config.ini"

printf '%s\n' "wine file" > "$wine_dll"
if zsh "$project/setup.sh" "$wrapper" "$game"; then
    echo "Setup should refuse a conflicting game DLL." >&2
    exit 1
fi
test "$(cat "$game/mfplat.dll")" = "existing file"

cp "$wine_dll" "$game/mfplat.dll"
zsh "$project/setup.sh" "$wrapper" "$game"
cmp -s "$wine_dll" "$game/mfplat.dll"
printf 'address="Z:/user-selected path"\n' > "$destination/config.ini"
bash "$project/setup.sh" "$wrapper" "$game"
grep -Fxq 'address="Z:/user-selected path"' "$destination/config.ini"

empty_wrapper="$root/Empty.app"
empty_game="$root/empty-game"
empty_destination="$empty_wrapper/Contents/SharedSupport/prefix/drive_c/DOAXVVFix"
mkdir -p "$empty_wrapper/Contents/SharedSupport/prefix/drive_c" "$empty_game"
touch "$empty_game/DOAX_VV.exe"
/usr/libexec/PlistBuddy -c 'Add ":Program Name and Path" string /original.bat' \
    "$empty_wrapper/Contents/Info.plist" >/dev/null
zsh "$project/setup.sh" "$empty_wrapper" "$empty_game"
test ! -e "$empty_game/mfplat.dll"
grep -q "Wine's 64-bit mfplat.dll was not found or accessible" "$empty_destination/last-run.log"
test ! -e "$empty_destination/setup.log"
test ! -e "$empty_destination/audio-unavailable"

c_wrapper="$root/CDrive.app"
c_game="$c_wrapper/Contents/SharedSupport/prefix/drive_c/game path"
c_destination="$c_wrapper/Contents/SharedSupport/prefix/drive_c/DOAXVVFix"
mkdir -p "$c_game"
touch "$c_game/DOAX_VV.exe"
/usr/libexec/PlistBuddy -c 'Add ":Program Name and Path" string /original.bat' \
    "$c_wrapper/Contents/Info.plist" >/dev/null
zsh "$project/setup.sh" "$c_wrapper" "$c_game"
grep -Fxq 'address="C:/game path"' "$c_destination/config.ini"
echo "Audio setup fallback, conflict protection, recovery, and repeat setup passed."
