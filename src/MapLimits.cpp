#include "MapLimits.h"

#include "GameSettings.h"
#include "Settings.h"
#include "Zoom.h"

namespace
{
	constexpr float      kCell = 4096.0f;
	constexpr RE::FormID kTamriel = 0x3C;
	// Leave a small border around the map at full zoom out.
	constexpr float kMargin = 1.05f;
	// A map offset above this means a flat sheet hung over the world, not the 3D terrain.
	constexpr float kFlatSheet = 1000.0f;

	struct Extent
	{
		float width = 0.0f;
		float depth = 0.0f;
	};

	// Map size: the map's own cell bounds joined with the worldspace bounds, so land added by
	// other mods counts even if they only extended one of the two.
	Extent MapExtent(const RE::TESWorldSpace* a_ws)
	{
		const auto& m = a_ws->worldMapData;
		float x0 = m.nwCellX * kCell, x1 = m.seCellX * kCell;
		float y0 = m.seCellY * kCell, y1 = m.nwCellY * kCell;
		const bool cells = x1 > x0 && y1 > y0;

		const auto& lo = a_ws->minimumCoords;
		const auto& hi = a_ws->maximumCoords;
		constexpr float kLimit = 256.0f * kCell;  // unset bounds hold huge values
		const bool bounds = hi.x > lo.x && hi.y > lo.y && std::abs(lo.x) <= kLimit && std::abs(lo.y) <= kLimit &&
		                    std::abs(hi.x) <= kLimit && std::abs(hi.y) <= kLimit;
		if (cells && bounds) {
			x0 = (std::min)(x0, lo.x);
			y0 = (std::min)(y0, lo.y);
			x1 = (std::max)(x1, hi.x);
			y1 = (std::max)(y1, hi.y);
		} else if (bounds) {
			x0 = lo.x;
			y0 = lo.y;
			x1 = hi.x;
			y1 = hi.y;
		} else if (!cells) {
			return {};
		}
		return { x1 - x0, y1 - y0 };
	}

	float Surface(const RE::TESWorldSpace* a_ws)
	{
		const float sheet = a_ws->worldMapOffsetData.mapOffsetZ;
		if (sheet > kFlatSheet) {
			return sheet;
		}
		// 3D map: the ground the player stands on, so the map starts just above the third-person
		// camera. Indoors there is no usable height; use sea level.
		auto player = RE::PlayerCharacter::GetSingleton();
		if (player && player->GetWorldspace() && MapLimits::HeightSource(player->GetWorldspace()) == a_ws) {
			return (std::max)(player->GetPositionZ(), 0.0f);
		}
		return 0.0f;
	}

	RE::NiCamera* FindCamera(RE::NiAVObject* a_obj)
	{
		if (!a_obj) {
			return nullptr;
		}
		if (auto cam = netimmerse_cast<RE::NiCamera*>(a_obj)) {
			return cam;
		}
		if (auto node = a_obj->AsNode()) {
			for (auto& child : node->GetChildren()) {
				if (auto cam = FindCamera(child.get())) {
					return cam;
				}
			}
		}
		return nullptr;
	}
}

RE::TESWorldSpace* MapLimits::HeightSource(const RE::TESWorldSpace* a_ws)
{
	auto ws = const_cast<RE::TESWorldSpace*>(a_ws);
	for (int i = 0; i < 8 && ws->parentWorld; ++i) {
		const auto& cam = ws->worldMapData.cameraData;
		if (cam.maxHeight > cam.minHeight) {
			break;
		}
		ws = ws->parentWorld;
	}
	return ws;
}

bool MapLimits::Locked(const RE::TESWorldSpace* a_ws) const
{
	const auto it = _original.find(a_ws->GetFormID());
	return it == _original.end() || it->second.maxHeight - it->second.minHeight <= 1.0f;
}

void MapLimits::Init()
{
	auto data = RE::TESDataHandler::GetSingleton();
	if (!data) {
		return;
	}

	// Until a map has been open, assume the game's default field of view on this screen.
	const float fov = GameSettings::GetFloat("fDefaultWorldFOV:Display").value_or(65.0f);
	const auto  w = GameSettings::Find("iSize W:Display");
	const auto  h = GameSettings::Find("iSize H:Display");
	const float aspect = w && h && w->data.i > 0 && h->data.i > 0 ?
	                         static_cast<float>(w->data.i) / static_cast<float>(h->data.i) :
	                         16.0f / 9.0f;
	_view.tanV = std::tan(std::clamp(fov, 30.0f, 120.0f) * 0.00872665f) * 0.75f;
	_view.tanH = _view.tanV * aspect;

	// Every plugin has been merged by now, so these are the map settings the whole load order
	// ends up with, wherever Scroll to Sky or the map mod sits in it.
	for (auto ws : data->GetFormArray<RE::TESWorldSpace>()) {
		if (!ws) {
			continue;
		}
		const auto& cam = ws->worldMapData.cameraData;
		_original[ws->GetFormID()] = { cam.minHeight, cam.maxHeight };
		if (cam.maxHeight > cam.minHeight) {
			auto file = ws->GetFile(-1);
			logs::info("map: worldspace {:08X} heights {:.0f}-{:.0f}, surface offset {:.0f}, set by {}", ws->GetFormID(),
				cam.minHeight, cam.maxHeight, ws->worldMapOffsetData.mapOffsetZ, file ? file->GetFilename() : "?");
			Apply(ws, true);
		}
	}
}

