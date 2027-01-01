# The game as a very weak PC runs it, measured: held to a few cores, a small picture, V-Sync off, the frame rate uncapped.
#
#   & D:\git\totk-sw2-recomp\scripts\totk_lowend.ps1 -Name mir -Cores 4 -Rounds 2 -Sides @(
#       @{ n = 'now'; e = @{} }, @{ n = 'nomirror'; e = @{ RX_VK_MIRROR = '0' } }) [-VramMB 2048] [-Root <worktree>] [-NoSmt]
#       [-Seconds 72] [-Window 20] [-Profile profile-totk] [-Presses '<input script>'] [-PassTiming]
#
# Each side is one start of the same game with its own switches (a side may also have r = '<worktree>', another build); the
# sides run in turn, every second round in the other order, so a drift of the PC falls on all of them. The save is the test
# save (Lookout Landing, about 5,500 draws a frame), put back before each run, and Link stands still.
#
# What it stands for. -Cores by the process's affinity (the builder and the game inherit it), on the second half of the
# logical processors: on the development PC (a Ryzen 9 9950X3D) those are the cores with the smaller L3. They are far faster
# a core than a handheld's, so the numbers compare two sides, they do not say what a Steam Deck does. -VramMB is
# RX_VK_TEST_VRAM_MB. The GPU is the PC's own: at 1280x720 and a third of it (-Resolution 6, the row's
# sixth choice), the processor is the limit.
#
# Alone on the PC: it takes both GPU slots (totk_run.ps1 -Exclusive) and both build slots (slot 0, then 1, as nothing else
# takes two), so no build runs beside a measurement. One of these at a time.
#
# The picture is held to 16:9 whatever the screen's shape, and runs that drew different sizes are told apart at the end.
#
# For each run: frames a second and the 1% low over the last -Window seconds, from every present (RX_VK_FRAME_LOG), and the
# processor time a frame takes, all threads together (the process's, read twice a second from outside): on a PC whose cores are all
# taken, that is what the frame rate goes by, and it repeats better than the frame rate. The log: work\run-le-<name>-<side>-<n>.err.
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [object[]]$Sides = @(@{ n = 'now'; e = @{} }),
    [int]$Cores = 4,
    [switch]$NoSmt,
    [int]$VramMB = 0,
    [int]$Rounds = 2,
    [int]$Seconds = 72,
    [int]$Window = 20,
    [string]$Root = '',
    [string]$Profile = 'profile-totk',
    [string]$Resolution = '6',
    [string]$Presses = '11:A,14:A,17:A,20:A,23:A,26:A',
    [switch]$PassTiming,
    [int]$WaitMinutes = 90
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $PSScriptRoot
if (-not $Root) { $Root = $here }
$n = [Environment]::ProcessorCount
$first = [int]($n / 2)
$mask = 0L
for ($i = 0; $i -lt $Cores; $i++) { $mask = $mask -bor (1L -shl ($first + 2 * $i)); if (-not $NoSmt) { $mask = $mask -bor (1L -shl ($first + 2 * $i + 1)) } }

