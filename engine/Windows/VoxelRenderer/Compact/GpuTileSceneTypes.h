#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <vector>

namespace VoxelRenderer
{
	constexpr uint32_t GpuTileCellCount = 64;
	constexpr uint32_t GpuTileMaximumDensity = 4;
	constexpr uint32_t GpuTileMaximumOccurrencesPerStream = 0xFFFF;
	constexpr uint32_t GpuTileMaximumCoSpatialOccurrences = 64;
	constexpr uint32_t GpuTileFrameLayoutVersion = 4;
	constexpr uint32_t GpuTileInvalidOccurrence = 0xFFFFFFFFU;
	constexpr uint32_t GpuTilePackedOccurrenceIndexMask = 0xFFFFU;
	constexpr uint32_t GpuTilePackedOccurrenceInvalid = 0xFFFFU;
	constexpr uint32_t GpuTileCoSpatialOccurrenceShift = 16;
	constexpr uint16_t GpuTilePaletteUnavailable = 0xFFFFU;
	constexpr uint32_t GpuTileColorLookupCount = 0x8000;

	// Sources such as the synthetic backdrop have no VRAM tile coordinates.
	// Partitioning the visible surface into deterministic screen-space 8x8
	// blocks gives those pixels the same occurrence and neighbor topology as a
	// regular tile without inventing persistent source art.
	constexpr uint8_t GpuTileScreenSpaceUv(uint32_t x, uint32_t y)
	{
		return (uint8_t)((x & 7U) | ((y & 7U) << 4));
	}

	constexpr uint32_t GpuTileAssetIndexBits = 12;
	constexpr uint32_t GpuTileAssetIndexMask =
		(1U << GpuTileAssetIndexBits) - 1U;
	constexpr uint32_t GpuTileFallbackAssetShift = 12;
	constexpr uint32_t GpuTileFallbackAssetMask =
		GpuTileAssetIndexMask << GpuTileFallbackAssetShift;
	constexpr uint32_t GpuTileFallbackFlipX = 1U << 24;
	constexpr uint32_t GpuTileFallbackFlipY = 1U << 25;
	constexpr uint32_t GpuTileFallbackOffsetXShift = 26;
	constexpr uint32_t GpuTileFallbackOffsetYShift = 29;
	constexpr uint32_t GpuTileFallbackOffsetMask = 0x07U;
	constexpr uint32_t GpuTileFallbackOffsetXMask =
		GpuTileFallbackOffsetMask << GpuTileFallbackOffsetXShift;
	constexpr uint32_t GpuTileFallbackOffsetYMask =
		GpuTileFallbackOffsetMask << GpuTileFallbackOffsetYShift;
	constexpr uint32_t GpuTilePackedAssetKnownMask =
		GpuTileAssetIndexMask | GpuTileFallbackAssetMask |
		GpuTileFallbackFlipX | GpuTileFallbackFlipY |
		GpuTileFallbackOffsetXMask | GpuTileFallbackOffsetYMask;

	constexpr uint32_t PackGpuTileAssetIndices(
		uint32_t primary,
		uint32_t fallback = 0,
		bool fallbackFlipX = false,
		bool fallbackFlipY = false,
		uint32_t fallbackOffsetX = 0,
		uint32_t fallbackOffsetY = 0
	)
	{
		return (primary & GpuTileAssetIndexMask) |
			((fallback & GpuTileAssetIndexMask) << GpuTileFallbackAssetShift) |
			(fallbackFlipX ? GpuTileFallbackFlipX : 0U) |
			(fallbackFlipY ? GpuTileFallbackFlipY : 0U) |
			((fallbackOffsetX & GpuTileFallbackOffsetMask) <<
				GpuTileFallbackOffsetXShift) |
			((fallbackOffsetY & GpuTileFallbackOffsetMask) <<
				GpuTileFallbackOffsetYShift);
	}

	constexpr uint32_t DecodeGpuTilePrimaryAsset(uint32_t packed)
	{
		return packed & GpuTileAssetIndexMask;
	}

