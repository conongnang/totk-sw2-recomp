# Make a worktree for one line of TotK work: branch fix/<name> from -Base (main), at <checkout>\..\totk-sw2-wt\<name>,
# with the repository's tools linked and a work\ folder ready for runs (docs/totk/progress.md, "Profiles").
#
#   & .\scripts\totk_worktree.ps1 -Name shaders [-Base main]
#
# The new work\ gets, from this checkout's work\: the pristine test save (saves\totk-current), profile-totk holding a
# copy of it, profile-m1 (the opening's save: the title shows Continue), an empty profile-nosave, and branch-tools\.
# Never profile-play (the user's own play). The worktree builds its own builder and game (scripts\totk_build.ps1
# -Builder) and runs with its own copy of scripts\totk_run.ps1; the GPU and build locks are shared by all worktrees.
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [string]$Base = 'main'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$from = Join-Path $root 'work'
$path = Join-Path (Split-Path -Parent $root) "totk-sw2-wt\$Name"
$reuse = (Test-Path $path) -and (Test-Path (Join-Path $path '.git'))
if ((Test-Path $path) -and -not $reuse) { Write-Output "$path exists already"; exit 1 }
if (-not $reuse) {
    # (in steps: the branch, a worktree without its checkout, then the checkout run here. Git's own worktree add starts
    # the checkout as a child git, which on this PC failed silently with exit 255 at times, 2026-12-04)
    & git -C $root branch "fix/$Name" $Base
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & git -C $root worktree add --no-checkout $path "fix/$Name"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
# (the checkout, once: a worktree has no index until one finished, and one that has may hold work not committed)
$index = (& git -C $path rev-parse --path-format=absolute --git-path index).Trim()
if (Test-Path $index) {
    Write-Output "$path is checked out already: its files are left as they are"
} else {
    & git -C $path reset -q --hard
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
Push-Location $path
try {
    $py = if (Test-Path 'C:\Python314\python.exe') { 'C:\Python314\python.exe' } else { 'python' }
    & $py -I scripts/dev.py tools | Out-Null
    if ($LASTEXITCODE -ne 0) { Write-Output "the tools were not linked (scripts/dev.py tools, exit $LASTEXITCODE)" }
} finally { Pop-Location }
$work = Join-Path $path 'work'
New-Item -ItemType Directory -Force (Join-Path $work 'saves') | Out-Null
# (what is there already stays: Copy-Item -Recurse puts a folder inside one of its name, not over it)
function Copy-Missing([string]$src, [string]$dst) { if (-not (Test-Path $dst)) { Copy-Item -Recurse $src $dst } }
Copy-Missing (Join-Path $from 'saves\totk-current') (Join-Path $work 'saves\totk-current')
foreach ($p in @('profile-totk', 'profile-m1', 'profile-nosave')) {
    $src = Join-Path $from $p
    $dst = Join-Path $work $p
    New-Item -ItemType Directory -Force (Join-Path $dst 'saves') | Out-Null
    foreach ($f in @('profile.json', 'trust.json', 'settings')) {
        if (Test-Path (Join-Path $src $f)) { Copy-Missing (Join-Path $src $f) (Join-Path $dst $f) }
    }
}
Copy-Missing (Join-Path $from 'saves\totk-current\save') (Join-Path $work 'profile-totk\saves\save')
foreach ($d in @('save', 'save-work')) {
    $s = Join-Path $from "profile-m1\saves\$d"
    if (Test-Path $s) { Copy-Missing $s (Join-Path $work "profile-m1\saves\$d") }
}
if (Test-Path (Join-Path $from 'branch-tools')) { Copy-Missing (Join-Path $from 'branch-tools') (Join-Path $work 'branch-tools') }
Write-Output "worktree $path on fix/$Name, work\ ready; build it with: & .\scripts\totk_build.ps1 -Builder"
