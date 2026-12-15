using System;
using System.Linq;
using System.Text.Json;

namespace Mesen.Voxel
{
	public static partial class VoxelProfileLoader
	{
		private static string MigrateProfile(
			VoxelProfile profile,
			string json,
			string profilePath
		)
		{
			if(profile.SchemaVersion == CurrentSchemaVersion) {
				return ValidateCurrentSchemaFields(json, profilePath);
			}
			if(profile.SchemaVersion < 5 || profile.SchemaVersion > 28) {
				return $"{profilePath}: unsupported schema version {profile.SchemaVersion}.";
			}

			try {
				if(profile.SchemaVersion == 5) {
					string cameraError = MigrateSchema5Camera(
						profile,
						json,
						profilePath
					);
					if(cameraError.Length > 0) {
						return cameraError;
					}
				}
				if(profile.SchemaVersion <= 6) {
					profile.TileDefaults = new VoxelTileDefaults {
						MinDepth = profile.Defaults.MinDepth,
						MaxDepth = profile.Defaults.MaxDepth,
						DepthAnchor = profile.Defaults.DepthAnchor,
						Offset = profile.Defaults.Offset.ToArray()
					};
				}
				if(profile.SchemaVersion <= 8) {
					profile.Lighting.TransmissionIntensity = 2.0;
				}
				if(profile.SchemaVersion <= 9) {
					// Curved ramps used to be implicit when density was one.
					profile.TileDefaults.CurvedVoxels = false;
				}
				if(profile.SchemaVersion <= 10) {
					profile.Rendering = CreateFrozenLegacyRenderingDefaults();
				}
				if(profile.SchemaVersion <= 11) {
					profile.TileDefaults.MinDepth = profile.Defaults.MinDepth;
					profile.TileDefaults.MaxDepth = profile.Defaults.MaxDepth;
				}
				if(profile.SchemaVersion <= 12) {
					profile.TileDefaults.DepthMultiplier = 1.0;
				}
				if(profile.SchemaVersion <= 13) {
					profile.TileDefaults.SoftEdges = false;
				}
				if(profile.SchemaVersion <= 14) {
					// Keep legacy profiles on the Cuboids presentation until the
					// optional path renderer is enabled explicitly.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VoxelPathTracing =
						CreateFrozenLegacyPathDefaults();
				}
				if(profile.SchemaVersion <= 15) {
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VisualEffects =
						CreateFrozenLegacyVisualDefaults();
				}
				if(profile.SchemaVersion <= 16) {
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VisualEffects ??=
						CreateFrozenLegacyVisualDefaults();
					profile.Rendering.VisualEffects.ReflectionTint = 0.70;
				}
				if(profile.SchemaVersion <= 17) {
					// Schema 17 keeps its authored limits exactly as before. Adaptive
					// quality is opt-in, so migrated profiles remain manual.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VoxelPathTracing ??=
						CreateFrozenLegacyPathDefaults();
					profile.Rendering.VoxelPathTracing.QualityMode = "manual";
					profile.Rendering.VoxelPathTracing.TargetGpuMilliseconds = 12.5;
					profile.Rendering.VoxelPathTracing.MinimumQualityTier = "safe";
					profile.Rendering.VoxelPathTracing.MaximumQualityTier = "ultra";
					profile.Rendering.VisualEffects ??=
						CreateFrozenLegacyVisualDefaults();
					profile.Rendering.VisualEffects.GtaoDirectStrength = 0.15;
					profile.Rendering.VisualEffects.PathUpsampleSharpness = 0.20;
				}
				if(profile.SchemaVersion <= 18) {
					MigrateLegacyRenderingNames(profile, json);
				}
				if(profile.SchemaVersion <= 19) {
					// Schema 20 makes the subtle world-lighting package the default
					// for every profile. These are migration defaults only: once a
					// schema-20 author switches one off, subsequent loads preserve it.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VoxelPathTracing ??=
						CreateFrozenLegacyPathDefaults();
					profile.Rendering.VisualEffects ??=
						CreateFrozenLegacyVisualDefaults();
					profile.Rendering.VoxelPathTracing.Enabled = true;
					profile.Rendering.VoxelPathTracing.QualityMode = "auto";
					VoxelVisualEffectsDefinition visual =
						profile.Rendering.VisualEffects;
					visual.RayShadowsEnabled = true;
					visual.AtmosphericShadowEnabled = true;
					visual.AtmosphericShadowStrength = 0.08;
					visual.AtmosphericShadowScaleVoxels = 128.0;
					visual.AtmosphericShadowSpeedVoxelsPerSecond = 1.5;
					visual.AtmosphericShadowDirectionDegrees = 20.0;
					visual.AtmosphericShadowCoverage = 0.55;
					visual.AtmosphericShadowSoftness = 0.80;
					visual.AtmosphericShadowSeed = 1337;
					visual.EmissionFlickerEnabled = true;
					visual.EmissionFlickerStrength = 0.035;
					visual.EmissionFlickerSpeedHz = 0.80;
				}
				if(profile.SchemaVersion <= 20) {
					// Schema 21 deliberately enables the requested hybrid ordering for
					// every JSON profile migration. Direct native V2-V7 publishers keep
					// their frozen camera-depth behavior at the ABI boundary.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VisibilityOrdering =
						new VoxelVisibilityOrderingDefinition {
							Mode = "hybrid",
							PriorityAdvantageVoxelsPerLevel = 10.0
						};
				}
				if(profile.SchemaVersion <= 21) {
					// Schema 22 introduces independent whole-layer translations.
					// Migrated profiles preserve their exact previous placement.
					profile.LayerOffsets = new VoxelLayerOffsetsDefinition();
				}
				if(profile.SchemaVersion <= 22) {
					// The schema-23 living-diorama effects are deliberately enabled for
					// every JSON migration. The profile remains user-owned and is only
					// rewritten when Save is requested explicitly.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VisualEffects ??=
						CreateFrozenLegacyVisualDefaults();
					VoxelVisualEffectsDefinition visual =
						profile.Rendering.VisualEffects;
					visual.AerialPerspectiveEnabled = true;
					visual.AerialPerspectiveStrength = 0.08;
					visual.AerialPerspectiveStartDepthRatio = 0.45;
					visual.AerialPerspectiveEndDepthRatio = 0.90;
				}
				if(profile.SchemaVersion <= 25) {
					// Existing profiles retain the recovery behavior they had before
					// schema 26. Authors must opt into fail-fast development mode.
					profile.RuntimeMode = "production";
				}
				if(profile.SchemaVersion <= 26) {
					// Schema 27 replaces the retired local-emissive ABI register with
					// an explicit hard-normal artistic Fresnel.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VisualEffects ??=
						CreateFrozenLegacyVisualDefaults();
					VoxelVisualEffectsDefinition visual =
						profile.Rendering.VisualEffects;
					visual.FresnelEnabled = true;
					visual.FresnelStrength = 0.18;
					visual.FresnelPower = 3.0;
				}
				if(profile.SchemaVersion <= 27) {
					// Schema 28 adds true internal supersampling. Preserve every older
					// profile's raster cost and exact output until the author opts in.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.InternalResolutionScale = 1;
					profile.Rendering.DownsampleFilter = "box";
				}
				if(profile.SchemaVersion <= 28) {
					// Schema 29 adds volumetric lighting. The managed defaults provide
					// the balanced look for server profiles that lack these fields, while
					// preserving values authored by the earlier local schema-27 build.
					profile.Rendering ??= new VoxelRenderingDefinition();
					profile.Rendering.VisualEffects ??=
						CreateFrozenLegacyVisualDefaults();
				}

				profile.SchemaVersion = CurrentSchemaVersion;
				return "";
			} catch(Exception ex) {
				return $"{profilePath}: unable to migrate voxel profile: {ex.Message}";
			}
		}

