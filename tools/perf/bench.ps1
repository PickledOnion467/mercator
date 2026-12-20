# Headless campaign benchmark: no window and no OpenGL context (MERCATOR_HEADLESS), so it needs no GPU.
# Runs <Exe> for <Days> days, <Runs> times one after another, and prints wall and CPU seconds, peak memory, and the
# SHA-256 of the state and unit dumps, which must not change for an optimisation. input= is a fingerprint of the input's file
# names, sizes and times: hashes of runs with different inputs cannot be compared.
# -Serial: the AI's picks on one thread. -RoundTrip <day>: capture the campaign there, replace it after the run and play the
# same days again. -Memory: sizes of everything that can grow, once a game year, in stderr.txt. -Triggers: time by trigger key, in stderr.txt. -NoWait: for checks whose time does not matter, start although other engine runs are busy.
param(
	[Parameter(Mandatory)][string]$Exe,
	[Parameter(Mandatory)][string]$Game,
	[int]$Days = 1100,
	[int]$Runs = 2,
	[string]$Label = 'run',
	[string]$Out = '',
	[int]$SampleFromDay = -1,
	[string]$Focus = '',
	[int]$Affinity = 0,
	[switch]$Serial,
	[int]$RoundTrip = -1,
	[switch]$Memory,
	[switch]$Triggers,
	[switch]$NoWait
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$Exe = (Resolve-Path $Exe).Path
if(-not $Out) { $Out = "$repo/build-engine/perf" }
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
Get-ChildItem env: | Where-Object Name -like 'MERCATOR_*' | ForEach-Object { Remove-Item "env:$($_.Name)" }
$Game = (Resolve-Path $Game).Path
$list = [Text.StringBuilder]::new()
foreach($f in ([IO.DirectoryInfo]::new($Game).EnumerateFiles('*', 'AllDirectories') | Sort-Object FullName)) {
	[void]$list.Append($f.FullName.Substring($Game.Length)).Append('|').Append($f.Length).Append('|').Append($f.LastWriteTimeUtc.Ticks).Append("`n")
}
# The import also takes the enabled DLCs' names from the game's own log.
$log = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Paradox Interactive/Europa Universalis IV/logs/game.log'
if(Test-Path $log) { Select-String -Path $log -Pattern 'Setting up DLC .*' | ForEach-Object { [void]$list.Append($_.Matches[0].Value).Append("`n") } }
$fingerprint = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($list.ToString()))).Replace('-', '').Substring(0, 12)
# Other engine runs, compilers and linkers take cores and cache: wait for them (they belong to someone else and are never
# stopped), and mark a run during which one was seen.
function Get-Busy([int]$own) { @(Get-Process Mercator, Mercator_*, link, cl, clang-cl, mercator_sim_tests, mercator_ui_runtime_tests -ErrorAction SilentlyContinue | Where-Object Id -ne $own) }
for($i = 1; $i -le $Runs; ++$i) {
	$patience = [Diagnostics.Stopwatch]::StartNew()
	while(-not $NoWait -and (Get-Busy 0).Count -and $patience.Elapsed.TotalMinutes -lt 30) { Start-Sleep -Seconds 2 }
	$dir = Join-Path $Out "$Label-$Days-$i"
	New-Item -ItemType Directory -Force "$dir/data" | Out-Null
	$env:ALICE_NO_DIALOGS = '1'
	$env:MERCATOR_HEADLESS = '1'
	$env:MERCATOR_CLOCK_PROFILE = "$Days"
	$env:MERCATOR_STATE_DUMP = "$dir/state.txt"
	$env:MERCATOR_UNITS_DUMP = "$dir/units.txt"
	$env:MERCATOR_YEAR_LOG = "$dir/years.txt"
	$env:MERCATOR_DATA_DIR = "$dir/data"
	if($Serial) { $env:MERCATOR_SERIAL_AI = '1' }
	if($Triggers) { $env:MERCATOR_TRIGGER_PROFILE = '1' }
	if($Memory) { $env:MERCATOR_MEM_DEBUG = '1' }
	if($RoundTrip -ge 0) { $env:MERCATOR_CAMPAIGN_ROUNDTRIP = "$RoundTrip" }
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
	$disturbed = ''
	$tick = 0
	while(-not $p.WaitForExit(250)) {
		if(++$tick % 8 -eq 0 -and (Get-Busy $p.Id).Count) { $disturbed = ' DISTURBED' }
		try { $p.Refresh(); $peak = [Math]::Max($peak, $p.PeakWorkingSet64) } catch {}
	}
	$watch.Stop()
	$hash = { param($f) if(Test-Path $f) { (Get-FileHash $f).Hash.Substring(0, 16) } else { 'missing' } }
	'{0} days={1} run={2} exit={3} wall={4:N1}s cpu={5:N1}s peak={6:N0}MB state={7} units={8} input={9}{10}' -f $Label, $Days, $i, $p.ExitCode,
		$watch.Elapsed.TotalSeconds, $p.TotalProcessorTime.TotalSeconds, ($peak / 1MB), (& $hash "$dir/state.txt"), (& $hash "$dir/units.txt"), $fingerprint, $disturbed
	if($RoundTrip -ge 0) { Select-String -Path "$dir/stderr.txt" -Pattern '^campaign (digest|round trip)' | ForEach-Object Line }
}
