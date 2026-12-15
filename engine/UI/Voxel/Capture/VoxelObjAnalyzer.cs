using Mesen.Interop;
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Text;

namespace Mesen.Voxel
{
	public enum VoxelCanonicalTransform
	{
		None,
		FlipX,
		FlipY,
		FlipXY
	}

	public sealed class VoxelObjObservation
	{
		public byte OamIndex { get; init; }
		public byte Palette { get; init; }
		public byte Priority { get; init; }
		public int X { get; init; }
		public int Y { get; init; }
		public int Width { get; init; }
		public int Height { get; init; }
		public int PixelCount { get; init; }
		public string Signature { get; init; } = "";
		public VoxelCanonicalTransform CanonicalTransform { get; init; }
		public byte[] CanonicalPixels { get; init; } = Array.Empty<byte>();
		public UInt16[] CanonicalRgb555 { get; init; } = Array.Empty<UInt16>();

		public string Bounds => $"{X},{Y} {Width}x{Height}";
		public string Transform => CanonicalTransform switch {
			VoxelCanonicalTransform.FlipX => "flip-x",
			VoxelCanonicalTransform.FlipY => "flip-y",
			VoxelCanonicalTransform.FlipXY => "flip-xy",
			_ => "none"
		};

		public string AsciiPreview
		{
			get
			{
				const string symbols = ".123456789ABCDEF";
				StringBuilder output = new StringBuilder((Width + Environment.NewLine.Length) * Height);
				for(int y = 0; y < Height; y++) {
					for(int x = 0; x < Width; x++) {
						byte color = CanonicalPixels[y * Width + x];
						output.Append(color < symbols.Length ? symbols[color] : '#');
					}
					if(y + 1 < Height) {
						output.AppendLine();
					}
				}
				return output.ToString();
			}
		}
	}

	public static class VoxelObjAnalyzer
	{
		private const int OamEntryCount = 128;

		public static List<VoxelObjObservation> Analyze(
			SnesVoxelFrameInfo frame,
			ReadOnlySpan<SnesVoxelObjPixel> framePixels
		)
		{
			return Analyze(frame, framePixels, ReadOnlySpan<UInt16>.Empty);
		}

		public static List<VoxelObjObservation> Analyze(
			SnesVoxelFrameInfo frame,
			ReadOnlySpan<SnesVoxelObjPixel> framePixels,
			ReadOnlySpan<UInt16> objColors
		)
		{
			int width = checked((int)frame.Width);
			int height = checked((int)frame.Height);
			int pixelCount = checked((int)frame.PixelCount);
			if(width <= 0 || height <= 0 || pixelCount != width * height || pixelCount > framePixels.Length) {
				throw new ArgumentException("Invalid SNES voxel frame dimensions.", nameof(frame));
			}
			bool hasObjColors = objColors.Length >= pixelCount;

			int[] minX = new int[OamEntryCount];
			int[] minY = new int[OamEntryCount];
			int[] maxX = new int[OamEntryCount];
			int[] maxY = new int[OamEntryCount];
			int[] opaqueCounts = new int[OamEntryCount];
			byte[] palettes = new byte[OamEntryCount];
			byte[] priorities = new byte[OamEntryCount];
			Array.Fill(minX, int.MaxValue);
			Array.Fill(minY, int.MaxValue);

			for(int index = 0; index < pixelCount; index++) {
				SnesVoxelObjPixel pixel = framePixels[index];
				if(!pixel.IsOpaque || pixel.OamIndex >= OamEntryCount) {
					continue;
				}

				int x = index % width;
				int y = index / width;
				int oam = pixel.OamIndex;
				if(opaqueCounts[oam] == 0) {
					palettes[oam] = pixel.Palette;
					priorities[oam] = pixel.Priority;
				}
				opaqueCounts[oam]++;
				minX[oam] = Math.Min(minX[oam], x);
				minY[oam] = Math.Min(minY[oam], y);
				maxX[oam] = Math.Max(maxX[oam], x);
				maxY[oam] = Math.Max(maxY[oam], y);
			}

			byte[][] visiblePixels = new byte[OamEntryCount][];
			UInt16[][] visibleColors = new UInt16[OamEntryCount][];
			for(int oam = 0; oam < OamEntryCount; oam++) {
				if(opaqueCounts[oam] > 0) {
					int objectWidth = maxX[oam] - minX[oam] + 1;
					int objectHeight = maxY[oam] - minY[oam] + 1;
					visiblePixels[oam] = new byte[objectWidth * objectHeight];
					visibleColors[oam] = hasObjColors ? new UInt16[objectWidth * objectHeight] : Array.Empty<UInt16>();
				}
			}

			for(int index = 0; index < pixelCount; index++) {
				SnesVoxelObjPixel pixel = framePixels[index];
				if(!pixel.IsOpaque || pixel.OamIndex >= OamEntryCount) {
					continue;
				}

				int oam = pixel.OamIndex;
				int objectWidth = maxX[oam] - minX[oam] + 1;
				int x = index % width - minX[oam];
				int y = index / width - minY[oam];
				visiblePixels[oam][y * objectWidth + x] = pixel.ColorIndex;
				if(hasObjColors) {
					visibleColors[oam][y * objectWidth + x] = objColors[index];
				}
			}

			List<VoxelObjObservation> observations = new List<VoxelObjObservation>();
			for(int oam = 0; oam < OamEntryCount; oam++) {
				if(opaqueCounts[oam] == 0) {
					continue;
				}

				int objectWidth = maxX[oam] - minX[oam] + 1;
				int objectHeight = maxY[oam] - minY[oam] + 1;
				(byte[] canonicalPixels, VoxelCanonicalTransform transform) = Canonicalize(
					visiblePixels[oam],
					objectWidth,
					objectHeight
				);
				UInt16[] canonicalColors = hasObjColors
					? TransformColors(visibleColors[oam], objectWidth, objectHeight, transform)
					: Array.Empty<UInt16>();

				observations.Add(new VoxelObjObservation() {
					OamIndex = (byte)oam,
					Palette = palettes[oam],
					Priority = priorities[oam],
					X = minX[oam],
					Y = minY[oam],
					Width = objectWidth,
					Height = objectHeight,
					PixelCount = opaqueCounts[oam],
					Signature = ComputeSignature(canonicalPixels, objectWidth, objectHeight),
					CanonicalTransform = transform,
					CanonicalPixels = canonicalPixels,
					CanonicalRgb555 = canonicalColors
				});
			}

			return observations;
		}

