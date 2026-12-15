using Avalonia;
using Mesen.Voxel;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public void PaintActive(PixelPoint position)
		{
			if(IsModelViewActive || IsMaskEditMode) {
				return;
			}
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			VoxelAreaLayerViewModel layer =
				Layers[_activeLayerIndex];
			if(!layer.Editable ||
				_selection.Width == 0 ||
				position.X < 0 ||
				position.Y < 0 ||
				position.X >= _selection.Width ||
				position.Y >= _selection.Height) {
				return;
			}
			bool ownsTransaction = BeginEditTransaction(
				"Brush stroke"
			);
			PixelRect bounds =
				GetBrushBounds(position);
			bool changed = false;
			for(int y = bounds.Y;
				y < bounds.Bottom;
				y++) {
				for(int x = bounds.X;
					x < bounds.Right;
					x++) {
					changed |= PaintPixel(
						layer.Index,
						x,
						y
					);
				}
			}
			if(changed) {
				QueueActiveBitmapRefresh();
				UpdateDirtyStatus();
			}
			if(ownsTransaction) {
				CommitEditTransaction();
			}
		}

		public void BeginRelativePaintSession()
		{
			if(_relativePaintSessionActive) {
				return;
			}
			_relativePaintSessionActive = true;
			_relativePaintedPixels.Clear();
		}

		public void EndRelativePaintSession()
		{
			_relativePaintSessionActive = false;
			_relativePaintedPixels.Clear();
		}

		public void PaintRelativeActive(
			PixelPoint position,
			int direction
		)
		{
			if(IsModelViewActive || IsMaskEditMode || direction == 0) {
				return;
			}
			FinishValueAdjustmentSession();
			BeginRelativePaintSession();
			VoxelAreaLayerViewModel layer =
				Layers[_activeLayerIndex];
			if(!layer.Editable ||
				_selection.Width == 0 ||
				position.X < 0 ||
				position.Y < 0 ||
				position.X >= _selection.Width ||
				position.Y >= _selection.Height) {
				return;
			}
			bool ownsTransaction = BeginEditTransaction(
				"Relative brush stroke"
			);
			PixelRect bounds =
				GetBrushBounds(position);
			int step = Math.Clamp(
				RelativeBrushStep,
				1,
				64
			) * Math.Sign(direction);
			int changedPixels = 0;
			for(int y = bounds.Y;
				y < bounds.Bottom;
				y++) {
				for(int x = bounds.X;
					x < bounds.Right;
					x++) {
					if(!TryGetSelectedAssetPixel(
						layer.Index,
						x,
						y,
						out VoxelAreaTileAsset asset,
						out int assetIndex
					)) {
						continue;
					}
					var key = (
						asset.Signature,
						PixelIndex: assetIndex
					);
					if(!_relativePaintedPixels.Add(
						key
					)) {
						continue;
					}
					byte[] values = asset.GetValues(
						_activePaintChannel
					);
					byte gray = (byte)Math.Clamp(
						values[assetIndex] +
							step,
						0,
						255
					);
					if(SetAssetPixel(
						asset,
						assetIndex,
						gray
					)) {
						changedPixels++;
					}
				}
			}
			if(changedPixels == 0) {
				if(ownsTransaction) {
					CommitEditTransaction();
				}
				return;
			}
			QueueActiveBitmapRefresh();
			UpdateDirtyStatus();
			Status =
				step > 0
					? $"Increased {changedPixels} shared {GetChannelName(_activePaintChannel).ToLowerInvariant()} texels by {step}."
					: $"Decreased {changedPixels} shared {GetChannelName(_activePaintChannel).ToLowerInvariant()} texels by {-step}.";
			if(ownsTransaction) {
				CommitEditTransaction();
			}
		}

		public void ApplyGradient()
		{
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			if(!TryGetGradientLayer(
				out VoxelAreaLayerViewModel layer
			)) {
				return;
			}
			VoxelGradientDirection direction =
				(VoxelGradientDirection)Math.Clamp(
					GradientDirectionIndex,
					0,
					GradientDirections.Count - 1
				);
			byte[] values = new byte[
				_selection.Width *
				_selection.Height
			];
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					values[
						y * _selection.Width + x
					] = VoxelGradient.Sample(
						x,
						y,
						_selection.Width,
						_selection.Height,
						GradientStartGray,
						GradientEndGray,
						direction,
						GradientOvalFalloff
					);
				}
			}
			ApplyGradientValues(
				layer,
				values,
				GradientOvalFalloff
					? "Oval gradient"
					: "Gradient"
			);
		}

		public void ApplyEdgeGradient()
		{
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			if(!TryGetGradientLayer(
				out VoxelAreaLayerViewModel layer
			)) {
				return;
			}
			bool[] occupied = new bool[
				_selection.Width *
				_selection.Height
			];
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					occupied[
						y * _selection.Width + x
					] = IsPaintPixelSelected(
						layer.Index, x, y
					) && TryGetAssetPixel(
						layer.Index,
						x,
						y,
						out _,
						out _
					);
				}
			}
			byte[] values =
				VoxelGradient.BuildEdgeToCenter(
					occupied,
					_selection.Width,
					_selection.Height,
					GradientStartGray,
					GradientEndGray
				);
			ApplyGradientValues(
				layer,
				values,
				"Edge-to-center gradient"
			);
		}

		public void ApplyQuadtree()
		{
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			if(!TryGetGradientLayer(
				out VoxelAreaLayerViewModel layer
			)) {
				return;
			}
			bool[] occupied = new bool[
				_selection.Width *
				_selection.Height
			];
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					int index =
						y * _selection.Width + x;
					occupied[index] =
						IsPaintPixelSelected(
							layer.Index,
							x,
							y
						) &&
						TryGetAssetPixel(
							layer.Index,
							x,
							y,
							out _,
							out _
						);
				}
			}
			byte[] values =
				VoxelGradient.BuildQuadtreeBump(
					occupied,
					_selection.Width,
					_selection.Height
				);
			ApplyGradientValues(
				layer,
				values,
				"Quadtree",
				occupied
			);
		}

		public void ApplyValueAdjustment()
		{
			OnValueAdjustmentChanged();
		}

		private void ApplyBlur(int requestedRadius)
		{
			if(_updatingBlurPresentation) {
				return;
			}
			int radius = Math.Clamp(
				requestedRadius,
				0,
				8
			);
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			if(radius == 0 ||
				!TryGetGradientLayer(
					out VoxelAreaLayerViewModel layer
				)) {
				return;
			}

			int pixelCount = checked(
				_selection.Width * _selection.Height
			);
			byte[] source = new byte[pixelCount];
			bool[] selected = new bool[pixelCount];
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					int index = y * _selection.Width + x;
					if(!IsPaintPixelSelected(
								layer.Index,
								x,
								y
							) ||
						!TryGetAssetPixel(
							layer.Index,
							x,
							y,
							out VoxelAreaTileAsset asset,
							out int assetIndex
						)) {
						continue;
					}
					source[index] = asset.GetValues(
						_activePaintChannel
					)[assetIndex];
					selected[index] = true;
				}
			}
			if(!selected.Any(value => value)) {
				Status =
					"The editable layer has no selected pixels to blur.";
				return;
			}

			byte[] blurred = VoxelBlur.Apply(
				source,
				selected,
				_selection.Width,
				_selection.Height,
				radius
			);
			ApplyGradientValues(
				layer,
				blurred,
				$"Gaussian blur radius {radius}",
				selected
			);
			FlushLivePreviewNow();
		}

		private void OnValueAdjustmentChanged()
		{
			if(_updatingValueAdjustmentPresentation ||
				IsModelViewActive) {
				return;
			}
			EndRelativePaintSession();
			int offset = Math.Clamp(
				ValueAdjustmentOffset,
				-255,
				255
			);
			double dispersionDelta =
				Double.IsFinite(ValueAdjustmentDispersion)
					? Math.Clamp(
						ValueAdjustmentDispersion,
						-1.0,
						7.0
					)
					: 0.0;
			if(_valueAdjustmentBase.Count == 0) {
				BeginEditTransaction("Map adjustment");
				Dictionary<
					(UInt64 Signature, int PixelIndex),
					VoxelAreaTileAsset
				> selectedTexels = GetSelectedTexels();
				if(selectedTexels.Count == 0) {
					Status =
						"Select an area with reusable pixels before adjusting values.";
					CommitEditTransaction();
					return;
				}
				_valueAdjustmentChannel =
					_activePaintChannel;
				long sum = 0;
				foreach(KeyValuePair<
					(UInt64 Signature, int PixelIndex),
					VoxelAreaTileAsset
				> pair in selectedTexels) {
					byte value = pair.Value.GetValues(
						_valueAdjustmentChannel
					)[pair.Key.PixelIndex];
					_valueAdjustmentBase.Add(
						pair.Key,
						value
					);
					sum += value;
				}
				_valueAdjustmentMean =
					(double)sum /
						_valueAdjustmentBase.Count;
			}

			double dispersionFactor =
				1.0 + dispersionDelta;
			HashSet<UInt64> changedAssets = new();
			foreach(KeyValuePair<
				(UInt64 Signature, int PixelIndex),
				byte
			> pair in _valueAdjustmentBase) {
				if(!_assets.TryGetValue(
					pair.Key.Signature,
					out VoxelAreaTileAsset? asset
				)) {
					continue;
				}
				byte[] values = asset.GetValues(
					_valueAdjustmentChannel
				);
				byte adjusted = VoxelValueAdjustment.Apply(
					pair.Value,
					_valueAdjustmentMean,
					offset,
					dispersionFactor
				);
				if(values[pair.Key.PixelIndex] == adjusted) {
					continue;
				}
				byte before = values[pair.Key.PixelIndex];
				RecordMapEdit(
					asset,
					_valueAdjustmentChannel,
					pair.Key.PixelIndex,
					before,
					adjusted
				);
				values[pair.Key.PixelIndex] = adjusted;
				_editedTexelCount++;
				asset.SetPreviewPending(
					_valueAdjustmentChannel,
					true
				);
				_pendingPreview.Add(asset.Signature);
				changedAssets.Add(asset.Signature);
			}
			foreach(UInt64 signature in changedAssets) {
				VoxelAreaTileAsset asset = _assets[signature];
				UpdateMapDirty(
					asset,
					_valueAdjustmentChannel
				);
			}
			QueueActiveBitmapRefresh();
			UpdateDirtyStatus();
			Status =
				$"Previewing {GetChannelName(_valueAdjustmentChannel).ToLowerInvariant()} adjustment on {_valueAdjustmentBase.Count} shared texels " +
				$"(offset {offset:+0;-0;0}, dispersion x{dispersionFactor:0.##}).";

			if(offset == 0 &&
				Math.Abs(dispersionDelta) < 0.000001) {
				CommitEditTransaction();
				_valueAdjustmentBase.Clear();
				Status =
					"Offset and dispersion returned to the unadjusted working values.";
			}
		}

		private Dictionary<
			(UInt64 Signature, int PixelIndex),
			VoxelAreaTileAsset
		> GetSelectedTexels()
		{
			Dictionary<
				(UInt64 Signature, int PixelIndex),
				VoxelAreaTileAsset
			> selectedTexels = new();
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					if(!TryGetSelectedAssetPixel(
						_activeLayerIndex,
						x,
						y,
						out VoxelAreaTileAsset asset,
						out int assetIndex
					)) {
						continue;
					}
					selectedTexels.TryAdd(
						(
							asset.Signature,
							PixelIndex: assetIndex
						),
						asset
					);
				}
			}
			return selectedTexels;
		}

		private void FinishValueAdjustmentSession()
		{
			if(_valueAdjustmentBase.Count > 0) {
				CommitEditTransaction();
			}
			_valueAdjustmentBase.Clear();
			_updatingValueAdjustmentPresentation = true;
			ValueAdjustmentOffset = 0;
			ValueAdjustmentDispersion = 0.0;
			_updatingValueAdjustmentPresentation = false;
			_updatingBlurPresentation = true;
			BlurRadius = 0;
			_updatingBlurPresentation = false;
		}

		private bool TryGetGradientLayer(
			out VoxelAreaLayerViewModel layer
		)
		{
			layer = Layers[_activeLayerIndex];
			if(IsModelViewActive) {
				Status =
					"Painting tools are disabled in the 3D model alignment view.";
				return false;
			}
			if(layer.Editable &&
				_selection.Width > 0 &&
				_selection.Height > 0) {
				return true;
			}
			Status =
				"Select an area and editable layer before applying a gradient.";
			return false;
		}

		private void ApplyGradientValues(
			VoxelAreaLayerViewModel layer,
			IReadOnlyList<byte> values,
			string gradientName,
			IReadOnlyList<bool>? applyMask = null
		)
		{
			bool ownsTransaction = BeginEditTransaction(
				gradientName
			);
			Dictionary<
				(UInt64 Signature, int PixelIndex),
				(long Sum, int Count)
			> samples = new();
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					int selectionIndex =
						y * _selection.Width + x;
					if(applyMask != null &&
						!applyMask[selectionIndex]) {
						continue;
					}
					if(!TryGetSelectedAssetPixel(
						layer.Index,
						x,
						y,
						out VoxelAreaTileAsset asset,
						out int assetIndex
					)) {
						continue;
					}
					byte gray = values[selectionIndex];
					var key = (
						asset.Signature,
						PixelIndex: assetIndex
					);
					samples.TryGetValue(
						key,
						out (long Sum, int Count)
							sample
					);
					samples[key] = (
						sample.Sum + gray,
						sample.Count + 1
					);
				}
			}
			if(samples.Count == 0) {
				Status =
					$"The editable layer has no {GetChannelName(_activePaintChannel).ToLowerInvariant()} pixels inside the selected area.";
				if(ownsTransaction) CommitEditTransaction();
				return;
			}
			int changedPixels = 0;
			HashSet<UInt64> changedAssets = new();
			bool averagedSharedPixels = false;
			foreach(KeyValuePair<
				(UInt64 Signature, int PixelIndex),
				(long Sum, int Count)
			> pair in samples) {
				if(!_assets.TryGetValue(
					pair.Key.Signature,
					out VoxelAreaTileAsset? asset
				)) {
					continue;
				}
				averagedSharedPixels |=
					pair.Value.Count > 1;
				byte gray = (byte)Math.Clamp(
					(int)Math.Round(
						(double)pair.Value.Sum /
							pair.Value.Count,
						MidpointRounding.
							AwayFromZero
					),
					0,
					255
				);
				if(SetAssetPixel(
					asset,
					pair.Key.PixelIndex,
					gray
				)) {
					changedPixels++;
					changedAssets.Add(asset.Signature);
				}
			}
			if(changedPixels == 0) {
				Status =
					$"The selected {gradientName.ToLowerInvariant()} already matches the {GetChannelName(_activePaintChannel).ToLowerInvariant()} maps.";
				if(ownsTransaction) CommitEditTransaction();
				return;
			}
			RefreshActiveBumpBitmap();
			UpdateDirtyStatus();
			Status =
				$"{gradientName} applied to {changedPixels} shared texels in " +
				$"{changedAssets.Count} {GetChannelName(_activePaintChannel).ToLowerInvariant()} maps." +
				(
					averagedSharedPixels
						? " Repeated tile uses were averaged to preserve sharing."
						: ""
				);
			if(ownsTransaction) {
				CommitEditTransaction();
			}
		}

	}
}
