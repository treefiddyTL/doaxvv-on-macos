# DOAXVV running on MacOS (w/ Sikarugir wrappers) - Experimental memory fix

[![Build and release beta](https://github.com/treefiddyTL/doaxvv-on-macos/actions/workflows/release.yml/badge.svg)](https://github.com/treefiddyTL/doaxvv-on-macos/actions/workflows/release.yml)

Copilot used for CI/CD pipeline, software hand diagnosed by yours truly team.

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

For users geoblocked looking to download the game/johren installer may I suggest using a vpn (firefox's built-in is free) to go to johren's doaxvv website, create a singapore located account, and download the launcher, after downloading the launcher it will not require you to run a vpn anymore afterwards.

1. Install Johren and DOAXVV in your Sikarugir wrapper.
2. Once the error appears (see image), close the game and wrapper.
3. Download and extract this repo's release, then run a terminal in the folder:

   ```sh
   cd /your/downloaded/patch
   chmod +x setup.sh
   zsh setup.sh "/path/to/your-wrapper.app" "/path/to/doaxvv/app"
   ```
   The first path is your sikarugir's wrapper's application name.
   The second path is the folder containing `DOAX_VV.exe`.
4. Open the wrapper, then launch the game through Johren. Keep the fix window
   open until it reports that the memory workaround succeeded.

If Wine's `mfplat.dll` is unavailable, setup warns you and continues, but audio
may not work.

Note:
Sometimes the johren launcher gives trouble downloading the doaxvv game launcher due to some error on the johren launcher side, we might address in future releases once we test out this beta fix itself enough.

A simple bypass for this problem is to use a windows computer to download the doaxvv launcher (sized about 31mb) in a different instance, and copy it's contents to the new location. Unfortunately I cannot offer the launcher as it's copyrighted binaries and it gets updated every release (about once a week).

 Check this registry key if you need to replace the installation location:
 ```
 HKEY_CURRENT_USER\Software\KT\DOAX_VV_GLOBAL_JOHREN\Install\InstallInfo 
 ```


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
- Each release includes a `config.ini` beside `doaxvv-fix.exe`. Setup creates
  the installed `config.ini` with the game path you supplied. The launcher
  checks its normal locations first and uses this file only as a last resort bypass.
  If none of those locations contain the game, edit its `address=` value as an example:

  ```ini
  address="C:/path/to/game/app"
  ```

For investigation details, see [developers.md](developers.md) in the
source repository.
