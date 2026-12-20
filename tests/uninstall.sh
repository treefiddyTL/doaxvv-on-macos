#!/bin/bash
set -euo pipefail

if [ "$#" -ne 1 ] || [ "${1#/}" = "$1" ] || [ -e "$1" ] || [ -L "$1" ]; then
    echo "Usage: bash tests/uninstall.sh /absolute/path/to/new-test-directory" >&2
    exit 1
fi

project="$(cd "$(dirname "$0")/.." && pwd -P)"
root="$1"
wrapper="$root/Test.app"
game="$root/game"
destination="$wrapper/Contents/SharedSupport/prefix/drive_c/DOAXVVFix"
wine_dll="$wrapper/Contents/SharedSupport/wine/lib/wine/x86_64-windows/mfplat.dll"
plist="$wrapper/Contents/Info.plist"
original="/Program Files/Johren's launcher.exe"
mkdir -p "$wrapper/Contents/SharedSupport/prefix/drive_c" "$(dirname "$wine_dll")" "$game"
touch "$game/DOAX_VV.exe"
game="$(cd "$game" && pwd -P)"
printf 'wrapper DLL\n' > "$wine_dll"
/usr/libexec/PlistBuddy -c 'Add ":Program Name and Path" string /original' "$plist" >/dev/null
plutil -replace "Program Name and Path" -string "$original" "$plist"

zsh "$project/setup.sh" "$wrapper" "$game"
test "$(cat "$destination/audio-dll-created")" = "$game"
rm "$game/mfplat.dll"
zsh "$project/setup.sh" "$wrapper" "$game"
cmp -s "$game/mfplat.dll" "$wine_dll"
zsh "$project/uninstall.sh" "$wrapper" "$game"
test "$(/usr/libexec/PlistBuddy -c 'Print ":Program Name and Path"' "$plist")" = "$original"
test ! -e "$game/mfplat.dll"
grep -Fxq "address=\"Z:$game\"" "$destination/config.ini"
test ! -e "$destination/doaxvv-fix.exe"

cp "$wine_dll" "$game/mfplat.dll"
zsh "$project/setup.sh" "$wrapper" "$game"
printf 'user configuration\n' > "$destination/config.ini"
zsh "$project/uninstall.sh" "$wrapper" "$game"
test -f "$game/mfplat.dll"
test -f "$destination/config.ini"
test ! -e "$destination/doaxvv-fix.exe"
test "$(/usr/libexec/PlistBuddy -c 'Print ":Program Name and Path"' "$plist")" = "$original"

rm "$game/mfplat.dll" "$destination/config.ini"
rmdir "$destination"
zsh "$project/setup.sh" "$wrapper" "$game"
printf 'changed DLL\n' > "$game/mfplat.dll"
zsh "$project/uninstall.sh" "$wrapper" "$game"
test "$(cat "$game/mfplat.dll")" = "changed DLL"
test -f "$destination/audio-dll-created"

rm "$game/mfplat.dll" "$destination/audio-dll-created" "$destination/config.ini"
rmdir "$destination"
zsh "$project/setup.sh" "$wrapper" "$game"
other_game="$root/other-game"
mkdir "$other_game"
touch "$other_game/DOAX_VV.exe"
cp "$wine_dll" "$other_game/mfplat.dll"
zsh "$project/uninstall.sh" "$wrapper" "$other_game"
test -f "$game/mfplat.dll"
test -f "$other_game/mfplat.dll"
test -f "$destination/audio-dll-created"

rm "$game/mfplat.dll" "$destination/audio-dll-created" "$destination/config.ini"
rmdir "$destination"
zsh "$project/setup.sh" "$wrapper" "$game"
: > "$destination/audio-dll-created"
zsh "$project/uninstall.sh" "$wrapper" "$game"
test -f "$game/mfplat.dll"
test -f "$destination/audio-dll-created"

rm "$game/mfplat.dll" "$destination/audio-dll-created" "$destination/config.ini"
rmdir "$destination"
zsh "$project/setup.sh" "$wrapper" "$game"
plutil -replace "Program Name and Path" -string "/changed/launcher.exe" "$plist"
zsh "$project/uninstall.sh" "$wrapper" "$game"
test "$(/usr/libexec/PlistBuddy -c 'Print ":Program Name and Path"' "$plist")" = "/changed/launcher.exe"
test -f "$destination/original-program-path.txt"
test ! -e "$game/mfplat.dll"

rm "$destination/original-program-path.txt" "$destination/config.ini"
rmdir "$destination"
plutil -replace "Program Name and Path" -string "$original" "$plist"
zsh "$project/setup.sh" "$wrapper" "$game"
: > "$destination/original-program-path.txt"
if zsh "$project/uninstall.sh" "$wrapper" "$game"; then
    echo "Uninstall should refuse an empty saved wrapper path." >&2
    exit 1
fi
test -f "$destination/doaxvv-fix.exe"
rm "$destination/original-program-path.txt"
if zsh "$project/uninstall.sh" "$wrapper" "$game"; then
    echo "Uninstall should refuse to remove a fix with no saved wrapper path." >&2
    exit 1
fi
test -f "$destination/doaxvv-fix.exe"
test "$(/usr/libexec/PlistBuddy -c 'Print ":Program Name and Path"' "$plist")" = "/DOAXVVFix/launch.bat"
echo "Uninstall restore and preservation checks passed."
