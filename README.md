# BBPC

BBPC is a modified Bloodborne PC project for Windows and Linux, based on the upstream engine and launcher code. It runs your own legal copy of Bloodborne (CUSA03173, update 1.09); the game's code runs natively on your CPU and its graphics are translated to Vulkan.

**No game files are included.** You need your own legal copy of Bloodborne, dumped from your own PS4.

**Help:** [BBPC Help & FAQ](https://spetsnaz-n75.github.io/BBPC/). Bug reports and project discussion: [GitHub Issues](https://github.com/SPETSNAZ-N75/BBPC/issues).

## Install

1. Download the appropriate archive from [BBPC Releases](https://github.com/SPETSNAZ-N75/BBPC/releases) and extract it.
2. Run `BBPC-Config.exe` on Windows or `BBPC-Config` on Linux; select your game folder (the one with `eboot.bin`).
3. Press **Play**. From a Linux terminal, the game can also be started with `./lantern.sh /path/to/CUSA03173`.

## Credits

BBPC is a modified version of upstream Bloodborne PC work. Its engine and launcher incorporate code and contributions from:

- [DarkIzuku/bloodborne_pc](https://github.com/DarkIzuku/bloodborne_pc), [bbport](https://github.com/deadinside28/bloodborne_pc), and [shadPS4](https://github.com/shadps4-emu/shadPS4).
- [droogie/bbhost](https://github.com/droogie/bbhost) for The Hunter's Dream online backend.
- AMD FidelityFX, NVIDIA DLSS, Intel XeSS, Dear ImGui, SDL_GameControllerDB, and the other third-party projects listed in `engine/licenses/`.

## License and upstream attribution

BBPC is a modified version based on **Lantern Engine by Awaken (https://github.com/Awakenchan/LanternEngine)**. It is not an official Lantern Engine release. The upstream project's `NOTICE` and its additional GPL-3.0 section 7 terms are retained and apply to the upstream portions of this source. In particular, the required attribution is preserved here, in the program's About page, and in `NOTICE`. See [LICENSE](LICENSE), [NOTICE](NOTICE), and `engine/licenses/` for the applicable terms of all included components.

Source: the engine is in [`engine/`](engine), the launcher in [`launcher/windows/`](launcher/windows), and the help site in [`faq/`](faq).
