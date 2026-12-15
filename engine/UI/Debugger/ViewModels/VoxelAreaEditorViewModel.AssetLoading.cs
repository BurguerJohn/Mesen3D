using Mesen.Voxel;
using SkiaSharp;
using System;
using System.IO;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		private void ReloadProfileForSelection()
		{
			if(_profile == null || _profilePath.Length == 0) {
				throw new InvalidOperationException(
					"No active voxel profile is available."
				);
			}
			string expectedPath =
				Path.GetFullPath(_profilePath);
			VoxelProfileLoadResult result =
				VoxelProfileLoader.LoadForRomSha1(
					VoxelProfileLoader.
						GetDefaultProfilesRoot(),
					_profile.Rom.Sha1
				);
			if(!result.Success || result.Profile == null) {
				throw new InvalidDataException(
					result.Error
				);
			}
			if(!string.Equals(
				Path.GetFullPath(result.ProfilePath),
				expectedPath,
				OperatingSystem.IsWindows()
					? StringComparison.OrdinalIgnoreCase
					: StringComparison.Ordinal
			)) {
				throw new InvalidDataException(
					"The selected ROM resolved to a different voxel profile after creating tile properties."
				);
			}
			_profile = result.Profile;
			_profilePath = result.ProfilePath;
		}

		private VoxelAreaTileAsset LoadAsset(
			UInt64 signature
		)
		{
			string profileDirectory =
				Path.GetDirectoryName(
					Path.GetFullPath(_profilePath)
				)!;
			string tileDirectory = GetTileDirectory(
				profileDirectory,
				signature
			);
			string signatureText = $"xxh64-bg-v1:{signature:x16}";
			VoxelBackgroundTileDefinition tile = _profile?.BackgroundTiles.FirstOrDefault(
				item => string.Equals(item.Signature, signatureText, StringComparison.OrdinalIgnoreCase)
			) ?? throw new InvalidDataException($"No resolved 8x8 properties exist for {signatureText}.");
			VoxelResolvedTileProperties properties = tile.Properties;
			string bumpPath = GetResolvedMapPath(
				profileDirectory, tileDirectory, properties.Voxel.Bumpmap, "bumpmap.png"
			);
			string emissionPath = GetResolvedMapPath(
				profileDirectory, tileDirectory, properties.Material.EmissionMap, "emission.png"
			);
			string reflectionPath = GetResolvedMapPath(
				profileDirectory, tileDirectory, properties.Material.ReflectionMap, "reflection.png"
			);
			string manifestPath = Path.Combine(
				tileDirectory,
				"element.json"
			);
			VoxelTileTransform transform = properties.Transform;
			bool hasPivot = transform.HasPivot && transform.Pivot.Length == 2;
			VoxelAreaTileAsset asset = new() {
				Signature = signature,
				ManifestPath = manifestPath,
				BumpPath = bumpPath,
				EmissionPath = emissionPath,
				ReflectionPath = reflectionPath,
				MinDepth = properties.Voxel.MinDepth,
				MaxDepth = properties.Voxel.MaxDepth,
				Roughness = GetTileRoughness(signature),
				HasPivot = hasPivot,
				SavedHasPivot = hasPivot,
				PivotX =
					hasPivot ? transform.Pivot[0] : 0.0,
				PivotY =
					hasPivot ? transform.Pivot[1] : 0.0,
				SavedPivotX =
					hasPivot ? transform.Pivot[0] : 0.0,
				SavedPivotY =
					hasPivot ? transform.Pivot[1] : 0.0,
				PivotRotation =
					hasPivot
						? Math.Clamp(
							transform.Rotation,
							0.0,
							1.0
						)
						: 0.0,
				SavedPivotRotation =
					hasPivot
						? Math.Clamp(
							transform.Rotation,
							0.0,
							1.0
						)
						: 0.0,
				Displace = transform.Displace,
				SavedDisplace = transform.Displace,
				Weight = transform.Weight,
				SavedWeight = transform.Weight,
				DepthMultiplier = transform.DepthMultiplier,
				SavedDepthMultiplier = transform.DepthMultiplier,
				SoftEdges = transform.SoftEdges,
				SavedSoftEdges = transform.SoftEdges,
				Density = properties.Density,
				SavedDensity = properties.Density,
				Randomness = properties.Randomness,
				SavedRandomness = properties.Randomness,
				Model3d = CloneModelReference(properties.Model3d),
				SavedModel3d = CloneModelReference(properties.Model3d)
			};
			LoadGrayscaleMap(
				bumpPath,
				asset.Grayscale,
				asset.SavedGrayscale,
				properties.Bump
			);
			LoadGrayscaleMap(
				emissionPath,
				asset.Emission,
				asset.SavedEmission,
				properties.Material.Emission
			);
			LoadGrayscaleMap(
				reflectionPath,
				asset.Reflection,
				asset.SavedReflection,
				properties.Material.Reflection
			);
			return asset;
		}

		private byte GetTileRoughness(
			UInt64 signature
		)
		{
			string signatureText =
				$"xxh64-bg-v1:{signature:x16}";
			double roughness =
				_profile?.
					BackgroundTiles.
					FirstOrDefault(tile =>
						string.Equals(
							tile.Signature,
							signatureText,
							StringComparison.
								OrdinalIgnoreCase
						)
					)?.
					Properties.Material.
					Roughness ??
				0.75;
			return (byte)Math.Clamp(
				(int)Math.Round(
					roughness * 255.0,
					MidpointRounding.AwayFromZero
				),
				0,
				255
			);
		}

		private static void LoadGrayscaleMap(
			string path,
			byte[] values,
			byte[] savedValues,
			byte fallback
		)
		{
			if(!File.Exists(path)) {
				Array.Fill(values, fallback);
				Array.Fill(savedValues, fallback);
				return;
			}
			using SKBitmap bitmap =
				SKBitmap.Decode(path) ??
				throw new InvalidDataException(
					$"Unable to decode {path}."
				);
			if(bitmap.Width != 8 ||
				bitmap.Height != 8) {
				throw new InvalidDataException(
					$"{path} is not 8x8."
				);
			}
			for(int index = 0; index < 64; index++) {
				SKColor color = bitmap.GetPixel(
					index & 7,
					index >> 3
				);
				if(color.Alpha != Byte.MaxValue ||
					color.Red != color.Green ||
					color.Red != color.Blue) {
					throw new InvalidDataException(
						$"{path} is not opaque grayscale."
					);
				}
				values[index] = color.Red;
				savedValues[index] = color.Red;
			}
		}

		private static string GetResolvedMapPath(
			string profileDirectory,
			string tileDirectory,
			string configuredPath,
			string defaultName
		)
		{
			return string.IsNullOrWhiteSpace(configuredPath)
				? Path.Combine(tileDirectory, defaultName)
				: Path.GetFullPath(Path.Combine(profileDirectory, configuredPath));
		}

		private static string GetTileDirectory(
			string profileDirectory,
			UInt64 signature
		)
		{
			return Path.Combine(
				profileDirectory,
				"elements",
				$"bg-{signature:x16}-8x8"
			);
		}

	}
}
