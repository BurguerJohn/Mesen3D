#pragma once

#include <cstddef>
#include <cstdint>

namespace VoxelRenderer
{
	struct CompactGpuTileFramePacket;
	struct GpuTileAssetRegistrySnapshot;
	struct GpuTileColorLookupSnapshot;

	enum class BackendMode : uint32_t
	{
		Original2D = 0,
		Cuboids = 1
	};

	// Kept in the interop ABI so older frontends and profiles remain loadable.
	// Cuboids are block-only now, so both legacy values resolve to hard faces.
	enum class EdgeMode : uint32_t
	{
		HardEdges = 0,
		SoftEdges = 1
	};

	// Retained capture metadata for inspector/export diagnostics and optional
	// primary-visibility ordering. Lighting rays always keep geometric depth.
	constexpr uint32_t MetadataCompositionPriorityShift = 16;
	constexpr uint32_t MetadataCompositionPriorityMask = 0x0FU << MetadataCompositionPriorityShift;
	constexpr uint32_t MetadataBackgroundLayerShift = 20;
	constexpr uint32_t MetadataBackgroundLayerMask = 0x07U << MetadataBackgroundLayerShift;
	// Retained legacy profile bits. Block-only rendering deliberately ignores
	// the former soft-edge normal override.
	constexpr uint32_t MetadataTileEdgeModeValidFlag = 0x00000010U;
	constexpr uint32_t MetadataTileSoftEdgesFlag = 0x00000020U;
	// Density > 1 emits several independent cuboids inside one SNES pixel.
	// Every generated cell remains an independent rectangular block.
	constexpr uint32_t MetadataDensitySubvoxelFlag = 0x20000000U;
	constexpr uint8_t MetadataUnknownBackgroundLayer = 0xFF;
	constexpr uint8_t MetadataBackdropLayer = 4;
	constexpr uint32_t MetadataObjFlag = 0x40000000U;
	constexpr uint32_t MetadataBackgroundFlag = 0x80000000U;

	constexpr uint8_t VoxelFaceTop = 1U << 0;
	constexpr uint8_t VoxelFaceNorth = 1U << 1;
	constexpr uint8_t VoxelFaceEast = 1U << 2;
	constexpr uint8_t VoxelFaceSouth = 1U << 3;
	constexpr uint8_t VoxelFaceWest = 1U << 4;
	constexpr uint8_t VoxelFaceBottom = 1U << 5;
	constexpr uint8_t VoxelAllFaces =
		VoxelFaceTop | VoxelFaceNorth | VoxelFaceEast |
		VoxelFaceSouth | VoxelFaceWest | VoxelFaceBottom;

	constexpr uint32_t EncodeCompositionPriority(uint8_t priority)
	{
		return ((uint32_t)priority & 0x0FU) << MetadataCompositionPriorityShift;
	}

	constexpr uint32_t EncodeBackgroundLayer(uint8_t layer)
	{
		return layer <= MetadataBackdropLayer
			? ((uint32_t)layer + 1U) <<
				MetadataBackgroundLayerShift
			: 0;
	}

	constexpr uint8_t DecodeBackgroundLayer(uint32_t metadata)
	{
		const uint8_t encoded = (uint8_t)(
			(metadata & MetadataBackgroundLayerMask) >>
				MetadataBackgroundLayerShift
		);
		return encoded >= 1 &&
				encoded <= MetadataBackdropLayer + 1
			? encoded - 1
			: MetadataUnknownBackgroundLayer;
	}

	constexpr bool IsBackgroundMetadata(uint32_t metadata)
	{
		return (metadata & MetadataBackgroundFlag) != 0;
	}

	constexpr bool IsObjMetadata(uint32_t metadata)
	{
		return (metadata & MetadataObjFlag) != 0;
	}

	enum class RenderPath : uint8_t
	{
		Disabled,
		Instanced
	};

