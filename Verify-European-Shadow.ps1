# Project Alice: test -> backup -> deploy -> hash-verify -> launch with avatar diagnostics.
# Never touches v2game.exe. Stops on the first failure.
$ErrorActionPreference = 'Stop'
$src      = 'C:\Users\user\OneDrive\Desktop\Project-Alice-1.1.4-Rust-Phase1-Full\Project-Alice-1.1.4'
$build    = Join-Path $src 'build-rust-shadow-fixed'
$gameRoot = 'D:\SteamLibrary\steamapps\common\Victoria 2'
$stamp    = Get-Date -Format 'yyyyMMdd-HHmmss'
$report   = Join-Path $gameRoot "Alice-Verify-$stamp.txt"
function Log($m) { $m | Tee-Object -FilePath $report -Append }

Set-Location $src
Log "== 1. Tests [gfx][xac] =="
$env:ALICE_TEST_VIC2_ROOT = $gameRoot
$ErrorActionPreference = 'Continue'   # PS 5.1 treats native stderr as an error under 'Stop'
& "$build\tests\Release\tests_project.exe" '[gfx][xac]' 2>&1 | Tee-Object -FilePath $report -Append
$testExit = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
if ($testExit -ne 0) { Log "TESTS FAILED (exit $testExit) - not deploying."; exit 1 }

Log "== 2. Stop Alice.exe only =="
Get-Process -Name Alice -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 1

Log "== 3. Backup + deploy =="
$installed = Join-Path $gameRoot 'Alice.exe'
$backup    = Join-Path $gameRoot "Alice.exe.before-shadow-filter-deploy-$stamp.bak"
Copy-Item -LiteralPath $installed -Destination $backup
Log "backup=$backup"
Copy-Item -LiteralPath "$build\Release\Alice.exe" -Destination $installed -Force

Log "== 4. Hash check =="
$h1 = (Get-FileHash -Algorithm SHA256 "$build\Release\Alice.exe").Hash
$h2 = (Get-FileHash -Algorithm SHA256 $installed).Hash
Log "build=$h1"; Log "installed=$h2"
if ($h1 -ne $h2) { Log 'HASH MISMATCH - stopping.'; exit 1 }

Log "== 5. Launch with diagnostics =="
$diag = Join-Path $gameRoot "Alice-Avatar-Diagnostic-shadowfix-$stamp.log"
$env:ALICE_AVATAR_DIAGNOSTICS = '1'
$env:ALICE_AVATAR_DIAGNOSTIC_FILE = $diag
$env:ALICE_SKINNING_MODE = 'animated'
Remove-Item Env:ALICE_ANIMATION_STATE -ErrorAction SilentlyContinue
Remove-Item Env:ALICE_ANIMATION_TIME -ErrorAction SilentlyContinue
$scenarioRoot = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Project Alice\scenarios'
$scenario = (Get-ChildItem -LiteralPath $scenarioRoot -File -Filter '*.bin' | Sort-Object LastWriteTime -Descending | Select-Object -First 1).Name
Log "scenario=$scenario"; Log "diag=$diag"
Start-Process -FilePath $installed -ArgumentList @($scenario) -WorkingDirectory $gameRoot
Log 'DONE - Alice launched.'
