#pragma once

#include "VoxelRenderTypes.h"

#include <atomic>
#include <cstdint>

namespace VoxelRenderer
{
	struct PathQualityStatusSnapshotV1
	{
		uint32_t Version = 1;
		uint32_t StructSize = 104;
		uint32_t QualityMode = (uint32_t)PathQualityMode::Manual;
		uint32_t EffectiveTier = (uint32_t)PathQualityTier::High;
		float TotalGpuMilliseconds = 0.0f;
		float ExpansionGpuMilliseconds = 0.0f;
		float RasterGpuMilliseconds = 0.0f;
		float GridGpuMilliseconds = 0.0f;
		float RayTraceGpuMilliseconds = 0.0f;
		float DenoiseGpuMilliseconds = 0.0f;
		float BloomPresentGpuMilliseconds = 0.0f;
		uint32_t QueriesHealthy = 1;
		uint32_t OverflowDisabled = 0;
		uint32_t CurrentDenoisePasses = 2;
		uint32_t CurrentBloomLevels = 3;
		uint32_t Padding = 0;
		uint64_t LastSampleFrame = 0;
		uint64_t TransitionCount = 0;
		uint64_t QueryFailureCount = 0;
		uint64_t BackgroundGridBuildCount = 0;
		uint64_t BackgroundGridReuseCount = 0;
	};

	static_assert(sizeof(PathQualityStatusSnapshotV1) == 104,
		"Path-quality status V1 ABI must remain stable");
	static_assert(offsetof(PathQualityStatusSnapshotV1, LastSampleFrame) == 64,
		"Path-quality status V1 sample-frame offset must remain stable");
	static_assert(offsetof(PathQualityStatusSnapshotV1, QueryFailureCount) == 80,
		"Path-quality status V1 query-failure offset must remain stable");
	static_assert(offsetof(PathQualityStatusSnapshotV1, BackgroundGridReuseCount) == 96,
		"Path-quality status V1 BG-reuse offset must remain stable");

	enum PathQualityFeatureFlags : uint32_t
	{
		PathQualityFeatureAdaptiveSecondSample = 1U << 0,
		PathQualityFeatureAerialPerspective = 1U << 1,
		PathQualityFeatureLocalEmissiveReady = 1U << 2
	};

	struct PathQualityStatusSnapshotV2
	{
		uint32_t Version = 2;
		uint32_t StructSize = 128;
		PathQualityStatusSnapshotV1 Base = {};
		uint32_t EffectiveLocalEmissiveLightsPerPixel = 0;
		uint32_t MotionHistorySearchRadiusPixels = 0;
		uint32_t EffectiveFeatureFlags = 0;
		uint32_t OptionalEffectFailureCount = 0;
	};

	static_assert(sizeof(PathQualityStatusSnapshotV2) == 128,
		"Path-quality status V2 ABI must remain stable");
	static_assert(offsetof(PathQualityStatusSnapshotV2, Base) == 8,
		"Path-quality status V2 must wrap V1 at byte 8");
	static_assert(offsetof(PathQualityStatusSnapshotV2,
		EffectiveLocalEmissiveLightsPerPixel) == 112,
		"Path-quality status V2 extension must begin at byte 112");

	struct PathQualityStatusStorage
	{
		std::atomic<uint32_t> QualityMode {
			(uint32_t)PathQualityMode::Manual
		};
		std::atomic<uint32_t> EffectiveTier {
			(uint32_t)PathQualityTier::High
		};
		std::atomic<float> TotalGpuMilliseconds { 0.0f };
		std::atomic<float> ExpansionGpuMilliseconds { 0.0f };
		std::atomic<float> RasterGpuMilliseconds { 0.0f };
		std::atomic<float> GridGpuMilliseconds { 0.0f };
		std::atomic<float> RayTraceGpuMilliseconds { 0.0f };
		std::atomic<float> DenoiseGpuMilliseconds { 0.0f };
		std::atomic<float> BloomPresentGpuMilliseconds { 0.0f };
		std::atomic<uint32_t> QueriesHealthy { 1 };
		std::atomic<uint32_t> OverflowDisabled { 0 };
		std::atomic<uint32_t> CurrentDenoisePasses { 2 };
		std::atomic<uint32_t> CurrentBloomLevels { 3 };
		std::atomic<uint64_t> LastSampleFrame { 0 };
		std::atomic<uint64_t> TransitionCount { 0 };
		std::atomic<uint64_t> QueryFailureCount { 0 };
		std::atomic<uint64_t> BackgroundGridBuildCount { 0 };
		std::atomic<uint64_t> BackgroundGridReuseCount { 0 };
		std::atomic<uint32_t> EffectiveLocalEmissiveLightsPerPixel { 0 };
		std::atomic<uint32_t> MotionHistorySearchRadiusPixels { 0 };
		std::atomic<uint32_t> EffectiveFeatureFlags { 0 };
		std::atomic<uint32_t> OptionalEffectFailureCount { 0 };
	};

