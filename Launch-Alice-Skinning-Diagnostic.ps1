param(
    [ValidateSet('static', 'raw', 'weights', 'identity', 'bind', 'onebone', 'animated')]
    [string]$Mode = 'animated'
)

$gameRoot = 'D:\SteamLibrary\steamapps\common\Victoria 2'
$launcher = Join-Path $gameRoot 'launch_alice.exe'

if (-not (Test-Path -LiteralPath $launcher)) {
    throw "Project Alice launcher was not found: $launcher"
}

# This value is inherited only by the game launched by this script.  It leaves
# the user's global environment unchanged and permits repeatable A/B renders.
$env:ALICE_SKINNING_MODE = $Mode
Start-Process -FilePath $launcher -WorkingDirectory $gameRoot -Wait
