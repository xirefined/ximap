- The first release published on GitHub: a preview, for testing, and reports are what it is for. What it does is in the
  README ("What you get"); the changes before it are in the sections below (0.31.0 was not published).
- With xihdui and the window's opacity below full, the vignette no longer darkens a band above the map (between the zone's name and the map): xihdui took the top of its square higher.
- The update check costs a frame almost nothing once it is done: whether the release it found is newer than yours is worked out once, when it is read or found, not every frame, and whether you are in game is asked only while there is something to say (about 2 microseconds less a frame, in each of the suite's addons).
