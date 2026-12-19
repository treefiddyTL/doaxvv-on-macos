# DOAXVV running on MacOS (w/ Sikarugir wrappers) - Experimental memory fix

[![Build and release beta](https://github.com/treefiddyTL/doaxvv-on-macos/actions/workflows/release.yml/badge.svg)](https://github.com/treefiddyTL/doaxvv-on-macos/actions/workflows/release.yml)

This is an experimental fix for the Johren version of DOAX Venus Vacation (the gacha - not to be confused with PRISM) in a
64-bit Sikarugir Wine wrapper (this will probably work in whisky or CrossOver). It was developed against game build (8.3.9 - happy xmas!) and has not yet been tested with other builds as the game updates weekly. This does not modify the game's binaries.

One of my favorite gacha that i've always wanted to have on my daily laptop and probably you aswell...

## Tested setup

- MacBook Air M4, 16 GB RAM, macOS Tahoe 26
- DOAXVV build 8.3.9 and Johren launcher
- Sikarugir 1.0.21, Wine 11.0, DXMT and Msync enabled

DMM, Steam versions of doaxvv not tested yet
Whisky, and CrossOver versions have not been tested but may work.

## Install

1. Install Johren and DOAXVV in your Sikarugir wrapper.
2. Once the error appears (see image), close the game and wrapper.
3. Download and extract this repo's release, then run a terminal in the folder:

   ```sh
   cd /your/downloaded/patch
   chmod +x setup.sh
   szh setup.sh "/path/to/your-wrapper.app" "/path/to/doaxvv/app"
   ```
   The first path is your sikarugir's wrapper's application name.
   The second path is the folder containing `DOAX_VV.exe`.
4. Open the wrapper, then launch the game through Johren. Keep the fix window
   open until it reports that the memory workaround succeeded.

If Wine's `mfplat.dll` is unavailable, setup warns you and continues, but audio
may not work.

## Uninstall

Close the game and wrapper, then run:

```sh
zsh uninstall.sh "/path/to/your-wrapper.app" "/path/to/doaxvv/app"
```

The uninstaller restores the saved wrapper path when appropriate. It preserves
the game-specific Wine audio override and any DLL it cannot safely verify.

## Build from source

Install `make` and the x86-64 MinGW-w64 compiler (on macOS with Homebrew:
`brew install mingw-w64 make`), then run:

```sh
make
```

The executable is created at `build/doaxvv-fix.exe`.

## Troubleshooting

- The latest launcher messages are in `drive_c/DOAXVVFix/last-run.log`.
- If the game version is unsupported, the workaround needs updating.
- If the launcher cannot find the game, create `config.ini` beside
  `doaxvv-fix.exe` (normally in `drive_c/DOAXVVFix`):

  ```ini
  address="C:/path/to/game/app"
  ```

For investigation details, see [developers.md](developers.md) in the
source repository.
