# Configures and builds with whatever MSVC/CMake/Ninja is available, then runs the tests.
# Usage: powershell -NoProfile -File build.ps1
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$bt = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
if (Test-Path "$bt\VC\Auxiliary\Build\vcvars64.bat") {
    cmd /c "`"$bt\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>nul && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] } }
    $cm = "$bt\Common7\IDE\CommonExtensions\Microsoft\CMake"
    $env:PATH = "$cm\CMake\bin;$cm\Ninja;$env:PATH"
}
cmake -S $root -B "$root\build" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$root\build"
ctest --test-dir "$root\build" --output-on-failure
