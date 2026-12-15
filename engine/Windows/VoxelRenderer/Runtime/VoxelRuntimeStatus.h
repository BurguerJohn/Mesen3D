#pragma once

#include "VoxelRenderTypes.h"
#include <atomic>
#include <stdint.h>

namespace VoxelRenderer
{
	enum class RuntimeStage : uint32_t
	{
		Inactive = 0,
		ProfileActive = 1,
		CaptureUnavailable = 2,
		CaptureReady = 3,
		SelectorMiss = 4,
		SignatureMiss = 5,
		BumpMapError = 6,
		InstancesQueued = 7,
		BackendUnavailable = 8,
		TargetUnavailable = 9,
		Drawn = 10
	};

	enum RuntimeFlags : uint32_t
	{
		ProfileActiveFlag = 0x01,
		BackendReadyFlag = 0x02,
		TargetReadyFlag = 0x04,
		ObjReplacementActiveFlag = 0x08,
		Original2DSelectedFlag = 0x400,
		CuboidsSelectedFlag = 0x800,
		HardEdgesSelectedFlag = 0x2000,
		SoftEdgesSelectedFlag = 0x4000,
		BackendSelectionMask =
			Original2DSelectedFlag |
			CuboidsSelectedFlag,
		EdgeSelectionMask =
			HardEdgesSelectedFlag |
			SoftEdgesSelectedFlag
	};

	struct RuntimeStatusSnapshot
	{
		uint32_t Stage = 0;
		uint32_t Flags = 0;
		uint64_t CaptureFrame = 0;
		uint64_t RendererFrame = 0;
		uint64_t LastQueuedFrame = 0;
		uint64_t LastDrawnFrame = 0;
		uint64_t DroppedCaptureCount = 0;
		uint32_t LastQueuedCount = 0;
		uint32_t LastDrawnCount = 0;
		uint64_t SceneSignature = 0;
		float CameraYawDegrees = 0.0f;
		float CameraPitchDegrees = 0.0f;
		float CameraFieldOfViewDegrees = 0.0f;
		float CameraDistance = 0.0f;
		float CameraNearPlane = 0.0f;
		float CameraFarPlane = 0.0f;
		float CameraTargetX = 0.0f;
		float CameraTargetY = 0.0f;
		float CameraTargetZ = 0.0f;
		uint32_t SceneMatched = 0;
		uint32_t ActiveSceneIndex = UINT32_MAX;
		uint32_t ViewportX = 0;
		uint32_t ViewportY = 0;
		uint32_t ViewportWidth = 0;
		uint32_t ViewportHeight = 0;
		uint32_t RenderTargetWidth = 0;
		uint32_t RenderTargetHeight = 0;
		uint32_t SourceWidth = 0;
		uint32_t SourceHeight = 0;
	};

	static_assert(sizeof(RuntimeStatusSnapshot) == 144, "Voxel runtime status ABI must remain stable");

	struct RuntimeStatusStorage
	{
		std::atomic<uint32_t> Stage = (uint32_t)RuntimeStage::Inactive;
		std::atomic<uint32_t> Flags =
			CuboidsSelectedFlag |
			HardEdgesSelectedFlag;
		std::atomic<uint32_t> RequestedBackend =
			(uint32_t)BackendMode::Cuboids;
		std::atomic<uint32_t> RequestedEdgeMode =
			(uint32_t)EdgeMode::HardEdges;
		std::atomic<uint64_t> CaptureFrame = 0;
		std::atomic<uint64_t> RendererFrame = 0;
		std::atomic<uint64_t> LastQueuedFrame = 0;
		std::atomic<uint64_t> LastDrawnFrame = 0;
		std::atomic<uint64_t> DroppedCaptureCount = 0;
		std::atomic<uint32_t> LastQueuedCount = 0;
		std::atomic<uint32_t> LastDrawnCount = 0;
		std::atomic<uint64_t> SceneSignature = 0;
		std::atomic<float> CameraYawDegrees = 0.0f;
		std::atomic<float> CameraPitchDegrees = 0.0f;
		std::atomic<float> CameraFieldOfViewDegrees = 0.0f;
		std::atomic<float> CameraDistance = 0.0f;
		std::atomic<float> CameraNearPlane = 0.0f;
		std::atomic<float> CameraFarPlane = 0.0f;
		std::atomic<float> CameraTargetX = 0.0f;
		std::atomic<float> CameraTargetY = 0.0f;
		std::atomic<float> CameraTargetZ = 0.0f;
		std::atomic<uint32_t> SceneMatched = 0;
		std::atomic<uint32_t> ActiveSceneIndex = UINT32_MAX;
		std::atomic<uint32_t> ViewportX = 0;
		std::atomic<uint32_t> ViewportY = 0;
		std::atomic<uint32_t> ViewportWidth = 0;
		std::atomic<uint32_t> ViewportHeight = 0;
		std::atomic<uint32_t> RenderTargetWidth = 0;
		std::atomic<uint32_t> RenderTargetHeight = 0;
		std::atomic<uint32_t> SourceWidth = 0;
		std::atomic<uint32_t> SourceHeight = 0;
	};

