# Builds the own-weaver test into %TEMP%\parallax-own-weave and optionally runs it.
#   .\addon\weaver\build_test.ps1            # build only
#   .\addon\weaver\build_test.ps1 -Run       # build and run until Esc/click
#   .\addon\weaver\build_test.ps1 -Run -Seconds 6   # auto-quit (smoke test)
param([switch] $Run, [int] $Seconds = 0)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$out = Join-Path $env:TEMP 'parallax-own-weave'
New-Item -ItemType Directory -Force $out | Out-Null
$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$vs = & "$installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
@"
@echo off
set "PATH=$installer;%PATH%"
call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 9
cl /nologo /O2 /MT /EHsc /std:c++20 /W3 /Fo"$out\\" "$here\own_weave_test.cpp" /Fe"$out\own_weave_test.exe" /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS
"@ | Set-Content "$out\build.bat" -Encoding ascii
$ErrorActionPreference = 'Continue'
cmd /c "`"$out\build.bat`"" 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -match 'error|warning' }
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }
Copy-Item "$here\weave.hlsl" $out -Force
if ($Run) {
    $p = Start-Process "$out\own_weave_test.exe" -ArgumentList $(if ($Seconds) { "$Seconds" } else { '0' }) -WorkingDirectory $out -PassThru
    $p.WaitForExit()
    Get-Content "$out\own_weave_test.log"
}
