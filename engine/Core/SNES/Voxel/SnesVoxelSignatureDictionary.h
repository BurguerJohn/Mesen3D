#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

// Optional frame-boundary experiment for the capture's repeated 64-bit tile
// signatures. The live capture ABI remains unchanged. A failed or oversized
// dictionary is explicitly invalid and callers keep using the original arrays.
struct SnesVoxelSignatureSurfaceView
{
	const uint8_t* Data = nullptr;
	size_t Stride = sizeof(uint64_t);
};

struct SnesVoxelCompressedSignatureFrame
{
	static constexpr uint32_t MaximumSurfaceCount = 6;

	uint16_t Width = 0;
	uint16_t Height = 0;
	uint8_t SurfaceCount = 0;
	bool Valid = false;
	uint64_t SourceBytes = 0;
	uint64_t CompressedBytes = 0;
	std::vector<uint64_t> Dictionary;
	std::vector<uint16_t> Indices;
	std::vector<uint64_t> RowHashes;

	void Clear(bool releaseMemory = false)
	{
		Width = 0;
		Height = 0;
		SurfaceCount = 0;
		Valid = false;
		SourceBytes = 0;
		CompressedBytes = 0;
		Dictionary.clear();
		Indices.clear();
		RowHashes.clear();
		if(releaseMemory) {
			Dictionary.shrink_to_fit();
			Indices.shrink_to_fit();
			RowHashes.shrink_to_fit();
		}
	}

	size_t GetCapacityBytes() const
	{
		return Dictionary.capacity() * sizeof(uint64_t) +
			Indices.capacity() * sizeof(uint16_t) +
			RowHashes.capacity() * sizeof(uint64_t);
	}
};

class SnesVoxelSignatureDictionaryBuilder
{
private:
	static constexpr uint32_t MaximumDictionaryEntries = UINT16_MAX;
	static constexpr uint32_t HashTableCapacity = 1U << 17;
	static constexpr uint32_t EmptyIndex = UINT32_MAX;
	static_assert(
		HashTableCapacity >= (MaximumDictionaryEntries + 1) * 2,
		"Signature dictionary table must remain below 50% load"
	);

	struct HashEntry
	{
		uint64_t Signature = 0;
		uint32_t DictionaryIndex = EmptyIndex;
	};

	std::vector<HashEntry> _hashTable;

	static uint64_t ReadSignature(
		const SnesVoxelSignatureSurfaceView& surface,
		size_t index
	)
	{
		uint64_t value = 0;
		const uint8_t* source = surface.Data + index * surface.Stride;
		for(uint8_t byteIndex = 0; byteIndex < sizeof(value); byteIndex++) {
			value |= (uint64_t)source[byteIndex] << (byteIndex * 8);
		}
		return value;
	}

	static uint64_t MixSignature(uint64_t value)
	{
		value ^= value >> 30;
		value *= 0xBF58476D1CE4E5B9ULL;
		value ^= value >> 27;
		value *= 0x94D049BB133111EBULL;
		return value ^ (value >> 31);
	}

	static uint64_t HashRow(
		const SnesVoxelSignatureSurfaceView& surface,
		size_t rowStart,
		uint16_t width
	)
	{
		// Versioned FNV-1a payload over explicit little-endian signatures.
		uint64_t hash = 1469598103934665603ULL;
		hash ^= 1;
		hash *= 1099511628211ULL;
		for(uint16_t x = 0; x < width; x++) {
			const uint64_t value = ReadSignature(surface, rowStart + x);
			for(uint8_t byteIndex = 0; byteIndex < sizeof(value); byteIndex++) {
				hash ^= (uint8_t)(value >> (byteIndex * 8));
				hash *= 1099511628211ULL;
			}
		}
		return hash;
	}

