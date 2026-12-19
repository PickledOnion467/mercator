# Headless campaign benchmark: no window and no OpenGL context (MERCATOR_HEADLESS), so it needs no GPU.
# Runs <Exe> for <Days> days, <Runs> times one after another, and prints wall and CPU seconds, peak memory, and the
# SHA-256 of the state and unit dumps, which must not change for an optimisation.
param(
	[Parameter(Mandatory)][string]$Exe,
	[Parameter(Mandatory)][string]$Game,
	[int]$Days = 1100,
	[int]$Runs = 2,
	[string]$Label = 'run',
	[string]$Out = '',
	[int]$SampleFromDay = -1,
	[string]$Focus = '',
	[int]$Affinity = 0
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$Exe = (Resolve-Path $Exe).Path
if(-not $Out) { $Out = "$repo/build-engine/perf" }
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
Get-ChildItem env: | Where-Object Name -like 'MERCATOR_*' | ForEach-Object { Remove-Item "env:$($_.Name)" }
for($i = 1; $i -le $Runs; ++$i) {
	$dir = Join-Path $Out "$Label-$Days-$i"
	New-Item -ItemType Directory -Force "$dir/data" | Out-Null
	$env:ALICE_NO_DIALOGS = '1'
	$env:MERCATOR_HEADLESS = '1'
	$env:MERCATOR_CLOCK_PROFILE = "$Days"
	$env:MERCATOR_STATE_DUMP = "$dir/state.txt"
	$env:MERCATOR_UNITS_DUMP = "$dir/units.txt"
	$env:MERCATOR_YEAR_LOG = "$dir/years.txt"
	$env:MERCATOR_DATA_DIR = "$dir/data"
	if($SampleFromDay -ge 0) {
		$env:MERCATOR_SAMPLE_PROFILE = "$dir/samples.txt"
		$env:MERCATOR_SAMPLE_FROM_DAY = "$SampleFromDay"
		if($Focus) { $env:MERCATOR_SAMPLE_FOCUS = $Focus }
	}
	$watch = [Diagnostics.Stopwatch]::StartNew()
	$p = Start-Process -FilePath $Exe -ArgumentList '--eu4-map-ui', "`"$repo`"", "`"$Game`"", "`"$dir/out.bmp`"" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$dir/stdout.txt" -RedirectStandardError "$dir/stderr.txt"
	$null = $p.Handle # keeps ExitCode and the counters readable after exit
	if($Affinity) { $p.ProcessorAffinity = [IntPtr]$Affinity }
	$peak = 0L
	while(-not $p.WaitForExit(250)) { try { $p.Refresh(); $peak = [Math]::Max($peak, $p.PeakWorkingSet64) } catch {} }
	$watch.Stop()
	$hash = { param($f) if(Test-Path $f) { (Get-FileHash $f).Hash.Substring(0, 16) } else { 'missing' } }
	'{0} days={1} run={2} exit={3} wall={4:N1}s cpu={5:N1}s peak={6:N0}MB state={7} units={8}' -f $Label, $Days, $i, $p.ExitCode,
		$watch.Elapsed.TotalSeconds, $p.TotalProcessorTime.TotalSeconds, ($peak / 1MB), (& $hash "$dir/state.txt"), (& $hash "$dir/units.txt")
}
