#pragma once

#include "VoxelRenderTypes.h"

#include <cstdio>
#include <cstdlib>

namespace VoxelRenderer
{
	inline bool IsDevelopmentMode(ProfileRuntimeMode mode)
	{
		return mode == ProfileRuntimeMode::Development;
	}

	// Development profiles deliberately turn recovery into a hard failure. The
	// message is flushed before abort so a debugger or crash log identifies the
	// exact degradation point instead of leaving only a visually plausible frame.
	[[noreturn]] inline void FailDevelopmentFallback(const char* reason)
	{
		std::fputs(
			"VoxelRenderer development fallback rejected: ",
			stderr
		);
		std::fputs(reason != nullptr ? reason : "unknown", stderr);
		std::fputc('\n', stderr);
		std::fflush(stderr);
		std::abort();
	}

	inline void RejectFallbackInDevelopment(
		ProfileRuntimeMode mode,
		const char* reason
	)
	{
		if(IsDevelopmentMode(mode)) {
			FailDevelopmentFallback(reason);
		}
	}
}