	bool FindOrInsert(
		uint64_t signature,
		SnesVoxelCompressedSignatureFrame& output,
		uint16_t& dictionaryIndex
	)
	{
		const uint32_t mask = HashTableCapacity - 1;
		uint32_t slot = (uint32_t)MixSignature(signature) & mask;
		for(uint32_t probe = 0; probe < HashTableCapacity; probe++) {
			HashEntry& entry = _hashTable[slot];
			if(entry.DictionaryIndex == EmptyIndex) {
				if(output.Dictionary.size() >= MaximumDictionaryEntries) {
					return false;
				}
				entry.Signature = signature;
				entry.DictionaryIndex =
					(uint32_t)output.Dictionary.size();
				output.Dictionary.push_back(signature);
				dictionaryIndex = (uint16_t)entry.DictionaryIndex;
				return true;
			}
			if(entry.Signature == signature) {
				dictionaryIndex = (uint16_t)entry.DictionaryIndex;
				return true;
			}
			slot = (slot + 1) & mask;
		}
		return false;
	}

public:
	bool Build(
		const SnesVoxelSignatureSurfaceView* surfaces,
		uint8_t surfaceCount,
		uint16_t width,
		uint16_t height,
		SnesVoxelCompressedSignatureFrame& output
	)
	{
		output.Clear();
		if(surfaces == nullptr || surfaceCount == 0 ||
			surfaceCount >
				SnesVoxelCompressedSignatureFrame::MaximumSurfaceCount ||
			width == 0 || height == 0) {
			return false;
		}
		const size_t pixelCount = (size_t)width * height;
		if(pixelCount > SIZE_MAX / surfaceCount ||
			pixelCount * surfaceCount > SIZE_MAX / sizeof(uint16_t)) {
			return false;
		}
		for(uint8_t surface = 0; surface < surfaceCount; surface++) {
			if(surfaces[surface].Data == nullptr ||
				surfaces[surface].Stride < sizeof(uint64_t)) {
				return false;
			}
		}

		try {
			if(_hashTable.size() != HashTableCapacity) {
				_hashTable.resize(HashTableCapacity);
			}
			std::fill(_hashTable.begin(), _hashTable.end(), HashEntry {});
			output.Dictionary.reserve(std::min<size_t>(
				MaximumDictionaryEntries,
				pixelCount
			));
			output.Indices.resize(pixelCount * surfaceCount);
			output.RowHashes.resize((size_t)height * surfaceCount);

			for(uint8_t surfaceIndex = 0;
				surfaceIndex < surfaceCount; surfaceIndex++) {
				const SnesVoxelSignatureSurfaceView& surface =
					surfaces[surfaceIndex];
				const size_t surfaceBase = pixelCount * surfaceIndex;
				for(uint16_t y = 0; y < height; y++) {
					const size_t rowStart = (size_t)y * width;
					output.RowHashes[(size_t)surfaceIndex * height + y] =
						HashRow(surface, rowStart, width);
					for(uint16_t x = 0; x < width; x++) {
						const size_t pixelIndex = rowStart + x;
						uint16_t dictionaryIndex = 0;
						if(!FindOrInsert(
							ReadSignature(surface, pixelIndex),
							output,
							dictionaryIndex
						)) {
							output.Clear();
							return false;
						}
						output.Indices[surfaceBase + pixelIndex] =
							dictionaryIndex;
					}
				}
			}
		} catch(...) {
			output.Clear();
			return false;
		}

		output.Width = width;
		output.Height = height;
		output.SurfaceCount = surfaceCount;
		output.SourceBytes =
			(uint64_t)pixelCount * surfaceCount * sizeof(uint64_t);
		output.CompressedBytes =
			output.Dictionary.size() * sizeof(uint64_t) +
			output.Indices.size() * sizeof(uint16_t) +
			output.RowHashes.size() * sizeof(uint64_t);
		output.Valid = true;
		return true;
	}

	static bool DecompressSurface(
		const SnesVoxelCompressedSignatureFrame& input,
		uint8_t surfaceIndex,
		uint64_t* output,
		size_t outputCount
	)
	{
		if(!input.Valid || output == nullptr ||
			surfaceIndex >= input.SurfaceCount) {
			return false;
		}
		const size_t pixelCount = (size_t)input.Width * input.Height;
		if(outputCount < pixelCount ||
			input.Indices.size() != pixelCount * input.SurfaceCount) {
			return false;
		}
		const size_t base = pixelCount * surfaceIndex;
		for(size_t index = 0; index < pixelCount; index++) {
			const uint16_t dictionaryIndex = input.Indices[base + index];
			if(dictionaryIndex >= input.Dictionary.size()) return false;
			output[index] = input.Dictionary[dictionaryIndex];
		}
		return true;
	}

	void ReleaseScratch()
	{
		_hashTable.clear();
		_hashTable.shrink_to_fit();
	}

	size_t GetScratchCapacityBytes() const
	{
		return _hashTable.capacity() * sizeof(HashEntry);
	}
};
