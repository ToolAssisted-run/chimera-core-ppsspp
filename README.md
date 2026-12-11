# chimera-core-ppsspp

**PPSSPP as a Chimera waterbox core** - the [PPSSPP](https://github.com/hrydgard/ppsspp)
Sony PSP emulator, compiled into miniBox's deterministic sandbox and packaged as a
Chimera core (`core.wbx` + `waterbox.config`), the same shape as
[chimera-core-quickernes](https://github.com/ToolAssisted-run/chimera-core-quickernes) and
[chimera-core-neshawk](https://github.com/ToolAssisted-run/chimera-core-neshawk).

Status: **working**. The sandboxed core boots PSP programs, runs deterministically
(native build == sandbox == per-frame savestate round-trip == rewind, on every
digest: video, audio, RAM, VRAM, scratchpad), passes the frontend gate inside
Chimera itself, embeds its assets (vfpu tables, fonts, PPGe atlas), keeps
savedata on an in-guest memory stick exported through the persistent-data
channel - and a project can put save data and DLC on that stick before the
machine starts (the Save data and DLC slots, each a zip) - and packages as
`build/Cores/ppsspp.chimeraCore`. It runs PPSSPP's x86 JIT by default (the
`cpuCore` setting), builds FFmpeg for the video a game plays, and declares the
analog stick and the machine's settings. History and details:
[`docs/PLAN.md`](docs/PLAN.md).

## Credits & provenance

All emulation comes from **PPSSPP**, by Henrik Rydgård and contributors, GPL-2.0-or-later,
vendored unmodified as the submodule [`extern/ppsspp`](extern/ppsspp) (pinned to a release
tag). The integration layer is this repository's own work under the **MIT License**, with
two GPL-2.0-or-later exceptions: [`patches/`](patches) (modified PPSSPP source) and
[`waterbox/psp-driver.cpp`](waterbox/psp-driver.cpp) (adapted from PPSSPP's headless and
libretro hosts). Built artifacts - `core.wbx` and the core package - combine this code
with PPSSPP and the libraries PPSSPP carries, one of which, its ad hoc play client
aemu_postoffice, is GPL-3.0-only; so they are distributed under the GPL-3.0 (version 3
only). MIT and PPSSPP's GPL-2.0-or-later permit that combination. See [`LICENSE`](LICENSE);
every part in the package, with its licence, is listed in
[`waterbox/package-licenses.json`](waterbox/package-licenses.json). Earlier integration
attempts this work draws on:

- the native (non-waterboxed) BizHawk port and its C# interface
  (TASEmulators/BizHawk @ 09029d8d, `ExternalCoreProjects/ppsspp`),
- the first waterbox attempt (SergioMartin86/BizHawk branch `ppsspp_wbx`,
  `waterbox/ppsspp`, guest built from TASEmulators/ppsspp branch `wbx`),
- headlessPPSSPP (SergioMartin86/headlessPPSSPP).

## Layout

| Path | Contents |
|---|---|
| `extern/ppsspp` | upstream PPSSPP, pinned, unmodified |
| `patches/` | the (small) patch series applied onto the submodule at build time |
| `waterbox/` | the integration layer: driver, guest ABI adapter, the source set, gate |
| `docs/` | the porting plan and design notes |

## Using it in Chimera

Chimera ships no cores and downloads none. Download `ppsspp-<version>.chimeraCore`
from this repository's
[Releases](https://github.com/ToolAssisted-run/chimera-core-ppsspp/releases) page,
or build it, and put it in Chimera's `Cores` folder: the one beside Chimera's program, or the folder chosen in Tools > Core Manager... > Change folder...
Tools > Core Manager... lists it. The same file works on Linux and on Windows.

**Movies made before PPSSPP v2.0 desync.** This core now builds PPSSPP v2.0, whose
timing differs from the version it built before: a movie made with an earlier package
does not play back the same (the sound parts within two seconds in every game measured,
the picture within three seconds in four of six). The last package on the previous
PPSSPP version is the release
[nightly-2026-12-03](https://github.com/ToolAssisted-run/chimera-core-ppsspp/releases/tag/nightly-2026-12-03)
(from commit c1358e3e). It stays downloadable: use it to play or finish an older movie.

## Building

```sh
# the native reference: the curated source set + driver, built for the host
meson setup build/meson-native -Dminibox_dir=<miniBox> && ninja -C build/meson-native

# the guest: the same sources through miniBox's C++ toolchain, into core.wbx
sh waterbox/setup-guest.sh -m <miniBox> && ninja -C build/meson-guest core.wbx

./waterbox/build-package.sh -r <chimera checkout>   # -> <chimera>/build/Cores/ppsspp.chimeraCore
```

One `meson.build` describes both: a cross configure IS the guest, a native one
is the reference. Which upstream sources they compile is answered in one place,
`waterbox/sources.sh`.

`<miniBox>` is the Chimera checkout's `extern/chimera-common-minibox`. The C++
guest toolchain comes from building it with
`meson setup build/meson-cpp -Dguest_cpp=true && ninja -C build/meson-cpp`.

The full instructions are in [docs/BUILDING.md](docs/BUILDING.md); an AI coding
agent working here starts at [AGENTS.md](AGENTS.md).
