#include "Manager.h"

bool LightManager::ReadConfigs(bool a_reload)
{
	REX::INFO("{:*^50}", a_reload ? "RELOAD" : "CONFIG FILES");

	std::filesystem::path dir{ R"(Data\LightPlacer)" };

	if (std::error_code ec; !std::filesystem::exists(dir, ec)) {
		REX::INFO("Data\\LightPlacer folder not found ({})", ec.message());
		return false;
	}

	REX::FTimer timer;
	timer.Start();

	for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(dir)) {
		if (dirEntry.is_directory() || dirEntry.path().extension() != ".json"sv) {
			continue;
		}

		std::string path = dirEntry.path().string();
		std::string truncPath = path.substr(strlen("Data\\LightPlacer\\"));
		truncPath.erase(truncPath.size() - strlen(".json"));

		auto& config = configs[truncPath];

		REX::INFO("{} {}...", a_reload ? "Reloading" : "Reading", path);
		std::string buffer;
		auto        err = glz::read_file_json(config, path, buffer);
		if (err) {
			REX::ERROR("\terror:{}", glz::format_error(err, buffer));
		} else {
			REX::INFO("\t{} entries", config.size());
		}
	}

	timer.Stop();
	REX::INFO("Time taken: {}", timer.GetDurationString_ms());

	return !configs.empty();
}

void LightManager::OnDataLoad()
{
	if (configs.empty()) {
		return;
	}

	ProcessConfigs();

	RE::PlayerCharacter::GetSingleton()->AddEventSink<RE::BGSActorCellEvent>(GetSingleton());
	RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESWaitStopEvent>(GetSingleton());

	REX::INFO("{:*^50}", "RESULTS");

	const auto count_lights = [](const auto& map) {
		std::size_t total = 0;
		for (const auto& [key, entries] : map) {
			total += entries.size();
		}
		return total;
	};

	REX::INFO("Models : {} ({} lights)", gameModels.size(), count_lights(gameModels));

	for (auto& [model, data] : gameModels) {
		REX::INFO("\t{}: {} lights", model, data.size());
	}

	REX::INFO("FormIDs : {} ({} lights)", gameFormIDs.size(), count_lights(gameFormIDs));

	for (auto& [model, data] : gameFormIDs) {
		REX::INFO("\t{:X}: {} lights", model, data.size());
	}
}

void LightManager::ReloadConfigs()
{
	if (!ReadConfigs(true)) {
		return;
	}

	gameModels.clear();
	gameFormIDs.clear();

	ProcessConfigs();
}

std::vector<RE::TESObjectREFRPtr> LightManager::GetLightAttachedRefs()
{
	std::vector<RE::TESObjectREFRPtr> refs;

	gameRefLights.cvisit_all([&](auto& map) {
		RE::TESObjectREFRPtr ref{};
		RE::LookupReferenceByHandle(map.first, ref);
		if (ref) {
			refs.push_back(ref);
		}
	});

	gameHazardLights.cvisit_all([&](auto& map) {
		RE::TESObjectREFRPtr ref{};
		RE::LookupReferenceByHandle(map.first, ref);
		if (ref) {
			refs.push_back(ref);
		}
	});

	return refs;
}

void LightManager::AddLights(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_base, RE::NiAVObject* a_root)
{
	if (!a_ref || !a_root || !a_base) {
		return;
	}

	auto srcData = SourceData(SOURCE_TYPE::kRef, a_ref, a_root, a_base);
	if (!srcData.IsValid()) {
		return;
	}

	AttachLightsImpl(srcData, a_base->GetFormID());
}

void LightManager::ReattachLights(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_base)
{
	if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted() || !a_ref->GetParentCell() || !a_base) {
		return;
	}

	auto handle = a_ref->CreateRefHandle().native_handle();

	gameRefLights.visit(handle, [&](auto& map) {
		map.second.ReattachLights(a_ref);
	});
}

