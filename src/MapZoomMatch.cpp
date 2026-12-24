#include "MapZoomMatch.h"

#include "GameSettings.h"
#include "Settings.h"
#include "Zoom.h"

namespace
{
	constexpr const char* kSetting = "fMapZoomMouseSpeed:MapMenu";
	// First word of the save file. Files from v0.2.8 don't have it and are ignored, because that
	// version could save a wrong speed.
	constexpr const char* kSaveTag = "gain";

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

	// MAPHOLD.esp is a light plugin. The game also lists plugins that are present but not enabled;
	// those have compile index 0xFF.
	bool MapholdLoaded()
	{
		auto data = RE::TESDataHandler::GetSingleton();
		auto file = data ? data->LookupModByName("MAPHOLD.esp") : nullptr;
		return file && file->GetCompileIndex() != 0xFF;
	}

	float HeightRange(const RE::TESWorldSpace* a_ws)
	{
		const auto& cam = a_ws->worldMapData.cameraData;
		return cam.maxHeight - cam.minHeight;
	}
}

void MapZoomMatch::Init()
{
	const auto& cfg = Settings::Get();
	const bool  maphold = MapholdLoaded();
	_active = cfg.matchMapZoom == 2 || (cfg.matchMapZoom == 1 && maphold);
	logs::info("map zoom match: {} (MAPHOLD {})", _active ? "on" : "off", maphold ? "loaded" : "not loaded");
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

	if (auto path = SavePath(); !path.empty()) {
		std::ifstream in(path);
		std::string   tag;
		float         gain = 0.0f;
		if (in >> tag >> gain && tag == kSaveTag && std::isfinite(gain) && gain > 0.0f) {
			_calibrator.SetGain(gain);
			logs::info("map zoom match: using saved calibration {:.1f}", gain);
		}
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
	for (int i = 0; i < 8 && HeightRange(ws) <= 0.0f && ws->parentWorld; ++i) {
		ws = ws->parentWorld;
	}

	const float range = HeightRange(ws);
	const int   notches = Zoom::Get().ThirdPersonNotches();
	if (range > 0.0f && notches > 0) {
		_targetPerNotch = range / static_cast<float>(notches);
	}
	ApplySpeed();
	if (Settings::Get().debugLogging) {
		const auto& cam = ws->worldMapData.cameraData;
		logs::info("map zoom match: worldspace {:08X} heights {:.0f}-{:.0f}, third person {} notches, target {:.0f} per notch, speed {:.3f}",
			ws->GetFormID(), cam.minHeight, cam.maxHeight, notches, _targetPerNotch, _speed);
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
	_targetPerNotch = 0.0f;
	_calibrator.Reset();
}

void MapZoomMatch::OnMapWheel(bool a_zoomOut, float a_z)
{
	if (_active && _targetPerNotch > 0.0f) {
		_calibrator.OnNotch(a_zoomOut, a_z, Now());
	}
}

void MapZoomMatch::OnMapFrame(float a_z)
{
	if (!_active) {
		return;
	}
	if (!_configured) {
		Configure();
	}
	if (_calibrator.OnFrame(a_z, Now(), _speed)) {
		ApplySpeed();
		Save();
		logs::info("map zoom match: calibrated, gain {:.1f}, {} set to {:.3f}", _calibrator.Gain(), kSetting, _speed);
	}
}

void MapZoomMatch::OnMapClose()
{
	_calibrator.Reset();
}
