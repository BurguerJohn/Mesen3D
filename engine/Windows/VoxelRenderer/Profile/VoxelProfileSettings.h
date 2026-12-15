#pragma once

#include "../Runtime/VoxelRenderTypes.h"
#include "../Compact/GpuTileAssetRegistry.h"
#include <array>
#include <memory>
#include <stdint.h>
#include <vector>

namespace VoxelRenderer
{
	struct ProfileBackgroundBumpMap
	{
		uint32_t Width = 0;
		uint32_t Height = 0;
		std::vector<float> Depths;
	};

	struct ProfileObjBumpMap : ProfileBackgroundBumpMap
	{
		uint64_t Signature = 0;
	};

	struct ProfileMaterialMap
	{
		uint64_t Signature = 0;
		uint32_t Width = 0;
		uint32_t Height = 0;
		std::vector<uint32_t> PackedValues;
	};

	// Per-texel six-bit surface topology compiled when an authored element is
	// saved. Bits are top, north, east, south, west, and bottom. A zero mask is
	// reserved for the renderer's safe all-faces fallback.
	struct ProfileFaceMaskMap
	{
		uint64_t Signature = 0;
		uint32_t Width = 0;
		uint32_t Height = 0;
		std::vector<uint8_t> Masks;
	};

	struct ProfileTileTransform
	{
		float PivotX = 0.0f;
		float PivotY = 0.0f;
		float Rotation = 0.0f;
		bool HasPivot = false;
		float Displace = 0.0f;
		float Weight = 0.0f;
		float DepthMultiplier = 1.0f;
		bool SoftEdges = false;
		uint32_t Density = 1;
		float Randomness = 0.0f;
	};

	struct ProfileModelVertex
	{
		float Position[3] = {};
		float Normal[3] = {};
		float Uv[2] = {};
	};

	static_assert(sizeof(ProfileModelVertex) == 32, "Profile model vertices must retain their managed/native ABI");

	struct ProfileModelAsset
	{
		uint64_t AssetId = 0;
		uint32_t TextureWidth = 0;
		uint32_t TextureHeight = 0;
		std::vector<ProfileModelVertex> Vertices;
		std::vector<uint8_t> TextureRgba;
	};

	struct ProfileTileModel
	{
		uint64_t AssetId = 0;
		float ClipOffsetX = 0.0f;
		float ClipOffsetY = 0.0f;
		float Translation[3] = {};
		float RotationDegrees[3] = {};
		float Scale = 1.0f;
	};

	struct ProfileTileDefaults
	{
		float Depth = 1.0f;
		uint32_t PackedMaterial = 0x00BF0000U;
		float OffsetX = 0.0f;
		float OffsetY = 0.0f;
		float OffsetZ = 0.0f;
		ProfileTileTransform Transform = {};
	};

	// Stable managed/native ABI for one complete profile-settings publication.
	// Version and StructSize reject stale binaries instead of interpreting a
	// partially compatible argument list.
	struct ProfileInteropConfigurationV2
	{
		uint32_t Version = 2;
		uint32_t StructSize = 224;
		Camera GlobalCamera = {};
		Lighting GlobalLighting = {};
		uint32_t CurvedVoxels = 0;
		float DefaultObjDepth = 1.0f;
		float DefaultObjOffsetX = 0.0f;
		float DefaultObjOffsetY = 0.0f;
		float DefaultObjOffsetZ = 0.0f;
		float TileDepth = 1.0f;
		uint32_t TilePackedMaterial = 0x00BF0000U;
		float TileOffsetX = 0.0f;
		float TileOffsetY = 0.0f;
		float TileOffsetZ = 0.0f;
		float TilePivotX = 0.0f;
		float TilePivotY = 0.0f;
		float TileRotation = 0.0f;
		uint32_t TileHasPivot = 0;
		float TileDisplace = 0.0f;
		float TileWeight = 0.0f;
		float TileDepthMultiplier = 1.0f;
		uint32_t TileSoftEdges = 0;
		uint32_t TileDensity = 1;
		float TileRandomness = 0.0f;
		uint32_t AntiAliasingSamples = 1;
	};

