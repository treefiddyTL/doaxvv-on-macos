# Developer notes: memory and audio investigation

These notes describe one local investigation of the 64-bit Johren build of
DOAX Venus Vacation running under Sikarugir/Wine on macOS [tested on a MBA M4 w/ 16gb ram]. The workaround is 
experimental; observations from this machine are not a guarantee for other
Wine builds, Macs, or game versions.

The investigated `DOAX_VV.exe` (version 83900) was 64,576,408 bytes, with SHA-256:

```text
f3c9ed4b5cf24c24b3b5b6977d39b889d0564eecc5eed7c3aba6e2945b73f6fb
```

The addresses below are from that build. The observed image base was
`0x140000000`; offsets are relative to the loaded image base. The executable
supports ASLR, so absolute addresses must not be assumed across runs.

## Memory failure

### Observations

1. The game repeatedly crashed during startup on a write at
   `DOAX_VV.exe + 0x2fa7b23`. The target was `0x1ac34280`.
2. The associated buffer descriptor contained a base of `0x1ac34200` and a
   size of `0x00a00000` (10 MiB). The faulting address was only `0x80` bytes
   past that base, but `VirtualQueryEx` reported it as `MEM_FREE`.
   This is evidence of a write to unallocated memory, not proof of a
   conventional buffer overrun. Why the descriptor contained that low address
   I could not figure it out.
3. Earlier in startup, the game's first large `VirtualAlloc` call, at
   `DOAX_VV.exe + 0xf4212`, requested:

   | Argument | Value |
   | --- | --- |
   | `lpAddress` / `RCX` | `0x150000000` |
   | `dwSize` / `RDX` | `0xd8400000` (about 3.38 GiB) |
   | `flAllocationType` / `R8` | `0x3000` (`MEM_RESERVE | MEM_COMMIT`) |
   | `flProtect` / `R9` | `4` (`PAGE_READWRITE`) |

   The call returned `NULL`; the immediately observed `GetLastError` was
   `487` (`ERROR_INVALID_ADDRESS`). A later allocation in the same routine
   succeeded. This is not evidence that the machine ran out of physical RAM.
4. The requested interval was `[0x150000000, 0x228400000)`. Wine's Windows
   `VirtualQueryEx` view reported relevant addresses as free, while macOS
   `vmmap` showed Wine loader code mapped at `0x200000000`, inside the
   requested interval. These observations strongly support a host address-space
   conflict. They do not prove the exact internal Wine failure mechanism.

### Experiments and workaround

First, a debugger changed only `RCX` at the allocation call to
`0x230000000`, after verifying the corresponding host interval was unmapped
for that run. The allocation succeeded, the initialization routine returned
success, and execution passed the original crash point. This was a diagnostic
experiment, not a portable fixed address.

A subsequent run set `RCX` to `NULL` at the same call. Wine chose
`0x21fff0000` in that run; the first allocation and the subsequent allocation
both succeeded, and the game and audio worked. The chosen address is an
observation, not a required or guaranteed address.

The current [runtime launcher](src/doaxvv-fix.c):

1. Resolves the game directory beside the launcher, from the Johren registry
   value, or from `config.ini`, in that order. It matches the running process
   to that game file before attaching and checks a code signature beginning at
   image offset `0xf41fe`.
2. Stops at `+0xf4212` and checks the expected address, size, allocation flags,
   protection, and `RBX`/`RCX` relationship. It changes `RCX` to zero only if
   those checks pass.
3. Stops immediately after the call at `+0xf4218` and checks that the return
   value in `RAX` is nonzero. It restores the temporary breakpoint bytes and
   detaches.

The debugger uses temporary in-memory breakpoints; it does not patch the
on-disk game executable. Its success message confirms the intercepted
allocation returned a nonzero pointer, not that every later allocation or
game subsystem succeeded. The launcher reports mismatched code or arguments
instead of deliberately applying the workaround to an unknown build.

