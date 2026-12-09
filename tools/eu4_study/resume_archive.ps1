<#
.SYNOPSIS
  Archive-only watcher for an observer study already running (run_observer_study.ps1's loop, without launching EU4 or
  touching its settings). Use it when the study script's watcher stopped but EU4 is still playing: it keeps every January
  (and every month before -MonthlyYears) from now on, and closes EU4 at -EndDate. Settings are restored by the original
  script, which waits for EU4 to exit.
#>
param(
	[Parameter(Mandatory)] [string]$ArchiveDir,
	[string]$EndDate = '1821.1.1',
	[int]$MonthlyYears = 5,
	[string]$UserDir = (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Paradox Interactive\Europa Universalis IV')
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$log = Join-Path $ArchiveDir 'study_log.txt'
function Write-Log([string]$m) { $line = "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m"; Write-Host $line; Add-Content -Path $log -Value $line }
function ConvertTo-GameDate([string]$s) { $y, $m, $d = $s.Split('.') | ForEach-Object { [int]$_ }; return [pscustomobject]@{ Y = $y; M = $m; D = $d; Key = $y * 10000 + $m * 100 + $d } }
function Get-SaveDate([string]$path) {
	$zip = [IO.Compression.ZipFile]::OpenRead($path)
	try { $r = New-Object IO.StreamReader($zip.GetEntry('meta').Open()); $head = $r.ReadToEnd(); $r.Close() } finally { $zip.Dispose() }
	if($head -match 'date=(\d+)\.(\d+)\.(\d+)') { return ConvertTo-GameDate "$($Matches[1]).$($Matches[2]).$($Matches[3])" }
	return $null
}
$end = ConvertTo-GameDate $EndDate
$saveDir = Join-Path $UserDir 'save games'
$rotation = @('autosave.eu4', 'old_autosave.eu4', 'older_autosave.eu4') | ForEach-Object { Join-Path $saveDir $_ }
$seenWrite = @{}
$seenDates = @{}
Get-ChildItem $ArchiveDir -Filter 'save_*.eu4' | ForEach-Object { if($_.BaseName -match 'save_(\d+)_(\d+)_(\d+)') { $seenDates[[int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3]] = $true } }
Write-Log "Archive-only watcher started (the study script's watcher had stopped)."
$lastKey = 0
while(Get-Process eu4 -ErrorAction SilentlyContinue) {
	foreach($file in $rotation) {
		try {
			if(-not (Test-Path $file)) { continue }
			$info = Get-Item $file
			if($seenWrite[$file] -eq $info.LastWriteTime -or ((Get-Date) - $info.LastWriteTime).TotalSeconds -lt 1) { continue }
			$seenWrite[$file] = $info.LastWriteTime
			$date = Get-SaveDate $file
			if(-not $date -or $seenDates.ContainsKey($date.Key)) { continue }
			$seenDates[$date.Key] = $true
			if($date.Key -gt $lastKey) { $lastKey = $date.Key }
			if(($date.Y -lt 1444 + $MonthlyYears) -or $date.M -eq 1) {
				$name = 'save_{0:D4}_{1:D2}_{2:D2}.eu4' -f $date.Y, $date.M, $date.D
				Copy-Item $file (Join-Path $ArchiveDir $name) -Force
				Write-Log ("Kept $name ({0:N1} MB)" -f ($info.Length / 1MB))
			}
		} catch { Write-Log "Skipped $(Split-Path $file -Leaf) this time: $($_.Exception.Message)" }
	}
	if($lastKey -ge $end.Key) { Write-Log "Reached $EndDate; closing EU4."; Get-Process eu4 -ErrorAction SilentlyContinue | Stop-Process -Force; break }
	Start-Sleep 1
}
Write-Log 'Archive-only watcher done.'
