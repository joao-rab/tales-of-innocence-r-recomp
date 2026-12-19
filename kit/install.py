"""Capture stdout and stderr from every build stage, including native tools."""
import datetime, sys, os, subprocess, traceback
from pathlib import Path
def main():
    kit = Path(__file__).resolve().parent
    logs = kit.parent / "logs"
    try:
        logs.mkdir(exist_ok=True)
        path = logs / datetime.datetime.now().strftime("install-%Y%m%d-%H%M%S-%f.log")
        log = path.open("x", encoding="utf-8", buffering=1)
    except OSError as exc:
        print(f"ERROR: cannot write setup log: {exc}",flush=True)
        return 1
    with log:
        def emit(line):
            log.write(line)
            print(line, end="", flush=True)
        emit(f"Setup log: {path}\nPython {sys.version}\n")
        try:
            with subprocess.Popen([sys.executable,"-X","utf8","-u",str(kit/"build.py"),*sys.argv[1:]],
                    stdout=subprocess.PIPE,stderr=subprocess.STDOUT,env=dict(os.environ,PYTHONUTF8="1",PYTHONUNBUFFERED="1"),
                    text=True,encoding="utf-8",errors="replace") as child:
                for line in child.stdout: emit(line)
                code=child.wait()
        except Exception:
            emit(traceback.format_exc())
            code=1
        emit(f"{datetime.datetime.now().isoformat()} exit={code}\n")
        if code: emit(f"ERROR: {path}\n")
        return code
if __name__=="__main__": sys.exit(main())
