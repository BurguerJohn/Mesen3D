#pragma once

#include "../Profile/VoxelProfileSettings.h"
#include "../Runtime/VoxelRenderTypes.h"
#include "../Compact/GpuTileFrameAssembler.h"
#include "../Compact/GpuTileReferenceExpander.h"
#include "Core/SNES/Voxel/SnesVoxelCapture.h"
#include <array>
#include <atomic>
#include <unordered_map>
#include <vector>

class Emulator;
struct RenderedFrame;

namespace VoxelRenderer
{
	struct VoxelCacheMemoryStats
	{
		size_t BgTileEntries = 0;
		size_t BgTileBytes = 0;
		size_t ObjEntries = 0;
		size_t ObjBytes = 0;
		size_t BackgroundStateBytes = 0;
		size_t CachedSurfaceBytes = 0;
		size_t ColorBufferBytes = 0;
		size_t VisibleObjectBytes = 0;
		size_t CompactInputBytes = 0;
		size_t CompactReferenceBytes = 0;
		size_t CompactAssemblerBytes = 0;
		size_t CompactRegistryBytes = 0;
		size_t CompactRegistrySnapshotBytes = 0;
		size_t CompactColorLookupBytes = 0;
		size_t CompactCachedBackgroundBytes = 0;
		size_t CompactOccurrenceCount = 0;
		size_t CompactReferenceCount = 0;
		size_t CompactDuplicateCellCount = 0;
		size_t CompactAmbiguousOccurrenceCount = 0;
		size_t CompactHashProbeCount = 0;
		size_t CompactMaximumHashProbeLength = 0;
		uint64_t LastCompactAssemblerMicroseconds = 0;
		size_t CompactRegistryAssetCount = 0;
		size_t CompactRegistrySourceCount = 0;
		size_t CompactRegistryDefaultSourceCount = 0;
		size_t CompactRegistryRetiredAssetCount = 0;
		size_t CompactRegistryFreeAssetCount = 0;
		size_t CompactObservedSourceCount = 0;
		size_t CompactRegistryActivePayloadBytes = 0;
		size_t CompactRegistryResidentPayloadBytes = 0;
		size_t CompactRegistryCapacityPayloadBytes = 0;
		size_t CompactRegistryRetiredPayloadBytes = 0;
		uint64_t CompactRegistryDeduplicationHits = 0;
		uint64_t CompactRegistryCopyOnWriteForks = 0;
		uint64_t CompactRegistryRejectedOperations = 0;
		size_t CaptureFixedFrameBytes = 0;
		size_t CaptureFullBgBytes = 0;
		size_t CaptureAuthoringBytes = 0;
		size_t CaptureCompressedSignatureBytes = 0;
		size_t CaptureCompressionScratchBytes = 0;
		size_t CaptureMetadataBytes = 0;
		size_t CaptureResolverSnapshotBytes = 0;
		size_t CaptureTotalBytes = 0;
		bool CaptureStatsComplete = false;
		size_t TotalBytes = 0;
	};

	enum class FrameBuildDisposition : uint8_t
	{
		Clear,
		Built,
		// Publish an empty voxel packet for this video frame while preserving
		// the resolver's producer-side generation cache for the next attempt.
		Fallback2D
	};

	// Deliberately ROM-specific first vertical slice. It mirrors the selectors
	// authored in the Chrono Trigger profile and leaves every other OBJ untouched.
	class ChronoVoxelResolver
	{
	private:
		struct CachedBgTileAssets
		{
			std::array<float, 64> Depths = {};
			std::array<uint32_t, 64> Materials = {};
			std::array<uint8_t, 64> FaceMasks = {};
			bool HasBumpMap = false;
			bool HasMaterialMap = false;
			bool HasFaceMasks = false;
			float OffsetX = 0.0f;
			float OffsetY = 0.0f;
			float OffsetZ = 0.0f;
			bool HasPivot = false;
			float PivotX = 0.0f;
			float PivotY = 0.0f;
			float PivotRotation = 0.0f;
			float Displace = 0.0f;
			float Weight = 0.0f;
			float DepthMultiplier = 1.0f;
			bool SoftEdges = false;
			uint32_t Density = 1;
			float Randomness = 0.0f;
			std::shared_ptr<const ProfileTileModel> Model;
		};

		struct CachedObjAssets
		{
			std::shared_ptr<const ProfileObjBumpMap> BumpMap;
			std::shared_ptr<const ProfileMaterialMap> MaterialMap;
			std::shared_ptr<const ProfileFaceMaskMap> FaceMasks;
		};

		struct BackgroundGenerationState
		{
			float Depth = 0.0f;
			float PositionZ = 0.0f;
			uint32_t PackedColor = 0;
			uint32_t Metadata = 0;
			uint32_t PackedMaterial = 0;
			uint8_t FaceMask = 0;
			float HingePivotY = 0.0f;
			float HingeSin = 0.0f;
			float HingeCos = 1.0f;
			uint64_t TileSignature = 0;
			uint8_t TileUv = 0;
			uint8_t Density = 1;
			float Randomness = 0.0f;
			bool Initialized = false;
		};

