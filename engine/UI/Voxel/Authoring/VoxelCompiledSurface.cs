using SkiaSharp;
using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Json;

namespace Mesen.Voxel
{
	public sealed class VoxelCompiledSurface
	{
		public int SchemaVersion { get; set; } =
			VoxelCompiledSurfaceCompiler.CurrentSchemaVersion;
		public int Width { get; set; }
		public int Height { get; set; }
		public string SourceHash { get; set; } = "";
		public byte[] FaceMasks { get; set; } = Array.Empty<byte>();
		public int SourceFaceCount { get; set; }
		public int OptimizedFaceCount { get; set; }
	}

	public sealed class VoxelCompiledSurfaceResult
	{
		public string Path { get; init; } = "";
		public int SourceFaceCount { get; init; }
		public int OptimizedFaceCount { get; init; }
		public int RemovedFaceCount =>
			SourceFaceCount - OptimizedFaceCount;
	}

	// Compiles the reusable, topology-only part of an authored voxel element.
	// Colors, palettes, screen transforms, and neighboring 8x8 elements remain
	// runtime data. Only faces proven to be covered by another texel inside the
	// same asset are removed, so a compiled tile remains safe in every scene.
	public static class VoxelCompiledSurfaceCompiler
	{
		// Kept for a future retry. The compiled-face runtime path currently
		// remains disabled because its remap cost and visual edge cases outweighed
		// the measured gain on real scenes.
		public static bool RuntimeEnabled => false;
		public const int CurrentSchemaVersion = 1;
		public const string FileName = "compiled-surface.json";

		public const byte TopFace = 1 << 0;
		public const byte NorthFace = 1 << 1;
		public const byte EastFace = 1 << 2;
		public const byte SouthFace = 1 << 3;
		public const byte WestFace = 1 << 4;
		public const byte BottomFace = 1 << 5;
		public const byte AllFaces =
			TopFace | NorthFace | EastFace |
			SouthFace | WestFace | BottomFace;

		private static readonly (int X, int Y, byte Face)[] Neighbors = {
			(0, -1, NorthFace),
			(1, 0, EastFace),
			(0, 1, SouthFace),
			(-1, 0, WestFace)
		};

		public static VoxelCompiledSurfaceResult Compile(
			string manifestPath
		)
		{
			VoxelCompiledSurface surface = Build(manifestPath);
			string outputPath = GetOutputPath(manifestPath);
			WriteAtomic(outputPath, surface);
			return new VoxelCompiledSurfaceResult {
				Path = outputPath,
				SourceFaceCount = surface.SourceFaceCount,
				OptimizedFaceCount = surface.OptimizedFaceCount
			};
		}

		public static bool TryLoadCurrent(
			string manifestPath,
			out VoxelCompiledSurface? surface
		)
		{
			surface = null;
			string outputPath = GetOutputPath(manifestPath);
			if(!File.Exists(outputPath)) {
				return false;
			}
			try {
				VoxelCompiledSurface expected = Build(manifestPath);
				VoxelCompiledSurface? loaded = JsonSerializer.Deserialize(
					File.ReadAllText(outputPath),
					VoxelJsonSerializerContext.Default.VoxelCompiledSurface
				);
				if(loaded == null ||
					loaded.SchemaVersion != CurrentSchemaVersion ||
					loaded.Width != expected.Width ||
					loaded.Height != expected.Height ||
					!string.Equals(
						loaded.SourceHash,
						expected.SourceHash,
						StringComparison.OrdinalIgnoreCase
					) ||
					loaded.FaceMasks.Length !=
						expected.FaceMasks.Length ||
					!loaded.FaceMasks.SequenceEqual(
						expected.FaceMasks
					) ||
					loaded.SourceFaceCount !=
						expected.SourceFaceCount ||
					loaded.OptimizedFaceCount !=
						expected.OptimizedFaceCount ||
					loaded.FaceMasks.Any(mask =>
						(mask & ~AllFaces) != 0
					)) {
					return false;
				}
				surface = loaded;
				return true;
			} catch {
				return false;
			}
		}

