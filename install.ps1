# Install the Strawberry Web plugin DLL.
# Usage: .\install.ps1 [-Restart]
param([switch]$Restart)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$dll = Join-Path $root 'dist\strawberry-web.dll'
if (-not (Test-Path $dll)) { throw "找不到 $dll，请先运行 build.ps1" }

$install = Join-Path $env:LOCALAPPDATA 'Programs\Strawberry'
$plugins = Join-Path $install 'plugins'
if (-not (Test-Path $install)) { throw "找不到 Strawberry 安装目录：$install" }
New-Item -ItemType Directory -Path $plugins -Force | Out-Null

$running = Get-Process strawberry -ErrorAction SilentlyContinue
if ($running) {
  if (-not $Restart) {
    Write-Host "Strawberry 正在运行，关闭后重新启动才会加载新插件。"
    Write-Host "或者用:  .\install.ps1 -Restart"
  } else {
    Write-Host "== 关闭 Strawberry"
    $running | Stop-Process
    Start-Sleep -Milliseconds 800
  }
}

$target = Join-Path $plugins 'strawberry-web.dll'
if (Test-Path $target) {
  Copy-Item $target "$target.bak" -Force
}
Copy-Item $dll $target -Force
Write-Host "== 已安装: $target"

if ($Restart) {
  Write-Host "== 启动 Strawberry"
  Start-Process (Join-Path $install 'strawberry.exe')
}
