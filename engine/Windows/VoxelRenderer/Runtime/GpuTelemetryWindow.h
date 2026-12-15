#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace VoxelRenderer
{
	template<size_t Capacity>
	class GpuTelemetryWindow
	{
		static_assert(Capacity > 0, "Telemetry window cannot be empty");

	private:
		std::array<uint32_t, Capacity> _samples = {};
		size_t _count = 0;
		size_t _next = 0;
		uint64_t _totalSamples = 0;

	public:
		void Add(uint32_t microseconds)
		{
			_samples[_next] = microseconds;
			_next = (_next + 1) % Capacity;
			_count = (std::min)(_count + 1, Capacity);
			_totalSamples++;
		}

		uint32_t Percentile(uint32_t percent) const
		{
			if(_count == 0) return 0;
			std::array<uint32_t, Capacity> sorted = _samples;
			std::sort(sorted.begin(), sorted.begin() + _count);
			const size_t index = (_count - 1) *
				(std::min<uint32_t>)(percent, 100) / 100;
			return sorted[index];
		}

		uint32_t Maximum() const
		{
			return _count == 0 ? 0 : *std::max_element(
				_samples.begin(), _samples.begin() + _count
			);
		}

		size_t GetCount() const { return _count; }
		uint64_t GetTotalSamples() const { return _totalSamples; }

		void Reset()
		{
			_samples.fill(0);
			_count = 0;
			_next = 0;
			_totalSamples = 0;
		}
	};
}
