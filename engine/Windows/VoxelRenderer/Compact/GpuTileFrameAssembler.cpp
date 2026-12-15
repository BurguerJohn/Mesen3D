#include "GpuTileFrameAssembler.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <tuple>

namespace
{
	using namespace VoxelRenderer;

	constexpr size_t MinimumHashCapacity = 16;
	constexpr size_t MaximumLoadNumerator = 2;
	constexpr size_t MaximumLoadDenominator = 3;

	uint32_t FloatBits(float value)
	{
		// Make -0 and +0 one logical hinge value. All other finite values retain
		// their exact resolved representation so packet construction is stable.
		if(value == 0.0f) {
			return 0;
		}
		uint32_t result = 0;
		static_assert(sizeof(result) == sizeof(value), "Unexpected float ABI");
		std::memcpy(&result, &value, sizeof(result));
		return result;
	}

	uint64_t Mix64(uint64_t value)
	{
		value ^= value >> 30;
		value *= 0xBF58476D1CE4E5B9ULL;
		value ^= value >> 27;
		value *= 0x94D049BB133111EBULL;
		return value ^ (value >> 31);
	}

	void HashAppend(uint64_t& hash, uint64_t value)
	{
		hash ^= Mix64(value + 0x9E3779B97F4A7C15ULL + (hash << 6) +
			(hash >> 2));
	}

	size_t NextPowerOfTwo(size_t value)
	{
		if(value <= MinimumHashCapacity) {
			return MinimumHashCapacity;
		}
		if(value > (std::numeric_limits<size_t>::max() >> 1)) {
			return 0;
		}
		value--;
		for(size_t shift = 1; shift < sizeof(value) * 8; shift <<= 1) {
			value |= value >> shift;
		}
		return value + 1;
	}

	size_t RequiredHashCapacity(size_t maximumEntries)
	{
		if(maximumEntries == 0) {
			return MinimumHashCapacity;
		}
		if(maximumEntries >
			(std::numeric_limits<size_t>::max() -
				(MaximumLoadNumerator - 1)) /
				MaximumLoadDenominator) {
			return 0;
		}
		const size_t required =
			(maximumEntries * MaximumLoadDenominator +
				(MaximumLoadNumerator - 1)) /
			MaximumLoadNumerator;
		return NextPowerOfTwo(required);
	}

	struct OccurrenceKey
	{
		uint64_t SourceIdentity = 0;
		uint32_t PackedAssetIndices = 0;
		uint32_t SurfaceGroup = 0;
		uint32_t Metadata = 0;
		uint32_t DebugBase = 0;
		uint32_t RandomSeed = 0;
		uint32_t HingePivotY = 0;
		uint32_t HingePivotZ = 0;
		uint32_t HingeSin = 0;
		uint32_t HingeCos = 0;
		int16_t OriginX = 0;
		int16_t OriginY = 0;
		uint16_t CanonicalPageBase = 0;
		uint8_t CanonicalSourceStride = 8;
		uint8_t Density = 1;
		uint8_t Orientation = 0;
		uint8_t ModelBacked = 0;

		bool operator==(const OccurrenceKey& right) const
		{
			return
				SourceIdentity == right.SourceIdentity &&
				PackedAssetIndices == right.PackedAssetIndices &&
				SurfaceGroup == right.SurfaceGroup &&
				Metadata == right.Metadata &&
				DebugBase == right.DebugBase &&
				RandomSeed == right.RandomSeed &&
				HingePivotY == right.HingePivotY &&
				HingePivotZ == right.HingePivotZ &&
				HingeSin == right.HingeSin &&
				HingeCos == right.HingeCos &&
				OriginX == right.OriginX &&
				OriginY == right.OriginY &&
				CanonicalPageBase == right.CanonicalPageBase &&
				CanonicalSourceStride == right.CanonicalSourceStride &&
				Density == right.Density &&
				Orientation == right.Orientation &&
				ModelBacked == right.ModelBacked;
		}
	};

	uint64_t HashOccurrenceKey(const OccurrenceKey& key)
	{
		uint64_t hash = 0xD6E8FEB86659FD93ULL;
		HashAppend(hash, key.SourceIdentity);
		HashAppend(hash, key.PackedAssetIndices);
		HashAppend(hash, key.SurfaceGroup);
		HashAppend(hash, key.Metadata);
		HashAppend(hash, key.DebugBase);
		HashAppend(hash, key.RandomSeed);
		HashAppend(hash, key.HingePivotY);
		HashAppend(hash, key.HingePivotZ);
		HashAppend(hash, key.HingeSin);
		HashAppend(hash, key.HingeCos);
		HashAppend(hash,
			(uint32_t)(uint16_t)key.OriginX |
			((uint32_t)(uint16_t)key.OriginY << 16));
		HashAppend(hash,
			key.CanonicalPageBase |
			((uint32_t)key.CanonicalSourceStride << 16) |
			((uint32_t)key.Density << 24));
		HashAppend(hash,
			key.Orientation | ((uint32_t)key.ModelBacked << 8));
		return hash;
	}