	struct alignas(16) GpuVoxelInstance
	{
		float Position[3] = {};
		float SizeX = 1.0f;
		float SizeY = 1.0f;
		float SizeZ = 1.0f;
		uint32_t PaletteReference = 0;
		uint32_t PackedColor = 0;
		uint32_t Metadata = 0;
		uint32_t DebugId = 0;
		// Bytes: reflectivity, emission, roughness, material flags.
		uint32_t PackedMaterial = 0x00BF0000U;
		// Low six bits contain the compiled visible-face mask. Compact expansion
		// also stores density subIndex in bits 8..15 and density in bits 16..19 so
		// every subvoxel from one source pixel keeps deterministic identity.
		// Zero remains a safe legacy fallback meaning all six faces.
		uint32_t MaterialId = 0;
		// Rigid 8x8 tile hinge around the world X axis. PivotY/PivotZ define
		// the axis and Sin/Cos encode the authored 0..90 degree rotation.
		float HingePivotY = 0.0f;
		float HingePivotZ = 0.0f;
		float HingeSin = 0.0f;
		float HingeCos = 1.0f;
		// Signed offsets from the column's scalar top plane, ordered
		// north-west, north-east, south-east, south-west. Adjacent cells
		// publish the same averaged value at a shared vertex, producing a
		// continuous heightmap surface while the bottom remains planar.
		float TopCornerOffsets[4] = {};
	};

	static_assert(sizeof(GpuVoxelInstance) == 80, "GPU heightmap-cell instances must retain their shader ABI");

	struct GpuModelSliceInstance
	{
		uint64_t AssetId = 0;
		uint32_t Metadata = 0;
		uint32_t DebugId = 0;
		// Row-major local-model to SNES world transform, including translation.
		float TransformRow0[4] = {};
		float TransformRow1[4] = {};
		float TransformRow2[4] = {};
		// Absolute world-space minX, maxX, minY, maxY for the owning 8x8 tile.
		float ClipRect[4] = {};
	};

	static_assert(sizeof(GpuModelSliceInstance) == 80, "GPU model slices must retain their shader ABI");

	struct GeneratedFrameInfo
	{
		uint32_t BackgroundInstanceCount = 0;
		uint32_t Reserved = 0;
		uint64_t BackgroundGeometryRevision = 0;
		uint64_t BackgroundAttributeRevision = 0;
		uint64_t BackgroundContentRevision = 0;

		bool IsEmpty() const
		{
			return
				BackgroundInstanceCount == 0 &&
				Reserved == 0 &&
				BackgroundGeometryRevision == 0 &&
				BackgroundAttributeRevision == 0 &&
				BackgroundContentRevision == 0;
		}

		bool TryGetObjectRange(
			size_t instanceCount,
			size_t& objectOffset,
			size_t& objectCount
		) const
		{
			if(Reserved != 0 ||
				BackgroundGeometryRevision == 0 ||
				BackgroundAttributeRevision == 0 ||
				BackgroundContentRevision == 0 ||
				BackgroundInstanceCount > instanceCount) {
				objectOffset = 0;
				objectCount = 0;
				return false;
			}
			objectOffset = BackgroundInstanceCount;
			objectCount = instanceCount - objectOffset;
			return true;
		}
	};

	static_assert(
		sizeof(GeneratedFrameInfo) == 32,
		"Generated frame revisions must retain their compact native layout"
	);

	struct Camera
	{
		float YawDegrees = -8.0f;
		float PitchDegrees = 65.0f;
		float FieldOfViewDegrees = 50.0f;
		float Distance = 300.0f;
		float NearPlane = 1.0f;
		float FarPlane = 512.0f;
		float TargetX = 128.0f;
		float TargetY = 112.0f;
		float TargetZ = 0.0f;
	};

	struct Lighting
	{
		float DirectionX = -0.75f;
		float DirectionY = -1.0f;
		float DirectionZ = -0.5f;
		float DirectionalIntensity = 1.0f;
		float DirectionalColorR = 1.0f;
		float DirectionalColorG = 1.0f;
		float DirectionalColorB = 1.0f;
		float AmbientIntensity = 1.0f;
		float AmbientColorR = 0.5f;
		float AmbientColorG = 0.5f;
		float AmbientColorB = 0.5f;
		float EmissionIntensity = 1.5f;
		float CameraLightColorR = 1.0f;
		float CameraLightColorG = 0.95f;
		float CameraLightColorB = 0.88f;
		float CameraLightIntensity = 0.0f;
		float CameraLightRange = 512.0f;
		float Exposure = 1.0f;
		float GiIntensity = 0.9f;
		uint32_t GiEnabled = 1;
		uint32_t Padding0[2] = {};
		float TransmissionIntensity = 2.0f;
		uint32_t Padding1 = 0;
	};

