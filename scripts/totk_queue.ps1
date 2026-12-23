# The GPU queue's state (scripts\totk_run.ps1): the user's play, the runs going and the runs waiting, oldest first.
#
#   & .\scripts\totk_queue.ps1
#
# Each line: what (play, run or wait), how long, and the run's name, worktree and profile. A ticket whose owner is gone
# is removed. The games running are listed with their folder, so a game outside the queue shows too.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$common = (& git -C $root rev-parse --path-format=absolute --git-common-dir).Trim()
$queue = if ($env:TOTK_GPU_QUEUE) { $env:TOTK_GPU_QUEUE } else { Join-Path (Split-Path -Parent $common) 'work\gpu-queue' }
if (-not (Test-Path $queue)) { Write-Output "no queue yet ($queue)"; exit 0 }
$now = [DateTime]::UtcNow.Ticks
Get-ChildItem $queue -File | Sort-Object Name | ForEach-Object {
    $m = [regex]::Match($_.Name, '^(\d)(\d{19})-(\d+)\.(wait|run|play)$')
    if (-not $m.Success) { return }
    # (its owner gone, or its pid another program's since: one that started after the ticket was written)
    $owner = Get-Process -Id ([int]$m.Groups[3].Value) -ErrorAction SilentlyContinue
    $gone = -not $owner
    if ($owner) { try { $gone = $owner.StartTime.ToUniversalTime().Ticks -gt [long]$m.Groups[2].Value } catch { } }
    if ($gone) { Remove-Item $_.FullName -Force; return }
    $age = [TimeSpan]::FromTicks($now - [long]$m.Groups[2].Value)
    $since = if ($m.Groups[4].Value -eq 'run') { ' (running ' + [int]((Get-Date) - $_.LastWriteTime).TotalSeconds + ' s)' } else { '' }
    '{0,-5} {1,5:N0} s{2} {3}{4}' -f $m.Groups[4].Value, $age.TotalSeconds, $(if ($m.Groups[1].Value -eq '0') { ' priority' } else { '' }),
        (Get-Content $_.FullName -Raw).Trim(), $since
}
$games = @(Get-CimInstance Win32_Process -Filter "Name = 'longshot-game.exe'")
Write-Output "games running: $($games.Count)"
foreach ($g in $games) {
    $where = [regex]::Match($g.CommandLine, '(totk-sw2-wt\\[\w.-]+|totk-sw2-recomp)').Value
    Write-Output ("  {0} since {1:HH:mm:ss}  {2}" -f $g.ProcessId, $g.CreationDate, $where)
}
$os = Get-CimInstance Win32_OperatingSystem
Write-Output ("RAM free {0:N1} GB" -f ($os.FreePhysicalMemory / 1MB))
