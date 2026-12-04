# A scripted pipeline tour of TotK: capped runs that walk the game through what a first session meets, so the
# pipelines they make are recorded and the next build prepares them (docs/totk/branch-prepare2.md, "The tour").
#
#   & .\scripts\totk_pipeline_tour.ps1 [-Legs opening,shrine,kakariko,field,tower,night,depths] [-Seconds 300]
#       [-Name tour] [-Keep work\pipeline-tour] [-Env @{...}] [-Exclusive] [-WaitMinutes 40]
#
# Each leg is one run of scripts\totk_run.ps1 (the GPU lock, the time cap, the profile under work\), with an input
# script on the frame clock (HOS_INPUT_FRAME_CLOCK=1: the script's seconds are 60 presents each, so a slow start does
# not make the presses land early):
#
#   opening   profile-nosave, its saves emptied first: the title, New Game, the opening, A through the talk, walking
#   shrine    the test save's newest slot (Yamiyo Shrine): walking, the camera, the abilities' wheel, weapons, a jump
#   kakariko  slot 2 (Kakariko Village): the menus (inventory and its tabs, the map, the Adventure Log), the quick menus
#   field     slot 3 (Hyrule Field by a road): walking, running, attacks, the bow, the shield, crouching, a jump
#   tower     slot 4 (Lookout Landing): the Skyview Tower's launch, the paraglider in the sky, the landing
#   night     slot 5 (Hyrule Field at night, by a forest): walking, attacks, the bow, the map
#   depths    slot 6 (Central Hyrule Depths): walking, a Brightbloom seed, attacks, the Depths map
#
# Every run records its pipelines' draw states in the game folder's state list (work\game\cache\
# longshot_pipeline_states.bin, the renderer's own), and every build gathers that list into the played store it
# prepares from (fix/prepare, build-driver PlayedLists); a copy of it is kept in -Keep after the tour, for a game folder
# built again from nothing (name it in LONGSHOT_PIPELINE_STATES at the build). The lists are made from the game: they
# stay on this PC and never go into git. Rerun the tour after a big change to the renderer or the translator, or after
# the game is updated.
#
# -Exclusive runs each leg with the GPU alone (main's queue), for frame times worth comparing.
# Each leg's log is work\run-<Name>-<leg>.err; the summary prints each leg's pipelines made in play, the draws left out
# and its worst frames (RX_VK_FRAME_TRACE). Exit code: 0, or 2 when a leg could not take the GPU lock in time.
param(
    [string[]]$Legs = @('opening', 'shrine', 'kakariko', 'field', 'tower', 'night', 'depths'),
    [int]$Seconds = 300,
    [string]$Name = 'tour',
    [string]$Keep = '',
    [hashtable]$Env = @{},
    [switch]$Exclusive,
    [int]$WaitMinutes = 40
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$work = Join-Path $root 'work'
if (-not $Keep) { $Keep = Join-Path $work 'pipeline-tour' }


# The save list (docs/totk/branch-world.md): with the frame clock 22:A is Continue, 26:A lands on "Load save data?"
# for the newest slot, 29:B goes back to the list, and each DOWN (held 300 ms, a second apart) moves the cursor.
function Get-SlotLoad([int]$slot) {
    if ($slot -le 1) { return @('22:A', '26:A', '30:A') }   # (the newest: Continue loads it; 30:A is any "Loading" A)
    $p = @('22:A', '26:A', '29:B')
    for ($i = 1; $i -lt $slot; $i++) { $p += "$(31 + $i):DOWN/300" }
    $p += "$(33 + $slot):A", "$(36 + $slot):A"
    return $p
}

# Presses from second $t on: a list of [offset, press] pairs.
function Get-Block([double]$t, [object[]]$steps) {
    $out = @()
    foreach ($s in $steps) { $out += ('{0}:{1}' -f ([math]::Round($t + $s[0], 1)), $s[1]) }
    return $out
}

# What a leg does once the world is drawn (about 25 s after the last A of the load).
$walk = @(
    @(0, 'LUP/3000'), @(3.5, 'RRIGHT/2000'), @(6, 'LUP+B/3000'), @(9.5, 'RLEFT/2500'), @(12.5, 'LLEFT/2500'),
    @(15.5, 'LDOWN/2000'), @(18, 'RUP/1200'), @(19.5, 'RDOWN/1200'), @(21, 'LRIGHT/2500'))
$fight = @(
    @(0, 'Y'), @(0.8, 'Y'), @(1.6, 'Y'), @(2.6, 'ZL/1500'), @(2.9, 'Y'), @(4.5, 'X'), @(6, 'ZR/1800'), @(6.2, 'RRIGHT/600'),
    @(8.4, 'ZR'), @(9.5, 'LS'), @(10, 'LUP/1500'), @(12, 'LS'), @(12.5, 'R/800'), @(14, 'ZL+LUP/1500'), @(15.8, 'ZL+X'))
$abilities = @(
    # (L held: the abilities' wheel; the right stick picks one, A takes it, then B puts it away)
    @(0, 'L/1500'), @(0.4, 'RUP/800'), @(1.8, 'A'), @(3, 'RRIGHT/1000'), @(4.5, 'B'),
    @(6, 'L/1500'), @(6.4, 'RRIGHT/800'), @(7.8, 'A'), @(9.5, 'B'),
    @(11, 'L/1500'), @(11.4, 'RLEFT/800'), @(12.8, 'A'), @(14.5, 'B'),
    @(16, 'L/1500'), @(16.4, 'RDOWN/800'), @(17.8, 'A'), @(19.5, 'B'))
$quick = @(
    # (the d-pad held: the quick menus of weapons, shields, bows, materials)
    @(0, 'RIGHT/1500'), @(2, 'LEFT/1500'), @(4, 'UP/1500'), @(6, 'DOWN'))
$menus = @(
    # (PLUS: the inventory, its tabs with R and L, its screens with ZR and ZL; MINUS: the map, its screens with ZR:
    # the Adventure Log, the Hyrule Compendium, the Album)
    @(0, 'PLUS'), @(2.5, 'R'), @(3.5, 'R'), @(4.5, 'R'), @(5.5, 'R'), @(6.5, 'R'), @(7.5, 'L'), @(8.5, 'ZR'), @(10, 'ZR'),
    @(11.5, 'ZL'), @(13, 'ZL'), @(14.5, 'ZL'), @(16, 'B'), @(17, 'B'),
    @(19, 'MINUS'), @(22, 'RUP/1000'), @(23.5, 'ZR'), @(25.5, 'RDOWN/800'), @(27, 'ZR'), @(29, 'ZR'), @(31, 'ZR'),
    @(33, 'ZL'), @(35, 'B'), @(36, 'B'))
$glide = @(
    @(0, 'X'), @(0.6, 'X'), @(1.2, 'LUP/4000'), @(1.2, 'RRIGHT/1500'), @(6, 'LUP/4000'), @(10.5, 'B'), @(11, 'LUP/3000'))

function Get-LegScript([string]$leg) {
    $p = @()
    switch ($leg) {
        'opening' {
            # (the title's A, then A every 3 s through the talk and the scenes, the left stick held between them
            # wherever Link can walk)
            $p += '22:A', '26:A', '30:A'
            for ($t = 34; $t -lt 175; $t += 3) { $p += "${t}:A" }
            for ($t = 60; $t -lt 175; $t += 9) { $p += ("{0}:LUP/2500" -f ($t + 1.2)) }
        }
        'shrine' {
            $p += Get-SlotLoad 1
            $p += Get-Block 58 $walk; $p += Get-Block 82 $abilities; $p += Get-Block 104 $fight; $p += Get-Block 122 $quick
            $p += Get-Block 130 $walk
        }
        'kakariko' {
            $p += Get-SlotLoad 2
            $p += Get-Block 66 $menus; $p += Get-Block 104 $quick; $p += Get-Block 112 $walk; $p += Get-Block 135 $fight
        }
        'field' {
            $p += Get-SlotLoad 3
            $p += Get-Block 66 $walk; $p += Get-Block 89 $fight; $p += Get-Block 107 $abilities; $p += Get-Block 128 $walk
        }
        'tower' {
            # (A at the tower's console launches Link into the sky; X opens the paraglider on the way down)
            $p += Get-SlotLoad 4
            $p += Get-Block 68 @(@(0, 'A'), @(2, 'A'), @(4, 'A'), @(6, 'A'))
            $p += Get-Block 82 $glide; $p += Get-Block 96 $glide; $p += Get-Block 112 $walk; $p += Get-Block 135 $menus
        }
        'night' {
            $p += Get-SlotLoad 5
            $p += Get-Block 70 $walk; $p += Get-Block 93 $fight; $p += Get-Block 111 $walk; $p += Get-Block 134 $menus
        }
        'depths' {
            $p += Get-SlotLoad 6
            $p += Get-Block 72 $walk; $p += Get-Block 95 $fight; $p += Get-Block 113 $quick; $p += Get-Block 121 $menus
            $p += Get-Block 158 $walk
        }
        default { throw "no leg $leg (opening, shrine, kakariko, field, tower, night, depths)" }
    }
    return ($p -join ',')
}

# A leg's numbers from its log and its frame trace.
function Get-LegSummary([string]$leg, [string]$err, [string]$csv) {
    $s = [ordered]@{ leg = $leg; presents = ''; pipelines = ''; programs = ''; over50 = ''; over100 = ''; worst = ''; left_out = '' }
    if (Test-Path $err) {
        $last = Select-String -Path $err -Pattern 'vk: (\d+) presents.*?(\d+) pipelines \(([\d.]+) ms\), (\d+) programs' | Select-Object -Last 1
        if ($last) {
            $m = $last.Matches[0]
            $s.presents = $m.Groups[1].Value
            $s.pipelines = "$($m.Groups[2].Value) ($($m.Groups[3].Value) ms)"
            $s.programs = $m.Groups[4].Value
        }
    }
    if (Test-Path $csv) {
        $rows = Import-Csv $csv
        if ($rows.Count -gt 0) {
            $col = ($rows[0].PSObject.Properties.Name | Where-Object { $_ -match '^(frame_ms|ms|dt_ms)$' } | Select-Object -First 1)
            if ($col) {
                $ms = $rows | ForEach-Object { [double]$_.$col }
                $s.over50 = ($ms | Where-Object { $_ -gt 50 }).Count
                $s.over100 = ($ms | Where-Object { $_ -gt 100 }).Count
                $s.worst = [math]::Round(($ms | Measure-Object -Maximum).Maximum, 0)
            }
            if ($rows[0].PSObject.Properties.Name -contains 'left_out') {
                $s.left_out = ($rows | ForEach-Object { [int]$_.left_out } | Measure-Object -Sum).Sum
            }
        }
    }
    return [pscustomobject]$s
}

# (main's run script when there is one: its queue runs two games at once; -Root names this checkout's work\game)
$mainRun = 'D:\git\totk-sw2-recomp\scripts\totk_run.ps1'
$run = if (Test-Path $mainRun) { $mainRun } else { Join-Path $PSScriptRoot 'totk_run.ps1' }
$trace = Join-Path $work 'game\diagnostics\logs\longshot_frames.csv'
$summary = @()
$code = 0
foreach ($leg in $Legs) {
    $script = Get-LegScript $leg
    $vars = @{ HOS_INPUT_FRAME_CLOCK = '1'; HOS_INPUT_SCRIPT = $script; RX_VK_FRAME_TRACE = '1' }
    foreach ($k in $Env.Keys) { $vars[$k] = $Env[$k] }
    $legName = "$Name-$leg"
    # (the leg ends at its last press and 8 s more, on the frame clock: 60 presents a script second)
    $lastAt = ($script -split ',' | ForEach-Object { [double]($_ -split ':')[0] } | Measure-Object -Maximum).Maximum
    $more = @{ AfterPresents = [int](($lastAt + 8) * 60) }
    if ($run -eq $mainRun) { $more['Root'] = $root; if ($Exclusive) { $more['Exclusive'] = $true } }
    Write-Output "leg ${leg}: $Seconds s"
    if ($leg -eq 'opening') {
        # (an empty profile: the title offers New Game and the opening plays; a run before may have saved into it)
        $saves = Join-Path $work 'profile-nosave\saves'
        foreach ($d in @('save', 'save-work')) { $x = Join-Path $saves $d; if (Test-Path $x) { Remove-Item -Recurse -Force $x } }
        & $run -Name $legName -Seconds $Seconds -Profile 'profile-nosave' -Env $vars -WaitMinutes $WaitMinutes @more
    } else {
        & $run -Name $legName -Seconds $Seconds -Profile 'profile-totk' -Pristine -Env $vars -WaitMinutes $WaitMinutes @more
    }
    if ($LASTEXITCODE -eq 2) { $code = 2; Write-Output "leg $leg not run (the GPU lock)"; continue }
    $csvCopy = Join-Path $work "run-$legName.frames.csv"
    if (Test-Path $trace) { Copy-Item -Force $trace $csvCopy }
    $summary += Get-LegSummary $leg (Join-Path $work "run-$legName.err") $csvCopy
}

# The state list kept beside the game folder, for a build from nothing (LONGSHOT_PIPELINE_STATES)
$lists = @(
    (Join-Path $work 'game\cache\longshot_pipeline_states.bin'),
    (Join-Path $work 'game\longshot_pipeline_states_shipped.bin'))
New-Item -ItemType Directory -Force $Keep | Out-Null
foreach ($l in $lists) {
    if (Test-Path $l) {
        Copy-Item -Force $l (Join-Path $Keep (Split-Path -Leaf $l))
        Write-Output ("kept {0} ({1:N0} bytes)" -f (Join-Path $Keep (Split-Path -Leaf $l)), (Get-Item $l).Length)
    }
}
Write-Output "the next build of work\game gathers the game folder's list itself; for another game folder:"
Write-Output "  `$env:LONGSHOT_PIPELINE_STATES = '$(Join-Path $Keep 'longshot_pipeline_states.bin')'"
$summary | Format-Table -AutoSize | Out-String -Width 200
exit $code
