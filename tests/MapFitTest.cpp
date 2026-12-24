// Projects the map's corners at the computed height and checks they are all on screen, and that a
// slightly lower camera would cut some off. Build and run:
//   g++ -std=c++20 -Isrc tests/MapFitTest.cpp -o fittest && ./fittest
#include "MapFit.h"

#include <cstdio>

// True if some position along the view's heading shows the whole map.
static bool AllVisible(float a_w, float a_d, float a_h, const MapFit::View& v)
{
	for (float y = -3.0f * a_d; y <= 3.0f * a_d; y += a_d / 2000.0f) {
		bool ok = true;
		for (float cy : { -a_d / 2, a_d / 2 }) {
			const float g = cy - y;
			const float depth = g * std::cos(v.pitch) + a_h * std::sin(v.pitch);
			const float up = g * std::sin(v.pitch) - a_h * std::cos(v.pitch);
			ok = ok && depth > 0 && std::abs(up) <= depth * v.tanV * 1.0001f && a_w / 2 <= depth * v.tanH * 1.0001f;
		}
		if (ok) {
			return true;
		}
	}
	return false;
}

int main()
{
	int fail = 0;
	for (float deg : { 90.0f, 75.0f, 60.0f, 50.0f }) {
		for (float aspect : { 1.333f, 1.778f, 3.556f }) {
			for (float depth : { 409600.0f, 800000.0f }) {
				const MapFit::View v{ deg * 0.0174533f, 0.478f, 0.478f * aspect };
				const float w = 487424.0f;
				const float h = MapFit::Height(w, depth, v);
				const bool  fits = AllVisible(w, depth, h * 1.005f, v);
				const bool  tight = !AllVisible(w, depth, h * 0.97f, v);
				std::printf("%s pitch %.0f aspect %.2f depth %.0f -> height %.0f\n", fits && tight ? "ok  " : "FAIL", deg, aspect, depth, h);
				fail += !(fits && tight);
			}
		}
	}
	std::printf("%d failure(s)\n", fail);
	return fail != 0;
}