		void* _consoleIdentity = nullptr;
		bool _active = false;
		bool _replacementUnsupportedLogged = false;
		bool _fullSceneLogged = false;
		uint64_t _captureDropCount = 0;
		uint64_t _captureBusyDropCount = 0;
		uint64_t _captureMissingDropCount = 0;
		uint64_t _lastSuccessfulCaptureFrame = 0;
		SnesVoxelFrame _captureSnapshot = {};
		std::unordered_map<uint64_t, CachedBgTileAssets> _bgTileAssetCache;
		std::unordered_map<uint64_t, CachedObjAssets> _objAssetCache;
		std::vector<uint32_t> _backgroundColors;
		std::vector<uint16_t> _backgroundSourceColors;
		std::vector<uint16_t> _fullBgSourceColors;
		std::vector<uint32_t> _fullBgColors;
		std::vector<uint16_t> _cachedBgSourceColors;
		std::vector<uint8_t> _cachedBgCompositionPriorities;
		std::vector<uint8_t> _cachedBgLayerIndexes;
		std::vector<uint64_t> _cachedBgTileSignatures;
		std::vector<uint8_t> _cachedBgTileUv;
		std::vector<uint16_t> _cachedBackdropColors;
		std::array<
			std::vector<SnesVoxelBgLayerPixel>,
			SnesVoxelFrame::BgLayerCount
		> _cachedFullBgLayers;
		std::vector<uint16_t> _objSourceColors;
		std::vector<uint32_t> _objPackedColors;
		std::array<std::vector<uint32_t>, 128> _visibleObjPixels;
		std::vector<BackgroundGenerationState> _backgroundState;
		uint32_t _cachedBackgroundInstanceCount = 0;
		bool _cachedUsesFullBgLayers = false;
		uint64_t _profileGeometryRevision = 0;
		uint64_t _profileMaterialRevision = 0;
		uint64_t _profileLightingRevision = 0;
		uint64_t _profileRevisionDropCount = 0;
		uint64_t _cachedBgGeometryProfileRevision = 0;
		uint64_t _cachedBgMaterialProfileRevision = 0;
		uint64_t _cachedColorConversionRevision = 0;
		uint64_t _backgroundGeometryRevision = 1;
		uint64_t _backgroundAttributeRevision = 1;
		uint64_t _backgroundContentRevision = 1;
		size_t _assetCacheEntryBudget = 4096;
		bool _assetCacheBudgetInitialized = false;
		std::atomic<bool> _trimRequested = false;
		GpuTileFrameAssembler _compactAssembler;
		std::vector<GpuTileCellInput> _compactCells;
		std::vector<GpuVoxelInstance> _compactReferenceInstances;
		std::vector<GpuVoxelInstance> _compactLegacyComparison;
		std::shared_ptr<const GpuTileStreamPacket>
			_cachedCompactBackground;
		uint64_t _cachedCompactBackgroundTopologyRevision = 0;
		uint64_t _cachedCompactAssetTableGeneration = 0;
		std::shared_ptr<const GpuTileColorLookupSnapshot>
			_compactColorLookup;
		uint64_t _compactBuildCount = 0;
		uint64_t _compactBuildFailureCount = 0;
		uint64_t _compactComparisonFailureCount = 0;
		uint64_t _compactObjectFallbackFrames = 0;
		GpuTileAssemblerStats _compactLastAssemblerStats = {};
		uint64_t _lastCompactAssemblerMicroseconds = 0;
		SnesVoxelCaptureMemoryStats _lastCaptureMemoryStats = {};
		uint64_t _lastCaptureMemoryStatsFrame = 0;

		bool SelectRom(Emulator* emu);
		void ApplyAssetCacheBudget();

	public:
		FrameBuildDisposition BuildFrame(
			Emulator* emu,
			const RenderedFrame& frame,
			std::vector<GpuVoxelInstance>& instances,
			std::vector<GpuModelSliceInstance>& modelSlices,
			CompactGpuTileFramePacket& compactFrame,
			std::shared_ptr<const GpuTileAssetRegistrySnapshot>&
				compactAssets,
			std::shared_ptr<const GpuTileColorLookupSnapshot>&
				compactColors,
			uint64_t& captureFrameNumber,
			GeneratedFrameInfo& generatedInfo,
			Camera& camera,
			Lighting& lighting,
			uint32_t& antiAliasingSamples,
			SupersamplingSettings& supersampling,
			PathTracing& pathTracing,
			VisualEffects& visualEffects,
			PathQualitySettings& pathQuality,
			PathLookSettings& pathLook,
			WorldAtmosphereSettings& worldAtmosphere,
			VisibilityOrderingSettings& visibilityOrdering,
			LayerOffsetsSettings& layerOffsets,
			AdvancedLightingSettings& advancedLighting,
			VolumetricLightingSettings& volumetricLighting,
			ProfileRuntimeMode& runtimeMode,
			bool& replacesFullFrame
		);
		VoxelCacheMemoryStats GetCacheMemoryStats() const;
		// Thread-safe request; the actual trim runs at the beginning of the next
		// emulation-side BuildFrame boundary, never from the render thread.
		void RequestMemoryTrim();
	};
}