	static_assert(
		sizeof(ProfileInteropConfigurationV2) == 224,
		"ProfileInteropConfigurationV2 must retain its managed/native ABI"
	);

	// V3 wraps the frozen V2 payload instead of extending it in place. This lets
	// a stale managed frontend fail on the explicit outer version/size while the
	// native V2 entry point remains valid for older builds.
	struct ProfileInteropConfigurationV3
	{
		uint32_t Version = 3;
		uint32_t StructSize = 264;
		ProfileInteropConfigurationV2 Base = {};
		PathTracing VoxelPathTracing = {};
	};

	static_assert(
		sizeof(ProfileInteropConfigurationV3) == 264,
		"ProfileInteropConfigurationV3 must retain its managed/native ABI"
	);

	// V4 keeps the complete V3 publication frozen and appends presentation-only
	// settings. This is intentionally one atomic profile transaction: no frame
	// can observe half of a color-grade/environment edit.
	struct ProfileInteropConfigurationV4
	{
		uint32_t Version = 4;
		uint32_t StructSize = 448;
		ProfileInteropConfigurationV3 Base = {};
		VisualEffects VisualEffectsState = {};
	};

	static_assert(
		sizeof(ProfileInteropConfigurationV4) == 448,
		"ProfileInteropConfigurationV4 must retain its managed/native ABI"
	);

	// V5 wraps the complete frozen V4 transaction. Adaptive quality and the two
	// path-only presentation controls are appended without changing any V2-V4
	// entry point or layout.
	struct ProfileInteropConfigurationV5
	{
		uint32_t Version = 5;
		uint32_t StructSize = 488;
		ProfileInteropConfigurationV4 Base = {};
		PathQualitySettings PathQuality = {};
	};

	static_assert(
		sizeof(ProfileInteropConfigurationV5) == 488,
		"ProfileInteropConfigurationV5 must retain its managed/native ABI"
	);

	// V6 wraps V5 unchanged.  The four schema-19 look controls deliberately do
	// not reuse padding or reinterpret any older field.
	struct ProfileInteropConfigurationV6
	{
		uint32_t Version = 6;
		uint32_t StructSize = 512;
		ProfileInteropConfigurationV5 Base = {};
		PathLookSettings PathLook = {};
	};

	static_assert(
		sizeof(ProfileInteropConfigurationV6) == 512,
		"ProfileInteropConfigurationV6 must retain its managed/native ABI"
	);

	// V7 wraps the complete frozen V6 transaction and appends the schema-20
	// world-atmosphere controls without consuming older padding.
	struct ProfileInteropConfigurationV7
	{
		uint32_t Version = 7;
		uint32_t StructSize = 568;
		ProfileInteropConfigurationV6 Base = {};
		WorldAtmosphereSettings WorldAtmosphere = {};
	};

	static_assert(
		sizeof(ProfileInteropConfigurationV7) == 568,
		"ProfileInteropConfigurationV7 must retain its managed/native ABI"
	);

	// V8 wraps the complete frozen V7 transaction and appends schema-21 primary
	// visibility ordering without changing any older entry point or padding.
	struct ProfileInteropConfigurationV8
	{
		uint32_t Version = 8;
		uint32_t StructSize = 592;
		ProfileInteropConfigurationV7 Base = {};
		VisibilityOrderingSettings VisibilityOrdering = {};
	};

	static_assert(
		sizeof(ProfileInteropConfigurationV8) == 592,
		"ProfileInteropConfigurationV8 must retain its managed/native ABI"
	);
	static_assert(offsetof(ProfileInteropConfigurationV8, Base) == 8,
		"ProfileInteropConfigurationV8 must wrap V7 at byte 8");
	static_assert(
		offsetof(ProfileInteropConfigurationV8, VisibilityOrdering) == 576,
		"ProfileInteropConfigurationV8 visibility block must begin at byte 576"
	);

