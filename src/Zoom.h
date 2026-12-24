#pragma once

// Milestones 1 + 2: eased, distance-scaled zoom, plus an extended range past vanilla max.
//
// Zoom position u runs from fMinCurrentZoom to 2.0:
//   u in [min, 1]  vanilla range. Written into ThirdPersonState zoom offsets; the engine places the camera.
//   u in (1, 2]    extended range. The engine stays at vanilla max, and after its Update the plugin
//                  swings the camera up like a pendulum to fArcEndHeight, looking straight down at the end: higher and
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

	// Arc override for this frame, used by the GetTranslation/GetRotation hooks.
	[[nodiscard]] bool                    OverrideActive() const { return _overrideActive; }
	[[nodiscard]] const RE::NiPoint3&     OverridePos() const { return _overridePos; }
	[[nodiscard]] const RE::NiQuaternion& OverrideRot() const { return _overrideRot; }

	// Writes the arc camera straight onto a camera root node and updates its children.
	void ApplyToNode(RE::NiNode* a_root) const;

	// Zoom the player last rested at (no wheel input for a moment), within the vanilla range.
	// Coming back from the map lands here so tight interiors stay playable.
	// Wheel notches from closest third person to the end of the pendulum, with current settings.
	[[nodiscard]] int ThirdPersonNotches() const;
	// Camera distance one notch beyond the end of the pendulum; the world map starts here.
	[[nodiscard]] float HeightPastEnd() const;
	[[nodiscard]] float RestZoom() const { return _restZoom; }

	// Highest zoom reachable here: the arc is skipped indoors.
	[[nodiscard]] float MaxZoomHere() const;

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

	bool             _overrideActive = false;
	RE::NiPoint3     _overridePos{};
	RE::NiQuaternion _overrideRot{};

	// Engine's own camera result, restored before the next engine Update so its smoothing
	// never feeds on our arc values (that feedback caused the drifting pitch in v0.2.1).
	RE::NiPoint3     _engT{};
	RE::NiQuaternion _engR{};
	bool             _restoreNeeded = false;

	// Matrix axis convention, detected from the engine's own rotation and then locked
	// (re-detecting every frame flipped it mid-arc and spun the camera in v0.2.1).
	bool  _convLocked = false;
	bool  _columns = true;
	float _rightSign = 1.0f;
	float _upSign = 1.0f;
	float _lastHorizX = 1.0f;
	float _lastHorizY = 0.0f;

	float             _restZoom = 0.5f;
	Clock::time_point _lastWheel{};
};
