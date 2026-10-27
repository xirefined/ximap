# Builds minimapnative (the DLL and the replay tool, in WSL with MinGW), runs its tests, and copies the addon into
# Ashita's addons folder (a folder of its own: ashita\addons\minimapnative). Loading it is your step:
#   /addon load minimapnative      (instead of minimapcontrol; before or after hdui)
param([string]$Ashita = 'C:\Games\FFXI\ashita', [switch]$NoBuild)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$version = (Select-String -Path "$root\addon\minimapnative\minimapnative.lua" -Pattern "addon.version\s*=\s*'([^']+)'").Matches[0].Groups[1].Value
if (-not $NoBuild) {
    wsl -e bash -lc "cd '$(wsl -e wslpath -a ($root -replace '\\', '/'))/dll' && bash build.sh $version"
    if ($LASTEXITCODE) { throw 'build failed' }
}
Push-Location "$root\tests"
try {
    foreach ($f in Get-ChildItem ..\addon\minimapnative\*.lua) {
        wsl -e luajit -e "assert(loadfile([[../addon/minimapnative/$($f.Name)]]))"
        if ($LASTEXITCODE) { throw "syntax error in $($f.Name)" }
    }
    wsl -e luajit test_addon.lua | Out-Null
    if ($LASTEXITCODE) { throw 'addon test failed (tests\test_addon.lua)' }
    & .\test_gdip.exe | Out-Null                 # (the plugin's map built through gdiphook.h, against real GDI+)
    if ($LASTEXITCODE) { throw 'GDI+ test failed (tests\test_gdip.exe)' }
    $ffxi = Join-Path (Split-Path $Ashita -Parent) 'SquareEnix\FINAL FANTASY XI'
    if (Test-Path "$ffxi\ROM") {
        & .\test_dat.exe "$root\dll\minimapnative-$version.dll" $ffxi | Out-Null
        if ($LASTEXITCODE) { throw 'DAT test failed (tests\test_dat.exe)' }
        # (the window's layout and drawing, on hdui's in-game captures with the map in them; skipped when there are none)
        python test_layout.py "$root\dll\minimapnative-$version.dll" | Out-Null
        if ($LASTEXITCODE) { throw 'layout test failed (python tests\test_layout.py)' }
    }
} finally { Pop-Location }
$dest = Join-Path $Ashita 'addons\minimapnative'
New-Item -ItemType Directory -Force -Path $dest | Out-Null
Copy-Item "$root\addon\minimapnative\*.lua", "$root\addon\minimapnative\LICENSE-minimapcontrol.txt" $dest -Force
Copy-Item "$root\dll\minimapnative-$version.dll" $dest -Force
"minimapnative $version installed in $dest"
