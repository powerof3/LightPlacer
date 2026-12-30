#pragma once

#include "LightControllers.h"
#include "SourceData.h"

enum class LIGHT_FLAGS
{
	// CS light flags
	None = 0,
	PortalStrict = (1 << 0),
	Shadow = (1 << 1),
	Simple = (1 << 2),

	// CS ISL flags
	Initialised = (1 << 8),
	Disabled = (1 << 9),
	InverseSquare = (1 << 10),

	// CS LL flag
	Linear = (1 << 11),

	// Light Bleed Fix flag
	LightBleedFix = (1 << 16),

	// LP flags
	CenterOnBounds = (1 << 17),
	UpdateOnWaiting = (1 << 18),
	UpdateOnCellTransition = (1 << 19),
	NeedsUpdate = UpdateOnWaiting | UpdateOnCellTransition,

	SyncAddonNodes = (1 << 20),
	IgnoreScale = (1 << 21),
	RandomAnimStart = (1 << 22),
	NoExternalEmittance = (1 << 23)

	// LIGHT_CULL_FLAGS 24 - 31
};

enum class LIGHT_CULL_FLAGS
{
	None = 0,
	Conditions = (1 << 0),
	Game = (1 << 1),
	Script = (1 << 2)
};

enum class TES_LIGHT_FLAGS_EXT
{
	kInverseSquare = 1 << 14,
	kLinear = 1 << 15,
	kLightBleedFix = 1 << 16
};

struct LightInstance
{
	LightInstance() = default;
	LightInstance(RE::BSLight* a_bsLight, RE::NiPointLight* a_niLight, RE::NiAVObject* a_debugMarker) :
		bsLight(a_bsLight),
		niLight(a_niLight),
		debugMarker(a_debugMarker)
	{}

	LightInstance& operator=(const LightInstance& rhs) = default;

	bool operator==(const LightInstance& rhs) const
	{
		if (!niLight || !rhs.niLight) {
			return false;
		}
		return niLight->name == rhs.niLight->name;
	}

	const RE::NiPointer<RE::NiPointLight>& GetLight() const;

	void        CullLight(bool a_hide, LIGHT_CULL_FLAGS a_flags) const;
	static bool IsDimming(float a_dimmer) { return a_dimmer < 1.0f; }
	void        DimLight(float a_dimmer) const;
	void        ReattachLight() const;
	void        RemoveLight(bool a_clearData) const;
	void        ShowDebugMarker() const;
	void        HideDebugMarker() const;

	// members
	RE::NiPointer<RE::BSLight>      bsLight{};
	RE::NiPointer<RE::NiPointLight> niLight{};
	RE::NiPointer<RE::NiAVObject>   debugMarker{};
};

struct LightData
{
	bool                                     GetCastsShadows() const;
	RE::NiColor                              GetDiffuse() const;
	float                                    GetRadius() const;
	float                                    GetFade() const;
	float                                    GetScaledRadius(float a_scale) const;
	float                                    GetScaledFade(float a_scale) const;
	float                                    GetScaledValue(float a_value, float a_scale) const;
	float                                    GetFOV() const;
	LIGHT_FLAGS                              GetLightFlags() const;
	bool                                     GetInverseSquare() const;
	bool                                     GetLinear() const;
	bool                                     GetLightBleedFix() const;
	float                                    GetCutoff() const;
	float                                    GetSize() const;
	float                                    GetScaledSize(float a_scale) const;
	std::vector<float>                       GetScaledAreaLight(float a_scale) const;
	float                                    GetFalloff() const;
	float                                    GetNearDistance() const;
	std::string                              GetNodeName(const RE::NiPoint3& a_point, const std::string& path, std::uint32_t a_index) const;
	std::string                              GetNodeName(RE::NiAVObject* a_obj, const std::string& path, std::uint32_t a_index) const;
	RE::ShadowSceneNode::LIGHT_CREATE_PARAMS GetParams(RE::TESObjectREFR* a_ref) const;
	bool                                     GetPortalStrict() const;
	bool                                     IsDynamicLight(RE::TESObjectREFR* a_ref) const;
	bool                                     IsValid() const;

	LightInstance GenLight(RE::TESObjectREFR* a_ref, RE::NiNode* a_node, std::string_view a_lightName, float a_scale) const;  // [bsLight, niLight, debugMarker]

