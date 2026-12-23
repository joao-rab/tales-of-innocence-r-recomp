#!/usr/bin/env bash
# Run from any directory. Use a Bash array to keep file names intact.
set -Eeuo pipefail
umask 077
root="$(cd -- "$(dirname -- "$0")" && pwd -P)"
parent="$(dirname -- "$root")"
log_dir="$root/logs"
if [[ -n "${APPIMAGE:-}" ]]; then
    parent="$(dirname -- "$APPIMAGE")"
    log_dir="${XDG_STATE_HOME:-$HOME/.local/state}/tales-of-innocence-r-recomp/logs"
fi
name='TalesOfInnocenceR'
title='PCSG00009'
cache="${XDG_CACHE_HOME:-$HOME/.cache}/tales-nativ/0.1.6"
case "${1:-}" in
    --play)
        : "${RECOMPLAUNCHER_DATA:?}"
        cd -- "$RECOMPLAUNCHER_DATA/game" || exit 72
        [[ -f .ready && -x "./$name" ]] || exit 72
        exec "./$name";;
    --prepare)
        : "${RECOMPLAUNCHER_DATA:?}"
        unset PYTHONHOME PYTHONPATH
        nativ=''
        for arg in "$@"; do
            if [[ "$arg" == --nativ=* ]]; then nativ="${arg#*=}"; fi
        done
        [[ -n "$nativ" && -f "$nativ/pipeline/vitarecomp.py" ]] ||
            { echo 'wrong-input nativ Select Project Nativ v0.1.6.'; exit 2; }
        if [[ -z "${ATIV_LINUX_TOOLCHAIN:-}" && ! -x "$nativ/toolchain/bin/cc" && -x "$cache/toolchain/bin/cc" ]]; then
            export ATIV_LINUX_TOOLCHAIN="$cache/toolchain"
        fi
        for py in "$nativ/.venv/bin/python" "$nativ/python/bin/python3" "$nativ/python/bin/python" "$cache/venv/bin/python" python3; do
            if "$py" -B -c 'import capstone, Crypto, tomllib, sys; assert sys.version_info >= (3,11)' 2>/dev/null; then
                exec "$py" -B -u -X utf8 "$root/kit/launcher.py" "$@"
            fi
        done
        echo 'Install Python 3.11+ with the Nativ dependencies. See LINUX.md.'
        exit 2;;
esac
usage() {
    cat <<EOF
$name | Linux x86-64 | 60 FPS
bash Install.sh
bash Install.sh --nativ PATH --game PATH --pup FILE --license FILE --dest PATH [--keep]
bash Install.sh --nativ PATH --check [--bootstrap]
bash Install.sh --prepare --nativ=PATH --game=PATH --pup=FILE
bash Install.sh --play

No arguments: interactive setup. Licence may stay empty if the copy is decrypted or has sce_sys/package/work.bin.
--keep       Retain the build and link fs/app0 to it.
--check      Check dependencies without importing or launching a game.
--bootstrap  Build Nativ's pinned Linux toolchain in the user cache.
Missing Python modules are installed in a private virtual environment.
The launcher modes use RECOMPLAUNCHER_DATA for builds and game data.
EOF
}
case "${1:-}" in -h|--help) usage; exit 0;; esac
if [[ "$(uname -s)" != Linux || "$(uname -m)" != x86_64 ]]; then
    echo "Use Linux x86-64. See LINUX.md." >&2; exit 1