	constexpr uint32_t DecodeGpuTileFallbackAsset(uint32_t packed)
	{
		return (packed & GpuTileFallbackAssetMask) >>
			GpuTileFallbackAssetShift;
	}

	constexpr uint32_t DecodeGpuTileFallbackOffsetX(uint32_t packed)
	{
		return (packed & GpuTileFallbackOffsetXMask) >>
			GpuTileFallbackOffsetXShift;
	}

	constexpr uint32_t DecodeGpuTileFallbackOffsetY(uint32_t packed)
	{
		return (packed & GpuTileFallbackOffsetYMask) >>
			GpuTileFallbackOffsetYShift;
	}

	constexpr uint32_t GpuTileFallbackCanonicalCell(
		uint32_t packedAssets,
		uint32_t primaryCanonicalCell
	)
	{
		uint32_t x = primaryCanonicalCell & 7U;
		uint32_t y = primaryCanonicalCell >> 3;
		if((packedAssets & GpuTileFallbackFlipX) != 0) x = 7U - x;
		if((packedAssets & GpuTileFallbackFlipY) != 0) y = 7U - y;
		x = (x + DecodeGpuTileFallbackOffsetX(packedAssets)) & 7U;
		y = (y + DecodeGpuTileFallbackOffsetY(packedAssets)) & 7U;
		return y * 8U + x;
	}
	constexpr uint32_t GpuTileRandomMantissaMask = 0x00FFFFFFU;
	constexpr float GpuTileRandomMantissaMaximum = 16777215.0f;

	// Kept deliberately 32-bit so the CPU reference path and Shader Model 5
	// execute exactly the same integer operations.  This is a visual seed, not
	// a cryptographic hash.
	constexpr uint32_t MixGpuTileValue(uint32_t value)
	{
		value ^= value >> 16;
		value *= 0x7FEB352DU;
		value ^= value >> 15;
		value *= 0x846CA68BU;
		value ^= value >> 16;
		return value;
	}

	constexpr uint32_t ComputeGpuTileRandomBits(
		uint32_t seed,
		uint32_t canonicalSourceIndex,
		uint32_t density,
		uint32_t subIndex
	)
	{
		return MixGpuTileValue(
			seed ^ (canonicalSourceIndex * 0x9E3779B9U) ^
			(density * 0x85EBCA6BU) ^ (subIndex * 0xC2B2AE35U)
		);
	}

	constexpr float ComputeGpuTileRandom(
		uint32_t seed,
		uint32_t canonicalSourceIndex,
		uint32_t density,
		uint32_t subIndex
	)
	{
		return (float)(ComputeGpuTileRandomBits(
			seed,
			canonicalSourceIndex,
			density,
			subIndex
		) & GpuTileRandomMantissaMask) / GpuTileRandomMantissaMaximum;
	}

	constexpr uint32_t ComputeGpuTileDebugId(
		uint32_t base,
		uint32_t canonicalSourceIndex,
		uint32_t density,
		uint32_t subIndex,
		uint32_t typeFlags
	)
	{
		return (typeFlags & 0xC0000000U) |
			(MixGpuTileValue(
				base ^ (canonicalSourceIndex * 0x9E3779B9U) ^
				(density * 0x85EBCA6BU) ^
				(subIndex * 0xC2B2AE35U)
			) & 0x3FFFFFFFU);
	}

	struct GpuTileColorLookupSnapshot
	{
		uint64_t Revision = 0;
		std::array<uint32_t, GpuTileColorLookupCount> Argb = {};
	};

	enum class GpuTileStreamKind : uint8_t
	{
		Background = 0,
		Object = 1
	};

	enum GpuTileFrameCoverage : uint32_t
	{
		GpuTileFrameCoverageNone = 0,
		GpuTileFrameCoverageBackground = 1U << 0,
		GpuTileFrameCoverageObject = 1U << 1
	};

