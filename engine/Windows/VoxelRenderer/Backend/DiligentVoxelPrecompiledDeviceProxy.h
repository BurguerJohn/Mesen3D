#pragma once

// This header is included only by the two translation units that create voxel
// shaders. Preload their normal includes before defining the _device adapter
// macro so no external declaration can be affected by the macro.
#include "Common.h"
#include "DiligentVoxelRenderer.h"
#include "DiligentVoxelBufferPolicy.h"
#include "DiligentVoxelGpuTypes.h"
#include "DiligentVoxelMemoryTelemetry.h"
#include "DiligentVoxelShaderBytecode.h"
#include "DiligentVoxelShaderSources.h"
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
#include <cstddef>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace VoxelRenderer::BackendDetails
{
	inline bool TryResolvePrecompiledVoxelShader(
		const char* entryPoint,
		VoxelShaderId& id
	)
	{
		if(entryPoint == nullptr) return false;
		struct Entry
		{
			const char* Name;
			VoxelShaderId Id;
		};
		static constexpr Entry Entries[] = {
			{ "mainVS", VoxelShaderId::MainVS },
			{ "compactVS", VoxelShaderId::CompactVS },
			{ "enhancedBlockVS", VoxelShaderId::EnhancedBlockVS },
			{ "directionalShadowBlockVS", VoxelShaderId::DirectionalShadowBlockVS },
			{ "faceVS", VoxelShaderId::FaceVS },
			{ "compactCS", VoxelShaderId::CompactCS },
			{ "sourceVisibilityClearCS", VoxelShaderId::SourceVisibilityClearCS },
			{ "faceCountCS", VoxelShaderId::FaceCountCS },
			{ "faceScanCS", VoxelShaderId::FaceScanCS },
			{ "faceScanAddCS", VoxelShaderId::FaceScanAddCS },
			{ "faceScatterCS", VoxelShaderId::FaceScatterCS },
			{ "faceArgsCS", VoxelShaderId::FaceArgsCS },
			{ "mainPS", VoxelShaderId::MainPS },
			{ "sourceVisibilityPrepassPS", VoxelShaderId::SourceVisibilityPrepassPS },
			{ "enhancedLinearPS", VoxelShaderId::EnhancedLinearPS },
			{ "enhancedGBufferPS", VoxelShaderId::EnhancedGBufferPS },
			{ "fxaaVS", VoxelShaderId::FxaaVS },
			{ "fxaaPS", VoxelShaderId::FxaaPS },
			{ "gtaoCS", VoxelShaderId::GtaoCS },
			{ "gtaoDenoiseCS", VoxelShaderId::GtaoDenoiseCS },
			{ "volumetricLightingCS", VoxelShaderId::VolumetricCS },
			{ "volumetricFilterCS", VoxelShaderId::VolumetricFilterCS },
			{ "enhancedPresentVS", VoxelShaderId::EnhancedPresentVS },
			{ "enhancedComposePS", VoxelShaderId::EnhancedComposePS },
			{ "enhancedBloomExtractPS", VoxelShaderId::EnhancedBloomExtractPS },
			{ "enhancedBloomDownsamplePS", VoxelShaderId::EnhancedBloomDownsamplePS },
			{ "enhancedBloomUpsamplePS", VoxelShaderId::EnhancedBloomUpsamplePS },
			{ "enhancedPresentPS", VoxelShaderId::EnhancedPresentPS },
			{ "modelVS", VoxelShaderId::ModelVS },
			{ "modelPS", VoxelShaderId::ModelPS },
			{ "modelSourceVisibilityPrepassPS", VoxelShaderId::ModelSourceVisibilityPrepassPS },
			{ "modelEnhancedLinearPS", VoxelShaderId::ModelEnhancedLinearPS },
			{ "modelEnhancedGBufferPS", VoxelShaderId::ModelEnhancedGBufferPS },
			{ "directionalShadowModelVS", VoxelShaderId::DirectionalShadowModelVS },
			{ "directionalShadowModelPS", VoxelShaderId::DirectionalShadowModelPS }
		};
		for(const Entry& entry : Entries) {
			if(std::strcmp(entryPoint, entry.Name) == 0) {
				id = entry.Id;
				return true;
			}
		}
		return false;
	}

	// The existing renderer code continues to own every buffer, texture, PSO
	// and fallback decision. This narrow adapter changes only shader creation:
	// known voxel entry points consume build-generated DXBC, while an unknown
	// future entry point retains Diligent's ordinary source-compile path.
	class PrecompiledVoxelDeviceProxy
	{
	private:
		Diligent::IRenderDevice*& _target;

	public:
		explicit PrecompiledVoxelDeviceProxy(
			Diligent::IRenderDevice*& target
		) noexcept : _target(target)
		{
		}

		PrecompiledVoxelDeviceProxy* operator->() noexcept { return this; }
		const PrecompiledVoxelDeviceProxy* operator->() const noexcept
		{
			return this;
		}

		operator Diligent::IRenderDevice*() const noexcept { return _target; }
		explicit operator bool() const noexcept { return _target != nullptr; }
		bool operator==(std::nullptr_t) const noexcept { return _target == nullptr; }
		bool operator!=(std::nullptr_t) const noexcept { return _target != nullptr; }
		friend bool operator==(
			std::nullptr_t,
			const PrecompiledVoxelDeviceProxy& proxy
		) noexcept
		{
			return proxy._target == nullptr;
		}
		friend bool operator!=(
			std::nullptr_t,
			const PrecompiledVoxelDeviceProxy& proxy
		) noexcept
		{
			return proxy._target != nullptr;
		}

		PrecompiledVoxelDeviceProxy& operator=(std::nullptr_t) noexcept
		{
			_target = nullptr;
			return *this;
		}
		PrecompiledVoxelDeviceProxy& operator=(
			Diligent::IRenderDevice* target
		) noexcept
		{
			_target = target;
			return *this;
		}

		void CreateShader(
			const Diligent::ShaderCreateInfo& shaderInfo,
			Diligent::IShader** shader
		) const
		{
			VoxelShaderId id;
			if(TryResolvePrecompiledVoxelShader(shaderInfo.EntryPoint, id)) {
				CreatePrecompiledVoxelShader(
					_target,
					id,
					shaderInfo.Desc.ShaderType,
					shaderInfo.Desc.Name,
					shader
				);
				return;
			}
			if(_target != nullptr) {
				_target->CreateShader(shaderInfo, shader);
			}
		}

#define VOXEL_FORWARD_DEVICE_METHOD(name) \
		template<typename... Args> \
		decltype(auto) name(Args&&... args) const \
		{ \
			return _target->name(std::forward<Args>(args)...); \
		}
		VOXEL_FORWARD_DEVICE_METHOD(CreateBuffer)
		VOXEL_FORWARD_DEVICE_METHOD(CreateTexture)
		VOXEL_FORWARD_DEVICE_METHOD(CreateSampler)
		VOXEL_FORWARD_DEVICE_METHOD(CreateComputePipelineState)
		VOXEL_FORWARD_DEVICE_METHOD(CreateGraphicsPipelineState)
		VOXEL_FORWARD_DEVICE_METHOD(Release)
#undef VOXEL_FORWARD_DEVICE_METHOD
	};
}

// DiligentVoxelRenderer.h was included above, so this macro cannot alter the
// member declaration. In the selected .cpp files it transparently wraps each
// use of the already-existing member pointer.
#define _device \
	(::VoxelRenderer::BackendDetails::PrecompiledVoxelDeviceProxy(this->_device))
