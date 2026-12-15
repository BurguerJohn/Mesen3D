#include "Common.h"
#include "DiligentVoxelRenderer.h"
#include "DiligentVoxelBufferPolicy.h"
#include "DiligentVoxelGpuTypes.h"
#include "DiligentVoxelMemoryTelemetry.h"
#include "DiligentVoxelShaderSources.h"
#include "DiligentVoxelPrecompiledDeviceProxy.h"
#include "../Profile/VoxelProfileSettings.h"
#include "../Runtime/VoxelPathQualityStatus.h"
#include "../Runtime/VoxelRuntimeStatus.h"
#include "Core/Shared/MessageManager.h"
#include "External/DiligentCore/Graphics/GraphicsEngineD3D11/interface/RenderDeviceD3D11.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Shader.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "External/DiligentCore/Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "External/DiligentCore/Common/interface/RefCntAutoPtr.hpp"

#include <d3d11.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

using VoxelRenderer::BackendDetails::FrameConstants;
using VoxelRenderer::BackendDetails::GpuPostprocessConstants;
using VoxelRenderer::BackendDetails::LogRendererMemoryStage;
using VoxelRenderer::BackendDetails::MaxModelSlices;
using VoxelRenderer::BackendDetails::MaxVoxelInstances;
using VoxelRenderer::BackendShaders::FxaaShader;
using VoxelRenderer::BackendShaders::InstancedVoxelShader;
using VoxelRenderer::BackendShaders::ModelSliceShader;

namespace VoxelRenderer
{
	void DiligentVoxelRenderer::ReleaseRenderTarget()
	{
		SetRuntimeTargetReady(false);
		if(_context != nullptr) {
			_context->SetRenderTargets(0, nullptr, nullptr, Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE);
		}
		_renderTargetView = nullptr;
		ReleaseAntiAliasingTargets();
		if(_renderTarget != nullptr) {
			_renderTarget->Release();
			_renderTarget = nullptr;
		}
		_renderTargetWidth = 0;
		_renderTargetHeight = 0;
		_requestedAntiAliasingSamples = 0;
		_requestedInternalResolutionScale = 0;
		_internalTargetWidth = 0;
		_internalTargetHeight = 0;
	}

	void DiligentVoxelRenderer::ReleaseAntiAliasingTargets()
	{
		// Recreate the presentation binding together with the post-process target.
		// Compute pipelines and reusable render textures remain pooled,
		// avoiding repeated shader compilation and driver-cache growth when the
		// profile toggle or swap-chain target changes.
		if(_pathPresentResources != nullptr) {
			_pathPresentResources->Release();
			_pathPresentResources = nullptr;
		}
		_pathPresentTextureVariables.fill(nullptr);
		_pathPresentBloomVariable = nullptr;
		_fxaaColorView = nullptr;
		_depthView = nullptr;
		if(_fxaaResources != nullptr) {
			_fxaaResources->Release();
			_fxaaResources = nullptr;
		}
		if(_fxaaColorTexture != nullptr) {
			_fxaaColorTexture->Release();
			_fxaaColorTexture = nullptr;
		}
		if(_depthTexture != nullptr) {
			_depthTexture->Release();
			_depthTexture = nullptr;
		}
	}

	void DiligentVoxelRenderer::ReleaseEnhancedPresentation()
	{
		auto releaseObject = [](auto*& object) {
			if(object != nullptr) {
				object->Release();
				object = nullptr;
			}
		};
		ReleaseEnhancedGpuTimingQueries();
		releaseObject(_pathGtaoResources);
		releaseObject(_pathGtaoDenoiseResources);
		releaseObject(_volumetricResources);
		for(auto*& resources : _volumetricFilterResources) {
			releaseObject(resources);
		}
		releaseObject(_pathComposeResources);
		releaseObject(_pathPresentResources);
		releaseObject(_pathBloomExtractResources);
		for(auto*& resources : _pathBloomDownsampleResources) {
			releaseObject(resources);
		}
		for(auto*& resources : _pathBloomUpsampleResources) {
			releaseObject(resources);
		}
		releaseObject(_pathBlockLinearResources);
		releaseObject(_pathBlockGBufferResources);
		releaseObject(_pathFaceLinearResources);
		releaseObject(_pathFaceGBufferResources);
		releaseObject(_pathModelLinearResources);
		releaseObject(_pathModelGBufferResources);
		releaseObject(_directionalShadowBlockResources);
		releaseObject(_directionalShadowModelResources);
		releaseObject(_pathGtaoPipeline);
		releaseObject(_pathGtaoDenoisePipeline);
		releaseObject(_volumetricPipeline);
		releaseObject(_volumetricFilterPipeline);
		releaseObject(_pathComposePipeline);
		releaseObject(_pathPresentPipeline);
		releaseObject(_pathBloomExtractPipeline);
		releaseObject(_pathBloomDownsamplePipeline);
		releaseObject(_pathBloomUpsamplePipeline);
		releaseObject(_pathBlockLinearPipeline);
		releaseObject(_pathBlockGBufferPipeline);
		releaseObject(_pathFaceLinearPipeline);
		releaseObject(_pathFaceGBufferPipeline);
		releaseObject(_pathModelLinearPipeline);
		releaseObject(_pathModelGBufferPipeline);
		releaseObject(_directionalShadowBlockPipeline);
		releaseObject(_directionalShadowModelPipeline);
		releaseObject(_gtaoConstants);
		releaseObject(_volumetricConstants);
		releaseObject(_pathPresentConstants);
		releaseObject(_directionalShadowConstants);
		releaseObject(_pathRasterIndirect);
		releaseObject(_pathRasterDirect);
		releaseObject(_pathRasterUnoccluded);
		releaseObject(_pathRasterDepth);
		releaseObject(_pathGBufferDepth);
		releaseObject(_pathGBufferPositionDepth);
		releaseObject(_pathGBufferNormalRoughness);
		releaseObject(_pathGBufferPresentationFactor);
		releaseObject(_pathGBufferSurfaceData);
		releaseObject(_gtaoRaw);
		releaseObject(_gtaoScratch);
		releaseObject(_gtaoFiltered);
		releaseObject(_volumetricRaw);
		releaseObject(_volumetricScratch);
		releaseObject(_volumetricFiltered);
		releaseObject(_pathBlueNoise);
		releaseObject(_pathComposedHdr);
		releaseObject(_directionalShadowDepth);
		releaseObject(_pathBloomHalf);
		releaseObject(_pathBloomQuarter);
		releaseObject(_pathBloomEighth);
		releaseObject(_pathBloomQuarterUpsampled);
		releaseObject(_pathBloomFiltered);
		releaseObject(_pathSampler);
		_pathGtaoTextureVariables.fill(nullptr);
		_pathGtaoDenoiseTextureVariables.fill(nullptr);
		_pathComposeTextureVariables.fill(nullptr);
		_pathPresentTextureVariables.fill(nullptr);
		_pathBlockLinearBlocksVariable = nullptr;
		_pathBlockGBufferBlocksVariable = nullptr;
		_pathModelLinearVerticesVariable = nullptr;
		_pathModelLinearTextureVariable = nullptr;
		_pathModelGBufferVerticesVariable = nullptr;
		_pathModelGBufferTextureVariable = nullptr;
		_pathPresentBloomVariable = nullptr;
		_directionalShadowBlocksVariable = nullptr;
		_directionalShadowModelVerticesVariable = nullptr;
		_directionalShadowModelTextureVariable = nullptr;
		_pathComposeShadowMapVariable = nullptr;
		_directionalShadowFrameActive = false;
		_volumetricAvailable = false;
		_volumetricFrameReady = false;
		_volumetricFailureLogged = false;
		_pathTraceWidth = 0;
		_pathTraceHeight = 0;
		_pathRasterWidth = 0;
		_pathRasterHeight = 0;
		_pathBoundedBytes = 0;
		_pathSurfaceActive = false;
	}

	void DiligentVoxelRenderer::ReleasePipeline()
	{
		ReleaseEnhancedPresentation();
		ReleaseCompactPipeline();
		ReleaseModelAssets();
		if(_fxaaResources != nullptr) {
			_fxaaResources->Release();
			_fxaaResources = nullptr;
		}
		if(_fxaaPipeline != nullptr) {
			_fxaaPipeline->Release();
			_fxaaPipeline = nullptr;
		}
		if(_fxaaSampler != nullptr) {
			_fxaaSampler->Release();
			_fxaaSampler = nullptr;
		}
		if(_fxaaConstants != nullptr) {
			_fxaaConstants->Release();
			_fxaaConstants = nullptr;
		}
		if(_modelResources != nullptr) {
			_modelResources->Release();
			_modelResources = nullptr;
		}
		if(_modelPipeline != nullptr) {
			_modelPipeline->Release();
			_modelPipeline = nullptr;
		}
		if(_modelSliceBuffer != nullptr) {
			_modelSliceBuffer->Release();
			_modelSliceBuffer = nullptr;
		}
		if(_modelSampler != nullptr) {
			_modelSampler->Release();
			_modelSampler = nullptr;
		}
		if(_emissionFlickerNoise != nullptr) {
			_emissionFlickerNoise->Release();
			_emissionFlickerNoise = nullptr;
		}
		if(_emissionFlickerSampler != nullptr) {
			_emissionFlickerSampler->Release();
			_emissionFlickerSampler = nullptr;
		}
		_emissionFlickerTextureReady = false;
		auto releaseSourceVisibility = [](auto*& object) {
			if(object != nullptr) {
				object->Release();
				object = nullptr;
			}
		};
		releaseSourceVisibility(_sourceVisibilityClearResources);
		releaseSourceVisibility(_sourceVisibilityBlockResources);
		releaseSourceVisibility(_sourceVisibilityModelResources);
		releaseSourceVisibility(_sourceVisibilityClearPipeline);
		releaseSourceVisibility(_sourceVisibilityBlockPipeline);
		releaseSourceVisibility(_sourceVisibilityModelPipeline);
		releaseSourceVisibility(_sourceVisibilityBuffer);
		releaseSourceVisibility(_sourceVisibilityConstants);
		_sourceVisibilityCapacity = 0;
		_sourceVisibilityWidth = 0;
		_sourceVisibilityHeight = 0;
		if(_instancedResources != nullptr) {
			_instancedResources->Release();
			_instancedResources = nullptr;
		}
		if(_instancedPipeline != nullptr) {
			_instancedPipeline->Release();
			_instancedPipeline = nullptr;
		}
		if(_frameConstants != nullptr) {
			_frameConstants->Release();
			_frameConstants = nullptr;
		}
		if(_instanceBuffer != nullptr) {
			_instanceBuffer->Release();
			_instanceBuffer = nullptr;
		}
		_instanceBufferCapacity = 0;
		_uploadedFrameNumber = 0;
		_uploadedBackgroundAttributeRevision = 0;
		_uploadedBackgroundInstanceCount = 0;
		_uploadedInstanceCount = 0;
		_uploadTelemetryFrames = 0;
		_uploadTelemetryBytes = 0;
		_uploadTelemetryPotentialBytes = 0;
		_uploadTelemetryFullUpdates = 0;
		_uploadTelemetryPartialUpdates = 0;
		_uploadTelemetryReusedFrames = 0;
	}

