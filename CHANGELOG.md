# Changelog

## 0.24.1 (2026-10-28)

- The game's own map screen (Commands > Map) shows you where you are while it is open, not only where you were when
  you opened it ("Live position on the game's map" in `/xm`, Map, or `/xm follow on | off`).

## 0.24.0 (2026-10-28)

- The game's map points on the maps: home points, survival guides, zone changes and Atmos, with the game's own map
  screen icons, read from the game's own list of them ("The game's map points" in `/xm`, Map, or `/xm points on | off`).
  Waypoints and portals are not shown yet.

## 0.23.1 (2026-10-28)

- The big map's squares band lines up with larger map packs' grids (Remapster's 2048 maps): it was about 1.5 of
  their texels off, because the grid's half-texel offset is the game's own 512-texel maps', kept when enlarged.

## 0.23.0 (2026-10-28)

- Zoning with the compass replaced: the game's time and place no longer show before the map's window comes back.
  At zone-in the game slides its chat log up into place, and the line under the compass with it, from lower than
  ximap's hide reached.
- The distance to the tracked target beside its name, measured by xirange (when loaded): "Distance to the tracked
  target" in `/xm`, Map, or `/xm trackdist on | off`.
- Tested on Windows' own Direct3D 8, DXVK, d3d8to9 and dgVoodoo2 (Direct3D 11 and 12): `tools\wrappers.py`.

## 0.22.0 (2026-10-28)

- Renamed **ximap** (was minimapnative): the addon, its folder and DLL (`ximap-<version>.dll`), commands `/ximap` and
  `/xm` (`/mmn` and `/minimapnative` still answer). Settings in `config\addons\minimapnative` are copied once.
- Ready for releases: MIT licence, machine paths in an untracked `local.env`, `tools/release.sh` packs the zip.

Earlier versions (0.1 to 0.21, as minimapnative) are described in their commits: `git log`.
