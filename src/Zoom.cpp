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

	// Normalized lerp between quaternions, taking the short way round.
	RE::NiQuaternion Nlerp(const RE::NiQuaternion& a, RE::NiQuaternion b, float t)
	{
		if (a.Dot(b) < 0.0f) {
			b = RE::NiQuaternion(-b.w, -b.x, -b.y, -b.z);
		}
		RE::NiQuaternion r(a.w + (b.w - a.w) * t, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
		const float      l = std::sqrt(r.w * r.w + r.x * r.x + r.y * r.y + r.z * r.z);
		if (l > 1e-6f) {
			r = RE::NiQuaternion(r.w / l, r.x / l, r.y / l, r.z / l);
		}
		return r;
	}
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

	if (!_synced) {
		return;
	}

	if (a_zoomOut) {
		if (_target >= kMax - 1e-4f) {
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
		_target = _current = std::clamp(a_state->targetZoomOffset, _min, 1.0f);
		_synced = true;
	} else if (!_wheelSinceUpdate && std::abs(a_state->targetZoomOffset - _lastWritten) > 1e-4f) {
		// Engine moved the zoom for its own reasons (savedZoomOffset restore, script). Follow it.
		_target = _current = std::clamp(a_state->targetZoomOffset, _min, 1.0f);
	}
	_wheelSinceUpdate = false;

	// Frame-rate independent exponential ease.
	const float alpha = 1.0f - std::exp(-cfg.smoothing * dt);
	_current += (_target - _current) * alpha;
	if (std::abs(_target - _current) < 1e-4f) {
		_current = _target;
	}

	const float engineZoom = (std::min)(_current, 1.0f);
	a_state->targetZoomOffset = engineZoom;
	a_state->currentZoomOffset = engineZoom;
	_lastWritten = engineZoom;
}

void Zoom::PostUpdate(RE::ThirdPersonState* a_state)
{
	_overrideActive = false;
	const float e = _current - 1.0f;
	if (e <= 1e-4f) {
		return;
	}

	auto player = RE::PlayerCharacter::GetSingleton();
	if (!player) {
		return;
	}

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

	// Rotation: look from cam to focus. Work out which axis convention the engine's matrix uses
	// by checking which candidate forward axis points from cam0 toward the focus.
	const RE::NiMatrix3 m0 = a_state->rotation.ToRotation();
	const V3            fwdCol{ m0.entry[0][1], m0.entry[1][1], m0.entry[2][1] };
	const V3            fwdRow{ m0.entry[1][0], m0.entry[1][1], m0.entry[1][2] };
	const V3            toFocus0 = Norm(Sub(focus, cam0));
	const bool          columns = Dot(fwdCol, toFocus0) >= Dot(fwdRow, toFocus0);

	const V3 f = Norm(Sub(focus, cam));
	V3       r = Cross(f, V3{ 0, 0, 1 });
	if (Len(r) < 1e-4f) {
		return;
	}
	r = Norm(r);
	const V3 u = Cross(r, f);

	RE::NiMatrix3 m;
	const V3      axes[3] = { r, f, u };
	for (int i = 0; i < 3; ++i) {
		const V3& a = axes[i];
		if (columns) {
			m.entry[0][i] = a.x;
			m.entry[1][i] = a.y;
			m.entry[2][i] = a.z;
		} else {
			m.entry[i][0] = a.x;
			m.entry[i][1] = a.y;
			m.entry[i][2] = a.z;
		}
	}
	const RE::NiQuaternion lookQ(m);

	a_state->translation = RE::NiPoint3(cam.x, cam.y, cam.z);
	a_state->rotation = Nlerp(a_state->rotation, lookQ, s);

	_overridePos = a_state->translation;
	_overrideRot = a_state->rotation;
	_lookF[0] = f.x; _lookF[1] = f.y; _lookF[2] = f.z;
	_lookR[0] = r.x; _lookR[1] = r.y; _lookR[2] = r.z;
	_lookU[0] = u.x; _lookU[1] = u.y; _lookU[2] = u.z;
	_blend = s;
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

	// Detect this node's axis convention from where it currently faces.
	const auto& m0 = a_root->world.rotate;
	const V3    fwdCol{ m0.entry[0][1], m0.entry[1][1], m0.entry[2][1] };
	const V3    fwdRow{ m0.entry[1][0], m0.entry[1][1], m0.entry[1][2] };
	const V3    want{ _lookF[0], _lookF[1], _lookF[2] };
	const bool  columns = Dot(fwdCol, want) >= Dot(fwdRow, want);

	const V3 r{ _lookR[0], _lookR[1], _lookR[2] };
	const V3 u{ _lookU[0], _lookU[1], _lookU[2] };
	const V3 axes[3] = { r, want, u };

	RE::NiMatrix3 m;
	for (int i = 0; i < 3; ++i) {
		const V3& a = axes[i];
		if (columns) {
			m.entry[0][i] = a.x;
			m.entry[1][i] = a.y;
			m.entry[2][i] = a.z;
		} else {
			m.entry[i][0] = a.x;
			m.entry[i][1] = a.y;
			m.entry[i][2] = a.z;
		}
	}

	// Blend from the engine's orientation into the look-at near the start of the arc.
	const RE::NiQuaternion q0(m0);
	const RE::NiQuaternion q1(m);
	const RE::NiQuaternion q = Nlerp(q0, q1, _blend);

	a_root->local.translate = _overridePos;
	a_root->local.rotate = q.ToRotation();
	a_root->world.translate = _overridePos;
	a_root->world.rotate = a_root->local.rotate;

	RE::NiUpdateData ud{};
	a_root->Update(ud);
}
