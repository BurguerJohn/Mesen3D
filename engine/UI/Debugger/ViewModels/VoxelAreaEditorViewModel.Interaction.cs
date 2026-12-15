using Avalonia;
using Mesen.Interop;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public Rect GetBrushPreviewRect(
			PixelPoint position
		)
		{
			PixelRect bounds =
				GetBrushBounds(position);
			return new Rect(
				bounds.X,
				bounds.Y,
				bounds.Width,
				bounds.Height
			);
		}

		public Rect? GetPointerPreviewRect(
			PixelPoint position
		)
		{
			if(_canvasAreaSelectionArmed) {
				PixelPoint first =
					_firstPoint ?? position;
				int left =
					Math.Min(
						first.X,
						position.X
					) / 8 * 8;
				int top =
					Math.Min(
						first.Y,
						position.Y
					) / 8 * 8;
				int right = Math.Min(
					_selection.Width,
					(
						Math.Max(
							first.X,
							position.X
						) / 8 + 1
					) * 8
				);
				int bottom = Math.Min(
					_selection.Height,
					(
						Math.Max(
							first.Y,
							position.Y
						) / 8 + 1
					) * 8
				);
				return new Rect(
					left,
					top,
					Math.Max(1, right - left),
					Math.Max(1, bottom - top)
				);
			}
			if(IsModelViewActive && !PivotPlacementArmed) {
				return null;
			}
			if(IsMaskEditMode && !PivotPlacementArmed) {
				return GetMaskPointerPreviewRect(position);
			}
			return PivotPlacementArmed
				? new Rect(position.X, position.Y, 1, 1)
				: GetBrushPreviewRect(position);
		}

		public void BeginPivotPlacement()
		{
			EndRelativePaintSession();
			PivotPlacementArmed = true;
			Status =
				"Pivot tool armed. Click a pixel in the editable map.";
		}

		public bool TryPlacePivot(
			PixelPoint position
		)
		{
			if(!PivotPlacementArmed) {
				return false;
			}
			if(position.X < 0 ||
				position.Y < 0 ||
				position.X >= _selection.Width ||
				position.Y >= _selection.Height) {
				Status =
					"The pivot must be placed inside the edited map.";
				return true;
			}
			double rotation = Math.Clamp(
				PivotRotation,
				0.0,
				1.0
			);
			Dictionary<
				UInt64,
				(double PivotX, double PivotY)
			> relativePivots =
				GetEditableTileRelativePivots(
					position
				);
			if(relativePivots.Count == 0) {
				Status =
					"The editable layer contains no reusable 8x8 tiles.";
				return true;
			}
			_activePivotSignatures.Clear();
			foreach(KeyValuePair<
				UInt64,
				(double PivotX, double PivotY)
			> entry in relativePivots) {
				VoxelAreaTileAsset batchAsset =
					_assets[entry.Key];
				batchAsset.HasPivot = true;
				batchAsset.PivotX =
					entry.Value.PivotX;
				batchAsset.PivotY =
					entry.Value.PivotY;
				batchAsset.PivotRotation =
					rotation;
				UpdateTransformDirty(batchAsset);
				batchAsset.TransformPreviewPending =
					true;
				_activePivotSignatures.Add(
					entry.Key
				);
				_pendingPreview.Add(entry.Key);
			}
			_batchPivotPosition = position;
			PivotPlacementArmed = false;
			UpdatePivotPresentation(
				rotation
			);
			RefreshActiveBumpBitmap();
			UpdateDirtyStatus();
			Status =
				$"One assembly pivot placed at canvas ({position.X + 0.5:0.0}, {position.Y + 0.5:0.0}); {relativePivots.Count} shared 8x8 assets store their distance to it.";
			return true;
		}

		private void OnPivotRotationChanged(
			double value
		)
		{
			if(_updatingPivotPresentation ||
				_activePivotSignatures.Count == 0) {
				return;
			}
			double rotation = Math.Clamp(
				value,
				0.0,
				1.0
			);
			int changedCount = 0;
			foreach(UInt64 signature in
				_activePivotSignatures) {
				if(!_assets.TryGetValue(
					signature,
					out VoxelAreaTileAsset? asset
				) ||
					!asset.HasPivot ||
					Math.Abs(
						asset.PivotRotation -
							rotation
					) < 0.000001) {
					continue;
				}
				asset.PivotRotation = rotation;
				UpdateTransformDirty(asset);
				asset.TransformPreviewPending = true;
				_pendingPreview.Add(signature);
				changedCount++;
			}
			if(changedCount == 0) {
				return;
			}
			PivotStatus =
				$"{_activePivotSignatures.Count} tiles - +{rotation * 90.0:0.#} degrees";
			UpdateDirtyStatus();
		}

		private void UpdatePivotPresentation(
			double rotation
		)
		{
			_updatingPivotPresentation = true;
			HasActivePivot =
				_activePivotSignatures.Count > 0;
			PivotRotation =
				HasActivePivot
					? rotation
					: 0.0;
			PivotStatus = HasActivePivot
				? $"{_activePivotSignatures.Count} tiles - +{rotation * 90.0:0.#} degrees"
				: "No pivot batch selected";
			_updatingPivotPresentation = false;
		}

		private void ClearActivePivotBatch()
		{
			_activePivotSignatures.Clear();
			_batchPivotPosition = null;
			PivotPlacementArmed = false;
			UpdatePivotPresentation(0.0);
		}

		private Dictionary<
			UInt64,
			(double PivotX, double PivotY)
		> GetEditableTileRelativePivots(
			PixelPoint pivotPosition
		)
		{
			Dictionary<
				UInt64,
				(
					double PivotX,
					double PivotY,
					double DistanceSquared
				)
			> candidates = new();
			double canvasPivotX =
				pivotPosition.X + 0.5;
			double canvasPivotY =
				pivotPosition.Y + 0.5;
			ForEachSelectionPixel(
				_activeLayerIndex,
				(x, y, pixel) => {
					if(pixel.IsAvailable &&
						_assets.ContainsKey(
							pixel.TileSignature
						)) {
						int canonicalX =
							pixel.Uv & 0x07;
						int canonicalY =
							(pixel.Uv >> 4) & 0x07;
						bool flipX =
							(pixel.Uv & 0x08) != 0;
						bool flipY =
							(pixel.Uv & 0x80) != 0;
						int displayedX = flipX
							? 7 - canonicalX
							: canonicalX;
						int displayedY = flipY
							? 7 - canonicalY
							: canonicalY;
						double tileOriginX =
							x - displayedX;
						double tileOriginY =
							y - displayedY;
						double displayedPivotX =
							canvasPivotX -
								tileOriginX;
						double displayedPivotY =
							canvasPivotY -
								tileOriginY;
						double canonicalPivotX =
							flipX
								? 8.0 -
									displayedPivotX
								: displayedPivotX;
						double canonicalPivotY =
							flipY
								? 8.0 -
									displayedPivotY
								: displayedPivotY;
						double deltaX =
							canvasPivotX -
								(tileOriginX + 4.0);
						double deltaY =
							canvasPivotY -
								(tileOriginY + 4.0);
						double distanceSquared =
							deltaX * deltaX +
							deltaY * deltaY;
						if(!candidates.TryGetValue(
							pixel.TileSignature,
							out var existing
						) ||
							distanceSquared <
								existing.
									DistanceSquared) {
							candidates[
								pixel.TileSignature
							] = (
								canonicalPivotX,
								canonicalPivotY,
								distanceSquared
							);
						}
					}
				}
			);
			return candidates.ToDictionary(
				pair => pair.Key,
				pair => (
					pair.Value.PivotX,
					pair.Value.PivotY
				)
			);
		}

		private static void UpdateTransformDirty(
			VoxelAreaTileAsset asset
		)
		{
			asset.TransformDirty =
				asset.HasPivot !=
					asset.SavedHasPivot ||
				Math.Abs(
					asset.PivotX -
						asset.SavedPivotX
				) > 0.000001 ||
				Math.Abs(
					asset.PivotY -
						asset.SavedPivotY
				) > 0.000001 ||
				Math.Abs(
					asset.PivotRotation -
						asset.SavedPivotRotation
				) > 0.000001 ||
				Math.Abs(
					asset.Displace -
						asset.SavedDisplace
				) > 0.000001 ||
				Math.Abs(
					asset.Weight -
						asset.SavedWeight
				) > 0.000001 ||
				Math.Abs(
					asset.DepthMultiplier -
						asset.SavedDepthMultiplier
				) > 0.000001 ||
				asset.SoftEdges != asset.SavedSoftEdges ||
				asset.Density != asset.SavedDensity ||
				Math.Abs(
					asset.Randomness -
						asset.SavedRandomness
				) > 0.000001;
		}

		private PixelRect GetBrushBounds(
			PixelPoint position
		)
		{
			int size = Math.Clamp(
				BrushSize,
				1,
				16
			);
			int start = -(size - 1) / 2;
			int left = Math.Clamp(
				position.X + start,
				0,
				_selection.Width
			);
			int top = Math.Clamp(
				position.Y + start,
				0,
				_selection.Height
			);
			int right = Math.Clamp(
				position.X + start + size,
				0,
				_selection.Width
			);
			int bottom = Math.Clamp(
				position.Y + start + size,
				0,
				_selection.Height
			);
			return new PixelRect(
				left,
				top,
				Math.Max(0, right - left),
				Math.Max(0, bottom - top)
			);
		}

		private bool PaintPixel(
			int layer,
			int x,
			int y
		)
		{
			if(!TryGetSelectedAssetPixel(
				layer,
				x,
				y,
				out VoxelAreaTileAsset asset,
				out int index
			)) {
				return false;
			}
			byte gray =
				(byte)Math.Clamp(
					BrushGray,
					0,
					255
				);
			return SetAssetPixel(
				asset,
				index,
				gray
			);
		}

		private bool TryGetAssetPixel(
			int layer,
			int x,
			int y,
			out VoxelAreaTileAsset asset,
			out int index
		)
		{
			asset = null!;
			index = 0;
			if(_capturePreviewOnly ||
				x < 0 || y < 0 ||
				x >= _selection.Width ||
				y >= _selection.Height) {
				return false;
			}
			SnesVoxelAuthoringPixel pixel =
				_snapshotLayers[layer][
					(_selection.Y + y) *
						CaptureWidth +
					_selection.X + x
				];
			if(!pixel.IsAvailable ||
				!_assets.TryGetValue(
					pixel.TileSignature,
					out VoxelAreaTileAsset? foundAsset
				)) {
				return false;
			}
			int uvX = pixel.Uv & 0x07;
			int uvY = (pixel.Uv >> 4) & 0x07;
			if(uvX >= 8 || uvY >= 8) {
				return false;
			}
			asset = foundAsset;
			index = uvY * 8 + uvX;
			return true;
		}

		private bool SetAssetPixel(
			VoxelAreaTileAsset asset,
			int index,
			byte gray
		)
		{
			if(IsModelViewActive) {
				return false;
			}
			byte[] values = asset.GetValues(
				_activePaintChannel
			);
			byte before = values[index];
			if(before == gray) {
				return false;
			}
			RecordMapEdit(
				asset,
				_activePaintChannel,
				index,
				before,
				gray
			);
			values[index] = gray;
			_editedTexelCount++;
			UpdateMapDirty(asset, _activePaintChannel);
			asset.SetPreviewPending(
				_activePaintChannel,
				true
			);
			_pendingPreview.Add(asset.Signature);
			return true;
		}

		private static void UpdateMapDirty(
			VoxelAreaTileAsset asset,
			VoxelAreaPaintChannel channel
		)
		{
			asset.SetDirty(
				channel,
				!asset.GetValues(channel).AsSpan().
					SequenceEqual(
						asset.GetSavedValues(channel)
					)
			);
		}

	}
}
