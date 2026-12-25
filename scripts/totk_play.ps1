# Play TotK from the last build, in a window of its own (docs/totk/progress.md, "How to start the game").
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\totk_play.ps1 [-Profile profile-play] [-Fresh]
#   scripts\totk_play.cmd                     (the same, for a double click or a Run box)
#
# It plays work\game, the folder `longshot-builder dev build ... --out work\game` makes (the build command is in
# progress.md). Saves and settings go to the profile work\<Profile> (never %APPDATA%\Longshot, where Longshot keeps
# Ocarina of Time's saves). A profile whose saves hold no game save yet (no option.sav: a new profile, or one the game
# only booted in) gets a copy of the test save in work\saves\totk-current; a profile with a save keeps it, the script
# never writes over it. -Fresh puts the test save back over the profile's own. Whatever the profile held before a copy
# is first copied to work\saves\<Profile>-<date>-<time>, which the script never deletes. The agents' pristine copy and
# their work\profile-totk are never touched. The game's log goes to work\play-<Profile>.err.
# The logs of the five plays before it are kept beside it (play-<Profile>.1.err the newest).
# -Capture is for a fault that shows only in play (a texture or a thing gone): F9 then dumps the next frame to
# work\user\captures, F8 renews the texture views, F8 again the textures' contents, and the log tells of texture memory
# whose change the renderer did not see. It costs a little speed.
# It waits for the game to close. While it plays, the agents' test runs (scripts\totk_run.ps1) start no new game: a
# ticket in work\gpu-queue\ says the user is playing; a run already going ends at its own cap. A second start of the
# same profile is refused by the builder (one game per profile).
param(
    [string]$Profile = 'profile-play',
    [switch]$Fresh,
    [switch]$Capture
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$work = Join-Path $root 'work'
$queue = Join-Path $work 'gpu-queue'
$builder = Join-Path $root 'target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe'
$game = Join-Path $work 'game\longshot-game.exe'
foreach ($f in @($builder, $game)) {
    if (-not (Test-Path $f)) { Write-Output "missing $($f): build first (docs/totk/progress.md, Build)"; exit 1 }
}
if ($Profile -eq 'profile-totk') { Write-Output "profile-totk is the agents' test profile: pick another -Profile"; exit 1 }
$prof = Join-Path $work $Profile
$saves = Join-Path $prof 'saves'
$pristine = Join-Path $work 'saves\totk-current\save'
$err = Join-Path $work "play-$Profile.err"
$out = Join-Path $work "play-$Profile.out"
# (a game still writing this profile's log plays from its saves: neither may be moved under it. The open fails only
# beside a writer; a program that reads the log is let be)
if (Test-Path $err) {
    try { [System.IO.File]::Open($err, 'Open', 'Read', 'Read, Delete').Close() }
    catch { Write-Output "a game of the profile $Profile still runs (its log $err is in use): close it first"; exit 1 }
}
if (-not (Test-Path $prof)) {
    New-Item -ItemType Directory -Force $saves | Out-Null
    # (WriteAllText: Windows PowerShell 5.1's Set-Content does not take -Encoding with a positional path)
    [System.IO.File]::WriteAllText((Join-Path $prof 'profile.json'), '{"v": 1, "name": "' + $Profile + '"}')
    Write-Output "made the profile $prof"
}
New-Item -ItemType Directory -Force $saves | Out-Null
$has_save = @(Get-ChildItem -Path $saves -Recurse -Filter 'option.sav' -ErrorAction SilentlyContinue).Count -gt 0
if ($has_save -and -not $Fresh) {
    Write-Output "the profile's own save is kept: $saves"
} elseif (-not (Test-Path $pristine)) {
    Write-Output "no test save at $($pristine): the game starts without one"
} else {
    $old = @(Get-ChildItem -Path $saves -Force | Where-Object { $_.Name -in @('save', 'save-work') })
    if ($old.Count) {
        $backup = Join-Path $work ('saves\' + $Profile + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
        New-Item -ItemType Directory -Force $backup | Out-Null
        foreach ($d in $old) { Copy-Item -Recurse $d.FullName (Join-Path $backup $d.Name) }
        foreach ($d in $old) { Remove-Item -Recurse -Force $d.FullName }
        Write-Output "what the profile's saves held before is copied to $backup"
    }
    Copy-Item -Recurse $pristine (Join-Path $saves 'save')
    Write-Output "the test save copied into $(Join-Path $saves 'save')"
}
$user = Join-Path $work 'user'
New-Item -ItemType Directory -Force $user | Out-Null
$vars = @{
    LONGSHOT_PROFILE = $prof
    LOCALAPPDATA     = (Join-Path $work 'localappdata')   # (the builder's shader store, as the agents' runs have it)
}
if ($Capture) {
    $captures = Join-Path $user 'captures'
    New-Item -ItemType Directory -Force $captures | Out-Null
    $vars['RX_VK_DUMP_KEY'] = '1'
    $vars['RX_VK_DUMP_DIR'] = $captures
    $vars['RX_VK_REFRESH_KEY'] = '1'
    $vars['RX_VK_VERIFY_WRITES'] = '1'
    $vars['RX_VK_VERIFY_MIRRORS'] = '1'   # (STALE MIRROR lines: a mesh drawn from an old copy of its memory)
}
$saved = @{}
foreach ($k in $vars.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $vars[$k]) }
for ($i = 5; $i -ge 1; $i--) {   # (the last plays' logs: a fault is often told of after the game was started again)
    $from = if ($i -eq 1) { $err } else { Join-Path $work "play-$Profile.$($i - 1).err" }
    if (Test-Path $from) { Move-Item -Force $from (Join-Path $work "play-$Profile.$i.err") }
}
New-Item -ItemType Directory -Force $queue | Out-Null
$playTicket = Join-Path $queue ('0{0:D19}-{1}.play' -f [DateTime]::UtcNow.Ticks, $PID)
Set-Content -Path $playTicket -Value "play $Profile" -Encoding ascii
$p = $null
try {
    $p = Start-Process -FilePath $builder -ArgumentList @('game', "`"$game`"", '--user', "`"$user`"") -PassThru `
        -RedirectStandardError $err -RedirectStandardOutput $out
} finally {
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    if (-not $p) { Remove-Item $playTicket -Force -ErrorAction SilentlyContinue }
}
$null = $p.Handle   # (keeps the exit code readable after the wait)
Write-Output "TotK started (builder PID $($p.Id)); profile $prof; log $err"
Write-Output "Insert opens the game's menu; close the window to stop."
if ($Capture) { Write-Output "Something missing? F9 captures the frame. Then F8 once, and F8 again: note which press brings it back." }
try { $p.WaitForExit() } finally { Remove-Item $playTicket -Force -ErrorAction SilentlyContinue }
Write-Output "the game closed (exit code $($p.ExitCode)); log $err"
exit $p.ExitCode
