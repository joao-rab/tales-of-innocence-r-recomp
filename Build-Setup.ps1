param([Parameter(Mandatory=$true)][string]$Nativ)
$ErrorActionPreference = 'Stop'
$bin = Join-Path (Resolve-Path -LiteralPath $Nativ) 'toolchain/llvm-mingw/bin'
$cc = Join-Path $bin 'x86_64-w64-mingw32-clang.exe'
$rc = Join-Path $bin 'x86_64-w64-mingw32-windres.exe'
$exe = Join-Path $PSScriptRoot 'TalesOfInnocenceR-Setup.exe'
Push-Location (Join-Path $PSScriptRoot 'kit/setup')
try {
    & $rc setup.rc -O coff -o setup.res
    if ($LASTEXITCODE) { throw 'Resource compilation failed' }
    & $cc -O2 -Wall -municode -mwindows setup.c setup.res -o $exe -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid -static
    if ($LASTEXITCODE) { throw 'Setup compilation failed' }
    Write-Output "Built $exe"
} finally {
    Pop-Location
}
