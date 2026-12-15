#include "Common.h"
#include "VoxelProfileSettingsInternal.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <set>
#include <unordered_map>

namespace VoxelRenderer::ProfileInternal
{
	std::mutex ProfileMutex;
	std::shared_ptr<const VoxelRenderer::ProfileConfiguration> ProfileStorage =
		std::make_shared<VoxelRenderer::ProfileConfiguration>();
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileObjBumpMap>> ObjBumpMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileBackgroundBumpMap>> BgTileBumpMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileMaterialMap>> ObjMaterialMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileMaterialMap>> BgTileMaterialMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileFaceMaskMap>> ObjFaceMasks;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileFaceMaskMap>> BgTileFaceMasks;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileTileTransform>> BgTileTransforms;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileModelAsset>> ModelAssets;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileTileModel>> BgTileModels;
	bool ProfileUpdateActive = false;
	std::shared_ptr<const VoxelRenderer::ProfileConfiguration>
		StagedProfileStorage;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileObjBumpMap>>
		StagedObjBumpMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileBackgroundBumpMap>>
		StagedBgTileBumpMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileMaterialMap>>
		StagedObjMaterialMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileMaterialMap>>
		StagedBgTileMaterialMaps;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileFaceMaskMap>>
		StagedObjFaceMasks;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileFaceMaskMap>>
		StagedBgTileFaceMasks;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileTileTransform>>
		StagedBgTileTransforms;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileModelAsset>>
		StagedModelAssets;
	std::unordered_map<uint64_t, std::shared_ptr<const VoxelRenderer::ProfileTileModel>>
		StagedBgTileModels;
	std::atomic<uint64_t> ProfileAssetRevision { 1 };
	std::atomic<uint64_t> ProfileGeometryRevision { 1 };
	std::atomic<uint64_t> ProfileMaterialRevision { 1 };
	std::atomic<uint64_t> ProfileLightingRevision { 1 };
	std::atomic<uint64_t> ModelAssetRevision { 1 };
	std::unique_ptr<VoxelRenderer::GpuTileAssetRegistry> GpuTileRegistry;
	std::shared_ptr<const VoxelRenderer::GpuTileAssetRegistrySnapshot>
		GpuTileRegistrySnapshot;
	bool GpuTileAssetUpdateActive = false;
	std::set<uint64_t> GpuTileAssetUpdateSignatures;
	std::set<uint64_t> GpuTileAssetUpdateObjSignatures;
	bool GpuTileAssetUpdateGeometry = false;
	bool GpuTileAssetUpdateMaterial = false;
	bool GpuTileAssetUpdateModels = false;
	std::atomic<uint64_t> GpuTileFrameSerial { 1 };
	std::atomic<bool> GpuTileRetirementPending { false };

	void AdvanceProfileAssetRevision(ProfileRevisionCategory category)
	{
		// Category revisions are the payload. Publish the aggregate token last so
		// an acquire-load of ProfileAssetRevision cannot observe a new transaction
		// together with stale geometry/material/lighting revisions.
		if(category == ProfileRevisionCategory::Geometry || category == ProfileRevisionCategory::All) {
			ProfileGeometryRevision.fetch_add(1, std::memory_order_relaxed);
		}
		if(category == ProfileRevisionCategory::Material || category == ProfileRevisionCategory::All) {
			ProfileMaterialRevision.fetch_add(1, std::memory_order_relaxed);
		}
		if(category == ProfileRevisionCategory::Lighting || category == ProfileRevisionCategory::All) {
			ProfileLightingRevision.fetch_add(1, std::memory_order_relaxed);
		}
		ProfileAssetRevision.fetch_add(1, std::memory_order_release);
	}

	void AdvanceProfileAssetRevisions(
		bool geometry,
		bool material,
		bool lighting
	)
	{
		if(geometry) {
			ProfileGeometryRevision.fetch_add(1, std::memory_order_relaxed);
		}
		if(material) {
			ProfileMaterialRevision.fetch_add(1, std::memory_order_relaxed);
		}
		if(lighting) {
			ProfileLightingRevision.fetch_add(1, std::memory_order_relaxed);
		}
		if(geometry || material || lighting) {
			ProfileAssetRevision.fetch_add(1, std::memory_order_release);
		}
	}

	void ClearStagedProfile()
	{
		StagedProfileStorage.reset();
		StagedObjBumpMaps.clear();
		StagedBgTileBumpMaps.clear();
		StagedObjMaterialMaps.clear();
		StagedBgTileMaterialMaps.clear();
		StagedObjFaceMasks.clear();
		StagedBgTileFaceMasks.clear();
		StagedBgTileTransforms.clear();
		StagedModelAssets.clear();
		StagedBgTileModels.clear();
	}

