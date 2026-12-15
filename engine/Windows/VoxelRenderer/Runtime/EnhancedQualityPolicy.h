#pragma once

#include "VoxelRenderTypes.h"

#include <cmath>
#include <cstdint>

namespace VoxelRenderer
{
	struct EffectiveEnhancedQuality
	{
		VisualEffects Visual = {};
		AdvancedLightingSettings AdvancedLighting = {};
		VolumetricLightingSettings VolumetricLighting = {};
		PathQualityTier Tier = PathQualityTier::High;
		uint32_t DenoisePasses = 2;
		uint32_t BloomLevels = 3;
	};

	// Each bloom level has a concrete pass cost: level 1 performs extraction,
	// level 2 adds quarter-resolution downsample/reconstruction (three draws in
	// total), and level 3 adds the eighth-resolution pair (five draws total).
	constexpr uint32_t SelectBloomLevelsFromEnergy(
		float intensity,
		float radius,
		uint32_t maximumLevels
	)
	{
		const uint32_t ceiling = maximumLevels > 3 ? 3 : maximumLevels;
		if(ceiling == 0 || intensity <= 0.0001f) return 0;
		uint32_t requested = 1;
		if(intensity >= 0.08f || radius >= 0.75f) requested = 2;
		if(intensity >= 0.30f && radius >= 1.25f) requested = 3;
		return requested < ceiling ? requested : ceiling;
	}

	inline uint32_t SelectBloomLevels(
		const VisualEffects& visual,
		uint32_t maximumLevels = 3
	)
	{
		if(visual.BloomEnabled == 0 ||
			!std::isfinite(visual.BloomIntensity) ||
			!std::isfinite(visual.BloomRadius)) {
			return 0;
		}
		return SelectBloomLevelsFromEnergy(
			visual.BloomIntensity,
			visual.BloomRadius,
			maximumLevels
		);
	}

	inline EffectiveEnhancedQuality BuildEnhancedQuality(
		const VisualEffects& authoredVisual,
		const AdvancedLightingSettings& authoredAdvancedLighting,
		const VolumetricLightingSettings& authoredVolumetricLighting
	)
	{
		EffectiveEnhancedQuality result;
		result.Visual = authoredVisual;
		result.AdvancedLighting = authoredAdvancedLighting;
		result.VolumetricLighting = authoredVolumetricLighting;
		result.BloomLevels = SelectBloomLevels(result.Visual);
		if(result.BloomLevels == 0) result.Visual.BloomEnabled = 0;
		return result;
	}

	static_assert(SelectBloomLevelsFromEnergy(0.0f, 1.0f, 3) == 0,
		"Zero-energy bloom must schedule no filter pass");
	static_assert(SelectBloomLevelsFromEnergy(0.05f, 0.50f, 3) == 1,
		"Subtle narrow bloom should use extraction only");
	static_assert(SelectBloomLevelsFromEnergy(0.20f, 1.20f, 3) == 2,
		"The calibrated Chrono bloom should use the three-draw path");
	static_assert(SelectBloomLevelsFromEnergy(0.60f, 1.80f, 3) == 3,
		"Strong broad bloom should retain the full filter chain");
}
