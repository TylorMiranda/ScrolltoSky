#include "CursorLock.h"

#include "Settings.h"

#ifndef WIN32_LEAN_AND_MEAN
#	define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <thread>

namespace
{
	bool ForegroundIsOurs(HWND& a_out)
	{
		HWND fg = ::GetForegroundWindow();
		if (!fg) {
			return false;
		}
		DWORD pid = 0;
		::GetWindowThreadProcessId(fg, &pid);
		if (pid != ::GetCurrentProcessId()) {
			return false;
		}
		a_out = fg;
		return true;
	}

	void Loop()
	{
		bool clipped = false;
		RECT last{};
		for (;;) {
			HWND hwnd = nullptr;
			if (ForegroundIsOurs(hwnd) && !::IsIconic(hwnd)) {
				RECT rc{};
				if (::GetClientRect(hwnd, &rc)) {
					POINT tl{ rc.left, rc.top };
					POINT br{ rc.right, rc.bottom };
					::ClientToScreen(hwnd, &tl);
					::ClientToScreen(hwnd, &br);
					RECT clip{ tl.x, tl.y, br.x, br.y };
					RECT cur{};
					::GetClipCursor(&cur);
					// Re-apply when Windows has reset it or the window moved.
					if (!clipped || !::EqualRect(&cur, &clip) || !::EqualRect(&last, &clip)) {
						::ClipCursor(&clip);
						last = clip;
						if (!clipped) {
							logs::info("cursor locked to game window ({}x{})", clip.right - clip.left, clip.bottom - clip.top);
						}
						clipped = true;
					}
				}
			} else if (clipped) {
				::ClipCursor(nullptr);
				clipped = false;
				logs::info("cursor released (game not focused)");
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
	}
}

void CursorLock::Start()
{
	if (!Settings::Get().lockCursor) {
		logs::info("cursor lock disabled in INI");
		return;
	}
	std::thread(Loop).detach();
}
