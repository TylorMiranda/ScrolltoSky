#pragma once

#include "ZoomCalibrator.h"

// Works with any world map mod: makes the world map's wheel zoom cover its height range in the same number of
// notches as the third-person zoom (vanilla range plus the pendulum), so both feel the same.
// The map's per-notch distance is set by fMapZoomMouseSpeed:MapMenu. Its unit is not documented,
// so ZoomCalibrator measures it, and the result is saved and reused next session.
class MapZoomMatch
{
public:
	static MapZoomMatch& Get()
	{
		static MapZoomMatch m;
		return m;
	}

	void Init();                                  // after data load
	void OnMapOpen();
	void OnMapWheel(bool a_zoomOut, float a_z);   // wheel notches once the opening animation is over
	void OnMapFrame(float a_z, bool a_limitsChanged);
	void OnMapClose();

	// The open map has no height range at all, so its zoom is locked (paper-style maps).
	[[nodiscard]] bool ZoomLocked() const { return _configured && _locked; }

private:
	void Configure();  // reads the open map's height range; called until the map has a worldspace
	void UseMap(const RE::TESWorldSpace* a_ws);  // take heights from this map and set the speed
	void ApplySpeed();
	void Save() const;

	bool  _active = false;
	bool  _configured = false;       // height range read for this map visit
	bool  _locked = false;           // the open map has no zoom
	float _iniSpeed = 0.0f;          // fMapZoomMouseSpeed as the user's INIs set it
	float _speed = 0.0f;             // value in effect now
	float _targetPerNotch = 0.0f;    // map units per notch we want, 0 = unknown

	ZoomCalibrator _calibrator;
};