	// V9 appends five profile-wide layer translations. V8 and every older
	// publisher remain frozen and therefore receive neutral zero offsets.
	struct ProfileInteropConfigurationV9
	{
		uint32_t Version = 9;
		uint32_t StructSize = 680;
		ProfileInteropConfigurationV8 Base = {};
		LayerOffsetsSettings LayerOffsets = {};
	};

	static_assert(sizeof(ProfileInteropConfigurationV9) == 680,
		"ProfileInteropConfigurationV9 must retain its managed/native ABI");
	static_assert(offsetof(ProfileInteropConfigurationV9, Base) == 8,
		"ProfileInteropConfigurationV9 must wrap V8 at byte 8");
	static_assert(offsetof(ProfileInteropConfigurationV9, LayerOffsets) == 600,
		"ProfileInteropConfigurationV9 layer offsets must begin at byte 600");

	// V10 wraps the complete frozen V9 publication and appends schema-23 local
	// emissive lighting and aerial-perspective controls. Older publishers keep
	// the neutral defaults from ProfileConfiguration.
	struct ProfileInteropConfigurationV10
	{
		uint32_t Version = 10;
		uint32_t StructSize = 720;
		ProfileInteropConfigurationV9 Base = {};
		AdvancedLightingSettings AdvancedLighting = {};
	};

	static_assert(sizeof(ProfileInteropConfigurationV10) == 720,
		"ProfileInteropConfigurationV10 must retain its managed/native ABI");
	static_assert(offsetof(ProfileInteropConfigurationV10, Base) == 8,
		"ProfileInteropConfigurationV10 must wrap V9 at byte 8");
	static_assert(offsetof(ProfileInteropConfigurationV10, AdvancedLighting) == 688,
		"ProfileInteropConfigurationV10 lighting block must begin at byte 688");

	// V11 appends the profile's recovery policy without changing any frozen
	// publisher. Older native clients remain production-safe by default.
	struct ProfileInteropConfigurationV11
	{
		uint32_t Version = 11;
		uint32_t StructSize = 736;
		ProfileInteropConfigurationV10 Base = {};
		ProfileRuntimeMode RuntimeMode = ProfileRuntimeMode::Production;
		uint32_t Padding = 0;
	};

	static_assert(sizeof(ProfileInteropConfigurationV11) == 736,
		"ProfileInteropConfigurationV11 must retain its managed/native ABI");
	static_assert(offsetof(ProfileInteropConfigurationV11, Base) == 8,
		"ProfileInteropConfigurationV11 must wrap V10 at byte 8");
	static_assert(offsetof(ProfileInteropConfigurationV11, RuntimeMode) == 728,
		"ProfileInteropConfigurationV11 runtime mode must begin at byte 728");

	// V12 appends schema-28 internal raster scaling and final reduction policy.
	// V11 remains frozen so older managed publishers retain exact 1x behavior.
	struct ProfileInteropConfigurationV12
	{
		uint32_t Version = 12;
		uint32_t StructSize = 760;
		ProfileInteropConfigurationV11 Base = {};
		SupersamplingSettings Supersampling = {};
	};

	static_assert(sizeof(ProfileInteropConfigurationV12) == 760,
		"ProfileInteropConfigurationV12 must retain its managed/native ABI");
	static_assert(offsetof(ProfileInteropConfigurationV12, Base) == 8,
		"ProfileInteropConfigurationV12 must wrap V11 at byte 8");
	static_assert(offsetof(ProfileInteropConfigurationV12, Supersampling) == 744,
		"ProfileInteropConfigurationV12 supersampling must begin at byte 744");

	// V13 wraps the frozen server V12 transaction and appends schema-29
	// volumetric lighting. Every V2-V12 publisher keeps the neutral disabled
	// volumetric default from ProfileConfiguration.
	struct ProfileInteropConfigurationV13
	{
		uint32_t Version = 13;
		uint32_t StructSize = 800;
		ProfileInteropConfigurationV12 Base = {};
		VolumetricLightingSettings VolumetricLighting = {};
	};

