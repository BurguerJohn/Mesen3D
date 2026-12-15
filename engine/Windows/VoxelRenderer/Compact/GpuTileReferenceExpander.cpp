#include "GpuTileReferenceExpander.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>

namespace
{
	using namespace VoxelRenderer;

	constexpr size_t SnesRgb555ColorCount = 0x8000;

	uint32_t DecodeDensity(const GpuTileAssetHeader& asset)
	{
		return (asset.FlagsAndDensity & GpuTileAssetDensityMask) >>
			GpuTileAssetDensityShift;
	}

	uint32_t FloatBits(float value)
	{
		uint32_t result = 0;
		std::memcpy(&result, &value, sizeof(result));
		return result;
	}

	bool SameHinge(
		const GpuTileOccurrence& left,
		const GpuTileOccurrence& right
	)
	{
		return FloatBits(left.HingePivotY) == FloatBits(right.HingePivotY) &&
			FloatBits(left.HingePivotZ) == FloatBits(right.HingePivotZ) &&
			FloatBits(left.HingeSin) == FloatBits(right.HingeSin) &&
			FloatBits(left.HingeCos) == FloatBits(right.HingeCos);
	}

	uint32_t SurfaceIdentity(uint32_t metadata)
	{
		if(IsBackgroundMetadata(metadata)) {
			return 0x10000U | DecodeBackgroundLayer(metadata);
		}
		if(IsObjMetadata(metadata)) {
			return 0x20000U | ((metadata >> 8) & 0x7FU);
		}
		return metadata;
	}

	bool GetAssetByIndex(
		const GpuTileAssetRegistrySnapshot& assets,
		uint32_t assetIndex,
		const GpuTileAssetHeader*& output
	)
	{
		if(assetIndex >= assets.Headers.size() ||
			assetIndex >= assets.ActiveAssetSlots.size() ||
			assets.ActiveAssetSlots[assetIndex] == 0) {
			return false;
		}
		output = &assets.Headers[assetIndex];
		return true;
	}

	bool GetPrimaryAsset(
		const GpuTileAssetRegistrySnapshot& assets,
		const GpuTileOccurrence& occurrence,
		const GpuTileAssetHeader*& output
	)
	{
		return GetAssetByIndex(
			assets,
			DecodeGpuTilePrimaryAsset(occurrence.AssetIndex),
			output
		);
	}

	bool GetChannelAsset(
		const GpuTileAssetRegistrySnapshot& assets,
		const GpuTileOccurrence& occurrence,
		uint32_t authoredFlag,
		uint32_t primaryCanonicalCell,
		const GpuTileAssetHeader*& output,
		uint32_t& outputCanonicalCell
	)
	{
		const GpuTileAssetHeader* primary = nullptr;
		if(!GetPrimaryAsset(assets, occurrence, primary)) return false;
		if((primary->FlagsAndDensity & authoredFlag) != 0) {
			output = primary;
			outputCanonicalCell = primaryCanonicalCell;
			return true;
		}
		const uint32_t fallbackIndex =
			DecodeGpuTileFallbackAsset(occurrence.AssetIndex);
		const GpuTileAssetHeader* fallback = nullptr;
		if(fallbackIndex != assets.DefaultAssetIndex &&
			GetAssetByIndex(assets, fallbackIndex, fallback) &&
			(fallback->FlagsAndDensity & authoredFlag) != 0) {
			output = fallback;
			outputCanonicalCell = GpuTileFallbackCanonicalCell(
				occurrence.AssetIndex,
				primaryCanonicalCell
			);
			return true;
		}
		outputCanonicalCell = primaryCanonicalCell;
		return GetAssetByIndex(assets, assets.DefaultAssetIndex, output);
	}

