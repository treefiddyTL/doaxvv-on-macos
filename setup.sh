#!/bin/zsh
set -euo pipefail

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 /path/to/Sikarugir-wrapper.app /path/to/game/app"
    exit 1
fi

project="$(cd "$(dirname "$0")" && pwd -P)"
wrapper="$(cd "$1" && pwd -P)"
game="$(cd "$2" && pwd -P)"
prefix="$wrapper/Contents/SharedSupport/prefix"
wine_dll="$wrapper/Contents/SharedSupport/wine/lib/wine/x86_64-windows/mfplat.dll"
plist="$wrapper/Contents/Info.plist"
destination="$prefix/drive_c/DOAXVVFix"
old_path_file="$destination/original-program-path.txt"
plistbuddy=/usr/libexec/PlistBuddy

for file in "$plist" "$game/DOAX_VV.exe" "$project/build/doaxvv-fix.exe" "$project/launch.bat"; do
    if [ ! -f "$file" ]; then
        echo "Required file not found: $file" >&2
        exit 1
    fi
done
if [ ! -d "$prefix/drive_c" ]; then
    echo "This wrapper has no expected Wine prefix." >&2
    exit 1
fi
audio_available=true
if [ ! -f "$wine_dll" ] || [ ! -r "$wine_dll" ]; then
    audio_available=false
fi
if [ "$audio_available" = true ] && [ -e "$game/mfplat.dll" ] && ! cmp -s "$wine_dll" "$game/mfplat.dll"; then
    echo "A different mfplat.dll already exists beside the game; refusing to replace it." >&2
    exit 1
fi
if [ "$audio_available" = true ] && [ -L "$game/mfplat.dll" ] && [ ! -e "$game/mfplat.dll" ]; then
    echo "A broken mfplat.dll symlink exists beside the game; refusing to replace it." >&2
    exit 1
fi
if [ "$audio_available" = true ] && [ ! -e "$game/mfplat.dll" ] &&
   { [ -e "$destination/audio-dll-created" ] || [ -L "$destination/audio-dll-created" ]; }; then
    recorded_game=""
    if [ -f "$destination/audio-dll-created" ] && [ ! -L "$destination/audio-dll-created" ]; then
        IFS= read -r recorded_game < "$destination/audio-dll-created" || [ -n "$recorded_game" ] || true
    fi
    if [ "$recorded_game" != "$game" ]; then
        echo "An earlier audio installation record belongs to an unknown game folder; review it before copying a new DLL." >&2
        exit 1
    fi
fi
for file in doaxvv-fix.exe launch.bat; do
    case "$file" in
        doaxvv-fix.exe) source_file="$project/build/$file" ;;
        launch.bat) source_file="$project/$file" ;;
    esac
    if [ -e "$destination/$file" ] && ! cmp -s "$source_file" "$destination/$file"; then
        echo "A different $file already exists in $destination; refusing to replace it." >&2
        exit 1
    fi
done

current_path="$("$plistbuddy" -c 'Print ":Program Name and Path"' "$plist")"
if [ "$current_path" = "/DOAXVVFix/launch.bat" ] && [ ! -f "$old_path_file" ]; then
    echo "The wrapper already points at the fix, but its original path is not recorded." >&2
    exit 1
fi
if [ "$current_path" != "/DOAXVVFix/launch.bat" ] && [ -e "$old_path_file" ]; then
    echo "An earlier installation record exists but the wrapper points elsewhere; not changing it." >&2
    exit 1
fi

mkdir -p "$destination"
if [ ! -f "$old_path_file" ]; then
    printf '%s\n' "$current_path" > "$old_path_file"
fi
if [ "$audio_available" = true ] && [ ! -e "$game/mfplat.dll" ]; then
    cp -n "$wine_dll" "$game/mfplat.dll"
    cmp -s "$wine_dll" "$game/mfplat.dll" || { echo "DLL verification failed." >&2; exit 1; }
    printf '%s\n' "$game" > "$destination/audio-dll-created"
fi
if [ ! -e "$destination/doaxvv-fix.exe" ]; then
    cp -n "$project/build/doaxvv-fix.exe" "$destination/doaxvv-fix.exe"
fi
if [ ! -e "$destination/launch.bat" ]; then
    cp -n "$project/launch.bat" "$destination/launch.bat"
fi
if [ "$audio_available" = false ]; then
    printf '[%s] %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "WARNING: Wine's 64-bit mfplat.dll was not found or accessible. No DLL was copied; audio may not work. The memory workaround can still run." | tee -a "$destination/last-run.log"
fi
"$plistbuddy" -c 'Set ":Program Name and Path" /DOAXVVFix/launch.bat' "$plist"
if [ "$("$plistbuddy" -c 'Print ":Program Name and Path"' "$plist")" != "/DOAXVVFix/launch.bat" ]; then
    echo "Could not verify the wrapper launch setting." >&2
    exit 1
fi
echo "Setup complete. Close any running game and wrapper, then start this Sikarugir wrapper."
