"""The 60 FPS copy of the game's code: the 60 FPS patch (kit/PCSG00009_60fps.txt) applied to the player's decrypted
eboot.bin, then analyzed and recompiled like the original (Nativ's recompiler). The 120 FPS patch is recompiled the
same way into build/rate120, and the functions it changes are added to the 60 FPS code with a switch (dual_fps.py).

    python kit/prepare_60fps.py

Reads library/decrypted/PCSG00009 (made by "vitarecomp add"); writes build/rate: patched.elf, patched.json,
game60.img (the patched memory image) and game60*.c (the generated C). Checks that only the patch's bytes changed.
Skipped when its outputs are newer than the patches and the eboot.bin.
"""
import glob, hashlib, json, os, re, struct, subprocess, sys
from pathlib import Path
from kitpaths import NATIV, LIB, GAME, RATE, RATE120, PATCH60, PATCH120, modules
from dual_fps import merge

ELF = GAME / "elf" / "eboot.bin.elf"
# the patches this kit was made with (line endings don't count)
PATCH_SHA256 = {60: "72e8ed395c951bd61de5352f69e2e012e5a6cdca00f1b3ce4851e35c28d607ff", 120: "04feb29b15e86a9e957489eb7fce792f77b1eb48b7f5cd86ceae3634ea95a81c"}


def modelf(m):   # where the pipeline finds a module (vitarecomp.py Game.modelf): the game's own, then the firmware's, newest first
    cands = [GAME / "elf" / f"{m}.suprx.elf"]
    for sub in ("os0/us", "vs0/sys/external"):
        cands += sorted((Path(p) for p in (LIB / "firmware").glob(f"*/{sub}/{m}.suprx.elf")), reverse=True)
    for f in cands:
        if f.is_file(): return f
    sys.exit(f"module {m} not found (firmware not added? run the setup again)")


def run(rate, script, *args):
    subprocess.run([sys.executable, str(NATIV / "recompiler" / f"{script}.py"), *map(str, args)], check=True, cwd=rate)


def recompile(rate, patch, fps):
    rate.mkdir(parents=True, exist_ok=True)
    for old in rate.glob("game60_part*.c"): old.unlink()
    elf = bytearray(ELF.read_bytes())
    if hashlib.sha256(patch.read_bytes().replace(b"\r\n", b"\n")).hexdigest() != PATCH_SHA256[fps]:
        sys.exit(f"Unexpected patch file. Restore the original {patch.name}.")
    if elf[:5] != b"\x7fELF\x01": sys.exit("Expected an ELF32 image")
    seg, off, addr, _, size = struct.unpack_from("<5I", elf, struct.unpack_from("<I",elf,28)[0])
    if seg != 1 or addr != 0x81000000 or off + size > len(elf): sys.exit("Unexpected game segment")
    # Check the original Thumb BL instructions to the FPS setter before applying any edit.
    for pos in (0x3F9A6, 0x7E6B8):
        a,b = struct.unpack_from("<HH",elf,off+pos)
        sign = (a >> 10) & 1
        i1 = 1 ^ ((b >> 13) & 1) ^ sign
        i2 = 1 ^ ((b >> 11) & 1) ^ sign
        delta = -(sign<<24) + (i1<<23) + (i2<<22) + ((a&1023)<<12) + ((b&2047)<<1)
        if a & 0xf800 != 0xf000 or b & 0xd000 != 0xd000 or pos+4+delta != 0xa2ce:
            sys.exit(f"Incompatible FPS setter call at {pos:#x}. Verify the source game version and patch compatibility.")
    edits, section = {}, {}
    over = False   # after "## 120 FPS" the 120 FPS patch replaces bytes of the 60 FPS part
    for line in patch.read_text(encoding="utf-8-sig").splitlines():
        if line.startswith("## 120 FPS"): over, section = True, {}
        line = line.partition("#")[0].strip()
        if not line: continue
        pos, code = line.split(None, 1)
        assert pos.startswith("0:0x"), line
        p = int(pos[2:], 16); data = bytes.fromhex(code)
        assert 0 <= p and p + len(data) <= size, line
        for i, b in enumerate(data):
            if p+i in section: sys.exit(f"Overlapping patch at {p+i:#x}")
            section[p + i] = edits[p + i] = b
        elf[off + p:off + p + len(data)] = data
    print(f"  {fps} FPS patch: {len(edits)} bytes", flush=True)
    (rate / "patched.elf").write_bytes(elf)
    links = []
    for i, m in enumerate(modules()): links += ["--link", f"{modelf(m)}@{0x88000000 + i * 0x1000000:#x}"]
    run(rate, "analyze", "patched.elf", "patched.json", *links)
    j = json.loads((rate / "patched.json").read_bytes())
    data = bytes.fromhex(j["blocks"][0]["bytes"])
    bad = [hex(p) for p, b in edits.items() if data[p] != b]
    if bad: sys.exit(f"patched bytes missing from the analysis: {bad[:10]}")
    orig = json.loads((GAME / "analysis" / "eboot.data.json").read_bytes())
    base = bytearray.fromhex(orig["blocks"][0]["bytes"])
    for k, v in edits.items(): base[k] = v
    if data != bytes(base) or j["blocks"][1:] != orig["blocks"][1:]: sys.exit("the patched memory differs from the original outside the patch")
    print("  memory matches the original outside the patch", flush=True)
    run(rate, "mkimage", "patched.json", "game60.img", "patched.elf")
    run(rate, "recomp", "patched.json", "game60.c", "--split", "16")


def main():
    RATE.mkdir(parents=True, exist_ok=True)
    stamp = RATE / ".dual-fps-v1"
    outs = [RATE / "game60.img", RATE / "game60.c", RATE / "game60_part_fps.c", stamp]
    inputs = [PATCH60, PATCH120, ELF, Path(__file__), Path(__file__).with_name("dual_fps.py")]
    if not sys.platform.startswith("linux") and all(o.exists() for o in outs) and min(o.stat().st_mtime for o in outs) > max(p.stat().st_mtime for p in inputs):
        print("  60 and 120 FPS code up to date"); return
    stamp.unlink(missing_ok=True)
    recompile(RATE, PATCH60, 60)
    recompile(RATE120, PATCH120, 120)
    merge(RATE, RATE120)
    stamp.touch()


if __name__ == "__main__":
    main()