	static_assert(sizeof(Lighting) == 96, "Lighting must retain its native profile ABI");
	static_assert(offsetof(Lighting, TransmissionIntensity) == 88, "Transmission intensity must retain its native profile ABI offset");

	// Frozen authoring block retained by the native profile ABI. Enhanced Cuboids
	// uses TraceAtSnesResolution as its internal HDR-surface gate; transport
	// samples, bounces and history are neutralized by presentation policy.
	struct PathTracing
	{
		uint32_t Enabled = 0;
		uint32_t SamplesPerPixel = 1;
		uint32_t DiffuseBounces = 1;
		uint32_t ReflectionBounces = 1;
		uint32_t HistoryFrames = 16;
		float Intensity = 1.0f;
		uint32_t TraceAtSnesResolution = 1;
		uint32_t Padding = 0;
	};

	static_assert(sizeof(PathTracing) == 32,
		"Path tracing settings must retain their native profile ABI");

	enum class PathQualityMode : uint32_t
	{
		Manual = 0,
		Auto = 1
	};

	enum class PathQualityTier : uint32_t
	{
		Safe = 0,
		Balanced = 1,
		High = 2,
		Ultra = 3
	};

	// Frozen V5 compatibility block. Only GTAO direct strength and edge upsample
	// sharpness remain active; adaptive transport quality is retired.
	struct PathQualitySettings
	{
		uint32_t QualityMode = (uint32_t)PathQualityMode::Manual;
		float TargetGpuMilliseconds = 12.5f;
		uint32_t MinimumQualityTier = (uint32_t)PathQualityTier::Safe;
		uint32_t MaximumQualityTier = (uint32_t)PathQualityTier::Ultra;
		float GtaoDirectStrength = 0.30f;
		float PathUpsampleSharpness = 0.20f;
		uint32_t Padding[2] = {};
	};

	static_assert(sizeof(PathQualitySettings) == 32,
		"Path quality settings must retain their V5 native profile ABI");

	// Schema-19 separates the artistic path contributions that were previously
	// multiplexed through PathTracing::Intensity.  This packet is appended by
	// the V6 profile ABI; legacy publishers receive an equivalent normalized
	// packet at the native profile boundary.
	struct PathLookSettings
	{
		float TracedDiffuseIntensity = 1.0f;
		float TracedReflectionIntensity = 1.0f;
		float ContactShadowStrength = 0.60f;
		float ExposureCompensationEv = 0.0f;
	};

	static_assert(sizeof(PathLookSettings) == 16,
		"Path look settings must retain their V6 native profile ABI");

	// Frozen V7 compatibility block. Projected atmospheric shadows are retired;
	// the emission-flicker fields and their shared spatial seed remain active.
	struct WorldAtmosphereSettings
	{
		uint32_t AtmosphericShadowEnabled = 0;
		float AtmosphericShadowStrength = 0.0f;
		float AtmosphericShadowScaleVoxels = 128.0f;
		float AtmosphericShadowSpeedVoxelsPerSecond = 1.5f;

		float AtmosphericShadowDirectionX = 0.9396926f;
		float AtmosphericShadowDirectionY = 0.3420201f;
		float AtmosphericShadowCoverage = 0.55f;
		float AtmosphericShadowSoftness = 0.80f;

		uint32_t AtmosphericShadowSeed = 1337;
		uint32_t EmissionFlickerEnabled = 1;
		float EmissionFlickerStrength = 0.035f;
		float EmissionFlickerSpeedHz = 0.80f;
	};

	static_assert(sizeof(WorldAtmosphereSettings) == 48,
		"World atmosphere settings must retain their V7 native profile ABI");

	enum class VisibilityMode : uint32_t
	{
		CameraDepth = 0,
		Hybrid = 1,
		SnesPriority = 2,
		SourceDepthHybrid = 3
	};

	// Schema 21 can combine the original global PPU composition rank with view
	// distance without changing geometry. Native publishers older than V8 keep
	// CameraDepth through this compatibility-first default.
	struct VisibilityOrderingSettings
	{
		uint32_t Mode = (uint32_t)VisibilityMode::CameraDepth;
		float PriorityAdvantageVoxelsPerLevel = 10.0f;
		uint32_t Padding[2] = {};
	};

