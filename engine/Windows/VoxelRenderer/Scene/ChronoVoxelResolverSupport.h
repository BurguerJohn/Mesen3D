#pragma once

#include "../Runtime/VoxelRenderTypes.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace VoxelRenderer::SceneDetails
{
	// The authored face-mask implementation remains available for a future retry
	// without adding lookup or transform cost to the active renderer.
	inline constexpr bool CompiledSurfacesEnabled = false;

	bool CompactCuboidProducerEnabled();
	bool CompactShadowValidationEnabled();
	bool CompactGpuSubmissionEnabled();

	enum class CanonicalTransform : uint8_t
	{
		None,
		FlipX,
		FlipY,
		FlipXY
	};

	uint8_t TransformCompiledFaceMask(uint8_t mask, bool flipX, bool flipY);
	std::pair<std::vector<uint8_t>, CanonicalTransform> Canonicalize(
		const std::vector<uint8_t>& source,
		int width,
		int height
	);
	uint64_t ComputeSignature(
		const std::vector<uint8_t>& pixels,
		int width,
		int height
	);
	uint32_t ComputeTileOccurrenceDebugBase(
		uint64_t sourceIdentity,
		uint32_t surfaceGroup,
		uint32_t stableCoordinate0,
		uint32_t stableCoordinate1
	);
	uint32_t ComputeTileCanonicalCell(uint8_t tileUv);
	float ComputeDeterministicRandomHeight(
		uint64_t tileSignature,
		uint8_t tileUv,
		uint32_t density,
		uint32_t subVoxelIndex
	);

	struct TileHinge
	{
		float PivotY = 0.0f;
		float PivotZ = 0.0f;
		float Sin = 0.0f;
		float Cos = 1.0f;
	};

	TileHinge BuildTileHinge(
		uint8_t uv,
		bool hasPivot,
		float pivotY,
		float rotation,
		float pivotZ,
		float pixelCenterY,
		float pixelScaleY,
		float canonicalFractionY = 0.5f
	);
	void ApplyTileHinge(GpuVoxelInstance& instance, const TileHinge& hinge);
	void ApplyHeightmapCellCorners(std::vector<GpuVoxelInstance>& instances);

	bool CompareCompactVisuals(
		std::vector<GpuVoxelInstance>& compact,
		std::vector<GpuVoxelInstance>& legacy,
		size_t& mismatchIndex,
		std::string& mismatchDetail
	);
}