	static_assert(sizeof(ProfileInteropConfigurationV13) == 800,
		"ProfileInteropConfigurationV13 must retain its managed/native ABI");
	static_assert(offsetof(ProfileInteropConfigurationV13, Base) == 8,
		"ProfileInteropConfigurationV13 must wrap V12 at byte 8");
	static_assert(offsetof(ProfileInteropConfigurationV13,
		VolumetricLighting) == 768,
		"ProfileInteropConfigurationV13 volumetric block must begin at byte 768");

	struct ProfileConfiguration
	{
		Camera GlobalCamera = {};
		Lighting GlobalLighting = {};
		uint32_t AntiAliasingSamples = 1;
		SupersamplingSettings Supersampling = {};
		PathTracing VoxelPathTracing = {};
		VisualEffects VisualEffectsState = {};
		PathQualitySettings PathQuality = {};
		PathLookSettings PathLook = {};
		WorldAtmosphereSettings WorldAtmosphere = {};
		VisibilityOrderingSettings VisibilityOrdering = {};
		LayerOffsetsSettings LayerOffsets = {};
		AdvancedLightingSettings AdvancedLighting = {};
		VolumetricLightingSettings VolumetricLighting = {};
		ProfileRuntimeMode RuntimeMode = ProfileRuntimeMode::Production;
		bool CurvedVoxels = false;
		float DefaultObjDepth = 1.0f;
		float DefaultObjOffsetX = 0.0f;
		float DefaultObjOffsetY = 0.0f;
		float DefaultObjOffsetZ = 0.0f;
		ProfileTileDefaults TileDefaults = {};
		bool Configured = false;
		bool HasLiveCameraOverride = false;
		Camera LiveCameraOverride = {};
		bool HasLiveLightingOverride = false;
		Lighting LiveLightingOverride = {};
	};

	// Independent authoring revisions let consumers invalidate only the cache
	// category affected by an editor change. The aggregate asset revision is
	// retained for callers that need one publication token.
	struct ProfileRevisionSnapshot
	{
		uint64_t Geometry = 1;
		uint64_t Material = 1;
		uint64_t Lighting = 1;
	};

	// Configuration and category revisions captured while ProfileMutex is held.
	// This keeps the immutable configuration pointer paired with the transaction
	// that published it. Camera/lighting-only changes are deliberately not
	// build-critical: they can be applied to completed geometry at publication.
	struct ProfileFrameSnapshot
	{
		std::shared_ptr<const ProfileConfiguration> Configuration;
		ProfileRevisionSnapshot Revisions = {};
	};

	inline bool HasBuildCriticalProfileChange(
		const ProfileRevisionSnapshot& before,
		const ProfileRevisionSnapshot& after
	)
	{
		return before.Geometry != after.Geometry ||
			before.Material != after.Material;
	}