	void DiligentVoxelRenderer::ReleaseFaceStream()
	{
		auto release = [](auto*& object) {
			if(object != nullptr) object->Release();
			object = nullptr;
		};
		release(_compactBackground.FaceRecords);
		release(_compactBackground.FaceIndirectArgs);
		_compactBackground.FaceRecordCapacityBytes = 0;
		_compactBackground.FaceBlockCount = 0;
		_compactBackground.FaceCapacity = 0;
		_compactBackground.FaceReady = false;
		_compactBackground.FaceTopologyRevision = 0;
		_compactBackground.FaceGeometryRevision = 0;
		_compactBackground.FaceAssetGeneration = 0;
		_compactBackground.FaceAssetRevision = 0;
		for(Diligent::IBuffer*& scratch : _faceScratch) release(scratch);
		_faceScratchCapacityBytes = 0;
		release(_faceStreamConstants);
		release(_compactFaceResources);
		release(_faceCountResources);
		release(_faceScanResources);
		release(_faceScanAddResources);
		release(_faceScatterResources);
		release(_faceArgsResources);
		release(_compactFacePipeline);
		release(_faceCountPipeline);
		release(_faceScanPipeline);
		release(_faceScanAddPipeline);
		release(_faceScatterPipeline);
		release(_faceArgsPipeline);
	}

	void DiligentVoxelRenderer::ReleaseCompactPipeline()
	{
		ReleaseFaceStream();
		auto releaseBuffer = [](Diligent::IBuffer*& buffer) {
			if(buffer != nullptr) {
				buffer->Release();
				buffer = nullptr;
			}
		};
		auto releaseSlot = [&](CompactStreamGpuSlot& slot) {
			if(slot.ComputeResources != nullptr) {
				slot.ComputeResources->Release();
			}
			if(slot.DrawResources != nullptr) {
				slot.DrawResources->Release();
			}
			releaseBuffer(slot.Occurrences);
			releaseBuffer(slot.References);
			releaseBuffer(slot.ExpandedBlocks);
			slot = {};
		};
		releaseSlot(_compactBackground);
		for(CompactStreamGpuSlot& slot : _compactObjects) {
			releaseSlot(slot);
		}
		releaseBuffer(_compactAssetHeaders);
		releaseBuffer(_compactDepths);
		releaseBuffer(_compactMaterials);
		releaseBuffer(_compactColorLookup);
		releaseBuffer(_compactComputeConstants);
		if(_compactComputePipeline != nullptr) {
			_compactComputePipeline->Release();
			_compactComputePipeline = nullptr;
		}
		if(_compactPipeline != nullptr) {
			_compactPipeline->Release();
			_compactPipeline = nullptr;
		}
		_compactAssetHeaderCapacityBytes = 0;
		_compactDepthCapacityBytes = 0;
		_compactMaterialCapacityBytes = 0;
		_compactColorCapacityBytes = 0;
		_compactUploadedAssetGeneration = 0;
		_compactUploadedAssetRevision = 0;
		_compactUploadedColorRevision = 0;
		_compactValidatedAssetGeneration = 0;
		_compactValidatedAssetRevision = 0;
		_compactValidatedBackground.reset();
		_compactValidatedBackgroundTopologyRevision = 0;
		_compactValidatedBackgroundGeometryRevision = 0;
		_compactValidatedBackgroundAppearanceRevision = 0;
		_compactValidatedBackgroundAssetGeneration = 0;
		_compactValidatedBackgroundAssetRevision = 0;
		_compactBackgroundValidationPasses = 0;
		_compactBackgroundValidationReuses = 0;
		_compactValidationMicroseconds = 0;
		_compactMaximumValidationMicroseconds = 0;
		_compactUploadedHeaderRevisions.clear();
		_compactDirtyHeaderIndices.clear();
		_compactDirtyDepthBases.clear();
		_compactDirtyMaterialBases.clear();
		std::vector<uint64_t>().swap(_compactValidationMasks);
		_compactObjectSlot = 0;
		_compactBackgroundReferences.clear();
		_compactObjectReferences.clear();
		std::fill(
			std::begin(_compactBackgroundRefBase),
			std::end(_compactBackgroundRefBase),
			0
		);
		std::fill(
			std::begin(_compactObjectRefBase),
			std::end(_compactObjectRefBase),
			0
		);
		std::fill(
			std::begin(_compactBackgroundRefCount),
			std::end(_compactBackgroundRefCount),
			0
		);
		std::fill(
			std::begin(_compactObjectRefCount),
			std::end(_compactObjectRefCount),
			0
		);
		_compactUploadFrames = 0;
		_compactUploadBytes = 0;
		_compactBgReuseFrames = 0;
		_compactFallbackFrames = 0;
		_compactFallbackReasons.fill(0);
		_compactDirtyAssetRanges = 0;
		_compactPrepareUploadMicroseconds = 0;
		_compactMaximumPrepareUploadMicroseconds = 0;
	}

	void DiligentVoxelRenderer::ReleaseModelAssets()
	{
		for(auto& entry : _modelGpuAssets) {
			if(entry.second.Vertices != nullptr) {
				entry.second.Vertices->Release();
			}
			if(entry.second.Texture != nullptr) {
				entry.second.Texture->Release();
			}
		}
		_modelGpuAssets.clear();
		_modelGpuAssets.rehash(0);
		_sortedModelSlices.clear();
		_modelAssetRevision = 0;
	}

	bool DiligentVoxelRenderer::CreateFxaaPipeline()
	{
		if(_activeAntiAliasingSamples == 1 &&
			_activeInternalResolutionScale == 1) return true;
		if(_device == nullptr || _fxaaColorTexture == nullptr ||
			_fxaaColorView == nullptr || _renderTargetFormat == 0) {
			return false;
		}
		if(_fxaaPipeline == nullptr) {
			Diligent::RefCntAutoPtr<Diligent::IShader> vertexShader;
			Diligent::RefCntAutoPtr<Diligent::IShader> pixelShader;
			Diligent::ShaderCreateInfo shaderInfo;
			shaderInfo.SourceLanguage = Diligent::SHADER_SOURCE_LANGUAGE_HLSL;
			shaderInfo.ShaderCompiler = Diligent::SHADER_COMPILER_FXC;
			shaderInfo.Source = FxaaShader;
			shaderInfo.EntryPoint = "fxaaVS";
			shaderInfo.Desc.Name = "SNES voxel FXAA vertex shader";
			shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
			_device->CreateShader(shaderInfo, &vertexShader);
			shaderInfo.EntryPoint = "fxaaPS";
			shaderInfo.Desc.Name = "SNES voxel FXAA pixel shader";
			shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
			_device->CreateShader(shaderInfo, &pixelShader);
			if(!vertexShader || !pixelShader) return false;

			Diligent::SamplerDesc samplerDesc;
			samplerDesc.Name = "SNES voxel FXAA sampler";
			samplerDesc.MinFilter = Diligent::FILTER_TYPE_LINEAR;
			samplerDesc.MagFilter = Diligent::FILTER_TYPE_LINEAR;
			samplerDesc.MipFilter = Diligent::FILTER_TYPE_POINT;
			samplerDesc.AddressU = Diligent::TEXTURE_ADDRESS_CLAMP;
			samplerDesc.AddressV = Diligent::TEXTURE_ADDRESS_CLAMP;
			samplerDesc.AddressW = Diligent::TEXTURE_ADDRESS_CLAMP;
			_device->CreateSampler(samplerDesc, &_fxaaSampler);
			if(_fxaaSampler == nullptr) return false;

			Diligent::GraphicsPipelineStateCreateInfo pipelineInfo;
			pipelineInfo.PSODesc.Name = "SNES voxel FXAA pipeline";
			pipelineInfo.PSODesc.ResourceLayout.DefaultVariableType =
				Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
			pipelineInfo.GraphicsPipeline.NumRenderTargets = 1;
			pipelineInfo.GraphicsPipeline.RTVFormats[0] =
				(Diligent::TEXTURE_FORMAT)_renderTargetFormat;
			pipelineInfo.GraphicsPipeline.PrimitiveTopology =
				Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
			pipelineInfo.GraphicsPipeline.RasterizerDesc.CullMode =
				Diligent::CULL_MODE_NONE;
			pipelineInfo.GraphicsPipeline.RasterizerDesc.ScissorEnable = true;
			pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthEnable = false;
			pipelineInfo.pVS = vertexShader;
			pipelineInfo.pPS = pixelShader;
			_device->CreateGraphicsPipelineState(
				pipelineInfo,
				&_fxaaPipeline
			);
			if(_fxaaPipeline == nullptr) return false;
		}
		if(_fxaaConstants == nullptr) {
			Diligent::BufferDesc desc;
			desc.Name = "SNES voxel postprocess constants";
			desc.Size = sizeof(GpuPostprocessConstants);
			desc.Usage = Diligent::USAGE_DYNAMIC;
			desc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
			desc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
			_device->CreateBuffer(desc, nullptr, &_fxaaConstants);
			if(_fxaaConstants == nullptr) return false;
		}

		if(_fxaaResources != nullptr) {
			_fxaaResources->Release();
			_fxaaResources = nullptr;
		}
		_fxaaPipeline->CreateShaderResourceBinding(&_fxaaResources, true);
		if(_fxaaResources == nullptr) return false;
		Diligent::IShaderResourceVariable* source =
			_fxaaResources->GetVariableByName(
				Diligent::SHADER_TYPE_PIXEL,
				"g_FxaaSource"
			);
		Diligent::IShaderResourceVariable* sampler =
			_fxaaResources->GetVariableByName(
				Diligent::SHADER_TYPE_PIXEL,
				"g_FxaaSampler"
			);
		Diligent::IShaderResourceVariable* constants =
			_fxaaResources->GetVariableByName(
				Diligent::SHADER_TYPE_PIXEL,
				"FxaaConstants"
			);
		if(source == nullptr || sampler == nullptr || constants == nullptr) return false;
		source->Set(_fxaaColorTexture->GetDefaultView(
			Diligent::TEXTURE_VIEW_SHADER_RESOURCE
		));
		sampler->Set(_fxaaSampler);
		constants->Set(_fxaaConstants);
		return true;
	}

