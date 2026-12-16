# Desktop launcher for Mercator: opens the newest build on the vanilla EU4 data.
# It copies build-engine\Release\Mercator.exe to Mercator-play.exe and starts the copy, so the build output is never
# locked by a running game and the next build still links. When Mercator-play.exe is already running, the copy is
# skipped and another window starts from the existing copy.
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$release = Join-Path $repo 'build-engine\Release'
$eu4 = 'D:\SteamLibrary\steamapps\common\Europa Universalis IV'
$built = Join-Path $release 'Mercator.exe'
$play = Join-Path $release 'Mercator-play.exe'
try {
	if(-not (Test-Path $built)) { throw "No build found at $built" }
	if(-not (Get-Process -Name 'Mercator-play' -ErrorAction SilentlyContinue)) { Copy-Item -LiteralPath $built -Destination $play -Force }
	Start-Process -FilePath $play -WorkingDirectory $release -ArgumentList "--eu4-map-ui `"$repo`" `"$eu4`""
} catch {
	Add-Type -AssemblyName System.Windows.Forms
	[System.Windows.Forms.MessageBox]::Show("Mercator could not start: $($_.Exception.Message)", 'Mercator') | Out-Null
}
