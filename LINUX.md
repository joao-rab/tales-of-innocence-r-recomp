# TalesOfInnocenceR on Linux x86-64

Experimental. The Linux installer compiles the native game locally. The native Linux build and gameplay still need testing on a Linux host.

The AppImage and tarball both include the RecompLauncher entry points. For Easy Setup, first ensure the Project Nativ Python and compiler dependencies below are installed. You can use `Install.sh --nativ PATH --check` to check them and add `--bootstrap` to build Nativ's toolchain in the user cache.

## Quick start

If you downloaded Project Nativ as an AppImage, extract it first using the steps below. Open a terminal and start the Tales of Innocence R installer using your package format.

For the Tales of Innocence R AppImage, replace `vX.Y.Z` with the version in the downloaded filename.

```bash
chmod +x ./TalesOfInnocenceR-vX.Y.Z-linux-x64.AppImage
./TalesOfInnocenceR-vX.Y.Z-linux-x64.AppImage
```

If FUSE is unavailable, add `--appimage-extract-and-run` immediately after the AppImage filename. Run the AppImage with the same arguments shown for `bash Install.sh` below.

For the `.tar.gz` kit, extract it to a writable folder and run this command from inside the extracted kit.

```bash
bash Install.sh
```

Enter paths as plain text, without shell quotes. Press Enter for a displayed default. A copy with `sce_pfs` uses its `sce_sys/package/work.bin` when the licence is left empty. Use a new Linux destination on a filesystem with executable permissions and symlink support. Do not point it at a Windows install.

For terminal automation, adjust the paths below. The script also accepts paths containing spaces.

```bash
bash Install.sh --nativ "$HOME/Games/ProjectNativ" \
  --game "$HOME/Games/PCSG00009" \
  --license "$HOME/Games/PCSG00009/sce_sys/package/work.bin" \
  --pup "$HOME/Games/PSVUPDAT.PUP" \
  --dest "$HOME/Games/TalesOfInnocenceR-Linux" --keep
```

After a successful build, launch the local program.

```bash
"$HOME/Games/TalesOfInnocenceR-Linux/TalesOfInnocenceR"
```

## Extracting the Project Nativ AppImage

From the folder containing the [Project Nativ v0.1.6 AppImage](https://github.com/TheLostPantheon/nativ/releases/tag/v0.1.6), run these commands.

```bash
chmod +x ./ProjectNativ-v0.1.6-linux.AppImage
./ProjectNativ-v0.1.6-linux.AppImage --appimage-extract
find squashfs-root -path '*/pipeline/vitarecomp.py' -print
```

Use the directory that contains `pipeline/` and `version.txt` as the Project Nativ folder. For example, if the last command prints `squashfs-root/usr/pipeline/vitarecomp.py`, select the full path to `squashfs-root/usr` in the installer or pass it to `--nativ`.

## Prerequisites

- Linux x86-64 with glibc, Bash, normal GNU utilities and Vulkan graphics. Use your own PCSG00009 version 1.00, matching work.bin or .rif, and Vita firmware 3.74. Omit the licence only for a decrypted source.
- [Project Nativ](https://github.com/TheLostPantheon/nativ) v0.1.6 with its Python sources, runtime, third-party sources, assets, version.txt and requirements.txt. Use a Linux installation or complete matching source checkout.
- Python 3.11+ with Capstone and PyCryptodome. If no suitable Python environment is available, install Python 3.11 or later with venv and pip. The script can then create a user-local venv and download Nativ's pinned requirements. No sudo is used.
- Use Nativ's Linux toolchain in its toolchain folder, or set ATIV_LINUX_TOOLCHAIN to an existing Linux toolchain. Alternatively, provide C and C++ compilers, pkg-config and development packages for SDL3, zlib, libavcodec and libavutil. System libraries must also be present at runtime.
- Allow space for the game, build and compiler cache. On memory-constrained systems use `JOBS=2 bash Install.sh`.

Check dependencies without importing or starting a game.

```bash
bash Install.sh --nativ "$HOME/Games/ProjectNativ" --check
```

If the toolchain is missing, a full Nativ checkout includes runtime/platform/linux/setup-toolchain.sh. To explicitly run that script, use the following command. This downloads and builds the upstream pinned toolchain. It needs an internet connection, curl, tar, xz, gzip, make, CMake, standard build utilities and a writable cache. Install the build headers for SDL backends (X11, Wayland, xkbcommon, PipeWire, PulseAudio, ALSA, libdecor, dbus and udev) and wayland-scanner as described in the upstream script. Use a cache path without spaces.

```bash
bash Install.sh --nativ "$HOME/Games/ProjectNativ" --check --bootstrap
```

Run the normal install command afterward. You can also add `--bootstrap` directly to a noninteractive install. Cache location defaults to ~/.cache/tales-nativ/0.1.6. The installer never updates the OS or WSL.

## Build and diagnostics

The seven stages check inputs, copy Nativ and the overrides into a private workspace, import firmware, import and recompile modules, prepare the 60 FPS patch, link the Linux host, then install the executable and images. The kit checks the ELF architecture. A patch mismatch stops installation. Menu and movie timing may differ from the gameplay target.

- The AppImage saves installer logs under `${XDG_STATE_HOME:-$HOME/.local/state}/tales-of-innocence-r-recomp/logs/`. The extracted `.tar.gz` kit saves them under `logs/` in the kit. Inspect the first error before sharing a redacted log.
- Game logs are under `logs/` in the destination. F1 opens the overlay and F2 cycles performance metrics. Linux CPU and RAM use procfs. GPU and VRAM readings are unavailable with this backend.
- Keep the entire destination together. With `--keep`, fs/app0 links into _build. Removing that folder will break the install. Without it, a successful build moves app0 into place and removes temporary build files.
- Back up fs/savedata0 and settings.ini before rebuilding. Reuse a destination only with the exact same source, firmware and toolchain. Use a fresh destination for a different translation or source dump.
- Publish only the kit source. Keep local game executables, firmware, licences, saved data and generated code private.