		private static VoxelRenderingDefinition CreateFrozenLegacyRenderingDefaults()
		{
			return new VoxelRenderingDefinition {
				PostAntiAliasing = "off",
				InternalResolutionScale = 1,
				DownsampleFilter = "box",
				VisibilityOrdering = new VoxelVisibilityOrderingDefinition {
					Mode = "hybrid",
					PriorityAdvantageVoxelsPerLevel = 10.0
				},
				VoxelPathTracing = CreateFrozenLegacyPathDefaults(),
				VisualEffects = CreateFrozenLegacyVisualDefaults()
			};
		}

		private static VoxelPathTracingDefinition CreateFrozenLegacyPathDefaults()
		{
			return new VoxelPathTracingDefinition {
				Enabled = false,
				SamplesPerPixel = 1,
				DiffuseBounces = 1,
				ReflectionBounces = 1,
				HistoryFrames = 16,
				TracedDiffuseIntensity = 1.0,
				TracedReflectionIntensity = 1.0,
				QualityMode = "manual",
				TargetGpuMilliseconds = 12.5,
				MinimumQualityTier = "safe",
				MaximumQualityTier = "ultra"
			};
		}

		private static VoxelVisualEffectsDefinition CreateFrozenLegacyVisualDefaults()
		{
			return new VoxelVisualEffectsDefinition {
				EnvironmentEnabled = true,
				SkyColor = new[] { 0.35, 0.50, 0.80 },
				HorizonColor = new[] { 0.80, 0.65, 0.50 },
				GroundColor = new[] { 0.12, 0.10, 0.09 },
				EnvironmentIntensity = 0.75,
				SunDiskIntensity = 0.22,
				EnvironmentSunAngularRadiusDegrees = 0.035 * 180.0 / Math.PI,
				MicroBevelEnabled = true,
				MicroBevelWidthVoxels = 0.12,
				MicroBevelStrength = 0.55,
				SpecularAaEnabled = true,
				SpecularAaStrength = 0.60,
				RayShadowsEnabled = true,
				RayShadowAngularRadiusDegrees = 0.035 * 180.0 / Math.PI,
				ContactShadowStrength = 0.42,
				GtaoEnabled = true,
				GtaoRadiusVoxels = 3.0,
				GtaoIntensity = 1.0,
				GtaoQuality = 2,
				GtaoDirectOcclusionStrength = 0.15,
				PathUpsampleEdgeSharpness = 0.20,
				BloomEnabled = true,
				BloomThreshold = 0.55,
				BloomSoftKnee = 0.65,
				BloomIntensity = 0.35,
				BloomSpread = 1.35,
				ColorGradingEnabled = true,
				ToneMapper = "agx",
				GradingContrast = 1.08,
				GradingSaturation = 1.12,
				GradingTemperature = 0.0,
				ShadowTint = new[] { 0.90, 0.96, 1.10 },
				HighlightTint = new[] { 1.10, 1.03, 0.90 },
				HighlightSaturation = 1.08,
				ReflectionTint = 0.70,
				FresnelEnabled = false,
				FresnelStrength = 0.0,
				FresnelPower = 3.0
			};
		}

