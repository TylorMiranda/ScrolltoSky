#pragma once

#include <algorithm>
#include <cmath>

// How high a camera must be to see a whole rectangular map. No engine types, so it can be tested
// anywhere (tests/MapFitTest.cpp).
namespace MapFit
{
	struct View
	{
		float pitch = 1.5707963f;  // radians below the horizon, pi/2 = straight down
		float tanV = 0.478f;       // tangent of half the vertical field of view
		float tanH = 0.85f;        // tangent of half the horizontal field of view
	};

	// A view reaching this close to the horizon would need an endless map; stop here (10 degrees).
	constexpr float kMinFarAngle = 0.1745f;

	inline float FarAngle(const View& a_view)
	{
		return (std::max)(a_view.pitch - std::atan(a_view.tanV), kMinFarAngle);
	}

	// Height above the map surface at which the full width and depth are on screen.
	inline float Height(float a_width, float a_depth, const View& a_view)
	{
		const float nearAngle = a_view.pitch + std::atan(a_view.tanV);  // bottom edge of the screen
		const float farAngle = FarAngle(a_view);                       // top edge
		const float nearGround = std::cos(nearAngle) / std::sin(nearAngle);  // per unit of height
		const float farGround = std::cos(farAngle) / std::sin(farAngle);
		const float byDepth = a_depth / (farGround - nearGround);
		// The near side of the map is the widest on screen. With the far side at the top of the
		// screen, the near side is as far away as it can be, which is where it fits most easily.
		const float byWidth = (a_width / (2.0f * a_view.tanH) + a_depth * std::cos(a_view.pitch)) /
		                      (farGround * std::cos(a_view.pitch) + std::sin(a_view.pitch));
		return (std::max)(byDepth, byWidth);
	}

	// Distance from a camera at that height to the farthest visible corner.
	inline float FarDistance(float a_height, float a_width, const View& a_view)
	{
		const float d = a_height / std::sin(FarAngle(a_view));
		return std::sqrt(d * d + a_width * a_width);
	}
}