void LightManager::UpdateReferenceEffectLights(RE::ReferenceEffect* a_effect)
{
	gameReferenceEffectLights.visit(a_effect->effectID, [&](auto& map) {
		const auto ref = a_effect->target.get();
		if (!ref) {
			return;
		}

		auto& placedLights = map.second;

		PlacedLights::UpdateParams params;
		params.ref = ref.get();
		params.pcPos = RE::PlayerCharacter::GetSingleton()->GetPosition();
		params.delta = RE::BSTimer::GetSingleton()->delta;
		params.dimFactor = placedLights.GetDimFactor(a_effect->finished, a_effect->age, a_effect->lifetime);

		map.second.UpdateLightsAndRef(params);
	});
}

void LightManager::UpdateHazardLights(RE::Hazard* a_hazard)
{
	auto handle = a_hazard->CreateRefHandle().native_handle();

	gameHazardLights.visit(handle, [&](auto& map) {
		auto& placedLights = map.second;

		PlacedLights::UpdateParams params;
		params.ref = a_hazard;
		params.pcPos = RE::PlayerCharacter::GetSingleton()->GetPosition();
		params.delta = RE::BSTimer::GetSingleton()->delta;
		params.dimFactor = placedLights.GetDimFactor(a_hazard->flags.any(RE::Hazard::Flags::kShuttingDown), a_hazard->age, a_hazard->lifetime);

		map.second.UpdateLightsAndRef(params);
	});
}

void LightManager::UpdateExplosionLights(RE::Explosion* a_explosion)
{
	auto handle = a_explosion->CreateRefHandle().native_handle();

	gameExplosionLights.visit(handle, [&](auto& map) {
		PlacedLights::UpdateParams params;
		params.ref = a_explosion;
		params.pcPos = RE::PlayerCharacter::GetSingleton()->GetPosition();
		params.delta = RE::BSTimer::GetSingleton()->delta;
		map.second.UpdateLightsAndRef(params);
	});
}

void LightManager::DetachLights(RE::TESObjectREFR* a_ref, bool a_clearData)
{
	auto handle = a_ref->CreateRefHandle().native_handle();

	if (a_ref->IsActor()) {
		gameActorWornLights.erase_if(handle, [&](auto& map) {
			map.second.visit_all([&](auto& nodeMap) {
				nodeMap.second.RemoveLights(a_clearData);
			});
			return a_clearData;
		});
		// a body torn down with a spell readied never runs the casting art's own detach
		if (a_clearData) {
			gameActorMagicLights.erase_if(handle, [&](auto& map) {
				map.second.visit_all([&](auto& srcMap) {
					srcMap.second.RemoveLights(true);
				});
				return true;
			});
		}
	} else {
		gameRefLights.erase_if(handle, [&](auto& map) {
			map.second.RemoveLights(a_clearData);
			return a_clearData;
		});
	}

	if (a_clearData) {
		lightsToBeUpdated.Remove(handle);
	}
}

void LightManager::DetachHazardLights(RE::Hazard* a_hazard)
{
	auto handle = a_hazard->CreateRefHandle().native_handle();

	gameHazardLights.erase_if(handle, [&](auto& map) {
		map.second.RemoveLights(true);
		return true;
	});
}

void LightManager::DetachExplosionLights(RE::Explosion* a_explosion)
{
	auto handle = a_explosion->CreateRefHandle().native_handle();

	gameExplosionLights.erase_if(handle, [&](auto& map) {
		map.second.RemoveLights(true);
		return true;
	});
}