	bool IsValidCamera(const VoxelRenderer::Camera& camera)
	{
		return std::isfinite(camera.YawDegrees) && std::isfinite(camera.PitchDegrees) &&
			std::isfinite(camera.FieldOfViewDegrees) && std::isfinite(camera.Distance) &&
			std::isfinite(camera.NearPlane) && std::isfinite(camera.FarPlane) &&
			std::isfinite(camera.TargetX) && std::isfinite(camera.TargetY) && std::isfinite(camera.TargetZ) &&
			camera.PitchDegrees > 0.0f && camera.PitchDegrees < 90.0f &&
			camera.FieldOfViewDegrees >= 10.0f && camera.FieldOfViewDegrees <= 120.0f &&
			camera.Distance > camera.NearPlane && camera.NearPlane > 0.0f &&
			camera.FarPlane > camera.Distance;
	}

	bool IsValidLighting(const VoxelRenderer::Lighting& lighting)
	{
		const float values[] = {
			lighting.DirectionX, lighting.DirectionY, lighting.DirectionZ, lighting.DirectionalIntensity,
			lighting.DirectionalColorR, lighting.DirectionalColorG, lighting.DirectionalColorB,
			lighting.AmbientIntensity, lighting.AmbientColorR, lighting.AmbientColorG, lighting.AmbientColorB,
			lighting.EmissionIntensity, lighting.CameraLightColorR, lighting.CameraLightColorG,
			lighting.CameraLightColorB, lighting.CameraLightIntensity, lighting.CameraLightRange,
			lighting.Exposure, lighting.GiIntensity, lighting.TransmissionIntensity
		};
		for(float value : values) {
			if(!std::isfinite(value)) {
				return false;
			}
		}
		float directionLengthSquared = lighting.DirectionX * lighting.DirectionX +
			lighting.DirectionY * lighting.DirectionY + lighting.DirectionZ * lighting.DirectionZ;
		auto isValidColor = [](float red, float green, float blue) {
			return red >= 0.0f && red <= 16.0f &&
				green >= 0.0f && green <= 16.0f &&
				blue >= 0.0f && blue <= 16.0f;
		};
		return directionLengthSquared > 0.00000001f &&
			isValidColor(
				lighting.DirectionalColorR,
				lighting.DirectionalColorG,
				lighting.DirectionalColorB
			) &&
			isValidColor(
				lighting.AmbientColorR,
				lighting.AmbientColorG,
				lighting.AmbientColorB
			) &&
			isValidColor(
				lighting.CameraLightColorR,
				lighting.CameraLightColorG,
				lighting.CameraLightColorB
			) &&
			lighting.DirectionalIntensity >= 0.0f && lighting.DirectionalIntensity <= 64.0f &&
			lighting.AmbientIntensity >= 0.0f && lighting.AmbientIntensity <= 16.0f &&
			lighting.CameraLightIntensity >= 0.0f && lighting.CameraLightIntensity <= 64.0f &&
			lighting.CameraLightRange > 0.0f && lighting.EmissionIntensity >= 0.0f &&
			lighting.EmissionIntensity <= 64.0f && lighting.Exposure > 0.0f && lighting.Exposure <= 16.0f &&
			lighting.GiIntensity >= 0.0f && lighting.GiIntensity <= 16.0f &&
			lighting.TransmissionIntensity >= 0.0f && lighting.TransmissionIntensity <= 4.0f &&
			lighting.GiEnabled <= 1;
	}

	bool IsValidPathTracing(const VoxelRenderer::PathTracing& settings)
	{
		return settings.Enabled <= 1 &&
			settings.SamplesPerPixel >= 1 &&
			settings.SamplesPerPixel <= 2 &&
			settings.DiffuseBounces <= 2 &&
			settings.ReflectionBounces <= 2 &&
			settings.HistoryFrames >= 1 &&
			settings.HistoryFrames <= 32 &&
			std::isfinite(settings.Intensity) &&
			settings.Intensity >= 0.0f &&
			settings.Intensity <= 4.0f &&
			settings.TraceAtSnesResolution == 1 &&
			settings.Padding == 0;
	}

