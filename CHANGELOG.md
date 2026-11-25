# Changelog

## 0.27.11 (2026-11-25)

- Loaded or reloaded while a zone is still loading, the map waits for the game's compass there too (8 seconds at most).

## 0.27.10 (2026-11-25)

Found by a run of zoning, logging in and out, KO and lost connections on the test server, every frame watched:

- Arriving in a zone (or logging in), the map and the big map wait for the game's compass: they came up to two seconds before
  it, over the zone still loading, and empty for a second of that. (Keeping the compass; replacing it, the big map.)
- Changing zones with the compass replaced, the game's time and place showed alone for a frame or two as the chat log closed.
- A prompt opening or closing beside the map (the home point's) made the map's window blink.
- The connection lost, one frame of the map was drawn on the game's error window.

## 0.27.7 (2026-11-25)

- With xihdui, the map's border is as thick on every side: it was 3 pixels at the left and top, 5 at the right and 4 at
  the bottom (at 1440p), with a small hole at a corner. The sharp map stood part of a pixel left and up of the
  canvas. The map's edges and its border are whole screen pixels now. Without xihdui the border is drawn as before.
- `replay.exe screen=<width>x<height>`: a capture made at another resolution than 4K.

## 0.27.6 (2026-11-24)

- Changing zones, the game's time and your position showed a moment on the black loading screen (the compass replaced): not now.
  The map's window goes at once there, as the game's windows do.

## 0.27.4 (2026-11-24)

- Logging in, the map could show on the black loading screen, out of its place: not shown there now.

## 0.27.3 (2026-11-24)

- A little less work a frame (whether you are logged in is looked at once).

## 0.27.2 (2026-11-24)

- The Minimap plugin's own map showed after logging out and on the error window when the connection was lost (0.27.1 left it
  to the plugin there): hidden now.

## 0.27.1 (2026-11-24)

- The map stayed up, empty, over the title screen, the character list and the character creator after logging out.

## 0.27.0 (2026-11-24)

- The time and place no longer depend on the load order or on how often xihdui is reloaded: ximap tells the suite's
  addons that it is to see the game's draws first (`xi_chain_first`), and xihdui (0.16.8 on) goes in under it. Going back
  above another hook (0.26.20) is left for addons that do not ask.

## 0.26.21 (2026-11-24)

- The time and place line came back for good only four times: after a fifth reload of xihdui (or any addon hooked over
  ximap) in one session it was gone until ximap was loaded again. ximap goes back above it up to thirty times now, at most
  once in half a minute after the first four.
- `/xm report` lists the addons loaded, and takes out names and folders with spaces whole.

## 0.26.19 (2026-11-02)

- The Mog House and the Mog Garden have a map again (0.26.16's rows-only window is gone): the game shows its compass
  there, its NPCs' dots on it, so ximap shows the empty map with the same dots, as in any zone without a map.

## 0.26.18 (2026-11-01)

- Keeping the compass, the window is kept whole inside the interface: a place saved at another UI scale (or the window
  grown by its rows) put it partly off the screen's edge, its title, zone name and buttons cut. The saved place is
  left as it is; the window is moved in only as it is drawn. (The big map is always in the middle.)

## 0.26.17 (2026-11-01)

- Replacing the compass, a game window over the map's place (as the "Return to Home Point?" when KO'd) hid the
  window but left the map on screen without it: the map is drawn at the Minimap plugin's own opacity, not the
  window's. It now goes with its window.

## 0.26.16 (2026-11-01)

- No map in the Mog House or the Mog Garden, where there is nothing to find your way by. Replacing the compass, the
  window stays with its rows only (the day, the time, the moon, the place), as the only clock there is; no buttons,
  no big map. Keeping the compass, the window is hidden there. (The Mog House is told by the game's zone-in packet:
  loading ximap while inside, it is known at the next zoning.)

## 0.26.15 (2026-10-31)

- The empty map leaves out NPCs with no name (or named "none"): a zone's hidden helpers. The Mog Garden, which has
  no map, was thick with their dots (54 of the 161 entries in its list have no name).

## 0.26.14 (2026-10-30)

