#include "Zoom.h"

#include "GameSettings.h"
#include "MapTransition.h"
#include "Settings.h"

namespace
{
	struct V3
	{
		float x, y, z;
	};

	V3    Sub(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	V3    Add(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
	V3    Mul(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
	float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	V3    Cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
	float Len(V3 a) { return std::sqrt(Dot(a, a)); }
	V3    Norm(V3 a)
	{
		const float l = Len(a);
		return l > 1e-6f ? Mul(a, 1.0f / l) : V3{ 0, 1, 0 };
	}
	V3 FromNi(const RE::NiPoint3& p) { return { p.x, p.y, p.z }; }

	float Smoothstep(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

}

namespace
{
	bool PlayerIndoors()
	{
		auto player = RE::PlayerCharacter::GetSingleton();
		auto cell = player ? player->GetParentCell() : nullptr;
		return cell && cell->IsInteriorCell();
	}
}

float Zoom::MaxZoomHere() const
{
	return PlayerIndoors() ? 1.0f : kMax;
}

void Zoom::Init()
{
	_vanillaMaxDist = GameSettings::GetFloat("fVanityModeMaxDist:Camera").value_or(600.0f);
	_min = GameSettings::GetFloat("fMinCurrentZoom:Camera").value_or(0.0f);
	logs::info("vanilla max distance (fVanityModeMaxDist) = {}, extended max = {}, zoom floor = {}",
		_vanillaMaxDist, _vanillaMaxDist * Settings::Get().maxZoomMultiplier, _min);
}

void Zoom::OnWheel(bool a_zoomOut)
{
	const auto& cfg = Settings::Get();
	_wheelSinceUpdate = true;
	_lastWheel = Clock::now();

	if (!_synced) {
		return;
	}

	const float maxHere = MaxZoomHere();
	if (_target > maxHere) {
		_target = maxHere;
	}

	if (a_zoomOut) {
		if (_target >= maxHere - 1e-4f) {
			MapTransition::Get().OnOverscrollOut();
			return;
		}
		if (_target < 1.0f) {
			const float step = cfg.zoomStep * (1.0f + cfg.distanceScaling * (std::max)(_target, 0.0f));
			_target = (std::min)(1.0f, _target + step);
		} else {
			_target = (std::min)(kMax, _target + cfg.extendedStep);
		}
	} else {
		MapTransition::Get().ResetOverscroll();
		if (_target > 1.0f + 1e-4f) {
			_target = (std::max)(1.0f, _target - cfg.extendedStep);
		} else {
			const float step = cfg.zoomStep * (1.0f + cfg.distanceScaling * (std::max)(_target, 0.0f));
			_target = (std::max)(_min, _target - step);
			// At _min the engine's own handler performs the first-person switch.
		}
	}
}

void Zoom::RequestReturnFromMap(float a_zoom)
{
	_returnZoom = std::clamp(a_zoom, _min, kMax);
	_returnPending = true;
}

void Zoom::PreUpdate(RE::ThirdPersonState* a_state)
{
	const auto& cfg = Settings::Get();
	const auto  now = Clock::now();

	// Hand the engine back its own last result (only within a continuous run of updates).
	if (_restoreNeeded && _synced && (now - _lastUpdate) <= std::chrono::milliseconds(500)) {
		a_state->translation = _engT;
		a_state->rotation = _engR;
	}
	_restoreNeeded = false;

	float dt = 0.016f;
	if (auto timer = RE::BSTimer::GetSingleton()) {
		dt = std::clamp(timer->realTimeDelta, 0.0f, 0.1f);
	}

	// Gap in updates = state was re-entered (load, first-person toggle, menu, mount).
	const bool reentered = !_synced || (now - _lastUpdate) > std::chrono::milliseconds(500);
	_lastUpdate = now;

	if (_returnPending) {
		_returnPending = false;
		_current = _target = _returnZoom;
		_synced = true;
	} else if (reentered) {
		_restoreNeeded = false;
		_target = _current = std::clamp(a_state->targetZoomOffset, _min, 1.0f);
		_synced = true;
	} else if (!_wheelSinceUpdate && std::abs(a_state->targetZoomOffset - _lastWritten) > 1e-4f) {
		// Engine moved the zoom for its own reasons (savedZoomOffset restore, script). Follow it.
		_target = _current = std::clamp(a_state->targetZoomOffset, _min, 1.0f);
	}
	_wheelSinceUpdate = false;

	// Indoors there is no arc: pull back into the vanilla range.
	const float maxHere = MaxZoomHere();
	_target = (std::min)(_target, maxHere);

	// Frame-rate independent exponential ease.
	const float alpha = 1.0f - std::exp(-cfg.smoothing * dt);
	_current += (_target - _current) * alpha;
	if (std::abs(_target - _current) < 1e-4f) {
		_current = _target;
	}

	if (_current > maxHere) {
		_current = maxHere;
	}

	// Remember where the player settles, for landing after the map.
	if (_current <= 1.0f && now - _lastWheel > std::chrono::milliseconds(1500)) {
		_restZoom = _current;
	}

	const float engineZoom = (std::min)(_current, 1.0f);
	a_state->targetZoomOffset = engineZoom;
	a_state->currentZoomOffset = engineZoom;
	_lastWritten = engineZoom;
}

void Zoom::PostUpdate(RE::ThirdPersonState* a_state)
{
	_overrideActive = false;

	auto player = RE::PlayerCharacter::GetSingleton();
	if (!player) {
		return;
	}

	const float e = _current - 1.0f;
	if (e <= 1e-4f) {
		// Normal camera: learn the engine's matrix convention from its untouched rotation.
		if (!_convLocked) {
			const float height = player->GetHeight();
			const V3    focus = Add(FromNi(player->GetPosition()), V3{ 0, 0, (height > 1.0f ? height : 128.0f) * 0.9f });
			const V3    toFocus = Norm(Sub(focus, FromNi(a_state->translation)));
			const RE::NiMatrix3 m = a_state->rotation.ToRotation();
			const float dc = Dot(V3{ m.entry[0][1], m.entry[1][1], m.entry[2][1] }, toFocus);
			const float dr = Dot(V3{ m.entry[1][0], m.entry[1][1], m.entry[1][2] }, toFocus);
			if ((std::max)(dc, dr) > 0.9f && std::abs(dc - dr) > 0.15f) {
				_columns = dc > dr;
				_convLocked = true;
				logs::info("camera matrix convention locked: {}", _columns ? "columns" : "rows");
			}
		}
		return;
	}

	// The engine's own result for this frame; restored before its next Update.
	_engT = a_state->translation;
	_engR = a_state->rotation;

	const auto& cfg = Settings::Get();
	const float s = Smoothstep(e);

	// Focus point: roughly the player's head.
	const float height = player->GetHeight();
	const V3    focus = Add(FromNi(player->GetPosition()), V3{ 0, 0, (height > 1.0f ? height : 128.0f) * 0.9f });

	// Where the engine put the camera at vanilla max.
	const V3    cam0 = FromNi(a_state->translation);
	const V3    v = Sub(cam0, focus);
	const float d0 = (std::max)(Len(v), 1.0f);
	V3          horiz{ v.x, v.y, 0.0f };
	const float hlen = Len(horiz);
	if (hlen < 1e-3f) {
		return;  // camera straight above or below; leave the engine's result alone
	}
	horiz = Mul(horiz, 1.0f / hlen);
	const float pitch0 = std::atan2(v.z, hlen);

	// Arc: pull back to maxDist while swinging up so the view looks down on the player.
	const float maxDist = _vanillaMaxDist * cfg.maxZoomMultiplier;
	const float dist = d0 + (maxDist - d0) * s;
	const float pitchMax = cfg.arcMaxPitch * 0.01745329252f;
	const float pitch = pitch0 + ((std::max)(pitchMax, pitch0) - pitch0) * s;

	const V3 cam = Add(focus, Add(Mul(horiz, std::cos(pitch) * dist), V3{ 0, 0, std::sin(pitch) * dist }));

	// Rotation: tilt the engine's own camera orientation until it looks at the player.
	// The engine's basis is rotated as a whole (Rodrigues), so its handedness and axis meanings
	// are preserved. v0.2.1/v0.2.2 built a new basis from assumed right/up axes; if those did not
	// match the engine, the matrix was mirrored and blending toward it spun the camera.
	bool columns = _columns;
	const RE::NiMatrix3 m0 = _engR.ToRotation();
	if (!_convLocked) {
		const V3 toFocus0 = Norm(Sub(focus, cam0));
		columns = Dot(V3{ m0.entry[0][1], m0.entry[1][1], m0.entry[2][1] }, toFocus0) >=
		          Dot(V3{ m0.entry[1][0], m0.entry[1][1], m0.entry[1][2] }, toFocus0);
	}
	auto axis = [&](int i) -> V3 {
		return columns ? V3{ m0.entry[0][i], m0.entry[1][i], m0.entry[2][i] } : V3{ m0.entry[i][0], m0.entry[i][1], m0.entry[i][2] };
	};
	const V3 fwd0 = Norm(axis(1));
	const V3 want = Norm(Sub(focus, cam));

	RE::NiQuaternion newRot = _engR;
	V3               rotAxis = Cross(fwd0, want);
	const float      sinA = Len(rotAxis);
	const float      cosA = std::clamp(Dot(fwd0, want), -1.0f, 1.0f);
	if (sinA > 1e-5f) {
		rotAxis = Mul(rotAxis, 1.0f / sinA);
		// Ease the look-at in over the first quarter of the arc so there is no snap at vanilla max.
		const float angle = std::atan2(sinA, cosA) * (std::min)(1.0f, s * 4.0f);
		const float c = std::cos(angle), sn = std::sin(angle);
		auto rotate = [&](V3 v) {
			return Add(Add(Mul(v, c), Mul(Cross(rotAxis, v), sn)), Mul(rotAxis, Dot(rotAxis, v) * (1.0f - c)));
		};
		RE::NiMatrix3 m = m0;
		for (int i = 0; i < 3; ++i) {
			const V3 v = rotate(axis(i));
			if (columns) {
				m.entry[0][i] = v.x;
				m.entry[1][i] = v.y;
				m.entry[2][i] = v.z;
			} else {
				m.entry[i][0] = v.x;
				m.entry[i][1] = v.y;
				m.entry[i][2] = v.z;
			}
		}
		newRot = RE::NiQuaternion(m);
	}

	a_state->translation = RE::NiPoint3(cam.x, cam.y, cam.z);
	a_state->rotation = newRot;
	_restoreNeeded = true;

	_overridePos = a_state->translation;
	_overrideRot = a_state->rotation;
	_overrideActive = true;

	// If the state already pushed its result onto the camera node during Update, overwrite it now.
	if (a_state->camera && a_state->camera->cameraRoot) {
		ApplyToNode(a_state->camera->cameraRoot.get());
	}

	if (cfg.debugLogging) {
		const auto now = Clock::now();
		if (now - _lastLog > std::chrono::seconds(1)) {
			_lastLog = now;
			logs::info("arc: u={:.3f} e={:.3f} dist={:.0f} (engine {:.0f}) pitch={:.1f}deg conv={}",
				_current, e, dist, d0, pitch * 57.29578f, columns ? "col" : "row");
		}
	}
}

void Zoom::ApplyToNode(RE::NiNode* a_root) const
{
	if (!_overrideActive || !a_root) {
		return;
	}

	// _overrideRot is already the blended arc rotation in the engine's own convention,
	// so the node gets exactly what GetRotation reports. No per-node detection.
	a_root->local.translate = _overridePos;
	a_root->local.rotate = _overrideRot.ToRotation();
	a_root->world.translate = _overridePos;
	a_root->world.rotate = a_root->local.rotate;

	RE::NiUpdateData ud{};
	a_root->Update(ud);
}
