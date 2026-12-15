#pragma once

#include <chrono>

namespace VoxelRenderer::BackendDetails
{
	void LogRendererMemoryStage(
		const char* stage,
		std::chrono::steady_clock::time_point started = {}
	);
}

