using SkiaSharp;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace Mesen.Voxel
{
	public sealed class VoxelElementCatalogEntry
	{
		public string Signature { get; }
		public int Width { get; }
		public int Height { get; }
		public byte[] CanonicalPixels { get; }
		public UInt16[] CanonicalRgb555 { get; private set; }
		public UInt64 FirstFrame { get; }
		public UInt64 LastFrame { get; private set; }
		public HashSet<byte> OamIndices { get; } = new();
		public HashSet<byte> Palettes { get; } = new();
		public HashSet<byte> Priorities { get; } = new();

		public VoxelElementCatalogEntry(VoxelObjObservation observation, UInt64 frameNumber)
		{
			Signature = observation.Signature;
			Width = observation.Width;
			Height = observation.Height;
			CanonicalPixels = observation.CanonicalPixels.ToArray();
			CanonicalRgb555 = observation.CanonicalRgb555.ToArray();
			FirstFrame = frameNumber;
			Observe(observation, frameNumber);
		}

		private VoxelElementCatalogEntry(VoxelElementCatalogEntry source)
		{
			Signature = source.Signature;
			Width = source.Width;
			Height = source.Height;
			CanonicalPixels = source.CanonicalPixels.ToArray();
			CanonicalRgb555 = source.CanonicalRgb555.ToArray();
			FirstFrame = source.FirstFrame;
			LastFrame = source.LastFrame;
			OamIndices.UnionWith(source.OamIndices);
			Palettes.UnionWith(source.Palettes);
			Priorities.UnionWith(source.Priorities);
		}

		public VoxelElementCatalogEntry Snapshot()
		{
			return new VoxelElementCatalogEntry(this);
		}

		public void Observe(VoxelObjObservation observation, UInt64 frameNumber)
		{
			LastFrame = frameNumber;
			OamIndices.Add(observation.OamIndex);
			Palettes.Add(observation.Palette);
			Priorities.Add(observation.Priority);
			if(CanonicalRgb555.Length == 0 && observation.CanonicalRgb555.Length == CanonicalPixels.Length) {
				CanonicalRgb555 = observation.CanonicalRgb555.ToArray();
			}
		}
	}

	public sealed class VoxelElementExportResult
	{
		public string RootPath { get; init; } = "";
		public int ElementCount { get; init; }
		public int ObjElementCount { get; init; }
		public int SceneElementCount { get; init; }
		public int BackgroundTileCount { get; init; }
		public int BumpMapsCreated { get; init; }
		public int TexturesCreated { get; init; }
		public int ReflectionMapsCreated { get; init; }
		public int EmissionMapsCreated { get; init; }
		public int CompiledSurfacesCreated { get; init; }
		public int CompiledFacesRemoved { get; init; }
		public int ExistingAssetsPreserved { get; init; }
	}

	public sealed class VoxelElementMetadata
	{
		public int SchemaVersion { get; set; } = VoxelElementMetadataSchema.CurrentVersion;
		public string Kind { get; set; } = "HardwareSprite";
		public string? IndexedPixelHash { get; set; }
		public string? ScenePixelHash { get; set; }
		public string? BackgroundTileHash { get; set; }
		public string? ProfileSceneId { get; set; }
		public int Width { get; set; }
		public int Height { get; set; }
		public UInt64 FirstObservedFrame { get; set; }
		public UInt64 LastObservedFrame { get; set; }
		public int[] OamIndices { get; set; } = Array.Empty<int>();
		public int[] Palettes { get; set; } = Array.Empty<int>();
		public int[] Priorities { get; set; } = Array.Empty<int>();
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public VoxelTilePropertyOverrides? Properties { get; set; }
		// Schema-1 fields remain readable for explicit migration. Schema-3
		// writers clear them and serialize only the properties block above.
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? Bumpmap { get; set; }
		public string? Texture { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? ReflectionMap { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? EmissionMap { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)]
		public double Roughness { get; set; } = 0.75;
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? MinDepth { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? MaxDepth { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public string? DepthAnchor { get; set; }
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double? BaseElevation { get; set; }
		// Canonical texel-space coordinate of a shared composite pivot,
		// measured from this tile's top-left corner. A pivot belonging to
		// the wider edited assembly may therefore be outside the 0..8 tile.
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
		public double[]? Pivot { get; set; }
		// Normalized hinge rotation: 0 = flat and 1 = 90 degrees upward.
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)]
		public double PivotRotation { get; set; }
		// Per-tile Z translation in source-pixel depth units.
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)]
		public double Displace { get; set; }
		// Additional depth applied to every opaque texel in this 8x8 tile.
		[JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)]
		public double Weight { get; set; }
		public bool ContainsExtractedRomArt { get; set; }
		public string Note { get; set; } = "";
	}

	public static class VoxelElementMetadataSchema
	{
		public const int CurrentVersion = 3;

		public static VoxelTilePropertyOverrides? GetTileOverrides(VoxelElementMetadata metadata)
		{
			if(metadata.SchemaVersion == CurrentVersion || metadata.SchemaVersion == 2) {
				return metadata.Properties;
			}
			if(metadata.SchemaVersion != 1) {
				throw new InvalidDataException($"Unsupported element schema version {metadata.SchemaVersion}.");
			}
			VoxelTilePropertyOverrides overrides = new() {
				Bumpmap = metadata.Bumpmap,
				EmissionMap = metadata.EmissionMap,
				ReflectionMap = metadata.ReflectionMap,
				Roughness = Math.Abs(metadata.Roughness - 0.75) > 0.000001
					? metadata.Roughness
					: null,
				HasPivot = metadata.Pivot != null ? true : null,
				Pivot = metadata.Pivot?.ToArray(),
				Rotation = metadata.Pivot != null || metadata.PivotRotation != 0
					? metadata.PivotRotation
					: null,
				Displace = metadata.Displace != 0 ? metadata.Displace : null,
				Weight = metadata.Weight != 0 ? metadata.Weight : null
			};
			return overrides.Bumpmap != null || overrides.EmissionMap != null ||
				overrides.ReflectionMap != null || overrides.Roughness.HasValue ||
				overrides.HasPivot.HasValue || overrides.Pivot != null ||
				overrides.Rotation.HasValue || overrides.Displace.HasValue ||
				overrides.Weight.HasValue || overrides.Density.HasValue ||
				overrides.Randomness.HasValue ||
				overrides.DepthMultiplier.HasValue ||
				overrides.SoftEdges.HasValue
					? overrides
					: null;
		}

		public static void UpgradeBackgroundTile(VoxelElementMetadata metadata)
		{
			metadata.Properties = GetTileOverrides(metadata);
			metadata.SchemaVersion = CurrentVersion;
			metadata.Bumpmap = null;
			metadata.ReflectionMap = null;
			metadata.EmissionMap = null;
			metadata.Roughness = 0;
			metadata.MinDepth = null;
			metadata.MaxDepth = null;
			metadata.DepthAnchor = null;
			metadata.BaseElevation = null;
			metadata.Pivot = null;
			metadata.PivotRotation = 0;
			metadata.Displace = 0;
			metadata.Weight = 0;
		}
	}

	public sealed class VoxelBgTileCatalogEntry
	{
		public string Signature { get; }
		public UInt16[] Rgb555 { get; } = new UInt16[64];
		public bool[] Seen { get; } = new bool[64];
		public bool[] Opaque { get; } = new bool[64];
		public UInt64 FirstFrame { get; }
		public UInt64 LastFrame { get; private set; }
		public bool HasCompleteLighting =>
			Enumerable.Range(0, 64).All(index => !Opaque[index] || Seen[index]);

		public VoxelBgTileCatalogEntry(
			UInt64 signature,
			UInt64 frameNumber,
			UInt64 opaqueMask = UInt64.MaxValue
		)
		{
			Signature = $"xxh64-bg-v1:{signature:x16}";
			FirstFrame = frameNumber;
			LastFrame = frameNumber;
			for(int index = 0; index < 64; index++) {
				Opaque[index] = (opaqueMask & (1UL << index)) != 0;
			}
		}

		private VoxelBgTileCatalogEntry(VoxelBgTileCatalogEntry source)
		{
			Signature = source.Signature;
			Array.Copy(source.Rgb555, Rgb555, Rgb555.Length);
			Array.Copy(source.Seen, Seen, Seen.Length);
			Array.Copy(source.Opaque, Opaque, Opaque.Length);
			FirstFrame = source.FirstFrame;
			LastFrame = source.LastFrame;
		}

		public VoxelBgTileCatalogEntry Snapshot()
		{
			return new VoxelBgTileCatalogEntry(this);
		}

		public bool Observe(byte uv, UInt16 color, UInt64 frameNumber)
		{
			int x = uv & 0x07;
			int y = (uv >> 4) & 0x07;
			if(x >= 8 || y >= 8) {
				return false;
			}
			int index = y * 8 + x;
			if(!Opaque[index]) {
				return false;
			}
			bool added = !Seen[index];
			Seen[index] = true;
			Rgb555[index] = color;
			LastFrame = frameNumber;
			return added;
		}
	}

	public sealed class VoxelSceneCatalogEntry
	{
		public string Signature { get; }
		public int Width { get; }
		public int Height { get; }
		public UInt16[] Rgb555 { get; }
		public string? ProfileSceneId { get; private set; }
		public UInt64 FirstFrame { get; }
		public UInt64 LastFrame { get; private set; }

		public VoxelSceneCatalogEntry(
			string signature,
			int width,
			int height,
			ReadOnlySpan<UInt16> rgb555,
			string? profileSceneId,
			UInt64 frameNumber
		)
		{
			if(width <= 0 || height <= 0 || rgb555.Length != width * height) {
				throw new ArgumentException("Invalid observed scene dimensions/colors.", nameof(rgb555));
			}
			Signature = signature;
			Width = width;
			Height = height;
			Rgb555 = rgb555.ToArray();
			ProfileSceneId = profileSceneId;
			FirstFrame = frameNumber;
			LastFrame = frameNumber;
		}

		public void Observe(string? profileSceneId, UInt64 frameNumber)
		{
			LastFrame = frameNumber;
			ProfileSceneId ??= profileSceneId;
		}
	}

	public static class VoxelElementExporter
	{
		private static readonly object ExportSync = new();
		private static readonly VoxelJsonSerializerContext JsonContext = new(new JsonSerializerOptions {
			WriteIndented = true,
			PropertyNamingPolicy = JsonNamingPolicy.CamelCase
		});

		public static VoxelElementExportResult Export(string profilePath, IReadOnlyCollection<VoxelElementCatalogEntry> entries)
		{
			return Export(profilePath, entries, Array.Empty<VoxelSceneCatalogEntry>());
		}

		public static bool HasMissingAssets(
			string profilePath,
			IReadOnlyCollection<VoxelElementCatalogEntry> objEntries,
			IReadOnlyCollection<VoxelSceneCatalogEntry> sceneEntries,
			IReadOnlyCollection<VoxelBgTileCatalogEntry>? bgTileEntries = null
		)
		{
			lock(ExportSync) {
				return HasMissingAssetsCore(
					profilePath,
					objEntries,
					sceneEntries,
					bgTileEntries
				);
			}
		}

		private static bool HasMissingAssetsCore(
			string profilePath,
			IReadOnlyCollection<VoxelElementCatalogEntry> objEntries,
			IReadOnlyCollection<VoxelSceneCatalogEntry> sceneEntries,
			IReadOnlyCollection<VoxelBgTileCatalogEntry>? bgTileEntries
		)
		{
			string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(profilePath))
				?? throw new ArgumentException("The profile path does not have a parent directory.", nameof(profilePath));
			string exportRoot = Path.Combine(profileDirectory, "elements");
			foreach(VoxelElementCatalogEntry entry in objEntries) {
				string elementDirectory = GetElementDirectory(exportRoot, "obj", entry.Signature, entry.Width, entry.Height);
				if(!File.Exists(Path.Combine(elementDirectory, "element.json"))) {
					return true;
				}
				if(VoxelCompiledSurfaceCompiler.RuntimeEnabled &&
					!File.Exists(Path.Combine(
					elementDirectory,
					VoxelCompiledSurfaceCompiler.FileName
				))) {
					return true;
				}
				if(!File.Exists(Path.Combine(elementDirectory, "reflection.png")) ||
					!File.Exists(Path.Combine(elementDirectory, "emission.png"))) {
					return true;
				}
				if(!File.Exists(Path.Combine(elementDirectory, "bumpmap.png"))) {
					return true;
				}
				bool hasTexture = entry.CanonicalRgb555.Length == entry.CanonicalPixels.Length;
				if(hasTexture &&
					!File.Exists(Path.Combine(elementDirectory, "texture.png"))) {
					return true;
				}
			}
			foreach(VoxelBgTileCatalogEntry entry in bgTileEntries ?? Array.Empty<VoxelBgTileCatalogEntry>()) {
				string elementDirectory = GetElementDirectory(exportRoot, "bg", entry.Signature, 8, 8);
				string manifestPath = Path.Combine(elementDirectory, "element.json");
				foreach(string file in new[] {
					"element.json",
					"texture.png",
					"bumpmap.png"
				}) {
					if(!File.Exists(Path.Combine(elementDirectory, file))) {
						return true;
					}
				}
				if(VoxelCompiledSurfaceCompiler.RuntimeEnabled &&
					!File.Exists(Path.Combine(
						elementDirectory,
						VoxelCompiledSurfaceCompiler.FileName
					))) {
					return true;
				}
				try {
					VoxelElementMetadata? metadata =
						ReadExistingMetadata(manifestPath);
					if(metadata == null ||
						metadata.SchemaVersion !=
							VoxelElementMetadataSchema.CurrentVersion ||
						!string.Equals(
							metadata.Kind,
							"BackgroundTile",
							StringComparison.Ordinal
						) ||
						!string.Equals(
							metadata.BackgroundTileHash,
							entry.Signature,
							StringComparison.OrdinalIgnoreCase
						) ||
						metadata.Properties == null) {
						return true;
					}
				} catch {
					// ExportCore will produce the actionable manifest diagnostic.
					return true;
				}
			}
			return false;
		}

		public static VoxelElementExportResult EnsureMissingAssets(
			string profilePath,
			IReadOnlyCollection<VoxelElementCatalogEntry> objEntries,
			IReadOnlyCollection<VoxelSceneCatalogEntry> sceneEntries,
			IReadOnlyCollection<VoxelBgTileCatalogEntry>? bgTileEntries = null
		)
		{
			lock(ExportSync) {
				bgTileEntries ??=
					Array.Empty<VoxelBgTileCatalogEntry>();
				VoxelElementCatalogEntry[] missingObjEntries =
					objEntries.Where(entry =>
						HasMissingAssetsCore(
							profilePath,
							new[] { entry },
							Array.Empty<VoxelSceneCatalogEntry>(),
							null
						)
					).ToArray();
				VoxelBgTileCatalogEntry[] missingBgTileEntries =
					bgTileEntries.Where(entry =>
						HasMissingAssetsCore(
							profilePath,
							Array.Empty<VoxelElementCatalogEntry>(),
							Array.Empty<VoxelSceneCatalogEntry>(),
							new[] { entry }
						)
					).ToArray();
				if(missingObjEntries.Length == 0 &&
					missingBgTileEntries.Length == 0) {
					string profileDirectory =
						Path.GetDirectoryName(
							Path.GetFullPath(profilePath)
						) ?? throw new ArgumentException(
							"The profile path does not have a parent directory.",
							nameof(profilePath)
						);
					return new VoxelElementExportResult {
						RootPath = Path.Combine(
							profileDirectory,
							"elements"
						)
					};
				}
				return ExportCore(
					profilePath,
					missingObjEntries,
					sceneEntries,
					missingBgTileEntries
				);
			}
		}

		public static VoxelElementExportResult Export(
			string profilePath,
			IReadOnlyCollection<VoxelElementCatalogEntry> objEntries,
			IReadOnlyCollection<VoxelSceneCatalogEntry> sceneEntries,
			IReadOnlyCollection<VoxelBgTileCatalogEntry>? bgTileEntries = null
		)
		{
			lock(ExportSync) {
				return ExportCore(
					profilePath,
					objEntries,
					sceneEntries,
					bgTileEntries
				);
			}
		}

		private static VoxelElementExportResult ExportCore(
			string profilePath,
			IReadOnlyCollection<VoxelElementCatalogEntry> objEntries,
			IReadOnlyCollection<VoxelSceneCatalogEntry> sceneEntries,
			IReadOnlyCollection<VoxelBgTileCatalogEntry>? bgTileEntries
		)
		{
			bgTileEntries ??= Array.Empty<VoxelBgTileCatalogEntry>();
			if(objEntries.Count == 0 && bgTileEntries.Count == 0) {
				throw new InvalidOperationException("No observed OBJ or BG tile elements are available to export.");
			}

			string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(profilePath))
				?? throw new ArgumentException("The profile path does not have a parent directory.", nameof(profilePath));
			string exportRoot = Path.Combine(profileDirectory, "elements");
			Directory.CreateDirectory(exportRoot);

			int bumpMapsCreated = 0;
			int texturesCreated = 0;
			int reflectionMapsCreated = 0;
			int emissionMapsCreated = 0;
			int compiledSurfacesCreated = 0;
			int compiledFacesRemoved = 0;
			int existingAssetsPreserved = 0;
			foreach(VoxelElementCatalogEntry entry in objEntries.OrderBy(item => item.Signature, StringComparer.Ordinal)) {
				string elementDirectory = GetElementDirectory(exportRoot, "obj", entry.Signature, entry.Width, entry.Height);
				Directory.CreateDirectory(elementDirectory);

				string bumpMapPath = Path.Combine(elementDirectory, "bumpmap.png");
				bool hasTexture = entry.CanonicalRgb555.Length == entry.CanonicalPixels.Length;
				if(!File.Exists(bumpMapPath)) {
					WriteObjBumpMap(bumpMapPath, entry);
					bumpMapsCreated++;
				} else {
					existingAssetsPreserved += File.Exists(bumpMapPath) ? 1 : 0;
				}

				string texturePath = Path.Combine(elementDirectory, "texture.png");
				if(hasTexture && !File.Exists(texturePath)) {
					WriteTexture(texturePath, entry);
					texturesCreated++;
				} else if(File.Exists(texturePath)) {
					existingAssetsPreserved++;
				}

				string reflectionMapPath = Path.Combine(elementDirectory, "reflection.png");
				if(!File.Exists(reflectionMapPath)) {
					VoxelBumpMapWriter.WriteUniform(reflectionMapPath, entry.Width, entry.Height, 0);
					reflectionMapsCreated++;
				} else {
					existingAssetsPreserved++;
				}

				string emissionMapPath = Path.Combine(elementDirectory, "emission.png");
				if(!File.Exists(emissionMapPath)) {
					VoxelBumpMapWriter.WriteUniform(emissionMapPath, entry.Width, entry.Height, 0);
					emissionMapsCreated++;
				} else {
					existingAssetsPreserved++;
				}

				VoxelElementMetadata metadata = new() {
					SchemaVersion = 1,
					IndexedPixelHash = entry.Signature,
					Width = entry.Width,
					Height = entry.Height,
					FirstObservedFrame = entry.FirstFrame,
					LastObservedFrame = entry.LastFrame,
					OamIndices = entry.OamIndices.OrderBy(value => value).Select(value => (int)value).ToArray(),
					Palettes = entry.Palettes.OrderBy(value => value).Select(value => (int)value).ToArray(),
					Priorities = entry.Priorities.OrderBy(value => value).Select(value => (int)value).ToArray(),
					Bumpmap = File.Exists(bumpMapPath) ? "bumpmap.png" : null,
					Texture = hasTexture ? "texture.png" : null,
					ReflectionMap = "reflection.png",
					EmissionMap = "emission.png",
					Roughness = 0.75,
					MinDepth = 0.25,
					MaxDepth = entry.Height,
					DepthAnchor = "back",
					ContainsExtractedRomArt = hasTexture,
					Note = "Canonical HardwareSprite decoded from its complete OAM/VRAM frame; the initial bump is 255 for opaque source pixels and 0 for transparent pixels."
				};
				string manifestPath = Path.Combine(
					elementDirectory,
					"element.json"
				);
				File.WriteAllText(
					manifestPath,
					JsonSerializer.Serialize(metadata, JsonContext.VoxelElementMetadata)
				);
				if(VoxelCompiledSurfaceCompiler.RuntimeEnabled) {
					VoxelCompiledSurfaceResult compiled =
						VoxelCompiledSurfaceCompiler.Compile(
							manifestPath
						);
					compiledSurfacesCreated++;
					compiledFacesRemoved += compiled.RemovedFaceCount;
				}
			}
			foreach(VoxelBgTileCatalogEntry entry in bgTileEntries.OrderBy(item => item.Signature, StringComparer.Ordinal)) {
				string elementDirectory = GetElementDirectory(exportRoot, "bg", entry.Signature, 8, 8);
				Directory.CreateDirectory(elementDirectory);
				string manifestPath = Path.Combine(elementDirectory, "element.json");
				VoxelElementMetadata? existingMetadata =
					ReadExistingMetadata(manifestPath);
				string bumpMapPath = Path.Combine(elementDirectory, "bumpmap.png");
				string texturePath = Path.Combine(elementDirectory, "texture.png");
				string reflectionPath = Path.Combine(elementDirectory, "reflection.png");
				string emissionPath = Path.Combine(elementDirectory, "emission.png");
				bool hasCompleteLighting = entry.HasCompleteLighting;
				if(!File.Exists(bumpMapPath) && hasCompleteLighting) {
					WriteBackgroundLuminanceBumpMap(
						bumpMapPath,
						entry
					);
					bumpMapsCreated++;
				} else if(File.Exists(bumpMapPath)) {
					existingAssetsPreserved++;
				}
				if(!File.Exists(texturePath)) {
					WriteBgTileTexture(texturePath, entry);
					texturesCreated++;
				} else { existingAssetsPreserved++; }
				if(File.Exists(reflectionPath)) { existingAssetsPreserved++; }
				if(File.Exists(emissionPath)) { existingAssetsPreserved++; }
				if(existingMetadata != null) {
					VoxelElementMetadataSchema.UpgradeBackgroundTile(existingMetadata);
				}
				VoxelTilePropertyOverrides? properties = existingMetadata?.Properties;
				if(File.Exists(bumpMapPath) || File.Exists(reflectionPath) || File.Exists(emissionPath)) {
					properties ??= new VoxelTilePropertyOverrides();
					properties.Bumpmap ??= File.Exists(bumpMapPath) ? "bumpmap.png" : null;
					properties.ReflectionMap ??= File.Exists(reflectionPath) ? "reflection.png" : null;
					properties.EmissionMap ??= File.Exists(emissionPath) ? "emission.png" : null;
				}
				VoxelElementMetadata metadata = new() {
					SchemaVersion = VoxelElementMetadataSchema.CurrentVersion,
					Kind = "BackgroundTile",
					BackgroundTileHash = entry.Signature,
					Width = 8,
					Height = 8,
					FirstObservedFrame = entry.FirstFrame,
					LastObservedFrame = entry.LastFrame,
					Texture = "texture.png",
					Properties = properties,
					Roughness = 0,
					ContainsExtractedRomArt = true,
					Note = "Stable indexed 8x8 BG tile; the initial bump is generated from captured RGB555 pixel luminance after all 64 texels are observed."
				};
				File.WriteAllText(manifestPath,
					JsonSerializer.Serialize(metadata, JsonContext.VoxelElementMetadata));
				if(VoxelCompiledSurfaceCompiler.RuntimeEnabled) {
					VoxelCompiledSurfaceResult compiled =
						VoxelCompiledSurfaceCompiler.Compile(
							manifestPath
						);
					compiledSurfacesCreated++;
					compiledFacesRemoved += compiled.RemovedFaceCount;
				}
			}

			return new VoxelElementExportResult {
				RootPath = exportRoot,
				ElementCount = objEntries.Count + bgTileEntries.Count,
				ObjElementCount = objEntries.Count,
				SceneElementCount = 0,
				BackgroundTileCount = bgTileEntries.Count,
				BumpMapsCreated = bumpMapsCreated,
				TexturesCreated = texturesCreated,
				ReflectionMapsCreated = reflectionMapsCreated,
				EmissionMapsCreated = emissionMapsCreated,
				CompiledSurfacesCreated = compiledSurfacesCreated,
				CompiledFacesRemoved = compiledFacesRemoved,
				ExistingAssetsPreserved = existingAssetsPreserved
			};
		}

		private static VoxelElementMetadata? ReadExistingMetadata(
			string manifestPath
		)
		{
			if(!File.Exists(manifestPath)) {
				return null;
			}
			return JsonSerializer.Deserialize(
				File.ReadAllText(manifestPath),
				VoxelJsonSerializerContext.Default.
					VoxelElementMetadata
			) ?? throw new InvalidDataException(
				$"Empty element manifest: {manifestPath}"
			);
		}

		private static void WriteBgTileTexture(string outputPath, VoxelBgTileCatalogEntry entry)
		{
			using SKBitmap bitmap = new SKBitmap(8, 8, SKColorType.Rgba8888, SKAlphaType.Unpremul);
			for(int index = 0; index < 64; index++) {
				bitmap.SetPixel(index & 7, index >> 3,
					entry.Opaque[index] && entry.Seen[index]
						? ConvertRgb555(entry.Rgb555[index])
						: SKColors.Transparent);
			}
			using SKImage image = SKImage.FromBitmap(bitmap);
			using SKData png = image.Encode(SKEncodedImageFormat.Png, 100);
			using FileStream output = File.Create(outputPath);
			png.SaveTo(output);
		}

		private static string GetElementDirectory(string exportRoot, string kind, string signature, int width, int height)
		{
			string signatureSuffix = signature[(signature.LastIndexOf(':') + 1)..];
			return Path.Combine(exportRoot, $"{kind}-{signatureSuffix}-{width}x{height}");
		}

		private static void WriteTexture(string outputPath, VoxelElementCatalogEntry entry)
		{
			using SKBitmap bitmap = new SKBitmap(entry.Width, entry.Height, SKColorType.Rgba8888, SKAlphaType.Unpremul);
			for(int y = 0; y < entry.Height; y++) {
				for(int x = 0; x < entry.Width; x++) {
					int index = y * entry.Width + x;
					if(entry.CanonicalPixels[index] == 0) {
						bitmap.SetPixel(x, y, SKColors.Transparent);
						continue;
					}

					UInt16 rgb555 = entry.CanonicalRgb555[index];
					byte red = Expand5Bit((byte)(rgb555 & 0x1F));
					byte green = Expand5Bit((byte)((rgb555 >> 5) & 0x1F));
					byte blue = Expand5Bit((byte)((rgb555 >> 10) & 0x1F));
					bitmap.SetPixel(x, y, new SKColor(red, green, blue, Byte.MaxValue));
				}
			}
			using SKImage image = SKImage.FromBitmap(bitmap);
			using SKData png = image.Encode(SKEncodedImageFormat.Png, 100);
			using FileStream output = File.Create(outputPath);
			png.SaveTo(output);
		}

		private static void WriteObjBumpMap(string outputPath, VoxelElementCatalogEntry entry)
		{
			VoxelBumpMapWriter.Write(
				outputPath,
				entry.Width,
				entry.Height,
				(x, y) => entry.CanonicalPixels[
					y * entry.Width + x
				] == 0 ? Byte.MinValue : Byte.MaxValue
			);
		}

		private static void WriteBackgroundLuminanceBumpMap(
			string outputPath,
			VoxelBgTileCatalogEntry entry
		)
		{
			VoxelBumpMapWriter.Write(
				outputPath,
				8,
				8,
				(x, y) => {
					int index = y * 8 + x;
					return entry.Opaque[index]
						? Rgb555Luminance(entry.Rgb555[index])
						: Byte.MinValue;
				}
			);
		}

		private static byte Rgb555Luminance(UInt16 rgb555)
		{
			SKColor color = ConvertRgb555(rgb555);
			// Integer Rec.709 weights sum to 256, keeping the export exactly
			// reproducible while following perceived pixel illumination.
			return (byte)(
				(54 * color.Red + 183 * color.Green + 19 * color.Blue + 128) >> 8
			);
		}

		private static SKColor ConvertRgb555(UInt16 rgb555)
		{
			byte red = Expand5Bit((byte)(rgb555 & 0x1F));
			byte green = Expand5Bit((byte)((rgb555 >> 5) & 0x1F));
			byte blue = Expand5Bit((byte)((rgb555 >> 10) & 0x1F));
			return new SKColor(red, green, blue, Byte.MaxValue);
		}

		private static byte Expand5Bit(byte value)
		{
			return (byte)((value << 3) | (value >> 2));
		}
	}
}
