using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Mesen.Voxel
{
	public sealed class VoxelElementProfileOverlayResult
	{
		public int ObjRulesAdded { get; init; }
		public int ScenesAdded { get; init; }
		public string Error { get; init; } = "";
		public bool Success => Error.Length == 0;
	}

	public static class VoxelElementProfileOverlay
	{
		private const string ObjPrefix = "xxh64-v1:";
		private const string BgTilePrefix = "xxh64-bg-v1:";

		public static VoxelElementProfileOverlayResult Apply(VoxelProfile profile, string profilePath)
		{
			string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(profilePath))
				?? throw new ArgumentException("The profile path does not have a parent directory.", nameof(profilePath));
			string elementsRoot = Path.Combine(profileDirectory, "elements");
			if(!Directory.Exists(elementsRoot)) {
				return new VoxelElementProfileOverlayResult();
			}

			HashSet<string> ruleIds = profile.Rules.Select(rule => rule.Id).ToHashSet(StringComparer.OrdinalIgnoreCase);
			HashSet<string> claimedObjFrames = profile.Rules
				.Select(rule => GetObjFrameKey(rule.Match.IndexedPixelHash, rule.Match.Width, rule.Match.Height))
				.Where(key => key != null)
				.Select(key => key!)
				.ToHashSet(StringComparer.OrdinalIgnoreCase);
			int objRulesAdded = 0;
			foreach(string manifestPath in Directory.EnumerateFiles(elementsRoot, "element.json", SearchOption.AllDirectories)
				.OrderBy(path => path, StringComparer.OrdinalIgnoreCase)) {
				VoxelElementMetadata? metadata;
				try {
					metadata = JsonSerializer.Deserialize(
						File.ReadAllText(manifestPath),
						VoxelJsonSerializerContext.Default.VoxelElementMetadata
					);
				} catch(Exception ex) {
					return Error(manifestPath, $"unable to read element manifest: {ex.Message}");
				}
				if(metadata == null) {
					return Error(manifestPath, "empty element manifest.");
				}
				if(metadata.SchemaVersion != 1 && metadata.SchemaVersion != 2 &&
					metadata.SchemaVersion != VoxelElementMetadataSchema.CurrentVersion) {
					return Error(manifestPath, $"unsupported element schema version {metadata.SchemaVersion}.");
				}
				// Complete-screen scene assets were used by an older authoring
				// model. Preserve them on disk, but never validate or apply them:
				// BG identity is now exclusively the canonical 8x8 tile hash.
				if(string.Equals(metadata.Kind, "ResolvedBackgroundScene", StringComparison.Ordinal)) {
					continue;
				}
				if(string.Equals(metadata.Kind, "HardwareSprite", StringComparison.Ordinal)) {
					if(metadata.SchemaVersion != 1 || string.IsNullOrWhiteSpace(metadata.Bumpmap)) {
						// OBJ keeps the strict authored-PNG contract. A manifest can
						// exist before its exact-frame color packet becomes available.
						continue;
					}
					if(!TryGetProfileRelativeElementPng(
						profileDirectory, manifestPath, metadata.Bumpmap, "bumpmap",
						out string relativeBumpMap, out string pathError
					) || !TryGetOptionalProfileRelativeElementPng(
						profileDirectory, manifestPath, metadata.ReflectionMap, "reflectionMap",
						out string relativeReflectionMap, out pathError
					) || !TryGetOptionalProfileRelativeElementPng(
						profileDirectory, manifestPath, metadata.EmissionMap, "emissionMap",
						out string relativeEmissionMap, out pathError
					)) {
						return Error(manifestPath, pathError);
					}
					if(!double.IsFinite(metadata.Roughness) || metadata.Roughness < 0 || metadata.Roughness > 1) {
						return Error(manifestPath, "roughness must be finite and between 0 and 1.");
					}
					if(metadata.Width <= 0 || metadata.Height <= 0 || !IsHash(metadata.IndexedPixelHash, ObjPrefix)) {
						return Error(manifestPath, "HardwareSprite requires a valid indexedPixelHash and positive dimensions.");
					}
					string frameKey = GetObjFrameKey(metadata.IndexedPixelHash!, metadata.Width, metadata.Height)!;
					if(!claimedObjFrames.Add(frameKey)) {
						continue;
					}
					string hashSuffix = metadata.IndexedPixelHash![ObjPrefix.Length..];
					string id = $"auto.obj.{hashSuffix}.{metadata.Width}x{metadata.Height}";
					if(!ruleIds.Add(id)) {
						return Error(manifestPath, $"generated rule id '{id}' conflicts with an authored rule.");
					}
					profile.Rules.Add(new VoxelRule() {
						Id = id,
						Match = new VoxelRuleSelector() {
							IndexedPixelHash = metadata.IndexedPixelHash,
							Width = metadata.Width,
							Height = metadata.Height
						},
						Voxel = new VoxelBumpMapConfig() {
							Bumpmap = relativeBumpMap,
							MinDepth = profile.Defaults.MinDepth,
							MaxDepth = profile.Defaults.MaxDepth,
							DepthAnchor = "back",
							Offset = new[] { 0.0, 0.0, 0.0 }
						},
						Material = new VoxelMaterialConfig() {
							ReflectionMap = relativeReflectionMap,
							EmissionMap = relativeEmissionMap,
							Roughness = metadata.Roughness
						},
						Offset = new[] { 0.0, 0.0, 0.0 },
						IsGeneratedElement = true,
						ElementManifestPath = manifestPath
					});
					objRulesAdded++;
				} else if(string.Equals(metadata.Kind, "BackgroundTile", StringComparison.Ordinal)) {
					if(metadata.Width != 8 || metadata.Height != 8 || !IsHash(metadata.BackgroundTileHash, BgTilePrefix)) {
						return Error(manifestPath, "BackgroundTile requires a valid backgroundTileHash and 8x8 dimensions.");
					}
					VoxelTilePropertyOverrides? overrides;
					try {
						overrides = VoxelElementMetadataSchema.GetTileOverrides(metadata);
					} catch(Exception ex) {
						return Error(manifestPath, ex.Message);
					}
					if(!TryGetTileProfileRelativeElementPng(
						profileDirectory, manifestPath, overrides?.Bumpmap, "properties.bumpmap",
						out string relativeBumpMap, out string pathError
					) || !TryGetTileProfileRelativeElementPng(
						profileDirectory, manifestPath, overrides?.ReflectionMap, "properties.reflectionMap",
						out string relativeReflectionMap, out pathError
					) || !TryGetTileProfileRelativeElementPng(
						profileDirectory, manifestPath, overrides?.EmissionMap, "properties.emissionMap",
						out string relativeEmissionMap, out pathError
					)) {
						return Error(manifestPath, pathError);
					}
					VoxelResolvedTileProperties properties = VoxelTilePropertyResolver.Resolve(
						profile.TileDefaults,
						overrides,
						relativeBumpMap,
						relativeEmissionMap,
						relativeReflectionMap,
						profile.Defaults
					);
					if(properties.Model3d != null && !TryValidateModelSlice(
						profileDirectory,
						properties.Model3d,
						out string modelError
					)) {
						return Error(manifestPath, modelError);
					}
					VoxelTileTransform transform = properties.Transform;
					if(!double.IsFinite(transform.Rotation) ||
						transform.Rotation < 0 || transform.Rotation > 1) {
						return Error(
							manifestPath,
							"properties.rotation must be finite and between 0 and 1."
						);
					}
					if(transform.Pivot == null || transform.Pivot.Length != 2 ||
						transform.Pivot.Any(value => !double.IsFinite(value))) {
						return Error(
							manifestPath,
							"properties.pivot must contain two finite coordinates relative to the 8x8 tile."
						);
					}
					if(!double.IsFinite(transform.Displace) ||
						transform.Displace < -64.0 || transform.Displace > 64.0) {
						return Error(
							manifestPath,
							"properties.displace must be finite and between -64 and 64."
						);
					}
					if(!double.IsFinite(transform.Weight) ||
						transform.Weight < 0.0 || transform.Weight > 64.0 ||
						!double.IsFinite(transform.DepthMultiplier) ||
						transform.DepthMultiplier < 0.01 || transform.DepthMultiplier > 64.0 ||
						!double.IsFinite(properties.Material.Roughness) ||
						properties.Material.Roughness < 0 || properties.Material.Roughness > 1 ||
						!double.IsFinite(properties.Voxel.MinDepth) || !double.IsFinite(properties.Voxel.MaxDepth) ||
						properties.Voxel.MinDepth <= 0 || properties.Voxel.MaxDepth < properties.Voxel.MinDepth ||
						properties.Voxel.DepthAnchor != "back" || properties.Voxel.Offset.Length != 3 ||
						properties.Voxel.Offset.Any(value => !double.IsFinite(value)) || properties.Voxel.Offset[2] != 0 ||
						properties.Density < 1 || properties.Density > 4 ||
						!double.IsFinite(properties.Randomness) || properties.Randomness < 0 || properties.Randomness > 64) {
						return Error(
							manifestPath,
							"properties contains an invalid depth, depth multiplier, material, offset, or weight value."
						);
					}
					profile.BackgroundTiles.Add(new VoxelBackgroundTileDefinition() {
						Id = $"auto.bg.{metadata.BackgroundTileHash![BgTilePrefix.Length..]}",
						Signature = metadata.BackgroundTileHash,
						Properties = properties,
						ElementManifestPath = manifestPath,
						IsGeneratedElement = true,
						IsIncompleteGeneratedElement = overrides == null
					});
				} else {
					return Error(manifestPath, $"unsupported element kind '{metadata.Kind}'.");
				}
			}

			return new VoxelElementProfileOverlayResult() {
				ObjRulesAdded = objRulesAdded,
				ScenesAdded = 0
			};
		}

		private static bool TryGetOptionalProfileRelativeElementPng(
			string profileDirectory,
			string manifestPath,
			string? configuredPath,
			string assetName,
			out string relativePath,
			out string error
		)
		{
			if(string.IsNullOrWhiteSpace(configuredPath)) {
				relativePath = "";
				error = "";
				return true;
			}
			return TryGetProfileRelativeElementPng(
				profileDirectory,
				manifestPath,
				configuredPath,
				assetName,
				out relativePath,
				out error
			);
		}

		private static bool TryGetTileProfileRelativeElementPng(
			string profileDirectory,
			string manifestPath,
			string? configuredPath,
			string assetName,
			out string relativePath,
			out string error
		)
		{
			if(string.IsNullOrWhiteSpace(configuredPath)) {
				relativePath = "";
				error = "";
				return true;
			}
			if(!TryResolveElementPngPath(
				profileDirectory, manifestPath, configuredPath, assetName,
				out string fullPath, out relativePath, out error
			)) {
				return false;
			}
			// 8x8 property files are optional overrides. A missing configured
			// file deliberately falls back to profile.tileDefaults.
			if(!File.Exists(fullPath)) {
				relativePath = "";
			}
			return true;
		}

		private static bool TryGetProfileRelativeElementPng(
			string profileDirectory,
			string manifestPath,
			string configuredPath,
			string assetName,
			out string relativePath,
			out string error
		)
		{
			if(!TryResolveElementPngPath(
				profileDirectory, manifestPath, configuredPath, assetName,
				out string fullPath, out relativePath, out error
			)) {
				return false;
			}
			if(!File.Exists(fullPath)) {
				error = $"{assetName} file not found: {configuredPath}";
				return false;
			}
			return true;
		}

		private static bool TryResolveElementPngPath(
			string profileDirectory,
			string manifestPath,
			string configuredPath,
			string assetName,
			out string fullPath,
			out string relativePath,
			out string error
		)
		{
			fullPath = "";
			relativePath = "";
			error = "";
			if(Path.IsPathRooted(configuredPath) ||
				!string.Equals(Path.GetExtension(configuredPath), ".png", StringComparison.OrdinalIgnoreCase)) {
				error = $"{assetName} must be a relative PNG path.";
				return false;
			}

			string elementDirectory = Path.GetDirectoryName(Path.GetFullPath(manifestPath))!;
			string elementPrefix = WithTrailingSeparator(elementDirectory);
			fullPath = Path.GetFullPath(Path.Combine(elementDirectory, configuredPath));
			StringComparison comparison = OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;
			if(!fullPath.StartsWith(elementPrefix, comparison)) {
				error = $"{assetName} escapes its element directory.";
				return false;
			}
			if(!fullPath.StartsWith(WithTrailingSeparator(profileDirectory), comparison)) {
				error = $"{assetName} escapes the ROM profile directory.";
				return false;
			}
			relativePath = Path.GetRelativePath(profileDirectory, fullPath).Replace('\\', '/');
			return true;
		}

		private static string WithTrailingSeparator(string path)
		{
			return path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar) + Path.DirectorySeparatorChar;
		}

		private static bool TryValidateModelSlice(
			string profileDirectory,
			VoxelModelSliceReference model,
			out string error
		)
		{
			error = "";
			if(Path.IsPathRooted(model.Asset) ||
				!string.Equals(Path.GetExtension(model.Asset), ".glb", StringComparison.OrdinalIgnoreCase)) {
				error = "properties.model3d.asset must be a profile-relative GLB path.";
				return false;
			}
			string profilePrefix = WithTrailingSeparator(Path.GetFullPath(profileDirectory));
			string fullPath = Path.GetFullPath(Path.Combine(profileDirectory, model.Asset));
			StringComparison comparison = OperatingSystem.IsWindows()
				? StringComparison.OrdinalIgnoreCase
				: StringComparison.Ordinal;
			if(!fullPath.StartsWith(profilePrefix, comparison) || !File.Exists(fullPath)) {
				error = $"properties.model3d.asset is missing or escapes the ROM profile: {model.Asset}";
				return false;
			}
			bool finite2(double[]? values) => values != null && values.Length == 2 && values.All(double.IsFinite);
			bool finite3(double[]? values) => values != null && values.Length == 3 && values.All(double.IsFinite);
			if(!IsHex(model.Sha256, 64) || !finite2(model.ClipOffset) ||
				!finite3(model.Translation) || !finite3(model.RotationDegrees) ||
				!double.IsFinite(model.Scale) || model.Scale < 0.0001 || model.Scale > 4096.0) {
				error = "properties.model3d requires a SHA-256 hash, finite clipOffset/translation/rotationDegrees, and scale in [0.0001,4096].";
				return false;
			}
			return true;
		}

		private static string? GetObjFrameKey(string? hash, int? width, int? height)
		{
			return IsHash(hash, ObjPrefix) && width > 0 && height > 0
				? $"{hash}:{width}x{height}"
				: null;
		}

		private static bool IsHash(string? value, string prefix)
		{
			return value != null && value.StartsWith(prefix, StringComparison.OrdinalIgnoreCase) &&
				value.Length == prefix.Length + 16 &&
				UInt64.TryParse(value.AsSpan(prefix.Length), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out _);
		}

		private static bool IsHex(string? value, int length)
		{
			return value != null && value.Length == length && value.All(character =>
				character is >= '0' and <= '9' or >= 'a' and <= 'f' or >= 'A' and <= 'F'
			);
		}

		private static VoxelElementProfileOverlayResult Error(string manifestPath, string message)
		{
			return new VoxelElementProfileOverlayResult() { Error = $"{manifestPath}: {message}" };
		}
	}
}
