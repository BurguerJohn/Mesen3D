#pragma once

#include "../Compact/GpuTileAssetRegistry.h"
#include "../Compact/GpuTileSceneTypes.h"
#include "../Runtime/VoxelRenderTypes.h"
#include "../Runtime/VoxelDevelopmentPolicy.h"
#include "../Runtime/VoxelPresentationStatus.h"
#include "../Runtime/EnhancedQualityPolicy.h"
#include "../Runtime/GpuTelemetryWindow.h"
#include "DiligentVoxelFaceStream.h"
#include "DiligentVoxelGpuTypes.h"
#include <cstddef>
#include <cstdint>
#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Buffer;
struct ID3D11Query;
struct ID3D11Texture2D;

namespace Diligent
{
	struct IRenderDevice;
	struct IDeviceContext;
	struct IShader;
	struct ITexture;
	struct ITextureView;
	struct IPipelineState;
	struct IShaderResourceBinding;
	struct IShaderResourceVariable;
	struct IBuffer;
	struct ISampler;
	struct Viewport;
}

namespace VoxelRenderer
{
	struct GpuOptimizationStats
	{
		uint64_t BackgroundExpansionPasses = 0;
		uint64_t ObjectExpansionPasses = 0;
		uint64_t FxaaPasses = 0;
		uint64_t GtaoPasses = 0;
		uint64_t EnhancedFallbacks = 0;
		uint64_t FaceStreamBuilds = 0;
		uint64_t FaceStreamReuses = 0;
		uint64_t FaceStreamFallbacks = 0;
		uint64_t FaceStreamDraws = 0;
	};

	class DiligentVoxelRenderer
	{
	private:
		enum class FaceStreamMode : uint8_t
		{
			Off,
			Shadow,
			On
		};

		struct CompactStreamGpuSlot
		{
			Diligent::IBuffer* Occurrences = nullptr;
			Diligent::IBuffer* References = nullptr;
			Diligent::IBuffer* ExpandedBlocks = nullptr;
			Diligent::IBuffer* FaceRecords = nullptr;
			Diligent::IBuffer* FaceIndirectArgs = nullptr;
			Diligent::IShaderResourceBinding* ComputeResources = nullptr;
			Diligent::IShaderResourceBinding* DrawResources = nullptr;
			uint64_t OccurrenceCapacityBytes = 0;
			uint64_t ReferenceCapacityBytes = 0;
			uint64_t ExpandedCapacityBytes = 0;
			uint64_t FaceRecordCapacityBytes = 0;
			uint64_t UploadedTopologyRevision = 0;
			uint64_t UploadedGeometryRevision = 0;
			uint64_t UploadedAppearanceRevision = 0;
			uint64_t ExpandedAppearanceRevision = 0;
			uint64_t FaceTopologyRevision = 0;
			uint64_t FaceGeometryRevision = 0;
			uint64_t FaceAssetGeneration = 0;
			uint64_t FaceAssetRevision = 0;
			uint64_t UploadedFrameNumber = 0;
			uint32_t ExpandedCount = 0;
			uint32_t FaceBlockCount = 0;
			uint32_t FaceCapacity = 0;
			bool FaceReady = false;
			bool AmbientOcclusionReady = false;
		};

		struct SourceVisibilityBlockBatch
		{
			Diligent::IBuffer* Blocks = nullptr;
			uint32_t Count = 0;
		};

