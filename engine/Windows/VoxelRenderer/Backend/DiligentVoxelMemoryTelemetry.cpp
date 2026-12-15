#include "Common.h"
#include "DiligentVoxelMemoryTelemetry.h"
#include "Core/Shared/MessageManager.h"

#include <cstdint>
#include <sstream>

namespace
{
	struct ProcessCommitBreakdown
	{
		uint64_t PrivateBytes = 0;
		uint64_t MappedBytes = 0;
		uint64_t ImageBytes = 0;
	};

	ProcessCommitBreakdown ReadProcessCommitBreakdown()
	{
		ProcessCommitBreakdown result;
		SYSTEM_INFO systemInfo = {};
		GetSystemInfo(&systemInfo);
		uintptr_t cursor = reinterpret_cast<uintptr_t>(
			systemInfo.lpMinimumApplicationAddress
		);
		const uintptr_t maximum = reinterpret_cast<uintptr_t>(
			systemInfo.lpMaximumApplicationAddress
		);
		while(cursor < maximum) {
			MEMORY_BASIC_INFORMATION memory = {};
			if(VirtualQuery(
				reinterpret_cast<const void*>(cursor),
				&memory,
				sizeof(memory)
			) == 0) {
				break;
			}
			if(memory.State == MEM_COMMIT) {
				if(memory.Type == MEM_PRIVATE) {
					result.PrivateBytes += memory.RegionSize;
				} else if(memory.Type == MEM_MAPPED) {
					result.MappedBytes += memory.RegionSize;
				} else if(memory.Type == MEM_IMAGE) {
					result.ImageBytes += memory.RegionSize;
				}
			}
			const uintptr_t next = reinterpret_cast<uintptr_t>(
				memory.BaseAddress
			) + memory.RegionSize;
			if(next <= cursor) break;
			cursor = next;
		}
		return result;
	}
}

namespace VoxelRenderer::BackendDetails
{
	void LogRendererMemoryStage(
		const char* stage,
		std::chrono::steady_clock::time_point started
	)
	{
		const ProcessCommitBreakdown memory = ReadProcessCommitBreakdown();
		std::ostringstream message;
		message << "VoxelRenderer pipeline memory: stage=" << stage
			<< ", privateCommitMiB=" << memory.PrivateBytes / (1024 * 1024)
			<< ", mappedCommitMiB=" << memory.MappedBytes / (1024 * 1024)
			<< ", imageCommitMiB=" << memory.ImageBytes / (1024 * 1024);
		if(started != std::chrono::steady_clock::time_point{}) {
			message << ", elapsedMs=" << std::chrono::duration_cast<
				std::chrono::milliseconds
			>(std::chrono::steady_clock::now() - started).count();
		}
		MessageManager::LogDiagnostic(message.str());
	}
}

