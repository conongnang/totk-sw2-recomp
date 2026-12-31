# Run one command in a build slot: for a cargo build, cargo test or another heavy compile outside totk_build.ps1.
#
#   & D:\git\totk-sw2-recomp\scripts\totk_slot.ps1 -Command 'python -I scripts/dev.py cargo -- test -p build-core' [-Root <worktree>]
#       [-Jobs 12] [-WaitMinutes 60]
#
# The two slots are the ones totk_build.ps1 takes, shared by the checkout and all its worktrees: with several agents at work, a
# cargo of each beside two game builds runs this PC (32 threads, 32 GB) out of memory. The command runs in -Root with
# totk_env.ps1's tools and CARGO_BUILD_JOBS set to -Jobs. Never put totk_build.ps1 in it: that takes a slot of its own, and two
# of these waiting for each other's would never end. Exit code: the command's (2: no slot).
param(
    [Parameter(Mandatory = $true)][string]$Command,
    [string]$Root = '',
    [int]$Jobs = 12,
    [int]$WaitMinutes = 60
)
$ErrorActionPreference = 'Stop'
if ($Command -match 'totk_build\.ps1') { Write-Output 'totk_build.ps1 takes a build slot itself: run it directly'; exit 1 }
if (-not $Root) { $Root = Split-Path -Parent $PSScriptRoot }
$Root = (Resolve-Path $Root).Path
. (Join-Path $PSScriptRoot 'totk_env.ps1')
$slots = @(0, 1 | ForEach-Object { New-Object System.Threading.Mutex($false, "Local\totk-sw2-recomp-build-$_") })
$index = -1
try {
    $index = [System.Threading.WaitHandle]::WaitAny([System.Threading.WaitHandle[]]$slots, [TimeSpan]::FromMinutes($WaitMinutes))
} catch {
    # (a holder that ended without releasing its slot: the slot is ours now)
    $e = $_.Exception
    if ($e -isnot [System.Threading.AbandonedMutexException]) { $e = $e.InnerException }
    if ($e -is [System.Threading.AbandonedMutexException]) { $index = $e.MutexIndex } else { throw }
}
if ($index -lt 0 -or $index -eq [System.Threading.WaitHandle]::WaitTimeout) {
    Write-Output "no build slot was free within $WaitMinutes min; not run"
    exit 2
}
$code = 1
$jobsBefore = $env:CARGO_BUILD_JOBS
Push-Location $Root
try {
    Write-Output "build slot $index taken at $(Get-Date -Format HH:mm:ss)"
    $env:CARGO_BUILD_JOBS = "$Jobs"
    $ErrorActionPreference = 'Continue'   # (a native program's progress on stderr is no error)
    $global:LASTEXITCODE = 0
    Invoke-Expression $Command
    $code = $global:LASTEXITCODE
} finally {
    Pop-Location
    $env:CARGO_BUILD_JOBS = $jobsBefore
    $slots[$index].ReleaseMutex()
    foreach ($m in $slots) { $m.Dispose() }
}
exit $code
