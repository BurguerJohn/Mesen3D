#pragma once

#include "VoxelRenderTypes.h"

#include <cmath>
#include <cstdint>

namespace VoxelRenderer
{
	enum class VoxelPresentationMode : uint32_t
	{
		DirectCuboids = 0,
		EnhancedCuboids = 1
	};

	enum VoxelPresentationFeature : uint32_t
	{
		VoxelPresentationFeatureNone = 0,
		VoxelPresentationFeatureDirectionalShadows = 1U << 0,
		VoxelPresentationFeatureGtao = 1U << 1,
		VoxelPresentationFeatureBloom = 1U << 2,
		VoxelPresentationFeatureAerialPerspective = 1U << 3,
		VoxelPresentationFeatureVolumetricLighting = 1U << 4
	};

	struct VoxelPresentationPlan
	{
		VoxelPresentationMode Mode =
			VoxelPresentationMode::DirectCuboids;
		uint32_t Features = VoxelPresentationFeatureNone;
		bool UsesHdrSurface = false;
		bool RequiresGtao = false;
		bool RequiresGtaoFilter = false;
		bool RequiresShadow = false;
		bool RequiresBloom = false;
		bool RequiresVolumetric = false;
	};

	constexpr VoxelPresentationMode ResolveVoxelPresentationMode(
		bool canUseHdrSurface,
		bool sharedEffectsRequested
	)
	{
		return !canUseHdrSurface
			? VoxelPresentationMode::DirectCuboids
			: sharedEffectsRequested
					? VoxelPresentationMode::EnhancedCuboids
					: VoxelPresentationMode::DirectCuboids;
	}

	static_assert(
		ResolveVoxelPresentationMode(false, true) ==
			VoxelPresentationMode::DirectCuboids,
		"A partial or non-compact frame must remain on Direct Cuboids"
	);
	static_assert(
		ResolveVoxelPresentationMode(true, true) ==
			VoxelPresentationMode::EnhancedCuboids,
		"Shared HDR effects must select Enhanced Cuboids"
	);

	inline bool HasVoxelPresentationFeature(
		uint32_t features,
		VoxelPresentationFeature feature
	)
	{
		return (features & (uint32_t)feature) != 0;
	}

	inline bool IsPositiveFinitePresentationValue(float value)
	{
		return std::isfinite(value) && value > 0.0001f;
	}

	inline VoxelPresentationPlan ResolveVoxelPresentationPlan(
		bool replacesFullFrame,
		bool hasCompactGeometry,
		const PathTracing& path,
		const VisualEffects& visual,
		const PathLookSettings& look,
		const AdvancedLightingSettings& advancedLighting,
		const VolumetricLightingSettings& volumetricLighting
	)
	{
		VoxelPresentationPlan result;
		const bool canUseHdrSurface =
			replacesFullFrame && hasCompactGeometry &&
			path.TraceAtSnesResolution != 0;
		const bool rayShadows =
			visual.SoftShadowsEnabled != 0 &&
			IsPositiveFinitePresentationValue(
				look.ContactShadowStrength
			);
		const bool gtao =
			visual.GtaoEnabled != 0 &&
			IsPositiveFinitePresentationValue(visual.GtaoIntensity);
		const bool bloom =
			visual.BloomEnabled != 0 &&
			IsPositiveFinitePresentationValue(visual.BloomIntensity);
		const bool aerialPerspective =
			advancedLighting.AerialPerspectiveEnabled != 0 &&
			IsPositiveFinitePresentationValue(
				advancedLighting.AerialPerspectiveStrength
			);
		const bool volumetric = volumetricLighting.Enabled != 0 &&
			IsPositiveFinitePresentationValue(
				volumetricLighting.ScatteringStrength
			) && IsPositiveFinitePresentationValue(
				volumetricLighting.Density
			);

		const bool sharedEffectsRequested = rayShadows || gtao || bloom ||
			aerialPerspective || volumetric;
		result.Mode = ResolveVoxelPresentationMode(
			canUseHdrSurface,
			sharedEffectsRequested
		);
		if(result.Mode == VoxelPresentationMode::DirectCuboids) {
			return result;
		}

		if(rayShadows) {
			result.Features |=
				VoxelPresentationFeatureDirectionalShadows;
		}
		if(gtao) result.Features |= VoxelPresentationFeatureGtao;
		if(bloom) result.Features |= VoxelPresentationFeatureBloom;
		if(aerialPerspective) {
			result.Features |=
				VoxelPresentationFeatureAerialPerspective;
		}
		if(volumetric) {
			result.Features |=
				VoxelPresentationFeatureVolumetricLighting;
		}
		result.UsesHdrSurface = true;
		result.RequiresGtao = gtao;
		result.RequiresGtaoFilter = gtao;
		result.RequiresShadow = rayShadows || volumetric;
		result.RequiresBloom = bloom;
		result.RequiresVolumetric = volumetric;
		return result;
	}