		public static bool HasCompiledSurface(string manifestPath)
		{
			return File.Exists(GetOutputPath(manifestPath));
		}

		private static VoxelCompiledSurface Build(string manifestPath)
		{
			string fullManifestPath = Path.GetFullPath(manifestPath);
			VoxelElementMetadata metadata = JsonSerializer.Deserialize(
				File.ReadAllText(fullManifestPath),
				VoxelJsonSerializerContext.Default.VoxelElementMetadata
			) ?? throw new InvalidDataException(
				$"Empty element manifest: {manifestPath}"
			);
			if(metadata.Width <= 0 || metadata.Height <= 0 ||
				(long)metadata.Width * metadata.Height > 1024 * 1024) {
				throw new InvalidDataException(
					$"Invalid compiled-surface dimensions {metadata.Width}x{metadata.Height}."
				);
			}

			int count = checked(metadata.Width * metadata.Height);
			bool[] occupied = new bool[count];
			byte[] heights = Enumerable.Repeat((byte)255, count).ToArray();
			bool hasReliableOccupancy = TryLoadOccupancy(
				fullManifestPath,
				metadata.Texture,
				metadata.Width,
				metadata.Height,
				occupied
			);
			if(!hasReliableOccupancy) {
				// A missing reference texture must never make us guess through a
				// transparent hole. The all-face fallback is still a valid cache and
				// can be replaced automatically once auto-export captures the texture.
				Array.Fill(occupied, true);
			}

			string? bumpmap = GetBumpMap(metadata);
			if(!string.IsNullOrWhiteSpace(bumpmap)) {
				TryLoadHeights(
					fullManifestPath,
					bumpmap,
					metadata.Width,
					metadata.Height,
					heights
				);
			}

			byte[] masks = new byte[count];
			int sourceFaces = 0;
			int optimizedFaces = 0;
			for(int y = 0; y < metadata.Height; y++) {
				for(int x = 0; x < metadata.Width; x++) {
					int index = y * metadata.Width + x;
					if(!occupied[index]) {
						continue;
					}
					sourceFaces += 6;
					byte mask = TopFace | BottomFace;
					if(!hasReliableOccupancy) {
						mask = AllFaces;
					} else {
						foreach((int offsetX, int offsetY, byte face) in Neighbors) {
							int neighborX = x + offsetX;
							int neighborY = y + offsetY;
							if(neighborX < 0 || neighborY < 0 ||
								neighborX >= metadata.Width ||
								neighborY >= metadata.Height) {
								mask |= face;
								continue;
							}
							int neighborIndex =
								neighborY * metadata.Width + neighborX;
							// The current side is completely covered only when the
							// adjacent column is at least as tall. If it is shorter,
							// retain the original full side and let depth clipping
							// reproduce the exposed strip exactly.
							if(!occupied[neighborIndex] ||
								heights[neighborIndex] < heights[index]) {
								mask |= face;
							}
						}
					}
					masks[index] = mask;
					optimizedFaces += CountBits(mask);
				}
			}

			return new VoxelCompiledSurface {
				Width = metadata.Width,
				Height = metadata.Height,
				SourceHash = ComputeSourceHash(
					metadata.Width,
					metadata.Height,
					hasReliableOccupancy,
					occupied,
					heights
				),
				FaceMasks = masks,
				SourceFaceCount = sourceFaces,
				OptimizedFaceCount = optimizedFaces
			};
		}

		private static string? GetBumpMap(VoxelElementMetadata metadata)
		{
			if(metadata.SchemaVersion == 1) {
				return metadata.Bumpmap;
			}
			return VoxelElementMetadataSchema.GetTileOverrides(metadata)?.Bumpmap;
		}

