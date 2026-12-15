#include "Common.h"
#include "DiligentVoxelRenderer.h"
#include "DiligentVoxelGpuTypes.h"
#include "DiligentVoxelMemoryTelemetry.h"
#include "DiligentVoxelShaderSources.h"
#include "DiligentVoxelPrecompiledDeviceProxy.h"
#include "../Runtime/VoxelPathQualityStatus.h"
#include "Core/Shared/MessageManager.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Shader.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "External/DiligentCore/Graphics/GraphicsTools/interface/MapHelper.hpp"

#include <algorithm>
#include <cmath>
#include <string>

using VoxelRenderer::BackendDetails::FrameConstants;
using VoxelRenderer::BackendDetails::GpuDirectionalShadowConstants;
using VoxelRenderer::BackendDetails::GpuGtaoConstants;
using VoxelRenderer::BackendDetails::GpuEnhancedPresentConstants;
using VoxelRenderer::BackendDetails::GpuVolumetricConstants;
using VoxelRenderer::BackendDetails::LogRendererMemoryStage;
using VoxelRenderer::BackendDetails::MaxModelSlices;
using VoxelRenderer::BackendShaders::InstancedVoxelShader;
using VoxelRenderer::BackendShaders::ModelSliceShader;
using VoxelRenderer::BackendShaders::VoxelEnhancedPresentShader;
using VoxelRenderer::BackendShaders::VoxelGtaoShader;
using VoxelRenderer::BackendShaders::VoxelVolumetricShader;

namespace VoxelRenderer
{
	namespace
	{
		void PopulateAdvancedPresentConstants(
			GpuEnhancedPresentConstants& constants,
			const FrameView& frame,
			const EffectiveEnhancedQuality& quality
		)
		{
			constants.AdvancedLighting = quality.AdvancedLighting;
			const bool useEnvironment =
				quality.Visual.EnvironmentEnabled != 0;
			const float radianceScale = useEnvironment
				? quality.Visual.EnvironmentIntensity
				: frame.ActiveLighting.AmbientIntensity;
			constants.AerialRadiance[0] = (useEnvironment
				? quality.Visual.HorizonColorR
				: frame.ActiveLighting.AmbientColorR) * radianceScale *
				frame.ActiveLighting.Exposure;
			constants.AerialRadiance[1] = (useEnvironment
				? quality.Visual.HorizonColorG
				: frame.ActiveLighting.AmbientColorG) * radianceScale *
				frame.ActiveLighting.Exposure;
			constants.AerialRadiance[2] = (useEnvironment
				? quality.Visual.HorizonColorB
				: frame.ActiveLighting.AmbientColorB) * radianceScale *
				frame.ActiveLighting.Exposure;
			constants.AerialNearPlane = frame.ActiveCamera.NearPlane;
			constants.AerialFarPlane = frame.ActiveCamera.FarPlane;
		}

		GpuDirectionalShadowConstants BuildDirectionalShadowState(
			const FrameView& frame
		)
		{
			GpuDirectionalShadowConstants result;
			const bool surfaceShadow =
				frame.ActiveVisualEffects.SoftShadowsEnabled != 0 &&
				frame.ActiveLighting.DirectionalIntensity > 0.0001f &&
				frame.ActivePathLook.ContactShadowStrength > 0.0001f;
			const bool volumetricShadow =
				frame.ActiveVolumetricLighting.Enabled != 0 &&
				frame.ActiveVolumetricLighting.ScatteringStrength > 0.0001f &&
				frame.ActiveVolumetricLighting.Density > 0.0001f &&
				frame.ActiveLighting.DirectionalIntensity > 0.0001f;
			result.Enabled = surfaceShadow || volumetricShadow;
			result.Strength = surfaceShadow
				? std::clamp(frame.ActivePathLook.ContactShadowStrength,
					0.0f, 1.0f)
				: 0.0f;
			result.AngularRadius = std::clamp(
				frame.ActiveVisualEffects.ShadowAngularRadius, 0.0f, 0.35f
			);
			struct Vector3 { float X, Y, Z; };
			auto dot = [](const Vector3& first, const Vector3& second) {
				return first.X * second.X + first.Y * second.Y +
					first.Z * second.Z;
			};
			auto cross = [](const Vector3& first, const Vector3& second) {
				return Vector3{
					first.Y * second.Z - first.Z * second.Y,
					first.Z * second.X - first.X * second.Z,
					first.X * second.Y - first.Y * second.X
				};
			};
			auto normalize = [&dot](const Vector3& value) {
				const float lengthSquared = dot(value, value);
				if(lengthSquared <= 0.000001f) {
					return Vector3{ 0.0f, 0.0f, 1.0f };
				}
				const float inverseLength = 1.0f / std::sqrt(lengthSquared);
				return Vector3{
					value.X * inverseLength,
					value.Y * inverseLength,
					value.Z * inverseLength
				};
			};
			const Vector3 forward = normalize({
				frame.ActiveLighting.DirectionX,
				frame.ActiveLighting.DirectionY,
				frame.ActiveLighting.DirectionZ
			});
			const Vector3 reference = std::abs(forward.Z) < 0.92f
				? Vector3{ 0.0f, 0.0f, 1.0f }
				: Vector3{ 0.0f, 1.0f, 0.0f };
			const Vector3 right = normalize(cross(reference, forward));
			const Vector3 up = normalize(cross(forward, right));
			result.Right[0] = right.X;
			result.Right[1] = right.Y;
			result.Right[2] = right.Z;
			result.Up[0] = up.X;
			result.Up[1] = up.Y;
			result.Up[2] = up.Z;
			result.Forward[0] = forward.X;
			result.Forward[1] = forward.Y;
			result.Forward[2] = forward.Z;

			float minimumLayerX = 0.0f;
			float maximumLayerX = 0.0f;
			float minimumLayerY = 0.0f;
			float maximumLayerY = 0.0f;
			float minimumLayerZ = 0.0f;
			float maximumLayerZ = 0.0f;
			for(const LayerOffset& offset : frame.ActiveLayerOffsets.Values) {
				minimumLayerX = std::min(minimumLayerX, offset.X);
				maximumLayerX = std::max(maximumLayerX, offset.X);
				minimumLayerY = std::min(minimumLayerY, offset.Y);
				maximumLayerY = std::max(maximumLayerY, offset.Y);
				minimumLayerZ = std::min(minimumLayerZ, offset.Z);
				maximumLayerZ = std::max(maximumLayerZ, offset.Z);
			}
			const float minimumWorld[3] = {
				minimumLayerX - 24.0f,
				minimumLayerY - 24.0f,
				minimumLayerZ - 64.0f
			};
			const float maximumWorld[3] = {
				(float)frame.SourceWidth + maximumLayerX + 24.0f,
				(float)frame.SourceHeight + maximumLayerY + 24.0f,
				maximumLayerZ + 128.0f
			};
			float minimumU = std::numeric_limits<float>::max();
			float minimumV = std::numeric_limits<float>::max();
			float minimumDepth = std::numeric_limits<float>::max();
			float maximumU = std::numeric_limits<float>::lowest();
			float maximumV = std::numeric_limits<float>::lowest();
			float maximumDepth = std::numeric_limits<float>::lowest();
			for(uint32_t corner = 0; corner < 8; corner++) {
				const Vector3 world = {
					(corner & 1U) != 0U ? maximumWorld[0] : minimumWorld[0],
					(corner & 2U) != 0U ? maximumWorld[1] : minimumWorld[1],
					(corner & 4U) != 0U ? maximumWorld[2] : minimumWorld[2]
				};
				const float u = dot(world, right);
				const float v = dot(world, up);
				const float depth = dot(world, forward);
				minimumU = std::min(minimumU, u);
				maximumU = std::max(maximumU, u);
				minimumV = std::min(minimumV, v);
				maximumV = std::max(maximumV, v);
				minimumDepth = std::min(minimumDepth, depth);
				maximumDepth = std::max(maximumDepth, depth);
			}
			const float squareExtent = std::max(
				std::max(maximumU - minimumU, maximumV - minimumV),
				64.0f
			);
			result.TexelWorldSize = squareExtent / 1024.0f;
			float centerU = (minimumU + maximumU) * 0.5f;
			float centerV = (minimumV + maximumV) * 0.5f;
			centerU = std::round(centerU / result.TexelWorldSize) *
				result.TexelWorldSize;
			centerV = std::round(centerV / result.TexelWorldSize) *
				result.TexelWorldSize;
			result.MinimumU = centerU - squareExtent * 0.5f;
			result.MinimumV = centerV - squareExtent * 0.5f;
			result.MinimumDepth = minimumDepth - 24.0f;
			const float depthExtent = std::max(
				maximumDepth - minimumDepth + 48.0f, 64.0f
			);
			result.InverseExtent[0] = 1.0f / squareExtent;
			result.InverseExtent[1] = 1.0f / squareExtent;
			result.InverseExtent[2] = 1.0f / depthExtent;
			result.DepthBias = std::max(
				0.00012f,
				result.TexelWorldSize / depthExtent * 0.75f
			);
			return result;
		}
	}

