#include "Common.h"
#include "DiligentVoxelRenderer.h"
#include "DiligentVoxelBufferPolicy.h"
#include "DiligentVoxelGpuTypes.h"
#include "DiligentVoxelMemoryTelemetry.h"
#include "../Profile/VoxelProfileSettings.h"
#include "../Runtime/VoxelGeometryTelemetry.h"
#include "../Runtime/VoxelDevelopmentPolicy.h"
#include "../Runtime/VoxelPathQualityStatus.h"
#include "../Runtime/VoxelRuntimeStatus.h"
#include "Core/Shared/MessageManager.h"
#include "External/DiligentCore/Graphics/GraphicsEngineD3D11/interface/EngineFactoryD3D11.h"
#include "External/DiligentCore/Graphics/GraphicsEngineD3D11/interface/RenderDeviceD3D11.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "External/DiligentCore/Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "External/DiligentCore/Common/interface/RefCntAutoPtr.hpp"

#include <d3d11.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

using VoxelRenderer::BackendDetails::FrameConstants;
using VoxelRenderer::BackendDetails::LogRendererMemoryStage;
using VoxelRenderer::BackendDetails::MaxClippedModelVerticesPerFrame;
using VoxelRenderer::BackendDetails::MaxModelSlices;
using VoxelRenderer::BackendDetails::MaxVoxelInstances;

namespace VoxelRenderer
{
	DiligentVoxelRenderer::~DiligentVoxelRenderer()
	{
		Shutdown();
	}

	bool DiligentVoxelRenderer::Initialize(ID3D11Device* device, ID3D11DeviceContext* context)
	{
		Shutdown();
		_optimizationStats = {};
		_faceStreamSupported = false;
		_faceStreamFailureLogged = false;
		PublishVoxelGeometryTelemetry({});
		LogRendererMemoryStage("initialize-begin");
		auto environmentFlagEnabled = [](const char* name) {
			char value[2] = {};
			return GetEnvironmentVariableA(
				name,
				value,
				_countof(value)
			) == 1 && value[0] == '1';
		};
		if(environmentFlagEnabled("MESEN_VOXEL_DISABLE_CUBOIDS")) {
			SetRuntimeBackendReady(false);
			MessageManager::LogDiagnostic(
				"VoxelRenderer Cuboids disabled by diagnostic environment flag."
			);
			return false;
		}
		const bool forceLegacy = environmentFlagEnabled(
			"MESEN_VOXEL_LEGACY_CUBOIDS"
		);
		const bool forceCompact = environmentFlagEnabled(
			"MESEN_VOXEL_COMPACT_CUBOIDS"
		);
		const bool shadow = environmentFlagEnabled(
			"MESEN_VOXEL_COMPACT_SHADOW"
		);
		_compactFeatureEnabled =
			forceCompact || (!forceLegacy && !shadow);
		char faceStreamMode[16] = {};
		const DWORD faceStreamModeLength = GetEnvironmentVariableA(
			"MESEN_VOXEL_FACE_STREAM",
			faceStreamMode,
			_countof(faceStreamMode)
		);
		const bool faceStreamModeComplete =
			faceStreamModeLength < _countof(faceStreamMode);
		if(!faceStreamModeComplete) faceStreamMode[0] = '\0';
		const bool faceStreamOn = faceStreamModeComplete &&
			(_stricmp(faceStreamMode, "1") == 0 ||
				_stricmp(faceStreamMode, "on") == 0);
		const bool faceStreamShadow = faceStreamModeComplete &&
			_stricmp(faceStreamMode, "shadow") == 0;
		const bool faceStreamOff = faceStreamModeLength == 0 ||
			(faceStreamModeComplete &&
				(_stricmp(faceStreamMode, "0") == 0 ||
					_stricmp(faceStreamMode, "off") == 0));
		_faceStreamMode = faceStreamOn
			? FaceStreamMode::On
			: faceStreamShadow
				? FaceStreamMode::Shadow
				: FaceStreamMode::Off;
		if(!faceStreamOn && !faceStreamShadow && !faceStreamOff) {
			MessageManager::LogDiagnostic(
				"VoxelRenderer ignored an invalid MESEN_VOXEL_FACE_STREAM "
				"value; expected off, on, shadow, or 1."
			);
		}
		MessageManager::LogDiagnostic(
			std::string("VoxelRenderer Cuboids submission mode: ") +
			(_compactFeatureEnabled ? "compact" : "legacy") +
			(forceCompact
				? " (explicit compact gate)."
				: forceLegacy
					? " (explicit legacy gate)."
					: shadow
						? " (shadow validation)."
						: " (default).")
		);
		char telemetryFlag[8] = {};
		_gpuTelemetryEnabled = GetEnvironmentVariableA(
			"MESEN_VOXEL_GPU_TELEMETRY",
			telemetryFlag,
			_countof(telemetryFlag)
		) > 0 && telemetryFlag[0] == '1' && telemetryFlag[1] == '\0';
		_enhancedGpuTelemetryEnabled = _gpuTelemetryEnabled;
		if(device == nullptr || context == nullptr) {
			SetRuntimeBackendReady(false);
			MessageManager::Log("VoxelRenderer: cannot attach Diligent to a null D3D11 device or context.");
			return false;
		}
		_d3d11Device = device;
		_d3d11Device->AddRef();
		_d3d11Context = context;
		_d3d11Context->AddRef();

		Diligent::GetEngineFactoryD3D11Type getFactory = Diligent::LoadGraphicsEngineD3D11();
		if(getFactory == nullptr) {
			MessageManager::Log("VoxelRenderer: GraphicsEngineD3D11_64r.dll is unavailable; original 2D rendering remains active.");
			Shutdown();
			return false;
		}

		Diligent::IEngineFactoryD3D11* factory = getFactory();
		if(factory == nullptr) {
			MessageManager::Log("VoxelRenderer: Diligent D3D11 factory could not be created; original 2D rendering remains active.");
			Shutdown();
			return false;
		}

		Diligent::EngineD3D11CreateInfo createInfo;
		// Mesen creates every voxel shader synchronously during the short pipeline
		// setup below. Diligent's automatic async compiler pool is unnecessary in
		// this integration and, on high-core-count Windows systems, reserves a
		// large private-memory arena per worker before the game is even resumed.
		createInfo.Features.AsyncShaderCompilation =
			Diligent::DEVICE_FEATURE_STATE_DISABLED;
		createInfo.NumAsyncShaderCompilationThreads = 0;
		factory->AttachToD3D11Device(device, context, createInfo, &_device, &_context);
		LogRendererMemoryStage("diligent-attach-complete");
		if(!IsReady()) {
			SetRuntimeBackendReady(false);
			Shutdown();
			MessageManager::Log("VoxelRenderer: Diligent could not attach to Mesen's D3D11 device; original 2D rendering remains active.");
			return false;
		}
		if(_compactFeatureEnabled && !CreateCompactQueries()) {
			_compactFeatureEnabled = false;
			MessageManager::LogDiagnostic(
				"VoxelRenderer compact Cuboids disabled: non-blocking D3D11 "
				"fence/timestamp queries are unavailable."
			);
		}
		const Diligent::DRAW_COMMAND_CAP_FLAGS drawCapabilities =
			_device->GetAdapterInfo().DrawCommand.CapFlags;
		_faceStreamSupported = _compactFeatureEnabled &&
			_faceStreamMode != FaceStreamMode::Off &&
			(drawCapabilities &
				Diligent::DRAW_COMMAND_CAP_FLAG_DRAW_INDIRECT) != 0;
		if(_faceStreamMode != FaceStreamMode::Off) {
			if(!_faceStreamSupported) {
				_optimizationStats.FaceStreamFallbacks++;
			}
			MessageManager::LogDiagnostic(
				std::string("VoxelRenderer BG face stream: mode=") +
				(_faceStreamMode == FaceStreamMode::On ? "on" : "shadow") +
				(_faceStreamSupported
					? ", indirect-draw=available."
					: ", indirect-draw=unavailable; procedural fallback active.")
			);
		}
		if(_gpuTelemetryEnabled && !CreateLegacyGpuTimingQueries()) {
			_gpuTelemetryEnabled = false;
			MessageManager::LogDiagnostic(
				"VoxelRenderer legacy GPU telemetry disabled: non-blocking "
				"D3D11 timestamp queries are unavailable. Rendering is unaffected."
			);
		}

		MessageManager::Log("VoxelRenderer: Diligent API256008 attached to Mesen's existing D3D11 device.");
		SetRuntimeBackendReady(true);
		_drawLogged = false;
		return true;
	}



