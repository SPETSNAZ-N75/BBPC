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
in BBPC-Config > Settings > Diagnostics , Add ``` LANTERN_TWIN_EVICT=1 ``` to Extra Variables  
this will prevent a crash when vram is full.

**No game files are included.** You need your own legal copy of Bloodborne, dumped from your own PS4.

## Install

1. Download the appropriate archive from [BBPC Releases](https://github.com/SPETSNAZ-N75/BBPC/releases) and extract it.
2. Run `BBPC-Config` and select your game folder (the one with `eboot.bin`).
3. Press **Play**. Later starts can skip the window: `./BBPC` starts the game with the same settings , and `./lantern.sh /path/to/CUSA03173` starts it from a terminal.  
NOTE: you may need to login or Disable Online play from BBPC-Config for `./BBPC` to work.

### Build from source

Both Linux binaries are built by one script. It needs the .NET 8 SDK; NativeAOT also needs `clang` and `zlib1g-dev` (Ubuntu/Debian: `sudo apt install clang zlib1g-dev`).

```bash
cd launcher/windows
./BBPC-Config/publish-linux.sh /path/to/output 1.0.1
```

That folder then holds two self-contained executables:

- `BBPC-Config` — the configuration tool (the Avalonia launcher).
- `BBPC` — the windowless start: the Play button without the launcher window, using the settings `BBPC-Config` saved.

Copy both into the game folder (beside `lantern.sh` and `engine/`) and run `chmod +x BBPC-Config BBPC`, or give that folder as the third argument to the package build, which puts both into the Linux archive:

```bash
engine/packaging/linux/build.sh <version> <package-template> <folder with BBPC-Config and BBPC>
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
engine/packaging/linux/build.sh <version> <package-template> <folder with BBPC-Config and BBPC>
```

## Credits

BBPC is a modified version of upstream Bloodborne PC work. Its engine and launcher incorporate code and contributions from:

- [DarkIzuku/bloodborne_pc](https://github.com/DarkIzuku/bloodborne_pc), [bbport](https://github.com/deadinside28/bloodborne_pc), and [shadPS4](https://github.com/shadps4-emu/shadPS4).
- [droogie/bbhost](https://github.com/droogie/bbhost) for The Hunter's Dream online backend.
- AMD FidelityFX, NVIDIA DLSS, Intel XeSS, Dear ImGui, SDL_GameControllerDB, and the other third-party projects listed in `engine/licenses/`.

## License and upstream attribution

BBPC is a modified version based on **Lantern Engine by Awaken (https://github.com/Awakenchan/LanternEngine)**. It is not an official Lantern Engine release. The upstream project's `NOTICE` and its additional GPL-3.0 section 7 terms are retained and apply to the upstream portions of this source. In particular, the required attribution is preserved here, in the program's About page, and in `NOTICE`. See [LICENSE](LICENSE), [NOTICE](NOTICE), and `engine/licenses/` for the applicable terms of all included components.

Source: the engine is in [`engine/`](engine), the launcher in [`launcher/windows/`](launcher/windows), and the help site in [`faq/`](faq).
