using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Serialization;

namespace Mesen.Voxel
{
	public sealed class VoxelProfile
	{
		public int SchemaVersion { get; set; }
		// Production keeps recovery paths suitable for normal gameplay.
		// Development treats renderer degradation as an invariant violation so
		// missing geometry/effects cannot be hidden by a visually plausible frame.
		public string RuntimeMode { get; set; } = "production";
		public VoxelRomIdentity Rom { get; set; } = new VoxelRomIdentity();
		public VoxelProfileScope Scope { get; set; } = new VoxelProfileScope();
		public VoxelBumpMapConfig Defaults { get; set; } = new VoxelBumpMapConfig();
		public VoxelTileDefaults TileDefaults { get; set; } = new();
		public VoxelCameraDefinition Camera { get; set; } = new VoxelCameraDefinition();
		public VoxelLightingDefinition Lighting { get; set; } = new VoxelLightingDefinition();
		public VoxelLayerOffsetsDefinition LayerOffsets { get; set; } = new();
		public VoxelRenderingDefinition Rendering { get; set; } = new VoxelRenderingDefinition();
		public List<VoxelSceneDefinition> Scenes { get; set; } = new List<VoxelSceneDefinition>();
		public List<VoxelRule> Rules { get; set; } = new List<VoxelRule>();
		[JsonIgnore] public List<VoxelBackgroundTileDefinition> BackgroundTiles { get; set; } = new();
	}

	// Profile-wide translations in SNES voxel/world units. They are applied
	// after each canonical 8x8 element's own offset and pivot rotation, so local
	// authoring remains reusable while an entire PPU layer can be repositioned.
	public sealed class VoxelLayerOffsetsDefinition
	{
		public double[] Bg1 { get; set; } = new[] { 0.0, 0.0, 0.0 };
		public double[] Bg2 { get; set; } = new[] { 0.0, 0.0, 0.0 };
		public double[] Bg3 { get; set; } = new[] { 0.0, 0.0, 0.0 };
		public double[] Bg4 { get; set; } = new[] { 0.0, 0.0, 0.0 };
		public double[] Obj { get; set; } = new[] { 0.0, 0.0, 0.0 };
	}

	public sealed class VoxelBackgroundTileDefinition
	{
		public string Id { get; set; } = "";
		public string Signature { get; set; } = "";
		public VoxelResolvedTileProperties Properties { get; set; } = new();
		public string ElementManifestPath { get; set; } = "";
		[JsonIgnore] public bool IsGeneratedElement { get; set; }
		[JsonIgnore] public bool IsIncompleteGeneratedElement { get; set; }
	}

	// Concrete profile-wide values inherited by every canonical 8x8 tile.
	// Per-element manifests store only the fields that differ from this block.
	public sealed class VoxelTileDefaults
	{
		public byte Bump { get; set; } = 255;
		public byte Emission { get; set; }
		public byte Reflection { get; set; }
		public double Roughness { get; set; } = 0.75;
		public double MinDepth { get; set; } = 0.25;
		public double MaxDepth { get; set; } = 1.0;
		public string DepthAnchor { get; set; } = "back";
		public double[] Offset { get; set; } = new[] { 0.0, 0.0, 0.0 };
		public bool HasPivot { get; set; }
		public double[] Pivot { get; set; } = new[] { 0.0, 0.0 };
		public double Rotation { get; set; }
		public double Displace { get; set; }
		public double Weight { get; set; }
		public double DepthMultiplier { get; set; } = 1.0;
		public int Density { get; set; } = 1;
		public double Randomness { get; set; }
		public bool CurvedVoxels { get; set; }
		public bool SoftEdges { get; set; }
	}