fi
nativ="${NATIV_HOME:-$parent/ProjectNativ}"
game="$parent/$title"
pup="$parent/PSP2UPDAT.PUP"
if [[ ! -f "$pup" && -f "$parent/PSVUPDAT.PUP" ]]; then pup="$parent/PSVUPDAT.PUP"; fi
dest="$parent/$name-Linux"
lic=''
check=0; keep=0; bootstrap=0; interactive=0
ask() {
    local answer
    read -r -p "$1 [$2] " answer
    printf '%s' "${answer:-$2}"
}
if (($# == 0)); then
    interactive=1
    echo "$name  /  Linux x86-64  /  60 FPS"
    nativ="$(ask 'Project Nativ' "$nativ")"
    game="$(ask 'Game folder' "$game")"
    pup="$(ask 'Firmware PUP' "$pup")"
    lic="$(ask 'Licence (work.bin or .rif, full path)' '')"
    dest="$(ask 'Installation folder' "$dest")"
    read -r -p 'Keep build files? [y/N] ' answer
    if [[ "$answer" == [yY]* ]]; then keep=1; fi
else
    while (($#)); do
        case "$1" in
            --nativ|--game|--pup|--license|--dest)
                [[ $# -ge 2 && -n "$2" ]] || { echo "Missing path for $1" >&2; exit 2; }
                case "$1" in
                    --nativ) nativ="$2";; --game) game="$2";; --pup) pup="$2";;
                    --license) lic="$2";; --dest) dest="$2";;
                esac
                shift 2;;
            --keep) keep=1; shift;;
            --check) check=1; shift;;
            --bootstrap) bootstrap=1; shift;;
            *) echo "Unknown argument: $1" >&2; usage; exit 2;;
        esac
    done
fi
mkdir -p "$log_dir"
log="$log_dir/install-linux-$(date +%Y%m%d-%H%M%S)-$$.log"
exec > >(tee -a "$log") 2>&1
echo "Setup log: $log"
trap 'code=$?; echo "exit=$code"; exit "$code"' EXIT
[[ -f "$nativ/pipeline/vitarecomp.py" && -f "$nativ/version.txt" ]] || { echo "Missing Project Nativ. See LINUX.md."; exit 1; }
nativ="$(cd -- "$nativ" && pwd -P)"
[[ "$(tr -d '[:space:]' < "$nativ/version.txt")" == v0.1.6 ]] || { echo "Requires Project Nativ v0.1.6"; exit 1; }
export PYTHONDONTWRITEBYTECODE=1 PYTHONUTF8=1 PYTHONUNBUFFERED=1
unset PYTHONHOME PYTHONPATH
python=''
for candidate in "$nativ/.venv/bin/python" "$nativ/python/bin/python3" "$nativ/python/bin/python" "$cache/venv/bin/python" python3; do
    if "$candidate" -c 'import capstone, Crypto, tomllib, sys; assert sys.version_info >= (3,11)' 2>/dev/null; then
        python="$candidate"; break
    fi
done
if [[ -z "$python" ]]; then
    python3 -c 'import sys; assert sys.version_info >= (3,11)' || { echo 'Need Python 3.11+ and venv'; exit 1; }
    mkdir -p "$cache"
    python3 -m venv "$cache/venv"
    python="$cache/venv/bin/python"
    "$python" -m pip install -r "$nativ/requirements.txt"
fi
if ((interactive)) && [[ -z "${ATIV_LINUX_TOOLCHAIN:-}" && ! -x "$nativ/toolchain/bin/cc" && ! -x "$cache/toolchain/bin/cc" ]] && ! pkg-config --exists sdl3 libavcodec libavutil zlib 2>/dev/null; then
    read -r -p 'Missing Linux build libraries. Download and build the Nativ toolchain? [y/N] ' answer
    if [[ "$answer" == [yY]* ]]; then bootstrap=1; fi
fi
if ((bootstrap)); then
    export ATIV_LINUX_TOOLCHAIN="$cache/toolchain"
    bash "$nativ/runtime/platform/linux/setup-toolchain.sh"
elif [[ -z "${ATIV_LINUX_TOOLCHAIN:-}" && ! -x "$nativ/toolchain/bin/cc" && -x "$cache/toolchain/bin/cc" ]]; then
    export ATIV_LINUX_TOOLCHAIN="$cache/toolchain"
fi
args=(--nativ "$nativ")
if ((check)); then
    args+=(--check)
else
    args+=(--game "$game" --pup "$pup" --dest "$dest")
    if [[ -n "$lic" ]]; then args+=(--license "$lic"); fi
    if ((keep)); then args+=(--keep); fi
fi
"$python" -B -X utf8 "$root/kit/linux_build.py" "${args[@]}"

