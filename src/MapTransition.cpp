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

	// Let the map zoom out far enough to show the whole province.
	const float mult = Settings::Get().mapMaxHeightMultiplier;
	if (auto maxH = GameSettings::GetFloat("fMapWorldMaxHeight:MapMenu")) {
		GameSettings::SetFloat("fMapWorldMaxHeight:MapMenu", *maxH * mult);
		logs::info("fMapWorldMaxHeight: {} -> {}", *maxH, *maxH * mult);
	} else {
		logs::warn("fMapWorldMaxHeight:MapMenu not found; map zoom-out limit unchanged");
	}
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
	auto cell = player->GetParentCell();
	if (!cell || !cell->IsExteriorCell() || !player->GetWorldspace()) {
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
		_openZ.reset();
		_zoomMoved = false;
		_refZ.reset();
		_stallCount = 0;
		return;
	}

	_mapOpen = false;
	_openedByUs = false;
	_forceLowFrames = 0;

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
	if (!cfg.scrollReturn) {
		return;
	}

	const auto z = CameraHeight();
	if (!z) {
		if (!_warnedNoCamera) {
			_warnedNoCamera = true;
			logs::warn("map camera height unavailable; scroll return disabled this session");
		}
		return;
	}

	if (!_openZ) {
		_openZ = *z;
	} else if (std::abs(*z - *_openZ) > 2.0f) {
		_zoomMoved = true;
	}

	const auto now = Clock::now();

	if (a_zoomOut) {
		_stallCount = 0;
		_refZ = *z;
		_refTime = now;
		return;
	}

	// Already at the engine's configured floor: every notch counts.
	bool  stalled = false;
	if (_iniFloor && *z <= *_iniFloor + std::abs(*_iniFloor) * 0.02f + 10.0f) {
		stalled = true;
	} else if (!_refZ) {
		_refZ = *z;
		_refTime = now;
		return;
	} else if (Seconds(now - _refTime) >= 0.15f) {
		// Zoom-in pressed, but over 150 ms the camera did not get lower: it is at the floor.
		// Requires the map zoom to have moved this session, so a zoom-locked map
		// (A Quality World Map paper version) never reads as "at floor".
		const float tol = (std::max)(2.0f, std::abs(*z) * 0.002f);
		stalled = _zoomMoved && std::abs(*z - *_refZ) < tol;
		_refZ = *z;
		_refTime = now;
	} else {
		return;  // too soon to judge; wait for the next notch
	}

	if (!stalled) {
		_stallCount = 0;
		if (cfg.debugLogging) {
			logs::info("map wheel-in: z={:.0f} moving", *z);
		}
		return;
	}

	if (_stallCount > 0 && Seconds(now - _lastStall) > cfg.overscrollWindow * 2.0f) {
		_stallCount = 0;
	}
	_lastStall = now;
	++_stallCount;
	if (cfg.debugLogging) {
		logs::info("map wheel-in: z={:.0f} at floor ({}/{})", *z, _stallCount, cfg.returnNotches);
	}

	if (_stallCount >= cfg.returnNotches) {
		_stallCount = 0;
		// Land at full extended third-person distance; scrolling in continues in gameplay.
		CloseMap(Zoom::kMax);
	}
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
