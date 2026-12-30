#pragma once

#include "ConfigData.h"
#include "LightData.h"
#include "LightsToUpdate.h"
#include "PlacedLights.h"
#include "SourceData.h"

class LightManager :
	public REX::TSingleton<LightManager>,
	public RE::BSTEventSink<RE::BGSActorCellEvent>,
	public RE::BSTEventSink<RE::TESWaitStopEvent>
{
public:
	bool ReadConfigs(bool a_reload = false);
	void OnDataLoad();
	void ReloadConfigs();

	std::vector<RE::TESObjectREFRPtr> GetLightAttachedRefs();

	RE::NiPointer<RE::NiAVObject> HoldCachedModel(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_base) const;

	void AddLights(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_base, RE::NiAVObject* a_root);
	void ReattachLights(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_base);
	void UpdateReferenceEffectLights(RE::ReferenceEffect* a_effect);
	void UpdateHazardLights(RE::Hazard* a_hazard);
	void UpdateExplosionLights(RE::Explosion* a_explosion);
	void DetachLights(RE::TESObjectREFR* a_ref, bool a_clearData);
	void DetachHazardLights(RE::Hazard* a_hazard);
	void DetachExplosionLights(RE::Explosion* a_explosion);

	void AddWornLights(RE::TESObjectREFR* a_ref, const RE::BSTSmartPointer<RE::BipedAnim>& a_bipedAnim, std::int32_t a_slot, RE::NiAVObject* a_root);
	void ReattachWornLights(const RE::ActorHandle& a_handle) const;
	void DetachWornLights(const RE::ActorHandle& a_handle, RE::NiAVObject* a_root);

	void AddReferenceEffectLights(RE::ReferenceEffect* a_effect, RE::FormID a_effectFormID);
	void ReattachReferenceEffectLights(RE::ReferenceEffect* a_effect);
	void DetachReferenceEffectLights(RE::ReferenceEffect* a_effect, bool a_clearData);

	void AddCastingLights(RE::ActorMagicCaster* a_actorMagicCaster);
	void ReattachCastingLights(const RE::ActorHandle& a_handle) const;
	void UpdateCastingLights(RE::ActorMagicCaster* a_actorMagicCaster, float a_delta);
	void DetachCastingLights(RE::ActorMagicCaster* a_actorMagicCaster);

	void UpdateLights(const RE::TESObjectCELL* a_cell);
	void UpdateEmittance(RE::TESObjectCELL* a_cell);
	void UpdateParentCell(RE::TESObjectREFR* a_ref, const RE::TESObjectCELL* a_oldCell, const RE::TESObjectCELL* a_newCell);

	template <class F>
	void ForAllLights(F&& func)
	{
		gameRefLights.cvisit_all([&](auto& map) {
			func(map.second);
		});
		gameHazardLights.cvisit_all([&](auto& map) {
			func(map.second);
		});
		gameExplosionLights.cvisit_all([&](auto& map) {
			func(map.second);
		});
		gameActorWornLights.cvisit_all([&](auto& map) {
			map.second.cvisit_all([&](auto& nodeMap) {
				func(nodeMap.second);
			});
		});
		gameActorMagicLights.cvisit_all([&](auto& map) {
			map.second.cvisit_all([&](auto& srcMap) {
				func(srcMap.second);
			});
		});
		gameReferenceEffectLights.cvisit_all([&](auto& map) {
			func(map.second);
		});
	}

	template <class F>
	void ForEachLight(RE::TESObjectREFR* a_ref, RE::RefHandle a_handle, F&& func)
	{
		if (a_ref->IsActor()) {
			gameActorWornLights.cvisit(a_handle, [&](auto& map) {
				map.second.cvisit_while([&](auto& nodeMap) {
					return func(nodeMap.first, nodeMap.second);
				});
			});
		} else {
			gameRefLights.cvisit(a_handle, [&](auto& map) {
				return func(""sv, map.second);
			});
		}
	}

	template <class F>
	void ForEachLightMutable(RE::TESObjectREFR* a_ref, RE::RefHandle a_handle, F&& func)
	{
		if (a_ref->IsActor()) {
			gameActorWornLights.visit(a_handle, [&](auto& map) {
				map.second.visit_while([&](auto& nodeMap) {
					return func(nodeMap.first, nodeMap.second);
				});
			});
		} else {
			gameRefLights.visit(a_handle, [&](auto& map) {
				return func(""sv, map.second);
			});
		}
	}

	template <class F>
	void ForEachValidLight(F&& func)
	{
		gameRefLights.visit_all([&](auto& map) {
			RE::TESObjectREFRPtr ref{};
			RE::LookupReferenceByHandle(map.first, ref);
			if (ref) {
				func(ref.get(), ""sv, map.second);
			}
		});

		gameActorWornLights.visit_all([&](auto& map) {
			RE::TESObjectREFRPtr ref{};
			RE::LookupReferenceByHandle(map.first, ref);
			if (ref) {
				map.second.visit_all([&](auto& nodeMap) {
					func(ref.get(), nodeMap.first, nodeMap.second);
				});
			}
		});
	}

	template <class F>
	void ForEachFXLight(F&& func)
	{
		gameReferenceEffectLights.cvisit_all([&](auto& map) {
			func(map.second);
		});
	}

private:
	template <class F>
	void ForEachValidQueuedRef(const std::vector<RE::RefHandle>& a_handles, RE::FormID a_cellFormID, F&& a_func)
	{
		for (const auto handle : a_handles) {
			RE::TESObjectREFRPtr ref;
			if (!RE::LookupReferenceByHandle(handle, ref) || !ref) {
				lightsToBeUpdated.Remove(handle, a_cellFormID);
				continue;
			}
			a_func(handle, ref.get());
		}
	}

	void ProcessConfigs();

	void AttachLightsImpl(const SourceData& a_srcData, RE::FormID a_formID = 0);
	void CollectValidLights(const SourceAttachData& a_srcData, const Config::LightEntryPtr& a_lightEntry, std::vector<Config::PointPlacementPtr>& a_collectedPoints, std::vector<Config::NodePlacementPtr>& a_collectedNodes);
	void ProcessCollectedLights(const SourceAttachData& a_srcData, const std::vector<Config::PointPlacementPtr>& a_collectedPoints, const std::vector<Config::NodePlacementPtr>& a_collectedNodes);

	void AttachLight(const LIGH::LightDefinitionPtr& a_lightDef, const SourceAttachData& a_srcData, RE::NiNode* a_node, const std::string& path, std::uint32_t a_index = 0, bool a_switchNodeCulled = false);

	RE::BSEventNotifyControl ProcessEvent(const RE::BGSActorCellEvent* a_event, RE::BSTEventSource<RE::BGSActorCellEvent>*) override;
	RE::BSEventNotifyControl ProcessEvent(const RE::TESWaitStopEvent* a_event, RE::BSTEventSource<RE::TESWaitStopEvent>*) override;

	template <class Map, class Key>
	static void EmplaceLightImpl(Map& a_map, const Key& a_key, const LIGH::LightDefinitionPtr& a_lightDef, const LightInstance& a_lightInstance, const RE::TESObjectREFRPtr& a_ref)
	{
		const auto emplace = [&](auto& container) {
			container.second.emplace_back(a_lightDef, a_lightInstance, a_ref);
		};
		a_map.try_emplace_and_visit(a_key, emplace, emplace);
	}

	// members
	FlatMap<std::string, std::vector<Config::Format>> configs;  // [path, configs]
	StringMap<Config::LightEntryGroup>                gameModels;
	FlatMap<RE::FormID, Config::LightEntryGroup>      gameFormIDs;

	ConcurrentMap<RE::RefHandle, PlacedLights>                               gameRefLights;
	ConcurrentMap<RE::RefHandle, ConcurrentStringMap<PlacedLights>>          gameActorWornLights;        // nodeName (armor node on attach isn't same ptr on detach)
	ConcurrentMap<RE::RefHandle, ConcurrentMap<std::uint32_t, PlacedLights>> gameActorMagicLights;       // magicNodeName
	ConcurrentMap<std::uint32_t, PlacedLights>                               gameReferenceEffectLights;  // effectID
	ConcurrentMap<RE::RefHandle, PlacedLights>                               gameHazardLights;
	ConcurrentMap<RE::RefHandle, PlacedLights>                               gameExplosionLights;

	LightsToUpdate      lightsToBeUpdated;
	std::optional<bool> lastCellWasInterior;
};