	bool DiligentVoxelRenderer::ConfigureEnhancedPresentation(
		uint32_t width,
		uint32_t height
	)
	{
		if(!IsReady() || _frameConstants == nullptr ||
			_fxaaColorTexture == nullptr || _renderTargetFormat == 0 ||
			width == 0 || height == 0 || width > 1024 || height > 960) {
			return false;
		}
		if(_pathGtaoPipeline != nullptr &&
			_pathGtaoDenoisePipeline != nullptr &&
			_pathTraceWidth == width && _pathTraceHeight == height &&
			_pathRasterWidth == _internalTargetWidth &&
			_pathRasterHeight == _internalTargetHeight) {
			return _pathPresentResources != nullptr ||
				BindEnhancedPresentationResources();
		}
		ReleaseEnhancedPresentation();

		auto fail = [this]() {
			ReleaseEnhancedPresentation();
			return false;
		};
		Diligent::RefCntAutoPtr<Diligent::IShader> gtaoShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> gtaoDenoiseShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> volumetricShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> volumetricFilterShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> presentVertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> composePixelShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> presentPixelShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> bloomExtractShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> bloomDownsampleShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> bloomUpsampleShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> blockVertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> faceVertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> blockLinearShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> blockGBufferShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> modelVertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> modelLinearShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> modelGBufferShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> shadowBlockVertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> shadowModelVertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> shadowModelPixelShader;
		Diligent::ShaderCreateInfo shaderInfo;
		shaderInfo.SourceLanguage = Diligent::SHADER_SOURCE_LANGUAGE_HLSL;
		shaderInfo.ShaderCompiler = Diligent::SHADER_COMPILER_FXC;
		shaderInfo.Source = VoxelGtaoShader;
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_COMPUTE;
		shaderInfo.EntryPoint = "gtaoCS";
		shaderInfo.Desc.Name = "SNES dedicated GTAO shader";
		_device->CreateShader(shaderInfo, &gtaoShader);
		shaderInfo.EntryPoint = "gtaoDenoiseCS";
		shaderInfo.Desc.Name = "SNES dedicated GTAO spatial filter shader";
		_device->CreateShader(shaderInfo, &gtaoDenoiseShader);
		shaderInfo.Source = VoxelVolumetricShader;
		shaderInfo.EntryPoint = "volumetricLightingCS";
		shaderInfo.Desc.Name = "SNES directional volumetric lighting shader";
		_device->CreateShader(shaderInfo, &volumetricShader);
		shaderInfo.EntryPoint = "volumetricFilterCS";
		shaderInfo.Desc.Name = "SNES volumetric bilateral filter shader";
		_device->CreateShader(shaderInfo, &volumetricFilterShader);
		shaderInfo.Source = VoxelEnhancedPresentShader;
		shaderInfo.EntryPoint = "enhancedPresentVS";
		shaderInfo.Desc.Name = "SNES voxel Enhanced presentation vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		_device->CreateShader(shaderInfo, &presentVertexShader);
		shaderInfo.EntryPoint = "enhancedComposePS";
		shaderInfo.Desc.Name = "SNES voxel Enhanced HDR composition shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		_device->CreateShader(shaderInfo, &composePixelShader);
		shaderInfo.EntryPoint = "enhancedPresentPS";
		shaderInfo.Desc.Name = "SNES voxel Enhanced presentation pixel shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		_device->CreateShader(shaderInfo, &presentPixelShader);
		shaderInfo.EntryPoint = "enhancedBloomExtractPS";
		shaderInfo.Desc.Name = "SNES voxel HDR bloom extraction shader";
		_device->CreateShader(shaderInfo, &bloomExtractShader);
		shaderInfo.EntryPoint = "enhancedBloomDownsamplePS";
		shaderInfo.Desc.Name = "SNES voxel dual-Kawase bloom downsample shader";
		_device->CreateShader(shaderInfo, &bloomDownsampleShader);
		shaderInfo.EntryPoint = "enhancedBloomUpsamplePS";
		shaderInfo.Desc.Name = "SNES voxel dual-Kawase bloom upsample shader";
		_device->CreateShader(shaderInfo, &bloomUpsampleShader);
		shaderInfo.Source = InstancedVoxelShader;
		shaderInfo.EntryPoint = "enhancedBlockVS";
		shaderInfo.Desc.Name = "SNES Enhanced raster block vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		_device->CreateShader(shaderInfo, &blockVertexShader);
		if(_faceStreamSupported) {
			shaderInfo.EntryPoint = "faceVS";
			shaderInfo.Desc.Name = "SNES Enhanced visible-face vertex shader";
			_device->CreateShader(shaderInfo, &faceVertexShader);
			if(!faceVertexShader) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: Enhanced face shader."
				);
				_faceStreamSupported = false;
				_optimizationStats.FaceStreamFallbacks++;
			}
		}
		shaderInfo.EntryPoint = "enhancedLinearPS";
		shaderInfo.Desc.Name = "SNES Enhanced HDR block pixel shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		_device->CreateShader(shaderInfo, &blockLinearShader);
		shaderInfo.EntryPoint = "enhancedGBufferPS";
		shaderInfo.Desc.Name = "SNES Enhanced block G-buffer pixel shader";
		_device->CreateShader(shaderInfo, &blockGBufferShader);
		shaderInfo.EntryPoint = "directionalShadowBlockVS";
		shaderInfo.Desc.Name = "SNES directional shadow block vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		_device->CreateShader(shaderInfo, &shadowBlockVertexShader);
		shaderInfo.Source = ModelSliceShader;
		shaderInfo.EntryPoint = "modelVS";
		shaderInfo.Desc.Name = "SNES Enhanced model vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		_device->CreateShader(shaderInfo, &modelVertexShader);
		shaderInfo.EntryPoint = "modelEnhancedLinearPS";
		shaderInfo.Desc.Name = "SNES Enhanced HDR model pixel shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		_device->CreateShader(shaderInfo, &modelLinearShader);
		shaderInfo.EntryPoint = "modelEnhancedGBufferPS";
		shaderInfo.Desc.Name = "SNES Enhanced model G-buffer pixel shader";
		_device->CreateShader(shaderInfo, &modelGBufferShader);
		shaderInfo.EntryPoint = "directionalShadowModelVS";
		shaderInfo.Desc.Name = "SNES directional shadow model vertex shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		_device->CreateShader(shaderInfo, &shadowModelVertexShader);
		shaderInfo.EntryPoint = "directionalShadowModelPS";
		shaderInfo.Desc.Name = "SNES directional shadow model pixel shader";
		shaderInfo.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		_device->CreateShader(shaderInfo, &shadowModelPixelShader);
		if(!gtaoShader || !gtaoDenoiseShader ||
			!presentVertexShader || !composePixelShader || !presentPixelShader ||
			!bloomExtractShader || !bloomDownsampleShader ||
			!bloomUpsampleShader ||
			!blockVertexShader || !blockLinearShader || !blockGBufferShader ||
			!modelVertexShader || !modelLinearShader || !modelGBufferShader ||
			!shadowBlockVertexShader || !shadowModelVertexShader ||
			!shadowModelPixelShader) {
			return fail();
		}

		Diligent::BufferDesc constantsDesc;
		constantsDesc.Name = "SNES voxel GTAO constants";
		constantsDesc.Size = sizeof(GpuGtaoConstants);
		constantsDesc.Usage = Diligent::USAGE_DYNAMIC;
		constantsDesc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
		constantsDesc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
		_device->CreateBuffer(constantsDesc, nullptr, &_gtaoConstants);
		constantsDesc.Name = "SNES voxel volumetric constants";
		constantsDesc.Size = sizeof(GpuVolumetricConstants);
		_device->CreateBuffer(constantsDesc, nullptr, &_volumetricConstants);
		constantsDesc.Name = "SNES voxel Enhanced presentation constants";
		constantsDesc.Size = sizeof(GpuEnhancedPresentConstants);
		_device->CreateBuffer(
			constantsDesc,
			nullptr,
			&_pathPresentConstants
		);
		constantsDesc.Name = "SNES directional shadow constants";
		constantsDesc.Size = sizeof(GpuDirectionalShadowConstants);
		_device->CreateBuffer(
			constantsDesc,
			nullptr,
			&_directionalShadowConstants
		);

		auto createTexture = [this](
			const char* name,
			uint32_t textureWidth,
			uint32_t textureHeight,
			Diligent::TEXTURE_FORMAT format,
			Diligent::BIND_FLAGS bindFlags,
			Diligent::ITexture** output
		) {
			Diligent::TextureDesc description;
			description.Name = name;
			description.Type = Diligent::RESOURCE_DIM_TEX_2D;
			description.Width = textureWidth;
			description.Height = textureHeight;
			description.Format = format;
			description.BindFlags = bindFlags;
			_device->CreateTexture(description, nullptr, output);
			return *output != nullptr;
		};
		const Diligent::BIND_FLAGS rasterFlags =
			Diligent::BIND_RENDER_TARGET | Diligent::BIND_SHADER_RESOURCE;
		const Diligent::BIND_FLAGS historyFlags =
			Diligent::BIND_SHADER_RESOURCE | Diligent::BIND_UNORDERED_ACCESS;
		if(!createTexture("SNES path raster indirect",
			_internalTargetWidth, _internalTargetHeight,
			Diligent::TEX_FORMAT_RGBA16_FLOAT, rasterFlags,
			&_pathRasterIndirect) ||
			!createTexture("SNES path raster directional",
				_internalTargetWidth, _internalTargetHeight,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, rasterFlags,
				&_pathRasterDirect) ||
			!createTexture("SNES path raster unoccluded",
				_internalTargetWidth, _internalTargetHeight,
				Diligent::TEX_FORMAT_R11G11B10_FLOAT, rasterFlags,
				&_pathRasterUnoccluded) ||
			!createTexture("SNES path raster depth",
				_internalTargetWidth, _internalTargetHeight,
				Diligent::TEX_FORMAT_D32_FLOAT,
				Diligent::BIND_DEPTH_STENCIL, &_pathRasterDepth) ||
			!createTexture("SNES path G-buffer depth", width, height,
				Diligent::TEX_FORMAT_D32_FLOAT,
				Diligent::BIND_DEPTH_STENCIL, &_pathGBufferDepth)) {
			return fail();
		}
		if(!createTexture("SNES Enhanced G-buffer position", width, height,
			Diligent::TEX_FORMAT_RGBA32_FLOAT, rasterFlags,
			&_pathGBufferPositionDepth) ||
			!createTexture("SNES Enhanced G-buffer normal", width, height,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, rasterFlags,
				&_pathGBufferNormalRoughness) ||
			!createTexture("SNES Enhanced G-buffer presentation", width, height,
				Diligent::TEX_FORMAT_RG16_FLOAT, rasterFlags,
				&_pathGBufferPresentationFactor) ||
			!createTexture("SNES Enhanced G-buffer surface", width, height,
				Diligent::TEX_FORMAT_R32_UINT, rasterFlags,
				&_pathGBufferSurfaceData) ||
			!createTexture("SNES GTAO raw", width, height,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, historyFlags,
				&_gtaoRaw) ||
			!createTexture("SNES GTAO scratch", width, height,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, historyFlags,
				&_gtaoScratch) ||
			!createTexture("SNES GTAO filtered", width, height,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, historyFlags,
				&_gtaoFiltered) ||
			!createTexture("SNES volumetric raw", width, height,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, historyFlags,
				&_volumetricRaw) ||
			!createTexture("SNES volumetric scratch", width, height,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, historyFlags,
				&_volumetricScratch) ||
			!createTexture("SNES volumetric filtered", width, height,
				Diligent::TEX_FORMAT_RGBA16_FLOAT, historyFlags,
				&_volumetricFiltered)) {
			return fail();
		}
		const uint32_t bloomHalfWidth = std::max<uint32_t>(
			1, _internalTargetWidth / 2
		);
		const uint32_t bloomHalfHeight = std::max<uint32_t>(
			1, _internalTargetHeight / 2
		);
		const uint32_t bloomQuarterWidth = std::max<uint32_t>(
			1, _internalTargetWidth / 4
		);
		const uint32_t bloomQuarterHeight = std::max<uint32_t>(
			1, _internalTargetHeight / 4
		);
		const uint32_t bloomEighthWidth = std::max<uint32_t>(
			1, _internalTargetWidth / 8
		);
		const uint32_t bloomEighthHeight = std::max<uint32_t>(
			1, _internalTargetHeight / 8
		);
		if(!createTexture("SNES path composed HDR", _internalTargetWidth,
			_internalTargetHeight, Diligent::TEX_FORMAT_R11G11B10_FLOAT,
			rasterFlags, &_pathComposedHdr) ||
			!createTexture("SNES stable directional shadow depth", 1024, 1024,
				Diligent::TEX_FORMAT_D32_FLOAT,
				Diligent::BIND_DEPTH_STENCIL |
					Diligent::BIND_SHADER_RESOURCE,
				&_directionalShadowDepth) ||
			!createTexture("SNES path bloom half", bloomHalfWidth,
			bloomHalfHeight, Diligent::TEX_FORMAT_R11G11B10_FLOAT,
			rasterFlags, &_pathBloomHalf) ||
			!createTexture("SNES path bloom quarter", bloomQuarterWidth,
				bloomQuarterHeight, Diligent::TEX_FORMAT_R11G11B10_FLOAT,
				rasterFlags, &_pathBloomQuarter) ||
			!createTexture("SNES path bloom eighth", bloomEighthWidth,
				bloomEighthHeight, Diligent::TEX_FORMAT_R11G11B10_FLOAT,
				rasterFlags, &_pathBloomEighth) ||
			!createTexture("SNES path bloom quarter reconstructed",
				bloomQuarterWidth, bloomQuarterHeight,
				Diligent::TEX_FORMAT_R11G11B10_FLOAT, rasterFlags,
				&_pathBloomQuarterUpsampled) ||
			!createTexture("SNES path bloom filtered", bloomHalfWidth,
				bloomHalfHeight, Diligent::TEX_FORMAT_R11G11B10_FLOAT,
				rasterFlags, &_pathBloomFiltered)) {
			return fail();
		}

		// Generate a deterministic progressive blue-noise rank texture once per
		// path-resource lifetime. Maintaining the nearest selected-point distance
		// makes this O(N^2), bounded to two 64x64 channels.
		auto generateRanks = [](uint32_t seed) {
			constexpr uint32_t Side = 64;
			constexpr uint32_t Count = Side * Side;
			std::vector<float> distances(
				Count,
				std::numeric_limits<float>::max()
			);
			std::vector<uint8_t> selected(Count, 0);
			std::vector<uint16_t> ranks(Count, 0);
			uint32_t current = seed % Count;
			for(uint32_t rank = 0; rank < Count; rank++) {
				selected[current] = 1;
				ranks[current] = (uint16_t)rank;
				const int currentX = (int)(current & (Side - 1));
				const int currentY = (int)(current >> 6);
				float bestDistance = -1.0f;
				uint32_t best = current;
				for(uint32_t candidate = 0; candidate < Count; candidate++) {
					if(selected[candidate] != 0) continue;
					int dx = std::abs(
						(int)(candidate & (Side - 1)) - currentX
					);
					int dy = std::abs((int)(candidate >> 6) - currentY);
					dx = std::min(dx, (int)Side - dx);
					dy = std::min(dy, (int)Side - dy);
					const float squared = (float)(dx * dx + dy * dy);
					distances[candidate] = std::min(
						distances[candidate], squared
					);
					const uint32_t tie = candidate * 747796405u + seed;
					const uint32_t bestTie = best * 747796405u + seed;
					if(distances[candidate] > bestDistance ||
						(distances[candidate] == bestDistance && tie > bestTie)) {
						bestDistance = distances[candidate];
						best = candidate;
					}
				}
				current = best;
			}
			return ranks;
		};
		const std::vector<uint16_t> redRanks = generateRanks(0x1529u);
		const std::vector<uint16_t> greenRanks = generateRanks(0x2f6bu);
		std::vector<uint8_t> blueNoise(64 * 64 * 2);
		for(size_t index = 0; index < redRanks.size(); index++) {
			blueNoise[index * 2] = (uint8_t)(
				((uint32_t)redRanks[index] * 255u + 2048u) / 4096u
			);
			blueNoise[index * 2 + 1] = (uint8_t)(
				((uint32_t)greenRanks[index] * 255u + 2048u) / 4096u
			);
		}
		Diligent::TextureDesc noiseDesc;
		noiseDesc.Name = "SNES path blue-noise ranks";
		noiseDesc.Type = Diligent::RESOURCE_DIM_TEX_2D;
		noiseDesc.Width = 64;
		noiseDesc.Height = 64;
		noiseDesc.Format = Diligent::TEX_FORMAT_RG8_UNORM;
		noiseDesc.Usage = Diligent::USAGE_IMMUTABLE;
		noiseDesc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
		Diligent::TextureSubResData noiseSubresource(
			blueNoise.data(),
			64 * 2
		);
		Diligent::TextureData noiseData(&noiseSubresource, 1);
		_device->CreateTexture(noiseDesc, &noiseData, &_pathBlueNoise);
		Diligent::SamplerDesc samplerDesc;
		samplerDesc.Name = "SNES voxel Enhanced presentation sampler";
		samplerDesc.MinFilter = Diligent::FILTER_TYPE_LINEAR;
		samplerDesc.MagFilter = Diligent::FILTER_TYPE_LINEAR;
		samplerDesc.MipFilter = Diligent::FILTER_TYPE_POINT;
		samplerDesc.AddressU = Diligent::TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressV = Diligent::TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressW = Diligent::TEXTURE_ADDRESS_CLAMP;
		_device->CreateSampler(samplerDesc, &_pathSampler);
		if(_gtaoConstants == nullptr || _pathPresentConstants == nullptr ||
			_pathBlueNoise == nullptr ||
			_pathSampler == nullptr) {
			return fail();
		}
		auto createComputePipeline = [this](
			const char* name,
			Diligent::IShader* shader,
			Diligent::IPipelineState** destination
		) {
			Diligent::ComputePipelineStateCreateInfo info;
			info.PSODesc.Name = name;
			info.PSODesc.ResourceLayout.DefaultVariableType =
				Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
			info.pCS = shader;
			_device->CreateComputePipelineState(info, destination);
			return *destination != nullptr;
		};
		if(!createComputePipeline(
			"SNES dedicated GTAO pipeline",
			gtaoShader,
			&_pathGtaoPipeline
		) || !createComputePipeline(
			"SNES dedicated GTAO spatial filter pipeline",
			gtaoDenoiseShader,
			&_pathGtaoDenoisePipeline
		)) {
			return fail();
		}
		auto createSurfacePipeline = [this](
			const char* name,
			Diligent::IShader* vertexShader,
			Diligent::IShader* pixelShader,
			bool model,
			bool gBuffer,
			Diligent::IPipelineState** output
		) {
			Diligent::GraphicsPipelineStateCreateInfo info;
			info.PSODesc.Name = name;
			info.PSODesc.ResourceLayout.DefaultVariableType =
				Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
			info.GraphicsPipeline.NumRenderTargets = gBuffer ? 4 : 3;
			if(gBuffer) {
				info.GraphicsPipeline.RTVFormats[0] =
					Diligent::TEX_FORMAT_RGBA32_FLOAT;
				info.GraphicsPipeline.RTVFormats[1] =
					Diligent::TEX_FORMAT_RGBA16_FLOAT;
				info.GraphicsPipeline.RTVFormats[2] =
					Diligent::TEX_FORMAT_R32_UINT;
				info.GraphicsPipeline.RTVFormats[3] =
					Diligent::TEX_FORMAT_RG16_FLOAT;
			} else {
				info.GraphicsPipeline.RTVFormats[0] =
					Diligent::TEX_FORMAT_RGBA16_FLOAT;
				info.GraphicsPipeline.RTVFormats[1] =
					Diligent::TEX_FORMAT_RGBA16_FLOAT;
				info.GraphicsPipeline.RTVFormats[2] =
					Diligent::TEX_FORMAT_R11G11B10_FLOAT;
			}
			info.GraphicsPipeline.DSVFormat = Diligent::TEX_FORMAT_D32_FLOAT;
			info.GraphicsPipeline.PrimitiveTopology =
				Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
			info.GraphicsPipeline.RasterizerDesc.CullMode = model
				? Diligent::CULL_MODE_NONE
				: Diligent::CULL_MODE_BACK;
			info.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise = false;
			info.GraphicsPipeline.DepthStencilDesc.DepthEnable = true;
			info.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = true;
			info.GraphicsPipeline.DepthStencilDesc.DepthFunc =
				Diligent::COMPARISON_FUNC_LESS;
			info.pVS = vertexShader;
			info.pPS = pixelShader;
			_device->CreateGraphicsPipelineState(info, output);
			return *output != nullptr;
		};
		if(!createSurfacePipeline("SNES path block HDR pipeline",
			blockVertexShader, blockLinearShader, false, false,
			&_pathBlockLinearPipeline) ||
			!createSurfacePipeline("SNES path block G-buffer pipeline",
				blockVertexShader, blockGBufferShader, false, true,
				&_pathBlockGBufferPipeline) ||
			!createSurfacePipeline("SNES path model HDR pipeline",
				modelVertexShader, modelLinearShader, true, false,
				&_pathModelLinearPipeline) ||
			!createSurfacePipeline("SNES path model G-buffer pipeline",
				modelVertexShader, modelGBufferShader, true, true,
				&_pathModelGBufferPipeline)) {
			return fail();
		}
		if(volumetricShader && volumetricFilterShader &&
			_volumetricConstants != nullptr) {
			if(!createComputePipeline(
				"SNES directional volumetric lighting pipeline",
				volumetricShader,
				&_volumetricPipeline
			) || !createComputePipeline(
				"SNES volumetric bilateral filter pipeline",
				volumetricFilterShader,
				&_volumetricFilterPipeline
			)) {
				MessageManager::Log(
					"VoxelRenderer: volumetric lighting pipeline unavailable; "
					"other Enhanced effects remain active."
				);
			}
		} else {
			MessageManager::Log(
				"VoxelRenderer: volumetric lighting shader unavailable; other "
				"Enhanced effects remain active."
			);
		}
		auto createDirectionalShadowPipeline = [this](
			const char* name,
			Diligent::IShader* vertexShader,
			Diligent::IShader* pixelShader,
			bool model,
			Diligent::IPipelineState** output
		) {
			Diligent::GraphicsPipelineStateCreateInfo info;
			info.PSODesc.Name = name;
			info.PSODesc.ResourceLayout.DefaultVariableType =
				Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
			info.GraphicsPipeline.NumRenderTargets = 0;
			info.GraphicsPipeline.DSVFormat = Diligent::TEX_FORMAT_D32_FLOAT;
			info.GraphicsPipeline.PrimitiveTopology =
				Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
			info.GraphicsPipeline.RasterizerDesc.CullMode = model
				? Diligent::CULL_MODE_NONE
				: Diligent::CULL_MODE_BACK;
			info.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise = false;
			info.GraphicsPipeline.DepthStencilDesc.DepthEnable = true;
			info.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = true;
			info.GraphicsPipeline.DepthStencilDesc.DepthFunc =
				Diligent::COMPARISON_FUNC_LESS;
			info.pVS = vertexShader;
			info.pPS = pixelShader;
			_device->CreateGraphicsPipelineState(info, output);
			return *output != nullptr;
		};
		if(!createDirectionalShadowPipeline(
			"SNES stable directional shadow block pipeline",
			shadowBlockVertexShader, nullptr, false,
			&_directionalShadowBlockPipeline) ||
			!createDirectionalShadowPipeline(
				"SNES stable directional shadow model pipeline",
				shadowModelVertexShader, shadowModelPixelShader, true,
				&_directionalShadowModelPipeline)) {
			return fail();
		}
		if(_faceStreamSupported &&
			(!createSurfacePipeline("SNES path visible-face HDR pipeline",
				faceVertexShader, blockLinearShader, false, false,
				&_pathFaceLinearPipeline) ||
			!createSurfacePipeline("SNES path visible-face G-buffer pipeline",
				faceVertexShader, blockGBufferShader, false, true,
				&_pathFaceGBufferPipeline))) {
			MessageManager::LogDiagnostic(
				"VoxelRenderer BG face stream setup failed: Path face PSO."
			);
			if(_pathFaceLinearPipeline != nullptr) {
				_pathFaceLinearPipeline->Release();
				_pathFaceLinearPipeline = nullptr;
			}
			if(_pathFaceGBufferPipeline != nullptr) {
				_pathFaceGBufferPipeline->Release();
				_pathFaceGBufferPipeline = nullptr;
			}
			_faceStreamSupported = false;
			_optimizationStats.FaceStreamFallbacks++;
		}
		Diligent::GraphicsPipelineStateCreateInfo presentInfo;
		presentInfo.PSODesc.Name = "SNES voxel Enhanced presentation pipeline";
		presentInfo.PSODesc.ResourceLayout.DefaultVariableType =
			Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		presentInfo.GraphicsPipeline.NumRenderTargets = 1;
		presentInfo.GraphicsPipeline.RTVFormats[0] =
			(Diligent::TEXTURE_FORMAT)_renderTargetFormat;
		presentInfo.GraphicsPipeline.PrimitiveTopology =
			Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		presentInfo.GraphicsPipeline.RasterizerDesc.CullMode =
			Diligent::CULL_MODE_NONE;
		presentInfo.GraphicsPipeline.RasterizerDesc.ScissorEnable = true;
		presentInfo.GraphicsPipeline.DepthStencilDesc.DepthEnable = false;
		presentInfo.pVS = presentVertexShader;
		presentInfo.pPS = presentPixelShader;
		_device->CreateGraphicsPipelineState(
			presentInfo,
			&_pathPresentPipeline
		);
		if(_pathPresentPipeline == nullptr) return fail();
		auto createBloomPipeline = [this, &presentVertexShader](
			const char* name,
			Diligent::IShader* pixelShader,
			Diligent::IPipelineState** output
		) {
			Diligent::GraphicsPipelineStateCreateInfo info;
			info.PSODesc.Name = name;
			info.PSODesc.ResourceLayout.DefaultVariableType =
				Diligent::SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
			info.GraphicsPipeline.NumRenderTargets = 1;
			info.GraphicsPipeline.RTVFormats[0] =
				Diligent::TEX_FORMAT_R11G11B10_FLOAT;
			info.GraphicsPipeline.PrimitiveTopology =
				Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
			info.GraphicsPipeline.RasterizerDesc.CullMode =
				Diligent::CULL_MODE_NONE;
			info.GraphicsPipeline.DepthStencilDesc.DepthEnable = false;
			info.pVS = presentVertexShader;
			info.pPS = pixelShader;
			_device->CreateGraphicsPipelineState(info, output);
			return *output != nullptr;
		};
		if(!createBloomPipeline("SNES path HDR composition pipeline",
			composePixelShader, &_pathComposePipeline) ||
			!createBloomPipeline("SNES HDR bloom extraction pipeline",
			bloomExtractShader, &_pathBloomExtractPipeline) ||
			!createBloomPipeline("SNES dual-Kawase bloom downsample pipeline",
				bloomDownsampleShader, &_pathBloomDownsamplePipeline) ||
			!createBloomPipeline("SNES dual-Kawase bloom upsample pipeline",
				bloomUpsampleShader, &_pathBloomUpsamplePipeline)) {
			return fail();
		}

		_pathGtaoPipeline->CreateShaderResourceBinding(
			&_pathGtaoResources,
			true
		);
		_pathGtaoDenoisePipeline->CreateShaderResourceBinding(
			&_pathGtaoDenoiseResources,
			true
		);
		if(_volumetricPipeline != nullptr &&
			_volumetricFilterPipeline != nullptr) {
			_volumetricPipeline->CreateShaderResourceBinding(
				&_volumetricResources, true
			);
			for(auto*& resources : _volumetricFilterResources) {
				_volumetricFilterPipeline->CreateShaderResourceBinding(
					&resources, true
				);
			}
		}
		_pathComposePipeline->CreateShaderResourceBinding(
			&_pathComposeResources,
			true
		);
		_pathPresentPipeline->CreateShaderResourceBinding(
			&_pathPresentResources,
			true
		);
		_pathBloomExtractPipeline->CreateShaderResourceBinding(
			&_pathBloomExtractResources, true
		);
		for(uint32_t index = 0; index < 2; index++) {
			_pathBloomDownsamplePipeline->CreateShaderResourceBinding(
				&_pathBloomDownsampleResources[index], true
			);
		}
		for(uint32_t index = 0; index < 3; index++) {
			_pathBloomUpsamplePipeline->CreateShaderResourceBinding(
				&_pathBloomUpsampleResources[index], true
			);
		}
		_pathBlockLinearPipeline->CreateShaderResourceBinding(
			&_pathBlockLinearResources, true
		);
		_pathBlockGBufferPipeline->CreateShaderResourceBinding(
			&_pathBlockGBufferResources, true
		);
		if(_faceStreamSupported) {
			_pathFaceLinearPipeline->CreateShaderResourceBinding(
				&_pathFaceLinearResources, true
			);
			_pathFaceGBufferPipeline->CreateShaderResourceBinding(
				&_pathFaceGBufferResources, true
			);
			if(_pathFaceLinearResources == nullptr ||
				_pathFaceGBufferResources == nullptr) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: Path face SRB."
				);
				if(_pathFaceLinearResources != nullptr) {
					_pathFaceLinearResources->Release();
					_pathFaceLinearResources = nullptr;
				}
				if(_pathFaceGBufferResources != nullptr) {
					_pathFaceGBufferResources->Release();
					_pathFaceGBufferResources = nullptr;
				}
				_faceStreamSupported = false;
				_optimizationStats.FaceStreamFallbacks++;
			}
		}
		_pathModelLinearPipeline->CreateShaderResourceBinding(
			&_pathModelLinearResources, true
		);
		_pathModelGBufferPipeline->CreateShaderResourceBinding(
			&_pathModelGBufferResources, true
		);
		_directionalShadowBlockPipeline->CreateShaderResourceBinding(
			&_directionalShadowBlockResources, true
		);
		_directionalShadowModelPipeline->CreateShaderResourceBinding(
			&_directionalShadowModelResources, true
		);
		if(
			_pathGtaoResources == nullptr ||
			_pathGtaoDenoiseResources == nullptr ||
			_pathComposeResources == nullptr ||
			_pathPresentResources == nullptr ||
			_pathBloomExtractResources == nullptr ||
			_pathBloomDownsampleResources[0] == nullptr ||
			_pathBloomDownsampleResources[1] == nullptr ||
			_pathBloomUpsampleResources[0] == nullptr ||
			_pathBloomUpsampleResources[1] == nullptr ||
			_pathBloomUpsampleResources[2] == nullptr ||
			_pathBlockLinearResources == nullptr ||
			_pathBlockGBufferResources == nullptr ||
			_pathModelLinearResources == nullptr ||
			_pathModelGBufferResources == nullptr ||
			_directionalShadowBlockResources == nullptr ||
			_directionalShadowModelResources == nullptr) {
			return fail();
		}

		auto set = [](Diligent::IShaderResourceBinding* resources,
			Diligent::SHADER_TYPE stage, const char* name, auto* resource) {
			Diligent::IShaderResourceVariable* variable =
				resources->GetVariableByName(stage, name);
			if(variable == nullptr || resource == nullptr) return false;
			variable->Set(resource);
			return true;
		};
		auto setOptional = [&set](Diligent::IShaderResourceBinding* resources,
			Diligent::SHADER_TYPE stage, const char* name, auto* resource) {
			return resource == nullptr ||
				set(resources, stage, name, resource);
		};
		const bool resourcesComplete =
			set(_pathGtaoResources, Diligent::SHADER_TYPE_COMPUTE,
				"FrameConstants", _frameConstants) &&
			set(_pathGtaoResources, Diligent::SHADER_TYPE_COMPUTE,
				"GtaoConstants", _gtaoConstants) &&
			set(_pathGtaoResources, Diligent::SHADER_TYPE_COMPUTE,
				"g_BlueNoise", _pathBlueNoise->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathGtaoDenoiseResources, Diligent::SHADER_TYPE_COMPUTE,
				"GtaoConstants", _gtaoConstants) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"g_RasterIndirect", _pathRasterIndirect->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"g_RasterDirect", _pathRasterDirect->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"g_RasterUnoccluded", _pathRasterUnoccluded->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"g_FilteredGtao", _gtaoFiltered->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"g_DirectionalShadowMap",
				_directionalShadowDepth->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"g_FilteredVolumetric",
				_volumetricFiltered->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathPresentResources, Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathPresentResources, Diligent::SHADER_TYPE_PIXEL,
				"g_ComposedHdr", _pathComposedHdr->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathPresentResources, Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathPresentResources, Diligent::SHADER_TYPE_PIXEL,
				"g_BloomTexture", _pathBloomHalf->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomExtractResources, Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathBloomExtractResources, Diligent::SHADER_TYPE_PIXEL,
				"g_ComposedHdr", _pathComposedHdr->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomExtractResources, Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathBloomDownsampleResources[0], Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathBloomDownsampleResources[0], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomInput", _pathBloomHalf->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomDownsampleResources[0], Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathBloomDownsampleResources[1], Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathBloomDownsampleResources[1], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomInput", _pathBloomQuarter->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomDownsampleResources[1], Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathBloomUpsampleResources[0], Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathBloomUpsampleResources[0], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomInput", _pathBloomQuarter->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomUpsampleResources[0], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomLow", _pathBloomEighth->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomUpsampleResources[0], Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathBloomUpsampleResources[1], Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathBloomUpsampleResources[1], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomInput", _pathBloomHalf->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomUpsampleResources[1], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomLow", _pathBloomQuarterUpsampled->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomUpsampleResources[1], Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathBloomUpsampleResources[2], Diligent::SHADER_TYPE_PIXEL,
				"EnhancedPresentConstants", _pathPresentConstants) &&
			set(_pathBloomUpsampleResources[2], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomInput", _pathBloomHalf->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomUpsampleResources[2], Diligent::SHADER_TYPE_PIXEL,
				"g_BloomLow", _pathBloomQuarter->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			set(_pathBloomUpsampleResources[2], Diligent::SHADER_TYPE_PIXEL,
				"g_EnhancedSampler", _pathSampler) &&
			set(_pathBlockLinearResources, Diligent::SHADER_TYPE_VERTEX,
				"FrameConstants", _frameConstants) &&
			set(_pathBlockLinearResources, Diligent::SHADER_TYPE_PIXEL,
				"FrameConstants", _frameConstants) &&
			setOptional(_pathBlockLinearResources,
				Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerNoise",
				_emissionFlickerNoise == nullptr
					? nullptr
					: _emissionFlickerNoise->GetDefaultView(
						Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
			setOptional(_pathBlockLinearResources,
				Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerSampler",
				_emissionFlickerSampler) &&
			set(_pathBlockGBufferResources, Diligent::SHADER_TYPE_VERTEX,
				"FrameConstants", _frameConstants) &&
			set(_pathBlockGBufferResources, Diligent::SHADER_TYPE_PIXEL,
				"FrameConstants", _frameConstants) &&
			set(_pathModelLinearResources, Diligent::SHADER_TYPE_VERTEX,
				"g_ModelSlices", _modelSliceBuffer->GetDefaultView(
					Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
			set(_pathModelLinearResources, Diligent::SHADER_TYPE_VERTEX,
				"FrameConstants", _frameConstants) &&
			set(_pathModelLinearResources, Diligent::SHADER_TYPE_PIXEL,
				"FrameConstants", _frameConstants) &&
			set(_pathModelLinearResources, Diligent::SHADER_TYPE_PIXEL,
				"g_ModelSampler", _modelSampler) &&
			set(_pathModelGBufferResources, Diligent::SHADER_TYPE_VERTEX,
				"g_ModelSlices", _modelSliceBuffer->GetDefaultView(
					Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
			set(_pathModelGBufferResources, Diligent::SHADER_TYPE_VERTEX,
				"FrameConstants", _frameConstants) &&
			set(_pathModelGBufferResources, Diligent::SHADER_TYPE_PIXEL,
				"FrameConstants", _frameConstants) &&
			set(_pathModelGBufferResources, Diligent::SHADER_TYPE_PIXEL,
				"g_ModelSampler", _modelSampler) &&
			set(_directionalShadowBlockResources,
				Diligent::SHADER_TYPE_VERTEX,
				"FrameConstants", _frameConstants) &&
			set(_directionalShadowBlockResources,
				Diligent::SHADER_TYPE_VERTEX,
				"DirectionalShadowConstants", _directionalShadowConstants) &&
			set(_directionalShadowModelResources,
				Diligent::SHADER_TYPE_VERTEX,
				"g_ModelSlices", _modelSliceBuffer->GetDefaultView(
					Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
			set(_directionalShadowModelResources,
				Diligent::SHADER_TYPE_VERTEX,
				"FrameConstants", _frameConstants) &&
			set(_directionalShadowModelResources,
				Diligent::SHADER_TYPE_VERTEX,
				"DirectionalShadowConstants", _directionalShadowConstants) &&
			set(_directionalShadowModelResources,
				Diligent::SHADER_TYPE_PIXEL,
				"g_ModelSampler", _modelSampler);
		if(!resourcesComplete) return fail();

		_volumetricAvailable = false;
		if(_volumetricResources != nullptr &&
			_volumetricFilterResources[0] != nullptr &&
			_volumetricFilterResources[1] != nullptr &&
			_volumetricConstants != nullptr) {
			const auto shaderResource = [](Diligent::ITexture* texture) {
				return texture == nullptr ? nullptr : texture->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE
				);
			};
			const auto unorderedAccess = [](Diligent::ITexture* texture) {
				return texture == nullptr ? nullptr : texture->GetDefaultView(
					Diligent::TEXTURE_VIEW_UNORDERED_ACCESS
				);
			};
			const bool rayResourcesComplete =
				set(_volumetricResources, Diligent::SHADER_TYPE_COMPUTE,
					"VolumetricConstants", _volumetricConstants) &&
				set(_volumetricResources, Diligent::SHADER_TYPE_COMPUTE,
					"g_VolumetricPositionDepth",
					shaderResource(_pathGBufferPositionDepth)) &&
				set(_volumetricResources, Diligent::SHADER_TYPE_COMPUTE,
					"g_VolumetricSurfaceData",
					shaderResource(_pathGBufferSurfaceData)) &&
				set(_volumetricResources, Diligent::SHADER_TYPE_COMPUTE,
					"g_VolumetricBlueNoise",
					shaderResource(_pathBlueNoise)) &&
				set(_volumetricResources, Diligent::SHADER_TYPE_COMPUTE,
					"g_VolumetricShadowMap",
					shaderResource(_directionalShadowDepth)) &&
				set(_volumetricResources, Diligent::SHADER_TYPE_COMPUTE,
					"g_VolumetricOutput", unorderedAccess(_volumetricRaw));
			auto bindFilter = [&](Diligent::IShaderResourceBinding* resources,
				Diligent::ITexture* input, Diligent::ITexture* output) {
				return
					set(resources, Diligent::SHADER_TYPE_COMPUTE,
						"VolumetricConstants", _volumetricConstants) &&
					set(resources, Diligent::SHADER_TYPE_COMPUTE,
						"g_VolumetricFilterPositionDepth",
						shaderResource(_pathGBufferPositionDepth)) &&
					set(resources, Diligent::SHADER_TYPE_COMPUTE,
						"g_VolumetricFilterSurfaceData",
						shaderResource(_pathGBufferSurfaceData)) &&
					set(resources, Diligent::SHADER_TYPE_COMPUTE,
						"g_VolumetricFilterInput", shaderResource(input)) &&
					set(resources, Diligent::SHADER_TYPE_COMPUTE,
						"g_VolumetricFilterOutput", unorderedAccess(output));
			};
			_volumetricAvailable = rayResourcesComplete &&
				bindFilter(_volumetricFilterResources[0],
					_volumetricRaw, _volumetricScratch) &&
				bindFilter(_volumetricFilterResources[1],
					_volumetricScratch, _volumetricFiltered);
		}
		if(!_volumetricAvailable) {
			MessageManager::Log(
				"VoxelRenderer: volumetric lighting resources unavailable; "
				"other Enhanced effects remain active."
			);
		}
		if(_faceStreamSupported) {
			const bool faceResourcesComplete =
				set(_pathFaceLinearResources, Diligent::SHADER_TYPE_VERTEX,
					"FrameConstants", _frameConstants) &&
				set(_pathFaceLinearResources, Diligent::SHADER_TYPE_PIXEL,
					"FrameConstants", _frameConstants) &&
				setOptional(_pathFaceLinearResources,
					Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerNoise",
					_emissionFlickerNoise == nullptr
						? nullptr
						: _emissionFlickerNoise->GetDefaultView(
							Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) &&
				setOptional(_pathFaceLinearResources,
					Diligent::SHADER_TYPE_PIXEL, "g_EmissionFlickerSampler",
					_emissionFlickerSampler) &&
				set(_pathFaceGBufferResources, Diligent::SHADER_TYPE_VERTEX,
					"FrameConstants", _frameConstants) &&
				set(_pathFaceGBufferResources, Diligent::SHADER_TYPE_PIXEL,
					"FrameConstants", _frameConstants);
			if(!faceResourcesComplete) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream setup failed: Path static binding."
				);
				_faceStreamSupported = false;
				_optimizationStats.FaceStreamFallbacks++;
			}
		}
		auto variable = [](Diligent::IShaderResourceBinding* resources,
			Diligent::SHADER_TYPE stage, const char* name) {
			if(resources == nullptr) return
				static_cast<Diligent::IShaderResourceVariable*>(nullptr);
			return resources->GetVariableByName(stage, name);
		};
		_pathBlockLinearBlocksVariable = variable(_pathBlockLinearResources,
			Diligent::SHADER_TYPE_VERTEX, "g_EnhancedBlocksRaster");
		_pathBlockGBufferBlocksVariable = variable(_pathBlockGBufferResources,
			Diligent::SHADER_TYPE_VERTEX, "g_EnhancedBlocksRaster");
		_pathModelLinearVerticesVariable = variable(_pathModelLinearResources,
			Diligent::SHADER_TYPE_VERTEX, "g_ModelVertices");
		_pathModelLinearTextureVariable = variable(_pathModelLinearResources,
			Diligent::SHADER_TYPE_PIXEL, "g_BaseColor");
		_pathModelGBufferVerticesVariable = variable(_pathModelGBufferResources,
			Diligent::SHADER_TYPE_VERTEX, "g_ModelVertices");
		_pathModelGBufferTextureVariable = variable(_pathModelGBufferResources,
			Diligent::SHADER_TYPE_PIXEL, "g_BaseColor");
		_directionalShadowBlocksVariable = variable(
			_directionalShadowBlockResources,
			Diligent::SHADER_TYPE_VERTEX, "g_DirectionalShadowBlocks");
		_directionalShadowModelVerticesVariable = variable(
			_directionalShadowModelResources,
			Diligent::SHADER_TYPE_VERTEX, "g_ModelVertices");
		_directionalShadowModelTextureVariable = variable(
			_directionalShadowModelResources,
			Diligent::SHADER_TYPE_PIXEL, "g_BaseColor");
		_pathComposeShadowMapVariable = variable(
			_pathComposeResources,
			Diligent::SHADER_TYPE_PIXEL, "g_DirectionalShadowMap");
		_pathPresentBloomVariable = variable(_pathPresentResources,
			Diligent::SHADER_TYPE_PIXEL, "g_BloomTexture");
		const char* gtaoVariableNames[] = {
			"g_CurrentPositionDepth", "g_CurrentNormalRoughness",
			"g_CurrentSurfaceData", "g_OutputShadow"
		};
		for(size_t index = 0; index < _pathGtaoTextureVariables.size();
			index++) {
			_pathGtaoTextureVariables[index] = variable(
				_pathGtaoResources, Diligent::SHADER_TYPE_COMPUTE,
				gtaoVariableNames[index]
			);
		}
		const char* gtaoDenoiseVariableNames[] = {
			"g_FilterPositionDepth", "g_FilterNormalRoughness",
			"g_FilterSurfaceData", "g_FilterInputShadow",
			"g_FilterOutputShadow"
		};
		for(size_t index = 0;
			index < _pathGtaoDenoiseTextureVariables.size(); index++) {
			_pathGtaoDenoiseTextureVariables[index] = variable(
				_pathGtaoDenoiseResources, Diligent::SHADER_TYPE_COMPUTE,
				gtaoDenoiseVariableNames[index]
			);
		}
		const char* composeVariableNames[] = {
			"g_GBufferPositionDepth", "g_GBufferNormalRoughness",
			"g_GBufferPresentationFactor", "g_GBufferSurfaceData",
			"g_FilteredVolumetric"
		};
		for(size_t index = 0; index < _pathComposeTextureVariables.size();
			index++) {
			_pathComposeTextureVariables[index] = variable(
				_pathComposeResources, Diligent::SHADER_TYPE_PIXEL,
				composeVariableNames[index]
			);
		}
		const char* presentVariableNames[] = {
			"g_ComposedHdr", "g_BloomTexture"
		};
		for(size_t index = 0; index < _pathPresentTextureVariables.size();
			index++) {
			_pathPresentTextureVariables[index] = variable(
				_pathPresentResources, Diligent::SHADER_TYPE_PIXEL,
				presentVariableNames[index]
			);
		}
		_pathPresentBloomVariable = _pathPresentTextureVariables[1];
		auto allVariables = [](const auto& values) {
			return std::all_of(values.begin(), values.end(), [](auto* value) {
				return value != nullptr;
			});
		};
		if(
			_pathBlockLinearBlocksVariable == nullptr ||
			_pathBlockGBufferBlocksVariable == nullptr ||
			_pathModelLinearVerticesVariable == nullptr ||
			_pathModelLinearTextureVariable == nullptr ||
			_pathModelGBufferVerticesVariable == nullptr ||
			_pathModelGBufferTextureVariable == nullptr ||
			_directionalShadowBlocksVariable == nullptr ||
			_directionalShadowModelVerticesVariable == nullptr ||
			_directionalShadowModelTextureVariable == nullptr ||
			_pathComposeShadowMapVariable == nullptr ||
			_pathPresentBloomVariable == nullptr ||
			!allVariables(_pathGtaoTextureVariables) ||
			!allVariables(_pathGtaoDenoiseTextureVariables) ||
			!allVariables(_pathComposeTextureVariables) ||
			!allVariables(_pathPresentTextureVariables)) {
			return fail();
		}
		_pathTraceWidth = width;
		_pathTraceHeight = height;
		_pathRasterWidth = _internalTargetWidth;
		_pathRasterHeight = _internalTargetHeight;
		_pathSurfaceActive = false;
		_pathFailureLogged = false;
		_directionalShadowState = {};
		_directionalShadowFrameActive = false;
		_volumetricFrameReady = false;
		_volumetricFailureLogged = false;
		if(!CreateEnhancedGpuTimingQueries()) {
			PathQualityStatusStorage& status =
				GetPathQualityStatusStorage();
			_enhancedTimingQueryFailures++;
			status.QueriesHealthy.store(
				0, std::memory_order_release
			);
			status.QueryFailureCount.store(
				_enhancedTimingQueryFailures, std::memory_order_relaxed
			);
		}
		_pathBoundedBytes =
			// One 36-byte G-buffer/depth set, three GTAO and three volumetric
			// RGBA16 surfaces.
			(uint64_t)width * height * 84 +
			// Two RGBA16 plus one R11G11B10 raster target (20 B/pixel), depth (4),
			// composed R11G11B10 HDR (4), and five dual-Kawase surfaces.
			(uint64_t)_internalTargetWidth * _internalTargetHeight * 28 +
			(uint64_t)1024 * 1024 * 4 +
			(uint64_t)64 * 64 * 2 +
			(uint64_t)4 * (
				(uint64_t)bloomHalfWidth * bloomHalfHeight * 2 +
				(uint64_t)bloomQuarterWidth * bloomQuarterHeight * 2 +
				(uint64_t)bloomEighthWidth * bloomEighthHeight
			);
		MessageManager::LogDiagnostic(
			"VoxelRenderer Enhanced Cuboids resources ready: " +
			std::to_string(width) + "x" + std::to_string(height) +
			", GTAO=dedicated-screen-space, volumetric=" +
			(_volumetricAvailable ? "ready" : "unavailable") +
			", boundedBytes=" + std::to_string(_pathBoundedBytes) + "."
		);
		LogRendererMemoryStage("enhanced-cuboids-ready");
		return true;
	}

	bool DiligentVoxelRenderer::BindEnhancedPresentationResources()
	{
		if(_pathPresentPipeline == nullptr ||
			_pathPresentConstants == nullptr || _pathSampler == nullptr ||
			_pathComposedHdr == nullptr || _pathBloomHalf == nullptr) {
			return false;
		}
		if(_pathPresentResources != nullptr) {
			_pathPresentResources->Release();
			_pathPresentResources = nullptr;
		}
		_pathPresentTextureVariables.fill(nullptr);
		_pathPresentBloomVariable = nullptr;
		_pathPresentPipeline->CreateShaderResourceBinding(
			&_pathPresentResources,
			true
		);
		if(_pathPresentResources == nullptr) return false;
		auto set = [this](const char* name, auto* resource) {
			Diligent::IShaderResourceVariable* variable =
				_pathPresentResources->GetVariableByName(
					Diligent::SHADER_TYPE_PIXEL,
					name
				);
			if(variable == nullptr || resource == nullptr) return false;
			variable->Set(resource);
			return true;
		};
		if(!set("EnhancedPresentConstants", _pathPresentConstants) ||
			!set("g_ComposedHdr", _pathComposedHdr->GetDefaultView(
				Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) ||
			!set("g_BloomTexture", _pathBloomHalf->GetDefaultView(
				Diligent::TEXTURE_VIEW_SHADER_RESOURCE)) ||
			!set("g_EnhancedSampler", _pathSampler)) {
			_pathPresentResources->Release();
			_pathPresentResources = nullptr;
			return false;
		}
		const char* textureNames[] = { "g_ComposedHdr", "g_BloomTexture" };
		for(size_t index = 0; index < _pathPresentTextureVariables.size();
			index++) {
			_pathPresentTextureVariables[index] =
				_pathPresentResources->GetVariableByName(
					Diligent::SHADER_TYPE_PIXEL, textureNames[index]
				);
			if(_pathPresentTextureVariables[index] == nullptr) return false;
		}
		_pathPresentBloomVariable = _pathPresentTextureVariables[1];
		MessageManager::LogDiagnostic(
			"VoxelRenderer Enhanced presentation rebound; bounded textures "
			"and shader pipelines were reused."
		);
		return true;
	}

	bool DiligentVoxelRenderer::BeginEnhancedSurfaceFrame(
		const FrameView& frame
	)
	{
		_pathSurfaceActive = false;
		if(_pathRasterIndirect == nullptr || _pathRasterDirect == nullptr ||
			_pathRasterUnoccluded == nullptr ||
			_pathRasterDepth == nullptr || _pathGBufferDepth == nullptr ||
			_pathTraceWidth == 0 || _pathTraceHeight == 0) {
			return false;
		}
		_directionalShadowState = BuildDirectionalShadowState(frame);
		_directionalShadowFrameActive =
			_directionalShadowState.Enabled != 0 &&
			_directionalShadowDepth != nullptr &&
			_directionalShadowConstants != nullptr &&
			_directionalShadowBlockPipeline != nullptr &&
			_directionalShadowModelPipeline != nullptr;
		_directionalShadowState.Enabled =
			_directionalShadowFrameActive ? 1U : 0U;
		if(_directionalShadowConstants != nullptr) {
			Diligent::MapHelper<GpuDirectionalShadowConstants> mappedShadow(
				_context, _directionalShadowConstants,
				Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD
			);
			*mappedShadow = _directionalShadowState;
		}
		if(_directionalShadowFrameActive) {
			Diligent::ITextureView* shadowDepth =
				_directionalShadowDepth->GetDefaultView(
					Diligent::TEXTURE_VIEW_DEPTH_STENCIL
				);
			if(shadowDepth == nullptr) return false;
			_context->SetRenderTargets(
				0, nullptr, shadowDepth,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->ClearDepthStencil(
				shadowDepth, Diligent::CLEAR_DEPTH_FLAG, 1.0f, 0,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
		}
		Diligent::ITextureView* hdrTargets[] = {
			_pathRasterIndirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			),
			_pathRasterDirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			),
			_pathRasterUnoccluded->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			)
		};
		Diligent::ITextureView* gBufferTargets[] = {
			_pathGBufferPositionDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			),
			_pathGBufferNormalRoughness->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			),
			_pathGBufferSurfaceData->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			),
			_pathGBufferPresentationFactor->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			)
		};
		Diligent::ITextureView* hdrDepth = _pathRasterDepth->GetDefaultView(
			Diligent::TEXTURE_VIEW_DEPTH_STENCIL
		);
		Diligent::ITextureView* gBufferDepth =
			_pathGBufferDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL
			);
		if(hdrTargets[0] == nullptr || hdrTargets[1] == nullptr ||
			hdrTargets[2] == nullptr ||
			gBufferTargets[0] == nullptr || gBufferTargets[1] == nullptr ||
			gBufferTargets[2] == nullptr || gBufferTargets[3] == nullptr ||
			hdrDepth == nullptr || gBufferDepth == nullptr) {
			return false;
		}
		const float clearColor[4] = {};
		_context->SetRenderTargets(
			3, hdrTargets, hdrDepth,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->ClearRenderTarget(
			hdrTargets[0], clearColor,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->ClearRenderTarget(
			hdrTargets[1], clearColor,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->ClearRenderTarget(
			hdrTargets[2], clearColor,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->ClearDepthStencil(
			hdrDepth, Diligent::CLEAR_DEPTH_FLAG, 1.0f, 0,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->SetRenderTargets(
			4, gBufferTargets, gBufferDepth,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		for(Diligent::ITextureView* target : gBufferTargets) {
			_context->ClearRenderTarget(
				target, clearColor,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
		}
		_context->ClearDepthStencil(
			gBufferDepth, Diligent::CLEAR_DEPTH_FLAG, 1.0f, 0,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->SetRenderTargets(
			3, hdrTargets, hdrDepth,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport viewport(
			(float)frame.ViewportX * _activeInternalResolutionScale,
			(float)frame.ViewportY * _activeInternalResolutionScale,
			(float)frame.ViewportWidth * _activeInternalResolutionScale,
			(float)frame.ViewportHeight * _activeInternalResolutionScale
		);
		_context->SetViewports(
			1, &viewport, _internalTargetWidth, _internalTargetHeight
		);
		_pathSurfaceActive = true;
		return true;
	}

	bool DiligentVoxelRenderer::DrawDirectionalShadowBlocks(
		Diligent::IBuffer* blocks,
		uint32_t count,
		uint32_t firstInstance
	)
	{
		if(!_directionalShadowFrameActive || count == 0) return true;
		if(blocks == nullptr || _directionalShadowDepth == nullptr ||
			_directionalShadowBlockPipeline == nullptr ||
			_directionalShadowBlockResources == nullptr ||
			_directionalShadowBlocksVariable == nullptr) return false;
		Diligent::IBufferView* blocksView = blocks->GetDefaultView(
			Diligent::BUFFER_VIEW_SHADER_RESOURCE
		);
		Diligent::ITextureView* shadowDepth =
			_directionalShadowDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL
			);
		if(blocksView == nullptr || shadowDepth == nullptr) return false;
		_directionalShadowBlocksVariable->Set(
			blocksView,
			Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
		);
		_context->SetRenderTargets(
			0, nullptr, shadowDepth,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport shadowViewport(
			0.0f, 0.0f, 1024.0f, 1024.0f
		);
		_context->SetViewports(1, &shadowViewport, 1024, 1024);
		_context->SetPipelineState(_directionalShadowBlockPipeline);
		_context->CommitShaderResources(
			_directionalShadowBlockResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->Draw(Diligent::DrawAttribs(
			36, Diligent::DRAW_FLAG_VERIFY_ALL, count, 0, firstInstance
		));
		return true;
	}

	bool DiligentVoxelRenderer::DrawDirectionalShadowModelBatch(
		ModelGpuAsset& asset,
		uint32_t firstInstance,
		uint32_t instanceCount
	)
	{
		if(!_directionalShadowFrameActive || instanceCount == 0) return true;
		if(asset.Vertices == nullptr || asset.Texture == nullptr ||
			_directionalShadowDepth == nullptr ||
			_directionalShadowModelPipeline == nullptr ||
			_directionalShadowModelResources == nullptr ||
			_directionalShadowModelVerticesVariable == nullptr ||
			_directionalShadowModelTextureVariable == nullptr) return false;
		Diligent::ITextureView* shadowDepth =
			_directionalShadowDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL
			);
		Diligent::IBufferView* vertices = asset.Vertices->GetDefaultView(
			Diligent::BUFFER_VIEW_SHADER_RESOURCE
		);
		Diligent::ITextureView* texture = asset.Texture->GetDefaultView(
			Diligent::TEXTURE_VIEW_SHADER_RESOURCE
		);
		if(shadowDepth == nullptr || vertices == nullptr || texture == nullptr) {
			return false;
		}
		_directionalShadowModelVerticesVariable->Set(
			vertices, Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
		);
		_directionalShadowModelTextureVariable->Set(
			texture, Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
		);
		_context->SetRenderTargets(
			0, nullptr, shadowDepth,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport shadowViewport(
			0.0f, 0.0f, 1024.0f, 1024.0f
		);
		_context->SetViewports(1, &shadowViewport, 1024, 1024);
		_context->SetPipelineState(_directionalShadowModelPipeline);
		_context->CommitShaderResources(
			_directionalShadowModelResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->Draw(Diligent::DrawAttribs(
			asset.VertexCount, Diligent::DRAW_FLAG_VERIFY_ALL,
			instanceCount, 0, firstInstance
		));
		return true;
	}

	bool DiligentVoxelRenderer::DrawEnhancedBlockStream(
		const FrameView& frame,
		Diligent::IBuffer* blocks,
		uint32_t count,
		uint32_t firstInstance
	)
	{
		if(count == 0) return true;
		if(!_pathSurfaceActive || blocks == nullptr ||
			_pathBlockLinearPipeline == nullptr ||
			_pathBlockGBufferPipeline == nullptr ||
			_pathBlockLinearResources == nullptr ||
			_pathBlockGBufferResources == nullptr) {
			return false;
		}
		Diligent::IBufferView* blocksView = blocks->GetDefaultView(
			Diligent::BUFFER_VIEW_SHADER_RESOURCE
		);
		auto bindBlocks = [blocksView](
			Diligent::IShaderResourceVariable* variable
		) {
			if(variable == nullptr || blocksView == nullptr) return false;
			variable->Set(
				blocksView,
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		if(!bindBlocks(_pathBlockLinearBlocksVariable) ||
			!bindBlocks(_pathBlockGBufferBlocksVariable)) return false;
		if(!DrawDirectionalShadowBlocks(blocks, count, firstInstance)) {
			return false;
		}
		Diligent::ITextureView* initialHdrTargets[] = {
			_pathRasterIndirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterDirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterUnoccluded->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			3, initialHdrTargets,
			_pathRasterDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport initialViewport(
			(float)frame.ViewportX * _activeInternalResolutionScale,
			(float)frame.ViewportY * _activeInternalResolutionScale,
			(float)frame.ViewportWidth * _activeInternalResolutionScale,
			(float)frame.ViewportHeight * _activeInternalResolutionScale
		);
		_context->SetViewports(
			1, &initialViewport, _internalTargetWidth, _internalTargetHeight
		);

		Diligent::DrawAttribs draw(
			36,
			Diligent::DRAW_FLAG_VERIFY_ALL,
			count,
			0,
			firstInstance
		);
		_context->SetPipelineState(_pathBlockLinearPipeline);
		_context->CommitShaderResources(
			_pathBlockLinearResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->Draw(draw);

		Diligent::ITextureView* gBufferTargets[] = {
			_pathGBufferPositionDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferNormalRoughness->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferSurfaceData->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferPresentationFactor->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			4, gBufferTargets,
			_pathGBufferDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport traceViewport(
			0.0f, 0.0f,
			(float)_pathTraceWidth,
			(float)_pathTraceHeight
		);
		_context->SetViewports(
			1, &traceViewport, _pathTraceWidth, _pathTraceHeight
		);
		_context->SetPipelineState(_pathBlockGBufferPipeline);
		_context->CommitShaderResources(
			_pathBlockGBufferResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->Draw(draw);

		Diligent::ITextureView* hdrTargets[] = {
			_pathRasterIndirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterDirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterUnoccluded->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			3, hdrTargets,
			_pathRasterDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport viewport(
			(float)frame.ViewportX * _activeInternalResolutionScale,
			(float)frame.ViewportY * _activeInternalResolutionScale,
			(float)frame.ViewportWidth * _activeInternalResolutionScale,
			(float)frame.ViewportHeight * _activeInternalResolutionScale
		);
		_context->SetViewports(
			1, &viewport, _internalTargetWidth, _internalTargetHeight
		);
		return true;
	}

	bool DiligentVoxelRenderer::DrawEnhancedFaceStream(
		const FrameView& frame,
		Diligent::IBuffer* blocks,
		Diligent::IBuffer* faceRecords,
		Diligent::IBuffer* indirectArgs
	)
	{
		if(!_pathSurfaceActive || blocks == nullptr ||
			faceRecords == nullptr || indirectArgs == nullptr ||
			_pathFaceLinearPipeline == nullptr ||
			_pathFaceGBufferPipeline == nullptr ||
			_pathFaceLinearResources == nullptr ||
			_pathFaceGBufferResources == nullptr) {
			return false;
		}
		Diligent::IBufferView* blocksView = blocks->GetDefaultView(
			Diligent::BUFFER_VIEW_SHADER_RESOURCE
		);
		Diligent::IBufferView* recordsView = faceRecords->GetDefaultView(
			Diligent::BUFFER_VIEW_SHADER_RESOURCE
		);
		auto bind = [](Diligent::IShaderResourceBinding* resources,
			const char* name, Diligent::IBufferView* view) {
			Diligent::IShaderResourceVariable* variable =
				resources->GetVariableByName(
					Diligent::SHADER_TYPE_VERTEX,
					name
				);
			if(variable == nullptr || view == nullptr) return false;
			variable->Set(
				view,
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		if(!bind(_pathFaceLinearResources, "g_FaceBlocksRaster", blocksView) ||
			!bind(_pathFaceLinearResources, "g_FaceRecordsRaster", recordsView) ||
			!bind(_pathFaceGBufferResources, "g_FaceBlocksRaster", blocksView) ||
			!bind(_pathFaceGBufferResources, "g_FaceRecordsRaster", recordsView)) {
			return false;
		}
		auto draw = [&]() {
			_context->DrawIndirect(Diligent::DrawIndirectAttribs(
				indirectArgs,
				Diligent::DRAW_FLAG_VERIFY_ALL,
				1,
				0,
				sizeof(BackendDetails::FaceStreamIndirectArgs),
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			));
		};
		_context->SetPipelineState(_pathFaceLinearPipeline);
		_context->CommitShaderResources(
			_pathFaceLinearResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		draw();

		Diligent::ITextureView* gBufferTargets[] = {
			_pathGBufferPositionDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferNormalRoughness->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferSurfaceData->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferPresentationFactor->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			4, gBufferTargets,
			_pathGBufferDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport traceViewport(
			0.0f, 0.0f,
			(float)_pathTraceWidth,
			(float)_pathTraceHeight
		);
		_context->SetViewports(
			1, &traceViewport, _pathTraceWidth, _pathTraceHeight
		);
		_context->SetPipelineState(_pathFaceGBufferPipeline);
		_context->CommitShaderResources(
			_pathFaceGBufferResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		draw();

		Diligent::ITextureView* hdrTargets[] = {
			_pathRasterIndirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterDirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterUnoccluded->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			3, hdrTargets,
			_pathRasterDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport viewport(
			(float)frame.ViewportX * _activeInternalResolutionScale,
			(float)frame.ViewportY * _activeInternalResolutionScale,
			(float)frame.ViewportWidth * _activeInternalResolutionScale,
			(float)frame.ViewportHeight * _activeInternalResolutionScale
		);
		_context->SetViewports(
			1, &viewport, _internalTargetWidth, _internalTargetHeight
		);
		return true;
	}

	bool DiligentVoxelRenderer::DrawEnhancedModelBatch(
		const FrameView& frame,
		ModelGpuAsset& asset,
		uint32_t firstInstance,
		uint32_t instanceCount
	)
	{
		if(instanceCount == 0) return true;
		if(!_pathSurfaceActive || asset.Vertices == nullptr ||
			asset.Texture == nullptr || _pathModelLinearPipeline == nullptr ||
			_pathModelGBufferPipeline == nullptr ||
			_pathModelLinearResources == nullptr ||
			_pathModelGBufferResources == nullptr) return false;
		auto bindAsset = [&asset](
			Diligent::IShaderResourceVariable* vertices,
			Diligent::IShaderResourceVariable* texture
		) {
			if(vertices == nullptr || texture == nullptr) return false;
			vertices->Set(
				asset.Vertices->GetDefaultView(
					Diligent::BUFFER_VIEW_SHADER_RESOURCE),
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			texture->Set(
				asset.Texture->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE),
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		if(!bindAsset(_pathModelLinearVerticesVariable,
			_pathModelLinearTextureVariable) ||
			!bindAsset(_pathModelGBufferVerticesVariable,
				_pathModelGBufferTextureVariable)) return false;
		if(!DrawDirectionalShadowModelBatch(
			asset, firstInstance, instanceCount
		)) return false;
		Diligent::ITextureView* initialHdrTargets[] = {
			_pathRasterIndirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterDirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterUnoccluded->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			3, initialHdrTargets,
			_pathRasterDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport initialViewport(
			(float)frame.ViewportX * _activeInternalResolutionScale,
			(float)frame.ViewportY * _activeInternalResolutionScale,
			(float)frame.ViewportWidth * _activeInternalResolutionScale,
			(float)frame.ViewportHeight * _activeInternalResolutionScale
		);
		_context->SetViewports(
			1, &initialViewport, _internalTargetWidth, _internalTargetHeight
		);
		Diligent::DrawAttribs draw(
			asset.VertexCount,
			Diligent::DRAW_FLAG_VERIFY_ALL,
			instanceCount,
			0,
			firstInstance
		);
		_context->SetPipelineState(_pathModelLinearPipeline);
		_context->CommitShaderResources(
			_pathModelLinearResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->Draw(draw);

		Diligent::ITextureView* gBufferTargets[] = {
			_pathGBufferPositionDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferNormalRoughness->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferSurfaceData->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathGBufferPresentationFactor->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			4, gBufferTargets,
			_pathGBufferDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport traceViewport(
			0.0f, 0.0f,
			(float)_pathTraceWidth,
			(float)_pathTraceHeight
		);
		_context->SetViewports(
			1, &traceViewport, _pathTraceWidth, _pathTraceHeight
		);
		_context->SetPipelineState(_pathModelGBufferPipeline);
		_context->CommitShaderResources(
			_pathModelGBufferResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->Draw(draw);

		Diligent::ITextureView* hdrTargets[] = {
			_pathRasterIndirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterDirect->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET),
			_pathRasterUnoccluded->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET)
		};
		_context->SetRenderTargets(
			3, hdrTargets,
			_pathRasterDepth->GetDefaultView(
				Diligent::TEXTURE_VIEW_DEPTH_STENCIL),
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport viewport(
			(float)frame.ViewportX * _activeInternalResolutionScale,
			(float)frame.ViewportY * _activeInternalResolutionScale,
			(float)frame.ViewportWidth * _activeInternalResolutionScale,
			(float)frame.ViewportHeight * _activeInternalResolutionScale
		);
		_context->SetViewports(
			1, &viewport, _internalTargetWidth, _internalTargetHeight
		);
		return true;
	}

	bool DiligentVoxelRenderer::RenderGtao(const FrameView&)
	{
		const bool gtaoRequired = RequiresPresentationPass(
			VoxelPresentationPassGtao
		);
		const bool filterRequired = RequiresPresentationPass(
			VoxelPresentationPassGtaoFilter
		);
		if(!gtaoRequired || !_pathSurfaceActive ||
			_pathGtaoPipeline == nullptr || _pathGtaoResources == nullptr ||
			_gtaoConstants == nullptr ||
			(filterRequired && (_pathGtaoDenoisePipeline == nullptr ||
				_pathGtaoDenoiseResources == nullptr))) {
			return false;
		}

		auto setTexture = [](
			Diligent::IShaderResourceVariable* variable,
			Diligent::ITexture* texture,
			Diligent::TEXTURE_VIEW_TYPE viewType
		) {
			if(variable == nullptr || texture == nullptr) return false;
			Diligent::ITextureView* view = texture->GetDefaultView(viewType);
			if(view == nullptr) return false;
			variable->Set(
				view,
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		auto gtaoTexture = [&](size_t index, Diligent::ITexture* texture,
			Diligent::TEXTURE_VIEW_TYPE viewType) {
			return setTexture(
				_pathGtaoTextureVariables[index], texture, viewType
			);
		};
		if(!gtaoTexture(0, _pathGBufferPositionDepth,
				Diligent::TEXTURE_VIEW_SHADER_RESOURCE) ||
			!gtaoTexture(1, _pathGBufferNormalRoughness,
				Diligent::TEXTURE_VIEW_SHADER_RESOURCE) ||
			!gtaoTexture(2, _pathGBufferSurfaceData,
				Diligent::TEXTURE_VIEW_SHADER_RESOURCE) ||
			!gtaoTexture(3, _gtaoRaw,
				Diligent::TEXTURE_VIEW_UNORDERED_ACCESS)) {
			return false;
		}

		auto writeConstants = [&](uint32_t filterStep) {
			Diligent::MapHelper<GpuGtaoConstants> mapped(
				_context, _gtaoConstants, Diligent::MAP_WRITE,
				Diligent::MAP_FLAG_DISCARD
			);
			if(!mapped) return false;
			GpuGtaoConstants values = {};
			values.TraceSize[0] = _pathTraceWidth;
			values.TraceSize[1] = _pathTraceHeight;
			values.DenoiseStep = filterStep;
			*mapped = values;
			return true;
		};
		if(!writeConstants(1)) return false;
		_context->SetRenderTargets(
			0, nullptr, nullptr,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->SetPipelineState(_pathGtaoPipeline);
		_context->CommitShaderResources(
			_pathGtaoResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->DispatchCompute(Diligent::DispatchComputeAttribs(
			(_pathTraceWidth + 7) / 8,
			(_pathTraceHeight + 7) / 8,
			1
		));
		MarkEnhancedGpuStage(EnhancedGpuStage::Gtao);

		auto bindFilterPass = [&](
			Diligent::ITexture* inputShadow,
			Diligent::ITexture* outputShadow,
			uint32_t step
		) {
			const bool bound =
				setTexture(_pathGtaoDenoiseTextureVariables[0],
					_pathGBufferPositionDepth,
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE) &&
				setTexture(_pathGtaoDenoiseTextureVariables[1],
					_pathGBufferNormalRoughness,
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE) &&
				setTexture(_pathGtaoDenoiseTextureVariables[2],
					_pathGBufferSurfaceData,
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE) &&
				setTexture(_pathGtaoDenoiseTextureVariables[3], inputShadow,
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE) &&
				setTexture(_pathGtaoDenoiseTextureVariables[4], outputShadow,
					Diligent::TEXTURE_VIEW_UNORDERED_ACCESS);
			if(!bound || !writeConstants(step)) return false;
			_context->SetPipelineState(_pathGtaoDenoisePipeline);
			_context->CommitShaderResources(
				_pathGtaoDenoiseResources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->DispatchCompute(Diligent::DispatchComputeAttribs(
				(_pathTraceWidth + 7) / 8,
				(_pathTraceHeight + 7) / 8,
				1
			));
			return true;
		};

		if(filterRequired) {
			const uint32_t passCount = std::clamp<uint32_t>(
				_pathEffectiveQuality.DenoisePasses, 1, 3
			);
			bool filtered = false;
			if(passCount == 1) {
				filtered = bindFilterPass(_gtaoRaw, _gtaoFiltered, 1);
			} else if(passCount == 2) {
				filtered = bindFilterPass(_gtaoRaw, _gtaoScratch, 1) &&
					bindFilterPass(_gtaoScratch, _gtaoFiltered, 2);
			} else {
				filtered = bindFilterPass(_gtaoRaw, _gtaoFiltered, 1) &&
					bindFilterPass(_gtaoFiltered, _gtaoScratch, 2) &&
					bindFilterPass(_gtaoScratch, _gtaoFiltered, 4);
			}
			if(!filtered) return false;
			MarkEnhancedGpuStage(EnhancedGpuStage::Denoise);
		}

		_optimizationStats.GtaoPasses++;
		return true;
	}

	bool DiligentVoxelRenderer::RenderEnhancedVolumetric(
		const FrameView& frame
	)
	{
		_volumetricFrameReady = false;
		if(!RequiresPresentationPass(VoxelPresentationPassVolumetric)) {
			return true;
		}
		auto degrade = [this](const char* reason) {
			RejectFallbackInDevelopment(_runtimeMode, reason);
			if(!_volumetricFailureLogged) {
				MessageManager::Log(
					std::string("VoxelRenderer: ") + reason +
					"; continuing without volumetric lighting."
				);
				_volumetricFailureLogged = true;
			}
			return true;
		};
		if(!_volumetricAvailable || !_pathSurfaceActive ||
			_volumetricPipeline == nullptr ||
			_volumetricFilterPipeline == nullptr ||
			_volumetricResources == nullptr ||
			_volumetricFilterResources[0] == nullptr ||
			_volumetricFilterResources[1] == nullptr ||
			_volumetricConstants == nullptr) {
			return degrade("volumetric lighting GPU resources are unavailable");
		}

		auto writeConstants = [&](uint32_t filterStep) {
			Diligent::MapHelper<GpuVolumetricConstants> mapped(
				_context, _volumetricConstants, Diligent::MAP_WRITE,
				Diligent::MAP_FLAG_DISCARD
			);
			if(!mapped) return false;
			GpuVolumetricConstants values = {};
			values.TraceSize[0] = _pathTraceWidth;
			values.TraceSize[1] = _pathTraceHeight;
			values.DenoiseStep = filterStep;
			values.StepCount = 12;
			constexpr float Pi = 3.14159265358979323846f;
			const float yaw = frame.ActiveCamera.YawDegrees * Pi / 180.0f;
			const float pitch = frame.ActiveCamera.PitchDegrees * Pi / 180.0f;
			const float yawSin = std::sin(yaw);
			const float yawCos = std::cos(yaw);
			const float pitchSin = std::sin(pitch);
			const float pitchCos = std::cos(pitch);
			values.TanHalfFieldOfView = std::tan(
				frame.ActiveCamera.FieldOfViewDegrees * Pi / 360.0f
			);
			values.CameraPosition[0] = frame.ActiveCamera.TargetX +
				yawSin * pitchCos * frame.ActiveCamera.Distance;
			values.CameraPosition[1] = frame.ActiveCamera.TargetY +
				yawCos * pitchCos * frame.ActiveCamera.Distance;
			values.CameraPosition[2] = frame.ActiveCamera.TargetZ +
				pitchSin * frame.ActiveCamera.Distance;
			values.CameraRight[0] = yawCos;
			values.CameraRight[1] = -yawSin;
			values.CameraRight[2] = 0.0f;
			values.CameraUp[0] = -yawSin * pitchSin;
			values.CameraUp[1] = -yawCos * pitchSin;
			values.CameraUp[2] = pitchCos;
			values.CameraForward[0] = -yawSin * pitchCos;
			values.CameraForward[1] = -yawCos * pitchCos;
			values.CameraForward[2] = -pitchSin;
			values.AspectRatio = frame.ViewportHeight == 0
				? 1.0f
				: (float)frame.ViewportWidth / (float)frame.ViewportHeight;
			values.NearPlane = frame.ActiveCamera.NearPlane;
			values.FarPlane = frame.ActiveCamera.FarPlane;
			values.LightDirection[0] = frame.ActiveLighting.DirectionX;
			values.LightDirection[1] = frame.ActiveLighting.DirectionY;
			values.LightDirection[2] = frame.ActiveLighting.DirectionZ;
			const double emulatedFps =
				std::isfinite(frame.EmulatedFramesPerSecond) &&
				frame.EmulatedFramesPerSecond > 1.0
					? frame.EmulatedFramesPerSecond
					: 60.0;
			values.EmulatedSeconds = (float)(
				(double)frame.FrameNumber / emulatedFps
			);
			const float radianceScale =
				frame.ActiveLighting.DirectionalIntensity *
				frame.ActiveLighting.Exposure;
			values.DirectionalRadiance[0] =
				frame.ActiveLighting.DirectionalColorR * radianceScale;
			values.DirectionalRadiance[1] =
				frame.ActiveLighting.DirectionalColorG * radianceScale;
			values.DirectionalRadiance[2] =
				frame.ActiveLighting.DirectionalColorB * radianceScale;
			values.VolumetricLighting =
				_pathEffectiveQuality.VolumetricLighting;
			values.DirectionalShadow = _directionalShadowState;
			*mapped = values;
			return true;
		};
		auto dispatch = [&](Diligent::IPipelineState* pipeline,
			Diligent::IShaderResourceBinding* resources,
			uint32_t filterStep) {
			if(!writeConstants(filterStep)) return false;
			_context->SetRenderTargets(
				0, nullptr, nullptr,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->SetPipelineState(pipeline);
			_context->CommitShaderResources(
				resources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->DispatchCompute(Diligent::DispatchComputeAttribs(
				(_pathTraceWidth + 7) / 8,
				(_pathTraceHeight + 7) / 8,
				1
			));
			return true;
		};
		if(!dispatch(_volumetricPipeline, _volumetricResources, 1) ||
			!dispatch(_volumetricFilterPipeline,
				_volumetricFilterResources[0], 1) ||
			!dispatch(_volumetricFilterPipeline,
				_volumetricFilterResources[1], 2)) {
			return degrade("volumetric lighting dispatch failed");
		}
		_volumetricFrameReady = true;
		_volumetricFailureLogged = false;
		return true;
	}

	bool DiligentVoxelRenderer::ComposeEnhancedFrame(const FrameView& frame)
	{
		if(_pathComposePipeline == nullptr || _pathComposeResources == nullptr ||
			_pathPresentConstants == nullptr || _pathComposedHdr == nullptr ||
			_internalTargetWidth == 0 || _internalTargetHeight == 0) {
			return false;
		}
		auto setSurface = [this](size_t index, Diligent::ITexture* texture) {
			Diligent::IShaderResourceVariable* variable =
				_pathComposeTextureVariables[index];
			if(variable == nullptr || texture == nullptr) return false;
			variable->Set(
				texture->GetDefaultView(
					Diligent::TEXTURE_VIEW_SHADER_RESOURCE
				),
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		const bool gtaoReady = RequiresPresentationPass(
			VoxelPresentationPassGtao
		);
		if(!setSurface(0, _pathGBufferPositionDepth) ||
			!setSurface(1, _pathGBufferNormalRoughness) ||
			!setSurface(2, _pathGBufferPresentationFactor) ||
			!setSurface(3, _pathGBufferSurfaceData) ||
			!setSurface(4, _volumetricFiltered)) {
			return false;
		}
		if(gtaoReady) {
			Diligent::IShaderResourceVariable* gtaoVariable =
				_pathComposeResources->GetVariableByName(
					Diligent::SHADER_TYPE_PIXEL, "g_FilteredGtao"
				);
			const bool denoised = RequiresPresentationPass(
				VoxelPresentationPassGtaoFilter
			);
			Diligent::ITexture* gtao = denoised ? _gtaoFiltered : _gtaoRaw;
			if(gtaoVariable == nullptr || gtao == nullptr) {
				return false;
			}
			gtaoVariable->Set(
				gtao->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE),
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
		}
		Diligent::MapHelper<GpuEnhancedPresentConstants> constants(
			_context, _pathPresentConstants, Diligent::MAP_WRITE,
			Diligent::MAP_FLAG_DISCARD
		);
		if(!constants) return false;
		constants->OutputSize[0] = _internalTargetWidth;
		constants->OutputSize[1] = _internalTargetHeight;
		constants->FullTargetSize[0] = _internalTargetWidth;
		constants->FullTargetSize[1] = _internalTargetHeight;
		constants->ViewportOrigin[0] =
			frame.ViewportX * _activeInternalResolutionScale;
		constants->ViewportOrigin[1] =
			frame.ViewportY * _activeInternalResolutionScale;
		constants->ViewportSize[0] =
			frame.ViewportWidth * _activeInternalResolutionScale;
		constants->ViewportSize[1] =
			frame.ViewportHeight * _activeInternalResolutionScale;
		constants->BloomLevels = _pathEffectiveQuality.BloomLevels;
		constants->GtaoDirectStrength =
			_pathQualitySettings.GtaoDirectStrength;
		constants->UpsampleSharpness =
			_pathQualitySettings.PathUpsampleSharpness;
		constants->GtaoReady = gtaoReady ? 1U : 0U;
		constants->VisualEffectsState = _pathEffectiveQuality.Visual;
		PopulateAdvancedPresentConstants(
			*constants, frame, _pathEffectiveQuality
		);
		constants->DirectionalShadow = _directionalShadowState;
		constants->VolumetricReady = _volumetricFrameReady ? 1U : 0U;
		Diligent::ITextureView* composedView = _pathComposedHdr->GetDefaultView(
			Diligent::TEXTURE_VIEW_RENDER_TARGET
		);
		if(composedView == nullptr) return false;
		Diligent::ITextureView* targets[] = { composedView };
		_context->SetRenderTargets(1, targets, nullptr,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		const Diligent::Viewport viewport(0.0f, 0.0f,
			(float)_internalTargetWidth, (float)_internalTargetHeight);
		_context->SetViewports(1, &viewport,
			_internalTargetWidth, _internalTargetHeight);
		_context->SetPipelineState(_pathComposePipeline);
		_context->CommitShaderResources(_pathComposeResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		_context->Draw(Diligent::DrawAttribs(
			3, Diligent::DRAW_FLAG_VERIFY_ALL));
		return true;
	}

	bool DiligentVoxelRenderer::RenderEnhancedBloom(const FrameView& frame)
	{
		if(_pathBloomExtractPipeline == nullptr ||
			_pathBloomDownsamplePipeline == nullptr ||
			_pathBloomUpsamplePipeline == nullptr ||
			_pathBloomExtractResources == nullptr ||
			_pathPresentBloomVariable == nullptr ||
			_pathPresentConstants == nullptr || _pathBloomHalf == nullptr ||
			_pathComposedHdr == nullptr ||
			_pathBloomQuarter == nullptr || _pathBloomEighth == nullptr ||
			_pathBloomQuarterUpsampled == nullptr ||
			_pathBloomFiltered == nullptr) return false;

		auto writeConstants = [&](uint32_t width, uint32_t height) {
			Diligent::MapHelper<GpuEnhancedPresentConstants> constants(
				_context, _pathPresentConstants, Diligent::MAP_WRITE,
				Diligent::MAP_FLAG_DISCARD
			);
			if(!constants) return false;
			constants->OutputSize[0] = width;
			constants->OutputSize[1] = height;
			constants->FullTargetSize[0] = _internalTargetWidth;
			constants->FullTargetSize[1] = _internalTargetHeight;
			constants->ViewportOrigin[0] =
				frame.ViewportX * _activeInternalResolutionScale;
			constants->ViewportOrigin[1] =
				frame.ViewportY * _activeInternalResolutionScale;
			constants->ViewportSize[0] =
				frame.ViewportWidth * _activeInternalResolutionScale;
			constants->ViewportSize[1] =
				frame.ViewportHeight * _activeInternalResolutionScale;
			constants->BloomLevels = _pathEffectiveQuality.BloomLevels;
			constants->GtaoDirectStrength =
				_pathQualitySettings.GtaoDirectStrength;
			constants->UpsampleSharpness =
				_pathQualitySettings.PathUpsampleSharpness;
			constants->GtaoReady = RequiresPresentationPass(
				VoxelPresentationPassGtao
			) ? 1U : 0U;
			constants->VisualEffectsState = _pathEffectiveQuality.Visual;
			PopulateAdvancedPresentConstants(
				*constants, frame, _pathEffectiveQuality
			);
			constants->DirectionalShadow = _directionalShadowState;
			constants->VolumetricReady = _volumetricFrameReady ? 1U : 0U;
			return true;
		};
		auto draw = [&](Diligent::ITexture* target,
			Diligent::IPipelineState* pipeline,
			Diligent::IShaderResourceBinding* resources) {
			if(target == nullptr || pipeline == nullptr || resources == nullptr)
				return false;
			const Diligent::TextureDesc& description = target->GetDesc();
			Diligent::ITextureView* view = target->GetDefaultView(
				Diligent::TEXTURE_VIEW_RENDER_TARGET
			);
			if(view == nullptr || !writeConstants(
				description.Width, description.Height)) return false;
			Diligent::ITextureView* targets[] = { view };
			_context->SetRenderTargets(1, targets, nullptr,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
			const Diligent::Viewport viewport(0.0f, 0.0f,
				(float)description.Width, (float)description.Height);
			_context->SetViewports(1, &viewport,
				description.Width, description.Height);
			_context->SetPipelineState(pipeline);
			_context->CommitShaderResources(resources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
			_context->Draw(Diligent::DrawAttribs(
				3, Diligent::DRAW_FLAG_VERIFY_ALL));
			return true;
		};

		Diligent::ITexture* finalBloom = _pathBloomHalf;
		if(_pathEffectiveQuality.Visual.BloomEnabled != 0 &&
			_pathEffectiveQuality.Visual.BloomIntensity > 0.0001f) {
			if(!draw(_pathBloomHalf, _pathBloomExtractPipeline,
				_pathBloomExtractResources)) return false;
			if(_pathEffectiveQuality.BloomLevels >= 2) {
				if(!draw(_pathBloomQuarter, _pathBloomDownsamplePipeline,
					_pathBloomDownsampleResources[0])) return false;
				if(_pathEffectiveQuality.BloomLevels >= 3) {
					if(!draw(_pathBloomEighth, _pathBloomDownsamplePipeline,
						_pathBloomDownsampleResources[1]) ||
						!draw(_pathBloomQuarterUpsampled,
							_pathBloomUpsamplePipeline,
							_pathBloomUpsampleResources[0]) ||
						!draw(_pathBloomFiltered, _pathBloomUpsamplePipeline,
							_pathBloomUpsampleResources[1])) return false;
				} else if(!draw(_pathBloomFiltered,
					_pathBloomUpsamplePipeline,
					_pathBloomUpsampleResources[2])) return false;
				finalBloom = _pathBloomFiltered;
			}
		}
		_pathPresentBloomVariable->Set(
			finalBloom->GetDefaultView(
				Diligent::TEXTURE_VIEW_SHADER_RESOURCE),
			Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
		);
		return true;
	}

	bool DiligentVoxelRenderer::PresentEnhancedFrame(const FrameView& frame)
	{
		if(_pathPresentPipeline == nullptr ||
			_pathPresentResources == nullptr ||
			_pathPresentConstants == nullptr ||
			_renderTargetView == nullptr) {
			return false;
		}
		if(!RenderEnhancedVolumetric(frame) ||
			!ComposeEnhancedFrame(frame) ||
			!RenderEnhancedBloom(frame)) return false;
		Diligent::MapHelper<GpuEnhancedPresentConstants> constants(
			_context,
			_pathPresentConstants,
			Diligent::MAP_WRITE,
			Diligent::MAP_FLAG_DISCARD
		);
		if(!constants) return false;
		constants->OutputSize[0] = _internalTargetWidth;
		constants->OutputSize[1] = _internalTargetHeight;
		constants->FullTargetSize[0] = _internalTargetWidth;
		constants->FullTargetSize[1] = _internalTargetHeight;
		constants->ViewportOrigin[0] =
			frame.ViewportX * _activeInternalResolutionScale;
		constants->ViewportOrigin[1] =
			frame.ViewportY * _activeInternalResolutionScale;
		constants->ViewportSize[0] =
			frame.ViewportWidth * _activeInternalResolutionScale;
		constants->ViewportSize[1] =
			frame.ViewportHeight * _activeInternalResolutionScale;
		constants->BloomLevels = _pathEffectiveQuality.BloomLevels;
		constants->GtaoDirectStrength =
			_pathQualitySettings.GtaoDirectStrength;
		constants->UpsampleSharpness =
			_pathQualitySettings.PathUpsampleSharpness;
		constants->GtaoReady = RequiresPresentationPass(
			VoxelPresentationPassGtao
		) ? 1U : 0U;
		constants->VisualEffectsState = _pathEffectiveQuality.Visual;
		PopulateAdvancedPresentConstants(
			*constants, frame, _pathEffectiveQuality
		);
		constants->DirectionalShadow = _directionalShadowState;
		constants->VolumetricReady = _volumetricFrameReady ? 1U : 0U;
		const bool usePostprocess =
			(_activeAntiAliasingSamples > 1 ||
				_activeInternalResolutionScale > 1) &&
			_fxaaColorView != nullptr && _fxaaPipeline != nullptr &&
			_fxaaResources != nullptr;
		Diligent::ITextureView* presentationTarget = usePostprocess
			? _fxaaColorView
			: _renderTargetView;
		Diligent::ITextureView* targets[] = { presentationTarget };
		_context->SetRenderTargets(
			1, targets, nullptr,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		const Diligent::Viewport viewport(
			0.0f, 0.0f,
			(float)_internalTargetWidth,
			(float)_internalTargetHeight
		);
		_context->SetViewports(
			1, &viewport, _internalTargetWidth, _internalTargetHeight
		);
		const Diligent::Rect scissor(
			(Diligent::Int32)std::min(
				frame.ViewportX * _activeInternalResolutionScale,
				_internalTargetWidth),
			(Diligent::Int32)std::min(
				frame.ViewportY * _activeInternalResolutionScale,
				_internalTargetHeight),
			(Diligent::Int32)std::min(
				(frame.ViewportX + frame.ViewportWidth) *
					_activeInternalResolutionScale,
				_internalTargetWidth
			),
			(Diligent::Int32)std::min(
				(frame.ViewportY + frame.ViewportHeight) *
					_activeInternalResolutionScale,
				_internalTargetHeight
			)
		);
		if(scissor.right <= scissor.left ||
			scissor.bottom <= scissor.top) return false;
		_context->SetScissorRects(
			1, &scissor, _internalTargetWidth, _internalTargetHeight
		);
		_context->SetPipelineState(_pathPresentPipeline);
		_context->CommitShaderResources(
			_pathPresentResources,
			Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
		);
		_context->Draw(Diligent::DrawAttribs(
			3,
			Diligent::DRAW_FLAG_VERIFY_ALL
		));
		if(usePostprocess) {
			Diligent::ITextureView* finalTargets[] = { _renderTargetView };
			_context->SetRenderTargets(
				1, finalTargets, nullptr,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			const Diligent::Viewport finalViewport(
				0.0f, 0.0f,
				(float)_renderTargetWidth,
				(float)_renderTargetHeight
			);
			const Diligent::Rect finalScissor(
				(Diligent::Int32)std::min(frame.ViewportX, _renderTargetWidth),
				(Diligent::Int32)std::min(frame.ViewportY, _renderTargetHeight),
				(Diligent::Int32)std::min(
					frame.ViewportX + frame.ViewportWidth, _renderTargetWidth),
				(Diligent::Int32)std::min(
					frame.ViewportY + frame.ViewportHeight, _renderTargetHeight)
			);
			_context->SetViewports(
				1, &finalViewport, _renderTargetWidth, _renderTargetHeight
			);
			_context->SetScissorRects(
				1, &finalScissor, _renderTargetWidth, _renderTargetHeight
			);
			_context->SetPipelineState(_fxaaPipeline);
			_context->CommitShaderResources(
				_fxaaResources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->Draw(Diligent::DrawAttribs(
				3,
				Diligent::DRAW_FLAG_VERIFY_ALL
			));
			if(_activeAntiAliasingSamples > 1) {
				_optimizationStats.FxaaPasses++;
			}
		}
		MarkEnhancedGpuStage(EnhancedGpuStage::BloomPresent);
		EndEnhancedGpuTiming(true);
		_pathSurfaceActive = false;
		return true;
	}
}
