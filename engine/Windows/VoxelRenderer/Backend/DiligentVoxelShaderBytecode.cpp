#include "DiligentVoxelShaderBytecode.h"

#include "External/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Shader.h"

#include <cstddef>

namespace VoxelRenderer
{
	namespace
	{
		#include "VoxelShaderBytecode.inl"

		struct ShaderBytecode
		{
			const void* Data;
			size_t Size;
		};

		ShaderBytecode GetShaderBytecode(VoxelShaderId id)
		{
#define VOXEL_SHADER_BYTECODE_CASE(id) \
	case VoxelShaderId::id: return { VoxelShader##id, sizeof(VoxelShader##id) }
			switch(id) {
				VOXEL_SHADER_BYTECODE_CASE(MainVS);
				VOXEL_SHADER_BYTECODE_CASE(CompactVS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedBlockVS);
				VOXEL_SHADER_BYTECODE_CASE(DirectionalShadowBlockVS);
				VOXEL_SHADER_BYTECODE_CASE(FaceVS);
				VOXEL_SHADER_BYTECODE_CASE(CompactCS);
				VOXEL_SHADER_BYTECODE_CASE(SourceVisibilityClearCS);
				VOXEL_SHADER_BYTECODE_CASE(FaceCountCS);
				VOXEL_SHADER_BYTECODE_CASE(FaceScanCS);
				VOXEL_SHADER_BYTECODE_CASE(FaceScanAddCS);
				VOXEL_SHADER_BYTECODE_CASE(FaceScatterCS);
				VOXEL_SHADER_BYTECODE_CASE(FaceArgsCS);
				VOXEL_SHADER_BYTECODE_CASE(MainPS);
				VOXEL_SHADER_BYTECODE_CASE(SourceVisibilityPrepassPS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedLinearPS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedGBufferPS);
				VOXEL_SHADER_BYTECODE_CASE(FxaaVS);
				VOXEL_SHADER_BYTECODE_CASE(FxaaPS);
				VOXEL_SHADER_BYTECODE_CASE(GtaoCS);
				VOXEL_SHADER_BYTECODE_CASE(GtaoDenoiseCS);
				VOXEL_SHADER_BYTECODE_CASE(VolumetricCS);
				VOXEL_SHADER_BYTECODE_CASE(VolumetricFilterCS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedPresentVS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedComposePS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedBloomExtractPS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedBloomDownsamplePS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedBloomUpsamplePS);
				VOXEL_SHADER_BYTECODE_CASE(EnhancedPresentPS);
				VOXEL_SHADER_BYTECODE_CASE(ModelVS);
				VOXEL_SHADER_BYTECODE_CASE(ModelPS);
				VOXEL_SHADER_BYTECODE_CASE(ModelSourceVisibilityPrepassPS);
				VOXEL_SHADER_BYTECODE_CASE(ModelEnhancedLinearPS);
				VOXEL_SHADER_BYTECODE_CASE(ModelEnhancedGBufferPS);
				VOXEL_SHADER_BYTECODE_CASE(DirectionalShadowModelVS);
				VOXEL_SHADER_BYTECODE_CASE(DirectionalShadowModelPS);
			}
#undef VOXEL_SHADER_BYTECODE_CASE
			return { nullptr, 0 };
		}
	}

	void CreatePrecompiledVoxelShader(
		Diligent::IRenderDevice* device,
		VoxelShaderId id,
		Diligent::SHADER_TYPE type,
		const char* name,
		Diligent::IShader** shader
	)
	{
		if(shader == nullptr) return;
		*shader = nullptr;
		if(device == nullptr) return;
		const ShaderBytecode bytecode = GetShaderBytecode(id);
		if(bytecode.Data == nullptr || bytecode.Size == 0) return;

		Diligent::ShaderCreateInfo shaderInfo;
		shaderInfo.ByteCode = bytecode.Data;
		shaderInfo.ByteCodeSize = bytecode.Size;
		shaderInfo.Desc.Name = name;
		shaderInfo.Desc.ShaderType = type;
		device->CreateShader(shaderInfo, shader);
	}
}