	bool IsValidVisualEffects(const VoxelRenderer::VisualEffects& settings)
	{
		const uint32_t flags[] = {
			settings.EnvironmentEnabled,
			settings.MicroBevelEnabled,
			settings.SpecularAaEnabled,
			settings.SoftShadowsEnabled,
			settings.GtaoEnabled,
			settings.BloomEnabled,
			settings.ColorGradingEnabled
		};
		for(uint32_t flag : flags) {
			if(flag > 1) return false;
		}
		const float values[] = {
			settings.SkyColorR, settings.SkyColorG, settings.SkyColorB,
			settings.EnvironmentIntensity,
			settings.HorizonColorR, settings.HorizonColorG,
			settings.HorizonColorB, settings.SunDiskIntensity,
			settings.GroundColorR, settings.GroundColorG,
			settings.GroundColorB, settings.SunAngularRadius,
			settings.MicroBevelWidth, settings.MicroBevelStrength,
			settings.SpecularAaStrength, settings.ShadowAngularRadius,
			settings.GtaoRadius, settings.GtaoIntensity,
			settings.BloomThreshold, settings.BloomSoftKnee,
			settings.BloomIntensity, settings.BloomRadius,
			settings.GradingExposure, settings.GradingContrast,
			settings.GradingSaturation, settings.GradingTemperature,
			settings.ShadowTintR, settings.ShadowTintG,
			settings.ShadowTintB, settings.HighlightSaturation,
			settings.HighlightTintR, settings.HighlightTintG,
			settings.HighlightTintB, settings.ReflectionTint
		};
		for(float value : values) {
			if(!std::isfinite(value)) return false;
		}
		auto isColor = [](float red, float green, float blue) {
			return red >= 0.0f && red <= 16.0f &&
				green >= 0.0f && green <= 16.0f &&
				blue >= 0.0f && blue <= 16.0f;
		};
		return settings.ToneMapper <= 1 &&
			isColor(settings.SkyColorR, settings.SkyColorG,
				settings.SkyColorB) &&
			isColor(settings.HorizonColorR, settings.HorizonColorG,
				settings.HorizonColorB) &&
			isColor(settings.GroundColorR, settings.GroundColorG,
				settings.GroundColorB) &&
			isColor(settings.ShadowTintR, settings.ShadowTintG,
				settings.ShadowTintB) &&
			isColor(settings.HighlightTintR, settings.HighlightTintG,
				settings.HighlightTintB) &&
			settings.EnvironmentIntensity >= 0.0f &&
			settings.EnvironmentIntensity <= 16.0f &&
			settings.SunDiskIntensity >= 0.0f &&
			settings.SunDiskIntensity <= 64.0f &&
			// Schema 19 authors these fields in degrees. Keep the frozen V4
			// payload in radians, but accept the editor's intuitive 0.05..30 deg
			// range after float conversion.
			settings.SunAngularRadius >= 0.0008f &&
			settings.SunAngularRadius <= 0.525f &&
			settings.MicroBevelWidth >= 0.0f &&
			settings.MicroBevelWidth <= 0.49f &&
			settings.MicroBevelStrength >= 0.0f &&
			settings.MicroBevelStrength <= 2.0f &&
			settings.SpecularAaStrength >= 0.0f &&
			settings.SpecularAaStrength <= 4.0f &&
			settings.ShadowAngularRadius >= 0.0f &&
			settings.ShadowAngularRadius <= 0.525f &&
			settings.GtaoRadius >= 0.25f && settings.GtaoRadius <= 32.0f &&
			settings.GtaoIntensity >= 0.0f && settings.GtaoIntensity <= 4.0f &&
			settings.GtaoQuality >= 1 && settings.GtaoQuality <= 3 &&
			settings.Padding0 == 0 &&
			settings.BloomThreshold >= 0.0f && settings.BloomThreshold <= 64.0f &&
			settings.BloomSoftKnee >= 0.0f && settings.BloomSoftKnee <= 1.0f &&
			settings.BloomIntensity >= 0.0f && settings.BloomIntensity <= 4.0f &&
			settings.BloomRadius >= 0.25f && settings.BloomRadius <= 4.0f &&
			settings.GradingExposure >= -8.0f && settings.GradingExposure <= 8.0f &&
			settings.GradingContrast >= 0.25f && settings.GradingContrast <= 4.0f &&
			settings.GradingSaturation >= 0.0f && settings.GradingSaturation <= 4.0f &&
			settings.GradingTemperature >= -1.0f && settings.GradingTemperature <= 1.0f &&
			settings.HighlightSaturation >= 0.0f &&
			settings.HighlightSaturation <= 2.0f &&
			settings.ReflectionTint >= 0.0f &&
			settings.ReflectionTint <= 1.0f;
	}

