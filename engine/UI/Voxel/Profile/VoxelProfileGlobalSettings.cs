using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Mesen.Voxel
{
	public static class VoxelProfileGlobalSettings
	{
		public static VoxelProfile CreateAuthoredProfile(
			VoxelProfile source,
			VoxelCameraDefinition camera,
			VoxelLightingDefinition lighting,
			VoxelBumpMapConfig? defaults = null,
			VoxelTileDefaults? tileDefaults = null,
			VoxelRenderingDefinition? rendering = null,
			VoxelLayerOffsetsDefinition? layerOffsets = null,
			string? runtimeMode = null
		)
		{
			ArgumentNullException.ThrowIfNull(source);
			ArgumentNullException.ThrowIfNull(camera);
			ArgumentNullException.ThrowIfNull(lighting);
			VoxelBumpMapConfig effectiveDefaults =
				defaults ?? source.Defaults;
			VoxelTileDefaults effectiveTileDefaults =
				CloneTileDefaultsWithGlobalDepth(
					tileDefaults ?? source.TileDefaults,
					effectiveDefaults
				);

			return new VoxelProfile {
				SchemaVersion = source.SchemaVersion,
				RuntimeMode = runtimeMode ?? source.RuntimeMode,
				Rom = source.Rom,
				Scope = source.Scope,
				Defaults = effectiveDefaults,
				TileDefaults = effectiveTileDefaults,
				Camera = camera,
				Lighting = lighting,
				LayerOffsets = layerOffsets ?? source.LayerOffsets,
				Rendering = rendering ?? source.Rendering,
				Scenes = new List<VoxelSceneDefinition>(),
				Rules = source.Rules
					.Where(rule => !rule.IsGeneratedElement)
					.ToList()
			};
		}

		private static VoxelTileDefaults
			CloneTileDefaultsWithGlobalDepth(
				VoxelTileDefaults source,
				VoxelBumpMapConfig globalDefaults
			)
		{
			return new VoxelTileDefaults {
				Bump = source.Bump,
				Emission = source.Emission,
				Reflection = source.Reflection,
				Roughness = source.Roughness,
				MinDepth = globalDefaults.MinDepth,
				MaxDepth = globalDefaults.MaxDepth,
				DepthAnchor = source.DepthAnchor,
				Offset = source.Offset.ToArray(),
				HasPivot = source.HasPivot,
				Pivot = source.Pivot.ToArray(),
				Rotation = source.Rotation,
				Displace = source.Displace,
				Weight = source.Weight,
				DepthMultiplier = source.DepthMultiplier,
				Density = source.Density,
				Randomness = source.Randomness,
				CurvedVoxels = source.CurvedVoxels,
				SoftEdges = source.SoftEdges
			};
		}

		public static string Save(
			string profilePath,
			VoxelProfile source,
			VoxelCameraDefinition camera,
			VoxelLightingDefinition lighting,
			VoxelBumpMapConfig? defaults = null,
			VoxelTileDefaults? tileDefaults = null,
			VoxelRenderingDefinition? rendering = null,
			VoxelLayerOffsetsDefinition? layerOffsets = null,
			string? runtimeMode = null
		)
		{
			try {
				string fullPath = Path.GetFullPath(profilePath);
				VoxelProfile authored = CreateAuthoredProfile(
					source,
					camera,
					lighting,
					defaults,
					tileDefaults,
					rendering,
					layerOffsets,
					runtimeMode
				);
				string validationError = VoxelProfileLoader.Validate(
					authored,
					fullPath
				);
				if(validationError.Length > 0) {
					return validationError;
				}

				string? directory = Path.GetDirectoryName(fullPath);
				if(String.IsNullOrWhiteSpace(directory)) {
					return "The profile path does not have a parent directory.";
				}
				Directory.CreateDirectory(directory);
				string temporaryPath = fullPath + "." +
					Guid.NewGuid().ToString("N") + ".tmp";
				try {
					string json = JsonSerializer.Serialize(
						authored,
						VoxelJsonSerializerContext.Default.VoxelProfile
					);
					File.WriteAllText(
						temporaryPath,
						json + Environment.NewLine
					);
					File.Move(temporaryPath, fullPath, true);
				} finally {
					if(File.Exists(temporaryPath)) {
						File.Delete(temporaryPath);
					}
				}
				return "";
			} catch(Exception ex) {
				return $"Unable to save profile settings: {ex.Message}";
			}
		}
	}
}
