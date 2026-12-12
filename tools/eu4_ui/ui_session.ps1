<#
.SYNOPSIS
  Drives a local EU4 for UI fidelity comparisons with Mercator: an isolated test configuration, automated captures and
  input, and a full restore of the owner's files afterwards.

.DESCRIPTION
  One action per call; the session's state (process, window, backup folder) is kept in <RunDir>\session-<Target>.json.

    start    Refuses if eu4.exe is already running (never touches a personal session). Backs up settings.txt,
             dlc_load.json, continue_game.json, game_data.json, gameplaysettings.txt and the autosave files, then sets a
             borderless window of -Width x -Height, no mods, all installed DLC, autosave off, and starts eu4.exe directly
             (not through Steam) with -skiplauncher and -Args. Accepts the message box EU4 shows when started without
             Steam, waits for the game window and places it at the primary screen's origin.
    dialogs  Accepts any message boxes the game shows, logging their text.
    capture  Saves the client area as PNG (-File).
    move / click / press / release / wheel / key
             Input in client coordinates: -X -Y, -Button left|right|middle, -Hold ms, -Double, -Notches n,
             -Keys "F1" or "ctrl+s" (virtual-key names: letters, digits, F1-F12, space, escape, return, tab, add,
             subtract, pause, up/down/left/right, ctrl, shift, alt).
    stop     Closes EU4 and restores every backed-up file byte for byte (also restores if EU4 already exited).

  The window must stay in front for captures and input: other windows over it would be captured instead.

.EXAMPLE
  powershell -File tools\eu4_ui\ui_session.ps1 -Action start -Width 1920 -Height 1080 -Args '-start_tag=FRA'
  powershell -File tools\eu4_ui\ui_session.ps1 -Action capture -File D:\eu4_ui_runs\fra_hud.png
  powershell -File tools\eu4_ui\ui_session.ps1 -Action stop
