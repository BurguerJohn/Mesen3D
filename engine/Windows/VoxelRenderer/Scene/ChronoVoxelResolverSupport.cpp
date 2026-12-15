#include "Common.h"
#include "ChronoVoxelResolverSupport.h"
#include "../Compact/GpuTileSceneTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace VoxelRenderer::SceneDetails
{
	bool VoxelEnvironmentFlagEnabled(const char* name)
	{
		char value[2] = {};
		const DWORD length = GetEnvironmentVariableA(
			name, value, (DWORD)std::size(value)
		);
		return length == 1 && value[0] == '1';
	}

	bool CompactCuboidProducerEnabled()
	{
		static const bool enabled = []() {
			const bool forceLegacy = VoxelEnvironmentFlagEnabled(
				"MESEN_VOXEL_LEGACY_CUBOIDS"
			);
			const bool forceCompact = VoxelEnvironmentFlagEnabled(
				"MESEN_VOXEL_COMPACT_CUBOIDS"
			);
			const bool shadow = VoxelEnvironmentFlagEnabled(
				"MESEN_VOXEL_COMPACT_SHADOW"
			);
			return !forceLegacy || forceCompact || shadow;
		}();
		return enabled;
	}

	bool CompactShadowValidationEnabled()
	{
		static const bool enabled = VoxelEnvironmentFlagEnabled(
			"MESEN_VOXEL_COMPACT_SHADOW"
		);
		return enabled;
	}

	bool CompactGpuSubmissionEnabled()
	{
		static const bool enabled = []() {
			const bool forceLegacy = VoxelEnvironmentFlagEnabled(
				"MESEN_VOXEL_LEGACY_CUBOIDS"
			);
			const bool forceCompact = VoxelEnvironmentFlagEnabled(
				"MESEN_VOXEL_COMPACT_CUBOIDS"
			);
			const bool shadow = CompactShadowValidationEnabled();
			return forceCompact || (!forceLegacy && !shadow);
		}();
		return enabled;
	}

	uint8_t TransformCompiledFaceMask(
		uint8_t mask,
		bool flipX,
		bool flipY
	)
	{
		uint8_t transformed = mask &
			(VoxelRenderer::VoxelFaceTop |
				VoxelRenderer::VoxelFaceBottom);
		if((mask & VoxelRenderer::VoxelFaceNorth) != 0) {
			transformed |= flipY
				? VoxelRenderer::VoxelFaceSouth
				: VoxelRenderer::VoxelFaceNorth;
		}
		if((mask & VoxelRenderer::VoxelFaceSouth) != 0) {
			transformed |= flipY
				? VoxelRenderer::VoxelFaceNorth
				: VoxelRenderer::VoxelFaceSouth;
		}
		if((mask & VoxelRenderer::VoxelFaceEast) != 0) {
			transformed |= flipX
				? VoxelRenderer::VoxelFaceWest
				: VoxelRenderer::VoxelFaceEast;
		}
		if((mask & VoxelRenderer::VoxelFaceWest) != 0) {
			transformed |= flipX
				? VoxelRenderer::VoxelFaceEast
				: VoxelRenderer::VoxelFaceWest;
		}
		return transformed;
	}

	uint64_t RotateLeft(uint64_t value, int count)
	{
		return (value << count) | (value >> (64 - count));
	}

	uint64_t ReadLittleEndian64(const uint8_t* data)
	{
		uint64_t value = 0;
		for(int index = 7; index >= 0; index--) {
			value = (value << 8) | data[index];
		}
		return value;
	}

	uint32_t ReadLittleEndian32(const uint8_t* data)
	{
		return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
	}

	uint64_t XxHashRound(uint64_t accumulator, uint64_t lane)
	{
		constexpr uint64_t Prime1 = 11400714785074694791ULL;
		constexpr uint64_t Prime2 = 14029467366897019727ULL;
		accumulator += lane * Prime2;
		accumulator = RotateLeft(accumulator, 31);
		return accumulator * Prime1;
	}

	uint64_t XxHash64(const uint8_t* data, size_t length)
	{
		constexpr uint64_t Prime1 = 11400714785074694791ULL;
		constexpr uint64_t Prime2 = 14029467366897019727ULL;
		constexpr uint64_t Prime3 = 1609587929392839161ULL;
		constexpr uint64_t Prime4 = 9650029242287828579ULL;
		constexpr uint64_t Prime5 = 2870177450012600261ULL;
		size_t offset = 0;
		uint64_t hash = 0;

		if(length >= 32) {
			uint64_t v1 = Prime1 + Prime2;
			uint64_t v2 = Prime2;
			uint64_t v3 = 0;
			uint64_t v4 = 0 - Prime1;
			size_t limit = length - 32;
			do {
				v1 = XxHashRound(v1, ReadLittleEndian64(data + offset)); offset += 8;
				v2 = XxHashRound(v2, ReadLittleEndian64(data + offset)); offset += 8;
				v3 = XxHashRound(v3, ReadLittleEndian64(data + offset)); offset += 8;
				v4 = XxHashRound(v4, ReadLittleEndian64(data + offset)); offset += 8;
			} while(offset <= limit);

			hash = RotateLeft(v1, 1) + RotateLeft(v2, 7) + RotateLeft(v3, 12) + RotateLeft(v4, 18);
			for(uint64_t value : { v1, v2, v3, v4 }) {
				hash ^= XxHashRound(0, value);
				hash = hash * Prime1 + Prime4;
			}
		} else {
			hash = Prime5;
		}

		hash += length;
		while(offset + 8 <= length) {
			hash ^= XxHashRound(0, ReadLittleEndian64(data + offset));
			hash = RotateLeft(hash, 27) * Prime1 + Prime4;
			offset += 8;
		}
		if(offset + 4 <= length) {
			hash ^= (uint64_t)ReadLittleEndian32(data + offset) * Prime1;
			hash = RotateLeft(hash, 23) * Prime2 + Prime3;
			offset += 4;
		}
		while(offset < length) {
			hash ^= (uint64_t)data[offset] * Prime5;
			hash = RotateLeft(hash, 11) * Prime1;
			offset++;
		}

		hash ^= hash >> 33;
		hash *= Prime2;
		hash ^= hash >> 29;
		hash *= Prime3;
		hash ^= hash >> 32;
		return hash;
	}

	std::vector<uint8_t> TransformPixels(const std::vector<uint8_t>& source, int width, int height, CanonicalTransform transform)
	{
		std::vector<uint8_t> output(source.size());
		bool flipX = transform == CanonicalTransform::FlipX || transform == CanonicalTransform::FlipXY;
		bool flipY = transform == CanonicalTransform::FlipY || transform == CanonicalTransform::FlipXY;
		for(int y = 0; y < height; y++) {
			int sourceY = flipY ? height - y - 1 : y;
			for(int x = 0; x < width; x++) {
				int sourceX = flipX ? width - x - 1 : x;
				output[y * width + x] = source[sourceY * width + sourceX];
			}
		}
		return output;
	}

	std::pair<std::vector<uint8_t>, CanonicalTransform> Canonicalize(const std::vector<uint8_t>& source, int width, int height)
	{
		std::vector<uint8_t> best = source;
		CanonicalTransform bestTransform = CanonicalTransform::None;
		for(uint8_t value = (uint8_t)CanonicalTransform::FlipX; value <= (uint8_t)CanonicalTransform::FlipXY; value++) {
			CanonicalTransform transform = (CanonicalTransform)value;
			std::vector<uint8_t> candidate = TransformPixels(source, width, height, transform);
			if(std::lexicographical_compare(candidate.begin(), candidate.end(), best.begin(), best.end())) {
				best = std::move(candidate);
				bestTransform = transform;
			}
		}
		return { std::move(best), bestTransform };
	}

	uint64_t ComputeSignature(const std::vector<uint8_t>& pixels, int width, int height)
	{
		std::vector<uint8_t> payload(5 + pixels.size());
		payload[0] = 1;
		payload[1] = (uint8_t)width;
		payload[2] = (uint8_t)(width >> 8);
		payload[3] = (uint8_t)height;
		payload[4] = (uint8_t)(height >> 8);
		std::copy(pixels.begin(), pixels.end(), payload.begin() + 5);
		return XxHash64(payload.data(), payload.size());
	}

	uint32_t ComputeTileOccurrenceDebugBase(
		uint64_t sourceIdentity,
		uint32_t surfaceGroup,
		uint32_t stableCoordinate0,
		uint32_t stableCoordinate1
	)
	{
		uint32_t seed =
			(uint32_t)(sourceIdentity ^ (sourceIdentity >> 32));
		seed ^= VoxelRenderer::MixGpuTileValue(
			surfaceGroup * 0x9E3779B9U
		);
		seed ^= VoxelRenderer::MixGpuTileValue(
			stableCoordinate0 * 0x85EBCA6BU
		);
		seed ^= VoxelRenderer::MixGpuTileValue(
			stableCoordinate1 * 0xC2B2AE35U
		);
		return VoxelRenderer::MixGpuTileValue(seed);
	}

	uint32_t ComputeTileCanonicalCell(uint8_t tileUv)
	{
		return (uint32_t)(tileUv & 0x07U) +
			(uint32_t)((tileUv >> 4) & 0x07U) * 8U;
	}

	float ComputeDeterministicRandomHeight(
		uint64_t tileSignature,
		uint8_t tileUv,
		uint32_t density,
		uint32_t subVoxelIndex
	)
	{
		const uint32_t canonicalSourceIndex =
			(uint32_t)(tileUv & 0x07U) +
			(uint32_t)((tileUv >> 4) & 0x07U) * 8U;
		return VoxelRenderer::ComputeGpuTileRandom(
			(uint32_t)(tileSignature ^ (tileSignature >> 32)),
			canonicalSourceIndex,
			density,
			subVoxelIndex
		);
	}

	TileHinge BuildTileHinge(
		uint8_t uv,
		bool hasPivot,
		float pivotY,
		float rotation,
		float pivotZ,
		float pixelCenterY,
		float pixelScaleY,
		float canonicalFractionY
	)
	{
		TileHinge hinge;
		if(!hasPivot || rotation <= 0.0f) {
			return hinge;
		}
		const float orientation =
			(uv & 0x80) != 0 ? -1.0f : 1.0f;
		const float canonicalCenterY =
			(float)((uv >> 4) & 0x07) + canonicalFractionY;
		const float angle =
			std::clamp(rotation, 0.0f, 1.0f) *
			1.57079632679489661923f;
		hinge.PivotY =
			pixelCenterY +
			(pivotY - canonicalCenterY) *
				pixelScaleY * orientation;
		hinge.PivotZ = pivotZ;
		// SNES screen Y grows downward, so positive authored rotation uses
		// the opposite mathematical sine to produce a visible +90° fold.
		// FlipY mirrors the pivot position, but every tile keeps the same
		// positive world-space rotation direction.
		hinge.Sin = -std::sin(angle);
		hinge.Cos = std::cos(angle);
		return hinge;
	}

	void ApplyTileHinge(
		VoxelRenderer::GpuVoxelInstance& instance,
		const TileHinge& hinge
	)
	{
		instance.HingePivotY = hinge.PivotY;
		instance.HingePivotZ = hinge.PivotZ;
		instance.HingeSin = hinge.Sin;
		instance.HingeCos = hinge.Cos;
	}

	void ApplyHeightmapCellCorners(
		std::vector<VoxelRenderer::GpuVoxelInstance>& instances
	)
	{
		struct VertexKey
		{
			int64_t X = 0;
			int64_t Y = 0;
			int64_t BaseZ = 0;
			uint32_t Surface = 0;
			uint32_t SizeX = 0;
			uint32_t SizeY = 0;
			uint32_t HingePivotY = 0;
			uint32_t HingePivotZ = 0;
			uint32_t HingeSin = 0;
			uint32_t HingeCos = 0;

			bool operator<(const VertexKey& right) const
			{
				return std::tie(
					X, Y, BaseZ, Surface, SizeX, SizeY,
					HingePivotY, HingePivotZ, HingeSin, HingeCos
				) < std::tie(
					right.X, right.Y, right.BaseZ, right.Surface,
					right.SizeX, right.SizeY, right.HingePivotY,
					right.HingePivotZ, right.HingeSin, right.HingeCos
				);
			}
		};
		struct HeightSample
		{
			double Sum = 0.0;
			uint32_t Count = 0;
		};
		struct EdgeKey
		{
			VertexKey First;
			VertexKey Second;

			bool operator<(const EdgeKey& right) const
			{
				if(First < right.First) return true;
				if(right.First < First) return false;
				return Second < right.Second;
			}
		};
		auto floatBits = [](float value) {
			uint32_t bits = 0;
			std::memcpy(&bits, &value, sizeof(bits));
			return bits;
		};
		auto quantize = [](float value) {
			return (int64_t)std::llround((double)value * 4096.0);
		};
		auto surfaceIdentity = [](uint32_t metadata) {
			if(VoxelRenderer::IsBackgroundMetadata(metadata)) {
				return 0x10000U |
					VoxelRenderer::DecodeBackgroundLayer(metadata);
			}
			if(VoxelRenderer::IsObjMetadata(metadata)) {
				return 0x20000U | ((metadata >> 8) & 0x7FU);
			}
			return metadata;
		};
		auto makeKey = [=](
			const VoxelRenderer::GpuVoxelInstance& instance,
			uint32_t corner
		) {
			const float xSign = corner == 0 || corner == 3 ? -0.5f : 0.5f;
			const float ySign = corner < 2 ? -0.5f : 0.5f;
			VertexKey key;
			key.X = quantize(instance.Position[0] + xSign * instance.SizeX);
			key.Y = quantize(instance.Position[1] + ySign * instance.SizeY);
			key.BaseZ = quantize(instance.Position[2] - instance.SizeZ * 0.5f);
			key.Surface = surfaceIdentity(instance.Metadata);
			key.SizeX = floatBits(instance.SizeX);
			key.SizeY = floatBits(instance.SizeY);
			key.HingePivotY = floatBits(instance.HingePivotY);
			key.HingePivotZ = floatBits(instance.HingePivotZ);
			key.HingeSin = floatBits(instance.HingeSin);
			key.HingeCos = floatBits(instance.HingeCos);
			return key;
		};
		auto makeEdgeKey = [&](
			const VoxelRenderer::GpuVoxelInstance& instance,
			uint32_t edge
		) {
			constexpr uint32_t EdgeCorners[4][2] = {
				{ 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }
			};
			EdgeKey key {
				makeKey(instance, EdgeCorners[edge][0]),
				makeKey(instance, EdgeCorners[edge][1])
			};
			if(key.Second < key.First) std::swap(key.First, key.Second);
			return key;
		};

		std::map<VertexKey, HeightSample> vertices;
		std::map<EdgeKey, uint32_t> edges;
		for(const VoxelRenderer::GpuVoxelInstance& instance : instances) {
			const float top = instance.Position[2] + instance.SizeZ * 0.5f;
			if(!std::isfinite(top) || !std::isfinite(instance.SizeX) ||
				!std::isfinite(instance.SizeY) || instance.SizeX <= 0.0f ||
				instance.SizeY <= 0.0f || instance.SizeZ <= 0.0f) {
				continue;
			}
			for(uint32_t corner = 0; corner < 4; corner++) {
				HeightSample& sample = vertices[makeKey(instance, corner)];
				sample.Sum += top;
				sample.Count++;
			}
			for(uint32_t edge = 0; edge < 4; edge++) {
				edges[makeEdgeKey(instance, edge)]++;
			}
		}
		for(VoxelRenderer::GpuVoxelInstance& instance : instances) {
			const float top = instance.Position[2] + instance.SizeZ * 0.5f;
			for(uint32_t corner = 0; corner < 4; corner++) {
				const auto sample = vertices.find(makeKey(instance, corner));
				instance.TopCornerOffsets[corner] =
					sample != vertices.end() && sample->second.Count != 0
						? (float)(sample->second.Sum / sample->second.Count) - top
						: 0.0f;
			}
			uint32_t faceMask = instance.MaterialId & 0x3FU;
			if(faceMask == 0) faceMask = 0x3FU;
			for(uint32_t edge = 0; edge < 4; edge++) {
				const auto shared = edges.find(makeEdgeKey(instance, edge));
				if(shared != edges.end() && shared->second > 1) {
					faceMask &= ~(1U << (edge + 1));
				}
			}
			instance.MaterialId =
				(instance.MaterialId & ~0x3FU) | faceMask;
		}
	}

	bool NearlyEqual(float left, float right)
	{
		const float difference = std::abs(left - right);
		const float scale = std::max(
			1.0f,
			std::max(std::abs(left), std::abs(right))
		);
		return difference <= 0.00005f * scale;
	}

	bool CompactVisualLess(
		const VoxelRenderer::GpuVoxelInstance& left,
		const VoxelRenderer::GpuVoxelInstance& right
	)
	{
		// Pair the same spatial/visual voxel before comparing its diagnostic ID.
		// Sorting by DebugId first turns one ID disagreement into misleading
		// position mismatches between unrelated OBJ pixels and hides whether all
		// render-affecting fields already agree.
		const float leftFloats[] = {
			left.Position[1], left.Position[0], left.Position[2],
			left.SizeX, left.SizeY, left.SizeZ,
			left.HingePivotY, left.HingePivotZ,
			left.HingeSin, left.HingeCos,
			left.TopCornerOffsets[0], left.TopCornerOffsets[1],
			left.TopCornerOffsets[2], left.TopCornerOffsets[3]
		};
		const float rightFloats[] = {
			right.Position[1], right.Position[0], right.Position[2],
			right.SizeX, right.SizeY, right.SizeZ,
			right.HingePivotY, right.HingePivotZ,
			right.HingeSin, right.HingeCos,
			right.TopCornerOffsets[0], right.TopCornerOffsets[1],
			right.TopCornerOffsets[2], right.TopCornerOffsets[3]
		};
		for(size_t index = 0; index < std::size(leftFloats); index++) {
			if(leftFloats[index] != rightFloats[index]) {
				return leftFloats[index] < rightFloats[index];
			}
		}
		const uint32_t leftWords[] = {
			left.Metadata,
			left.PackedColor,
			left.PackedMaterial,
			left.PaletteReference,
			left.MaterialId,
			left.DebugId
		};
		const uint32_t rightWords[] = {
			right.Metadata,
			right.PackedColor,
			right.PackedMaterial,
			right.PaletteReference,
			right.MaterialId,
			right.DebugId
		};
		for(size_t index = 0; index < std::size(leftWords); index++) {
			if(leftWords[index] != rightWords[index]) {
				return leftWords[index] < rightWords[index];
			}
		}
		return false;
	}

	bool CompareCompactVisuals(
		std::vector<VoxelRenderer::GpuVoxelInstance>& compact,
		std::vector<VoxelRenderer::GpuVoxelInstance>& legacy,
		size_t& mismatchIndex,
		std::string& mismatchDetail
	)
	{
		mismatchIndex = SIZE_MAX;
		mismatchDetail.clear();
		if(compact.size() != legacy.size()) {
			mismatchIndex = std::min(compact.size(), legacy.size());
			mismatchDetail = "count(compact=" +
				std::to_string(compact.size()) + " legacy=" +
				std::to_string(legacy.size()) + ")";
			return false;
		}
		std::sort(compact.begin(), compact.end(), CompactVisualLess);
		std::sort(legacy.begin(), legacy.end(), CompactVisualLess);
		for(size_t index = 0; index < compact.size(); index++) {
			const auto& left = compact[index];
			const auto& right = legacy[index];
			auto compareWord = [
				&
			](const char* name, uint32_t compactValue, uint32_t legacyValue) {
				if(compactValue == legacyValue) return true;
				mismatchIndex = index;
				mismatchDetail = std::string(name) + "(compact=" +
					std::to_string(compactValue) + " legacy=" +
					std::to_string(legacyValue) + ") debug(compact=" +
					std::to_string(left.DebugId) + " legacy=" +
					std::to_string(right.DebugId) + ") position(compact=" +
					std::to_string(left.Position[0]) + "," +
					std::to_string(left.Position[1]) + "," +
					std::to_string(left.Position[2]) + " legacy=" +
					std::to_string(right.Position[0]) + "," +
					std::to_string(right.Position[1]) + "," +
					std::to_string(right.Position[2]) + ")";
				return false;
			};
			if(!compareWord("palette", left.PaletteReference,
				right.PaletteReference) ||
				!compareWord("color", left.PackedColor, right.PackedColor) ||
				!compareWord("metadata", left.Metadata, right.Metadata) ||
				!compareWord("material", left.PackedMaterial,
					right.PackedMaterial) ||
				!compareWord("materialId", left.MaterialId, right.MaterialId) ||
				!compareWord("debugId", left.DebugId, right.DebugId)) {
				return false;
			}
			const float leftFloats[] = {
				left.Position[0], left.Position[1], left.Position[2],
				left.SizeX, left.SizeY, left.SizeZ,
				left.HingePivotY, left.HingePivotZ,
				left.HingeSin, left.HingeCos,
				left.TopCornerOffsets[0], left.TopCornerOffsets[1],
				left.TopCornerOffsets[2], left.TopCornerOffsets[3]
			};
			const float rightFloats[] = {
				right.Position[0], right.Position[1], right.Position[2],
				right.SizeX, right.SizeY, right.SizeZ,
				right.HingePivotY, right.HingePivotZ,
				right.HingeSin, right.HingeCos,
				right.TopCornerOffsets[0], right.TopCornerOffsets[1],
				right.TopCornerOffsets[2], right.TopCornerOffsets[3]
			};
			for(size_t value = 0; value < std::size(leftFloats); value++) {
				if(!NearlyEqual(leftFloats[value], rightFloats[value])) {
					mismatchIndex = index;
					static constexpr const char* FloatNames[] = {
						"positionX", "positionY", "positionZ",
						"sizeX", "sizeY", "sizeZ",
						"hingePivotY", "hingePivotZ", "hingeSin", "hingeCos",
						"cornerNorthWest", "cornerNorthEast",
						"cornerSouthEast", "cornerSouthWest"
					};
					mismatchDetail = std::string(FloatNames[value]) +
						"(compact=" + std::to_string(leftFloats[value]) +
						" legacy=" + std::to_string(rightFloats[value]) +
						") debug(compact=" + std::to_string(left.DebugId) +
						" legacy=" + std::to_string(right.DebugId) + ")";
					return false;
				}
			}
		}
		return true;
	}

}