		private static void MigrateLegacyRenderingNames(
			VoxelProfile profile,
			string json
		)
		{
			using JsonDocument document = JsonDocument.Parse(json);
			JsonElement root = document.RootElement;
			bool TryObject(
				JsonElement owner,
				string name,
				out JsonElement value
			)
			{
				value = default;
				return owner.ValueKind == JsonValueKind.Object &&
					owner.TryGetProperty(name, out value) &&
					value.ValueKind == JsonValueKind.Object;
			}
			double Number(JsonElement owner, string name, double fallback) =>
				owner.ValueKind == JsonValueKind.Object &&
				owner.TryGetProperty(name, out JsonElement value) &&
				value.TryGetDouble(out double result) ? result : fallback;
			bool Flag(JsonElement owner, string name, bool fallback) =>
				owner.ValueKind == JsonValueKind.Object &&
				owner.TryGetProperty(name, out JsonElement value) &&
				(value.ValueKind == JsonValueKind.True ||
				value.ValueKind == JsonValueKind.False) ? value.GetBoolean() : fallback;

			TryObject(root, "lighting", out JsonElement lighting);
			TryObject(root, "rendering", out JsonElement rendering);
			TryObject(rendering, "voxelPathTracing", out JsonElement path);
			TryObject(rendering, "visualEffects", out JsonElement visual);

			const double legacyPathIntensity = 1.0;
			double pathIntensity = Number(path, "intensity", legacyPathIntensity);
			double transmission = Number(
				lighting,
				"transmissionIntensity",
				2.0
			);
			double linearExposure = Number(lighting, "exposure", 1.0);
			bool gradingEnabled = Flag(visual, "colorGradingEnabled", true);
			double gradingExposure = Number(visual, "gradingExposure", 0.0);
			bool giEnabled = Flag(lighting, "giEnabled", true);

			profile.Lighting.ExposureCompensationEv =
				Math.Log2(Math.Max(linearExposure, 0.0001)) +
				(gradingEnabled ? gradingExposure : 0.0);
			if(!giEnabled) profile.Lighting.GiIntensity = 0.0;
			profile.Lighting.TransmissionStrength = transmission;

			int legacyAa = (int)Number(rendering, "antiAliasingSamples", 1.0);
			profile.Rendering.PostAntiAliasing = legacyAa > 1 ? "fxaa" : "off";
			profile.Rendering.VoxelPathTracing.TracedDiffuseIntensity = pathIntensity;
			profile.Rendering.VoxelPathTracing.TracedReflectionIntensity = pathIntensity;

			VoxelVisualEffectsDefinition effects = profile.Rendering.VisualEffects;
			effects.EnvironmentSunAngularRadiusDegrees = Number(
				visual, "sunAngularRadius", 0.035
			) * 180.0 / Math.PI;
			effects.MicroBevelWidthVoxels = Number(
				visual, "microBevelWidth", 0.12
			);
			effects.RayShadowsEnabled = Flag(
				visual, "softShadowsEnabled", true
			);
			effects.RayShadowAngularRadiusDegrees = Number(
				visual, "shadowAngularRadius", 0.035
			) * 180.0 / Math.PI;
			static double Saturate(double value) => Math.Clamp(value, 0.0, 1.0);
			effects.ContactShadowStrength =
				(1.0 - (0.34 + 0.48 * Saturate(transmission * 0.25))) *
				Saturate(pathIntensity);
			effects.GtaoRadiusVoxels = Number(visual, "gtaoRadius", 3.0);
			effects.GtaoDirectOcclusionStrength = Number(
				visual, "gtaoDirectStrength", 0.15
			);
			effects.PathUpsampleEdgeSharpness = Number(
				visual, "pathUpsampleSharpness", 0.20
			);
			effects.BloomSpread = Number(visual, "bloomRadius", 1.35);
		}

