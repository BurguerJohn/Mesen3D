using Mesen.Interop;
using Mesen.Voxel;
using System;
using System.Diagnostics;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public void FlushLivePreviewNow()
		{
			FlushLivePreview(true);
		}

		private void FlushLivePreview(
			bool force = false
		)
		{
			if(_pendingPreview.Count == 0 ||
				(!force &&
					DateTime.UtcNow < _nextPreviewUtc) ||
				_profile == null) {
				return;
			}
			_nextPreviewUtc =
				DateTime.UtcNow.AddMilliseconds(
					LivePreviewIntervalMs
				);
			_previewFlushCount++;
			Stopwatch stopwatch = Stopwatch.StartNew();
			_previewBatch.Clear();
			_previewBatch.AddRange(_pendingPreview);
			_pendingPreview.Clear();
			if(!VoxelApi.BeginGpuTileAssetUpdate()) {
				foreach(UInt64 signature in _previewBatch) {
					_pendingPreview.Add(signature);
				}
				_previewUploadFailureCount++;
				return;
			}
			bool batchCommitted = false;
			try {
			foreach(UInt64 signature in _previewBatch) {
				if(!_assets.TryGetValue(
					signature,
					out VoxelAreaTileAsset? asset
				)) {
					continue;
				}
				if(VoxelCompiledSurfaceCompiler.RuntimeEnabled &&
					(asset.BumpPreviewPending ||
					asset.TransformPreviewPending) &&
					!VoxelApi.ConfigureVoxelBgTileFaceMasks(
						signature,
						8,
						8,
						UnoptimizedPreviewFaceMasks,
						64
					)) {
					_previewUploadFailureCount++;
				}
				if(asset.BumpPreviewPending) {
					for(int index = 0;
						index < asset.PreviewDepths.Length;
						index++) {
						asset.PreviewDepths[index] =
							VoxelBumpMapLoader.
								MapGrayscaleToDepth(
									GetEffectiveMapValue(
										asset,
										VoxelAreaPaintChannel.Bump,
										index
									),
									asset.MinDepth,
									asset.MaxDepth
								);
					}
					if(VoxelApi.ConfigureVoxelBgTileBumpMap(
						signature,
						8,
						8,
						asset.PreviewDepths,
						64
					)) {
						asset.BumpPreviewPending = false;
						_previewBumpUploadCount++;
					} else {
						asset.BumpPreviewPending = false;
						_previewUploadFailureCount++;
					}
				}
				if(asset.MaterialPreviewPending) {
					for(int index = 0;
						index < asset.PreviewMaterials.Length;
						index++) {
						asset.PreviewMaterials[index] =
							GetEffectiveMapValue(
								asset,
								VoxelAreaPaintChannel.Reflection,
								index
							) |
							((UInt32)GetEffectiveMapValue(
								asset,
								VoxelAreaPaintChannel.Luminosity,
								index
							) << 8) |
							((UInt32)asset.Roughness <<
								16);
					}
					if(VoxelApi.
						ConfigureVoxelBgTileMaterialMap(
							signature,
							8,
							8,
							asset.PreviewMaterials,
							64
						)) {
						asset.MaterialPreviewPending = false;
						_previewMaterialUploadCount++;
					} else {
						asset.MaterialPreviewPending = false;
						_previewUploadFailureCount++;
					}
				}
				if(asset.TransformPreviewPending) {
					if(VoxelApi.ConfigureVoxelBgTileTransform(
						signature,
						(Single)asset.PivotX,
						(Single)asset.PivotY,
						(Single)asset.PivotRotation,
						asset.HasPivot,
						(Single)asset.Displace,
						(Single)asset.Weight,
						(Single)asset.DepthMultiplier,
						asset.SoftEdges,
						(UInt32)asset.Density,
						(Single)asset.Randomness
					)) {
						asset.TransformPreviewPending = false;
						_previewTransformUploadCount++;
					} else {
						asset.TransformPreviewPending = false;
						_previewUploadFailureCount++;
					}
				}
				if(asset.ModelPreviewPending) {
					try {
						VoxelModelSliceReference? reference = asset.Model3d;
						bool configured;
						if(reference == null) {
							configured = VoxelApi.ConfigureVoxelBgTileModel(
								signature, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1
							);
						} else {
							VoxelGlbModel model = LoadPreviewModel(reference);
							if(!_uploadedPreviewModelAssets.Contains(model.AssetId)) {
								configured = VoxelApi.ConfigureVoxelModelAsset(
									model.AssetId,
									model.Vertices,
									(UInt32)model.Vertices.Length,
									(UInt32)model.TextureWidth,
									(UInt32)model.TextureHeight,
									model.TextureRgba,
									(UInt32)model.TextureRgba.Length
								);
								if(configured) {
									_uploadedPreviewModelAssets.Add(model.AssetId);
								}
							} else {
								configured = true;
							}
							configured = configured && VoxelApi.ConfigureVoxelBgTileModel(
								signature,
								model.AssetId,
								(Single)reference.ClipOffset[0],
								(Single)reference.ClipOffset[1],
								(Single)reference.Translation[0],
								(Single)reference.Translation[1],
								(Single)reference.Translation[2],
								(Single)reference.RotationDegrees[0],
								(Single)reference.RotationDegrees[1],
								(Single)reference.RotationDegrees[2],
								(Single)reference.Scale
							);
						}
						if(configured) {
							asset.ModelPreviewPending = false;
						} else {
							asset.ModelPreviewPending = false;
							_previewUploadFailureCount++;
						}
					} catch(Exception ex) {
						asset.ModelPreviewPending = false;
						_previewUploadFailureCount++;
						Status = $"Unable to preview GLB: {ex.Message}";
					}
				}
				if(asset.HasPreviewPending) {
					_pendingPreview.Add(signature);
				}
			}
			} finally {
				batchCommitted = VoxelApi.CommitGpuTileAssetUpdate();
			}
			if(!batchCommitted) {
				_previewUploadFailureCount++;
				foreach(UInt64 signature in _previewBatch) {
					if(_assets.TryGetValue(signature, out VoxelAreaTileAsset? asset)) {
						asset.BumpPreviewPending = true;
						asset.MaterialPreviewPending = true;
						asset.TransformPreviewPending = true;
						asset.ModelPreviewPending = true;
						_pendingPreview.Add(signature);
					}
				}
			}
			stopwatch.Stop();
			_lastPreviewFlushMilliseconds =
				stopwatch.Elapsed.TotalMilliseconds;
			_maxPreviewFlushMilliseconds = Math.Max(
				_maxPreviewFlushMilliseconds,
				_lastPreviewFlushMilliseconds
			);
		}

	}
}
