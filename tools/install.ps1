# Builds ximap (the DLL and the replay tool, in WSL with MinGW), runs its tests, and copies the addon into
# Ashita's addons folder (a folder of its own: ashita\addons\ximap). Loading it is your step:
#   /addon load ximap      (instead of minimapcontrol; before or after xihdui)
#   .\tools\install.ps1 [-Ashita <ashita folder>] [-NoBuild] [-Version 0.31.0.7]
#   .\tools\install.ps1 -Windower <Windower folder>   Windower's build only (add -Ashita for both): Windower\addons\ximap,
#                                                    the files windower\MANIFEST lists; //lua load ximap
# With XM_WINDOWER set (local.env), a plain install does both, in one run with one build and one version (two runs, the
# second -NoBuild, named the second's files with a version a commit in between had moved on: 2026-12-01); -AshitaOnly
# for Ashita's alone.
# The build's version is this checkout's (tools\xiver.py build: the release, or between releases the release and a
# fourth number from git, never committed), or -Version's: it names the DLL and goes into the entries it installs.
# The Ashita folder defaults to XM_ASHITA, from the environment or local.env (beside README.md; not committed). The
# game's folder (for the DAT test) is XM_FFXI there, or else the SquareEnix\FINAL FANTASY XI beside Ashita's.
param([string]$Ashita = $env:XM_ASHITA, [string]$Windower = '', [switch]$NoBuild, [string]$Version = '', [switch]$AshitaOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$local = Join-Path $root 'local.env'
if (Test-Path $local) {                          # (KEY=value lines; the environment's own values win)
    foreach ($line in Get-Content $local) {
        if ($line -match '^\s*(XM_[A-Z_]+)\s*=\s*(.+?)\s*$' -and -not [Environment]::GetEnvironmentVariable($Matches[1])) {
            Set-Item "env:$($Matches[1])" $Matches[2]
        }
    }
}
if (-not $Ashita) { $Ashita = $env:XM_ASHITA }
$both = $false                                   # (XM_WINDOWER and no -Windower: both loaders, from this one run)
if ($Windower -eq '' -and $env:XM_WINDOWER -and -not $AshitaOnly) { $Windower = $env:XM_WINDOWER; $both = $true }
if (-not $Ashita) { throw 'no Ashita folder: pass -Ashita <folder>, or set XM_ASHITA (in local.env or the environment)' }
$env:XM_ASHITA = $Ashita                         # (for the tests: the captures they replay are under it)
if (-not $Version) {                             # (this checkout's build: each test build's DLL has a name of its own)
    $Version = "$(python -I "$root\tools\xiver.py" build)".Trim()
    if ($LASTEXITCODE -or -not $Version) { throw 'tools\xiver.py build failed' }
}
function Set-Stamp([string]$entry) {             # (the installed entry's version: this build's, the repo's own untouched)
    python -I "$root\tools\xiver.py" stamp $version $entry
    if ($LASTEXITCODE) { throw "tools\xiver.py stamp failed on $entry" }
}
if (-not $NoBuild) {
    wsl -e bash -lc "cd '$(wsl -e wslpath -a ($root -replace '\\', '/'))/dll' && bash build.sh $version"
    if ($LASTEXITCODE) { throw 'build failed' }
}
Push-Location "$root\tests"
try {
    foreach ($f in Get-ChildItem ..\addon\ximap\*.lua) {
        wsl -e luajit -e "assert(loadfile([[../addon/ximap/$($f.Name)]]))"
        if ($LASTEXITCODE) { throw "syntax error in $($f.Name)" }
    }
    wsl -e luajit test_addon.lua | Out-Null
    if ($LASTEXITCODE) { throw 'addon test failed (tests\test_addon.lua)' }
    wsl -e luajit test_windower.lua | Out-Null    # (Windower's entry on stand-ins for its API)
    if ($LASTEXITCODE) { throw 'Windower entry test failed (tests\test_windower.lua)' }
    wsl -e luajit lua51_check.lua | Out-Null     # (the files Windower gets: plain Lua 5.1, nothing of Ashita's)
    if ($LASTEXITCODE) { throw 'Lua 5.1 check failed (tests\lua51_check.lua)' }
    wsl -e luajit test_xireport.lua | Out-Null
    if ($LASTEXITCODE) { throw 'report test failed (tests\test_xireport.lua)' }
    wsl -e luajit test_native.lua | Out-Null     # (the exports as declared, against the C)
    if ($LASTEXITCODE) { throw 'export declarations test failed (tests\test_native.lua)' }
    $wtest = Join-Path (Split-Path $Ashita -Parent) 'windower'   # (not $Windower: PowerShell names ignore case, and it was the -Windower folder, installing there every time)
    if (Test-Path "$wtest\plugins\LuaCore.dll") {   # (Windower's build through its own Lua, outside the game)
        & .\test_wmodule.exe $wtest "$root\dll\ximap-$version-windower.dll" | Out-Null
        if ($LASTEXITCODE) { throw 'Windower module test failed (tests\test_wmodule.exe)' }
    }
    & .\test_render_call.exe | Out-Null          # (Windower's render-thread calls under another addon's Present hook: no loop)
    if ($LASTEXITCODE) { throw 'render call test failed (tests\test_render_call.exe)' }
    & .\test_gdip.exe | Out-Null                 # (the plugin's map built through gdiphook.h, against real GDI+)
    if ($LASTEXITCODE) { throw 'GDI+ test failed (tests\test_gdip.exe)' }
    $ffxi = if ($env:XM_FFXI) { $env:XM_FFXI } else { Join-Path (Split-Path $Ashita -Parent) 'SquareEnix\FINAL FANTASY XI' }
    $env:XM_FFXI = $ffxi                         # (replay.exe reads the game's files from it)
    # (map pictures into their textures over frames, on a device: pictures it makes, and the game's when it is there)
    if (Test-Path "$ffxi\ROM") { & .\test_gmupload.exe "$root\dll\ximap-$version.dll" $ffxi | Out-Null }
    else { & .\test_gmupload.exe "$root\dll\ximap-$version.dll" | Out-Null }
    if ($LASTEXITCODE) { throw 'map upload test failed (tests\test_gmupload.exe)' }
    if (Test-Path "$ffxi\ROM") {
        & .\test_dat.exe "$root\dll\ximap-$version.dll" $ffxi | Out-Null
        if ($LASTEXITCODE) { throw 'DAT test failed (tests\test_dat.exe)' }
        & .\test_gamemap.exe $ffxi | Out-Null       # (the game's own map pictures: found and decoded)
        if ($LASTEXITCODE) { throw 'game map test failed (tests\test_gamemap.exe)' }
        # (the window's layout and drawing, on xihdui's in-game captures with the map in them; skipped when there are none)
        python test_layout.py "$root\dll\ximap-$version.dll" | Out-Null
        if ($LASTEXITCODE) { throw 'layout test failed (python tests\test_layout.py)' }
    }
} finally { Pop-Location }
$cfg = Join-Path $Ashita 'config\addons'
if ($Windower -eq '' -or $both -or $PSBoundParameters.ContainsKey('Ashita')) {
    $dest = Join-Path $Ashita 'addons\ximap'
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    Copy-Item "$root\addon\ximap\*.lua", "$root\addon\ximap\LICENSE-minimapcontrol.txt" $dest -Force
    Copy-Item "$root\dll\ximap-$version.dll" $dest -Force
    Set-Stamp (Join-Path $dest 'ximap.lua')
    "ximap $version installed in $dest"
}
if ($Windower -ne '') {                          # (Windower's: the files windower\MANIFEST lists, its DLL by version)
    $dest = Join-Path $Windower 'addons\ximap'
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    foreach ($p in Get-Content "$root\windower\MANIFEST") {
        if ($p.Trim() -ne '') { Copy-Item (Join-Path $root ($p.Trim() -replace '\{ver\}', $version)) $dest -Force }
    }
    Set-Stamp (Join-Path $dest 'ximap.lua')
    "ximap $version (Windower) installed in $dest"
}