		private static string ValidateCurrentSchemaFields(
			string json,
			string profilePath
		)
		{
			try {
				using JsonDocument document = JsonDocument.Parse(json);
				if(!document.RootElement.TryGetProperty(
					"runtimeMode",
					out JsonElement runtimeModeElement
				) || runtimeModeElement.ValueKind != JsonValueKind.String ||
					!document.RootElement.TryGetProperty(
					"tileDefaults",
					out JsonElement defaultsElement
				) || defaultsElement.ValueKind != JsonValueKind.Object ||
					!defaultsElement.TryGetProperty("density", out _) ||
					!defaultsElement.TryGetProperty("randomness", out _) ||
					!defaultsElement.TryGetProperty("depthMultiplier", out _) ||
					!defaultsElement.TryGetProperty("softEdges", out _) ||
					!defaultsElement.TryGetProperty("curvedVoxels", out _) ||
					!document.RootElement.TryGetProperty(
						"lighting",
						out JsonElement lightingElement
					) || lightingElement.ValueKind != JsonValueKind.Object ||
					!lightingElement.TryGetProperty("exposureCompensationEv", out _) ||
					lightingElement.TryGetProperty("exposure", out _) ||
					lightingElement.TryGetProperty("giEnabled", out _) ||
					!lightingElement.TryGetProperty("giIntensity", out _) ||
					!lightingElement.TryGetProperty("transmissionStrength", out _) ||
					lightingElement.TryGetProperty("transmissionIntensity", out _) ||
					!document.RootElement.TryGetProperty(
						"layerOffsets",
						out JsonElement layerOffsetsElement
					) || layerOffsetsElement.ValueKind != JsonValueKind.Object ||
					!new[] { "bg1", "bg2", "bg3", "bg4", "obj" }.All(
						name => layerOffsetsElement.TryGetProperty(name, out _)
					) ||
					!document.RootElement.TryGetProperty(
						"rendering",
						out JsonElement renderingElement
					) || renderingElement.ValueKind != JsonValueKind.Object ||
					!renderingElement.TryGetProperty("postAntiAliasing", out _) ||
					!renderingElement.TryGetProperty("internalResolutionScale", out _) ||
					!renderingElement.TryGetProperty("downsampleFilter", out _) ||
					renderingElement.TryGetProperty("antiAliasingSamples", out _) ||
					!renderingElement.TryGetProperty(
						"visibilityOrdering",
						out JsonElement visibilityElement
					) || visibilityElement.ValueKind != JsonValueKind.Object ||
					!visibilityElement.TryGetProperty("mode", out _) ||
					!visibilityElement.TryGetProperty(
						"priorityAdvantageVoxelsPerLevel",
						out _
					) ||
					!renderingElement.TryGetProperty(
						"voxelPathTracing",
						out JsonElement pathTracingElement
					) || pathTracingElement.ValueKind != JsonValueKind.Object ||
					!HasRequiredPathTracingFields(pathTracingElement) ||
					!renderingElement.TryGetProperty(
						"visualEffects",
						out JsonElement visualEffectsElement
					) || visualEffectsElement.ValueKind != JsonValueKind.Object ||
					!HasRequiredVisualEffectFields(visualEffectsElement)) {
					return $"{profilePath}: schema {CurrentSchemaVersion} requires explicit runtimeMode, tileDefaults, lighting, BG1-BG4/OBJ layer offsets, supersampling, visibility ordering, path-tracing, and rendering.visualEffects values.";
				}
				return "";
			} catch(Exception ex) {
				return $"{profilePath}: unable to inspect tileDefaults: {ex.Message}";
			}
		}

