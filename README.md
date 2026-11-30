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
| 2 | Extended arc past vanilla max: up to 5x distance, rising and tilting down | v0.2.0, untested |
| 3 | Overscroll at the end of the arc opens the world map | Working (v0.1.3 test) |
| 4 | Scroll in at the map floor closes the map, camera lands at the end of the arc | v0.2.0 fix, untested |
| 5 | Map zoom-out raised so the whole province fits (fMapWorldMaxHeight) | v0.2.0, untested |

## How it works

- `ThirdPersonState::Update` (vtable slot 3): before the original, the plugin writes its eased zoom into `targetZoomOffset`/`currentZoomOffset` for the vanilla range. After the original, in the extended range it moves `translation` out along an arc and rotates `rotation` to look down at the player.
- `BSInputDeviceManager` sink: mouse wheel notches drive the zoom target, overscroll counting, and map-side scroll-in.
- `UIMessageQueue`: shows/hides `MapMenu`.
- Map floor: reads the rendered map camera height (`MapMenu` camera root node). Zoom-in notches that stop lowering it count toward the return.

## Build

CI builds on every push (GitHub Actions, `windows-latest`, xmake). Artifact is an MO2-ready `SKSE/Plugins` folder.

Local:

```
git clone --recursive <repo>
xmake config -m releasedbg --skyrim_vr=n
xmake build
```

Requires Visual Studio 2022 C++ workload and xmake.
