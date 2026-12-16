<#
.SYNOPSIS
  A whole Mercator game headless, from the 1444.11.11 start: writes <Out>-years.txt (MERCATOR_YEAR_LOG), <Out>-state.txt,
  <Out>-units.txt and <Out>.err (the clock profile). Run it from a copied Mercator.exe so builds can still link, and as its
  own process: powershell -NoProfile -ExecutionPolicy Bypass -File run_game.ps1 -Exe <copy> -Out <prefix> [-Seed n].
#>
param([Parameter(Mandatory)][string]$Exe, [Parameter(Mandatory)][string]$Out, [int]$Days = 137300, [string]$Seed = '',
	[string]$Repo = '', [string]$Eu4 = 'D:\SteamLibrary\steamapps\common\Europa Universalis IV')
if(-not $Repo) { $Repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path }
Set-Location (Join-Path $Repo 'build-engine')
$env:ALICE_NO_DIALOGS = '1'; $env:MERCATOR_HIDDEN_WINDOW = '1'; $env:MERCATOR_DATA_DIR = "$PWD\preview-test"; $env:MERCATOR_PARITY_SIZE = '640x360'
$env:MERCATOR_CLOCK_PROFILE = "$Days"; $env:MERCATOR_YEAR_LOG = "$Out-years.txt"
$env:MERCATOR_UNITS_DUMP = "$Out-units.txt"; $env:MERCATOR_STATE_DUMP = "$Out-state.txt"
if($Seed) { $env:MERCATOR_SEED = $Seed }
$p = Start-Process $Exe -ArgumentList "--eu4-map-ui $Repo `"$Eu4`" $Out.bmp" -Wait -PassThru -RedirectStandardError "$Out.err" -RedirectStandardOutput "$Out.out" -NoNewWindow
"exit code $($p.ExitCode)" | Set-Content "$Out.exit"
Get-Content "$Out.err" | Select-String '^clock profile' | ForEach-Object { $_.Line }
