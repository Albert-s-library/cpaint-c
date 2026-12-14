# Build the PC preview (Win32 window) of PixelStudio.
#   .\build_win32.ps1            just build
#   .\build_win32.ps1 -Launch    build and start the window
param([switch]$Launch)

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$gcc = (Get-Command gcc -ErrorAction SilentlyContinue)
if ($gcc) { $gcc = $gcc.Source } else { $gcc = "C:\mingw64\bin\gcc.exe" }

New-Item -ItemType Directory -Force "$here\build" | Out-Null

$srcs = @(
    "src/core.c", "src/ui.c", "src/app.c", "src/fileio.c", "src/color.c", "src/sfmt.c", "src/shape.c",
    "platform/win32/plat_win32.c", "platform/win32/main_win.c"
) | ForEach-Object { Join-Path $here $_ }

$gccArgs = @(
    "-std=c11", "-O2", "-Wall", "-Wextra", "-mwindows",
    "-I", (Join-Path $here "src"),
    "-I", (Join-Path $here "platform"),
    "-I", (Join-Path $here "platform\win32")
) + $srcs + @("-o", (Join-Path $here "build\pixelstudio_win.exe"), "-lgdi32", "-luser32")

Write-Host "gcc:" $gcc
& $gcc @gccArgs
if ($LASTEXITCODE -ne 0) { Write-Host "build failed"; exit $LASTEXITCODE }
Write-Host "ok -> build\pixelstudio_win.exe"

if ($Launch) {
    Start-Process (Join-Path $here "build\pixelstudio_win.exe") -WorkingDirectory (Join-Path $here "build")
    Write-Host "launched (files are written next to the exe)"
}
