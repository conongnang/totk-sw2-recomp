# One time-capped TotK run from an agent's shell (docs/totk/progress.md, "How to start the game").
#
#   & D:\git\totk-sw2-recomp\scripts\totk_run.ps1 -Name m2a [-Root <worktree>] [-Seconds 90] [-Profile profile-m1]
#       [-Pristine] [-Shots] [-ShotEvery 120] [-Env @{HOS_NVN_STRICT='1'}] [-Until '<log regex>'] [-AfterPresents 3000]
#       [-FastUntil 2400] [-Exclusive] [-Priority] [-Audio] [-KeepOnFatal] [-WaitMinutes 60]
#
# -Root: the checkout or worktree whose work\game runs and whose work\ gets the logs (default: the one this script is
# in). Agents in worktrees call main's copy with -Root, so the queue's rules are one script's.
#
# The GPU queue. The PC runs at most two games at once (TOTK_GPU_SLOTS, default 2): two named mutexes shared by this
# checkout and every worktree, which Windows frees when a holder ends, so a killed run never leaves a slot taken. Runs
# wait in one queue, first come first served (a ticket each in <main checkout>\work\gpu-queue\; -Priority goes ahead
# of the others), and start only while the user's own play (scripts\totk_play.ps1, a ticket of its own) is not running.
# A second run starts beside a first only while at least -MinFreeGB of RAM is free. -Exclusive takes both slots: for
# timing measurements (frame times, pacing, hitches), which a second game on the same GPU and CPU would disturb.
# scripts\totk_queue.ps1 shows who runs and who waits. -WaitMinutes gives up (exit 2); start a run that may wait in
# the background rather than block a shell.
#
# The run. -Pristine puts the test save (work\saves\totk-current\save) back into the profile first. The builder's
# `game` command starts with the profile and a user folder under work\ (never %APPDATA%\Longshot), the window kept in
# the background and never fullscreen (HOS_FULLSCREEN=0 goes over the profile's setting and -Env), the sound muted
# (-Audio to hear it; the mix and its levels are made either way), the game's log
# (stderr) in work\run-<name>.err, screenshots (game data, never committed) in work\shots-<name>\. It ends at the first
# of: -Seconds; the log matching -Until (a regex, 2 s later, so the shot it waited for is written); -AfterPresents
# frames presented (the vi log's 5 s lines); a FATAL line (-KeepOnFatal to keep running); the game ending by itself.
# The builder is stopped by its PID (the game is in its kill-on-close job and ends with it). -FastUntil <presents>
# fast-forwards the game until that frame (HOS_FAST_FORWARD: no pacing, a frame's 1/60 s of game time each) and times
# the input script by frames (HOS_INPUT_FRAME_CLOCK=1), so the boot, the title and scripted menus take seconds; set it
# to the frame the part you look at begins (the world is up at about 2,300 presents on Continue).
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [string]$Root = '',
    [int]$Seconds = 90,
    [string]$Profile = 'profile-m1',
    [switch]$Pristine,
    [switch]$Shots,
    [int]$ShotEvery = 120,
    [hashtable]$Env = @{},
    [string]$Until = '',
    [int]$AfterPresents = 0,
    [int]$FastUntil = 0,
    [switch]$Exclusive,
    [switch]$Priority,
    [switch]$Audio,
    [switch]$KeepOnFatal,
    [int]$MinFreeGB = 9,
    [int]$WaitMinutes = 60
)
$ErrorActionPreference = 'Stop'
if (-not $Root) { $Root = Split-Path -Parent $PSScriptRoot }
$Root = (Resolve-Path $Root).Path
$work = Join-Path $Root 'work'
# (however the folder is written, a trailing slash or a path into it too, and in any value of -Env, whose LONGSHOT_PROFILE
# goes over -Profile)
foreach ($v in @($Profile) + @($Env.Values)) {
    if (@("$v" -split '[\\/]' | ForEach-Object { $_.Trim().TrimEnd('.', ' ') }) -contains 'profile-play') {
        Write-Output "profile-play is the user's own play: agents never run it"; exit 1
    }
}
$builder = Join-Path $Root 'target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe'
$game = Join-Path $work 'game\longshot-game.exe'
foreach ($f in @($builder, $game)) { if (-not (Test-Path $f)) { Write-Output "missing $($f): build first"; exit 1 } }

