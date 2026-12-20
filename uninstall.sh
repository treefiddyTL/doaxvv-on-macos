#!/bin/zsh
set -euo pipefail

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 /path/to/Sikarugir-wrapper.app /path/to/game/app" >&2
    exit 1
fi

wrapper="$(cd "$1" && pwd -P)"
game="$(cd "$2" && pwd -P)"
plist="$wrapper/Contents/Info.plist"
wine_dll="$wrapper/Contents/SharedSupport/wine/lib/wine/x86_64-windows/mfplat.dll"
destination="$wrapper/Contents/SharedSupport/prefix/drive_c/DOAXVVFix"
old_path_file="$destination/original-program-path.txt"
marker="$destination/audio-dll-created"
plistbuddy=/usr/libexec/PlistBuddy

if [ ! -f "$plist" ] || [ ! -f "$game/DOAX_VV.exe" ] || [ ! -d "$destination" ] || [ -L "$destination" ]; then
    echo "Expected wrapper, game, or fix installation not found." >&2
    exit 1
fi
current_path="$("$plistbuddy" -c 'Print ":Program Name and Path"' "$plist")"
if [ "$current_path" = "/DOAXVVFix/launch.bat" ]; then
    if [ ! -f "$old_path_file" ] || [ -L "$old_path_file" ]; then
        echo "Original wrapper path is missing; refusing to remove the fix." >&2
        exit 1
    fi
    original_path=""
    IFS= read -r original_path < "$old_path_file" || true
    if [ -z "$original_path" ] || [ "$original_path" = "/DOAXVVFix/launch.bat" ]; then
        echo "Original wrapper path is invalid; refusing to remove the fix." >&2
        exit 1
    fi
    plutil -replace "Program Name and Path" -string "$original_path" "$plist"
    if [ "$("$plistbuddy" -c 'Print ":Program Name and Path"' "$plist")" != "$original_path" ]; then
        echo "Could not verify the restored wrapper path; fix files were retained." >&2
        exit 1
    fi
else
    echo "Wrapper no longer points to the fix; leaving its current path unchanged."
fi

if [ -f "$marker" ] && [ ! -L "$marker" ]; then
    recorded_game=""
    IFS= read -r recorded_game < "$marker" || [ -n "$recorded_game" ] || true
    if [ "$recorded_game" != "$game" ]; then
        echo "WARNING: Cannot verify which game folder received mfplat.dll; leaving it and its ownership marker in place." >&2
    elif [ ! -e "$game/mfplat.dll" ] && [ ! -L "$game/mfplat.dll" ]; then
        rm -- "$marker"
    elif [ -f "$wine_dll" ] && [ -f "$game/mfplat.dll" ] && [ ! -L "$game/mfplat.dll" ] &&
         cmp -s "$wine_dll" "$game/mfplat.dll"; then
        rm -- "$game/mfplat.dll" "$marker"
    else
        echo "WARNING: Cannot verify the installed mfplat.dll; leaving it and its ownership marker in place." >&2
    fi
elif [ -e "$marker" ] || [ -L "$marker" ]; then
    echo "WARNING: Invalid audio ownership marker; leaving it and mfplat.dll in place." >&2
fi

rm -f -- "$destination/doaxvv-fix.exe" "$destination/launch.bat" "$destination/last-run.log"
if [ "$current_path" = "/DOAXVVFix/launch.bat" ]; then
    rm -- "$old_path_file"
fi
if ! rmdir "$destination"; then
    echo "WARNING: Could not remove $destination; config.ini and other remaining files are preserved for review." >&2
fi
echo "Launcher uninstalled. The game-specific Wine audio override was left unchanged."
