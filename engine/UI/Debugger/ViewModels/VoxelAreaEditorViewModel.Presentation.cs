using Mesen.Voxel;
using System;
using System.IO;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public void SetEditableLayer(int layerIndex)
		{
			if(layerIndex < 0 ||
				layerIndex >= Layers.Count) {
				return;
			}
			CancelProceduralPreview();
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			ClearActivePivotBatch();
			_activeLayerIndex = layerIndex;
			_transformSelectionMask.SelectOnlyLayer(
				layerIndex
			);
			foreach(VoxelAreaLayerViewModel layer in Layers) {
				layer.Editable =
					layer.Index == layerIndex;
			}
			UpdateActiveLayerPresentation();
			UpdatePixelMaskStatus();
			if(HasModel3d &&
				(ShowModelGhost || IsModelViewActive)) {
				QueueMissingModelGhostLoads();
			}
			RefreshActiveBumpBitmap();
			Status =
				$"{Layers[layerIndex].Name} is the editable layer.";
		}

		public void SetPaintChannel(
			int channelIndex
		)
		{
			CancelProceduralPreview();
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			if(channelIndex == 3) {
				IsModelViewActive = true;
				IsBumpChannelActive = false;
				ActivePaintChannelTitle =
					"3D model ghost (alignment view)";
				if(HasModel3d) {
					QueueMissingModelGhostLoads();
					Status =
						$"Aligning the 3D model on {ActiveLayerName}. Painting is disabled in this view.";
				} else {
					Status =
						$"No 3D model is assigned to the selected tiles on {ActiveLayerName}.";
				}
				RefreshActiveBumpBitmap();
				return;
			}
			VoxelAreaPaintChannel channel =
				(VoxelAreaPaintChannel)Math.Clamp(
					channelIndex,
					(int)VoxelAreaPaintChannel.Bump,
					(int)VoxelAreaPaintChannel.Reflection
				);
			IsModelViewActive = false;
			_activePaintChannel = channel;
			IsBumpChannelActive =
				channel == VoxelAreaPaintChannel.Bump;
			ActivePaintChannelTitle =
				$"{GetChannelName(channel)} map (paint here)";
			RefreshActiveBumpBitmap();
			Status =
				$"Painting {GetChannelName(channel).ToLowerInvariant()} on {ActiveLayerName}.";
		}

		private static string GetChannelName(
			VoxelAreaPaintChannel channel
		)
		{
			return channel switch {
				VoxelAreaPaintChannel.Luminosity =>
					"Luminosity",
				VoxelAreaPaintChannel.Reflection =>
					"Reflection",
				_ => "Bump"
			};
		}

		private void UpdateActiveLayerPresentation()
		{
			VoxelAreaLayerViewModel layer =
				Layers[_activeLayerIndex];
			ActiveLayerName = layer.Name;
			ActiveBumpBitmap = layer.BumpBitmap;
			ActiveLayerTileCount = layer.TileCount;
			UpdateTileTransformPresentation();
			UpdateModelPresentation();
		}

		private void UpdateTileTransformPresentation()
		{
			_activeTransformSignatures.Clear();
			if(_selection.Width > 0 &&
				_selection.Height > 0) {
				for(int layer = 0;
					layer < LayerCount;
					layer++) {
					ForEachSelectionPixel(
						layer,
						(x, y, pixel) => {
							if(_transformSelectionMask.
									IsPixelSelected(
										layer,
										x,
										y
									) &&
								pixel.IsAvailable &&
								_assets.ContainsKey(
									pixel.TileSignature
								)) {
								_activeTransformSignatures.Add(
									pixel.TileSignature
								);
							}
						}
					);
				}
			}
			HasActiveTileTransforms =
				_activeTransformSignatures.Count > 0;
			_updatingTransformPresentation = true;
			if(!HasActiveTileTransforms) {
				Displace = 0.0;
				Weight = 0.0;
				DepthMultiplier = 1.0;
				SoftEdgesSelected = false;
				Density = 1;
				Randomness = 0.0;
				TileTransformStatus =
					"No shared tiles selected";
			} else {
				VoxelAreaTileAsset first = _assets[
					_activeTransformSignatures.First()
				];
				bool mixedDisplace =
					_activeTransformSignatures.Any(
						signature => Math.Abs(
							_assets[signature].Displace -
								first.Displace
						) > 0.000001
					);
				bool mixedWeight =
					_activeTransformSignatures.Any(
						signature => Math.Abs(
							_assets[signature].Weight -
								first.Weight
						) > 0.000001
					);
				bool mixedDepthMultiplier =
					_activeTransformSignatures.Any(
						signature => Math.Abs(
							_assets[signature].DepthMultiplier -
								first.DepthMultiplier
						) > 0.000001
					);
				bool mixedDensity =
					_activeTransformSignatures.Any(
						signature =>
							_assets[signature].Density !=
								first.Density
					);
				bool mixedSoftEdges =
					_activeTransformSignatures.Any(
						signature => _assets[signature].SoftEdges != first.SoftEdges
					);
				bool mixedRandomness =
					_activeTransformSignatures.Any(
						signature => Math.Abs(
							_assets[signature].Randomness -
								first.Randomness
						) > 0.000001
					);
				Displace = mixedDisplace
					? 0.0
					: first.Displace;
				Weight = mixedWeight
					? 0.0
					: first.Weight;
				DepthMultiplier = mixedDepthMultiplier
					? 1.0
					: first.DepthMultiplier;
				SoftEdgesSelected = mixedSoftEdges
					? false
					: first.SoftEdges;
				Density = mixedDensity
					? 1
					: first.Density;
				Randomness = mixedRandomness
					? 0.0
					: first.Randomness;
				TileTransformStatus =
					$"{_activeTransformSignatures.Count} tiles in {ActiveLayerName}" +
					(
						mixedDisplace || mixedWeight || mixedDepthMultiplier || mixedSoftEdges ||
							mixedDensity || mixedRandomness
							? " (mixed values; moving a slider unifies that value)"
							: ""
					);
			}
			_updatingTransformPresentation = false;
		}

		private void UpdateModelPresentation()
		{
			VoxelModelSliceReference? reference = _activeTransformSignatures.
				Select(signature => _assets[signature].Model3d).
				FirstOrDefault(model => model != null);
			_updatingModelPresentation = true;
			try {
				HasModel3d = reference != null;
				if(reference == null) {
					ModelMoveArmed = false;
					_modelMoveStart = null;
				}
				ModelTranslationX = reference?.Translation.ElementAtOrDefault(0) ?? 0.0;
				ModelTranslationY = reference?.Translation.ElementAtOrDefault(1) ?? 0.0;
				ModelTranslationZ = reference?.Translation.ElementAtOrDefault(2) ?? 0.0;
				ModelRotationX = reference?.RotationDegrees.ElementAtOrDefault(0) ?? 0.0;
				ModelRotationY = reference?.RotationDegrees.ElementAtOrDefault(1) ?? 0.0;
				ModelRotationZ = reference?.RotationDegrees.ElementAtOrDefault(2) ?? 0.0;
				ModelScale = reference?.Scale ?? 1.0;
				Model3dStatus = reference == null
					? "No GLB assigned"
					: $"{Path.GetFileName(reference.Asset)} · {_activeTransformSignatures.Count(signature => _assets[signature].Model3d != null)} shared slices";
			} finally {
				_updatingModelPresentation = false;
			}
			QueueActiveBitmapRefresh();
		}

		private void OnModelTransformChanged()
		{
			if(_updatingModelPresentation || !HasModel3d ||
				!double.IsFinite(ModelTranslationX) || !double.IsFinite(ModelTranslationY) ||
				!double.IsFinite(ModelTranslationZ) || !double.IsFinite(ModelRotationX) ||
				!double.IsFinite(ModelRotationY) || !double.IsFinite(ModelRotationZ) ||
				!double.IsFinite(ModelScale)) {
				return;
			}
			double scale = Math.Clamp(ModelScale, 0.0001, 4096.0);
			foreach(UInt64 signature in _activeTransformSignatures) {
				VoxelAreaTileAsset asset = _assets[signature];
				if(asset.Model3d == null) {
					continue;
				}
				asset.Model3d.Translation = new[] {
					ModelTranslationX, ModelTranslationY, ModelTranslationZ
				};
				asset.Model3d.RotationDegrees = new[] {
					ModelRotationX, ModelRotationY, ModelRotationZ
				};
				asset.Model3d.Scale = scale;
				UpdateModelDirty(asset);
			}
			QueueModelPreview();
			QueueActiveBitmapRefresh();
			UpdateDirtyStatus();
		}

	}
}
