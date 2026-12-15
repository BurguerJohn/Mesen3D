#include "Common.h"
#include "Core/Shared/Emulator.h"
#include "Core/Shared/EmulatorLock.h"
#include "Core/Shared/EmuSettings.h"
#include "Core/Shared/MessageManager.h"
#include "Core/Shared/SettingTypes.h"
#include "Core/Shared/Video/VideoDecoder.h"
#include "Core/SNES/SnesConsole.h"
#include "Core/SNES/SnesPpu.h"
#include "Windows/VoxelRenderer/Runtime/VoxelRuntimeStatus.h"
#include "Windows/VoxelRenderer/Runtime/VoxelPathQualityStatus.h"
#include "Windows/VoxelRenderer/Profile/VoxelProfileSettings.h"

extern unique_ptr<Emulator> _emu;

struct InteropSnesVoxelFrameInfo
{
	uint64_t FrameNumber;
	uint32_t Width;
	uint32_t Height;
	uint32_t PixelCount;
	uint32_t PixelStride;
};

struct InteropSnesVoxelSceneInfo
{
	uint64_t FrameNumber;
	uint64_t SceneSignature;
	uint32_t Width;
	uint32_t Height;
	uint32_t Available;
	uint32_t Reserved;
};

static_assert(sizeof(SnesVoxelObjPixel) == 4, "Interop expects compact OBJ capture pixels");
static_assert(sizeof(SnesVoxelHardwareSprite) == 32, "Interop expects stable HardwareSprite records");
static_assert(sizeof(SnesVoxelAuthoringPixel) == 13, "Interop expects compact authoring pixels");

static SnesPpu* GetSnesPpu()
{
	if(!_emu || _emu->GetConsoleType() != ConsoleType::Snes) {
		return nullptr;
	}

	shared_ptr<IConsole> console = _emu->GetConsole();
	return console ? ((SnesConsole*)console.get())->GetPpu() : nullptr;
}

