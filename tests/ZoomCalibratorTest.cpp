// Runs ZoomCalibrator against a simulated map camera. Build and run:
//   g++ -std=c++20 -Isrc tests/ZoomCalibratorTest.cpp -o calibtest && ./calibtest
#include "ZoomCalibrator.h"

#include <cstdio>

namespace
{
	int failures = 0;

	void Check(bool a_ok, const char* a_what)
	{
		std::printf("%s  %s\n", a_ok ? "ok  " : "FAIL", a_what);
		failures += !a_ok;
	}

	// Eased camera between two heights; each notch moves its goal by kGain * speed.
	struct Map
	{
		static constexpr float kGain = 1500.0f;

		ZoomCalibrator cal;
		float          lo, hi, z, goal, speed, now = 0.0f;
		int            changes = 0;

		Map(float a_lo, float a_hi, float a_z, float a_speed) :
			lo(a_lo), hi(a_hi), z(a_z), goal(a_z), speed(a_speed) {}

		void Run(float a_seconds)
		{
			for (float t = 0.0f; t < a_seconds; t += 1.0f / 60.0f) {
				now += 1.0f / 60.0f;
				z += (goal - z) * 0.2f;
				changes += cal.OnFrame(z, now, speed);
			}
		}

		void Burst(bool a_out, int a_n, float a_gap = 0.06f)
		{
			for (int i = 0; i < a_n; ++i) {
				cal.OnNotch(a_out, z, now);
				goal = std::clamp(goal + (a_out ? 1.0f : -1.0f) * kGain * speed, lo, hi);
				Run(a_gap);
			}
			Run(1.0f);
		}
	};

	bool Near(float a, float b, float tol) { return std::abs(a / b - 1.0f) < tol; }
}

int main()
{
	{
		Map m(10000, 90000, 30000, 2.0f);
		m.Burst(true, 3);
		Check(m.cal.Gain() == 0.0f, "one burst alone changes nothing");
		m.Burst(false, 4);
		Check(Near(m.cal.Gain(), Map::kGain, 0.05f), "two free bursts find the gain");
		const int before = m.changes;
		for (int i = 0; i < 10; ++i) {
			m.Burst(i % 2 == 0, 3);
		}
		Check(m.changes == before, "calibration stays put afterwards");
	}
	{
		Map m(10000, 90000, 10000, 2.0f);
		for (int i = 0; i < 10; ++i) {
			m.Burst(false, 3);
		}
		Check(m.cal.Gain() == 0.0f, "scrolling in at the floor is ignored");
	}
	{
		Map m(10000, 90000, 30000, 2.0f);
		for (int i = 0; i < 10; ++i) {
			m.Burst(true, 40);
			m.Burst(false, 40);
		}
		Check(m.cal.Gain() == 0.0f, "slamming between floor and ceiling is ignored");
	}
	{
		Map m(10000, 90000, 14000, 2.0f);
		m.Burst(false, 1);
		m.Burst(false, 1);  // clipped to a third of a notch by the floor
		m.Burst(true, 5);
		m.Burst(true, 5);
		Check(Near(m.cal.Gain(), Map::kGain, 0.05f), "one clipped notch doesn't spoil the result");
	}
	{
		Map m(10000, 90000, 30000, 2.0f);
		m.cal.SetGain(400.0f);
		m.Burst(true, 3);
		m.Burst(false, 3);
		Check(Near(m.cal.Gain(), Map::kGain, 0.05f), "a stale saved gain is corrected");
	}
	std::printf("%d failure(s)\n", failures);
	return failures != 0;
}