	inline RuntimeStatusStorage& GetRuntimeStatusStorage()
	{
		static RuntimeStatusStorage status;
		return status;
	}

	inline BackendMode GetRequestedBackend()
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		switch((BackendMode)status.RequestedBackend.load(
			std::memory_order_acquire
		)) {
			case BackendMode::Original2D:
				return BackendMode::Original2D;
			case BackendMode::Cuboids:
				return BackendMode::Cuboids;
			default:
				return BackendMode::Cuboids;
		}
	}

	inline bool SetRequestedBackend(BackendMode backend)
	{
		uint32_t selectedFlag = 0;
		switch(backend) {
			case BackendMode::Original2D:
				selectedFlag = Original2DSelectedFlag;
				break;
			case BackendMode::Cuboids:
				selectedFlag = CuboidsSelectedFlag;
				break;
			default:
				return false;
		}

		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.RequestedBackend.store(
			(uint32_t)backend,
			std::memory_order_release
		);
		uint32_t current = status.Flags.load(std::memory_order_relaxed);
		uint32_t desired = 0;
		do {
			desired =
				(current & ~BackendSelectionMask) |
				selectedFlag;
		} while(!status.Flags.compare_exchange_weak(
			current,
			desired,
			std::memory_order_release,
			std::memory_order_relaxed
		));
		return true;
	}

	inline EdgeMode GetRequestedEdgeMode()
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		return status.RequestedEdgeMode.load(
			std::memory_order_acquire
		) == (uint32_t)EdgeMode::HardEdges
			? EdgeMode::HardEdges
			: EdgeMode::SoftEdges;
	}

	inline bool SetRequestedEdgeMode(EdgeMode mode)
	{
		uint32_t selectedFlag = 0;
		switch(mode) {
			case EdgeMode::HardEdges:
				selectedFlag = HardEdgesSelectedFlag;
				break;
			case EdgeMode::SoftEdges:
				selectedFlag = SoftEdgesSelectedFlag;
				break;
			default:
				return false;
		}

		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.RequestedEdgeMode.store(
			(uint32_t)mode,
			std::memory_order_release
		);
		uint32_t current = status.Flags.load(
			std::memory_order_relaxed
		);
		uint32_t desired = 0;
		do {
			desired =
				(current & ~EdgeSelectionMask) |
				selectedFlag;
		} while(!status.Flags.compare_exchange_weak(
			current,
			desired,
			std::memory_order_release,
			std::memory_order_relaxed
		));
		return true;
	}

	inline void ResetRuntimeProfileStatus()
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.Flags.fetch_and(~ProfileActiveFlag, std::memory_order_release);
		status.Stage.store((uint32_t)RuntimeStage::Inactive, std::memory_order_release);
		status.CaptureFrame.store(0, std::memory_order_relaxed);
		status.RendererFrame.store(0, std::memory_order_relaxed);
		status.LastQueuedFrame.store(0, std::memory_order_relaxed);
		status.LastDrawnFrame.store(0, std::memory_order_relaxed);
		status.DroppedCaptureCount.store(0, std::memory_order_relaxed);
		status.LastQueuedCount.store(0, std::memory_order_relaxed);
		status.LastDrawnCount.store(0, std::memory_order_relaxed);
		status.SceneSignature.store(0, std::memory_order_relaxed);
		status.SceneMatched.store(0, std::memory_order_relaxed);
		status.ActiveSceneIndex.store(UINT32_MAX, std::memory_order_relaxed);
	}

	inline void SetRuntimeProfileActive()
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.Flags.fetch_or(ProfileActiveFlag, std::memory_order_release);
		status.Stage.store((uint32_t)RuntimeStage::ProfileActive, std::memory_order_release);
	}

	inline void SetRuntimeBackendReady(bool ready)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		if(ready) {
			status.Flags.fetch_or(BackendReadyFlag, std::memory_order_release);
		} else {
			status.Flags.fetch_and(~BackendReadyFlag, std::memory_order_release);
		}
	}

	inline void SetRuntimeTargetReady(bool ready)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		if(ready) {
			status.Flags.fetch_or(TargetReadyFlag, std::memory_order_release);
		} else {
			status.Flags.fetch_and(~TargetReadyFlag, std::memory_order_release);
		}
	}

	inline void SetRuntimeObjReplacementActive(bool active)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		if(active) {
			status.Flags.fetch_or(ObjReplacementActiveFlag, std::memory_order_release);
		} else {
			status.Flags.fetch_and(~ObjReplacementActiveFlag, std::memory_order_release);
		}
	}

	inline void RecordRuntimeFrame(RuntimeStage stage, uint64_t captureFrame, uint64_t rendererFrame)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.CaptureFrame.store(captureFrame, std::memory_order_relaxed);
		status.RendererFrame.store(rendererFrame, std::memory_order_relaxed);
		status.Stage.store((uint32_t)stage, std::memory_order_release);
	}

	inline void RecordRuntimeCaptureDrop(uint64_t rendererFrame)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.RendererFrame.store(rendererFrame, std::memory_order_relaxed);
		status.DroppedCaptureCount.fetch_add(1, std::memory_order_relaxed);
		status.Stage.store((uint32_t)RuntimeStage::CaptureUnavailable, std::memory_order_release);
	}

	inline void RecordRuntimeQueued(uint64_t frameNumber, uint32_t count)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.LastQueuedFrame.store(frameNumber, std::memory_order_relaxed);
		status.LastQueuedCount.store(count, std::memory_order_relaxed);
		status.Stage.store((uint32_t)RuntimeStage::InstancesQueued, std::memory_order_release);
	}

	inline void RecordRuntimeScene(uint64_t sceneSignature, uint32_t activeSceneIndex, const Camera& camera)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.SceneSignature.store(sceneSignature, std::memory_order_relaxed);
		status.SceneMatched.store(activeSceneIndex != UINT32_MAX ? 1U : 0U, std::memory_order_relaxed);
		status.ActiveSceneIndex.store(activeSceneIndex, std::memory_order_relaxed);
		status.CameraYawDegrees.store(camera.YawDegrees, std::memory_order_relaxed);
		status.CameraPitchDegrees.store(camera.PitchDegrees, std::memory_order_relaxed);
		status.CameraFieldOfViewDegrees.store(camera.FieldOfViewDegrees, std::memory_order_relaxed);
		status.CameraDistance.store(camera.Distance, std::memory_order_relaxed);
		status.CameraNearPlane.store(camera.NearPlane, std::memory_order_relaxed);
		status.CameraFarPlane.store(camera.FarPlane, std::memory_order_relaxed);
		status.CameraTargetX.store(camera.TargetX, std::memory_order_relaxed);
		status.CameraTargetY.store(camera.TargetY, std::memory_order_relaxed);
		status.CameraTargetZ.store(camera.TargetZ, std::memory_order_relaxed);
	}

	inline void RecordRuntimeViewport(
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
		RuntimeStatusStorage& status =
			GetRuntimeStatusStorage();
		status.ViewportX.store(
			viewportX,
			std::memory_order_relaxed
		);
		status.ViewportY.store(
			viewportY,
			std::memory_order_relaxed
		);
		status.ViewportWidth.store(
			viewportWidth,
			std::memory_order_relaxed
		);
		status.ViewportHeight.store(
			viewportHeight,
			std::memory_order_relaxed
		);
		status.RenderTargetWidth.store(
			renderTargetWidth,
			std::memory_order_relaxed
		);
		status.RenderTargetHeight.store(
			renderTargetHeight,
			std::memory_order_relaxed
		);
		status.SourceWidth.store(
			sourceWidth,
			std::memory_order_relaxed
		);
		status.SourceHeight.store(
			sourceHeight,
			std::memory_order_relaxed
		);
	}

	inline void RecordRuntimeRendererRejection(RuntimeStage stage, uint64_t frameNumber)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.RendererFrame.store(frameNumber, std::memory_order_relaxed);
		status.Stage.store((uint32_t)stage, std::memory_order_release);
	}

	inline void RecordRuntimeDraw(uint64_t frameNumber, uint32_t count)
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		status.LastDrawnFrame.store(frameNumber, std::memory_order_relaxed);
		status.LastDrawnCount.store(count, std::memory_order_relaxed);
		status.Stage.store((uint32_t)RuntimeStage::Drawn, std::memory_order_release);
	}

	inline RuntimeStatusSnapshot GetRuntimeStatusSnapshot()
	{
		RuntimeStatusStorage& status = GetRuntimeStatusStorage();
		RuntimeStatusSnapshot snapshot;
		snapshot.Stage = status.Stage.load(std::memory_order_acquire);
		snapshot.Flags = status.Flags.load(std::memory_order_acquire);
		snapshot.CaptureFrame = status.CaptureFrame.load(std::memory_order_relaxed);
		snapshot.RendererFrame = status.RendererFrame.load(std::memory_order_relaxed);
		snapshot.LastQueuedFrame = status.LastQueuedFrame.load(std::memory_order_relaxed);
		snapshot.LastDrawnFrame = status.LastDrawnFrame.load(std::memory_order_relaxed);
		snapshot.DroppedCaptureCount = status.DroppedCaptureCount.load(std::memory_order_relaxed);
		snapshot.LastQueuedCount = status.LastQueuedCount.load(std::memory_order_relaxed);
		snapshot.LastDrawnCount = status.LastDrawnCount.load(std::memory_order_relaxed);
		snapshot.SceneSignature = status.SceneSignature.load(std::memory_order_relaxed);
		snapshot.CameraYawDegrees = status.CameraYawDegrees.load(std::memory_order_relaxed);
		snapshot.CameraPitchDegrees = status.CameraPitchDegrees.load(std::memory_order_relaxed);
		snapshot.CameraFieldOfViewDegrees = status.CameraFieldOfViewDegrees.load(std::memory_order_relaxed);
		snapshot.CameraDistance = status.CameraDistance.load(std::memory_order_relaxed);
		snapshot.CameraNearPlane = status.CameraNearPlane.load(std::memory_order_relaxed);
		snapshot.CameraFarPlane = status.CameraFarPlane.load(std::memory_order_relaxed);
		snapshot.CameraTargetX = status.CameraTargetX.load(std::memory_order_relaxed);
		snapshot.CameraTargetY = status.CameraTargetY.load(std::memory_order_relaxed);
		snapshot.CameraTargetZ = status.CameraTargetZ.load(std::memory_order_relaxed);
		snapshot.SceneMatched = status.SceneMatched.load(std::memory_order_relaxed);
		snapshot.ActiveSceneIndex = status.ActiveSceneIndex.load(std::memory_order_relaxed);
		snapshot.ViewportX = status.ViewportX.load(std::memory_order_relaxed);
		snapshot.ViewportY = status.ViewportY.load(std::memory_order_relaxed);
		snapshot.ViewportWidth = status.ViewportWidth.load(std::memory_order_relaxed);
		snapshot.ViewportHeight = status.ViewportHeight.load(std::memory_order_relaxed);
		snapshot.RenderTargetWidth = status.RenderTargetWidth.load(std::memory_order_relaxed);
		snapshot.RenderTargetHeight = status.RenderTargetHeight.load(std::memory_order_relaxed);
		snapshot.SourceWidth = status.SourceWidth.load(std::memory_order_relaxed);
		snapshot.SourceHeight = status.SourceHeight.load(std::memory_order_relaxed);
		return snapshot;
	}
}
