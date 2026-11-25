# Run on the Windows PC: uploads Alice, the newest scenario and its mods to your server's website. Only differences are sent.
#   .\publish.ps1 https://alice.example.com                     upload the newest scenario, and play it
#   .\publish.ps1 https://alice.example.com -Scenario X.bin -OnlyUpload
param([Parameter(Mandatory)][string]$Address, [string]$Scenario, [switch]$OnlyUpload,
    [string]$Game = 'D:\SteamLibrary\steamapps\common\Victoria 2')
$arguments = @('publish', $Address)
if ($Scenario) { $arguments += @('--scenario', $Scenario) }
if (-not $OnlyUpload) { $arguments += '--play' }
if (-not $env:ALICE_CONNECT_PASSWORD) {
    $secret = Read-Host 'Owner password' -AsSecureString
    $env:ALICE_CONNECT_PASSWORD = [Net.NetworkCredential]::new('', $secret).Password
}
try { & (Join-Path $Game 'alice_engine_connect.exe') @arguments } finally { $env:ALICE_CONNECT_PASSWORD = $null }
