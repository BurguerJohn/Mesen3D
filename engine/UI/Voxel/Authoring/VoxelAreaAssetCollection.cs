using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Mesen.Voxel
{
	public sealed class VoxelAreaAssetCollection
	{
		public const int CurrentSchemaVersion = 2;

		public int SchemaVersion { get; set; } =
			CurrentSchemaVersion;
		public string Name { get; set; } = "";
		public UInt64 FrameNumber { get; set; }
		public int X { get; set; }
		public int Y { get; set; }
		public int Width { get; set; }
		public int Height { get; set; }
		public List<VoxelAreaAssetPixel> Pixels {
			get;
			set;
		} = new();
		public List<VoxelAreaMaskSpan> MaskSpans {
			get;
			set;
		} = new();
	}

	// Canonical, row-oriented editor mask representation. Coordinates are
	// relative to the stored area and EndX is intentionally derived from
	// Length so malformed or overlapping user-authored spans are easy to reject.
	public sealed class VoxelAreaMaskSpan
	{
		public int Layer { get; set; }
		public int Y { get; set; }
		public int X { get; set; }
		public int Length { get; set; }
	}

	public sealed class VoxelAreaAssetPixel
	{
		public int Layer { get; set; }
		public int X { get; set; }
		public int Y { get; set; }
		public UInt64 TileSignature { get; set; }
		public UInt16 Color { get; set; }
		public byte Uv { get; set; }
		public byte Priority { get; set; }
		public byte OamIndex { get; set; }
	}

	public static class VoxelAreaAssetCollectionStorage
	{
		private const int CaptureWidth = 256;
		private const int CaptureHeight = 240;
		private const int LayerCount = 5;

		public static VoxelAreaAssetCollection Load(
			string path
		)
		{
			VoxelAreaAssetCollection collection =
				JsonSerializer.Deserialize(
					File.ReadAllText(path),
					VoxelJsonSerializerContext.Default.
						VoxelAreaAssetCollection
				) ?? throw new InvalidDataException(
					$"Empty area asset collection: {path}"
				);
			if(collection.SchemaVersion == 1) {
				ValidateCommon(collection);
				HashSet<(int Layer, int X, int Y)> available =
					collection.Pixels.Select(pixel => (
						pixel.Layer,
						pixel.X,
						pixel.Y
					)).ToHashSet();
				collection.MaskSpans = BuildMaskSpans(
					collection.Width,
					collection.Height,
					LayerCount,
					(layer, x, y) => available.Contains(
						(layer, x, y)
					)
				);
				collection.SchemaVersion =
					VoxelAreaAssetCollection.
						CurrentSchemaVersion;
			} else {
				Validate(collection);
			}
			return collection;
		}

		public static void SaveAtomic(
			string path,
			VoxelAreaAssetCollection collection
		)
		{
			Validate(collection);
			string? directory =
				Path.GetDirectoryName(
					Path.GetFullPath(path)
				);
			if(String.IsNullOrWhiteSpace(directory)) {
				throw new InvalidDataException(
					"Area asset collection path has no directory."
				);
			}
			Directory.CreateDirectory(directory);
			string temporaryPath =
				path + "." +
				Guid.NewGuid().ToString("N") +
				".tmp";
			try {
				File.WriteAllText(
					temporaryPath,
					JsonSerializer.Serialize(
						collection,
						VoxelJsonSerializerContext.Default.
							VoxelAreaAssetCollection
					)
				);
				File.Move(
					temporaryPath,
					path,
					true
				);
			} finally {
				if(File.Exists(temporaryPath)) {
					File.Delete(temporaryPath);
				}
			}
		}

		public static void Validate(
			VoxelAreaAssetCollection collection
		)
		{
			ArgumentNullException.ThrowIfNull(collection);
			if(collection.SchemaVersion !=
				VoxelAreaAssetCollection.
					CurrentSchemaVersion) {
				throw new InvalidDataException(
					$"Unsupported area asset collection schema {collection.SchemaVersion}."
				);
			}
			ValidateCommon(collection);
			ValidateMaskSpans(collection);
		}

		public static List<VoxelAreaMaskSpan> BuildMaskSpans(
			int width,
			int height,
			int layerCount,
			Func<int, int, int, bool> selected
		)
		{
			ArgumentNullException.ThrowIfNull(selected);
			if(width <= 0 || height <= 0 || layerCount <= 0) {
				throw new ArgumentOutOfRangeException(
					width <= 0
						? nameof(width)
						: height <= 0
							? nameof(height)
							: nameof(layerCount)
				);
			}
			List<VoxelAreaMaskSpan> spans = new();
			for(int layer = 0; layer < layerCount; layer++) {
				for(int y = 0; y < height; y++) {
					int x = 0;
					while(x < width) {
						while(x < width &&
							!selected(layer, x, y)) {
							x++;
						}
						if(x >= width) {
							break;
						}
						int start = x;
						while(x < width &&
							selected(layer, x, y)) {
							x++;
						}
						spans.Add(new VoxelAreaMaskSpan {
							Layer = layer,
							Y = y,
							X = start,
							Length = x - start
						});
					}
				}
			}
			return spans;
		}

		private static void ValidateCommon(
			VoxelAreaAssetCollection collection
		)
		{
			if(collection.Name == null) {
				throw new InvalidDataException(
					"Area asset collection name must be a string."
				);
			}
			string name = collection.Name.Trim();
			if(name.Length == 0 ||
				name.Length > 80 ||
				name.Contains('\r') ||
				name.Contains('\n')) {
				throw new InvalidDataException(
					"Area asset collection name must contain 1-80 characters on one line."
				);
			}
			if(collection.X < 0 ||
				collection.Y < 0 ||
				collection.Width <= 0 ||
				collection.Height <= 0 ||
				collection.Width > CaptureWidth ||
				collection.Height > CaptureHeight ||
				collection.X >
					CaptureWidth -
						collection.Width ||
				collection.Y >
					CaptureHeight -
						collection.Height) {
				throw new InvalidDataException(
					"Area asset collection bounds are outside the 256x240 capture surface."
				);
			}
			if(collection.Pixels == null) {
				throw new InvalidDataException(
					"Area asset collection pixels must be an array."
				);
			}
			if(collection.Pixels.Count >
				collection.Width *
					collection.Height *
					LayerCount) {
				throw new InvalidDataException(
					"Area asset collection contains too many pixels."
				);
			}
			HashSet<(int Layer, int X, int Y)>
				occupied = new();
			foreach(VoxelAreaAssetPixel pixel in
				collection.Pixels) {
				int uvX = pixel.Uv & 0x07;
				int uvY = (pixel.Uv >> 4) & 0x07;
				if(pixel.Layer < 0 ||
					pixel.Layer >= LayerCount ||
					pixel.X < 0 ||
					pixel.Y < 0 ||
					pixel.X >= collection.Width ||
					pixel.Y >= collection.Height ||
					pixel.TileSignature == 0 ||
					uvX >= 8 ||
					uvY >= 8 ||
					!occupied.Add(
						(
							pixel.Layer,
							pixel.X,
							pixel.Y
						)
					)) {
					throw new InvalidDataException(
						"Area asset collection contains an invalid or duplicate pixel."
					);
				}
			}
			collection.Name = name;
		}

		private static void ValidateMaskSpans(
			VoxelAreaAssetCollection collection
		)
		{
			if(collection.MaskSpans == null) {
				throw new InvalidDataException(
					"Area asset collection maskSpans must be an array."
				);
			}
			if(collection.MaskSpans.Count >
				collection.Width * collection.Height * LayerCount) {
				throw new InvalidDataException(
					"Area asset collection contains too many mask spans."
				);
			}
			HashSet<(int Layer, int X, int Y)> available =
				collection.Pixels.Select(pixel => (
					pixel.Layer,
					pixel.X,
					pixel.Y
				)).ToHashSet();
			HashSet<(int Layer, int X, int Y)> selected =
				new();
			(int Layer, int Y, int X) previous = (-1, -1, -1);
			int previousEnd = -1;
			foreach(VoxelAreaMaskSpan span in
				collection.MaskSpans) {
				if(span.Layer < 0 || span.Layer >= LayerCount ||
					span.Y < 0 || span.Y >= collection.Height ||
					span.X < 0 || span.X >= collection.Width ||
					span.Length <= 0 ||
					span.Length > collection.Width - span.X) {
					throw new InvalidDataException(
						"Area asset collection contains an invalid mask span."
					);
				}
				var current = (span.Layer, span.Y, span.X);
				if(current.CompareTo(previous) <= 0) {
					throw new InvalidDataException(
						"Area asset collection mask spans must be in canonical layer/row/column order."
					);
				}
				if(current.Layer == previous.Layer &&
					current.Y == previous.Y &&
					span.X <= previousEnd) {
					throw new InvalidDataException(
						"Area asset collection mask spans must be merged and non-overlapping."
					);
				}
				previous = current;
				previousEnd = span.X + span.Length;
				for(int x = span.X;
					x < span.X + span.Length;
					x++) {
					var key = (span.Layer, x, span.Y);
					if(!available.Contains(key) ||
						!selected.Add(key)) {
						throw new InvalidDataException(
							"Area asset collection mask selects an unavailable or duplicate pixel."
						);
					}
				}
			}
		}
	}
}
