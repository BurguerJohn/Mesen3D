#pragma once

// Force-included only by Windows/Renderer.cpp. All declarations are loaded
// before the narrow call-site macro below, so public headers and ABIs are never
// rewritten by the preprocessor.
#include "../Runtime/VoxelPresentationPolicy.h"
#include "../Runtime/VoxelPresentationStatus.h"
#include "../Runtime/VoxelRuntimeStatus.h"
#include "Core/Shared/MessageManager.h"

#include <cstdint>
#include <string>

namespace VoxelRenderer
{
	inline void RecordRuntimeViewportWithPresentation(
		FrameView& frame,
		uint32_t viewportX,
		uint32_t viewportY,
		uint32_t viewportWidth,
		uint32_t viewportHeight,
		uint32_t renderTargetWidth,
		uint32_t renderTargetHeight,
		uint32_t sourceWidth,
		uint32_t sourceHeight
	)
	{
		const VoxelPresentationPlan plan =
			ApplyVoxelPresentationPlan(frame);
		if(RecordVoxelPresentationPlan(plan, frame.FrameNumber)) {
			MessageManager::LogDiagnostic(
				std::string("VoxelRenderer presentation plan: mode=") +
				VoxelPresentationModeName(plan.Mode) +
				", features=" + std::to_string(plan.Features) +
				", requiredPasses=" + std::to_string(
					EncodeVoxelPresentationPasses(plan)
				) + "."
			);
		}
		RecordRuntimeViewport(
			viewportX,
			viewportY,
			viewportWidth,
			viewportHeight,
			renderTargetWidth,
			renderTargetHeight,
			sourceWidth,
			sourceHeight
		);
	}
}

// Renderer.cpp owns a local `voxelFrame` immediately before its one viewport
// publication. Qualifying the original call as VoxelRenderer:: still produces
// VoxelRenderer::RecordRuntimeViewportWithPresentation after expansion.
#define RecordRuntimeViewport(...) \
	RecordRuntimeViewportWithPresentation(voxelFrame, __VA_ARGS__)
