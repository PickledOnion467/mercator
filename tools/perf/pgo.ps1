# The profile-guided Release build: links an instrumented Mercator.exe, trains it on a headless campaign (no window and no
# OpenGL context), and links the optimised one. The tree stays configured with MERCATOR_PGO=USE; -DMERCATOR_PGO=OFF goes
# back. Run it again after larger code changes: changed functions are built without a profile until then.
param(
	[Parameter(Mandatory)][string]$Game, # the game data, or the input tools/perf/make_input.py made
	[int]$Days = 500,
	[string]$Build = 'build-engine',
	[int]$Parallel = 4
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$tree = (Resolve-Path (Join-Path $repo $Build)).Path
$pgo = Join-Path $tree 'pgo'
$release = Join-Path $tree 'Release'
function Invoke-Step([string]$name, [scriptblock]$run) {
	$watch = [Diagnostics.Stopwatch]::StartNew()
	& $run
	if($LASTEXITCODE) { throw "$name failed ($LASTEXITCODE)" }
	'{0}: {1:N0}s' -f $name, $watch.Elapsed.TotalSeconds
}
if(Test-Path $pgo) { Get-ChildItem $pgo -File | Where-Object Extension -in '.pgd', '.pgc' | Remove-Item }
Get-ChildItem $release -Filter 'Mercator!*.pgc' | Remove-Item
Invoke-Step 'configure (instrument)' { cmake -S $repo -B $tree -DMERCATOR_PGO=INSTRUMENT | Out-Null }
Invoke-Step 'link (instrument)' { cmake --build $tree --config Release --target Alice --parallel $Parallel | Select-String 'error' | Out-Host }
$linker = (Select-String -Path (Join-Path $tree 'CMakeCache.txt') -Pattern '^CMAKE_LINKER:[A-Z]+=(.+)$').Matches[0].Groups[1].Value
$tools = Split-Path $linker
$runtime = Join-Path $release 'pgort140.dll'
Copy-Item (Join-Path $tools 'pgort140.dll') $runtime
# One core and the AI on one thread: with many threads updating the shared counters, training took 20 minutes and more.
$result = & "$PSScriptRoot/bench.ps1" -Exe (Join-Path $release 'Mercator.exe') -Game $Game -Days $Days -Runs 1 -Label pgo-training -NoWait -Serial -Affinity 4
$result
Remove-Item $runtime
if("$result" -notmatch 'exit=0') { throw 'training run failed' }
$counts = @(Get-ChildItem $pgo, $release -Filter 'Mercator!*.pgc')
if(-not $counts) { throw 'the training run wrote no profile' }
foreach($c in $counts) { & (Join-Path $tools 'pgomgr.exe') /merge $c.FullName (Join-Path $pgo 'Mercator.pgd') | Out-Null; if($LASTEXITCODE) { throw 'pgomgr failed' }; Remove-Item $c.FullName }
Invoke-Step 'configure (use)' { cmake -S $repo -B $tree -DMERCATOR_PGO=USE | Out-Null }
Invoke-Step 'link (use)' { cmake --build $tree --config Release --target Alice --parallel $Parallel | Select-String 'error|optimized|profiled' | Out-Host }