	bool ResolveDepth(
		const GpuTileAssetRegistrySnapshot& assets,
		const GpuTileOccurrence& occurrence,
		uint32_t displayedCell,
		uint32_t density,
		uint32_t subIndex,
		float geometryScale,
		float& depth,
		float& top
	)
	{
		const GpuTileAssetHeader* asset = nullptr;
		if(!GetPrimaryAsset(assets, occurrence, asset) ||
			DecodeDensity(*asset) != density) {
			return false;
		}
		const uint32_t canonicalCell = GpuTileDisplayedCellToCanonical(
			occurrence,
			displayedCell
		);
		const GpuTileAssetHeader* depthAsset = nullptr;
		uint32_t depthCell = 0;
		if(canonicalCell >= GpuTileAssetTexelCount ||
			!GetChannelAsset(
				assets,
				occurrence,
				GpuTileAssetAuthoredDepth,
				canonicalCell,
				depthAsset,
				depthCell
			) || depthAsset->DepthBase > assets.Depths.size() ||
			depthCell >= assets.Depths.size() - depthAsset->DepthBase) {
			return false;
		}
		const float authoredDepth = assets.Depths[
			depthAsset->DepthBase + depthCell
		];
		depth = (authoredDepth * asset->DepthMultiplier + asset->Weight) *
			geometryScale;
		if(asset->Randomness != 0.0f) {
			depth += asset->Randomness * geometryScale * ComputeGpuTileRandom(
				occurrence.RandomSeed,
				GpuTileDisplayedCellToCanonicalSourceIndex(
					occurrence,
					displayedCell
				),
				density,
				subIndex
			);
		}
		const float base = (asset->Displace + asset->OffsetZ) * geometryScale;
		top = base + depth;
		return std::isfinite(depth) && std::isfinite(top) && depth > 0.0f;
	}

	bool ResolveRelativeSpan(
		const GpuTileStreamPacket& stream,
		const GpuTileAssetRegistrySnapshot& assets,
		uint32_t occurrenceIndex,
		int32_t localX,
		int32_t localY,
		int32_t subX,
		int32_t subY,
		uint32_t density,
		float geometryScale,
		float& bottom,
		float& top
	)
	{
		if(occurrenceIndex >= stream.Occurrences.size() || density == 0) {
			return false;
		}
		const int32_t tileX = localX < 0 ? -1 : (localX >= 8 ? 1 : 0);
		const int32_t tileY = localY < 0 ? -1 : (localY >= 8 ? 1 : 0);
		uint32_t sampleOccurrence = occurrenceIndex;
		if(tileX != 0 || tileY != 0) {
			uint32_t direction = 0;
			if(tileX == 0 && tileY < 0) direction = 0;
			else if(tileX > 0 && tileY < 0) direction = 1;
			else if(tileX > 0 && tileY == 0) direction = 2;
			else if(tileX > 0 && tileY > 0) direction = 3;
			else if(tileX == 0 && tileY > 0) direction = 4;
			else if(tileX < 0 && tileY > 0) direction = 5;
			else if(tileX < 0 && tileY == 0) direction = 6;
			else direction = 7;
			sampleOccurrence = DecodeGpuTileNeighbor(
				stream.Occurrences[occurrenceIndex], direction
			);
			if(sampleOccurrence == GpuTileInvalidOccurrence) return false;
		}
		localX = (localX + 8) & 7;
		localY = (localY + 8) & 7;
		if(subX < 0) subX += (int32_t)density;
		else if(subX >= (int32_t)density) subX -= (int32_t)density;
		if(subY < 0) subY += (int32_t)density;
		else if(subY >= (int32_t)density) subY -= (int32_t)density;
		const uint32_t displayedCell = (uint32_t)(localY * 8 + localX);
		const uint32_t firstOccurrence = sampleOccurrence;
		const GpuTileOccurrence& source = stream.Occurrences[occurrenceIndex];
		for(uint32_t attempt = 0;
			attempt < GpuTileMaximumCoSpatialOccurrences; attempt++) {
			if(sampleOccurrence >= stream.Occurrences.size()) return false;
			const GpuTileOccurrence& candidate =
				stream.Occurrences[sampleOccurrence];
			const GpuTileAssetHeader* asset = nullptr;
			if((candidate.PackedOrientationAndPage &
					GpuTileOccurrenceModelBacked) == 0 &&
				SameHinge(source, candidate) &&
				GpuTileMaskContains(candidate, displayedCell) &&
				GetPrimaryAsset(assets, candidate, asset) &&
				DecodeDensity(*asset) == density) {
				float depth = 0.0f;
				if(!ResolveDepth(
					assets,
					candidate,
					displayedCell,
					density,
					(uint32_t)subY * density + (uint32_t)subX,
					geometryScale,
					depth,
					top
				)) {
					return false;
				}
				bottom = top - depth;
				return true;
			}
			const uint32_t next = DecodeGpuTileCoSpatialNext(candidate);
			if(next == GpuTileInvalidOccurrence || next == firstOccurrence) break;
			sampleOccurrence = next;
		}
		return false;
	}

