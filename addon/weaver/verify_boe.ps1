# Rebuilds the BOE shader comparison from scratch and runs it:
#   extracts BOE's compiled weaving shader from Lenovo 3D Studio's SOT.dll, builds compare_boe.exe,
#   and checks weave.hlsl against BOE's original on identical inputs (exit 0 = match).
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent (Split-Path -Parent $here)
$out = Join-Path $here '.build\compare'
New-Item -ItemType Directory -Force $out | Out-Null
$sot = 'C:\Program Files\Lenovo\Lenovo 3D Studio\3D Studio\3DStudio_Data\Managed\SOT.dll'
& (Join-Path $root '.venv\Scripts\python.exe') -I (Join-Path $here 'tools\extract_boe_shaders.py') $sot (Join-Path $out 'boe')
if ($LASTEXITCODE -ne 0) { throw 'shader extraction failed' }

$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$vs = & "$installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
@"
@echo off
set "PATH=$installer;%PATH%"
call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 9
cl /nologo /O2 /MT /EHsc /std:c++20 /Fo"$out\\" "$here\compare_boe.cpp" /Fe"$out\compare_boe.exe" >nul
"@ | Set-Content "$out\build.bat" -Encoding ascii
$ErrorActionPreference = 'Continue'
cmd /c "`"$out\build.bat`""
if ($LASTEXITCODE -ne 0) { throw 'compare_boe build failed' }
& "$out\compare_boe.exe" (Join-Path $out 'boe\boe_dxbc_0.bin') (Join-Path $here 'weave.hlsl')
exit $LASTEXITCODE
