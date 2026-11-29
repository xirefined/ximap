# ximap: settings and commands

On Ashita, `/xm` (or `/ximap`) opens the settings window; hover over any setting to see what it does. On Windower,
which has no settings window, type the same commands with `//xm`: every setting can be changed by command (see
[Every setting by name](#every-setting-by-name)). Every setting is kept for each character, in
`ashita\config\addons\ximap` (Ashita) or `Windower\addons\ximap\data` (Windower).

## The settings window

- **Window**: replace the compass, where the map sits (drag it while the settings are open), its size and shape,
  the padding, the title and the window's opacity.
- **Contents**: the day, time, moon and place, the zoom buttons and their sounds, the zone's name, the text's size.
- **Map**: zoom, turning the map, rounded corners, the border and edge shading, compass letters, the tracking
  marker, the dots, the game's map points and their opacity, the live marker on the game's map screen.
- **Showing**: how the window opens and closes, and when the map is shown (menus, fights, cutscenes and more).
- **Big map**: a large map in the middle of the screen, its size, zoom, opacity and grid.
- **Status**: what ximap is doing right now.

The mouse wheel over the map zooms it. With a controller, the zoom buttons are part of the game's own Y-button
cycle, and Start opens the big map.

## Commands

| Command | What it does |
|---|---|
| `/xm` | Open or close the settings |
| `/xm status` | What ximap is doing, and why the map last hid |
| `/xm report` | Copies a bug report (versions, your graphics setup, ximap's state and settings; no paths or names) to the clipboard and saves it to report.txt |
| `/xm on`, `/xm off` | Turn ximap on or off (off: the Minimap plugin draws its map itself) |
| `/xm compass replace`, `/xm compass keep` | Put the map in the compass's place, or keep the compass |
| `/xm compass on`, `north`, `off` | The compass letters on the map's edge: all four, N only, or none |
| `/xm size <n>` | The map's size (its width) |
| `/xm height <n>`, `/xm square` (or `/xm height square`) | The map's height apart from its width, or square again |
| `/xm pad <n>` | The room around the map |
| `/xm title <word>` | The window's title (`none` for none) |
| `/xm frame <0..1>` | The window's own opacity (0: no window, only the map and what's in it) |
| `/xm radius <n>` | The map's rounded corners (half its size: round) |
| `/xm vignette <0..1>` | Darker toward the map's edge |
| `/xm border <RRGGBB>`, `/xm border off` | A border round the map, in that colour, or none |
| `/xm turn north`, `me`, `camera` | The map north up, turned with you, or turned with the camera |
| `/xm buttons on`, `off` | The zoom buttons |
| `/xm time on`, `off` | The day and time under the map |
| `/xm place on`, `off` | Where you are, under the map |
| `/xm moon on`, `off` | The moon's phase after the time |
| `/xm text <0.4..2>` | The size of the text under the map |
| `/xm zone on`, `off` | The zone's name above the map |
| `/xm zonepad <n>` | The room around the zone's name (-1: the window's padding) |
| `/xm zonewrap on`, `off` | A long zone name wrapped onto more lines, or cut |
| `/xm effect game`, `fade`, `instant` | How the window opens and closes (with the game's Window Effect on) |
| `/xm big` | Open or close the big map |
| `/xm trackdist on`, `off` | The distance to your Wide Scan target beside its name |
| `/xm target on`, `off` | Your current target marked on the maps with the cursor the game shows over it (size: `/xm set target_size <0.5..3>`) |
| `/xm points on`, `off`, `<0..1>` | The game's map points (home points, survival guides, zone changes), and their opacity |
| `/xm points size <0.5..3>`, `bigsize <0.5..3>` | The map points' icons' size on the small map, and on the big map |
| `/xm follow on`, `off` | Your marker kept moving on the game's map screen while it's open |
| `/xm party on`, `off`, `<RRGGBB>` | Your party's and alliance's dots, players and trusts, in a colour of their own (pale blue, as their names), or hidden |
| `/xm shiftdrag on`, `off` | Shift + drag moves the map with the settings closed |
| `/xm update`, `on`, `off`, `now` | The check for a newer release (on GitHub, once a day, told in the chat): what it found, on, off, or check now (Ashita) |
| `/xm zoom <0.1..6>`, `in`, `out` | The zoom in this zone (a step: `/xm zoomstep <n>`) |
| `/xm dots monsters`, `npcs`, `players` `on`, `off`, `<RRGGBB> [opacity]` | Those dots shown or not, their colour and opacity |
| `/xm gamemap on`, `off` | The game's own maps (off: a plain grid) |
| `/xm set map_source game`, `plugin` | ximap's own map (the default), or, on Ashita, the Minimap plugin's while it is loaded |
| `/xm help` | The commands, in short |

`/mmn` and `/minimapnative` work too.

## Every setting by name

Every setting has a name, nested ones joined by dots (`opacity.map`, `show_when.moving`, `dots.monsters.color`):

| Command | What it does |
|---|---|
| `/xm list [name]` | Every setting and its value, or those whose name starts so (`/xm list show_when`: when the map is shown) |
| `/xm get <name>` | One setting's value |
| `/xm set <name> <value>` | Sets it: `on` or `off`, a number, one of its words (as `/xm set turn me`), or text |
| `/xm reset <name>`, `/xm reset all` | Back to its default; or every setting (the zones' zooms are kept) |

On Windower the big map has no key of its own: bind one with Windower, as `//bind ^m xm big` (Ctrl+M).

## For bug reports

| Command | What it does |
|---|---|
| `/xm perf` | ximap's time each frame, measured for ten seconds |
| `/xm points dump` | Writes what it found of the game's map points to `pointsdump.txt` in the addon's folder |
| `/xm trace`, `/xm zonetrace`, `/xm areatrace` | Record what ximap draws, to a file in the addon's folder, for an issue |