		private static bool TryLoadOccupancy(
			string manifestPath,
			string? configuredPath,
			int width,
			int height,
			bool[] occupied
		)
		{
			if(string.IsNullOrWhiteSpace(configuredPath) ||
				!TryResolveLocalAsset(
					manifestPath,
					configuredPath,
					out string path
				) || !File.Exists(path)) {
				return false;
			}
			using SKBitmap? bitmap = SKBitmap.Decode(path);
			if(bitmap == null || bitmap.Width != width ||
				bitmap.Height != height) {
				return false;
			}
			for(int y = 0; y < height; y++) {
				for(int x = 0; x < width; x++) {
					occupied[y * width + x] =
						bitmap.GetPixel(x, y).Alpha != 0;
				}
			}
			return true;
		}

		private static bool TryLoadHeights(
			string manifestPath,
			string configuredPath,
			int width,
			int height,
			byte[] heights
		)
		{
			if(!TryResolveLocalAsset(
				manifestPath,
				configuredPath,
				out string path
			) || !File.Exists(path)) {
				return false;
			}
			using SKBitmap? bitmap = SKBitmap.Decode(path);
			if(bitmap == null || bitmap.Width != width ||
				bitmap.Height != height) {
				return false;
			}
			for(int y = 0; y < height; y++) {
				for(int x = 0; x < width; x++) {
					heights[y * width + x] = bitmap.GetPixel(x, y).Red;
				}
			}
			return true;
		}

		private static bool TryResolveLocalAsset(
			string manifestPath,
			string configuredPath,
			out string path
		)
		{
			path = "";
			if(Path.IsPathRooted(configuredPath)) {
				return false;
			}
			string directory = Path.GetDirectoryName(manifestPath)
				?? throw new InvalidDataException(
					"Element manifest has no directory."
				);
			string prefix = directory.TrimEnd(
				Path.DirectorySeparatorChar,
				Path.AltDirectorySeparatorChar
			) + Path.DirectorySeparatorChar;
			path = Path.GetFullPath(Path.Combine(directory, configuredPath));
			StringComparison comparison = OperatingSystem.IsWindows()
				? StringComparison.OrdinalIgnoreCase
				: StringComparison.Ordinal;
			return path.StartsWith(prefix, comparison);
		}

		private static string ComputeSourceHash(
			int width,
			int height,
			bool hasReliableOccupancy,
			bool[] occupied,
			byte[] heights
		)
		{
			byte[] payload = new byte[13 + occupied.Length * 2];
			payload[0] = (byte)CurrentSchemaVersion;
			BitConverter.TryWriteBytes(payload.AsSpan(1, 4), width);
			BitConverter.TryWriteBytes(payload.AsSpan(5, 4), height);
			BitConverter.TryWriteBytes(
				payload.AsSpan(9, 4),
				hasReliableOccupancy ? 1 : 0
			);
			for(int index = 0; index < occupied.Length; index++) {
				payload[13 + index * 2] = occupied[index] ? (byte)1 : (byte)0;
				payload[14 + index * 2] = heights[index];
			}
			return Convert.ToHexString(
				SHA256.HashData(payload)
			).ToLowerInvariant();
		}

		private static int CountBits(byte value)
		{
			int count = 0;
			while(value != 0) {
				count += value & 1;
				value >>= 1;
			}
			return count;
		}

		private static string GetOutputPath(string manifestPath)
		{
			string directory = Path.GetDirectoryName(
				Path.GetFullPath(manifestPath)
			) ?? throw new InvalidDataException(
				"Element manifest has no directory."
			);
			return Path.Combine(directory, FileName);
		}

		private static void WriteAtomic(
			string path,
			VoxelCompiledSurface surface
		)
		{
			string temporaryPath = path + "." +
				Guid.NewGuid().ToString("N") + ".tmp";
			try {
				File.WriteAllText(
					temporaryPath,
					JsonSerializer.Serialize(
						surface,
						VoxelJsonSerializerContext.Default.
							VoxelCompiledSurface
					)
				);
				File.Move(temporaryPath, path, true);
			} finally {
				if(File.Exists(temporaryPath)) {
					File.Delete(temporaryPath);
				}
			}
		}
	}
}