	inline bool HasCompactPresentationGeometry(const FrameView& frame)
	{
		// Renderer.cpp publishes these pointers only after validating the compact
		// packet and both immutable asset snapshots. Keeping this policy header
		// independent of the complete compact types makes it usable by CPU tests.
		return frame.CompactTiles != nullptr &&
			frame.CompactAssets != nullptr &&
			frame.CompactColors != nullptr;
	}

	inline VoxelPresentationPlan ResolveVoxelPresentationPlan(
		const FrameView& frame
	)
	{
		return ResolveVoxelPresentationPlan(
			frame.ReplacesFullFrame,
			HasCompactPresentationGeometry(frame),
			frame.ActivePathTracing,
			frame.ActiveVisualEffects,
			frame.ActivePathLook,
			frame.ActiveAdvancedLighting,
			frame.ActiveVolumetricLighting
		);
	}

	inline void ApplyVoxelPresentationPlan(
		FrameView& frame,
		const VoxelPresentationPlan& plan
	)
	{
		// Cuboids never launch diffuse/reflection transport. The user-owned
		// profile remains untouched: FrameView
		// is an immutable-publication copy owned by this presentation frame.
		frame.ActivePathTracing.SamplesPerPixel = 1;
		frame.ActivePathTracing.DiffuseBounces = 0;
		frame.ActivePathTracing.ReflectionBounces = 0;
		frame.ActivePathLook.TracedDiffuseIntensity = 0.0f;
		frame.ActivePathLook.TracedReflectionIntensity = 0.0f;
		frame.ActiveWorldAtmosphere.AtmosphericShadowEnabled = 0;
		frame.ActiveWorldAtmosphere.AtmosphericShadowStrength = 0.0f;

		if(plan.Mode == VoxelPresentationMode::EnhancedCuboids) {
			// The existing bounded HDR/G-buffer implementation is reused as the
			// first Enhanced Cuboids vertical slice. Its master switch is internal;
			// authored transport remains disabled by the fields above.
			frame.ActivePathTracing.Enabled = 1;
			frame.ActivePathTracing.TraceAtSnesResolution = 1;
			if(!HasVoxelPresentationFeature(
				plan.Features,
				VoxelPresentationFeatureDirectionalShadows
			)) {
				frame.ActiveVisualEffects.SoftShadowsEnabled = 0;
				frame.ActivePathLook.ContactShadowStrength = 0.0f;
			}
			if(!HasVoxelPresentationFeature(
				plan.Features,
				VoxelPresentationFeatureVolumetricLighting
			)) {
				frame.ActiveVolumetricLighting.Enabled = 0;
			}
			return;
		}

		frame.ActivePathTracing.Enabled = 0;
		frame.ActiveVisualEffects.SoftShadowsEnabled = 0;
		frame.ActiveVisualEffects.GtaoEnabled = 0;
		frame.ActiveVisualEffects.BloomEnabled = 0;
		frame.ActiveAdvancedLighting.AerialPerspectiveEnabled = 0;
		frame.ActiveVolumetricLighting.Enabled = 0;
		frame.ActivePathLook.ContactShadowStrength = 0.0f;
	}

	inline VoxelPresentationPlan ApplyVoxelPresentationPlan(
		FrameView& frame
	)
	{
		const VoxelPresentationPlan plan =
			ResolveVoxelPresentationPlan(frame);
		ApplyVoxelPresentationPlan(frame, plan);
		return plan;
	}

	inline const char* VoxelPresentationModeName(
		VoxelPresentationMode mode
	)
	{
		switch(mode) {
			case VoxelPresentationMode::DirectCuboids:
				return "Direct Cuboids";
			case VoxelPresentationMode::EnhancedCuboids:
				return "Enhanced Cuboids";
		}
		return "Direct Cuboids";
	}
}
