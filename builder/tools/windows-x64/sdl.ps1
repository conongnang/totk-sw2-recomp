# windows-x64/sdl as TotK NS2E ships it: SDL3.dll built from SDL's own source with third_party/sdl2/flydigi.patch, and SDL2.dll,
# sdl2-compat's own win32-x64 release as tools.lock's sdl has it (tools\sdl), in one .tar.zst for tools.lock.
#
#   powershell -File builder\tools\windows-x64\sdl.ps1 -Work <an empty folder> [-Msys C:\msys64\ucrt64\bin]
#
# SDL's own SDL3.dll of this version leaves a Flydigi Apex 6 without any input once Flydigi's program lets other programs take
# it over (issue 38): SDL has the fix since 2026-12-29, and no release has it yet as of 3.4.22. With the first one that has:
# back to its own DLL (sdl.sh), and this file and the patch go.
#
# Needs tools\llvm-mingw and tools\sdl (python -I scripts\dev.py tools), and cmake, ninja, windres and patch of MSYS2 (-Msys, and its usr\bin). Not in
# the DLL: SDL's GameInput driver, which needs Microsoft's header. SDL uses it by itself only for guitars and drum kits.
# The pins are pins.sh's. The archive's bytes are the same for the same DLLs; the DLL's own hold its link time.
param([Parameter(Mandatory = $true)][string]$Work, [string]$Msys = 'C:\msys64\ucrt64\bin', [int]$Jobs = 12, [string]$Python = 'python')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$pins = @{}
Get-Content (Join-Path $root 'builder\tools\pins.sh') | ForEach-Object { if ($_ -match '^(SDL3?\w*|SDL2_\w+)=(\S+)$') { $pins[$Matches[1]] = $Matches[2] } }
New-Item -ItemType Directory -Force $Work | Out-Null
$Work = (Resolve-Path $Work).Path
function Get-Pinned([string]$url, [string]$name, [string]$sha) {
    $to = Join-Path $Work $name
    if (-not (Test-Path $to)) { Invoke-WebRequest -UseBasicParsing $url -OutFile $to }
    $got = (Get-FileHash $to -Algorithm SHA256).Hash.ToLower()
    if ($got -ne $sha) { throw "$name is $got, not the pinned $sha" }
    return $to
}
$v = $pins.SDL3_VER; $c = $pins.SDL2_COMPAT_VER
$source = Get-Pinned "https://github.com/libsdl-org/SDL/releases/download/release-$v/SDL3-$v.tar.gz" "SDL3-$v.tar.gz" $pins.SDL3_SOURCE_SHA256
$src = Join-Path $Work "SDL3-$v"; $build = Join-Path $Work 'build'; $out = Join-Path $Work 'sdl'
foreach ($d in $src, $build, $out) { if (Test-Path $d) { Remove-Item -Recurse -Force $d } }
$mingw = Join-Path $root 'tools\llvm-mingw\bin'
$env:PATH = "$mingw;$Msys;$(Join-Path (Split-Path (Split-Path $Msys)) 'usr\bin');$env:PATH"
$ErrorActionPreference = 'Continue'   # (a native program's words on stderr are no error)
& "$env:SystemRoot\System32\tar.exe" -xzf $source -C $Work; if ($LASTEXITCODE) { throw 'the source did not unpack' }
Push-Location $src; & patch -p1 --binary -i (Join-Path $root 'third_party\sdl2\flydigi.patch'); $code = $LASTEXITCODE; Pop-Location
if ($code) { throw 'the patch does not apply' }
$m = $mingw.Replace('\', '/'); $u = $Msys.Replace('\', '/')   # (cmake reads a backslash as an escape)
& "$Msys\cmake.exe" -S $src -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_MAKE_PROGRAM=$u/ninja.exe" "-DCMAKE_C_COMPILER=$m/x86_64-w64-mingw32-clang.exe" `
    "-DCMAKE_CXX_COMPILER=$m/x86_64-w64-mingw32-clang++.exe" "-DCMAKE_RC_COMPILER=$u/windres.exe" -DCMAKE_SHARED_LINKER_FLAGS=-s `
    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_INSTALL=OFF | Select-Object -Last 3
if ($LASTEXITCODE) { throw 'cmake stopped' }
& "$Msys\ninja.exe" -C $build -j $Jobs | Select-Object -Last 2; if ($LASTEXITCODE) { throw 'ninja stopped' }
New-Item -ItemType Directory $out | Out-Null
Copy-Item (Join-Path $build 'SDL3.dll') $out
Copy-Item (Join-Path $root 'tools\sdl\SDL2.dll') $out -ErrorAction Stop
$archive = Join-Path $Work "sdl-windows-x64-$v-flydigi-compat-$c.tar.zst"
@'
import io, sys, tarfile
from compression import zstd
folder, to = sys.argv[1:]
raw = io.BytesIO()
with tarfile.open(fileobj=raw, mode="w", format=tarfile.USTAR_FORMAT) as t:
    for name in ("SDL2.dll", "SDL3.dll"):
        data = open(f"{folder}/{name}", "rb").read()
        i = tarfile.TarInfo(name)
        i.size, i.mode = len(data), 0o644
        t.addfile(i, io.BytesIO(data))
open(to, "wb").write(zstd.compress(raw.getvalue(), level=19))
'@ | Set-Content -Encoding ascii (Join-Path $Work 'pack.py')
& $Python -I (Join-Path $Work 'pack.py') $out $archive; if ($LASTEXITCODE) { throw 'not packed (Python 3.14 has compression.zstd)' }
$sha = (Get-FileHash $archive -Algorithm SHA256).Hash.ToLower()
"tool sdl $v-flydigi-compat-$c windows-x64 $sha $((Get-Item $archive).Length) tools/sdl - <where it is put>/$(Split-Path -Leaf $archive)"