	bool IsValidPathQuality(
		const VoxelRenderer::PathQualitySettings& settings
	)
	{
		return settings.QualityMode <=
			(uint32_t)VoxelRenderer::PathQualityMode::Auto &&
			std::isfinite(settings.TargetGpuMilliseconds) &&
			settings.TargetGpuMilliseconds >= 1.0f &&
			settings.TargetGpuMilliseconds <= 50.0f &&
			settings.MinimumQualityTier <=
				(uint32_t)VoxelRenderer::PathQualityTier::Ultra &&
			settings.MaximumQualityTier <=
				(uint32_t)VoxelRenderer::PathQualityTier::Ultra &&
			settings.MinimumQualityTier <= settings.MaximumQualityTier &&
			std::isfinite(settings.GtaoDirectStrength) &&
			settings.GtaoDirectStrength >= 0.0f &&
			settings.GtaoDirectStrength <= 0.35f &&
			std::isfinite(settings.PathUpsampleSharpness) &&
			settings.PathUpsampleSharpness >= 0.0f &&
			settings.PathUpsampleSharpness <= 0.5f &&
			settings.Padding[0] == 0 && settings.Padding[1] == 0;
	}

	bool IsValidPathLook(const VoxelRenderer::PathLookSettings& settings)
	{
		return
			std::isfinite(settings.TracedDiffuseIntensity) &&
			settings.TracedDiffuseIntensity >= 0.0f &&
			settings.TracedDiffuseIntensity <= 4.0f &&
			std::isfinite(settings.TracedReflectionIntensity) &&
			settings.TracedReflectionIntensity >= 0.0f &&
			settings.TracedReflectionIntensity <= 4.0f &&
			std::isfinite(settings.ContactShadowStrength) &&
			settings.ContactShadowStrength >= 0.0f &&
			settings.ContactShadowStrength <= 1.0f &&
			std::isfinite(settings.ExposureCompensationEv) &&
			settings.ExposureCompensationEv >= -24.0f &&
			settings.ExposureCompensationEv <= 16.0f;
	}

	bool IsValidWorldAtmosphere(
		const VoxelRenderer::WorldAtmosphereSettings& settings
	)
	{
		const float directionLength = std::sqrt(
			settings.AtmosphericShadowDirectionX *
				settings.AtmosphericShadowDirectionX +
			settings.AtmosphericShadowDirectionY *
				settings.AtmosphericShadowDirectionY
		);
		return
			settings.AtmosphericShadowEnabled <= 1 &&
			settings.EmissionFlickerEnabled <= 1 &&
			std::isfinite(settings.AtmosphericShadowStrength) &&
			settings.AtmosphericShadowStrength >= 0.0f &&
			settings.AtmosphericShadowStrength <= 0.25f &&
			std::isfinite(settings.AtmosphericShadowScaleVoxels) &&
			settings.AtmosphericShadowScaleVoxels >= 8.0f &&
			settings.AtmosphericShadowScaleVoxels <= 2048.0f &&
			std::isfinite(
				settings.AtmosphericShadowSpeedVoxelsPerSecond
			) &&
			settings.AtmosphericShadowSpeedVoxelsPerSecond >= 0.0f &&
			settings.AtmosphericShadowSpeedVoxelsPerSecond <= 64.0f &&
			std::isfinite(settings.AtmosphericShadowDirectionX) &&
			std::isfinite(settings.AtmosphericShadowDirectionY) &&
			std::isfinite(directionLength) &&
			directionLength >= 0.999f && directionLength <= 1.001f &&
			std::isfinite(settings.AtmosphericShadowCoverage) &&
			settings.AtmosphericShadowCoverage >= 0.0f &&
			settings.AtmosphericShadowCoverage <= 1.0f &&
			std::isfinite(settings.AtmosphericShadowSoftness) &&
			settings.AtmosphericShadowSoftness >= 0.0f &&
			settings.AtmosphericShadowSoftness <= 1.0f &&
			std::isfinite(settings.EmissionFlickerStrength) &&
			settings.EmissionFlickerStrength >= 0.0f &&
			settings.EmissionFlickerStrength <= 0.25f &&
			std::isfinite(settings.EmissionFlickerSpeedHz) &&
			settings.EmissionFlickerSpeedHz >= 0.0f &&
			settings.EmissionFlickerSpeedHz <= 16.0f;
	}

	bool IsValidVisibilityOrdering(
		const VoxelRenderer::VisibilityOrderingSettings& settings
	)
	{
		return
			settings.Mode <=
				(uint32_t)VoxelRenderer::VisibilityMode::SourceDepthHybrid &&
			std::isfinite(settings.PriorityAdvantageVoxelsPerLevel) &&
			settings.PriorityAdvantageVoxelsPerLevel >= 0.0f &&
			settings.PriorityAdvantageVoxelsPerLevel <= 32.0f &&
			settings.Padding[0] == 0 && settings.Padding[1] == 0;
	}

