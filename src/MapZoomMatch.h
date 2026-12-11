#pragma once

// MAPHOLD patch: make the world map's wheel zoom cover its height range in the same number of
// notches as the third-person zoom (vanilla range plus the pendulum), so both feel the same.
// The map's per-notch distance is set by fMapZoomMouseSpeed:MapMenu. Its unit is not documented,
// so the patch measures how far each burst of notches actually moves the map camera and scales the
// setting until the distance per notch matches. The result is saved and reused next session.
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
	void OnMapWheel(bool a_zoomOut, float a_z);   // every wheel notch while the map is open
	void OnMapFrame(float a_z);
	void OnMapClose();

private:
	[[nodiscard]] bool Active() const { return _active; }
	void Finish(float a_z);
	void Save() const;

	bool              _active = false;
	float             _targetPerNotch = 0.0f;  // map units per notch we want
	float             _speed = 0.0f;           // current fMapZoomMouseSpeed we set

	// current burst of same-direction notches
	bool              _inBurst = false;
	bool              _burstOut = false;
	int               _burstCount = 0;
	float             _burstStartZ = 0.0f;
	Clock::time_point _lastNotch{};

	std::vector<float> _samples;               // measured units per notch at the current speed
};
