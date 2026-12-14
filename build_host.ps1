# Build and run the host-side test suite with MinGW gcc.
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$gcc = (Get-Command gcc -ErrorAction SilentlyContinue)
if ($gcc) { $gcc = $gcc.Source } else { $gcc = "C:\mingw64\bin\gcc.exe" }

New-Item -ItemType Directory -Force "$here\build" | Out-Null
New-Item -ItemType Directory -Force "$here\tests\out" | Out-Null

$srcs = @(
    "src/core.c", "src/ui.c", "src/app.c", "src/fileio.c", "src/color.c", "src/sfmt.c", "src/shape.c",
    "platform/host/plat_host.c", "tests/test_main.c"
) | ForEach-Object { Join-Path $here $_ }

$gccArgs = @(
    "-std=c11", "-O2", "-Wall", "-Wextra",
    "-I", (Join-Path $here "src"),
    "-I", (Join-Path $here "platform"),
    "-I", (Join-Path $here "platform\host")
) + $srcs + @("-o", (Join-Path $here "build\pixelstudio_tests.exe"))

Write-Host "gcc:" $gcc
& $gcc @gccArgs
if ($LASTEXITCODE -ne 0) { Write-Host "compile failed"; exit $LASTEXITCODE }

Push-Location $here
& (Join-Path $here "build\pixelstudio_tests.exe")
$code = $LASTEXITCODE
Pop-Location
exit $code