#>
param(
	[Parameter(Mandatory)][ValidateSet('start', 'dialogs', 'capture', 'move', 'click', 'press', 'release', 'wheel', 'key', 'stop', 'status')][string]$Action,
	[ValidateSet('eu4', 'mercator')][string]$Target = 'eu4',
	[string]$Exe = '', [string]$Repo = '', [string]$Tag = 'FRA',
	[int]$Width = 1920, [int]$Height = 1080, [string]$Args = '',
	[string]$File = '', [int]$X = 0, [int]$Y = 0, [string]$Button = 'left', [int]$Hold = 60, [switch]$Double, [int]$Notches = 1,
	[string]$Keys = '', [int]$WaitSeconds = 600,
	[string]$RunDir = 'D:\eu4_ui_runs',
	[string]$Eu4Dir = 'D:\SteamLibrary\steamapps\common\Europa Universalis IV',
	[string]$UserDir = (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Paradox Interactive\Europa Universalis IV')
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
if(-not ('Win32Ui' -as [type])) { Add-Type -Path (Join-Path $PSScriptRoot 'Win32Ui.cs') -ReferencedAssemblies System.Drawing }
New-Item -ItemType Directory -Force $RunDir | Out-Null
$stateFile = Join-Path $RunDir "session-$Target.json"
$log = Join-Path $RunDir 'session_log.txt'
function Write-Log([string]$m) { $line = "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m"; Write-Output $line; Add-Content -Path $log -Value $line }
function Get-State { if(Test-Path $stateFile) { return Get-Content $stateFile -Raw | ConvertFrom-Json } return $null }

$owned = @('settings.txt', 'dlc_load.json', 'continue_game.json', 'game_data.json', 'gameplaysettings.txt',
	'save games\autosave.eu4', 'save games\old_autosave.eu4', 'save games\older_autosave.eu4')

function Get-GameWindow([int]$procId) {
	foreach($h in [Win32Ui]::TopWindows($procId)) { if([Win32Ui]::ClassOf($h) -ne '#32770') { return $h } }
	return [IntPtr]::Zero
}
function Accept-Dialogs([int]$procId) {
	$n = 0
	foreach($h in [Win32Ui]::TopWindows($procId)) {
		if([Win32Ui]::ClassOf($h) -ne '#32770') { continue }
		$text = [Win32Ui]::DialogText($h)
		$pressed = [Win32Ui]::AcceptDialog($h)
		Write-Log "Accepted dialog [$text] with [$pressed]"
		$n++
	}
	return $n
}
function Restore-Owned($state) {
	if(Get-Process -Id $state.pid -ErrorAction SilentlyContinue) {
		Stop-Process -Id $state.pid -Force   # before restoring: EU4 rewrites settings.txt when it exits normally
		Start-Sleep 3
	}
	foreach($rel in $owned) {
		$target = Join-Path $UserDir $rel
		$copy = Join-Path $state.backup ($rel -replace '[\\/]', '__')
		if(Test-Path $copy) { Copy-Item $copy $target -Force }
		elseif(Test-Path $target) { Remove-Item $target -Force; Write-Log "Removed $rel (it did not exist before the session)" }
	}
	Write-Log "Restored the owner's files from $($state.backup)"
}

switch($Action) {
	'start' {
		if($Target -eq 'mercator') {
			# Mercator: a copied executable (so builds can still link), started as -Tag on the start date, in a client of
			# -Width x -Height. Nothing of the owner's is touched; its data folder is the run folder.
			if(-not $Exe) { throw 'Give -Exe (a copy of Mercator.exe).' }
			if(-not $Repo) { $Repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path }
			$env:MERCATOR_START_TAG = $Tag
			$env:MERCATOR_DATA_DIR = Join-Path $RunDir 'mercator-data'
			New-Item -ItemType Directory -Force $env:MERCATOR_DATA_DIR | Out-Null
			$p = Start-Process -FilePath $Exe -ArgumentList @('--eu4-map-ui', "`"$Repo`"", "`"$Eu4Dir`"") -WorkingDirectory (Join-Path $Repo 'build-engine') -PassThru `
				-RedirectStandardError (Join-Path $RunDir 'mercator.err') -RedirectStandardOutput (Join-Path $RunDir 'mercator.out')
			$state = [pscustomobject]@{ pid = $p.Id; hwnd = 0; backup = ''; restored = $false; width = $Width; height = $Height }
			$state | ConvertTo-Json | Set-Content $stateFile
			Write-Log "Started Mercator $Exe as $Tag (pid $($p.Id))"
			$deadline = (Get-Date).AddSeconds($WaitSeconds)
			$hwnd = [IntPtr]::Zero
			while((Get-Date) -lt $deadline -and $hwnd -eq [IntPtr]::Zero) {
				if(-not (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) { throw 'Mercator exited during start-up.' }
				$hwnd = Get-GameWindow $p.Id
				Start-Sleep 1
			}
			if($hwnd -eq [IntPtr]::Zero) { throw 'No Mercator window appeared.' }
			[Win32Ui]::SizeClient($hwnd, 0, 0, $Width, $Height)
			[Win32Ui]::Front($hwnd)
			$state.hwnd = $hwnd.ToInt64()
			$state | ConvertTo-Json | Set-Content $stateFile
			$c = [Win32Ui]::Client($hwnd)
			Write-Log "Mercator window $($state.hwnd): client $($c.Width)x$($c.Height) at $($c.Left),$($c.Top)"
			break
		}
		if(Get-Process eu4 -ErrorAction SilentlyContinue) { throw 'eu4.exe is already running: not interfering with it.' }
		$previous = Get-State
		if($previous -and -not $previous.restored) { throw "An earlier session ($($previous.backup)) was not restored: run -Action stop first." }
		$backup = Join-Path $RunDir ('backup_' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
		New-Item -ItemType Directory -Force $backup | Out-Null
		foreach($rel in $owned) {
			$source = Join-Path $UserDir $rel
			if(Test-Path $source) { Copy-Item $source (Join-Path $backup ($rel -replace '[\\/]', '__')) -Force }
		}
		Write-Log "Backed up the owner's files to $backup"
		$state = [pscustomobject]@{ pid = 0; hwnd = 0; backup = $backup; restored = $false; width = $Width; height = $Height }
		$state | ConvertTo-Json | Set-Content $stateFile
		try {
			$settings = Join-Path $UserDir 'settings.txt'
			$text = [IO.File]::ReadAllText($settings)
			$text = [regex]::Replace($text, '(?s)(graphics=\{\s*size=\{\s*x=)\d+(\s*y=)\d+', "`${1}$Width`${2}$Height")
			$text = [regex]::Replace($text, '(?m)^(\s*fullScreen=)[^\r\n]*', '${1}no')
			# Borderless always fills the monitor; other sizes need a window (its client is the configured size).
			$screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
			$borderless = if($Width -eq $screen.Width -and $Height -eq $screen.Height) { 'yes' } else { 'no' }
			$text = [regex]::Replace($text, '(?m)^(\s*borderless=)[^\r\n]*', "`${1}$borderless")
			$text = [regex]::Replace($text, '(?m)^autosave=[^\r\n]*', 'autosave="NEVER"')
			$text = [regex]::Replace($text, '(?m)^autosave_tocloud=[^\r\n]*', 'autosave_tocloud=no')
			[IO.File]::WriteAllText($settings, $text, (New-Object Text.UTF8Encoding($false)))
			Set-Content -Path (Join-Path $UserDir 'dlc_load.json') -Encoding ascii -Value "{`n  `"enabled_mods`": [],`n  `"disabled_dlcs`": []`n}"
			Write-Log "Test configuration: ${Width}x${Height} (borderless=$borderless), no mods, all installed DLC, autosave off"
			$launchArgs = @('-skiplauncher') + ($Args -split ' ' | Where-Object { $_ })
			# -Tag starts the campaign as that country (paused on the start date) unless -Args names one already.
			if($Tag -and -not ($launchArgs -match '^-start_tag=')) { $launchArgs += "-start_tag=$Tag" }
			$p = Start-Process -FilePath (Join-Path $Eu4Dir 'eu4.exe') -ArgumentList $launchArgs -WorkingDirectory $Eu4Dir -PassThru
			$state.pid = $p.Id
			$state | ConvertTo-Json | Set-Content $stateFile
			Write-Log "Started eu4.exe $($launchArgs -join ' ') (pid $($p.Id)), directly rather than through Steam"
			$deadline = (Get-Date).AddSeconds($WaitSeconds)
			$hwnd = [IntPtr]::Zero
			while((Get-Date) -lt $deadline) {
				if(-not (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) { throw 'EU4 exited during start-up.' }
				Accept-Dialogs $p.Id | Out-Null
				$hwnd = Get-GameWindow $p.Id
				if($hwnd -ne [IntPtr]::Zero) {
					$client = [Win32Ui]::Client($hwnd)
					if($client.Width -eq $Width -and $client.Height -eq $Height) { break }
				}
				Start-Sleep 1
			}
			if($hwnd -eq [IntPtr]::Zero) { throw 'No game window appeared.' }
			[Win32Ui]::Place($hwnd, 0, 0)
			$c0 = [Win32Ui]::Client($hwnd)
			if($c0.Left -ne 0 -or $c0.Top -ne 0) { [Win32Ui]::Place($hwnd, -$c0.Left, -$c0.Top) } # the client, not the frame, at the origin
			# The "Steam is not running" box can come after the game window: keep accepting dialogs for a minute.
			$quiet = (Get-Date).AddSeconds(60)
			while((Get-Date) -lt $quiet) { Accept-Dialogs $p.Id | Out-Null; Start-Sleep 1 }
			[Win32Ui]::Front($hwnd)
			$state.hwnd = $hwnd.ToInt64()
			$state | ConvertTo-Json | Set-Content $stateFile
			$c = [Win32Ui]::Client($hwnd)
			Write-Log "Game window $($state.hwnd): client $($c.Width)x$($c.Height) at $($c.Left),$($c.Top) [$([Win32Ui]::TextOf($hwnd))]"
		} catch {
			Write-Log "Start failed: $_"
			Restore-Owned $state
			$state.restored = $true
			$state | ConvertTo-Json | Set-Content $stateFile
			throw
		}
	}
	'stop' {
		$state = Get-State
		if(-not $state -or $state.restored) { Write-Log 'No session to stop.'; break }
		if($Target -eq 'mercator') {
			if(Get-Process -Id $state.pid -ErrorAction SilentlyContinue) { Stop-Process -Id $state.pid -Force }
			$state.restored = $true
			$state | ConvertTo-Json | Set-Content $stateFile
			Write-Log "Closed Mercator (pid $($state.pid))"
			break
		}
		Restore-Owned $state
		$state.restored = $true
		$state | ConvertTo-Json | Set-Content $stateFile
	}
	'status' { Get-State | ConvertTo-Json }
	default {
		$state = Get-State
		if(-not $state -or $state.restored -or -not (Get-Process -Id $state.pid -ErrorAction SilentlyContinue)) { throw 'No running session.' }
		$hwnd = [IntPtr]$state.hwnd
		if($Action -eq 'dialogs') { Write-Log "Dialogs accepted: $(Accept-Dialogs $state.pid)"; break }
		if(-not [Win32Ui]::IsFront($hwnd)) { [Win32Ui]::Front($hwnd) }
		switch($Action) {
			'capture' { [Win32Ui]::Capture($hwnd, $File); Write-Log "Captured $File" }
			'move' { [Win32Ui]::MoveTo($hwnd, $X, $Y) }
			'click' {
				[Win32Ui]::Click($hwnd, $X, $Y, $Button, $Hold)
				if($Double) { Start-Sleep -Milliseconds 80; [Win32Ui]::Click($hwnd, $X, $Y, $Button, $Hold) }
				Write-Log "Clicked $Button at $X,$Y$(if($Double) { ' (double)' })"
			}
			'press' { [Win32Ui]::MoveTo($hwnd, $X, $Y); [Win32Ui]::Press($Button) }
			'release' { [Win32Ui]::MoveTo($hwnd, $X, $Y); [Win32Ui]::Release($Button) }
			'wheel' { [Win32Ui]::Wheel($hwnd, $X, $Y, $Notches) }
			'key' {
				$codes = @{ ctrl = 0x11; shift = 0x10; alt = 0x12; space = 0x20; escape = 0x1B; return = 0x0D; tab = 0x09; add = 0x6B;
					subtract = 0x6D; pause = 0x13; home = 0x24; end = 0x23; backspace = 0x08; delete = 0x2E; pageup = 0x21; pagedown = 0x22; up = 0x26; down = 0x28; left = 0x25; right = 0x27 }
				$vks = foreach($k in $Keys.ToLower().Split('+')) {
					if($codes.ContainsKey($k)) { $codes[$k] }
					elseif($k -match '^f(\d+)$') { 0x6F + [int]$Matches[1] }
					elseif($k.Length -eq 1) { [int][char]$k.ToUpper() }
					else { throw "Unknown key $k" }
				}
				foreach($vk in $vks) { [Win32Ui]::Key([uint16]$vk, $false); Start-Sleep -Milliseconds 30 }
				[array]::Reverse($vks)
				foreach($vk in $vks) { [Win32Ui]::Key([uint16]$vk, $true); Start-Sleep -Milliseconds 30 }
				Write-Log "Keys $Keys"
			}
		}
	}
}