	bool IsValidLayerOffsets(
		const VoxelRenderer::LayerOffsetsSettings& settings
	)
	{
		for(const VoxelRenderer::LayerOffset& offset : settings.Values) {
			if(!std::isfinite(offset.X) || !std::isfinite(offset.Y) ||
				!std::isfinite(offset.Z) || offset.X < -4096.0f ||
				offset.X > 4096.0f || offset.Y < -4096.0f ||
				offset.Y > 4096.0f || offset.Z < -4096.0f ||
				offset.Z > 4096.0f || offset.Padding != 0.0f) {
				return false;
			}
		}
		return true;
	}

	bool IsValidAdvancedLighting(
		const VoxelRenderer::AdvancedLightingSettings& settings
	)
	{
		return
			settings.FresnelEnabled <= 1 &&
			settings.AerialPerspectiveEnabled <= 1 &&
			std::isfinite(settings.FresnelStrength) &&
			settings.FresnelStrength >= 0.0f &&
			settings.FresnelStrength <= 4.0f &&
			std::isfinite(settings.FresnelPower) &&
			settings.FresnelPower >= 0.25f &&
			settings.FresnelPower <= 16.0f &&
			std::isfinite(settings.AerialPerspectiveStrength) &&
			settings.AerialPerspectiveStrength >= 0.0f &&
			settings.AerialPerspectiveStrength <= 0.25f &&
			std::isfinite(settings.AerialPerspectiveStartDepthRatio) &&
			settings.AerialPerspectiveStartDepthRatio >= 0.0f &&
			settings.AerialPerspectiveStartDepthRatio <= 0.95f &&
			std::isfinite(settings.AerialPerspectiveEndDepthRatio) &&
			settings.AerialPerspectiveEndDepthRatio >=
				settings.AerialPerspectiveStartDepthRatio + 0.05f &&
			settings.AerialPerspectiveEndDepthRatio <= 1.0f &&
			settings.Padding == 0;
	}

	bool IsValidVolumetricLighting(
		const VoxelRenderer::VolumetricLightingSettings& settings
	)
	{
		return settings.Enabled <= 1 &&
			std::isfinite(settings.ScatteringStrength) &&
			settings.ScatteringStrength >= 0.0f &&
			settings.ScatteringStrength <= 2.0f &&
			std::isfinite(settings.Density) &&
			settings.Density >= 0.0f && settings.Density <= 1.0f &&
			std::isfinite(settings.Anisotropy) &&
			settings.Anisotropy >= 0.0f &&
			settings.Anisotropy <= 0.9f &&
			std::isfinite(settings.MaxDistanceVoxels) &&
			settings.MaxDistanceVoxels >= 16.0f &&
			settings.MaxDistanceVoxels <= 2048.0f &&
			std::isfinite(settings.NoiseStrength) &&
			settings.NoiseStrength >= 0.0f &&
			settings.NoiseStrength <= 1.0f &&
			std::isfinite(settings.NoiseScaleVoxels) &&
			settings.NoiseScaleVoxels >= 8.0f &&
			settings.NoiseScaleVoxels <= 1024.0f &&
			std::isfinite(settings.NoiseSpeedVoxelsPerSecond) &&
			settings.NoiseSpeedVoxelsPerSecond >= 0.0f &&
			settings.NoiseSpeedVoxelsPerSecond <= 16.0f;
	}

	PathLookSettings MakeLegacyPathLook(
		const ProfileConfiguration& configuration
	)
	{
		PathLookSettings result;
		result.TracedDiffuseIntensity =
			configuration.VoxelPathTracing.Intensity;
		result.TracedReflectionIntensity =
			configuration.VoxelPathTracing.Intensity;
		const float transmissionFloor = 0.34f + 0.48f * std::clamp(
			configuration.GlobalLighting.TransmissionIntensity * 0.25f,
			0.0f,
			1.0f
		);
		result.ContactShadowStrength = (1.0f - transmissionFloor) *
			std::clamp(
				configuration.VoxelPathTracing.Intensity,
				0.0f,
				1.0f
			);
		result.ExposureCompensationEv = std::log2(std::max(
			configuration.GlobalLighting.Exposure,
			0.0001f
		));
		if(configuration.VisualEffectsState.ColorGradingEnabled != 0) {
			result.ExposureCompensationEv +=
				configuration.VisualEffectsState.GradingExposure;
		}
		return result;
	}


}

namespace VoxelRenderer
{
	using namespace ProfileInternal;

