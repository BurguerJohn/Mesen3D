#pragma once

#include "VoxelPresentationPolicy.h"

#include <atomic>
#include <cstdint>

namespace VoxelRenderer
{
	struct VoxelPresentationStatusSnapshot
	{
		uint32_t Mode =
			(uint32_t)VoxelPresentationMode::DirectCuboids;
		uint32_t Features = VoxelPresentationFeatureNone;
		uint32_t RequiredPasses = 0;
		uint32_t Reserved = 0;
		uint64_t LastFrame = 0;
		uint64_t TransitionCount = 0;
		uint64_t DirectFrameCount = 0;
		uint64_t EnhancedFrameCount = 0;
	};

	static_assert(sizeof(VoxelPresentationStatusSnapshot) == 48,
		"Internal voxel presentation status layout changed");

	enum VoxelPresentationRequiredPass : uint32_t
	{
		VoxelPresentationPassHdrSurface = 1U << 0,
		VoxelPresentationPassGtao = 1U << 2,
		VoxelPresentationPassGtaoFilter = 1U << 3,
		VoxelPresentationPassBloom = 1U << 4,
		VoxelPresentationPassShadow = 1U << 5,
		VoxelPresentationPassVolumetric = 1U << 6
	};

	constexpr bool HasVoxelPresentationPass(
		uint32_t passes,
		VoxelPresentationRequiredPass pass
	)
	{
		return (passes & (uint32_t)pass) != 0;
	}

	struct VoxelPresentationStatusStorage
	{
		std::atomic<uint32_t> Mode {
			(uint32_t)VoxelPresentationMode::DirectCuboids
		};
		std::atomic<uint32_t> Features {
			VoxelPresentationFeatureNone
		};
		std::atomic<uint32_t> RequiredPasses { 0 };
		std::atomic<uint64_t> LastFrame { 0 };
		std::atomic<uint64_t> TransitionCount { 0 };
		std::atomic<uint64_t> DirectFrameCount { 0 };
		std::atomic<uint64_t> EnhancedFrameCount { 0 };
	};

	inline VoxelPresentationStatusStorage&
	GetVoxelPresentationStatusStorage()
	{
		static VoxelPresentationStatusStorage status;
		return status;
	}

	inline uint32_t EncodeVoxelPresentationPasses(
		const VoxelPresentationPlan& plan
	)
	{
		uint32_t passes = 0;
		if(plan.UsesHdrSurface) {
			passes |= VoxelPresentationPassHdrSurface;
		}
		if(plan.RequiresGtao) passes |= VoxelPresentationPassGtao;
		if(plan.RequiresGtaoFilter) {
			passes |= VoxelPresentationPassGtaoFilter;
		}
		if(plan.RequiresShadow) passes |= VoxelPresentationPassShadow;
		if(plan.RequiresBloom) passes |= VoxelPresentationPassBloom;
		if(plan.RequiresVolumetric) {
			passes |= VoxelPresentationPassVolumetric;
		}
		return passes;
	}

	inline bool RecordVoxelPresentationPlan(
		const VoxelPresentationPlan& plan,
		uint64_t frameNumber
	)
	{
		VoxelPresentationStatusStorage& status =
			GetVoxelPresentationStatusStorage();
		const uint32_t mode = (uint32_t)plan.Mode;
		const uint32_t passes = EncodeVoxelPresentationPasses(plan);
		const uint32_t previousMode = status.Mode.exchange(
			mode,
			std::memory_order_acq_rel
		);
		const uint32_t previousFeatures = status.Features.exchange(
			plan.Features,
			std::memory_order_acq_rel
		);
		const uint32_t previousPasses = status.RequiredPasses.exchange(
			passes,
			std::memory_order_acq_rel
		);
		status.LastFrame.store(frameNumber, std::memory_order_release);
		switch(plan.Mode) {
			case VoxelPresentationMode::DirectCuboids:
				status.DirectFrameCount.fetch_add(
					1,
					std::memory_order_relaxed
				);
				break;
			case VoxelPresentationMode::EnhancedCuboids:
				status.EnhancedFrameCount.fetch_add(
					1,
					std::memory_order_relaxed
				);
				break;
		}
		const bool changed = previousMode != mode ||
			previousFeatures != plan.Features ||
			previousPasses != passes;
		if(changed) {
			status.TransitionCount.fetch_add(
				1,
				std::memory_order_relaxed
			);
		}
		return changed;
	}

	inline VoxelPresentationStatusSnapshot
	GetVoxelPresentationStatusSnapshot()
	{
		VoxelPresentationStatusStorage& source =
			GetVoxelPresentationStatusStorage();
		VoxelPresentationStatusSnapshot result;
		result.LastFrame = source.LastFrame.load(
			std::memory_order_acquire
		);
		result.Mode = source.Mode.load(std::memory_order_relaxed);
		result.Features = source.Features.load(
			std::memory_order_relaxed
		);
		result.RequiredPasses = source.RequiredPasses.load(
			std::memory_order_relaxed
		);
		result.TransitionCount = source.TransitionCount.load(
			std::memory_order_relaxed
		);
		result.DirectFrameCount = source.DirectFrameCount.load(
			std::memory_order_relaxed
		);
		result.EnhancedFrameCount = source.EnhancedFrameCount.load(
			std::memory_order_relaxed
		);
		return result;
	}
}
