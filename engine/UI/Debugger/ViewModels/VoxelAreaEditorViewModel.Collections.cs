using Avalonia;
using Mesen.Interop;
using Mesen.Voxel;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public void SaveAssetCollection()
		{
			CancelProceduralPreview();
			if(_capturePreviewOnly ||
				_canvasAreaSelectionArmed) {
				Status =
					"Choose both area corners before saving an asset collection.";
				return;
			}
			if(_selection.Width <= 0 ||
				_selection.Height <= 0) {
				Status =
					"Select an area before saving an asset collection.";
				return;
			}
			string name = AssetCollectionName.Trim();
			if(name.Length == 0) {
				Status =
					"Enter a name for the asset collection.";
				return;
			}
			VoxelAreaSavedAssetViewModel?
				existingAsset =
					SavedAssets.FirstOrDefault(asset =>
						String.Equals(
							asset.Name,
							name,
							StringComparison.
								OrdinalIgnoreCase
						)
					);
			try {
				VoxelAreaAssetCollection collection =
					new() {
						Name = name,
						FrameNumber = _latestFrame,
						X = _selection.X,
						Y = _selection.Y,
						Width = _selection.Width,
						Height = _selection.Height
					};
				for(int layer = 0;
					layer < LayerCount;
					layer++) {
					ForEachSelectionPixel(
						layer,
						(x, y, pixel) => {
							if(!pixel.IsAvailable) {
								return;
							}
							collection.Pixels.Add(
								new VoxelAreaAssetPixel {
									Layer = layer,
									X = x,
									Y = y,
									TileSignature =
										pixel.TileSignature,
									Color = pixel.Color,
									Uv = pixel.Uv,
									Priority =
										pixel.Priority,
									OamIndex =
										pixel.OamIndex
								}
							);
						}
					);
				}
				collection.MaskSpans =
					VoxelAreaAssetCollectionStorage.BuildMaskSpans(
						_selection.Width,
						_selection.Height,
						LayerCount,
						(layer, x, y) =>
							_pixelSelectionMask.IsSelected(
								layer, x, y
							) &&
							_snapshotLayers[layer][
								(_selection.Y + y) * CaptureWidth +
								_selection.X + x
							].IsAvailable
					);
				if(collection.Pixels.Count == 0) {
					Status =
						"The current area has no reusable 8x8 asset pixels to save.";
					return;
				}
				string path =
					existingAsset?.Path ??
					Path.Combine(
						GetAssetCollectionDirectory(),
						Guid.NewGuid().ToString("N") +
							".json"
					);
				VoxelAreaAssetCollectionStorage.
					SaveAtomic(path, collection);
				RefreshSavedAssets();
				SelectedSavedAsset =
					SavedAssets.FirstOrDefault(asset =>
						String.Equals(
							asset.Path,
							path,
							StringComparison.
								OrdinalIgnoreCase
						)
					);
				Status =
					$"{(existingAsset == null ? "Saved" : "Updated")} asset collection '{name}' with {collection.Pixels.Select(pixel => pixel.TileSignature).Distinct().Count()} shared tiles.";
			} catch(Exception ex) {
				Status =
					$"Unable to save asset collection: {ex.Message}";
			}
		}

		public void LoadSelectedAssetCollection()
		{
			CancelProceduralPreview();
			if(SelectedSavedAsset == null) {
				Status =
					"Choose an asset collection to load.";
				return;
			}
			try {
				VoxelAreaAssetCollection collection =
					VoxelAreaAssetCollectionStorage.Load(
						SelectedSavedAsset.Path
					);
				CancelPendingCapture();
				foreach(SnesVoxelAuthoringPixel[] layer
					in _snapshotLayers) {
					Array.Clear(layer);
				}
				foreach(VoxelAreaAssetPixel pixel in
					collection.Pixels) {
					_snapshotLayers[pixel.Layer][
						(collection.Y + pixel.Y) *
							CaptureWidth +
						collection.X + pixel.X
					] = new SnesVoxelAuthoringPixel {
						TileSignature =
							pixel.TileSignature,
						Color = pixel.Color,
						Uv = pixel.Uv,
						Priority = pixel.Priority,
						OamIndex = pixel.OamIndex
					};
				}
				_latestFrame = collection.FrameNumber;
				_latestHeight =
					collection.Y + collection.Height;
				_selection = new PixelRect(
					collection.X,
					collection.Y,
					collection.Width,
					collection.Height
				);
				_firstPoint = null;
				_canvasAreaSelectionArmed = false;
				_capturePreviewOnly = false;
				if(LoadSelection()) {
					RestorePixelMask(collection.MaskSpans);
					int modelLayer =
						FindFirstLayerWithModel();
					if(!HasModel3d && modelLayer >= 0) {
						SetEditableLayer(modelLayer);
					}
					if(HasModel3d &&
						(ShowModelGhost || IsModelViewActive)) {
						QueueMissingModelGhostLoads();
					}
					AssetCollectionName =
						collection.Name;
					Status =
						$"Loaded asset collection '{collection.Name}' at {_selection.X},{_selection.Y}.";
				}
			} catch(Exception ex) {
				Status =
					$"Unable to load asset collection: {ex.Message}";
			}
		}

		private int FindFirstLayerWithModel()
		{
			for(int layer = 0; layer < LayerCount; layer++) {
				bool found = false;
				ForEachSelectionPixel(
					layer,
					(_, _, pixel) => {
						if(!found && pixel.IsAvailable &&
							_assets.TryGetValue(
								pixel.TileSignature,
								out VoxelAreaTileAsset? asset
							) && asset.Model3d != null) {
							found = true;
						}
					}
				);
				if(found) {
					return layer;
				}
			}
			return -1;
		}

		public void DeleteSelectedAssetCollection()
		{
			if(SelectedSavedAsset == null) {
				Status =
					"Choose an asset collection to delete.";
				return;
			}
			VoxelAreaSavedAssetViewModel selected =
				SelectedSavedAsset;
			try {
				string directory =
					Path.GetFullPath(
						GetAssetCollectionDirectory()
					);
				string path =
					Path.GetFullPath(selected.Path);
				string directoryPrefix =
					directory.TrimEnd(
						Path.DirectorySeparatorChar,
						Path.AltDirectorySeparatorChar
					) +
					Path.DirectorySeparatorChar;
				if(!path.StartsWith(
					directoryPrefix,
					StringComparison.OrdinalIgnoreCase
				)) {
					throw new InvalidDataException(
						"Asset collection path is outside the collection directory."
					);
				}
				File.Delete(path);
				SelectedSavedAsset = null;
				RefreshSavedAssets();
				Status =
					$"Deleted asset collection '{selected.Name}'.";
			} catch(Exception ex) {
				Status =
					$"Unable to delete asset collection: {ex.Message}";
			}
		}

		private void RefreshSavedAssets()
		{
			SavedAssets.Clear();
			if(_profilePath.Length == 0) {
				return;
			}
			string directory =
				GetAssetCollectionDirectory();
			if(!Directory.Exists(directory)) {
				return;
			}
			List<VoxelAreaSavedAssetViewModel> assets =
				new();
			foreach(string path in Directory.EnumerateFiles(
				directory,
				"*.json",
				SearchOption.TopDirectoryOnly
			)) {
				try {
					VoxelAreaAssetCollection collection =
						VoxelAreaAssetCollectionStorage.
							Load(path);
					assets.Add(
						new VoxelAreaSavedAssetViewModel(
							path,
							collection
						)
					);
				} catch(
					Exception
				) {
					// Invalid user-authored collections remain
					// untouched on disk and are omitted from the list.
				}
			}
			foreach(VoxelAreaSavedAssetViewModel asset in
				assets.OrderBy(
					asset => asset.Name,
					StringComparer.OrdinalIgnoreCase
				)) {
				SavedAssets.Add(asset);
			}
		}

		private string GetAssetCollectionDirectory()
		{
			string profileDirectory =
				Path.GetDirectoryName(
					Path.GetFullPath(_profilePath)
				) ?? throw new InvalidDataException(
					"Voxel profile has no directory."
				);
			return Path.Combine(
				profileDirectory,
				"authoring",
				"area-assets"
			);
		}

		private void CancelPendingCapture()
		{
			_snapshotPending = false;
			if(_authoringCaptureEnabled) {
				VoxelApi.
					SetSnesVoxelAuthoringCaptureEnabled(
						false
				);
				_authoringCaptureEnabled = false;
			}
			if(_pausedByEditor &&
				EmuApi.IsPaused()) {
				EmuApi.Resume();
				_pausedByEditor = false;
			}
		}

	}
}