	bool OccurrenceLess(const OccurrenceKey& left, const OccurrenceKey& right)
	{
		return std::tie(
			left.SurfaceGroup,
			left.OriginY,
			left.OriginX,
			left.SourceIdentity,
			left.PackedAssetIndices,
			left.Orientation,
			left.CanonicalPageBase,
			left.CanonicalSourceStride,
			left.Density,
			left.Metadata,
			left.DebugBase,
			left.RandomSeed,
			left.HingePivotY,
			left.HingePivotZ,
			left.HingeSin,
			left.HingeCos,
			left.ModelBacked
		) < std::tie(
			right.SurfaceGroup,
			right.OriginY,
			right.OriginX,
			right.SourceIdentity,
			right.PackedAssetIndices,
			right.Orientation,
			right.CanonicalPageBase,
			right.CanonicalSourceStride,
			right.Density,
			right.Metadata,
			right.DebugBase,
			right.RandomSeed,
			right.HingePivotY,
			right.HingePivotZ,
			right.HingeSin,
			right.HingeCos,
			right.ModelBacked
		);
	}

	struct OccurrenceRecord
	{
		GpuTileOccurrence Gpu = {};
		OccurrenceKey Key = {};
		uint64_t Reserved = 0;
	};

	static_assert(
		sizeof(OccurrenceRecord) % alignof(GpuTileOccurrence) == 0,
		"Scratch occurrence records must not require implicit tail padding"
	);

	struct TemporaryReference
	{
		GpuVoxelRef Reference = {};
		uint32_t OldOccurrenceIndex = 0;
		uint8_t Density = 1;
		uint8_t DisplayedCell = 0;
	};

	struct HashSlot
	{
		uint64_t Hash = 0;
		uint32_t Value = 0;
		uint32_t Stamp = 0;
	};

	class ReusableHashTable
	{
	private:
		std::vector<HashSlot> _slots;
		uint32_t _stamp = 0;

	public:
		size_t CapacityBytes() const
		{
			return _slots.capacity() * sizeof(HashSlot);
		}

		bool Prepare(size_t maximumEntries)
		{
			const size_t required = RequiredHashCapacity(maximumEntries);
			if(required == 0) {
				return false;
			}
			if(_slots.size() < required) {
				_slots.resize(required);
			}
			_stamp++;
			if(_stamp == 0) {
				for(HashSlot& slot : _slots) {
					slot.Stamp = 0;
				}
				_stamp = 1;
			}
			return true;
		}

		bool HasCapacityFor(size_t entryCount) const
		{
			return !_slots.empty() && entryCount <=
				(_slots.size() * MaximumLoadNumerator) /
					MaximumLoadDenominator;
		}

		template<typename HashOf>
		bool EnsureCapacity(
			size_t entryCount,
			size_t existingEntryCount,
			HashOf hashOf,
			size_t& probes
		)
		{
			probes = 0;
			if(HasCapacityFor(entryCount)) {
				return true;
			}
			const size_t required = RequiredHashCapacity(entryCount);
			if(required == 0 || required <= _slots.size()) {
				return false;
			}
			_slots.resize(required);
			_stamp++;
			if(_stamp == 0) {
				for(HashSlot& slot : _slots) {
					slot.Stamp = 0;
				}
				_stamp = 1;
			}
			for(size_t index = 0; index < existingEntryCount; index++) {
				size_t insertionProbes = 0;
				if(!Insert(hashOf((uint32_t)index), (uint32_t)index,
					insertionProbes)) {
					return false;
				}
				probes += insertionProbes;
			}
			return true;
		}

		template<typename Equals>
		bool Find(
			uint64_t hash,
			Equals equals,
			uint32_t& value,
			size_t& probes
		) const
		{
			probes = 0;
			if(_slots.empty()) {
				return false;
			}
			const size_t mask = _slots.size() - 1;
			for(size_t attempt = 0; attempt < _slots.size(); attempt++) {
				probes++;
				const HashSlot& slot = _slots[(hash + attempt) & mask];
				if(slot.Stamp != _stamp) {
					return false;
				}
				if(slot.Hash == hash && equals(slot.Value)) {
					value = slot.Value;
					return true;
				}
			}
			return false;
		}

		bool Insert(uint64_t hash, uint32_t value, size_t& probes)
		{
			probes = 0;
			if(_slots.empty()) {
				return false;
			}
			const size_t mask = _slots.size() - 1;
			for(size_t attempt = 0; attempt < _slots.size(); attempt++) {
				probes++;
				HashSlot& slot = _slots[(hash + attempt) & mask];
				if(slot.Stamp != _stamp) {
					slot.Hash = hash;
					slot.Value = value;
					slot.Stamp = _stamp;
					return true;
				}
			}
			return false;
		}
	};

