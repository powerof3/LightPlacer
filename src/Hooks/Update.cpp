#include "Update.h"

#include "LightData.h"

namespace Hooks::Update
{
	// update flickering
	struct UpdateActivateParents
	{
		static void thunk(RE::TESObjectCELL* a_cell)
		{
			func(a_cell);

			if (a_cell && a_cell->loadedData) {
				LightManager::GetSingleton()->UpdateLights(a_cell);
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(18458, 18889), 0x52 };  // TESObjectCELL::RunAnimations
			stl::write_thunk_call<UpdateActivateParents>(target.address());

			REX::INFO("Hooked TESObjectCELL::UpdateActivateParents");
		}
	};

	// update LP emittance after emittance source colors have been updated for vanilla lights
	// emittance not updated needs to be manually updated.
	struct UpdateManagedNodes
	{
		static void thunk(RE::TESObjectCELL* a_cell)
		{
			func(a_cell);

			if (a_cell && a_cell->loadedData) {
				LightManager::GetSingleton()->UpdateEmittance(a_cell);
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(18464, 18895) };
			stl::hook_function_prologue<UpdateManagedNodes, 5>(target.address());

			REX::INFO("Hooked TESObjectCELL::UpdateManagedNodes");
		}
	};

	struct Hazard__CheckInit3D
	{
		static bool thunk(RE::Hazard* a_hazard)
		{
			auto result = func(a_hazard);

			if (result && a_hazard && a_hazard->flags.none(RE::Hazard::Flags::kExpired)) {
				LightManager::GetSingleton()->UpdateHazardLights(a_hazard);
			}

			return result;
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(42791, 43959), OFFSET(0x11, 0x1F) };  // Hazard::Update
			stl::write_thunk_call<Hazard__CheckInit3D>(target.address());

			REX::INFO("Hooked Hazard::CheckInit3D");
		}
	};

	struct Explosion__CheckInit3D
	{
		static bool thunk(RE::Explosion* a_explosion)
		{
			auto result = func(a_explosion);

			if (result && a_explosion) {
				LightManager::GetSingleton()->UpdateExplosionLights(a_explosion);
			}

			return result;
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(42664, 43836), 0x11 };  // Explosion::Update
			stl::write_thunk_call<Explosion__CheckInit3D>(target.address());

			REX::INFO("Hooked Explosion::CheckInit3D");
		}
	};

	struct ActorMagicCaster__Update
	{
		static void thunk(RE::ActorMagicCaster* a_this, float a_delta)
		{
			LightManager::GetSingleton()->UpdateCastingLights(a_this, a_delta);

			func(a_this, a_delta);
		}
		static inline REL::Relocation<decltype(thunk)> func;
		static constexpr std::size_t                   idx{
#ifndef SKYRIMVR
			0x1D
#else
			0x1F
#endif
		};

		static void Install()
		{
			stl::write_vfunc<RE::ActorMagicCaster, ActorMagicCaster__Update>();
			REX::INFO("Hooked ActorMagicCaster::Update"sv);
		}
	};

	struct NiSwitchNode_UpdateDownwardsPass
	{
		static void thunk(RE::NiSwitchNode* a_this, RE::NiUpdateData& a_data, std::uint32_t a_arg2)
		{
			// game function doesn't hardcode 2 children

			auto switch_idx = a_this->index;
			for (std::uint16_t i = 0; i < a_this->children.size(); ++i) {
				if (const auto node = a_this->children[i].get()) {
					const bool hide = static_cast<std::int32_t>(i) != switch_idx;
					RE::BSVisit::TraverseScenegraphLights(node, [hide](RE::NiPointLight* a_light) {
						// only our lights keep cull flags in ambient.red; another light's ambient is its real color, so it is only hidden
						if (std::string_view(a_light->name.c_str()).starts_with(LightData::LP_LIGHT)) {
							LightData::CullLight(a_light, nullptr, hide, LIGHT_CULL_FLAGS::Game);
						} else {
							a_light->SetAppCulled(hide);
						}
						return RE::BSVisit::BSVisitControl::kContinue;
					});
				}
			}

			func(a_this, a_data, a_arg2);
		}
		static inline REL::Relocation<decltype(thunk)> func;
		static constexpr std::size_t                   idx{
#ifndef SKYRIMVR
			0x2C
#else
			0x2D
#endif
		};

		static void Install()
		{
			stl::write_vfunc<RE::NiSwitchNode, NiSwitchNode_UpdateDownwardsPass>();
			REX::INFO("Hooked NiSwitchNode::UpdateDownwardsPass");
		}
	};

	void Install()
	{
		UpdateActivateParents::Install();
		UpdateManagedNodes::Install();
		ReferenceEffect::UpdatePosition<RE::ShaderReferenceEffect>::Install();
		ReferenceEffect::UpdatePosition<RE::ModelReferenceEffect>::Install();
		Hazard__CheckInit3D::Install();
		Explosion__CheckInit3D::Install();
		ActorMagicCaster__Update::Install();
		NiSwitchNode_UpdateDownwardsPass::Install();

		TESObjectREFR::SetParentCell<RE::TESObjectREFR>::Install();
		TESObjectREFR::SetParentCell<RE::Character>::Install();
		TESObjectREFR::SetParentCell<RE::PlayerCharacter>::Install();
	}
}
