# Builds windows\dist\X360RemapStudio-<version>-x64.msi from windows\bin\X360RemapStudio.exe:
# Program Files\X360Remap Studio, desktop and Start menu shortcuts, clean uninstall.
# Build the Release exe first (package.ps1 or MSBuild). Needs the WiX command line tool:
#   dotnet tool install --global wix --version 5.0.2
#
#   powershell -ExecutionPolicy Bypass -File installer\build_msi.ps1
$ErrorActionPreference = 'Stop'
$win = Split-Path $PSScriptRoot
$exe = "$win\bin\X360RemapStudio.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw "Missing ${exe}: build Release x64 first." }

# kWinAppVersion is like "1.4.2-pre-t1"; an MSI version takes numbers only, so 1.4.2.
$full = (Select-String -Path "$win\src\model_win.cpp" -Pattern 'kWinAppVersion = "([^"]+)"').Matches[0].Groups[1].Value
$version = [regex]::Match($full, '^\d+(\.\d+){0,3}').Value
$msi = "$win\dist\X360RemapStudio-$full-x64.msi"
New-Item -ItemType Directory -Force "$win\dist" | Out-Null

wix build -arch x64 -d Version=$version -d "Exe=$exe" -d "Icon=$win\assets\X360RemapWindows.ico" `
    -o $msi "$PSScriptRoot\X360RemapStudio.wxs"
if ($LASTEXITCODE -ne 0) { throw 'wix build failed.' }
Remove-Item -Force -ErrorAction SilentlyContinue ([IO.Path]::ChangeExtension($msi, '.wixpdb'))
Write-Host "Done: $msi"
