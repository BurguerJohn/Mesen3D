#pragma once

#include "../Runtime/VoxelRenderTypes.h"

#include <cstddef>
#include <cstdint>

namespace VoxelRenderer::BackendDetails
{
	inline constexpr uint32_t MaxModelSlices = 2048;
	inline constexpr uint64_t MaxClippedModelVerticesPerFrame = 4000000;
	// World-stable orthographic projection shared by the depth-only caster pass
	// and the HDR composition pass. Keeping it independent from the camera
	// prevents camera orbit and zoom from moving directional-shadow texels.
	struct GpuDirectionalShadowConstants
	{
		float Right[3] = { 1.0f, 0.0f, 0.0f };
		float MinimumU = 0.0f;
		float Up[3] = { 0.0f, 1.0f, 0.0f };
		float MinimumV = 0.0f;
		float Forward[3] = { 0.0f, 0.0f, 1.0f };
		float MinimumDepth = 0.0f;
		float InverseExtent[3] = { 1.0f, 1.0f, 1.0f };
		float TexelWorldSize = 1.0f;
		uint32_t Enabled = 0;
		float Strength = 0.0f;
		float AngularRadius = 0.0f;
		float DepthBias = 0.001f;
	};

	// CPU mirrors of the renderer's HLSL constant buffers. These types live at
	// the backend boundary so profile/runtime data does not depend on Diligent.
	struct alignas(16) GpuGtaoConstants
	{
		uint32_t TraceSize[2] = {};
		uint32_t DenoiseStep = 1;
		uint32_t Padding = 0;
	};

	struct alignas(16) GpuVolumetricConstants
	{
		uint32_t TraceSize[2] = {};
		uint32_t DenoiseStep = 1;
		uint32_t StepCount = 12;
		float CameraPosition[3] = {};
		float TanHalfFieldOfView = 0.46630766f;
		float CameraRight[3] = { 1.0f, 0.0f, 0.0f };
		float AspectRatio = 256.0f / 224.0f;
		float CameraUp[3] = { 0.0f, -0.9063078f, 0.4226183f };
		float NearPlane = 1.0f;
		float CameraForward[3] = { 0.0f, -0.4226183f, -0.9063078f };
		float FarPlane = 512.0f;
		float LightDirection[3] = { -0.75f, -1.0f, -0.5f };
		float EmulatedSeconds = 0.0f;
		float DirectionalRadiance[3] = { 1.0f, 1.0f, 1.0f };
		float Padding0 = 0.0f;
		VolumetricLightingSettings VolumetricLighting = {};
		GpuDirectionalShadowConstants DirectionalShadow = {};
	};

	struct alignas(16) GpuPostprocessConstants
	{
		uint32_t InternalResolutionScale = 1;
		uint32_t DownsampleFilter = 0;
		uint32_t FxaaEnabled = 0;
		uint32_t Padding = 0;
	};

	inline constexpr uint32_t SourceVisibilityGroupCount = 6;

	struct alignas(16) GpuSourceVisibilityConstants
	{
		uint32_t Size[2] = {};
		uint32_t GroupCount = SourceVisibilityGroupCount;
		uint32_t EntryCount = 0;
	};

	struct alignas(16) GpuEnhancedPresentConstants
	{
		uint32_t OutputSize[2] = {};
		uint32_t FullTargetSize[2] = {};
		uint32_t ViewportOrigin[2] = {};
		uint32_t ViewportSize[2] = {};
		uint32_t BloomLevels = 3;
		float GtaoDirectStrength = 0.30f;
		float UpsampleSharpness = 0.20f;
		uint32_t GtaoReady = 0;
		VisualEffects VisualEffectsState = {};
		AdvancedLightingSettings AdvancedLighting = {};
		float AerialRadiance[3] = {};
		float AerialNearPlane = 1.0f;
		float AerialFarPlane = 512.0f;
		float AerialPadding[3] = {};
		GpuDirectionalShadowConstants DirectionalShadow = {};
		uint32_t VolumetricReady = 0;
		uint32_t VolumetricPadding[3] = {};
	};

