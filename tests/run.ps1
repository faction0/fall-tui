# Builds the project and runs the test suite on Windows.
#
#   .\tests\run.ps1            configure (if needed), build, run the tests
#   .\tests\run.ps1 -Clean     wipe the build directory first

param(
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

$Root  = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root "build-win"

if ($Clean -and (Test-Path $Build)) {
    Remove-Item -Recurse -Force $Build
}

cmake -S $Root -B $Build | Out-Null
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build $Build --config Debug --parallel | Out-Null
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$TestExe = Join-Path $Build "Debug\fall-tui-tests.exe"
if (-not (Test-Path $TestExe)) {
    $TestExe = Join-Path $Build "fall-tui-tests.exe"
}

& $TestExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
