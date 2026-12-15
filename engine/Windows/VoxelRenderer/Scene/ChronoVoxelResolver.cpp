#include "Common.h"
#include "ChronoVoxelResolver.h"
#include "../Runtime/VoxelDevelopmentPolicy.h"
#include "ChronoVoxelResolverSupport.h"
#include "../Profile/VoxelProfileSettings.h"
#include "../Runtime/VoxelRuntimeStatus.h"
#include "Core/Shared/Emulator.h"
#include "Core/Shared/EmuSettings.h"
#include "Core/Shared/MessageManager.h"
#include "Core/Shared/RenderedFrame.h"
#include "Core/Shared/Video/VideoDecoder.h"
#include "Core/SNES/SnesConsole.h"
#include "Core/SNES/SnesPpu.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <new>
#include <set>
#include <tuple>
#include <unordered_map>

namespace VoxelRenderer
{
	using SceneDetails::ApplyTileHinge;
	using SceneDetails::ApplyHeightmapCellCorners;
	using SceneDetails::BuildTileHinge;
	using SceneDetails::Canonicalize;
	using SceneDetails::CanonicalTransform;
	using SceneDetails::CompareCompactVisuals;
	using SceneDetails::CompiledSurfacesEnabled;
	using SceneDetails::CompactCuboidProducerEnabled;
	using SceneDetails::CompactGpuSubmissionEnabled;
	using SceneDetails::CompactShadowValidationEnabled;
	using SceneDetails::ComputeDeterministicRandomHeight;
	using SceneDetails::ComputeSignature;
	using SceneDetails::ComputeTileCanonicalCell;
	using SceneDetails::ComputeTileOccurrenceDebugBase;
	using SceneDetails::TileHinge;
	using SceneDetails::TransformCompiledFaceMask;

	void ChronoVoxelResolver::ApplyAssetCacheBudget()
	{
		if(!_assetCacheBudgetInitialized) {
			_assetCacheBudgetInitialized = true;
			char budgetText[32] = {};
			if(GetEnvironmentVariableA(
				"MESEN_VOXEL_CACHE_ENTRY_BUDGET",
				budgetText,
				_countof(budgetText)
			) > 0) {
				const unsigned long long parsed =
					_strtoui64(budgetText, nullptr, 10);
				if(parsed >= 64) {
					_assetCacheEntryBudget = (size_t)std::min<unsigned long long>(
						parsed,
						65536ULL
					);
				}
			}
			MessageManager::LogDiagnostic(
				"VoxelRenderer cache budget: " +
				std::to_string(_assetCacheEntryBudget) + " entries."
			);
		}
		const size_t entryCount =
			_bgTileAssetCache.size() + _objAssetCache.size();
		if(entryCount <= _assetCacheEntryBudget) {
			return;
		}
		MessageManager::LogDiagnostic(
			"VoxelRenderer cache budget reached: clearing deterministic asset cache; "
			"entries=" + std::to_string(entryCount) + "."
		);
		_bgTileAssetCache.clear();
		_objAssetCache.clear();
	}

	VoxelCacheMemoryStats ChronoVoxelResolver::GetCacheMemoryStats() const
	{
		VoxelCacheMemoryStats stats;
		stats.BgTileEntries = _bgTileAssetCache.size();
		stats.BgTileBytes =
			_bgTileAssetCache.size() * sizeof(CachedBgTileAssets);
		stats.ObjEntries = _objAssetCache.size();
		stats.ObjBytes = _objAssetCache.size() * sizeof(CachedObjAssets);
		stats.BackgroundStateBytes =
			_backgroundState.capacity() * sizeof(BackgroundGenerationState);
		stats.CachedSurfaceBytes =
			(_cachedBgSourceColors.capacity() * sizeof(uint16_t)) +
			(_cachedBgCompositionPriorities.capacity() * sizeof(uint8_t)) +
			(_cachedBgLayerIndexes.capacity() * sizeof(uint8_t)) +
			(_cachedBgTileSignatures.capacity() * sizeof(uint64_t)) +
			(_cachedBgTileUv.capacity() * sizeof(uint8_t)) +
			(_cachedBackdropColors.capacity() * sizeof(uint16_t));
		for(const auto& layer : _cachedFullBgLayers) {
			stats.CachedSurfaceBytes +=
				layer.capacity() * sizeof(SnesVoxelBgLayerPixel);
		}
		stats.ColorBufferBytes =
			(_backgroundColors.capacity() * sizeof(uint32_t)) +
			(_backgroundSourceColors.capacity() * sizeof(uint16_t)) +
			(_fullBgSourceColors.capacity() * sizeof(uint16_t)) +
			(_fullBgColors.capacity() * sizeof(uint32_t)) +
			(_objSourceColors.capacity() * sizeof(uint16_t)) +
			(_objPackedColors.capacity() * sizeof(uint32_t));
		for(const auto& objectPixels : _visibleObjPixels) {
			stats.VisibleObjectBytes +=
				objectPixels.capacity() * sizeof(uint32_t);
		}
		stats.CompactInputBytes =
			_compactCells.capacity() * sizeof(GpuTileCellInput);
		stats.CompactReferenceBytes =
			(_compactReferenceInstances.capacity() +
				_compactLegacyComparison.capacity()) *
				sizeof(GpuVoxelInstance);
		stats.CompactAssemblerBytes =
			_compactAssembler.GetMemoryStats().TotalBytes;
		const GpuTileAssetRegistryStats registry =
			GetGpuTileAssetRegistryStats();
		// Capacity is the actual reserved vector payload. Resident already
		// includes inactive headers, so adding InactiveTableBytes would count
		// those slots twice.
		stats.CompactRegistryBytes = registry.CapacityPayloadBytes;
		const auto registrySnapshot = GetGpuTileAssetRegistrySnapshot();
		if(registrySnapshot != nullptr) {
			stats.CompactRegistrySnapshotBytes =
				sizeof(*registrySnapshot) +
				registrySnapshot->Headers.capacity() *
					sizeof(GpuTileAssetHeader) +
				registrySnapshot->ActiveAssetSlots.capacity() *
					sizeof(uint8_t) +
				registrySnapshot->Depths.capacity() * sizeof(float) +
				registrySnapshot->Materials.capacity() * sizeof(uint32_t) +
				registrySnapshot->Extensions.capacity() *
					sizeof(GpuTileExtensionRecord) +
				registrySnapshot->ExtensionPayload.capacity() +
				registrySnapshot->SourceBindings.capacity() *
					sizeof(GpuTileSourceBinding);
		}
		stats.CompactColorLookupBytes = _compactColorLookup != nullptr
			? sizeof(*_compactColorLookup) : 0;
		if(_cachedCompactBackground != nullptr) {
			stats.CompactCachedBackgroundBytes =
				sizeof(*_cachedCompactBackground) +
				_cachedCompactBackground->Occurrences.capacity() *
					sizeof(GpuTileOccurrence) +
				_cachedCompactBackground->ModelOccurrenceIndices.capacity() *
					sizeof(uint32_t);
			for(const auto& references :
				_cachedCompactBackground->RefsByDensity) {
				stats.CompactCachedBackgroundBytes +=
					references.capacity() * sizeof(GpuVoxelRef);
			}
		}
		stats.CompactOccurrenceCount =
			_compactLastAssemblerStats.BackgroundOccurrenceCount +
			_compactLastAssemblerStats.ObjectOccurrenceCount;
		stats.CompactReferenceCount =
			_compactLastAssemblerStats.BackgroundReferenceCount +
			_compactLastAssemblerStats.ObjectReferenceCount;
		stats.CompactDuplicateCellCount =
			_compactLastAssemblerStats.DuplicateCellCount;
		stats.CompactAmbiguousOccurrenceCount =
			_compactLastAssemblerStats.AmbiguousSpatialOccurrenceCount;
		stats.CompactHashProbeCount =
			_compactLastAssemblerStats.HashProbeCount;
		stats.CompactMaximumHashProbeLength =
			_compactLastAssemblerStats.MaximumHashProbeLength;
		stats.LastCompactAssemblerMicroseconds =
			_lastCompactAssemblerMicroseconds;
		stats.CompactRegistryAssetCount = registry.ActiveAssetCount;
		stats.CompactRegistrySourceCount = registry.SourceBindingCount;
		stats.CompactRegistryDefaultSourceCount =
			registry.DefaultSourceBindingCount;
		stats.CompactRegistryRetiredAssetCount = registry.RetiredAssetCount;
		stats.CompactRegistryFreeAssetCount = registry.FreeAssetCount;
		stats.CompactObservedSourceCount =
			_bgTileAssetCache.size() + _objAssetCache.size();
		stats.CompactRegistryActivePayloadBytes =
			registry.ActivePayloadBytes;
		stats.CompactRegistryResidentPayloadBytes =
			registry.ResidentPayloadBytes;
		stats.CompactRegistryCapacityPayloadBytes =
			registry.CapacityPayloadBytes;
		stats.CompactRegistryRetiredPayloadBytes =
			registry.RetiredPayloadBytes;
		stats.CompactRegistryDeduplicationHits =
			registry.DepthDeduplicationHits +
			registry.MaterialDeduplicationHits +
			registry.AssetDeduplicationHits +
			registry.ExtensionDeduplicationHits;
		stats.CompactRegistryCopyOnWriteForks = registry.CopyOnWriteForks;
		stats.CompactRegistryRejectedOperations = registry.RejectedOperations;
		stats.CaptureFixedFrameBytes =
			_lastCaptureMemoryStats.FixedFrameBytes;
		stats.CaptureFullBgBytes =
			_lastCaptureMemoryStats.FullBgLayerBytes;
		stats.CaptureAuthoringBytes =
			_lastCaptureMemoryStats.AuthoringLayerBytes;
		stats.CaptureCompressedSignatureBytes =
			_lastCaptureMemoryStats.CompressedSignatureBytes;
		stats.CaptureCompressionScratchBytes =
			_lastCaptureMemoryStats.CompressionScratchBytes;
		stats.CaptureMetadataBytes =
			_lastCaptureMemoryStats.CaptureMetadataBytes;
		stats.CaptureResolverSnapshotBytes =
			sizeof(_captureSnapshot) +
			_captureSnapshot.FullBgLayers.capacity() *
				sizeof(SnesVoxelBgLayerPixel);
		stats.CaptureTotalBytes = _lastCaptureMemoryStats.TotalBytes;
		stats.CaptureStatsComplete = _lastCaptureMemoryStats.Complete;
		stats.TotalBytes = stats.BgTileBytes + stats.ObjBytes +
			stats.BackgroundStateBytes + stats.CachedSurfaceBytes +
			stats.ColorBufferBytes + stats.VisibleObjectBytes +
			stats.CompactInputBytes + stats.CompactReferenceBytes +
			stats.CompactAssemblerBytes + stats.CompactRegistryBytes +
			stats.CompactRegistrySnapshotBytes +
			stats.CompactColorLookupBytes +
			stats.CompactCachedBackgroundBytes +
			stats.CaptureTotalBytes + stats.CaptureResolverSnapshotBytes;
		return stats;
	}

	void ChronoVoxelResolver::RequestMemoryTrim()
	{
		_trimRequested.store(true, std::memory_order_release);
	}

	bool ChronoVoxelResolver::SelectRom(Emulator* emu)
	{
		shared_ptr<IConsole> console = emu->GetConsole();
		if(_consoleIdentity == console.get()) {
			// The native renderer owns capture for the lifetime of its active ROM.
			// Authoring tools may independently stop their inspection session, but
			// that must not leave full-scene replacement without frame packets.
			if(_active) {
				shared_ptr<SnesConsole> activeSnes = std::dynamic_pointer_cast<SnesConsole>(console);
				if(activeSnes) {
					activeSnes->GetPpu()->SetVoxelCaptureEnabled(true);
				}
			}
			return _active;
		}

		_consoleIdentity = console.get();
		ResetRuntimeProfileStatus();
		_active = false;
		_replacementUnsupportedLogged = false;
		_fullSceneLogged = false;
		_captureDropCount = 0;
		_captureBusyDropCount = 0;
		_captureMissingDropCount = 0;
		_lastSuccessfulCaptureFrame = 0;
		_lastCaptureMemoryStats = {};
		_lastCaptureMemoryStatsFrame = 0;
		_bgTileAssetCache.clear();
		_objAssetCache.clear();
		_backgroundState.clear();
		_cachedBgSourceColors.clear();
		_cachedBgCompositionPriorities.clear();
		_cachedBgLayerIndexes.clear();
		_cachedBgTileSignatures.clear();
		_cachedBgTileUv.clear();
		_cachedBackdropColors.clear();
		for(auto& layer : _cachedFullBgLayers) {
			layer.clear();
		}
		_cachedBackgroundInstanceCount = 0;
		_cachedUsesFullBgLayers = false;
		_profileGeometryRevision = 0;
		_profileMaterialRevision = 0;
		_profileLightingRevision = 0;
		_profileRevisionDropCount = 0;
		_cachedBgGeometryProfileRevision = 0;
		_cachedBgMaterialProfileRevision = 0;
		_cachedColorConversionRevision = 0;
		_cachedCompactBackground.reset();
		_cachedCompactBackgroundTopologyRevision = 0;
		_cachedCompactAssetTableGeneration = 0;
		_backgroundGeometryRevision++;
		_backgroundAttributeRevision++;
		_backgroundContentRevision++;

		shared_ptr<SnesConsole> snes = std::dynamic_pointer_cast<SnesConsole>(console);
		if(snes) {
			_active = true;
			snes->GetPpu()->SetVoxelCaptureEnabled(true);
			MessageManager::Log(
				"VoxelRenderer: detected a SNES ROM and enabled PPU voxel capture; "
				"full-scene replacement will start after its profile is published."
			);
		}
		return _active;
	}

