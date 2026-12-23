"""Tales of Innocence R for Project Nativ: builds a playable folder from the player's own files.
TalesOfInnocenceR-Setup.exe runs install.py (which keeps a log of every stage in the kit's logs folder) and install.py runs
this script, using the Python bundled with Project Nativ.

    <Nativ>\\python\\python.exe kit\\install.py --nativ <Project Nativ folder> --game <PCSG00009 folder>
        --pup <PSP2UPDAT.PUP> --license <work.bin or .rif> --dest <install folder> [--keep] [--force]

The install folder gets TalesOfInnocenceR.exe (opened directly: it finds everything beside it), SDL3.dll, the memory
images, fs\\app0 (the decrypted game) and fs\\savedata0 (saves), settings.ini, textures\\, cheats\\, logs\\ and tools\\.
The build happens in <dest>\\_build and is deleted at the end, unless --keep (then running the setup again only rebuilds
what changed). Saves and settings already in the install folder are kept.
Lines starting with "[n/7]" are the steps (the setup window shows them as its status).
"""
import argparse, os, shutil, subprocess, sys, time
from pathlib import Path

STEPS = 7


def step(n, text):
    print(f"[{n}/{STEPS}] {text}", flush=True)


def fail(text):
    print(f"ERROR: {text}", flush=True)
    sys.exit(1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--nativ", required=True); ap.add_argument("--game", required=True); ap.add_argument("--pup", default="")
    ap.add_argument("--license", default=""); ap.add_argument("--dest", required=True)
    ap.add_argument("--keep", action="store_true"); ap.add_argument("--force", action="store_true")
    ap.add_argument("--fps60", action="store_true", help=argparse.SUPPRESS)  # legacy no-op
    a = ap.parse_args()
    print("Mode: 60 FPS")
    home, game, dest = Path(a.nativ).resolve(), Path(a.game).resolve(), Path(a.dest).resolve()
    pup = Path(a.pup).resolve() if a.pup else None
    lic = Path(a.license).resolve() if a.license else None
    work = dest / "_build"
    # every kit script finds the work folder and the library from these
    env = os.environ.copy()
    env.update({"TALES_WORK": str(work), "ATIV_DUMP": str(work / "library"), "ATIV_PREFS": str(work / "settings"),
                "ATIV_WIN_TOOLCHAIN": str(home / "toolchain"), "NATIV_EXPERIMENTAL_SAS": "1", "NATIV_EXPERIMENTAL_PGF": "1",
                "PYTHONUTF8": "1", "PYTHONUNBUFFERED": "1", "TEMP": str(work / "temp"), "TMP": str(work / "temp")})
    os.environ.update(env)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import kitpaths as K
    py = str(home / "python" / "python.exe") if (home / "python" / "python.exe").exists() else sys.executable
    t0 = time.time()

    def run(argv, cwd=None):
        r = subprocess.run([py, "-u"] + [str(x) for x in argv], cwd=cwd, env=env)
        if r.returncode: fail(f"{Path(str(argv[0])).name} {' '.join(str(x) for x in argv[1:2])} stopped (code {r.returncode}): see the messages above")

    print("Nativ:", home, "Game folder:", game, "Destination:", dest, "Keep:", a.keep, "Licence selected:", bool(lic))
    step(1, "Checking the files")
    if not (game / "eboot.bin").is_file(): fail(f"no eboot.bin in {game}: choose the game's folder (PCSG00009)")
    if not (game / "sce_sys" / "param.sfo").is_file(): fail(f"no sce_sys\\param.sfo in {game}")
    info = subprocess.check_output([py,"-B",str(home/"pipeline/packs.py"),"info",str(game)],env=env,text=True).split()
    print("Game:", *info[:3])
    if info[:3] != ["game", K.TITLE, "1.00"]: fail("Select Tales of Innocence R JP PCSG00009 1.00")
    if not lic:
        lic = K.own_license(game)
        if lic: print("Using the game folder's sce_sys\\package\\work.bin", flush=True)
    if not lic and (game/"sce_pfs").is_dir(): fail("Select work.bin or .rif manually / Selecione work.bin ou .rif manualmente.")
    data = os.getenv("RECOMPLAUNCHER_DATA")
    launcher_stage = data and dest == Path(data).resolve() / "cache/build"
    for source in (home, game) if launcher_stage else (home, game, K.KITDIR.parent):
        if dest == source or dest in source.parents or source in dest.parents: fail("Use a separate install folder")
    marker = dest / ".toir-install"
    if dest.exists() and any(dest.iterdir()) and not marker.is_file(): fail("Choose an empty folder or an existing Innocence R kit installation")
    if any(x.is_symlink() or getattr(x,"is_junction",lambda:False)() for x in (work,dest/"fs")): fail("Unexpected linked work or fs folder")
    if lic and not lic.is_file(): fail(f"licence file not found: {lic}")
    try:
        dest.mkdir(parents=True, exist_ok=True); marker.write_text(K.TITLE); (work / "temp").mkdir(parents=True, exist_ok=True)
    except OSError as e:
        fail(f"can't create the install folder {dest}: {e}")
    free = shutil.disk_usage(dest).free / (1 << 30)
    print(f"  install folder {dest} ({free:.0f} GB free)", flush=True)
    if free < 8: print("  warning: the build needs about 8 GB while it runs", flush=True)

    step(2, "Copying Project Nativ's tools and the kit's changes")
    run([K.KITDIR / "setup_nativ.py", home] + (["--force"] if a.force else []))

    step(3, "Decrypting the Vita firmware")
    fw = K.LIB / "firmware"
    if any(fw.glob("*/os0/us/libgxm_es4.suprx.elf")): print("  already done", flush=True)
    else:
        if not pup or not pup.is_file(): fail("choose the firmware update file (PSP2UPDAT.PUP, 3.74)")
        run([K.NATIV / "pipeline" / "vitarecomp.py", "firmware", pup], cwd=K.NATIV)

    step(4, "Decrypting, analyzing and recompiling the game, then building it (the longest step)")
    if (K.RECOMP / "game.img").exists():
        print("  already added: bringing its build up to date", flush=True)
        run([K.NATIV / "pipeline" / "vitarecomp.py", "ready", K.TITLE], cwd=K.NATIV)
    else:
        run([K.NATIV / "pipeline" / "vitarecomp.py", "add", game] + (["--license", lic] if lic else []), cwd=K.NATIV)
    if not list(K.RECOMP.glob("obj_win*/game.o")): fail("the game was not built: see the messages above")

    import hashlib
    elf = K.GAME / "elf/eboot.bin.elf"
    print("ELF SHA256", hashlib.sha256(elf.read_bytes()).hexdigest())
    print("Modules:", K.modules(), "Launch:", K.launch())
    step(5, "Checking and applying 60 FPS patch")
    run([K.KITDIR / "prepare_60fps.py"], cwd=K.KITDIR)
    step(6, "Building TalesOfInnocenceR.exe")
    run([K.KITDIR / "build_host.py"], cwd=K.KITDIR)

    step(7, "Putting the game together in the install folder")
    files = ["TalesOfInnocenceR.exe", "SDL3.dll", K.IMAGE] + [m + ".img" for m in K.modules()]
    for f in files:
        if not (K.RECOMP / f).exists(): fail(f"{f} was not made")
        shutil.copyfile(K.RECOMP / f, dest / f)
    for d in ("fs/savedata0", "logs", "textures/import/PCSG00009", "textures/export", "tools", "cheats"): (dest / d).mkdir(parents=True, exist_ok=True)
    app0, src = dest / "fs" / "app0", K.GAME / "app0"
    if not src.is_dir(): fail("Missing app0 source")
    if os.path.lexists(app0):   # (a link from a kept build, or the game from an earlier install: replaced)
        if os.path.islink(app0) or bool(os.lstat(app0).st_file_attributes & 1024): os.unlink(app0) if os.path.islink(app0) else os.rmdir(app0)
        elif src.is_dir(): shutil.rmtree(app0)
    if not os.path.lexists(app0):
        if a.keep:   # the build keeps its copy: the install folder links to it
            import _winapi
            _winapi.CreateJunction(str(src), str(app0))
        else:
            shutil.move(str(src), str(app0))
    for t in (K.KITDIR / "game").rglob("*"):
        if t.is_file():
            o = dest / t.relative_to(K.KITDIR / "game"); o.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(t, o)
    (dest / "logs/build.txt").write_text(str(K.launch()) + "\n" + hashlib.sha256(elf.read_bytes()).hexdigest())
    if not a.keep:
        print("  removing the build files", flush=True)
        link = K.RECOMP / "fs" / "app0"   # (the pipeline's link to the game, now moved: removed first, never followed)
        if os.path.lexists(link):
            try: os.unlink(link)
            except OSError: os.rmdir(link)
        shutil.rmtree(work, ignore_errors=True)
    m, s = divmod(int(time.time() - t0), 60)
    print(f"DONE: {dest / 'TalesOfInnocenceR.exe'} ({m} min {s} s)", flush=True)


if __name__ == "__main__":
    main()
