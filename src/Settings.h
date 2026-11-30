#pragma once

struct Settings
{
	// [Zoom]  vanilla range (engine-driven)
	float zoomStep = 0.06f;           // normalized zoom per wheel notch near the player
	float distanceScaling = 2.0f;     // step grows with distance: step * (1 + scaling * zoom)
	float smoothing = 9.0f;           // easing speed, higher = snappier

	// [Arc]  extended range past vanilla max (plugin-driven)
	float maxZoomMultiplier = 5.0f;   // max distance before the map, as a multiple of vanilla max
	float extendedStep = 0.125f;      // fraction of the extended range per notch (8 notches)
	float arcMaxPitch = 60.0f;        // degrees the camera looks down at full extension

	// [Map]
	bool  enableMapTransition = true;
	int   overscrollNotches = 2;      // extra notches past max zoom before the map opens
	float overscrollWindow = 0.8f;    // seconds; notches must land inside this window
	float mapMaxHeightMultiplier = 1.0f;  // extra map zoom-out (off; full-map view to be redesigned)
	bool  startMapZoomedIn = false;   // experimental
	bool  blockInCombat = false;

	// [Return]
	bool  scrollReturn = true;        // scroll in past the map's lowest height returns to the player
	int   returnNotches = 2;          // stalled zoom-in notches at the map floor before closing

	// [Window]
	bool  lockCursor = true;          // keep the cursor inside the game window while Skyrim is focused

	// [Debug]
	bool  debugLogging = true;

	static Settings& Get()
	{
		static Settings s;
		return s;
	}

	void Load();
};
