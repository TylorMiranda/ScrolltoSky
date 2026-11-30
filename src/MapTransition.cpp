#include "MapTransition.h"

#include "GameSettings.h"
#include "Settings.h"
#include "Zoom.h"

namespace
{
	float Seconds(Clock::duration d)
	{
		return std::chrono::duration<float>(d).count();
	}
}

void MapTransition::Init()
{
	_iniFloor = GameSettings::GetFloat("fMapWorldMinHeight:MapMenu");
	if (_iniFloor) {
		logs::info("map floor from fMapWorldMinHeight = {}", *_iniFloor);
	} else {
		logs::info("fMapWorldMinHeight not found; map floor will be detected at runtime");
	}

	// fMapWorldMaxHeight does not exist on current runtimes, so extra zoom-out is applied
	// directly to the map camera (see ApplyExtraHeight).
	logs::info("map extra zoom-out: up to {}x the engine's max height", Settings::Get().mapMaxHeightMultiplier);
}

std::optional<float> MapTransition::CameraHeight()
{
	auto ui = RE::UI::GetSingleton();
	if (!ui) {
		return std::nullopt;
	}
	auto menu = ui->GetMenu<RE::MapMenu>();
	if (!menu) {
		return std::nullopt;
	}
	auto data = menu->GetRuntimeData2();
	if (!data || !data->camera.cameraRoot) {
		return std::nullopt;
	}
	return data->camera.cameraRoot->world.translate.z;
}

// ---------------------------------------------------------------------------
// Third person -> map
// ---------------------------------------------------------------------------

void MapTransition::OnOverscrollOut()
{
	const auto& cfg = Settings::Get();
	if (!cfg.enableMapTransition) {
		return;
	}

	const auto now = Clock::now();
	if (_outCount == 0 || Seconds(now - _outFirst) > cfg.overscrollWindow) {
		_outCount = 0;
		_outFirst = now;
	}

	if (++_outCount >= cfg.overscrollNotches) {
		_outCount = 0;
		if (CanOpenMap()) {
			OpenMap();
		} else if (cfg.debugLogging) {
			logs::info("overscroll reached but map unavailable here");
		}
	}
}

bool MapTransition::CanOpenMap() const
{
	if (_mapOpen) {
		return false;
	}
	auto player = RE::PlayerCharacter::GetSingleton();
	if (!player) {
		return false;
	}
	if (!player->GetParentCell()) {
		return false;
	}
	// The map is allowed indoors, as with the vanilla map key, but not while the game has
	// menu controls switched off (intro sequence, some scenes).
	if (auto controls = RE::ControlMap::GetSingleton(); controls && !controls->IsMenuControlsEnabled()) {
		return false;
	}
	if (Settings::Get().blockInCombat && player->IsInCombat()) {
		return false;
	}
	auto ui = RE::UI::GetSingleton();
	if (!ui || ui->GameIsPaused()) {
		return false;
	}
	return true;
}

void MapTransition::OpenMap()
{
	auto queue = RE::UIMessageQueue::GetSingleton();
	if (!queue) {
		return;
	}
	_openedByUs = true;
	_forceLowFrames = Settings::Get().startMapZoomedIn ? 4 : 0;
	queue->AddMessage(RE::MapMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kShow, nullptr);
	logs::info("scroll-out: opening world map");
}

// ---------------------------------------------------------------------------
// Map -> third person
// ---------------------------------------------------------------------------

void MapTransition::OnMenu(bool a_opening)
{
	if (a_opening) {
		_mapOpen = true;
		_openTime = Clock::now();
		_openZ.reset();
		_zoomMoved = false;
		_refZ.reset();
		_stallCount = 0;
		_minZ.reset();
		_maxZ.reset();
		_warnedNoCamera = false;
		_extra = _extraTarget = 0.0f;
		return;
	}

	_mapOpen = false;
	_openedByUs = false;
	_forceLowFrames = 0;
	_extra = _extraTarget = 0.0f;

	if (_closedByUs) {
		_closedByUs = false;
		Zoom::Get().RequestReturnFromMap(_landingZoom);
		logs::info("scroll-in: map closed, returning camera to player");
	}
}

void MapTransition::OnMapCameraPreUpdate(RE::MapCameraStates::World* a_state)
{
	if (!_mapOpen || _forceLowFrames <= 0) {
		return;
	}
	// Experimental: start the map at its lowest height so the scroll-out reads as one motion.
	--_forceLowFrames;
	if (_iniFloor) {
		a_state->currentPosition.z = *_iniFloor;
	}
}

