# Project guide

## Where things are

- `Content/Nightveil/Maps/L_HighTide`: the mission. `L_Rooftops`: a small practice map.
- `Content/Nightveil/Story/story.json`: all dialogue, objectives, notes and overheard talk. Edit it and press Play again.
- `Source/Nightveil/NightveilMission.cpp`: runs the story. `NightveilProps.cpp`: doors, items, zones, chandelier.
- `NightveilCharacter.cpp`: movement and camera. `NightveilCharacterCombat.cpp`: sword, takedowns, Blink, crossbow.
  `NightveilCharacterGear.cpp`: gear wheel, pistol, wind, elixirs, upgrades, disguise as a guest, checkpoints.
- `NightveilGuard.cpp`: guards and civilians: senses, patrols, routines, fighting, fleeing.
- `NightveilHUD.cpp`: everything drawn on screen.
- `Content/Characters` is Epic's stock mannequin; its clothes are painted by the `M_Outfit...` materials.

## Scripts (close the editor first)

- `Tools/run_tests.ps1` plays the in-game tests: every route, ending and side goal, and the basic actions.
- `Tools/make_voices.ps1` speaks the lines in `story.json` with Windows voices. Then run `Tools/build_content.ps1 -Parts audio`.
- `Tools/build_content.ps1` rebuilds materials, props, animations and sounds.
  `-Parts mission` rebuilds `L_HighTide` and `-Parts level` rebuilds `L_Rooftops`; both replace edits made by hand in that map.
