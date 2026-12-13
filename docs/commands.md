# ximap: settings and commands

On Ashita, `/xm` (or `/ximap`) opens the settings window; hover over any setting to see what it does. On Windower, which has no settings window, type the same commands with `//xm`: every setting can be changed by command (see [Every setting by name](#every-setting-by-name)). Every setting is kept for each character, in `ashita\config\addons\ximap` (Ashita) or `Windower\addons\ximap\data` (Windower).

## The settings window

- **Window**: replace the compass, where the map sits (drag it while the settings are open), its size and shape, the padding, the title and the window's opacity.
- **Contents**: the day, time, moon and place, the zoom buttons and their sounds, the zone's name, the text's size.
- **Map**: zoom, turning the map, rounded corners, the border and edge shading, compass letters, the tracking marker, the dots, the game's map points and their opacity, the live marker on the game's map screen.
- **Showing**: how the window opens and closes, and when the map is shown (menus, fights, cutscenes and more).
- **Big map**: a large map in the middle of the screen, its size, zoom, opacity and grid.
- **Status**: what ximap is doing right now.

The mouse wheel over the map zooms it. With a controller (Ashita), the zoom buttons are part of the game's own Y-button cycle, and Start opens the big map.

## Commands

| Command | What it does |
|---|---|
| `/xm` | Open or close the settings window (Ashita). On Windower, `//xm` alone gives the status, as `//xm status` |
| `/xm status` | What ximap is doing, in a few lines: on or off, the map here, and what isn't working and why |
| `/xm status all` | The same, then every detail for a bug report or a diagnosis: the map's pictures' upload times, the game's frame orders, the Window Effect, the buttons' sounds, why the map last hid. `/xm report` has these too |
| `/xm report` | A bug report (versions, your graphics setup, ximap's state and settings; no paths or names): on Ashita copied to the clipboard and saved to report.txt, on Windower saved to `addons\ximap\report.txt` |
| `/xm on`, `/xm off` | Turn ximap on or off (off: no map; with `map_source plugin`, the Minimap plugin draws its own) |
| `/xm compass replace`, `/xm compass keep` | Put the map in the compass's place, or keep the compass |
| `/xm compass on`, `north`, `off` | The compass letters on the map's edge: all four, N only, or none |
| `/xm size <n>` | The map's size (its width) |
| `/xm height <n>`, `/xm square` (or `/xm height square`) | The map's height apart from its width, or square again |
| `/xm pad <n>` | The room around the map |
| `/xm title <words>` | The window's title (letters and spaces, up to 23; `none` for none) |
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
| `/xm points on`, `off`, `<0..1>` | The game's map points (home points, survival guides, zone changes, waypoints, beginners' points, the arrows to other floors), and their opacity |
| `/xm points size <0.5..3>`, `bigsize <0.5..3>` | The map points' icons' size on the small map, and on the big map |
| `/xm follow on`, `off` | Your marker kept moving on the game's map screen while it's open |
| `/xm party` (or `/xm trusts`) `on`, `off`, `<RRGGBB>` | Your party's and alliance's dots, players and trusts, in a colour of their own (pale blue, as their names), or hidden |
| `/xm shiftdrag on`, `off` | Shift + drag moves the map with the settings closed |
| `/xm update`, `on`, `off`, `now` | The check for a newer release (on GitHub, once a day, told in the chat): what it found, on, off, or check now (Ashita) |
| `/xm zoom <0.1..6>`, `in`, `out` | The zoom in this zone (a step: `/xm zoomstep <n>`) |
| `/xm dots monsters`, `npcs`, `players` `on`, `off`, `<RRGGBB> [opacity]` | Those dots shown or not, their colour and opacity |
| `/xm gamemap on`, `off` | The game's own maps (off: a plain grid) |
| `/xm set map_source game`, `plugin` | ximap's own map (the default), or, on Ashita, the Minimap plugin's while it is loaded |
| `/xm help` | The main commands in a line (every one is in this page and the README's Commands) |

## Every setting by name

Every setting has a name, nested ones joined by dots (`opacity.map`, `show_when.moving`, `dots.monsters.color`):

| Command | What it does |
|---|---|
| `/xm list [name]` | Every setting and its value, or those whose name starts so (`/xm list show_when`: when the map is shown) |
| `/xm get <name>` | One setting's value |
| `/xm set <name> <value>` | Sets it: `on` or `off`, a number, one of its words (as `/xm set turn me`), or text (`title` as `/xm title` takes it) |
| `/xm reset <name>`, `/xm reset all` | Back to its default; or every setting (the zones' zooms are kept) |

The settings, their defaults, and what each takes (`/xm list` shows them all with their values):

| Setting | Default | What it is |
|---|---|---|
| `on` | on | ximap on (`/xm on`, `/xm off`) |
| `map_source` | `game` | the map drawn: `game` (ximap's own: the game's maps), or `plugin` (Ashita's Minimap plugin's, while it is loaded) |
| `game_map` | on | where no map is drawn otherwise, the game's own if you hold it (off: the grid) |
| `replace_compass` | off | the map's window in the game's compass's place |
| `x`, `y` | -1 | where the window is, in interface units (-1: the default place) |
| `size`, `height`, `square` | 95, 95, on | the map's width (40 to 260 interface units), its height when not `square` |
| `pad`, `pads_own`, `pads.left` `.top` `.right` `.bottom` `.under` | 8, off, 8 | the padding (0 to 40): all round, or each side's own |
| `title` | Map | the window's title (letters and spaces, up to 23; empty: none) |
| `window_opacity` | 1 | the window's own background, frame and title (0 to 1) |
| `opacity.map` `.arrow` `.monsters` `.npcs` `.players` | 1 | the map's and the dots' opacities (0 to 1) |
| `radius`, `vignette` | 0, 0 | the map's corners (0 to 130 units: half its size is a circle), darker toward its edge (0 to 1) |
| `border`, `border_color`, `border_width` | off, `E8DCC0`, 1 | a border round the map: its colour (RRGGBB or AARRGGBB), its width (0.25 to 4) |
| `turn` | north (with `map_source plugin`, as the plugin is set the first time) | `north` up, turned with `me`, or with the `camera`. Until you set it, `/xm get turn` shows it empty, which is north up |
| `buttons`, `zoom_step`, `default_zoom` | on, 0.1, 1 | the zoom buttons; one press's or one wheel turn's step (0.01 to 1); the zoom in a zone not zoomed yet (0.1 to 6) |
| `sound_gain` | 1 | the buttons' sounds, of the game's sound-effect volume (0 to 1) |
| `show_motion` | `game` | how the window opens and closes: `game` (the game's Window Effect), `fade`, `instant` |
| `show_when.moving` `.during_events` `.in_combat` `.any_menu_open` `.window_open` `.command_menu_open` `.main_menu_open` `.map_open` `.auction_open` `.chat_expanded` | on for `moving`, else off | when the map is shown: while moving, in cutscenes, in combat, with menus, windows, the map screen, the auction house, the chat expanded |
| `label_time`, `label_place`, `label_moon`, `label_weather` | on, on, off, on | the day and time, where you are ("(K-7)"), the moon's phase, the weather's icon |
| `zone_name`, `zone_pad`, `zone_wrap` | off, -1, off | the zone's name above the map, the room round it (-1: the padding), wrapped when long |
| `text_size` | 1 | the window's text (0.4 to 2; 1 the game's own size) |
| `compass`, `compass_north`, `compass_size` | on, off, 1 | the compass's letters on the map's edge, only its N, their size (0.5 to 3) |
| `track_size`, `track_distance`, `track_color` | 1, on, `0xc02080f0` | the tracked target's marker: its size, its distance beside its name, its colour (ARGB) |
| `target_mark`, `target_size` | on, 1 | the current target marked with the game's field cursor, its size (0.5 to 3) |
| `game_dots`, `dot_size`, `dot_outline`, `arrow_size` | on, 1, 0, 1 | the dots as the game's orbs, their size (0.5 to 3) and dark outline (0 to 1), your arrow's size |
| `player_arrow` | `plugin` | your arrow: the plugin's, or the `game`'s map-screen marker |
| `dots.monsters` `.npcs` `.players`: `.color` `.alpha` `.shown` | `FF0000`, `00FF00`, `0000FF`; 1; on | each kind of dot's colour, opacity and whether it is shown (`/xm dots`) |
| `trust_dots`, `trust_color` | on, `B4F0F0` | the party's and alliance's dots, their colour |
| `map_points`, `points_opacity`, `points_size` | on, 1, 1 | the game's map points (home points, survival guides, zone changes, waypoints, ...): shown, their opacity, their size |
| `map_follow` | on | your marker on the game's map screen kept where you are |
| `shift_drag` | off | the map moved by Shift + drag with the settings window closed |
| `big_opacity`, `big_turn`, `big_vignette` | 0.85, `north`, 0 | the big map (`/xm big`): its opacity (0.1 to 1), `north` up or turned with the `camera`, its vignette |
| `big_grid`, `big_band`, `big_band_border` | on, `parchment`, on | the squares (A-O, 1-15) in a band round it, the band's look (`parchment` or `dark`), its border |
| `big_grid_nomap` | on | the band round the grid too, in a zone whose map you don't have (the grid is then the game's squares for the zone) |
| `big_dot_size`, `big_dot_outline`, `big_arrow_size`, `big_points_size` | 1 | its dots, their outline, its arrow and its map points' size |
| `big_bind`, `big_key`, `big_pad` | on, 0, 4 | (Ashita) opened and closed by a key (a virtual-key code; 0: none) or a controller button (XInput's; 4: Start; -1: none) |

On Windower the big map has no key of its own: bind one with Windower, as `//bind ^m xm big` (Ctrl+M).

## For bug reports

| Command | What it does |
|---|---|
| `/xm perf` | ximap's time each frame, measured for ten seconds |
| `/xm points dump` | Writes what it found of the game's map points to `pointsdump.txt` in the addon's folder |
| `/xm trace`, `/xm zonetrace`, `/xm areatrace` | Record what ximap draws, to a file in the addon's folder, for an issue |