void LightManager::AddWornLights(RE::TESObjectREFR* a_ref, const RE::BSTSmartPointer<RE::BipedAnim>& a_bipedAnim, std::int32_t a_slot, RE::NiAVObject* a_root)
{
	if (!a_ref || !a_root || a_slot == -1) {
		return;
	}

	auto bipedAnim = a_bipedAnim;
	if (!bipedAnim) {
		bipedAnim = a_ref->GetBiped();
	}
	if (!bipedAnim || a_ref->IsPlayerRef() && bipedAnim == a_ref->GetBiped(true)) {
		return;
	}

	const auto& bipObject = bipedAnim->objects[a_slot];
	if (!bipObject.item || bipObject.item->Is(RE::FormType::Light)) {
		return;
	}

	auto srcData = SourceData(SOURCE_TYPE::kActorWorn, a_ref, a_root, bipObject);
	if (!srcData.IsValid()) {
		return;
	}

	AttachLightsImpl(srcData, bipObject.item->GetFormID());
}

void LightManager::ReattachWornLights(const RE::ActorHandle& a_handle) const
{
	auto handle = a_handle.native_handle();

	gameActorWornLights.cvisit(handle, [&](auto& map) {
		map.second.cvisit_all([&](auto& nodeMap) {
			nodeMap.second.ReattachLights();
		});
	});
}

void LightManager::DetachWornLights(const RE::ActorHandle& a_handle, RE::NiAVObject* a_root)
{
	if (!a_root) {
		return;
	}

	const auto handle = a_handle.native_handle();

	gameActorWornLights.visit(handle, [&](auto& map) {
		map.second.erase_if(a_root->name.c_str(), [&](auto& nodeMap) {
			nodeMap.second.RemoveLights(true);
			return true;
		});
	});
}

void LightManager::AddReferenceEffectLights(RE::ReferenceEffect* a_effect, RE::FormID a_effectFormID)
{
	if (!a_effect || a_effectFormID == 0) {
		return;
	}

	const auto ref = a_effect->target.get();
	if (!ref) {
		return;
	}

	auto root = RE::GetReferenceAttachRoot(a_effect);
	if (!root) {
		return;
	}

	if (ref->IsPlayerRef() && !RE::PlayerCharacter::GetSingleton()->Is3rdPersonVisible()) {
		if (const auto thirdPersonRoot = ref->Get3D(false) ? ref->Get3D(false)->GetObjectByName(root->name) : nullptr) {
			root = thirdPersonRoot;
		}
	}

	const auto base = RE::GetReferenceEffectBase(ref, a_effect);
	if (!base) {
		return;
	}

	if (auto invMgr = RE::Inventory3DManager::GetSingleton(); invMgr && invMgr->tempRef == ref.get()) {
		return;
	}

	auto srcData = SourceData(SOURCE_TYPE::kReferenceEffect, ref.get(), root, base);
	if (!srcData.IsValid()) {
		return;
	}
	srcData.miscID = a_effect->effectID;

	AttachLightsImpl(srcData, a_effectFormID);
}

void LightManager::ReattachReferenceEffectLights(RE::ReferenceEffect* a_effect)
{
	const auto found = gameReferenceEffectLights.cvisit(a_effect->effectID, [&](auto& map) {
		map.second.ReattachLights();
	});

	// weapon enchantments init before the weapon is attached, so add their lights once they resume on the drawn weapon
	if (found == 0 && skyrim_cast<RE::WeaponEnchantmentController*>(a_effect->controller)) {
		if (const auto shaderEffect = a_effect->As<RE::ShaderReferenceEffect>(); shaderEffect && shaderEffect->effectData) {
			AddReferenceEffectLights(a_effect, shaderEffect->effectData->GetFormID());
		}
	}
}

void LightManager::DetachReferenceEffectLights(RE::ReferenceEffect* a_effect, bool a_clearData)
{
	gameReferenceEffectLights.erase_if(a_effect->effectID, [&](auto& map) {
		map.second.RemoveLights(a_clearData);
		return a_clearData;
	});
}

