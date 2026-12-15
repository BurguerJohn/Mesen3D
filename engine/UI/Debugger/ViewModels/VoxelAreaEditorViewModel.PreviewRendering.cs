using Avalonia;
using Avalonia.Media.Imaging;
using Mesen.Interop;
using Mesen.Utilities;
using Mesen.Voxel;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		private void BuildCapturePreviewBitmaps()
		{
			ReplaceLayerBitmaps(capturePreview: true);
		}

		private unsafe void RefreshCapturePreviewBitmap(
			VoxelAreaLayerViewModel layer
		)
		{
			using DynamicBitmapLock bitmap =
				layer.BumpBitmap.Lock();
			UInt32* destination =
				(UInt32*)bitmap.FrameBuffer.Address;
			for(int index = 0;
				index < _selection.Width *
					_selection.Height;
				index++) {
				destination[index] = 0xFF181818U;
			}
			ForEachSelectionPixel(
				layer.Index,
				(x, y, pixel) => {
					if(pixel.IsAvailable) {
						destination[
							y * _selection.Width + x
						] = ConvertRgb555(
							pixel.Color
						);
					}
				}
			);
		}

		private void BuildLayerBitmaps()
		{
			ReplaceLayerBitmaps(capturePreview: false);
		}

		private void ReplaceLayerBitmaps(
			bool capturePreview
		)
		{
			DynamicBitmap[] replacements =
				new DynamicBitmap[Layers.Count];
			int createdCount = 0;
			try {
				for(int index = 0;
					index < replacements.Length;
					index++) {
					replacements[index] =
						VoxelAreaLayerViewModel.CreateBitmap(
							_selection.Width,
							_selection.Height
						);
					createdCount++;
				}
			} catch {
				for(int index = 0;
					index < createdCount;
					index++) {
					replacements[index].Dispose();
				}
				throw;
			}

			DynamicBitmap[] previous = Layers.
				Select(layer => layer.BumpBitmap).
				ToArray();
			for(int index = 0;
				index < Layers.Count;
				index++) {
				Layers[index].BumpBitmap =
					replacements[index];
				Layers[index].TileCount =
					GetLayerTileCount(
						Layers[index].Index
					);
			}
			_estimatedBitmapBytes =
				(long)_selection.Width *
				_selection.Height * 4L *
				Layers.Count;
			_bitmapReplacementCount +=
				Layers.Count;
			UpdateActiveLayerPresentation();
			try {
				if(capturePreview) {
					RefreshCapturePreviewBitmap(
						Layers[_activeLayerIndex]
					);
				} else {
					RefreshBumpBitmap(
						Layers[_activeLayerIndex]
					);
				}
				_activeBitmapRefreshPending = false;
			} finally {
				DisposeBitmaps(previous);
			}
		}

		private int GetLayerTileCount(int layer)
		{
			HashSet<UInt64> signatures = new();
			ForEachSelectionPixel(
				layer,
				(_, _, pixel) => {
					if(pixel.IsAvailable) {
						signatures.Add(
							pixel.TileSignature
						);
					}
				}
			);
			return signatures.Count;
		}

		private unsafe void RefreshBumpBitmap(
			VoxelAreaLayerViewModel layer
		)
		{
			using DynamicBitmapLock bitmap =
				layer.BumpBitmap.Lock();
			UInt32* destination =
				(UInt32*)bitmap.FrameBuffer.Address;
			for(int index = 0;
				index < _selection.Width *
					_selection.Height;
				index++) {
				destination[index] = 0xFF181818U;
			}
			ForEachSelectionPixel(
				layer.Index,
				(x, y, pixel) => {
					if(!pixel.IsAvailable ||
						!_assets.TryGetValue(
							pixel.TileSignature,
							out VoxelAreaTileAsset?
								asset
						)) {
						return;
					}
					int uvX = pixel.Uv & 0x07;
					int uvY = (pixel.Uv >> 4) & 0x07;
					if(uvX >= 8 || uvY >= 8) {
						return;
					}
					byte gray = GetEffectiveMapValue(
						asset,
						_activePaintChannel,
						uvY * 8 + uvX
					);
					UInt32 bumpColor =
						0xFF000000U |
						(UInt32)(gray << 16) |
						(UInt32)(gray << 8) |
						gray;
					UInt32 color = bumpColor;
					if(ShowTextureOverlay) {
						color = BlendColors(
							bumpColor,
							ConvertRgb555(
								pixel.Color
							),
							TextureOverlayOpacity
						);
					}
					if(layer.Index == _activeLayerIndex &&
						IsMaskEditMode) {
						if(!IsPaintPixelSelected(layer.Index, x, y)) {
							color = BlendColors(
								color,
								0xFF101018U,
								72
							);
						} else if(IsPixelMaskBoundary(layer.Index, x, y)) {
							color = BlendColors(
								color,
								0xFF00E5FFU,
								38
							);
						}
					}
					destination[
						y * _selection.Width + x
					] = color;
				}
			);
			if(layer.Index == _activeLayerIndex) {
				DrawModelGhost(destination);
			}
			if(layer.Index == _activeLayerIndex &&
				_batchPivotPosition.HasValue) {
				PixelPoint pivot =
					_batchPivotPosition.Value;
				if(pivot.X >= 0 &&
					pivot.Y >= 0 &&
					pivot.X < _selection.Width &&
					pivot.Y < _selection.Height) {
					// One marker represents the pivot of the complete
					// edited assembly; individual tiles store only their
					// relative distance to this point.
					destination[
						pivot.Y *
							_selection.Width +
						pivot.X
					] = 0xFFFF00FFU;
				}
			}
		}

		private unsafe void DrawModelGhost(UInt32* destination)
		{
			if((!IsModelViewActive && !ShowModelGhost) ||
				ModelGhostOpacity <= 0 || !HasModel3d ||
				_selection.Width <= 0 || _selection.Height <= 0) {
				return;
			}
			Dictionary<UInt64, HashSet<(int X, int Y, bool FlipX, bool FlipY)>> occurrences =
				CollectSelectedTileOccurrences();
			bool[] ghostPixels = new bool[checked(_selection.Width * _selection.Height)];
			HashSet<(
				string Sha256,
				double OriginX,
				double OriginY,
				bool FlipX,
				bool FlipY
			)> renderedAssemblies = new();
			foreach(UInt64 signature in _activeTransformSignatures.OrderBy(value => value)) {
				if(!_assets.TryGetValue(signature, out VoxelAreaTileAsset? asset) ||
					asset.Model3d == null ||
					!occurrences.TryGetValue(signature, out HashSet<(int X, int Y, bool FlipX, bool FlipY)>? positions) ||
					!TryGetCachedPreviewModel(asset.Model3d, out VoxelGlbModel? model) ||
					model == null) {
					continue;
				}
				var first = positions
					.OrderBy(value => value.Y)
					.ThenBy(value => value.X)
					.ThenBy(value => value.FlipY)
					.ThenBy(value => value.FlipX)
					.First();
				double originX = first.X - asset.Model3d.ClipOffset[0];
				double originY = first.Y - asset.Model3d.ClipOffset[1];
				if(!renderedAssemblies.Add((
					model.Sha256,
					originX,
					originY,
					first.FlipX,
					first.FlipY
				))) {
					continue;
				}

				double rx = asset.Model3d.RotationDegrees[0] * Math.PI / 180.0;
				double ry = asset.Model3d.RotationDegrees[1] * Math.PI / 180.0;
				double rz = asset.Model3d.RotationDegrees[2] * Math.PI / 180.0;
				double sx = Math.Sin(rx), cx = Math.Cos(rx);
				double sy = Math.Sin(ry), cy = Math.Cos(ry);
				double sz = Math.Sin(rz), cz = Math.Cos(rz);
				double r00 = cz * cy;
				double r01 = cz * sy * sx - sz * cx;
				double r02 = cz * sy * cx + sz * sx;
				double r10 = sz * cy;
				double r11 = sz * sy * sx + cz * cx;
				double r12 = sz * sy * cx - cz * sx;
				double scale = asset.Model3d.Scale;
				double translateX = originX + asset.Model3d.Translation[0];
				double translateY = originY + asset.Model3d.Translation[1];
				(double X, double Y) project(VoxelGlbVertex source)
				{
					double x = translateX +
						scale * (r00 * source.X + r01 * source.Y + r02 * source.Z);
					double y = translateY +
						scale * (r10 * source.X + r11 * source.Y + r12 * source.Z);
					if(first.FlipX) {
						x = 2.0 * (first.X + 4.0) - x;
					}
					if(first.FlipY) {
						y = 2.0 * (first.Y + 4.0) - y;
					}
					return (x, y);
				}
				for(int vertex = 0; vertex + 2 < model.Vertices.Length; vertex += 3) {
					(double X, double Y) point0 = project(model.Vertices[vertex]);
					(double X, double Y) point1 = project(model.Vertices[vertex + 1]);
					(double X, double Y) point2 = project(model.Vertices[vertex + 2]);
					MarkGhostLine(ghostPixels, _selection.Width, _selection.Height, point0, point1);
					MarkGhostLine(ghostPixels, _selection.Width, _selection.Height, point1, point2);
					MarkGhostLine(ghostPixels, _selection.Width, _selection.Height, point2, point0);
				}
			}
			for(int index = 0; index < ghostPixels.Length; index++) {
				if(ghostPixels[index]) {
					destination[index] = BlendColors(
						destination[index],
						0xFF00E5FFU,
						ModelGhostOpacity
					);
				}
			}
		}

		private bool TryGetCachedPreviewModel(
			VoxelModelSliceReference reference,
			out VoxelGlbModel? model
		)
		{
			if(_previewGlbModel != null && string.Equals(
				_previewGlbModel.Sha256,
				reference.Sha256,
				StringComparison.OrdinalIgnoreCase
			)) {
				model = _previewGlbModel;
				return true;
			}
			return _previewGlbModels.TryGetValue(reference.Sha256, out model);
		}

		private static void MarkGhostLine(
			bool[] pixels,
			int width,
			int height,
			(double X, double Y) start,
			(double X, double Y) end
		)
		{
			double x0 = start.X;
			double y0 = start.Y;
			double x1 = end.X;
			double y1 = end.Y;
			if(!TryClipGhostLine(ref x0, ref y0, ref x1, ref y1, width, height)) {
				return;
			}
			int ix0 = Math.Clamp((int)Math.Round(x0), 0, width - 1);
			int iy0 = Math.Clamp((int)Math.Round(y0), 0, height - 1);
			int ix1 = Math.Clamp((int)Math.Round(x1), 0, width - 1);
			int iy1 = Math.Clamp((int)Math.Round(y1), 0, height - 1);
			int dx = Math.Abs(ix1 - ix0);
			int sx = ix0 < ix1 ? 1 : -1;
			int dy = -Math.Abs(iy1 - iy0);
			int sy = iy0 < iy1 ? 1 : -1;
			int error = dx + dy;
			while(true) {
				pixels[iy0 * width + ix0] = true;
				if(ix0 == ix1 && iy0 == iy1) {
					break;
				}
				int doubled = error * 2;
				if(doubled >= dy) {
					error += dy;
					ix0 += sx;
				}
				if(doubled <= dx) {
					error += dx;
					iy0 += sy;
				}
			}
		}

		private static bool TryClipGhostLine(
			ref double x0,
			ref double y0,
			ref double x1,
			ref double y1,
			int width,
			int height
		)
		{
			if(!double.IsFinite(x0) || !double.IsFinite(y0) ||
				!double.IsFinite(x1) || !double.IsFinite(y1)) {
				return false;
			}
			double dx = x1 - x0;
			double dy = y1 - y0;
			double enter = 0.0;
			double leave = 1.0;
			bool clip(double p, double q)
			{
				if(Math.Abs(p) < 0.000000000001) {
					return q >= 0.0;
				}
				double ratio = q / p;
				if(p < 0.0) {
					if(ratio > leave) return false;
					enter = Math.Max(enter, ratio);
				} else {
					if(ratio < enter) return false;
					leave = Math.Min(leave, ratio);
				}
				return true;
			}
			if(!clip(-dx, x0) || !clip(dx, width - 1.0 - x0) ||
				!clip(-dy, y0) || !clip(dy, height - 1.0 - y0)) {
				return false;
			}
			double originalX = x0;
			double originalY = y0;
			x0 = originalX + enter * dx;
			y0 = originalY + enter * dy;
			x1 = originalX + leave * dx;
			y1 = originalY + leave * dy;
			return true;
		}

		private void RefreshActiveBumpBitmap()
		{
			_activeBitmapRefreshPending = false;
			if(_selection.Width <= 0 ||
				_selection.Height <= 0 ||
				_activeLayerIndex < 0 ||
				_activeLayerIndex >= Layers.Count) {
				return;
			}
			long started = Stopwatch.GetTimestamp();
			if(_capturePreviewOnly) {
				RefreshCapturePreviewBitmap(
					Layers[_activeLayerIndex]
				);
			} else {
				RefreshBumpBitmap(
					Layers[_activeLayerIndex]
				);
			}
			_lastBitmapRefreshMilliseconds =
				(Stopwatch.GetTimestamp() - started) *
				1000.0 / Stopwatch.Frequency;
			_maxBitmapRefreshMilliseconds = Math.Max(
				_maxBitmapRefreshMilliseconds,
				_lastBitmapRefreshMilliseconds
			);
			_bitmapRefreshCount++;
		}

		private void QueueActiveBitmapRefresh()
		{
			_activeBitmapRefreshPending = true;
		}

	}
}
