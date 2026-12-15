using System;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		private void OnDisplaceChanged(double value)
		{
			if(_updatingTransformPresentation) {
				return;
			}
			ApplyTileTransformValue(
				Math.Clamp(value, -64.0, 64.0),
				TileNumericProperty.Displace
			);
		}

		private void OnWeightChanged(double value)
		{
			if(_updatingTransformPresentation) {
				return;
			}
			ApplyTileTransformValue(
				Math.Clamp(value, 0.0, 64.0),
				TileNumericProperty.Weight
			);
		}

		private void OnDepthMultiplierChanged(double value)
		{
			if(_updatingTransformPresentation) {
				return;
			}
			ApplyTileTransformValue(
				Math.Clamp(value, 0.01, 64.0),
				TileNumericProperty.DepthMultiplier
			);
		}

		private void OnDensityChanged(int value)
		{
			if(_updatingTransformPresentation) {
				return;
			}
			ApplyTileTransformValue(
				Math.Clamp(value, 1, 4),
				TileNumericProperty.Density
			);
		}

		private void OnRandomnessChanged(double value)
		{
			if(_updatingTransformPresentation) {
				return;
			}
			ApplyTileTransformValue(
				Math.Clamp(value, 0.0, 64.0),
				TileNumericProperty.Randomness
			);
		}

		private void ApplyTileTransformValue(
			double value,
			TileNumericProperty property
		)
		{
			if(_activeTransformSignatures.Count == 0) {
				return;
			}
			int changedCount = 0;
			foreach(UInt64 signature in
				_activeTransformSignatures) {
				VoxelAreaTileAsset asset = _assets[signature];
				double current = property switch {
					TileNumericProperty.Weight => asset.Weight,
					TileNumericProperty.DepthMultiplier => asset.DepthMultiplier,
					TileNumericProperty.Density => asset.Density,
					TileNumericProperty.Randomness => asset.Randomness,
					_ => asset.Displace
				};
				if(Math.Abs(current - value) < 0.000001) {
					continue;
				}
				switch(property) {
					case TileNumericProperty.Weight:
						asset.Weight = value;
						break;
					case TileNumericProperty.DepthMultiplier:
						asset.DepthMultiplier = value;
						break;
					case TileNumericProperty.Density:
						asset.Density = (int)Math.Round(value);
						break;
					case TileNumericProperty.Randomness:
						asset.Randomness = value;
						break;
					default:
						asset.Displace = value;
						break;
				}
				UpdateTransformDirty(asset);
				asset.TransformPreviewPending = true;
				_pendingPreview.Add(signature);
				changedCount++;
			}
			if(changedCount == 0) {
				return;
			}
			string propertyName = property switch {
				TileNumericProperty.Weight => "weight",
				TileNumericProperty.DepthMultiplier => "max depth multiplier",
				TileNumericProperty.Density => "density",
				TileNumericProperty.Randomness => "randomness",
				_ => "displace"
			};
			string previewDescription = property switch {
				TileNumericProperty.Weight => "additional height",
				TileNumericProperty.DepthMultiplier => "bump depth scale",
				TileNumericProperty.Density => "voxel density",
				TileNumericProperty.Randomness => "random height",
				_ => "Z displacement"
			};
			TileTransformStatus =
				$"{_activeTransformSignatures.Count} tiles in {ActiveLayerName} - " +
				$"{propertyName} {value:0.##}";
			UpdateDirtyStatus();
			Status =
				$"Previewing {previewDescription} {value:0.##} on {changedCount} shared 8x8 tiles from {ActiveLayerName} in the selected area.";
		}

		// Kept internal until the editor receives a visual 8x8 mask tool.
		// Coordinates are relative cell indexes inside the selected area.
		internal bool SetTileTransformMaskCell(
			int layer,
			int column,
			int row,
			bool selected
		)
		{
			if(!_transformSelectionMask.SetCellSelected(
				layer,
				column,
				row,
				selected
			)) {
				return false;
			}
			UpdateTileTransformPresentation();
			return true;
		}

		internal bool SetTileTransformMaskLayer(
			int layer,
			bool selected
		)
		{
			if(!_transformSelectionMask.SetLayerSelected(
				layer,
				selected
			)) {
				return false;
			}
			UpdateTileTransformPresentation();
			return true;
		}

	}
}
