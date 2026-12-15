using SkiaSharp;
using System;
using System.IO;

namespace Mesen.Voxel
{
	public sealed class VoxelMaterialMap
	{
		public int Width { get; init; }
		public int Height { get; init; }
		public UInt32[] PackedValues { get; init; } = Array.Empty<UInt32>();
	}

	public sealed class VoxelMaterialMapLoadResult
	{
		public VoxelMaterialMap? MaterialMap { get; init; }
		public string Error { get; init; } = "";
		public bool Success => Error.Length == 0;
	}

	public static class VoxelMaterialMapLoader
	{
		public static VoxelMaterialMapLoadResult Load(
			string profilePath,
			VoxelMaterialConfig config,
			int expectedWidth,
			int expectedHeight
		)
		{
			if(expectedWidth <= 0 || expectedHeight <= 0) {
				return Error("Material map dimensions must be positive.");
			}
			if(config == null || !double.IsFinite(config.Roughness) || config.Roughness < 0 || config.Roughness > 1) {
				return Error("Material roughness must be finite and between 0 and 1.");
			}

			byte[] reflection = new byte[expectedWidth * expectedHeight];
			byte[] emission = new byte[reflection.Length];
			Array.Fill(reflection, config.Reflection);
			Array.Fill(emission, config.Emission);
			string error = LoadChannel(profilePath, config.ReflectionMap, "reflectionMap", expectedWidth, expectedHeight, reflection);
			if(error.Length > 0) {
				return Error(error);
			}
			error = LoadChannel(profilePath, config.EmissionMap, "emissionMap", expectedWidth, expectedHeight, emission);
			if(error.Length > 0) {
				return Error(error);
			}

			byte roughness = (byte)Math.Round(config.Roughness * 255.0);
			UInt32[] packed = new UInt32[reflection.Length];
			for(int index = 0; index < packed.Length; index++) {
				packed[index] = reflection[index] | ((UInt32)emission[index] << 8) | ((UInt32)roughness << 16);
			}
			return new VoxelMaterialMapLoadResult {
				MaterialMap = new VoxelMaterialMap {
					Width = expectedWidth,
					Height = expectedHeight,
					PackedValues = packed
				}
			};
		}

		public static string ValidateProfile(VoxelProfile profile, string profilePath)
		{
			foreach(VoxelRule rule in profile.Rules) {
				if(string.IsNullOrWhiteSpace(rule.Material.ReflectionMap) &&
					string.IsNullOrWhiteSpace(rule.Material.EmissionMap)) {
					continue;
				}
				VoxelMaterialMapLoadResult result = Load(
					profilePath,
					rule.Material,
					rule.Match.Width!.Value,
					rule.Match.Height!.Value
				);
				if(!result.Success) {
					return $"Rule '{rule.Id}': {result.Error}";
				}
			}
			foreach(VoxelBackgroundTileDefinition tile in profile.BackgroundTiles) {
				VoxelMaterialMapLoadResult result = Load(profilePath, tile.Properties.Material, 8, 8);
				if(!result.Success) {
					return $"Background tile '{tile.Id}': {result.Error}";
				}
			}
			return "";
		}

		private static string LoadChannel(
			string profilePath,
			string configuredPath,
			string channelName,
			int expectedWidth,
			int expectedHeight,
			byte[] output
		)
		{
			if(string.IsNullOrWhiteSpace(configuredPath)) {
				return "";
			}
			if(Path.IsPathRooted(configuredPath) ||
				!string.Equals(Path.GetExtension(configuredPath), ".png", StringComparison.OrdinalIgnoreCase)) {
				return $"{channelName} must be a relative PNG path.";
			}

			string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(profilePath))!;
			string fullPath = Path.GetFullPath(Path.Combine(profileDirectory, configuredPath));
			string prefix = profileDirectory.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar) +
				Path.DirectorySeparatorChar;
			StringComparison comparison = OperatingSystem.IsWindows()
				? StringComparison.OrdinalIgnoreCase
				: StringComparison.Ordinal;
			if(!fullPath.StartsWith(prefix, comparison)) {
				return $"{channelName} escapes the ROM profile directory.";
			}
			if(!File.Exists(fullPath)) {
				return $"{channelName} file not found: {configuredPath}";
			}

			try {
				using SKBitmap bitmap = SKBitmap.Decode(fullPath);
				if(bitmap == null) {
					return $"Unable to decode {channelName}: {configuredPath}";
				}
				if(bitmap.Width != expectedWidth || bitmap.Height != expectedHeight) {
					return $"{channelName} dimensions are {bitmap.Width}x{bitmap.Height}; expected {expectedWidth}x{expectedHeight}.";
				}
				for(int y = 0; y < bitmap.Height; y++) {
					for(int x = 0; x < bitmap.Width; x++) {
						SKColor color = bitmap.GetPixel(x, y);
						if(color.Alpha != 255 || color.Red != color.Green || color.Red != color.Blue) {
							return $"{channelName} must contain only opaque grayscale pixels.";
						}
						output[y * bitmap.Width + x] = color.Red;
					}
				}
				return "";
			} catch(Exception ex) {
				return $"Unable to load {channelName} '{configuredPath}': {ex.Message}";
			}
		}

		private static VoxelMaterialMapLoadResult Error(string message)
		{
			return new VoxelMaterialMapLoadResult { Error = message };
		}
	}
}