	bool DiligentVoxelRenderer::CreateSourceVisibilityBlockPipeline(
		Diligent::IShader* vertexShader,
		Diligent::IShader* prepassPixelShader,
		Diligent::IShader* clearComputeShader
	)
	{
		if(_device == nullptr || vertexShader == nullptr ||
			prepassPixelShader == nullptr || clearComputeShader == nullptr ||
			_frameConstants == nullptr) return false;

		Diligent::BufferDesc constantsDesc;
		constantsDesc.Name = "SNES source visibility constants";
		constantsDesc.Size = sizeof(BackendDetails::GpuSourceVisibilityConstants);
		constantsDesc.Usage = Diligent::USAGE_DYNAMIC;
		constantsDesc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
		constantsDesc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
		_device->CreateBuffer(
			constantsDesc,
			nullptr,
			&_sourceVisibilityConstants
		);
		if(_sourceVisibilityConstants == nullptr) return false;

		Diligent::ComputePipelineStateCreateInfo clearInfo;
		clearInfo.PSODesc.Name = "SNES source visibility clear pipeline";
		clearInfo.PSODesc.ResourceLayout.DefaultVariableType =
			Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		clearInfo.pCS = clearComputeShader;
		_device->CreateComputePipelineState(
			clearInfo,
			&_sourceVisibilityClearPipeline
		);

		Diligent::GraphicsPipelineStateCreateInfo prepassInfo;
		prepassInfo.PSODesc.Name = "SNES source visibility block prepass";
		prepassInfo.PSODesc.ResourceLayout.DefaultVariableType =
			Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		prepassInfo.GraphicsPipeline.NumRenderTargets = 0;
		prepassInfo.GraphicsPipeline.PrimitiveTopology =
			Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		prepassInfo.GraphicsPipeline.RasterizerDesc.CullMode =
			Diligent::CULL_MODE_BACK;
		prepassInfo.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise = false;
		prepassInfo.GraphicsPipeline.DepthStencilDesc.DepthEnable = false;
		prepassInfo.pVS = vertexShader;
		prepassInfo.pPS = prepassPixelShader;
		_device->CreateGraphicsPipelineState(
			prepassInfo,
			&_sourceVisibilityBlockPipeline
		);
		if(_sourceVisibilityClearPipeline == nullptr ||
			_sourceVisibilityBlockPipeline == nullptr) return false;

		_sourceVisibilityClearPipeline->CreateShaderResourceBinding(
			&_sourceVisibilityClearResources,
			true
		);
		_sourceVisibilityBlockPipeline->CreateShaderResourceBinding(
			&_sourceVisibilityBlockResources,
			true
		);
		if(_sourceVisibilityClearResources == nullptr ||
			_sourceVisibilityBlockResources == nullptr) return false;
		auto set = [](Diligent::IShaderResourceBinding* resources,
			Diligent::SHADER_TYPE stage, const char* name, auto* resource) {
			Diligent::IShaderResourceVariable* variable =
				resources->GetVariableByName(stage, name);
			if(variable == nullptr || resource == nullptr) return false;
			variable->Set(resource);
			return true;
		};
		return
			set(_sourceVisibilityClearResources,
				Diligent::SHADER_TYPE_COMPUTE,
				"SourceVisibilityConstants",
				_sourceVisibilityConstants) &&
			set(_sourceVisibilityBlockResources,
				Diligent::SHADER_TYPE_VERTEX,
				"FrameConstants",
				_frameConstants) &&
			set(_sourceVisibilityBlockResources,
				Diligent::SHADER_TYPE_PIXEL,
				"FrameConstants",
				_frameConstants);
	}