void LightManager::AddCastingLights(RE::ActorMagicCaster* a_actorMagicCaster)
{
	const auto& root = RE::GetCastingArtNode(a_actorMagicCaster);
	const auto  ref = a_actorMagicCaster->GetCasterAsActor();
	const auto  art = RE::GetCastingArt(a_actorMagicCaster);
	if (!ref) {
		return;
	}

	// a hand holds one casting art at a time, so lights left from a previous art are removed before attaching
	const auto castingSrc = std::to_underlying(a_actorMagicCaster->castingSource);
	gameActorMagicLights.visit(ref->CreateRefHandle().native_handle(), [&](auto& map) {
		map.second.erase_if(castingSrc, [&](auto& srcMap) {
			srcMap.second.RemoveLights(true);
			return true;
		});
	});

	if (!root || !art) {
		return;
	}

	auto srcData = SourceData(SOURCE_TYPE::kActorMagic, ref, root, ref->GetActorBase(), art->GetAsModelTextureSwap());
	if (!srcData.IsValid()) {
		return;
	}
	srcData.miscID = castingSrc;

	AttachLightsImpl(srcData, art->GetFormID());
}

void LightManager::ReattachCastingLights(const RE::ActorHandle& a_handle) const
{
	auto handle = a_handle.native_handle();

	gameActorMagicLights.cvisit(handle, [&](auto& map) {
		map.second.cvisit_all([&](auto& srcMap) {
			srcMap.second.ReattachLights();
		});
	});
}

void LightManager::UpdateCastingLights(RE::ActorMagicCaster* a_actorMagicCaster, float a_delta)
{
	if (a_actorMagicCaster->flags.none(RE::ActorMagicCaster::Flags::kCastingArtAttached)) {
		return;
	}

	const auto& root = RE::GetCastingArtNode(a_actorMagicCaster);
	if (!root) {
		return;
	}

	auto actor = a_actorMagicCaster->GetCasterAsActor();
	if (!actor) {
		return;
	}

	auto handle = actor->CreateRefHandle().native_handle();
	auto castingSrc = std::to_underlying(a_actorMagicCaster->castingSource);

	gameActorMagicLights.visit(handle, [&](auto& map) {
		PlacedLights::UpdateParams params;
		params.ref = actor;
		params.pcPos = RE::PlayerCharacter::GetSingleton()->GetPosition();
		params.delta = a_delta;

		map.second.visit(castingSrc, [&](auto& placedLights) {
			placedLights.second.UpdateLightsAndRef(params);
		});
	});
}

void LightManager::DetachCastingLights(RE::ActorMagicCaster* a_actorMagicCaster)
{
	// the casting art may already be gone when it is detached, and the lights are keyed by actor and hand alone
	const auto ref = a_actorMagicCaster->GetCasterAsActor();
	if (!ref) {
		return;
	}

	auto handle = ref->CreateRefHandle().native_handle();
	auto castingSrc = static_cast<std::uint32_t>(a_actorMagicCaster->castingSource);

	gameActorMagicLights.visit(handle, [&](auto& map) {
		map.second.visit(castingSrc, [&](auto& srcMap) {
			srcMap.second.RemoveLights(true);
		});
		map.second.erase(castingSrc);
	});
}

void LightManager::UpdateLights(const RE::TESObjectCELL* a_cell)
{
	const auto cellFormID = a_cell->GetFormID();
	const auto refrsToUpdate = lightsToBeUpdated.GetRefs(cellFormID);

	if (refrsToUpdate.empty()) {
		return;
	}

	PlacedLights::UpdateParams params;
	params.pcPos = RE::PlayerCharacter::GetSingleton()->GetPosition();
	params.delta = RE::BSTimer::GetSingleton()->delta;

	ForEachValidQueuedRef(refrsToUpdate, cellFormID, [&](const auto& handle, const auto& ref) {
		params.ref = ref;
		ForEachLightMutable(ref, handle, [&](const auto& a_nodeName, auto& placedLight) {
			params.nodeName = a_nodeName;
			placedLight.UpdateLightsAndRef(params);
			return true;
		});
	});
}

