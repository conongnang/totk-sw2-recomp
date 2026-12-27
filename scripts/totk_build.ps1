# Build TotK's game folder (and, with -Builder, the builder first) from this checkout or worktree, in one of two build
# slots shared by the checkout and all its worktrees (docs/totk/progress.md, "Build").
#
#   & .\scripts\totk_build.ps1 [-Builder] [-NoPrepare] [-Jobs 16] [-Log work\build-last.log] [-WaitMinutes 60]
#
# Several agents build at once on this PC (32 threads, 32 GB): a game build from nothing runs up to -Jobs compilers,
# some of them on 30 MB units, so more than two builds at once run out of memory. The slots are two named mutexes;
# Windows frees one when its holder ends, so a killed build never leaves a slot taken. The game folder is work\game,
# the build's work folder work\build, the log -Log (the last lines are printed). The shaders are prepared at the build
# (since fix/prepare the game's first start then loads them: 0.2 s before the title instead of 44.6 s, and the
# pipelines this PC's play recorded are prepared too); -NoPrepare leaves that out (--no-prepare-shaders: 40-60 s less
# after a translator change, the first start translating instead). The builder runs with LOCALAPPDATA set to
# work\localappdata, so its shader store and pipeline lists are the ones the runs use and nothing is written under the
# real %LOCALAPPDATA%. Rust, the compilers and Python are the portable ones in the project folder (totk_env.ps1).
# -Prepare is still taken (the default now). Exit code: the build's (2: no slot).
# The dump (-Game): TOTK_DUMP, else the first `....nup` path named in the main checkout's work\LOCAL.md (untracked:
# where the developer keeps their own dump, never in git).
param(
    [switch]$Builder,
    [switch]$Prepare,
    [switch]$NoPrepare,
    [int]$Jobs = 16,
    [string]$Log = '',
    [string]$Game = '',
    [string[]]$Extra = @(),
    [int]$WaitMinutes = 60
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'totk_env.ps1')
$work = Join-Path $root 'work'
if (-not $Game) { $Game = $env:TOTK_DUMP }
if (-not $Game) {
    $common = (& git -C $root rev-parse --path-format=absolute --git-common-dir).Trim()
    $local = Join-Path (Split-Path -Parent $common) 'work\LOCAL.md'
    if (Test-Path $local) {
        $m = [regex]::Match((Get-Content $local -Raw), '`([^`]+\.nup)`')
        if ($m.Success) { $Game = $m.Groups[1].Value }
    }
}
if (-not $Game) { Write-Output "no dump: pass -Game <dump>.nup, set TOTK_DUMP, or name it in work\LOCAL.md"; exit 1 }
New-Item -ItemType Directory -Force $work | Out-Null
if (-not $Log) { $Log = Join-Path $work 'build-last.log' }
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
    Write-Output "no build slot was free within $WaitMinutes min; not built"
    exit 2
}
$code = 0
try {
    Write-Output "build slot $index taken at $(Get-Date -Format HH:mm:ss); log $Log"
    Set-Content -Path $Log -Value '' -Encoding ascii
    # (a program of its own with its output in files: Windows PowerShell wraps a native program's redirected stderr in
    # error records)
    function Invoke-Logged([string]$exe, [string[]]$argv) {
        $line = ($argv | ForEach-Object { if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } }) -join ' '
        $p = Start-Process -FilePath $exe -ArgumentList $line -NoNewWindow -PassThru -WorkingDirectory $root `
            -RedirectStandardOutput "$Log.out" -RedirectStandardError "$Log.err"
        $null = $p.Handle   # (keeps the exit code readable after the wait)
        $p.WaitForExit()
        foreach ($f in @("$Log.out", "$Log.err")) {
            if (Test-Path $f) { Get-Content $f | Add-Content -Path $Log -Encoding ascii; Remove-Item $f }
        }
        return $p.ExitCode
    }
    if ($Builder) {
        $code = Invoke-Logged $TotkPython @('-I', 'scripts/dev.py', 'cargo', '--', 'build', '--release', '-p', 'longshot-builder', '-j', "$Jobs")
        Add-Content -Path $Log -Value "cargo exit $code" -Encoding ascii
        if ($code -ne 0) { Get-Content $Log -Tail 30; Write-Output "the builder did not build (exit $code)"; exit $code }
    }
    $exe = Join-Path $root 'target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe'
    $buildArgs = @('dev', 'build', '--game', $Game, '--out', (Join-Path $work 'game'), '--work', (Join-Path $work 'build'),
        '--root', $root, '--output', 'text', '--jobs', "$Jobs")
    if ($NoPrepare) { $buildArgs += '--no-prepare-shaders' }
    $buildArgs += $Extra
    $saved = [Environment]::GetEnvironmentVariable('LOCALAPPDATA')
    [Environment]::SetEnvironmentVariable('LOCALAPPDATA', (Join-Path $work 'localappdata'))
    try { $code = Invoke-Logged $exe $buildArgs }
    finally { [Environment]::SetEnvironmentVariable('LOCALAPPDATA', $saved) }
    Add-Content -Path $Log -Value "exit $code" -Encoding ascii
    Get-Content $Log -Tail 12
} finally {
    $slots[$index].ReleaseMutex()
    foreach ($m in $slots) { $m.Dispose() }
}
exit $code
