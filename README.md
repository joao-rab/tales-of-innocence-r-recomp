# Tales of Innocence R · Project Nativ Kit

> **AI disclosure** — This kit was developed with the help of artificial intelligence (AI).

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support%20me-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/joaorab)

Build a native PC version of *Tales of Innocence R* from your own PS Vita copy using [Project Nativ](https://github.com/TheLostPantheon/nativ). This kit targets **Japanese version 1.00 (`PCSG00009`)** and applies the 60 FPS patch automatically for exploration and battles. Some menus and movies keep their original timing.

**120 FPS (experimental):** choose 60 or 120 FPS in *Settings > Display*; the change applies while the game runs. A monitor shows at most its own refresh rate, and some cut-in animations still move at 30 FPS. If something feels wrong at 120, switch back to 60 FPS.

[Windows setup](#windows-setup) · [Translations](#translations) · [Linux setup](#linux-x86-64-experimental) · [Controls](#controls-and-textures) · [Cheats](#cheats) · [DLC](#dlc-experimental) · [Saves](#importing-a-vita3k-save) · [Credits](#credits)

![Windows setup for Tales of Innocence R with file selectors, a language menu and a build log](docs/images/setup.png)

## RecompLauncher

In RecompLauncher, run **Easy Setup** and select your extracted Japanese 1.00 game folder (`PCSG00009`), Project Nativ v0.1.6 and your Vita 3.74 firmware PUP. The license is optional. If your copy still has `sce_pfs`, setup uses its `sce_sys/package/work.bin`. Select the matching `work.bin` or `.rif` only if that file is missing or if executables in your copy still require a license. A fully decrypted copy can skip that field.

Easy Setup builds the game locally. It keeps a private copy of the input for updates, and the installed game, saves, settings, textures, cheats and logs live under `recompdata/game/`. Build progress appears in the launcher, and the latest build log is in `logs/prepare.log` inside that game folder.

For standalone setup, open `TalesOfInnocenceR-Setup.exe` directly or use the Linux instructions below.

## Requirements

| Item | What you need |
| --- | --- |
| Windows | Windows 10 or 11 x64 and a Vulkan-capable GPU with current drivers |
| Project Nativ | The complete **v0.1.6 Windows package** from [Project Nativ releases](https://github.com/TheLostPantheon/nativ/releases). Extract it before starting. |
| Game | Your own `PCSG00009` folder with `eboot.bin`, `sce_sys` and the game data |
| License | The matching `work.bin` or `.rif` for your game. A fully decrypted copy may not need a license file. |
| Firmware | Your PS Vita firmware 3.74 update file (`.PUP`) |
| Build resources | 16 GB of RAM recommended. Allow at least 8 GB of free space for the build, plus space for your source files and tools. |

**Windows users do not need to install Python or a compiler separately.** The complete Windows distribution of Project Nativ includes Python, the required Python packages and LLVM-MinGW. Keep its `python` and `toolchain` folders intact. You do not need Vita3K to run the game.

## Windows setup

1. Download the **windows-x64** ZIP from this project's Releases page. Extract the entire archive and keep `TalesOfInnocenceR-Setup.exe` beside the `kit` folder. If you downloaded source code, [build the setup window first](#building-the-windows-setup-from-source).
2. Open **`TalesOfInnocenceR-Setup.exe`**. Use the top-right menu to choose English, Brazilian Portuguese, Spanish, French, German, Italian or Japanese. This changes the installer language only.
3. Check the five fields below. Use **Browse** to change a path.
4. Click **Install**. The seven segments track progress and **Build log** shows the output. When setup finishes, click **Play**. You can launch `TalesOfInnocenceR.exe` directly from the install folder afterward.

| Setup field | What to select |
| --- | --- |
| **Project Nativ** | The folder containing `Project Nativ.exe` |
| **Game folder** | The `PCSG00009` folder itself |
| **License** | Your matching `work.bin` or `.rif` file |
| **Firmware** | The Vita update file, usually named `PSP2UPDAT.PUP` or `PSVUPDAT.PUP` |
| **Install folder** | A separate, writable folder for the finished game. Start with an empty folder. |

**Where is `work.bin`?** It is usually inside the game folder under `sce_sys\package`. For this title, look for the following path.

```text
PCSG00009\sce_sys\package\work.bin
```

You can leave the License field empty when that file is there. A copy that contains `sce_pfs` still needs the license to build, even when an English translation has replaced some files. Playing the finished game does not need it.

**Keep build files for faster rebuilds** retains `_build` and links `fs\app0` to its game data. If you enable this option, keep `_build` in place. Otherwise, setup moves the data into the install folder and removes the temporary build after success. Back up your saves before reinstalling.

## Translations

**The kit supports the [Life Bottle Productions English translation](https://github.com/lifebottle/Tales-of-Innocence-R)** for the Japanese release. The tested translated copy built successfully on Windows with the 60 FPS patch. Setup recognizes the verified combination of `eboot.bin`, `toidata_release.l7c` and the original PFS metadata. Other translation revisions may have different file hashes and are unverified.

The translation is optional and must be obtained separately. Follow the translation project's instructions for your exact game region and version. When switching between an original and translated copy, use a **fresh install folder** to avoid reusing cached game files.

## Linux x86-64 (experimental)

Use the ready-to-run `TalesOfInnocenceR-vX.Y.Z-linux-x64.AppImage` installer from [GitHub Releases](https://github.com/joao-rab/tales-of-innocence-r-recomp/releases) when it is available for your release. Open a terminal in the download folder and replace `vX.Y.Z` with the version in the filename.

```bash
chmod +x ./TalesOfInnocenceR-vX.Y.Z-linux-x64.AppImage
./TalesOfInnocenceR-vX.Y.Z-linux-x64.AppImage
```

The installer prompts for the Project Nativ, game, firmware, license and destination paths, then compiles the game locally. If FUSE is unavailable, add `--appimage-extract-and-run` after the AppImage filename. For the `.tar.gz` package, extract it and run the installer from that folder.

```bash
bash Install.sh
```

If you downloaded Project Nativ as an AppImage, [extract it first](LINUX.md#extracting-the-project-nativ-appimage) and select the extracted Project Nativ folder during setup. Linux requires Bash, Python 3.11 or newer, Project Nativ v0.1.6 and a Linux build toolchain. The script can use Nativ's Python environment or install its Python dependencies in a private virtual environment using `venv` and `pip`. It supports Nativ's Linux toolchain or a system compiler with SDL3, FFmpeg and zlib development files.

See [LINUX.md](LINUX.md) for dependency checks, toolchain setup and unattended builds. Native Linux compilation and gameplay still need testing.

## Controls and textures

Open **F1 → Display → Menu language** to switch the pause menu and top menu bar immediately. Choose Brazilian Portuguese, English, Spanish, French, German, Italian or Japanese. The menu remembers your choice in `settings.ini`. This setting applies only to the Recomp menu. The installer language and the optional Life Bottle game translation are configured separately.

Open **Shortcuts** in the pause menu to remap keyboard and controller shortcuts. Select a binding and press a key or button. For two-button shortcuts, hold the first button while pressing the second. Press Esc to cancel, or use **Clear binding** and **Reset shortcuts** to manage bindings. The controller's Guide button opens the pause menu.

| Default input | Action |
| --- | --- |
| **F1** or **Back + Start** | Open the pause menu |
| **Tab** | Toggle fast-forward |
| **Backspace** | Vita Select |
| **F2** | Cycle between hidden, FPS only and full statistics |
| **F3** | Change internal resolution |
| **F4** | Toggle FSR when experimental FSR 3.1 is selected |
| **F5** | Mark the session log |
| **F7** | Toggle the camera lamp |
| **F8** | Toggle raw mouse look |
| **F9** | Reload custom textures |
| **F12** | Capture a frame |
| **R3** | Recenter the gyro |

Set the fast-forward speed in **Performance → Fast-forward speed**. It defaults to 200% and supports 110% to 300%. Audio keeps its pitch.

To use a Vita3K-compatible texture pack, place the textures in `textures/import/PCSG00009/` inside the install folder. Open **F1 → Display → Custom textures** and enable it. Use **Export textures** to save dumps to `textures/export/PCSG00009/`.

The 60 FPS patch includes corrections for movement, battle timing, encounters, cameras and transitions. When testing a new translation revision, check text rendering, save and load, and transitions into battle.

The pause menu header shows the kit version. **Help** links to this project's GitHub page.

## Cheats

The Recomp has partial support for VitaCheat `.psv` files for JP 1.00. Put your file at `cheats/PCSG00009.psv` in the install folder. You can start with the [community VitaCheat table](https://github.com/r0ah/vitacheat/blob/master/db/PCSG00009.psv) or write your own entries. Open **Cheats** in the pause menu and use **Reload cheats** after editing or replacing the file.

Check an entry to apply it while playing. Every entry starts off when the file loads or reloads. The Recomp supports direct writes (`$0000`, `$0100`, `$0200`) and repeated writes (`$4001`, `$4101`, `$4201`) of 8, 16 or 32 bits. Every write must fit inside the game's writable data segment. The menu shows why an entry is unavailable, including when it uses an unsupported instruction such as a conditional or memory copy, or an address outside that segment. With the community table, 20 of its 33 entries are available. The addresses were checked against the Life Bottle translated executable.

Turning off an entry stops further writes. Values already changed stay changed and can be reflected in your save.

## DLC (experimental)

This method is experimental and has not been tested with a real DLC package. Use an already decrypted DLC folder for the Japanese 1.00 game (`PCSG00009`).

1. Close the game. In your Vita3K data folder, find `ux0/addcont/PCSG00009/<DLC_ID>/`.
2. Create `fs/addcont0/` inside your Recomp game folder, beside `fs/app0/`. Copy the individual `<DLC_ID>` folder directly into `fs/addcont0/` and keep everything inside it. For RecompLauncher, use `recompdata/game/fs/addcont0/`.
3. Start the game and check whether the DLC appears. If it fails, open an [issue](https://github.com/joao-rab/tales-of-innocence-r-recomp/issues) with the new `logs/session.log` and the folder layout.

```text
fs/
├── app0/
└── addcont0/
    └── <DLC_ID>/
        └── (DLC files, unchanged)
```

## Saves and troubleshooting

- **Saves** are in `fs/savedata0/`. Back up the entire directory. The game writes preferences to `settings.ini`.
- **Setup errors** appear in the build log. Click **Copy** before closing the window. The Windows installer also saves a separate `logs/install-*.log` in the kit folder once Python starts. On Linux, the extracted kit saves logs in `logs/`, and the AppImage saves them under `${XDG_STATE_HOME:-$HOME/.local/state}/tales-of-innocence-r-recomp/logs/`.
- **Game errors** are recorded in `logs/session.log` and `logs/session.prev.log` inside the install folder. Check `gaps.json` for missing imports. Remove personal paths before posting diagnostic excerpts.
- **Patch validation errors** usually indicate a different region, version or modified executable. Verify the source files and keep the supplied patch byte-for-byte intact.

### Importing a Vita3K save

Close the game and back up `fs/savedata0/`. Copy the matching `SlotParam_X.bin` and `TOI_DATA000X.bin` files from Vita3K into that folder with their original names. For example, slot 0 uses `SlotParam_0.bin` and `TOI_DATA0000.bin`. Existing Recomp saves remain readable. If a slot has metadata in both formats, the newer file is used. The Vita3K filename takes precedence when the timestamps match.

## Building the Windows setup from source

Use PowerShell in the repository root with the Windows distribution of Project Nativ v0.1.6. Replace the example path with your own.

```powershell
.\Build-Setup.ps1 -Nativ 'C:\Tools\ProjectNativ'
```

This creates `TalesOfInnocenceR-Setup.exe` in the repository root. The Windows source archive includes the Win32 source files and resources in `kit/setup/`.

<details>
<summary>Build and compatibility notes</summary>

The installer copies Nativ's tools into a private workspace and applies [the kit overrides](kit/overrides/). The original Project Nativ installation stays unchanged. The final program loads `game60.img` and its module images from its own directory.

The installer generates a pack from the actual imports and reads the entry point from the analysis. The importer checks the translated files and the original `unicv.db` fingerprint before processing the remaining files normally. The tested translated ELF SHA-256 is `7078876f997901301f8b1cae00599a0a05134d73abe6c0fa8e035de7298c9c68`.

The patch contains 96 edits covering 1,326 bytes. The kit checks the patch hash, the code segment, two calls to the frame-rate setter, the edit boundaries and the resulting memory image.

</details>

## Packaging a release

Set the version in `kit/overrides/runtime/core/innocence_version.h` before building. The setup and pause menu show this version. The **Release packages** GitHub Actions workflow builds the Windows setup and the Linux AppImage for version tags, and uploads the Windows ZIP and the AppImage as artifacts. To build the other packages, build the Windows program from the Git checkout, then run `python package.py vX.Y.Z` with your release tag. Attach the two artifacts to the release together with the Linux tarball and combined source ZIP from `dist/`. To build the AppImage locally on Linux, run `python3 package.py vX.Y.Z --linux-only --appimage` with `appimagetool` installed.

Synthetic tests that need no game: `tests/cheats.c` (C compiler; pass any argument and run it from a folder with `cheats/PCSG00009.psv` to also check the community table), `tests/audio_tempo.c` (include `kit/overrides/runtime/audio`) and `tests/shortcuts.cpp` (SDL3 and the Nativ runtime headers).

## Credits

| Project | Contribution |
| --- | --- |
| [Guido Cella · tales-patches](https://github.com/guidocella/tales-patches) | 60 FPS patch for exploration and battles, including timing corrections |
| [TheLostPantheon · Project Nativ](https://github.com/TheLostPantheon/nativ) | PS Vita static recompiler, runtime and build pipeline |
| [Vita3K team · Vita3K](https://github.com/Vita3K/Vita3K) | Texture replacement format and the texture hashing code adapted in [texrepl.c](kit/overrides/runtime/gfx/texrepl.c) |
| [Life Bottle Productions](https://github.com/lifebottle/Tales-of-Innocence-R) | Optional English fan translation, distributed separately |
| [r0ah · vitacheat](https://github.com/r0ah/vitacheat) | Community VitaCheat tables, distributed separately |
| [Yann Collet · xxHash](https://github.com/Cyan4973/xxHash) | XXH3 texture hashing |
| [Noto Sans JP](kit/overrides/runtime/ui/NotoSansJP-OFL.txt) | Japanese menu font subset under the SIL Open Font License |
| [Dear ImGui](https://github.com/ocornut/imgui) and [SDL](https://libsdl.org/) | In-game overlay, window management and input through Project Nativ |

## License

The kit code and changes to Project Nativ are licensed under [GPL-2.0-or-later](LICENSE). See the bundled [xxHash license](kit/overrides/third_party/xxhash/LICENSE) and Project Nativ's `THIRD_PARTY.md` for third-party notices. The supplied patch retains its original authorship and terms.

*Tales of Innocence R* belongs to Bandai Namco. Use your own legally obtained game and firmware. Keep the generated game folder, firmware, license files and saves private.

