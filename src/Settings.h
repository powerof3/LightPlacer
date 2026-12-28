#pragma once

struct LightData;

namespace SETTINGS
{
	class Cache
	{
	public:
		static Cache* GetSingleton()
		{
			return &instance;
		}

		void LoadSettings();
		void OnDataLoad();

		bool CanShowDebugMarkers() const;
		bool LoadDebugMarkers() const;
		void ToggleDebugMarkers();

		float GetGlobalLightFadeMult() const;
		float GetGlobalLightRadiusMult() const;

		bool ShouldDisableLights() const;
		bool GetGameLightDisabled(const RE::TESObjectREFR* a_ref, const RE::TESBoundObject* a_base) const;

	private:
		void ReadSettings(const std::filesystem::path& a_path);

		// members
		bool  showDebugMarkers{ false };
		bool  loadDebugMarkers{ false };
		bool  disableAllGameLights{ false };
		float globalLightFadeMult{ 1.0f };
		float globalLightRadiusMult{ 1.0f };

		static Cache instance;
	};

	inline StringSet           blackListedLights;
	inline FlatSet<RE::FormID> blackListedLightsRefs;
	inline StringSet           whiteListedLights;
	inline FlatSet<RE::FormID> whiteListedLightsRefs;
}

using Settings = SETTINGS::Cache;
inline constinit Settings Settings::instance;
