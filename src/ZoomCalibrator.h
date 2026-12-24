#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

// Works out how far the map camera moves per wheel notch at a given fMapZoomMouseSpeed, from
// watching bursts of notches. No engine types, so tests/ZoomCalibratorTest.cpp can run it anywhere.
//
// The learned value is the gain: map units per notch per unit of speed. The speed for any map is
// then target / gain, so worldspaces with different height ranges share one calibration.
class ZoomCalibrator
{
public:
	// A burst ends when no notch arrives for this long; the camera has settled by then.
	static constexpr float kBurstEnd = 0.5f;
	// Two measurements must agree this closely before the gain changes.
	static constexpr float kAgree = 0.15f;

	void Reset() { _count = 0; }                // map opened or closed: drop any unfinished burst
	void SetGain(float a_gain) { _gain = a_gain; }
	[[nodiscard]] float Gain() const { return _gain; }  // 0 = not calibrated yet

	void OnNotch(bool a_out, float a_z, float a_now)
	{
		if (_count > 0 && (a_out != _out || a_now - _lastTime > kBurstEnd)) {
			_count = 0;
		}
		if (_count == 0) {
			_out = a_out;
			_startZ = a_z;
		}
		++_count;
		_lastZ = a_z;
		_lastTime = a_now;
	}

	// Every frame. Returns true when the gain changed.
	bool OnFrame(float a_z, float a_now, float a_speed)
	{
		if (_count == 0 || a_now - _lastTime <= kBurstEnd) {
			return false;
		}
		const int count = _count;
		_count = 0;

		const float sign = _out ? 1.0f : -1.0f;
		const float perNotch = (a_z - _startZ) * sign / static_cast<float>(count);
		const float tail = (a_z - _lastZ) * sign;
		// The last notch must still have moved the camera a full notch. If it didn't, the burst
		// ran into the map's highest or lowest point and its average is too small.
		if (a_speed <= 0.0f || perNotch < 1.0f || tail < perNotch * 0.8f) {
			return false;
		}

		const float gain = perNotch / a_speed;
		const bool  agrees = _candidate && std::abs(gain / *_candidate - 1.0f) <= kAgree;
		const float mean = agrees ? (gain + *_candidate) * 0.5f : gain;
		_candidate = gain;
		if (!agrees || (_gain > 0.0f && std::abs(mean / _gain - 1.0f) < 0.1f)) {
			return false;
		}
		_gain = mean;
		_candidate.reset();
		return true;
	}

private:
	float                _gain = 0.0f;
	std::optional<float> _candidate;

	int   _count = 0;
	bool  _out = false;
	float _startZ = 0.0f;
	float _lastZ = 0.0f;
	float _lastTime = 0.0f;
};