This approach still has limits: attachment can race a fast startup, the
signature and constants may change after an update, and another debugger can
prevent attachment. Failure paths attempt to remove temporary breakpoints and
report cleanup problems; keep the launcher window open while it attaches.
Only a limited number of local launches were tested.

## Second failure - Audio

### Observations

After bypassing the memory crash, the game reported sound initialization
failure. The game log named `XAudio2_7.dll` and `XAPOFX1_5.dll` as not found
and also reported version-query errors. Both files existed in the prefix and
matched the sikarugir wrapper's built-in DLLs; the log text alone did not establish
which load or version query failed.

A separate 64-bit Windows probe, run in the same wrapper, found:

- `LoadLibrary` for `xaudio2_7.dll` failed with error `126`
  (`ERROR_MOD_NOT_FOUND`); `xapofx1_5.dll` loaded successfully.
- `mfplat.dll` and `mfreadwrite.dll` also failed to load. The wrapper's
  64-bit `xaudio2_7.dll` imports `mfplat.dll` and `mfreadwrite.dll`, and its
  `mfreadwrite.dll` imports `mfplat.dll`.
- The prefix had no 64-bit `system32/mfplat.dll`, although the wrapper
  contained a 64-bit Wine built-in `mfplat.dll`. Its global Wine override for
  `*mfplat` was `native`.
- With a temporary game-equivalent per-application `*mfplat=builtin` override
  but **no** DLL beside the probe, loading still failed. With the wrapper's
  built-in DLL beside the probe, `mfplat`, `mfreadwrite`, and `xaudio2_7`
  loaded; XAudio2 2.7 COM creation and initialization succeeded, and
  `GetDeviceCount` returned one device.

The separate probe did not create a mastering voice or play sound, and its
results are supporting evidence rather than a trace of the exact failure
inside the game. A game test with only the wrapper-wide built-in override
still had no audible audio. Adding the wrapper's built-in DLL beside the game
fixed the audio; the final one-click test also worked with a
game-specific override and the global setting restored to `native`.

### Current audio setup

[setup.sh](setup.sh) copies the wrapper's own 64-bit Wine built-in
`mfplat.dll` beside `DOAX_VV.exe`, refusing to overwrite a different existing
file. If the Wine DLL is unavailable, setup logs a warning and continues
without copying it. The launcher still sets or accepts this game-specific Wine
registry value:

```text
HKCU\Software\Wine\AppDefaults\DOAX_VV.exe\DllOverrides
  *mfplat = builtin
```

The launcher refuses conflicting game-specific `mfplat` overrides. It does
not change the global override or renderer. At launch it checks that a
game-local `mfplat.dll` exists; if the check fails, it logs a warning and
continues with the memory workaround. It does not reverify the file's contents.
The game launcher or an update might remove the file.

## Where to start after an update

- Record the game build/hash and Wine/Sikarugir version. Do not assume the old
  offsets or allocation arguments are the same due to paging.
- If the signature fails, trace the large fixed-address allocation and its
  return value again; check the intended semantics before changing the
  signature or setting `RCX` to zero. A nonzero first result alone does not
  prove complete startup or gameplay works.
- If audio fails, check the per-game override and local DLL, then test DLL
  loading and XAudio2 initialization separately. A device count alone does not
  prove audible output.
- The launcher's latest messages are in `drive_c/DOAXVVFix/last-run.log`.
  Review diagnostic logs for account data or authentication arguments before
  sharing them. Avoid unrestricted Wine virtual-memory traces: one such trace
  during this investigation grew to multiple gigabytes and crashed the pc.

## Creating a release

After the workflow change is on `main`, push a new tag on the commit to release:

```sh
git tag -a beta-0.2 -m "Beta 0.2"
git push origin beta-0.2
```

The workflow builds and publishes each new `beta-*` tag as a prerelease.
Use a `release-*` tag, such as `release-1.0`, for a stable release. Pushes to
`main` and pull requests build snapshot artifacts but do not publish releases.
Do not move or reuse release tags; create a new tag for each release.