- `/xm report`: what a bug report needs, copied to the clipboard and saved to report.txt: the versions (ximap,
  Ashita, the game's build, Windows or Wine), the CPU, which Direct3D 8 the game runs on, the suite's DLLs loaded,
  `/xm status`, the settings, ximap's last warnings and Ashita's last logged errors. No paths and no names
  (xireport.lua, the same in every addon of the suite). GitHub issues open on a form asking for it.

- The map points' icons (home points' crystals, survival guides, maws...) have a size for each map: the small map's
  (Map, Map points) and now the big map's own (Big map), 0.5 to 3. `/xm points size <n>` and `/xm points bigsize <n>`.
  The big map took the small map's before.

## 0.26.13 (2026-10-30)

- No NPC dot under a map point's icon: a home point (or a survival guide) is an NPC, so its dot showed under the
  crystal (or the book). An NPC's dot under a shown icon isn't drawn; monsters, players and the party still are.
- No thin line beside the home point's crystal: its picture is drawn turned, and its far edge showed along the near one.

## 0.26.12 (2026-10-30)

- The dots stay upright however the map turns (with you or with the camera), as your own ball does: only their
  places turn with the map, so their light always comes from the same side. Monsters, NPCs, players and the party,
  on both maps.

## 0.26.11 (2026-10-30)

- 0.26.10's disconnect check is gone: it hid the maps in plain play, the server sending nothing for 15 s and more to
  someone standing still in a quiet zone. `/xm status` now names the game's window in front, so the disconnect error's
  can be learned and followed instead.
- Every setting command says what it set ("The map's size: 120 interface units."), and a value it doesn't take says
  what it takes ("The map's size takes a whole number from 40 to 260."), setting nothing: they were silent, out of
  range values quietly clamped, and a word where a number goes printed the whole help. The ranges are the settings
  window's.
- `/xm height square` works (as `/xm square`).

## 0.26.10 (2026-10-30)

- Disconnected, the maps hide: with no word from the server for 15 s (the game then shows its "no response" error,
  its own windows gone), the window and the big map stayed over the error, the empty map in them (the plugin stops
  drawing). They come back with the next word from the server. `/xm status` says why they went.

## 0.26.9 (2026-10-30)