	bool ConfigureProfileV2(const ProfileInteropConfigurationV2& configuration);
	bool ConfigureProfileV3(const ProfileInteropConfigurationV3& configuration);
	bool ConfigureProfileV4(const ProfileInteropConfigurationV4& configuration);
	bool ConfigureProfileV5(const ProfileInteropConfigurationV5& configuration);
	bool ConfigureProfileV6(const ProfileInteropConfigurationV6& configuration);
	bool ConfigureProfileV7(const ProfileInteropConfigurationV7& configuration);
	bool ConfigureProfileV8(const ProfileInteropConfigurationV8& configuration);
	bool ConfigureProfileV9(const ProfileInteropConfigurationV9& configuration);
	bool ConfigureProfileV10(const ProfileInteropConfigurationV10& configuration);
	bool ConfigureProfileV11(const ProfileInteropConfigurationV11& configuration);
	bool ConfigureProfileV12(const ProfileInteropConfigurationV12& configuration);
	bool ConfigureProfileV13(const ProfileInteropConfigurationV13& configuration);
	bool BeginProfileUpdate();
	bool CommitProfileUpdate();
	void CancelProfileUpdate();
	bool BeginGpuTileAssetUpdate();
	bool CommitGpuTileAssetUpdate();
	void ClearProfileConfiguration();
	bool ConfigureObjBumpMap(uint64_t signature, uint32_t width, uint32_t height, const float* depths, uint32_t count);
	std::shared_ptr<const ProfileObjBumpMap> GetObjBumpMap(uint64_t signature);
	bool ConfigureBgTileBumpMap(uint64_t signature, uint32_t width, uint32_t height, const float* depths, uint32_t count);
	std::shared_ptr<const ProfileBackgroundBumpMap> GetBgTileBumpMap(uint64_t signature);
	void GetBgTileAssets(
		uint64_t signature,
		std::shared_ptr<const ProfileBackgroundBumpMap>& bumpMap,
		std::shared_ptr<const ProfileMaterialMap>& materialMap,
		std::shared_ptr<const ProfileTileTransform>& transform
	);
	bool ConfigureBgTileTransform(
		uint64_t signature,
		float pivotX,
		float pivotY,
		float rotation,
		bool hasPivot,
		float displace,
		float weight,
		float depthMultiplier,
		bool softEdges,
		uint32_t density,
		float randomness
	);
	bool ConfigureModelAsset(
		uint64_t assetId,
		const ProfileModelVertex* vertices,
		uint32_t vertexCount,
		uint32_t textureWidth,
		uint32_t textureHeight,
		const uint8_t* textureRgba,
		uint32_t textureByteCount
	);
	std::shared_ptr<const ProfileModelAsset> GetModelAsset(uint64_t assetId);
	uint64_t GetModelAssetRevision();
	bool ConfigureBgTileModel(
		uint64_t signature,
		uint64_t assetId,
		float clipOffsetX,
		float clipOffsetY,
		float translationX,
		float translationY,
		float translationZ,
		float rotationX,
		float rotationY,
		float rotationZ,
		float scale
	);
	std::shared_ptr<const ProfileTileModel> GetBgTileModel(uint64_t signature);
	bool ConfigureObjMaterialMap(uint64_t signature, uint32_t width, uint32_t height, const uint32_t* values, uint32_t count);
	bool ConfigureObjFaceMasks(uint64_t signature, uint32_t width, uint32_t height, const uint8_t* masks, uint32_t count);
	std::shared_ptr<const ProfileFaceMaskMap> GetObjFaceMasks(uint64_t signature);
	std::shared_ptr<const ProfileMaterialMap> GetObjMaterialMap(uint64_t signature);
	void GetObjAssets(
		uint64_t signature,
		std::shared_ptr<const ProfileObjBumpMap>& bumpMap,
		std::shared_ptr<const ProfileMaterialMap>& materialMap
	);
	bool ConfigureBgTileMaterialMap(uint64_t signature, uint32_t width, uint32_t height, const uint32_t* values, uint32_t count);
	bool ConfigureBgTileFaceMasks(uint64_t signature, uint32_t width, uint32_t height, const uint8_t* masks, uint32_t count);
	std::shared_ptr<const ProfileFaceMaskMap> GetBgTileFaceMasks(uint64_t signature);
	std::shared_ptr<const ProfileMaterialMap> GetBgTileMaterialMap(uint64_t signature);
	void SetLiveCameraOverride(const Camera* camera);
	void SetLiveLightingOverride(const Lighting* lighting);
	std::shared_ptr<const ProfileConfiguration> GetProfileConfiguration();
	uint64_t GetProfileAssetRevision();
	ProfileRevisionSnapshot GetProfileRevisionSnapshot();
	ProfileFrameSnapshot GetProfileFrameSnapshot();
	std::shared_ptr<const GpuTileAssetRegistrySnapshot>
		GetGpuTileAssetRegistrySnapshot();
	GpuTileAssetRegistryStats GetGpuTileAssetRegistryStats();
	// Advances the renderer's process-monotonic publication clock and performs
	// non-blocking reclamation of CPU registry slots that survived the complete
	// in-flight window. Safe to call once at each BuildFrame boundary.
	void AdvanceGpuTileRegistryFrame();
	bool CollectGpuTileAssetRetired(uint64_t completedFrameSerial);
}
