# some things poorly added, will remove later.
# BBPC

BBPC is a modified fork of Lantern Engine, It strips most of the features lower end hardware don't need. 


## hardware used for testing: 
CPU: Intel i5 6400  
RAM: 8GB DDR3  
GPU: Nvidia GTX 1050 ti 4GB  
OS : Arch Linux   
GPU Driver: Nvidia DKMS 580.XX  
game settings:   
Motion Blur: on/off  
Dof: off  
AO: On ( games default)  
AA: off  
results are 24 ~ 55 performance may vary,  average fps with a 2 hour playtime: 47 fps  

## NOTE FOR 4GB Vram users 
in ConfigTool > Settings > Diagnostics , Add ``` LANTERN_TWIN_EVICT=1 ``` to Extra Variables  
this will prevent a crash when vram is full. or enable Evict unused Vram from Engine Switches

**No game files are included.** You need your own legal copy of Bloodborne, dumped from your own PS4.

## Install

1. Download the appropriate archive from [BBPC Releases](https://github.com/SPETSNAZ-N75/BBPC/releases) and extract it.
2. Run `ConfigTool` and select your game folder (the one with `eboot.bin`).
3. Press **Play**. Later starts can skip the window: `./BBPC` starts the game with the same settings.
NOTE: you may need to login or Disable Online play from ConfigTool for `./BBPC` to work.

### Build from source

Both Linux binaries are built by one script. It needs the .NET 8 SDK; NativeAOT also needs `clang` and `zlib1g-dev` (Ubuntu/Debian: `sudo apt install clang zlib1g-dev`).

```bash
cd bbpc
./ConfigTool/publish-linux.sh /path/to/output 1.0.1
```

That folder then holds two self-contained executables:

- `ConfigTool` — the configuration tool (the Avalonia launcher).
- `BBPC` — the windowless start: the Play button without the launcher window, using the settings `ConfigTool` saved.

Copy both into the game folder (beside `engine/`) and run `chmod +x ConfigTool BBPC`, or give that folder as the third argument to the package build, which puts both into the Linux archive:

```bash
engine/packaging/linux/build.sh <version> <package-template> <folder with ConfigTool and BBPC>
```

The publish script first copies the launcher's shared sources to `~/bbpc-config-build`; set `BBPC_CONFIG_TREE` to keep them elsewhere.

## Engine

The engine is the C/C++ Vulkan renderer and runtime in [`engine/`](engine). It needs clang (the build script selects it), CMake, Ninja, `pkg-config` with the Vulkan and SDL3 development files, and the Rust stable toolchain (`cargo`, used for the instruction scanner). On Ubuntu 24.04, `engine/packaging/linux/setup-ubuntu.sh` installs that environment:

```bash
sudo engine/packaging/linux/setup-ubuntu.sh
```

Build it from the `engine/` folder:

```bash
cd engine
./build.sh
```

The script configures the renderer in `engine/out/gpu/`, builds it together with the asset helpers, and writes the result to `engine/out/` (`bb-probe`, `bb-start`, `bb-gpu-capabilities`, `libbbgpu.so` in `out/gpu/`, and the generated assets). For quicker iteration, `BB_GATE=fast ./build.sh` disables LTO and PGO; `BB_JOBS=N ./build.sh` limits parallel jobs on low-memory machines.

Run the build from the checkout against your own game folder:

```bash
BB_GAME_DIR=/path/to/CUSA03173 ./run.sh
```

To build the Linux release archive (engine plus the launcher built above), use:

```bash
engine/packaging/linux/build.sh <version> <package-template> <folder with ConfigTool and BBPC>
```

### Versioning engine builds

An engine build has two names. The release version is the first argument to
`engine/packaging/linux/build.sh`; it becomes the archive name and the `version` in `package.json`.
The engine build id is `Updater.EngineId` in [`bbpc/Core/Updater.cs`](bbpc/Core/Updater.cs): bump it
whenever the engine changes, and leave it unchanged for a launcher-only release. The package script
writes that id to `package.json` as `engine`; the launcher compares it with its own `EngineId` and
replaces the whole package when they differ. If the launcher source is not beside the engine, set
`BB_ENGINE_ID=<id>` for the package build instead.

The engine build script also stamps the GPU library with `BB_BUILD_COMMIT`: the short git hash, with
`+changes` appended for a dirty tree.

## After Build linux

If you assemble the release by hand instead of using the packaging script, copy these files into
a new folder (`linux_x86_64/` below). Adjust `build/` if you published the launcher elsewhere.

```bash
release=linux_x86_64
mkdir -p "$release/engine/out/gpu"

# Launcher: both executables and the native libraries they load.
cp build/ConfigTool build/BBPC build/libHarfBuzzSharp.so build/libSkiaSharp.so "$release/"

# Engine programs and libraries. bb-engine-assets and bb-shader-lab are optional if built.
install -m755 engine/packaging/linux/bb-start "$release/engine/out/bb-start"
install -m755 engine/out/bb-probe engine/out/bb-gpu-capabilities engine/out/bb-isa-scan "$release/engine/out/"
for f in bb-engine-assets bb-shader-lab; do
    [ ! -f "engine/out/$f" ] || install -m755 "engine/out/$f" "$release/engine/out/"
done
install -m644 engine/out/gpu-cache*.id "$release/engine/out/"
install -m755 engine/out/gpu/libbbgpu.so "$release/engine/out/gpu/libbbgpu.so"
install -m755 "$(readlink -f "$(pkg-config --variable=libdir sdl3)/libSDL3.so.0")" "$release/engine/out/gpu/libSDL3.so.0"

# Engine runtime files.
cp engine/run.sh "$release/engine/"
cp -r engine/scripts engine/patches engine/data engine/licenses "$release/engine/"

# Launcher files, settings, docs and licences.
cp engine/packaging/linux/lantern.sh "$release/"
cp engine/packaging/linux/README-linux.txt "$release/README.txt"
cp BBPC.ini "$release/"
cp LICENSE NOTICE "$release/"

chmod 755 "$release/ConfigTool" "$release/BBPC" "$release/lantern.sh" \
    "$release/engine/run.sh" "$release/engine/out/bb-"* "$release/engine/out/gpu/"*.so*
find "$release" -type d -exec chmod 755 {} +
```

The folder must look like this (the engine is a subfolder so `lantern.sh` finds `engine/out`):

```text
linux_x86_64/
  ConfigTool
  BBPC
  libHarfBuzzSharp.so
  libSkiaSharp.so
  BBPC.ini
  lantern.sh
  README.txt
  LICENSE
  NOTICE
  engine/
    run.sh
    scripts/  patches/  data/  licenses/
    out/
      bb-start  bb-probe  bb-gpu-capabilities  bb-isa-scan
      bb-engine-assets  bb-shader-lab  gpu-cache*.id
      gpu/libbbgpu.so  gpu/libSDL3.so.0
```

Do not copy `engine/out/boot*.bin`, `eboot.elf`, other generated `*.json`, `user/`, `logs/`,
`mods/` or `engine-assets/`: those are generated from the player's game dump or belong to the player.
Use a clean default `BBPC.ini` for the release, without your personal bindings or `menu_pos`.

## PGO usage

The engine supports profile-guided optimization: an instrumented build records which code paths
a real game session runs, and the final build optimizes exactly those paths hardest (together
with LTO, which stays on). Everything is driven by `engine/build.sh`; the profiles live in
`engine/pgo/` and are not committed.

1. **Build the instrumented engine** (from `engine/`):

   ```bash
   BB_PGO=generate ./build.sh
   ```

   The build prints `GPU library: PGO generate`. This binary is noticeably slower; it is only
   for collecting the profile.

2. **Play the game normally.** Start it as usual against your game folder:

   ```bash
   BB_GAME_DIR=/path/to/CUSA03173 ./run.sh
   ```

   The engine writes raw profiles into `engine/pgo/` on its own: a background thread dumps the
   counters every 30 seconds (`PGO: profile written` in the log). Play the areas you care
   about — 10–30 minutes covering the places where the frame rate matters (the Hunter's Dream,
   Central Yharnam, a boss or two, menus) gives a good profile. Run it more than once for a
   more representative one; more profile files are simply merged later.

3. **Merge and build the optimized engine.** `./build.sh` (with no `BB_PGO`) detects the
   profiles, merges the raw files into `pgo/default.profdata` with `llvm-profdata`, and builds
   with `PGO use`. Do it explicitly instead if you like:

   ```bash
   ./build.sh            # auto: merges pgo/*.profraw and builds with the profile
   BB_PGO=use ./build.sh # force the profiled build
   ```

   `llvm-profdata` must be in `PATH` (the Ubuntu setup script links it; MSYS2 CLANG64 ships
   it). The build prints `PGO: merged N raw profile(s)` and `GPU library: PGO use`. Keep LTO
   on (the default) — PGO and LTO compound.

4. **Verify.** Compare against the non-PGO build with your usual route and logs. A safe
   expectation is a few percent of mean frame time; the hot loop is the renderer itself, so
   gains are largest where the GPU library dominates.

Notes:

- `BB_GATE=fast ./build.sh` skips PGO and LTO entirely for quick iteration builds.
- After changing the renderer heavily, regenerate: delete `engine/pgo/`, then repeat steps
  1–3. A stale profile is safe (functions that changed compile without profile data and just
  warn less), but no longer describes what runs.
- GCC builds use `pgo/*.gcda` files directly (partial training), clang builds use the merged
  `pgo/default.profdata`; both are handled by the same `BB_PGO` switch.

## Credits

BBPC is a modified version of upstream Bloodborne PC work. Its engine and launcher incorporate code and contributions from:

- [DarkIzuku/bloodborne_pc](https://github.com/DarkIzuku/bloodborne_pc), [bbport](https://github.com/deadinside28/bloodborne_pc), and [shadPS4](https://github.com/shadps4-emu/shadPS4).
- [droogie/bbhost](https://github.com/droogie/bbhost) for The Hunter's Dream online backend.
- Dear ImGui, SDL_GameControllerDB, and the other third-party projects listed in `engine/licenses/`.

## License and upstream attribution

BBPC is a modified version based on **Lantern Engine by Awaken (https://github.com/Awakenchan/LanternEngine)**. It is not an official Lantern Engine release. The upstream project's `NOTICE` and its additional GPL-3.0 section 7 terms are retained and apply to the upstream portions of this source. In particular, the required attribution is preserved here, in the program's About page, and in `NOTICE`. See [LICENSE](LICENSE), [NOTICE](NOTICE), and `engine/licenses/` for the applicable terms of all included components.

Source: the engine is in [`engine/`](engine), the launcher in [`bbpc/`](bbpc), and the help site in [`faq/`](faq).
