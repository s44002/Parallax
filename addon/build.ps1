# Builds the Parallax in-game panel (a 64-bit ReShade add-on) with MSVC.
# Output: parallax\payload\Parallax.addon64, which Parallax copies next to every game it launches in 3D.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent $here
$out = Join-Path $root 'parallax\payload'
$obj = Join-Path $env:TEMP 'parallax-addon-build'
New-Item -ItemType Directory -Force $out, $obj | Out-Null

$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$vs = & "$installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC (Desktop development with C++) is required to build the add-on.' }

$dll = Join-Path $out 'Parallax.addon64'
$bat = Join-Path $obj 'build.bat'
@"
@echo off
set "PATH=$installer;%PATH%"
call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 9
cl /nologo /LD /O2 /MT /EHsc /std:c++20 /W3 /utf-8 /DNDEBUG /I"$here\third_party\reshade" /I"$here\third_party\imgui" /Fo"$obj\\" "$here\ParallaxPanel.cpp" /Fe"$dll" /link /DLL user32.lib /IMPLIB:"$obj\Parallax.lib" /PDB:"$obj\Parallax.pdb"
"@ | Set-Content $bat -Encoding ascii

$ErrorActionPreference = 'Continue'  # cl writes diagnostics to stderr
cmd /c "`"$bat`"" 2>&1 | ForEach-Object { "$_" }
if ($LASTEXITCODE -ne 0) { throw "Add-on build failed ($LASTEXITCODE)" }
Get-Item $dll | Select-Object FullName, Length, LastWriteTime
