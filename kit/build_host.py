"""Link the 60 FPS game with the standalone runtime."""
import concurrent.futures, os, shutil, subprocess, sys, tempfile
from pathlib import Path
from kitpaths import NATIV, KITDIR, RECOMP, RATE, MERGED as M, EXE as OUT, launch
PLAY_ENV, PLAY_ARGS = launch()

RT = NATIV / "runtime"
OBJ = M / "fps60"
WIN_HOST = os.name == "nt"
X = ".exe" if WIN_HOST else ""

TC = Path(os.environ.get("ATIV_WIN_TOOLCHAIN") or "")
LM = Path(os.environ.get("LLVM_MINGW") or TC / "llvm-mingw")
CC = str(LM / "bin" / ("x86_64-w64-mingw32-clang" + X))
CXX = str(LM / "bin" / ("x86_64-w64-mingw32-clang++" + X))
SDLW = TC / "SDL3" / "x86_64-w64-mingw32"


def pipeline_objects():   # the pipeline's build of the game (vitarecomp build): obj_win_<cpu>, the newest with game.o
    ds = sorted((d for d in RECOMP.glob("obj_win*") if (d / "game.o").exists()), key=lambda d: (d / "game.o").stat().st_mtime)
    if not ds: sys.exit(f"no build of the game in {RECOMP} (obj_win*/game.o): run the setup first")
    d = ds[-1]
    cpu = d.name[len("obj_win_"):] if d.name.startswith("obj_win_") else ""
    return d, ([] if not cpu or cpu == "generic" else ["-march=" + cpu])


PIPELINE, CPUF = pipeline_objects()
INCLUDES = []
for d in ("core", "gfx", "audio", "media", "input", "net", "ui", "platform", "debug"): INCLUDES += ["-I", str(RT / d)]
INCLUDES += ["-I", str(NATIV / "recompiler"), "-I", str(NATIV)]
WINF = ["-D_FILE_OFFSET_BITS=64", "-D_POSIX_THREAD_SAFE_FUNCTIONS", "-include", str(RT / "platform" / "win32_compat.h"), "-I", str(TC / "zlib" / "include")]
FLAGS = ["-O2", "-ffp-contract=off"] + CPUF + ["-w"] + INCLUDES + WINF
SDLC = ["-I" + str(SDLW / "include")]
AVC = ["-DRECOMP_AVCODEC", "-I" + str(TC / "ffmpeg" / "include")]
HOST = ("main hle libc io sysmem apputil trophy fios psarc gxp_index kernel gpu video audiodec audioin display gesture gxm_sony usse usse_spirv gfx_soft gfx_gpu "
        "gfx_dispatch gfx_coverage gfx_capture guestwatch texrepl metrics hwstats settings hooks motion window gpulock ngs stallprof waitstats memscan jpeg camera post "
        "ssao fsr/fsr framegen/framegen net np http sha1 ssl_local online/m2_server online/m2_wire online/m2_rooms online/m2_proxy online/discovery online/basic_msg online/stun online/overlay online/dht online/upnp online/aes128 online/status online/crypto "
        "platform_win32 win32_compat").split()


def part(name):
    hits = [p for p in RT.rglob(Path(name).name + ".c") if p.as_posix().endswith(name + ".c")]
    if len(hits) != 1: sys.exit(f"runtime source {name}: {hits}")
    return hits[0]


def deps_newer(o, src):
    """True when o is missing or older than its source or any header in its .d"""
    if not o.exists(): return True
    t = o.stat().st_mtime
    d = Path(str(o) + ".d")
    if not d.exists(): return True
    body = d.read_text(errors="replace").replace("\\\n", " ").split(": ", 1)[-1]
    for f in [src] + [Path(f.replace("\0", " ")) for f in body.replace("\\ ", "\0").split() if f]:
        try:
            if Path(f).stat().st_mtime > t: return True
        except OSError:
            return True
    return False


