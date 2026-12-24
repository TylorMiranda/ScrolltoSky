#include "MapTransition.h"

#include "MapLimits.h"
#include "MapZoomMatch.h"
#include "Settings.h"
#include "Zoom.h"

namespace
{
	float Seconds(Clock::duration d)
	{
		return std::chrono::duration<float>(d).count();
	}

	// A notch is judged this long after it arrives: if the camera has not gone lower by then,
	// it was pressed at the floor.
	constexpr float kJudgeDelay = 0.3f;
	// The map's opening animation moves the camera on its own; ignore input this long after open.
	constexpr float kOpenGrace = 1.0f;
}

void MapTransition::Init()
{
	logs::info("map: scroll return {}, {} notch(es) at the floor", Settings::Get().scrollReturn ? "on" : "off",
		Settings::Get().returnNotches);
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
	if (!player || !player->GetParentCell()) {
		return false;
	}
	// Allowed indoors, as with the vanilla map key, but not while menu controls are switched off
	// (intro sequence, some scenes).
	if (auto controls = RE::ControlMap::GetSingleton(); controls && !controls->IsMenuControlsEnabled()) {
		return false;
	}
	if (Settings::Get().blockInCombat && player->IsInCombat()) {
		return false;
	}
	auto ui = RE::UI::GetSingleton();
	return ui && !ui->GameIsPaused();
}

void MapTransition::OpenMap()
{
	auto queue = RE::UIMessageQueue::GetSingleton();
	if (!queue) {
		return;
	}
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
		_lastMove = _openTime;
		_pending.clear();
		_floorNotches = 0;
		MapLimits::Get().OnMapOpen();
		MapZoomMatch::Get().OnMapOpen();
		return;
	}

	_mapOpen = false;
	MapLimits::Get().OnMapClose();
	MapZoomMatch::Get().OnMapClose();
	_pending.clear();
	_floorNotches = 0;

	if (_closedByUs) {
		_closedByUs = false;
		Zoom::Get().RequestReturnFromMap(_landingZoom);
		logs::info("scroll-in: map closed, returning camera to player (zoom {:.2f})", _landingZoom);
	}
}

void MapTransition::OnMapWheel(bool a_zoomOut)
{
	const auto& cfg = Settings::Get();
	if (!_mapOpen) {
		return;
	}
	const auto now = Clock::now();
	const bool opening = Seconds(now - _openTime) < kOpenGrace;
	if (const auto mz = CameraHeight(); mz && !opening) {
		MapZoomMatch::Get().OnMapWheel(a_zoomOut, *mz);
	}
	if (!cfg.scrollReturn) {
		return;
	}

	if (a_zoomOut) {
		// Zooming back out cancels any return in progress.
		_pending.clear();
		_floorNotches = 0;
		return;
	}

	if (opening) {
		return;
	}
	const auto z = CameraHeight();
	if (!z) {
		return;
	}
	_pending.push_back({ *z, now });
	if (cfg.debugLogging) {
		logs::info("map wheel-in: z={:.0f} (pending {})", *z, _pending.size());
	}
}

void MapTransition::OnMapFrame()
{
	if (!_mapOpen) {
		return;
	}
	const auto z = CameraHeight();
	if (!z) {
		return;
	}
	const auto now = Clock::now();
	bool       limitsChanged = false;
	if (auto menu = RE::UI::GetSingleton()->GetMenu<RE::MapMenu>()) {
		if (auto data = menu->GetRuntimeData2()) {
			limitsChanged = MapLimits::Get().OnMapFrame(data->worldSpace, Seconds(now - _openTime) >= kOpenGrace);
		}
	}
	MapZoomMatch::Get().OnMapFrame(*z, limitsChanged);

	// Track camera movement every frame.
	if (!_openZ) {
		_openZ = *z;
		_lastZ = *z;
	}
	const float tol = (std::max)(2.0f, std::abs(*z) * 0.0002f);
	if (std::abs(*z - _lastZ) > tol * 0.25f) {
		_lastMove = now;
		_lastZ = *z;
		if (Seconds(now - _openTime) >= kOpenGrace && std::abs(*z - *_openZ) > tol) {
			_zoomMoved = true;
		}
	}

	if (_pending.empty()) {
		return;
	}

	const auto& cfg = Settings::Get();

	// Judge notches that are old enough. A notch counts as "at the floor" if, kJudgeDelay after it,
	// the camera is not lower than it was when the notch arrived. Panning can raise the floor with
	// the terrain, so each notch is judged on its own, never against a lowest-seen height.
	// Nothing counts until the height has been seen to change this visit, except on a map with no
	// height range: its zoom is locked, so scrolling in can only mean going back to the player.
	std::size_t judged = 0;
	for (const auto& p : _pending) {
		if (Seconds(now - p.t) < kJudgeDelay) {
			break;
		}
		++judged;
		const bool lower = *z < p.z - tol;
		if (lower || (!_zoomMoved && !MapZoomMatch::Get().ZoomLocked())) {
			_floorNotches = 0;
			continue;
		}
		if (_floorNotches > 0 && Seconds(now - _lastFloorNotch) > 2.0f) {
			_floorNotches = 0;
		}
		_lastFloorNotch = now;
		++_floorNotches;
		if (cfg.debugLogging) {
			logs::info("map: notch at floor z={:.0f} ({}/{})", *z, _floorNotches, cfg.returnNotches);
		}
	}
	_pending.erase(_pending.begin(), _pending.begin() + static_cast<std::ptrdiff_t>(judged));

	if (_floorNotches >= cfg.returnNotches) {
		_floorNotches = 0;
		_pending.clear();
		// Land at the distance the player normally plays at, so interiors stay playable.
		CloseMap(Zoom::Get().RestZoom());
	}
}

void MapTransition::CloseMap(float a_landingZoom)
{
	if (_closedByUs) {
		return;
	}
	auto queue = RE::UIMessageQueue::GetSingleton();
	if (!queue) {
		return;
	}
	_closedByUs = true;
	_landingZoom = a_landingZoom;
	queue->AddMessage(RE::MapMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
	logs::info("scroll-in: closing world map");
}