		public static List<VoxelObjObservation> AnalyzeHardwareSprites(
			SnesVoxelFrameInfo frame,
			ReadOnlySpan<SnesVoxelHardwareSprite> sprites,
			ReadOnlySpan<byte> canonicalPixels,
			ReadOnlySpan<UInt16> canonicalColors
		)
		{
			if(frame.PixelStride != 32 || frame.Width > sprites.Length ||
				frame.PixelCount > canonicalPixels.Length || frame.PixelCount > canonicalColors.Length) {
				throw new ArgumentException("Invalid HardwareSprite capture ABI.", nameof(frame));
			}

			List<VoxelObjObservation> observations = new List<VoxelObjObservation>();
			for(int index = 0; index < (int)frame.Width; index++) {
				SnesVoxelHardwareSprite sprite = sprites[index];
				if(sprite.Observed == 0 || sprite.Signature == 0 || sprite.Width == 0 || sprite.Height == 0 ||
					sprite.PixelCount != sprite.Width * sprite.Height || sprite.CanonicalTransform > 3 ||
					sprite.PixelOffset > frame.PixelCount || sprite.PixelCount > frame.PixelCount - sprite.PixelOffset) {
					continue;
				}

				byte[] pixels = canonicalPixels.Slice((int)sprite.PixelOffset, sprite.PixelCount).ToArray();
				UInt16[] colors = canonicalColors.Slice((int)sprite.PixelOffset, sprite.PixelCount).ToArray();
				observations.Add(new VoxelObjObservation() {
					OamIndex = sprite.OamIndex,
					Palette = sprite.Palette,
					Priority = sprite.Priority,
					X = sprite.X,
					Y = sprite.Y,
					Width = sprite.Width,
					Height = sprite.Height,
					PixelCount = sprite.OpaquePixelCount,
					Signature = $"xxh64-v1:{sprite.Signature:x16}",
					CanonicalTransform = (VoxelCanonicalTransform)sprite.CanonicalTransform,
					CanonicalPixels = pixels,
					CanonicalRgb555 = colors
				});
			}
			return observations;
		}

