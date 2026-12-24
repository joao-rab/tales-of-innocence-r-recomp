"""Package tracked sources and portable launchers. Never walk the player's build tree."""
import argparse
import io
import os
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent
os.chdir(ROOT)
parser = argparse.ArgumentParser()
parser.add_argument("version")
parser.add_argument("--output", type=Path, default=ROOT / "dist")
parser.add_argument("--appimage", action="store_true", help="Also run appimagetool on Linux")
parser.add_argument("--linux-only", action="store_true")
args = parser.parse_args()
if not re.fullmatch(r"v[0-9]+(?:\.[0-9]+){1,2}(?:-[a-zA-Z0-9.-]+)?", args.version):
    parser.error("Specify a version like v1.0.0")
args.output.mkdir(exist_ok=True, parents=True)
prefix = "TalesOfInnocenceR-" + args.version
tracked = subprocess.check_output(["git", "ls-files", "-z"], text=True).split("\0")
source = {p: Path(p).read_bytes() for p in tracked if p}
for name in source:
    if name.lower().endswith((".exe", ".dll", ".ini", ".bin", ".pup", ".img", ".rif", ".log", ".elf")):
        raise SystemExit("Unexpected private or generated file: " + name)
common = {name: source[name] for name in ("recomplauncher.json", "kit/launcher.py", "LICENSE", "README.md",
          "LINUX.md", "docs/images/setup.png", "kit/kitpaths.py",
          "kit/setup_nativ.py", "kit/prepare_60fps.py", "kit/dual_fps.py", "kit/PCSG00009_60fps.txt", "kit/PCSG00009_120fps.txt")}
common.update((n, b) for n, b in source.items() if n.startswith("kit/overrides/"))


def zip_files(kind, files):
    with zipfile.ZipFile(args.output / f"{prefix}-{kind}.zip", "w", zipfile.ZIP_DEFLATED) as archive:
        for name, content in files.items():
            archive.writestr(name, content)


zip_files("source", source)
if not args.linux_only:
    win = dict(common)
    win.update((n, b) for n, b in source.items() if n.startswith("kit/game/") or
               n in ("kit/install.py", "kit/build.py", "kit/build_host.py"))
    exe = Path("TalesOfInnocenceR-Setup.exe")
    setup_inputs = [Path(n) for n in source if n.startswith("kit/setup/")]
    setup_inputs.append(Path("kit/overrides/runtime/core/innocence_version.h"))
    if not exe.is_file() or any(path.stat().st_mtime > exe.stat().st_mtime for path in setup_inputs):
        raise SystemExit("Rebuild with Build-Setup.ps1 first.")
    win["TalesOfInnocenceR-Setup.exe"] = exe.read_bytes()
    zip_files("windows-x64", win)

linux = dict(common)
linux["Install.sh"] = source["Install.sh"].replace(b"\r\n", b"\n")
linux["kit/linux_build.py"] = source["kit/linux_build.py"]
linux["AppRun"] = b'#!/bin/sh\nexec "$(dirname "$0")/Install.sh" "$@"\n'
linux["innocence.desktop"] = b"[Desktop Entry]\nName=Tales of Innocence R\nType=Application\nExec=AppRun\nIcon=innocence\nCategories=Game;\nTerminal=true\n"
linux["innocence.svg"] = b'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64"><path fill="#006c66" d="M32 2 57 29 32 62 7 29Z"/><path fill="#4cdfc6" d="M32 2 7 29H32Z"/></svg>'
with tarfile.open(args.output / f"{prefix}-linux-x64.tar.gz", "w:gz") as archive:
    for name, content in linux.items():
        item = tarfile.TarInfo(name)
        item.size = len(content)
        item.mode = 0o755 if name in ("Install.sh", "AppRun") else 0o644
        archive.addfile(item, io.BytesIO(content))
if args.appimage:
    with tempfile.TemporaryDirectory() as tmp:
        for name, content in linux.items():
            path = Path(tmp, name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
            path.chmod(0o755 if name in ("Install.sh", "AppRun") else 0o644)
        subprocess.run(["appimagetool", tmp, args.output / f"{prefix}-linux-x64.AppImage"],
                       env=dict(os.environ, ARCH="x86_64"), check=True)