# ---- the queue ----
$common = (& git -C $Root rev-parse --path-format=absolute --git-common-dir).Trim()
$queue = if ($env:TOTK_GPU_QUEUE) { $env:TOTK_GPU_QUEUE } else { Join-Path (Split-Path -Parent $common) 'work\gpu-queue' }
New-Item -ItemType Directory -Force $queue | Out-Null
$slotCount = if ($env:TOTK_GPU_SLOTS) { [Math]::Max(1, [int]$env:TOTK_GPU_SLOTS) } else { 2 }
# (slot 0 keeps the name the one-slot script took, so runs of either script count against each other)
$slots = @(0..($slotCount - 1) | ForEach-Object { New-Object System.Threading.Mutex($false, $(if ($_ -eq 0) { 'Local\totk-sw2-recomp-gpu' } else { "Local\totk-sw2-recomp-gpu-$_" })) })
$held = New-Object System.Collections.Generic.List[int]
function Take-Slot([int]$i) {
    try { $ok = $slots[$i].WaitOne(0) } catch {
        $e = $_.Exception
        if ($e -is [System.Threading.AbandonedMutexException] -or $e.InnerException -is [System.Threading.AbandonedMutexException]) { $ok = $true } else { throw }
    }
    if ($ok) { $held.Add($i) }
    return $ok
}
function Free-Slots { foreach ($i in $held) { try { $slots[$i].ReleaseMutex() } catch {} }; $held.Clear() }
# (whether the program that wrote a ticket still runs: a process of its pid that started after the ticket was written is
# another one, given the pid of a run or play that ended without removing its ticket)
function Test-Alive([int]$id, [long]$ticks) {
    $p = Get-Process -Id $id -ErrorAction SilentlyContinue
    if (-not $p) { return $false }
    try { $began = $p.StartTime.ToUniversalTime().Ticks } catch { return $true }   # (not ours to ask)
    return $began -le $ticks
}
# (a ticket: <class><ticks>-<pid>.<state>, class 0 for -Priority, 1 else; state wait, run or play; its body the run's line)
$stamp = '{0}{1:D19}' -f $(if ($Priority) { 0 } else { 1 }), [DateTime]::UtcNow.Ticks
$ticket = Join-Path $queue "$stamp-$PID.wait"
$what = "$Name $(if ($Exclusive) { 'exclusive ' })$(Split-Path -Leaf $Root) $Profile"
Set-Content -Path $ticket -Value $what -Encoding ascii
function Get-Tickets {
    Get-ChildItem $queue -File -ErrorAction SilentlyContinue | ForEach-Object {
        $m = [regex]::Match($_.Name, '^(\d(\d{19}))-(\d+)\.(wait|run|play)$')
        if (-not $m.Success) { return }
        $owner = [int]$m.Groups[3].Value
        if (-not (Test-Alive $owner ([long]$m.Groups[2].Value))) { Remove-Item $_.FullName -Force -ErrorAction SilentlyContinue; return }
        $body = Get-Content $_.FullName -Raw -ErrorAction SilentlyContinue
        [pscustomobject]@{ Key = $m.Groups[1].Value; Owner = $owner; State = $m.Groups[4].Value; File = $_.FullName
                           Exclusive = ($body -match ' exclusive '); Body = "$body".Trim() }
    } | Sort-Object Key
}
$deadline = (Get-Date).AddMinutes($WaitMinutes)
$said = ''
$why = ''
$code = 0
try {
    while ($true) {
        $all = @(Get-Tickets)
        $waiting = @($all | Where-Object { $_.State -eq 'wait' })
        $rank = 0; foreach ($t in $waiting) { if ($t.Owner -eq $PID) { break }; $rank++ }
        $playing = @($all | Where-Object { $_.State -eq 'play' }).Count -gt 0
        $olderExclusive = @($waiting | Select-Object -First $rank | Where-Object { $_.Exclusive }).Count -gt 0
        $running = @($all | Where-Object { $_.State -eq 'run' }).Count
        $go = $false
        if (-not $playing -and -not $olderExclusive -and $rank -lt $slotCount) {
            if ($Exclusive) {
                if ($rank -eq 0) {
                    $all_ok = $true; for ($i = 0; $i -lt $slotCount; $i++) { if (-not (Take-Slot $i)) { $all_ok = $false } }
                    if ($all_ok) { $go = $true } else { Free-Slots }
                }
            } else {
                for ($i = 0; $i -lt $slotCount -and -not $go; $i++) { if (Take-Slot $i) { $go = $true } }
                if ($go -and @(Get-Process -Name 'longshot-game' -ErrorAction SilentlyContinue).Count -gt 0) {
                    # (beside another game: only with the RAM for two)
                    $freeGB = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
                    if ($freeGB -lt $MinFreeGB) { Free-Slots; $go = $false; $why = "waiting for RAM ($([Math]::Round($freeGB, 1)) GB free, $MinFreeGB wanted beside another game)" }
                }
            }
        }
        if ($go) { break }
        if ((Get-Date) -gt $deadline) { Write-Output "the GPU queue did not reach this run within $WaitMinutes min; not started"; exit 2 }
        $now = if ($playing) { "waiting: the user is playing" } elseif ($why) { $why } else { "waiting: $rank ahead in the queue, $running running" }
        $why = ''
        if ($now -ne $said) { Write-Output "$(Get-Date -Format HH:mm:ss) $now"; $said = $now }
        Start-Sleep -Seconds 1
    }
    Rename-Item $ticket ([IO.Path]::ChangeExtension($ticket, '.run'))
    $ticket = [IO.Path]::ChangeExtension($ticket, '.run')
    (Get-Item $ticket).LastWriteTime = Get-Date   # (when it began to run: totk_queue.ps1 shows it)
    Write-Output "$(Get-Date -Format HH:mm:ss) GPU slot$(if ($held.Count -gt 1) { 's' }) $($held -join ',') taken"

    if ($Pristine) {
        $pristineSave = Join-Path $work 'saves\totk-current\save'
        if (-not (Test-Path $pristineSave)) { Write-Output "no test save at $($pristineSave)"; exit 1 }
        $saves = Join-Path $work "$Profile\saves"
        foreach ($d in @('save', 'save-work')) { $x = Join-Path $saves $d; if (Test-Path $x) { Remove-Item -Recurse -Force $x } }
        New-Item -ItemType Directory -Force $saves | Out-Null
        Copy-Item -Recurse $pristineSave (Join-Path $saves 'save')
        Write-Output "the test save put back into $saves"
    }
    $user = Join-Path $work 'user'
    New-Item -ItemType Directory -Force $user | Out-Null
    $vars = @{
        LONGSHOT_PROFILE      = (Join-Path $work $Profile)
        HOS_WINDOW_NOACTIVATE = '1'
        LOCALAPPDATA          = (Join-Path $work 'localappdata')
        # (the user's Flydigi pad stays theirs: SDL's driver takes the whole pad from every other program, and two of them take it
        # from each other, so a test in the background cut the input of what the user was doing, 2026-12-31. -Env turns it on again)
        SDL_JOYSTICK_HIDAPI_FLYDIGI = '0'
    }
    if (-not $Audio) { $vars['HOS_AUDIO_MUTE'] = '1' }
    if ($FastUntil -gt 0) { $vars['HOS_FAST_FORWARD'] = "$FastUntil"; $vars['HOS_INPUT_FRAME_CLOCK'] = '1' }
    if ($Shots) {
        $dir = Join-Path $work "shots-$Name"
        New-Item -ItemType Directory -Force $dir | Out-Null
        $vars['RX_VK_SHOTS'] = $dir
        $vars['RX_VK_SHOT_EVERY'] = "$ShotEvery"
    }
    foreach ($k in $Env.Keys) { $vars[$k] = $Env[$k] }
    # (never fullscreen, whatever the profile or -Env says: the user may be at the PC. A profile copied from their play has it on)
    $vars['HOS_FULLSCREEN'] = '0'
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
    $null = $p.Handle
    Write-Output "started the builder, PID $($p.Id); log $err"

    # ---- the run, watched: the cap, -Until, -AfterPresents, a FATAL line ----
    $start = Get-Date
    $pos = 0L; $rest = ''; $reason = ''; $presents = 0; $stopAt = $null
    while (-not $p.HasExited) {
        if ($stopAt -and (Get-Date) -ge $stopAt) { break }
        if (((Get-Date) - $start).TotalSeconds -ge $Seconds) { $reason = "the cap of $Seconds s"; break }
        Start-Sleep -Milliseconds 500
        if ($stopAt -or -not (Test-Path $err)) { continue }
        try {
            $fs = [IO.File]::Open($err, 'Open', 'Read', 'ReadWrite')
            try {
                if ($fs.Length -gt $pos) {
                    $fs.Seek($pos, 'Begin') | Out-Null
                    $buf = New-Object byte[] ($fs.Length - $pos)
                    $n = $fs.Read($buf, 0, $buf.Length); $pos += $n
                    $text = $rest + [Text.Encoding]::UTF8.GetString($buf, 0, $n)
                    $lines = @($text -split "`n"); $rest = $lines[-1]
                    $whole = if ($lines.Count -gt 1) { $lines[0..($lines.Count - 2)] } else { @() }
                    foreach ($l in $whole) {
                        if (-not $KeepOnFatal -and $l -match '\] FATAL: ') { $reason = "a FATAL line: $($l.Trim())"; $stopAt = (Get-Date).AddSeconds(2); break }
                        if ($Until -and $l -match $Until) { $reason = "-Until matched: $($l.Trim())"; $stopAt = (Get-Date).AddSeconds(2); break }
                        if ($AfterPresents -gt 0) {
                            $m = [regex]::Match($l, 'vi: (\d+) frames presented')
                            if ($m.Success) { $presents = [int]$m.Groups[1].Value; if ($presents -ge $AfterPresents) { $reason = "$presents frames presented"; $stopAt = Get-Date; break } }
                        }
                    }
                }
            } finally { $fs.Close() }
        } catch { }
    }
    $took = [Math]::Round(((Get-Date) - $start).TotalSeconds)
    if (-not $p.HasExited) {
        Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
        $p.WaitForExit(15000) | Out-Null
        # (the game ends with the builder's job: waited for, so the next run starts on a free GPU)
        $until = (Get-Date).AddSeconds(20)
        while ((Get-Process -Name 'longshot-game' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $game -and $_.StartTime -ge $start }) -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 500 }
        Write-Output "stopped after $took s: $reason (PID $($p.Id))"
    } else {
        Write-Output "ended by itself after $took s, exit code $($p.ExitCode)"
    }
} finally {
    Free-Slots
    foreach ($m in $slots) { $m.Dispose() }
    Remove-Item $ticket -Force -ErrorAction SilentlyContinue
}
exit $code