void LightManager::UpdateEmittance(RE::TESObjectCELL* a_cell)
{
	const auto cellFormID = a_cell->GetFormID();
	const auto handlesToUpdate = lightsToBeUpdated.GetEmittanceRefs(cellFormID);

	if (handlesToUpdate.empty()) {
		return;
	}

	ForEachValidQueuedRef(handlesToUpdate, cellFormID, [&](const auto& handle, const auto&) {
		gameRefLights.cvisit(handle, [&](const auto& entry) {
			entry.second.UpdateEmittance(a_cell);
		});
	});
}

void LightManager::UpdateParentCell(RE::TESObjectREFR* a_ref, const RE::TESObjectCELL* a_oldCell, const RE::TESObjectCELL* a_newCell)
{
	if (a_oldCell == a_newCell) {
		return;
	}

	if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted()) {
		return;
	}

	const auto handle = a_ref->CreateRefHandle().native_handle();

	if (lightsToBeUpdated.Move(handle, LightsToUpdate::GetCellID(a_newCell)) == LightsToUpdate::MoveResult::kNotMovable) {
		lightsToBeUpdated.Remove(handle, LightsToUpdate::GetCellID(a_oldCell));
	}
}

void LightManager::ProcessConfigs()
{
	REX::INFO("{:*^50}", "PROCESSING");

	REX::FTimer timer;
	timer.Start();

	constexpr auto make_shared_lights = [](Config::LightEntries& a_lights) {
		Config::LightEntryGroup vec;
		vec.reserve(a_lights.size());
		for (auto& light : a_lights) {
			vec.emplace_back(std::make_shared<const Config::LightEntry>(std::move(light)));
		}
		a_lights.clear();
		return vec;
	};

	std::vector<Config::EquivalentSet> equivalentSets;

	for (auto& [path, config] : configs) {
		const auto sharedPath = std::make_shared<const std::string>(path);

		for (auto& multiData : config) {
			std::visit(overload{
						   [&](Config::MultiModelSet& models) {
							   PostProcess(models.lights, sharedPath);
							   if (models.lights.empty()) {
								   return;
							   };
							   const auto shared = make_shared_lights(models.lights);
							   for (auto& str : models.models) {
								   gameModels[str].append_range(shared);
							   }
						   },
						   [&](Config::MultiFormIDSet& formIDs) {
							   PostProcess(formIDs.lights, sharedPath);
							   if (formIDs.lights.empty()) {
								   return;
							   };
							   const auto shared = make_shared_lights(formIDs.lights);
							   for (auto& rawID : formIDs.formIDs) {
								   if (auto formID = RE::GetFormID(rawID); formID != 0) {
									   gameFormIDs[formID].append_range(shared);
								   }
							   }
						   },
						   [&](const Config::MultiAddonSet&) {
						   },
						   [&](Config::EquivalentSet& equivalentSet) {
							   equivalentSets.push_back(std::move(equivalentSet));
						   } },
				multiData);
		}
	}

	ProcessEquivalents(equivalentSets);

	timer.Stop();
	REX::INFO("Processing time taken: {}", timer.GetDurationString_ms());
	configs.clear();
}

