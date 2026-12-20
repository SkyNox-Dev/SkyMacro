[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$build = Join-Path $project 'build'

$cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $cmake = 'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
if (-not (Test-Path -LiteralPath $cmake -PathType Leaf)) {
    throw 'CMake not found in PATH or Visual Studio 2022 Community installation.'
}
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'

# Configure a clean CMake build.
& $cmake --fresh -S $project -B $build -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }

& $cmake --build $build --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw 'Release build failed.' }

& $ctest --test-dir $build -C Release --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Core tests failed.' }

$binary = Join-Path $build 'Release/SkyMacro.exe'
if (-not (Test-Path -LiteralPath $binary -PathType Leaf)) {
    throw "Missing expected executable: $binary"
}

$file = Get-Item -LiteralPath $binary
$hash = Get-FileHash -LiteralPath $binary -Algorithm SHA256
Write-Host "Built: $($file.FullName)"
Write-Host "Bytes: $($file.Length)"
Write-Host "Unsigned SHA256: $($hash.Hash)"