extern "C"
{
	DllExport bool __stdcall ConfigureSnesVoxelAuthoringInput()
	{
		if(!_emu) {
			return false;
		}
		auto lock = _emu->AcquireLock();
		SnesConfig config = _emu->GetSettings()->GetSnesConfig();
		config.Port1.Type = ControllerType::SnesController;
		_emu->GetSettings()->SetSnesConfig(config);
		return true;
	}

	DllExport bool __stdcall SetSnesVoxelCaptureEnabled(bool enabled)
	{
		if(!_emu) {
			return false;
		}

		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return false;
		}

		ppu->SetVoxelCaptureEnabled(enabled);
		return true;
	}

	DllExport bool __stdcall SetSnesVoxelAuthoringCaptureEnabled(
		bool enabled
	)
	{
		if(!_emu) {
			return false;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return false;
		}
		if(enabled && !ppu->IsVoxelCaptureEnabled()) {
			ppu->SetVoxelCaptureEnabled(true);
		}
		return ppu->SetVoxelAuthoringEnabled(enabled);
	}

	DllExport bool __stdcall SetSnesVoxelSceneSignatureEnabled(bool enabled)
	{
		if(!_emu) {
			return false;
		}

		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return false;
		}

		ppu->SetVoxelSceneSignatureEnabled(enabled);
		return true;
	}

	DllExport bool __stdcall SetSnesVoxelHardwareObservationJournalEnabled(
		bool enabled
	)
	{
		if(!_emu) {
			return false;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return false;
		}
		if(enabled) {
			ppu->SetVoxelCaptureEnabled(true);
		}
		ppu->SetVoxelHardwareObservationJournalEnabled(enabled);
		return true;
	}

	DllExport bool __stdcall ResetSnesVoxelHardwareObservationJournal()
	{
		if(!_emu) {
			return false;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return false;
		}
		ppu->ResetVoxelHardwareObservationJournal();
		return true;
	}

	DllExport uint32_t __stdcall GetSnesVoxelFrame(
		InteropSnesVoxelFrameInfo& info,
		SnesVoxelObjPixel* output,
		uint32_t capacity
	)
	{
		memset(&info, 0, sizeof(info));
		if(!_emu) {
			return 0;
		}

		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return 0;
		}
		if(output == nullptr) {
			uint64_t frameNumber = 0;
			uint16_t height = 0;
			if(!ppu->TryGetPublishedVoxelFrameInfo(
				frameNumber,
				height
			)) {
				return 0;
			}
			info.FrameNumber = frameNumber;
			info.Width = SnesVoxelFrame::Width;
			info.Height = height;
			info.PixelCount = info.Width * info.Height;
			info.PixelStride = sizeof(SnesVoxelObjPixel);
			return info.PixelCount;
		}

		thread_local SnesVoxelFrame frame;
		if(!ppu->TryCopyPublishedVoxelFrame(frame)) {
			return 0;
		}
		info.FrameNumber = frame.FrameNumber;
		info.Width = SnesVoxelFrame::Width;
		info.Height = frame.Height;
		info.PixelCount = info.Width * info.Height;
		info.PixelStride = sizeof(SnesVoxelObjPixel);

		if(output && capacity >= info.PixelCount) {
			memcpy(output, frame.ObjPixels, info.PixelCount * sizeof(SnesVoxelObjPixel));
		}
		return info.PixelCount;
	}

	DllExport uint32_t __stdcall GetSnesVoxelHardwareSpriteFrame(
		InteropSnesVoxelFrameInfo& info,
		SnesVoxelHardwareSprite* sprites,
		uint32_t spriteCapacity,
		uint8_t* canonicalPixels,
		uint16_t* canonicalColors,
		uint32_t pixelCapacity,
		uint64_t requestedFrameNumber
	)
	{
		memset(&info, 0, sizeof(info));
		if(!_emu) {
			return 0;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		thread_local SnesVoxelFrame frame;
		if(!ppu || !ppu->TryCopyVoxelFrame(requestedFrameNumber, frame)) {
			return 0;
		}
		info.FrameNumber = frame.FrameNumber;
		info.Width = SnesVoxelFrame::HardwareSpriteCount;
		info.PixelCount = frame.HardwareSpritePixelCount;
		info.PixelStride = sizeof(SnesVoxelHardwareSprite);
		if(sprites != nullptr && spriteCapacity >= SnesVoxelFrame::HardwareSpriteCount) {
			memcpy(
				sprites,
				frame.HardwareSprites,
				sizeof(SnesVoxelHardwareSprite) * SnesVoxelFrame::HardwareSpriteCount
			);
		}
		if(pixelCapacity >= frame.HardwareSpritePixelCount) {
			if(canonicalPixels != nullptr) {
				memcpy(canonicalPixels, frame.HardwareSpritePixels, frame.HardwareSpritePixelCount);
			}
			if(canonicalColors != nullptr) {
				memcpy(
					canonicalColors,
					frame.HardwareSpriteColors,
					frame.HardwareSpritePixelCount * sizeof(uint16_t)
				);
			}
		}
		return SnesVoxelFrame::HardwareSpriteCount;
	}

	DllExport uint32_t __stdcall DrainSnesVoxelHardwareObservations(
		InteropSnesVoxelFrameInfo& info,
		uint64_t* frameNumbers,
		SnesVoxelHardwareSprite* sprites,
		uint32_t spriteCapacity,
		uint8_t* canonicalPixels,
		uint16_t* canonicalColors,
		uint32_t pixelCapacity,
		uint64_t& dropCount
	)
	{
		memset(&info, 0, sizeof(info));
		dropCount = 0;
		if(!_emu) {
			return 0;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return 0;
		}
		uint32_t pixelCount = 0;
		uint32_t observationCount =
			ppu->DrainVoxelHardwareObservations(
				frameNumbers,
				sprites,
				spriteCapacity,
				canonicalPixels,
				canonicalColors,
				pixelCapacity,
				pixelCount,
				dropCount
			);
		info.FrameNumber = observationCount > 0
			? frameNumbers[observationCount - 1]
			: 0;
		info.Width = observationCount;
		info.Height = observationCount > 0 ? 1 : 0;
		info.PixelCount = pixelCount;
		info.PixelStride = sizeof(SnesVoxelHardwareSprite);
		return observationCount;
	}

	DllExport void __stdcall GetVoxelRendererStatus(VoxelRenderer::RuntimeStatusSnapshot& status)
	{
		status = VoxelRenderer::GetRuntimeStatusSnapshot();
	}

	DllExport bool __stdcall GetVoxelPathQualityStatusV1(
		VoxelRenderer::PathQualityStatusSnapshotV1& status
	)
	{
		status = VoxelRenderer::GetPathQualityStatusSnapshotV1();
		return status.Version == 1 &&
			status.StructSize == sizeof(status);
	}

	DllExport bool __stdcall GetVoxelPathQualityStatusV2(
		VoxelRenderer::PathQualityStatusSnapshotV2& status
	)
	{
		status = VoxelRenderer::GetPathQualityStatusSnapshotV2();
		return status.Version == 2 &&
			status.StructSize == sizeof(status);
	}

	DllExport bool __stdcall SetVoxelRendererBackend(uint32_t backend)
	{
		VoxelRenderer::BackendMode requested =
			(VoxelRenderer::BackendMode)backend;
		VoxelRenderer::BackendMode previous =
			VoxelRenderer::GetRequestedBackend();
		if(!VoxelRenderer::SetRequestedBackend(requested)) {
			return false;
		}
		if(previous == requested) {
			return true;
		}

		const char* name = "Cuboids";
		switch(requested) {
			case VoxelRenderer::BackendMode::Original2D:
				name = "Original 2D";
				break;
			case VoxelRenderer::BackendMode::Cuboids:
				name = "Cuboids";
				break;
			default:
				return false;
		}
		MessageManager::Log(
			std::string("VoxelRenderer: selected backend ") + name + "."
		);
		MessageManager::DisplayMessage(
			"Voxel renderer",
			"Backend: %1.",
			name
		);
		return true;
	}

	DllExport bool __stdcall SetVoxelEdgeMode(uint32_t mode)
	{
		VoxelRenderer::EdgeMode requested =
			(VoxelRenderer::EdgeMode)mode;
		VoxelRenderer::EdgeMode previous =
			VoxelRenderer::GetRequestedEdgeMode();
		if(!VoxelRenderer::SetRequestedEdgeMode(requested)) {
			return false;
		}
		if(previous == requested) {
			return true;
		}

		const char* name =
			requested == VoxelRenderer::EdgeMode::SoftEdges
				? "Soft edges"
				: "Hard edges";
		MessageManager::Log(
			std::string("VoxelRenderer: selected edge shading ") +
				name + "."
		);
		MessageManager::DisplayMessage(
			"Voxel renderer",
			"Shading: %1.",
			name
		);
		return true;
	}

	DllExport bool __stdcall GetSnesVoxelSceneInfo(InteropSnesVoxelSceneInfo& info)
	{
		memset(&info, 0, sizeof(info));
		if(!_emu) {
			return false;
		}

		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return false;
		}

		thread_local SnesVoxelFrame frame;
		if(!ppu->TryCopyPublishedVoxelFrame(frame)) {
			return false;
		}
		info.FrameNumber = frame.FrameNumber;
		info.SceneSignature = frame.SceneSignature;
		info.Width = SnesVoxelFrame::Width;
		info.Height = frame.Height;
		info.Available = frame.SceneSignature != 0 ? 1U : 0U;
		return info.Available != 0;
	}

	DllExport uint32_t __stdcall GetSnesVoxelColorFrame(
		InteropSnesVoxelFrameInfo& info,
		uint16_t* noObjColors,
		uint16_t* objColors,
		uint32_t capacity
	)
	{
		memset(&info, 0, sizeof(info));
		if(!_emu) {
			return 0;
		}

		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		if(!ppu) {
			return 0;
		}

		thread_local SnesVoxelFrame frame;
		if(!ppu->TryCopyPublishedVoxelFrame(frame)) {
			return 0;
		}
		info.FrameNumber = frame.FrameNumber;
		info.Width = SnesVoxelFrame::Width;
		info.Height = frame.Height;
		info.PixelCount = info.Width * info.Height;
		info.PixelStride = sizeof(uint16_t);
		if(capacity >= info.PixelCount) {
			if(noObjColors != nullptr) {
				memcpy(noObjColors, frame.NoObjColors, info.PixelCount * sizeof(uint16_t));
			}
			if(objColors != nullptr) {
				memcpy(objColors, frame.ObjColors, info.PixelCount * sizeof(uint16_t));
			}
		}
		return info.PixelCount;
	}

	DllExport bool __stdcall TryCopySnesVoxelColorLookupTable(
		uint32_t* argbColors,
		uint32_t capacity,
		uint64_t& revision
	)
	{
		constexpr uint32_t ColorLookupTableSize = 0x8000;
		revision = 0;
		if(!_emu || argbColors == nullptr ||
			capacity < ColorLookupTableSize ||
			_emu->GetConsoleType() != ConsoleType::Snes) {
			return false;
		}

		auto lock = _emu->AcquireLock();
		VideoDecoder* decoder = _emu->GetVideoDecoder();
		return decoder && decoder->TryCopyColorLookupTable(
			argbColors,
			capacity,
			revision
		);
	}

	DllExport uint32_t __stdcall GetSnesVoxelBgTileFrame(
		InteropSnesVoxelFrameInfo& info,
		uint64_t* signatures,
		uint8_t* uv,
		uint32_t capacity,
		uint64_t requestedFrameNumber
	)
	{
		memset(&info, 0, sizeof(info));
		if(!_emu) {
			return 0;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		thread_local SnesVoxelFrame frame;
		if(!ppu || !ppu->TryCopyVoxelFrame(requestedFrameNumber, frame)) {
			return 0;
		}
		info.FrameNumber = frame.FrameNumber;
		info.Width = SnesVoxelFrame::Width;
		info.Height = frame.Height;
		info.PixelCount = info.Width * info.Height;
		info.PixelStride = sizeof(uint64_t) + sizeof(uint8_t);
		if(capacity >= info.PixelCount) {
			if(signatures != nullptr) {
				memcpy(signatures, frame.BgTileSignatures, info.PixelCount * sizeof(uint64_t));
			}
			if(uv != nullptr) {
				memcpy(uv, frame.BgTileUv, info.PixelCount);
			}
		}
		return info.PixelCount;
	}

	DllExport uint32_t __stdcall GetSnesVoxelBgTileIdentityFrame(
		InteropSnesVoxelFrameInfo& info,
		SnesVoxelBgTileIdentity* identities,
		uint32_t capacity,
		uint64_t requestedFrameNumber
	)
	{
		memset(&info, 0, sizeof(info));
		if(!_emu) {
			return 0;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		thread_local SnesVoxelFrame frame;
		if(!ppu || !ppu->TryCopyVoxelFrame(requestedFrameNumber, frame)) {
			return 0;
		}
		info.FrameNumber = frame.FrameNumber;
		info.Width = frame.BgTileIdentityCount;
		info.Height = 1;
		info.PixelCount = frame.BgTileIdentityCount;
		info.PixelStride = sizeof(SnesVoxelBgTileIdentity);
		if(identities != nullptr && capacity >= info.PixelCount) {
			memcpy(
				identities,
				frame.BgTileIdentities,
				info.PixelCount * sizeof(SnesVoxelBgTileIdentity)
			);
		}
		return info.PixelCount;
	}

	DllExport uint32_t __stdcall GetSnesVoxelAuthoringLayerFrame(
		InteropSnesVoxelFrameInfo& info,
		uint32_t layer,
		SnesVoxelAuthoringPixel* output,
		uint32_t capacity,
		uint64_t requestedFrameNumber
	)
	{
		memset(&info, 0, sizeof(info));
		if(!_emu || layer >= 5 || output == nullptr) {
			return 0;
		}
		auto lock = _emu->AcquireLock();
		SnesPpu* ppu = GetSnesPpu();
		uint16_t height = 0;
		if(!ppu || !ppu->TryCopyVoxelAuthoringLayer(
			requestedFrameNumber,
			(uint8_t)layer,
			output,
			capacity,
			height
		)) {
			return 0;
		}
		info.FrameNumber = requestedFrameNumber;
		info.Width = SnesVoxelFrame::Width;
		info.Height = height;
		info.PixelCount = info.Width * info.Height;
		info.PixelStride =
			sizeof(SnesVoxelAuthoringPixel);
		return info.PixelCount;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV2(
		const VoxelRenderer::ProfileInteropConfigurationV2& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV2(profile);
		if(configured) {
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V2: msaa=" +
				std::to_string(profile.AntiAliasingSamples) +
				"x, curved=" +
				std::string(profile.CurvedVoxels != 0 ? "yes" : "no") +
				", objDepth=" + std::to_string(profile.DefaultObjDepth) +
				", tileDepth=" + std::to_string(profile.TileDepth) +
				", material=" + std::to_string(profile.TilePackedMaterial) +
				", density=" + std::to_string(profile.TileDensity) +
				", randomness=" + std::to_string(profile.TileRandomness) +
				", displace=" + std::to_string(profile.TileDisplace) +
				", weight=" + std::to_string(profile.TileWeight) + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV3(
		const VoxelRenderer::ProfileInteropConfigurationV3& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV3(profile);
		if(configured) {
			const VoxelRenderer::PathTracing& pathTracing =
				profile.VoxelPathTracing;
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V3: fxaa=" +
				std::string(profile.Base.AntiAliasingSamples > 1
					? "yes" : "no") +
				", pathTracing=" +
				std::string(pathTracing.Enabled != 0 ? "yes" : "no") +
				", spp=" + std::to_string(pathTracing.SamplesPerPixel) +
				", diffuseBounces=" +
				std::to_string(pathTracing.DiffuseBounces) +
				", reflectionBounces=" +
				std::to_string(pathTracing.ReflectionBounces) +
				", history=" +
				std::to_string(pathTracing.HistoryFrames) +
				", intensity=" + std::to_string(pathTracing.Intensity) + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV4(
		const VoxelRenderer::ProfileInteropConfigurationV4& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV4(profile);
		if(configured) {
			const VoxelRenderer::VisualEffects& visual =
				profile.VisualEffectsState;
			const VoxelRenderer::PathTracing& pathTracing =
				profile.Base.VoxelPathTracing;
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V4: pathTracing=" +
				std::string(pathTracing.Enabled != 0 ? "yes" : "no") +
				", environment=" +
				std::string(visual.EnvironmentEnabled != 0 ? "yes" : "no") +
				", microBevel=" +
				std::string(visual.MicroBevelEnabled != 0 ? "yes" : "no") +
				", softShadows=" +
				std::string(visual.SoftShadowsEnabled != 0 ? "yes" : "no") +
				", gtao=" +
				std::string(visual.GtaoEnabled != 0 ? "yes" : "no") +
				", bloom=" +
				std::string(visual.BloomEnabled != 0 ? "yes" : "no") +
				", toneMapper=" + std::to_string(visual.ToneMapper) +
				", reflectionTint=" +
				std::to_string(visual.ReflectionTint) + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV5(
		const VoxelRenderer::ProfileInteropConfigurationV5& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV5(profile);
		if(configured) {
			const VoxelRenderer::PathQualitySettings& quality =
				profile.PathQuality;
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V5: qualityMode=" +
					std::string(quality.QualityMode ==
						(uint32_t)VoxelRenderer::PathQualityMode::Auto
						? "auto" : "manual") +
					", targetMs=" +
					std::to_string(quality.TargetGpuMilliseconds) +
					", tiers=" +
					std::to_string(quality.MinimumQualityTier) + ".." +
					std::to_string(quality.MaximumQualityTier) +
					", gtaoDirect=" +
					std::to_string(quality.GtaoDirectStrength) +
					", upsampleSharpness=" +
					std::to_string(quality.PathUpsampleSharpness) + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV6(
		const VoxelRenderer::ProfileInteropConfigurationV6& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV6(profile);
		if(configured) {
			const VoxelRenderer::PathLookSettings& look = profile.PathLook;
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V6: tracedDiffuse=" +
					std::to_string(look.TracedDiffuseIntensity) +
					", tracedReflection=" +
					std::to_string(look.TracedReflectionIntensity) +
					", contactShadow=" +
					std::to_string(look.ContactShadowStrength) +
					", exposureEV=" +
					std::to_string(look.ExposureCompensationEv) + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV7(
		const VoxelRenderer::ProfileInteropConfigurationV7& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV7(profile);
		if(configured) {
			const VoxelRenderer::WorldAtmosphereSettings& atmosphere =
				profile.WorldAtmosphere;
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V7: atmosphericShadow=" +
					std::string(atmosphere.AtmosphericShadowEnabled != 0
						? "yes" : "no") +
					", strength=" +
					std::to_string(atmosphere.AtmosphericShadowStrength) +
					", scale=" +
					std::to_string(atmosphere.AtmosphericShadowScaleVoxels) +
					", speed=" +
					std::to_string(
						atmosphere.AtmosphericShadowSpeedVoxelsPerSecond
					) +
					", emissionFlicker=" +
					std::string(atmosphere.EmissionFlickerEnabled != 0
						? "yes" : "no") + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV8(
		const VoxelRenderer::ProfileInteropConfigurationV8& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV8(profile);
		if(configured) {
			const VoxelRenderer::VisibilityOrderingSettings& visibility =
				profile.VisibilityOrdering;
			const char* mode = visibility.Mode ==
				(uint32_t)VoxelRenderer::VisibilityMode::Hybrid
					? "hybrid"
					: visibility.Mode == (uint32_t)VoxelRenderer::
						VisibilityMode::SourceDepthHybrid
						? "source-depth-hybrid"
					: visibility.Mode ==
						(uint32_t)VoxelRenderer::VisibilityMode::SnesPriority
							? "snes-priority"
							: "camera-depth";
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V8: visibility=" +
					std::string(mode) + ", priorityAdvantage=" +
					std::to_string(
						visibility.PriorityAdvantageVoxelsPerLevel
					) + " voxels/level."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV9(
		const VoxelRenderer::ProfileInteropConfigurationV9& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV9(profile);
		if(configured) {
			const VoxelRenderer::LayerOffset& bg1 = profile.LayerOffsets.Values[0];
			const VoxelRenderer::LayerOffset& obj = profile.LayerOffsets.Values[4];
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V9: layer offsets published; "
				"BG1=(" + std::to_string(bg1.X) + "," +
				std::to_string(bg1.Y) + "," + std::to_string(bg1.Z) +
				"), OBJ=(" + std::to_string(obj.X) + "," +
				std::to_string(obj.Y) + "," + std::to_string(obj.Z) + ")."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV10(
		const VoxelRenderer::ProfileInteropConfigurationV10& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV10(profile);
		if(configured) {
			const VoxelRenderer::AdvancedLightingSettings& lighting =
				profile.AdvancedLighting;
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V10: Fresnel=" +
					std::string(lighting.FresnelEnabled != 0
						? "on" : "off") + ", strength=" +
					std::to_string(lighting.FresnelStrength) +
					", power=" + std::to_string(lighting.FresnelPower) +
					", aerial=" +
					std::string(lighting.AerialPerspectiveEnabled != 0
						? "on" : "off") + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV11(
		const VoxelRenderer::ProfileInteropConfigurationV11& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV11(profile);
		if(configured) {
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V11: runtimeMode=" +
				std::string(profile.RuntimeMode ==
					VoxelRenderer::ProfileRuntimeMode::Development
						? "development (fail-fast)"
						: "production (fallbacks enabled)") + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall ConfigureVoxelProfileV12(
		const VoxelRenderer::ProfileInteropConfigurationV12& profile
	)
	{
		return VoxelRenderer::ConfigureProfileV12(profile);
	}

	DllExport bool __stdcall ConfigureVoxelProfileV13(
		const VoxelRenderer::ProfileInteropConfigurationV13& profile
	)
	{
		const bool configured = VoxelRenderer::ConfigureProfileV13(profile);
		if(configured) {
			const VoxelRenderer::VolumetricLightingSettings& volume =
				profile.VolumetricLighting;
			MessageManager::LogDiagnostic(
				"VoxelRenderer atomic profile V13: volumetric=" +
					std::string(volume.Enabled != 0 ? "on" : "off") +
					", strength=" +
					std::to_string(volume.ScatteringStrength) +
					", density=" + std::to_string(volume.Density) + "."
			);
		}
		return configured;
	}

	DllExport bool __stdcall BeginVoxelProfileUpdate()
	{
		return VoxelRenderer::BeginProfileUpdate();
	}

	DllExport bool __stdcall CommitVoxelProfileUpdate()
	{
		return VoxelRenderer::CommitProfileUpdate();
	}

	DllExport void __stdcall CancelVoxelProfileUpdate()
	{
		VoxelRenderer::CancelProfileUpdate();
	}

	DllExport bool __stdcall BeginGpuTileAssetUpdate()
	{
		return VoxelRenderer::BeginGpuTileAssetUpdate();
	}

	DllExport bool __stdcall CommitGpuTileAssetUpdate()
	{
		return VoxelRenderer::CommitGpuTileAssetUpdate();
	}

	DllExport void __stdcall ClearVoxelProfileConfiguration()
	{
		VoxelRenderer::ClearProfileConfiguration();
	}

	DllExport bool __stdcall ConfigureVoxelObjBumpMap(
		uint64_t signature,
		uint32_t width,
		uint32_t height,
		const float* depths,
		uint32_t count
	)
	{
		return VoxelRenderer::ConfigureObjBumpMap(signature, width, height, depths, count);
	}

	DllExport bool __stdcall ConfigureVoxelBgTileBumpMap(
		uint64_t signature,
		uint32_t width,
		uint32_t height,
		const float* depths,
		uint32_t count
	)
	{
		return VoxelRenderer::ConfigureBgTileBumpMap(signature, width, height, depths, count);
	}

	DllExport bool __stdcall ConfigureVoxelObjMaterialMap(
		uint64_t signature, uint32_t width, uint32_t height,
		const uint32_t* values, uint32_t count
	)
	{
		return VoxelRenderer::ConfigureObjMaterialMap(signature, width, height, values, count);
	}

	DllExport bool __stdcall ConfigureVoxelBgTileMaterialMap(
		uint64_t signature, uint32_t width, uint32_t height,
		const uint32_t* values, uint32_t count
	)
	{
		return VoxelRenderer::ConfigureBgTileMaterialMap(signature, width, height, values, count);
	}

	DllExport bool __stdcall ConfigureVoxelObjFaceMasks(
		uint64_t signature, uint32_t width, uint32_t height,
		const uint8_t* masks, uint32_t count
	)
	{
		return VoxelRenderer::ConfigureObjFaceMasks(
			signature, width, height, masks, count
		);
	}

	DllExport bool __stdcall ConfigureVoxelBgTileFaceMasks(
		uint64_t signature, uint32_t width, uint32_t height,
		const uint8_t* masks, uint32_t count
	)
	{
		return VoxelRenderer::ConfigureBgTileFaceMasks(
			signature, width, height, masks, count
		);
	}

	DllExport bool __stdcall ConfigureVoxelBgTileTransform(
		uint64_t signature,
		float pivotX,
		float pivotY,
		float rotation,
		bool hasPivot,
		float displace,
		float weight,
		float depthMultiplier,
		bool softEdges,
		uint32_t density,
		float randomness
	)
	{
		return VoxelRenderer::ConfigureBgTileTransform(
			signature,
			pivotX,
			pivotY,
			rotation,
			hasPivot,
			displace,
			weight,
			depthMultiplier,
			softEdges,
			density,
			randomness
		);
	}

	DllExport bool __stdcall ConfigureVoxelModelAsset(
		uint64_t assetId,
		const VoxelRenderer::ProfileModelVertex* vertices,
		uint32_t vertexCount,
		uint32_t textureWidth,
		uint32_t textureHeight,
		const uint8_t* textureRgba,
		uint32_t textureByteCount
	)
	{
		return VoxelRenderer::ConfigureModelAsset(
			assetId,
			vertices,
			vertexCount,
			textureWidth,
			textureHeight,
			textureRgba,
			textureByteCount
		);
	}

	DllExport bool __stdcall ConfigureVoxelBgTileModel(
		uint64_t signature,
		uint64_t assetId,
		float clipOffsetX,
		float clipOffsetY,
		float translationX,
		float translationY,
		float translationZ,
		float rotationX,
		float rotationY,
		float rotationZ,
		float scale
	)
	{
		return VoxelRenderer::ConfigureBgTileModel(
			signature,
			assetId,
			clipOffsetX,
			clipOffsetY,
			translationX,
			translationY,
			translationZ,
			rotationX,
			rotationY,
			rotationZ,
			scale
		);
	}

	DllExport void __stdcall SetVoxelLiveCamera(const VoxelRenderer::Camera& camera, bool enabled)
	{
		VoxelRenderer::SetLiveCameraOverride(enabled ? &camera : nullptr);
	}

	DllExport void __stdcall SetVoxelLiveLighting(const VoxelRenderer::Lighting& lighting, bool enabled)
	{
		VoxelRenderer::SetLiveLightingOverride(enabled ? &lighting : nullptr);
	}
}
