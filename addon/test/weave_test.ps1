# Weave test: shows a known left/right pattern through Lenovo's GameBridge + BOE weaver, exactly like a
# Parallax game install, to check the interleaving itself (independent of any game's depth).
#
#   .\addon\test\weave_test.ps1                  # official ReShade (what Parallax uses)
#   .\addon\test\weave_test.ps1 -ReShade lenovo  # Lenovo's own ReShade build, for an A/B
#
# Close your right eye: you should see ONLY the cyan circle (left). Close your left eye: ONLY the magenta
# circle (right). Click or press Esc to end early.
#   .\addon\test\weave_test.ps1 -Predictor studio  # 3D Studio's newer boe_ET_Predict (1.0.0.0, Aug 2025)
#   .\addon\test\weave_test.ps1 -Delays 0,30,65,110 -Seconds 30
#       one run per eye-prediction delay (EyePreDelay.ini); the number of white dots at the top is the run
#       number, and a click moves on to the next run
param(
    [ValidateSet('official', 'lenovo')] [string] $ReShade = 'official',
    [ValidateSet('game', 'studio')] [string] $Predictor = 'game',
    [int[]] $Delays = @(),
    [double[]] $Crosstalk = @(),   # e.g. -Crosstalk 0,0.08,0.15,0.25: ghost-reduction strength per run
    [int] $Seconds = 90
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent (Split-Path -Parent $here)
$work = Join-Path $env:TEMP "parallax-weave-test-$ReShade-$Predictor"
if (Test-Path $work) { Remove-Item $work -Recurse -Force }
New-Item -ItemType Directory -Force $work | Out-Null

# Build the host
$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$vs = & "$installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
@"
@echo off
set "PATH=$installer;%PATH%"
call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 9
cl /nologo /O2 /MT /EHsc /std:c++20 /Fo"$work\\" "$here\d3d11_host.cpp" /Fe"$work\host.exe" /link user32.lib /SUBSYSTEM:WINDOWS >nul
"@ | Set-Content "$work\build.bat" -Encoding ascii
cmd /c "`"$work\build.bat`""
if ($LASTEXITCODE -ne 0) { throw 'Could not build the test host' }

# Same payload Parallax installs into a game
$lenovo = 'C:\Program Files\Lenovo\Lenovo 3D Studio\Game Engine'
Copy-Item "$lenovo\GameDll\GameBridge.addon", "$lenovo\GameDll\weave\Runtime_BOE_18NBSDK_ETDX.dll" $work
$predictorDll = if ($Predictor -eq 'studio') { 'C:\Program Files\Lenovo\Lenovo 3D Studio\3D Studio\3DStudio_Data\Plugins\x86_64\boe_ET_Predict.dll' } else { "$lenovo\GameDll\weave\boe_ET_Predict.dll" }
Copy-Item $predictorDll "$work\boe_ET_Predict.dll"
$userHotkey = Join-Path $env:ProgramData "Lenovo_3DDir\GameEngine\$env:USERNAME\Hotkey\Hotkey.ini"
Copy-Item $(if (Test-Path $userHotkey) { $userHotkey } else { "$lenovo\Hotkey\Hotkey.ini" }) "$work\Hotkey.ini"
$delay = "$lenovo\Config\Default\EyePreDelay.ini"
if (Test-Path $delay) { Copy-Item $delay $work } else { Set-Content "$work\EyePreDelay.ini" 'Delay=70,1,0,0' -Encoding ascii }
if ($ReShade -eq 'lenovo') {
    Copy-Item "$lenovo\GameDll\ReShade64.dll" "$work\dxgi.dll"
} else {
    $official = Get-ChildItem "$env:LOCALAPPDATA\Parallax\reshade\*\ReShade64.dll" | Sort-Object { [version]$_.Directory.Name } | Select-Object -Last 1
    if (-not $official) { throw 'Official ReShade is not cached yet; open Parallax once first.' }
    Copy-Item $official.FullName "$work\dxgi.dll"
}
Copy-Item "$here\WeaveTest.fx" "$work\SuperDepth3D.fx"
Copy-Item "$root\parallax\payload\ParallaxDeghost.fx" $work
$ini = Get-Content "$lenovo\Config\Default\ReShade.ini"
$ini = $ini -replace '^EffectSearchPaths=.*', 'EffectSearchPaths=.\' -replace '^TextureSearchPaths=.*', 'TextureSearchPaths=.\' `
            -replace '^IntermediateCachePath=.*', "IntermediateCachePath=$work\cache" -replace '^PresetPath=.*', 'PresetPath=.\ReShadePreset.ini' `
            -replace '^KeyOverlay=.*', 'KeyOverlay=45,0,1,0'
[IO.File]::WriteAllLines("$work\ReShade.ini", $ini)
[IO.File]::WriteAllLines("$work\ReShadePreset.ini", @('Techniques=SuperDepth3D@SuperDepth3D.fx', 'TechniqueSorting=SuperDepth3D@SuperDepth3D.fx'))

# GameBridge only turns the panel to 3D when it finds Game Engine's window; Parallax's beacon stands in.
$py = Join-Path $root '.venv\Scripts\python.exe'
$beacon = Start-Process $py -ArgumentList '-m', 'parallax', 'beacon' -WorkingDirectory $root -WindowStyle Hidden -PassThru
try {
    Start-Sleep -Milliseconds 800
    # One run per delay or per ghost-reduction strength (dots at the top = run number)
    $runs = if ($Delays.Count) { $Delays } elseif ($Crosstalk.Count) { $Crosstalk } else { @($null) }
    for ($i = 0; $i -lt $runs.Count; $i++) {
        $techs = 'SuperDepth3D@SuperDepth3D.fx' + $(if ($Crosstalk.Count) { ',ParallaxDeghost@ParallaxDeghost.fx' } else { '' })
        $preset = @("Techniques=$techs", "TechniqueSorting=$techs")
        if ($null -ne $runs[$i]) {
            $preset += @('', '[SuperDepth3D.fx]', "RunIndex=$($i + 1)")
            if ($Delays.Count) {
                Set-Content "$work\EyePreDelay.ini" "Delay=$($runs[$i]),1,0,0" -Encoding ascii
                Write-Host "Run $($i + 1): Delay=$($runs[$i])"
            } else {
                $preset += @('', '[ParallaxDeghost.fx]', ('Crosstalk={0:0.000000}' -f $runs[$i]))
                Write-Host "Run $($i + 1): Ghost reduction=$($runs[$i])"
            }
        }
        [IO.File]::WriteAllLines("$work\ReShadePreset.ini", $preset)
        $host_ = Start-Process "$work\host.exe" -ArgumentList '--fullscreen', $Seconds -WorkingDirectory $work -PassThru
        $host_.WaitForExit()
    }
} finally {
    if (-not $beacon.HasExited) { Stop-Process -Id $beacon.Id -Force }
}

Write-Host "--- ReShade ($ReShade) / GameBridge log"
Get-ChildItem $work -Filter 'ReShade.log*' | ForEach-Object {
    Get-Content $_.FullName | Select-String -Pattern 'Initializing crosire|GameBridge|SuperDepth3D|error|ERROR' | ForEach-Object Line
}