	static LIGHT_CULL_FLAGS GetCulledFlag(const RE::NiPointLight* a_light);
	static void             CullLight(RE::NiPointLight* a_light, RE::NiAVObject* a_debugMarker, bool a_hide, LIGHT_CULL_FLAGS a_flags);
	static const char*      GetCulledStatus(const RE::NiPointLight* a_light);

	// members
	RE::TESObjectLIGH*                        light{ nullptr };
	RE::NiColor                               color{ RE::COLOR_BLACK };
	float                                     radius{ 0.0f };
	float                                     fade{ 0.0f };
	float                                     fov{ 0.0f };
	float                                     cutoff{ 0.0f };
	float                                     size{ 0.0f };
	float                                     shadowDepthBias{ 1.0f };
	RE::NiPoint3                              offset;
	RE::NiPoint3                              rotation;
	REX::TEnumSet<LIGHT_FLAGS, std::uint32_t> flags{ LIGHT_FLAGS::None };
	RE::TESForm*                              emittanceForm{ nullptr };
	std::shared_ptr<RE::TESCondition>         conditions;
	std::vector<std::string>                  conditionalNodes;
	std::vector<float>                        areaLight;
	std::string                               areaLightPicture;

	constexpr static auto LP_LIGHT = "LP_Light"sv;
	constexpr static auto LP_NODE = "LP_Node"sv;
	constexpr static auto LP_DEBUG = "LP_DebugMarker"sv;

private:
	struct MARKER_CREATE_PARAMS
	{
		const char*  modelName;
		float        scale;
		RE::NiPoint3 rotation;
	};

	static std::string   GetDebugMarkerName(std::string_view a_lightName);
	RE::NiAVObject*      AttachDebugMarker(RE::NiNode* a_node, std::string_view a_debugMarkerName) const;
	static void          PostProcessDebugMarker(RE::NiAVObject* a_obj, const MARKER_CREATE_PARAMS& a_params, std::string_view a_debugMarkerName);
	MARKER_CREATE_PARAMS GetDebugMarkerParams() const;
};

namespace LIGH
{
	struct LightDefinition
	{
		LightDefinition() = default;

		void ReadConditions();
		bool PostProcess();

		bool IsStaticLight() const;
		bool HasControllers() const;
		bool RequireUpdates(bool a_canBeMoved) const;

		RE::NiNode* GetOrCreateNode(RE::NiNode* a_root, const RE::NiPoint3& a_point, const std::string& path, std::uint32_t a_index, bool a_followSwitch = false) const;
		RE::NiNode* GetOrCreateNode(RE::NiNode* a_root, const std::string& a_nodeName, const std::string& path, std::uint32_t a_index) const;
		RE::NiNode* GetOrCreateNode(RE::NiNode* a_root, RE::NiAVObject* a_obj, const std::string& path, std::uint32_t a_index) const;

		static RE::NiPoint3 GetBoundCenter(RE::NiAVObject* a_obj, const RE::NiAVObject* a_space);

		std::string GetLightName(const SourceAttachData& a_srcData, const std::string& path, std::uint32_t a_index) const;

		RE::TESForm* GetEmittanceForm(const RE::TESObjectREFRPtr& a_ref) const;

		// members
		LightData                data;
		std::string              lightEDID;
		std::string              emittanceFormEDID;
		std::vector<std::string> conditions;
		ColorKeyframeSequence    colorController;
		FloatKeyframeSequence    radiusController;
		FloatKeyframeSequence    fadeController;
		PositionKeyframeSequence positionController;
		RotationKeyframeSequence rotationController;
		AIOKeyframeSequence      aioController;
	};

	using LightDefinitionPtr = std::shared_ptr<const LightDefinition>;
}

template <>
struct glz::meta<LIGH::LightDefinition>
{
	using T = LIGH::LightDefinition;

