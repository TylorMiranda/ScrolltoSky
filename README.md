# Scroll to Sky

Scroll the third-person camera out past the player, keep going, and you are on the world map. Scroll in on the map and you drop back to your character.

Native SKSE plugin, one DLL for every flat Skyrim runtime.

## Requirements

- Skyrim SE 1.5.97 or AE 1.6.x (Steam or GOG)
- SKSE matching your runtime
- Address Library for SKSE Plugins (the "All in one" package for SE/AE, or the GOG build)

Compatible with A Quality World Map (Vivid, Classic, and Paper). On the Paper map, zoom is locked by that mod, so scroll return cannot detect the floor; close the map normally there.

## Install (MO2)

Install the release zip as a mod. Config: `SKSE/Plugins/ScrollToSky.ini`. Log: `Documents/My Games/Skyrim Special Edition/SKSE/ScrollToSky.log`.

## Milestones

| # | Feature | Status |
|---|---------|--------|
| 1 | Eased, distance-scaled wheel zoom, first person to vanilla max | Working (v0.1.3 test) |
| 2 | Extended arc past vanilla max: up to 5x distance, rising and tilting down | v0.2.1 fix, untested (v0.2.0 computed it but never rendered it) |
| 3 | Overscroll at the end of the arc opens the world map | Working |
| 4 | Scroll in at the map floor closes the map, camera lands at the end of the arc | Working (v0.2.0 test); v0.2.1 stops early closes |
| 5 | Map extra zoom-out past the engine limit | v0.2.1, untested (fMapWorldMaxHeight does not exist) |
| 6 | Cursor locked to the game window while focused | v0.2.1, untested |

## How it works

- Third person, vanilla range: before `ThirdPersonState::Update` the plugin writes its eased zoom into `targetZoomOffset`/`currentZoomOffset`.
- Third person, arc: after the engine places the camera, the plugin computes the arc position and look-at rotation and overrides every place the camera is read from: the state's `translation`/`rotation`, its `GetTranslation`/`GetRotation` outputs, and the camera root node itself (after `PlayerCamera::Update`).
- Map: floor detection reads the rendered map camera height (`MapMenu` camera root). Extra zoom-out past the engine limit is added through `MapCameraStates::World::GetTranslation` and, as a fallback, onto the camera node after `MapCamera::Update`.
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
