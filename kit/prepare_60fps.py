"""The 60 FPS copy of the game's code: the 60 FPS patch (kit/PCSG00009_60fps.txt) applied to the player's decrypted
eboot.bin, then analyzed and recompiled like the original (Nativ's recompiler).

    python kit/prepare_60fps.py

Reads library/decrypted/PCSG00009 (made by "vitarecomp add"); writes build/rate: patched.elf, patched.json,
game60.img (the patched memory image) and game60*.c (the generated C). Checks that only the patch's bytes changed.
Rebuilt for each opt-in install.
"""
import glob, hashlib, json, os, re, struct, subprocess, sys
from pathlib import Path
from kitpaths import NATIV, LIB, GAME, RATE, PATCH60, modules

ELF = GAME / "elf" / "eboot.bin.elf"


def modelf(m):   # where the pipeline finds a module (vitarecomp.py Game.modelf): the game's own, then the firmware's, newest first
    cands = [GAME / "elf" / f"{m}.suprx.elf"]
    for sub in ("os0/us", "vs0/sys/external"):
        cands += sorted((Path(p) for p in (LIB / "firmware").glob(f"*/{sub}/{m}.suprx.elf")), reverse=True)
    for f in cands:
        if f.is_file(): return f
    sys.exit(f"module {m} not found (firmware not added? run the setup again)")


def run(script, *args):
    subprocess.run([sys.executable, str(NATIV / "recompiler" / f"{script}.py"), *map(str, args)], check=True, cwd=RATE)


def main():
    RATE.mkdir(parents=True, exist_ok=True)
    elf = bytearray(ELF.read_bytes())
    if hashlib.sha256(PATCH60.read_bytes()).hexdigest() != "59e4c4d024c887c63b93c57e81e21d81ca516111e154a0f912414ffff2067aac":
        sys.exit("Unexpected patch file. Restore the original PCSG00009 patch.")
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
    edits = {}
    for line in PATCH60.read_text(encoding="utf-8-sig").splitlines():
        line = line.partition("#")[0].strip()
        if not line: continue
        pos, code = line.split(None, 1)
        assert pos.startswith("0:0x"), line
        p = int(pos[2:], 16); data = bytes.fromhex(code)
        assert 0 <= p and p + len(data) <= size, line
        for i, b in enumerate(data):
            if p+i in edits: sys.exit(f"Overlapping patch at {p+i:#x}")
            edits[p + i] = b
        elf[off + p:off + p + len(data)] = data
    print(f"  60 FPS patch: {len(edits)} bytes", flush=True)
    (RATE / "patched.elf").write_bytes(elf)
    links = []
    for i, m in enumerate(modules()): links += ["--link", f"{modelf(m)}@{0x88000000 + i * 0x1000000:#x}"]
    run("analyze", "patched.elf", "patched.json", *links)
    j = json.loads((RATE / "patched.json").read_bytes())
    data = bytes.fromhex(j["blocks"][0]["bytes"])
    bad = [hex(p) for p, b in edits.items() if data[p] != b]
    if bad: sys.exit(f"patched bytes missing from the analysis: {bad[:10]}")
    orig = json.loads((GAME / "analysis" / "eboot.data.json").read_bytes())
    base = bytearray.fromhex(orig["blocks"][0]["bytes"])
    for k, v in edits.items(): base[k] = v
    if data != bytes(base) or j["blocks"][1:] != orig["blocks"][1:]: sys.exit("the patched memory differs from the original outside the patch")
    print("  memory matches the original outside the patch", flush=True)
    run("mkimage", "patched.json", "game60.img", "patched.elf")
    run("recomp", "patched.json", "game60.c", "--split", "16")


if __name__ == "__main__":
    main()