void LightManager::ProcessEquivalents(const std::vector<Config::EquivalentSet>& a_equivalentSets)
{
	if (a_equivalentSets.empty()) {
		return;
	}

	constexpr auto is_model = [](std::string_view a_str) {
		return a_str.size() > 4 && REX::STR::IEQUALS(a_str.substr(a_str.size() - 4), ".nif"sv);
	};

	// every original is read before any equivalent is written, so an original passes on only the lights written for it, whatever the file order
	std::vector<std::pair<std::string, Config::LightEntryGroup>> modelLights;
	std::vector<std::pair<RE::FormID, Config::LightEntryGroup>>  formIDLights;

	for (const auto& [original, equivalents] : a_equivalentSets) {
		const bool                     originalIsModel = is_model(original);
		const Config::LightEntryGroup* lights = nullptr;
		if (originalIsModel) {
			if (const auto it = gameModels.find(original); it != gameModels.end()) {
				lights = &it->second;
			}
		} else if (const auto formID = RE::GetFormID(original); formID != 0) {
			if (const auto it = gameFormIDs.find(formID); it != gameFormIDs.end()) {
				lights = &it->second;
			}
		}
		if (!lights) {
			REX::INFO("\tequivalents of {} skipped: it is not loaded or no lights are written for it", original);
			continue;
		}
		for (const auto& equivalent : equivalents) {
			// a reference is looked up by its model and by its base formID, so one entry under both keys would attach twice
			if (is_model(equivalent) != originalIsModel) {
				REX::INFO("\t{} skipped: equivalents of a {} must be {}", equivalent, originalIsModel ? "model" : "formID", originalIsModel ? "models" : "formIDs");
			} else if (originalIsModel) {
				modelLights.emplace_back(equivalent, *lights);
			} else if (const auto formID = RE::GetFormID(equivalent); formID != 0) {
				formIDLights.emplace_back(formID, *lights);
			}
		}
	}

	// an entry already on the key is skipped, so a repeated pair or an equivalent naming its own original adds nothing twice
	constexpr auto add_lights = [](Config::LightEntryGroup& a_group, const Config::LightEntryGroup& a_lights) {
		bool added = false;
		for (const auto& light : a_lights) {
			if (!std::ranges::contains(a_group, light)) {
				a_group.push_back(light);
				added = true;
			}
		}
		return added;
	};

	StringSet           modelsGiven;
	FlatSet<RE::FormID> formIDsGiven;
	for (const auto& [model, lights] : modelLights) {
		if (add_lights(gameModels[model], lights)) {
			modelsGiven.emplace(model);
		}
	}
	for (const auto& [formID, lights] : formIDLights) {
		if (add_lights(gameFormIDs[formID], lights)) {
			formIDsGiven.emplace(formID);
		}
	}

	REX::INFO("Equivalents : {} models and {} formIDs given the lights of their original", modelsGiven.size(), formIDsGiven.size());
}

void LightManager::AttachLightsImpl(const SourceData& a_srcData, RE::FormID a_formID)
{
	SourceAttachData srcAttachData;

	std::vector<Config::PointPlacementPtr> collectedPoints;
	std::vector<Config::NodePlacementPtr>  collectedNodes;

	if (!a_srcData.modelPath.empty()) {
		if (const auto it = gameModels.find(a_srcData.modelPath); it != gameModels.end()) {
			if (srcAttachData.Initialize(a_srcData)) {
				for (const auto& entry : it->second) {
					CollectValidLights(srcAttachData, entry, collectedPoints, collectedNodes);
				}
			}
		}
	}

	if (a_formID != 0) {
		if (const auto it = gameFormIDs.find(a_formID); it != gameFormIDs.end()) {
			if (srcAttachData.Initialize(a_srcData)) {
				for (const auto& entry : it->second) {
					CollectValidLights(srcAttachData, entry, collectedPoints, collectedNodes);
				}
			}
		}
	}

	ProcessCollectedLights(srcAttachData, collectedPoints, collectedNodes);
}

void LightManager::CollectValidLights(const SourceAttachData& a_srcData, const Config::LightEntryPtr& a_lightEntry, std::vector<Config::PointPlacementPtr>& a_collectedPoints, std::vector<Config::NodePlacementPtr>& a_collectedNodes)
{
	std::visit(overload{
				   [&](const Config::PointEntry& pointEntry) {
					   if (!pointEntry.filter.IsInvalid(a_srcData)) {
						   a_collectedPoints.emplace_back(a_lightEntry, &pointEntry.data);
					   }
				   },
				   [&](const Config::NodeEntry& nodeEntry) {
					   if (!nodeEntry.filter.IsInvalid(a_srcData)) {
						   a_collectedNodes.emplace_back(a_lightEntry, &nodeEntry.data);
					   }
				   } },
		*a_lightEntry);
}