		public static string ComputeSignature(ReadOnlySpan<byte> canonicalPixels, int width, int height)
		{
			if(width <= 0 || height <= 0 || canonicalPixels.Length != width * height || width > UInt16.MaxValue || height > UInt16.MaxValue) {
				throw new ArgumentException("Invalid canonical OBJ dimensions.");
			}

			byte[] payload = new byte[5 + canonicalPixels.Length];
			payload[0] = 1;
			BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(1, 2), (UInt16)width);
			BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(3, 2), (UInt16)height);
			canonicalPixels.CopyTo(payload.AsSpan(5));
			return "xxh64-v1:" + XxHash64.Hash(payload).ToString("x16");
		}

		private static (byte[] Pixels, VoxelCanonicalTransform Transform) Canonicalize(
			byte[] source,
			int width,
			int height
		)
		{
			byte[] best = Transform(source, width, height, VoxelCanonicalTransform.None);
			VoxelCanonicalTransform bestTransform = VoxelCanonicalTransform.None;

			for(VoxelCanonicalTransform transform = VoxelCanonicalTransform.FlipX; transform <= VoxelCanonicalTransform.FlipXY; transform++) {
				byte[] candidate = Transform(source, width, height, transform);
				if(Compare(candidate, best) < 0) {
					best = candidate;
					bestTransform = transform;
				}
			}

			return (best, bestTransform);
		}

		private static byte[] Transform(byte[] source, int width, int height, VoxelCanonicalTransform transform)
		{
			byte[] output = new byte[source.Length];
			bool flipX = transform == VoxelCanonicalTransform.FlipX || transform == VoxelCanonicalTransform.FlipXY;
			bool flipY = transform == VoxelCanonicalTransform.FlipY || transform == VoxelCanonicalTransform.FlipXY;
			for(int y = 0; y < height; y++) {
				int sourceY = flipY ? height - y - 1 : y;
				for(int x = 0; x < width; x++) {
					int sourceX = flipX ? width - x - 1 : x;
					output[y * width + x] = source[sourceY * width + sourceX];
				}
			}
			return output;
		}

		private static UInt16[] TransformColors(UInt16[] source, int width, int height, VoxelCanonicalTransform transform)
		{
			UInt16[] output = new UInt16[source.Length];
			bool flipX = transform == VoxelCanonicalTransform.FlipX || transform == VoxelCanonicalTransform.FlipXY;
			bool flipY = transform == VoxelCanonicalTransform.FlipY || transform == VoxelCanonicalTransform.FlipXY;
			for(int y = 0; y < height; y++) {
				int sourceY = flipY ? height - y - 1 : y;
				for(int x = 0; x < width; x++) {
					int sourceX = flipX ? width - x - 1 : x;
					output[y * width + x] = source[sourceY * width + sourceX];
				}
			}
			return output;
		}

		private static int Compare(ReadOnlySpan<byte> left, ReadOnlySpan<byte> right)
		{
			for(int i = 0; i < left.Length; i++) {
				int comparison = left[i].CompareTo(right[i]);
				if(comparison != 0) {
					return comparison;
				}
			}
			return 0;
		}
	}

	public static class XxHash64
	{
		private const UInt64 Prime1 = 11400714785074694791UL;
		private const UInt64 Prime2 = 14029467366897019727UL;
		private const UInt64 Prime3 = 1609587929392839161UL;
		private const UInt64 Prime4 = 9650029242287828579UL;
		private const UInt64 Prime5 = 2870177450012600261UL;

		public static UInt64 Hash(ReadOnlySpan<byte> data, UInt64 seed = 0)
		{
			int offset = 0;
			UInt64 hash;
			if(data.Length >= 32) {
				UInt64 v1 = seed + Prime1 + Prime2;
				UInt64 v2 = seed + Prime2;
				UInt64 v3 = seed;
				UInt64 v4 = seed - Prime1;

				int limit = data.Length - 32;
				do {
					v1 = Round(v1, BinaryPrimitives.ReadUInt64LittleEndian(data.Slice(offset, 8)));
					offset += 8;
					v2 = Round(v2, BinaryPrimitives.ReadUInt64LittleEndian(data.Slice(offset, 8)));
					offset += 8;
					v3 = Round(v3, BinaryPrimitives.ReadUInt64LittleEndian(data.Slice(offset, 8)));
					offset += 8;
					v4 = Round(v4, BinaryPrimitives.ReadUInt64LittleEndian(data.Slice(offset, 8)));
					offset += 8;
				} while(offset <= limit);

				hash = RotateLeft(v1, 1) + RotateLeft(v2, 7) + RotateLeft(v3, 12) + RotateLeft(v4, 18);
				hash = MergeRound(hash, v1);
				hash = MergeRound(hash, v2);
				hash = MergeRound(hash, v3);
				hash = MergeRound(hash, v4);
			} else {
				hash = seed + Prime5;
			}

			hash += (UInt64)data.Length;
			while(offset <= data.Length - 8) {
				UInt64 lane = Round(0, BinaryPrimitives.ReadUInt64LittleEndian(data.Slice(offset, 8)));
				hash ^= lane;
				hash = RotateLeft(hash, 27) * Prime1 + Prime4;
				offset += 8;
			}

			if(offset <= data.Length - 4) {
				hash ^= BinaryPrimitives.ReadUInt32LittleEndian(data.Slice(offset, 4)) * Prime1;
				hash = RotateLeft(hash, 23) * Prime2 + Prime3;
				offset += 4;
			}

			while(offset < data.Length) {
				hash ^= data[offset] * Prime5;
				hash = RotateLeft(hash, 11) * Prime1;
				offset++;
			}

			hash ^= hash >> 33;
			hash *= Prime2;
			hash ^= hash >> 29;
			hash *= Prime3;
			hash ^= hash >> 32;
			return hash;
		}

		private static UInt64 Round(UInt64 accumulator, UInt64 lane)
		{
			accumulator += lane * Prime2;
			accumulator = RotateLeft(accumulator, 31);
			return accumulator * Prime1;
		}

		private static UInt64 MergeRound(UInt64 accumulator, UInt64 value)
		{
			accumulator ^= Round(0, value);
			return accumulator * Prime1 + Prime4;
		}

		private static UInt64 RotateLeft(UInt64 value, int count)
		{
			return (value << count) | (value >> (64 - count));
		}
	}
}
