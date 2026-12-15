using SkiaSharp;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace Mesen.Voxel
{
	public sealed class VoxelBumpMap
	{
		public int Width { get; init; }
		public int Height { get; init; }
		public byte[] Grayscale { get; init; } = Array.Empty<byte>();
		public float[] Depths { get; init; } = Array.Empty<float>();
		public string SourcePath { get; init; } = "";
		public string RevisionSha256 { get; init; } = "";
	}

	public sealed class VoxelBumpMapLoadResult
	{
		public VoxelBumpMap? BumpMap { get; init; }
		public string Error { get; init; } = "";
		public bool Success => BumpMap != null && Error.Length == 0;
	}

	public static class VoxelBumpMapWriter
	{
		public static void WriteUniform(string outputPath, int width, int height, byte grayscale)
		{
			Write(outputPath, width, height, (_, _) => grayscale);
		}

		public static void Write(string outputPath, int width, int height, Func<int, int, byte> sample)
		{
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(nameof(width), "Bump-map dimensions must be positive.");
			}
			ArgumentNullException.ThrowIfNull(sample);
			if(!string.Equals(Path.GetExtension(outputPath), ".png", StringComparison.OrdinalIgnoreCase)) {
				throw new ArgumentException("The output path must use the .png extension.", nameof(outputPath));
			}

			string fullPath = Path.GetFullPath(outputPath);
			string? directory = Path.GetDirectoryName(fullPath);
			if(directory == null) {
				throw new ArgumentException("The output path does not have a parent directory.", nameof(outputPath));
			}
			Directory.CreateDirectory(directory);

			using SKBitmap bitmap = new SKBitmap(width, height, SKColorType.Rgba8888, SKAlphaType.Opaque);
			for(int y = 0; y < height; y++) {
				for(int x = 0; x < width; x++) {
					byte grayscale = sample(x, y);
					bitmap.SetPixel(x, y, new SKColor(grayscale, grayscale, grayscale, Byte.MaxValue));
				}
			}
			using SKImage image = SKImage.FromBitmap(bitmap);
			using SKData png = image.Encode(SKEncodedImageFormat.Png, 100);
			using FileStream output = File.Create(fullPath);
			png.SaveTo(output);
		}

		public static void WriteAtomic(
			string outputPath,
			int width,
			int height,
			Func<int, int, byte> sample
		)
		{
			string fullPath = Path.GetFullPath(outputPath);
			string? directory = Path.GetDirectoryName(fullPath);
			if(directory == null) {
				throw new ArgumentException(
					"The output path does not have a parent directory.",
					nameof(outputPath)
				);
			}
			Directory.CreateDirectory(directory);
			string temporaryPath = Path.Combine(
				directory,
				$".{Path.GetFileName(fullPath)}.{Guid.NewGuid():N}.tmp.png"
			);
			try {
				Write(
					temporaryPath,
					width,
					height,
					sample
				);
				File.Move(
					temporaryPath,
					fullPath,
					true
				);
			} finally {
				if(File.Exists(temporaryPath)) {
					File.Delete(temporaryPath);
				}
			}
		}
	}

	public static class VoxelBumpMapLoader
	{
		public static float MapGrayscaleToDepth(
			byte grayscale,
			double minDepth,
			double maxDepth
		)
		{
			return (float)(
				minDepth +
				grayscale / 255.0 *
					(maxDepth - minDepth)
			);
		}

		public static string ValidateProfile(VoxelProfile profile, string profilePath)
		{
			foreach(VoxelRule rule in profile.Rules) {
				if(string.IsNullOrWhiteSpace(rule.Voxel.Bumpmap)) {
					continue;
				}
				VoxelBumpMapLoadResult result = Load(
					profilePath,
					rule.Voxel,
					rule.Match.Width!.Value,
					rule.Match.Height!.Value
				);
				if(!result.Success) {
					return $"{profilePath}: rule '{rule.Id}': {result.Error}";
				}
			}
			foreach(VoxelBackgroundTileDefinition tile in profile.BackgroundTiles) {
				VoxelBumpMapLoadResult result = LoadTileOrDefault(
					profilePath, tile.Properties.Voxel, 8, 8, tile.Properties.Bump
				);
				if(!result.Success) {
					return $"{profilePath}: background tile '{tile.Id}': {result.Error}";
				}
			}
			return "";
		}

		public static VoxelBumpMapLoadResult Load(
			string profilePath,
			VoxelBumpMapConfig config,
			int expectedWidth,
			int expectedHeight
		)
		{
			if(expectedWidth <= 0 || expectedHeight <= 0) {
				return Error("Expected dimensions must be positive.");
			}
			return LoadCore(profilePath, config.Bumpmap, config.MinDepth, config.MaxDepth, expectedWidth, expectedHeight);
		}

		public static VoxelBumpMapLoadResult LoadTileOrDefault(
			string profilePath,
			VoxelBumpMapConfig config,
			int expectedWidth,
			int expectedHeight,
			byte fallbackGrayscale
		)
		{
			if(!string.IsNullOrWhiteSpace(config.Bumpmap)) {
				return Load(profilePath, config, expectedWidth, expectedHeight);
			}
			if(expectedWidth <= 0 || expectedHeight <= 0) {
				return Error("Expected dimensions must be positive.");
			}
			float depth = MapGrayscaleToDepth(
				fallbackGrayscale,
				config.MinDepth,
				config.MaxDepth
			);
			byte[] grayscale = Enumerable.Repeat(fallbackGrayscale, expectedWidth * expectedHeight).ToArray();
			float[] depths = Enumerable.Repeat(depth, grayscale.Length).ToArray();
			string revisionPayload = $"uniform-v1:{expectedWidth}x{expectedHeight}:{fallbackGrayscale}:{config.MinDepth:R}:{config.MaxDepth:R}";
			return new VoxelBumpMapLoadResult {
				BumpMap = new VoxelBumpMap {
					Width = expectedWidth,
					Height = expectedHeight,
					Grayscale = grayscale,
					Depths = depths,
					SourcePath = "",
					RevisionSha256 = Convert.ToHexString(
						SHA256.HashData(Encoding.UTF8.GetBytes(revisionPayload))
					).ToLowerInvariant()
				}
			};
		}

		public static VoxelBumpMapLoadResult LoadSceneBackground(
			string profilePath,
			VoxelSceneBackgroundDefinition config
		)
		{
			return LoadCore(profilePath, config.Bumpmap, config.MinDepth, config.MaxDepth, null, null);
		}

		private static VoxelBumpMapLoadResult LoadCore(
			string profilePath,
			string bumpmap,
			double configuredMinDepth,
			double configuredMaxDepth,
			int? expectedWidth,
			int? expectedHeight
		)
		{
			if(string.IsNullOrWhiteSpace(bumpmap)) {
				return Error("A PNG bumpmap is required; there is no generic depth fallback.");
			}
			if(Path.IsPathRooted(bumpmap) || !string.Equals(Path.GetExtension(bumpmap), ".png", StringComparison.OrdinalIgnoreCase)) {
				return Error("The bumpmap must be a relative .png path inside the ROM profile directory.");
			}

			string? profileDirectory = Path.GetDirectoryName(Path.GetFullPath(profilePath));
			if(profileDirectory == null) {
				return Error("The profile path does not have a parent directory.");
			}

			string directoryPrefix = profileDirectory.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar) + Path.DirectorySeparatorChar;
			string bumpMapPath = Path.GetFullPath(Path.Combine(profileDirectory, bumpmap));
			StringComparison pathComparison = OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;
			if(!bumpMapPath.StartsWith(directoryPrefix, pathComparison)) {
				return Error("The bumpmap path escapes the ROM profile directory.");
			}
			if(!File.Exists(bumpMapPath)) {
				return Error($"Bumpmap file not found: {bumpmap}");
			}

			try {
				using SKBitmap bitmap = SKBitmap.Decode(bumpMapPath);
				if(bitmap == null) {
					return Error($"Unable to decode PNG bumpmap: {bumpmap}");
				}
				if(expectedWidth.HasValue && expectedHeight.HasValue &&
					(bitmap.Width != expectedWidth.Value || bitmap.Height != expectedHeight.Value)) {
					return Error($"Bumpmap dimensions are {bitmap.Width}x{bitmap.Height}; expected {expectedWidth}x{expectedHeight}.");
				}

				byte[] grayscale = new byte[bitmap.Width * bitmap.Height];
				float[] depths = new float[grayscale.Length];
				for(int y = 0; y < bitmap.Height; y++) {
					for(int x = 0; x < bitmap.Width; x++) {
						SKColor color = bitmap.GetPixel(x, y);
						if(color.Alpha != Byte.MaxValue) {
							return Error($"Bumpmap pixel ({x},{y}) is not fully opaque.");
						}
						if(color.Red != color.Green || color.Red != color.Blue) {
							return Error($"Bumpmap pixel ({x},{y}) is not grayscale.");
						}

						int index = y * bitmap.Width + x;
						grayscale[index] = color.Red;
						depths[index] = MapGrayscaleToDepth(
							color.Red,
							configuredMinDepth,
							configuredMaxDepth
						);
					}
				}

				byte[] fileData = File.ReadAllBytes(bumpMapPath);
				return new VoxelBumpMapLoadResult() {
					BumpMap = new VoxelBumpMap() {
						Width = bitmap.Width,
						Height = bitmap.Height,
						Grayscale = grayscale,
						Depths = depths,
						SourcePath = bumpMapPath,
						RevisionSha256 = Convert.ToHexString(SHA256.HashData(fileData)).ToLowerInvariant()
					}
				};
			} catch(Exception ex) {
				return Error($"Unable to load bumpmap '{bumpmap}': {ex.Message}");
			}
		}

		private static VoxelBumpMapLoadResult Error(string message)
		{
			return new VoxelBumpMapLoadResult() { Error = message };
		}
	}

	public readonly struct VoxelCuboidInstance
	{
		public float X { get; init; }
		public float Y { get; init; }
		public float Z { get; init; }
		public float SizeX { get; init; }
		public float SizeY { get; init; }
		public float SizeZ { get; init; }
		public byte ColorIndex { get; init; }
	}

	public sealed class VoxelModel
	{
		public int Width { get; init; }
		public int Height { get; init; }
		public VoxelCanonicalTransform ScreenToCanonicalTransform { get; init; }
		public IReadOnlyList<VoxelCuboidInstance> Instances { get; init; } = Array.Empty<VoxelCuboidInstance>();
	}

	public static class VoxelBumpMapModelBuilder
	{
		public static VoxelModel Build(
			VoxelObjObservation observation,
			VoxelBumpMap? bumpMap,
			string depthAnchor,
			float fallbackDepth = 1.0f
		)
		{
			if(bumpMap != null && (observation.Width != bumpMap.Width || observation.Height != bumpMap.Height)) {
				throw new ArgumentException("The bumpmap dimensions do not match the canonical OBJ.", nameof(bumpMap));
			}
			if(depthAnchor != "back" && depthAnchor != "center" && depthAnchor != "front") {
				throw new ArgumentException("Invalid depth anchor.", nameof(depthAnchor));
			}
			if(!float.IsFinite(fallbackDepth) || fallbackDepth <= 0.0f) {
				throw new ArgumentOutOfRangeException(nameof(fallbackDepth));
			}

			List<VoxelCuboidInstance> instances = new List<VoxelCuboidInstance>(observation.PixelCount);
			for(int y = 0; y < observation.Height; y++) {
				for(int x = 0; x < observation.Width; x++) {
					int index = y * observation.Width + x;
					byte colorIndex = observation.CanonicalPixels[index];
					if(colorIndex == 0) {
						continue;
					}

					float depth = bumpMap?.Depths[index] ?? fallbackDepth;
					float z = depthAnchor switch {
						"back" => depth * 0.5f,
						"front" => depth * -0.5f,
						_ => 0.0f
					};
					instances.Add(new VoxelCuboidInstance() {
						X = x + 0.5f,
						Y = y + 0.5f,
						Z = z,
						SizeX = 1.0f,
						SizeY = 1.0f,
						SizeZ = depth,
						ColorIndex = colorIndex
					});
				}
			}

			return new VoxelModel() {
				Width = observation.Width,
				Height = observation.Height,
				ScreenToCanonicalTransform = observation.CanonicalTransform,
				Instances = instances
			};
		}
	}

	public sealed class VoxelRuntimeEvaluation
	{
		public IReadOnlyList<VoxelRule> Matches { get; init; } = Array.Empty<VoxelRule>();
		public VoxelBumpMap? BumpMap { get; init; }
		public VoxelModel? Model { get; init; }
		public string DepthSource { get; init; } = "";
		public string Error { get; init; } = "";
	}

	public sealed class VoxelProfileRuntimeLoadResult
	{
		public VoxelProfileRuntime? Runtime { get; init; }
		public string Error { get; init; } = "";
		public bool Success => Runtime != null && Error.Length == 0;
	}

	public sealed class VoxelProfileRuntime
	{
		private readonly VoxelProfileMatcher _matcher;
		private readonly Dictionary<string, VoxelBumpMap> _bumpMaps;
		private readonly float _defaultObjDepth;
		private readonly Dictionary<string, VoxelModel> _modelCache = new Dictionary<string, VoxelModel>(StringComparer.Ordinal);

		private VoxelProfileRuntime(VoxelProfile profile, Dictionary<string, VoxelBumpMap> bumpMaps)
		{
			_matcher = new VoxelProfileMatcher(profile);
			_bumpMaps = bumpMaps;
			_defaultObjDepth = (float)profile.Defaults.MaxDepth;
		}

		public static VoxelProfileRuntimeLoadResult Create(VoxelProfile profile, string profilePath)
		{
			Dictionary<string, VoxelBumpMap> bumpMaps = new Dictionary<string, VoxelBumpMap>(StringComparer.OrdinalIgnoreCase);
			foreach(VoxelRule rule in profile.Rules) {
				if(string.IsNullOrWhiteSpace(rule.Voxel.Bumpmap)) {
					continue;
				}
				VoxelBumpMapLoadResult result = VoxelBumpMapLoader.Load(
					profilePath,
					rule.Voxel,
					rule.Match.Width!.Value,
					rule.Match.Height!.Value
				);
				if(!result.Success || result.BumpMap == null) {
					return new VoxelProfileRuntimeLoadResult() {
						Error = $"Rule '{rule.Id}': {result.Error}"
					};
				}
				bumpMaps.Add(rule.Id, result.BumpMap);
			}

			return new VoxelProfileRuntimeLoadResult() {
				Runtime = new VoxelProfileRuntime(profile, bumpMaps)
			};
		}

		public VoxelRuntimeEvaluation Evaluate(VoxelObjObservation observation)
		{
			IReadOnlyList<VoxelRule> matches = _matcher.Match(observation);
			if(matches.Count != 1) {
				return new VoxelRuntimeEvaluation() { Matches = matches };
			}

			VoxelRule rule = matches[0];
			_bumpMaps.TryGetValue(rule.Id, out VoxelBumpMap? bumpMap);

			try {
				string cacheKey = rule.Id + "\x1" + observation.Signature + "\x1" + (int)observation.CanonicalTransform;
				if(!_modelCache.TryGetValue(cacheKey, out VoxelModel? model)) {
					model = VoxelBumpMapModelBuilder.Build(
						observation,
						bumpMap,
						rule.Voxel.DepthAnchor,
						_defaultObjDepth
					);
					_modelCache.Add(cacheKey, model);
				}
				return new VoxelRuntimeEvaluation() {
					Matches = matches,
					BumpMap = bumpMap,
					Model = model,
					DepthSource = bumpMap == null
						? FormattableString.Invariant(
							$"profile.defaults.maxDepth ({_defaultObjDepth:0.###})"
						)
						: bumpMap.SourcePath
				};
			} catch(Exception ex) {
				return new VoxelRuntimeEvaluation() {
					Matches = matches,
					BumpMap = bumpMap,
					Error = ex.Message
				};
			}
		}
	}
}
