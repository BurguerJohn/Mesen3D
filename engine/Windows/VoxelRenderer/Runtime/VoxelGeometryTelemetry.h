#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

namespace VoxelRenderer
{
	constexpr uint32_t VoxelBlockFaceCount = 6;
	constexpr uint32_t VoxelBlockFaceMask = 0x3FU;

	// The low six material bits are the renderer's block-face contract. A zero
	// authored mask means the legacy/default six-face cube, matching the shader.
	inline uint32_t DecodeVisibleVoxelFaceMask(uint32_t materialId)
	{
		const uint32_t authoredMask = materialId & VoxelBlockFaceMask;
		return authoredMask == 0 ? VoxelBlockFaceMask : authoredMask;
	}

	inline uint32_t CountVisibleVoxelFaces(uint32_t materialId)
	{
		uint32_t mask = DecodeVisibleVoxelFaceMask(materialId);
		uint32_t count = 0;
		for(uint32_t face = 0; face < VoxelBlockFaceCount; face++) {
			count += mask & 1U;
			mask >>= 1U;
		}
		return count;
	}

	// Opt-in gate for a future face-stream mesher. Work values use one common
	// unit (normally measured GPU time); this function makes no renderer change.
	// The ratio comparisons avoid integer multiplication overflow.
	inline bool ShouldEnableVoxelFaceCompaction(
		uint64_t geometryWork,
		uint64_t totalWork,
		uint64_t inputVoxels,
		uint64_t visibleFaces
	)
	{
		if(totalWork == 0 || geometryWork > totalWork || inputVoxels == 0) {
			return false;
		}
		const uint64_t minimumGeometryWork = totalWork / 4 +
			(totalWork % 4 == 0 ? 0 : 1);
		const uint64_t maximum =
			(std::numeric_limits<uint64_t>::max)();
		const bool facesSparseEnough = inputVoxels > maximum / 3 ||
			visibleFaces <= inputVoxels * 3;
		return geometryWork >= minimumGeometryWork && facesSparseEnough;
	}

	// Internal-only snapshot. It is intentionally separate from every public
	// renderer/profile status ABI so geometry experiments can add a producer
	// without changing managed/native layouts.
	struct VoxelGeometryTelemetrySnapshot
	{
		uint64_t FrameNumber = 0;
		uint64_t InputVoxels = 0;
		uint64_t VisibleFaces = 0;
		uint64_t CulledFaces = 0;
		uint64_t EmittedVertices = 0;
		uint64_t EmittedBytes = 0;
		uint64_t DrawCalls = 0;

		bool HasConsistentFaceAccounting() const
		{
			const uint64_t maximum =
				(std::numeric_limits<uint64_t>::max)();
			return InputVoxels <= maximum / VoxelBlockFaceCount &&
				VisibleFaces <= maximum - CulledFaces &&
				VisibleFaces + CulledFaces ==
					InputVoxels * VoxelBlockFaceCount;
		}
	};

	static_assert(sizeof(VoxelGeometryTelemetrySnapshot) == 56,
		"Internal voxel geometry telemetry layout changed");

	class VoxelGeometryTelemetryAccumulator
	{
	private:
		VoxelGeometryTelemetrySnapshot _snapshot;

	public:
		explicit VoxelGeometryTelemetryAccumulator(uint64_t frameNumber = 0)
		{
			_snapshot.FrameNumber = frameNumber;
		}

		void RecordInputVoxel(uint32_t materialId)
		{
			const uint64_t visible = CountVisibleVoxelFaces(materialId);
			_snapshot.InputVoxels++;
			_snapshot.VisibleFaces += visible;
			_snapshot.CulledFaces += VoxelBlockFaceCount - visible;
		}

		// GPU-driven meshers can publish aggregate counters directly. Keeping
		// emission separate is deliberate: an instance stream may execute 36
		// vertices per cube, while a face stream executes six per visible face.
		void RecordFaceTotals(
			uint64_t inputVoxels,
			uint64_t visibleFaces,
			uint64_t culledFaces
		)
		{
			_snapshot.InputVoxels += inputVoxels;
			_snapshot.VisibleFaces += visibleFaces;
			_snapshot.CulledFaces += culledFaces;
		}

