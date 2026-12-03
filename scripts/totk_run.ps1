# One time-capped TotK run from an agent's shell (docs/totk/progress.md, "How to start the game").
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\totk_run.ps1 -Name m2a -Seconds 90 [-Profile profile-m1]
#       [-Shots] [-ShotEvery 120] [-Env @{HOS_NVN_STRICT='1'}]
#
# It refuses to start while a longshot*.exe, totk.exe or Longshot.exe runs, starts the builder's `game` command with a
# profile and a user folder under work\ (never %APPDATA%\Longshot), the window kept in the background, the game's log
# (stderr) in work\run-<name>.err, screenshots (game data, never committed) in work\shots-<name>\, then stops the
# builder it started by its PID after -Seconds (the game is in the builder's kill-on-close job and ends with it).
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [int]$Seconds = 90,
    [string]$Profile = 'profile-m1',
    [switch]$Shots,
    [int]$ShotEvery = 120,
    [hashtable]$Env = @{}
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$work = Join-Path $root 'work'
$busy = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'longshot*' -or $_.ProcessName -eq 'totk' -or $_.ProcessName -eq 'Longshot' }
if ($busy) {
    Write-Output ("a game runs already: " + (($busy | ForEach-Object { "$($_.ProcessName) ($($_.Id))" }) -join ', ') + "; not started")
    exit 2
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
    Write-Output "stopped after $Seconds s (PID $($p.Id))"
} else {
    Write-Output "ended by itself, exit code $($p.ExitCode)"
}
