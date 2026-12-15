using System;
using System.Runtime.InteropServices;
using Mesen.Voxel;

namespace Mesen.Interop
{
	[StructLayout(LayoutKind.Sequential)]
	public struct SnesVoxelFrameInfo
	{
		public UInt64 FrameNumber;
		public UInt32 Width;
		public UInt32 Height;
		public UInt32 PixelCount;
		public UInt32 PixelStride;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct SnesVoxelSceneInfo
	{
		public UInt64 FrameNumber;
		public UInt64 SceneSignature;
		public UInt32 Width;
		public UInt32 Height;
		public UInt32 Available;
		public UInt32 Reserved;

		public readonly string Signature => Available == 0 || SceneSignature == 0
			? "unavailable"
			: $"xxh64-scene-v1:{SceneSignature:x16}";
	}

	[StructLayout(LayoutKind.Sequential, Pack = 1)]
	public struct SnesVoxelAuthoringPixel
	{
		public UInt64 TileSignature;
		public UInt16 Color;
		public Byte Uv;
		public Byte Priority;
		public Byte OamIndex;

		public readonly bool IsAvailable =>
			TileSignature != 0;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelCameraConfig
	{
		public Single YawDegrees;
		public Single PitchDegrees;
		public Single FieldOfViewDegrees;
		public Single Distance;
		public Single NearPlane;
		public Single FarPlane;
		public Single TargetX;
		public Single TargetY;
		public Single TargetZ;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelLightingConfig
	{
		public Single DirectionX;
		public Single DirectionY;
		public Single DirectionZ;
		public Single DirectionalIntensity;
		public Single DirectionalColorR;
		public Single DirectionalColorG;
		public Single DirectionalColorB;
		public Single AmbientIntensity;
		public Single AmbientColorR;
		public Single AmbientColorG;
		public Single AmbientColorB;
		public Single EmissionIntensity;
		public Single CameraLightColorR;
		public Single CameraLightColorG;
		public Single CameraLightColorB;
		public Single CameraLightIntensity;
		public Single CameraLightRange;
		public Single Exposure;
		public Single GiIntensity;
		public UInt32 GiEnabled;
		public UInt32 Padding0A;
		public UInt32 Padding0B;
		public Single TransmissionIntensity;
		public UInt32 Padding1;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV2
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelCameraConfig GlobalCamera;
		public VoxelLightingConfig GlobalLighting;
		public UInt32 CurvedVoxels;
		public Single DefaultObjDepth;
		public Single DefaultObjOffsetX;
		public Single DefaultObjOffsetY;
		public Single DefaultObjOffsetZ;
		public Single TileDepth;
		public UInt32 TilePackedMaterial;
		public Single TileOffsetX;
		public Single TileOffsetY;
		public Single TileOffsetZ;
		public Single TilePivotX;
		public Single TilePivotY;
		public Single TileRotation;
		public UInt32 TileHasPivot;
		public Single TileDisplace;
		public Single TileWeight;
		public Single TileDepthMultiplier;
		public UInt32 TileSoftEdges;
		public UInt32 TileDensity;
		public Single TileRandomness;
		public UInt32 AntiAliasingSamples;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelPathTracingConfig
	{
		public UInt32 Enabled;
		public UInt32 SamplesPerPixel;
		public UInt32 DiffuseBounces;
		public UInt32 ReflectionBounces;
		public UInt32 HistoryFrames;
		public Single Intensity;
		public UInt32 TraceAtSnesResolution;
		public UInt32 Padding;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV3
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV2 Base;
		public VoxelPathTracingConfig VoxelPathTracing;
	}

	// Eleven 16-byte registers mirrored by VoxelRenderer::VisualEffects and the
	// HLSL frame constant buffers. Keep UInt32 flags explicit; managed bool has a
	// platform-dependent interop representation.
	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelVisualEffectsConfig
	{
		public UInt32 EnvironmentEnabled;
		public UInt32 MicroBevelEnabled;
		public UInt32 SpecularAaEnabled;
		public UInt32 SoftShadowsEnabled;
		public UInt32 GtaoEnabled;
		public UInt32 BloomEnabled;
		public UInt32 ColorGradingEnabled;
		public UInt32 ToneMapper;
		public Single SkyColorR;
		public Single SkyColorG;
		public Single SkyColorB;
		public Single EnvironmentIntensity;
		public Single HorizonColorR;
		public Single HorizonColorG;
		public Single HorizonColorB;
		public Single SunDiskIntensity;
		public Single GroundColorR;
		public Single GroundColorG;
		public Single GroundColorB;
		public Single SunAngularRadius;
		public Single MicroBevelWidth;
		public Single MicroBevelStrength;
		public Single SpecularAaStrength;
		public Single ShadowAngularRadius;
		public Single GtaoRadius;
		public Single GtaoIntensity;
		public UInt32 GtaoQuality;
		public UInt32 Padding0;
		public Single BloomThreshold;
		public Single BloomSoftKnee;
		public Single BloomIntensity;
		public Single BloomRadius;
		public Single GradingExposure;
		public Single GradingContrast;
		public Single GradingSaturation;
		public Single GradingTemperature;
		public Single ShadowTintR;
		public Single ShadowTintG;
		public Single ShadowTintB;
		public Single HighlightSaturation;
		public Single HighlightTintR;
		public Single HighlightTintG;
		public Single HighlightTintB;
		public Single ReflectionTint;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV4
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV3 Base;
		public VoxelVisualEffectsConfig VisualEffects;
	}

	public enum VoxelPathQualityMode : UInt32
	{
		Manual = 0,
		Auto = 1
	}

	public enum VoxelPathQualityTier : UInt32
	{
		Safe = 0,
		Balanced = 1,
		High = 2,
		Ultra = 3
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelPathQualityConfig
	{
		public VoxelPathQualityMode QualityMode;
		public Single TargetGpuMilliseconds;
		public VoxelPathQualityTier MinimumQualityTier;
		public VoxelPathQualityTier MaximumQualityTier;
		public Single GtaoDirectStrength;
		public Single PathUpsampleSharpness;
		public UInt32 Padding0;
		public UInt32 Padding1;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV5
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV4 Base;
		public VoxelPathQualityConfig PathQuality;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelPathLookConfig
	{
		public Single TracedDiffuseIntensity;
		public Single TracedReflectionIntensity;
		public Single ContactShadowStrength;
		public Single ExposureCompensationEv;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV6
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV5 Base;
		public VoxelPathLookConfig PathLook;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelWorldAtmosphereConfig
	{
		public UInt32 AtmosphericShadowEnabled;
		public Single AtmosphericShadowStrength;
		public Single AtmosphericShadowScaleVoxels;
		public Single AtmosphericShadowSpeedVoxelsPerSecond;
		public Single AtmosphericShadowDirectionX;
		public Single AtmosphericShadowDirectionY;
		public Single AtmosphericShadowCoverage;
		public Single AtmosphericShadowSoftness;
		public UInt32 AtmosphericShadowSeed;
		public UInt32 EmissionFlickerEnabled;
		public Single EmissionFlickerStrength;
		public Single EmissionFlickerSpeedHz;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV7
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV6 Base;
		public VoxelWorldAtmosphereConfig WorldAtmosphere;
	}

	public enum VoxelVisibilityMode : UInt32
	{
		CameraDepth = 0,
		Hybrid = 1,
		SnesPriority = 2,
		SourceDepthHybrid = 3
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct SnesVoxelBgTileIdentity
	{
		public UInt64 Signature;
		public UInt64 OpaqueMask;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelVisibilityOrderingConfig
	{
		public VoxelVisibilityMode Mode;
		public Single PriorityAdvantageVoxelsPerLevel;
		public UInt32 Padding0;
		public UInt32 Padding1;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV8
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV7 Base;
		public VoxelVisibilityOrderingConfig VisibilityOrdering;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelLayerOffsetConfig
	{
		public Single X;
		public Single Y;
		public Single Z;
		public Single Padding;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelLayerOffsetsConfig
	{
		public VoxelLayerOffsetConfig Bg1;
		public VoxelLayerOffsetConfig Bg2;
		public VoxelLayerOffsetConfig Bg3;
		public VoxelLayerOffsetConfig Bg4;
		public VoxelLayerOffsetConfig Obj;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV9
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV8 Base;
		public VoxelLayerOffsetsConfig LayerOffsets;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelAdvancedLightingConfig
	{
		public UInt32 FresnelEnabled;
		public Single FresnelStrength;
		public Single FresnelPower;
		public UInt32 AerialPerspectiveEnabled;
		public Single AerialPerspectiveStrength;
		public Single AerialPerspectiveStartDepthRatio;
		public Single AerialPerspectiveEndDepthRatio;
		public UInt32 Padding;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV10
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV9 Base;
		public VoxelAdvancedLightingConfig AdvancedLighting;
	}

	public enum VoxelProfileRuntimeMode : UInt32
	{
		Production = 0,
		Development = 1
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV11
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV10 Base;
		public VoxelProfileRuntimeMode RuntimeMode;
		public UInt32 Padding;
	}

	public enum VoxelDownsampleFilter : UInt32
	{
		Box = 0,
		Nearest = 1
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelSupersamplingConfig
	{
		public UInt32 InternalResolutionScale;
		public VoxelDownsampleFilter Filter;
		public UInt32 Padding0;
		public UInt32 Padding1;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV12
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV11 Base;
		public VoxelSupersamplingConfig Supersampling;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelVolumetricLightingConfig
	{
		public UInt32 Enabled;
		public Single ScatteringStrength;
		public Single Density;
		public Single Anisotropy;
		public Single MaxDistanceVoxels;
		public Single NoiseStrength;
		public Single NoiseScaleVoxels;
		public Single NoiseSpeedVoxelsPerSecond;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelProfileConfigV13
	{
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelProfileConfigV12 Base;
		public VoxelVolumetricLightingConfig VolumetricLighting;
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelPathQualityStatusV1
	{
		public const UInt32 ExpectedVersion = 1;
		public const UInt32 ExpectedStructSize = 104;
		public readonly bool HasExpectedLayout =>
			Version == ExpectedVersion && StructSize == ExpectedStructSize;
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelPathQualityMode QualityMode;
		public VoxelPathQualityTier EffectiveTier;
		public Single TotalGpuMilliseconds;
		public Single ExpansionGpuMilliseconds;
		public Single RasterGpuMilliseconds;
		public Single GridGpuMilliseconds;
		public Single RayTraceGpuMilliseconds;
		public Single DenoiseGpuMilliseconds;
		public Single BloomPresentGpuMilliseconds;
		public UInt32 QueriesHealthy;
		public UInt32 OverflowDisabled;
		public UInt32 CurrentDenoisePasses;
		public UInt32 CurrentBloomLevels;
		public UInt32 Padding;
		public UInt64 LastSampleFrame;
		public UInt64 TransitionCount;
		public UInt64 QueryFailureCount;
		public UInt64 BackgroundGridBuildCount;
		public UInt64 BackgroundGridReuseCount;
	}

	[Flags]
	public enum VoxelPathQualityFeatureFlags : UInt32
	{
		None = 0,
		AdaptiveSecondSample = 1 << 0,
		AerialPerspective = 1 << 1,
		LocalEmissiveReady = 1 << 2
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelPathQualityStatusV2
	{
		public const UInt32 ExpectedVersion = 2;
		public const UInt32 ExpectedStructSize = 128;
		public readonly bool HasExpectedLayout =>
			Version == ExpectedVersion && StructSize == ExpectedStructSize &&
			Base.HasExpectedLayout;
		public UInt32 Version;
		public UInt32 StructSize;
		public VoxelPathQualityStatusV1 Base;
		public UInt32 EffectiveLocalEmissiveLightsPerPixel;
		public UInt32 MotionHistorySearchRadiusPixels;
		public VoxelPathQualityFeatureFlags EffectiveFeatureFlags;
		public UInt32 OptionalEffectFailureCount;
	}

	[StructLayout(LayoutKind.Sequential, Pack = 1)]
	public struct SnesVoxelObjPixel
	{
		public Byte ColorIndex;
		public Byte Palette;
		public Byte Priority;
		public Byte OamIndex;

		public readonly bool IsOpaque => ColorIndex != 0 && Priority <= 3;
	}

	[StructLayout(LayoutKind.Sequential, Pack = 1)]
	public struct SnesVoxelHardwareSprite
	{
		public UInt64 Signature;
		public UInt32 PixelOffset;
		public Int16 X;
		public Int16 Y;
		public UInt16 PixelCount;
		public UInt16 OpaquePixelCount;
		public Byte Width;
		public Byte Height;
		public Byte OamIndex;
		public Byte Palette;
		public Byte Priority;
		public Byte CanonicalTransform;
		public Byte HardwareY;
		public Byte CropX;
		public Byte CropY;
		public Int16 HardwareX;
		public Byte Observed;
	}

	public enum VoxelRendererStage : UInt32
	{
		Inactive = 0,
		ProfileActive = 1,
		CaptureUnavailable = 2,
		CaptureReady = 3,
		SelectorMiss = 4,
		SignatureMiss = 5,
		BumpMapError = 6,
		InstancesQueued = 7,
		BackendUnavailable = 8,
		TargetUnavailable = 9,
		Drawn = 10
	}

	public enum VoxelRendererBackend : UInt32
	{
		Original2D = 0,
		Cuboids = 1
	}

	public enum VoxelEdgeMode : UInt32
	{
		HardEdges = 0,
		SoftEdges = 1
	}

	[Flags]
	public enum VoxelRendererFlags : UInt32
	{
		None = 0,
		ProfileActive = 0x01,
		BackendReady = 0x02,
		TargetReady = 0x04,
		ObjReplacementActive = 0x08,
		Original2DSelected = 0x400,
		CuboidsSelected = 0x800,
		HardEdgesSelected = 0x2000,
		SoftEdgesSelected = 0x4000
	}

	[StructLayout(LayoutKind.Sequential)]
	public struct VoxelRendererStatus
	{
		public VoxelRendererStage Stage;
		public VoxelRendererFlags Flags;
		public UInt64 CaptureFrame;
		public UInt64 RendererFrame;
		public UInt64 LastQueuedFrame;
		public UInt64 LastDrawnFrame;
		public UInt64 DroppedCaptureCount;
		public UInt32 LastQueuedCount;
		public UInt32 LastDrawnCount;
		public UInt64 SceneSignature;
		public Single CameraYawDegrees;
		public Single CameraPitchDegrees;
		public Single CameraFieldOfViewDegrees;
		public Single CameraDistance;
		public Single CameraNearPlane;
		public Single CameraFarPlane;
		public Single CameraTargetX;
		public Single CameraTargetY;
		public Single CameraTargetZ;
		public UInt32 SceneMatched;
		public UInt32 ActiveSceneIndex;
		public UInt32 ViewportX;
		public UInt32 ViewportY;
		public UInt32 ViewportWidth;
		public UInt32 ViewportHeight;
		public UInt32 RenderTargetWidth;
		public UInt32 RenderTargetHeight;
		public UInt32 SourceWidth;
		public UInt32 SourceHeight;
	}

	public static class VoxelApi
	{
		private const string DllPath = EmuApi.DllName;
		public const int SnesRgb555ColorLookupTableSize = 0x8000;

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool SetSnesVoxelCaptureEnabled([MarshalAs(UnmanagedType.I1)] bool enabled);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool SetSnesVoxelAuthoringCaptureEnabled([MarshalAs(UnmanagedType.I1)] bool enabled);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool SetSnesVoxelSceneSignatureEnabled([MarshalAs(UnmanagedType.I1)] bool enabled);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool SetSnesVoxelHardwareObservationJournalEnabled(
			[MarshalAs(UnmanagedType.I1)] bool enabled
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ResetSnesVoxelHardwareObservationJournal();

		[DllImport(DllPath)]
		public static extern void GetVoxelRendererStatus(out VoxelRendererStatus status);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool GetVoxelPathQualityStatusV1(
			out VoxelPathQualityStatusV1 status
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool GetVoxelPathQualityStatusV2(
			out VoxelPathQualityStatusV2 status
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool SetVoxelRendererBackend(VoxelRendererBackend backend);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool SetVoxelEdgeMode(VoxelEdgeMode mode);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool GetSnesVoxelSceneInfo(out SnesVoxelSceneInfo info);

		[DllImport(DllPath)]
		public static extern UInt32 GetSnesVoxelColorFrame(
			out SnesVoxelFrameInfo info,
			[Out] UInt16[] noObjColors,
			[Out] UInt16[] objColors,
			UInt32 capacity
		);

		[DllImport(DllPath, EntryPoint = "TryCopySnesVoxelColorLookupTable")]
		[return: MarshalAs(UnmanagedType.I1)]
		private static extern bool TryCopySnesVoxelColorLookupTableNative(
			[Out] UInt32[] argbColors,
			UInt32 capacity,
			out UInt64 revision
		);

		public static bool TryCopySnesVoxelColorLookupTable(
			UInt32[] argbColors,
			out UInt64 revision
		)
		{
			if(argbColors == null ||
				argbColors.Length < SnesRgb555ColorLookupTableSize) {
				revision = 0;
				return false;
			}

			return TryCopySnesVoxelColorLookupTableNative(
				argbColors,
				(UInt32)argbColors.Length,
				out revision
			);
		}

		[DllImport(DllPath)]
		public static extern UInt32 GetSnesVoxelBgTileFrame(
			out SnesVoxelFrameInfo info,
			[Out] UInt64[] signatures,
			[Out] Byte[] uv,
			UInt32 capacity,
			UInt64 requestedFrameNumber
		);

		[DllImport(DllPath)]
		public static extern UInt32 GetSnesVoxelAuthoringLayerFrame(
			out SnesVoxelFrameInfo info,
			UInt32 layer,
			[Out] SnesVoxelAuthoringPixel[] output,
			UInt32 capacity,
			UInt64 requestedFrameNumber
		);

		[DllImport(DllPath)]
		public static extern UInt32 GetSnesVoxelHardwareSpriteFrame(
			out SnesVoxelFrameInfo info,
			[Out] SnesVoxelHardwareSprite[] sprites,
			UInt32 spriteCapacity,
			[Out] Byte[] canonicalPixels,
			[Out] UInt16[] canonicalColors,
			UInt32 pixelCapacity,
			UInt64 requestedFrameNumber
		);

		[DllImport(DllPath)]
		public static extern UInt32 DrainSnesVoxelHardwareObservations(
			out SnesVoxelFrameInfo info,
			[Out] UInt64[] frameNumbers,
			[Out] SnesVoxelHardwareSprite[] sprites,
			UInt32 spriteCapacity,
			[Out] Byte[] canonicalPixels,
			[Out] UInt16[] canonicalColors,
			UInt32 pixelCapacity,
			out UInt64 dropCount
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV2(
			in VoxelProfileConfigV2 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV3(
			in VoxelProfileConfigV3 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV4(
			in VoxelProfileConfigV4 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV5(
			in VoxelProfileConfigV5 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV6(
			in VoxelProfileConfigV6 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV7(
			in VoxelProfileConfigV7 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV8(
			in VoxelProfileConfigV8 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV9(
			in VoxelProfileConfigV9 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV10(
			in VoxelProfileConfigV10 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV11(
			in VoxelProfileConfigV11 profile
		);

		[DllImport(DllPath)]
		public static extern UInt32 GetSnesVoxelBgTileIdentityFrame(
			out SnesVoxelFrameInfo info,
			[Out] SnesVoxelBgTileIdentity[] identities,
			UInt32 capacity,
			UInt64 requestedFrameNumber
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV12(
			in VoxelProfileConfigV12 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelProfileV13(
			in VoxelProfileConfigV13 profile
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool BeginVoxelProfileUpdate();

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool CommitVoxelProfileUpdate();

		[DllImport(DllPath)]
		public static extern void CancelVoxelProfileUpdate();

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool BeginGpuTileAssetUpdate();

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool CommitGpuTileAssetUpdate();

		[DllImport(DllPath)]
		public static extern void ClearVoxelProfileConfiguration();

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelObjBumpMap(
			UInt64 signature,
			UInt32 width,
			UInt32 height,
			[In] Single[] depths,
			UInt32 count
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelBgTileBumpMap(
			UInt64 signature,
			UInt32 width,
			UInt32 height,
			[In] Single[] depths,
			UInt32 count
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelObjMaterialMap(
			UInt64 signature,
			UInt32 width,
			UInt32 height,
			[In] UInt32[] values,
			UInt32 count
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelBgTileMaterialMap(
			UInt64 signature,
			UInt32 width,
			UInt32 height,
			[In] UInt32[] values,
			UInt32 count
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelObjFaceMasks(
			UInt64 signature,
			UInt32 width,
			UInt32 height,
			[In] byte[] masks,
			UInt32 count
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelBgTileFaceMasks(
			UInt64 signature,
			UInt32 width,
			UInt32 height,
			[In] byte[] masks,
			UInt32 count
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelBgTileTransform(
			UInt64 signature,
			Single pivotX,
			Single pivotY,
			Single rotation,
			[MarshalAs(UnmanagedType.I1)] bool hasPivot,
			Single displace,
			Single weight,
			Single depthMultiplier,
			[MarshalAs(UnmanagedType.I1)] bool softEdges,
			UInt32 density,
			Single randomness
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelModelAsset(
			UInt64 assetId,
			[In] VoxelGlbVertex[] vertices,
			UInt32 vertexCount,
			UInt32 textureWidth,
			UInt32 textureHeight,
			[In] byte[] textureRgba,
			UInt32 textureByteCount
		);

		[DllImport(DllPath)]
		[return: MarshalAs(UnmanagedType.I1)]
		public static extern bool ConfigureVoxelBgTileModel(
			UInt64 signature,
			UInt64 assetId,
			Single clipOffsetX,
			Single clipOffsetY,
			Single translationX,
			Single translationY,
			Single translationZ,
			Single rotationX,
			Single rotationY,
			Single rotationZ,
			Single scale
		);

		[DllImport(DllPath)]
		public static extern void SetVoxelLiveCamera(in VoxelCameraConfig camera, [MarshalAs(UnmanagedType.I1)] bool enabled);

		[DllImport(DllPath)]
		public static extern void SetVoxelLiveLighting(in VoxelLightingConfig lighting, [MarshalAs(UnmanagedType.I1)] bool enabled);

		[DllImport(DllPath, EntryPoint = "GetSnesVoxelFrame")]
		private static extern UInt32 GetSnesVoxelFrameNative(
			out SnesVoxelFrameInfo info,
			[Out] SnesVoxelObjPixel[] output,
			UInt32 capacity
		);

		public static UInt32 GetSnesVoxelFrame(out SnesVoxelFrameInfo info, SnesVoxelObjPixel[] output)
		{
			return GetSnesVoxelFrameNative(out info, output, (UInt32)output.Length);
		}

		public static UInt32 GetLatestSnesVoxelFrameInfo(
			out SnesVoxelFrameInfo info
		)
		{
			// The native API fills frame metadata even when no OBJ payload is
			// requested. This lets paused authoring select the exact immutable
			// PPU frame without allocating another 256x240 managed buffer.
			return GetSnesVoxelFrameNative(
				out info,
				null!,
				0
			);
		}
	}
}
