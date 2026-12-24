#include "Hooks.h"

#include "MapLimits.h"
#include "MapTransition.h"
#include "Settings.h"
#include "Zoom.h"

namespace
{
	// TESCameraState vtable slots on SE/AE (VR is +1; VR is not targeted).
	constexpr std::size_t kStateUpdate = 0x3;
	constexpr std::size_t kStateGetRotation = 0x4;
	constexpr std::size_t kStateGetTranslation = 0x5;
	// TESCamera vtable slot for Update.
	constexpr std::size_t kCameraUpdate = 0x2;
	// IMenu vtable slot for AdvanceMovie.
	constexpr std::size_t kMenuAdvanceMovie = 0x5;

	// One log line the first time each hook fires, so a test log shows which paths the engine uses.
	void FiredOnce(bool& a_flag, const char* a_name)
	{
		if (!a_flag) {
			a_flag = true;
			logs::info("hook active: {}", a_name);
		}
	}

	// --- third person -------------------------------------------------------

	struct ThirdPersonUpdate
	{
		static void thunk(RE::ThirdPersonState* a_this, RE::BSTSmartPointer<RE::TESCameraState>& a_next)
		{
			static bool fired = false;
			FiredOnce(fired, "ThirdPersonState::Update");
			Zoom::Get().PreUpdate(a_this);
			func(a_this, a_next);
			Zoom::Get().PostUpdate(a_this);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct ThirdPersonGetRotation
	{
		static void thunk(RE::ThirdPersonState* a_this, RE::NiQuaternion& a_out)
		{
			// Pass the engine's own rotation through untouched. The game copies this rotation
			// back into the player's look angle; returning our camera rotation here fed our tilt
			// back into the next frame (v0.2.5: tilt ratcheted to the clamp, and straight-down
			// frames alternated with the vanilla camera, the flicker at the last notch).
			// The camera we draw is set on the camera node in PlayerCamera::Update instead.
			func(a_this, a_out);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct ThirdPersonGetTranslation
	{
		static void thunk(RE::ThirdPersonState* a_this, RE::NiPoint3& a_out)
		{
			func(a_this, a_out);
			if (Zoom::Get().OverrideActive()) {
				static bool fired = false;
				FiredOnce(fired, "ThirdPersonState::GetTranslation (arc)");
				a_out = Zoom::Get().OverridePos();
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct PlayerCameraUpdate
	{
		static void thunk(RE::PlayerCamera* a_this)
		{
			func(a_this);
			if (!MapTransition::Get().MapOpen()) {
				MapLimits::Get().Tick();
			}
			if (Zoom::Get().OverrideActive() && a_this->currentState &&
				a_this->currentState->id == RE::CameraState::kThirdPerson) {
				static bool fired = false;
				FiredOnce(fired, "PlayerCamera::Update (arc)");
				Zoom::Get().ApplyToNode(a_this->cameraRoot.get());
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	// --- world map ----------------------------------------------------------

	// Runs every frame while the map is open; drives floor detection independent of input timing.
	struct MapMenuAdvanceMovie
	{
		static void thunk(RE::MapMenu* a_this, float a_interval, std::uint32_t a_currentTime)
		{
			func(a_this, a_interval, a_currentTime);
			static bool fired = false;
			FiredOnce(fired, "MapMenu::AdvanceMovie");
			MapTransition::Get().OnMapFrame();
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	template <class T>
	void HookVfunc(REL::VariantID a_vtable, std::size_t a_idx, const char* a_name)
	{
		REL::Relocation<std::uintptr_t> vtbl{ a_vtable };
		T::func = vtbl.write_vfunc(a_idx, T::thunk);
		logs::info("hooked {}", a_name);
	}
}

void Hooks::Install()
{
	HookVfunc<ThirdPersonUpdate>(RE::VTABLE_ThirdPersonState[0], kStateUpdate, "ThirdPersonState::Update");
	HookVfunc<ThirdPersonGetRotation>(RE::VTABLE_ThirdPersonState[0], kStateGetRotation, "ThirdPersonState::GetRotation");
	HookVfunc<ThirdPersonGetTranslation>(RE::VTABLE_ThirdPersonState[0], kStateGetTranslation, "ThirdPersonState::GetTranslation");
	HookVfunc<PlayerCameraUpdate>(RE::VTABLE_PlayerCamera[0], kCameraUpdate, "PlayerCamera::Update");

	HookVfunc<MapMenuAdvanceMovie>(RE::VTABLE_MapMenu[0], kMenuAdvanceMovie, "MapMenu::AdvanceMovie");
}