		struct ModelGpuAsset
		{
			Diligent::IBuffer* Vertices = nullptr;
			Diligent::ITexture* Texture = nullptr;
			uint32_t VertexCount = 0;
			float Minimum[3] = {};
			float Maximum[3] = {};
			uint32_t AveragePackedColor = 0xFFFFFFFFU;
		};
		struct CompactGpuTimingSlot
		{
			ID3D11Query* Disjoint = nullptr;
			ID3D11Query* Start = nullptr;
			ID3D11Query* End = nullptr;
			ID3D11Query* RasterStatistics = nullptr;
			bool RasterStatisticsActive = false;
			bool Pending = false;
		};
		static constexpr uint32_t EnhancedGpuStageCount = 5;
		enum class EnhancedGpuStage : uint32_t
		{
			Expansion = 0,
			Raster = 1,
			Gtao = 2,
			Denoise = 3,
			BloomPresent = 4
		};
		struct EnhancedGpuTimingSlot
		{
			ID3D11Query* Disjoint = nullptr;
			ID3D11Query* Timestamps[EnhancedGpuStageCount + 1] = {};
			uint64_t FrameNumber = 0;
			uint32_t WrittenStages = 0;
			bool Pending = false;
			bool Valid = false;
		};
		enum class CompactSlotAvailability : uint8_t
		{
			Available,
			Busy,
			QueryFailure
		};
		ID3D11Device* _d3d11Device = nullptr;
		ID3D11DeviceContext* _d3d11Context = nullptr;
		Diligent::IRenderDevice* _device = nullptr;
		Diligent::IDeviceContext* _context = nullptr;
		Diligent::ITexture* _renderTarget = nullptr;
		Diligent::ITextureView* _renderTargetView = nullptr;
		Diligent::ITexture* _fxaaColorTexture = nullptr;
		Diligent::ITextureView* _fxaaColorView = nullptr;
		Diligent::IPipelineState* _fxaaPipeline = nullptr;
		Diligent::IShaderResourceBinding* _fxaaResources = nullptr;
		Diligent::ISampler* _fxaaSampler = nullptr;
		Diligent::IBuffer* _fxaaConstants = nullptr;
		Diligent::IPipelineState* _pathGtaoPipeline = nullptr;
		Diligent::IPipelineState* _pathGtaoDenoisePipeline = nullptr;
		Diligent::IPipelineState* _volumetricPipeline = nullptr;
		Diligent::IPipelineState* _volumetricFilterPipeline = nullptr;
		Diligent::IPipelineState* _pathComposePipeline = nullptr;
		Diligent::IPipelineState* _pathPresentPipeline = nullptr;
		Diligent::IPipelineState* _pathBloomExtractPipeline = nullptr;
		Diligent::IPipelineState* _pathBloomDownsamplePipeline = nullptr;
		Diligent::IPipelineState* _pathBloomUpsamplePipeline = nullptr;
		Diligent::IPipelineState* _pathBlockLinearPipeline = nullptr;
		Diligent::IPipelineState* _pathBlockGBufferPipeline = nullptr;
		Diligent::IPipelineState* _pathFaceLinearPipeline = nullptr;
		Diligent::IPipelineState* _pathFaceGBufferPipeline = nullptr;
		Diligent::IPipelineState* _pathModelLinearPipeline = nullptr;
		Diligent::IPipelineState* _pathModelGBufferPipeline = nullptr;
		Diligent::IPipelineState* _directionalShadowBlockPipeline = nullptr;
		Diligent::IPipelineState* _directionalShadowModelPipeline = nullptr;
		Diligent::IShaderResourceBinding* _pathGtaoResources = nullptr;
		Diligent::IShaderResourceBinding* _pathGtaoDenoiseResources = nullptr;
		Diligent::IShaderResourceBinding* _volumetricResources = nullptr;
		Diligent::IShaderResourceBinding* _volumetricFilterResources[2] = {};
		Diligent::IShaderResourceBinding* _pathComposeResources = nullptr;
		Diligent::IShaderResourceBinding* _pathPresentResources = nullptr;
		Diligent::IShaderResourceBinding* _pathBloomExtractResources = nullptr;
		Diligent::IShaderResourceBinding* _pathBloomDownsampleResources[2] = {};
		Diligent::IShaderResourceBinding* _pathBloomUpsampleResources[3] = {};
		Diligent::IShaderResourceBinding* _pathBlockLinearResources = nullptr;
		Diligent::IShaderResourceBinding* _pathBlockGBufferResources = nullptr;
		Diligent::IShaderResourceBinding* _pathFaceLinearResources = nullptr;
		Diligent::IShaderResourceBinding* _pathFaceGBufferResources = nullptr;
		Diligent::IShaderResourceBinding* _pathModelLinearResources = nullptr;
		Diligent::IShaderResourceBinding* _pathModelGBufferResources = nullptr;
		Diligent::IShaderResourceBinding* _directionalShadowBlockResources = nullptr;
		Diligent::IShaderResourceBinding* _directionalShadowModelResources = nullptr;
		Diligent::IBuffer* _gtaoConstants = nullptr;
		Diligent::IBuffer* _volumetricConstants = nullptr;
		Diligent::IBuffer* _pathPresentConstants = nullptr;
		Diligent::IBuffer* _directionalShadowConstants = nullptr;
		Diligent::ITexture* _pathRasterIndirect = nullptr;
		Diligent::ITexture* _pathRasterDirect = nullptr;
		Diligent::ITexture* _pathRasterUnoccluded = nullptr;
		Diligent::ITexture* _pathRasterDepth = nullptr;
		Diligent::ITexture* _pathGBufferPositionDepth = nullptr;
		Diligent::ITexture* _pathGBufferNormalRoughness = nullptr;
		Diligent::ITexture* _pathGBufferPresentationFactor = nullptr;
		Diligent::ITexture* _pathGBufferSurfaceData = nullptr;
		Diligent::ITexture* _pathGBufferDepth = nullptr;
		Diligent::ITexture* _gtaoRaw = nullptr;
		Diligent::ITexture* _gtaoScratch = nullptr;
		Diligent::ITexture* _gtaoFiltered = nullptr;
		Diligent::ITexture* _volumetricRaw = nullptr;
		Diligent::ITexture* _volumetricScratch = nullptr;
		Diligent::ITexture* _volumetricFiltered = nullptr;
		Diligent::ITexture* _pathBlueNoise = nullptr;
		Diligent::ITexture* _pathComposedHdr = nullptr;
		Diligent::ITexture* _directionalShadowDepth = nullptr;
		Diligent::ITexture* _pathBloomHalf = nullptr;
		Diligent::ITexture* _pathBloomQuarter = nullptr;
		Diligent::ITexture* _pathBloomEighth = nullptr;
		Diligent::ITexture* _pathBloomQuarterUpsampled = nullptr;
		Diligent::ITexture* _pathBloomFiltered = nullptr;
		Diligent::ISampler* _pathSampler = nullptr;
		uint32_t _pathTraceWidth = 0;
		uint32_t _pathTraceHeight = 0;
		uint32_t _pathRasterWidth = 0;
		uint32_t _pathRasterHeight = 0;
		uint32_t _pathRequiredPasses = 0;
		bool _pathSurfaceActive = false;
		bool _pathFailureLogged = false;
		bool _volumetricAvailable = false;
		bool _volumetricFrameReady = false;
		bool _volumetricFailureLogged = false;
		ProfileRuntimeMode _runtimeMode = ProfileRuntimeMode::Production;
		EffectiveEnhancedQuality _pathEffectiveQuality = {};
		PathQualitySettings _pathQualitySettings = {};
		std::array<EnhancedGpuTimingSlot, 8> _enhancedGpuTiming = {};
		EnhancedGpuTimingSlot* _activeEnhancedGpuTiming = nullptr;
		uint64_t _enhancedTimingQueryFailures = 0;
		GpuTelemetryWindow<512> _enhancedGpuTimeUs;
		std::array<GpuTelemetryWindow<512>, EnhancedGpuStageCount>
			_enhancedStageGpuTimeUs = {};
		uint64_t _pathBoundedBytes = 0;
		std::array<Diligent::IShaderResourceVariable*, 4>
			_pathGtaoTextureVariables = {};
		std::array<Diligent::IShaderResourceVariable*, 5>
			_pathGtaoDenoiseTextureVariables = {};
		std::array<Diligent::IShaderResourceVariable*, 5>
			_pathComposeTextureVariables = {};
		std::array<Diligent::IShaderResourceVariable*, 2>
			_pathPresentTextureVariables = {};
		Diligent::IShaderResourceVariable* _pathBlockLinearBlocksVariable = nullptr;
		Diligent::IShaderResourceVariable* _pathBlockGBufferBlocksVariable = nullptr;
		Diligent::IShaderResourceVariable* _pathModelLinearVerticesVariable = nullptr;
		Diligent::IShaderResourceVariable* _pathModelLinearTextureVariable = nullptr;
		Diligent::IShaderResourceVariable* _pathModelGBufferVerticesVariable = nullptr;
		Diligent::IShaderResourceVariable* _pathModelGBufferTextureVariable = nullptr;
		Diligent::IShaderResourceVariable* _pathPresentBloomVariable = nullptr;
		Diligent::IShaderResourceVariable* _directionalShadowBlocksVariable = nullptr;
		Diligent::IShaderResourceVariable* _directionalShadowModelVerticesVariable = nullptr;
		Diligent::IShaderResourceVariable* _directionalShadowModelTextureVariable = nullptr;
		Diligent::IShaderResourceVariable* _pathComposeShadowMapVariable = nullptr;
		BackendDetails::GpuDirectionalShadowConstants _directionalShadowState = {};
		bool _directionalShadowFrameActive = false;
		Diligent::ITexture* _depthTexture = nullptr;
		Diligent::ITextureView* _depthView = nullptr;
		Diligent::IPipelineState* _sourceVisibilityClearPipeline = nullptr;
		Diligent::IShaderResourceBinding* _sourceVisibilityClearResources = nullptr;
		Diligent::IPipelineState* _sourceVisibilityBlockPipeline = nullptr;
		Diligent::IShaderResourceBinding* _sourceVisibilityBlockResources = nullptr;
		Diligent::IPipelineState* _sourceVisibilityModelPipeline = nullptr;
		Diligent::IShaderResourceBinding* _sourceVisibilityModelResources = nullptr;
		Diligent::IBuffer* _sourceVisibilityBuffer = nullptr;
		Diligent::IBuffer* _sourceVisibilityConstants = nullptr;
		uint64_t _sourceVisibilityCapacity = 0;
		uint32_t _sourceVisibilityWidth = 0;
		uint32_t _sourceVisibilityHeight = 0;
		Diligent::IPipelineState* _instancedPipeline = nullptr;
		Diligent::IShaderResourceBinding* _instancedResources = nullptr;
		Diligent::IBuffer* _instanceBuffer = nullptr;
		uint64_t _instanceBufferCapacity = 0;
		Diligent::IBuffer* _frameConstants = nullptr;
		Diligent::IPipelineState* _compactPipeline = nullptr;
		Diligent::IPipelineState* _compactComputePipeline = nullptr;
		Diligent::IPipelineState* _compactFacePipeline = nullptr;
		Diligent::IPipelineState* _faceCountPipeline = nullptr;
		Diligent::IPipelineState* _faceScanPipeline = nullptr;
		Diligent::IPipelineState* _faceScanAddPipeline = nullptr;
		Diligent::IPipelineState* _faceScatterPipeline = nullptr;
		Diligent::IPipelineState* _faceArgsPipeline = nullptr;
		Diligent::IShaderResourceBinding* _compactFaceResources = nullptr;
		Diligent::IShaderResourceBinding* _faceCountResources = nullptr;
		Diligent::IShaderResourceBinding* _faceScanResources = nullptr;
		Diligent::IShaderResourceBinding* _faceScanAddResources = nullptr;
		Diligent::IShaderResourceBinding* _faceScatterResources = nullptr;
		Diligent::IShaderResourceBinding* _faceArgsResources = nullptr;
		Diligent::IBuffer* _compactComputeConstants = nullptr;
		Diligent::IBuffer* _faceStreamConstants = nullptr;
		Diligent::IBuffer* _faceScratch[2] = {};
		uint64_t _faceScratchCapacityBytes = 0;
		Diligent::IBuffer* _compactAssetHeaders = nullptr;
		Diligent::IBuffer* _compactDepths = nullptr;
		Diligent::IBuffer* _compactMaterials = nullptr;
		Diligent::IBuffer* _compactColorLookup = nullptr;
		uint64_t _compactAssetHeaderCapacityBytes = 0;
		uint64_t _compactDepthCapacityBytes = 0;
		uint64_t _compactMaterialCapacityBytes = 0;
		uint64_t _compactColorCapacityBytes = 0;
		uint64_t _compactUploadedAssetGeneration = 0;
		uint64_t _compactUploadedAssetRevision = 0;
		uint64_t _compactUploadedColorRevision = 0;
		uint64_t _compactValidatedAssetGeneration = 0;
		uint64_t _compactValidatedAssetRevision = 0;
		std::shared_ptr<const GpuTileStreamPacket>
			_compactValidatedBackground;
		uint64_t _compactValidatedBackgroundTopologyRevision = 0;
		uint64_t _compactValidatedBackgroundGeometryRevision = 0;
		uint64_t _compactValidatedBackgroundAppearanceRevision = 0;
		uint64_t _compactValidatedBackgroundAssetGeneration = 0;
		uint64_t _compactValidatedBackgroundAssetRevision = 0;
		uint64_t _compactBackgroundValidationPasses = 0;
		uint64_t _compactBackgroundValidationReuses = 0;
		uint64_t _compactValidationMicroseconds = 0;
		uint64_t _compactMaximumValidationMicroseconds = 0;
		std::vector<uint32_t> _compactUploadedHeaderRevisions;
		std::vector<uint32_t> _compactDirtyHeaderIndices;
		std::vector<uint32_t> _compactDirtyDepthBases;
		std::vector<uint32_t> _compactDirtyMaterialBases;
		std::vector<uint64_t> _compactValidationMasks;
		CompactStreamGpuSlot _compactBackground;
		CompactStreamGpuSlot _compactObjects[3];
		uint32_t _compactObjectSlot = 0;
		std::vector<GpuVoxelRef> _compactBackgroundReferences;
		std::vector<GpuVoxelRef> _compactObjectReferences;
		uint32_t _compactBackgroundRefBase[GpuTileMaximumDensity] = {};
		uint32_t _compactObjectRefBase[GpuTileMaximumDensity] = {};
		uint32_t _compactBackgroundRefCount[GpuTileMaximumDensity] = {};
		uint32_t _compactObjectRefCount[GpuTileMaximumDensity] = {};
		uint64_t _compactUploadFrames = 0;
		uint64_t _compactUploadBytes = 0;
		uint64_t _compactBgReuseFrames = 0;
		uint64_t _compactFallbackFrames = 0;
		std::array<uint64_t, 8> _compactFallbackReasons = {};
		uint64_t _compactDirtyAssetRanges = 0;
		uint64_t _compactPrepareUploadMicroseconds = 0;
		uint64_t _compactMaximumPrepareUploadMicroseconds = 0;
		ID3D11Query* _compactObjectFences[3] = {};
		bool _compactObjectFencePending[3] = {};
		std::array<CompactGpuTimingSlot, 4> _compactGpuTiming = {};
		std::array<uint32_t, 512> _compactGpuTimeUs = {};
		size_t _compactGpuTimeSampleCount = 0;
		size_t _compactGpuTimeSampleIndex = 0;
		uint64_t _compactBusyObjectSlotFrames = 0;
		uint64_t _compactQueryFailures = 0;
		GpuTelemetryWindow<512> _compactVsInvocations;
		GpuTelemetryWindow<512> _compactPsInvocations;
		GpuTelemetryWindow<512> _compactIaPrimitives;
		GpuTelemetryWindow<512> _compactClipperPrimitives;
		bool _compactFeatureEnabled = false;
		FaceStreamMode _faceStreamMode = FaceStreamMode::Off;
		bool _faceStreamSupported = false;
		bool _faceStreamFailureLogged = false;
		std::array<CompactGpuTimingSlot, 4> _legacyGpuTiming = {};
		std::array<uint32_t, 512> _legacyGpuTimeUs = {};
		size_t _legacyGpuTimeSampleCount = 0;
		size_t _legacyGpuTimeSampleIndex = 0;
		uint64_t _legacyGpuQueryFailures = 0;
		bool _gpuTelemetryEnabled = false;
		bool _enhancedGpuTelemetryEnabled = false;
		Diligent::IPipelineState* _modelPipeline = nullptr;
		Diligent::IShaderResourceBinding* _modelResources = nullptr;
		Diligent::IBuffer* _modelSliceBuffer = nullptr;
		Diligent::ISampler* _modelSampler = nullptr;
		Diligent::ITexture* _emissionFlickerNoise = nullptr;
		Diligent::ISampler* _emissionFlickerSampler = nullptr;
		bool _emissionFlickerTextureReady = false;
		bool _emissionFlickerFailureLogged = false;
		std::unordered_map<uint64_t, ModelGpuAsset> _modelGpuAssets;
		std::vector<GpuModelSliceInstance> _sortedModelSlices;
		uint64_t _modelAssetRevision = 0;
		uint32_t _renderTargetWidth = 0;
		uint32_t _renderTargetHeight = 0;
		uint32_t _renderTargetFormat = 0;
		uint32_t _requestedAntiAliasingSamples = 0;
		uint32_t _activeAntiAliasingSamples = 1;
		uint32_t _requestedInternalResolutionScale = 0;
		uint32_t _activeInternalResolutionScale = 1;
		DownsampleFilter _activeDownsampleFilter = DownsampleFilter::Box;
		uint32_t _internalTargetWidth = 0;
		uint32_t _internalTargetHeight = 0;
		uint64_t _uploadedFrameNumber = 0;
		uint64_t _uploadedBackgroundAttributeRevision = 0;
		size_t _uploadedBackgroundInstanceCount = 0;
		size_t _uploadedInstanceCount = 0;
		uint64_t _uploadTelemetryFrames = 0;
		uint64_t _uploadTelemetryBytes = 0;
		uint64_t _uploadTelemetryPotentialBytes = 0;
		uint64_t _uploadTelemetryFullUpdates = 0;
		uint64_t _uploadTelemetryPartialUpdates = 0;
		uint64_t _uploadTelemetryReusedFrames = 0;
		GpuOptimizationStats _optimizationStats = {};
		bool _drawLogged = false;