	enum GpuTileOccurrenceFlags : uint32_t
	{
		GpuTileOccurrenceFlipX = 1U << 0,
		GpuTileOccurrenceFlipY = 1U << 1,
		GpuTileOccurrenceModelBacked = 1U << 2,
		GpuTileOccurrencePaletteUnavailable = 1U << 3
	};

	// The canonical page base occupies twelve bits and supports every source
	// pixel in the largest 64x64 SNES HardwareSprite.
	constexpr uint32_t GpuTileOccurrencePageBaseShift = 4;
	constexpr uint32_t GpuTileOccurrencePageBaseMask =
		0x0FFFU << GpuTileOccurrencePageBaseShift;
	// A page from a complete HardwareSprite needs its canonical source stride
	// as well as its first index.  Six bits encode stride-1 for the supported
	// 1..64 SNES OBJ dimensions without growing the 80-byte occurrence ABI.
	constexpr uint32_t GpuTileOccurrenceSourceStrideShift = 16;
	constexpr uint32_t GpuTileOccurrenceSourceStrideMask =
		0x3FU << GpuTileOccurrenceSourceStrideShift;

	struct alignas(16) GpuTileOccurrence
	{
		uint32_t AssetIndex = 0;
		uint32_t PackedOriginXY = 0;
		uint32_t VisibleMaskLo = 0;
		uint32_t VisibleMaskHi = 0;

		uint32_t Metadata = 0;
		uint32_t DebugBase = 0;
		uint32_t RandomSeed = 0;
		uint32_t PackedOrientationAndPage = 0;

		float HingePivotY = 0.0f;
		float HingePivotZ = 0.0f;
		float HingeSin = 0.0f;
		float HingeCos = 1.0f;

		uint32_t Neighbor[8] = {
			GpuTileInvalidOccurrence,
			GpuTileInvalidOccurrence,
			GpuTileInvalidOccurrence,
			GpuTileInvalidOccurrence,
			GpuTileInvalidOccurrence,
			GpuTileInvalidOccurrence,
			GpuTileInvalidOccurrence,
			GpuTileInvalidOccurrence
		};
	};

	static_assert(
		std::is_standard_layout<GpuTileOccurrence>::value,
		"Compact tile occurrences must remain a standard-layout GPU contract"
	);
	static_assert(
		sizeof(GpuTileOccurrence) == 80,
		"Compact tile occurrences must retain their GPU ABI"
	);
	static_assert(alignof(GpuTileOccurrence) == 16,
		"Compact tile occurrence alignment changed");
	static_assert(offsetof(GpuTileOccurrence, AssetIndex) == 0,
		"Compact tile occurrence ABI changed");
	static_assert(offsetof(GpuTileOccurrence, Metadata) == 16,
		"Compact tile occurrence ABI changed");
	static_assert(offsetof(GpuTileOccurrence, HingePivotY) == 32,
		"Compact tile occurrence ABI changed");
	static_assert(offsetof(GpuTileOccurrence, Neighbor) == 48,
		"Compact tile occurrence ABI changed");

	struct GpuVoxelRef
	{
		uint32_t OccurrenceCellAndPriority = 0;
		uint32_t SourceColorAndPalette = 0;
	};

	static_assert(
		std::is_standard_layout<GpuVoxelRef>::value,
		"Compact voxel refs must remain a standard-layout GPU contract"
	);
	static_assert(
		sizeof(GpuVoxelRef) == 8,
		"Compact voxel references must retain their GPU ABI"
	);
	static_assert(offsetof(GpuVoxelRef, OccurrenceCellAndPriority) == 0,
		"Compact voxel ref ABI changed");
	static_assert(offsetof(GpuVoxelRef, SourceColorAndPalette) == 4,
		"Compact voxel ref ABI changed");

