# One time-capped TotK run from an agent's shell (docs/totk/progress.md, "How to start the game").
#
#   & .\scripts\totk_run.ps1 -Name m2a -Seconds 90 [-Profile profile-m1] [-Pristine] [-Shots] [-ShotEvery 120]
#       [-Env @{HOS_NVN_STRICT='1'}] [-WaitMinutes 40]
#
# The PC has one GPU, so one game runs at a time (AGENTS.md). The script first takes the GPU lock, a named mutex shared
# by this checkout and every worktree of it, so runs from several agents queue instead of failing; Windows frees the
# mutex when its holder ends, so a killed run never leaves it held. Holding it, it also waits while a game runs (the
# user's own play takes no lock). It gives up after -WaitMinutes (exit 2): start a
# run that may wait in the background rather than block a shell.
# -Pristine puts the test save (work\saves\totk-current\save) back into the profile first, under the lock.
# It starts the builder's `game` command with a profile and a user folder under work\ (never %APPDATA%\Longshot), the
# window kept in the background, the game's log (stderr) in work\run-<name>.err, screenshots (game data, never
# committed) in work\shots-<name>\, then stops the builder it started by its PID after -Seconds (the game is in the
# builder's kill-on-close job and ends with it).
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [int]$Seconds = 90,
    [string]$Profile = 'profile-m1',
    [switch]$Pristine,
    [switch]$Shots,
    [int]$ShotEvery = 120,
    [hashtable]$Env = @{},
    [int]$WaitMinutes = 40
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$work = Join-Path $root 'work'
if ($Profile -eq 'profile-play') { Write-Output "profile-play is the user's own play: agents never run it"; exit 1 }
# A game on the GPU: longshot-game.exe, Longshot.exe, totk.exe, or a builder's `game` command starting one (a builder
# that builds uses no GPU, so the runs do not wait for the other worktrees' builds).
function Get-Busy {
    Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object {
        $_.Name -in @('longshot-game.exe', 'Longshot.exe', 'totk.exe') -or
        ($_.Name -like 'longshot*.exe' -and $_.CommandLine -match '\sgame\s' -and $_.CommandLine -notmatch '\sdev\s')
    } | ForEach-Object { [pscustomobject]@{ ProcessName = $_.Name; Id = $_.ProcessId } }
}
$deadline = (Get-Date).AddMinutes($WaitMinutes)
$gpu = New-Object System.Threading.Mutex($false, 'Local\totk-sw2-recomp-gpu')
$held = $false
try {
    $held = $gpu.WaitOne([TimeSpan]::FromMinutes($WaitMinutes))
} catch {
    # (a holder that ended without releasing it: the mutex is ours now)
    $e = $_.Exception
    if ($e -is [System.Threading.AbandonedMutexException] -or $e.InnerException -is [System.Threading.AbandonedMutexException]) { $held = $true } else { throw }
}
if (-not $held) { Write-Output "the GPU lock was not free within $WaitMinutes min; not started"; exit 2 }
try {
    while ($busy = Get-Busy) {
        if ((Get-Date) -gt $deadline) {
            Write-Output ("a game runs already: " + (($busy | ForEach-Object { "$($_.ProcessName) ($($_.Id))" }) -join ', ') + "; not started")
            exit 2
        }
        Start-Sleep -Seconds 15
    }
    if ($Pristine) {
        $pristineSave = Join-Path $work 'saves\totk-current\save'
        if (-not (Test-Path $pristineSave)) { Write-Output "no test save at $($pristineSave)"; exit 1 }
        $saves = Join-Path $work "$Profile\saves"
        foreach ($d in @('save', 'save-work')) { $x = Join-Path $saves $d; if (Test-Path $x) { Remove-Item -Recurse -Force $x } }
        New-Item -ItemType Directory -Force $saves | Out-Null
        Copy-Item -Recurse $pristineSave (Join-Path $saves 'save')
        Write-Output "the test save put back into $saves"
    }
    $builder = Join-Path $root 'target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe'
    $game = Join-Path $work 'game\longshot-game.exe'
    $user = Join-Path $work 'user'
    New-Item -ItemType Directory -Force $user | Out-Null
    $vars = @{
        LONGSHOT_PROFILE      = (Join-Path $work $Profile)
        HOS_WINDOW_NOACTIVATE = '1'
        LOCALAPPDATA          = (Join-Path $work 'localappdata')
    }
    if ($Shots) {
        $dir = Join-Path $work "shots-$Name"
        New-Item -ItemType Directory -Force $dir | Out-Null
        $vars['RX_VK_SHOTS'] = $dir
        $vars['RX_VK_SHOT_EVERY'] = "$ShotEvery"
    }
    foreach ($k in $Env.Keys) { $vars[$k] = $Env[$k] }
    $saved = @{}
    foreach ($k in $vars.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $vars[$k]) }
    $err = Join-Path $work "run-$Name.err"
    $out = Join-Path $work "run-$Name.out"
    try {
        $p = Start-Process -FilePath $builder -ArgumentList @('game', "`"$game`"", '--user', "`"$user`"") -PassThru -WindowStyle Minimized `
            -RedirectStandardError $err -RedirectStandardOutput $out
    } finally {
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    Write-Output "started the builder, PID $($p.Id); log $err"
    $ended = $p.WaitForExit($Seconds * 1000)
    if (-not $ended) {
        Stop-Process -Id $p.Id -Force
        # (the game ends with the builder's job; wait for it so the next run in the queue starts on a free GPU)
        $p.WaitForExit(15000) | Out-Null
        $until = (Get-Date).AddSeconds(20)
        while ((Get-Busy) -and (Get-Date) -lt $until) { Start-Sleep -Seconds 1 }
        Write-Output "stopped after $Seconds s (PID $($p.Id))"
    } else {
        Write-Output "ended by itself, exit code $($p.ExitCode)"
    }
} finally {
    $gpu.ReleaseMutex()
    $gpu.Dispose()
}
