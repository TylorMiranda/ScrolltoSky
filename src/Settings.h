#pragma once

struct Settings
{
	// [Zoom]  vanilla range (engine-driven)
	float zoomStep = 0.06f;           // normalized zoom per wheel notch near the player
	float distanceScaling = 2.0f;     // step grows with distance: step * (1 + scaling * zoom)
	float smoothing = 9.0f;           // easing speed, higher = snappier

	// [Camera]  normal third person
	float cameraHeight = 30.0f;       // raise the camera this many units (half indoors)
	float cameraTilt = 8.0f;          // tilt the view down this many degrees
	float cameraSide = 0.0f;          // 0 = centered behind the character, 1 = vanilla over-the-shoulder

	// [Arc]  extended range past vanilla max (plugin-driven)
	float arcEndHeight = 25000.0f;    // camera height above the character at the end (overhead)
	float extendedStep = 0.125f;      // fraction of the extended range per notch (8 notches)
	float arcMaxPitch = 90.0f;        // degrees the camera looks down at the end (90 = straight down)
	float arcPitchCurve = 3.0f;       // how sharply the tilt speeds up toward the end (0 = even)

	// [Map]
	bool  enableMapTransition = true;
	int   overscrollNotches = 2;      // extra notches past max zoom before the map opens
	float overscrollWindow = 0.8f;    // seconds; notches must land inside this window
	bool  blockInCombat = false;
	bool  setMapLimits = true;        // map zooms from just above third person to the whole map
	bool  matchMapZoom = true;        // map wheel zoom takes as many notches as third person, on any map mod

	// [Return]
	bool  scrollReturn = true;        // scroll in past the map's lowest height returns to the player
	int   returnNotches = 2;          // zoom-in notches at the map floor before closing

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