	constexpr uint32_t GpuVoxelRefCellMask = 0x3FU;
	constexpr uint32_t GpuVoxelRefOccurrenceShift = 6;
	constexpr uint32_t GpuVoxelRefOccurrenceMask =
		0xFFFFU << GpuVoxelRefOccurrenceShift;
	constexpr uint32_t GpuVoxelRefCompositionPriorityShift = 22;
	constexpr uint32_t GpuVoxelRefCompositionPriorityMask =
		0x0FU << GpuVoxelRefCompositionPriorityShift;
	constexpr uint32_t GpuVoxelRefObjPriorityShift = 26;
	constexpr uint32_t GpuVoxelRefObjPriorityMask =
		0x03U << GpuVoxelRefObjPriorityShift;
	constexpr uint32_t GpuVoxelRefFlagsShift = 28;
	constexpr uint32_t GpuVoxelRefFlagsMask =
		0x0FU << GpuVoxelRefFlagsShift;

	constexpr uint32_t GpuVoxelRefRgb555Mask = 0x7FFFU;
	constexpr uint32_t GpuVoxelRefPaletteShift = 15;
	constexpr uint32_t GpuVoxelRefPaletteMask =
		0x0FFFU << GpuVoxelRefPaletteShift;
	constexpr uint32_t GpuVoxelRefAppearanceFlagsShift = 28;
	constexpr uint32_t GpuVoxelRefAppearanceFlagsMask =
		0x0FU << GpuVoxelRefAppearanceFlagsShift;
	constexpr uint32_t GpuVoxelRefPaletteUnavailableFlag = 1U << 27;

	constexpr uint32_t PackGpuTileOrigin(int16_t x, int16_t y)
	{
		return
			(uint32_t)(uint16_t)x |
			((uint32_t)(uint16_t)y << 16);
	}

	constexpr int16_t DecodeGpuTileOriginX(uint32_t packed)
	{
		return (int16_t)(packed & 0xFFFFU);
	}

	constexpr int16_t DecodeGpuTileOriginY(uint32_t packed)
	{
		return (int16_t)(packed >> 16);
	}

	constexpr bool GpuTileMaskContains(
		const GpuTileOccurrence& occurrence,
		uint32_t displayedCell
	)
	{
		return displayedCell < 32
			? (occurrence.VisibleMaskLo & (1U << displayedCell)) != 0
			: displayedCell < GpuTileCellCount &&
				(occurrence.VisibleMaskHi &
					(1U << (displayedCell - 32))) != 0;
	}

	inline void SetGpuTileMaskCell(
		GpuTileOccurrence& occurrence,
		uint32_t displayedCell
	)
	{
		if(displayedCell < 32) {
			occurrence.VisibleMaskLo |= 1U << displayedCell;
		} else if(displayedCell < GpuTileCellCount) {
			occurrence.VisibleMaskHi |=
				1U << (displayedCell - 32);
		}
	}

	constexpr uint32_t EncodeGpuTileOccurrenceIndex(uint32_t index)
	{
		return index == GpuTileInvalidOccurrence
			? GpuTilePackedOccurrenceInvalid
			: index & GpuTilePackedOccurrenceIndexMask;
	}

	constexpr uint32_t DecodeGpuTilePackedOccurrenceIndex(uint32_t packed)
	{
		const uint32_t index = packed & GpuTilePackedOccurrenceIndexMask;
		return index == GpuTilePackedOccurrenceInvalid
			? GpuTileInvalidOccurrence
			: index;
	}

	constexpr uint32_t DecodeGpuTileNeighbor(
		const GpuTileOccurrence& occurrence,
		uint32_t direction
	)
	{
		return direction < 8
			? DecodeGpuTilePackedOccurrenceIndex(
				occurrence.Neighbor[direction]
			)
			: GpuTileInvalidOccurrence;
	}

	constexpr uint32_t DecodeGpuTileCoSpatialNext(
		const GpuTileOccurrence& occurrence
	)
	{
		return DecodeGpuTilePackedOccurrenceIndex(
			occurrence.Neighbor[0] >> GpuTileCoSpatialOccurrenceShift
		);
	}

