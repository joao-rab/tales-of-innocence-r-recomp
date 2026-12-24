"""Where the kit keeps everything (every kit script imports this).

The kit's own files are in kit/ (this folder). The build happens in a work folder, TALES_WORK (the setup puts it in the
install folder's _build; without it, _build beside kit/):

    <work>/nativ/      the kit's own copy of Project Nativ's tools (setup_nativ.py), with the kit's changes laid over it
    <work>/library/    the player's library: firmware, the decrypted game, its analysis and generated code (ATIV_DUMP)
    <work>/build/      the 60 FPS code (rate/, with the 120 FPS versions merged in), the 120 FPS code alone (rate120/) and
                       the host objects (merged/)

Nothing here is the game's: everything under the work folder is made on the player's machine from their own copy.
"""
import os
from pathlib import Path

KITDIR = Path(__file__).resolve().parent
WORK = Path(os.environ.get("TALES_WORK") or KITDIR.parent / "_build")
NATIV = WORK / "nativ"
LIB = Path(os.environ.get("ATIV_DUMP") or WORK / "library")
TITLE = "PCSG00009"
GAME = LIB / "decrypted" / TITLE
RECOMP = GAME / "recomp"
BUILD = WORK / "build"
RATE = BUILD / "rate"
MERGED = BUILD / "merged"
EXE = RECOMP / "TalesOfInnocenceR.exe"
PATCH60 = KITDIR / "PCSG00009_60fps.txt"
PATCH120 = KITDIR / "PCSG00009_120fps.txt"   # (the 60 FPS patch and, over it, the 120 FPS changes)
RATE120 = BUILD / "rate120"

def own_license(game):
    """The work.bin a NoNpDrm copy carries, used when a PFS-protected copy comes with no licence selected."""
    path = Path(game) / "sce_sys" / "package" / "work.bin"
    return path if (Path(game) / "sce_pfs").is_dir() and path.is_file() else None


import json, tomllib
PACK = LIB / "packs" / TITLE / "pack.toml"
IMAGE = "game60.img"
def modules():
    return tomllib.loads(PACK.read_text(encoding="utf-8-sig"))["MODULES"].split()
def launch():
    entry = json.loads((GAME / "analysis/eboot.data.json").read_bytes())["functions"]["module_start"] & ~1
    env = "RECOMP_TITLE=PCSG00009 RECOMP_GAME_NAME=Tales%20of%20Innocence%20R RECOMP_FS=fs RECOMP_SETTINGS=settings.ini NATIV_STOP_TRACE=1 RECOMP_GPU_NO_READ_WATCH=1 RECOMP_FSR_SUPPORTED=1"
    if modules(): env += " RECOMP_MODULES=" + ",".join(m + ".img" for m in modules())
    return env, f"{IMAGE} {entry:x} 100000000000"