	bool DiligentVoxelRenderer::CreateSourceVisibilityModelPipeline(
		Diligent::IShader* vertexShader,
		Diligent::IShader* prepassPixelShader
	)
	{
		if(_device == nullptr || vertexShader == nullptr ||
			prepassPixelShader == nullptr || _modelSliceBuffer == nullptr ||
			_modelSampler == nullptr || _frameConstants == nullptr) return false;
		Diligent::GraphicsPipelineStateCreateInfo info;
		info.PSODesc.Name = "SNES source visibility model prepass";
		info.PSODesc.ResourceLayout.DefaultVariableType =
			Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		info.GraphicsPipeline.NumRenderTargets = 0;
		info.GraphicsPipeline.PrimitiveTopology =
			Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		info.GraphicsPipeline.RasterizerDesc.CullMode = Diligent::CULL_MODE_NONE;
		info.GraphicsPipeline.DepthStencilDesc.DepthEnable = false;
		info.pVS = vertexShader;
		info.pPS = prepassPixelShader;
		_device->CreateGraphicsPipelineState(
			info,
			&_sourceVisibilityModelPipeline
		);
		if(_sourceVisibilityModelPipeline == nullptr) return false;
		_sourceVisibilityModelPipeline->CreateShaderResourceBinding(
			&_sourceVisibilityModelResources,
			true
		);
		if(_sourceVisibilityModelResources == nullptr) return false;
		auto set = [this](Diligent::SHADER_TYPE stage,
			const char* name, auto* resource) {
			Diligent::IShaderResourceVariable* variable =
				_sourceVisibilityModelResources->GetVariableByName(stage, name);
			if(variable == nullptr || resource == nullptr) return false;
			variable->Set(resource);
			return true;
		};
		return
			set(Diligent::SHADER_TYPE_VERTEX, "g_ModelSlices",
				_modelSliceBuffer->GetDefaultView(
					Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
			set(Diligent::SHADER_TYPE_VERTEX, "FrameConstants",
				_frameConstants) &&
			set(Diligent::SHADER_TYPE_PIXEL, "FrameConstants",
				_frameConstants) &&
			set(Diligent::SHADER_TYPE_PIXEL, "g_ModelSampler", _modelSampler);
	}

	bool DiligentVoxelRenderer::BindSourceVisibilityReadResources()
	{
		if(_sourceVisibilityBuffer == nullptr) return false;
		Diligent::IBufferView* readView =
			_sourceVisibilityBuffer->GetDefaultView(
				Diligent::BUFFER_VIEW_SHADER_RESOURCE
			);
		if(readView == nullptr) return false;
		auto bind = [readView](Diligent::IShaderResourceBinding* resources) {
			if(resources == nullptr) return true;
			Diligent::IShaderResourceVariable* variable =
				resources->GetVariableByName(
					Diligent::SHADER_TYPE_PIXEL,
					"g_SourceVisibilityRead"
				);
			if(variable == nullptr) return false;
			variable->Set(
				readView,
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		bool complete = bind(_instancedResources) &&
			bind(_modelResources) &&
			bind(_compactFaceResources) &&
			bind(_pathBlockLinearResources) &&
			bind(_pathBlockGBufferResources) &&
			bind(_pathFaceLinearResources) &&
			bind(_pathFaceGBufferResources) &&
			bind(_pathModelLinearResources) &&
			bind(_pathModelGBufferResources);
		complete = complete && bind(_compactBackground.DrawResources);
		for(CompactStreamGpuSlot& slot : _compactObjects) {
			complete = complete && bind(slot.DrawResources);
		}
		return complete;
	}

	bool DiligentVoxelRenderer::EnsureSourceVisibilityResources(
		uint32_t width,
		uint32_t height
	)
	{
		if(_device == nullptr || width == 0 || height == 0 ||
			_sourceVisibilityClearResources == nullptr ||
			_sourceVisibilityBlockResources == nullptr ||
			_sourceVisibilityModelResources == nullptr) return false;
		const uint64_t entries = (uint64_t)width * height *
			BackendDetails::SourceVisibilityGroupCount;
		if(entries == 0 || entries > UINT32_MAX) return false;
		_sourceVisibilityWidth = width;
		_sourceVisibilityHeight = height;
		if(_sourceVisibilityBuffer == nullptr ||
			_sourceVisibilityCapacity < entries) {
			Diligent::BufferDesc desc;
			desc.Name = "SNES per-source visibility buffer";
			desc.Size = entries * sizeof(uint32_t);
			desc.Usage = Diligent::USAGE_DEFAULT;
			desc.BindFlags = Diligent::BIND_SHADER_RESOURCE |
				Diligent::BIND_UNORDERED_ACCESS;
			desc.CPUAccessFlags = Diligent::CPU_ACCESS_NONE;
			desc.Mode = Diligent::BUFFER_MODE_STRUCTURED;
			desc.ElementByteStride = sizeof(uint32_t);
			Diligent::IBuffer* replacement = nullptr;
			_device->CreateBuffer(desc, nullptr, &replacement);
			if(replacement == nullptr) return false;
			if(_sourceVisibilityBuffer != nullptr) {
				_sourceVisibilityBuffer->Release();
			}
			_sourceVisibilityBuffer = replacement;
			_sourceVisibilityCapacity = entries;
		}
		Diligent::IBufferView* writeView =
			_sourceVisibilityBuffer->GetDefaultView(
				Diligent::BUFFER_VIEW_UNORDERED_ACCESS
			);
		if(writeView == nullptr) return false;
		auto bindWrite = [writeView](
			Diligent::IShaderResourceBinding* resources,
			Diligent::SHADER_TYPE stage
		) {
			Diligent::IShaderResourceVariable* variable = resources != nullptr
				? resources->GetVariableByName(
					stage,
					"g_SourceVisibilityWrite"
				)
				: nullptr;
			if(variable == nullptr) return false;
			variable->Set(
				writeView,
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		return bindWrite(
			_sourceVisibilityClearResources,
			Diligent::SHADER_TYPE_COMPUTE
		) && bindWrite(
			_sourceVisibilityBlockResources,
			Diligent::SHADER_TYPE_PIXEL
		) && bindWrite(
			_sourceVisibilityModelResources,
			Diligent::SHADER_TYPE_PIXEL
		) && BindSourceVisibilityReadResources();
	}

	bool DiligentVoxelRenderer::CreateModelPipeline()
	{
		LogRendererMemoryStage("model-pipeline-begin");
		Diligent::RefCntAutoPtr<Diligent::IShader> vertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> pixelShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> visibilityPixelShader;
		Diligent::ShaderCreateInfo shaderInfo;
		shaderInfo.SourceLanguage = Diligent::SHADER_SOURCE_LANGUAGE_HLSL;
		shaderInfo.ShaderCompiler = Diligent::SHADER_COMPILER_FXC;
		shaderInfo.Source = ModelSliceShader;
		shaderInfo.EntryPoint = "modelVS";
		shaderInfo.Desc.Name = "SNES clipped GLB vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		auto stageStarted = std::chrono::steady_clock::now();
		_device->CreateShader(shaderInfo, &vertexShader);
		LogRendererMemoryStage("model-vs-complete", stageStarted);
		if(!vertexShader) {
			MessageManager::Log("VoxelRenderer: failed to compile the clipped GLB vertex shader.");
			return false;
		}
		shaderInfo.EntryPoint = "modelPS";
		shaderInfo.Desc.Name = "SNES clipped GLB pixel shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		stageStarted = std::chrono::steady_clock::now();
		_device->CreateShader(shaderInfo, &pixelShader);
		LogRendererMemoryStage("model-ps-complete", stageStarted);
		if(!pixelShader) {
			MessageManager::Log("VoxelRenderer: failed to compile the clipped GLB pixel shader.");
			return false;
		}
		shaderInfo.EntryPoint = "modelSourceVisibilityPrepassPS";
		shaderInfo.Desc.Name = "SNES source visibility model pixel shader";
		_device->CreateShader(shaderInfo, &visibilityPixelShader);
		if(!visibilityPixelShader) return false;

		Diligent::BufferDesc sliceDesc;
		sliceDesc.Name = "SNES GLB tile-slice instance buffer";
		sliceDesc.Size = sizeof(GpuModelSliceInstance) * MaxModelSlices;
		sliceDesc.Usage = Diligent::USAGE_DEFAULT;
		sliceDesc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
		sliceDesc.Mode = Diligent::BUFFER_MODE_STRUCTURED;
		sliceDesc.ElementByteStride = sizeof(GpuModelSliceInstance);
		_device->CreateBuffer(sliceDesc, nullptr, &_modelSliceBuffer);

		Diligent::SamplerDesc samplerDesc;
		samplerDesc.Name = "SNES GLB base-color sampler";
		samplerDesc.MinFilter = Diligent::FILTER_TYPE_LINEAR;
		samplerDesc.MagFilter = Diligent::FILTER_TYPE_LINEAR;
		samplerDesc.MipFilter = Diligent::FILTER_TYPE_POINT;
		// Imported GLB materials share a generated atlas. UVs are remapped to
		// half-texel-safe regions, and clamping prevents filtering/wrapping into
		// an adjacent material at the atlas edges.
		samplerDesc.AddressU = Diligent::TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressV = Diligent::TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressW = Diligent::TEXTURE_ADDRESS_CLAMP;
		_device->CreateSampler(samplerDesc, &_modelSampler);
		if(_modelSliceBuffer == nullptr || _modelSampler == nullptr) {
			return false;
		}

		Diligent::GraphicsPipelineStateCreateInfo pipelineInfo;
		pipelineInfo.PSODesc.Name = "SNES clipped GLB pipeline";
		pipelineInfo.PSODesc.ResourceLayout.DefaultVariableType =
			Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		pipelineInfo.GraphicsPipeline.NumRenderTargets = 1;
		pipelineInfo.GraphicsPipeline.RTVFormats[0] =
			(Diligent::TEXTURE_FORMAT)_renderTargetFormat;
		pipelineInfo.GraphicsPipeline.DSVFormat = Diligent::TEX_FORMAT_D32_FLOAT;
		pipelineInfo.GraphicsPipeline.SmplDesc.Count = 1;
		pipelineInfo.GraphicsPipeline.PrimitiveTopology =
			Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		// Canonical SNES tiles can be reused with either hardware flip. Mirroring
		// one axis reverses winding for that slice, so the shared pipeline must be
		// two-sided. The depth buffer still hides enclosed back faces.
		pipelineInfo.GraphicsPipeline.RasterizerDesc.CullMode =
			Diligent::CULL_MODE_NONE;
		pipelineInfo.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise = false;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthEnable = true;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = true;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthFunc =
			Diligent::COMPARISON_FUNC_LESS;
		pipelineInfo.pVS = vertexShader;
		pipelineInfo.pPS = pixelShader;
		_device->CreateGraphicsPipelineState(pipelineInfo, &_modelPipeline);
		LogRendererMemoryStage("model-pso-complete");
		if(_modelPipeline == nullptr) {
			return false;
		}
		_modelPipeline->CreateShaderResourceBinding(&_modelResources, true);
		if(_modelResources == nullptr) {
			return false;
		}
		auto set = [this](Diligent::SHADER_TYPE stage, const char* name, auto* resource) {
			Diligent::IShaderResourceVariable* variable =
				_modelResources->GetVariableByName(stage, name);
			if(variable == nullptr) {
				return false;
			}
			variable->Set(resource);
			return true;
		};
		const bool requiredResourcesComplete =
			set(Diligent::SHADER_TYPE_VERTEX, "g_ModelSlices",
				_modelSliceBuffer->GetDefaultView(Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
			set(Diligent::SHADER_TYPE_VERTEX, "FrameConstants", _frameConstants) &&
			set(Diligent::SHADER_TYPE_PIXEL, "FrameConstants", _frameConstants) &&
			set(Diligent::SHADER_TYPE_PIXEL, "g_ModelSampler", _modelSampler);
		if(!requiredResourcesComplete) return false;
		return CreateSourceVisibilityModelPipeline(
			vertexShader,
			visibilityPixelShader
		);
	}

	bool DiligentVoxelRenderer::CreateEmissionFlickerResources()
	{
		if(_device == nullptr) return false;
		constexpr uint32_t Side = 128;
		constexpr uint32_t FixedSeed = 0x51A7C10Du;
		auto hashValue = [](uint32_t x, uint32_t y, uint32_t seed) {
			uint32_t value = x * 0x9E3779B9u ^ y * 0x85EBCA6Bu ^ seed;
			value ^= value >> 16;
			value *= 0x7FEB352Du;
			value ^= value >> 15;
			value *= 0x846CA68Bu;
			value ^= value >> 16;
			return (float)(value & 0x00FFFFFFu) / 16777215.0f;
		};
		auto periodicNoise = [&](float x, float y, uint32_t frequency,
			uint32_t seed) {
			const int32_t x0 = (int32_t)std::floor(x);
			const int32_t y0 = (int32_t)std::floor(y);
			auto wrap = [frequency](int32_t value) {
				int32_t result = value % (int32_t)frequency;
				return (uint32_t)(result < 0 ? result + frequency : result);
			};
			float fractionX = x - std::floor(x);
			float fractionY = y - std::floor(y);
			fractionX = fractionX * fractionX * (3.0f - 2.0f * fractionX);
			fractionY = fractionY * fractionY * (3.0f - 2.0f * fractionY);
			const float n00 = hashValue(wrap(x0), wrap(y0), seed);
			const float n10 = hashValue(wrap(x0 + 1), wrap(y0), seed);
			const float n01 = hashValue(wrap(x0), wrap(y0 + 1), seed);
			const float n11 = hashValue(wrap(x0 + 1), wrap(y0 + 1), seed);
			const float first = n00 + (n10 - n00) * fractionX;
			const float second = n01 + (n11 - n01) * fractionX;
			return first + (second - first) * fractionY;
		};

		std::vector<uint8_t> pixels(Side * Side);
		for(uint32_t y = 0; y < Side; y++) {
			for(uint32_t x = 0; x < Side; x++) {
				const float u = (float)x / (float)Side;
				const float v = (float)y / (float)Side;
				const float value =
					periodicNoise(u * 4.0f, v * 4.0f, 4, FixedSeed) * 0.58f +
					periodicNoise(u * 8.0f, v * 8.0f, 8,
						FixedSeed ^ 0xA511E9B3u) * 0.29f +
					periodicNoise(u * 16.0f, v * 16.0f, 16,
						FixedSeed ^ 0x63D83595u) * 0.13f;
				pixels[y * Side + x] = (uint8_t)std::clamp(
					(int)std::lround(value * 255.0f), 0, 255
				);
			}
		}

		auto createTexture = [&](const void* data, uint32_t width,
			uint32_t height, uint64_t stride, const char* name) {
			Diligent::TextureDesc textureDesc;
			textureDesc.Name = name;
			textureDesc.Type = Diligent::RESOURCE_DIM_TEX_2D;
			textureDesc.Width = width;
			textureDesc.Height = height;
			textureDesc.Format = Diligent::TEX_FORMAT_R8_UNORM;
			textureDesc.Usage = Diligent::USAGE_IMMUTABLE;
			textureDesc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
			Diligent::TextureSubResData subresource(data, stride);
			Diligent::TextureData textureData(&subresource, 1);
			_device->CreateTexture(textureDesc, &textureData,
				&_emissionFlickerNoise);
		};
		createTexture(pixels.data(), Side, Side, Side,
			"SNES voxel tileable emission flicker noise");
		const bool fullTextureCreated = _emissionFlickerNoise != nullptr;
		if(_emissionFlickerNoise == nullptr) {
			const uint8_t neutral = 128;
			createTexture(&neutral, 1, 1, 1,
				"SNES voxel neutral emission flicker fallback");
		}

		Diligent::SamplerDesc samplerDesc;
		samplerDesc.Name = "SNES voxel emission flicker sampler";
		samplerDesc.MinFilter = Diligent::FILTER_TYPE_LINEAR;
		samplerDesc.MagFilter = Diligent::FILTER_TYPE_LINEAR;
		samplerDesc.MipFilter = Diligent::FILTER_TYPE_POINT;
		samplerDesc.AddressU = Diligent::TEXTURE_ADDRESS_WRAP;
		samplerDesc.AddressV = Diligent::TEXTURE_ADDRESS_WRAP;
		samplerDesc.AddressW = Diligent::TEXTURE_ADDRESS_WRAP;
		_device->CreateSampler(samplerDesc, &_emissionFlickerSampler);
		_emissionFlickerTextureReady = fullTextureCreated &&
			_emissionFlickerSampler != nullptr;
		if(!_emissionFlickerTextureReady && !_emissionFlickerFailureLogged) {
			_emissionFlickerFailureLogged = true;
			MessageManager::LogDiagnostic(
				"VoxelRenderer: emission flicker noise resource unavailable; "
				"geometry rendering remains active with emission flicker disabled."
			);
		}
		return _emissionFlickerNoise != nullptr &&
			_emissionFlickerSampler != nullptr;
	}

	DiligentVoxelRenderer::ModelGpuAsset*
	DiligentVoxelRenderer::GetOrCreateModelAsset(uint64_t assetId)
	{
		auto existing = _modelGpuAssets.find(assetId);
		if(existing != _modelGpuAssets.end()) {
			return &existing->second;
		}
		std::shared_ptr<const ProfileModelAsset> source = GetModelAsset(assetId);
		if(source == nullptr || source->Vertices.empty() || source->TextureRgba.empty()) {
			return nullptr;
		}
		ModelGpuAsset gpu;
		for(size_t axis = 0; axis < 3; axis++) {
			gpu.Minimum[axis] = std::numeric_limits<float>::max();
			gpu.Maximum[axis] = -std::numeric_limits<float>::max();
		}
		for(const ProfileModelVertex& vertex : source->Vertices) {
			for(size_t axis = 0; axis < 3; axis++) {
				gpu.Minimum[axis] = std::min(
					gpu.Minimum[axis], vertex.Position[axis]
				);
				gpu.Maximum[axis] = std::max(
					gpu.Maximum[axis], vertex.Position[axis]
				);
			}
		}
		uint64_t colorSums[3] = {};
		uint64_t alphaSum = 0;
		for(size_t offset = 0; offset + 3 < source->TextureRgba.size();
			offset += 4) {
			const uint64_t alpha = source->TextureRgba[offset + 3];
			if(alpha == 0) continue;
			colorSums[0] += source->TextureRgba[offset] * alpha;
			colorSums[1] += source->TextureRgba[offset + 1] * alpha;
			colorSums[2] += source->TextureRgba[offset + 2] * alpha;
			alphaSum += alpha;
		}
		if(alphaSum != 0) {
			const uint32_t red = (uint32_t)(colorSums[0] / alphaSum);
			const uint32_t green = (uint32_t)(colorSums[1] / alphaSum);
			const uint32_t blue = (uint32_t)(colorSums[2] / alphaSum);
			gpu.AveragePackedColor = 0xFF000000U |
				(red << 16) | (green << 8) | blue;
		}
		Diligent::BufferDesc vertexDesc;
		vertexDesc.Name = "SNES GLB vertex buffer";
		vertexDesc.Size = source->Vertices.size() * sizeof(ProfileModelVertex);
		vertexDesc.Usage = Diligent::USAGE_IMMUTABLE;
		vertexDesc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
		vertexDesc.Mode = Diligent::BUFFER_MODE_STRUCTURED;
		vertexDesc.ElementByteStride = sizeof(ProfileModelVertex);
		Diligent::BufferData vertexData;
		vertexData.pData = source->Vertices.data();
		vertexData.DataSize = vertexDesc.Size;
		_device->CreateBuffer(vertexDesc, &vertexData, &gpu.Vertices);

		Diligent::TextureDesc textureDesc;
		textureDesc.Name = "SNES GLB base-color texture";
		textureDesc.Type = Diligent::RESOURCE_DIM_TEX_2D;
		textureDesc.Width = source->TextureWidth;
		textureDesc.Height = source->TextureHeight;
		textureDesc.Format = Diligent::TEX_FORMAT_RGBA8_UNORM;
		textureDesc.Usage = Diligent::USAGE_IMMUTABLE;
		textureDesc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
		Diligent::TextureSubResData subresource(
			source->TextureRgba.data(),
			(uint64_t)source->TextureWidth * 4
		);
		Diligent::TextureData textureData(&subresource, 1);
		_device->CreateTexture(textureDesc, &textureData, &gpu.Texture);
		if(gpu.Vertices == nullptr || gpu.Texture == nullptr ||
			gpu.Texture->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE) == nullptr) {
			if(gpu.Vertices != nullptr) gpu.Vertices->Release();
			if(gpu.Texture != nullptr) gpu.Texture->Release();
			return nullptr;
		}
		gpu.VertexCount = (uint32_t)source->Vertices.size();
		auto inserted = _modelGpuAssets.emplace(assetId, std::move(gpu));
		return &inserted.first->second;
	}

	bool DiligentVoxelRenderer::CreateCompactPipeline(
		Diligent::IShader* sharedPixelShader
	)
	{
		if(!_compactFeatureEnabled || !IsReady() ||
			_renderTargetFormat == 0 || _frameConstants == nullptr ||
			sharedPixelShader == nullptr) {
			return false;
		}
		Diligent::RefCntAutoPtr<Diligent::IShader> vertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> computeShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> faceVertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> faceCountShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> faceScanShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> faceScanAddShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> faceScatterShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> faceArgsShader;
		LogRendererMemoryStage("compact-pipeline-begin");
		Diligent::ShaderCreateInfo shaderInfo;
		shaderInfo.SourceLanguage = Diligent::SHADER_SOURCE_LANGUAGE_HLSL;
		shaderInfo.ShaderCompiler = Diligent::SHADER_COMPILER_FXC;
		shaderInfo.Source = InstancedVoxelShader;
		shaderInfo.EntryPoint = "compactVS";
		shaderInfo.Desc.Name = "SNES compact tile voxel vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		auto stageStarted = std::chrono::steady_clock::now();
		_device->CreateShader(shaderInfo, &vertexShader);
		LogRendererMemoryStage("compact-vs-complete", stageStarted);
		if(!vertexShader) {
			return false;
		}
		shaderInfo.EntryPoint = "compactCS";
		shaderInfo.Desc.Name = "SNES compact tile block expansion compute shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_COMPUTE;
		stageStarted = std::chrono::steady_clock::now();
		_device->CreateShader(shaderInfo, &computeShader);
		LogRendererMemoryStage("compact-cs-complete", stageStarted);
		if(!computeShader) {
			return false;
		}
		if(_faceStreamSupported) {
			auto createFaceShader = [&](const char* entryPoint,
				const char* name, Diligent::SHADER_TYPE type,
				Diligent::RefCntAutoPtr<Diligent::IShader>& output) {
				shaderInfo.EntryPoint = entryPoint;
				shaderInfo.Desc.Name = name;
				shaderInfo.Desc.ShaderType = type;
				_device->CreateShader(shaderInfo, &output);
				return output != nullptr;
			};
			if(!createFaceShader("faceVS", "SNES compact visible-face vertex shader",
				Diligent::SHADER_TYPE_VERTEX, faceVertexShader) ||
				!createFaceShader("faceCountCS", "SNES visible-face count shader",
					Diligent::SHADER_TYPE_COMPUTE, faceCountShader) ||
				!createFaceShader("faceScanCS", "SNES visible-face scan shader",
					Diligent::SHADER_TYPE_COMPUTE, faceScanShader) ||
				!createFaceShader("faceScanAddCS", "SNES visible-face scan add shader",
					Diligent::SHADER_TYPE_COMPUTE, faceScanAddShader) ||
				!createFaceShader("faceScatterCS", "SNES visible-face scatter shader",
					Diligent::SHADER_TYPE_COMPUTE, faceScatterShader) ||
				!createFaceShader("faceArgsCS", "SNES visible-face args shader",
					Diligent::SHADER_TYPE_COMPUTE, faceArgsShader)) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: shader creation."
				);
				_faceStreamSupported = false;
				_optimizationStats.FaceStreamFallbacks++;
			}
		}

		struct alignas(16) CompactComputeConstants
		{
			uint32_t Density = 1;
			uint32_t RefBase = 0;
			uint32_t ReferenceCount = 0;
			uint32_t OutputBase = 0;
			float CellSize[2] = { 1.0f, 1.0f };
			float GeometryScale = 1.0f;
			uint32_t AmbientOcclusionEnabled = 0;
		};
		static_assert(sizeof(CompactComputeConstants) == 32,
			"Compact compute constants must match HLSL");
		Diligent::BufferDesc constantsDesc;
		constantsDesc.Name = "SNES compact tile compute constants";
		constantsDesc.Size = sizeof(CompactComputeConstants);
		constantsDesc.Usage = Diligent::USAGE_DYNAMIC;
		constantsDesc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
		constantsDesc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
		_device->CreateBuffer(
			constantsDesc,
			nullptr,
			&_compactComputeConstants
		);
		if(_compactComputeConstants == nullptr) {
			return false;
		}
		if(_faceStreamSupported) {
			constantsDesc.Name = "SNES visible-face stream constants";
			constantsDesc.Size = sizeof(BackendDetails::FaceStreamConstants);
			_device->CreateBuffer(constantsDesc, nullptr, &_faceStreamConstants);
			if(_faceStreamConstants == nullptr) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: constants buffer."
				);
				_faceStreamSupported = false;
				_optimizationStats.FaceStreamFallbacks++;
			}
		}

		Diligent::ComputePipelineStateCreateInfo computeInfo;
		computeInfo.PSODesc.Name = "SNES compact tile block expansion pipeline";
		computeInfo.PSODesc.ResourceLayout.DefaultVariableType =
			Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		computeInfo.pCS = computeShader;
		_device->CreateComputePipelineState(
			computeInfo,
			&_compactComputePipeline
		);
		if(_compactComputePipeline == nullptr) {
			return false;
		}
		if(_faceStreamSupported) {
			auto createFaceComputePipeline = [this](const char* name,
				Diligent::IShader* shader, Diligent::IPipelineState** output) {
				Diligent::ComputePipelineStateCreateInfo info;
				info.PSODesc.Name = name;
				info.PSODesc.ResourceLayout.DefaultVariableType =
					Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
				info.pCS = shader;
				_device->CreateComputePipelineState(info, output);
				return *output != nullptr;
			};
			if(!createFaceComputePipeline("SNES visible-face count pipeline",
				faceCountShader, &_faceCountPipeline) ||
				!createFaceComputePipeline("SNES visible-face scan pipeline",
					faceScanShader, &_faceScanPipeline) ||
				!createFaceComputePipeline("SNES visible-face scan add pipeline",
					faceScanAddShader, &_faceScanAddPipeline) ||
				!createFaceComputePipeline("SNES visible-face scatter pipeline",
					faceScatterShader, &_faceScatterPipeline) ||
				!createFaceComputePipeline("SNES visible-face args pipeline",
					faceArgsShader, &_faceArgsPipeline)) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: compute PSO."
				);
				_optimizationStats.FaceStreamFallbacks++;
				_faceStreamSupported = false;
				ReleaseFaceStream();
			}
		}

		Diligent::GraphicsPipelineStateCreateInfo pipelineInfo;
		pipelineInfo.PSODesc.Name = "SNES compact tile voxel pipeline";
		pipelineInfo.PSODesc.ResourceLayout.DefaultVariableType =
			Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		pipelineInfo.GraphicsPipeline.NumRenderTargets = 1;
		pipelineInfo.GraphicsPipeline.RTVFormats[0] =
			(Diligent::TEXTURE_FORMAT)_renderTargetFormat;
		pipelineInfo.GraphicsPipeline.DSVFormat =
			Diligent::TEX_FORMAT_D32_FLOAT;
		pipelineInfo.GraphicsPipeline.SmplDesc.Count = 1;
		pipelineInfo.GraphicsPipeline.PrimitiveTopology =
			Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		pipelineInfo.GraphicsPipeline.RasterizerDesc.CullMode =
			Diligent::CULL_MODE_BACK;
		pipelineInfo.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise =
			false;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthEnable = true;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = true;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthFunc =
			Diligent::COMPARISON_FUNC_LESS;
		pipelineInfo.pVS = vertexShader;
		// Both cuboid paths use exactly the same pixel entry point and resource
		// layout. Reusing the shader avoids compiling the large shared HLSL
		// source a second time during every renderer initialization.
		pipelineInfo.pPS = sharedPixelShader;
		_device->CreateGraphicsPipelineState(
			pipelineInfo,
			&_compactPipeline
		);
		if(_faceStreamSupported) {
			pipelineInfo.PSODesc.Name = "SNES compact visible-face pipeline";
			pipelineInfo.pVS = faceVertexShader;
			_device->CreateGraphicsPipelineState(
				pipelineInfo,
				&_compactFacePipeline
			);
			if(_compactFacePipeline == nullptr) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: raster PSO."
				);
				_optimizationStats.FaceStreamFallbacks++;
				_faceStreamSupported = false;
				ReleaseFaceStream();
			}
		}
		if(_faceStreamSupported) {
			auto createResources = [](Diligent::IPipelineState* pipeline,
				Diligent::IShaderResourceBinding** output) {
				pipeline->CreateShaderResourceBinding(output, true);
				return *output != nullptr;
			};
			if(!createResources(_compactFacePipeline, &_compactFaceResources) ||
				!createResources(_faceCountPipeline, &_faceCountResources) ||
				!createResources(_faceScanPipeline, &_faceScanResources) ||
				!createResources(_faceScanAddPipeline, &_faceScanAddResources) ||
				!createResources(_faceScatterPipeline, &_faceScatterResources) ||
				!createResources(_faceArgsPipeline, &_faceArgsResources)) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: SRB creation."
				);
				_optimizationStats.FaceStreamFallbacks++;
				_faceStreamSupported = false;
				ReleaseFaceStream();
			}
		}
		if(_faceStreamSupported) {
			auto bind = [](Diligent::IShaderResourceBinding* resources,
				Diligent::SHADER_TYPE stage, const char* name, auto* object) {
				Diligent::IShaderResourceVariable* variable =
					resources->GetVariableByName(stage, name);
				if(variable == nullptr || object == nullptr) return false;
				variable->Set(object);
				return true;
			};
			const Diligent::ITextureView* emissionFlickerView =
				_emissionFlickerNoise != nullptr
					? _emissionFlickerNoise->GetDefaultView(
						Diligent::TEXTURE_VIEW_SHADER_RESOURCE)
					: nullptr;
			bool complete =
				bind(_compactFaceResources, Diligent::SHADER_TYPE_VERTEX,
					"FrameConstants", _frameConstants) &&
				bind(_compactFaceResources, Diligent::SHADER_TYPE_PIXEL,
					"FrameConstants", _frameConstants);
			if(emissionFlickerView != nullptr) {
				complete = complete && bind(_compactFaceResources,
					Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerNoise",
					const_cast<Diligent::ITextureView*>(emissionFlickerView));
			}
			if(_emissionFlickerSampler != nullptr) {
				complete = complete && bind(_compactFaceResources,
					Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerSampler",
					_emissionFlickerSampler);
			}
			Diligent::IShaderResourceBinding* computeResources[] = {
				_faceCountResources, _faceScanResources,
				_faceScanAddResources, _faceScatterResources,
				_faceArgsResources
			};
			for(Diligent::IShaderResourceBinding* resources : computeResources) {
				complete = complete && bind(resources,
					Diligent::SHADER_TYPE_COMPUTE,
					"FaceStreamConstants", _faceStreamConstants);
			}
			if(!complete) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: static binding."
				);
				_optimizationStats.FaceStreamFallbacks++;
				_faceStreamSupported = false;
				ReleaseFaceStream();
			}
		}
		LogRendererMemoryStage("compact-pso-complete");
		return _compactPipeline != nullptr &&
			_compactComputePipeline != nullptr &&
			_compactComputeConstants != nullptr;
	}

	bool DiligentVoxelRenderer::CreatePipeline()
	{
		ReleasePipeline();
		LogRendererMemoryStage("cuboid-pipeline-begin");
		if(!IsReady() || _renderTargetFormat == 0) {
			return false;
		}

		Diligent::RefCntAutoPtr<Diligent::IShader> vertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> pixelShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> visibilityPixelShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> visibilityClearShader;
		Diligent::ShaderCreateInfo shaderInfo;
		shaderInfo.SourceLanguage = Diligent::SHADER_SOURCE_LANGUAGE_HLSL;
		shaderInfo.ShaderCompiler = Diligent::SHADER_COMPILER_FXC;
		shaderInfo.Source = InstancedVoxelShader;
		auto stageStarted = std::chrono::steady_clock::now();
		shaderInfo.EntryPoint = "mainVS";
		shaderInfo.Desc.Name = "SNES instanced voxel vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		_device->CreateShader(shaderInfo, &vertexShader);
		LogRendererMemoryStage("legacy-vs-complete", stageStarted);
		if(!vertexShader) {
			MessageManager::Log("VoxelRenderer: failed to compile the instanced voxel vertex shader; original 2D rendering remains active.");
			return false;
		}
		shaderInfo.EntryPoint = "mainPS";
		shaderInfo.Desc.Name = "SNES instanced voxel pixel shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		stageStarted = std::chrono::steady_clock::now();
		_device->CreateShader(shaderInfo, &pixelShader);
		LogRendererMemoryStage("shared-cuboid-ps-complete", stageStarted);
		if(!pixelShader) {
			MessageManager::Log("VoxelRenderer: failed to compile the instanced voxel pixel shader; original 2D rendering remains active.");
			return false;
		}
		shaderInfo.EntryPoint = "sourceVisibilityPrepassPS";
		shaderInfo.Desc.Name = "SNES source visibility block pixel shader";
		_device->CreateShader(shaderInfo, &visibilityPixelShader);
		shaderInfo.EntryPoint = "sourceVisibilityClearCS";
		shaderInfo.Desc.Name = "SNES source visibility clear compute shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_COMPUTE;
		_device->CreateShader(shaderInfo, &visibilityClearShader);
		if(!visibilityPixelShader || !visibilityClearShader) return false;
		Diligent::BufferDesc constantsDesc;
		constantsDesc.Name = "SNES voxel frame constants";
		constantsDesc.Size = sizeof(FrameConstants);
		constantsDesc.Usage = Diligent::USAGE_DYNAMIC;
		constantsDesc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
		constantsDesc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
		_device->CreateBuffer(constantsDesc, nullptr, &_frameConstants);

		if(_frameConstants == nullptr) {
			MessageManager::Log("VoxelRenderer: failed to allocate instanced voxel buffers; original 2D rendering remains active.");
			ReleasePipeline();
			return false;
		}
		CreateEmissionFlickerResources();

		Diligent::GraphicsPipelineStateCreateInfo pipelineInfo;
		pipelineInfo.PSODesc.Name = "SNES instanced voxel pipeline";
		pipelineInfo.PSODesc.ResourceLayout.DefaultVariableType = Diligent::SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
		Diligent::ShaderResourceVariableDesc mutableVariables[] = {
			{
				Diligent::SHADER_TYPE_VERTEX,
				"g_Instances",
				Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE
			},
			{
				Diligent::SHADER_TYPE_PIXEL,
				"g_SourceVisibilityRead",
				Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE
			}
		};
		pipelineInfo.PSODesc.ResourceLayout.Variables = mutableVariables;
		pipelineInfo.PSODesc.ResourceLayout.NumVariables =
			_countof(mutableVariables);
		pipelineInfo.GraphicsPipeline.NumRenderTargets = 1;
		pipelineInfo.GraphicsPipeline.RTVFormats[0] = (Diligent::TEXTURE_FORMAT)_renderTargetFormat;
		pipelineInfo.GraphicsPipeline.DSVFormat = Diligent::TEX_FORMAT_D32_FLOAT;
		pipelineInfo.GraphicsPipeline.SmplDesc.Count = 1;
		pipelineInfo.GraphicsPipeline.PrimitiveTopology = Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		// Block triangles use a consistent outward winding. Rendering both
		// sides lets the inside wall of a rear voxel leak through the visible
		// surface of a nearer BG/OBJ voxel.
		pipelineInfo.GraphicsPipeline.RasterizerDesc.CullMode =
			Diligent::CULL_MODE_BACK;
		pipelineInfo.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise =
			false;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthEnable = true;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = true;
		pipelineInfo.GraphicsPipeline.DepthStencilDesc.DepthFunc =
			Diligent::COMPARISON_FUNC_LESS;
		pipelineInfo.pVS = vertexShader;
		pipelineInfo.pPS = pixelShader;
		_device->CreateGraphicsPipelineState(pipelineInfo, &_instancedPipeline);
		LogRendererMemoryStage("legacy-pso-complete");
		if(_instancedPipeline == nullptr) {
			MessageManager::Log("VoxelRenderer: failed to create the instanced voxel pipeline; original 2D rendering remains active.");
			ReleasePipeline();
			return false;
		}

		Diligent::IShaderResourceVariable* constantsVariable = _instancedPipeline->GetStaticVariableByName(Diligent::SHADER_TYPE_VERTEX, "FrameConstants");
		Diligent::IShaderResourceVariable* pixelConstantsVariable =
			_instancedPipeline->GetStaticVariableByName(Diligent::SHADER_TYPE_PIXEL, "FrameConstants");
		if(constantsVariable == nullptr ||
			pixelConstantsVariable == nullptr) {
			MessageManager::Log("VoxelRenderer: instanced voxel shader resource layout is invalid; original 2D rendering remains active.");
			ReleasePipeline();
			return false;
		}
		constantsVariable->Set(_frameConstants);
		pixelConstantsVariable->Set(_frameConstants);
		Diligent::IShaderResourceVariable* emissionFlickerNoiseVariable =
			_instancedPipeline->GetStaticVariableByName(
				Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerNoise"
			);
		Diligent::IShaderResourceVariable* emissionFlickerSamplerVariable =
			_instancedPipeline->GetStaticVariableByName(
				Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerSampler"
			);
		if(emissionFlickerNoiseVariable == nullptr ||
			emissionFlickerSamplerVariable == nullptr) {
			MessageManager::Log(
				"VoxelRenderer: emission flicker shader resource layout is invalid; "
				"original 2D rendering remains active."
			);
			ReleasePipeline();
			return false;
		}
		if(_emissionFlickerNoise != nullptr) {
			emissionFlickerNoiseVariable->Set(
				_emissionFlickerNoise->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE
				)
			);
		}
		if(_emissionFlickerSampler != nullptr) {
			emissionFlickerSamplerVariable->Set(_emissionFlickerSampler);
		}
		if(!EnsureLegacyInstanceCapacity(
			_compactFeatureEnabled ? 1 : MaxVoxelInstances
		)) {
			MessageManager::Log("VoxelRenderer: instanced voxel shader resource binding is invalid; original 2D rendering remains active.");
			ReleasePipeline();
			return false;
		}
		if(!CreateSourceVisibilityBlockPipeline(
			vertexShader,
			visibilityPixelShader,
			visibilityClearShader
		)) {
			MessageManager::Log(
				"VoxelRenderer source-aware visibility pipeline initialization "
				"failed; original 2D rendering remains active."
			);
			ReleasePipeline();
			return false;
		}

		if(!CreateModelPipeline()) {
			MessageManager::Log("VoxelRenderer: clipped GLB pipeline initialization failed; original 2D rendering remains active.");
			ReleasePipeline();
			return false;
		}
		if(_compactFeatureEnabled && !CreateCompactPipeline(pixelShader)) {
			MessageManager::Log(
				"VoxelRenderer compact Cuboids pipeline unavailable; "
				"exact 2D safety presentation remains active."
			);
			ReleasePipeline();
			return false;
		}
		if(!CreateFxaaPipeline()) {
			MessageManager::Log(
				"VoxelRenderer FXAA pipeline unavailable; exact 2D safety "
				"presentation remains active."
			);
			ReleasePipeline();
			return false;
		}
		LogRendererMemoryStage("cuboid-pipeline-complete");
		MessageManager::LogDiagnostic(
			"VoxelRenderer: block-only Cuboids shading active "
			"(GPU expansion, hidden-face masks, and side gradient)."
		);
		return true;
	}

	bool DiligentVoxelRenderer::EnsureLegacyInstanceCapacity(
		size_t requiredInstances
	)
	{
		if(requiredInstances == 0) return true;
		if(requiredInstances > MaxVoxelInstances || _device == nullptr ||
			_instancedPipeline == nullptr) {
			return false;
		}
		if(_instanceBuffer != nullptr && _instancedResources != nullptr &&
			requiredInstances <= _instanceBufferCapacity) {
			return true;
		}
		uint64_t capacity = _compactFeatureEnabled ? 4096 : MaxVoxelInstances;
		while(capacity < requiredInstances && capacity < MaxVoxelInstances) {
			capacity = std::min<uint64_t>(capacity * 2, MaxVoxelInstances);
		}
		Diligent::BufferDesc instanceDesc;
		instanceDesc.Name = "SNES voxel instance buffer";
		instanceDesc.Size = sizeof(GpuVoxelInstance) * capacity;
		instanceDesc.Usage = Diligent::USAGE_DEFAULT;
		instanceDesc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
		instanceDesc.CPUAccessFlags = Diligent::CPU_ACCESS_NONE;
		instanceDesc.Mode = Diligent::BUFFER_MODE_STRUCTURED;
		instanceDesc.ElementByteStride = sizeof(GpuVoxelInstance);
		Diligent::IBuffer* replacement = nullptr;
		_device->CreateBuffer(instanceDesc, nullptr, &replacement);
		if(replacement == nullptr) return false;
		Diligent::IShaderResourceBinding* resources = nullptr;
		_instancedPipeline->CreateShaderResourceBinding(&resources, true);
		Diligent::IShaderResourceVariable* variable = resources != nullptr
			? resources->GetVariableByName(
				Diligent::SHADER_TYPE_VERTEX,
				"g_Instances"
			)
			: nullptr;
		if(variable == nullptr) {
			if(resources != nullptr) resources->Release();
			replacement->Release();
			return false;
		}
		variable->Set(replacement->GetDefaultView(
			Diligent::BUFFER_VIEW_SHADER_RESOURCE
		));
		if(_instancedResources != nullptr) _instancedResources->Release();
		if(_instanceBuffer != nullptr) _instanceBuffer->Release();
		_instancedResources = resources;
		_instanceBuffer = replacement;
		_instanceBufferCapacity = capacity;
		_uploadedFrameNumber = 0;
		_uploadedBackgroundAttributeRevision = 0;
		_uploadedBackgroundInstanceCount = 0;
		_uploadedInstanceCount = 0;
		return true;
	}

	bool DiligentVoxelRenderer::ConfigureAntiAliasing(
		uint32_t requestedSamples,
		const SupersamplingSettings& supersampling
	)
	{
		const uint32_t profileValue = requestedSamples;
		requestedSamples = requestedSamples == 1 ? 1 : 2;
		const uint32_t requestedScale =
			supersampling.InternalResolutionScale == 2 ||
			supersampling.InternalResolutionScale == 4
				? supersampling.InternalResolutionScale : 1;
		if(_renderTargetWidth > 8192U / requestedScale ||
			_renderTargetHeight > 8192U / requestedScale) return false;
		const uint32_t requestedWidth = _renderTargetWidth * requestedScale;
		const uint32_t requestedHeight = _renderTargetHeight * requestedScale;
		const bool needsPostprocess = requestedSamples > 1 || requestedScale > 1;
		const bool hasRequestedTargets =
			_depthTexture != nullptr && _depthView != nullptr &&
			(!needsPostprocess ||
				(_fxaaColorTexture != nullptr &&
					_fxaaColorView != nullptr &&
					_fxaaResources != nullptr));
		const bool pipelineReady = _frameConstants != nullptr &&
			(_compactFeatureEnabled
				? _compactPipeline != nullptr &&
					_compactComputePipeline != nullptr &&
					_compactComputeConstants != nullptr
				: _instancedPipeline != nullptr &&
					_instancedResources != nullptr);
		if(_requestedAntiAliasingSamples == requestedSamples &&
			_requestedInternalResolutionScale == requestedScale &&
			_activeDownsampleFilter == supersampling.Filter &&
			hasRequestedTargets && pipelineReady) {
			return true;
		}
		if(!IsReady() || _renderTarget == nullptr ||
			_renderTargetWidth == 0 || _renderTargetHeight == 0 ||
			_renderTargetFormat == 0) {
			return false;
		}

		_context->SetRenderTargets(
			0,
			nullptr,
			nullptr,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE
		);
		ReleaseAntiAliasingTargets();
		_requestedAntiAliasingSamples = requestedSamples;
		_requestedInternalResolutionScale = requestedScale;
		_activeDownsampleFilter = supersampling.Filter;
		_internalTargetWidth = requestedWidth;
		_internalTargetHeight = requestedHeight;

		auto createTargets = [this](bool postprocess) {
			Diligent::TextureDesc depthDesc;
			depthDesc.Name = "SNES voxel depth buffer";
			depthDesc.Type = Diligent::RESOURCE_DIM_TEX_2D;
			depthDesc.Width = _internalTargetWidth;
			depthDesc.Height = _internalTargetHeight;
			depthDesc.Format = Diligent::TEX_FORMAT_D32_FLOAT;
			depthDesc.SampleCount = 1;
			depthDesc.BindFlags = Diligent::BIND_DEPTH_STENCIL;
			_device->CreateTexture(depthDesc, nullptr, &_depthTexture);
			if(_depthTexture == nullptr) {
				return false;
			}
			_depthView = _depthTexture->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL
			);
			if(_depthView == nullptr) {
				return false;
			}
			if(!postprocess) {
				return true;
			}

			Diligent::TextureDesc colorDesc;
			colorDesc.Name = "SNES voxel FXAA color buffer";
			colorDesc.Type = Diligent::RESOURCE_DIM_TEX_2D;
			colorDesc.Width = _internalTargetWidth;
			colorDesc.Height = _internalTargetHeight;
			colorDesc.Format =
				(Diligent::TEXTURE_FORMAT)_renderTargetFormat;
			colorDesc.SampleCount = 1;
			colorDesc.BindFlags = Diligent::BIND_RENDER_TARGET |
				Diligent::BIND_SHADER_RESOURCE;
			_device->CreateTexture(
				colorDesc,
				nullptr,
				&_fxaaColorTexture
			);
			if(_fxaaColorTexture == nullptr) {
				return false;
			}
			_fxaaColorView =
				_fxaaColorTexture->GetDefaultView(
					Diligent::TEXTURE_VIEW_RENDER_TARGET
				);
			return _fxaaColorView != nullptr &&
				_fxaaColorTexture->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE
				) != nullptr;
		};

		uint32_t newSamples = requestedSamples;
		if(!createTargets(newSamples > 1 || requestedScale > 1)) {
			ReleaseAntiAliasingTargets();
			if(requestedScale > 1) {
				RejectFallbackInDevelopment(
					_runtimeMode,
					"supersampling render-target creation failed"
				);
				return false;
			}
			if(newSamples > 1) {
				RejectFallbackInDevelopment(
					_runtimeMode,
					"FXAA render-target creation failed and would fall back to 1x"
				);
				MessageManager::Log(
					"VoxelRenderer: FXAA is unavailable for the current "
					"D3D11 target; "
					"falling back to 1x."
				);
				newSamples = 1;
			}
			if(!createTargets(false)) {
				ReleaseAntiAliasingTargets();
				return false;
			}
		}

		const bool pipelineNeedsRebuild =
			!pipelineReady;
		_activeAntiAliasingSamples = newSamples;
		_activeInternalResolutionScale = requestedScale;
		if(pipelineNeedsRebuild && !CreatePipeline()) {
			ReleaseAntiAliasingTargets();
			if(newSamples == 1 || requestedScale > 1) {
				return false;
			}
			RejectFallbackInDevelopment(
				_runtimeMode,
				"FXAA pipeline creation failed and would fall back to 1x"
			);
			MessageManager::Log(
				"VoxelRenderer: the FXAA pipeline is unavailable; "
				"falling back to 1x."
			);
			newSamples = 1;
			_activeAntiAliasingSamples = 1;
			_requestedAntiAliasingSamples = 1;
			if(!createTargets(false) || !CreatePipeline()) {
				ReleaseAntiAliasingTargets();
				return false;
			}
		}
		if((newSamples > 1 || requestedScale > 1) && !CreateFxaaPipeline()) {
			ReleaseAntiAliasingTargets();
			if(requestedScale > 1) {
				RejectFallbackInDevelopment(
					_runtimeMode,
					"supersampling reduction pipeline is unavailable"
				);
				return false;
			}
			RejectFallbackInDevelopment(
				_runtimeMode,
				"FXAA resources are unavailable and would fall back to 1x"
			);
			newSamples = 1;
			_activeAntiAliasingSamples = 1;
			_activeInternalResolutionScale = 1;
			_requestedAntiAliasingSamples = 1;
			_requestedInternalResolutionScale = 1;
			_internalTargetWidth = _renderTargetWidth;
			_internalTargetHeight = _renderTargetHeight;
			if(!createTargets(false)) return false;
			MessageManager::Log(
				"VoxelRenderer: FXAA resources are unavailable; "
				"falling back to 1x."
			);
		}
		SetRuntimeTargetReady(true);
		MessageManager::LogDiagnostic(
			"VoxelRenderer Cuboids antialiasing: profile=" +
			std::to_string(profileValue) + ", active=" +
			(_activeAntiAliasingSamples > 1 ? "FXAA" : "off") +
			", raster=" + std::to_string(_activeInternalResolutionScale) +
			"x, reduce=" + (_activeDownsampleFilter == DownsampleFilter::Box
				? "box" : "nearest") + "."
		);
		return true;
	}

	bool DiligentVoxelRenderer::SetRenderTarget(ID3D11Texture2D* renderTarget)
	{
		ReleaseRenderTarget();
		if(!IsReady() || renderTarget == nullptr) {
			return false;
		}

		Diligent::RefCntAutoPtr<Diligent::IRenderDeviceD3D11> d3d11Device(_device, Diligent::IID_RenderDeviceD3D11);
		if(!d3d11Device) {
			return false;
		}
		d3d11Device->CreateTexture2DFromD3DResource(renderTarget, Diligent::RESOURCE_STATE_UNKNOWN, &_renderTarget);
		if(_renderTarget == nullptr) {
			return false;
		}

		const Diligent::TextureDesc& targetDesc = _renderTarget->GetDesc();
		_renderTargetView = _renderTarget->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET);
		_renderTargetWidth = targetDesc.Width;
		_renderTargetHeight = targetDesc.Height;
		uint32_t newFormat = (uint32_t)targetDesc.Format;
		if(_renderTargetView == nullptr || _renderTargetWidth == 0 || _renderTargetHeight == 0) {
			ReleaseRenderTarget();
			return false;
		}

		const bool formatChanged = _renderTargetFormat != newFormat;
		_renderTargetFormat = newFormat;
		if(formatChanged) {
			ReleasePipeline();
		}
		const bool created = ConfigureAntiAliasing(
			1,
			SupersamplingSettings {}
		);
		SetRuntimeTargetReady(created);
		return created;
	}

	void DiligentVoxelRenderer::Shutdown()
	{
		_runtimeMode = ProfileRuntimeMode::Production;
		ReleaseRenderTarget();
		ReleasePipeline();
		ReleaseCompactQueries();
		ReleaseLegacyGpuTimingQueries();
		_renderTargetFormat = 0;
		SetRuntimeBackendReady(false);
		_drawLogged = false;
		if(_context != nullptr) {
			_context->Release();
			_context = nullptr;
		}
		if(_device != nullptr) {
			_device->Release();
			_device = nullptr;
		}
		if(_d3d11Context != nullptr) {
			_d3d11Context->Release();
			_d3d11Context = nullptr;
		}
		if(_d3d11Device != nullptr) {
			_d3d11Device->Release();
			_d3d11Device = nullptr;
		}
	}
}