$locks = @('Local\totk-sw2-recomp-lowend', 'Local\totk-sw2-recomp-build-0', 'Local\totk-sw2-recomp-build-1' | ForEach-Object { New-Object System.Threading.Mutex($false, $_) })
$held = 0
$me = Get-Process -Id $PID
$before = $me.ProcessorAffinity
$rows = @()
try {
    foreach ($m in $locks) {
        try { $ok = $m.WaitOne([TimeSpan]::FromMinutes($WaitMinutes)) } catch {
            # (its holder ended without letting it go: it is ours now)
            $e = $_.Exception; if ($e.InnerException) { $e = $e.InnerException }
            if ($e -is [System.Threading.AbandonedMutexException]) { $ok = $true } else { throw }
        }
        if (-not $ok) { Write-Output "the build slots were not free within $WaitMinutes min; not measured"; exit 2 }
        $held++
    }
    for ($r = 1; $r -le $Rounds; $r++) {
        $order = @($Sides); if ($r % 2 -eq 0) { [array]::Reverse($order) }
        foreach ($s in $order) {
            $run = "le-$Name-$($s.n)-$r"
            $at = if ($s.r) { $s.r } else { $Root }
            $shots = Join-Path $at "work\shots-$run"
            $log = Join-Path $shots 'frames.csv'
            $vars = @{
                HOS_FPS_MAX = '1000'; HOS_INPUT_DEVICES = 'script'; HOS_INPUT_SCRIPT = $Presses; HOS_CACHE_CORES = '0'
                HOS_ASPECT = '1.7778'   # (else the picture takes the screen's shape, which changes while the PC is streamed to a phone)
                RX_VK_FRAME_LOG = $log
                LONGSHOT_SET = "system/graphics:quality_preset=custom,system/graphics:vsync=off,system/graphics:output_res=1280x720,system/graphics:resolution=$Resolution"
            }
            if ($VramMB) { $vars.RX_VK_TEST_VRAM_MB = "$VramMB" }
            if ($PassTiming) { $vars.RX_VK_PASS_TIMING = '1' }
            foreach ($k in $s.e.Keys) { if ($k -eq 'LONGSHOT_SET') { $vars[$k] += ',' + $s.e[$k] } else { $vars[$k] = $s.e[$k] } }
            # (the game's processor time, sampled beside the run: [seconds of the sampler's clock, seconds of processor time])
            $samples = [System.Collections.ArrayList]::Synchronized((New-Object System.Collections.ArrayList))
            $stop = [hashtable]::Synchronized(@{ stop = $false })
            $ps = [powershell]::Create().AddScript({
                param($samples, $stop)
                $sw = [Diagnostics.Stopwatch]::StartNew()
                while (-not $stop.stop) {
                    $g = @(Get-Process -Name 'longshot-game' -ErrorAction SilentlyContinue)
                    if ($g.Count -eq 1) { try { [void]$samples.Add(@($sw.Elapsed.TotalSeconds, $g[0].TotalProcessorTime.TotalSeconds)) } catch {} }
                    Start-Sleep -Milliseconds 500
                }
            }).AddArgument($samples).AddArgument($stop)
            $job = $ps.BeginInvoke()
            $me.ProcessorAffinity = [IntPtr]$mask
            try {
                $said = & (Join-Path $here 'scripts\totk_run.ps1') -Root $at -Name $run -Profile $Profile -Pristine:($Profile -eq 'profile-totk') -Seconds $Seconds `
                    -Exclusive -Shots -ShotEvery 2500 -Env $vars -WaitMinutes $WaitMinutes
            } finally { $me.ProcessorAffinity = $before; $stop.stop = $true; [void]$ps.EndInvoke($job); $ps.Dispose() }
            $err = Join-Path $at "work\run-$run.err"
            $row = [ordered]@{ side = $s.n; round = $r; picture = ''; fps = $null; low1 = $null; p99ms = $null; cpuMs = $null; draws = $null; note = '' }
            if (Test-Path $log) {
                $ms = @(Import-Csv $log | ForEach-Object { $v = @($_.PSObject.Properties.Value); ,@([double]$v[1], [double]$v[2]) })
                if ($ms.Count) {
                    $end = $ms[-1][0]; $w = @($ms | Where-Object { $_[0] -ge $end - $Window } | ForEach-Object { $_[1] } | Sort-Object)
                    if ($w.Count -gt 100) {
                        $sum = ($w | Measure-Object -Sum).Sum
                        $row.fps = [Math]::Round(1000 * $w.Count / $sum, 1)
                        $worst = @($w | Select-Object -Last ([Math]::Max(1, [int]($w.Count / 100))))
                        $row.low1 = [Math]::Round(1000 * $worst.Count / ($worst | Measure-Object -Sum).Sum, 1)
                        $row.p99ms = [Math]::Round($w[[int]($w.Count * 0.99) - 1], 1)
                    }
                }
            }
            $text = Get-Content $err -Raw
            $d = @([regex]::Matches($text, 'fps; a frame: (\d+) draws \((\d+) skipped\)')); if ($d.Count) { $row.draws = [int]$d[-1].Groups[1].Value }
            $shape = @([regex]::Matches($text, 'display: picture (\d+x\d+)')); if ($shape.Count) { $row.picture = $shape[-1].Groups[1].Value }
            if ($samples.Count -gt 20 -and $row.fps) {
                $z = $samples[$samples.Count - 2]; $a0 = @($samples | Where-Object { $_[0] -ge $z[0] - $Window })[0]
                $row.cpuMs = [Math]::Round(1000 * ($z[1] - $a0[1]) / ($z[0] - $a0[0]) / $row.fps, 2)
            }
            if ($text -match '\] FATAL: |CRASH: |DEVICE_LOST') { $row.note = 'FATAL in the log' } elseif ($row.draws -lt 2000) { $row.note = 'NOT IN THE WORLD: left out'; $row.fps = $null } elseif (-not $row.fps) { $row.note = "no frames: $($said | Select-Object -Last 1)" }
            $o = [pscustomobject]$row; $rows += $o
            Write-Output ('{0,-14} round {1}: {2,6} fps, 1% low {3,6}, p99 {4,5} ms, processor {5,6} ms a frame, {6} draws, {7} {8}' -f $o.side, $o.round, $o.fps, $o.low1, $o.p99ms, $o.cpuMs, $o.draws, $o.picture, $o.note)
        }
    }
} finally {
    $me.ProcessorAffinity = $before
    for ($i = $held - 1; $i -ge 0; $i--) { $locks[$i].ReleaseMutex() }
    foreach ($m in $locks) { $m.Dispose() }
}
Write-Output "--- $Name, $Cores cores$(if ($NoSmt) { '' } else { ', 2 threads each' })$(if ($VramMB) { ", $VramMB MB of video memory" }), the mean of $Rounds"
$shapes = @($rows | Where-Object fps | Select-Object -ExpandProperty picture -Unique)
if ($shapes.Count -gt 1) { Write-Output "NOT COMPARABLE: the runs drew pictures of different sizes ($($shapes -join ', '))" }
foreach ($g in ($rows | Group-Object side)) {
    $v = $g.Group | Where-Object fps
    Write-Output ('{0,-14} {1,6:N1} fps, 1% low {2,6:N1}, processor {3,6:N2} ms a frame' -f $g.Name, ($v | Measure-Object fps -Average).Average,
        ($v | Measure-Object low1 -Average).Average, ($v | Measure-Object cpuMs -Average).Average)
}