		void RecordEmission(
			uint64_t emittedVertices,
			uint64_t emittedBytes,
			uint64_t drawCalls
		)
		{
			_snapshot.EmittedVertices += emittedVertices;
			_snapshot.EmittedBytes += emittedBytes;
			_snapshot.DrawCalls += drawCalls;
		}

		const VoxelGeometryTelemetrySnapshot& Snapshot() const
		{
			return _snapshot;
		}
	};

	namespace Detail
	{
		struct VoxelGeometryTelemetryStorage
		{
			std::atomic<uint64_t> Sequence { 0 };
			std::atomic<uint64_t> FrameNumber { 0 };
			std::atomic<uint64_t> InputVoxels { 0 };
			std::atomic<uint64_t> VisibleFaces { 0 };
			std::atomic<uint64_t> CulledFaces { 0 };
			std::atomic<uint64_t> EmittedVertices { 0 };
			std::atomic<uint64_t> EmittedBytes { 0 };
			std::atomic<uint64_t> DrawCalls { 0 };
		};

		inline VoxelGeometryTelemetryStorage&
		GetVoxelGeometryTelemetryStorage()
		{
			static VoxelGeometryTelemetryStorage storage;
			return storage;
		}
	}

	// The render thread is the single publisher. Sequence fencing gives readers
	// a coherent sample without a lock, GPU flush, or public ABI extension.
	inline void PublishVoxelGeometryTelemetry(
		const VoxelGeometryTelemetrySnapshot& snapshot
	)
	{
		Detail::VoxelGeometryTelemetryStorage& storage =
			Detail::GetVoxelGeometryTelemetryStorage();
		storage.Sequence.fetch_add(1, std::memory_order_acq_rel);
		storage.FrameNumber.store(snapshot.FrameNumber,
			std::memory_order_relaxed);
		storage.InputVoxels.store(snapshot.InputVoxels,
			std::memory_order_relaxed);
		storage.VisibleFaces.store(snapshot.VisibleFaces,
			std::memory_order_relaxed);
		storage.CulledFaces.store(snapshot.CulledFaces,
			std::memory_order_relaxed);
		storage.EmittedVertices.store(snapshot.EmittedVertices,
			std::memory_order_relaxed);
		storage.EmittedBytes.store(snapshot.EmittedBytes,
			std::memory_order_relaxed);
		storage.DrawCalls.store(snapshot.DrawCalls,
			std::memory_order_relaxed);
		storage.Sequence.fetch_add(1, std::memory_order_release);
	}

	inline VoxelGeometryTelemetrySnapshot GetVoxelGeometryTelemetrySnapshot()
	{
		Detail::VoxelGeometryTelemetryStorage& storage =
			Detail::GetVoxelGeometryTelemetryStorage();
		VoxelGeometryTelemetrySnapshot snapshot;
		uint64_t before = 0;
		uint64_t after = 0;
		do {
			before = storage.Sequence.load(std::memory_order_acquire);
			if((before & 1U) != 0) continue;
			snapshot.FrameNumber = storage.FrameNumber.load(
				std::memory_order_relaxed
			);
			snapshot.InputVoxels = storage.InputVoxels.load(
				std::memory_order_relaxed
			);
			snapshot.VisibleFaces = storage.VisibleFaces.load(
				std::memory_order_relaxed
			);
			snapshot.CulledFaces = storage.CulledFaces.load(
				std::memory_order_relaxed
			);
			snapshot.EmittedVertices = storage.EmittedVertices.load(
				std::memory_order_relaxed
			);
			snapshot.EmittedBytes = storage.EmittedBytes.load(
				std::memory_order_relaxed
			);
			snapshot.DrawCalls = storage.DrawCalls.load(
				std::memory_order_relaxed
			);
			after = storage.Sequence.load(std::memory_order_acquire);
		} while(before != after || (after & 1U) != 0);
		return snapshot;
	}
}