bool MapLimits::Apply(RE::TESWorldSpace* a_ws, bool a_log)
{
	if (!Settings::Get().setMapLimits || Locked(a_ws)) {
		return false;
	}
	const auto size = MapExtent(a_ws);
	if (size.width <= 0.0f) {
		return false;
	}

	auto&        cam = a_ws->worldMapData.cameraData;
	MapFit::View view = _view;
	if (!_measured) {
		view.pitch = std::clamp(cam.initialPitch, 20.0f, 90.0f) * 0.0174533f;
	}

	const float surface = Surface(a_ws);
	const float closest = surface + Zoom::Get().HeightPastEnd();
	const float fit = MapFit::Height(size.width, size.depth, view) * kMargin;
	const float farthest = (std::max)(surface + fit, closest + 1000.0f);
	_farNeeded = MapFit::FarDistance(fit, size.width, view) * 1.2f;

	const bool changed = std::abs(cam.minHeight - closest) > 1.0f || std::abs(cam.maxHeight - farthest) > 1.0f;
	cam.minHeight = closest;
	cam.maxHeight = farthest;
	if (a_log && changed) {
		logs::info("map limits: worldspace {:08X} size {:.0f} x {:.0f}, surface {:.0f}, view {:.0f}deg, heights now {:.0f}-{:.0f}",
			a_ws->GetFormID(), size.width, size.depth, surface, view.pitch * 57.29578f, closest, farthest);
	}
	return changed;
}

void MapLimits::Tick()
{
	const auto now = Clock::now();
	if (now - _lastTick < std::chrono::milliseconds(500)) {
		return;
	}
	_lastTick = now;
	auto player = RE::PlayerCharacter::GetSingleton();
	auto ws = player ? player->GetWorldspace() : nullptr;
	if (!ws) {
		ws = RE::TESForm::LookupByID<RE::TESWorldSpace>(kTamriel);
	}
	if (ws) {
		Apply(HeightSource(ws), false);
	}
}

void MapLimits::OnMapOpen()
{
	_measuredThisVisit = false;
}

bool MapLimits::OnMapFrame(const RE::TESWorldSpace* a_shown, bool a_settled)
{
	if (!Settings::Get().setMapLimits || !a_shown) {
		return false;
	}
	auto ws = HeightSource(a_shown);
	if (Locked(ws)) {
		return false;
	}
	auto ui = RE::UI::GetSingleton();
	auto menu = ui ? ui->GetMenu<RE::MapMenu>() : nullptr;
	auto data = menu ? menu->GetRuntimeData2() : nullptr;
	auto cam = data ? FindCamera(data->camera.cameraRoot.get()) : nullptr;
	if (!cam) {
		return false;
	}
	auto& frustum = cam->GetRuntimeData2().viewFrustum;

	bool changed = false;
	if (a_settled && !_measuredThisVisit) {
		_measuredThisVisit = true;
		const float tanV = (frustum.fTop - frustum.fBottom) * 0.5f;
		const float tanH = (frustum.fRight - frustum.fLeft) * 0.5f;
		// A camera looks along the first column of its rotation.
		const float down = -cam->world.rotate.entry[2][0];
		logs::info("map camera: view {:.3f} x {:.3f}, down {:.3f}, near {:.0f}, far {:.0f}, z {:.0f}", tanH, tanV, down,
			frustum.fNear, frustum.fFar, cam->world.translate.z);
		if (!frustum.bOrtho && tanV > 0.1f && tanV < 3.0f && tanH > 0.1f && tanH < 8.0f && down > 0.3f) {
			_view = { std::asin((std::min)(down, 1.0f)), tanV, tanH };
			_measured = true;
		}
		changed = Apply(ws, true);
	}

	// Let the camera draw far enough to show the whole map from the top.
	if (_farNeeded > frustum.fFar) {
		if (_camera.get() != cam) {
			_camera.reset(cam);
			_oldFar = frustum.fFar;
			logs::info("map camera: far distance raised from {:.0f} to {:.0f}", _oldFar, _farNeeded);
		}
		frustum.fFar = _farNeeded;
	}
	return changed;
}

void MapLimits::OnMapClose()
{
	if (_camera) {
		_camera->GetRuntimeData2().viewFrustum.fFar = _oldFar;
		_camera.reset();
	}
}
