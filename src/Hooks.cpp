#include "Hooks.h"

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
			func(a_this, a_out);
			if (Zoom::Get().OverrideActive()) {
				static bool fired = false;
				FiredOnce(fired, "ThirdPersonState::GetRotation (arc)");
				a_out = Zoom::Get().OverrideRot();
			}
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

	struct MapWorldUpdate
	{
		static void thunk(RE::MapCameraStates::World* a_this, RE::BSTSmartPointer<RE::TESCameraState>& a_next)
		{
			MapTransition::Get().OnMapCameraPreUpdate(a_this);
			func(a_this, a_next);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct MapWorldGetTranslation
	{
		static void thunk(RE::MapCameraStates::World* a_this, RE::NiPoint3& a_out)
		{
			func(a_this, a_out);
			const float extra = MapTransition::Get().ExtraHeight();
			if (extra > 0.0f) {
				static bool fired = false;
				FiredOnce(fired, "MapCameraStates::World::GetTranslation (extra height)");
				a_out.z += extra;
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct MapCameraUpdate
	{
		static void thunk(RE::MapCamera* a_this)
		{
			func(a_this);
			static bool fired = false;
			FiredOnce(fired, "MapCamera::Update");
			MapTransition::Get().ApplyExtraHeight(a_this->cameraRoot.get());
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

	HookVfunc<MapWorldUpdate>(RE::VTABLE_MapCameraStates__World[0], kStateUpdate, "MapCameraStates::World::Update");
	HookVfunc<MapWorldGetTranslation>(RE::VTABLE_MapCameraStates__World[0], kStateGetTranslation, "MapCameraStates::World::GetTranslation");
	HookVfunc<MapCameraUpdate>(RE::VTABLE_MapCamera[0], kCameraUpdate, "MapCamera::Update");
}
