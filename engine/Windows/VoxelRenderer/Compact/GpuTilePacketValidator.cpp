#include "GpuTilePacketValidator.h"
#include "../Runtime/VoxelRenderTypes.h"

#include <cmath>
#include <limits>
#include <new>

namespace
{
	using namespace VoxelRenderer;

	uint32_t AssetDensity(const GpuTileAssetHeader& asset)
	{
		return (asset.FlagsAndDensity & GpuTileAssetDensityMask) >>
			GpuTileAssetDensityShift;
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
}

namespace VoxelRenderer
{
	const char* GpuTilePacketValidationErrorName(
		GpuTilePacketValidationError error
	)
	{
		switch(error) {
			case GpuTilePacketValidationError::None: return "none";
			case GpuTilePacketValidationError::InvalidPacket:
				return "invalid-packet";
			case GpuTilePacketValidationError::InvalidAsset:
				return "invalid-asset";
			case GpuTilePacketValidationError::InvalidStream:
				return "invalid-stream";
			case GpuTilePacketValidationError::AllocationFailed:
				return "allocation-failed";
		}
		return "unknown";
	}

	bool ValidateCompactGpuTilePacket(
		const CompactGpuTileFramePacket& packet,
		const GpuTileAssetRegistrySnapshot& assets,
		const GpuTileColorLookupSnapshot& colors,
		const GpuTilePacketValidationContext& context,
		std::vector<uint64_t>& scratchMasks,
		GpuTilePacketValidationError& error
	)
	{
		error = GpuTilePacketValidationError::None;
		auto fail = [&error](GpuTilePacketValidationError value) {
			error = value;
			return false;
		};
		if(!packet.Valid ||
			packet.LayoutVersion != GpuTileFrameLayoutVersion ||
			packet.FrameNumber != context.ExpectedFrameNumber ||
			context.ExpectedResourceGeneration == 0 ||
			packet.ResourceGeneration !=
				context.ExpectedResourceGeneration ||
			context.ExpectedCaptureWidth == 0 ||
			context.MaximumCaptureHeight == 0 ||
			packet.CaptureWidth != context.ExpectedCaptureWidth ||
			packet.CaptureHeight == 0 ||
			packet.CaptureHeight > context.MaximumCaptureHeight ||
			packet.Reserved != 0 ||
			packet.BackgroundTopologyRevision == 0 ||
			packet.BackgroundGeometryRevision == 0 ||
			packet.BackgroundAppearanceRevision == 0 ||
			(packet.Coverage & GpuTileFrameCoverageBackground) == 0 ||
			(packet.Coverage & ~(GpuTileFrameCoverageBackground |
				GpuTileFrameCoverageObject)) != 0 ||
			(packet.GeometryFlags & ~1U) != 0 ||
			packet.AssetTableGeneration != assets.TableGeneration ||
			packet.AssetContentRevision != assets.RegistryContentRevision ||
			packet.ColorLookupRevision != colors.Revision ||
			colors.Revision == 0 ||
			packet.AssetCount != assets.Headers.size() ||
			assets.LayoutVersion != GpuTileAssetLayoutVersion ||
			assets.Headers.empty() ||
			assets.Headers.size() != assets.ActiveAssetSlots.size() ||
			assets.Headers.size() > GpuTileMaximumAssetSlots ||
			assets.Depths.size() >
				GpuTileMaximumAssetSlots * GpuTileAssetTexelCount ||
			assets.Materials.size() >
				GpuTileMaximumAssetSlots * GpuTileAssetTexelCount ||
			assets.DefaultAssetIndex >= assets.Headers.size() ||
			assets.ActiveAssetSlots[assets.DefaultAssetIndex] == 0) {
			return fail(GpuTilePacketValidationError::InvalidPacket);
		}

		if(context.ValidateAssetContents) {
			for(size_t index = 0; index < assets.Headers.size(); index++) {
				if(assets.ActiveAssetSlots[index] == 0) continue;
				const GpuTileAssetHeader& asset = assets.Headers[index];
				const uint32_t density = AssetDensity(asset);
				const uint32_t unknownFlags = asset.FlagsAndDensity &
					~(GpuTileAssetKnownFlags | GpuTileAssetDensityMask);
				if(asset.ContentRevision == 0 || unknownFlags != 0 ||
					density == 0 || density > GpuTileMaximumDensity ||
					asset.ExtensionIndex != GpuTileNoExtension ||
					asset.Reserved0 != 0 || asset.Reserved1 != 0.0f ||
					asset.Reserved2 != 0 || asset.Reserved3 != 0 ||
					!std::isfinite(asset.OffsetX) ||
					!std::isfinite(asset.OffsetY) ||
					!std::isfinite(asset.OffsetZ) ||
					!std::isfinite(asset.Displace) ||
					!std::isfinite(asset.Weight) || asset.Weight < 0.0f ||
					!std::isfinite(asset.DepthMultiplier) ||
					asset.DepthMultiplier <= 0.0f ||
					!std::isfinite(asset.Randomness) ||
					asset.Randomness < 0.0f ||
					asset.DepthBase % GpuTileAssetTexelCount != 0 ||
					asset.MaterialBase % GpuTileAssetTexelCount != 0 ||
					asset.DepthBase > assets.Depths.size() ||
					GpuTileAssetTexelCount >
						assets.Depths.size() - asset.DepthBase ||
					asset.MaterialBase > assets.Materials.size() ||
					GpuTileAssetTexelCount >
						assets.Materials.size() - asset.MaterialBase) {
					return fail(GpuTilePacketValidationError::InvalidAsset);
				}
				for(uint32_t texel = 0;
					texel < GpuTileAssetTexelCount; texel++) {
					const float depth = assets.Depths[asset.DepthBase + texel];
					const float resolved =
						depth * asset.DepthMultiplier + asset.Weight;
					if(!std::isfinite(depth) || depth <= 0.0f ||
						!std::isfinite(resolved) || resolved <= 0.0f) {
						return fail(GpuTilePacketValidationError::InvalidAsset);
					}
				}
			}
		}

		constexpr uint32_t KnownOccurrenceOrientation =
			GpuTileOccurrenceFlipX | GpuTileOccurrenceFlipY |
			GpuTileOccurrenceModelBacked |
			GpuTileOccurrencePaletteUnavailable |
			GpuTileOccurrencePageBaseMask |
			GpuTileOccurrenceSourceStrideMask;
		constexpr int32_t NeighborX[8] = {
			0, 8, 8, 8, 0, -8, -8, -8
		};
		constexpr int32_t NeighborY[8] = {
			-8, -8, 0, 8, 8, 8, 0, -8
		};

		auto validateStream = [&](const GpuTileStreamPacket& stream,
			bool backgroundStream) {
			if(stream.Occurrences.size() >
				GpuTileMaximumOccurrencesPerStream ||
				stream.GetReferenceCount() >
					context.MaximumReferencesPerStream) {
				return false;
			}
			scratchMasks.assign(stream.Occurrences.size(), 0);
			size_t modelOccurrenceCount = 0;
			for(size_t occurrenceIndex = 0;
				occurrenceIndex < stream.Occurrences.size(); occurrenceIndex++) {
				const GpuTileOccurrence& occurrence =
					stream.Occurrences[occurrenceIndex];
				const uint32_t primaryAsset =
					DecodeGpuTilePrimaryAsset(occurrence.AssetIndex);
				const uint32_t fallbackAsset =
					DecodeGpuTileFallbackAsset(occurrence.AssetIndex);
				const bool modelBacked =
					(occurrence.PackedOrientationAndPage &
						GpuTileOccurrenceModelBacked) != 0;
				const uint32_t canonicalPageEnd =
					(uint32_t)DecodeGpuTileCanonicalPageBase(
						occurrence.PackedOrientationAndPage
					) + 7U * DecodeGpuTileCanonicalSourceStride(
						occurrence.PackedOrientationAndPage
					) + 7U;
				if((occurrence.AssetIndex &
						~GpuTilePackedAssetKnownMask) != 0 ||
					(occurrence.PackedOrientationAndPage &
						~KnownOccurrenceOrientation) != 0 ||
					canonicalPageEnd >= 4096 ||
					primaryAsset >= assets.Headers.size() ||
					fallbackAsset >= assets.Headers.size() ||
					assets.ActiveAssetSlots[primaryAsset] == 0 ||
					assets.ActiveAssetSlots[fallbackAsset] == 0 ||
					backgroundStream !=
						IsBackgroundMetadata(occurrence.Metadata) ||
					backgroundStream == IsObjMetadata(occurrence.Metadata) ||
					modelBacked != ((assets.Headers[primaryAsset].
						FlagsAndDensity & GpuTileAssetModelBacked) != 0) ||
					(occurrence.VisibleMaskLo == 0 &&
						occurrence.VisibleMaskHi == 0) ||
					!std::isfinite(occurrence.HingePivotY) ||
					!std::isfinite(occurrence.HingePivotZ) ||
					!std::isfinite(occurrence.HingeSin) ||
					!std::isfinite(occurrence.HingeCos)) {
					return false;
				}
				if(modelBacked) modelOccurrenceCount++;
				for(uint32_t direction = 0; direction < 8; direction++) {
					const uint32_t packed = occurrence.Neighbor[direction];
					const uint32_t neighbor = DecodeGpuTileNeighbor(
						occurrence, direction
					);
					if((direction != 0 && (packed >> 16) !=
							GpuTilePackedOccurrenceInvalid) ||
						(neighbor != GpuTileInvalidOccurrence &&
							neighbor >= stream.Occurrences.size())) {
						return false;
					}
				}
				const uint32_t coSpatial =
					DecodeGpuTileCoSpatialNext(occurrence);
				if(coSpatial != GpuTileInvalidOccurrence &&
					coSpatial >= stream.Occurrences.size()) {
					return false;
				}
			}
			if(stream.ModelOccurrenceIndices.size() != modelOccurrenceCount) {
				return false;
			}
			uint32_t priorModelIndex = GpuTileInvalidOccurrence;
			for(uint32_t occurrenceIndex : stream.ModelOccurrenceIndices) {
				if(occurrenceIndex >= stream.Occurrences.size() ||
					(priorModelIndex != GpuTileInvalidOccurrence &&
						occurrenceIndex <= priorModelIndex) ||
					(stream.Occurrences[occurrenceIndex].
						PackedOrientationAndPage &
						GpuTileOccurrenceModelBacked) == 0) {
					return false;
				}
				priorModelIndex = occurrenceIndex;
			}
			for(uint32_t density = 1;
				density <= GpuTileMaximumDensity; density++) {
				if(stream.RefsByDensity[density - 1].size() >
					UINT32_MAX / (density * density)) {
					return false;
				}
				for(const GpuVoxelRef& reference :
					stream.RefsByDensity[density - 1]) {
					const uint32_t occurrenceIndex =
						DecodeGpuVoxelRefOccurrence(reference);
					const uint32_t cell = DecodeGpuVoxelRefCell(reference);
					if(occurrenceIndex >= stream.Occurrences.size() ||
						cell >= GpuTileCellCount ||
						(stream.Occurrences[occurrenceIndex].
							PackedOrientationAndPage &
							GpuTileOccurrenceModelBacked) != 0 ||
						DecodeGpuVoxelRefRgb555(reference) >=
							GpuTileColorLookupCount ||
						!GpuTileMaskContains(
							stream.Occurrences[occurrenceIndex], cell
						)) {
						return false;
					}
					const uint64_t cellBit = uint64_t(1) << cell;
					if((scratchMasks[occurrenceIndex] & cellBit) != 0) {
						return false;
					}
					scratchMasks[occurrenceIndex] |= cellBit;
					const GpuTileAssetHeader& asset = assets.Headers[
						DecodeGpuTilePrimaryAsset(
							stream.Occurrences[occurrenceIndex].AssetIndex
						)
					];
					if(AssetDensity(asset) != density ||
						asset.DepthBase > assets.Depths.size() ||
						GpuTileAssetTexelCount >
							assets.Depths.size() - asset.DepthBase ||
						asset.MaterialBase > assets.Materials.size() ||
						GpuTileAssetTexelCount >
							assets.Materials.size() - asset.MaterialBase) {
						return false;
					}
				}
			}
			auto sameSpatial = [&](const GpuTileOccurrence& left,
				const GpuTileOccurrence& right) {
				return
					SurfaceIdentity(left.Metadata) ==
						SurfaceIdentity(right.Metadata) &&
					DecodeGpuTileOriginX(left.PackedOriginXY) ==
						DecodeGpuTileOriginX(right.PackedOriginXY) &&
					DecodeGpuTileOriginY(left.PackedOriginXY) ==
						DecodeGpuTileOriginY(right.PackedOriginXY) &&
					left.HingePivotY == right.HingePivotY &&
					left.HingePivotZ == right.HingePivotZ &&
					left.HingeSin == right.HingeSin &&
					left.HingeCos == right.HingeCos &&
					AssetDensity(assets.Headers[
						DecodeGpuTilePrimaryAsset(left.AssetIndex)
					]) == AssetDensity(assets.Headers[
						DecodeGpuTilePrimaryAsset(right.AssetIndex)
					]);
			};
			auto coSpatialGroupContains = [&](uint32_t start,
				uint32_t wanted) {
				uint32_t current = start;
				for(uint32_t attempt = 0;
					attempt < GpuTileMaximumCoSpatialOccurrences; attempt++) {
					if(current >= stream.Occurrences.size()) return false;
					if(current == wanted) return true;
					const uint32_t next = DecodeGpuTileCoSpatialNext(
						stream.Occurrences[current]
					);
					if(next == GpuTileInvalidOccurrence || next == start) break;
					current = next;
				}
				return false;
			};
			for(size_t occurrenceIndex = 0;
				occurrenceIndex < stream.Occurrences.size(); occurrenceIndex++) {
				const GpuTileOccurrence& occurrence =
					stream.Occurrences[occurrenceIndex];
				const bool modelBacked =
					(occurrence.PackedOrientationAndPage &
						GpuTileOccurrenceModelBacked) != 0;
				const uint64_t visibleMask =
					(uint64_t)occurrence.VisibleMaskLo |
					((uint64_t)occurrence.VisibleMaskHi << 32);
				if(!modelBacked &&
					scratchMasks[occurrenceIndex] != visibleMask) {
					return false;
				}
				const uint32_t density = AssetDensity(assets.Headers[
					DecodeGpuTilePrimaryAsset(occurrence.AssetIndex)
				]);
				const uint32_t coSpatial =
					DecodeGpuTileCoSpatialNext(occurrence);
				if(coSpatial != GpuTileInvalidOccurrence) {
					if(modelBacked || coSpatial == occurrenceIndex) return false;
					uint64_t unionMask = visibleMask;
					uint32_t current = coSpatial;
					bool closed = false;
					for(uint32_t attempt = 1;
						attempt < GpuTileMaximumCoSpatialOccurrences; attempt++) {
						if(current >= stream.Occurrences.size() ||
							current == occurrenceIndex) {
							closed = current == occurrenceIndex;
							break;
						}
						const GpuTileOccurrence& sibling =
							stream.Occurrences[current];
						const uint64_t siblingMask =
							(uint64_t)sibling.VisibleMaskLo |
							((uint64_t)sibling.VisibleMaskHi << 32);
						if((sibling.PackedOrientationAndPage &
								GpuTileOccurrenceModelBacked) != 0 ||
							!sameSpatial(occurrence, sibling) ||
							(unionMask & siblingMask) != 0) {
							return false;
						}
						unionMask |= siblingMask;
						current = DecodeGpuTileCoSpatialNext(sibling);
						if(current == GpuTileInvalidOccurrence) return false;
					}
					if(!closed && current == occurrenceIndex) closed = true;
					if(!closed) return false;
				}
				for(uint32_t direction = 0; direction < 8; direction++) {
					const uint32_t neighborIndex =
						DecodeGpuTileNeighbor(occurrence, direction);
					if(neighborIndex == GpuTileInvalidOccurrence) continue;
					if(modelBacked || neighborIndex == occurrenceIndex) {
						return false;
					}
					const GpuTileOccurrence& neighbor =
						stream.Occurrences[neighborIndex];
					const uint32_t neighborDensity = AssetDensity(
						assets.Headers[DecodeGpuTilePrimaryAsset(
							neighbor.AssetIndex
						)]
					);
					if((neighbor.PackedOrientationAndPage &
							GpuTileOccurrenceModelBacked) != 0 ||
						SurfaceIdentity(occurrence.Metadata) !=
							SurfaceIdentity(neighbor.Metadata) ||
						density != neighborDensity ||
						occurrence.HingePivotY != neighbor.HingePivotY ||
						occurrence.HingePivotZ != neighbor.HingePivotZ ||
						occurrence.HingeSin != neighbor.HingeSin ||
						occurrence.HingeCos != neighbor.HingeCos ||
						(int32_t)DecodeGpuTileOriginX(
							neighbor.PackedOriginXY
						) != (int32_t)DecodeGpuTileOriginX(
							occurrence.PackedOriginXY
						) + NeighborX[direction] ||
						(int32_t)DecodeGpuTileOriginY(
							neighbor.PackedOriginXY
						) != (int32_t)DecodeGpuTileOriginY(
							occurrence.PackedOriginXY
						) + NeighborY[direction] ||
						!coSpatialGroupContains(
							DecodeGpuTileNeighbor(
								neighbor, (direction + 4) % 8
							),
							(uint32_t)occurrenceIndex
						)) {
						return false;
					}
				}
			}
			return true;
		};

		try {
			if((context.ValidateBackgroundStream &&
					!validateStream(packet.GetBackgroundStream(), true)) ||
				!validateStream(packet.Object, false)) {
				return fail(GpuTilePacketValidationError::InvalidStream);
			}
		} catch(const std::bad_alloc&) {
			return fail(GpuTilePacketValidationError::AllocationFailed);
		}
		return true;
	}
}