- ximap tells you in the chat when a newer release is out: it asks GitHub for the latest release at most once a day
  (only before you're in game, or behind a zone's loading screen, so it's never seen), and says so once in game.
  Nothing is downloaded. `/xm update` shows what it found; `on`, `off`, `now`. The same `xiupdate.lua` as the rest of
  the suite, packed beside ximap's Lua.

## 0.26.8 (2026-10-30)

- The dots are solid at full opacity: the game's orbs are partly see-through in their own pictures, and the map
  showed through every dot. Now only the opacity set (or the plugin's) makes them see-through. Your own marker on
  ximap's maps too (the game's map screen draws it a little see-through, and the dots showed through it).
- With xihdui, its HD orbs keep their detail: the dots' pictures were made 32 texels across whatever the orb, and are
  now as large as the orb needs (128 for xihdui's 64), with smaller levels for drawing them small. xihdui's pack has
  HD red and green orbs, not blue: players' dots stay the game's. The party's dot is made from an HD orb.

## 0.26.7 (2026-10-30)

- The party's dots are the game's own orb, recoloured: a grey copy of its blue orb, shading and all, in the party's
  colour (they were a flat colour in the orb's shape). With the game's orbs off, the empty map's dots are drawn that
  way in each kind's colour too.
- The dots' outline is a thin solid line round each orb's edge, and the dot keeps its colour: it was a larger dark
  orb drawn under it, which darkened the whole dot through its see-through parts. It is now on or off ("Dot outline",
  for each map); a width set before counts as on. The plugin's own dots (the game's orbs off, on a real map) keep
  their old outline.

## 0.26.6 (2026-10-30)

- The trusts' pale-blue dots are now the party's: your party's and alliance's members in your zone, players and trusts
  alike, share them (the game's own map screen draws none of them, only you: seen in captures on the test server).
  The setting is "Party and trusts"; `/xm party on | off | <RRGGBB>` (`/xm trusts` still works).

## 0.26.5 (2026-10-30)

- Trusts get dots of their own: the Minimap plugin draws them as NPCs (green); ximap draws them in the pale blue of
  their names (the game's orbs' round shape, with the orbs on), on the empty map and on real maps alike. Their colour,
  whether they show, and their opacity are in the settings (Map, Dots), or `/xm trusts on | off | <RRGGBB>`. On a real
  map a dot is known for a trust's once ximap has learned the zone's map (a few steps), as for tracking. Other party
  members aren't changed yet: the game's own icon for them is still to be seen.

## 0.26.4 (2026-10-30)

- The empty map's search for newly drawn entities goes by time, not frames: the whole list every 0.75 s, whatever the
  frame rate (0.26.3 looked at 96 a frame: at 120 frames a second, twice as often as it needed, 121 us a frame for
  the addon on the test server against 57 with a map).

## 0.26.3 (2026-10-30)

- The empty map's dots cost less: the game's entity list was looked at whole (2304 entries) twenty times a second,
  about 100 us a frame on the test server (1.3 ms at worst). Now a slice of it is looked at each frame for entities
  newly drawn (all of it in under half a second), and only those found are looked at again for the dots.

## 0.26.2 (2026-10-29)

- The empty map's dots are round with an outline too (the big map's is on by default): the outline was drawn as a
  black square behind each dot. It now takes the dot's own shape, and with the game's orbs off, the plain-colour dots
  are round as well.

## 0.26.1 (2026-10-29)

- On the empty map (a zone whose map you haven't found): the monsters', NPCs' and players' dots, in the plugin's
  colours or as the game's orbs, as the plugin shows them (its kinds shown or hidden, their opacities).
- Tracking a target works there: its marker on the map or at its edge, and its name in the window. Its place is
  known on the empty map at once (on a real map it is learned as you move), and never kept as the zone's.
- The big map opens there too, showing the empty map, without the band of grid letters and numbers round its edge.
- `replay.exe edot=<x>,<y>,<kind>`: an entity on the empty map.
- When the DLL can't be loaded, the message says what to do: extract the whole zip if the DLL is missing, or allow
  it in your antivirus if Windows refused it.

## 0.26.0 (2026-10-29)

- "Hide maps I have not found" no longer hides the whole window. The Minimap plugin draws nothing at all in a zone
  whose map you don't have, so the window went too, and with the map replacing the compass, so did the compass. Now
  ximap draws an empty map in its place: a parchment grid that moves under you as you walk and turns with you if the
  map does, with your arrow in the middle and the compass letters on its edge. The window, the time and place, and the
  zoom buttons stay as they were. The big map doesn't open there. The same goes for a zone that has no map.
- `replay.exe empty=<x>,<y>,<facing>[,turn]`: the plugin's map left out, as in such a zone.

## 0.25.6 (2026-10-29)

- With xihdui, no dark line along parts of the small map's edge (or inside its border): xihdui's canvas is 4 times the
  game's, and its pixels aren't the screen's, so the window's background stayed over the sharp map's edge where the
  two missed. The canvas is cleared half a texel further out, and the sharp map, or its border, reaches as far.

## 0.25.5 (2026-10-29)

- The compass's letters on the map's edge are sampled clear of their neighbours on the game's sheet.
- `replay.exe letters=<0|1|2>,<size>`: the compass's letters in a replay.

## 0.25.4 (2026-10-29)

- The vignette is clean at the map's corners: the small map's last texel round its edge showed the map undarkened
  (the game's copy of it, kept beside the sharp one), most at the corners; and its shades turn the corners round,
  darkest in the corner itself, with no crease along the diagonal. Its edge is twice as fine.

## 0.25.3 (2026-10-29)

- Your marker on the maps has the map screen's small gap between the ball and the arrow again (0.25.1 closed it).

## 0.25.2 (2026-10-29)

- The time, moon and place below the map: all on one row beside the zoom buttons when they fit there; otherwise the
  time and the moon beside the buttons and the place on a row of its own below; with no buttons, one row (time, moon,
  place).
- Zoning in, the game's time and place no longer show in the compass's place: the game slides them up with the chat
  log, above where the compass was last seen, out of the area ximap hid. The line is now followed by its day's orb.
- Zoning in with "replace the compass" on, the chat log is drawn whole: the compass's last place lay inside it then,
  and its top trim, corner and the first letters of its rows were hidden with the compass until the zone loaded.
- The tracked target's distance shows when it is far off too: xirange measures only what the game has loaded, near
  you; further off it is measured from where the target's tracking says it is.
- Tracked names from the game's lists are spaced as the game shows them ("Huge Hornet", not "HugeHornet").

## 0.25.1 (2026-10-29)

- Targeting changes nothing on the maps: the Minimap plugin draws the target as a crosshair, which ximap took for your
  own arrow when the target stood near you (a second marker on you, the target gone from its place). Your arrow is now
  the one largest mark in the map's middle only, and the target's crosshair is drawn as the dot it was (the game's orb
  of its kind, with "the game's dots" on).
- The thin light line beside your marker on the big map is gone: it was the arrow's pale base, standing just clear of
  the ball; it is tucked under the ball now. Its picture is also sampled clear of its neighbours at any size.
- Home points' crystals stand upright (the game's picture leans 45 degrees).
- The map points are solid with xihdui's pictures too.

## 0.25.0 (2026-10-29)

- The game's map points are solid, as the game's map screen draws them (they were half see-through), and have an
  opacity setting ("Point icon opacity" in `/xm`, Map, or `/xm points <0..1>`).
- Your current target no longer shows as your own marker on the maps with "the game's map arrow" on: only your own
  mark (the one in the map's middle) is drawn as the map screen's marker; the target keeps the Minimap plugin's.
- Your marker's arrow on the big map no longer has a thin line beside it (its picture's neighbour, enlarged).

## 0.24.7 (2026-10-29)

- `/xm points dump` also says how the map points were drawn: where each lands, and how many were past the map's
  edge.

## 0.24.6 (2026-10-29)

- The game's map points are kept again: 0.24.5 looked for the game's list only while the minimap was drawn, and the
  minimap is hidden while the game's map screen (the only time the list is loaded) is open. It now looks while that
  screen is open, and says so in chat once it has them.

## 0.24.5 (2026-10-29)

- The game's map points show: the game loads its list of them only for its map screen, and drops it after, so they
  never showed. ximap now keeps a copy of the list as the map screen loads it (`config\addons\ximap\mappoints.dat`):
  open the game's map screen (Commands > Map) once, and every zone's points show from then on.
- A zone's points are shown for all its maps (the map you are on isn't known with the map screen closed); another map's
  lie where they are in the zone, mostly past this map's edge.

## 0.24.4 (2026-10-29)

- `/xm points dump`: writes what the map points' reading finds (the game's list, the zone's records, the icons) to
  `pointsdump.txt` in the addon's folder, to find why they don't show.

## 0.24.3 (2026-10-29)

- Older versions' DLLs are removed again: 0.24.2 listed the addon's folder with `ashita.fs.get_directory`, which
  lists folders, so it found none. It uses `ashita.fs.get_dir` (files).

## 0.24.2 (2026-10-29)

- Each zone's zoom stays as you set it: zoning with the big map open no longer saved the big map's zoom as the small
  map's (halving it each time). ximap keeps the zooms itself and no longer reads them back from the plugin.
- Replacing the compass, the menus are followed again: the big map hides on the game's map screen, and the live marker
  there moves.
- The live marker on the game's map screen only on your own map: not on the region map, Wide Scan's list, or a map
  opened from the region map.
- The tracked target and the map points placed right after zoning when the new zone's map comes in the old one's
  texture: the map's scale is learned for each zone and map.
- Unloading with the big map open leaves the plugin's map at the small map's size, place and zoom.
- Less work each frame with "As the game's windows": the rules are checked twenty times a second (fights in the entity
  list four times), not every frame; settings saved when a slider is let go, not at each step of it.
- xihdui's HD pictures read from its pack where xihdui writes it, and again when it rebuilds it.
- The Minimap plugin's map built fast again after `/unload minimap` and `/load minimap`.
- The settings window's sizes follow ImGui's font size (with imguiscale, say).
- Sturdier: xirange's shared block closed when done, and its layout checked; ximap unloaded and loaded again under
  another hook no longer risks calling itself round; diagnosis files closed at unload; a game texture freed and
  another of another size or format made in its place looked at again; the game's map code looked for only a few times when not found.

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
