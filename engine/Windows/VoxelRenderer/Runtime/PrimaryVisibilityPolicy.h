#pragma once

#include "VoxelRenderTypes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace VoxelRenderer
{
	struct PrimaryVisibilitySample
	{
		float ViewDistance = 0.0f;
		uint8_t CompositionPriority = 0;
		bool SyntheticBackdrop = false;
		// BG1-BG4 and OBJ are separate source groups. Samples in the same
		// group ignore composition priority in SourceDepthHybrid mode.
		uint8_t SourceGroup = 0;
	};

	inline float PrimaryVisibilityHybridScore(
		const PrimaryVisibilitySample& sample,
		float priorityAdvantageVoxelsPerLevel
	)
	{
		const float distance = std::isfinite(sample.ViewDistance)
			? sample.ViewDistance
			: std::numeric_limits<float>::infinity();
		const float advantage = std::isfinite(
			priorityAdvantageVoxelsPerLevel
		) ? std::max(priorityAdvantageVoxelsPerLevel, 0.0f) : 0.0f;
		const uint8_t priority = std::min<uint8_t>(
			sample.CompositionPriority,
			15
		);
		return distance - (float)priority * advantage;
	}

	// Returns true when left should be the primary visible surface. This is the
	// CPU reference for the raster depth mapping; lighting and shadow casting do
	// not use this policy.
	inline bool PrimaryVisibilityComesFirst(
		const PrimaryVisibilitySample& left,
		const PrimaryVisibilitySample& right,
		const VisibilityOrderingSettings& settings
	)
	{
		if(left.SyntheticBackdrop != right.SyntheticBackdrop) {
			return !left.SyntheticBackdrop;
		}
		const float leftDistance = std::isfinite(left.ViewDistance)
			? left.ViewDistance
			: std::numeric_limits<float>::infinity();
		const float rightDistance = std::isfinite(right.ViewDistance)
			? right.ViewDistance
			: std::numeric_limits<float>::infinity();
		const uint8_t leftPriority = std::min<uint8_t>(
			left.CompositionPriority,
			15
		);
		const uint8_t rightPriority = std::min<uint8_t>(
			right.CompositionPriority,
			15
		);
		const VisibilityMode mode = (VisibilityMode)settings.Mode;
		if(mode == VisibilityMode::SnesPriority) {
			if(leftPriority != rightPriority) {
				return leftPriority > rightPriority;
			}
			return leftDistance < rightDistance;
		}
		if(mode == VisibilityMode::SourceDepthHybrid &&
			left.SourceGroup == right.SourceGroup) {
			return leftDistance < rightDistance;
		}
		if((mode != VisibilityMode::Hybrid &&
			mode != VisibilityMode::SourceDepthHybrid) ||
			settings.PriorityAdvantageVoxelsPerLevel <= 0.0f) {
			return leftDistance < rightDistance;
		}
		const float leftScore = PrimaryVisibilityHybridScore(
			left,
			settings.PriorityAdvantageVoxelsPerLevel
		);
		const float rightScore = PrimaryVisibilityHybridScore(
			right,
			settings.PriorityAdvantageVoxelsPerLevel
		);
		if(leftScore != rightScore) return leftScore < rightScore;
		if(leftPriority != rightPriority) return leftPriority > rightPriority;
		return leftDistance < rightDistance;
	}
}