	// Optional per-8x8 override block serialized as element.json "properties".
	// Nullable scalar fields are intentional: null means inherit profile.json.
	public sealed class VoxelTilePropertyOverrides
	{
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public VoxelModelSliceReference? Model3d { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? Bumpmap { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public byte? Bump { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? EmissionMap { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public byte? Emission { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? ReflectionMap { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public byte? Reflection { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? Roughness { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? MinDepth { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? MaxDepth { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? DepthAnchor { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double[]? Offset { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public bool? HasPivot { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double[]? Pivot { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? Rotation { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? Displace { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? Weight { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? DepthMultiplier { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public int? Density { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? Randomness { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public bool? SoftEdges { get; set; }
	}

	// One canonical 8x8 tile owns one reusable slice of a profile-local GLB.
	// ClipOffset is the tile's top-left position inside the authored assembly;
	// it is intentionally not a screen position.
	public sealed class VoxelModelSliceReference
	{
		public string Asset { get; set; } = "";
		public string Sha256 { get; set; } = "";
		public double[] ClipOffset { get; set; } = new[] { 0.0, 0.0 };
		public double[] Translation { get; set; } = new[] { 0.0, 0.0, 0.0 };
		public double[] RotationDegrees { get; set; } = new[] { 0.0, 0.0, 0.0 };
		public double Scale { get; set; } = 1.0;
	}

	public sealed class VoxelTileTransform
	{
		public bool HasPivot { get; set; }
		public double[] Pivot { get; set; } = new[] { 0.0, 0.0 };
		public double Rotation { get; set; }
		public double Displace { get; set; }
		public double Weight { get; set; }
		public double DepthMultiplier { get; set; } = 1.0;
		public bool SoftEdges { get; set; }
	}

	public sealed class VoxelResolvedTileProperties
	{
		public byte Bump { get; set; } = 255;
		public int Density { get; set; } = 1;
		public double Randomness { get; set; }
		public VoxelBumpMapConfig Voxel { get; set; } = new();
		public VoxelMaterialConfig Material { get; set; } = new();
		public VoxelTileTransform Transform { get; set; } = new();
		public VoxelModelSliceReference? Model3d { get; set; }
	}

	public static class VoxelTilePropertyResolver
	{
		public static VoxelResolvedTileProperties Resolve(
			VoxelTileDefaults defaults,
			VoxelTilePropertyOverrides? overrides,
			string bumpmap = "",
			string emissionMap = "",
			string reflectionMap = "",
			VoxelBumpMapConfig? globalDepthDefaults = null
		)
		{
			overrides ??= new VoxelTilePropertyOverrides();
			bool hasPivot = overrides.HasPivot ??
				(overrides.Pivot != null ? true : defaults.HasPivot);
			double[] pivot = overrides.Pivot?.ToArray() ?? defaults.Pivot.ToArray();
			return new VoxelResolvedTileProperties {
				Bump = overrides.Bump ?? defaults.Bump,
				Density = overrides.Density ?? defaults.Density,
				Randomness = overrides.Randomness ?? defaults.Randomness,
				Voxel = new VoxelBumpMapConfig {
					Bumpmap = bumpmap,
					MinDepth = overrides.MinDepth ??
						globalDepthDefaults?.MinDepth ??
						defaults.MinDepth,
					MaxDepth = overrides.MaxDepth ??
						globalDepthDefaults?.MaxDepth ??
						defaults.MaxDepth,
					DepthAnchor = overrides.DepthAnchor ?? defaults.DepthAnchor,
					Offset = overrides.Offset?.ToArray() ?? defaults.Offset.ToArray()
				},
				Material = new VoxelMaterialConfig {
					EmissionMap = emissionMap,
					Emission = overrides.Emission ?? defaults.Emission,
					ReflectionMap = reflectionMap,
					Reflection = overrides.Reflection ?? defaults.Reflection,
					Roughness = overrides.Roughness ?? defaults.Roughness
				},
				Transform = new VoxelTileTransform {
					HasPivot = hasPivot,
					Pivot = pivot,
					Rotation = hasPivot ? overrides.Rotation ?? defaults.Rotation : 0.0,
					Displace = overrides.Displace ?? defaults.Displace,
					Weight = overrides.Weight ?? defaults.Weight,
					DepthMultiplier = overrides.DepthMultiplier ??
						defaults.DepthMultiplier,
					SoftEdges = overrides.SoftEdges ?? defaults.SoftEdges
				},
				Model3d = overrides.Model3d
			};
		}
	}

	public sealed class VoxelRomIdentity
	{
		public string Title { get; set; } = "";
		public string Sha256 { get; set; } = "";
		public string Sha1 { get; set; } = "";
		public long Size { get; set; }
		public int CopierHeaderBytes { get; set; }
		public string SourceArchiveEntry { get; set; } = "";
	}

	public sealed class VoxelProfileScope
	{
		public bool HardwareObj { get; set; }
		public bool BackgroundTileGroups { get; set; }
		public string UnmatchedBehavior { get; set; } = "original2d";
	}

	public sealed class VoxelBumpMapConfig
	{
		public string Bumpmap { get; set; } = "";
		public double MinDepth { get; set; } = 0.25;
		public double MaxDepth { get; set; } = 1.0;
		public string DepthAnchor { get; set; } = "back";
		public double[] Offset { get; set; } = new double[] { 0.0, 0.0, 0.0 };
	}

	public sealed class VoxelMaterialConfig
	{
		public string ReflectionMap { get; set; } = "";
		public string EmissionMap { get; set; } = "";
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)]
		public byte Reflection { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)]
		public byte Emission { get; set; }
		public double Roughness { get; set; } = 0.75;
	}

	public sealed class VoxelCameraDefinition
	{
		public double YawDegrees { get; set; } = -8.0;
		public double PitchDegrees { get; set; } = 65.0;
		public double FieldOfViewDegrees { get; set; } = 50.0;
		public double Distance { get; set; } = 300.0;
		public double NearPlane { get; set; } = 1.0;
		public double FarPlane { get; set; } = 512.0;
		public double[] Target { get; set; } = new[] { 128.0, 112.0, 0.0 };
	}

	public sealed class VoxelLightingDefinition
	{
		public double[] Direction { get; set; } = new[] { -0.4, 0.5, -0.8 };
		public double[] DirectionalColor { get; set; } = new[] { 1.0, 0.96, 0.90 };
		public double DirectionalIntensity { get; set; } = 1.0;
		public double[] AmbientColor { get; set; } = new[] { 0.35, 0.45, 0.65 };
		public double AmbientIntensity { get; set; } = 0.18;
		public double[] CameraLightColor { get; set; } = new[] { 1.0, 0.95, 0.88 };
		public double CameraLightIntensity { get; set; } = 0.15;
		public double CameraLightRange { get; set; } = 512.0;
		public double EmissionIntensity { get; set; } = 1.5;
		// One exposure control for the complete renderer, measured in stops (EV).
		public double ExposureCompensationEv { get; set; }
		public double GiIntensity { get; set; } = 0.9;
		public double TransmissionStrength { get; set; } = 0.45;

		// Source compatibility only. These aliases are never serialized by schema 19+.
		[JsonIgnore] public double Exposure {
			get => Math.Pow(2.0, ExposureCompensationEv);
			set => ExposureCompensationEv = Math.Log2(Math.Max(value, 0.0001));
		}
		[JsonIgnore] public bool GiEnabled {
			get => GiIntensity > 0.0;
			set {
				if(!value) GiIntensity = 0.0;
				else if(GiIntensity <= 0.0) GiIntensity = 0.9;
			}
		}
		[JsonIgnore] public double TransmissionIntensity {
			get => TransmissionStrength;
			set => TransmissionStrength = value;
		}
	}

	public sealed class VoxelRenderingDefinition
	{
		// Accepted values are "off" and "fxaa".
		public string PostAntiAliasing { get; set; } = "off";
		// Rasterize the voxel scene at 1x, 2x or 4x the final target size.
		public int InternalResolutionScale { get; set; } = 2;
		// Accepted values are "box" and "nearest".
		public string DownsampleFilter { get; set; } = "nearest";
		public VoxelVisibilityOrderingDefinition VisibilityOrdering { get; set; } =
			new();
		public VoxelPathTracingDefinition VoxelPathTracing { get; set; } = new();
		public VoxelVisualEffectsDefinition VisualEffects { get; set; } = new();

		// Source compatibility only. Schema 19+ serializes postAntiAliasing.
		[JsonIgnore] public int AntiAliasingSamples {
			get => PostAntiAliasing == "fxaa" ? 2 : 1;
			set => PostAntiAliasing = value > 1 ? "fxaa" : "off";
		}
	}

	public sealed class VoxelVisibilityOrderingDefinition
	{
		// Accepted values are "cameraDepth", "hybrid", "snesPriority" and
		// "sourceDepthHybrid".
		public string Mode { get; set; } = "sourceDepthHybrid";
		// In Hybrid mode, every global PPU composition-priority step grants this
		// many voxels of virtual advantage along the camera's forward axis.
		public double PriorityAdvantageVoxelsPerLevel { get; set; } = 10.0;
	}

	public sealed class VoxelPathTracingDefinition
	{
		// Frozen compatibility fields. Schema 26 keeps them serializable so older
		// profiles round-trip, but new profiles author the retired transport off.
		public bool Enabled { get; set; }
		public int SamplesPerPixel { get; set; } = 1;
		public int DiffuseBounces { get; set; }
		public int ReflectionBounces { get; set; }
		public int HistoryFrames { get; set; } = 1;
		public double TracedDiffuseIntensity { get; set; }
		public double TracedReflectionIntensity { get; set; }
		// Accepted for compatibility are "manual" and "auto". Schema-26 authors
		// emit manual; the native V11 bridge neutralizes the retired transport.
		public string QualityMode { get; set; } = "manual";
		public double TargetGpuMilliseconds { get; set; } = 12.5;
		public string MinimumQualityTier { get; set; } = "safe";
		public string MaximumQualityTier { get; set; } = "ultra";

		// Source compatibility only. Schema 19+ has two explicit traced-light gains
		// and native-resolution tracing is no longer a profile choice.
		[JsonIgnore] public double Intensity {
			get => TracedDiffuseIntensity;
			set {
				TracedDiffuseIntensity = value;
				TracedReflectionIntensity = value;
			}
		}
		[JsonIgnore] public bool TraceAtSnesResolution { get; set; } = true;
	}

	public sealed class VoxelVisualEffectsDefinition
	{
		public bool EnvironmentEnabled { get; set; } = true;
		public double[] SkyColor { get; set; } = new[] { 0.35, 0.50, 0.80 };
		public double[] HorizonColor { get; set; } = new[] { 0.80, 0.65, 0.50 };
		public double[] GroundColor { get; set; } = new[] { 0.12, 0.10, 0.09 };
		public double EnvironmentIntensity { get; set; } = 0.75;
		public double SunDiskIntensity { get; set; } = 0.22;
		public double EnvironmentSunAngularRadiusDegrees { get; set; } = 2.0;

		public bool MicroBevelEnabled { get; set; } = true;
		public double MicroBevelWidthVoxels { get; set; } = 0.08;
		public double MicroBevelStrength { get; set; } = 0.40;
		public bool SpecularAaEnabled { get; set; } = true;
		public double SpecularAaStrength { get; set; } = 0.60;

		public bool RayShadowsEnabled { get; set; } = true;
		public double RayShadowAngularRadiusDegrees { get; set; } = 1.5;
		public double ContactShadowStrength { get; set; } = 0.60;
		public bool GtaoEnabled { get; set; } = true;
		public double GtaoRadiusVoxels { get; set; } = 8.0;
		public double GtaoIntensity { get; set; } = 2.0;
		public int GtaoQuality { get; set; } = 3;
		public double GtaoDirectOcclusionStrength { get; set; } = 0.30;
		public double PathUpsampleEdgeSharpness { get; set; } = 0.25;

		public bool BloomEnabled { get; set; } = true;
		public double BloomThreshold { get; set; } = 0.90;
		public double BloomSoftKnee { get; set; } = 0.50;
		public double BloomIntensity { get; set; } = 0.20;
		public double BloomSpread { get; set; } = 1.20;

		public bool ColorGradingEnabled { get; set; } = true;
		// Accepted values are "pbrNeutral" and "agx".
		public string ToneMapper { get; set; } = "pbrNeutral";
		public double GradingContrast { get; set; } = 1.04;
		public double GradingSaturation { get; set; } = 1.04;
		public double GradingTemperature { get; set; }
		public double[] ShadowTint { get; set; } = new[] { 0.97, 0.99, 1.03 };
		public double[] HighlightTint { get; set; } = new[] { 1.03, 1.01, 0.97 };
		public double HighlightSaturation { get; set; } = 1.0;
		// Zero preserves the old mostly-white Fresnel response. Higher values make
		// reflective voxels absorb and return progressively more of their base hue.
		public double ReflectionTint { get; set; } = 0.70;

		// Frozen compatibility fields for the retired projected atmospheric shadow.
		public bool AtmosphericShadowEnabled { get; set; }
		public double AtmosphericShadowStrength { get; set; }
		public double AtmosphericShadowScaleVoxels { get; set; } = 128.0;
		public double AtmosphericShadowSpeedVoxelsPerSecond { get; set; } = 1.5;
		public double AtmosphericShadowDirectionDegrees { get; set; } = 20.0;
		public double AtmosphericShadowCoverage { get; set; } = 0.55;
		public double AtmosphericShadowSoftness { get; set; } = 0.80;
		public UInt32 AtmosphericShadowSeed { get; set; } = 1337;
		public bool EmissionFlickerEnabled { get; set; } = true;
		public double EmissionFlickerStrength { get; set; } = 0.035;
		public double EmissionFlickerSpeedHz { get; set; } = 0.80;

		// Artistic camera Fresnel. It uses the hard face normal, the existing
		// highlight tint, and does not change the physical reflection Fresnel.
		public bool FresnelEnabled { get; set; } = true;
		public double FresnelStrength { get; set; } = 0.18;
		public double FresnelPower { get; set; } = 3.0;
		// Aerial perspective is intentionally capped to a restrained camera-depth
		// blend and remains part of the active deterministic presentation path.
		public bool AerialPerspectiveEnabled { get; set; } = true;
		public double AerialPerspectiveStrength { get; set; } = 0.08;
		public double AerialPerspectiveStartDepthRatio { get; set; } = 0.45;
		public double AerialPerspectiveEndDepthRatio { get; set; } = 0.90;

		public bool VolumetricLightingEnabled { get; set; } = true;
		public double VolumetricScatteringStrength { get; set; } = 0.38;
		public double VolumetricDensity { get; set; } = 0.22;
		public double VolumetricAnisotropy { get; set; } = 0.55;
		public double VolumetricMaxDistanceVoxels { get; set; } = 256.0;
		public double VolumetricNoiseStrength { get; set; } = 0.18;
		public double VolumetricNoiseScaleVoxels { get; set; } = 72.0;
		public double VolumetricNoiseSpeedVoxelsPerSecond { get; set; } = 0.35;

		// Source compatibility only; schema 19+ uses descriptive JSON names above.
		[JsonIgnore] public bool SoftShadowsEnabled {
			get => RayShadowsEnabled;
			set => RayShadowsEnabled = value;
		}
		[JsonIgnore] public double SunAngularRadius {
			get => EnvironmentSunAngularRadiusDegrees * Math.PI / 180.0;
			set => EnvironmentSunAngularRadiusDegrees = value * 180.0 / Math.PI;
		}
		[JsonIgnore] public double ShadowAngularRadius {
			get => RayShadowAngularRadiusDegrees * Math.PI / 180.0;
			set => RayShadowAngularRadiusDegrees = value * 180.0 / Math.PI;
		}
		[JsonIgnore] public double GtaoRadius {
			get => GtaoRadiusVoxels;
			set => GtaoRadiusVoxels = value;
		}
		[JsonIgnore] public double GtaoDirectStrength {
			get => GtaoDirectOcclusionStrength;
			set => GtaoDirectOcclusionStrength = value;
		}
		[JsonIgnore] public double PathUpsampleSharpness {
			get => PathUpsampleEdgeSharpness;
			set => PathUpsampleEdgeSharpness = value;
		}
		[JsonIgnore] public double MicroBevelWidth {
			get => MicroBevelWidthVoxels;
			set => MicroBevelWidthVoxels = value;
		}
		[JsonIgnore] public double BloomRadius {
			get => BloomSpread;
			set => BloomSpread = value;
		}
		[JsonIgnore] public double GradingExposure { get; set; }
	}

	public sealed class VoxelSceneDefinition
	{
		public string Id { get; set; } = "";
		public VoxelSceneSelector Match { get; set; } = new VoxelSceneSelector();
		public VoxelCameraDefinition? Camera { get; set; }
		public VoxelSceneBackgroundDefinition? Background { get; set; }
		public List<VoxelElevationRegion> ElevationRegions { get; set; } = new List<VoxelElevationRegion>();
		[JsonIgnore] public bool IsGeneratedElement { get; set; }
		[JsonIgnore] public string ElementManifestPath { get; set; } = "";
	}

	public sealed class VoxelSceneBackgroundDefinition
	{
		public string Bumpmap { get; set; } = "";
		public string CoordinateSpace { get; set; } = "screen";
		public int[] Origin { get; set; } = new[] { 0, 0 };
		public double MinDepth { get; set; } = 1.0;
		public double MaxDepth { get; set; } = 96.0;
		public double BaseElevation { get; set; }
	}

	public sealed class VoxelSceneSelector
	{
		public List<string> BackgroundPixelHashes { get; set; } = new List<string>();
		// Accepts a 0x7E0000-0x7FFFFF SNES address or a 0x00000-0x1FFFF WRAM offset.
		public string WramAddress { get; set; } = "";
		public UInt32? WramValue { get; set; }
		public UInt32? WramMask { get; set; }
		public int WramWidth { get; set; } = 2;
	}

	public sealed class VoxelElevationRegion
	{
		public string Id { get; set; } = "";
		public int[] Bounds { get; set; } = Array.Empty<int>();
		public double BaseElevation { get; set; }
		// Null selects the deterministic region bounds.height fallback.
		public double? Depth { get; set; }
	}

	public sealed class VoxelRule
	{
		public string Id { get; set; } = "";
		public VoxelRuleSelector Match { get; set; } = new VoxelRuleSelector();
		public VoxelBumpMapConfig Voxel { get; set; } = new VoxelBumpMapConfig();
		public VoxelMaterialConfig Material { get; set; } = new();
		public double[] Offset { get; set; } = new double[] { 0.0, 0.0, 0.0 };
		[JsonIgnore] public bool IsGeneratedElement { get; set; }
		[JsonIgnore] public string ElementManifestPath { get; set; } = "";
	}

	public sealed class VoxelRuleSelector
	{
		public string IndexedPixelHash { get; set; } = "";
		public int? Width { get; set; }
		public int? Height { get; set; }
		public int? OamIndex { get; set; }
		public int? Palette { get; set; }
		public int? Priority { get; set; }
	}

	public sealed class VoxelProfileLoadResult
	{
		public VoxelProfile? Profile { get; init; }
		public string ProfilePath { get; init; } = "";
		public string Error { get; init; } = "";
		public bool Success => Profile != null && Error.Length == 0;
	}

	[JsonSourceGenerationOptions(
		WriteIndented = true,
		PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase
	)]
	[JsonSerializable(typeof(VoxelProfile))]
	[JsonSerializable(typeof(VoxelElementMetadata))]
	[JsonSerializable(typeof(VoxelCompiledSurface))]
	[JsonSerializable(typeof(VoxelAreaAssetCollection))]
	internal partial class VoxelJsonSerializerContext : JsonSerializerContext { }
}
