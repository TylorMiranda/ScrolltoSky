#include "MapZoomMatch.h"

#include "GameSettings.h"
#include "Settings.h"
#include "Zoom.h"

namespace
{
	constexpr const char* kSetting = "fMapZoomMouseSpeed:MapMenu";
	// A burst ends when no notch arrives for this long; the camera has settled by then.
	constexpr float kBurstEnd = 0.5f;

	float Seconds(Clock::duration d) { return std::chrono::duration<float>(d).count(); }

	std::filesystem::path SavePath()
	{
		auto dir = SKSE::log::log_directory();
		return dir ? *dir / "ScrollToSky_MapZoom.txt" : std::filesystem::path{};
	}

	RE::TESWorldSpace* MapWorldspace()
	{
		if (auto player = RE::PlayerCharacter::GetSingleton()) {
			if (auto ws = player->GetWorldspace()) {
				return ws;
			}
		}
		return RE::TESForm::LookupByID<RE::TESWorldSpace>(0x3C);  // Tamriel
	}
}

void MapZoomMatch::Init()
{
	const auto& cfg = Settings::Get();
	const bool  maphold = RE::TESDataHandler::GetSingleton() &&
	                     RE::TESDataHandler::GetSingleton()->LookupModByName("MAPHOLD.esp");
	_active = cfg.matchMapZoom == 2 || (cfg.matchMapZoom == 1 && maphold);
	logs::info("map zoom match: {} (MAPHOLD {})", _active ? "on" : "off", maphold ? "loaded" : "not loaded");
	if (!_active) {
		return;
	}

	_speed = GameSettings::GetFloat(kSetting).value_or(0.0f);
	logs::info("map zoom match: {} from the map's INI = {}", kSetting, _speed);

	// Reuse the speed calibrated in an earlier session, if it was made for the same target.
	if (auto path = SavePath(); !path.empty()) {
		std::ifstream in(path);
		float         speed = 0.0f, notches = 0.0f;
		if (in >> speed >> notches && speed > 0.0f && static_cast<int>(notches) == Zoom::Get().ThirdPersonNotches()) {
			_speed = speed;
			GameSettings::SetFloat(kSetting, _speed);
			logs::info("map zoom match: using saved {} = {:.3f}", kSetting, _speed);
		}
	}
}

void MapZoomMatch::Save() const
{
	if (auto path = SavePath(); !path.empty()) {
		std::ofstream out(path, std::ios::trunc);
		out << _speed << ' ' << Zoom::Get().ThirdPersonNotches() << '\n';
	}
}

void MapZoomMatch::OnMapOpen()
{
	_inBurst = false;
	if (!_active) {
		return;
	}
	auto ws = MapWorldspace();
	if (!ws) {
		_targetPerNotch = 0.0f;
		return;
	}
	const auto& cam = ws->worldMapData.cameraData;
	const float range = cam.maxHeight - cam.minHeight;
	const int   notches = Zoom::Get().ThirdPersonNotches();
	_targetPerNotch = (range > 0.0f && notches > 0) ? range / static_cast<float>(notches) : 0.0f;
	GameSettings::SetFloat(kSetting, _speed);
	if (Settings::Get().debugLogging) {
		logs::info("map zoom match: map heights {:.0f}-{:.0f}, third person {} notches, target {:.0f} per notch, speed {:.3f}",
			cam.minHeight, cam.maxHeight, notches, _targetPerNotch, _speed);
	}
}

void MapZoomMatch::OnMapWheel(bool a_zoomOut, float a_z)
{
	if (!_active || _targetPerNotch <= 0.0f) {
		return;
	}
	const auto now = Clock::now();
	if (_inBurst && (a_zoomOut != _burstOut || Seconds(now - _lastNotch) > kBurstEnd)) {
		_inBurst = false;  // direction change: drop the unfinished burst
	}
	if (!_inBurst) {
		_inBurst = true;
		_burstOut = a_zoomOut;
		_burstCount = 0;
		_burstStartZ = a_z;
	}
	++_burstCount;
	_lastNotch = now;
}

void MapZoomMatch::OnMapFrame(float a_z)
{
	if (_inBurst && Seconds(Clock::now() - _lastNotch) > kBurstEnd) {
		Finish(a_z);
	}
}

void MapZoomMatch::Finish(float a_z)
{
	_inBurst = false;
	const float moved = std::abs(a_z - _burstStartZ);
	const float perNotch = moved / static_cast<float>(_burstCount);
	// Bursts that hit the top or bottom move less than they should; skip ones that barely moved
	// and, once we have samples, ones far below the typical value.
	if (perNotch < 1.0f) {
		return;
	}
	if (!_samples.empty()) {
		auto sorted = _samples;
		std::sort(sorted.begin(), sorted.end());
		if (perNotch < sorted[sorted.size() / 2] * 0.5f) {
			return;
		}
	}
	_samples.push_back(perNotch);

	const float ratio = _targetPerNotch / perNotch;
	if (Settings::Get().debugLogging) {
		logs::info("map zoom match: {} notch(es) {} moved {:.0f} ({:.0f} per notch, target {:.0f})", _burstCount,
			_burstOut ? "out" : "in", moved, perNotch, _targetPerNotch);
	}
	if (std::abs(ratio - 1.0f) < 0.1f || _speed <= 0.0f) {
		return;
	}
	_speed *= std::clamp(ratio, 0.25f, 4.0f);
	_samples.clear();  // samples were taken at the old speed
	GameSettings::SetFloat(kSetting, _speed);
	Save();
	logs::info("map zoom match: {} set to {:.3f}", kSetting, _speed);
}

void MapZoomMatch::OnMapClose()
{
	_inBurst = false;
}