	uint32_t ResolveFaceMask(
		const GpuTileStreamPacket& stream,
		const GpuTileAssetRegistrySnapshot& assets,
		uint32_t occurrenceIndex,
		uint32_t localX,
		uint32_t localY,
		uint32_t subX,
		uint32_t subY,
		uint32_t density,
		float geometryScale,
		float bottom
	)
	{
		uint32_t faceMask = 0x3FU;
		const float bottomTolerance = std::max(
			std::abs(geometryScale) * 0.0001f,
			0.00001f
		);
		for(uint32_t edge = 0; edge < 4; edge++) {
			const int32_t edgeX = edge == 1 ? 1 : (edge == 3 ? -1 : 0);
			const int32_t edgeY = edge == 0 ? -1 : (edge == 2 ? 1 : 0);
			int32_t sampleLocalX = (int32_t)localX;
			int32_t sampleLocalY = (int32_t)localY;
			const int32_t sampleSubX = (int32_t)subX + edgeX;
			const int32_t sampleSubY = (int32_t)subY + edgeY;
			if(sampleSubX < 0) sampleLocalX--;
			else if(sampleSubX >= (int32_t)density) sampleLocalX++;
			if(sampleSubY < 0) sampleLocalY--;
			else if(sampleSubY >= (int32_t)density) sampleLocalY++;
			float neighborBottom = 0.0f;
			float neighborTop = 0.0f;
			if(ResolveRelativeSpan(
				stream,
				assets,
				occurrenceIndex,
				sampleLocalX,
				sampleLocalY,
				sampleSubX,
				sampleSubY,
				density,
				geometryScale,
				neighborBottom,
				neighborTop
			) && std::abs(neighborBottom - bottom) <= bottomTolerance) {
				// Heightmap cells sharing one base also share the averaged top
				// edge. Their touching quads are internal regardless of the two
				// original depth samples, so neither side needs a wall.
				faceMask &= ~(1U << (edge + 1));
			}
		}
		return faceMask;
	}

	void ResolveHeightmapCornerOffsets(
		const GpuTileStreamPacket& stream,
		const GpuTileAssetRegistrySnapshot& assets,
		uint32_t occurrenceIndex,
		uint32_t localX,
		uint32_t localY,
		uint32_t subX,
		uint32_t subY,
		uint32_t density,
		float geometryScale,
		float currentBottom,
		float currentTop,
		float (&offsets)[4]
	)
	{
		constexpr int32_t DirectionX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		constexpr int32_t DirectionY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		constexpr uint32_t CornerDirections[4][3] = {
			{ 0, 6, 7 },
			{ 0, 2, 1 },
			{ 4, 2, 3 },
			{ 4, 6, 5 }
		};
		const float bottomTolerance = std::max(
			std::abs(geometryScale) * 0.0001f,
			0.00001f
		);
		for(uint32_t corner = 0; corner < 4; corner++) {
			double sum = currentTop;
			uint32_t count = 1;
			for(uint32_t neighbor = 0; neighbor < 3; neighbor++) {
				const uint32_t direction = CornerDirections[corner][neighbor];
				int32_t sampleLocalX = (int32_t)localX;
				int32_t sampleLocalY = (int32_t)localY;
				const int32_t sampleSubX = (int32_t)subX + DirectionX[direction];
				const int32_t sampleSubY = (int32_t)subY + DirectionY[direction];
				if(sampleSubX < 0) sampleLocalX--;
				else if(sampleSubX >= (int32_t)density) sampleLocalX++;
				if(sampleSubY < 0) sampleLocalY--;
				else if(sampleSubY >= (int32_t)density) sampleLocalY++;
				float neighborBottom = 0.0f;
				float neighborTop = 0.0f;
				if(ResolveRelativeSpan(
					stream, assets, occurrenceIndex,
					sampleLocalX, sampleLocalY,
					sampleSubX, sampleSubY,
					density, geometryScale,
					neighborBottom, neighborTop
				) && std::abs(neighborBottom - currentBottom) <= bottomTolerance) {
					sum += neighborTop;
					count++;
				}
			}
			offsets[corner] = (float)(sum / count) - currentTop;
		}
	}

