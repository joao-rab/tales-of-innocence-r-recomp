"""One program with both frame rates, switched while the game runs (Settings > Display).

The 60 FPS and the 120 FPS patch are recompiled separately (prepare_60fps.py). Only a few dozen functions differ:
merge() keeps the 60 FPS code, adds the 120 FPS version of each of those, and puts a switch in front of both. It
also lists the bytes that differ in guest memory, and updates the values the game has already stored.
"""
import json
import re
import sys

FUNC = re.compile(r"(?m)^void (fn_[0-9a-f]+)\(Cpu \*c\) \{\n(?s:.*?)^\}\n")
ENTRY = re.compile(r"\t\{0x([0-9a-f]{8})u, \(const void \*\)(fn_[0-9a-f]+)\},\n")
RESET = "#undef RSO\n#undef RSI\n#undef RECOMP_TR_SYNC\n#define RECOMP_TR_SYNC\n"
BATTLE_CTOR = "fn_8103f804"   # the battle object's constructor: its address is kept for the time scale

# what the game holds in memory and would keep from the other mode (Japanese 1.00 addresses)
RUNTIME = r"""
static uint32_t fps_battle;   /* the last battle object made (its vtable says whether it is still one) */

static float rdf(uint32_t a) { uint32_t v = RD32(a); float f; memcpy(&f, &v, 4); return f; }
static void wrf(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); WR32(a, v); }

static void fps_apply(int on) {
	for (unsigned i = 0; i < sizeof fps_bytes / sizeof fps_bytes[0]; i++) WR8(fps_bytes[i].addr, on ? fps_bytes[i].b120 : fps_bytes[i].b60);
	uint32_t m = RD32(0x8117412cu);   /* the frame rate manager: 60 <-> 120 (30 stays 30) */
	if (m && RD32(m) == 0x81161d28u && rdf(m + 0x640) == (on ? 60.0f : 120.0f)) wrf(m + 0x640, on ? 120.0f : 60.0f);
	uint32_t p = RD32(0x8117423cu);   /* the pad: auto-repeat after 16, then every 10 units <-> 32 and 20 */
	if (p && RD32(p + 0x82c) == (on ? 16u : 32u)) { WR32(p + 0x82c, on ? 32 : 16); WR32(p + 0x830, on ? 20 : 10); }
	if (fps_battle && RD32(fps_battle) == 0x81162ee0u) wrf(fps_battle + 0x114, rdf(fps_battle + 0x114) * (on ? 0.5f : 2.0f));   /* time scale */
}
__attribute__((constructor)) static void fps_register(void) { display_fps_register(fps_apply); }
"""


def functions(rate):
    """{name: (part file, preamble, text, start, end)} of the recompiler's parts in this folder"""
    out = {}
    for path in sorted(rate.glob("game60_part[0-9]*.c")):
        source = path.read_text()
        last = None
        for m in FUNC.finditer(source):
            out[m[1]] = (path, source[last if last is not None else 0:m.start()], m[0], m.start(), m.end())
            last = m.end()
    return out


def merge(rate, rate120):
    a, b = functions(rate), functions(rate120)
    diff = sorted(k for k in a.keys() & b.keys() if a[k][2] != b[k][2])
    only120 = sorted(b.keys() - a.keys())
    if not diff or BATTLE_CTOR not in diff or len(diff) > 200:
        sys.exit(f"unexpected 60/120 FPS difference: {len(diff)} functions")

    def block(data):
        x, y = json.loads(data.read_bytes())["blocks"][0:2]
        return x
    m60 = bytes.fromhex(block(rate / "patched.json")["bytes"])
    block120 = block(rate120 / "patched.json")
    m120 = bytes.fromhex(block120["bytes"])
    base = block120["start"] if isinstance(block120["start"], int) else int(block120["start"], 0)
    if len(m60) != len(m120):
        sys.exit("the 60 and 120 FPS images differ in size")
    changed = [(base + i, x, y) for i, (x, y) in enumerate(zip(m60, m120)) if x != y]

    # the 60 FPS copies of the changed functions get a suffix; the plain name becomes the switch
    for path in sorted({a[k][0] for k in diff}):
        source = path.read_text()
        for name in sorted((k for k in diff if a[k][0] == path), key=lambda k: -a[k][3]):
            start = a[name][3]
            head = f"void {name}(Cpu *c)"
            if not source.startswith(head, start):
                sys.exit(f"{name} is not where expected")
            source = source[:start] + f"void {name}__60(Cpu *c)" + source[start + len(head):]
        path.write_text(source)

    out = ['#include <string.h>\n#include "game60.h"\n\nextern int recomp_fps120;\nvoid display_fps_register(void (*apply)(int on));\n']
    out += [f"void {k}__60(Cpu *c);\nvoid {k}__120(Cpu *c);\n" for k in diff]
    for name in diff + only120:
        _, preamble, text, _, _ = b[name]
        preamble = preamble[preamble.index("#"):] if "#" in preamble else ""
        preamble = "".join(line for line in preamble.splitlines(True) if not line.startswith("#include"))
        if name in diff:
            text = text.replace(f"void {name}(Cpu *c)", f"void {name}__120(Cpu *c)", 1)
        out.append(RESET + preamble + text)
    out.append(RESET)
    out.append("\nstatic const struct { uint32_t addr; uint8_t b60, b120; } fps_bytes[] = {\n")
    out += [f"\t{{{addr:#010x}u, {x:#04x}, {y:#04x}}},\n" for addr, x, y in changed]
    out.append("};\n" + RUNTIME)
    for name in diff:
        keep = "fps_battle = c->r[0]; " if name == BATTLE_CTOR else ""
        out.append(f"void {name}(Cpu *c) {{ {keep}if (recomp_fps120) {name}__120(c); else {name}__60(c); }}\n")
    (rate / "game60_part_fps.c").write_text("".join(out))

    # functions only the 120 FPS code has (moved routines): declared, and findable by address (vtables point to them)
    if only120:
        header = rate / "game60.h"
        header.write_text(header.read_text() + "".join(f"void {k}(Cpu *c);\n" for k in only120))
        main = rate / "game60.c"
        source = main.read_text()
        start = source.index("fn_list[]")
        end = source.index("\t{0, 0}\n};", start)
        table = ENTRY.findall(source[start:end])
        count = f"static RecompAddrMap fn_map = {{ fn_list, {len(table)} }};"
        if source.count(count) != 1:
            sys.exit("unexpected function table in the generated code")
        new = "".join(f"\t{{0x{k[3:]}u, (const void *){k}}},\n" for k in only120)
        source = source[:end] + new + source[end:]
        main.write_text(source.replace(count, f"static RecompAddrMap fn_map = {{ fn_list, {len(table) + len(only120)} }};"))
    print(f"  60/120 FPS switch: {len(diff)} functions in both versions, {len(only120)} more, {len(changed)} bytes", flush=True)
