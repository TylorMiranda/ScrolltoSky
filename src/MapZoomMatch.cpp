#include "MapZoomMatch.h"

#include "GameSettings.h"
#include "MapLimits.h"
#include "Settings.h"
#include "Zoom.h"

namespace
{
	constexpr const char* kSetting = "fMapZoomMouseSpeed:MapMenu";
	// First word of the save file. Files from v0.2.8 don't have it and are ignored, because that
	// version could save a wrong speed.
	constexpr const char* kSaveTag = "gain";

	// How far the game moves the map camera per notch per unit of fMapZoomMouseSpeed. This belongs to
	// the game, not to the map mod, so once it has been measured it goes here and nothing is measured
	// on players' machines any more. 0 = not known yet: measure it on the first zooms and save it.
	constexpr float kEngineGain = 0.0f;

	constexpr RE::FormID kTamriel = 0x3C;

	float Now()
	{
		static const auto start = Clock::now();
		return std::chrono::duration<float>(Clock::now() - start).count();
	}

	std::filesystem::path SavePath()
	{
		auto dir = SKSE::log::log_directory();
		return dir ? *dir / "ScrollToSky_MapZoom.txt" : std::filesystem::path{};
	}

	float HeightRange(const RE::TESWorldSpace* a_ws)
	{
		const auto& cam = a_ws->worldMapData.cameraData;
		return cam.maxHeight - cam.minHeight;
	}
}

void MapZoomMatch::Init()
{
	_active = Settings::Get().matchMapZoom;
	logs::info("map zoom match: {}", _active ? "on" : "off");
	if (!_active) {
		return;
	}

	_iniSpeed = GameSettings::GetFloat(kSetting).value_or(0.0f);
	_speed = _iniSpeed;
	logs::info("map zoom match: {} from the game's INIs = {}", kSetting, _iniSpeed);
	if (_iniSpeed <= 0.0f) {
		_active = false;
		logs::warn("map zoom match: off, {} is missing or zero", kSetting);
		return;
	}

	if (kEngineGain > 0.0f) {
		_calibrator.SetGain(kEngineGain);
	} else if (auto path = SavePath(); !path.empty()) {
		std::ifstream in(path);
		std::string   tag;
		float         gain = 0.0f;
		if (in >> tag >> gain && tag == kSaveTag && std::isfinite(gain) && gain > 0.0f) {
			_calibrator.SetGain(gain);
			logs::info("map zoom match: using saved calibration {:.1f}", gain);
		}
	}

	// Set the speed for the main map now, before any map is opened.
	if (auto ws = RE::TESForm::LookupByID<RE::TESWorldSpace>(kTamriel)) {
		UseMap(ws);
	}
}

void MapZoomMatch::Save() const
{
	if (auto path = SavePath(); !path.empty()) {
		std::ofstream out(path, std::ios::trunc);
		out << kSaveTag << ' ' << _calibrator.Gain() << '\n';
	}
}

void MapZoomMatch::Configure()
{
	auto ui = RE::UI::GetSingleton();
	auto menu = ui ? ui->GetMenu<RE::MapMenu>() : nullptr;
	auto data = menu ? menu->GetRuntimeData2() : nullptr;
	// The worldspace on the map, not the one the player stands in: inside a walled city those
	// differ, and the city has no map heights of its own.
	const RE::TESWorldSpace* ws = data ? data->worldSpace : nullptr;
	if (!ws) {
		return;  // not set up yet, try again next frame
	}
	_configured = true;
	UseMap(ws);
}

void MapZoomMatch::UseMap(const RE::TESWorldSpace* a_ws)
{
	const auto  ws = MapLimits::HeightSource(a_ws);
	const int   notches = Zoom::Get().ThirdPersonNotches();
	const float range = HeightRange(ws);
	_locked = MapLimits::Get().Locked(ws);
	_targetPerNotch = (range > 1.0f && notches > 0) ? range / static_cast<float>(notches) : 0.0f;
	if (_active) {
		ApplySpeed();
	}
	if (Settings::Get().debugLogging) {
		logs::info("map zoom match: worldspace {:08X} height range {:.0f}, third person {} notches, target {:.0f} per notch, speed {:.3f}{}",
			ws->GetFormID(), range, notches, _targetPerNotch, _speed, _calibrator.Gain() > 0.0f ? "" : " (not calibrated yet)");
	}
}

void MapZoomMatch::ApplySpeed()
{
	_speed = _iniSpeed;
	if (_calibrator.Gain() > 0.0f && _targetPerNotch > 0.0f) {
		_speed = std::clamp(_targetPerNotch / _calibrator.Gain(), _iniSpeed * 0.02f, _iniSpeed * 50.0f);
	}
	GameSettings::SetFloat(kSetting, _speed);
}

void MapZoomMatch::OnMapOpen()
{
	_configured = false;
	_locked = false;
	_targetPerNotch = 0.0f;
	_calibrator.Reset();
}

void MapZoomMatch::OnMapWheel(bool a_zoomOut, float a_z)
{
	if (_active && _targetPerNotch > 0.0f) {
		_calibrator.OnNotch(a_zoomOut, a_z, Now());
	}
}

void MapZoomMatch::OnMapFrame(float a_z, bool a_limitsChanged)
{
	if (!_configured || a_limitsChanged) {
		Configure();
	}
	if (_active && kEngineGain <= 0.0f && _calibrator.OnFrame(a_z, Now(), _speed)) {
		ApplySpeed();
		Save();
		logs::info("map zoom match: calibrated, gain {:.1f}, {} set to {:.3f}", _calibrator.Gain(), kSetting, _speed);
	}
}

void MapZoomMatch::OnMapClose()
{
	_calibrator.Reset();
}
