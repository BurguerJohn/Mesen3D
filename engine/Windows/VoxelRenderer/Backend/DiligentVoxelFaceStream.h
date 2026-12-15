#pragma once

#include <array>
#include <cstdint>
#include <limits>

namespace VoxelRenderer::BackendDetails
{
	inline constexpr uint32_t FaceStreamBlockIndexBits = 20;
	inline constexpr uint32_t FaceStreamBlockIndexMask =
		(1U << FaceStreamBlockIndexBits) - 1U;
	inline constexpr uint32_t FaceStreamMaximumBlockCount =
		FaceStreamBlockIndexMask + 1U;
	inline constexpr uint32_t FaceStreamFaceShift = FaceStreamBlockIndexBits;
	inline constexpr uint32_t FaceStreamFaceMask = 7U;
	inline constexpr uint32_t FaceStreamFacesPerBlock = 6;
	inline constexpr uint32_t FaceStreamScanRange = 128;
	inline constexpr uint32_t FaceStreamDispatchThreads = 64;
	inline constexpr uint32_t FaceStreamMaximumScanLevels = 8;

	inline constexpr uint32_t PackVoxelFaceRecord(
		uint32_t blockIndex,
		uint32_t faceIndex
	)
	{
		return (blockIndex & FaceStreamBlockIndexMask) |
			((faceIndex & FaceStreamFaceMask) << FaceStreamFaceShift);
	}

	inline constexpr bool CanPackVoxelFaceRecord(
		uint32_t blockIndex,
		uint32_t faceIndex
	)
	{
		return blockIndex < FaceStreamMaximumBlockCount &&
			faceIndex < FaceStreamFacesPerBlock;
	}

	inline constexpr uint32_t UnpackVoxelFaceBlock(uint32_t record)
	{
		return record & FaceStreamBlockIndexMask;
	}

	inline constexpr uint32_t UnpackVoxelFaceIndex(uint32_t record)
	{
		return (record >> FaceStreamFaceShift) & FaceStreamFaceMask;
	}

	inline constexpr uint32_t DivideRoundUp(
		uint32_t value,
		uint32_t divisor
	)
	{
		return divisor == 0 ? 0U :
			value / divisor + (value % divisor == 0 ? 0U : 1U);
	}

	// Shared hierarchical exclusive-scan layout.  The face stream and the path
	// acceleration builder both need a deterministic Shader Model 5 scan; keep
	// the layout independent from either consumer so fixes cannot diverge.
	struct GpuScanLevel
	{
		uint32_t ElementOffset = 0;
		uint32_t ElementCount = 0;
		uint32_t RangeCount = 0;
	};

	struct GpuScanLayout
	{
		std::array<GpuScanLevel, FaceStreamMaximumScanLevels> Levels = {};
		uint32_t LevelCount = 0;
		uint32_t ScratchElementCount = 0;
		uint32_t RootTotalOffset = 0;

		bool IsValid() const
		{
			return LevelCount != 0 && ScratchElementCount != 0 &&
				RootTotalOffset < ScratchElementCount;
		}
	};

	inline GpuScanLayout BuildGpuScanLayout(uint32_t elementCount)
	{
		GpuScanLayout layout;
		if(elementCount == 0) return layout;
		uint64_t offset = 0;
		uint32_t current = elementCount;
		while(current != 0 &&
			layout.LevelCount < FaceStreamMaximumScanLevels) {
			const uint32_t ranges = DivideRoundUp(
				current,
				FaceStreamScanRange
			);
			if(offset > (std::numeric_limits<uint32_t>::max)() - current) {
				return {};
			}
			layout.Levels[layout.LevelCount++] = {
				(uint32_t)offset,
				current,
				ranges
			};
			offset += current;
			if(ranges == 1) break;
			current = ranges;
		}
		if(layout.LevelCount == 0 ||
			layout.Levels[layout.LevelCount - 1].RangeCount != 1 ||
			offset >= (std::numeric_limits<uint32_t>::max)()) {
			return {};
		}
		layout.RootTotalOffset = (uint32_t)offset;
		layout.ScratchElementCount = (uint32_t)offset + 1U;
		return layout;
	}

	inline constexpr uint32_t GpuScanOutputBufferIndex(uint32_t level)
	{
		return (level & 1U) == 0U ? 1U : 0U;
	}

	// Compatibility aliases keep the visible-face implementation source stable
	// while new users adopt the generic names.
	using FaceScanLevel = GpuScanLevel;
	using FaceScanLayout = GpuScanLayout;

	inline GpuScanLayout BuildFaceScanLayout(uint32_t elementCount)
	{
		return BuildGpuScanLayout(elementCount);
	}

	inline constexpr uint32_t FaceScanOutputBufferIndex(uint32_t level)
	{
		return GpuScanOutputBufferIndex(level);
	}

	struct alignas(16) FaceStreamConstants
	{
		uint32_t ElementCount = 0;
		uint32_t InputOffset = 0;
		uint32_t OutputOffset = 0;
		uint32_t AuxOffset = 0;
		uint32_t Capacity = 0;
		uint32_t Padding[3] = {};
	};

	struct FaceStreamIndirectArgs
	{
		uint32_t VertexCount = 6;
		uint32_t InstanceCount = 0;
		uint32_t FirstVertex = 0;
		uint32_t FirstInstance = 0;
	};

	static_assert(sizeof(FaceStreamConstants) == 32,
		"Face-stream constants must match HLSL");
	static_assert(sizeof(FaceStreamIndirectArgs) == 16,
		"D3D11 indirect draw arguments changed");
	static_assert(FaceStreamMaximumBlockCount == 0x100000U &&
		CanPackVoxelFaceRecord(FaceStreamBlockIndexMask, 5U) &&
		!CanPackVoxelFaceRecord(FaceStreamMaximumBlockCount, 0U) &&
		!CanPackVoxelFaceRecord(0U, FaceStreamFacesPerBlock),
		"Face-stream record bounds changed");
}