	static_assert(sizeof(VisibilityOrderingSettings) == 16,
		"Visibility ordering must retain its V8 native profile ABI");

	enum class LayerOffsetIndex : uint32_t
	{
		Bg1 = 0,
		Bg2 = 1,
		Bg3 = 2,
		Bg4 = 3,
		Obj = 4,
		Count = 5
	};

	struct LayerOffset
	{
		float X = 0.0f;
		float Y = 0.0f;
		float Z = 0.0f;
		float Padding = 0.0f;
	};

	struct LayerOffsetsSettings
	{
		LayerOffset Values[(uint32_t)LayerOffsetIndex::Count] = {};
	};

	static_assert(sizeof(LayerOffset) == 16,
		"One layer offset must occupy one constant-buffer register");
	static_assert(sizeof(LayerOffsetsSettings) == 80,
		"BG1-BG4/OBJ offsets must retain their V9 native profile ABI");

	// The first register originally carried the retired local-emissive-lighting
	// experiment. Schema 27 reuses it for an artistic camera Fresnel without
	// changing the frozen V10 native/profile/HLSL ABI.
	struct AdvancedLightingSettings
	{
		uint32_t FresnelEnabled = 0;
		float FresnelStrength = 0.0f;
		float FresnelPower = 3.0f;
		uint32_t AerialPerspectiveEnabled = 0;

		float AerialPerspectiveStrength = 0.08f;
		float AerialPerspectiveStartDepthRatio = 0.45f;
		float AerialPerspectiveEndDepthRatio = 0.90f;
		uint32_t Padding = 0;
	};

	static_assert(sizeof(AdvancedLightingSettings) == 32,
		"Advanced lighting must retain its V10 native profile ABI");

	// Schema 29 adds deterministic directional participating media. This block
	// stays separate from the frozen visual-effects and advanced-lighting ABIs so
	// every V2-V12 publisher keeps a completely neutral volumetric result.
	struct VolumetricLightingSettings
	{
		uint32_t Enabled = 0;
		float ScatteringStrength = 0.38f;
		float Density = 0.22f;
		float Anisotropy = 0.55f;

		float MaxDistanceVoxels = 256.0f;
		float NoiseStrength = 0.18f;
		float NoiseScaleVoxels = 72.0f;
		float NoiseSpeedVoxelsPerSecond = 0.35f;
	};

	static_assert(sizeof(VolumetricLightingSettings) == 32,
		"Volumetric lighting must retain its V13 native profile ABI");

	// Profile-driven visual presentation. The layout is deliberately grouped in
	// eleven 16-byte registers so the exact same payload can be copied into the
	// D3D11 frame and presentation constant buffers without repacking it.
	// Feature flags default to zero here to preserve the appearance of legacy
	// V2/V3 native publishers; schema-16+ profiles explicitly publish their chosen
	// values through the V4 ABI.
	struct VisualEffects
	{
		uint32_t EnvironmentEnabled = 0;
		uint32_t MicroBevelEnabled = 0;
		uint32_t SpecularAaEnabled = 0;
		uint32_t SoftShadowsEnabled = 0;

		uint32_t GtaoEnabled = 0;
		uint32_t BloomEnabled = 0;
		uint32_t ColorGradingEnabled = 0;
		// 0 = Khronos PBR Neutral, 1 = AgX.
		uint32_t ToneMapper = 0;

		float SkyColorR = 0.35f;
		float SkyColorG = 0.50f;
		float SkyColorB = 0.80f;
		float EnvironmentIntensity = 0.75f;

		float HorizonColorR = 0.80f;
		float HorizonColorG = 0.65f;
		float HorizonColorB = 0.50f;
		float SunDiskIntensity = 0.22f;

		float GroundColorR = 0.12f;
		float GroundColorG = 0.10f;
		float GroundColorB = 0.09f;
		float SunAngularRadius = 0.035f;

		float MicroBevelWidth = 0.12f;
		float MicroBevelStrength = 0.55f;
		float SpecularAaStrength = 0.60f;
		float ShadowAngularRadius = 0.035f;

