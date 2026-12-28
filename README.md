# Nightveil

**A first-person stealth game made in Unreal Engine 5.9 and C++, where every job has more than one way in and more than one way to finish it.**

Magistrate Hask is selling the harbour quarter to the press gangs, and tonight he is hosting a party. Reach his manor, deal with him, and get back to the boat.

![The great hall of Hask Manor, seen from the gallery](Docs/screenshots/great-hall.jpg)

**Unreal Engine 5.9 · C++ · HLSL · Python** · Windows · Keyboard and controller

## The game

- **Four ways in:** the front gate as an invited guest, the rooftops, the storm tunnel, or the garden door with a stolen key
- **Five ways to deal with Hask:** kill him yourself, poison his wine, drop the chandelier on him, have him arrested, or carry him off alive
- **Powers and gear:** Blink, dark vision, wind blast, crossbow, sleep darts and pistol, on a wheel that slows time
- **Swordplay and stealth:** parry, assassinate, choke out and hide bodies
- **People with routines:** guards patrol, investigate, chat and look for bodies, while Hask toasts his guests, drinks alone and works in his study
- **Side goals:** free a prisoner, recover a stolen lens, and find tidestones that upgrade your powers

| | |
|---|---|
| ![Talking to Mara](Docs/screenshots/dialogue.jpg) | ![Rooftop route](Docs/screenshots/rooftops.jpg) |
| ![Gear wheel](Docs/screenshots/gear-wheel.jpg) | ![Journal and upgrades](Docs/screenshots/journal.jpg) |

## Technical highlights

- **Gameplay is native C++.** [Movement](Source/Nightveil/NightveilCharacter.cpp), [combat and powers](Source/Nightveil/NightveilCharacterCombat.cpp) and [guard AI](Source/Nightveil/NightveilGuard.cpp) use no Blueprints.
- **The story is data.** Dialogue, objectives, notes and overheard talk live in [`story.json`](Content/Nightveil/Story/story.json). Each choice sets named facts, and [`NightveilMission`](Source/Nightveil/NightveilMission.cpp) works out objectives and endings from them.
- **Guards see and hear.** Sight depends on distance, angle, cover and crouching. Walls muffle sound, and people rarely look up.
- **The mission is tested by playing it.** [Automated tests](Source/Nightveil/Tests/NightveilMissionTests.cpp) run the real game through every route, ending and side goal, and take screenshots.
- **The level is built by code.** [Python editor scripts](Tools) generate the map, props, animations, materials and sound effects, so changes are repeatable.
- **Each arm animates separately.** [`NightveilArmsAnimInstance`](Source/Nightveil/NightveilArmsAnimInstance.cpp) blends the sword hand and the power hand on their own.

## How it was made

Directed by me. Code and assets built with [Claude Code](https://claude.com/claude-code). Character models are Epic's Unreal mannequins, and the voices are Windows text-to-speech.

## Play it

**[Download Nightveil for Windows](https://github.com/Uncrustable125/Nightveil/releases/latest)**, extract the zip, and run `Nightveil.exe`. You don't need Unreal.

## Open the project

1. Install Unreal Engine **5.9** and Visual Studio with the **Game development with C++** workload.
2. Clone this project into a short folder path.
3. In that folder, run `powershell -ExecutionPolicy Bypass -File Tools\get_epic_content.ps1`. It copies Epic's mannequins from your Unreal install, as they aren't in this repository.
4. Open `Nightveil.uproject`, choose **Yes** when asked to rebuild, and press **Play**.

## Controls

| Action | Keyboard / mouse | Gamepad |
|---|---|---|
| Move, look | WASD, mouse | Sticks |
| Sprint | Shift | L3 |
| Sneak (slide while sprinting) | C | B |
| Jump, climb a ledge | Space | A |
| Lean | Q / E | - |
| Sword, assassinate from behind or above | Left mouse | RT |
| Block (time it to parry) | Ctrl | RB |
| Use left hand (hold to aim Blink, release to go) | Right mouse | LT |
| Gear wheel (hold, point, release) | Tab | LB |
| Blink, crossbow, sleep darts, pistol, wind blast, dark vision | 1 to 6, or mouse wheel | D-pad left / right |
| Talk, take, open, carry a body | F | X |
| Choke out from behind (hold) | F | X |
| Dark vision | V | D-pad up |
| Health elixir, mana elixir | R, T | - |
| Journal and power upgrades | J | Back |
| Pause menu: resume, restart, quit | Esc or P | Start |
| Show or hide help | H | - |

More for developers: [project guide](Docs/DEVELOPMENT.md)