	struct SpatialKey
	{
		uint32_t SurfaceGroup = 0;
		uint32_t HingePivotY = 0;
		uint32_t HingePivotZ = 0;
		uint32_t HingeSin = 0;
		uint32_t HingeCos = 0;
		int16_t OriginX = 0;
		int16_t OriginY = 0;
		uint8_t Density = 1;

		bool operator==(const SpatialKey& right) const
		{
			return
				SurfaceGroup == right.SurfaceGroup &&
				HingePivotY == right.HingePivotY &&
				HingePivotZ == right.HingePivotZ &&
				HingeSin == right.HingeSin &&
				HingeCos == right.HingeCos &&
				OriginX == right.OriginX &&
				OriginY == right.OriginY && Density == right.Density;
		}
	};

	SpatialKey MakeSpatialKey(const OccurrenceKey& key)
	{
		SpatialKey result;
		result.SurfaceGroup = key.SurfaceGroup;
		result.HingePivotY = key.HingePivotY;
		result.HingePivotZ = key.HingePivotZ;
		result.HingeSin = key.HingeSin;
		result.HingeCos = key.HingeCos;
		result.OriginX = key.OriginX;
		result.OriginY = key.OriginY;
		result.Density = key.Density;
		return result;
	}

	uint64_t HashSpatialKey(const SpatialKey& key)
	{
		uint64_t hash = 0xA0761D6478BD642FULL;
		HashAppend(hash, key.SurfaceGroup);
		HashAppend(hash, key.HingePivotY);
		HashAppend(hash, key.HingePivotZ);
		HashAppend(hash, key.HingeSin);
		HashAppend(hash, key.HingeCos);
		HashAppend(hash,
			(uint32_t)(uint16_t)key.OriginX |
			((uint32_t)(uint16_t)key.OriginY << 16));
		HashAppend(hash, key.Density);
		return hash;
	}

	GpuVoxelRef PackReference(
		uint32_t occurrenceIndex,
		uint8_t displayedCell,
		const GpuTileCellInput& cell
	)
	{
		GpuVoxelRef result;
		result.OccurrenceCellAndPriority =
			((uint32_t)displayedCell & GpuVoxelRefCellMask) |
			((occurrenceIndex << GpuVoxelRefOccurrenceShift) &
				GpuVoxelRefOccurrenceMask) |
			(((uint32_t)cell.CompositionPriority <<
				GpuVoxelRefCompositionPriorityShift) &
				GpuVoxelRefCompositionPriorityMask) |
			(((uint32_t)cell.ObjPriority <<
				GpuVoxelRefObjPriorityShift) &
				GpuVoxelRefObjPriorityMask) |
			(((uint32_t)cell.PerPixelFlags << GpuVoxelRefFlagsShift) &
				GpuVoxelRefFlagsMask);
		result.SourceColorAndPalette =
			(uint32_t)cell.SourceColorRgb555 |
			(cell.PaletteReference == GpuTilePaletteUnavailable
				? GpuVoxelRefPaletteUnavailableFlag
				: ((uint32_t)cell.PaletteReference <<
					GpuVoxelRefPaletteShift) & GpuVoxelRefPaletteMask) |
			(((uint32_t)cell.PerPixelFlags <<
				GpuVoxelRefAppearanceFlagsShift) &
				GpuVoxelRefAppearanceFlagsMask);
		return result;
	}
}

namespace VoxelRenderer
{
	struct GpuTileFrameAssembler::Implementation
	{
		ReusableHashTable OccurrenceTables[2];
		ReusableHashTable SpatialTable;
		std::vector<OccurrenceRecord> Occurrences[2];
		std::vector<TemporaryReference> References[2];
		std::vector<uint32_t> SortedOldIndices;
		std::vector<uint32_t> OldToNew;
		std::vector<uint32_t> ReferenceCounts;
		std::vector<uint32_t> ReferenceOffsets;
		std::vector<uint32_t> ReferenceCursors;
		std::vector<SpatialKey> SpatialKeys;

		void Reset()
		{
			for(auto& records : Occurrences) {
				records.clear();
			}
			for(auto& references : References) {
				references.clear();
			}
			SortedOldIndices.clear();
			OldToNew.clear();
			ReferenceCounts.clear();
			ReferenceOffsets.clear();
			ReferenceCursors.clear();
			SpatialKeys.clear();
		}
	};

	GpuTileFrameAssembler::GpuTileFrameAssembler(GpuTileAssemblerLimits limits)
		: _impl(new Implementation()), _limits(limits)
	{
	}

	GpuTileFrameAssembler::~GpuTileFrameAssembler()
	{
		delete _impl;
	}