void LightManager::ProcessCollectedLights(const SourceAttachData& a_srcAttachData, const std::vector<Config::PointPlacementPtr>& a_collectedPoints, const std::vector<Config::NodePlacementPtr>& a_collectedNodes)
{
	if (a_collectedPoints.empty() && a_collectedNodes.empty()) {
		return;
	}

	if (!a_srcAttachData.root || !a_srcAttachData.attachNode) {
		return;
	}

	std::uint32_t                           LP_INDEX = 0;
	StringMap<std::vector<RE::NiAVObject*>> foundNodes;

	if (!a_collectedNodes.empty()) {
		StringSet nodeNames;
		for (const auto& group : a_collectedNodes) {
			for (const auto& name : group->attacher) {
				nodeNames.emplace(name);
			}
		}
		if (!nodeNames.empty()) {
			RE::BSVisit::TraverseScenegraphObjects(a_srcAttachData.attachNode, [&](RE::NiAVObject* a_obj) {
				if (a_obj && nodeNames.contains(a_obj->name.c_str())) {
					foundNodes[a_obj->name.c_str()].push_back(a_obj);
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}
	}

	// a harvestable plant's switch picks its picked / unpicked look; only there does a point light follow the switch
	const bool followSwitch = [&] {
		const auto base = a_srcAttachData.type == SOURCE_TYPE::kRef && a_srcAttachData.ref ? a_srcAttachData.ref->GetBaseObject() : nullptr;
		if (const auto flora = base ? base->As<RE::TESFlora>() : nullptr) {
			return flora->produceItem != nullptr;
		}
		if (const auto tree = base ? base->As<RE::TESObjectTREE>() : nullptr) {
			return tree->produceItem != nullptr;
		}
		return false;
	}();

	auto processLightGroup = [&](auto& groups) {
		for (const auto& group : groups) {
			const auto& [entries, lightDef, path] = *group;

			const LIGH::LightDefinitionPtr lightDefPtr{ group, std::addressof(lightDef) };

			if constexpr (std::is_same_v<std::decay_t<decltype(groups)>, std::vector<Config::PointPlacementPtr>>) {
				for (const auto& [i, point] : std::views::enumerate(entries)) {
					if (auto node = lightDef.GetOrCreateNode(a_srcAttachData.attachNode, point, *path, LP_INDEX, followSwitch)) {
						AttachLight(lightDefPtr, a_srcAttachData, node, *path, LP_INDEX, RE::IsUnderInactiveSwitchNode(node, a_srcAttachData.attachNode));
					}
					++LP_INDEX;
				}
			} else {
				std::vector<RE::NiAVObject*> nodeVec;
				for (const auto& name : entries) {
					if (auto it = foundNodes.find(name); it != foundNodes.end()) {
						nodeVec.insert(nodeVec.end(), it->second.begin(), it->second.end());
					}
				}
				for (const auto& [i, node] : std::views::enumerate(nodeVec)) {
					const bool switchNodeCulled = RE::IsUnderInactiveSwitchNode(node, a_srcAttachData.attachNode);
					if (auto lightNode = lightDef.GetOrCreateNode(a_srcAttachData.attachNode, node, *path, LP_INDEX)) {
						AttachLight(lightDefPtr, a_srcAttachData, lightNode, *path, LP_INDEX, switchNodeCulled);
					}
					++LP_INDEX;
				}
			}
		}
	};

	processLightGroup(a_collectedPoints);
	processLightGroup(a_collectedNodes);
}

void LightManager::AttachLight(const LIGH::LightDefinitionPtr& a_lightDef, const SourceAttachData& a_srcData, RE::NiNode* a_node, const std::string& path, std::uint32_t a_index, bool a_switchNodeCulled)
{
	if (!a_node) {
		return;
	}

	const auto name = a_lightDef->GetLightName(a_srcData, path, a_index);
	const auto ref = a_srcData.ref;
	const auto scale = a_srcData.scale;

	auto lightInstance = a_lightDef->data.GenLight(ref.get(), a_node, name, scale);
	if (!lightInstance.bsLight || !lightInstance.niLight) {
		return;
	}

	if (a_switchNodeCulled) {
		lightInstance.CullLight(true, LIGHT_CULL_FLAGS::Game);
	}

	auto handle = a_srcData.handle;
	auto cellFormID = a_srcData.filterIDs[0];

	switch (a_srcData.type) {
	case SOURCE_TYPE::kRef:
		{
			if (ref->Is(RE::FormType::PlacedHazard)) {
				EmplaceLightImpl(gameHazardLights, handle, a_lightDef, lightInstance, ref);
			} else if (ref->AsExplosion()) {
				EmplaceLightImpl(gameExplosionLights, handle, a_lightDef, lightInstance, ref);
			} else {
				EmplaceLightImpl(gameRefLights, handle, a_lightDef, lightInstance, ref);
				lightsToBeUpdated.Add(handle, cellFormID, a_lightDef->RequireUpdates(), a_lightDef->GetEmittanceForm(ref), ref->CanBeMoved());
			}
		}
		break;
	case SOURCE_TYPE::kActorWorn:
		{
			auto updateFunc = [&](auto& map) {
				EmplaceLightImpl(map.second, a_srcData.nodeName, a_lightDef, lightInstance, ref);
			};

			gameActorWornLights.try_emplace_and_visit(handle, updateFunc, updateFunc);
			lightsToBeUpdated.Add(handle, cellFormID, a_lightDef->RequireUpdates(), false, true);
		}
		break;
	case SOURCE_TYPE::kActorMagic:
		{
			auto updateFunc = [&](auto& map) {
				EmplaceLightImpl(map.second, a_srcData.miscID, a_lightDef, lightInstance, ref);
			};

			gameActorMagicLights.try_emplace_and_visit(handle, updateFunc, updateFunc);
		}
		break;
	case SOURCE_TYPE::kReferenceEffect:
		EmplaceLightImpl(gameReferenceEffectLights, a_srcData.miscID, a_lightDef, lightInstance, ref);
		break;
	default:
		break;
	}
}

RE::BSEventNotifyControl LightManager::ProcessEvent(const RE::BGSActorCellEvent* a_event, RE::BSTEventSource<RE::BGSActorCellEvent>*)
{
	if (!a_event || a_event->flags == RE::BGSActorCellEvent::CellFlag::kLeave) {
		return RE::BSEventNotifyControl::kContinue;
	}

	const auto cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(a_event->cellID);
	if (!cell) {
		return RE::BSEventNotifyControl::kContinue;
	}

	const bool currentCellIsInterior = cell->IsInteriorCell();
	if (lastCellWasInterior != currentCellIsInterior) {
		ForEachValidLight([&](const auto& ref, const auto& nodeName, auto& placedLights) {
			placedLights.UpdateConditions(ref, nodeName, ConditionUpdateFlags::CellTransition);
		});
	}
	lastCellWasInterior = currentCellIsInterior;

	ForEachFXLight([&](auto& placedLights) {
		placedLights.ReattachLights();
	});

	return RE::BSEventNotifyControl::kContinue;
}

RE::BSEventNotifyControl LightManager::ProcessEvent(const RE::TESWaitStopEvent* a_event, RE::BSTEventSource<RE::TESWaitStopEvent>*)
{
	if (a_event) {
		ForEachValidLight([&](const auto& ref, const auto& nodeName, auto& placedLights) {
			placedLights.UpdateConditions(ref, nodeName, ConditionUpdateFlags::Waiting);
		});
	}

	return RE::BSEventNotifyControl::kContinue;
}
