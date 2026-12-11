# Build Strawberry Web: plugin DLL + standalone demo.
#
# Two Windows pitfalls are handled here on purpose:
#   1) MinGW as.exe/ld.exe cannot handle non-ASCII paths -> build through a
#      subst drive (W:) pointing at this project directory.
#   2) gcc's temp dir must be ASCII too, otherwise it fails with
#      "Cannot create temporary file ... Permission denied".

param(
  [switch]$Install,
  [switch]$DemoOnly,
  [int]$Port = 721
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$drive = 'W:'
$msys = 'C:\msys64\ucrt64'

Write-Host "== ASCII 构建盘 $drive -> $root"
subst $drive /d 2>$null | Out-Null
subst $drive $root | Out-Null
if (-not (Test-Path "$drive\")) { throw "无法创建 $drive 映射" }

$tempDir = "$drive\temp"
New-Item -ItemType Directory -Path $tempDir -Force | Out-Null

$env:PATH = "$msys\bin;C:\msys64\usr\bin;$env:PATH"
$env:TEMP = $tempDir
$env:TMP = $tempDir
$env:TMPDIR = $tempDir

$buildDir = "$drive\build"
$distDir = "$drive\dist"
if ($DemoOnly) { $plugin = 'OFF' } else { $plugin = 'ON' }

Write-Host "== 配置 CMake (BUILD_PLUGIN=$plugin)"
& "$msys\bin\cmake.exe" -S "$drive" -B $buildDir -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH="$msys" `
  -DCMAKE_MAKE_PROGRAM="$msys\bin\ninja.exe" `
  -DBUILD_PLUGIN=$plugin
if ($LASTEXITCODE -ne 0) { throw "CMake 配置失败" }

Write-Host "== 编译"
& "$msys\bin\cmake.exe" --build $buildDir
if ($LASTEXITCODE -ne 0) { throw "编译失败" }

Write-Host "== 组装 dist"
New-Item -ItemType Directory -Path $distDir -Force | Out-Null

# demo bundle (exe + Qt + MinGW runtime so it starts by double-click)
if (Test-Path "$buildDir\strawberry-web-demo.exe") {
  Get-ChildItem $distDir -File | Remove-Item -Force -ErrorAction SilentlyContinue
  Copy-Item "$buildDir\strawberry-web-demo.exe" $distDir -Force
  & "$msys\bin\windeployqt.exe" --release --no-translations --no-opengl-sw `
    --no-system-d3d-compiler --no-compiler-runtime "$distDir\strawberry-web-demo.exe" | Out-Null
  foreach ($dll in @('libstdc++-6.dll', 'libgcc_s_seh-1.dll', 'libwinpthread-1.dll', 'zlib1.dll')) {
    $source = Join-Path "$msys\bin" $dll
    if (Test-Path $source) { Copy-Item $source $distDir -Force }
  }
  @"
@echo off
rem Strawberry Web demo launcher (standalone, simulated player)
start "" "%~dp0strawberry-web-demo.exe" --port $Port --open
"@ | Set-Content -Path "$distDir\run-demo.cmd" -Encoding ASCII
}

if (Test-Path "$buildDir\strawberry-web.dll") {
  Copy-Item "$buildDir\strawberry-web.dll" $distDir -Force
  Write-Host "   plugin: $distDir\strawberry-web.dll"
}

Write-Host ""
Write-Host "== 完成"
if (Test-Path "$distDir\strawberry-web-demo.exe") {
  Write-Host "   demo : $distDir\run-demo.cmd   (http://127.0.0.1:$Port)"
}
if (Test-Path "$distDir\strawberry-web.dll") {
  Write-Host "   插件 : $distDir\strawberry-web.dll"
}
Write-Host ""

if ($Install) {
  & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$root\install.ps1"
}