	GpuTileAssemblerMemoryStats GpuTileFrameAssembler::GetMemoryStats() const
	{
		GpuTileAssemblerMemoryStats stats;
		for(const auto& occurrences : _impl->Occurrences) {
			stats.OccurrenceRecordBytes +=
				occurrences.capacity() * sizeof(OccurrenceRecord);
		}
		for(const auto& references : _impl->References) {
			stats.ReferenceBytes +=
				references.capacity() * sizeof(TemporaryReference);
		}
		stats.OrderingBytes =
			(_impl->SortedOldIndices.capacity() +
				_impl->OldToNew.capacity() +
				_impl->ReferenceCounts.capacity() +
				_impl->ReferenceOffsets.capacity() +
				_impl->ReferenceCursors.capacity()) * sizeof(uint32_t);
		stats.SpatialKeyBytes =
			_impl->SpatialKeys.capacity() * sizeof(SpatialKey);
		stats.HashTableBytes =
			_impl->OccurrenceTables[0].CapacityBytes() +
			_impl->OccurrenceTables[1].CapacityBytes() +
			_impl->SpatialTable.CapacityBytes();
		stats.TotalBytes = stats.OccurrenceRecordBytes +
			stats.ReferenceBytes + stats.OrderingBytes +
			stats.SpatialKeyBytes + stats.HashTableBytes;
		return stats;
	}

	bool GpuTileFrameAssembler::ReleaseMemory()
	{
		Implementation* replacement = new (std::nothrow) Implementation();
		if(replacement == nullptr) return false;
		Implementation* previous = _impl;
		_impl = replacement;
		delete previous;
		return true;
	}

	const char* GpuTileAssemblerErrorName(GpuTileAssemblerError error)
	{
		switch(error) {
			case GpuTileAssemblerError::None: return "none";
			case GpuTileAssemblerError::NullInput: return "null-input";
			case GpuTileAssemblerError::InputLimitExceeded: return "input-limit-exceeded";
			case GpuTileAssemblerError::InvalidAssetGeneration: return "invalid-asset-generation";
			case GpuTileAssemblerError::InvalidResourceGeneration: return "invalid-resource-generation";
			case GpuTileAssemblerError::InvalidAssetIndex: return "invalid-asset-index";
			case GpuTileAssemblerError::InvalidColor: return "invalid-color";
			case GpuTileAssemblerError::InvalidPriority: return "invalid-priority";
			case GpuTileAssemblerError::InvalidPixelFlags: return "invalid-pixel-flags";
			case GpuTileAssemblerError::InvalidDensity: return "invalid-density";
			case GpuTileAssemblerError::InvalidFallbackTransform: return "invalid-fallback-transform";
			case GpuTileAssemblerError::InvalidCanonicalPage: return "invalid-canonical-page";
			case GpuTileAssemblerError::InvalidHinge: return "invalid-hinge";
			case GpuTileAssemblerError::OccurrenceLimitExceeded: return "occurrence-limit-exceeded";
			case GpuTileAssemblerError::ReferenceLimitExceeded: return "reference-limit-exceeded";
			case GpuTileAssemblerError::HashTableSaturated: return "hash-table-saturated";
			case GpuTileAssemblerError::AllocationFailed: return "allocation-failed";
		}
		return "unknown";
	}

