#pragma once

#include <cstdint>

namespace Diligent
{
	struct IRenderDevice;
	struct IShader;
	enum SHADER_TYPE : uint32_t;
}

namespace VoxelRenderer
{
	enum class VoxelShaderId : uint8_t
	{
		MainVS,
		CompactVS,
		EnhancedBlockVS,
		DirectionalShadowBlockVS,
		FaceVS,
		CompactCS,
		SourceVisibilityClearCS,
		FaceCountCS,
		FaceScanCS,
		FaceScanAddCS,
		FaceScatterCS,
		FaceArgsCS,
		MainPS,
		SourceVisibilityPrepassPS,
		EnhancedLinearPS,
		EnhancedGBufferPS,
		FxaaVS,
		FxaaPS,
		GtaoCS,
		GtaoDenoiseCS,
		VolumetricCS,
		VolumetricFilterCS,
		EnhancedPresentVS,
		EnhancedComposePS,
		EnhancedBloomExtractPS,
		EnhancedBloomDownsamplePS,
		EnhancedBloomUpsamplePS,
		EnhancedPresentPS,
		ModelVS,
		ModelPS,
		ModelSourceVisibilityPrepassPS,
		ModelEnhancedLinearPS,
		ModelEnhancedGBufferPS,
		DirectionalShadowModelVS,
		DirectionalShadowModelPS
	};

	void CreatePrecompiledVoxelShader(
		Diligent::IRenderDevice* device,
		VoxelShaderId id,
		Diligent::SHADER_TYPE type,
		const char* name,
		Diligent::IShader** shader
	);
}
