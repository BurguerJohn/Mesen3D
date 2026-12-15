#pragma once

#include <cstdint>

namespace VoxelRenderer
{
	// Avalonia can briefly alternate adjacent native-control sizes while pointer
	// capture/recentering drives layout notifications. Recreating the swap chain
	// for every transient size releases the voxel target and exposes the 2D
	// fallback. Require a short stable run for presentation-only resizes; actual
	// emulated resolution, fullscreen, and format changes bypass this policy.
	class PresentationResizeDebouncer
	{
	private:
		static constexpr uint32_t PixelTolerance = 1;
		static constexpr uint32_t RequiredStableSamples = 6;
		uint32_t _candidateWidth = 0;
		uint32_t _candidateHeight = 0;
		uint32_t _stableSamples = 0;

		static uint32_t Difference(uint32_t left, uint32_t right)
		{
			return left >= right ? left - right : right - left;
		}

	public:
		static bool IsMeaningfullyDifferent(
			uint32_t currentWidth,
			uint32_t currentHeight,
			uint32_t requestedWidth,
			uint32_t requestedHeight
		)
		{
			return Difference(currentWidth, requestedWidth) > PixelTolerance ||
				Difference(currentHeight, requestedHeight) > PixelTolerance;
		}

		bool Observe(
			uint32_t currentWidth,
			uint32_t currentHeight,
			uint32_t requestedWidth,
			uint32_t requestedHeight
		)
		{
			if(!IsMeaningfullyDifferent(
				currentWidth,
				currentHeight,
				requestedWidth,
				requestedHeight
			)) {
				Reset();
				return false;
			}
			if(_candidateWidth != requestedWidth ||
				_candidateHeight != requestedHeight) {
				_candidateWidth = requestedWidth;
				_candidateHeight = requestedHeight;
				_stableSamples = 1;
				return false;
			}
			if(_stableSamples < RequiredStableSamples) {
				_stableSamples++;
			}
			return _stableSamples >= RequiredStableSamples;
		}

		void Reset()
		{
			_candidateWidth = 0;
			_candidateHeight = 0;
			_stableSamples = 0;
		}
	};
}
