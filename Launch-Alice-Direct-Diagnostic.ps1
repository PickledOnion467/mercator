param(
    [ValidateSet('static', 'raw', 'weights', 'identity', 'bind', 'onebone', 'animpos', 'animrot', 'animdelta', 'animdeltafull', 'animdeltapost', 'animated')]
    [string]$Mode = 'animated',
    [string]$Scenario
)

# This intentionally bypasses launch_alice.exe.  Alice itself needs a prepared
# scenario file as its first argument, so use the newest one unless callers
# explicitly provide another scenario filename or absolute path.
$gameRoot = 'D:\SteamLibrary\steamapps\common\Victoria 2'
$alice = Join-Path $gameRoot 'Alice.exe'
$scenarioRoot = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Project Alice\scenarios'

if (-not (Test-Path -LiteralPath $alice)) {
    throw "Alice executable was not found: $alice"
}

if ([string]::IsNullOrWhiteSpace($Scenario)) {
    $candidate = Get-ChildItem -LiteralPath $scenarioRoot -File -Filter '*.bin' -ErrorAction Stop |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1
    if ($null -eq $candidate) {
        throw "No generated Project Alice scenario was found in: $scenarioRoot"
    }
    $Scenario = $candidate.Name
} elseif (Test-Path -LiteralPath $Scenario) {
    # Alice resolves bare names inside its scenario directory.  Supply the
    # corresponding name when an absolute local scenario was requested.
    $Scenario = (Get-Item -LiteralPath $Scenario).Name
}

$env:ALICE_SKINNING_MODE = $Mode
$exeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $alice).Hash
$shaderPath = Join-Path $gameRoot 'assets\shaders\glsl\model3d_skinned_v.glsl'
$shaderHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $shaderPath).Hash
$record = "{0:u} direct=true mode={1} scenario={2} exe_sha256={3} shader_sha256={4}" -f (Get-Date), $Mode, $Scenario, $exeHash, $shaderHash
Add-Content -LiteralPath (Join-Path $gameRoot 'Alice-Skinning-Diagnostic.log') -Value $record
Write-Host $record

Start-Process -FilePath $alice -ArgumentList @($Scenario) -WorkingDirectory $gameRoot -Wait