	bool ValidateNeighbors(
		const GpuTileStreamPacket& stream,
		const GpuTileAssetRegistrySnapshot& assets,
		size_t& errorIndex
	)
	{
		constexpr int32_t DeltaX[8] = { 0, 8, 8, 8, 0, -8, -8, -8 };
		constexpr int32_t DeltaY[8] = { -8, -8, 0, 8, 8, 8, 0, -8 };
		for(size_t index = 0; index < stream.Occurrences.size(); index++) {
			const GpuTileOccurrence& current = stream.Occurrences[index];
			const GpuTileAssetHeader* currentAsset = nullptr;
			if(!GetPrimaryAsset(assets, current, currentAsset)) {
				errorIndex = index;
				return false;
			}
			const bool currentModel = (current.PackedOrientationAndPage &
				GpuTileOccurrenceModelBacked) != 0;
			for(uint32_t direction = 0; direction < 8; direction++) {
			const uint32_t candidateIndex = DecodeGpuTileNeighbor(
				current, direction
			);
				if(candidateIndex == GpuTileInvalidOccurrence) {
					continue;
				}
				if(currentModel || candidateIndex >= stream.Occurrences.size()) {
					errorIndex = index;
					return false;
				}
				const GpuTileOccurrence& candidate =
					stream.Occurrences[candidateIndex];
				const GpuTileAssetHeader* candidateAsset = nullptr;
				if(!GetPrimaryAsset(assets, candidate, candidateAsset) ||
					(candidate.PackedOrientationAndPage &
						GpuTileOccurrenceModelBacked) != 0 ||
					SurfaceIdentity(current.Metadata) !=
						SurfaceIdentity(candidate.Metadata) ||
					!SameHinge(current, candidate) ||
					DecodeDensity(*currentAsset) != DecodeDensity(*candidateAsset) ||
					(int32_t)DecodeGpuTileOriginX(candidate.PackedOriginXY) !=
						(int32_t)DecodeGpuTileOriginX(current.PackedOriginXY) + DeltaX[direction] ||
					(int32_t)DecodeGpuTileOriginY(candidate.PackedOriginXY) !=
						(int32_t)DecodeGpuTileOriginY(current.PackedOriginXY) + DeltaY[direction]) {
					errorIndex = index;
					return false;
				}
			}
		}
		return true;
	}
}

