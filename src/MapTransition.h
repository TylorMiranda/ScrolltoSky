#pragma once

// Milestones 3 + 4: open the world map on overscroll past max zoom, and close it
// when the player keeps scrolling in after the map camera has stopped descending.
class MapTransition
{
public:
	static MapTransition& Get()
	{
		static MapTransition m;
		return m;
	}

	void Init();

	// Third-person side
	void OnOverscrollOut();
	void ResetOverscroll() { _outCount = 0; }

	// Map side
	void OnMapWheel(bool a_zoomOut);
	void OnMapCameraPreUpdate(RE::MapCameraStates::World* a_state);
	void OnMenu(bool a_opening);

	// Extra zoom-out past the engine's max map height.
	float ExtraHeight();                      // from World::GetTranslation; marks the frame as handled
	void  ApplyExtraHeight(RE::NiNode* a_root);  // from MapCamera::Update; eases and applies if not handled

	[[nodiscard]] bool MapOpen() const { return _mapOpen; }

private:
	bool CanOpenMap() const;
	void OpenMap();
	void CloseMap(float a_landingZoom);

	// Height of the rendered map camera (MapMenu's camera root node), if the map is up.
	static std::optional<float> CameraHeight();
	void                        EaseExtra();

	// third-person overscroll
	int               _outCount = 0;
	Clock::time_point _outFirst{};

	// map state
	bool  _mapOpen = false;
	bool  _openedByUs = false;
	bool  _closedByUs = false;
	float _landingZoom = 2.0f;
	int   _forceLowFrames = 0;

	// floor detection: zoom-in notches that no longer lower the camera
	std::optional<float> _iniFloor;
	std::optional<float> _openZ;      // camera height first seen this map session
	bool                 _zoomMoved = false;
	std::optional<float> _refZ;
	Clock::time_point    _refTime{};
	int                  _stallCount = 0;
	Clock::time_point    _lastStall{};
	bool                 _warnedNoCamera = false;
	Clock::time_point    _openTime{};
	std::optional<float> _minZ;
	std::optional<float> _maxZ;
	float                _extra = 0.0f;
	float                _extraTarget = 0.0f;
	bool                 _translationHooked = false;
	Clock::time_point    _lastEase{};
};
