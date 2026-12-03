# Play TotK from the last build, in a window of its own (docs/totk/progress.md, "How to start the game").
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\totk_play.ps1 [-Profile profile-play] [-Fresh]
#   scripts\totk_play.cmd                      (the same, for a double click or a Run box)
#
# It plays work\game, the folder `longshot-builder dev build ... --out work\game` makes (the build command is in
# progress.md). Saves and settings go to the profile work\<Profile> (never %APPDATA%\Longshot, where Longshot keeps
# Ocarina of Time's saves). A profile that does not exist yet starts from the test save in work\saves\totk-current, a
# copy of it: the agents' pristine copy and their work\profile-totk are never touched. -Fresh puts that save back into
# the profile first (the profile's own saves are lost). The game's log goes to work\play-<Profile>.err.
# It waits for the game to close and refuses to start while a longshot*.exe, totk.exe or Longshot.exe runs.
param(
    [string]$Profile = 'profile-play',
    [switch]$Fresh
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
foreach ($f in @($builder, $game)) {
    if (-not (Test-Path $f)) { Write-Output "missing $($f): build first (docs/totk/progress.md, Build)"; exit 1 }
}
if ($Profile -eq 'profile-totk') { Write-Output "profile-totk is the agents' test profile: pick another -Profile"; exit 1 }
$prof = Join-Path $work $Profile
$pristine = Join-Path $work 'saves\totk-current\save'
$save = Join-Path $prof 'saves\save'
if (-not (Test-Path $prof)) {
    New-Item -ItemType Directory -Force (Join-Path $prof 'saves') | Out-Null
    Set-Content -Encoding ascii -NoNewline (Join-Path $prof 'profile.json') ('{"v": 1, "name": "' + $Profile + '"}')
    $Fresh = $true
    Write-Output "made the profile $prof"
}
if ($Fresh) {
    if (-not (Test-Path $pristine)) { Write-Output "no test save at $($pristine): the game starts without one" }
    else {
        if (Test-Path $save) { Remove-Item -Recurse -Force $save }
        Copy-Item -Recurse $pristine $save
        Write-Output "the test save copied into $save"
    }
}
$user = Join-Path $work 'user'
New-Item -ItemType Directory -Force $user | Out-Null
$vars = @{
    LONGSHOT_PROFILE = $prof
    LOCALAPPDATA     = (Join-Path $work 'localappdata')   # (the builder's shader store, as the agents' runs have it)
}
$saved = @{}
foreach ($k in $vars.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $vars[$k]) }
$err = Join-Path $work "play-$Profile.err"
$out = Join-Path $work "play-$Profile.out"
try {
    $p = Start-Process -FilePath $builder -ArgumentList @('game', "`"$game`"", '--user', "`"$user`"") -PassThru `
        -RedirectStandardError $err -RedirectStandardOutput $out
} finally {
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
}
Write-Output "TotK started (builder PID $($p.Id)); profile $prof; log $err"
Write-Output "Insert opens the game's menu; close the window to stop."
$p.WaitForExit()
Write-Output "the game closed (exit code $($p.ExitCode)); log $err"