namespace VoxelRenderer
{
	const char* GpuTileExpansionErrorName(GpuTileExpansionError error)
	{
		switch(error) {
			case GpuTileExpansionError::None: return "none";
			case GpuTileExpansionError::InvalidPacket: return "invalid-packet";
			case GpuTileExpansionError::ResourceGenerationMismatch: return "resource-generation-mismatch";
			case GpuTileExpansionError::AssetGenerationMismatch: return "asset-generation-mismatch";
			case GpuTileExpansionError::AssetRevisionMismatch: return "asset-revision-mismatch";
			case GpuTileExpansionError::ColorLookupRevisionMismatch: return "color-lookup-revision-mismatch";
			case GpuTileExpansionError::InvalidColorLookup: return "invalid-color-lookup";
			case GpuTileExpansionError::InvalidAsset: return "invalid-asset";
			case GpuTileExpansionError::InvalidReference: return "invalid-reference";
			case GpuTileExpansionError::IncoherentVisibleMask: return "incoherent-visible-mask";
			case GpuTileExpansionError::InvalidDensity: return "invalid-density";
			case GpuTileExpansionError::InvalidDepth: return "invalid-depth";
			case GpuTileExpansionError::InvalidNeighbor: return "invalid-neighbor";
			case GpuTileExpansionError::InstanceLimitExceeded: return "instance-limit-exceeded";
			case GpuTileExpansionError::AllocationFailed: return "allocation-failed";
		}
		return "unknown";
	}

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
	)
	{
		output.clear();
		stats = {};
		auto fail = [&](GpuTileExpansionError error, GpuTileStreamKind stream,
			size_t index) {
			stats.Error = error;
			stats.ErrorStream = stream;
			stats.ErrorIndex = index;
			output.clear();
			return false;
		};
		if(!packet.Valid ||
			packet.LayoutVersion != GpuTileFrameLayoutVersion ||
			packet.CaptureWidth == 0 || packet.CaptureHeight == 0 ||
			packet.AssetCount == 0 || packet.AssetCount != assets.Headers.size() ||
			assets.ActiveAssetSlots.size() != assets.Headers.size()) {
			return fail(GpuTileExpansionError::InvalidPacket,
				GpuTileStreamKind::Background, SIZE_MAX);
		}
		if(packet.ResourceGeneration != activeResourceGeneration) {
			return fail(GpuTileExpansionError::ResourceGenerationMismatch,
				GpuTileStreamKind::Background, SIZE_MAX);
		}
		if(packet.AssetTableGeneration != assets.TableGeneration) {
			return fail(GpuTileExpansionError::AssetGenerationMismatch,
				GpuTileStreamKind::Background, SIZE_MAX);
		}
		if(packet.AssetContentRevision != assets.RegistryContentRevision) {
			return fail(GpuTileExpansionError::AssetRevisionMismatch,
				GpuTileStreamKind::Background, SIZE_MAX);
		}
		if(packet.ColorLookupRevision != colorLookupRevision) {
			return fail(GpuTileExpansionError::ColorLookupRevisionMismatch,
				GpuTileStreamKind::Background, SIZE_MAX);
		}
		if(colorLookup == nullptr || colorLookupCount < SnesRgb555ColorCount ||
			!std::isfinite(settings.CellSizeX) || settings.CellSizeX <= 0.0f ||
			!std::isfinite(settings.CellSizeY) || settings.CellSizeY <= 0.0f ||
			!std::isfinite(settings.GeometryScale) || settings.GeometryScale <= 0.0f) {
			return fail(GpuTileExpansionError::InvalidColorLookup,
				GpuTileStreamKind::Background, SIZE_MAX);
		}

		try {
			const GpuTileStreamPacket& background =
				packet.GetBackgroundStream();
			size_t neighborError = SIZE_MAX;
			if(!ValidateNeighbors(background, assets, neighborError)) {
				return fail(GpuTileExpansionError::InvalidNeighbor,
					GpuTileStreamKind::Background, neighborError);
			}
			if(!ValidateNeighbors(packet.Object, assets, neighborError)) {
				return fail(GpuTileExpansionError::InvalidNeighbor,
					GpuTileStreamKind::Object, neighborError);
			}

			size_t expandedCount = 0;
			auto countStream = [&](const GpuTileStreamPacket& stream,
				GpuTileStreamKind streamKind) {
				for(uint32_t density = 1; density <= GpuTileMaximumDensity; density++) {
					const size_t referenceCount = stream.RefsByDensity[density - 1].size();
					if(referenceCount >
						std::numeric_limits<size_t>::max() / (density * density)) {
						return false;
					}
					const size_t count = referenceCount * density * density;
					if(count > settings.MaximumExpandedInstances ||
						expandedCount > settings.MaximumExpandedInstances - count) {
						return false;
					}
					expandedCount += count;
					if(streamKind == GpuTileStreamKind::Background) {
						stats.BackgroundReferenceCount += referenceCount;
					} else {
						stats.ObjectReferenceCount += referenceCount;
					}
				}
				return true;
			};
			if(!countStream(background, GpuTileStreamKind::Background) ||
				!countStream(packet.Object, GpuTileStreamKind::Object)) {
				return fail(GpuTileExpansionError::InstanceLimitExceeded,
					GpuTileStreamKind::Background, SIZE_MAX);
			}
			output.reserve(expandedCount);

			auto expandStream = [&](const GpuTileStreamPacket& stream,
				GpuTileStreamKind streamKind) {
				std::vector<uint64_t> referencedMasks(stream.Occurrences.size(), 0);
				for(uint32_t density = 1; density <= GpuTileMaximumDensity; density++) {
					const auto& references = stream.RefsByDensity[density - 1];
					for(size_t referenceIndex = 0;
						referenceIndex < references.size(); referenceIndex++) {
						const GpuVoxelRef& reference = references[referenceIndex];
						const uint32_t occurrenceIndex =
							DecodeGpuVoxelRefOccurrence(reference);
						const uint32_t displayedCell = DecodeGpuVoxelRefCell(reference);
						if(occurrenceIndex >= stream.Occurrences.size() ||
							displayedCell >= GpuTileCellCount) {
							return fail(GpuTileExpansionError::InvalidReference,
								streamKind, referenceIndex);
						}
						const GpuTileOccurrence& occurrence =
							stream.Occurrences[occurrenceIndex];
						if(!GpuTileMaskContains(occurrence, displayedCell) ||
							(occurrence.PackedOrientationAndPage &
								GpuTileOccurrenceModelBacked) != 0 ||
							(referencedMasks[occurrenceIndex] &
								(1ULL << displayedCell)) != 0) {
							return fail(GpuTileExpansionError::InvalidReference,
								streamKind, referenceIndex);
						}
						referencedMasks[occurrenceIndex] |= 1ULL << displayedCell;
						const GpuTileAssetHeader* asset = nullptr;
						if(!GetPrimaryAsset(assets, occurrence, asset)) {
							return fail(GpuTileExpansionError::InvalidAsset,
								streamKind, occurrenceIndex);
						}
						if(DecodeDensity(*asset) != density) {
							return fail(GpuTileExpansionError::InvalidDensity,
								streamKind, occurrenceIndex);
						}
						const uint32_t canonicalCell =
							GpuTileDisplayedCellToCanonical(occurrence, displayedCell);
						const GpuTileAssetHeader* materialAsset = nullptr;
						uint32_t materialCell = 0;
						if(!GetChannelAsset(
							assets,
							occurrence,
							GpuTileAssetAuthoredMaterial,
							canonicalCell,
							materialAsset,
							materialCell
						) || materialAsset->MaterialBase > assets.Materials.size() ||
							materialCell >= assets.Materials.size() - materialAsset->MaterialBase) {
							return fail(GpuTileExpansionError::InvalidAsset,
								streamKind, occurrenceIndex);
						}
						const uint32_t localX = displayedCell & 7U;
						const uint32_t localY = displayedCell >> 3;
						for(uint32_t subY = 0; subY < density; subY++) {
							for(uint32_t subX = 0; subX < density; subX++) {
								const uint32_t subIndex = subY * density + subX;
								float depth = 0.0f;
								float top = 0.0f;
								if(!ResolveDepth(
									assets, occurrence, displayedCell, density,
									subIndex, settings.GeometryScale, depth, top
								)) {
									return fail(GpuTileExpansionError::InvalidDepth,
										streamKind, referenceIndex);
								}
								GpuVoxelInstance instance;
								const float worldX =
									(float)DecodeGpuTileOriginX(occurrence.PackedOriginXY) +
									(float)localX + asset->OffsetX +
									((float)subX + 0.5f) / density;
								const float worldY =
									(float)DecodeGpuTileOriginY(occurrence.PackedOriginXY) +
									(float)localY + asset->OffsetY +
									((float)subY + 0.5f) / density;
								instance.Position[0] = worldX * settings.CellSizeX;
								instance.Position[1] = worldY * settings.CellSizeY;
								instance.Position[2] = top - depth * 0.5f;
								instance.SizeX = settings.CellSizeX / density;
								instance.SizeY = settings.CellSizeY / density;
								instance.SizeZ = depth;
								const uint16_t palette = DecodeGpuVoxelRefPalette(reference);
								instance.PaletteReference = palette == GpuTilePaletteUnavailable
									? 0xFFFFFFFFU : palette;
								instance.PackedColor = colorLookup[
									DecodeGpuVoxelRefRgb555(reference)
								] | 0xFF000000U;
								instance.Metadata = occurrence.Metadata &
									~MetadataCompositionPriorityMask;
								instance.Metadata |= EncodeCompositionPriority(
									DecodeGpuVoxelRefCompositionPriority(reference)
								);
								if(IsObjMetadata(instance.Metadata)) {
									instance.Metadata = (instance.Metadata & ~0x03U) |
										DecodeGpuVoxelRefObjPriority(reference);
								}
								if((instance.Metadata & MetadataTileEdgeModeValidFlag) != 0) {
									if((asset->FlagsAndDensity & GpuTileAssetSoftEdges) != 0) {
										instance.Metadata |= MetadataTileSoftEdgesFlag;
									} else {
										instance.Metadata &= ~MetadataTileSoftEdgesFlag;
									}
								}
								if(density > 1) {
									instance.Metadata |= MetadataDensitySubvoxelFlag;
								}
								instance.DebugId = ComputeGpuTileDebugId(
									occurrence.DebugBase,
									GpuTileDisplayedCellToCanonicalSourceIndex(
										occurrence, displayedCell
									),
									density,
									subIndex,
									instance.Metadata
								);
								instance.PackedMaterial = assets.Materials[
									materialAsset->MaterialBase + materialCell
								];
								instance.MaterialId = ResolveFaceMask(
									stream,
									assets,
									occurrenceIndex,
									localX,
									localY,
									subX,
									subY,
									density,
									settings.GeometryScale,
									top - depth
								) | ((subIndex & 0xFFU) << 8) |
									((density & 0x0FU) << 16);
								instance.HingePivotY = occurrence.HingePivotY;
								instance.HingePivotZ = occurrence.HingePivotZ;
								instance.HingeSin = occurrence.HingeSin;
								instance.HingeCos = occurrence.HingeCos;
								ResolveHeightmapCornerOffsets(
									stream,
									assets,
									occurrenceIndex,
									localX,
									localY,
									subX,
									subY,
									density,
									settings.GeometryScale,
									top - depth,
									top,
									instance.TopCornerOffsets
								);

								output.push_back(instance);
							}
						}
					}
				}
				for(size_t occurrenceIndex = 0;
					occurrenceIndex < stream.Occurrences.size(); occurrenceIndex++) {
					const GpuTileOccurrence& occurrence =
						stream.Occurrences[occurrenceIndex];
					const uint64_t mask =
						(uint64_t)occurrence.VisibleMaskLo |
						((uint64_t)occurrence.VisibleMaskHi << 32);
					const bool model = (occurrence.PackedOrientationAndPage &
						GpuTileOccurrenceModelBacked) != 0;
					if(model) {
						stats.ModelOccurrenceCount++;
					} else if(mask != referencedMasks[occurrenceIndex]) {
						return fail(GpuTileExpansionError::IncoherentVisibleMask,
							streamKind, occurrenceIndex);
					}
				}
				return true;
			};

			if(!expandStream(background, GpuTileStreamKind::Background)) {
				return false;
			}
			stats.BackgroundInstanceCount = output.size();
			if(!expandStream(packet.Object, GpuTileStreamKind::Object)) {
				return false;
			}
			stats.ObjectInstanceCount = output.size() -
				stats.BackgroundInstanceCount;
			stats.Error = GpuTileExpansionError::None;
			stats.ErrorIndex = SIZE_MAX;
			return true;
		} catch(const std::bad_alloc&) {
			return fail(GpuTileExpansionError::AllocationFailed,
				GpuTileStreamKind::Background, SIZE_MAX);
		}
	}
}
