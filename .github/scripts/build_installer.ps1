# Makes VanaCore's signed setup, VanaCoreInstaller.exe (installer/vanacore.iss, Inno Setup), from a VanaCore package folder,
# with VanaCore-core-sha256.json (VanaCore.exe's and VanaCore.Core.dll's SHA-256) beside it. release.yaml makes it from the
# package it has just signed, before the release exists; installer.yaml from the zip of a release that does.
#
#   -Version  VanaCore's (0.9.9)
#   -Source   the package folder (VanaCore.exe, VanaCoreApp.exe, scripts\boot.txt, ... in it), signed
#   -Out      the folder the two files are left in
#
# KVU, KVI, KVT, KVS and KVC: the AZURE_* signing secrets. Without them it stops: an unsigned setup is never made.
param(
  [Parameter(Mandatory)][string]$Version,
  [Parameter(Mandatory)][string]$Source,
  [Parameter(Mandatory)][string]$Out
)
$ErrorActionPreference = 'Stop'
if (-not ($env:KVU -and $env:KVI -and $env:KVT -and $env:KVS -and $env:KVC)) {
  throw 'The AZURE_* signing secrets are missing: an unsigned setup is never put on a release'
}
foreach ($file in 'VanaCore.exe', 'VanaCore.Core.dll', 'VanaCoreApp.exe', 'VanaCoreApp.dll', 'scripts/boot.txt') {
  if (-not (Test-Path (Join-Path $Source $file))) { throw "$Source has no $file" }
}
$Source = (Resolve-Path $Source).Path
$Out = (New-Item -ItemType Directory -Path $Out -Force).FullName
$hashes = [ordered]@{}
foreach ($file in 'VanaCore.exe', 'VanaCore.Core.dll') {
  $hashes[$file] = (Get-FileHash -LiteralPath (Join-Path $Source $file) -Algorithm SHA256).Hash
}
$hashes | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Out 'VanaCore-core-sha256.json') -Encoding utf8NoBOM

# Inno Setup 6.6 or newer (the dark style and background image): the runner's may be older, or none
choco upgrade innosetup -y --no-progress
if ($LASTEXITCODE) { throw 'Could not install Inno Setup' }

# Built and signed in one: Inno signs the setup and the uninstaller it puts in (SignTool=azure, vanacore.iss's Sign)
# (the tool unquoted in the command: pwsh would pass its quotes to ISCC escaped, and the runner's temp has no spaces)
$tools = Join-Path $env:RUNNER_TEMP tools
$signer = Join-Path $tools azuresigntool.exe
if (-not (Test-Path $signer)) { # (there already when the same job signed the package)
  dotnet tool install AzureSignTool --version 7.0.1 --tool-path $tools
  if ($LASTEXITCODE) { throw 'Could not install AzureSignTool' }
}
$sign = "$signer sign -kvu $env:KVU -kvi $env:KVI -kvt $env:KVT -kvs $env:KVS -kvc $env:KVC " +
        '-tr http://timestamp.digicert.com -td sha256 -fd sha256 $f'
$iscc = Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'
& $iscc /Q "/Sazure=$sign" /DSign "/DVersion=$Version" "/DSource=$Source" "/O$Out" /FVanaCoreInstaller `
  (Resolve-Path (Join-Path $PSScriptRoot '../../installer/vanacore.iss')).Path
if ($LASTEXITCODE) { throw 'Inno Setup failed' }
$setup = Join-Path $Out VanaCoreInstaller.exe
$status = (Get-AuthenticodeSignature -LiteralPath $setup).Status
if ($status -ne 'Valid') { throw "The setup's signature isn't valid ($status)" }
"VanaCoreInstaller.exe: $([math]::Round((Get-Item $setup).Length / 1MB, 1)) MB, signed"