	Capabilities DiligentVoxelRenderer::GetCapabilities() const
	{
		Capabilities capabilities;
		capabilities.Instancing = IsReady();
		return capabilities;
	}


	bool DiligentVoxelRenderer::RunSourceVisibilityPrepass(
		const FrameView& frame,
		const SourceVisibilityBlockBatch* blockBatches,
		size_t blockBatchCount,
		const Diligent::Viewport& viewport
	)
	{
		if(_context == nullptr || _sourceVisibilityBuffer == nullptr ||
			_sourceVisibilityConstants == nullptr ||
			_sourceVisibilityClearPipeline == nullptr ||
			_sourceVisibilityClearResources == nullptr ||
			_sourceVisibilityBlockPipeline == nullptr ||
			_sourceVisibilityBlockResources == nullptr ||
			_sourceVisibilityModelPipeline == nullptr ||
			_sourceVisibilityModelResources == nullptr) return false;
		if(blockBatchCount != 0 && blockBatches == nullptr) return false;
		const uint64_t entryCount64 =
			(uint64_t)_sourceVisibilityWidth * _sourceVisibilityHeight *
			BackendDetails::SourceVisibilityGroupCount;
		if(entryCount64 == 0 || entryCount64 > UINT32_MAX) return false;
		const uint32_t entryCount = (uint32_t)entryCount64;
		{
			Diligent::MapHelper<BackendDetails::GpuSourceVisibilityConstants>
				constants(
					_context,
					_sourceVisibilityConstants,
					Diligent::MAP_WRITE,
					Diligent::MAP_FLAG_DISCARD
				);
			if(!constants) return false;
			constants->Size[0] = _sourceVisibilityWidth;
			constants->Size[1] = _sourceVisibilityHeight;
			constants->GroupCount = BackendDetails::SourceVisibilityGroupCount;
			constants->EntryCount = entryCount;
		}
		_context->SetRenderTargets(
			0,
			nullptr,
			nullptr,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->SetPipelineState(_sourceVisibilityClearPipeline);
		_context->CommitShaderResources(
			_sourceVisibilityClearResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->DispatchCompute(Diligent::DispatchComputeAttribs(
			(entryCount + 255u) / 256u,
			1,
			1
		));

		_context->SetViewports(
			1,
			&viewport,
			_sourceVisibilityWidth,
			_sourceVisibilityHeight
		);
		for(size_t batchIndex = 0;
			batchIndex < blockBatchCount; batchIndex++) {
			const SourceVisibilityBlockBatch& batch =
				blockBatches[batchIndex];
			if(batch.Count == 0) continue;
			if(batch.Blocks == nullptr) return false;
			Diligent::IShaderResourceVariable* instances =
				_sourceVisibilityBlockResources->GetVariableByName(
					Diligent::SHADER_TYPE_VERTEX,
					"g_Instances"
				);
			Diligent::IBufferView* blocksView = batch.Blocks->GetDefaultView(
				Diligent::BUFFER_VIEW_SHADER_RESOURCE
			);
			if(instances == nullptr || blocksView == nullptr) return false;
			instances->Set(
				blocksView,
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			_context->SetPipelineState(_sourceVisibilityBlockPipeline);
			_context->CommitShaderResources(
				_sourceVisibilityBlockResources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->Draw(Diligent::DrawAttribs(
				36,
				Diligent::DRAW_FLAG_VERIFY_ALL,
				batch.Count
			));
		}

		if(frame.ModelSliceCount != 0) {
			const uint64_t profileRevision = GetModelAssetRevision();
			if(_modelAssetRevision != profileRevision) {
				ReleaseModelAssets();
				_modelAssetRevision = profileRevision;
			}
			_sortedModelSlices.assign(
				frame.ModelSlices,
				frame.ModelSlices + frame.ModelSliceCount
			);
			std::stable_sort(
				_sortedModelSlices.begin(),
				_sortedModelSlices.end(),
				[](const GpuModelSliceInstance& left,
					const GpuModelSliceInstance& right) {
					return left.AssetId < right.AssetId;
				}
			);
			_context->UpdateBuffer(
				_modelSliceBuffer,
				0,
				_sortedModelSlices.size() * sizeof(GpuModelSliceInstance),
				_sortedModelSlices.data(),
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			uint64_t clippedVertexWork = 0;
			for(size_t first = 0; first < _sortedModelSlices.size();) {
				const uint64_t assetId = _sortedModelSlices[first].AssetId;
				size_t end = first + 1;
				while(end < _sortedModelSlices.size() &&
					_sortedModelSlices[end].AssetId == assetId) end++;
				ModelGpuAsset* asset = GetOrCreateModelAsset(assetId);
				if(asset == nullptr) return false;
				clippedVertexWork += (uint64_t)asset->VertexCount *
					(uint64_t)(end - first);
				if(clippedVertexWork > MaxClippedModelVerticesPerFrame) {
					return false;
				}
				auto bind = [&](Diligent::SHADER_TYPE stage,
					const char* name, auto* resource) {
					Diligent::IShaderResourceVariable* variable =
						_sourceVisibilityModelResources->GetVariableByName(
							stage,
							name
						);
					if(variable == nullptr || resource == nullptr) return false;
					variable->Set(
						resource,
						Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
					);
					return true;
				};
				if(!bind(Diligent::SHADER_TYPE_VERTEX, "g_ModelVertices",
					asset->Vertices->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) ||
					!bind(Diligent::SHADER_TYPE_PIXEL, "g_BaseColor",
						asset->Texture->GetDefaultView(
							Diligent::TEXTURE_VIEW_SHADER_RESOURCE))) return false;
				_context->SetPipelineState(_sourceVisibilityModelPipeline);
				_context->CommitShaderResources(
					_sourceVisibilityModelResources,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				_context->Draw(Diligent::DrawAttribs(
					asset->VertexCount,
					Diligent::DRAW_FLAG_VERIFY_ALL,
					(Diligent::Uint32)(end - first),
					0,
					(Diligent::Uint32)first
				));
				first = end;
			}
		}
		return BindSourceVisibilityReadResources();
	}

	bool DiligentVoxelRenderer::Render(const FrameView& frame, RenderPath path)
	{
		_runtimeMode = frame.RuntimeMode;
		const bool hasCompactGeometry =
			frame.CompactTiles != nullptr &&
			frame.CompactTiles->Valid &&
			frame.CompactAssets != nullptr &&
			frame.CompactColors != nullptr;
		const uint32_t presentationPasses = EncodeVoxelPresentationPasses(
			ResolveVoxelPresentationPlan(frame)
		);
		const bool enhancedRequested =
			(frame.ActiveVisualEffects.SoftShadowsEnabled != 0 &&
				frame.ActivePathLook.ContactShadowStrength > 0.0001f) ||
			(frame.ActiveVisualEffects.GtaoEnabled != 0 &&
				frame.ActiveVisualEffects.GtaoIntensity > 0.0001f) ||
			(frame.ActiveVisualEffects.BloomEnabled != 0 &&
				frame.ActiveVisualEffects.BloomIntensity > 0.0001f) ||
			(frame.ActiveAdvancedLighting.AerialPerspectiveEnabled != 0 &&
				frame.ActiveAdvancedLighting.AerialPerspectiveStrength > 0.0001f);
		if(enhancedRequested && !HasVoxelPresentationPass(
			presentationPasses,
			VoxelPresentationPassHdrSurface
		)) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"requested Enhanced Cuboids resolved to Direct Cuboids"
			);
		}
		const bool hasGeometry = frame.InstanceCount > 0 ||
			frame.ModelSliceCount > 0 || hasCompactGeometry;
		const bool sourceDepthHybrid = frame.ActiveVisibilityOrdering.Mode ==
			(uint32_t)VisibilityMode::SourceDepthHybrid;
		if(hasGeometry && !IsReady()) {
			RecordRuntimeRendererRejection(RuntimeStage::BackendUnavailable, frame.FrameNumber);
		} else if(hasGeometry && _renderTargetView == nullptr) {
			RecordRuntimeRendererRejection(RuntimeStage::TargetUnavailable, frame.FrameNumber);
		}
		if(!IsReady() || path != RenderPath::Instanced || !hasGeometry ||
			(frame.InstanceCount > 0 && frame.Instances == nullptr) ||
			(hasCompactGeometry &&
				(frame.CompactAssets == nullptr || frame.CompactColors == nullptr)) ||
			(frame.ModelSliceCount > 0 && frame.ModelSlices == nullptr) ||
			frame.InstanceCount > MaxVoxelInstances || frame.SourceWidth == 0 || frame.SourceHeight == 0 ||
			frame.ModelSliceCount > MaxModelSlices ||
			frame.ViewportWidth == 0 || frame.ViewportHeight == 0 || _renderTargetView == nullptr) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"voxel backend rejected the frame before drawing"
			);
			return false;
		}
		if(_faceStreamMode != FaceStreamMode::Off && !_faceStreamSupported) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"requested BG face stream is unavailable"
			);
		}
		if(frame.ActiveWorldAtmosphere.EmissionFlickerEnabled != 0 &&
			frame.ActiveWorldAtmosphere.EmissionFlickerStrength > 0.0001f &&
			!_emissionFlickerTextureReady) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"emission flicker was requested but its noise resource is unavailable"
			);
		}
		// A partial voxel frame relies on the original 2D image underneath it.
		// The FXAA pass writes an opaque postprocessed viewport, so keep partial
		// packets on the direct path.
		const uint32_t profileRequestedSamples = frame.ReplacesFullFrame
			? frame.AntiAliasingSamples
			: 1;
		const SupersamplingSettings requestedSupersampling =
			frame.ReplacesFullFrame
				? frame.ActiveSupersampling
				: SupersamplingSettings {};
		const bool enhancedPresentationRequested =
			frame.ReplacesFullFrame &&
			frame.ActivePathTracing.Enabled != 0 &&
			frame.ActivePathTracing.TraceAtSnesResolution != 0 &&
			HasVoxelPresentationPass(
				presentationPasses,
				VoxelPresentationPassHdrSurface
			);
		_pathRequiredPasses = enhancedPresentationRequested
			? presentationPasses
			: 0;
		if(enhancedPresentationRequested) {
			_pathQualitySettings = frame.ActivePathQuality;
		}
		// Enhanced mode rasterizes authoritative HDR color and G-buffer surfaces, then
		// presents through the same bounded post-process target as FXAA. It does not
		// create an MSAA surface: the active count still means one raster sample and
		// a single post-process texture.
		const uint32_t requestedSamples = enhancedPresentationRequested
			? 2
			: profileRequestedSamples;
		if(!ConfigureAntiAliasing(
			requestedSamples,
			requestedSupersampling
		) || _depthView == nullptr) {
			RecordRuntimeRendererRejection(
				RuntimeStage::TargetUnavailable,
				frame.FrameNumber
			);
			return false;
		}
		if(_activeAntiAliasingSamples > 1 ||
			_activeInternalResolutionScale > 1) {
			Diligent::MapHelper<BackendDetails::GpuPostprocessConstants> post(
				_context,
				_fxaaConstants,
				Diligent::MAP_WRITE,
				Diligent::MAP_FLAG_DISCARD
			);
			if(!post) return false;
			post->InternalResolutionScale = _activeInternalResolutionScale;
			post->DownsampleFilter = (uint32_t)_activeDownsampleFilter;
			post->FxaaEnabled = _activeAntiAliasingSamples > 1 ? 1U : 0U;
		}
		const uint32_t enhancedWidth = hasCompactGeometry
			? frame.CompactTiles->CaptureWidth *
				_activeInternalResolutionScale
			: frame.SourceWidth * _activeInternalResolutionScale;
		const uint32_t enhancedHeight = hasCompactGeometry
			? frame.CompactTiles->CaptureHeight *
				_activeInternalResolutionScale
			: frame.SourceHeight * _activeInternalResolutionScale;
		bool enhancedResourcesReady =
			enhancedPresentationRequested &&
			ConfigureEnhancedPresentation(enhancedWidth, enhancedHeight);
		if(_faceStreamMode != FaceStreamMode::Off && !_faceStreamSupported) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"BG face stream setup failed while configuring Enhanced Cuboids"
			);
		}
		if(enhancedPresentationRequested && !enhancedResourcesReady) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"Enhanced Cuboids resources are unavailable"
			);
			_optimizationStats.EnhancedFallbacks++;
			if(!_pathFailureLogged) {
				MessageManager::Log(
					"VoxelRenderer: Enhanced Cuboids is unavailable; "
					"Cuboids with FXAA remains active."
				);
				_pathFailureLogged = true;
			}
		}
		const bool primaryPipelineReady = _frameConstants != nullptr &&
			(hasCompactGeometry
				? _compactPipeline != nullptr &&
					_compactComputePipeline != nullptr &&
					_compactComputeConstants != nullptr
				: _instancedPipeline != nullptr &&
					_instancedResources != nullptr);
		const bool postprocessReady =
			(_activeAntiAliasingSamples == 1 &&
				_activeInternalResolutionScale == 1) ||
			(_fxaaPipeline != nullptr && _fxaaResources != nullptr &&
				_fxaaColorView != nullptr && _fxaaConstants != nullptr);
		if(!primaryPipelineReady || !postprocessReady || _modelPipeline == nullptr ||
			_modelResources == nullptr) {
			RecordRuntimeRendererRejection(
				RuntimeStage::TargetUnavailable,
				frame.FrameNumber
			);
			return false;
		}
		_context->InvalidateState();
		if(enhancedResourcesReady) {
			BeginEnhancedGpuTiming(frame.FrameNumber);
		}
		auto endPathTiming = [this](void*) {
			EndEnhancedGpuTiming(false);
		};
		std::unique_ptr<void, decltype(endPathTiming)> pathTimingGuard(
			static_cast<void*>(this), endPathTiming
		);
		_pathEffectiveQuality = BuildEnhancedQuality(
			frame.ActiveVisualEffects,
			frame.ActiveAdvancedLighting,
			frame.ActiveVolumetricLighting
		);
		if(enhancedPresentationRequested) {
			PathQualityStatusStorage& qualityStatus =
				GetPathQualityStatusStorage();
			qualityStatus.QualityMode.store(
				(uint32_t)PathQualityMode::Manual,
				std::memory_order_release
			);
			qualityStatus.EffectiveTier.store(
				(uint32_t)_pathEffectiveQuality.Tier,
				std::memory_order_release
			);
			qualityStatus.CurrentDenoisePasses.store(
				RequiresPresentationPass(VoxelPresentationPassGtaoFilter)
					? _pathEffectiveQuality.DenoisePasses
					: 0U,
				std::memory_order_relaxed
			);
			qualityStatus.CurrentBloomLevels.store(
				_pathEffectiveQuality.BloomLevels,
				std::memory_order_relaxed
			);
			qualityStatus.EffectiveLocalEmissiveLightsPerPixel.store(
				0,
				std::memory_order_relaxed
			);
			qualityStatus.MotionHistorySearchRadiusPixels.store(
				0,
				std::memory_order_relaxed
			);
			uint32_t featureFlags = 0;
			if(_pathEffectiveQuality.AdvancedLighting.
				AerialPerspectiveEnabled != 0) {
				featureFlags |= PathQualityFeatureAerialPerspective;
			}
			qualityStatus.EffectiveFeatureFlags.store(
				featureFlags,
				std::memory_order_relaxed
			);
		}
		size_t backgroundCount = 0;
		if(!frame.Generated.IsEmpty()) {
			size_t objectOffset = 0;
			size_t objectCount = 0;
			if(!frame.Generated.TryGetObjectRange(
				frame.InstanceCount,
				objectOffset,
				objectCount
			)) {
				return false;
			}
			backgroundCount = objectOffset;
		}
		const bool advertisedCompactObjects = hasCompactGeometry &&
			(frame.CompactTiles->Coverage & GpuTileFrameCoverageObject) != 0;
		const size_t anticipatedCompactLegacyCount = advertisedCompactObjects
			? 0
			: frame.InstanceCount - backgroundCount;
		const bool compactLegacyCapacityReady =
			EnsureLegacyInstanceCapacity(anticipatedCompactLegacyCount);
		if(!compactLegacyCapacityReady || !EnsureSourceVisibilityResources(
			sourceDepthHybrid ? _renderTargetWidth : 1,
			sourceDepthHybrid ? _renderTargetHeight : 1
		)) return false;
		{
			Diligent::MapHelper<FrameConstants> mappedConstants(_context, _frameConstants, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD);
			if(!mappedConstants) {
				return false;
			}
			mappedConstants->SourceWidth = (float)frame.SourceWidth;
			mappedConstants->SourceHeight = (float)frame.SourceHeight;
			mappedConstants->AspectRatio = (float)frame.ViewportWidth / (float)frame.ViewportHeight;
			constexpr float Pi = 3.14159265358979323846f;
			float yawRadians = frame.ActiveCamera.YawDegrees * Pi / 180.0f;
			float pitchRadians = frame.ActiveCamera.PitchDegrees * Pi / 180.0f;
			float yawSin = std::sin(yawRadians);
			float yawCos = std::cos(yawRadians);
			float pitchSin = std::sin(pitchRadians);
			float pitchCos = std::cos(pitchRadians);
			mappedConstants->TanHalfFieldOfView = std::tan(
				frame.ActiveCamera.FieldOfViewDegrees * Pi / 360.0f
			);
			mappedConstants->CameraPosition[0] =
				frame.ActiveCamera.TargetX + yawSin * pitchCos * frame.ActiveCamera.Distance;
			mappedConstants->CameraPosition[1] =
				frame.ActiveCamera.TargetY + yawCos * pitchCos * frame.ActiveCamera.Distance;
			mappedConstants->CameraPosition[2] =
				frame.ActiveCamera.TargetZ + pitchSin * frame.ActiveCamera.Distance;
			mappedConstants->NearPlane = frame.ActiveCamera.NearPlane;
			mappedConstants->CameraRight[0] = yawCos;
			mappedConstants->CameraRight[1] = -yawSin;
			mappedConstants->CameraRight[2] = 0.0f;
			mappedConstants->FarPlane = frame.ActiveCamera.FarPlane;
			mappedConstants->CameraUp[0] = -yawSin * pitchSin;
			mappedConstants->CameraUp[1] = -yawCos * pitchSin;
			mappedConstants->CameraUp[2] = pitchCos;
			mappedConstants->EdgeMode =
				(uint32_t)frame.ActiveEdgeMode;
			mappedConstants->CameraForward[0] = -yawSin * pitchCos;
			mappedConstants->CameraForward[1] = -yawCos * pitchCos;
			mappedConstants->CameraForward[2] = -pitchSin;
			mappedConstants->LightingState = frame.ActiveLighting;
			mappedConstants->RenderTargetWidth = _internalTargetWidth;
			mappedConstants->RenderTargetHeight = _internalTargetHeight;
			mappedConstants->VisibilityTraceWidth = enhancedResourcesReady
				? _pathTraceWidth
				: _internalTargetWidth;
			mappedConstants->VisibilityTraceHeight = enhancedResourcesReady
				? _pathTraceHeight
				: _internalTargetHeight;
			mappedConstants->SourceVisibilityRasterWidth =
				_sourceVisibilityWidth;
			mappedConstants->SourceVisibilityRasterHeight =
				_sourceVisibilityHeight;
			mappedConstants->SourceVisibilityRasterPadding[0] = 0;
			mappedConstants->SourceVisibilityRasterPadding[1] = 0;
			mappedConstants->VisualEffectsState =
				enhancedResourcesReady
					? _pathEffectiveQuality.Visual
					: frame.ActiveVisualEffects;
			mappedConstants->PathLook = frame.ActivePathLook;
			mappedConstants->EffectiveDiffuseBounce = 0;
			mappedConstants->EffectiveReflectionBounce = 0;
			mappedConstants->WorldAtmosphere =
				frame.ActiveWorldAtmosphere;
			mappedConstants->VisibilityOrdering =
				frame.ActiveVisibilityOrdering;
			mappedConstants->LayerOffsets = frame.ActiveLayerOffsets;
			mappedConstants->AdvancedLighting =
				frame.ActiveAdvancedLighting;
			mappedConstants->EmissionFlickerTextureReady =
				_emissionFlickerTextureReady ? 1U : 0U;
			const double emulatedFps =
				std::isfinite(frame.EmulatedFramesPerSecond) &&
				frame.EmulatedFramesPerSecond > 1.0
					? frame.EmulatedFramesPerSecond
					: 60.0;
			const double emulatedSeconds =
				(double)frame.FrameNumber / emulatedFps;
			mappedConstants->EmissionFlickerSpatialOffset[0] = 0.0f;
			mappedConstants->EmissionFlickerSpatialOffset[1] = 0.0f;
			mappedConstants->ReservedWorldAtmosphereOffset[0] = 0.0f;
			mappedConstants->ReservedWorldAtmosphereOffset[1] = 0.0f;
			mappedConstants->EmissionFlickerPhase = (float)std::fmod(
				emulatedSeconds * std::max(
					(double)frame.ActiveWorldAtmosphere.EmissionFlickerSpeedHz,
					0.0
				),
				1.0
			);
		}

		const float rasterScale = (float)_activeInternalResolutionScale;
		Diligent::Viewport viewport(
			(float)frame.ViewportX * rasterScale,
			(float)frame.ViewportY * rasterScale,
			(float)frame.ViewportWidth * rasterScale,
			(float)frame.ViewportHeight * rasterScale
		);
		Diligent::Viewport sourceVisibilityViewport(
			(float)frame.ViewportX,
			(float)frame.ViewportY,
			(float)frame.ViewportWidth,
			(float)frame.ViewportHeight
		);
		bool drewGeometry = false;
		if(enhancedResourcesReady && !BeginEnhancedSurfaceFrame(frame)) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"Enhanced Cuboids surface setup failed"
			);
			enhancedResourcesReady = false;
			_pathSurfaceActive = false;
			_optimizationStats.EnhancedFallbacks++;
		}
		if(!enhancedResourcesReady) {
			Diligent::ITextureView* drawTarget =
				(_activeAntiAliasingSamples > 1 ||
					_activeInternalResolutionScale > 1)
					? _fxaaColorView
					: _renderTargetView;
			Diligent::ITextureView* renderTargets[] = { drawTarget };
			_context->SetRenderTargets(
				1, renderTargets, _depthView,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			if(_activeAntiAliasingSamples > 1 ||
				_activeInternalResolutionScale > 1) {
				const float clearColor[4] = {};
				_context->ClearRenderTarget(
					drawTarget,
					clearColor,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
			}
			_context->ClearDepthStencil(
				_depthView, Diligent::CLEAR_DEPTH_FLAG, 1.0f, 0,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->SetViewports(
				1, &viewport, _internalTargetWidth, _internalTargetHeight
			);
		}
		bool compactDrew = false;
		const bool compactAccepted = hasCompactGeometry &&
			compactLegacyCapacityReady &&
			RenderCompactCuboids(frame, compactDrew);
		if(hasCompactGeometry && !compactAccepted) {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"compact mesh draw was rejected in favor of legacy geometry"
			);
		}
		drewGeometry = compactDrew;
		if(compactDrew && !compactAccepted) {
			if(_pathSurfaceActive) {
				_pathSurfaceActive = false;
				return false;
			}
			// A constant-buffer map can fail after an earlier density bucket was
			// submitted. Reset depth before either the legacy safety packet or the
			// caller's exact-2D restoration is used.
			_context->ClearDepthStencil(
				_depthView,
				Diligent::CLEAR_DEPTH_FLAG,
				1.0f,
				0,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
		}
		if(hasCompactGeometry && !compactAccepted && frame.InstanceCount == 0) {
			// The opt-in Compact producer no longer constructs a second 80-byte
			// instance stream. Report failure to Renderer so it redraws the exact
			// original frame over any partially submitted direct-target buckets.
			return false;
		}
		const bool compactCoversObjects = compactAccepted &&
			(frame.CompactTiles->Coverage &
				GpuTileFrameCoverageObject) != 0;
		size_t legacyFirstInstance = 0;
		size_t legacyInstanceCount = frame.InstanceCount;
		if(compactAccepted) {
			if(compactCoversObjects) {
				legacyInstanceCount = 0;
			} else {
				legacyFirstInstance = backgroundCount;
				legacyInstanceCount = frame.InstanceCount -
					backgroundCount;
			}
		}
		const size_t legacySourceOffset = legacyFirstInstance;
		legacyFirstInstance = 0;
		if(!EnsureLegacyInstanceCapacity(legacyInstanceCount)) {
			return false;
		}
		const uint64_t backgroundRevision =
			frame.Generated.BackgroundAttributeRevision;
		const bool fullLegacyPacket = !compactAccepted;
		const bool backgroundUploadRequired = fullLegacyPacket && (
			_uploadedInstanceCount == 0 ||
			_uploadedBackgroundInstanceCount != backgroundCount ||
			_uploadedBackgroundAttributeRevision != backgroundRevision
		);
		const bool repeatedFrame =
			_uploadedFrameNumber == frame.FrameNumber &&
			_uploadedInstanceCount == legacyInstanceCount &&
			(!fullLegacyPacket || !backgroundUploadRequired);
		const uint64_t potentialUploadBytes =
			(uint64_t)legacyInstanceCount * sizeof(GpuVoxelInstance);
		uint64_t uploadedBytes = 0;
		if(legacyInstanceCount == 0) {
			_uploadTelemetryReusedFrames++;
		} else if(!fullLegacyPacket || backgroundUploadRequired) {
			_context->UpdateBuffer(
				_instanceBuffer,
				0,
				potentialUploadBytes,
				frame.Instances + legacySourceOffset,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			uploadedBytes = potentialUploadBytes;
			_uploadTelemetryFullUpdates++;
		} else if(!repeatedFrame) {
			const size_t objectCount = frame.InstanceCount - backgroundCount;
			if(objectCount != 0) {
				const uint64_t objectOffset =
					(uint64_t)backgroundCount * sizeof(GpuVoxelInstance);
				const uint64_t objectBytes =
					(uint64_t)objectCount * sizeof(GpuVoxelInstance);
				_context->UpdateBuffer(
					_instanceBuffer,
					objectOffset,
					objectBytes,
					frame.Instances + backgroundCount,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				uploadedBytes = objectBytes;
			}
			_uploadTelemetryPartialUpdates++;
		} else {
			_uploadTelemetryReusedFrames++;
		}
		_uploadedFrameNumber = frame.FrameNumber;
		_uploadedBackgroundAttributeRevision = fullLegacyPacket
			? backgroundRevision
			: 0;
		_uploadedBackgroundInstanceCount = fullLegacyPacket
			? backgroundCount
			: 0;
		_uploadedInstanceCount = legacyInstanceCount;
		_uploadTelemetryFrames++;
		_uploadTelemetryBytes += uploadedBytes;
		_uploadTelemetryPotentialBytes += potentialUploadBytes;
		if(_uploadTelemetryFrames % 600 == 0) {
			std::vector<uint32_t> gpuTimes(
				_legacyGpuTimeUs.begin(),
				_legacyGpuTimeUs.begin() + _legacyGpuTimeSampleCount
			);
			std::sort(gpuTimes.begin(), gpuTimes.end());
			auto gpuPercentile = [&gpuTimes](size_t percent) {
				if(gpuTimes.empty()) return uint32_t(0);
				return gpuTimes[
					((gpuTimes.size() - 1) * percent) / 100
				];
			};
			const uint64_t savedBytes =
				_uploadTelemetryPotentialBytes >= _uploadTelemetryBytes
					? _uploadTelemetryPotentialBytes - _uploadTelemetryBytes
					: 0;
			MessageManager::LogDiagnostic(
				"VoxelRenderer Cuboids upload telemetry: frames=" +
				std::to_string(_uploadTelemetryFrames) +
				", uploaded=" + std::to_string(_uploadTelemetryBytes) +
				", avoided=" + std::to_string(savedBytes) +
				", average=" + std::to_string(
					_uploadTelemetryBytes / _uploadTelemetryFrames
				) + ", legacyCapacity=" + std::to_string(
					_instanceBufferCapacity * sizeof(GpuVoxelInstance)
				) + " bytes, full=" +
				std::to_string(_uploadTelemetryFullUpdates) +
				", partial=" + std::to_string(_uploadTelemetryPartialUpdates) +
				", reused=" + std::to_string(_uploadTelemetryReusedFrames) +
				", gpuUs=p50/" + std::to_string(gpuPercentile(50)) +
				" p95/" + std::to_string(gpuPercentile(95)) +
				" p99/" + std::to_string(gpuPercentile(99)) +
				" max/" +
				std::to_string(gpuTimes.empty() ? 0 : gpuTimes.back()) +
				", gpuQueryFailures=" +
				std::to_string(_legacyGpuQueryFailures) + "."
			);
		}
		if(sourceDepthHybrid && !compactAccepted) {
			const SourceVisibilityBlockBatch batch {
				_instanceBuffer,
				(Diligent::Uint32)legacyInstanceCount
			};
			if(!RunSourceVisibilityPrepass(
				frame,
				&batch,
				1,
				sourceVisibilityViewport
			)) return false;
			if(!_pathSurfaceActive) {
				Diligent::ITextureView* drawTarget =
					(_activeAntiAliasingSamples > 1 ||
						_activeInternalResolutionScale > 1)
						? _fxaaColorView
						: _renderTargetView;
				Diligent::ITextureView* renderTargets[] = { drawTarget };
				_context->SetRenderTargets(
					1,
					renderTargets,
					_depthView,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				_context->SetViewports(
					1,
					&viewport,
					_internalTargetWidth,
					_internalTargetHeight
				);
			}
		}
		if(legacyInstanceCount > 0) {
			CompactGpuTimingSlot* legacyGpuTiming =
				BeginLegacyGpuTiming(frame.FrameNumber);
			if(_pathSurfaceActive) {
				if(!DrawEnhancedBlockStream(
					frame,
					_instanceBuffer,
					(Diligent::Uint32)legacyInstanceCount,
					(Diligent::Uint32)legacyFirstInstance
				)) return false;
			} else {
				_context->SetPipelineState(_instancedPipeline);
				_context->CommitShaderResources(
					_instancedResources,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				Diligent::DrawAttribs draw(
					36,
					Diligent::DRAW_FLAG_VERIFY_ALL,
					(Diligent::Uint32)legacyInstanceCount,
					0,
					(Diligent::Uint32)legacyFirstInstance
				);
				_context->Draw(draw);
			}
			EndLegacyGpuTiming(legacyGpuTiming);
			drewGeometry = true;
		}
		if(frame.ModelSliceCount > 0) {
			const uint64_t profileRevision = GetModelAssetRevision();
			if(_modelAssetRevision != profileRevision) {
				ReleaseModelAssets();
				_modelAssetRevision = profileRevision;
			}
			_sortedModelSlices.assign(
				frame.ModelSlices,
				frame.ModelSlices + frame.ModelSliceCount
			);
			std::stable_sort(
				_sortedModelSlices.begin(),
				_sortedModelSlices.end(),
				[](const GpuModelSliceInstance& left, const GpuModelSliceInstance& right) {
					return left.AssetId < right.AssetId;
				}
			);
			_context->UpdateBuffer(
				_modelSliceBuffer,
				0,
				_sortedModelSlices.size() * sizeof(GpuModelSliceInstance),
				_sortedModelSlices.data(),
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			if(!_pathSurfaceActive) {
				_context->SetPipelineState(_modelPipeline);
			}
			uint64_t clippedVertexWork = 0;
			for(size_t first = 0; first < _sortedModelSlices.size();) {
				const uint64_t assetId = _sortedModelSlices[first].AssetId;
				size_t end = first + 1;
				while(end < _sortedModelSlices.size() &&
					_sortedModelSlices[end].AssetId == assetId) {
					end++;
				}
				ModelGpuAsset* asset = GetOrCreateModelAsset(assetId);
				if(asset != nullptr) {
					clippedVertexWork +=
						(uint64_t)asset->VertexCount * (uint64_t)(end - first);
					if(clippedVertexWork > MaxClippedModelVerticesPerFrame) {
						return false;
					}
					if(_pathSurfaceActive) {
						if(!DrawEnhancedModelBatch(
							frame,
							*asset,
							(Diligent::Uint32)first,
							(Diligent::Uint32)(end - first)
						)) return false;
						drewGeometry = true;
						first = end;
						continue;
					}
					Diligent::IShaderResourceVariable* vertices =
						_modelResources->GetVariableByName(
							Diligent::SHADER_TYPE_VERTEX,
							"g_ModelVertices"
						);
					Diligent::IShaderResourceVariable* texture =
						_modelResources->GetVariableByName(
							Diligent::SHADER_TYPE_PIXEL,
							"g_BaseColor"
						);
					if(vertices == nullptr || texture == nullptr) {
						return false;
					}
					vertices->Set(asset->Vertices->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE));
					texture->Set(asset->Texture->GetDefaultView(
						Diligent::TEXTURE_VIEW_SHADER_RESOURCE));
					_context->CommitShaderResources(
						_modelResources,
						Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
					);
					Diligent::DrawAttribs draw(
						asset->VertexCount,
						Diligent::DRAW_FLAG_VERIFY_ALL,
						(Diligent::Uint32)(end - first),
						0,
						(Diligent::Uint32)first
					);
					_context->Draw(draw);
					drewGeometry = true;
				} else {
					// Cuboids belonging to model-backed tiles are intentionally omitted.
					// If the GPU asset cannot be created, reject this visual packet so the
					// renderer can keep the original 2D safety path instead of a hole.
					return false;
				}
				first = end;
			}
		}
		if(!drewGeometry) {
			return false;
		}
		if(enhancedResourcesReady && _pathSurfaceActive) {
			MarkEnhancedGpuStage(EnhancedGpuStage::Raster);
		}
		const bool gtaoRequired = RequiresPresentationPass(
			VoxelPresentationPassGtao
		);
		const bool enhancedFrameReady = enhancedResourcesReady &&
			(!gtaoRequired || RenderGtao(frame));
		if(enhancedResourcesReady && !enhancedFrameReady) {
			_optimizationStats.EnhancedFallbacks++;
			_pathSurfaceActive = false;
			return false;
		}
		if(enhancedFrameReady) {
			if(!PresentEnhancedFrame(frame)) {
			_optimizationStats.EnhancedFallbacks++;
				return false;
			}
		} else if(_activeAntiAliasingSamples > 1 ||
			_activeInternalResolutionScale > 1) {
			const uint32_t fxaaMinX = std::min(
				frame.ViewportX,
				_renderTargetWidth
			);
			const uint32_t fxaaMinY = std::min(
				frame.ViewportY,
				_renderTargetHeight
			);
			const uint32_t fxaaMaxX = std::min(
				frame.ViewportX + frame.ViewportWidth,
				_renderTargetWidth
			);
			const uint32_t fxaaMaxY = std::min(
				frame.ViewportY + frame.ViewportHeight,
				_renderTargetHeight
			);
			if(fxaaMaxX <= fxaaMinX || fxaaMaxY <= fxaaMinY) {
				return false;
			}
			Diligent::ITextureView* presentationTargets[] = {
				_renderTargetView
			};
			_context->SetRenderTargets(
				1,
				presentationTargets,
				nullptr,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			const Diligent::Viewport presentationViewport(
				0.0f,
				0.0f,
				(float)_renderTargetWidth,
				(float)_renderTargetHeight
			);
			_context->SetViewports(
				1,
				&presentationViewport,
				_renderTargetWidth,
				_renderTargetHeight
			);
			const Diligent::Rect presentationScissor(
				(Diligent::Int32)fxaaMinX,
				(Diligent::Int32)fxaaMinY,
				(Diligent::Int32)fxaaMaxX,
				(Diligent::Int32)fxaaMaxY
			);
			_context->SetScissorRects(
				1,
				&presentationScissor,
				_renderTargetWidth,
				_renderTargetHeight
			);
			_context->SetPipelineState(_fxaaPipeline);
			_context->CommitShaderResources(
				_fxaaResources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			const Diligent::DrawAttribs fxaaDraw(
				3,
				Diligent::DRAW_FLAG_VERIFY_ALL
			);
			_context->Draw(fxaaDraw);
			if(_activeAntiAliasingSamples > 1) {
				_optimizationStats.FxaaPasses++;
			}
		}
		// Mesen presents its own swap chain, not a Diligent swap chain, so
		// release Diligent's per-frame dynamic allocations explicitly.
		_context->FinishFrame();
		uint64_t compactCuboidCount = 0;
		if(compactAccepted) {
			for(uint32_t density = 1;
				density <= GpuTileMaximumDensity; density++) {
				compactCuboidCount += (uint64_t)(
					_compactBackgroundRefCount[density - 1] +
					_compactObjectRefCount[density - 1]
				) * density * density;
			}
		}
		const uint64_t drawnCuboidCount = compactCuboidCount +
			legacyInstanceCount;
		RecordRuntimeDraw(
			frame.FrameNumber,
			(uint32_t)std::min<uint64_t>(
				UINT32_MAX,
				drawnCuboidCount + frame.ModelSliceCount
			)
		);
		if(!_drawLogged) {
			MessageManager::Log(
				"VoxelRenderer: drew " + std::to_string(drawnCuboidCount) +
				" instanced block cuboids and " +
				std::to_string(frame.ModelSliceCount) +
				" clipped GLB slices for frame " +
				std::to_string(frame.FrameNumber) + "."
			);
			MessageManager::DisplayMessage(
				"Voxel renderer",
				"Active: %1 cuboids, %2 GLB slices.",
				std::to_string(drawnCuboidCount),
				std::to_string(frame.ModelSliceCount)
			);
			_drawLogged = true;
		}
		return true;
	}
}
