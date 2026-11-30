#pragma once

// Milestones 1 + 2: eased, distance-scaled zoom, plus an extended range past vanilla max.
//
// Zoom position u runs from fMinCurrentZoom to 2.0:
//   u in [min, 1]  vanilla range. Written into ThirdPersonState zoom offsets; the engine places the camera.
//   u in (1, 2]    extended range. The engine stays at vanilla max, and after its Update the plugin
//                  moves the camera out to maxZoomMultiplier x vanilla distance on an arc: higher and
//                  pitched further down the farther out it goes.
class Zoom
{
public:
	static constexpr float kMax = 2.0f;

	static Zoom& Get()
	{
		static Zoom z;
		return z;
	}

	void Init();

	// Called from the input sink. a_zoomOut: true = wheel down.
	void OnWheel(bool a_zoomOut);

	// ThirdPersonState::Update hook: before and after the original.
	void PreUpdate(RE::ThirdPersonState* a_state);
	void PostUpdate(RE::ThirdPersonState* a_state);

	// After our own map close: next update places the camera at a_zoom (u), no easing.
	void RequestReturnFromMap(float a_zoom);

private:
	float _min = 0.0f;
	float _vanillaMaxDist = 600.0f;
	float _target = 0.0f;
	float _current = 0.0f;
	float _lastWritten = 0.0f;
	bool  _synced = false;
	bool  _wheelSinceUpdate = false;
	bool  _returnPending = false;
	float _returnZoom = kMax;
	Clock::time_point _lastUpdate{};
	Clock::time_point _lastLog{};
};
