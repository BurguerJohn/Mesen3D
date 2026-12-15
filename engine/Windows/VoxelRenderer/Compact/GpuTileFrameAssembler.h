#pragma once

#include "GpuTileSceneTypes.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace VoxelRenderer
{
	struct GpuTileCellInput
	{
		GpuTileStreamKind Stream = GpuTileStreamKind::Background;
		uint64_t SourceIdentity = 0;
		uint32_t AssetIndex = 0;
		uint32_t FallbackAssetIndex = 0;
		uint32_t SurfaceGroup = 0;
		uint32_t OccurrenceMetadata = 0;
		uint32_t DebugBase = 0;
		uint32_t RandomSeed = 0;

		int16_t ScreenX = 0;
		int16_t ScreenY = 0;
		uint16_t CanonicalPageBase = 0;
		uint8_t CanonicalSourceStride = 8;
		uint16_t SourceColorRgb555 = 0;
		uint16_t PaletteReference = GpuTilePaletteUnavailable;

		uint8_t TileUv = 0;
		uint8_t CompositionPriority = 0;
		uint8_t ObjPriority = 0;
		uint8_t PerPixelFlags = 0;
		uint8_t Density = 1;
		bool FallbackFlipX = false;
		bool FallbackFlipY = false;
		uint8_t FallbackOffsetX = 0;
		uint8_t FallbackOffsetY = 0;

		float HingePivotY = 0.0f;
		float HingePivotZ = 0.0f;
		float HingeSin = 0.0f;
		float HingeCos = 1.0f;

		bool ModelBacked = false;
	};

	struct GpuTileAssemblerLimits
	{
		size_t MaximumInputCells = 6U * 256U * 240U;
		size_t MaximumOccurrencesPerStream =
			GpuTileMaximumOccurrencesPerStream;
		size_t MaximumReferencesPerStream = 6U * 256U * 240U;
		float MaximumAbsoluteHingeCoordinate = 100000.0f;
	};

	enum class GpuTileAssemblerError : uint8_t
	{
		None,
		NullInput,
		InputLimitExceeded,
		InvalidAssetGeneration,
		InvalidResourceGeneration,
		InvalidAssetIndex,
		InvalidColor,
		InvalidPriority,
		InvalidPixelFlags,
		InvalidDensity,
		InvalidFallbackTransform,
		InvalidCanonicalPage,
		InvalidHinge,
		OccurrenceLimitExceeded,
		ReferenceLimitExceeded,
		HashTableSaturated,
		AllocationFailed
	};

	struct GpuTileAssemblerStats
	{
		size_t InputCellCount = 0;
		size_t BackgroundOccurrenceCount = 0;
		size_t ObjectOccurrenceCount = 0;
		size_t BackgroundReferenceCount = 0;
		size_t ObjectReferenceCount = 0;
		size_t DuplicateCellCount = 0;
		size_t AmbiguousSpatialOccurrenceCount = 0;
		size_t ModelBackedOccurrenceCount = 0;
		size_t HashProbeCount = 0;
		size_t MaximumHashProbeLength = 0;
		GpuTileAssemblerError Error = GpuTileAssemblerError::None;
		size_t ErrorInputIndex = SIZE_MAX;
	};

	struct GpuTileAssemblerMemoryStats
	{
		size_t OccurrenceRecordBytes = 0;
		size_t ReferenceBytes = 0;
		size_t OrderingBytes = 0;
		size_t SpatialKeyBytes = 0;
		size_t HashTableBytes = 0;
		size_t TotalBytes = 0;
	};

	class GpuTileFrameAssembler
	{
	private:
		struct Implementation;
		Implementation* _impl = nullptr;
		GpuTileAssemblerLimits _limits = {};

	public:
		explicit GpuTileFrameAssembler(
			GpuTileAssemblerLimits limits = {}
		);
		~GpuTileFrameAssembler();

		GpuTileFrameAssembler(const GpuTileFrameAssembler&) = delete;
		GpuTileFrameAssembler& operator=(
			const GpuTileFrameAssembler&
		) = delete;

		bool Build(
			const GpuTileCellInput* cells,
			size_t cellCount,
			uint64_t frameNumber,
			uint64_t resourceGeneration,
			uint64_t assetTableGeneration,
			uint64_t assetContentRevision,
			uint64_t colorLookupRevision,
			uint32_t assetCount,
			uint64_t backgroundTopologyRevision,
			uint64_t backgroundGeometryRevision,
			uint64_t backgroundAppearanceRevision,
			CompactGpuTileFramePacket& output,
			GpuTileAssemblerStats& stats
		);
		GpuTileAssemblerMemoryStats GetMemoryStats() const;
		// Producer-boundary trim. It never runs from the GPU/render thread and
		// replaces all retained scratch tables atomically from the caller's view.
		bool ReleaseMemory();

		const GpuTileAssemblerLimits& GetLimits() const
		{
			return _limits;
		}
	};

	const char* GpuTileAssemblerErrorName(GpuTileAssemblerError error);
}
