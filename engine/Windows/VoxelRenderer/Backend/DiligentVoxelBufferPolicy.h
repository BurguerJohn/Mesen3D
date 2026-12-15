#pragma once

#include "Core/SNES/Voxel/SnesVoxelCapture.h"

#include <algorithm>
#include <cstdint>

namespace VoxelRenderer::BackendDetails
{
	// One backdrop surface, four complete BG layers, and one resolved OBJ
	// surface can coexist in the hybrid compositor.
	inline constexpr uint32_t MaxVoxelInstances =
		SnesVoxelFrame::PixelCount * 6;

	inline constexpr uint64_t CompactMinimumBufferBytes = 256;
	inline constexpr uint64_t CompactMaximumBufferBytes = 1ULL << 32;

	inline constexpr uint64_t ComputeCompactStructuredBufferCapacity(
		uint64_t requiredBytes,
		uint32_t elementStride
	)
	{
		if(elementStride == 0 ||
			requiredBytes > CompactMaximumBufferBytes) {
			return 0;
		}
		const uint64_t requiredElements =
			(requiredBytes + elementStride - 1) / elementStride;
		const uint64_t minimumElements =
			(CompactMinimumBufferBytes + elementStride - 1) /
				elementStride;
		const uint64_t targetElements = std::max(
			requiredElements,
			minimumElements
		);
		const uint64_t maximumElements =
			CompactMaximumBufferBytes / elementStride;
		if(targetElements > maximumElements) return 0;

		uint64_t capacityElements = 1;
		while(capacityElements < targetElements) {
			capacityElements <<= 1;
		}
		return capacityElements <= maximumElements
			? capacityElements * elementStride
			: 0;
	}

	static_assert(
		ComputeCompactStructuredBufferCapacity(1, 80) == 320 &&
		ComputeCompactStructuredBufferCapacity(320, 80) == 320 &&
		ComputeCompactStructuredBufferCapacity(321, 80) == 640,
		"Compact structured buffers must grow in element-count tiers"
	);
}

