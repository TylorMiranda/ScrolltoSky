#pragma once

#include "MapFit.h"

// Sets the world map's zoom limits, whatever map mod is installed:
//   closest  = one notch higher than the end of the third-person zoom
//   farthest = the whole map on screen
// Both are measured from the map's surface. Flat maps lie high above the world (MAPHOLD's sheet is
// at 180000), and their plugin says where in the worldspace's map offset.
class MapLimits
{
public:
	static MapLimits& Get()
	{
		static MapLimits m;
		return m;
	}

	void Init();         // after data load, before any map opens
	void Tick();         // outside the map: follow the player's ground height
	void OnMapOpen();
	bool OnMapFrame(const RE::TESWorldSpace* a_shown, bool a_settled);  // true when the limits changed
	void OnMapClose();

	// The worldspace whose map heights apply: cities have none and use their parent's.
	static RE::TESWorldSpace* HeightSource(const RE::TESWorldSpace* a_ws);
	// The map mod gave this map no zoom at all (paper-style maps). It is left that way.
	[[nodiscard]] bool Locked(const RE::TESWorldSpace* a_ws) const;

private:
	struct Original
	{
		float minHeight;
		float maxHeight;
	};

	bool Apply(RE::TESWorldSpace* a_ws, bool a_log);

	std::unordered_map<RE::FormID, Original> _original;  // as the load order left them
	bool              _measured = false;   // _view comes from the real map camera
	bool              _measuredThisVisit = false;
	MapFit::View      _view;
	Clock::time_point _lastTick{};
	float             _farNeeded = 0.0f;
	RE::NiPointer<RE::NiCamera> _camera;   // camera whose far distance we raised
	float             _oldFar = 0.0f;
};
