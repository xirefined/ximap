# Builds minimapnative (the DLL and the replay tool, in WSL with MinGW), runs its tests, and copies the addon into
# Ashita's addons folder (a folder of its own: ashita\addons\minimapnative). Loading it is your step:
#   /addon load minimapnative      (instead of minimapcontrol; before or after hdui)
#   .\tools\install.ps1 [-Ashita <ashita folder>] [-NoBuild]
# The Ashita folder defaults to MMN_ASHITA, from the environment or local.env (beside README.md; not committed). The
# game's folder (for the DAT test) is MMN_FFXI there, or else the SquareEnix\FINAL FANTASY XI beside Ashita's.
param([string]$Ashita = $env:MMN_ASHITA, [switch]$NoBuild)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$local = Join-Path $root 'local.env'
if (Test-Path $local) {                          # (KEY=value lines; the environment's own values win)
    foreach ($line in Get-Content $local) {
        if ($line -match '^\s*(MMN_[A-Z_]+)\s*=\s*(.+?)\s*$' -and -not [Environment]::GetEnvironmentVariable($Matches[1])) {
            Set-Item "env:$($Matches[1])" $Matches[2]
        }
    }
}
if (-not $Ashita) { $Ashita = $env:MMN_ASHITA }
if (-not $Ashita) { throw 'no Ashita folder: pass -Ashita <folder>, or set MMN_ASHITA (in local.env or the environment)' }
$env:MMN_ASHITA = $Ashita                         # (for the tests: the captures they replay are under it)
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
    $ffxi = if ($env:MMN_FFXI) { $env:MMN_FFXI } else { Join-Path (Split-Path $Ashita -Parent) 'SquareEnix\FINAL FANTASY XI' }
    $env:MMN_FFXI = $ffxi                         # (replay.exe reads the game's files from it)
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
