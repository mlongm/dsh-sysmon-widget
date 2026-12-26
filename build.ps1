param(
    [string]$OutDir = (Join-Path $PSScriptRoot 'dist')
)

$ErrorActionPreference = 'Stop'
$gxx = (Get-Command g++ -ErrorAction Stop).Source
$windres = (Get-Command windres -ErrorAction Stop).Source
$objDir = Join-Path $env:TEMP ('system-monitor-widget-build-' + [guid]::NewGuid().ToString('N'))
$mappedDrive = $null

# Older MinGW windres does not quote its internal preprocessor path when
# MinGW is installed under "C:\Program Files". A temporary subst drive keeps
# that path space-free and is removed again in finally.
if ((Split-Path -Parent $windres) -match '\s') {
    $mingwRoot = Split-Path -Parent (Split-Path -Parent $windres)
    foreach ($letter in @('Z','Y','X','W','V','U','T','S','R','Q','P','O','N','M')) {
        if (-not (Test-Path "${letter}:\")) {
            & subst "${letter}:" $mingwRoot | Out-Null
            if ($LASTEXITCODE -eq 0) {
                $mappedDrive = "${letter}:"
                break
            }
        }
    }
    if ($null -eq $mappedDrive) { throw 'Could not create a temporary drive mapping for MinGW' }
    $windres = Join-Path $mappedDrive 'bin\windres.exe'
    $gxx = Join-Path $mappedDrive 'bin\g++.exe'
}

New-Item -ItemType Directory -Force -Path $objDir | Out-Null
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

Push-Location $PSScriptRoot
try {
    $resObj = Join-Path $objDir 'app.res.o'
    $exePath = Join-Path $OutDir 'SystemMonitorWidget.exe'
    & $windres 'app.rc' -O coff -o $resObj
    if ($LASTEXITCODE -ne 0) { throw 'windres failed' }

    & $gxx -std=c++17 -O2 -s -Wall -Wextra -Wno-cast-function-type `
        -DUNICODE -D_UNICODE -municode -mwindows `
        -static -static-libgcc -static-libstdc++ `
        'src\main.cpp' $resObj -o $exePath `
        -luser32 -lgdi32 -ladvapi32 -lshell32 -lpdh
    if ($LASTEXITCODE -ne 0) { throw 'g++ failed' }

    $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
    $lhm = Join-Path $PSScriptRoot 'vendor\LibreHardwareMonitor\LibreHardwareMonitorLib.dll'
    $sensorExe = Join-Path $OutDir 'SensorBridge.exe'
    Copy-Item -Force $lhm (Join-Path $OutDir 'LibreHardwareMonitorLib.dll')
    & $csc /nologo /target:winexe /optimize+ /out:$sensorExe "/r:$lhm" /r:System.dll /r:System.Core.dll 'src\SensorBridge.cs'
    if ($LASTEXITCODE -ne 0) { throw 'csc failed' }

    Write-Output "BUILT: $exePath"
    Write-Output "BUILT: $sensorExe"
    Get-Item $exePath, $sensorExe, (Join-Path $OutDir 'LibreHardwareMonitorLib.dll') | Select-Object FullName, Length
}
finally {
    Pop-Location
    Remove-Item -Recurse -Force $objDir -ErrorAction SilentlyContinue
    if ($null -ne $mappedDrive) { & subst $mappedDrive /D | Out-Null }
}
