"""Native Linux build driver. Use Install.sh with the owner's local inputs."""
import argparse
import hashlib
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
TITLE, NAME = "PCSG00009", "TalesOfInnocenceR"


def step(n, text):
    print(f"[{n}/7] {text}", flush=True)


def check(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def run(*args, cwd=None, env=None):
    subprocess.run(list(map(str, args)), cwd=cwd, env=env, check=True)


def python_for(home):
    for p in [home / ".venv/bin/python", home / "python/bin/python3",
              home / "python/bin/python", Path(sys.executable)]:
        if p.is_file() and os.access(p, os.X_OK):
            result = subprocess.run([p, "-B", "-c",
                "import capstone,Crypto,tomllib,sys; assert sys.version_info >= (3,11)"],
                capture_output=True)
            if not result.returncode:
                return p
    raise RuntimeError("Need Python 3.11+ with Nativ dependencies. See LINUX.md.")


def preflight(home):
    check(sys.platform == "linux" and platform.machine() in ("x86_64", "amd64"),
          "Use an x86-64 Linux machine.")
    check((home / "pipeline/vitarecomp.py").is_file(), "Select the Project Nativ root folder.")
    version = (home / "version.txt").read_text().strip()
    check(version == "v0.1.6", f"Expected Project Nativ v0.1.6, found {version}.")
    py = python_for(home)
    lt = Path(os.environ.get("ATIV_LINUX_TOOLCHAIN") or home / "toolchain").expanduser().resolve()
    if (lt / "bin/cc").exists() or os.getenv("ATIV_LINUX_TOOLCHAIN"):
        for rel in ("bin/cc", "bin/c++", "SDL3/lib/libSDL3.so.0", "zlib/lib/libz.a",
                    "ffmpeg/lib/libavcodec.a", "ffmpeg/lib/libavutil.a"):
            check((lt / rel).is_file(), f"Missing {lt / rel}")
        os.environ["ATIV_LINUX_TOOLCHAIN"] = str(lt)
        for key in ("CC", "CXX"):
            os.environ.pop(key, None)
        print("Linux toolchain:", lt)
    else:
        for alternatives in (["clang", "cc"], ["clang++", "c++"], ["pkg-config"]):
            check(any(shutil.which(x) for x in alternatives), "Missing " + " or ".join(alternatives))
        run("pkg-config", "--print-errors", "--exists", "sdl3", "libavcodec", "libavutil", "zlib")
        print("Using system C/C++ compilers and libraries")
    print("Nativ version", version, "Python", py)
    return py


def check_elf(path):
    with path.open("rb") as f:
        header = f.read(20)
    check(header[:6] == b"\x7fELF\x02\x01" and header[18:20] == b"\x3e\x00",
          f"Expected x86-64 Linux executable at {path}")


def link(py, k, modules, exe):
    envstring, args = k.launch()
    check(args.startswith("game60.img "), "Invalid patched image")
    env = dict(os.environ, RECOMP_RUN_ENV=envstring, TALES_LINUX_ARGS=args)
    run(py, k.NATIV / "runtime/build.py", k.RATE / "game60", exe,
        *[k.RECOMP / ("mod_" + m) for m in modules], cwd=k.NATIV, env=env)
    check_elf(exe)
    return args


def deploy(k, dest, exe, modules, args, keep):
    source = k.GAME / "app0"
    check((source / "eboot.bin").is_file(), "Missing app0 source")
    payload = [exe, k.RATE / "game60.img"] + [k.RECOMP / (m + ".img") for m in modules]
    if os.environ.get("ATIV_LINUX_TOOLCHAIN"):
        payload.append(exe.parent / "libSDL3.so.0")
    for f in payload:
        check(f.is_file() and f.stat().st_size, f"Missing {f.name}")
    for part in ["fs", "fs/savedata0", "textures", "textures/import", "textures/import/"+TITLE,
                 "textures/export", "logs", "cheats"]:
        check(not (dest / part).is_symlink(), "Unexpected symbolic link " + part)
        (dest / part).mkdir(exist_ok=True)
    # Only replace the kit's own app0. Preserve saves, settings and texture packs.
    app = dest / "fs/app0"
    backup = dest / "fs/.previous-app0"
    check(not os.path.lexists(backup), "Previous app0 backup exists. Preserve it before retrying.")
    if os.path.lexists(app):
        app.rename(backup)
    try:
        if keep:
            app.symlink_to(os.path.relpath(source, app.parent), target_is_directory=True)
        else:
            source.rename(app)
        for f in payload:
            tmp = dest / ("." + f.name + ".new")
            check(not tmp.is_symlink(), "Unexpected output link")
            shutil.copy2(f, tmp)
            if f == exe:
                tmp.chmod(0o755)
            tmp.replace(dest / f.name)
    except Exception:
        if app.is_symlink():
            app.unlink()
        elif app.exists():
            app.rename(source)
        if os.path.lexists(backup):
            backup.rename(app)
        raise
    if backup.is_symlink():
        backup.unlink()
    elif backup.is_dir():
        shutil.rmtree(backup)
    log = dest / "logs/build.txt"
    check(not log.is_symlink(), "Unexpected log link")
    log.write_text(f"Linux x86_64\n{TITLE}\n{args}\n{' '.join(modules)}\n", encoding="utf-8")
    if not keep:
        shutil.rmtree(k.WORK)
    print(f"DONE: {dest / NAME}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=f"{NAME} Linux setup")
    parser.add_argument("--nativ", required=True, type=Path)
    parser.add_argument("--check", action="store_true", help="Check dependencies without importing a game")
    for name in ["game", "pup", "license", "dest"]:
        parser.add_argument("--"+name, type=Path)
    parser.add_argument("--keep", action="store_true")
    a = parser.parse_args()
    os.umask(0o077)
    for key in list(os.environ):
        if key.startswith("RECOMP_") or key in ("TARGET", "VERIFY", "PROFILE", "ATIV_WIN_TOOLCHAIN",
                                              "PYTHONPATH", "TALES_LINUX_ARGS"):
            os.environ.pop(key, None)
    os.environ.update(PYTHONUTF8="1", PYTHONUNBUFFERED="1", PYTHONDONTWRITEBYTECODE="1")
    step(1, "Checking Linux dependencies and inputs")
    home = a.nativ.expanduser().resolve()
    py = preflight(home)
    if a.check:
        print("Linux preflight OK")
        return
    check(a.game and a.dest, "Specify --game and --dest")
    game, dest = [p.expanduser().resolve() for p in (a.game, a.dest)]
    lic = a.license.expanduser().resolve() if a.license else None
    pup = a.pup.expanduser().resolve() if a.pup else None
    check((game/"eboot.bin").is_file(), "Missing eboot.bin")
    # (kitpaths is imported only after install() sets the work folder, so this is checked here)
    own = game / "sce_sys/package/work.bin"
    if not lic and (game / "sce_pfs").is_dir() and own.is_file():
        lic = own
        print("Using the game folder's sce_sys/package/work.bin", flush=True)
    if lic:
        check(lic.is_file(), "Licence file missing")
    check(lic or not (game/"sce_pfs").exists(), "Select the matching work.bin or .rif manually")
    data = os.getenv("RECOMPLAUNCHER_DATA")
    launcher_stage = data and dest == Path(data).resolve() / "cache/build"
    for src in (home, game) if launcher_stage else (home, ROOT, game):
        check(src != dest and dest not in src.parents and src not in dest.parents, "Choose a separate destination")
    dest.mkdir(parents=True, exist_ok=True)
    import fcntl
    lock = os.open(dest, os.O_RDONLY | os.O_DIRECTORY)
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        install(home, py, game, dest, pup, lic, a.keep)
    finally:
        os.close(lock)


def install(home, py, game, dest, pup, lic, keep):
    work = dest / "_build"
    marker = dest / ".nativ-linux"
    signature = TITLE + " " + hashlib.sha256((game / "eboot.bin").read_bytes()).hexdigest()
    if any(dest.iterdir()):
        check(marker.is_file() and not marker.is_symlink() and marker.read_text() == signature,
              "Select an empty directory or the same Linux installation and game version")
    check(not work.is_symlink(), "Unexpected linked build folder")
    os.environ.update(TALES_WORK=str(work), ATIV_DUMP=str(work/"library"), ATIV_PREFS=str(work/"settings"),
                      NATIV_EXPERIMENTAL_SAS="1", NATIV_EXPERIMENTAL_PGF="1")
    info = subprocess.check_output([py, home/"pipeline/packs.py", "info", game], text=True).split()
    check(info[:3] == ["game", TITLE, "1.00"], f"Expected {TITLE} version 1.00, got {info[:3]}")
    marker.write_text(signature)
    import kitpaths as k
    assert k.TITLE == TITLE and k.WORK == work
    pipe = k.NATIV / "pipeline/vitarecomp.py"
    def stage(*argv):
        run(py, pipe, *argv, cwd=k.NATIV)
    step(2, "Preparing isolated Project Nativ tools")
    run(py, HERE/"setup_nativ.py", home)
    step(3, "Preparing firmware")
    if not any((k.LIB/"firmware").glob("*/os0/us/libgxm_es4.suprx.elf")):
        check(pup and pup.is_file(), "Select Vita firmware 3.74")
        stage("firmware", pup)
    step(4, "Importing and analyzing the game")
    if not (k.GAME/"app0/eboot.bin.elf").is_file():
        stage("add", game, "--no-build", *(["--license", lic] if lic else []))
    for task in ("import", "analyze", "recompile"):
        stage(task, TITLE)
    modules = k.modules() if hasattr(k, "modules") else list(k.MODULES)
    check(modules and all((k.RECOMP/("mod_"+m+".c")).is_file() for m in modules), "Incomplete module output")
    step(5, "Applying the verified 60 FPS patch")
    run(py, HERE/"prepare_60fps.py", cwd=HERE)
    step(6, "Linking native Linux x86-64 executable")
    exe = k.RATE / NAME
    args = link(py, k, modules, exe)
    step(7, "Installing the game and module images")
    deploy(k, dest, exe, modules, args, keep)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        print(f"ERROR: {e}", flush=True)
        raise