	inline PathQualityStatusStorage& GetPathQualityStatusStorage()
	{
		static PathQualityStatusStorage status;
		return status;
	}

	inline PathQualityStatusSnapshotV1 GetPathQualityStatusSnapshotV1()
	{
		PathQualityStatusStorage& source = GetPathQualityStatusStorage();
		PathQualityStatusSnapshotV1 result;
		// LastSampleFrame is the release-published freshness token for all timing
		// values written by the GPU query reader.
		result.LastSampleFrame = source.LastSampleFrame.load(
			std::memory_order_acquire
		);
		result.QualityMode = source.QualityMode.load(std::memory_order_acquire);
		result.EffectiveTier = source.EffectiveTier.load(std::memory_order_acquire);
		result.TotalGpuMilliseconds = source.TotalGpuMilliseconds.load(std::memory_order_relaxed);
		result.ExpansionGpuMilliseconds = source.ExpansionGpuMilliseconds.load(std::memory_order_relaxed);
		result.RasterGpuMilliseconds = source.RasterGpuMilliseconds.load(std::memory_order_relaxed);
		result.GridGpuMilliseconds = source.GridGpuMilliseconds.load(std::memory_order_relaxed);
		result.RayTraceGpuMilliseconds = source.RayTraceGpuMilliseconds.load(std::memory_order_relaxed);
		result.DenoiseGpuMilliseconds = source.DenoiseGpuMilliseconds.load(std::memory_order_relaxed);
		result.BloomPresentGpuMilliseconds = source.BloomPresentGpuMilliseconds.load(std::memory_order_relaxed);
		result.QueriesHealthy = source.QueriesHealthy.load(std::memory_order_relaxed);
		result.OverflowDisabled = source.OverflowDisabled.load(std::memory_order_relaxed);
		result.CurrentDenoisePasses = source.CurrentDenoisePasses.load(std::memory_order_relaxed);
		result.CurrentBloomLevels = source.CurrentBloomLevels.load(std::memory_order_relaxed);
		result.TransitionCount = source.TransitionCount.load(std::memory_order_relaxed);
		result.QueryFailureCount = source.QueryFailureCount.load(std::memory_order_relaxed);
		result.BackgroundGridBuildCount = source.BackgroundGridBuildCount.load(std::memory_order_relaxed);
		result.BackgroundGridReuseCount = source.BackgroundGridReuseCount.load(std::memory_order_relaxed);
		return result;
	}

	inline PathQualityStatusSnapshotV2 GetPathQualityStatusSnapshotV2()
	{
		PathQualityStatusStorage& source = GetPathQualityStatusStorage();
		PathQualityStatusSnapshotV2 result;
		result.Base = GetPathQualityStatusSnapshotV1();
		result.EffectiveLocalEmissiveLightsPerPixel =
			source.EffectiveLocalEmissiveLightsPerPixel.load(
				std::memory_order_relaxed
			);
		result.MotionHistorySearchRadiusPixels =
			source.MotionHistorySearchRadiusPixels.load(
				std::memory_order_relaxed
			);
		result.EffectiveFeatureFlags = source.EffectiveFeatureFlags.load(
			std::memory_order_relaxed
		);
		result.OptionalEffectFailureCount =
			source.OptionalEffectFailureCount.load(
				std::memory_order_relaxed
			);
		return result;
	}
}