	bool GpuTileFrameAssembler::Build(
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
	)
	{
		output.Clear();
		stats = {};
		stats.ErrorInputIndex = SIZE_MAX;
		stats.InputCellCount = cellCount;

		auto fail = [&](GpuTileAssemblerError error, size_t index) {
			stats.Error = error;
			stats.ErrorInputIndex = index;
			output.Clear();
			return false;
		};

		if(cellCount != 0 && cells == nullptr) {
			return fail(GpuTileAssemblerError::NullInput, 0);
		}
		if(cellCount > _limits.MaximumInputCells) {
			return fail(GpuTileAssemblerError::InputLimitExceeded, SIZE_MAX);
		}
		if(resourceGeneration == 0) {
			return fail(GpuTileAssemblerError::InvalidResourceGeneration, SIZE_MAX);
		}
		if(assetTableGeneration == 0) {
			return fail(GpuTileAssemblerError::InvalidAssetGeneration, SIZE_MAX);
		}
		if(assetCount == 0) {
			return fail(GpuTileAssemblerError::InvalidAssetIndex, SIZE_MAX);
		}

		try {
			_impl->Reset();
			size_t streamCellCounts[2] = {};
			for(size_t index = 0; index < cellCount; index++) {
				const GpuTileCellInput& cell = cells[index];
				const size_t stream = cell.Stream == GpuTileStreamKind::Object ? 1 : 0;
				streamCellCounts[stream]++;
				if(cell.AssetIndex >= assetCount ||
					cell.FallbackAssetIndex >= assetCount ||
					cell.AssetIndex > GpuTileAssetIndexMask ||
					cell.FallbackAssetIndex > GpuTileAssetIndexMask) {
					return fail(GpuTileAssemblerError::InvalidAssetIndex, index);
				}
				if(cell.SourceColorRgb555 > GpuVoxelRefRgb555Mask) {
					return fail(GpuTileAssemblerError::InvalidColor, index);
				}
				if(cell.CompositionPriority > 15 || cell.ObjPriority > 3) {
					return fail(GpuTileAssemblerError::InvalidPriority, index);
				}
				if(cell.PerPixelFlags > 0x0F) {
					return fail(GpuTileAssemblerError::InvalidPixelFlags, index);
				}
				if(cell.Density == 0 || cell.Density > GpuTileMaximumDensity) {
					return fail(GpuTileAssemblerError::InvalidDensity, index);
				}
				if(cell.FallbackOffsetX > GpuTileFallbackOffsetMask ||
					cell.FallbackOffsetY > GpuTileFallbackOffsetMask) {
					return fail(
						GpuTileAssemblerError::InvalidFallbackTransform,
						index
					);
				}
				if(cell.PaletteReference != GpuTilePaletteUnavailable &&
					cell.PaletteReference > 0x0FFF) {
					return fail(GpuTileAssemblerError::InvalidColor, index);
				}
				const uint32_t stride = cell.CanonicalSourceStride;
				const uint32_t finalCanonicalIndex =
					(uint32_t)cell.CanonicalPageBase + 7U * stride + 7U;
				if(stride == 0 || stride > 64 ||
					cell.CanonicalPageBase > 0x0FFF ||
					finalCanonicalIndex > 0x0FFF) {
					return fail(GpuTileAssemblerError::InvalidCanonicalPage, index);
				}
				const float hingeValues[] = {
					cell.HingePivotY,
					cell.HingePivotZ,
					cell.HingeSin,
					cell.HingeCos
				};
				for(float value : hingeValues) {
					if(!std::isfinite(value) ||
						std::abs(value) > _limits.MaximumAbsoluteHingeCoordinate) {
						return fail(GpuTileAssemblerError::InvalidHinge, index);
					}
				}
				if(std::abs(cell.HingeSin) > 1.001f ||
					std::abs(cell.HingeCos) > 1.001f) {
					return fail(GpuTileAssemblerError::InvalidHinge, index);
				}
			}

			for(size_t stream = 0; stream < 2; stream++) {
				// Dense tile surfaces usually need one occurrence per 64 cells.
				// Start conservatively at one per 16 and grow/re-hash only when a
				// genuinely sparse scene proves that estimate insufficient.
				const size_t estimatedOccurrences = std::min(
					streamCellCounts[stream],
					std::max<size_t>(
						MinimumHashCapacity,
						(streamCellCounts[stream] + 15U) / 16U
					)
				);
				if(!_impl->OccurrenceTables[stream].Prepare(
					estimatedOccurrences
				)) {
					return fail(GpuTileAssemblerError::HashTableSaturated, SIZE_MAX);
				}
				_impl->Occurrences[stream].reserve(
					std::min(
						estimatedOccurrences,
						_limits.MaximumOccurrencesPerStream
					)
				);
				_impl->References[stream].reserve(
					std::min(
						streamCellCounts[stream],
						_limits.MaximumReferencesPerStream
					)
				);
			}

			for(size_t inputIndex = 0; inputIndex < cellCount; inputIndex++) {
				const GpuTileCellInput& cell = cells[inputIndex];
				const size_t stream = cell.Stream == GpuTileStreamKind::Object ? 1 : 0;
				const uint8_t canonicalX = cell.TileUv & 0x07;
				const uint8_t canonicalY = (cell.TileUv >> 4) & 0x07;
				const bool flipX = (cell.TileUv & 0x08) != 0;
				const bool flipY = (cell.TileUv & 0x80) != 0;
				const uint8_t displayedX = flipX ? 7 - canonicalX : canonicalX;
				const uint8_t displayedY = flipY ? 7 - canonicalY : canonicalY;
				const int32_t originX = (int32_t)cell.ScreenX - displayedX;
				const int32_t originY = (int32_t)cell.ScreenY - displayedY;
				if(originX < std::numeric_limits<int16_t>::min() ||
					originX > std::numeric_limits<int16_t>::max() ||
					originY < std::numeric_limits<int16_t>::min() ||
					originY > std::numeric_limits<int16_t>::max()) {
					return fail(GpuTileAssemblerError::InvalidCanonicalPage, inputIndex);
				}

				OccurrenceKey key;
				key.SourceIdentity = cell.SourceIdentity;
				key.PackedAssetIndices = PackGpuTileAssetIndices(
					cell.AssetIndex,
					cell.FallbackAssetIndex,
					cell.FallbackFlipX,
					cell.FallbackFlipY,
					cell.FallbackOffsetX,
					cell.FallbackOffsetY
				);
				key.SurfaceGroup = cell.SurfaceGroup;
				key.Metadata = cell.OccurrenceMetadata;
				key.DebugBase = cell.DebugBase;
				key.RandomSeed = cell.RandomSeed;
				key.HingePivotY = FloatBits(cell.HingePivotY);
				key.HingePivotZ = FloatBits(cell.HingePivotZ);
				key.HingeSin = FloatBits(cell.HingeSin);
				key.HingeCos = FloatBits(cell.HingeCos);
				key.OriginX = (int16_t)originX;
				key.OriginY = (int16_t)originY;
				key.CanonicalPageBase = cell.CanonicalPageBase;
				key.CanonicalSourceStride = cell.CanonicalSourceStride;
				key.Density = cell.Density;
				key.Orientation = (flipX ? 1U : 0U) | (flipY ? 2U : 0U);
				key.ModelBacked = cell.ModelBacked ? 1 : 0;

				const uint64_t hash = HashOccurrenceKey(key);
				uint32_t occurrenceIndex = 0;
				size_t probes = 0;
				const bool found = _impl->OccurrenceTables[stream].Find(
					hash,
					[&](uint32_t candidate) {
						return candidate < _impl->Occurrences[stream].size() &&
							_impl->Occurrences[stream][candidate].Key == key;
					},
					occurrenceIndex,
					probes
				);
				stats.HashProbeCount += probes;
				stats.MaximumHashProbeLength = std::max(
					stats.MaximumHashProbeLength,
					probes
				);
				if(!found) {
					if(_impl->Occurrences[stream].size() >=
						_limits.MaximumOccurrencesPerStream ||
						_impl->Occurrences[stream].size() >=
							GpuTileMaximumOccurrencesPerStream) {
						return fail(GpuTileAssemblerError::OccurrenceLimitExceeded, inputIndex);
					}
					size_t growthProbes = 0;
					if(!_impl->OccurrenceTables[stream].EnsureCapacity(
						_impl->Occurrences[stream].size() + 1,
						_impl->Occurrences[stream].size(),
						[&](uint32_t existingIndex) {
							return HashOccurrenceKey(
								_impl->Occurrences[stream][existingIndex].Key
							);
						},
						growthProbes
					)) {
						return fail(
							GpuTileAssemblerError::HashTableSaturated,
							inputIndex
						);
					}
					stats.HashProbeCount += growthProbes;
					occurrenceIndex = (uint32_t)_impl->Occurrences[stream].size();
					OccurrenceRecord record;
					record.Key = key;
					record.Gpu.AssetIndex = key.PackedAssetIndices;
					record.Gpu.PackedOriginXY = PackGpuTileOrigin(
						(int16_t)originX,
						(int16_t)originY
					);
					record.Gpu.Metadata = cell.OccurrenceMetadata;
					record.Gpu.DebugBase = cell.DebugBase;
					record.Gpu.RandomSeed = cell.RandomSeed;
					record.Gpu.PackedOrientationAndPage =
						PackGpuTileOrientationAndPage(
							flipX,
							flipY,
							cell.ModelBacked,
							cell.PaletteReference == GpuTilePaletteUnavailable,
							cell.CanonicalPageBase,
							cell.CanonicalSourceStride
						);
					record.Gpu.HingePivotY = cell.HingePivotY == 0.0f ? 0.0f : cell.HingePivotY;
					record.Gpu.HingePivotZ = cell.HingePivotZ == 0.0f ? 0.0f : cell.HingePivotZ;
					record.Gpu.HingeSin = cell.HingeSin == 0.0f ? 0.0f : cell.HingeSin;
					record.Gpu.HingeCos = cell.HingeCos == 0.0f ? 0.0f : cell.HingeCos;
					_impl->Occurrences[stream].push_back(record);
					if(!_impl->OccurrenceTables[stream].Insert(
						hash,
						occurrenceIndex,
						probes
					)) {
						return fail(GpuTileAssemblerError::HashTableSaturated, inputIndex);
					}
					stats.HashProbeCount += probes;
					stats.MaximumHashProbeLength = std::max(
						stats.MaximumHashProbeLength,
						probes
					);
				}

				OccurrenceRecord& record = _impl->Occurrences[stream][occurrenceIndex];
				if(cell.PaletteReference == GpuTilePaletteUnavailable) {
					record.Gpu.PackedOrientationAndPage |=
						GpuTileOccurrencePaletteUnavailable;
				}
				const uint8_t displayedCell = displayedY * 8 + displayedX;
				if(GpuTileMaskContains(record.Gpu, displayedCell)) {
					stats.DuplicateCellCount++;
					continue;
				}
				SetGpuTileMaskCell(record.Gpu, displayedCell);
				if(cell.ModelBacked) {
					continue;
				}
				if(_impl->References[stream].size() >=
					_limits.MaximumReferencesPerStream) {
					return fail(GpuTileAssemblerError::ReferenceLimitExceeded, inputIndex);
				}
				TemporaryReference reference;
				reference.Reference = PackReference(
					occurrenceIndex,
					displayedCell,
					cell
				);
				reference.OldOccurrenceIndex = occurrenceIndex;
				reference.Density = cell.Density;
				reference.DisplayedCell = displayedCell;
				_impl->References[stream].push_back(reference);
			}

			auto finalizeStream = [&](size_t stream, GpuTileStreamPacket& packet) {
				auto& records = _impl->Occurrences[stream];
				auto& references = _impl->References[stream];
				_impl->SortedOldIndices.resize(records.size());
				for(uint32_t index = 0; index < records.size(); index++) {
					_impl->SortedOldIndices[index] = index;
				}
				std::sort(
					_impl->SortedOldIndices.begin(),
					_impl->SortedOldIndices.end(),
					[&](uint32_t left, uint32_t right) {
						return OccurrenceLess(records[left].Key, records[right].Key);
					}
				);
				_impl->OldToNew.resize(records.size());
				packet.Occurrences.clear();
				packet.Occurrences.reserve(records.size());
				for(uint32_t newIndex = 0; newIndex < records.size(); newIndex++) {
					const uint32_t oldIndex = _impl->SortedOldIndices[newIndex];
					_impl->OldToNew[oldIndex] = newIndex;
					packet.Occurrences.push_back(records[oldIndex].Gpu);
				}

				// A frame can contain more than 140k visible cell references. A
				// comparison sort over that complete set dominated dynamic-BG frame
				// construction. Counting by occurrence is linear; each final local
				// range contains at most the 64 unique cells of one 8x8 tile.
				_impl->ReferenceCounts.assign(records.size(), 0);
				_impl->ReferenceOffsets.resize(records.size());
				_impl->ReferenceCursors.resize(records.size());
				std::array<uint32_t, GpuTileMaximumDensity> densityTotals = {};
				for(const TemporaryReference& reference : references) {
					_impl->ReferenceCounts[reference.OldOccurrenceIndex]++;
					densityTotals[reference.Density - 1]++;
				}
				for(auto& bucket : packet.RefsByDensity) {
					bucket.clear();
				}
				for(uint32_t density = 0;
					density < GpuTileMaximumDensity; density++) {
					packet.RefsByDensity[density].resize(
						densityTotals[density]
					);
				}
				std::array<uint32_t, GpuTileMaximumDensity> densityCursors = {};
				for(uint32_t newIndex = 0; newIndex < records.size(); newIndex++) {
					const uint32_t oldIndex = _impl->SortedOldIndices[newIndex];
					const uint32_t density = records[oldIndex].Key.Density - 1;
					_impl->ReferenceOffsets[oldIndex] = densityCursors[density];
					_impl->ReferenceCursors[oldIndex] = densityCursors[density];
					densityCursors[density] +=
						_impl->ReferenceCounts[oldIndex];
				}
				for(TemporaryReference& reference : references) {
					const uint32_t occurrenceIndex =
						_impl->OldToNew[reference.OldOccurrenceIndex];
					reference.Reference.OccurrenceCellAndPriority =
						(reference.Reference.OccurrenceCellAndPriority &
							~GpuVoxelRefOccurrenceMask) |
						((occurrenceIndex << GpuVoxelRefOccurrenceShift) &
							GpuVoxelRefOccurrenceMask);
					packet.RefsByDensity[reference.Density - 1][
						_impl->ReferenceCursors[
							reference.OldOccurrenceIndex
						]++
					] = reference.Reference;
				}
				for(uint32_t newIndex = 0; newIndex < records.size(); newIndex++) {
					const uint32_t oldIndex = _impl->SortedOldIndices[newIndex];
					const uint32_t count = _impl->ReferenceCounts[oldIndex];
					if(count < 2) continue;
					const uint32_t density = records[oldIndex].Key.Density - 1;
					auto& bucket = packet.RefsByDensity[density];
					const uint32_t begin = _impl->ReferenceOffsets[oldIndex];
					std::sort(
						bucket.begin() + begin,
						bucket.begin() + begin + count,
						[](const GpuVoxelRef& left, const GpuVoxelRef& right) {
							return (left.OccurrenceCellAndPriority &
								GpuVoxelRefCellMask) <
								(right.OccurrenceCellAndPriority &
									GpuVoxelRefCellMask);
						}
					);
				}

				if(!_impl->SpatialTable.Prepare(records.size())) {
					return false;
				}
				_impl->SpatialKeys.clear();
				_impl->SpatialKeys.resize(packet.Occurrences.size());
				for(uint32_t newIndex = 0; newIndex < records.size(); newIndex++) {
					const uint32_t oldIndex = _impl->SortedOldIndices[newIndex];
					const OccurrenceRecord& record = records[oldIndex];
					if(record.Key.ModelBacked != 0) {
						packet.ModelOccurrenceIndices.push_back(newIndex);
						continue;
					}
					const SpatialKey key = MakeSpatialKey(record.Key);
					_impl->SpatialKeys[newIndex] = key;
					const uint64_t hash = HashSpatialKey(key);
					uint32_t existing = 0;
					size_t probes = 0;
					if(_impl->SpatialTable.Find(
						hash,
						[&](uint32_t candidate) {
							return candidate < _impl->SpatialKeys.size() &&
								_impl->SpatialKeys[candidate] == key;
						},
						existing,
						probes
					)) {
						stats.AmbiguousSpatialOccurrenceCount++;
						const uint64_t newMask =
							(uint64_t)packet.Occurrences[newIndex].VisibleMaskLo |
							((uint64_t)packet.Occurrences[newIndex].VisibleMaskHi << 32);
						bool overlaps = false;
						uint32_t fragment = existing;
						for(uint32_t attempt = 0;
							attempt < GpuTileMaximumCoSpatialOccurrences; attempt++) {
							const GpuTileOccurrence& candidate =
								packet.Occurrences[fragment];
							const uint64_t candidateMask =
								(uint64_t)candidate.VisibleMaskLo |
								((uint64_t)candidate.VisibleMaskHi << 32);
							if((newMask & candidateMask) != 0) {
								overlaps = true;
								break;
							}
							const uint32_t next =
								DecodeGpuTileCoSpatialNext(candidate);
							if(next == GpuTileInvalidOccurrence || next == existing) {
								break;
							}
							fragment = next;
						}
						if(overlaps) {
							// True overlapping surfaces are not alternate fragments of one
							// scanline-aware block and must never share neighborhood data.
							continue;
						}
						// Multiple scanline-aware fragments can occupy the same
						// physical 8x8 block while retaining different tile assets or
						// complete-OBJ fallback pages. Link them in a bounded circular
						// chain so neighborhood sampling can find the fragment that owns
						// a requested displayed cell without merging their assets.
						const uint32_t next = DecodeGpuTileCoSpatialNext(
							packet.Occurrences[existing]
						);
						if(next == GpuTileInvalidOccurrence) {
							SetGpuTileCoSpatialNext(
								packet.Occurrences[existing], newIndex
							);
							SetGpuTileCoSpatialNext(
								packet.Occurrences[newIndex], existing
							);
						} else {
							SetGpuTileCoSpatialNext(
								packet.Occurrences[newIndex], next
							);
							SetGpuTileCoSpatialNext(
								packet.Occurrences[existing], newIndex
							);
						}
						continue;
					}
					if(!_impl->SpatialTable.Insert(hash, newIndex, probes)) {
						return false;
					}
				}

				constexpr int16_t NeighborX[8] = { 0, 8, 8, 8, 0, -8, -8, -8 };
				constexpr int16_t NeighborY[8] = { -8, -8, 0, 8, 8, 8, 0, -8 };
				for(uint32_t newIndex = 0; newIndex < records.size(); newIndex++) {
					const uint32_t oldIndex = _impl->SortedOldIndices[newIndex];
					if(records[oldIndex].Key.ModelBacked != 0) {
						continue;
					}
					for(uint32_t direction = 0; direction < 8; direction++) {
						SpatialKey neighbor = _impl->SpatialKeys[newIndex];
						const int32_t x = (int32_t)neighbor.OriginX + NeighborX[direction];
						const int32_t y = (int32_t)neighbor.OriginY + NeighborY[direction];
						if(x < std::numeric_limits<int16_t>::min() ||
							x > std::numeric_limits<int16_t>::max() ||
							y < std::numeric_limits<int16_t>::min() ||
							y > std::numeric_limits<int16_t>::max()) {
							continue;
						}
						neighbor.OriginX = (int16_t)x;
						neighbor.OriginY = (int16_t)y;
						const uint64_t hash = HashSpatialKey(neighbor);
						uint32_t candidate = 0;
						size_t probes = 0;
						if(_impl->SpatialTable.Find(
							hash,
							[&](uint32_t value) {
								return value < _impl->SpatialKeys.size() &&
									_impl->SpatialKeys[value] == neighbor;
							},
							candidate,
							probes
						)) {
							SetGpuTileNeighbor(
								packet.Occurrences[newIndex],
								direction,
								candidate
							);
						}
					}
				}
				return true;
			};

			if(!finalizeStream(0, output.Background) ||
				!finalizeStream(1, output.Object)) {
				return fail(GpuTileAssemblerError::HashTableSaturated, SIZE_MAX);
			}

			output.FrameNumber = frameNumber;
			output.ResourceGeneration = resourceGeneration;
			output.AssetTableGeneration = assetTableGeneration;
			output.AssetContentRevision = assetContentRevision;
			output.ColorLookupRevision = colorLookupRevision;
			output.BackgroundTopologyRevision = backgroundTopologyRevision;
			output.BackgroundGeometryRevision = backgroundGeometryRevision;
			output.BackgroundAppearanceRevision = backgroundAppearanceRevision;
			output.AssetCount = assetCount;
			output.LayoutVersion = GpuTileFrameLayoutVersion;
			output.Valid = true;
			stats.BackgroundOccurrenceCount = output.Background.Occurrences.size();
			stats.ObjectOccurrenceCount = output.Object.Occurrences.size();
			stats.BackgroundReferenceCount = output.Background.GetReferenceCount();
			stats.ObjectReferenceCount = output.Object.GetReferenceCount();
			stats.ModelBackedOccurrenceCount =
				output.Background.ModelOccurrenceIndices.size() +
				output.Object.ModelOccurrenceIndices.size();
			stats.Error = GpuTileAssemblerError::None;
			stats.ErrorInputIndex = SIZE_MAX;
			return true;
		} catch(const std::bad_alloc&) {
			return fail(GpuTileAssemblerError::AllocationFailed, SIZE_MAX);
		}
	}
}
