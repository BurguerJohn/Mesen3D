using Mesen.Voxel;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public void Save()
		{
			if(IsProceduralPreviewActive) {
				Status =
					"Apply or Cancel the procedural preview before saving.";
				return;
			}
			FinishValueAdjustmentSession();
			CommitEditTransaction();
			FlushLivePreview(true);
			VoxelAreaTileAsset[] dirty =
				_assets.Values.
					Where(asset => asset.Dirty).
					ToArray();
			if(dirty.Length == 0) {
				Status = "No voxel changes to save.";
				return;
			}
			try {
				int savedMapCount = 0;
				int savedTransformCount = 0;
				int savedModelCount = 0;
				foreach(VoxelAreaTileAsset asset in dirty) {
					List<VoxelAreaPaintChannel> savedChannels = new();
					foreach(VoxelAreaPaintChannel channel
						in Enum.GetValues<
							VoxelAreaPaintChannel
						>()) {
						if(!asset.IsDirty(channel)) {
							continue;
						}
						byte[] values =
							asset.GetValues(channel);
						VoxelBumpMapWriter.WriteAtomic(
							asset.GetPath(channel),
							8,
							8,
							(x, y) =>
								values[y * 8 + x]
						);
						Array.Copy(
							values,
							asset.GetSavedValues(
								channel
							),
							64
						);
						asset.SetDirty(channel, false);
						savedChannels.Add(channel);
						savedMapCount++;
					}
					if(savedChannels.Count > 0 || asset.TransformDirty || asset.ModelDirty) {
						VoxelElementMetadata metadata =
							JsonSerializer.Deserialize(
								File.ReadAllText(
									asset.ManifestPath
								),
								VoxelJsonSerializerContext.
									Default.
									VoxelElementMetadata
							) ?? throw new InvalidDataException(
								$"Empty element manifest: {asset.ManifestPath}"
							);
						VoxelElementMetadataSchema.UpgradeBackgroundTile(metadata);
						metadata.Properties ??= new VoxelTilePropertyOverrides();
						foreach(VoxelAreaPaintChannel channel in savedChannels) {
							string relativePath = GetElementRelativeMapPath(asset, channel);
							switch(channel) {
								case VoxelAreaPaintChannel.Luminosity:
									metadata.Properties.EmissionMap = relativePath;
									break;
								case VoxelAreaPaintChannel.Reflection:
									metadata.Properties.ReflectionMap = relativePath;
									break;
								default:
									metadata.Properties.Bumpmap = relativePath;
									break;
							}
						}
						if(asset.TransformDirty) {
							metadata.Properties.HasPivot = asset.HasPivot;
							metadata.Properties.Pivot = asset.HasPivot
								? new[] { asset.PivotX, asset.PivotY }
								: null;
							metadata.Properties.Rotation = asset.HasPivot ? asset.PivotRotation : 0.0;
							metadata.Properties.Displace = asset.Displace;
							metadata.Properties.Weight = asset.Weight;
							metadata.Properties.DepthMultiplier = asset.DepthMultiplier;
							metadata.Properties.SoftEdges = asset.SoftEdges;
							metadata.Properties.Density = asset.Density;
							metadata.Properties.Randomness = asset.Randomness;
						}
						if(asset.ModelDirty) {
							metadata.Properties.Model3d = CloneModelReference(asset.Model3d);
						}
						WriteElementMetadataAtomic(
							asset.ManifestPath,
							metadata
						);
						if(asset.TransformDirty) {
							asset.SavedHasPivot = asset.HasPivot;
							asset.SavedPivotX = asset.PivotX;
							asset.SavedPivotY = asset.PivotY;
							asset.SavedPivotRotation = asset.PivotRotation;
							asset.SavedDisplace = asset.Displace;
							asset.SavedWeight = asset.Weight;
							asset.SavedDepthMultiplier = asset.DepthMultiplier;
							asset.SavedSoftEdges = asset.SoftEdges;
							asset.SavedDensity = asset.Density;
							asset.SavedRandomness = asset.Randomness;
							asset.TransformDirty = false;
							asset.TransformPreviewPending = false;
							savedTransformCount++;
						}
						if(asset.ModelDirty) {
							asset.SavedModel3d = CloneModelReference(asset.Model3d);
							asset.ModelDirty = false;
							savedModelCount++;
						}
					}
				}
				Status =
					$"Saved {savedMapCount} maps, {savedTransformCount} tile transforms, and {savedModelCount} model slices across {dirty.Length} shared 8x8 tiles. The same incremental preview publication remains active; offset and dispersion returned to zero.";
				UpdateDirtyStatus();
				ClearEditHistory();
			} catch(Exception ex) {
				Status =
					$"Unable to save maps: {ex.Message}";
			}
		}

		public void Revert()
		{
			CancelProceduralPreview();
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			foreach(VoxelAreaTileAsset asset in
				_assets.Values.Where(asset => asset.Dirty)) {
				foreach(VoxelAreaPaintChannel channel
					in Enum.GetValues<
						VoxelAreaPaintChannel
					>()) {
					if(!asset.IsDirty(channel)) {
						continue;
					}
					Array.Copy(
						asset.GetSavedValues(channel),
						asset.GetValues(channel),
						64
					);
					asset.SetDirty(channel, false);
				}
				if(asset.TransformDirty) {
					asset.HasPivot =
						asset.SavedHasPivot;
					asset.PivotX =
						asset.SavedPivotX;
					asset.PivotY =
						asset.SavedPivotY;
					asset.PivotRotation =
						asset.SavedPivotRotation;
					asset.Displace =
						asset.SavedDisplace;
					asset.Weight =
						asset.SavedWeight;
					asset.DepthMultiplier =
						asset.SavedDepthMultiplier;
					asset.SoftEdges =
						asset.SavedSoftEdges;
					asset.Density =
						asset.SavedDensity;
					asset.Randomness =
						asset.SavedRandomness;
					asset.TransformDirty = false;
					asset.TransformPreviewPending =
						false;
				}
				if(asset.ModelDirty) {
					asset.Model3d = CloneModelReference(asset.SavedModel3d);
					asset.ModelDirty = false;
				}
			}
			if(_activePivotSignatures.Count > 0) {
				double restoredRotation =
					_activePivotSignatures.
						Select(signature =>
							_assets[signature].
								PivotRotation
						).
						FirstOrDefault();
				UpdatePivotPresentation(
					restoredRotation
				);
			}
			UpdateTileTransformPresentation();
			UpdateModelPresentation();
			_pendingPreview.Clear();
			VoxelProfileNativeBridge.ApplyForCurrentRom();
			foreach(VoxelAreaTileAsset asset in
				_assets.Values) {
				asset.ClearPreviewPending();
			}
			RefreshActiveBumpBitmap();
			UpdateDirtyStatus();
			ClearEditHistory();
			Status =
				"Unsaved map, tile-transform, and model-slice changes were reverted.";
		}

	}
}