		float GtaoRadius = 8.0f;
		float GtaoIntensity = 2.0f;
		uint32_t GtaoQuality = 3;
		uint32_t Padding0 = 0;

		float BloomThreshold = 0.55f;
		float BloomSoftKnee = 0.65f;
		float BloomIntensity = 0.35f;
		float BloomRadius = 1.35f;

		// Exposure is measured in stops; contrast/saturation use 1 as neutral.
		float GradingExposure = 0.0f;
		float GradingContrast = 1.08f;
		float GradingSaturation = 1.12f;
		float GradingTemperature = 0.0f;

		float ShadowTintR = 0.90f;
		float ShadowTintG = 0.96f;
		float ShadowTintB = 1.10f;
		float HighlightSaturation = 1.08f;

		float HighlightTintR = 1.10f;
		float HighlightTintG = 1.03f;
		float HighlightTintB = 0.90f;
		// Zero retains the legacy mostly-neutral 18% material tint. One makes
		// highly reflective voxels absorb and reflect their full authored color.
		float ReflectionTint = 0.0f;
	};

	static_assert(sizeof(VisualEffects) == 176,
		"Visual effects must retain their native/profile/HLSL ABI");
	static_assert(offsetof(VisualEffects, GtaoRadius) == 96,
		"Visual-effects register layout must remain stable");
	static_assert(offsetof(VisualEffects, HighlightTintR) == 160,
		"Visual-effects register layout must remain stable");
	static_assert(offsetof(VisualEffects, ReflectionTint) == 172,
		"Reflection tint must reuse the reserved V4 ABI slot");

	enum class ProfileRuntimeMode : uint32_t
	{
		Production = 0,
		Development = 1
	};

	enum class DownsampleFilter : uint32_t
	{
		Box = 0,
		Nearest = 1
	};

	struct SupersamplingSettings
	{
		uint32_t InternalResolutionScale = 1;
		DownsampleFilter Filter = DownsampleFilter::Box;
		uint32_t Padding0 = 0;
		uint32_t Padding1 = 0;
	};
	static_assert(sizeof(SupersamplingSettings) == 16,
		"Supersampling settings must retain their managed/native ABI");

	struct FrameView
	{
		uint64_t FrameNumber = 0;
		const GpuVoxelInstance* Instances = nullptr;
		size_t InstanceCount = 0;
		// The compact Cuboids path references immutable CPU publications. The
		// renderer validates all three revisions/generations together before any
		// upload or draw; nullptr keeps the legacy 80-byte instance path active.
		const CompactGpuTileFramePacket* CompactTiles = nullptr;
		const GpuTileAssetRegistrySnapshot* CompactAssets = nullptr;
		const GpuTileColorLookupSnapshot* CompactColors = nullptr;
		const GpuModelSliceInstance* ModelSlices = nullptr;
		size_t ModelSliceCount = 0;
		uint32_t SourceWidth = 0;
		uint32_t SourceHeight = 0;
		uint32_t ViewportX = 0;
		uint32_t ViewportY = 0;
		uint32_t ViewportWidth = 0;
		uint32_t ViewportHeight = 0;
		uint32_t AntiAliasingSamples = 1;
		SupersamplingSettings ActiveSupersampling = {};
		bool ReplacesFullFrame = false;
		EdgeMode ActiveEdgeMode = EdgeMode::SoftEdges;
		GeneratedFrameInfo Generated = {};
		Camera ActiveCamera = {};
		Lighting ActiveLighting = {};
		PathTracing ActivePathTracing = {};
		VisualEffects ActiveVisualEffects = {};
		PathQualitySettings ActivePathQuality = {};
		PathLookSettings ActivePathLook = {};
		WorldAtmosphereSettings ActiveWorldAtmosphere = {};
		VisibilityOrderingSettings ActiveVisibilityOrdering = {};
		LayerOffsetsSettings ActiveLayerOffsets = {};
		AdvancedLightingSettings ActiveAdvancedLighting = {};
		VolumetricLightingSettings ActiveVolumetricLighting = {};
		ProfileRuntimeMode RuntimeMode = ProfileRuntimeMode::Production;
		double EmulatedFramesPerSecond = 60.0;
	};

	struct Capabilities
	{
		bool Instancing = false;
	};
}