	FrameBuildDisposition ChronoVoxelResolver::BuildFrame(
		Emulator* emu,
		const RenderedFrame& frame,
		std::vector<GpuVoxelInstance>& instances,
		std::vector<GpuModelSliceInstance>& modelSlices,
		CompactGpuTileFramePacket& compactFrame,
		std::shared_ptr<const GpuTileAssetRegistrySnapshot>&
			compactAssets,
		std::shared_ptr<const GpuTileColorLookupSnapshot>&
			compactColors,
		uint64_t& captureFrameNumber,
		GeneratedFrameInfo& generatedInfo,
		Camera& camera,
		Lighting& lighting,
		uint32_t& antiAliasingSamples,
		SupersamplingSettings& supersampling,
		PathTracing& pathTracing,
		VisualEffects& visualEffects,
		PathQualitySettings& pathQuality,
		PathLookSettings& pathLook,
		WorldAtmosphereSettings& worldAtmosphere,
		VisibilityOrderingSettings& visibilityOrdering,
		LayerOffsetsSettings& layerOffsets,
		AdvancedLightingSettings& advancedLighting,
		VolumetricLightingSettings& volumetricLighting,
		ProfileRuntimeMode& runtimeMode,
		bool& replacesFullFrame
	)
	{
		AdvanceGpuTileRegistryFrame();
		if(_trimRequested.exchange(false, std::memory_order_acq_rel)) {
			_bgTileAssetCache.clear();
			_bgTileAssetCache.rehash(0);
			_objAssetCache.clear();
			_objAssetCache.rehash(0);
			_backgroundState.clear();
			_backgroundState.shrink_to_fit();
			_cachedBgSourceColors.clear();
			_cachedBgSourceColors.shrink_to_fit();
			_cachedBgCompositionPriorities.clear();
			_cachedBgCompositionPriorities.shrink_to_fit();
			_cachedBgLayerIndexes.clear();
			_cachedBgLayerIndexes.shrink_to_fit();
			_cachedBgTileSignatures.clear();
			_cachedBgTileSignatures.shrink_to_fit();
			_cachedBgTileUv.clear();
			_cachedBgTileUv.shrink_to_fit();
			_cachedBackdropColors.clear();
			_cachedBackdropColors.shrink_to_fit();
			for(auto& layer : _cachedFullBgLayers) {
				layer.clear();
				layer.shrink_to_fit();
			}
			_backgroundGeometryRevision++;
			_backgroundAttributeRevision++;
			_backgroundContentRevision++;
			_cachedCompactBackground.reset();
			_compactColorLookup.reset();
			std::vector<GpuTileCellInput>().swap(_compactCells);
			std::vector<GpuVoxelInstance>().swap(
				_compactReferenceInstances
			);
			std::vector<GpuVoxelInstance>().swap(
				_compactLegacyComparison
			);
			_compactAssembler.ReleaseMemory();
			_compactLastAssemblerStats = {};
			_cachedCompactBackgroundTopologyRevision = 0;
			_cachedCompactAssetTableGeneration = 0;
			MessageManager::LogDiagnostic(
				"VoxelRenderer CPU cache trim: applied at BuildFrame boundary "
				"after critical GPU memory pressure."
			);
		}
		ApplyAssetCacheBudget();
		const GeneratedFrameInfo destinationGeneratedInfo =
			generatedInfo;
		compactFrame.Clear();
		compactAssets.reset();
		compactColors.reset();
		_compactCells.clear();
		auto discardGeneratedFrame = [
			&
		](FrameBuildDisposition disposition) {
			RejectFallbackInDevelopment(
				runtimeMode,
				"frame resolver discarded the voxel frame"
			);
			instances.clear();
			modelSlices.clear();
			compactFrame.Clear();
			compactAssets.reset();
			compactColors.reset();
			_compactCells.clear();
			replacesFullFrame = false;
			generatedInfo = {};
			return disposition;
		};
		auto fallback2dWithBuildCache = [&]() {
			RejectFallbackInDevelopment(
				runtimeMode,
				"frame resolver selected the original 2D safety frame"
			);
			// An exact-capture miss happens before the destination instance
			// buffer is touched. Keep it as a reusable generation cache for the
			// next successful packet. The renderer publishes an empty voxel packet
			// for this presentation so a moving OBJ from an older frame can never
			// remain over the current 2D framebuffer.
			modelSlices.clear();
			compactFrame.Clear();
			compactAssets.reset();
			compactColors.reset();
			_compactCells.clear();
			replacesFullFrame = false;
			generatedInfo = destinationGeneratedInfo;
			return FrameBuildDisposition::Fallback2D;
		};
		SetRuntimeObjReplacementActive(false);
		captureFrameNumber = 0;
		generatedInfo = {};
		camera = Camera {};
		lighting = Lighting {};
		antiAliasingSamples = 1;
		supersampling = SupersamplingSettings {};
		replacesFullFrame = false;
		worldAtmosphere = WorldAtmosphereSettings {};
		visibilityOrdering = VisibilityOrderingSettings {};
		layerOffsets = LayerOffsetsSettings {};
		advancedLighting = AdvancedLightingSettings {};
		volumetricLighting = VolumetricLightingSettings {};
		runtimeMode = ProfileRuntimeMode::Production;
		if(!SelectRom(emu)) {
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		std::shared_ptr<const ProfileConfiguration> initialConfiguration =
			GetProfileConfiguration();
		if(!initialConfiguration || !initialConfiguration->Configured) {
			// The managed frontend clears the old transaction before resolving or
			// creating the new ROM's profile. Never render generic defaults (or the
			// previous ROM's assets) during that short publication window.
			ResetRuntimeProfileStatus();
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		SetRuntimeProfileActive();
		runtimeMode = initialConfiguration->RuntimeMode;

		shared_ptr<SnesConsole> snes = std::dynamic_pointer_cast<SnesConsole>(emu->GetConsole());
		if(!snes || frame.FrameBuffer == nullptr || frame.Width == 0 || frame.Height == 0) {
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		if(_lastCaptureMemoryStatsFrame == 0 ||
			frame.FrameNumber >= _lastCaptureMemoryStatsFrame + 600) {
			const SnesVoxelCaptureMemoryStats captureMemory =
				snes->GetPpu()->GetVoxelCaptureMemoryStats();
			if(captureMemory.Complete || _lastCaptureMemoryStatsFrame == 0) {
				_lastCaptureMemoryStats = captureMemory;
			}
			_lastCaptureMemoryStatsFrame = frame.FrameNumber;
		}

		const SnesVoxelFrameCopyResult captureResult =
			snes->GetPpu()->TryCopyVoxelRendererFrameDetailed(
				frame.FrameNumber,
				_captureSnapshot
			);
		if(captureResult != SnesVoxelFrameCopyResult::Success) {
			RecordRuntimeCaptureDrop(frame.FrameNumber);
			_captureDropCount++;
			if(captureResult == SnesVoxelFrameCopyResult::SlotBusy) {
				_captureBusyDropCount++;
			} else {
				_captureMissingDropCount++;
			}
			if(_captureDropCount == 1 || _captureDropCount % 120 == 0) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer capture miss: rendererFrame=" +
					std::to_string(frame.FrameNumber) +
					", reason=" +
					(captureResult == SnesVoxelFrameCopyResult::SlotBusy
						? "slot-busy"
						: "not-found-or-overwritten") +
					", total=" + std::to_string(_captureDropCount) +
					", busy=" + std::to_string(_captureBusyDropCount) +
					", missing=" + std::to_string(_captureMissingDropCount) +
					", lastSuccess=" +
					std::to_string(_lastSuccessfulCaptureFrame) +
					"; presenting exact 2D fallback without stale OBJ."
				);
			}
			return fallback2dWithBuildCache();
		}
		const SnesVoxelFrame& capture = _captureSnapshot;
		_lastSuccessfulCaptureFrame = capture.FrameNumber;
		captureFrameNumber = capture.FrameNumber;
		RecordRuntimeFrame(RuntimeStage::CaptureReady, capture.FrameNumber, frame.FrameNumber);

		// Capture the immutable configuration and its category revisions in one
		// mutex-protected snapshot. Geometry/material transactions remain guarded
		// through publication, while live camera and lighting changes can safely be
		// applied after geometry generation without creating an empty frame.
		const ProfileFrameSnapshot profileSnapshot =
			GetProfileFrameSnapshot();
		const ProfileRevisionSnapshot profileRevisions =
			profileSnapshot.Revisions;
		const bool profileGeometryChanged =
			_profileGeometryRevision != profileRevisions.Geometry;
		const bool profileMaterialChanged =
			_profileMaterialRevision != profileRevisions.Material;
		std::shared_ptr<const ProfileConfiguration> profileConfiguration =
			profileSnapshot.Configuration;
		if(!profileConfiguration || !profileConfiguration->Configured) {
			ResetRuntimeProfileStatus();
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		auto applyVisualConfiguration = [
			&camera,
			&lighting,
			&antiAliasingSamples,
			&supersampling,
			&pathTracing,
			&visualEffects,
			&pathQuality,
			&pathLook,
			&worldAtmosphere,
			&visibilityOrdering,
			&layerOffsets,
			&advancedLighting,
			&volumetricLighting
		](const std::shared_ptr<const ProfileConfiguration>& configuration) {
			camera = configuration->Configured
				? configuration->GlobalCamera
				: Camera {};
			lighting = configuration->Configured
				? configuration->GlobalLighting
				: Lighting {};
			antiAliasingSamples = configuration->Configured
				? configuration->AntiAliasingSamples
				: 1;
			supersampling = configuration->Configured
				? configuration->Supersampling
				: SupersamplingSettings {};
			pathTracing = configuration->Configured
				? configuration->VoxelPathTracing
				: PathTracing {};
			visualEffects = configuration->Configured
				? configuration->VisualEffectsState
				: VisualEffects {};
			pathQuality = configuration->Configured
				? configuration->PathQuality
				: PathQualitySettings {};
			pathLook = configuration->Configured
				? configuration->PathLook
				: PathLookSettings {};
			worldAtmosphere = configuration->Configured
				? configuration->WorldAtmosphere
				: WorldAtmosphereSettings {};
			visibilityOrdering = configuration->Configured
				? configuration->VisibilityOrdering
				: VisibilityOrderingSettings {};
			layerOffsets = configuration->Configured
				? configuration->LayerOffsets
				: LayerOffsetsSettings {};
			advancedLighting = configuration->Configured
				? configuration->AdvancedLighting
				: AdvancedLightingSettings {};
			volumetricLighting = configuration->Configured
				? configuration->VolumetricLighting
				: VolumetricLightingSettings {};
			// Schema 19 exposes one photographic exposure control in EV. Keep the
			// legacy shader ABI as an effective linear gain so both Cuboids and Path
			// apply exposure once, before bloom and tone mapping.
			lighting.Exposure = std::exp2(pathLook.ExposureCompensationEv);
			visualEffects.GradingExposure = 0.0f;
			if(configuration->HasLiveCameraOverride) {
				camera = configuration->LiveCameraOverride;
			}
			if(configuration->HasLiveLightingOverride) {
				lighting = configuration->LiveLightingOverride;
			}
		};
		applyVisualConfiguration(profileConfiguration);
		runtimeMode = profileConfiguration->RuntimeMode;
		if(profileGeometryChanged || profileMaterialChanged) {
			_bgTileAssetCache.clear();
			_objAssetCache.clear();
		}
		_profileGeometryRevision = profileRevisions.Geometry;
		_profileMaterialRevision = profileRevisions.Material;
		_profileLightingRevision = profileRevisions.Lighting;
		// Keep the complete-frame hash only as an inspector diagnostic. It never
		// selects geometry, depth, or camera state.
		RecordRuntimeScene(capture.SceneSignature, UINT32_MAX, camera);

		// Renderer::UpdateFrame receives the post-filter frame. The inspector sees
		// the native 256-wide PPU capture, so fixed-resolution and scale filters can
		// legitimately make these dimensions differ. Keep matching in PPU space and
		// map generated cuboids into the converted frame's pixel space.
		float outputScaleX = (float)frame.Width / SnesVoxelFrame::Width;
		float outputScaleY = (float)frame.Height / capture.Height;
		float geometryScale = std::min(outputScaleX, outputScaleY);
		if(outputScaleX <= 0.0f || outputScaleY <= 0.0f || geometryScale <= 0.0f) {
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		VideoConfig& videoConfig = emu->GetSettings()->GetVideoConfig();
		bool fullSceneSupported = capture.HasNoObjColors &&
			frame.Width == SnesVoxelFrame::Width && frame.Height == capture.Height &&
			videoConfig.VideoFilter == VideoFilterType::None &&
			videoConfig.ScreenRotation == 0 && videoConfig.ScanlineIntensity == 0;
		if(!fullSceneSupported) {
			RecordRuntimeFrame(RuntimeStage::CaptureReady, capture.FrameNumber, frame.FrameNumber);
			if(!_replacementUnsupportedLogged) {
				MessageManager::Log(
					"VoxelRenderer: full-scene voxel replacement requires the native 256-wide default SNES filter; "
					"keeping the original 2D frame for the current video mode."
				);
				_replacementUnsupportedLogged = true;
			}
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}

		VideoDecoder* videoDecoder = emu->GetVideoDecoder();
		if(videoDecoder == nullptr) {
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		// This is the revision of the lookup table that actually performs the
		// RGB555 conversion, not merely a snapshot of the requested settings.
		// Revision zero (or an odd internal revision hidden as zero) means that
		// the table is unavailable or currently being rebuilt.
		const uint64_t colorConversionRevision =
			videoDecoder->GetColorConversionRevision();
		if(colorConversionRevision == 0) {
			return fallback2dWithBuildCache();
		}

		// Publish the two immutable tables needed by the compact path. A failed
		// copy disables only the optional compact packet for this frame. Shadow
		// retains its legacy packet; Compact GPU mode selects exact 2D fallback.
		const bool compactProducerEnabled =
			CompactCuboidProducerEnabled();
		const bool compactGpuSubmission =
			CompactGpuSubmissionEnabled();
		// Shadow mode deliberately retains the complete legacy packet for exact
		// CPU comparison. The opt-in GPU path has already passed that gate and
		// must not rebuild 130k+ 80-byte heightmap-cell instances merely as a
		// fallback that is normally never drawn. A compact failure presents the
		// exact 2D frame instead.
		const bool buildLegacyInstances = !compactGpuSubmission;
		if(!buildLegacyInstances) {
			instances.clear();
		}
		if(compactProducerEnabled) {
			compactAssets = GetGpuTileAssetRegistrySnapshot();
		}
		if(compactProducerEnabled && (_compactColorLookup == nullptr ||
			_compactColorLookup->Revision != colorConversionRevision)) {
			try {
				auto candidate =
					std::make_shared<GpuTileColorLookupSnapshot>();
				uint64_t copiedRevision = 0;
				if(videoDecoder->TryCopyColorLookupTable(
					candidate->Argb.data(),
					GpuTileColorLookupCount,
					copiedRevision
				) && copiedRevision == colorConversionRevision) {
					candidate->Revision = copiedRevision;
					_compactColorLookup = std::move(candidate);
				}
			} catch(const std::bad_alloc&) {
				// Optional compact publication remains disabled for this frame.
			}
		}
		if(compactProducerEnabled) compactColors = _compactColorLookup;
		bool compactInputEnabled =
			compactProducerEnabled && compactAssets != nullptr &&
			compactColors != nullptr &&
			compactAssets->TableGeneration != 0 &&
			compactAssets->RegistryContentRevision != 0 &&
			compactAssets->LayoutVersion == GpuTileAssetLayoutVersion &&
			compactColors->Revision == colorConversionRevision &&
			compactAssets->DefaultAssetIndex <
				compactAssets->Headers.size();
		if(compactProducerEnabled && !compactInputEnabled) {
			RejectFallbackInDevelopment(
				runtimeMode,
				"compact mesh input publication is unavailable"
			);
		}

		auto findCompactSource = [
			&compactAssets
		](uint64_t domain, uint64_t signature) -> const GpuTileSourceBinding* {
			if(compactAssets == nullptr || signature == 0) {
				return nullptr;
			}
			const GpuTileSourceKey key { domain, signature };
			const auto& bindings = compactAssets->SourceBindings;
			auto found = std::lower_bound(
				bindings.begin(),
				bindings.end(),
				key,
				[](const GpuTileSourceBinding& binding,
					const GpuTileSourceKey& wanted) {
					return binding.Source < wanted;
				}
			);
			return found != bindings.end() && found->Source == key
				? &*found
				: nullptr;
		};
		auto appendCompactCell = [
			&
		](
			GpuTileStreamKind stream,
			uint64_t signature,
			uint32_t surfaceGroup,
			int16_t screenX,
			int16_t screenY,
			uint8_t tileUv,
			uint16_t sourceColor,
			uint16_t paletteReference,
			uint8_t compositionPriority,
			uint8_t objPriority,
			uint32_t metadata,
			uint32_t debugBase,
			uint32_t density,
			const TileHinge& hinge,
			uint16_t canonicalPageBase = 0,
			uint8_t canonicalSourceStride = 8,
			uint32_t fallbackAssetIndex = 0,
			bool fallbackFlipX = false,
			bool fallbackFlipY = false,
			uint8_t fallbackOffsetX = 0,
			uint8_t fallbackOffsetY = 0
		) {
			if(!compactInputEnabled) {
				return;
			}
			const GpuTileSourceBinding* binding =
				findCompactSource(
					GpuTileSourceDomainBackground,
					signature
				);
			uint32_t assetIndex = binding != nullptr
				? binding->Asset.Index
				: compactAssets->DefaultAssetIndex;
			if(assetIndex >= compactAssets->Headers.size()) {
				// The assembler will never see a half-valid cell. Clearing the
				// complete input forces packet fallback at publication below.
				_compactCells.clear();
				compactInputEnabled = false;
				return;
			}
			GpuTileCellInput cell;
			cell.Stream = stream;
			cell.SourceIdentity = signature;
			cell.AssetIndex = assetIndex;
			cell.FallbackAssetIndex = fallbackAssetIndex;
			cell.SurfaceGroup = surfaceGroup;
			// Composition priority and OBJ priority are reference-frequency
			// attributes. Keeping them in the occurrence key would split one 8x8
			// into several records when a scanline register change crosses it.
			cell.OccurrenceMetadata =
				metadata & ~MetadataCompositionPriorityMask;
			if(stream == GpuTileStreamKind::Object) {
				cell.OccurrenceMetadata &= ~0x03U;
			}
			cell.DebugBase = debugBase;
			cell.RandomSeed = binding != nullptr
				? binding->OccurrenceTemplate.RandomSeed
				: (uint32_t)(signature ^ (signature >> 32));
			cell.ScreenX = screenX;
			cell.ScreenY = screenY;
			cell.CanonicalPageBase = canonicalPageBase;
			cell.CanonicalSourceStride = canonicalSourceStride;
			cell.SourceColorRgb555 = sourceColor;
			cell.PaletteReference = paletteReference;
			cell.TileUv = tileUv;
			cell.CompositionPriority = compositionPriority;
			cell.ObjPriority = objPriority;
			cell.Density = (uint8_t)density;
			cell.FallbackFlipX = fallbackFlipX;
			cell.FallbackFlipY = fallbackFlipY;
			cell.FallbackOffsetX = fallbackOffsetX;
			cell.FallbackOffsetY = fallbackOffsetY;
			cell.HingePivotY = hinge.PivotY;
			cell.HingePivotZ = hinge.PivotZ;
			cell.HingeSin = hinge.Sin;
			cell.HingeCos = hinge.Cos;
			cell.ModelBacked = binding != nullptr &&
				binding->OccurrenceTemplate.ModelAssetId != 0;
			_compactCells.push_back(cell);
		};

		const size_t backgroundPixelCount =
			(size_t)SnesVoxelFrame::Width *
				capture.Height;
		const bool useFullBgLayers =
			capture.HasFullBgLayers &&
			capture.FullBgLayers.size() ==
				(size_t)SnesVoxelFrame::BgLayerCount *
					SnesVoxelFrame::PixelCount;
		auto matchesCachedSurface = [
			backgroundPixelCount
		](const auto& cached, const auto* source) {
			return
				cached.size() == backgroundPixelCount &&
				std::memcmp(
					cached.data(),
					source,
					backgroundPixelCount * sizeof(*source)
				) == 0;
		};
		bool fullBgSourceChanged =
			_cachedUsesFullBgLayers !=
				useFullBgLayers;
		bool fullBgGeometryChanged =
			_cachedUsesFullBgLayers != useFullBgLayers;
		if(useFullBgLayers) {
			fullBgSourceChanged =
				fullBgSourceChanged ||
				!matchesCachedSurface(
					_cachedBackdropColors,
					capture.BackdropColors
				);
			for(uint8_t layer = 0;
				layer < SnesVoxelFrame::BgLayerCount;
				layer++) {
				fullBgSourceChanged =
					fullBgSourceChanged ||
					!matchesCachedSurface(
						_cachedFullBgLayers[layer],
						capture.GetFullBgLayer(layer)
					);
			}
			if(fullBgSourceChanged) {
				for(uint8_t layer = 0;
					layer < SnesVoxelFrame::BgLayerCount;
					layer++) {
					const SnesVoxelBgLayerPixel* currentLayer =
						capture.GetFullBgLayer(layer);
					const std::vector<SnesVoxelBgLayerPixel>& cachedLayer =
						_cachedFullBgLayers[layer];
					if(cachedLayer.size() != backgroundPixelCount) {
						fullBgGeometryChanged = true;
						break;
					}
					for(size_t pixel = 0;
						pixel < backgroundPixelCount;
						pixel++) {
						const SnesVoxelBgLayerPixel& current =
							currentLayer[pixel];
						const SnesVoxelBgLayerPixel& cached =
							cachedLayer[pixel];
						if(current.TileSignature != cached.TileSignature ||
							current.Uv != cached.Uv ||
							current.CompositionPriority !=
								cached.CompositionPriority) {
							fullBgGeometryChanged = true;
							break;
						}
					}
					if(fullBgGeometryChanged) {
						break;
					}
				}
			}
		}
		const bool backgroundSourceChanged =
			!matchesCachedSurface(
				_cachedBgSourceColors,
				capture.BgPresentationColors
			) ||
			!matchesCachedSurface(
				_cachedBgCompositionPriorities,
				capture.BgCompositionPriorities
			) ||
			!matchesCachedSurface(
				_cachedBgLayerIndexes,
				capture.BgLayerIndexes
			) ||
			!matchesCachedSurface(
				_cachedBgTileSignatures,
				capture.BgTileSignatures
			) ||
			!matchesCachedSurface(
				_cachedBgTileUv,
				capture.BgTileUv
			) ||
			fullBgSourceChanged;
		const bool backgroundGeometryProfileChanged =
			_cachedBgGeometryProfileRevision != profileRevisions.Geometry;
		const bool backgroundMaterialProfileChanged =
			_cachedBgMaterialProfileRevision != profileRevisions.Material;
		const bool colorConversionChanged =
			_cachedColorConversionRevision !=
				colorConversionRevision;
		const bool backgroundStateSizeChanged =
			_backgroundState.size() != backgroundPixelCount;
		const bool backgroundContentChanged =
			backgroundSourceChanged ||
			backgroundGeometryProfileChanged ||
			backgroundMaterialProfileChanged ||
			colorConversionChanged ||
			backgroundStateSizeChanged;
		if(backgroundContentChanged) {
			_backgroundContentRevision++;
			if(_backgroundContentRevision == 0) {
				_backgroundContentRevision = 1;
			}
		}
		bool backgroundGeometryChanged =
			backgroundStateSizeChanged ||
			backgroundGeometryProfileChanged ||
			(useFullBgLayers &&
				fullBgGeometryChanged);
		bool backgroundAttributesChanged =
			backgroundGeometryChanged ||
			(useFullBgLayers &&
				(backgroundSourceChanged || colorConversionChanged ||
					backgroundMaterialProfileChanged));
		if(backgroundStateSizeChanged) {
			_backgroundState.assign(
				backgroundPixelCount,
				BackgroundGenerationState {}
			);
		}
		const bool legacyDestinationHasCurrentBackground =
			!backgroundSourceChanged &&
			!backgroundGeometryProfileChanged &&
			!backgroundMaterialProfileChanged &&
			!colorConversionChanged &&
			!backgroundStateSizeChanged &&
			destinationGeneratedInfo.BackgroundInstanceCount ==
				_cachedBackgroundInstanceCount &&
			destinationGeneratedInfo.BackgroundGeometryRevision ==
				_backgroundGeometryRevision &&
			destinationGeneratedInfo.BackgroundAttributeRevision ==
				_backgroundAttributeRevision &&
			destinationGeneratedInfo.BackgroundContentRevision ==
				_backgroundContentRevision &&
			instances.size() >=
				_cachedBackgroundInstanceCount;
		const bool compactDestinationHasCurrentBackground =
			compactGpuSubmission && compactInputEnabled &&
			!backgroundSourceChanged &&
			!backgroundGeometryProfileChanged &&
			!backgroundMaterialProfileChanged &&
			!colorConversionChanged &&
			!backgroundStateSizeChanged &&
			_cachedCompactBackground != nullptr &&
			_cachedCompactBackgroundTopologyRevision ==
				_backgroundGeometryRevision &&
			compactAssets != nullptr &&
			_cachedCompactAssetTableGeneration ==
				compactAssets->TableGeneration;
		const bool destinationHasCurrentBackground =
			buildLegacyInstances
				? legacyDestinationHasCurrentBackground
				: compactDestinationHasCurrentBackground;
		for(std::vector<uint32_t>& pixels : _visibleObjPixels) {
			pixels.clear();
		}
		for(uint32_t visibleIndex = 0;
			visibleIndex < capture.VisibleObjPixelCount;
			visibleIndex++) {
			const uint32_t pixelOffset =
				capture.VisibleObjPixelOffsets[visibleIndex];
			if(pixelOffset >= backgroundPixelCount) {
				continue;
			}
			const SnesVoxelObjPixel& objPixel =
				capture.ObjPixels[pixelOffset];
			if(objPixel.IsOpaque() &&
				objPixel.OamIndex < _visibleObjPixels.size()) {
				_visibleObjPixels[objPixel.OamIndex].
					push_back(pixelOffset);
			}
		}
		// Reserve from the actual opaque source population. The resolved surface
		// always contributes one backdrop/winner voxel per pixel; full BG capture
		// adds only opaque layer pixels. OBJ motion storage follows the visible
		// opaque index lists instead of an arbitrary fixed allowance.
		size_t reserveBackgroundCount = backgroundPixelCount;
		if(useFullBgLayers && !destinationHasCurrentBackground) {
			reserveBackgroundCount = backgroundPixelCount;
			for(uint8_t layer = 0;
				layer < SnesVoxelFrame::BgLayerCount;
				layer++) {
				const SnesVoxelBgLayerPixel* pixels =
					capture.GetFullBgLayer(layer);
				for(size_t pixel = 0;
					pixel < backgroundPixelCount;
					pixel++) {
					reserveBackgroundCount +=
						pixels[pixel].IsOpaque() ? 1U : 0U;
				}
			}
		}
		reserveBackgroundCount = std::max(
			reserveBackgroundCount,
			(size_t)_cachedBackgroundInstanceCount
		);
		size_t visibleObjPixelCount = 0;
		for(const std::vector<uint32_t>& pixels : _visibleObjPixels) {
			visibleObjPixelCount += pixels.size();
		}
		if(compactInputEnabled) {
			// Reserve from the capture's real opaque population. The old fixed
			// six-surface maximum retained ~29 MiB even in much smaller scenes.
			// A cached BG contributes no staging cells on ordinary OBJ frames.
			const size_t backgroundCellCount =
				destinationHasCurrentBackground
					? 0
					: reserveBackgroundCount;
			_compactCells.reserve(
				backgroundCellCount + visibleObjPixelCount + 64
			);
		}
		if(buildLegacyInstances) {
			instances.reserve(
				reserveBackgroundCount + visibleObjPixelCount + 64
			);
		}
		modelSlices.clear();
		if(buildLegacyInstances && instances.size() <
			_cachedBackgroundInstanceCount) {
			instances.resize(
				_cachedBackgroundInstanceCount
			);
		}
		size_t generatedInstanceCount =
			buildLegacyInstances && destinationHasCurrentBackground
				? _cachedBackgroundInstanceCount
				: 0;
		if(!destinationHasCurrentBackground) {
			_backgroundSourceColors.resize(
				backgroundPixelCount
			);
			for(size_t pixelOffset = 0;
				pixelOffset < backgroundPixelCount;
				pixelOffset++) {
				_backgroundSourceColors[pixelOffset] =
					useFullBgLayers
						? (
							capture.BgLayerIndexes[
								pixelOffset
							] ==
								MetadataUnknownBackgroundLayer
								? capture.BgPresentationColors[
									pixelOffset
								]
								: capture.BackdropColors[
									pixelOffset
								]
						)
						: capture.BgPresentationColors[
							pixelOffset
						];
			}
			if(buildLegacyInstances) {
				_backgroundColors.resize(backgroundPixelCount);
				if(!videoDecoder->TryConvertPixels(
					_backgroundSourceColors.data(),
					_backgroundColors.data(),
					(uint32_t)backgroundPixelCount
				)) {
					return discardGeneratedFrame(
						FrameBuildDisposition::Clear
					);
				}
			} else {
				_backgroundColors.clear();
			}
			auto getBgTileAssets =
				[this, &profileConfiguration](
					uint64_t tileSignature
				) -> const CachedBgTileAssets* {
					if(tileSignature == 0) {
						return nullptr;
					}
					auto assets =
						_bgTileAssetCache.find(
							tileSignature
						);
					if(assets ==
						_bgTileAssetCache.end()) {
						CachedBgTileAssets loaded;
						const ProfileTileDefaults& defaults =
							profileConfiguration->TileDefaults;
						loaded.Depths.fill(defaults.Depth);
						loaded.Materials.fill(defaults.PackedMaterial);
						loaded.FaceMasks.fill(0);
						loaded.OffsetX = defaults.OffsetX;
						loaded.OffsetY = defaults.OffsetY;
						loaded.OffsetZ = defaults.OffsetZ;
						loaded.HasPivot = defaults.Transform.HasPivot;
						loaded.PivotX = defaults.Transform.PivotX;
						loaded.PivotY = defaults.Transform.PivotY;
						loaded.PivotRotation = defaults.Transform.Rotation;
						loaded.Displace = defaults.Transform.Displace;
						loaded.Weight = defaults.Transform.Weight;
						loaded.DepthMultiplier = defaults.Transform.DepthMultiplier;
						loaded.SoftEdges = defaults.Transform.SoftEdges;
						loaded.Density = defaults.Transform.Density;
						loaded.Randomness = defaults.Transform.Randomness;
						std::shared_ptr<
							const ProfileBackgroundBumpMap
						> bumpMap;
						std::shared_ptr<
							const ProfileMaterialMap
						> materialMap;
						std::shared_ptr<
							const ProfileTileTransform
						> transform;
						GetBgTileAssets(
							tileSignature,
							bumpMap,
							materialMap,
							transform
						);
						std::shared_ptr<const ProfileFaceMaskMap>
							faceMasks = CompiledSurfacesEnabled
								? GetBgTileFaceMasks(tileSignature)
								: nullptr;
						loaded.Model = GetBgTileModel(tileSignature);
						if(bumpMap != nullptr &&
							bumpMap->Depths.size() ==
								64) {
							std::copy(
								bumpMap->Depths.begin(),
								bumpMap->Depths.end(),
								loaded.Depths.begin()
							);
							loaded.HasBumpMap = true;
						}
						if(materialMap != nullptr &&
							materialMap->
								PackedValues.size() ==
								64) {
							std::copy(
								materialMap->
									PackedValues.begin(),
								materialMap->
									PackedValues.end(),
								loaded.Materials.begin()
							);
							loaded.HasMaterialMap = true;
						}
						if(faceMasks != nullptr &&
							faceMasks->Masks.size() == 64) {
							std::copy(
								faceMasks->Masks.begin(),
								faceMasks->Masks.end(),
								loaded.FaceMasks.begin()
							);
							loaded.HasFaceMasks = true;
						}
						if(transform != nullptr) {
							loaded.HasPivot =
								transform->HasPivot;
							loaded.PivotX = transform->PivotX;
							loaded.PivotY = transform->PivotY;
							loaded.PivotRotation =
								transform->Rotation;
							loaded.Displace = transform->Displace;
							loaded.Weight = transform->Weight;
							loaded.DepthMultiplier = transform->DepthMultiplier;
							loaded.SoftEdges = transform->SoftEdges;
							loaded.Density = transform->Density;
							loaded.Randomness = transform->Randomness;
						}
						assets =
							_bgTileAssetCache.emplace(
								tileSignature,
								std::move(loaded)
							).first;
					}
					return &assets->second;
				};
			uint64_t activeBgTileSignature = UINT64_MAX;
			const CachedBgTileAssets* activeBgTileAssets = nullptr;
			for(uint16_t y = 0; y < capture.Height; y++) {
				for(uint16_t x = 0; x < SnesVoxelFrame::Width; x++) {
					const uint32_t pixelOffset =
						(uint32_t)y * SnesVoxelFrame::Width + x;
					const uint32_t packedColor = buildLegacyInstances
						? _backgroundColors[pixelOffset]
						: (uint32_t)_backgroundSourceColors[pixelOffset];

				const ProfileTileDefaults& tileDefaults =
					profileConfiguration->TileDefaults;
				float depth = tileDefaults.Depth;
				float displace = tileDefaults.Transform.Displace;
				float weight = tileDefaults.Transform.Weight;
				float depthMultiplier =
					tileDefaults.Transform.DepthMultiplier;
				float offsetX = tileDefaults.OffsetX;
				float offsetY = tileDefaults.OffsetY;
				float offsetZ = tileDefaults.OffsetZ;
				uint32_t density = tileDefaults.Transform.Density;
				float randomness = tileDefaults.Transform.Randomness;
				uint32_t packedMaterial = tileDefaults.PackedMaterial;
				uint8_t faceMask = 0;
				uint64_t bgTileSignature =
					useFullBgLayers
						? 0
						: capture.BgTileSignatures[
							pixelOffset
						];
				const uint8_t tileUv =
					useFullBgLayers
						// The capture's synthetic backdrop has no VRAM tile UV.
						// Give it a deterministic screen-space 8x8 topology so
						// Sixty-four pixels share one compact block occurrence
						// neighbors remain equivalent to the legacy pixel lookup.
						? GpuTileScreenSpaceUv(x, y)
						: capture.BgTileUv[pixelOffset];
				if(bgTileSignature != activeBgTileSignature) {
					activeBgTileSignature = bgTileSignature;
					activeBgTileAssets = nullptr;
					if(bgTileSignature != 0) {
						auto assets =
							_bgTileAssetCache.find(
								bgTileSignature
							);
						if(assets == _bgTileAssetCache.end()) {
							CachedBgTileAssets loaded;
							const ProfileTileDefaults& defaults =
								profileConfiguration->TileDefaults;
							loaded.Depths.fill(defaults.Depth);
							loaded.Materials.fill(defaults.PackedMaterial);
							loaded.FaceMasks.fill(0);
							loaded.OffsetX = defaults.OffsetX;
							loaded.OffsetY = defaults.OffsetY;
							loaded.OffsetZ = defaults.OffsetZ;
							loaded.HasPivot = defaults.Transform.HasPivot;
							loaded.PivotX = defaults.Transform.PivotX;
							loaded.PivotY = defaults.Transform.PivotY;
							loaded.PivotRotation = defaults.Transform.Rotation;
							loaded.Displace = defaults.Transform.Displace;
							loaded.Weight = defaults.Transform.Weight;
							loaded.DepthMultiplier = defaults.Transform.DepthMultiplier;
							loaded.SoftEdges = defaults.Transform.SoftEdges;
							loaded.Density = defaults.Transform.Density;
							loaded.Randomness = defaults.Transform.Randomness;
							std::shared_ptr<
								const ProfileBackgroundBumpMap
							> bumpMap;
							std::shared_ptr<
								const ProfileMaterialMap
							> materialMap;
							std::shared_ptr<
								const ProfileTileTransform
							> transform;
							GetBgTileAssets(
								bgTileSignature,
								bumpMap,
								materialMap,
								transform
							);
							std::shared_ptr<const ProfileFaceMaskMap>
								faceMasks = CompiledSurfacesEnabled
									? GetBgTileFaceMasks(bgTileSignature)
									: nullptr;
							loaded.Model = GetBgTileModel(bgTileSignature);
							if(bumpMap != nullptr &&
								bumpMap->Depths.size() == 64) {
								std::copy(
									bumpMap->Depths.begin(),
									bumpMap->Depths.end(),
									loaded.Depths.begin()
								);
								loaded.HasBumpMap = true;
							}
							if(materialMap != nullptr &&
								materialMap->PackedValues.size() ==
									64) {
								std::copy(
									materialMap->
										PackedValues.begin(),
									materialMap->
										PackedValues.end(),
									loaded.Materials.begin()
								);
								loaded.HasMaterialMap = true;
							}
							if(faceMasks != nullptr &&
								faceMasks->Masks.size() == 64) {
								std::copy(
									faceMasks->Masks.begin(),
									faceMasks->Masks.end(),
									loaded.FaceMasks.begin()
								);
								loaded.HasFaceMasks = true;
							}
							if(transform != nullptr) {
								loaded.HasPivot =
									transform->HasPivot;
								loaded.PivotX = transform->PivotX;
								loaded.PivotY = transform->PivotY;
								loaded.PivotRotation =
									transform->Rotation;
								loaded.Displace = transform->Displace;
								loaded.Weight = transform->Weight;
								loaded.DepthMultiplier = transform->DepthMultiplier;
								loaded.SoftEdges = transform->SoftEdges;
								loaded.Density = transform->Density;
								loaded.Randomness = transform->Randomness;
							}
							assets = _bgTileAssetCache.emplace(
								bgTileSignature,
								std::move(loaded)
							).first;
						}
						activeBgTileAssets = &assets->second;
					}
				}
				if(bgTileSignature != 0) {
					uint8_t sampleX = tileUv & 0x07;
					uint8_t sampleY =
						(tileUv >> 4) & 0x07;
					if(activeBgTileAssets != nullptr &&
						sampleX < 8 && sampleY < 8) {
						size_t sampleIndex = (size_t)sampleY * 8 + sampleX;
						depth =
							activeBgTileAssets->
								Depths[sampleIndex];
						packedMaterial =
							activeBgTileAssets->
								Materials[sampleIndex];
						if(activeBgTileAssets->HasFaceMasks) {
							faceMask = activeBgTileAssets->
								FaceMasks[sampleIndex];
						}
						displace =
							activeBgTileAssets->Displace;
						weight =
							activeBgTileAssets->Weight;
						depthMultiplier =
							activeBgTileAssets->DepthMultiplier;
						offsetX = activeBgTileAssets->OffsetX;
						offsetY = activeBgTileAssets->OffsetY;
						offsetZ = activeBgTileAssets->OffsetZ;
						density = activeBgTileAssets->Density;
						randomness = activeBgTileAssets->Randomness;
					}
				}
				if(activeBgTileAssets != nullptr &&
					activeBgTileAssets->Model != nullptr) {
					// The clipped mesh is the visual replacement for this tile. Keeping
					// its cuboids would hide or intersect the imported surface.
					continue;
				}
				const float baseFinalDepth =
					(depth * depthMultiplier + weight) * geometryScale;
				const uint8_t compiledFaceMask =
					CompiledSurfacesEnabled && density == 1 &&
						randomness == 0.0f
						? TransformCompiledFaceMask(
							faceMask,
							(tileUv & 0x08) != 0,
							(tileUv & 0x80) != 0
						)
						: 0;
				const float finalDisplace =
					(displace + offsetZ) * geometryScale;
				const float basePositionZ =
					finalDisplace + baseFinalDepth * 0.5f;
				const TileHinge tileHinge =
					activeBgTileAssets != nullptr
						? BuildTileHinge(
							tileUv,
							activeBgTileAssets->
								HasPivot,
							activeBgTileAssets->
								PivotY,
							activeBgTileAssets->
								PivotRotation,
							finalDisplace,
							(y + 0.5f) *
								outputScaleY,
							outputScaleY
						)
						: TileHinge {};
				const uint32_t finalPackedColor = buildLegacyInstances
					? packedColor | 0xFF000000U
					: packedColor;
				const bool pixelSoftEdges = activeBgTileAssets != nullptr
					? activeBgTileAssets->SoftEdges
					: tileDefaults.Transform.SoftEdges;
				const uint32_t finalMetadata =
					MetadataBackgroundFlag |
					MetadataTileEdgeModeValidFlag |
					(pixelSoftEdges ? MetadataTileSoftEdgesFlag : 0) |
					EncodeBackgroundLayer(
						useFullBgLayers
							? MetadataBackdropLayer
							: capture.BgLayerIndexes[
								pixelOffset
							]
					) |
					EncodeCompositionPriority(
						useFullBgLayers
							? 0
							: capture.
								BgCompositionPriorities[
									pixelOffset
								]
					);
				BackgroundGenerationState& backgroundState =
					_backgroundState[pixelOffset];
			// Geometry revision: fields that change the generated AABB or its
			// hinge/topology. Captured priority/layer and palette remain
			// attribute-only diagnostics/material data; visibility is geometric.
			const bool pixelGeometryChanged =
					!backgroundState.Initialized ||
					backgroundState.Depth != baseFinalDepth ||
					backgroundState.PositionZ != basePositionZ ||
					backgroundState.TileSignature != bgTileSignature ||
					backgroundState.TileUv != tileUv ||
					backgroundState.Density != density ||
					backgroundState.Randomness != randomness ||
					backgroundState.FaceMask != compiledFaceMask ||
					backgroundState.HingePivotY !=
						tileHinge.PivotY ||
					backgroundState.HingeSin !=
						tileHinge.Sin ||
					backgroundState.HingeCos !=
						tileHinge.Cos ||
					DecodeBackgroundLayer(
						backgroundState.Metadata
					) != DecodeBackgroundLayer(
						finalMetadata
					);
				const bool pixelAttributesChanged =
					!backgroundState.Initialized ||
					backgroundState.PackedColor !=
						finalPackedColor ||
					backgroundState.Metadata !=
						finalMetadata ||
					backgroundState.PackedMaterial !=
						packedMaterial;
				if(pixelGeometryChanged) {
					backgroundGeometryChanged = true;
					// Position/SizeZ and the generated cuboid bounds share the same
					// revision when authored depth changes.
					backgroundAttributesChanged = true;
					backgroundState.Depth = baseFinalDepth;
					backgroundState.PositionZ = basePositionZ;
					backgroundState.TileSignature = bgTileSignature;
					backgroundState.TileUv = tileUv;
					backgroundState.Density = (uint8_t)density;
					backgroundState.Randomness = randomness;
					backgroundState.FaceMask = compiledFaceMask;
					backgroundState.HingePivotY =
						tileHinge.PivotY;
					backgroundState.HingeSin =
						tileHinge.Sin;
					backgroundState.HingeCos =
						tileHinge.Cos;
				}
				if(pixelAttributesChanged) {
					backgroundAttributesChanged = true;
					backgroundState.PackedColor =
						finalPackedColor;
					backgroundState.Metadata =
						finalMetadata;
					backgroundState.PackedMaterial =
						packedMaterial;
				}
				if(!backgroundState.Initialized) {
					backgroundState.Initialized = true;
				}

				const uint8_t compactBackgroundLayer =
					useFullBgLayers
						? MetadataBackdropLayer
						: capture.BgLayerIndexes[pixelOffset];
				const uint32_t canonicalX = tileUv & 0x07U;
				const uint32_t canonicalY = (tileUv >> 4) & 0x07U;
				const uint32_t displayedX = (tileUv & 0x08U) != 0
					? 7U - canonicalX
					: canonicalX;
				const uint32_t displayedY = (tileUv & 0x80U) != 0
					? 7U - canonicalY
					: canonicalY;
				const int16_t tileOriginX =
					(int16_t)((int32_t)x - (int32_t)displayedX);
				const int16_t tileOriginY =
					(int16_t)((int32_t)y - (int32_t)displayedY);
				const uint32_t backgroundDebugIdBase =
					ComputeTileOccurrenceDebugBase(
						bgTileSignature,
						compactBackgroundLayer,
						(uint16_t)tileOriginX,
						(uint16_t)tileOriginY
					);
				appendCompactCell(
					GpuTileStreamKind::Background,
					bgTileSignature,
					compactBackgroundLayer,
					(int16_t)x,
					(int16_t)y,
					tileUv,
					_backgroundSourceColors[pixelOffset],
					GpuTilePaletteUnavailable,
					useFullBgLayers
						? 0
						: capture.BgCompositionPriorities[
							pixelOffset
						],
					0,
					finalMetadata,
					backgroundDebugIdBase,
					density,
					tileHinge
				);
				if(buildLegacyInstances) {
					const float subSizeX = outputScaleX / (float)density;
					const float subSizeY = outputScaleY / (float)density;
					for(uint32_t subY = 0; subY < density; subY++) {
						for(uint32_t subX = 0; subX < density; subX++) {
						const uint32_t subIndex = subY * density + subX;
						const float randomHeight = randomness * geometryScale *
							ComputeDeterministicRandomHeight(
								bgTileSignature, tileUv, density, subIndex
							);
						const float voxelDepth = baseFinalDepth + randomHeight;
						GpuVoxelInstance instance;
						instance.Position[0] =
							(x + offsetX + ((float)subX + 0.5f) / density) * outputScaleX;
						instance.Position[1] =
							(y + offsetY + ((float)subY + 0.5f) / density) * outputScaleY;
						instance.Position[2] = finalDisplace + voxelDepth * 0.5f;
						instance.SizeX = subSizeX;
						instance.SizeY = subSizeY;
						instance.SizeZ = voxelDepth;
						instance.PaletteReference = 0xFFFFFFFFU;
						instance.PackedColor = finalPackedColor;
						instance.Metadata = finalMetadata |
							(density > 1 ? MetadataDensitySubvoxelFlag : 0);
						instance.DebugId = ComputeGpuTileDebugId(
							backgroundDebugIdBase,
							ComputeTileCanonicalCell(tileUv),
							density,
							subIndex,
							instance.Metadata
						);
						instance.PackedMaterial = packedMaterial;
						instance.MaterialId = compiledFaceMask |
							((subIndex & 0xFFU) << 8) |
							((density & 0x0FU) << 16);
						ApplyTileHinge(instance, tileHinge);
						if(generatedInstanceCount < instances.size()) {
							instances[generatedInstanceCount] = instance;
						} else {
							instances.push_back(instance);
						}
							generatedInstanceCount++;
						}
					}
				}
			}
		}
			if(useFullBgLayers) {
				const size_t fullBgPixelCount =
					backgroundPixelCount *
					SnesVoxelFrame::BgLayerCount;
				_fullBgSourceColors.resize(
					fullBgPixelCount
				);
				for(uint8_t layer = 0;
					layer <
						SnesVoxelFrame::BgLayerCount;
					layer++) {
					for(size_t pixelOffset = 0;
						pixelOffset <
							backgroundPixelCount;
						pixelOffset++) {
						const SnesVoxelBgLayerPixel&
							pixel =
								capture.GetFullBgLayer(
									layer
								)[pixelOffset];
						const bool isResolvedWinner =
							capture.BgLayerIndexes[
								pixelOffset
							] == layer &&
							capture.BgTileSignatures[
								pixelOffset
							] ==
								pixel.TileSignature &&
							capture.BgTileUv[
								pixelOffset
							] == pixel.Uv;
						_fullBgSourceColors[
							(size_t)layer *
								backgroundPixelCount +
							pixelOffset
						] =
							isResolvedWinner
								? capture.BgPresentationColors[
									pixelOffset
								]
								: pixel.Color;
					}
				}
				if(buildLegacyInstances) {
					_fullBgColors.resize(fullBgPixelCount);
					if(!videoDecoder->TryConvertPixels(
						_fullBgSourceColors.data(),
						_fullBgColors.data(),
						(uint32_t)fullBgPixelCount
					)) {
						return discardGeneratedFrame(
							FrameBuildDisposition::Clear
						);
					}
				} else {
					_fullBgColors.clear();
				}
				for(uint8_t layer = 0;
					layer <
						SnesVoxelFrame::BgLayerCount;
					layer++) {
					for(uint16_t y = 0;
						y < capture.Height;
						y++) {
						for(uint16_t x = 0;
							x <
								SnesVoxelFrame::Width;
							x++) {
							const uint32_t
								pixelOffset =
									(uint32_t)y *
										SnesVoxelFrame::
											Width +
									x;
							const
								SnesVoxelBgLayerPixel&
								pixel =
									capture.GetFullBgLayer(
										layer
									)[pixelOffset];
							if(!pixel.IsOpaque()) {
								continue;
							}
							const CachedBgTileAssets*
								assets =
									getBgTileAssets(
										pixel.
											TileSignature
									);
							if(assets != nullptr && assets->Model != nullptr) {
								continue;
							}
							float depth = 1.0f;
							float displace = 0.0f;
							float weight = 0.0f;
							float depthMultiplier = 1.0f;
							float offsetX = 0.0f;
							float offsetY = 0.0f;
							float offsetZ = 0.0f;
							uint32_t density = 1;
							float randomness = 0.0f;
							uint32_t packedMaterial =
								0x00BF0000U;
							uint8_t faceMask = 0;
							const uint8_t sampleX =
								pixel.Uv & 0x07;
							const uint8_t sampleY =
								(pixel.Uv >> 4) &
									0x07;
							if(assets != nullptr) {
								const size_t
									sampleIndex =
										(size_t)sampleY *
											8 +
										sampleX;
								depth =
									assets->Depths[
										sampleIndex
									];
								packedMaterial =
									assets->Materials[
										sampleIndex
									];
								if(assets->HasFaceMasks) {
									faceMask = assets->FaceMasks[
										sampleIndex
									];
								}
								displace = assets->Displace;
								weight = assets->Weight;
								depthMultiplier = assets->DepthMultiplier;
								offsetX = assets->OffsetX;
								offsetY = assets->OffsetY;
								offsetZ = assets->OffsetZ;
								density = assets->Density;
								randomness = assets->Randomness;
							}
							const float baseFinalDepth =
								(depth * depthMultiplier + weight) *
									geometryScale;
							const uint8_t compiledFaceMask =
								CompiledSurfacesEnabled && density == 1 &&
									randomness == 0.0f
									? TransformCompiledFaceMask(
										faceMask,
										(pixel.Uv & 0x08) != 0,
										(pixel.Uv & 0x80) != 0
									)
									: 0;
							const float finalDisplace =
								(displace + offsetZ) * geometryScale;
							const TileHinge tileHinge =
								assets != nullptr
									? BuildTileHinge(
										pixel.Uv,
										assets->
											HasPivot,
										assets->
											PivotY,
										assets->
											PivotRotation,
										finalDisplace,
										(y + 0.5f) *
											outputScaleY,
										outputScaleY
									)
									: TileHinge {};
							const size_t fullBgColorOffset =
								(size_t)layer * backgroundPixelCount +
								pixelOffset;
							const uint32_t packedColor = buildLegacyInstances
								? _fullBgColors[fullBgColorOffset] |
									0xFF000000U
								: (uint32_t)_fullBgSourceColors[
									fullBgColorOffset
								];
							const uint32_t metadata =
								MetadataBackgroundFlag |
								(assets != nullptr
									? MetadataTileEdgeModeValidFlag |
										(assets->SoftEdges
											? MetadataTileSoftEdgesFlag
											: 0)
									: 0) |
								EncodeBackgroundLayer(
									layer
								) |
								EncodeCompositionPriority(
									pixel.
										CompositionPriority
								);
							const uint32_t canonicalX = pixel.Uv & 0x07U;
							const uint32_t canonicalY =
								(pixel.Uv >> 4) & 0x07U;
							const uint32_t displayedX =
								(pixel.Uv & 0x08U) != 0
									? 7U - canonicalX
									: canonicalX;
							const uint32_t displayedY =
								(pixel.Uv & 0x80U) != 0
									? 7U - canonicalY
									: canonicalY;
							const int16_t tileOriginX = (int16_t)(
								(int32_t)x - (int32_t)displayedX
							);
							const int16_t tileOriginY = (int16_t)(
								(int32_t)y - (int32_t)displayedY
							);
							const uint32_t debugIdBase =
								ComputeTileOccurrenceDebugBase(
									pixel.TileSignature,
									layer,
									(uint16_t)tileOriginX,
									(uint16_t)tileOriginY
								);
							appendCompactCell(
								GpuTileStreamKind::Background,
								pixel.TileSignature,
								layer,
								(int16_t)x,
								(int16_t)y,
								pixel.Uv,
								_fullBgSourceColors[
									(size_t)layer *
										backgroundPixelCount +
									pixelOffset
								],
								GpuTilePaletteUnavailable,
								pixel.CompositionPriority,
								0,
								metadata,
								debugIdBase,
								density,
								tileHinge
							);
							if(buildLegacyInstances) {
								const float subSizeX = outputScaleX / (float)density;
								const float subSizeY = outputScaleY / (float)density;
								for(uint32_t subY = 0; subY < density; subY++) {
									for(uint32_t subX = 0; subX < density; subX++) {
									const uint32_t subIndex = subY * density + subX;
									const float randomHeight = randomness * geometryScale *
										ComputeDeterministicRandomHeight(
											pixel.TileSignature, pixel.Uv, density, subIndex
										);
									const float voxelDepth = baseFinalDepth + randomHeight;
									GpuVoxelInstance instance;
									instance.Position[0] =
										(x + offsetX + ((float)subX + 0.5f) / density) * outputScaleX;
									instance.Position[1] =
										(y + offsetY + ((float)subY + 0.5f) / density) * outputScaleY;
									instance.Position[2] = finalDisplace + voxelDepth * 0.5f;
									instance.SizeX = subSizeX;
									instance.SizeY = subSizeY;
									instance.SizeZ = voxelDepth;
									instance.PaletteReference = 0xFFFFFFFFU;
									instance.PackedColor = packedColor;
									instance.Metadata = metadata |
										(density > 1 ? MetadataDensitySubvoxelFlag : 0);
									instance.DebugId = ComputeGpuTileDebugId(
										debugIdBase,
										ComputeTileCanonicalCell(pixel.Uv),
										density,
										subIndex,
										instance.Metadata
									);
									instance.PackedMaterial = packedMaterial;
									instance.MaterialId = compiledFaceMask |
										((subIndex & 0xFFU) << 8) |
										((density & 0x0FU) << 16);
									ApplyTileHinge(instance, tileHinge);
									if(generatedInstanceCount < instances.size()) {
										instances[generatedInstanceCount] = instance;
									} else {
										instances.push_back(instance);
									}
										generatedInstanceCount++;
									}
								}
							}
						}
					}
				}
			}
			_cachedBackgroundInstanceCount =
				(uint32_t)generatedInstanceCount;
		}
		if(backgroundSourceChanged || backgroundGeometryProfileChanged ||
			backgroundMaterialProfileChanged ||
			colorConversionChanged) {
			_cachedBgSourceColors.assign(
				capture.BgPresentationColors,
				capture.BgPresentationColors + backgroundPixelCount
			);
			_cachedBgCompositionPriorities.assign(
				capture.BgCompositionPriorities,
				capture.BgCompositionPriorities +
					backgroundPixelCount
			);
			_cachedBgLayerIndexes.assign(
				capture.BgLayerIndexes,
				capture.BgLayerIndexes +
					backgroundPixelCount
			);
			_cachedBgTileSignatures.assign(
				capture.BgTileSignatures,
				capture.BgTileSignatures +
					backgroundPixelCount
			);
			_cachedBgTileUv.assign(
				capture.BgTileUv,
				capture.BgTileUv + backgroundPixelCount
			);
			_cachedUsesFullBgLayers =
				useFullBgLayers;
			if(useFullBgLayers) {
				_cachedBackdropColors.assign(
					capture.BackdropColors,
					capture.BackdropColors +
						backgroundPixelCount
				);
				for(uint8_t layer = 0;
					layer <
						SnesVoxelFrame::BgLayerCount;
					layer++) {
					_cachedFullBgLayers[layer].assign(
						capture.GetFullBgLayer(layer),
						capture.GetFullBgLayer(layer) +
							backgroundPixelCount
					);
				}
			} else {
				_cachedBackdropColors.clear();
				for(auto& layer :
					_cachedFullBgLayers) {
					layer.clear();
				}
			}
			_cachedBgGeometryProfileRevision =
				profileRevisions.Geometry;
			_cachedBgMaterialProfileRevision =
				profileRevisions.Material;
			_cachedColorConversionRevision =
				colorConversionRevision;
		}
		if(backgroundGeometryChanged) {
			_backgroundGeometryRevision++;
			if(_backgroundGeometryRevision == 0) {
				_backgroundGeometryRevision = 1;
			}
		}
		if(backgroundAttributesChanged) {
			_backgroundAttributeRevision++;
			if(_backgroundAttributeRevision == 0) {
				_backgroundAttributeRevision = 1;
			}
		}
		generatedInfo.BackgroundInstanceCount =
			_cachedBackgroundInstanceCount;
		generatedInfo.BackgroundGeometryRevision =
			_backgroundGeometryRevision;
		generatedInfo.BackgroundAttributeRevision =
			_backgroundAttributeRevision;
		generatedInfo.BackgroundContentRevision =
			_backgroundContentRevision;
		const size_t compactObjectCellStart = _compactCells.size();
		bool compactObjectSupported = compactInputEnabled;
		const char* compactObjectFallbackReason = nullptr;
		uint16_t compactObjectFallbackOam = 0;
		uint64_t compactObjectFallbackSignature = 0;
		uint64_t compactObjectFallbackTileSignature = 0;
		int compactObjectFallbackWidth = 0;
		int compactObjectFallbackHeight = 0;
		int compactObjectFallbackPageX = -1;
		int compactObjectFallbackPageY = -1;
		auto disableCompactObject = [
			&
		](const char* reason, uint16_t oamIndex, uint64_t signature,
			uint64_t tileSignature, int width, int height,
			int pageX, int pageY) {
			if(compactObjectFallbackReason == nullptr) {
				compactObjectFallbackReason = reason;
				compactObjectFallbackOam = oamIndex;
				compactObjectFallbackSignature = signature;
				compactObjectFallbackTileSignature = tileSignature;
				compactObjectFallbackWidth = width;
				compactObjectFallbackHeight = height;
				compactObjectFallbackPageX = pageX;
				compactObjectFallbackPageY = pageY;
			}
			compactObjectSupported = false;
		};

		struct VisibleObjBounds
		{
			int MinX = SnesVoxelFrame::Width;
			int MinY = SnesVoxelFrame::MaxHeight;
			int MaxX = -1;
			int MaxY = -1;
			int OpaqueCount = 0;
			uint8_t Palette = 0;
			uint8_t Priority = 0;
			bool HasStableHardwareIdentity = false;
		};

		std::array<VisibleObjBounds, 128> objects = {};
		size_t eligibleObjPixelCount = 0;
		for(uint16_t oamIndex = 0;
			oamIndex < _visibleObjPixels.size();
			oamIndex++) {
			VisibleObjBounds& bounds = objects[oamIndex];
			const SnesVoxelHardwareSprite& hardware =
				capture.HardwareSprites[oamIndex];
			bounds.HasStableHardwareIdentity =
				hardware.Observed != 0 &&
				hardware.Signature != 0 &&
				hardware.Width > 0 &&
				hardware.Height > 0 &&
				hardware.PixelCount ==
					(uint16_t)hardware.Width *
						hardware.Height;
			for(uint32_t pixelOffset :
				_visibleObjPixels[oamIndex]) {
				const int x =
					(int)(pixelOffset % SnesVoxelFrame::Width);
				const int y =
					(int)(pixelOffset / SnesVoxelFrame::Width);
				const SnesVoxelObjPixel& pixel =
					capture.ObjPixels[pixelOffset];
				if(bounds.OpaqueCount == 0) {
					bounds.Palette = pixel.Palette;
					bounds.Priority = pixel.Priority;
				}
				bounds.OpaqueCount++;
				bounds.MinX = std::min(bounds.MinX, x);
				bounds.MinY = std::min(bounds.MinY, y);
				bounds.MaxX = std::max(bounds.MaxX, x);
				bounds.MaxY = std::max(bounds.MaxY, y);
				if(capture.ObjCanonicalIndexes[pixelOffset] >=
					hardware.PixelCount) {
					// A frame-start HardwareSprite is usable only when every
					// current winner pixel maps back to that exact canonical
					// frame. One mismatch invalidates the complete OAM entry,
					// preventing mid-frame OAM/VRAM changes from mixing an old
					// signature with bounds-derived current-frame indexes.
					bounds.HasStableHardwareIdentity = false;
				}
				eligibleObjPixelCount +=
					capture.ObjCompositionPriorities[
						pixelOffset
					] != 0 ? 1U : 0U;
			}
		}
		if(buildLegacyInstances) {
			instances.reserve(
				(size_t)_cachedBackgroundInstanceCount +
					eligibleObjPixelCount
			);
		}
		_objSourceColors.resize(
			buildLegacyInstances ? eligibleObjPixelCount : 0
		);
		size_t objColorIndex = 0;
		for(uint16_t oamIndex = 0;
			oamIndex < _visibleObjPixels.size();
			oamIndex++) {
			for(uint32_t pixelOffset :
				_visibleObjPixels[oamIndex]) {
				if(capture.ObjCompositionPriorities[
					pixelOffset
				] != 0) {
					if(buildLegacyInstances) {
						_objSourceColors[objColorIndex] =
							capture.ObjPresentationColors[pixelOffset];
					}
					objColorIndex++;
				}
			}
		}
		if(objColorIndex != eligibleObjPixelCount) {
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		_objPackedColors.resize(
			buildLegacyInstances ? eligibleObjPixelCount : 0
		);
		if(buildLegacyInstances && eligibleObjPixelCount != 0 &&
			!videoDecoder->TryConvertPixels(
				_objSourceColors.data(),
				_objPackedColors.data(),
				(uint32_t)eligibleObjPixelCount
			)) {
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}

		size_t objPixelCount = 0;
		objColorIndex = 0;
		for(uint16_t oamIndex = 0; oamIndex < objects.size(); oamIndex++) {
			const VisibleObjBounds& bounds = objects[oamIndex];
			if(bounds.OpaqueCount == 0) {
				continue;
			}

			int width = bounds.MaxX - bounds.MinX + 1;
			int height = bounds.MaxY - bounds.MinY + 1;
			const SnesVoxelHardwareSprite& hardware = capture.HardwareSprites[oamIndex];
			bool hasStableHardwareIdentity =
				bounds.HasStableHardwareIdentity;
			std::vector<uint8_t> visiblePixels;
			std::pair<std::vector<uint8_t>, CanonicalTransform> visibleCanonical;
			uint64_t signature = hardware.Signature;
			int identityWidth = hardware.Width;
			int identityHeight = hardware.Height;
			if(!hasStableHardwareIdentity) {
				visiblePixels.resize((size_t)width * height);
				for(uint32_t pixelOffset :
					_visibleObjPixels[oamIndex]) {
					const int x =
						(int)(
							pixelOffset %
							SnesVoxelFrame::Width
						);
					const int y =
						(int)(
							pixelOffset /
							SnesVoxelFrame::Width
						);
					visiblePixels[
						(size_t)(y - bounds.MinY) * width +
						x - bounds.MinX
					] = capture.ObjPixels[pixelOffset].ColorIndex;
				}
				visibleCanonical = Canonicalize(visiblePixels, width, height);
				signature = ComputeSignature(visibleCanonical.first, width, height);
				identityWidth = width;
				identityHeight = height;
			}
			const std::vector<float>* depths = nullptr;
			auto objAssets = _objAssetCache.find(signature);
			if(objAssets == _objAssetCache.end()) {
				CachedObjAssets loaded;
				GetObjAssets(
					signature,
					loaded.BumpMap,
					loaded.MaterialMap
				);
				loaded.FaceMasks = CompiledSurfacesEnabled
					? GetObjFaceMasks(signature)
					: nullptr;
				objAssets = _objAssetCache.emplace(
					signature,
					std::move(loaded)
				).first;
			}
			const CachedObjAssets& configuredObjAssets =
				objAssets->second;
			if(configuredObjAssets.BumpMap != nullptr &&
				configuredObjAssets.BumpMap->Width ==
					(uint32_t)identityWidth &&
				configuredObjAssets.BumpMap->Height ==
					(uint32_t)identityHeight) {
				depths =
					&configuredObjAssets.BumpMap->Depths;
			}
			const std::vector<uint32_t>* materials = nullptr;
			if(configuredObjAssets.MaterialMap != nullptr &&
				configuredObjAssets.MaterialMap->Width ==
					(uint32_t)identityWidth &&
				configuredObjAssets.MaterialMap->Height ==
					(uint32_t)identityHeight) {
				materials =
					&configuredObjAssets.MaterialMap->
						PackedValues;
			}
			// A malformed or dimension-stale complete rule remains on the exact
			// legacy path. Valid complete rules are consumed below as 8x8 fallback
			// pages, independently for depth and material.
			if((configuredObjAssets.BumpMap != nullptr && depths == nullptr) ||
				(configuredObjAssets.MaterialMap != nullptr &&
					materials == nullptr)) {
				disableCompactObject(
					"invalid-authored-map-dimensions",
					oamIndex,
					signature,
					0,
					identityWidth,
					identityHeight,
					-1,
					-1
				);
			}
			const std::vector<uint8_t>* objFaceMasks = nullptr;
			if(configuredObjAssets.FaceMasks != nullptr &&
				configuredObjAssets.FaceMasks->Width ==
					(uint32_t)identityWidth &&
				configuredObjAssets.FaceMasks->Height ==
					(uint32_t)identityHeight) {
				objFaceMasks =
					&configuredObjAssets.FaceMasks->Masks;
			}

			bool flipX = !hasStableHardwareIdentity &&
				(visibleCanonical.second == CanonicalTransform::FlipX || visibleCanonical.second == CanonicalTransform::FlipXY);
			bool flipY = !hasStableHardwareIdentity &&
				(visibleCanonical.second == CanonicalTransform::FlipY || visibleCanonical.second == CanonicalTransform::FlipXY);
			const bool objFaceMaskFlipX = hasStableHardwareIdentity
				? (hardware.CanonicalTransform & 0x01) != 0
				: flipX;
			const bool objFaceMaskFlipY = hasStableHardwareIdentity
				? (hardware.CanonicalTransform & 0x02) != 0
				: flipY;
			for(uint32_t pixelOffset :
				_visibleObjPixels[oamIndex]) {
				const int x =
					(int)(
						pixelOffset %
						SnesVoxelFrame::Width
					);
				const int y =
					(int)(
						pixelOffset /
						SnesVoxelFrame::Width
					);
				const SnesVoxelObjPixel& pixel =
					capture.ObjPixels[pixelOffset];
				uint8_t compositionPriority =
					capture.ObjCompositionPriorities[
						pixelOffset
					];
				if(compositionPriority == 0) {
					continue;
				}

				size_t canonicalIndex =
					capture.ObjCanonicalIndexes[
						pixelOffset
					];
				if(!hasStableHardwareIdentity ||
					canonicalIndex >= hardware.PixelCount) {
					int localX = x - bounds.MinX;
					int localY = y - bounds.MinY;
					int canonicalX = flipX
						? width - localX - 1
						: localX;
					int canonicalY = flipY
						? height - localY - 1
						: localY;
					canonicalIndex =
						(size_t)canonicalY * width +
						canonicalX;
				}
				// Every unconfigured 8x8, whether BG or OBJ, inherits the one
				// profile tile-default asset. The older OBJ-only fallback fields stay
				// in the interop ABI for profile compatibility but no longer create a
				// second implicit GPU asset.
				const ProfileTileDefaults& tileDefaults =
					profileConfiguration->TileDefaults;
				float authoredDepth =
					depths != nullptr &&
						canonicalIndex < depths->size()
						? (*depths)[canonicalIndex]
						: tileDefaults.Depth;
				uint32_t authoredMaterial =
					materials != nullptr &&
						canonicalIndex < materials->size()
						? (*materials)[canonicalIndex]
						: tileDefaults.PackedMaterial;
				uint8_t authoredFaceMask =
					objFaceMasks != nullptr &&
						canonicalIndex < objFaceMasks->size()
						? (*objFaceMasks)[canonicalIndex]
						: 0;
				float authoredDisplace = tileDefaults.Transform.Displace;
				float authoredWeight = tileDefaults.Transform.Weight;
				float authoredDepthMultiplier =
					tileDefaults.Transform.DepthMultiplier;
				bool authoredSoftEdges = tileDefaults.Transform.SoftEdges;
				float authoredOffsetX = tileDefaults.OffsetX;
				float authoredOffsetY = tileDefaults.OffsetY;
				float authoredOffsetZ = tileDefaults.OffsetZ;
				uint32_t density = tileDefaults.Transform.Density;
				float randomness = tileDefaults.Transform.Randomness;
				uint64_t tileSignature =
					capture.ObjTileSignatures[pixelOffset];
				const uint8_t tileUv =
					capture.ObjTileUv[pixelOffset];
				bool faceMaskFlipX = objFaceMaskFlipX;
				bool faceMaskFlipY = objFaceMaskFlipY;
				bool replacedByModel = false;
				if(tileSignature != 0) {
					// A reusable 8x8 tile can meet different neighbors in each
					// sprite. Its own compiled perimeter is conservative; never
					// reuse a whole-OBJ interior decision across that boundary.
					authoredFaceMask = 0;
					faceMaskFlipX = (tileUv & 0x08) != 0;
					faceMaskFlipY = (tileUv & 0x80) != 0;
					auto tileAssets =
						_bgTileAssetCache.find(
							tileSignature
						);
					if(tileAssets ==
						_bgTileAssetCache.end()) {
						CachedBgTileAssets loaded;
					const ProfileTileDefaults& defaults = tileDefaults;
						loaded.Depths.fill(defaults.Depth);
						loaded.Materials.fill(defaults.PackedMaterial);
						loaded.FaceMasks.fill(0);
						loaded.OffsetX = defaults.OffsetX;
						loaded.OffsetY = defaults.OffsetY;
						loaded.OffsetZ = defaults.OffsetZ;
						loaded.HasPivot = defaults.Transform.HasPivot;
						loaded.PivotX = defaults.Transform.PivotX;
						loaded.PivotY = defaults.Transform.PivotY;
						loaded.PivotRotation = defaults.Transform.Rotation;
						loaded.Displace = defaults.Transform.Displace;
						loaded.Weight = defaults.Transform.Weight;
						loaded.DepthMultiplier = defaults.Transform.DepthMultiplier;
						loaded.SoftEdges = defaults.Transform.SoftEdges;
						loaded.Density = defaults.Transform.Density;
						loaded.Randomness = defaults.Transform.Randomness;
						std::shared_ptr<
							const ProfileBackgroundBumpMap
						> tileBumpMap;
						std::shared_ptr<
							const ProfileMaterialMap
						> tileMaterialMap;
						std::shared_ptr<
							const ProfileTileTransform
						> tileTransform;
						GetBgTileAssets(
							tileSignature,
							tileBumpMap,
							tileMaterialMap,
							tileTransform
						);
						std::shared_ptr<const ProfileFaceMaskMap>
							tileFaceMasks = CompiledSurfacesEnabled
								? GetBgTileFaceMasks(tileSignature)
								: nullptr;
						loaded.Model = GetBgTileModel(tileSignature);
						if(tileBumpMap != nullptr &&
							tileBumpMap->Depths.size() ==
								64) {
							std::copy(
								tileBumpMap->Depths.begin(),
								tileBumpMap->Depths.end(),
								loaded.Depths.begin()
							);
							loaded.HasBumpMap = true;
						}
						if(tileMaterialMap != nullptr &&
							tileMaterialMap->
								PackedValues.size() == 64) {
							std::copy(
								tileMaterialMap->
									PackedValues.begin(),
								tileMaterialMap->
									PackedValues.end(),
								loaded.Materials.begin()
							);
							loaded.HasMaterialMap = true;
						}
						if(tileFaceMasks != nullptr &&
							tileFaceMasks->Masks.size() == 64) {
							std::copy(
								tileFaceMasks->Masks.begin(),
								tileFaceMasks->Masks.end(),
								loaded.FaceMasks.begin()
							);
							loaded.HasFaceMasks = true;
						}
						if(tileTransform != nullptr) {
							loaded.HasPivot =
								tileTransform->HasPivot;
							loaded.PivotX = tileTransform->PivotX;
							loaded.PivotY = tileTransform->PivotY;
							loaded.PivotRotation =
								tileTransform->Rotation;
							loaded.Displace = tileTransform->Displace;
							loaded.Weight = tileTransform->Weight;
							loaded.DepthMultiplier = tileTransform->DepthMultiplier;
							loaded.SoftEdges = tileTransform->SoftEdges;
							loaded.Density = tileTransform->Density;
							loaded.Randomness = tileTransform->Randomness;
						}
							tileAssets =
							_bgTileAssetCache.emplace(
								tileSignature,
								std::move(loaded)
								).first;
					}
					authoredDisplace =
						tileAssets->second.Displace;
					authoredWeight =
						tileAssets->second.Weight;
					authoredDepthMultiplier =
						tileAssets->second.DepthMultiplier;
					authoredSoftEdges = tileAssets->second.SoftEdges;
					authoredOffsetX = tileAssets->second.OffsetX;
					authoredOffsetY = tileAssets->second.OffsetY;
					authoredOffsetZ = tileAssets->second.OffsetZ;
					density = tileAssets->second.Density;
					randomness = tileAssets->second.Randomness;
					replacedByModel = tileAssets->second.Model != nullptr;
					uint8_t tileX = tileUv & 0x07;
					uint8_t tileY =
						(tileUv >> 4) & 0x07;
					if(tileX < 8 && tileY < 8) {
						size_t tileIndex =
							(size_t)tileY * 8 + tileX;
						if(tileAssets->second.HasBumpMap ||
							depths == nullptr) {
							authoredDepth =
								tileAssets->second.
									Depths[tileIndex];
						}
						if(tileAssets->second.HasMaterialMap ||
							materials == nullptr) {
							authoredMaterial =
								tileAssets->second.
									Materials[tileIndex];
						}
						if(tileAssets->second.HasFaceMasks) {
							authoredFaceMask =
								tileAssets->second.
									FaceMasks[tileIndex];
						}
					}
				}
				uint8_t compactTileUv = tileUv;
				uint16_t compactPageBase = 0;
				uint32_t compactFallbackAsset = 0;
				bool compactFallbackFlipX = false;
				bool compactFallbackFlipY = false;
				uint8_t compactFallbackOffsetX = 0;
				uint8_t compactFallbackOffsetY = 0;
				const uint32_t canonicalX = identityWidth > 0
					? (uint32_t)(canonicalIndex % (size_t)identityWidth)
					: 0;
				const uint32_t canonicalY = identityWidth > 0
					? (uint32_t)(canonicalIndex / (size_t)identityWidth)
					: 0;
				const uint32_t pageX = canonicalX >> 3;
				const uint32_t pageY = canonicalY >> 3;
				const uint32_t pageLocalX = canonicalX & 7U;
				const uint32_t pageLocalY = canonicalY & 7U;
				if(identityWidth <= 0 || identityWidth > 64 ||
					identityHeight <= 0 || identityHeight > 64 ||
					pageX >= GpuTileMaximumObjectPagesPerAxis ||
					pageY >= GpuTileMaximumObjectPagesPerAxis) {
					disableCompactObject(
						"invalid-object-page",
						oamIndex,
						signature,
						tileSignature,
						identityWidth,
						identityHeight,
						(int)pageX,
						(int)pageY
					);
				} else {
					compactPageBase = (uint16_t)(
						(pageY * 8U) * (uint32_t)identityWidth + pageX * 8U
					);
				}
				if(depths != nullptr || materials != nullptr) {
					const GpuTileSourceBinding* pageBinding = findCompactSource(
						GpuTileObjectPageDomain(pageX, pageY),
						signature
					);
					if(pageBinding == nullptr ||
						pageBinding->Asset.Index >= compactAssets->Headers.size()) {
						disableCompactObject(
							"missing-object-page-binding",
							oamIndex,
							signature,
							tileSignature,
							identityWidth,
							identityHeight,
							(int)pageX,
							(int)pageY
						);
					} else {
						compactFallbackAsset = pageBinding->Asset.Index;
					}
				}
				if(tileSignature == 0) {
					compactTileUv = (uint8_t)(
						pageLocalX |
						(objFaceMaskFlipX ? 0x08U : 0U) |
						(pageLocalY << 4) |
						(objFaceMaskFlipY ? 0x80U : 0U)
					);
				} else if(depths != nullptr || materials != nullptr) {
					const uint32_t tileCanonicalX = tileUv & 7U;
					const uint32_t tileCanonicalY = (tileUv >> 4) & 7U;
					// The complete-OBJ identity is cropped to its opaque bounds,
					// while the reusable primary asset retains the original 8x8
					// tile coordinates. Their relationship is therefore an affine
					// flip plus a modulo-8 offset, not necessarily direct/mirrored
					// around the tile edge. Store that offset in the six previously
					// unused packed-asset bits so cropped sprites do not lose compact
					// OBJ coverage or split the 80-byte occurrence ABI.
					compactFallbackFlipX = objFaceMaskFlipX !=
						((tileUv & 0x08U) != 0);
					compactFallbackFlipY = objFaceMaskFlipY !=
						((tileUv & 0x80U) != 0);
					const uint32_t mappedX = compactFallbackFlipX
						? 7U - tileCanonicalX
						: tileCanonicalX;
					const uint32_t mappedY = compactFallbackFlipY
						? 7U - tileCanonicalY
						: tileCanonicalY;
					compactFallbackOffsetX = (uint8_t)(
						(pageLocalX - mappedX) & 7U
					);
					compactFallbackOffsetY = (uint8_t)(
						(pageLocalY - mappedY) & 7U
					);
				}
				const uint32_t objDebugBase =
					ComputeTileOccurrenceDebugBase(
						signature,
						0x100U | oamIndex,
						compactPageBase,
						0
					);
				const uint32_t objDebugCanonicalIndex =
					tileSignature == 0
						? (uint32_t)canonicalIndex
						: ComputeTileCanonicalCell(compactTileUv);
				const float baseDepth =
					(authoredDepth * authoredDepthMultiplier + authoredWeight) *
						geometryScale;
				const float displace =
					(authoredDisplace + authoredOffsetZ) * geometryScale;
				const uint8_t compiledFaceMask =
					CompiledSurfacesEnabled && density == 1 &&
						randomness == 0.0f
						? TransformCompiledFaceMask(
							authoredFaceMask,
							faceMaskFlipX,
							faceMaskFlipY
						)
						: 0;
				const uint32_t packedColor = buildLegacyInstances
					? _objPackedColors[objColorIndex]
					: 0;
				objColorIndex++;
				const float subSizeX =
					outputScaleX / (float)density;
				const float subSizeY =
					outputScaleY / (float)density;
				uint32_t metadata =
					MetadataObjFlag |
					MetadataTileEdgeModeValidFlag |
					(authoredSoftEdges
						? MetadataTileSoftEdgesFlag
						: 0) |
					(uint32_t)pixel.Priority |
					((uint32_t)oamIndex << 8) |
					EncodeCompositionPriority(
						compositionPriority
					);
				if(density > 1) {
					metadata |= MetadataDensitySubvoxelFlag;
				}
				TileHinge tileHinge;
				if(tileSignature != 0) {
					auto tileAssets =
						_bgTileAssetCache.find(
							tileSignature
						);
					if(tileAssets !=
						_bgTileAssetCache.end()) {
						tileHinge = BuildTileHinge(
								tileUv,
								tileAssets->second.
									HasPivot,
								tileAssets->second.
									PivotY,
								tileAssets->second.
									PivotRotation,
								displace,
								(y + 0.5f) *
									outputScaleY,
								outputScaleY
						);
					}
				} else {
					tileHinge = BuildTileHinge(
						compactTileUv,
						tileDefaults.Transform.HasPivot,
						tileDefaults.Transform.PivotY,
						tileDefaults.Transform.Rotation,
						displace,
						(y + 0.5f) * outputScaleY,
						outputScaleY
					);
				}
				appendCompactCell(
					GpuTileStreamKind::Object,
					tileSignature,
					0x100U | oamIndex,
					(int16_t)x,
					(int16_t)y,
					compactTileUv,
					capture.ObjPresentationColors[pixelOffset],
					(uint16_t)(
						((uint16_t)pixel.Palette << 8) |
						pixel.ColorIndex
					),
					compositionPriority,
					pixel.Priority,
					metadata,
					objDebugBase,
					density,
					tileHinge,
					tileSignature == 0 ? compactPageBase : 0,
					tileSignature == 0
						? (uint8_t)std::max(identityWidth, 1)
						: 8,
					compactFallbackAsset,
					compactFallbackFlipX,
					compactFallbackFlipY,
					compactFallbackOffsetX,
					compactFallbackOffsetY
				);
				if(replacedByModel) {
					continue;
				}
				if(buildLegacyInstances) {
					for(uint32_t subY = 0; subY < density; subY++) {
						for(uint32_t subX = 0;
							subX < density;
							subX++) {
						const uint32_t subVoxelIndex =
							subY * density + subX;
						const float depth = baseDepth +
							randomness * geometryScale *
								ComputeDeterministicRandomHeight(
									tileSignature,
									tileUv,
									density,
									subVoxelIndex
								);
						GpuVoxelInstance instance;
						instance.Position[0] =
							(x + authoredOffsetX + ((float)subX + 0.5f) /
								(float)density) * outputScaleX;
						instance.Position[1] =
							(y + authoredOffsetY + ((float)subY + 0.5f) /
								(float)density) * outputScaleY;
						instance.Position[2] =
							displace + depth * 0.5f;
						instance.SizeX = subSizeX;
						instance.SizeY = subSizeY;
						instance.SizeZ = depth;
						instance.PaletteReference =
							((uint32_t)pixel.Palette << 8) |
							pixel.ColorIndex;
						instance.PackedColor =
							packedColor | 0xFF000000U;
						instance.Metadata = metadata;
						// Stable while the same canonical OAM frame moves on
						// screen. A pose/signature change intentionally creates
						// a new identity so temporal rendering never blends
						// unrelated sprite pixels.
						instance.DebugId = ComputeGpuTileDebugId(
							objDebugBase,
							objDebugCanonicalIndex,
							density,
							subVoxelIndex,
							instance.Metadata
						);
						instance.PackedMaterial = authoredMaterial;
						instance.MaterialId = compiledFaceMask |
							((subVoxelIndex & 0xFFU) << 8) |
							((density & 0x0FU) << 16);
						ApplyTileHinge(instance, tileHinge);
						if(generatedInstanceCount < instances.size()) {
							instances[generatedInstanceCount] =
								instance;
						} else {
							instances.push_back(instance);
						}
						generatedInstanceCount++;
							objPixelCount++;
						}
					}
				}
			}
		}

		// A model is submitted once per visible 8x8 tile occurrence. The same
		// canonical signature deliberately reuses the same authored slice at every
		// other occurrence; only its screen/world origin and PPU metadata differ.
		std::set<std::tuple<uint64_t, uint64_t, int, int, uint32_t>> submittedModelSlices;
		auto appendModelSlice = [
			&
		](
			uint64_t tileSignature,
			uint8_t tileUv,
			int pixelX,
			int pixelY,
			uint32_t metadata
		) {
			if(tileSignature == 0) {
				return;
			}
			auto cached = _bgTileAssetCache.find(tileSignature);
			if(cached == _bgTileAssetCache.end() || cached->second.Model == nullptr) {
				return;
			}
			const ProfileTileModel& model = *cached->second.Model;
			const int canonicalX = tileUv & 0x07;
			const int canonicalY = (tileUv >> 4) & 0x07;
			const bool flipX = (tileUv & 0x08) != 0;
			const bool flipY = (tileUv & 0x80) != 0;
			const int displayedX = flipX ? 7 - canonicalX : canonicalX;
			const int displayedY = flipY ? 7 - canonicalY : canonicalY;
			const int tileOriginX = pixelX - displayedX;
			const int tileOriginY = pixelY - displayedY;
			const auto key = std::make_tuple(
				model.AssetId,
				tileSignature,
				tileOriginX,
				tileOriginY,
				metadata
			);
			if(!submittedModelSlices.insert(key).second) {
				return;
			}

			constexpr float Pi = 3.14159265358979323846f;
			const float rx = model.RotationDegrees[0] * Pi / 180.0f;
			const float ry = model.RotationDegrees[1] * Pi / 180.0f;
			const float rz = model.RotationDegrees[2] * Pi / 180.0f;
			const float sx = std::sin(rx), cx = std::cos(rx);
			const float sy = std::sin(ry), cy = std::cos(ry);
			const float sz = std::sin(rz), cz = std::cos(rz);
			const float rotation[3][3] = {
				{ cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx },
				{ sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx },
				{ -sy, cy * sx, cy * cx }
			};
			const float assemblyOriginX =
				(float)tileOriginX - model.ClipOffsetX;
			const float assemblyOriginY =
				(float)tileOriginY - model.ClipOffsetY;
			GpuModelSliceInstance slice;
			slice.AssetId = model.AssetId;
			slice.Metadata = metadata;
			slice.DebugId = (uint32_t)(
				model.AssetId ^ (model.AssetId >> 32) ^
				((uint32_t)tileOriginY << 16) ^ (uint32_t)tileOriginX
			);
			for(int component = 0; component < 3; component++) {
				slice.TransformRow0[component] =
					rotation[0][component] * model.Scale * outputScaleX;
				slice.TransformRow1[component] =
					rotation[1][component] * model.Scale * outputScaleY;
				slice.TransformRow2[component] =
					rotation[2][component] * model.Scale * geometryScale;
			}
			slice.TransformRow0[3] =
				(assemblyOriginX + model.Translation[0]) * outputScaleX;
			slice.TransformRow1[3] =
				(assemblyOriginY + model.Translation[1]) * outputScaleY;
			slice.TransformRow2[3] = model.Translation[2] * geometryScale;
			if(flipX) {
				for(int component = 0; component < 3; component++) {
					slice.TransformRow0[component] = -slice.TransformRow0[component];
				}
				slice.TransformRow0[3] =
					2.0f * (tileOriginX + 4.0f) * outputScaleX -
					slice.TransformRow0[3];
			}
			if(flipY) {
				for(int component = 0; component < 3; component++) {
					slice.TransformRow1[component] = -slice.TransformRow1[component];
				}
				slice.TransformRow1[3] =
					2.0f * (tileOriginY + 4.0f) * outputScaleY -
					slice.TransformRow1[3];
			}
			slice.ClipRect[0] = tileOriginX * outputScaleX;
			slice.ClipRect[1] = (tileOriginX + 8) * outputScaleX;
			slice.ClipRect[2] = tileOriginY * outputScaleY;
			slice.ClipRect[3] = (tileOriginY + 8) * outputScaleY;
			modelSlices.push_back(slice);
		};

		if(useFullBgLayers) {
			for(uint8_t layer = 0; layer < SnesVoxelFrame::BgLayerCount; layer++) {
				const SnesVoxelBgLayerPixel* pixels = capture.GetFullBgLayer(layer);
				for(uint32_t offset = 0; offset < backgroundPixelCount; offset++) {
					const SnesVoxelBgLayerPixel& pixel = pixels[offset];
					if(pixel.IsOpaque()) {
						appendModelSlice(
							pixel.TileSignature,
							pixel.Uv,
							(int)(offset % SnesVoxelFrame::Width),
							(int)(offset / SnesVoxelFrame::Width),
							MetadataBackgroundFlag |
								EncodeBackgroundLayer(layer) |
								EncodeCompositionPriority(pixel.CompositionPriority)
						);
					}
				}
			}
		} else {
			for(uint32_t offset = 0; offset < backgroundPixelCount; offset++) {
				appendModelSlice(
					capture.BgTileSignatures[offset],
					capture.BgTileUv[offset],
					(int)(offset % SnesVoxelFrame::Width),
					(int)(offset / SnesVoxelFrame::Width),
					MetadataBackgroundFlag |
						EncodeBackgroundLayer(capture.BgLayerIndexes[offset]) |
						EncodeCompositionPriority(capture.BgCompositionPriorities[offset])
				);
			}
		}
		for(uint32_t visibleIndex = 0; visibleIndex < capture.VisibleObjPixelCount; visibleIndex++) {
			const uint32_t offset = capture.VisibleObjPixelOffsets[visibleIndex];
			if(offset >= backgroundPixelCount) {
				continue;
			}
			const SnesVoxelObjPixel& pixel = capture.ObjPixels[offset];
			const uint8_t compositionPriority = capture.ObjCompositionPriorities[offset];
			if(!pixel.IsOpaque() || compositionPriority == 0) {
				continue;
			}
			appendModelSlice(
				capture.ObjTileSignatures[offset],
				capture.ObjTileUv[offset],
				(int)(offset % SnesVoxelFrame::Width),
				(int)(offset / SnesVoxelFrame::Width),
				MetadataObjFlag |
					(uint32_t)pixel.Priority |
					((uint32_t)pixel.OamIndex << 8) |
					EncodeCompositionPriority(compositionPriority)
			);
		}

		if(buildLegacyInstances) {
			instances.resize(generatedInstanceCount);
			ApplyHeightmapCellCorners(instances);
		} else {
			instances.clear();
		}
		if(buildLegacyInstances && profileGeometryChanged) {
			float minimumObjDepth = 0.0f;
			float maximumObjDepth = 0.0f;
			const size_t objectOffset = std::min(
				(size_t)_cachedBackgroundInstanceCount,
				instances.size()
			);
			for(size_t index = objectOffset;
				index < instances.size(); index++) {
				const float depth = instances[index].SizeZ;
				if(index == objectOffset ||
					depth < minimumObjDepth) {
					minimumObjDepth = depth;
				}
				maximumObjDepth = std::max(
					maximumObjDepth,
					depth
				);
			}
			MessageManager::LogDiagnostic(
				"VoxelRenderer generated OBJ depth: tileDefault=" +
				std::to_string(
					profileConfiguration->TileDefaults.Depth
				) +
				", min=" + std::to_string(minimumObjDepth) +
				", max=" + std::to_string(maximumObjDepth) +
				", instances=" + std::to_string(
					instances.size() - objectOffset
				) + "."
			);
		}
		if(objColorIndex != eligibleObjPixelCount) {
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		const ProfileFrameSnapshot publicationProfileSnapshot =
			GetProfileFrameSnapshot();
		if(HasBuildCriticalProfileChange(
			profileRevisions,
			publicationProfileSnapshot.Revisions
		)) {
			// Bump maps, transforms, models, and material maps are published
			// atomically. Never submit geometry assembled across two authoring
			// transactions. Camera/lighting-only changes do not enter this path.
			_profileRevisionDropCount++;
			if(_profileRevisionDropCount == 1 ||
				_profileRevisionDropCount % 120 == 0) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer profile build discarded: frame=" +
					std::to_string(frame.FrameNumber) +
					", geometry=" +
					std::to_string(profileRevisions.Geometry) + "->" +
					std::to_string(
						publicationProfileSnapshot.Revisions.Geometry
					) +
					", material=" +
					std::to_string(profileRevisions.Material) + "->" +
					std::to_string(
						publicationProfileSnapshot.Revisions.Material
					) +
					", total=" +
					std::to_string(_profileRevisionDropCount) + "."
				);
			}
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}
		if(videoDecoder->GetColorConversionRevision() !=
			colorConversionRevision) {
			// The active color LUT must remain the same from both conversions
			// through publication.
			return discardGeneratedFrame(
				FrameBuildDisposition::Clear
			);
		}

		if(compactInputEnabled && eligibleObjPixelCount != 0 &&
			!compactObjectSupported) {
			RejectFallbackInDevelopment(
				runtimeMode,
				"compact mesh cannot represent all visible OBJ geometry"
			);
			_compactObjectFallbackFrames++;
			if(_compactObjectFallbackFrames == 1 ||
				_compactObjectFallbackFrames % 600 == 0) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer compact object coverage unavailable: reason=" +
					std::string(compactObjectFallbackReason != nullptr
						? compactObjectFallbackReason : "unknown") +
					", frame=" + std::to_string(capture.FrameNumber) +
					", oam=" + std::to_string(compactObjectFallbackOam) +
					", signature=" +
					std::to_string(compactObjectFallbackSignature) +
					", tileSignature=" +
					std::to_string(compactObjectFallbackTileSignature) +
					", identity=" +
					std::to_string(compactObjectFallbackWidth) + "x" +
					std::to_string(compactObjectFallbackHeight) +
					", page=" +
					std::to_string(compactObjectFallbackPageX) + "," +
					std::to_string(compactObjectFallbackPageY) +
					", visiblePixels=" +
					std::to_string(eligibleObjPixelCount) +
					", total=" +
					std::to_string(_compactObjectFallbackFrames) + "."
				);
			}
		}
		if(!compactObjectSupported &&
			_compactCells.size() > compactObjectCellStart) {
			_compactCells.resize(compactObjectCellStart);
		}
		if(compactInputEnabled && compactAssets != nullptr &&
			compactColors != nullptr) {
			const bool hasBackgroundInputs = compactObjectCellStart != 0;
			GpuTileAssemblerStats assemblerStats;
			bool assembled = false;
			if(!_compactCells.empty()) {
				const auto assemblerStarted =
					std::chrono::steady_clock::now();
				assembled = _compactAssembler.Build(
					_compactCells.data(),
					_compactCells.size(),
					capture.FrameNumber,
					1,
					compactAssets->TableGeneration,
					compactAssets->RegistryContentRevision,
					compactColors->Revision,
					(uint32_t)compactAssets->Headers.size(),
					_backgroundGeometryRevision,
					_backgroundGeometryRevision,
					_backgroundAttributeRevision,
					compactFrame,
					assemblerStats
				);
				_lastCompactAssemblerMicroseconds =
					(uint64_t)std::max<int64_t>(
						0,
						std::chrono::duration_cast<
							std::chrono::microseconds
						>(
							std::chrono::steady_clock::now() -
								assemblerStarted
						).count()
					);
			} else if(_cachedCompactBackground != nullptr) {
				_lastCompactAssemblerMicroseconds = 0;
				compactFrame.Clear();
				compactFrame.FrameNumber = capture.FrameNumber;
				compactFrame.ResourceGeneration = 1;
				compactFrame.AssetTableGeneration =
					compactAssets->TableGeneration;
				compactFrame.AssetContentRevision =
					compactAssets->RegistryContentRevision;
				compactFrame.ColorLookupRevision =
					compactColors->Revision;
				compactFrame.BackgroundTopologyRevision =
					_backgroundGeometryRevision;
				compactFrame.BackgroundGeometryRevision =
					_backgroundGeometryRevision;
				compactFrame.BackgroundAppearanceRevision =
					_backgroundAttributeRevision;
				compactFrame.AssetCount =
					(uint32_t)compactAssets->Headers.size();
				compactFrame.Valid = true;
				assembled = true;
				assemblerStats.BackgroundOccurrenceCount =
					_cachedCompactBackground->Occurrences.size();
				assemblerStats.BackgroundReferenceCount =
					_cachedCompactBackground->GetReferenceCount();
			}
			_compactLastAssemblerStats = assemblerStats;
			if(assembled) {
				compactFrame.CaptureWidth = SnesVoxelFrame::Width;
				compactFrame.CaptureHeight = capture.Height;
			}

			if(assembled) {
				try {
					if(hasBackgroundInputs) {
						auto background =
							std::make_shared<GpuTileStreamPacket>(
								std::move(compactFrame.Background)
							);
						_cachedCompactBackground = background;
						_cachedCompactBackgroundTopologyRevision =
							_backgroundGeometryRevision;
						_cachedCompactAssetTableGeneration =
							compactAssets->TableGeneration;
						compactFrame.SharedBackground =
							std::move(background);
					} else if(_cachedCompactBackground != nullptr &&
						_cachedCompactBackgroundTopologyRevision ==
							_backgroundGeometryRevision &&
						_cachedCompactAssetTableGeneration ==
							compactAssets->TableGeneration) {
						compactFrame.SharedBackground =
							_cachedCompactBackground;
					}
				} catch(const std::bad_alloc&) {
					assembled = false;
				}
			}

			if(assembled && compactFrame.SharedBackground != nullptr) {
				compactFrame.GeometryFlags = 0;
				compactFrame.Coverage |=
					GpuTileFrameCoverageBackground;
				if(compactObjectSupported) {
					compactFrame.Coverage |=
						GpuTileFrameCoverageObject;
				}
				compactFrame.Valid = true;
				_compactBuildCount++;

				// Shadow validation is deliberately sampled: it proves the compact
				// contracts against the existing CPU result without doubling a full
				// scene's work every frame.
				const bool compareThisFrame =
					CompactShadowValidationEnabled() &&
					(_compactBuildCount <= 8 ||
						(_compactBuildCount % 120) == 0);
				if(compareThisFrame) {
					GpuTileExpansionSettings settings;
					settings.CellSizeX = outputScaleX;
					settings.CellSizeY = outputScaleY;
					settings.GeometryScale = geometryScale;
					GpuTileExpansionStats expansionStats;
					const bool expanded = ExpandGpuTileFrameReference(
						compactFrame,
						*compactAssets,
						compactColors->Argb.data(),
						compactColors->Argb.size(),
						1,
						compactColors->Revision,
						settings,
						_compactReferenceInstances,
						expansionStats
					);
					const size_t legacyCount = compactObjectSupported
						? instances.size()
						: std::min(
							(size_t)_cachedBackgroundInstanceCount,
							instances.size()
						);
					_compactLegacyComparison.assign(
						instances.begin(),
						instances.begin() + legacyCount
					);
					size_t mismatchIndex = SIZE_MAX;
					std::string mismatchDetail;
					if(!expanded || !CompareCompactVisuals(
						_compactReferenceInstances,
						_compactLegacyComparison,
						mismatchIndex,
						mismatchDetail
					)) {
						RejectFallbackInDevelopment(
							runtimeMode,
							"compact shadow validation rejected the generated mesh"
						);
						_compactComparisonFailureCount++;
						if(_compactComparisonFailureCount == 1 ||
							_compactComparisonFailureCount % 120 == 0) {
							MessageManager::LogDiagnostic(
								"VoxelRenderer compact shadow mismatch: frame=" +
								std::to_string(capture.FrameNumber) +
								", expanded=" +
								(expanded ? "yes" : "no") +
								", error=" +
								GpuTileExpansionErrorName(
									expansionStats.Error
								) +
								", mismatch=" +
								std::to_string(mismatchIndex) +
								", detail=" +
								(mismatchDetail.empty()
									? "unavailable"
									: mismatchDetail) +
								", compactCount=" +
								std::to_string(
									_compactReferenceInstances.size()
								) +
								", legacyCount=" +
								std::to_string(
									_compactLegacyComparison.size()
								) +
								", total=" +
								std::to_string(
									_compactComparisonFailureCount
								) + "; compact draw suppressed."
							);
						}
						compactFrame.Clear();
					}
				}
			} else {
				RejectFallbackInDevelopment(
					runtimeMode,
					"compact mesh assembler rejected the frame"
				);
				_compactBuildFailureCount++;
				if(_compactBuildFailureCount == 1 ||
					_compactBuildFailureCount % 120 == 0) {
					MessageManager::LogDiagnostic(
						"VoxelRenderer compact assembler rejected frame " +
						std::to_string(capture.FrameNumber) +
						": " +
						GpuTileAssemblerErrorName(assemblerStats.Error) +
						(compactGpuSubmission
							? "; exact 2D fallback selected."
							: "; legacy Cuboids remains active.")
					);
				}
				compactFrame.Clear();
			}
		}
		const bool sourceDepthHybrid = visibilityOrdering.Mode ==
			(uint32_t)VisibilityMode::SourceDepthHybrid;
		const bool sourceDepthCompactIncomplete = sourceDepthHybrid &&
			(compactFrame.Coverage & GpuTileFrameCoverageObject) == 0;
		if(compactGpuSubmission &&
			(!compactFrame.Valid || sourceDepthCompactIncomplete)) {
			// Compact mode intentionally does not build the large legacy voxel
			// packet. If compact assembly is unavailable for this exact frame,
			// preserve gameplay cadence with the original 2D presentation.
			return fallback2dWithBuildCache();
		}
		// The generated instances are independent of camera and illumination.
		// Adopt the newest visual-only snapshot at publication so high-frequency
		// mouse orbit updates neither invalidate nor visibly lag the voxel packet.
		profileConfiguration = publicationProfileSnapshot.Configuration;
		applyVisualConfiguration(profileConfiguration);
		runtimeMode = profileConfiguration->RuntimeMode;
		// Profile values use the same SNES voxel units as local 8x8 offsets.
		// Scale only the final visual snapshot: applyVisualConfiguration above may
		// adopt a newer profile after geometry generation and always returns authored
		// (unscaled) values.
		for(LayerOffset& offset : layerOffsets.Values) {
			offset.X *= outputScaleX;
			offset.Y *= outputScaleY;
			offset.Z *= geometryScale;
		}
		_profileLightingRevision =
			publicationProfileSnapshot.Revisions.Lighting;
		RecordRuntimeScene(capture.SceneSignature, UINT32_MAX, camera);
		replacesFullFrame = true;
		SetRuntimeObjReplacementActive(true);
		const uint64_t compactQueuedCount = compactFrame.Valid
			? (uint64_t)compactFrame.GetBackgroundStream().GetReferenceCount() +
				compactFrame.Object.GetReferenceCount()
			: 0;
		const uint32_t queuedCount = compactGpuSubmission
			? (compactQueuedCount > UINT32_MAX
				? UINT32_MAX
				: (uint32_t)compactQueuedCount)
			: (uint32_t)instances.size();
		RecordRuntimeQueued(capture.FrameNumber, queuedCount);
		if(!_fullSceneLogged) {
			MessageManager::Log(
				"VoxelRenderer: queued a full Chrono Trigger voxel frame with " +
				std::to_string(compactGpuSubmission
					? compactFrame.GetBackgroundStream().GetReferenceCount()
					: _cachedBackgroundInstanceCount) +
				" background cuboids and " +
				std::to_string(compactGpuSubmission
					? compactFrame.Object.GetReferenceCount()
					: objPixelCount) + " OBJ cuboids for frame " +
				std::to_string(capture.FrameNumber) +
				"; unmatched OBJ depth uses the stable HardwareSprite height and only the global camera is active."
			);
			_fullSceneLogged = true;
		}
		return FrameBuildDisposition::Built;
	}
}