	inline void SetGpuTileNeighbor(
		GpuTileOccurrence& occurrence,
		uint32_t direction,
		uint32_t index
	)
	{
		if(direction < 8) {
			occurrence.Neighbor[direction] =
				(occurrence.Neighbor[direction] & 0xFFFF0000U) |
				EncodeGpuTileOccurrenceIndex(index);
		}
	}

	inline void SetGpuTileCoSpatialNext(
		GpuTileOccurrence& occurrence,
		uint32_t index
	)
	{
		occurrence.Neighbor[0] =
			(occurrence.Neighbor[0] & GpuTilePackedOccurrenceIndexMask) |
			(EncodeGpuTileOccurrenceIndex(index) <<
				GpuTileCoSpatialOccurrenceShift);
	}

	constexpr uint32_t PackGpuTileOrientationAndPage(
		bool flipX,
		bool flipY,
		bool modelBacked,
		bool paletteUnavailable,
		uint16_t canonicalPageBase,
		uint8_t canonicalSourceStride = 8
	)
	{
		return
			(flipX ? GpuTileOccurrenceFlipX : 0U) |
			(flipY ? GpuTileOccurrenceFlipY : 0U) |
			(modelBacked ? GpuTileOccurrenceModelBacked : 0U) |
			(paletteUnavailable
				? GpuTileOccurrencePaletteUnavailable
				: 0U) |
			(((uint32_t)canonicalPageBase & 0x0FFFU) <<
				GpuTileOccurrencePageBaseShift) |
			(((uint32_t)(canonicalSourceStride - 1U) & 0x3FU) <<
				GpuTileOccurrenceSourceStrideShift);
	}

	constexpr uint8_t DecodeGpuTileCanonicalSourceStride(uint32_t packed)
	{
		return (uint8_t)(
			((packed & GpuTileOccurrenceSourceStrideMask) >>
				GpuTileOccurrenceSourceStrideShift) + 1U
		);
	}

	constexpr uint16_t DecodeGpuTileCanonicalPageBase(uint32_t packed)
	{
		return (uint16_t)(
			(packed & GpuTileOccurrencePageBaseMask) >>
				GpuTileOccurrencePageBaseShift
		);
	}

	constexpr uint32_t DecodeGpuVoxelRefCell(const GpuVoxelRef& reference)
	{
		return reference.OccurrenceCellAndPriority & GpuVoxelRefCellMask;
	}

	constexpr uint32_t DecodeGpuVoxelRefOccurrence(
		const GpuVoxelRef& reference
	)
	{
		return
			(reference.OccurrenceCellAndPriority &
				GpuVoxelRefOccurrenceMask) >>
			GpuVoxelRefOccurrenceShift;
	}

	constexpr uint8_t DecodeGpuVoxelRefCompositionPriority(
		const GpuVoxelRef& reference
	)
	{
		return (uint8_t)(
			(reference.OccurrenceCellAndPriority &
				GpuVoxelRefCompositionPriorityMask) >>
			GpuVoxelRefCompositionPriorityShift
		);
	}

	constexpr uint8_t DecodeGpuVoxelRefObjPriority(
		const GpuVoxelRef& reference
	)
	{
		return (uint8_t)(
			(reference.OccurrenceCellAndPriority &
				GpuVoxelRefObjPriorityMask) >>
			GpuVoxelRefObjPriorityShift
		);
	}

	constexpr uint16_t DecodeGpuVoxelRefRgb555(const GpuVoxelRef& reference)
	{
		return (uint16_t)(
			reference.SourceColorAndPalette & GpuVoxelRefRgb555Mask
		);
	}

	constexpr uint16_t DecodeGpuVoxelRefPalette(const GpuVoxelRef& reference)
	{
		return (reference.SourceColorAndPalette &
			GpuVoxelRefPaletteUnavailableFlag) != 0
			? GpuTilePaletteUnavailable
			: (uint16_t)(
				(reference.SourceColorAndPalette &
					GpuVoxelRefPaletteMask) >>
				GpuVoxelRefPaletteShift
			);
	}