		bool RequiresPresentationPass(VoxelPresentationRequiredPass pass) const
		{
			return HasVoxelPresentationPass(_pathRequiredPasses, pass);
		}

		void ReleaseRenderTarget();
		void ReleaseAntiAliasingTargets();
		void ReleaseEnhancedPresentation();
		void ReleasePipeline();
		void ReleaseCompactPipeline();
		void ReleaseFaceStream();
		void ReleaseModelAssets();
		bool CreatePipeline();
		bool CreateSourceVisibilityBlockPipeline(
			Diligent::IShader* vertexShader,
			Diligent::IShader* prepassPixelShader,
			Diligent::IShader* clearComputeShader
		);
		bool CreateSourceVisibilityModelPipeline(
			Diligent::IShader* vertexShader,
			Diligent::IShader* prepassPixelShader
		);
		bool EnsureSourceVisibilityResources(uint32_t width, uint32_t height);
		bool BindSourceVisibilityReadResources();
		bool RunSourceVisibilityPrepass(
			const FrameView& frame,
			const SourceVisibilityBlockBatch* blockBatches,
			size_t blockBatchCount,
			const Diligent::Viewport& viewport
		);
		bool CreateEmissionFlickerResources();
		bool EnsureLegacyInstanceCapacity(size_t requiredInstances);
		bool CreateCompactPipeline(Diligent::IShader* sharedPixelShader);
		bool CreateFxaaPipeline();
		bool ConfigureEnhancedPresentation(uint32_t width, uint32_t height);
		bool BindEnhancedPresentationResources();
		bool BeginEnhancedSurfaceFrame(const FrameView& frame);
		bool DrawEnhancedBlockStream(
			const FrameView& frame,
			Diligent::IBuffer* blocks,
			uint32_t count,
			uint32_t firstInstance = 0
		);
		bool DrawEnhancedFaceStream(
			const FrameView& frame,
			Diligent::IBuffer* blocks,
			Diligent::IBuffer* faceRecords,
			Diligent::IBuffer* indirectArgs
		);
		bool EnsureBackgroundFaceStreamCapacity(uint32_t blockCount);
		bool BuildBackgroundFaceStream(uint32_t blockCount);
		bool BindFaceStreamBuildResources(
			Diligent::IShaderResourceBinding* resources,
			Diligent::IBuffer* blocks,
			Diligent::IBuffer* input,
			Diligent::IBuffer* output,
			Diligent::IBuffer* records,
			Diligent::IBuffer* indirectArgs
		);
		bool DrawEnhancedModelBatch(
			const FrameView& frame,
			ModelGpuAsset& asset,
			uint32_t firstInstance,
			uint32_t instanceCount
		);
		bool DrawDirectionalShadowBlocks(
			Diligent::IBuffer* blocks,
			uint32_t count,
			uint32_t firstInstance = 0
		);
		bool DrawDirectionalShadowModelBatch(
			ModelGpuAsset& asset,
			uint32_t firstInstance,
			uint32_t instanceCount
		);
		bool RenderGtao(const FrameView& frame);
		bool RenderEnhancedVolumetric(const FrameView& frame);
		bool ComposeEnhancedFrame(const FrameView& frame);
		bool PresentEnhancedFrame(const FrameView& frame);
		bool RenderEnhancedBloom(const FrameView& frame);
		bool CreateEnhancedGpuTimingQueries();
		void ReleaseEnhancedGpuTimingQueries();
		EnhancedGpuTimingSlot* BeginEnhancedGpuTiming(uint64_t frameNumber);
		void MarkEnhancedGpuStage(EnhancedGpuStage stage);
		void EndEnhancedGpuTiming(bool valid);
		void RecordEnhancedGpuTelemetrySample(
			uint32_t totalMicroseconds,
			const std::array<uint32_t, EnhancedGpuStageCount>& stageMicroseconds
		);
		bool CreateCompactQueries();
		void ReleaseCompactQueries();
		CompactSlotAvailability PollCompactObjectSlot(uint32_t slotIndex);
		void FinishCompactObjectSlot(uint32_t slotIndex);
		CompactGpuTimingSlot* BeginCompactGpuTiming(uint64_t frameNumber);
		void EndCompactGpuTiming(CompactGpuTimingSlot* slot);
		bool CreateLegacyGpuTimingQueries();
		void ReleaseLegacyGpuTimingQueries();
		CompactGpuTimingSlot* BeginLegacyGpuTiming(uint64_t frameNumber);
		void EndLegacyGpuTiming(CompactGpuTimingSlot* slot);
		bool RenderCompactCuboids(const FrameView& frame, bool& drewGeometry);
		bool CreateModelPipeline();
		ModelGpuAsset* GetOrCreateModelAsset(uint64_t assetId);
		bool ConfigureAntiAliasing(
			uint32_t requestedSamples,
			const SupersamplingSettings& supersampling
		);

	public:
		DiligentVoxelRenderer() = default;
		~DiligentVoxelRenderer();

		DiligentVoxelRenderer(const DiligentVoxelRenderer&) = delete;
		DiligentVoxelRenderer& operator=(const DiligentVoxelRenderer&) = delete;

		bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context);
		bool SetRenderTarget(ID3D11Texture2D* renderTarget);
		void Shutdown();
		bool IsReady() const { return _device != nullptr && _context != nullptr; }
		Capabilities GetCapabilities() const;
		GpuOptimizationStats GetOptimizationStats() const
		{
			return _optimizationStats;
		}
		bool Render(const FrameView& frame, RenderPath path);
	};
}
