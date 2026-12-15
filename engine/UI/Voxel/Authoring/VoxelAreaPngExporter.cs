using Mesen.Interop;
using SkiaSharp;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace Mesen.Voxel
{
	public sealed class VoxelAreaPngExportResult
	{
		public required string Path { get; init; }
		public required int Width { get; init; }
		public required int Height { get; init; }
		public required int OpaquePixelCount { get; init; }
	}

	// Writes local authoring captures only. These files can contain ROM-derived
	// artwork and therefore live under the ignored prints/ workspace directory.
	public static class VoxelAreaPngExporter
	{
		public static string GetDefaultPrintsRoot()
		{
			DirectoryInfo? directory = new(
				Path.GetFullPath(AppContext.BaseDirectory)
			);
			for(int depth = 0;
				directory != null && depth < 8;
				depth++, directory = directory.Parent) {
				if(File.Exists(Path.Combine(
					directory.FullName,
					"Mesen.sln"
				))) {
					return Path.Combine(
						directory.FullName,
						"prints"
					);
				}
			}
			return Path.Combine(
				Path.GetFullPath(AppContext.BaseDirectory),
				"prints"
			);
		}

		public static VoxelAreaPngExportResult Export(
			string printsRoot,
			string romSha256,
			DateTime timestamp,
			int width,
			int height,
			IReadOnlyList<SnesVoxelAuthoringPixel> pixels,
			IReadOnlyList<bool> selected
		)
		{
			ArgumentException.ThrowIfNullOrWhiteSpace(printsRoot);
			ArgumentException.ThrowIfNullOrWhiteSpace(romSha256);
			ArgumentNullException.ThrowIfNull(pixels);
			ArgumentNullException.ThrowIfNull(selected);
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(
					width <= 0 ? nameof(width) : nameof(height),
					"The selected area must have a positive size."
				);
			}
			int pixelCount = checked(width * height);
			if(pixels.Count != pixelCount ||
				selected.Count != pixelCount) {
				throw new ArgumentException(
					"The captured pixels and selection mask must match the selected area."
				);
			}
			string normalizedHash = romSha256.Trim().ToLowerInvariant();
			if(normalizedHash.Length != 64 ||
				normalizedHash.Any(character =>
					!Uri.IsHexDigit(character)
				)) {
				throw new ArgumentException(
					"The active ROM does not have a valid SHA-256 identity.",
					nameof(romSha256)
				);
			}

			int left = width;
			int top = height;
			int right = -1;
			int bottom = -1;
			int opaquePixelCount = 0;
			for(int y = 0; y < height; y++) {
				for(int x = 0; x < width; x++) {
					int index = y * width + x;
					if(!selected[index] ||
						!pixels[index].IsAvailable) {
						continue;
					}
					left = Math.Min(left, x);
					top = Math.Min(top, y);
					right = Math.Max(right, x);
					bottom = Math.Max(bottom, y);
					opaquePixelCount++;
				}
			}
			if(opaquePixelCount == 0) {
				throw new InvalidOperationException(
					"The active layer and pixel mask contain no captured pixels to export."
				);
			}

			int outputWidth = right - left + 1;
			int outputHeight = bottom - top + 1;
			using SKBitmap bitmap = new(
				outputWidth,
				outputHeight,
				SKColorType.Rgba8888,
				SKAlphaType.Unpremul
			);
			bitmap.Erase(SKColors.Transparent);
			for(int y = top; y <= bottom; y++) {
				for(int x = left; x <= right; x++) {
					int index = y * width + x;
					if(!selected[index] ||
						!pixels[index].IsAvailable) {
						continue;
					}
					bitmap.SetPixel(
						x - left,
						y - top,
						ConvertRgb555(pixels[index].Color)
					);
				}
			}

			string outputDirectory = Path.Combine(
				Path.GetFullPath(printsRoot),
				normalizedHash
			);
			Directory.CreateDirectory(outputDirectory);
			string stem = timestamp.ToString(
				"yyyy-MM-dd_HH-mm-ss",
				CultureInfo.InvariantCulture
			);
			using SKImage image = SKImage.FromBitmap(bitmap);
			using SKData png = image.Encode(
				SKEncodedImageFormat.Png,
				100
			);
			for(int suffix = 0; suffix < 10000; suffix++) {
				string fileName = suffix == 0
					? $"{stem}.png"
					: $"{stem}_{suffix:000}.png";
				string outputPath = Path.Combine(
					outputDirectory,
					fileName
				);
				try {
					using FileStream output = new(
						outputPath,
						FileMode.CreateNew,
						FileAccess.Write,
						FileShare.Read
					);
					png.SaveTo(output);
					return new VoxelAreaPngExportResult {
						Path = outputPath,
						Width = outputWidth,
						Height = outputHeight,
						OpaquePixelCount = opaquePixelCount
					};
				} catch(IOException) when(File.Exists(outputPath)) {
					// Multiple exports within the same second get a stable suffix
					// and never overwrite a previous local capture.
				}
			}
			throw new IOException(
				"Unable to allocate a unique PNG filename for this second."
			);
		}

		private static SKColor ConvertRgb555(UInt16 color)
		{
			byte red = (byte)((color & 0x1F) * 255 / 31);
			byte green = (byte)(((color >> 5) & 0x1F) * 255 / 31);
			byte blue = (byte)(((color >> 10) & 0x1F) * 255 / 31);
			return new SKColor(red, green, blue, Byte.MaxValue);
		}
	}
}
