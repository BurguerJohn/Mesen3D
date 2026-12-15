#pragma once

#include "GpuTileAssetRegistry.h"
#include "GpuTileSceneTypes.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace VoxelRenderer
{
	enum class GpuTilePacketValidationError : uint8_t
	{
		None,
		InvalidPacket,
		InvalidAsset,
		InvalidStream,
		AllocationFailed
	};

	struct GpuTilePacketValidationContext
	{
		uint64_t ExpectedFrameNumber = 0;
		uint64_t ExpectedResourceGeneration = 1;
		uint16_t ExpectedCaptureWidth = 256;
		uint16_t MaximumCaptureHeight = 240;
		size_t MaximumReferencesPerStream = 6U * 256U * 240U;
		bool ValidateAssetContents = true;
		// Runtime callers may cache a previously validated immutable background.
		// Dynamic OBJ data is deliberately always validated.
		bool ValidateBackgroundStream = true;
	};

	// Pure CPU validation shared by the D3D11 submit path and offline tests.
	// Scratch is caller-owned so the render thread can retain capacity without
	// allocating every frame. No output is modified on failure except scratch.
	bool ValidateCompactGpuTilePacket(
		const CompactGpuTileFramePacket& packet,
		const GpuTileAssetRegistrySnapshot& assets,
		const GpuTileColorLookupSnapshot& colors,
		const GpuTilePacketValidationContext& context,
		std::vector<uint64_t>& scratchMasks,
		GpuTilePacketValidationError& error
	);

	const char* GpuTilePacketValidationErrorName(
		GpuTilePacketValidationError error
	);
}
