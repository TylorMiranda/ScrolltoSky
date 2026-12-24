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
		_vanillaMaxDist, Settings::Get().arcEndHeight, _min);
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

int Zoom::ThirdPersonNotches() const
{
	const auto& cfg = Settings::Get();
	int         n = 0;
	for (float u = _min; u < 1.0f - 1e-4f && n < 200; ++n) {
		u += cfg.zoomStep * (1.0f + cfg.distanceScaling * (std::max)(u, 0.0f));
	}
	return n + static_cast<int>(std::ceil(1.0f / cfg.extendedStep - 1e-4f));
}

float Zoom::HeightPastEnd() const
{
	const auto& cfg = Settings::Get();
	const float endDist = (std::max)(cfg.arcEndHeight, _vanillaMaxDist);
	return _vanillaMaxDist * std::pow(endDist / _vanillaMaxDist, 1.0f + cfg.extendedStep);
}

void Zoom::PostUpdate(RE::ThirdPersonState* a_state)
{
	_overrideActive = false;

	auto player = RE::PlayerCharacter::GetSingleton();
	if (!player) {
		return;
	}

	const auto& cfg = Settings::Get();
	const bool  indoors = PlayerIndoors();
	const float height = player->GetHeight();
	const V3    head = Add(FromNi(player->GetPosition()), V3{ 0, 0, (height > 1.0f ? height : 128.0f) * 0.9f });

	// The engine's own result for this frame (restored before its next Update, so it is always
	// the engine's untouched camera here).
	const V3            engPos = FromNi(a_state->translation);
	const RE::NiMatrix3 m0 = a_state->rotation.ToRotation();

	// Learn the engine's matrix layout once: which axis is forward (row vs column) and the sign of
	// its right and up axes relative to forward x world-up. Building our rotation in exactly the
	// engine's layout is what keeps it from being mirrored or rolled.
	auto col = [&](int i) { return V3{ m0.entry[0][i], m0.entry[1][i], m0.entry[2][i] }; };
	auto row = [&](int i) { return V3{ m0.entry[i][0], m0.entry[i][1], m0.entry[i][2] }; };
	if (!_convLocked) {
		const V3    toHead = Norm(Sub(head, engPos));
		const float dc = Dot(col(1), toHead);
		const float dr = Dot(row(1), toHead);
		if ((std::max)(dc, dr) > 0.9f && std::abs(dc - dr) > 0.15f) {
			_columns = dc > dr;
			auto ax = [&](int i) { return _columns ? col(i) : row(i); };
			const V3 fwd = Norm(ax(1));
			const V3 rightW = Norm(Cross(fwd, V3{ 0, 0, 1 }));
			const V3 upW = Cross(rightW, fwd);
			_rightSign = Dot(ax(0), rightW) >= 0.0f ? 1.0f : -1.0f;
			_upSign = Dot(ax(2), upW) >= 0.0f ? 1.0f : -1.0f;
			_convLocked = true;
			logs::info("camera layout locked: {}, right {}, up {}", _columns ? "columns" : "rows",
				_rightSign > 0 ? "+" : "-", _upSign > 0 ? "+" : "-");
		}
	}
	if (!_convLocked) {
		return;  // leave the engine camera alone until the layout is known
	}
	auto ax = [&](int i) { return _columns ? col(i) : row(i); };

	// Look direction from the engine: its yaw (mouse look, character facing) and pitch.
	// Collision moves the engine camera's position, not its look direction, so everything below is
	// built from the look direction and the player, never from where collision pushed the camera.
	const V3 fwd0 = Norm(ax(1));
	V3       horiz{ fwd0.x, fwd0.y, 0.0f };
	if (Len(horiz) > 1e-3f) {
		horiz = Norm(horiz);
		_lastHorizX = horiz.x;
		_lastHorizY = horiz.y;
	} else {
		horiz = V3{ _lastHorizX, _lastHorizY, 0.0f };  // engine looking straight up or down: keep the last heading, never skip a frame
	}
	const float pitch0 = std::asin(std::clamp(-fwd0.z, -1.0f, 1.0f));  // positive = looking down

	const float lift = cfg.cameraHeight * (indoors ? 0.5f : 1.0f);

	// Better-third-person framing: move the engine's over-the-shoulder camera sideways onto the
	// line behind the character (fCameraSide 0 = centered, 1 = vanilla shoulder), then raise it.
	// The sideways offset is measured, not read from settings, so it follows whatever the engine
	// (or another camera INI) uses.
	const V3    yawRight = Norm(Cross(horiz, V3{ 0, 0, 1 }));
	const float lateral = Dot(Sub(engPos, head), yawRight);
	const V3    framed = Add(Sub(engPos, Mul(yawRight, lateral * (1.0f - cfg.cameraSide))), V3{ 0, 0, lift });
	const float tilt = cfg.cameraTilt * 0.01745329252f;
	const float e = (std::max)(0.0f, _current - 1.0f);

	V3    pos;
	float pitch;
	if (e <= 1e-4f) {
		// Normal third person: the engine's camera (with its collision), raised and tilted down.
		pos = framed;
		pitch = (std::min)(pitch0 + tilt, 1.4f);
	} else {
		// Pendulum: the camera swings up and over the player. Distance grows by the same factor
		// every notch (vanilla max -> fArcEndHeight), and the downward tilt speeds up toward the
		// end so the last notches put the camera straight overhead.
		const float endDist = (std::max)(cfg.arcEndHeight, _vanillaMaxDist);
		const float dist = _vanillaMaxDist * std::pow(endDist / _vanillaMaxDist, e);
		const float k = cfg.arcPitchCurve;
		const float tiltT = k > 0.01f ? (std::exp(k * e) - 1.0f) / (std::exp(k) - 1.0f) : e;
		const float pitchStart = (std::min)(pitch0 + tilt, 1.4f);
		const float pitchEnd = (std::max)(cfg.arcMaxPitch * 0.01745329252f, pitchStart);
		pitch = pitchStart + (pitchEnd - pitchStart) * tiltT;

		const V3 focus = Add(head, V3{ 0, 0, lift });
		const V3 lookDir = Sub(Mul(horiz, std::cos(pitch)), V3{ 0, 0, std::sin(pitch) });
		const V3 orbit = Sub(focus, Mul(lookDir, dist));

		// Ease from the engine's (possibly collided) camera into the orbit over the first quarter
		// of the arc. After that the orbit is fully independent of engine collision.
		const float b = Smoothstep((std::min)(1.0f, e * 4.0f));
		const V3    start = framed;
		pos = Add(start, Mul(Sub(orbit, start), b));

		// Stay above the ground.
		if (auto tes = RE::TES::GetSingleton()) {
			float ground = 0.0f;
			RE::NiPoint3 probe(pos.x, pos.y, pos.z);
			if (tes->GetLandHeight(probe, ground) && pos.z < ground + 60.0f) {
				pos.z = ground + 60.0f;
			}
		}
	}

	// Rotation: built from yaw and pitch only (no roll), in the engine's own layout.
	// Right comes from the yaw alone, so looking straight down still has a defined heading.
	const V3 fwd = Norm(Sub(Mul(horiz, std::cos(pitch)), V3{ 0, 0, std::sin(pitch) }));
	const V3 rightW = Norm(Cross(horiz, V3{ 0, 0, 1 }));
	const V3 upW = Cross(rightW, fwd);
	const V3 axes[3] = { Mul(rightW, _rightSign), fwd, Mul(upW, _upSign) };
	RE::NiMatrix3 m;
	for (int i = 0; i < 3; ++i) {
		const V3& v = axes[i];
		if (_columns) {
			m.entry[0][i] = v.x;
			m.entry[1][i] = v.y;
			m.entry[2][i] = v.z;
		} else {
			m.entry[i][0] = v.x;
			m.entry[i][1] = v.y;
			m.entry[i][2] = v.z;
		}
	}

	_engT = a_state->translation;
	_engR = a_state->rotation;

	a_state->translation = RE::NiPoint3(pos.x, pos.y, pos.z);
	a_state->rotation = RE::NiQuaternion(m);
	_restoreNeeded = true;

	_overridePos = a_state->translation;
	_overrideRot = a_state->rotation;
	_overrideActive = true;

	if (a_state->camera && a_state->camera->cameraRoot) {
		ApplyToNode(a_state->camera->cameraRoot.get());
	}

	if (cfg.debugLogging) {
		const auto now = Clock::now();
		if (now - _lastLog > std::chrono::seconds(1)) {
			_lastLog = now;
			logs::info("camera: u={:.3f} e={:.3f} pitch={:.1f}deg engine pitch={:.1f}deg dist={:.0f} z={:.0f} side={:.0f} indoors={}",
				_current, e, pitch * 57.29578f, pitch0 * 57.29578f, Len(Sub(pos, head)), pos.z, lateral, indoors);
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
