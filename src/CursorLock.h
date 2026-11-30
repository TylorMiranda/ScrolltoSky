#pragma once

// Keeps the Windows cursor inside the Skyrim window while the game is focused.
// Skyrim hides its cursor and reads raw mouse movement, so in windowed or borderless mode
// the real cursor can drift onto another monitor and Windows sends wheel scrolls to whatever
// window is under it. A background thread clips the cursor to the game window while Skyrim
// is the foreground window and releases it as soon as another window takes focus.
namespace CursorLock
{
	void Start();
}
