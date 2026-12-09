<#
.SYNOPSIS
  Runs EU4 as an observer for a whole game and archives its autosaves, as reference data for Mercator.

.DESCRIPTION
  Meant to be started by the owner (Claude does not launch EU4). It:
   1. backs up dlc_load.json and settings.txt, then switches to no mods and the DLC of -DlcFromSave, monthly compressed autosaves and
      no cloud autosave;
   2. writes a console-commands file (observe, game speed) and starts eu4.exe with -skiplauncher -debug_mode -auto_run;
   3. watches save games\autosave.eu4 and copies each new one to the archive as save_YYYY_MM_DD.eu4: every month for the
      first -MonthlyYears years, then every January;
   4. if EU4 exits before -EndDate (a crash), relaunches it with -continue (best effort), up to -MaxRestarts times;
   5. restores dlc_load.json and settings.txt once EU4 has exited, also after Ctrl+C.
  A log is written to the archive folder (study_log.txt).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\eu4_study\run_observer_study.ps1
  powershell -ExecutionPolicy Bypass -File tools\eu4_study\run_observer_study.ps1 -EndDate 1460.1.1 -MonthlyYears 16
#>
param(
	[string]$ArchiveDir = ("D:\eu4_study\run_" + (Get-Date -Format 'yyyyMMdd_HHmm')),
	[string]$EndDate = '1821.1.1',
	[int]$MonthlyYears = 5,
	[int]$GameSpeed = 5,
	[string]$StartTag = 'FRA',   # the tag the session starts as before 'observe' switches to observer mode
	[int]$MaxRestarts = 5,
	# '' (default) enables all installed DLC; or give a save to use its DLC list instead.
	[string]$DlcFromSave = '',
	[string]$Eu4Dir = 'D:\SteamLibrary\steamapps\common\Europa Universalis IV',
	[string]$UserDir = (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Paradox Interactive\Europa Universalis IV')
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$exe = Join-Path $Eu4Dir 'eu4.exe'
$dlcLoad = Join-Path $UserDir 'dlc_load.json'
$settings = Join-Path $UserDir 'settings.txt'
$autosave = Join-Path $UserDir 'save games\autosave.eu4'
$cmdName = 'observer_study_cmds.txt'
$cmdFile = Join-Path $UserDir $cmdName
foreach($p in @($exe, $dlcLoad, $settings)) { if(-not (Test-Path $p)) { throw "Not found: $p" } }
if(Get-Process eu4 -ErrorAction SilentlyContinue) { throw 'EU4 is already running; close it first.' }

New-Item -ItemType Directory -Force $ArchiveDir | Out-Null
$log = Join-Path $ArchiveDir 'study_log.txt'
function Write-Log([string]$m) { $line = "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m"; Write-Host $line; Add-Content -Path $log -Value $line }

function ConvertTo-GameDate([string]$s) { $y, $m, $d = $s.Split('.') | ForEach-Object { [int]$_ }; return [pscustomobject]@{ Y = $y; M = $m; D = $d; Key = $y * 10000 + $m * 100 + $d } }
$end = ConvertTo-GameDate $EndDate

# The date in a save: compressed saves are zips whose 'meta' entry starts "EU4txt\ndate=Y.M.D"; plain saves start with it.
function Get-SaveDate([string]$path) {
	$bytes = [IO.File]::ReadAllBytes($path)
	if($bytes.Length -gt 4 -and $bytes[0] -eq 0x50 -and $bytes[1] -eq 0x4B) {
		$ms = New-Object IO.MemoryStream(, $bytes)
		$zip = New-Object IO.Compression.ZipArchive($ms)
		try {
			$entry = $zip.GetEntry('meta')
			if(-not $entry) { return $null }
			$r = New-Object IO.StreamReader($entry.Open())
			$head = $r.ReadToEnd(); $r.Close()
		} finally { $zip.Dispose() }
	} else { $head = [Text.Encoding]::ASCII.GetString($bytes, 0, [Math]::Min(512, $bytes.Length)) }
	if($head -match 'date=(\d+)\.(\d+)\.(\d+)') { return ConvertTo-GameDate "$($Matches[1]).$($Matches[2]).$($Matches[3])" }
	return $null
}

# Back up the owner's files (byte for byte) before touching them.
$bakDlc = Join-Path $ArchiveDir 'dlc_load.json.bak'
$bakSet = Join-Path $ArchiveDir 'settings.txt.bak'
Copy-Item $dlcLoad $bakDlc -Force
Copy-Item $settings $bakSet -Force
Write-Log "Backed up dlc_load.json and settings.txt to $ArchiveDir"

$restored = $false
function Restore-Files {
	if($script:restored) { return }
	if(Get-Process eu4 -ErrorAction SilentlyContinue) {
		Write-Log 'EU4 is still running: waiting for it to exit before restoring settings (EU4 rewrites settings.txt on exit).'
		while(Get-Process eu4 -ErrorAction SilentlyContinue) { Start-Sleep 5 }
	}
	Copy-Item $bakDlc $dlcLoad -Force
	Copy-Item $bakSet $settings -Force
	if(Test-Path $cmdFile) { Remove-Item $cmdFile -Force }
	$script:restored = $true
	Write-Log 'Restored dlc_load.json and settings.txt; removed the commands file.'
}

try {
	# No mods; DLC as in -DlcFromSave (or all).
	$disabled = @()
	if($DlcFromSave) {
		$meta = $null
		$zip = [IO.Compression.ZipFile]::OpenRead($DlcFromSave)
		try { $r = New-Object IO.StreamReader($zip.GetEntry('meta').Open()); $meta = $r.ReadToEnd(); $r.Close() } finally { $zip.Dispose() }
		$block = [regex]::Match($meta, 'dlc_enabled=\{([^}]*)\}').Groups[1].Value
		$enabled = [regex]::Matches($block, '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value }
		foreach($f in Get-ChildItem (Join-Path $Eu4Dir 'dlc') -Recurse -Filter *.dlc) {
			$m = [regex]::Match((Get-Content $f.FullName -Raw), 'name\s*=\s*"([^"]+)"')
			if($m.Success -and $enabled -notcontains $m.Groups[1].Value) { $disabled += 'dlc/' + $f.Directory.Name + '/' + $f.Name }
		}
		Write-Log "DLC from $(Split-Path $DlcFromSave -Leaf): $($enabled.Count) enabled in the save, $($disabled.Count) installed DLC disabled."
	}
	$list = ($disabled | ForEach-Object { "    `"$_`"" }) -join ",`n"
	Set-Content -Path $dlcLoad -Encoding ascii -Value ("{`n  `"enabled_mods`": [],`n  `"disabled_dlcs`": [" + $(if($list) { "`n$list`n  " } else { '' }) + "]`n}")
	# Monthly compressed autosaves, not to the cloud.
	$text = [IO.File]::ReadAllText($settings)
	# [^\r\n]* keeps the file's CRLF line endings intact.
	$text = [regex]::Replace($text, '(?m)^autosave=[^\r\n]*', 'autosave="MONTHLY"')
	$text = [regex]::Replace($text, '(?m)^autosave_tocloud=[^\r\n]*', 'autosave_tocloud=no')
	$text = [regex]::Replace($text, '(?m)^compress_autosave=[^\r\n]*', 'compress_autosave=yes')
	[IO.File]::WriteAllText($settings, $text, (New-Object Text.UTF8Encoding($false)))
	Set-Content -Path $cmdFile -Encoding ascii -Value "observe`ngamespeed $GameSpeed"
	Write-Log "Playset: no mods. Autosave monthly, compressed, local. Commands: observe, gamespeed $GameSpeed."

	$restarts = 0
	# EU4 rotates autosave -> old_autosave -> older_autosave. At speed 5 a month passes in a few seconds, so all three
	# are checked every second and each game date is kept once. Files from before the launch are not this run's.
	$saveDir = Split-Path $autosave
	$rotation = @('autosave.eu4', 'old_autosave.eu4', 'older_autosave.eu4') | ForEach-Object { Join-Path $saveDir $_ }
	$launchTime = Get-Date
	$seenWrite = @{}
	$seenDates = @{}
	$lastKey = 0
	$kept = 0
	$launch = { param($continue)
		$launchArgs = @('-skiplauncher', '-debug_mode', "-auto_run=$cmdName")
		if($continue) { $launchArgs += '-continue' } else { $launchArgs += "-start_tag=$StartTag" }
		# Through Steam (-applaunch 236850): started directly, eu4.exe can hang on its splash screen.
		$steam = (Get-Process steam -ErrorAction SilentlyContinue | Select-Object -First 1).Path
		if($steam) {
			Start-Process -FilePath $steam -ArgumentList (@('-applaunch', '236850') + $launchArgs) | Out-Null
			Write-Log ("Started EU4 through Steam: " + ($launchArgs -join ' '))
		} else {
			Start-Process -FilePath $exe -ArgumentList $launchArgs -WorkingDirectory $Eu4Dir | Out-Null
			Write-Log ("Steam is not running; started eu4.exe directly: " + ($launchArgs -join ' '))
		}
	}
	& $launch $false
	Start-Sleep 30

	$done = $false
	while(-not $done) {
		foreach($file in $rotation) {
			if(-not (Test-Path $file)) { continue }
			$info = Get-Item $file
			if($info.LastWriteTime -lt $launchTime -or $seenWrite[$file] -eq $info.LastWriteTime) { continue }
			if(((Get-Date) - $info.LastWriteTime).TotalSeconds -lt 1) { continue }   # still being written
			$seenWrite[$file] = $info.LastWriteTime
			try { $date = Get-SaveDate $file } catch { $date = $null; Write-Log "Could not read the date of $(Split-Path $file -Leaf): $_" }
			if(-not $date -or $seenDates.ContainsKey($date.Key)) { continue }
			$seenDates[$date.Key] = $true
			if($date.Key -gt $lastKey) { $lastKey = $date.Key }
			if(($date.Y -lt 1444 + $MonthlyYears) -or $date.M -eq 1) {
				$name = 'save_{0:D4}_{1:D2}_{2:D2}.eu4' -f $date.Y, $date.M, $date.D
				Copy-Item $file (Join-Path $ArchiveDir $name) -Force
				$kept++
				Write-Log ("Kept $name ({0:N1} MB, $kept so far)" -f ($info.Length / 1MB))
			}
		}
		if($lastKey -ge $end.Key) {
			Write-Log "Reached $EndDate; closing EU4."
			Get-Process eu4 -ErrorAction SilentlyContinue | Stop-Process -Force
			$done = $true; break
		}
		if(-not (Get-Process eu4 -ErrorAction SilentlyContinue)) {
			if($restarts -ge $MaxRestarts) { Write-Log "EU4 exited and $MaxRestarts restarts are used up; stopping."; break }
			$restarts++
			Write-Log "EU4 exited at $lastKey before $EndDate; relaunching with -continue ($restarts of $MaxRestarts)."
			Start-Sleep 10
			& $launch $true
			Start-Sleep 30
		}
		Start-Sleep 1
	}
	Write-Log "Done: $kept saves in $ArchiveDir. Restoring your settings."
} finally {
	Restore-Files
}
