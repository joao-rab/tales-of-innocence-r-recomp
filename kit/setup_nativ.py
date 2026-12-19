"""Lays the kit over a Project Nativ install, without touching the install.

    python kit/setup_nativ.py <Project Nativ folder> [--force]

Copies the install's tools (pipeline, recompiler, runtime, decrypt, third_party, packs, assets) into <work>/nativ, then
the kit's changed files (kit/overrides) over that copy. Nativ generates the pack from the supplied game.
Python and the compiler stay in the install. The changes were made against Nativ v0.1.6; another version stops here
unless --force.
"""
import filecmp, shutil, sys
from pathlib import Path
from kitpaths import WORK, KITDIR, NATIV, LIB, TITLE

SUPPORTED = "v0.1.6"
DIRS = ("assets", "decrypt", "packs", "pipeline", "recompiler", "runtime", "third_party", "dev")
FILES = ("LICENSE", "README.md", "THIRD_PARTY.md", "requirements.txt", "version.txt")


def check(home):
    need = [home / "python" / "python.exe", home / "toolchain" / "llvm-mingw", home / "pipeline" / "vitarecomp.py", home / "runtime" / "build.py"]
    if sys.platform.startswith("linux"):
        need = [home / "pipeline/vitarecomp.py", home / "runtime/build.py",
                home / "runtime/platform/platform_posix.c", home / "recompiler/recomp.py"]
    missing = [str(p) for p in need if not p.exists()]
    if missing: return "This is not a Project Nativ folder (missing: " + ", ".join(missing) + ")"
    ver = (home / "version.txt").read_text(encoding="utf-8").strip() if (home / "version.txt").exists() else "?"
    return None if ver == SUPPORTED else f"Project Nativ {ver} found; this kit was made for {SUPPORTED}"


def fix_fpsub8(nativ):
    path = nativ / "runtime/gfx/usse.c"
    data = path.read_bytes()
    newline = b"\r\n" if b"\r\n" in data else b"\n"
    anchor = b"\top->sub = (uint8_t)alu_sel; op->sub2 = (uint8_t)alu_op;"
    fix = newline.join((
        b"\t/* VTST's U8 FPSUB8 compares the signed difference of two unsigned bytes.",
        b"\t * Normalize it to the subtract opcode understood by both executors. */",
        b"\tif (alu_sel == 2 && alu_op == 8) alu_op = 10;",
    ))
    if fix in data:
        return
    if data.count(anchor) != 1 or b"case 10: case 11: case 7: case 13: case 14: case 15: return a - b;" not in data:
        sys.exit("The Nativ USSE decoder does not match this kit's FPSUB8 patch")
    path.write_bytes(data.replace(anchor, fix + newline + anchor))


def main(argv):
    if not argv: sys.exit(__doc__)
    home = Path(argv[0]).resolve(); force = "--force" in argv
    err = check(home)
    if err and ("missing" in err or not force): sys.exit(err + ("" if "missing" in err else " (--force tries anyway)"))
    print(f"  Project Nativ at {home}", flush=True)
    NATIV.mkdir(parents=True, exist_ok=True)
    ign = shutil.ignore_patterns("__pycache__", "*.pyc", ".venv")
    for d in DIRS:
        if (home / d).is_dir(): shutil.copytree(home / d, NATIV / d, dirs_exist_ok=True, ignore=ign)
    for f in FILES:
        if (home / f).is_file(): shutil.copy2(home / f, NATIV / f)
    n = 0
    for src in sorted((KITDIR / "overrides").rglob("*")):
        if src.is_file():
            dst = NATIV / src.relative_to(KITDIR / "overrides")
            dst.parent.mkdir(parents=True, exist_ok=True)
            if not dst.exists() or not filecmp.cmp(src, dst, shallow=False): shutil.copyfile(src, dst); n += 1
    if not err:
        fix_fpsub8(NATIV)
    print(f"  {n} of the kit's files laid over the copy in {NATIV}", flush=True)
    (WORK / "nativ-home.txt").write_text(str(home), encoding="utf-8")

if __name__ == "__main__": main(sys.argv[1:])