		private static bool HasRequiredPathTracingFields(JsonElement element)
		{
			return new[] {
				"enabled", "samplesPerPixel", "diffuseBounces",
				"reflectionBounces", "historyFrames", "tracedDiffuseIntensity",
				"tracedReflectionIntensity", "qualityMode",
				"targetGpuMilliseconds", "minimumQualityTier",
				"maximumQualityTier"
			}.All(name => element.TryGetProperty(name, out _)) &&
				!element.TryGetProperty("intensity", out _) &&
				!element.TryGetProperty("traceAtSnesResolution", out _);
		}

		private static bool HasRequiredVisualEffectFields(JsonElement element)
		{
			return new[] {
				"environmentEnabled", "skyColor", "horizonColor",
				"groundColor", "environmentIntensity", "sunDiskIntensity",
				"environmentSunAngularRadiusDegrees", "microBevelEnabled",
				"microBevelWidthVoxels",
				"microBevelStrength", "specularAaEnabled",
				"specularAaStrength", "rayShadowsEnabled",
				"rayShadowAngularRadiusDegrees", "contactShadowStrength",
				"gtaoEnabled", "gtaoRadiusVoxels",
				"gtaoIntensity", "gtaoQuality", "gtaoDirectOcclusionStrength",
				"pathUpsampleEdgeSharpness", "bloomEnabled",
				"bloomThreshold", "bloomSoftKnee", "bloomIntensity",
				"bloomSpread", "colorGradingEnabled", "toneMapper",
				"gradingContrast", "gradingSaturation",
				"gradingTemperature", "shadowTint", "highlightTint",
				"highlightSaturation", "reflectionTint",
				"atmosphericShadowEnabled", "atmosphericShadowStrength",
				"atmosphericShadowScaleVoxels",
				"atmosphericShadowSpeedVoxelsPerSecond",
				"atmosphericShadowDirectionDegrees",
				"atmosphericShadowCoverage", "atmosphericShadowSoftness",
				"atmosphericShadowSeed", "emissionFlickerEnabled",
				"emissionFlickerStrength", "emissionFlickerSpeedHz",
				"fresnelEnabled", "fresnelStrength", "fresnelPower",
				"aerialPerspectiveEnabled", "aerialPerspectiveStrength",
				"aerialPerspectiveStartDepthRatio",
				"aerialPerspectiveEndDepthRatio",
				"volumetricLightingEnabled",
				"volumetricScatteringStrength", "volumetricDensity",
				"volumetricAnisotropy", "volumetricMaxDistanceVoxels",
				"volumetricNoiseStrength", "volumetricNoiseScaleVoxels",
				"volumetricNoiseSpeedVoxelsPerSecond"
			}.All(name => element.TryGetProperty(name, out _)) &&
				new[] {
					"sunAngularRadius", "microBevelWidth", "softShadowsEnabled",
					"shadowAngularRadius", "gtaoRadius", "gtaoDirectStrength",
					"pathUpsampleSharpness", "bloomRadius", "gradingExposure"
				}.All(name => !element.TryGetProperty(name, out _));
		}

		private static string MigrateSchema5Camera(
			VoxelProfile profile,
			string json,
			string profilePath
		)
		{
			using JsonDocument document = JsonDocument.Parse(json);
			if(!document.RootElement.TryGetProperty(
				"camera",
				out JsonElement cameraElement
			) || !cameraElement.TryGetProperty(
				"zoom",
				out JsonElement zoomElement
			) || !zoomElement.TryGetDouble(out double legacyZoom) ||
				!double.IsFinite(legacyZoom) || legacyZoom <= 0) {
				return $"{profilePath}: schema 5 camera migration requires a finite positive camera.zoom.";
			}

			const double migratedFieldOfView = 50.0;
			double radians = migratedFieldOfView * Math.PI / 360.0;
			double migratedDistance =
				224.0 / (2.0 * legacyZoom * Math.Tan(radians));
			profile.Camera = new VoxelCameraDefinition {
				YawDegrees = profile.Camera.YawDegrees,
				PitchDegrees = profile.Camera.PitchDegrees,
				FieldOfViewDegrees = migratedFieldOfView,
				Distance = Math.Clamp(migratedDistance, 32.0, 4096.0),
				NearPlane = 1.0,
				FarPlane = Math.Max(512.0, migratedDistance + 256.0),
				Target = new[] { 128.0, 112.0, 0.0 }
			};
			return "";
		}
	}
}
