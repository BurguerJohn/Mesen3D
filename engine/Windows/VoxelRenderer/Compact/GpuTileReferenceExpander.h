#pragma once

#include "GpuTileAssetRegistry.h"
#include "GpuTileSceneTypes.h"
#include "../Runtime/VoxelRenderTypes.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace VoxelRenderer
{
	struct GpuTileExpansionSettings
	{
		float CellSizeX = 1.0f;
		float CellSizeY = 1.0f;
		float GeometryScale = 1.0f;
		size_t MaximumExpandedInstances = 6U * 256U * 240U;
	};

	enum class GpuTileExpansionError : uint8_t
	{
		None,
		InvalidPacket,
		ResourceGenerationMismatch,
		AssetGenerationMismatch,
		AssetRevisionMismatch,
		ColorLookupRevisionMismatch,
		InvalidColorLookup,
		InvalidAsset,
		InvalidReference,
		IncoherentVisibleMask,
		InvalidDensity,
		InvalidDepth,
		InvalidNeighbor,
		InstanceLimitExceeded,
		AllocationFailed
	};

	struct GpuTileExpansionStats
	{
		size_t BackgroundReferenceCount = 0;
		size_t ObjectReferenceCount = 0;
		size_t BackgroundInstanceCount = 0;
		size_t ObjectInstanceCount = 0;
		size_t ModelOccurrenceCount = 0;
		GpuTileExpansionError Error = GpuTileExpansionError::None;
		GpuTileStreamKind ErrorStream = GpuTileStreamKind::Background;
		size_t ErrorIndex = SIZE_MAX;
	};

	bool ExpandGpuTileFrameReference(
		const CompactGpuTileFramePacket& packet,
		const GpuTileAssetRegistrySnapshot& assets,
		const uint32_t* colorLookup,
		size_t colorLookupCount,
		uint64_t activeResourceGeneration,
		uint64_t colorLookupRevision,
		const GpuTileExpansionSettings& settings,
		std::vector<GpuVoxelInstance>& output,
		GpuTileExpansionStats& stats
	);

	const char* GpuTileExpansionErrorName(GpuTileExpansionError error);
}