	static constexpr auto read_flags = [](T& s, const std::string& input) {
		if (!input.empty()) {
			const auto flagStrs = REX::STR::SPLIT(input, "|");
			for (const auto& flagStr : flagStrs) {
				switch (REX::STR::CONST_HASH(flagStr)) {
				case "PortalStrict"_h:
					s.data.flags.set(LIGHT_FLAGS::PortalStrict);
					break;
				case "Shadow"_h:
					s.data.flags.set(LIGHT_FLAGS::Shadow);
					break;
				case "Simple"_h:
					s.data.flags.set(LIGHT_FLAGS::Simple);
					break;
				case "InverseSquare"_h:
					s.data.flags.set(LIGHT_FLAGS::InverseSquare);
					break;
				case "Linear"_h:
					s.data.flags.set(LIGHT_FLAGS::Linear);
					break;
				case "LightBleedFix"_h:
					s.data.flags.set(LIGHT_FLAGS::LightBleedFix);
					break;
				case "UpdateOnWaiting"_h:
					s.data.flags.set(LIGHT_FLAGS::UpdateOnWaiting);
					break;
				case "UpdateOnCellTransition"_h:
					s.data.flags.set(LIGHT_FLAGS::UpdateOnCellTransition);
					break;
				case "SyncAddonNodes"_h:
					s.data.flags.set(LIGHT_FLAGS::SyncAddonNodes);
					break;
				case "IgnoreScale"_h:
					s.data.flags.set(LIGHT_FLAGS::IgnoreScale);
					break;
				case "RandomAnimStart"_h:
					s.data.flags.set(LIGHT_FLAGS::RandomAnimStart);
					break;
				case "NoExternalEmittance"_h:
					s.data.flags.set(LIGHT_FLAGS::NoExternalEmittance);
					break;
				case "CenterOnBounds"_h:
					s.data.flags.set(LIGHT_FLAGS::CenterOnBounds);
					break;
				default:
					break;
				}
			}
		}
	};
	static constexpr auto write_flags = [](auto&) -> auto& { return ""; };

	static constexpr auto read_aioController = [](auto& s) -> bool {
		if (!s.aioController.empty()) {
			s.colorController.clear();
			s.radiusController.clear();
			s.fadeController.clear();
			s.positionController.clear();
			s.rotationController.clear();

			s.colorController.interpolation = s.aioController.interpolation;
			s.radiusController.interpolation = s.aioController.interpolation;
			s.fadeController.interpolation = s.aioController.interpolation;
			s.positionController.interpolation = s.aioController.interpolation;
			s.rotationController.interpolation = s.aioController.interpolation;

			for (auto& key : s.aioController.keys) {
				if (key.value.GetValidColor()) {
					s.colorController.keys.push_back(ColorKeyframe(key.time, key.value.color, key.forward.color, key.backward.color));
				}
				if (key.value.GetValidRadius()) {
					s.radiusController.keys.push_back(FloatKeyframe(key.time, key.value.radius, key.forward.radius, key.backward.radius));
				}
				if (key.value.GetValidFade()) {
					s.fadeController.keys.push_back(FloatKeyframe(key.time, key.value.fade, key.forward.fade, key.backward.fade));
				}
				if (key.value.GetValidTranslation()) {
					s.positionController.keys.push_back(PositionKeyframe(key.time, key.value.translation, key.forward.translation, key.backward.translation));
				}
				if (key.value.GetValidRotation()) {
					s.rotationController.keys.push_back(RotationKeyframe(key.time, key.value.rotation, key.forward.rotation, key.backward.rotation));
				}
			}

			s.aioController.clear();
		}
		return true;
	};
	static constexpr auto write_aioController = [](auto&) -> bool { return true; };

	static constexpr auto value = object(
		"light", &T::lightEDID,
		"color", [](auto&& self) -> auto& { return self.data.color; },
		"radius", [](auto&& self) -> auto& { return self.data.radius; },
		"fade", [](auto&& self) -> auto& { return self.data.fade; },
		"fov", [](auto&& self) -> auto& { return self.data.fov; },
		"cutoff", [](auto&& self) -> auto& { return self.data.cutoff; },
		"size", [](auto&& self) -> auto& { return self.data.size; },
		"areaLight", [](auto&& self) -> auto& { return self.data.areaLight; },
		"areaLightPicture", [](auto&& self) -> auto& { return self.data.areaLightPicture; },
		"shadowDepthBias", [](auto&& self) -> auto& { return self.data.shadowDepthBias; },
		"offset", [](auto&& self) -> auto& { return self.data.offset; },
		"rotation", [](auto&& self) -> auto& { return self.data.rotation; },
		"externalEmittance", &T::emittanceFormEDID,
		"flags", glz::custom<read_flags, write_flags>,
		"conditions", &T::conditions,
		"conditionalNodes", [](auto&& self) -> auto& { return self.data.conditionalNodes; },
		"colorController", &T::colorController,
		"radiusController", &T::radiusController,
		"fadeController", &T::fadeController,
		"positionController", &T::positionController,
		"rotationController", &T::rotationController,
		"lightController", glz::manage<&T::aioController, read_aioController, write_aioController>);
};
