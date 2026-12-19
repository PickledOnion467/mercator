# Frame-time benchmark: plays the campaign with a hidden window (nothing appears on the desktop) and prints how long frames
# took. Needs a GPU. Runs <Exe> as <Tag> at <Speed> for <Frames> frames after <AfterDays> undrawn days, at a client size of
# <Width>x<Height>; the size is set from outside so that older builds can be compared. Each frame ends with glFinish, so a
# frame's time is its whole CPU and GPU cost, without waiting for the display. The first <Skip> frames are left out.
# days/s is how fast the campaign ran while drawing. Frames are not day-locked: compare times, not states.
param(
	[Parameter(Mandatory)][string]$Exe,
	[Parameter(Mandatory)][string]$Game,
	[int]$Frames = 1200,
	[int]$AfterDays = 0,
	[int]$Speed = 5,
	[string]$Tag = 'FRA',
	[int]$Width = 3440,
	[int]$Height = 1440,
	[int]$Skip = 60,
	[int]$Runs = 1,
	[string]$Label = 'frames',
	[string]$Out = '',
	[switch]$NoWait
)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class HiddenWindow {
	delegate bool Each(IntPtr h, IntPtr l);
	[StructLayout(LayoutKind.Sequential)] public struct Rect { public int L, T, R, B; }
	[DllImport("user32")] static extern bool EnumWindows(Each f, IntPtr l);
	[DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
	[DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr h, System.Text.StringBuilder s, int n);
	[DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out Rect r);
	[DllImport("user32")] static extern bool GetClientRect(IntPtr h, out Rect r);
	[DllImport("user32")] static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int t, uint flags);
	[DllImport("user32")] static extern bool SetProcessDPIAware();
	public static IntPtr Find(int pid) {
		SetProcessDPIAware();
		IntPtr found = IntPtr.Zero;
		EnumWindows((h, l) => {
			uint owner; GetWindowThreadProcessId(h, out owner);
			var s = new System.Text.StringBuilder(128); GetWindowTextW(h, s, 128);
			if(owner == pid && s.ToString().StartsWith("Project Mercator")) { found = h; return false; }
			return true;
		}, IntPtr.Zero);
		return found;
	}
	public static string Client(IntPtr h) { Rect c; GetClientRect(h, out c); return c.R + "x" + c.B; }
	public static void Resize(IntPtr h, int width, int height) {
		Rect w, c; GetWindowRect(h, out w); GetClientRect(h, out c);
		// no move, no z-order, no activation, asynchronous
		SetWindowPos(h, IntPtr.Zero, 0, 0, width + (w.R - w.L - c.R), height + (w.B - w.T - c.B), 0x4000 | 0x10 | 0x4 | 0x2);
	}
}
'@
$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$Exe = (Resolve-Path $Exe).Path
$Game = (Resolve-Path $Game).Path
if(-not $Out) { $Out = "$repo/build-engine/perf" }
Get-ChildItem env: | Where-Object Name -like 'MERCATOR_*' | ForEach-Object { Remove-Item "env:$($_.Name)" }
function Get-Busy([int]$own) { @(Get-Process Mercator, Mercator_*, link, cl, clang-cl, mercator_sim_tests, mercator_ui_runtime_tests -ErrorAction SilentlyContinue | Where-Object Id -ne $own) }
function Get-Share($sorted, [double]$q) { $sorted[[Math]::Min($sorted.Count - 1, [int][Math]::Floor($q * $sorted.Count))] }
for($i = 1; $i -le $Runs; ++$i) {
	$patience = [Diagnostics.Stopwatch]::StartNew()
	while(-not $NoWait -and (Get-Busy 0).Count -and $patience.Elapsed.TotalMinutes -lt 30) { Start-Sleep -Seconds 2 }
	$dir = Join-Path $Out "$Label-$i"
	New-Item -ItemType Directory -Force "$dir/data" | Out-Null
	$file = "$dir/frames.tsv"
	if(Test-Path $file) { Remove-Item $file }
	$env:ALICE_NO_DIALOGS = '1'
	$env:MERCATOR_HIDDEN_WINDOW = '1'
	$env:MERCATOR_DATA_DIR = "$dir/data"
	$env:MERCATOR_FRAME_PROFILE = $file
	$env:MERCATOR_FRAME_PROFILE_FRAMES = "$Frames"
	$env:MERCATOR_FRAME_PROFILE_SPEED = "$Speed"
	$env:MERCATOR_FRAME_PROFILE_TAG = $Tag
	if($AfterDays) { $env:MERCATOR_FRAME_PROFILE_AFTER_DAYS = "$AfterDays" }
	$p = Start-Process -FilePath $Exe -ArgumentList '--eu4-map-ui', "`"$repo`"", "`"$Game`"" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$dir/stdout.txt" -RedirectStandardError "$dir/stderr.txt"
	$null = $p.Handle
	$window = [IntPtr]::Zero
	$size = 'unknown'
	$disturbed = ''
	$tick = 0
	$limit = [Diagnostics.Stopwatch]::StartNew()
	while(-not $p.WaitForExit(250)) {
		if($window -eq [IntPtr]::Zero) {
			$window = [HiddenWindow]::Find($p.Id)
			if($window -ne [IntPtr]::Zero) { [HiddenWindow]::Resize($window, $Width, $Height) }
		} elseif($tick % 8 -eq 0) { $now = [HiddenWindow]::Client($window); if($now -ne '0x0') { $size = $now } }
		if(++$tick % 8 -eq 0 -and (Get-Busy $p.Id).Count) { $disturbed = ' DISTURBED' }
		if($limit.Elapsed.TotalMinutes -gt 15) { $p.Kill(); $disturbed += ' TIMEOUT' }
	}
	$total = [Collections.Generic.List[double]]::new(); $calendar = [Collections.Generic.List[double]]::new(); $draw = [Collections.Generic.List[double]]::new()
	$first = $null; $last = $null; $n = 0
	if(Test-Path $file) {
		foreach($line in [IO.File]::ReadLines($file)) {
			if($line -notmatch '^\d') { continue }
			if(++$n -le $Skip) { continue }
			$v = $line.Split("`t")
			$calendar.Add([double]$v[1]); $draw.Add([double]$v[3])
			$total.Add([double]$v[1] + [double]$v[2] + [double]$v[3] + [double]$v[4])
			if($null -eq $first) { $first = [int]$v[5] }
			$last = [int]$v[5]
		}
	}
	if(-not $total.Count) { "$Label run=$i exit=$($p.ExitCode) no frames, see $dir"; continue }
	$seconds = ($total | Measure-Object -Sum).Sum / 1000
	$total.Sort(); $calendar.Sort(); $draw.Sort()
	'{0} run={1} exit={2} size={3} frames={4} | frame ms p50={5:N2} p95={6:N2} p99={7:N2} max={8:N1} | draw p50={9:N2} p99={10:N2} | calendar p50={11:N2} p99={12:N2} | days={13} days/s={14:N1}{15}' -f $Label, $i,
		$p.ExitCode, $size, $total.Count, (Get-Share $total 0.5), (Get-Share $total 0.95), (Get-Share $total 0.99), $total[-1],
		(Get-Share $draw 0.5), (Get-Share $draw 0.99), (Get-Share $calendar 0.5), (Get-Share $calendar 0.99), ($last - $first), (($last - $first) / $seconds), $disturbed
}
