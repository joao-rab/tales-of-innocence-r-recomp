"""Build a RecompLauncher installation from the player's extracted Vita copy."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys

from kitpaths import IMAGE, TITLE, own_license
from setup_nativ import check

KIT = Path(__file__).resolve().parent
WINDOWS = os.name == "nt"
PROGRAM = "TalesOfInnocenceR" + (".exe" if WINDOWS else "")
REQUIRED = [PROGRAM, IMAGE, "fs/app0/eboot.bin"] + (["SDL3.dll"] if WINDOWS else [])
GAME_ERROR = f"Choose your Tales of Innocence R JP {TITLE} 1.00 folder."


def wrong(input_id, reason):
    raise SystemExit(f"wrong-input {input_id} {reason}")


def linked(path):
    try:
        metadata = path.lstat()
    except FileNotFoundError:
        return False
    return stat.S_ISLNK(metadata.st_mode) or (
        WINDOWS and metadata.st_reparse_tag == stat.IO_REPARSE_TAG_MOUNT_POINT
    )


def fingerprint(game):
    # Include changes to assets as well as the executable and game metadata.
    digest = hashlib.sha256()
    for path in sorted(game.rglob("*")):
        if linked(path):
            wrong("game", "Choose a game folder without symbolic links or junctions.")
        if path.is_file():
            stat = path.stat()
            digest.update(f"{path.relative_to(game)}:{stat.st_size}:{stat.st_mtime_ns}\n".encode())
            if path.name in ("eboot.bin", "param.sfo"):
                digest.update(path.read_bytes())
    return digest.hexdigest()


def revision():
    digest = hashlib.sha256(PROGRAM.encode())
    for path in sorted(KIT.rglob("*")):
        relative = path.relative_to(KIT)
        if path.is_file() and relative.parts[0] not in ("setup", "__pycache__") and path.suffix != ".pyc":
            digest.update(relative.as_posix().encode())
            digest.update(path.read_bytes())
    return digest.hexdigest()


@contextmanager
def build_lock(path):
    # An OS lock is released even when Easy Setup kills the process tree.
    with path.open("a+b") as handle:
        try:
            if WINDOWS:
                import msvcrt
                handle.seek(0)
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            raise SystemExit("Easy Setup is already building this game.")
        yield


def build(args, game, stage):
    engine = "build.py" if WINDOWS else "linux_build.py"
    command = [sys.executable, "-B", "-u", KIT / engine, "--nativ", args.nativ,
               "--game", game, "--pup", args.pup, "--dest", stage]
    if args.license:
        command += ["--license", args.license]
    log_path = stage.parent.parent / "game/logs/prepare.log"
    log_path.unlink(missing_ok=True)
    failed_license = False
    with log_path.open("x", encoding="utf-8", buffering=1) as log, subprocess.Popen(
                          command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, encoding="utf-8", errors="replace") as proc:
        for line in proc.stdout:
            log.write(line)
            if line.startswith("warning:") and any(
                reason in line for reason in ("klicensee is required", "wrong key/klicensee", "wrong klicensee")
            ):
                failed_license = True
            if len(line) > 5 and line[0] == "[" and line[1] in "1234567" and line[2:5] == "/7]":
                print(f"progress {int(line[1]) / 8:.3f} {line[5:].strip()}", flush=True)
            print(line, end="", flush=True)
    if proc.returncode:
        if failed_license:
            wrong("license", "Choose the matching work.bin or .rif for this game copy.")
        raise SystemExit("Build failed. See the preceding Project Nativ messages.")


def check_inputs(args, game):
    problem = check(args.nativ)
    if problem:
        wrong("nativ", problem)
    if args.license and (not args.license.is_file() or args.license.suffix.lower() not in (".bin", ".rif")):
        wrong("license", "Choose the matching work.bin or .rif for this game copy.")
    if not args.license and (game / "sce_pfs").is_dir() and not own_license(game):
        wrong("license", "This copy still has PFS data. Choose its work.bin or .rif.")
    if not args.pup or not args.pup.is_file():
        wrong("firmware", "Choose the PS Vita 3.74 firmware update (.PUP).")
    with args.pup.open("rb") as stream:
        if stream.read(5) != b"SCEUF":
            wrong("firmware", "Expected a PS Vita firmware PUP.")
    info = subprocess.run([sys.executable, "-B", args.nativ / "pipeline/packs.py", "info", game],
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    if info.returncode or info.stdout.split()[:3] != ["game", TITLE, "1.00"]:
        wrong("game", GAME_ERROR)


def ready(marker, dest, stamp):
    try:
        state = json.loads(marker.read_text(encoding="utf-8"))
        files = state["files"]
        return (state["stamp"] == stamp and set(REQUIRED).issubset(files)
                and all((dest / name).is_file() and (dest / name).stat().st_size for name in files))
    except (ValueError, KeyError, TypeError, OSError):
        return False


def prepare(args, data):
    dest = data / "game"
    cache = data / "cache"
    stage = cache / "build"
    kept = dest / "source"
    previous = cache / "previous-source"
    marker = dest / ".ready"
    logdir = dest / "logs"
    lock = cache / "prepare.lock"
    for path in (dest, cache, stage, kept, previous, lock, marker, logdir, dest / "fs", dest / "fs/app0"):
        if linked(path):
            raise SystemExit(f"Unexpected link in the launcher data folder: {path.name}")
    cache.mkdir(exist_ok=True)
    with build_lock(lock):
        if previous.exists() and not kept.exists():
            previous.rename(kept)
        game = args.game.resolve() if args.game else kept
        if args.game and (game == data or game in data.parents or data in game.parents):
            wrong("game", "Choose your game folder outside recompdata.")
        if not (game / "eboot.bin").is_file() or not (game / "sce_sys/param.sfo").is_file():
            wrong("game", GAME_ERROR)
        print("progress 0.01 Checking the game folder", flush=True)
        version = revision()
        stamp = version + ":" + fingerprint(game)
        if kept.is_dir() and ready(marker, dest, stamp):
            print("progress 1 Already built", flush=True)
            return

        check_inputs(args, game)
        logdir.mkdir(parents=True, exist_ok=True)
        if stage.exists():
            shutil.rmtree(stage)
        build(args, game, stage)
        payload = sorted(p.name for p in stage.iterdir() if p.is_file() and
                         (p.suffix == ".img" or p.name in (PROGRAM, "SDL3.dll", "libSDL3.so.0")))
        if not all((stage / name).is_file() and (stage / name).stat().st_size for name in REQUIRED + payload):
            raise SystemExit("Incomplete build. Run Easy Setup again.")
        if args.game:
            print("progress 0.95 Keeping the game folder for updates", flush=True)
            shutil.copytree(game, stage / "source")
            if version + ":" + fingerprint(stage / "source") != stamp:
                wrong("game", "The game files changed during setup. Run Easy Setup again.")

        # Only build outputs are replaced. Save data and user settings stay in place.
        for name in ("fs/savedata0", f"textures/import/{TITLE}", "textures/export", "cheats"):
            (dest / name).mkdir(parents=True, exist_ok=True)
        marker.unlink(missing_ok=True)
        if not WINDOWS and "libSDL3.so.0" not in payload:
            (dest / "libSDL3.so.0").unlink(missing_ok=True)
        for name in payload:
            (stage / name).replace(dest / name)
        app = dest / "fs/app0"
        if app.exists():
            shutil.rmtree(app)
        (stage / "fs/app0").rename(app)
        if args.game:
            if previous.exists():
                shutil.rmtree(previous)
            if kept.exists():
                kept.rename(previous)
            (stage / "source").rename(kept)
            if previous.exists():
                shutil.rmtree(previous)
        if (stage / "logs/build.txt").is_file():
            (stage / "logs/build.txt").replace(logdir / "build.txt")
        shutil.rmtree(stage)
        staged_marker = cache / "ready.tmp"
        staged_marker.unlink(missing_ok=True)
        staged_marker.write_text(json.dumps({"stamp": stamp, "files": payload + ["fs/app0/eboot.bin"]}),
                                 encoding="utf-8")
        staged_marker.replace(marker)
        print("progress 1 Ready to play", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--prepare", required=True, action="store_true")
    for name in ("game", "nativ", "pup", "license"):
        parser.add_argument("--" + name, type=Path, required=name == "nativ")
    args = parser.parse_args()
    if args.license == Path():  # an optional input left empty
        args.license = None
    value = os.getenv("RECOMPLAUNCHER_DATA")
    if not value:
        sys.exit("Missing RECOMPLAUNCHER_DATA.")
    try:
        data = Path(value).resolve()
        data.mkdir(parents=True, exist_ok=True)
        os.environ.update(RECOMPLAUNCHER_DATA=str(data), XDG_CACHE_HOME=str(data / "cache"),
                          PYTHONUTF8="1", PYTHONIOENCODING="utf-8", PYTHONDONTWRITEBYTECODE="1")
        prepare(args, data)
    except OSError as exc:
        sys.exit(f"Setup failed: {exc}")


if __name__ == "__main__":
    main()
