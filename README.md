# Scroll to Sky

Scroll the third-person camera out past the player, keep going, and you are on the world map. Scroll in on the map and you drop back to your character.

Native SKSE plugin, one DLL for every flat Skyrim runtime.

## Requirements

- Skyrim SE 1.5.97 or AE 1.6.x (Steam or GOG)
- SKSE matching your runtime
- Address Library for SKSE Plugins (the "All in one" package for SE/AE, or the GOG build)

Works with any world map mod (MAPHOLD, A Quality World Map and others). The map zooms in to one notch above the end of the third-person zoom and out until the whole map is visible, including land added by other mods (`[Map] bSetMapLimits`). At startup the plugin reads the map heights from your loaded plugins, in any load order, and matches the map's wheel zoom to the third-person zoom (`[Map] bMatchMapZoom`). On maps with locked zoom, scrolling in returns straight to your character. v0.3.0 rewrite, untested in game.

## Install (MO2)

Install the release zip as a mod. Config: `SKSE/Plugins/ScrollToSky.ini`. Log: `Documents/My Games/Skyrim Special Edition/SKSE/ScrollToSky.log`.

## Milestones

| # | Feature | Status |
|---|---------|--------|
| 1 | Eased, distance-scaled wheel zoom, first person to vanilla max | Working |
| 2 | Arc past vanilla max (outdoors): up to 5x distance, rising and tilting down | v0.2.3 rotation rewrite, untested |
| 3 | Overscroll at the end of the arc (or vanilla max indoors) opens the world map | Working |
| 4 | Scroll in at the map floor closes the map, landing at the player's normal distance | v0.2.3 per-frame detection, untested |
| 5 | Full-map view | Planned, new design |
| 6 | Cursor locked to the game window while focused | v0.2.1+, untested |

## How it works

- Third person, vanilla range: before `ThirdPersonState::Update` the plugin writes its eased zoom into `targetZoomOffset`/`currentZoomOffset`.
- Third person, arc: after the engine places the camera, the plugin moves it along the arc and rotates the engine's own camera basis (Rodrigues rotation) until it looks at the player. The result is written to the state fields, the `GetRotation`/`GetTranslation` outputs, and the camera root node. The engine's own values are restored before its next update so its smoothing never feeds on the arc.
- Map: every frame the map is open (`MapMenu::AdvanceMovie`), the plugin reads the rendered map camera height. Each zoom-in notch is judged 0.3 s later: if the camera is not lower, it was pressed at the floor. Enough floor notches close the map.
- Cursor lock: a background thread clips the Windows cursor to the game window while Skyrim is the foreground window and releases it otherwise.
- The first time each hook runs it writes "hook active: ..." to the log.

## Build

CI builds on every push (GitHub Actions, `windows-latest`, xmake). Artifact is an MO2-ready `SKSE/Plugins` folder.

Local:

```
git clone --recursive <repo>
xmake config -m releasedbg --skyrim_vr=n
xmake build
```

Requires Visual Studio 2022 C++ workload and xmake.