def compile_all(jobs):
    work = []
    (OBJ / "host").mkdir(parents=True, exist_ok=True)
    for name in HOST:
        s = part(name)
        o = OBJ / "host" / (s.relative_to(RT).as_posix().replace("/", "_")[:-2] + ".o")
        # main.c: what the program needs to play, built in (opened with no arguments, it runs from its own folder)
        envdef = [f'-DRECOMP_BUILTIN_ENV="{PLAY_ENV}"', f'-DRECOMP_DEFAULT_ARGS="{PLAY_ARGS}"'] if name == "main" else []
        cmdf = Path(str(o) + ".cmd"); cmd = " ".join(envdef)
        if deps_newer(o, s) or (cmdf.read_text() if cmdf.exists() else "") != cmd:
            cmdf.write_text(cmd)
            work.append([CC, "-c"] + FLAGS + envdef + ["-Wall"] + SDLC + AVC + [str(s), "-MMD", "-MF", str(o) + ".d", "-o", str(o)])
    imo = OBJ / "imgui"; imo.mkdir(parents=True, exist_ok=True)
    for f in PIPELINE.joinpath("imgui").glob("*.o"):
        if f.name != "overlay.o" and not (imo / f.name).exists(): shutil.copy2(f, imo / f.name)
    imgui = NATIV / "third_party" / "imgui"
    ov = RT / "ui" / "overlay.cpp"; o = imo / "overlay.o"
    if deps_newer(o, ov):
        work.append([CXX, "-c", "-O2", "-std=c++17", "-w", "-I", str(imgui), "-I", str(imgui / "backends")] + INCLUDES + SDLC
                    + ["-D_FILE_OFFSET_BITS=64", "-include", str(RT / "platform" / "win32_compat.h"), str(ov), "-MMD", "-MF", str(o) + ".d", "-o", str(o)])
    (OBJ / "parts").mkdir(exist_ok=True)
    for src in [RATE / "game60.c", *sorted(RATE.glob("game60_part*.c"))]:
        o = OBJ / "parts" / (src.stem + ".o")
        work.append([CC, "-c"] + FLAGS + ["-I", str(RATE), str(src), "-MMD", "-MF", str(o)+".d", "-o", str(o)])
    def run(argv):   # (into a temporary folder, then copied over the old object)
        out = argv[-1]
        with tempfile.TemporaryDirectory() as td:
            t = os.path.join(td, os.path.basename(out))
            r = subprocess.run(argv[:-1] + [t])
            if r.returncode: return argv[argv.index("-MMD") - 1]
            shutil.copyfile(t, out)
            print(f"  compiled {Path(argv[argv.index('-MMD') - 1]).name}", flush=True)
    if work: print(f"  compiling {len(work)} files ({jobs} at once; the game's parts take a few minutes)", flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as ex:
        failed = [f for f in ex.map(run, work) if f]
    if failed: sys.exit("did not compile: " + ", ".join(Path(f).name for f in failed))


def memory_jobs():   # one compile per 2 GB of RAM (a game part takes ~1-2 GB), at most one per CPU
    try:
        import ctypes
        class MS(ctypes.Structure): _fields_ = [("l", ctypes.c_ulong), ("load", ctypes.c_ulong), ("total", ctypes.c_ulonglong), ("avail", ctypes.c_ulonglong)] + [(f"x{i}", ctypes.c_ulonglong) for i in range(5)]
        ms = MS(); ms.l = ctypes.sizeof(MS)
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(ms)); gb = ms.total // (1 << 30)
    except Exception:
        gb = 8
    return max(1, min(gb // 2, os.cpu_count() or 2))


def main():
    for t in (CC, CXX):
        if not Path(t).exists(): sys.exit(f"missing {t} (ATIV_WIN_TOOLCHAIN / LLVM_MINGW)")
    compile_all(int(os.environ.get("JOBS") or memory_jobs()))
    game = [OBJ / "parts" / (s.stem + ".o") for s in [RATE / "game60.c", *sorted(RATE.glob("game60_part*.c"))]]
    if len(game)<2: sys.exit("Game objects missing")
    others = sorted(f for f in PIPELINE.glob("*.o") if not f.name.startswith(("game", "check")))
    hobjs = sorted((OBJ / "host").glob("*.o")) + sorted((OBJ / "imgui").glob("*.o"))
    ff = TC / "ffmpeg" / "lib"
    link = ([CC] + FLAGS + [str(p) for p in hobjs + game + others]
            + [str(SDLW / "lib" / "libSDL3.dll.a"), str(ff / "libavcodec.a"), str(ff / "libavutil.a"), "-lole32", "-luser32", "-lbcrypt", "-lc++",
               "-L" + str(TC / "zlib" / "lib"), "-lz", "-lpthread", "-lwinmm", "-lws2_32", "-lpdh", "-static", "-mwindows", "-Wl,--error-limit=0", "-o"])   # (-mwindows: no console window; the log goes to logs\session.log)
    print(f"  linking {len(hobjs)} runtime + {len(game)} game + {len(others)} module objects", flush=True)
    with tempfile.TemporaryDirectory() as td:
        exe = Path(td) / OUT.name
        rsp = Path(td) / "link.rsp"
        rsp.write_text("\n".join('"'+str(arg).replace(chr(92),'/')+'"' for arg in link[1:]+[str(exe)]), encoding="utf-8")
        if subprocess.run([CC,"@"+str(rsp)]).returncode: sys.exit("link failed")
        shutil.copyfile(exe, OUT)
    shutil.copyfile(RATE / "game60.img", RECOMP / "game60.img")
    if not (RECOMP / "SDL3.dll").exists(): shutil.copy2(SDLW / "bin" / "SDL3.dll", RECOMP / "SDL3.dll")
    print(f"built {OUT}")


if __name__ == "__main__":
    main()
