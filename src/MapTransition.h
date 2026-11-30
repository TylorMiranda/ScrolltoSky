#pragma once

// Milestones 3 + 4: open the world map on overscroll past max zoom, and close it when the
// player keeps scrolling in after the map camera has reached its lowest height.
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
	void OnMapWheel(bool a_zoomOut);  // input sink, map open
	void OnMapFrame();                // MapMenu::AdvanceMovie, every frame the map is open
	void OnMenu(bool a_opening);

	[[nodiscard]] bool MapOpen() const { return _mapOpen; }

private:
	bool CanOpenMap() const;
	void OpenMap();
	void CloseMap(float a_landingZoom);

	// Height of the rendered map camera (MapMenu's camera root node), if the map is up.
	static std::optional<float> CameraHeight();

	// third-person overscroll
	int               _outCount = 0;
	Clock::time_point _outFirst{};

	// map state
	bool              _mapOpen = false;
	bool              _closedByUs = false;
	float             _landingZoom = 0.5f;
	Clock::time_point _openTime{};

	// floor detection
	std::optional<float> _openZ;        // first height seen this visit
	bool                 _zoomMoved = false;  // height has changed this visit (false on zoom-locked maps)
	float                _lastZ = 0.0f;
	Clock::time_point    _lastMove{};   // last frame the height changed

	struct Pending
	{
		float             z;
		Clock::time_point t;
	};
	std::vector<Pending> _pending;      // zoom-in notches waiting to see if the camera moves
	int                  _floorNotches = 0;
	Clock::time_point    _lastFloorNotch{};
};