	constexpr uint32_t GpuTileDisplayedCellToCanonical(
		const GpuTileOccurrence& occurrence,
		uint32_t displayedCell
	)
	{
		uint32_t x = displayedCell & 7U;
		uint32_t y = displayedCell >> 3;
		if((occurrence.PackedOrientationAndPage &
			GpuTileOccurrenceFlipX) != 0) {
			x = 7U - x;
		}
		if((occurrence.PackedOrientationAndPage &
			GpuTileOccurrenceFlipY) != 0) {
			y = 7U - y;
		}
		return y * 8U + x;
	}

	constexpr uint32_t GpuTileDisplayedCellToCanonicalSourceIndex(
		const GpuTileOccurrence& occurrence,
		uint32_t displayedCell
	)
	{
		const uint32_t localCell = GpuTileDisplayedCellToCanonical(
			occurrence,
			displayedCell
		);
		return
			(uint32_t)DecodeGpuTileCanonicalPageBase(
				occurrence.PackedOrientationAndPage
			) +
			(localCell >> 3) *
				DecodeGpuTileCanonicalSourceStride(
					occurrence.PackedOrientationAndPage
				) +
			(localCell & 7U);
	}

	struct GpuTileStreamPacket
	{
		std::vector<GpuTileOccurrence> Occurrences;
		std::array<
			std::vector<GpuVoxelRef>,
			GpuTileMaximumDensity
		> RefsByDensity;
		std::vector<uint32_t> ModelOccurrenceIndices;

		void Clear()
		{
			Occurrences.clear();
			for(auto& references : RefsByDensity) {
				references.clear();
			}
			ModelOccurrenceIndices.clear();
		}

		size_t GetReferenceCount() const
		{
			size_t count = 0;
			for(const auto& references : RefsByDensity) {
				count += references.size();
			}
			return count;
		}
	};

	struct CompactGpuTileFramePacket
	{
		uint64_t FrameNumber = 0;
		uint64_t ResourceGeneration = 0;
		uint64_t AssetTableGeneration = 0;
		uint64_t AssetContentRevision = 0;
		uint64_t ColorLookupRevision = 0;
		uint64_t BackgroundTopologyRevision = 0;
		uint64_t BackgroundGeometryRevision = 0;
		uint64_t BackgroundAppearanceRevision = 0;
		uint32_t AssetCount = 0;
		uint32_t LayoutVersion = GpuTileFrameLayoutVersion;
		uint32_t Coverage = GpuTileFrameCoverageNone;
		uint32_t GeometryFlags = 0;
		uint16_t CaptureWidth = 256;
		uint16_t CaptureHeight = 240;
		uint32_t Reserved = 0;
		GpuTileStreamPacket Background;
		// A stable BG stream can outlive several dynamic OBJ packets without a
		// vector copy. Assemblers/tests may still use Background directly; runtime
		// publication selects SharedBackground when it is present.
		std::shared_ptr<const GpuTileStreamPacket> SharedBackground;
		GpuTileStreamPacket Object;
		bool Valid = false;

		const GpuTileStreamPacket& GetBackgroundStream() const
		{
			return SharedBackground != nullptr
				? *SharedBackground
				: Background;
		}

		void Clear()
		{
			FrameNumber = 0;
			ResourceGeneration = 0;
			AssetTableGeneration = 0;
			AssetContentRevision = 0;
			ColorLookupRevision = 0;
			BackgroundTopologyRevision = 0;
			BackgroundGeometryRevision = 0;
			BackgroundAppearanceRevision = 0;
			AssetCount = 0;
			LayoutVersion = GpuTileFrameLayoutVersion;
			Coverage = GpuTileFrameCoverageNone;
			GeometryFlags = 0;
			CaptureWidth = 256;
			CaptureHeight = 240;
			Reserved = 0;
			Background.Clear();
			SharedBackground.reset();
			Object.Clear();
			Valid = false;
		}
	};
}