	struct alignas(16) FrameConstants
	{
		float SourceWidth = 256.0f;
		float SourceHeight = 224.0f;
		float AspectRatio = 256.0f / 224.0f;
		float TanHalfFieldOfView = 0.46630766f;
		float CameraPosition[3] = { 128.0f, 238.785f, 271.892f };
		float NearPlane = 1.0f;
		float CameraRight[3] = { 1.0f, 0.0f, 0.0f };
		float FarPlane = 512.0f;
		float CameraUp[3] = { 0.0f, -0.9063078f, 0.4226183f };
		uint32_t EdgeMode = 1;
		float CameraForward[3] = { 0.0f, -0.4226183f, -0.9063078f };
		float Padding1 = 0.0f;
		Lighting LightingState = {};
		uint32_t RenderTargetWidth = 0;
		uint32_t RenderTargetHeight = 0;
		uint32_t VisibilityTraceWidth = 0;
		uint32_t VisibilityTraceHeight = 0;
		uint32_t SourceVisibilityRasterWidth = 0;
		uint32_t SourceVisibilityRasterHeight = 0;
		uint32_t SourceVisibilityRasterPadding[2] = {};
		VisualEffects VisualEffectsState = {};
		PathLookSettings PathLook = {};
		uint32_t EffectiveDiffuseBounce = 0;
		uint32_t EffectiveReflectionBounce = 0;
		uint32_t PathLightingPadding[2] = {};
		WorldAtmosphereSettings WorldAtmosphere = {};
		float EmissionFlickerSpatialOffset[2] = {};
		float ReservedWorldAtmosphereOffset[2] = {};
		float EmissionFlickerPhase = 0.0f;
		uint32_t EmissionFlickerTextureReady = 0;
		uint32_t EmissionFlickerPadding[2] = {};
		VisibilityOrderingSettings VisibilityOrdering = {};
		LayerOffsetsSettings LayerOffsets = {};
		AdvancedLightingSettings AdvancedLighting = {};
	};

	static_assert(sizeof(GpuGtaoConstants) == 16);
	static_assert(sizeof(GpuVolumetricConstants) == 224);
	static_assert(sizeof(GpuPostprocessConstants) == 16);
	static_assert(sizeof(GpuSourceVisibilityConstants) == 16);
	static_assert(sizeof(GpuDirectionalShadowConstants) == 80);
	static_assert(sizeof(GpuEnhancedPresentConstants) == 384);
	static_assert(offsetof(GpuEnhancedPresentConstants, GtaoReady) == 44);
	static_assert(offsetof(GpuEnhancedPresentConstants, VisualEffectsState) == 48);
	static_assert(offsetof(GpuEnhancedPresentConstants, AdvancedLighting) == 224);
	static_assert(offsetof(GpuEnhancedPresentConstants, DirectionalShadow) == 288);
	static_assert(offsetof(GpuEnhancedPresentConstants, VolumetricReady) == 368);
	static_assert(sizeof(FrameConstants) == 624,
		"Frame constants must retain the HLSL cbuffer layout");
	static_assert(offsetof(FrameConstants, RenderTargetWidth) == 176,
		"Render target dimensions must retain their HLSL cbuffer offset");
	static_assert(offsetof(FrameConstants, VisualEffectsState) == 208,
		"Visual effects must retain their HLSL cbuffer offset");
	static_assert(offsetof(FrameConstants, PathLook) == 384,
		"Path look must retain its HLSL cbuffer offset");
	static_assert(offsetof(FrameConstants, WorldAtmosphere) == 416,
		"World atmosphere must retain its HLSL cbuffer offset");
	static_assert(offsetof(FrameConstants, EmissionFlickerSpatialOffset) == 464,
		"Emission flicker state must retain its HLSL cbuffer offset");
	static_assert(offsetof(FrameConstants, VisibilityOrdering) == 496,
		"Visibility ordering must retain its HLSL cbuffer offset");
	static_assert(offsetof(FrameConstants, LayerOffsets) == 512,
		"Layer offsets must begin after the frozen visibility register");
	static_assert(offsetof(FrameConstants, AdvancedLighting) == 592,
		"Advanced lighting must begin after the frozen layer offsets");
}
