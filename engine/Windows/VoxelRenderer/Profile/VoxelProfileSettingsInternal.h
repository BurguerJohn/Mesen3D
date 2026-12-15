#pragma once

#include "VoxelProfileSettings.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include <unordered_map>

namespace VoxelRenderer::ProfileInternal
{
	extern std::mutex ProfileMutex;
	extern std::shared_ptr<const ProfileConfiguration> ProfileStorage;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileObjBumpMap>>
		ObjBumpMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileBackgroundBumpMap>>
		BgTileBumpMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileMaterialMap>>
		ObjMaterialMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileMaterialMap>>
		BgTileMaterialMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileFaceMaskMap>>
		ObjFaceMasks;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileFaceMaskMap>>
		BgTileFaceMasks;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileTileTransform>>
		BgTileTransforms;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileModelAsset>>
		ModelAssets;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileTileModel>>
		BgTileModels;

	extern bool ProfileUpdateActive;
	extern std::shared_ptr<const ProfileConfiguration> StagedProfileStorage;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileObjBumpMap>>
		StagedObjBumpMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileBackgroundBumpMap>>
		StagedBgTileBumpMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileMaterialMap>>
		StagedObjMaterialMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileMaterialMap>>
		StagedBgTileMaterialMaps;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileFaceMaskMap>>
		StagedObjFaceMasks;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileFaceMaskMap>>
		StagedBgTileFaceMasks;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileTileTransform>>
		StagedBgTileTransforms;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileModelAsset>>
		StagedModelAssets;
	extern std::unordered_map<uint64_t, std::shared_ptr<const ProfileTileModel>>
		StagedBgTileModels;

	extern std::atomic<uint64_t> ProfileAssetRevision;
	extern std::atomic<uint64_t> ProfileGeometryRevision;
	extern std::atomic<uint64_t> ProfileMaterialRevision;
	extern std::atomic<uint64_t> ProfileLightingRevision;
	extern std::atomic<uint64_t> ModelAssetRevision;
	extern std::unique_ptr<GpuTileAssetRegistry> GpuTileRegistry;
	extern std::shared_ptr<const GpuTileAssetRegistrySnapshot>
		GpuTileRegistrySnapshot;
	extern bool GpuTileAssetUpdateActive;
	extern std::set<uint64_t> GpuTileAssetUpdateSignatures;
	extern std::set<uint64_t> GpuTileAssetUpdateObjSignatures;
	extern bool GpuTileAssetUpdateGeometry;
	extern bool GpuTileAssetUpdateMaterial;
	extern bool GpuTileAssetUpdateModels;
	extern std::atomic<uint64_t> GpuTileFrameSerial;
	extern std::atomic<bool> GpuTileRetirementPending;

	enum class ProfileRevisionCategory
	{
		Geometry,
		Material,
		Lighting,
		All
	};

	void AdvanceProfileAssetRevision(ProfileRevisionCategory category);
	void AdvanceProfileAssetRevisions(
		bool geometry,
		bool material,
		bool lighting = false
	);
	void ClearStagedProfile();
	bool IsValidCamera(const Camera& camera);
	bool IsValidLighting(const Lighting& lighting);
	bool IsValidPathTracing(const PathTracing& settings);
	bool IsValidVisualEffects(const VisualEffects& settings);
	bool IsValidPathQuality(const PathQualitySettings& settings);
	bool IsValidPathLook(const PathLookSettings& settings);
	bool IsValidWorldAtmosphere(const WorldAtmosphereSettings& settings);
	bool IsValidVisibilityOrdering(
		const VisibilityOrderingSettings& settings
	);
	bool IsValidLayerOffsets(const LayerOffsetsSettings& settings);
	bool IsValidAdvancedLighting(
		const AdvancedLightingSettings& settings
	);
	bool IsValidVolumetricLighting(
		const VolumetricLightingSettings& settings
	);
	void InvalidateGpuTileRegistryLocked();
	bool RebuildGpuTileRegistryLocked();
	bool UpdateGpuTileSourceLocked(
		uint64_t signature,
		bool publishSnapshot = true
	);
	bool UpdateGpuObjSourcesLocked(
		uint64_t signature,
		bool publishSnapshot = true
	);
	bool PublishGpuTileSnapshotLocked(GpuTileAssetRegistry& registry);
	bool PublishOrQueueGpuTileSourceLocked(
		uint64_t signature,
		ProfileRevisionCategory category
	);
}