void MapTransition::OnMapWheel(bool a_zoomOut)
{
	const auto& cfg = Settings::Get();

	const auto rawZ = CameraHeight();
	if (!rawZ) {
		if (!_warnedNoCamera) {
			_warnedNoCamera = true;
			logs::info("map camera not ready yet; ignoring wheel input until it is");
		}
		return;
	}
	const float z = *rawZ - _extra;  // engine's own height, without our extra zoom-out

	if (!_openZ) {
		_openZ = z;
	} else if (std::abs(z - *_openZ) > 2.0f) {
		_zoomMoved = true;
	}
	_minZ = _minZ ? (std::min)(*_minZ, z) : z;
	_maxZ = _maxZ ? (std::max)(*_maxZ, z) : z;

	const auto now = Clock::now();

	// Ignore the first second: the map's opening animation moves the camera on its own,
	// and the notches that opened the map are still arriving.
	if (Seconds(now - _openTime) < 1.0f) {
		_refZ = z;
		_refTime = now;
		return;
	}

	// Has the engine stopped moving the camera since the last check (at least 150 ms ago)?
	auto stalledSinceRef = [&]() -> std::optional<bool> {
		if (!_refZ || Seconds(now - _refTime) < 0.15f) {
			return std::nullopt;
		}
		const float tol = (std::max)(2.0f, std::abs(z) * 0.002f);
		const bool  stalled = _zoomMoved && std::abs(z - *_refZ) < tol;  // no movement either way
		_refZ = z;
		_refTime = now;
		return stalled;
	};

	if (a_zoomOut) {
		_stallCount = 0;
		// Past the engine's max height: keep zooming out with our own extra height.
		const float maxH = _maxZ ? *_maxZ : z;
		const float extraCap = (cfg.mapMaxHeightMultiplier - 1.0f) * maxH;
		const float step = 0.15f * maxH;
		bool        atTop = _extraTarget > 0.0f;
		if (!atTop) {
			const auto st = stalledSinceRef();
			atTop = st.value_or(false) && z >= maxH - (std::max)(2.0f, maxH * 0.002f);
		}
		if (atTop && extraCap > 0.0f) {
			_extraTarget = (std::min)(extraCap, _extraTarget + step);
			if (cfg.debugLogging) {
				logs::info("map wheel-out: engine max {:.0f}, extra {:.0f}/{:.0f}", maxH, _extraTarget, extraCap);
			}
		} else if (!_refZ) {
			_refZ = z;
			_refTime = now;
		}
		return;
	}

	// Zoom in: give back our extra height first.
	if (_extraTarget > 0.0f) {
		const float maxH = _maxZ ? *_maxZ : z;
		_extraTarget = (std::max)(0.0f, _extraTarget - 0.15f * maxH);
		_refZ = z;
		_refTime = now;
		return;
	}

	if (!cfg.scrollReturn) {
		return;
	}

	bool stalled = false;
	if (_iniFloor && z <= *_iniFloor + std::abs(*_iniFloor) * 0.02f + 10.0f) {
		stalled = true;
	} else {
		const auto st = stalledSinceRef();
		if (!st) {
			if (!_refZ) {
				_refZ = z;
				_refTime = now;
			}
			return;  // too soon to judge; wait for the next notch
		}
		// A zoom-in that did not lower the camera means it is at the floor. Panning changes the
		// floor height with the terrain, so this is judged per check, not against a lowest-seen value.
		// _zoomMoved keeps a zoom-locked map (A Quality World Map paper version) from reading as "at floor".
		stalled = *st;
	}

	if (!stalled) {
		_stallCount = 0;
		if (cfg.debugLogging) {
			logs::info("map wheel-in: z={:.0f} moving", z);
		}
		return;
	}

	if (_stallCount > 0 && Seconds(now - _lastStall) > cfg.overscrollWindow * 2.0f) {
		_stallCount = 0;
	}
	_lastStall = now;
	++_stallCount;
	if (cfg.debugLogging) {
		logs::info("map wheel-in: z={:.0f} at floor ({}/{})", z, _stallCount, cfg.returnNotches);
	}

	if (_stallCount >= cfg.returnNotches) {
		_stallCount = 0;
		// Land at the distance the player normally plays at, so interiors stay playable.
		CloseMap(Zoom::Get().RestZoom());
	}
}

void MapTransition::EaseExtra()
{
	// Called from whichever map hook runs first each frame; at most once per frame.
	const auto now = Clock::now();
	const float dt = std::clamp(Seconds(now - _lastEase), 0.0f, 0.1f);
	if (dt < 0.004f) {
		return;
	}
	_lastEase = now;
	const float alpha = 1.0f - std::exp(-Settings::Get().smoothing * dt);
	_extra += (_extraTarget - _extra) * alpha;
	if (std::abs(_extraTarget - _extra) < 1.0f) {
		_extra = _extraTarget;
	}
}

float MapTransition::ExtraHeight()
{
	if (!_mapOpen) {
		return 0.0f;
	}
	EaseExtra();
	_translationHooked = true;
	return _extra;
}

void MapTransition::ApplyExtraHeight(RE::NiNode* a_root)
{
	if (!_mapOpen) {
		return;
	}
	EaseExtra();

	// If GetTranslation already fed the extra height into the node this frame, don't add it twice.
	if (_translationHooked) {
		_translationHooked = false;
		return;
	}
	if (!a_root || _extra <= 0.0f) {
		return;
	}
	a_root->local.translate.z += _extra;
	a_root->world.translate.z += _extra;
	RE::NiUpdateData ud{};
	a_root->Update(ud);
}

void MapTransition::CloseMap(float a_landingZoom)
{
	auto queue = RE::UIMessageQueue::GetSingleton();
	if (!queue) {
		return;
	}
	if (_closedByUs) {
		return;
	}
	_closedByUs = true;
	_landingZoom = a_landingZoom;
	queue->AddMessage(RE::MapMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
	logs::info("scroll-in: closing world map");
}