	bool BeginProfileUpdate()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive || GpuTileAssetUpdateActive) {
			return false;
		}
		ClearStagedProfile();
		ProfileUpdateActive = true;
		return true;
	}

	bool CommitProfileUpdate()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr ||
			!StagedProfileStorage->Configured) {
			return false;
		}
		ProfileStorage = std::move(StagedProfileStorage);
		ObjBumpMaps.swap(StagedObjBumpMaps);
		BgTileBumpMaps.swap(StagedBgTileBumpMaps);
		ObjMaterialMaps.swap(StagedObjMaterialMaps);
		BgTileMaterialMaps.swap(StagedBgTileMaterialMaps);
		ObjFaceMasks.swap(StagedObjFaceMasks);
		BgTileFaceMasks.swap(StagedBgTileFaceMasks);
		BgTileTransforms.swap(StagedBgTileTransforms);
		ModelAssets.swap(StagedModelAssets);
		BgTileModels.swap(StagedBgTileModels);
		ProfileUpdateActive = false;
		ClearStagedProfile();
		if(!RebuildGpuTileRegistryLocked()) {
			InvalidateGpuTileRegistryLocked();
		}
		ModelAssetRevision.fetch_add(1, std::memory_order_release);
		AdvanceProfileAssetRevision(ProfileRevisionCategory::All);
		return true;
	}

	void CancelProfileUpdate()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		ProfileUpdateActive = false;
		ClearStagedProfile();
	}

	bool ConfigureProfileV2(
		const ProfileInteropConfigurationV2& source
	)
	{
		if(source.Version != 2 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV2) ||
			source.CurvedVoxels > 1 || source.TileHasPivot > 1 ||
			source.TileSoftEdges > 1 ||
			(source.AntiAliasingSamples != 1 &&
				source.AntiAliasingSamples != 2 &&
				source.AntiAliasingSamples != 4) ||
			!IsValidCamera(source.GlobalCamera) ||
			!IsValidLighting(source.GlobalLighting)) {
			return false;
		}
		const float values[] = {
			source.DefaultObjDepth,
			source.DefaultObjOffsetX,
			source.DefaultObjOffsetY,
			source.DefaultObjOffsetZ,
			source.TileDepth,
			source.TileOffsetX,
			source.TileOffsetY,
			source.TileOffsetZ,
			source.TilePivotX,
			source.TilePivotY,
			source.TileRotation,
			source.TileDisplace,
			source.TileWeight,
			source.TileDepthMultiplier,
			source.TileRandomness
		};
		for(float value : values) {
			if(!std::isfinite(value)) {
				return false;
			}
		}
		if(source.DefaultObjDepth <= 0.0f || source.TileDepth <= 0.0f ||
			source.TileRotation < 0.0f || source.TileRotation > 1.0f ||
			(source.TileHasPivot == 0 && source.TileRotation != 0.0f) ||
			source.TileDisplace < -64.0f || source.TileDisplace > 64.0f ||
			source.TileWeight < 0.0f || source.TileWeight > 64.0f ||
			source.TileDepthMultiplier < 0.01f ||
				source.TileDepthMultiplier > 64.0f ||
			source.TileDensity < 1 || source.TileDensity > 4 ||
			source.TileRandomness < 0.0f || source.TileRandomness > 64.0f) {
			return false;
		}

		auto updated = std::make_shared<ProfileConfiguration>();
		updated->GlobalCamera = source.GlobalCamera;
		updated->GlobalLighting = source.GlobalLighting;
		updated->AntiAliasingSamples = source.AntiAliasingSamples;
		updated->CurvedVoxels = source.CurvedVoxels != 0;
		updated->DefaultObjDepth = source.DefaultObjDepth;
		updated->DefaultObjOffsetX = source.DefaultObjOffsetX;
		updated->DefaultObjOffsetY = source.DefaultObjOffsetY;
		updated->DefaultObjOffsetZ = source.DefaultObjOffsetZ;
		updated->TileDefaults.Depth = source.TileDepth;
		updated->TileDefaults.PackedMaterial =
			source.TilePackedMaterial & 0x00FFFFFFU;
		updated->TileDefaults.OffsetX = source.TileOffsetX;
		updated->TileDefaults.OffsetY = source.TileOffsetY;
		updated->TileDefaults.OffsetZ = source.TileOffsetZ;
		updated->TileDefaults.Transform.PivotX = source.TilePivotX;
		updated->TileDefaults.Transform.PivotY = source.TilePivotY;
		updated->TileDefaults.Transform.Rotation = source.TileRotation;
		updated->TileDefaults.Transform.HasPivot = source.TileHasPivot != 0;
		updated->TileDefaults.Transform.Displace = source.TileDisplace;
		updated->TileDefaults.Transform.Weight = source.TileWeight;
		updated->TileDefaults.Transform.DepthMultiplier =
			source.TileDepthMultiplier;
		updated->TileDefaults.Transform.SoftEdges =
			source.TileSoftEdges != 0;
		updated->TileDefaults.Transform.Density = source.TileDensity;
		updated->TileDefaults.Transform.Randomness = source.TileRandomness;
		// V2 has no explicit look payload, but its linear exposure is still part
		// of the frozen contract. Derive the compatibility look here so publishing
		// through the newer renderer does not silently reset that exposure.
		updated->PathLook = MakeLegacyPathLook(*updated);
		updated->Configured = true;

		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedProfileStorage = std::move(updated);
			StagedObjBumpMaps.clear();
			StagedBgTileBumpMaps.clear();
			StagedObjMaterialMaps.clear();
			StagedBgTileMaterialMaps.clear();
			StagedObjFaceMasks.clear();
			StagedBgTileFaceMasks.clear();
			StagedBgTileTransforms.clear();
			StagedModelAssets.clear();
			StagedBgTileModels.clear();
		} else {
			ProfileStorage = std::move(updated);
			ObjBumpMaps.clear();
			BgTileBumpMaps.clear();
			ObjMaterialMaps.clear();
			BgTileMaterialMaps.clear();
			ObjFaceMasks.clear();
			BgTileFaceMasks.clear();
			BgTileTransforms.clear();
			ModelAssets.clear();
			BgTileModels.clear();
			if(!RebuildGpuTileRegistryLocked()) {
				InvalidateGpuTileRegistryLocked();
			}
			ModelAssetRevision.fetch_add(1, std::memory_order_release);
			AdvanceProfileAssetRevision(ProfileRevisionCategory::All);
		}
		return true;
	}


	bool ConfigureProfileV3(
		const ProfileInteropConfigurationV3& source
	)
	{
		if(source.Version != 3 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV3) ||
			!IsValidPathTracing(source.VoxelPathTracing)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV2(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->VoxelPathTracing = source.VoxelPathTracing;
		updated->PathLook = MakeLegacyPathLook(*updated);
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV4(
		const ProfileInteropConfigurationV4& source
	)
	{
		if(source.Version != 4 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV4) ||
			!IsValidVisualEffects(source.VisualEffectsState)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV3(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->VisualEffectsState = source.VisualEffectsState;
		updated->PathLook = MakeLegacyPathLook(*updated);
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV5(
		const ProfileInteropConfigurationV5& source
	)
	{
		if(source.Version != 5 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV5) ||
			!IsValidPathQuality(source.PathQuality)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV4(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->PathQuality = source.PathQuality;
		updated->PathLook = MakeLegacyPathLook(*updated);
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV6(
		const ProfileInteropConfigurationV6& source
	)
	{
		if(source.Version != 6 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV6) ||
			!IsValidPathLook(source.PathLook)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV5(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->PathLook = source.PathLook;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV7(
		const ProfileInteropConfigurationV7& source
	)
	{
		if(source.Version != 7 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV7) ||
			!IsValidWorldAtmosphere(source.WorldAtmosphere)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV6(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->WorldAtmosphere = source.WorldAtmosphere;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV8(
		const ProfileInteropConfigurationV8& source
	)
	{
		if(source.Version != 8 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV8) ||
			!IsValidVisibilityOrdering(source.VisibilityOrdering)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV7(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->VisibilityOrdering = source.VisibilityOrdering;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV9(
		const ProfileInteropConfigurationV9& source
	)
	{
		if(source.Version != 9 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV9) ||
			!IsValidLayerOffsets(source.LayerOffsets)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV8(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->LayerOffsets = source.LayerOffsets;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV10(
		const ProfileInteropConfigurationV10& source
	)
	{
		if(source.Version != 10 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV10) ||
			!IsValidAdvancedLighting(source.AdvancedLighting)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV9(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->AdvancedLighting = source.AdvancedLighting;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV11(
		const ProfileInteropConfigurationV11& source
	)
	{
		if(source.Version != 11 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV11) ||
			(uint32_t)source.RuntimeMode >
				(uint32_t)ProfileRuntimeMode::Development ||
			source.Padding != 0) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV10(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->RuntimeMode = source.RuntimeMode;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV12(
		const ProfileInteropConfigurationV12& source
	)
	{
		const uint32_t scale = source.Supersampling.InternalResolutionScale;
		if(source.Version != 12 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV12) ||
			(scale != 1 && scale != 2 && scale != 4) ||
			(uint32_t)source.Supersampling.Filter >
				(uint32_t)DownsampleFilter::Nearest ||
			source.Supersampling.Padding0 != 0 ||
			source.Supersampling.Padding1 != 0) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV11(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) return false;
		auto updated = std::make_shared<ProfileConfiguration>(*StagedProfileStorage);
		updated->Supersampling = source.Supersampling;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	bool ConfigureProfileV13(
		const ProfileInteropConfigurationV13& source
	)
	{
		if(source.Version != 13 ||
			source.StructSize != sizeof(ProfileInteropConfigurationV13) ||
			!IsValidVolumetricLighting(source.VolumetricLighting)) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(ProfileMutex);
			if(!ProfileUpdateActive) return false;
		}
		if(!ConfigureProfileV12(source.Base)) return false;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!ProfileUpdateActive || StagedProfileStorage == nullptr) {
			return false;
		}
		auto updated = std::make_shared<ProfileConfiguration>(
			*StagedProfileStorage
		);
		updated->VolumetricLighting = source.VolumetricLighting;
		StagedProfileStorage = std::move(updated);
		return true;
	}

	void ClearProfileConfiguration()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		ProfileUpdateActive = false;
		ClearStagedProfile();
		ProfileStorage = std::make_shared<ProfileConfiguration>();
		ObjBumpMaps.clear();
		BgTileBumpMaps.clear();
		ObjMaterialMaps.clear();
		BgTileMaterialMaps.clear();
		ObjFaceMasks.clear();
		BgTileFaceMasks.clear();
		BgTileTransforms.clear();
		ModelAssets.clear();
		BgTileModels.clear();
		if(!RebuildGpuTileRegistryLocked()) {
			InvalidateGpuTileRegistryLocked();
		}
		ModelAssetRevision.fetch_add(1, std::memory_order_release);
		AdvanceProfileAssetRevision(ProfileRevisionCategory::All);
	}

	void SetLiveCameraOverride(const Camera* camera)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto updated = std::make_shared<ProfileConfiguration>(*ProfileStorage);
		if(camera != nullptr && IsValidCamera(*camera)) {
			updated->LiveCameraOverride = *camera;
			updated->HasLiveCameraOverride = true;
		} else {
			updated->HasLiveCameraOverride = false;
		}
		ProfileStorage = std::move(updated);
		// Camera overrides affect lighting/projection state but not authored
		// voxel geometry or material maps.
		AdvanceProfileAssetRevision(ProfileRevisionCategory::Lighting);
	}

	void SetLiveLightingOverride(const Lighting* lighting)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto updated = std::make_shared<ProfileConfiguration>(*ProfileStorage);
		if(lighting != nullptr && IsValidLighting(*lighting)) {
			updated->LiveLightingOverride = *lighting;
			updated->HasLiveLightingOverride = true;
		} else {
			updated->HasLiveLightingOverride = false;
		}
		ProfileStorage = std::move(updated);
		// Lighting overrides only invalidate cached presentation state. Authored
		// geometry and material maps remain reusable while sliders are dragged.
		AdvanceProfileAssetRevision(ProfileRevisionCategory::Lighting);
	}

	std::shared_ptr<const ProfileConfiguration> GetProfileConfiguration()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		return ProfileStorage;
	}

	uint64_t GetProfileAssetRevision()
	{
		return ProfileAssetRevision.load(std::memory_order_acquire);
	}

	ProfileRevisionSnapshot GetProfileRevisionSnapshot()
	{
		ProfileRevisionSnapshot snapshot;
		snapshot.Geometry = ProfileGeometryRevision.load(std::memory_order_acquire);
		snapshot.Material = ProfileMaterialRevision.load(std::memory_order_acquire);
		snapshot.Lighting = ProfileLightingRevision.load(std::memory_order_acquire);
		return snapshot;
	}

	ProfileFrameSnapshot GetProfileFrameSnapshot()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		ProfileFrameSnapshot snapshot;
		snapshot.Configuration = ProfileStorage;
		// Every publisher changes ProfileStorage/assets and advances its category
		// revisions while holding this same mutex, so relaxed reads are sufficient
		// here and cannot pair the pointer with a different transaction.
		snapshot.Revisions.Geometry =
			ProfileGeometryRevision.load(std::memory_order_relaxed);
		snapshot.Revisions.Material =
			ProfileMaterialRevision.load(std::memory_order_relaxed);
		snapshot.Revisions.Lighting =
			ProfileLightingRevision.load(std::memory_order_relaxed);
		return snapshot;
	}


}
