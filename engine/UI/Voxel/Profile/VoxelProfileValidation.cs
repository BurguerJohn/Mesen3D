using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Mesen.Voxel
{
	public static partial class VoxelProfileLoader
	{
		public static string Validate(
			VoxelProfile profile,
			string profilePath = "profile.json"
		)
		{
			if(profile.SchemaVersion != CurrentSchemaVersion) {
				return $"{profilePath}: unsupported schema version {profile.SchemaVersion}.";
			}
			if(profile.RuntimeMode != "production" &&
				profile.RuntimeMode != "development") {
				return $"{profilePath}: runtimeMode must be 'production' or 'development'.";
			}
			if(profile.Rom == null || profile.Scope == null ||
				profile.Defaults == null || profile.TileDefaults == null ||
				profile.Camera == null || profile.Lighting == null ||
				profile.LayerOffsets == null ||
				profile.Rendering == null || profile.Scenes == null ||
				profile.Rules == null) {
				return $"{profilePath}: rom, scope, defaults, tileDefaults, camera, lighting, layerOffsets, rendering, scenes, and rules are required.";
			}
			if(profile.Scenes.Count != 0) {
				return $"{profilePath}: complete-scene selectors are no longer supported; author backgrounds through canonical 8x8 BG tile elements.";
			}

			string identityError = ValidateIdentity(profile, profilePath);
			if(identityError.Length > 0) {
				return identityError;
			}

			string defaultsError = ValidateBumpMapConfig(
				profile.Defaults,
				false,
				"defaults",
				profilePath
			);
			if(defaultsError.Length > 0) {
				return defaultsError;
			}

			string tileDefaultsError = ValidateTileDefaults(
				profile.TileDefaults,
				profilePath
			);
			if(tileDefaultsError.Length > 0) {
				return tileDefaultsError;
			}
			if(Math.Abs(profile.TileDefaults.MinDepth - profile.Defaults.MinDepth) > 0.000001 ||
				Math.Abs(profile.TileDefaults.MaxDepth - profile.Defaults.MaxDepth) > 0.000001) {
				return $"{profilePath}: schema {CurrentSchemaVersion} requires tileDefaults minDepth/maxDepth to match the global defaults depth range.";
			}

			string cameraError = ValidateCamera(
				profile.Camera,
				"global camera",
				profilePath
			);
			if(cameraError.Length > 0) {
				return cameraError;
			}

			string lightingError = ValidateLighting(
				profile.Lighting,
				profilePath
			);
			if(lightingError.Length > 0) {
				return lightingError;
			}

			string layerOffsetsError = ValidateLayerOffsets(
				profile.LayerOffsets,
				profilePath
			);
			if(layerOffsetsError.Length > 0) {
				return layerOffsetsError;
			}

			string renderingError = ValidateRendering(
				profile.Rendering,
				profilePath
			);
			if(renderingError.Length > 0) {
				return renderingError;
			}

			return ValidateRules(profile.Rules, profilePath);
		}

		private static string ValidateLayerOffsets(
			VoxelLayerOffsetsDefinition offsets,
			string profilePath
		)
		{
			foreach((string name, double[] values) in new[] {
				("bg1", offsets.Bg1), ("bg2", offsets.Bg2),
				("bg3", offsets.Bg3), ("bg4", offsets.Bg4),
				("obj", offsets.Obj)
			}) {
				if(values == null || values.Length != 3 || values.Any(value =>
					!double.IsFinite(value) || value < -4096.0 || value > 4096.0
				)) {
					return $"{profilePath}: layerOffsets.{name} must contain three finite XYZ values in [-4096,4096].";
				}
			}
			return "";
		}

		private static string ValidateIdentity(
			VoxelProfile profile,
			string profilePath
		)
		{
			if(!IsHex(profile.Rom.Sha256, 64)) {
				return $"{profilePath}: rom.sha256 must contain 64 hexadecimal characters.";
			}
			if(!IsHex(profile.Rom.Sha1, 40)) {
				return $"{profilePath}: rom.sha1 must contain 40 hexadecimal characters.";
			}
			if(profile.Rom.Size <= 0) {
				return $"{profilePath}: rom.size must be positive.";
			}
			if(profile.Scope.UnmatchedBehavior != "original2d") {
				return $"{profilePath}: only the safe 'original2d' unmatched behavior is currently supported.";
			}
			return "";
		}

		private static string ValidateRendering(
			VoxelRenderingDefinition rendering,
			string profilePath
		)
		{
			if(rendering.VisibilityOrdering == null ||
				rendering.VoxelPathTracing == null ||
				rendering.VisualEffects == null) {
				return $"{profilePath}: rendering.visibilityOrdering, rendering.voxelPathTracing and rendering.visualEffects are required.";
			}
			if(rendering.PostAntiAliasing != "off" &&
				rendering.PostAntiAliasing != "fxaa") {
				return $"{profilePath}: rendering.postAntiAliasing must be 'off' or 'fxaa'.";
			}
			if((rendering.InternalResolutionScale != 1 &&
				rendering.InternalResolutionScale != 2 &&
				rendering.InternalResolutionScale != 4) ||
				(rendering.DownsampleFilter != "box" &&
				rendering.DownsampleFilter != "nearest")) {
				return $"{profilePath}: rendering requires internalResolutionScale 1/2/4 and downsampleFilter 'box' or 'nearest'.";
			}
			VoxelVisibilityOrderingDefinition visibility =
				rendering.VisibilityOrdering;
			if((visibility.Mode != "cameraDepth" &&
				visibility.Mode != "hybrid" &&
				visibility.Mode != "snesPriority" &&
				visibility.Mode != "sourceDepthHybrid") ||
				!double.IsFinite(
					visibility.PriorityAdvantageVoxelsPerLevel
				) || visibility.PriorityAdvantageVoxelsPerLevel < 0.0 ||
				visibility.PriorityAdvantageVoxelsPerLevel > 32.0) {
				return $"{profilePath}: rendering.visibilityOrdering requires mode cameraDepth/hybrid/snesPriority/sourceDepthHybrid and priorityAdvantageVoxelsPerLevel in [0,32].";
			}

			VoxelPathTracingDefinition pathTracing = rendering.VoxelPathTracing;
			string[] qualityTiers = { "safe", "balanced", "high", "ultra" };
			if(pathTracing.SamplesPerPixel < 1 ||
				pathTracing.SamplesPerPixel > 2 ||
				pathTracing.DiffuseBounces < 0 ||
				pathTracing.DiffuseBounces > 2 ||
				pathTracing.ReflectionBounces < 0 ||
				pathTracing.ReflectionBounces > 2 ||
				pathTracing.HistoryFrames < 1 ||
				pathTracing.HistoryFrames > 32 ||
				!double.IsFinite(pathTracing.TracedDiffuseIntensity) ||
				pathTracing.TracedDiffuseIntensity < 0 ||
				pathTracing.TracedDiffuseIntensity > 4 ||
				!double.IsFinite(pathTracing.TracedReflectionIntensity) ||
				pathTracing.TracedReflectionIntensity < 0 ||
				pathTracing.TracedReflectionIntensity > 4 ||
				(pathTracing.QualityMode != "manual" &&
					pathTracing.QualityMode != "auto") ||
				!double.IsFinite(pathTracing.TargetGpuMilliseconds) ||
				pathTracing.TargetGpuMilliseconds < 1 ||
				pathTracing.TargetGpuMilliseconds > 50 ||
				!qualityTiers.Contains(pathTracing.MinimumQualityTier) ||
				!qualityTiers.Contains(pathTracing.MaximumQualityTier) ||
				Array.IndexOf(qualityTiers, pathTracing.MinimumQualityTier) >
					Array.IndexOf(qualityTiers, pathTracing.MaximumQualityTier)) {
				return $"{profilePath}: rendering.voxelPathTracing requires samplesPerPixel in [1,2], diffuse/reflection bounces in [0,2], historyFrames in [1,32], traced diffuse/reflection intensities in [0,4], qualityMode manual/auto, a GPU target in [1,50] ms, and ordered safe..ultra tier limits.";
			}

			return ValidateVisualEffects(rendering.VisualEffects, profilePath);
		}

		private static string ValidateRules(
			IEnumerable<VoxelRule> rules,
			string profilePath
		)
		{
			HashSet<string> ruleIds = new(StringComparer.OrdinalIgnoreCase);
			foreach(VoxelRule rule in rules) {
				if(rule == null || rule.Match == null || rule.Voxel == null ||
					rule.Material == null || string.IsNullOrWhiteSpace(rule.Id)) {
					return $"{profilePath}: every rule must have a non-empty id.";
				}
				if(!ruleIds.Add(rule.Id)) {
					return $"{profilePath}: duplicate rule id '{rule.Id}'.";
				}
				if(!IsIndexedPixelHash(rule.Match.IndexedPixelHash)) {
					return $"{profilePath}: rule '{rule.Id}' has an invalid indexedPixelHash.";
				}
				if(!rule.Match.Width.HasValue || !rule.Match.Height.HasValue ||
					rule.Match.Width <= 0 || rule.Match.Height <= 0) {
					return $"{profilePath}: rule '{rule.Id}' must specify positive width and height.";
				}
				if(rule.Match.OamIndex is < 0 or > 127) {
					return $"{profilePath}: rule '{rule.Id}' OAM index must be between 0 and 127.";
				}
				if(rule.Match.Palette is < 0 or > 7) {
					return $"{profilePath}: rule '{rule.Id}' palette must be between 0 and 7.";
				}
				if(rule.Match.Priority is < 0 or > 3) {
					return $"{profilePath}: rule '{rule.Id}' priority must be between 0 and 3.";
				}

				string voxelError = ValidateBumpMapConfig(
					rule.Voxel,
					false,
					$"rule '{rule.Id}'",
					profilePath
				);
				if(voxelError.Length > 0) {
					return voxelError;
				}

				string materialError = ValidateMaterialConfig(
					rule.Material,
					$"rule '{rule.Id}'",
					profilePath
				);
				if(materialError.Length > 0) {
					return materialError;
				}

				if(rule.Offset == null || rule.Offset.Length != 3 ||
					rule.Offset.Any(value => !double.IsFinite(value)) ||
					rule.Offset[2] != 0) {
					return $"{profilePath}: rule '{rule.Id}' offset must contain three finite values and Z must be 0.";
				}
			}
			return "";
		}

		private static string ValidateMaterialConfig(
			VoxelMaterialConfig config,
			string owner,
			string profilePath
		)
		{
			foreach((string name, string path) in new[] {
				("reflectionMap", config.ReflectionMap),
				("emissionMap", config.EmissionMap)
			}) {
				if(!string.IsNullOrWhiteSpace(path) &&
					(Path.IsPathRooted(path) ||
					!string.Equals(
						Path.GetExtension(path),
						".png",
						StringComparison.OrdinalIgnoreCase
					))) {
					return $"{profilePath}: {owner} {name} must be a relative PNG path.";
				}
			}
			if(!double.IsFinite(config.Roughness) ||
				config.Roughness < 0 || config.Roughness > 1) {
				return $"{profilePath}: {owner} roughness must be finite and between 0 and 1.";
			}
			return "";
		}

		private static string ValidateTileDefaults(
			VoxelTileDefaults defaults,
			string profilePath
		)
		{
			if(!double.IsFinite(defaults.Roughness) ||
				defaults.Roughness < 0 || defaults.Roughness > 1 ||
				!double.IsFinite(defaults.MinDepth) ||
				!double.IsFinite(defaults.MaxDepth) ||
				defaults.MinDepth <= 0 || defaults.MaxDepth < defaults.MinDepth ||
				defaults.DepthAnchor != "back" ||
				defaults.Offset == null || defaults.Offset.Length != 3 ||
				defaults.Offset.Any(value => !double.IsFinite(value)) ||
				defaults.Offset[2] != 0 ||
				defaults.Pivot == null || defaults.Pivot.Length != 2 ||
				defaults.Pivot.Any(value => !double.IsFinite(value)) ||
				!double.IsFinite(defaults.Rotation) ||
				defaults.Rotation < 0 || defaults.Rotation > 1 ||
				(!defaults.HasPivot && defaults.Rotation != 0) ||
				!double.IsFinite(defaults.Displace) ||
				defaults.Displace < -64 || defaults.Displace > 64 ||
				!double.IsFinite(defaults.Weight) ||
				defaults.Weight < 0 || defaults.Weight > 64 ||
				!double.IsFinite(defaults.DepthMultiplier) ||
				defaults.DepthMultiplier < 0.01 || defaults.DepthMultiplier > 64 ||
				defaults.Density < 1 || defaults.Density > 4 ||
				!double.IsFinite(defaults.Randomness) ||
				defaults.Randomness < 0 || defaults.Randomness > 64) {
				return $"{profilePath}: tileDefaults requires valid grayscale/material values, 0 < minDepth <= maxDepth, back anchoring, finite offsets/pivot, rotation in [0,1], displace in [-64,64], weight/randomness in [0,64], depthMultiplier in [0.01,64], and density in [1,4].";
			}
			return "";
		}

		private static string ValidateBumpMapConfig(
			VoxelBumpMapConfig config,
			bool requirePng,
			string owner,
			string profilePath
		)
		{
			if(requirePng && string.IsNullOrWhiteSpace(config.Bumpmap)) {
				return $"{profilePath}: {owner} must reference a PNG bumpmap.";
			}
			if(!string.IsNullOrEmpty(config.Bumpmap) &&
				!string.Equals(
					Path.GetExtension(config.Bumpmap),
					".png",
					StringComparison.OrdinalIgnoreCase
				)) {
				return $"{profilePath}: {owner} bumpmap must use the .png extension.";
			}
			if(!double.IsFinite(config.MinDepth) ||
				!double.IsFinite(config.MaxDepth) || config.MinDepth <= 0 ||
				config.MaxDepth < config.MinDepth) {
				return $"{profilePath}: {owner} requires finite depths with 0 < minDepth <= maxDepth.";
			}
			if(config.DepthAnchor != "back") {
				return $"{profilePath}: {owner} depthAnchor must be 'back' so every voxel starts at global Z 0.";
			}
			if(config.Offset == null || config.Offset.Length != 3 ||
				config.Offset.Any(value => !double.IsFinite(value)) ||
				config.Offset[2] != 0) {
				return $"{profilePath}: {owner} offset must contain three finite values and Z must be 0.";
			}
			return "";
		}

		private static bool IsIndexedPixelHash(string? value)
		{
			const string prefix = "xxh64-v1:";
			return value != null &&
				value.StartsWith(prefix, StringComparison.OrdinalIgnoreCase) &&
				IsHex(value[prefix.Length..], 16);
		}

		private static string ValidateCamera(
			VoxelCameraDefinition camera,
			string owner,
			string profilePath
		)
		{
			if(!double.IsFinite(camera.YawDegrees) ||
				!double.IsFinite(camera.PitchDegrees) ||
				!double.IsFinite(camera.FieldOfViewDegrees) ||
				!double.IsFinite(camera.Distance) ||
				!double.IsFinite(camera.NearPlane) ||
				!double.IsFinite(camera.FarPlane) ||
				camera.Target == null || camera.Target.Length != 3 ||
				camera.Target.Any(value => !double.IsFinite(value)) ||
				camera.PitchDegrees <= 0 || camera.PitchDegrees >= 90 ||
				camera.FieldOfViewDegrees < 10 || camera.FieldOfViewDegrees > 120 ||
				camera.NearPlane <= 0 || camera.Distance <= camera.NearPlane ||
				camera.FarPlane <= camera.Distance) {
				return $"{profilePath}: {owner} requires finite yaw, 0 < pitch < 90, 10 <= fieldOfViewDegrees <= 120, 0 < nearPlane < distance < farPlane, and a finite three-value target.";
			}
			return "";
		}

		private static string ValidateLighting(
			VoxelLightingDefinition lighting,
			string profilePath
		)
		{
			bool IsColor(double[]? values) => values != null &&
				values.Length == 3 && values.All(value =>
					double.IsFinite(value) && value >= 0 && value <= 16
				);
			if(lighting.Direction == null || lighting.Direction.Length != 3 ||
				lighting.Direction.Any(value => !double.IsFinite(value)) ||
				Math.Sqrt(lighting.Direction.Sum(value => value * value)) < 0.0001 ||
				!IsColor(lighting.DirectionalColor) ||
				!IsColor(lighting.AmbientColor) ||
				!IsColor(lighting.CameraLightColor) ||
				!double.IsFinite(lighting.DirectionalIntensity) ||
				lighting.DirectionalIntensity < 0 || lighting.DirectionalIntensity > 64 ||
				!double.IsFinite(lighting.AmbientIntensity) ||
				lighting.AmbientIntensity < 0 || lighting.AmbientIntensity > 16 ||
				!double.IsFinite(lighting.CameraLightIntensity) ||
				lighting.CameraLightIntensity < 0 || lighting.CameraLightIntensity > 64 ||
				!double.IsFinite(lighting.CameraLightRange) ||
				lighting.CameraLightRange <= 0 ||
				!double.IsFinite(lighting.EmissionIntensity) ||
				lighting.EmissionIntensity < 0 || lighting.EmissionIntensity > 64 ||
				!double.IsFinite(lighting.ExposureCompensationEv) ||
				lighting.ExposureCompensationEv < -24 ||
				lighting.ExposureCompensationEv > 16 ||
				!double.IsFinite(lighting.GiIntensity) ||
				lighting.GiIntensity < 0 || lighting.GiIntensity > 16 ||
				!double.IsFinite(lighting.TransmissionStrength) ||
				lighting.TransmissionStrength < 0 ||
				lighting.TransmissionStrength > 4) {
				return $"{profilePath}: lighting requires a finite nonzero direction, RGB colors in [0,16], non-negative finite intensities, exposureCompensationEv in [-24,16], transmissionStrength in [0,4], and a positive range.";
			}
			return "";
		}

		private static string ValidateVisualEffects(
			VoxelVisualEffectsDefinition visual,
			string profilePath
		)
		{
			bool IsColor(double[]? values) => values != null &&
				values.Length == 3 && values.All(value =>
					double.IsFinite(value) && value >= 0 && value <= 16
				);
			if(!IsColor(visual.SkyColor) || !IsColor(visual.HorizonColor) ||
				!IsColor(visual.GroundColor) || !IsColor(visual.ShadowTint) ||
				!IsColor(visual.HighlightTint) ||
				(visual.ToneMapper != "pbrNeutral" && visual.ToneMapper != "agx") ||
				!double.IsFinite(visual.EnvironmentIntensity) ||
				visual.EnvironmentIntensity < 0 || visual.EnvironmentIntensity > 16 ||
				!double.IsFinite(visual.SunDiskIntensity) ||
				visual.SunDiskIntensity < 0 || visual.SunDiskIntensity > 64 ||
				!double.IsFinite(visual.EnvironmentSunAngularRadiusDegrees) ||
				visual.EnvironmentSunAngularRadiusDegrees < 0.05 ||
				visual.EnvironmentSunAngularRadiusDegrees > 30 ||
				!double.IsFinite(visual.MicroBevelWidthVoxels) ||
				visual.MicroBevelWidthVoxels < 0 ||
				visual.MicroBevelWidthVoxels > 0.49 ||
				!double.IsFinite(visual.MicroBevelStrength) ||
				visual.MicroBevelStrength < 0 || visual.MicroBevelStrength > 2 ||
				!double.IsFinite(visual.SpecularAaStrength) ||
				visual.SpecularAaStrength < 0 || visual.SpecularAaStrength > 4 ||
				!double.IsFinite(visual.RayShadowAngularRadiusDegrees) ||
				visual.RayShadowAngularRadiusDegrees < 0 ||
				visual.RayShadowAngularRadiusDegrees > 30 ||
				!double.IsFinite(visual.ContactShadowStrength) ||
				visual.ContactShadowStrength < 0 ||
				visual.ContactShadowStrength > 1 ||
				!double.IsFinite(visual.GtaoRadiusVoxels) ||
				visual.GtaoRadiusVoxels < 0.25 || visual.GtaoRadiusVoxels > 32 ||
				!double.IsFinite(visual.GtaoIntensity) ||
				visual.GtaoIntensity < 0 || visual.GtaoIntensity > 4 ||
				visual.GtaoQuality < 1 || visual.GtaoQuality > 3 ||
				!double.IsFinite(visual.GtaoDirectOcclusionStrength) ||
				visual.GtaoDirectOcclusionStrength < 0 ||
				visual.GtaoDirectOcclusionStrength > 0.35 ||
				!double.IsFinite(visual.PathUpsampleEdgeSharpness) ||
				visual.PathUpsampleEdgeSharpness < 0 ||
				visual.PathUpsampleEdgeSharpness > 0.5 ||
				!double.IsFinite(visual.BloomThreshold) ||
				visual.BloomThreshold < 0 || visual.BloomThreshold > 64 ||
				!double.IsFinite(visual.BloomSoftKnee) ||
				visual.BloomSoftKnee < 0 || visual.BloomSoftKnee > 1 ||
				!double.IsFinite(visual.BloomIntensity) ||
				visual.BloomIntensity < 0 || visual.BloomIntensity > 4 ||
				!double.IsFinite(visual.BloomSpread) ||
				visual.BloomSpread < 0.25 || visual.BloomSpread > 4 ||
				!double.IsFinite(visual.GradingContrast) ||
				visual.GradingContrast < 0.25 || visual.GradingContrast > 4 ||
				!double.IsFinite(visual.GradingSaturation) ||
				visual.GradingSaturation < 0 || visual.GradingSaturation > 4 ||
				!double.IsFinite(visual.GradingTemperature) ||
				visual.GradingTemperature < -1 || visual.GradingTemperature > 1 ||
				!double.IsFinite(visual.HighlightSaturation) ||
				visual.HighlightSaturation < 0 || visual.HighlightSaturation > 2 ||
				!double.IsFinite(visual.ReflectionTint) ||
				visual.ReflectionTint < 0 || visual.ReflectionTint > 1 ||
				!double.IsFinite(visual.AtmosphericShadowStrength) ||
				visual.AtmosphericShadowStrength < 0 ||
				visual.AtmosphericShadowStrength > 0.25 ||
				!double.IsFinite(visual.AtmosphericShadowScaleVoxels) ||
				visual.AtmosphericShadowScaleVoxels < 8 ||
				visual.AtmosphericShadowScaleVoxels > 2048 ||
				!double.IsFinite(visual.AtmosphericShadowSpeedVoxelsPerSecond) ||
				visual.AtmosphericShadowSpeedVoxelsPerSecond < 0 ||
				visual.AtmosphericShadowSpeedVoxelsPerSecond > 64 ||
				!double.IsFinite(visual.AtmosphericShadowDirectionDegrees) ||
				visual.AtmosphericShadowDirectionDegrees < -180 ||
				visual.AtmosphericShadowDirectionDegrees > 180 ||
				!double.IsFinite(visual.AtmosphericShadowCoverage) ||
				visual.AtmosphericShadowCoverage < 0 ||
				visual.AtmosphericShadowCoverage > 1 ||
				!double.IsFinite(visual.AtmosphericShadowSoftness) ||
				visual.AtmosphericShadowSoftness < 0 ||
				visual.AtmosphericShadowSoftness > 1 ||
				!double.IsFinite(visual.EmissionFlickerStrength) ||
				visual.EmissionFlickerStrength < 0 ||
				visual.EmissionFlickerStrength > 0.25 ||
				!double.IsFinite(visual.EmissionFlickerSpeedHz) ||
				visual.EmissionFlickerSpeedHz < 0 ||
				visual.EmissionFlickerSpeedHz > 16 ||
				!double.IsFinite(visual.FresnelStrength) ||
				visual.FresnelStrength < 0 || visual.FresnelStrength > 4 ||
				!double.IsFinite(visual.FresnelPower) ||
				visual.FresnelPower < 0.25 || visual.FresnelPower > 16 ||
				!double.IsFinite(visual.AerialPerspectiveStrength) ||
				visual.AerialPerspectiveStrength < 0 ||
				visual.AerialPerspectiveStrength > 0.25 ||
				!double.IsFinite(visual.AerialPerspectiveStartDepthRatio) ||
				visual.AerialPerspectiveStartDepthRatio < 0 ||
				visual.AerialPerspectiveStartDepthRatio > 0.95 ||
				!double.IsFinite(visual.AerialPerspectiveEndDepthRatio) ||
				visual.AerialPerspectiveEndDepthRatio <
					visual.AerialPerspectiveStartDepthRatio + 0.05 ||
				visual.AerialPerspectiveEndDepthRatio > 1 ||
				!double.IsFinite(visual.VolumetricScatteringStrength) ||
				visual.VolumetricScatteringStrength < 0 ||
				visual.VolumetricScatteringStrength > 2 ||
				!double.IsFinite(visual.VolumetricDensity) ||
				visual.VolumetricDensity < 0 || visual.VolumetricDensity > 1 ||
				!double.IsFinite(visual.VolumetricAnisotropy) ||
				visual.VolumetricAnisotropy < 0 ||
				visual.VolumetricAnisotropy > 0.9 ||
				!double.IsFinite(visual.VolumetricMaxDistanceVoxels) ||
				visual.VolumetricMaxDistanceVoxels < 16 ||
				visual.VolumetricMaxDistanceVoxels > 2048 ||
				!double.IsFinite(visual.VolumetricNoiseStrength) ||
				visual.VolumetricNoiseStrength < 0 ||
				visual.VolumetricNoiseStrength > 1 ||
				!double.IsFinite(visual.VolumetricNoiseScaleVoxels) ||
				visual.VolumetricNoiseScaleVoxels < 8 ||
				visual.VolumetricNoiseScaleVoxels > 1024 ||
				!double.IsFinite(visual.VolumetricNoiseSpeedVoxelsPerSecond) ||
				visual.VolumetricNoiseSpeedVoxelsPerSecond < 0 ||
				visual.VolumetricNoiseSpeedVoxelsPerSecond > 16) {
				return $"{profilePath}: rendering.visualEffects has invalid colors, tone mapper, environment, bevel, shadow, GTAO, bloom, grading, atmosphere, emission-motion, Fresnel, aerial-perspective, or volumetric-lighting values.";
			}
			return "";
		}

		private static bool IsHex(string? value, int expectedLength)
		{
			return value != null && value.Length == expectedLength &&
				value.All(character =>
					(character >= '0' && character <= '9') ||
					(character >= 'a' && character <= 'f') ||
					(character >= 'A' && character <= 'F')
				);
		}
	}
}
