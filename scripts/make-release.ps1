# Build a release zip: DLL + docs + installer.
# Usage: .\scripts\make-release.ps1 [-Version 1.0.0]
param([string]$Version = "1.0.0")

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$dll = Join-Path $root 'dist\strawberry-web.dll'
if (-not (Test-Path $dll)) {
  throw "dist\strawberry-web.dll missing - run .\build.ps1 first"
}

$stageRoot = Join-Path $env:TEMP "strawberry-web-release-$Version"
$stage = Join-Path $stageRoot "strawberry-web-plugin-$Version"
if (Test-Path $stageRoot) { Remove-Item $stageRoot -Recurse -Force }
New-Item -ItemType Directory -Path $stage -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $stage 'docs') -Force | Out-Null

Copy-Item $dll (Join-Path $stage 'strawberry-web.dll') -Force
foreach ($file in @('README.md', 'LICENSE', 'PRIVACY.md', 'CHANGELOG.md', 'install.ps1')) {
  $source = Join-Path $root $file
  if (Test-Path $source) { Copy-Item $source $stage -Force }
}
foreach ($file in @('API.md', 'DESIGN.md', 'HOST-API-V2.md', 'settings.png', 'screenshot-demo.png')) {
  $source = Join-Path $root "docs\$file"
  if (Test-Path $source) { Copy-Item $source (Join-Path $stage 'docs') -Force }
}

$zip = Join-Path $root "strawberry-web-plugin-$Version.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $stage -DestinationPath $zip -Force

Write-Host "release zip: $zip"
Write-Host ("size       : {0:N0} KB" -f ((Get-Item $zip).Length / 1KB))
