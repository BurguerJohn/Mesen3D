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
		public string GetModelsDirectory()
		{
			if(string.IsNullOrWhiteSpace(_profilePath)) {
				return "";
			}
			return Path.Combine(
				Path.GetDirectoryName(Path.GetFullPath(_profilePath))!,
				"models"
			);
		}

		private IEnumerable<string> EnumerateModelSearchDirectories()
		{
			HashSet<string> yielded = new(StringComparer.OrdinalIgnoreCase);
			string profileModels = GetModelsDirectory();
			if(profileModels.Length != 0 && yielded.Add(Path.GetFullPath(profileModels))) {
				yield return profileModels;
			}

			// A source checkout commonly keeps reusable authoring assets in a
			// workspace-level models/ folder. Walk only the executable's parent
			// chain; imported data is still copied into the active ROM profile.
			DirectoryInfo? parent = new(AppContext.BaseDirectory);
			for(int depth = 0; parent != null && depth < 7; depth++, parent = parent.Parent) {
				string candidate = Path.Combine(parent.FullName, "models");
				if(yielded.Add(Path.GetFullPath(candidate))) {
					yield return candidate;
				}
			}
		}

		public bool ImportSingleModelFromProfileDirectory()
		{
			foreach(string directory in EnumerateModelSearchDirectories()) {
				if(!Directory.Exists(directory)) {
					continue;
				}
				string[] models = Directory.GetFiles(directory, "*.glb", SearchOption.TopDirectoryOnly);
				if(models.Length == 0) {
					continue;
				}
				if(models.Length > 1) {
					return FinishModelImport(
						false,
						$"The models directory contains {models.Length} GLBs: {directory}. Use Import .glb to choose one explicitly."
					);
				}
				return ImportModel3d(models[0]);
			}
			return FinishModelImport(
				false,
				$"No .glb was found. Active profile destination: {GetModelsDirectory()}"
			);
		}

		public bool ImportModel3d(string sourcePath)
		{
			if(_profile == null || _profilePath.Length == 0 ||
				_selection.Width <= 0 || _selection.Height <= 0 || _capturePreviewOnly) {
				return FinishModelImport(
					false,
					"Select and trim an editable 8x8 area before importing a GLB."
				);
			}
			try {
				Dictionary<UInt64, HashSet<(int X, int Y, bool FlipX, bool FlipY)>> occurrences =
					CollectSelectedTileOccurrences();
				if(occurrences.Count == 0) {
					return FinishModelImport(
						false,
						"The selected layer has no reusable 8x8 tiles for the model."
					);
				}
				Dictionary<UInt64, (int X, int Y, bool FlipX, bool FlipY)> primaryOccurrences =
					occurrences.ToDictionary(
						pair => pair.Key,
						pair => pair.Value
							.OrderBy(value => value.Y)
							.ThenBy(value => value.X)
							.ThenBy(value => value.FlipY)
							.ThenBy(value => value.FlipX)
							.First()
					);
				int ignoredDuplicatePlacements = occurrences.Sum(pair => pair.Value.Count - 1);

				VoxelGlbModel model = VoxelGlbLoader.Load(sourcePath);
				if((UInt64)model.Vertices.Length * (UInt64)occurrences.Count > 4_000_000) {
					throw new InvalidDataException(
						"This model/selection would process more than 4,000,000 clipped vertices per frame. Reduce the GLB or selected tile count."
					);
				}
				string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(_profilePath))!;
				VoxelModelLibraryEntry libraryEntry = VoxelModelLibrary.StoreOrReuse(
					profileDirectory,
					sourcePath,
					model.Sha256
				);
				string destination = libraryEntry.FullPath;
				int minimumX = primaryOccurrences.Min(pair => pair.Value.X);
				int minimumY = primaryOccurrences.Min(pair => pair.Value.Y);
				int maximumX = primaryOccurrences.Max(pair => pair.Value.X + 8);
				int maximumY = primaryOccurrences.Max(pair => pair.Value.Y + 8);
				float modelWidth = Math.Max(0.0001f, model.BoundsMax.X - model.BoundsMin.X);
				float modelHeight = Math.Max(0.0001f, model.BoundsMax.Y - model.BoundsMin.Y);
				double scale = Math.Min((maximumX - minimumX) / modelWidth, (maximumY - minimumY) / modelHeight);
				double[] translation = {
					-model.BoundsMin.X * scale,
					-model.BoundsMin.Y * scale,
					-model.BoundsMin.Z * scale
				};
				string relativeAsset = Path.GetRelativePath(profileDirectory, destination).Replace('\\', '/');
				foreach(KeyValuePair<UInt64, (int X, int Y, bool FlipX, bool FlipY)> pair in primaryOccurrences) {
					var (x, y, _, _) = pair.Value;
					VoxelAreaTileAsset asset = _assets[pair.Key];
					asset.Model3d = new VoxelModelSliceReference {
						Asset = relativeAsset,
						Sha256 = model.Sha256,
						ClipOffset = new[] { (double)(x - minimumX), (double)(y - minimumY) },
						Translation = translation.ToArray(),
						RotationDegrees = new[] { 0.0, 0.0, 0.0 },
						Scale = scale
					};
					UpdateModelDirty(asset);
				}
				_previewGlbModel = model;
				_previewGlbModels[model.Sha256] = model;
				UpdateModelPresentation();
				QueueModelPreview();
				QueueActiveBitmapRefresh();
				UpdateDirtyStatus();
				return FinishModelImport(
					true,
					$"{(libraryEntry.Reused ? "Reused" : "Stored")} static GLB {model.Sha256[..12]}: {model.Vertices.Length:N0} vertices, {model.TextureWidth}x{model.TextureHeight} color atlas, {occurrences.Count} reusable 8x8 slices." +
					(ignoredDuplicatePlacements > 0
						? $" Used the first top-left occurrence for {ignoredDuplicatePlacements:N0} duplicate placement(s)."
						: "") +
					" Save to persist the tile links."
				);
			} catch(Exception ex) {
				return FinishModelImport(false, $"Unable to import GLB: {ex.Message}");
			}
		}

		private bool FinishModelImport(bool success, string message)
		{
			Status = message;
			try {
				EmuApi.WriteLogEntry(
					$"[Diagnostic] Voxel Area Editor GLB import: result={(success ? "success" : "rejected")}, {message}"
				);
			} catch {
				// Diagnostics must never interfere with authoring.
			}
			return success;
		}

		public void ClearModel3d()
		{
			foreach(UInt64 signature in _activeTransformSignatures) {
				VoxelAreaTileAsset asset = _assets[signature];
				asset.Model3d = null;
				UpdateModelDirty(asset);
			}
			_previewGlbModel = null;
			UpdateModelPresentation();
			QueueModelPreview();
			QueueActiveBitmapRefresh();
			UpdateDirtyStatus();
			Status = "Removed the GLB link from the selected reusable tiles. Save to persist.";
		}

		public bool TryBeginModelMove(PixelPoint position)
		{
			if(!ModelMoveArmed || !HasModel3d) {
				return false;
			}
			_modelMoveStart = position;
			_modelMoveStartX = ModelTranslationX;
			_modelMoveStartY = ModelTranslationY;
			Status = "Dragging the GLB over the selected 8x8 assembly; the game preview updates live.";
			return true;
		}

		public bool UpdateModelMove(PixelPoint position)
		{
			if(!_modelMoveStart.HasValue) {
				return false;
			}
			ModelTranslationX = _modelMoveStartX + position.X - _modelMoveStart.Value.X;
			ModelTranslationY = _modelMoveStartY + position.Y - _modelMoveStart.Value.Y;
			return true;
		}

		public void EndModelMove()
		{
			_modelMoveStart = null;
		}

		private Dictionary<UInt64, HashSet<(int X, int Y, bool FlipX, bool FlipY)>> CollectSelectedTileOccurrences()
		{
			Dictionary<UInt64, HashSet<(int X, int Y, bool FlipX, bool FlipY)>> result = new();
			ForEachSelectionPixel(_activeLayerIndex, (x, y, pixel) => {
				if(!pixel.IsAvailable || !_transformSelectionMask.IsPixelSelected(_activeLayerIndex, x, y) ||
					!_assets.ContainsKey(pixel.TileSignature)) {
					return;
				}
				bool flipX = (pixel.Uv & 0x08) != 0;
				bool flipY = (pixel.Uv & 0x80) != 0;
				int canonicalX = pixel.Uv & 0x07;
				int canonicalY = (pixel.Uv >> 4) & 0x07;
				int displayedX = flipX ? 7 - canonicalX : canonicalX;
				int displayedY = flipY ? 7 - canonicalY : canonicalY;
				if(!result.TryGetValue(pixel.TileSignature, out HashSet<(int, int, bool, bool)>? set)) {
					set = new();
					result.Add(pixel.TileSignature, set);
				}
				set.Add((x - displayedX, y - displayedY, flipX, flipY));
			});
			return result;
		}

		private void QueueModelPreview()
		{
			foreach(UInt64 signature in _activeTransformSignatures) {
				_assets[signature].ModelPreviewPending = true;
				_pendingPreview.Add(signature);
			}
		}

		private void QueueMissingModelGhostLoads()
		{
			foreach(UInt64 signature in _activeTransformSignatures) {
				VoxelAreaTileAsset asset = _assets[signature];
				if(asset.Model3d != null &&
					!TryGetCachedPreviewModel(asset.Model3d, out _)) {
					asset.ModelPreviewPending = true;
					_pendingPreview.Add(signature);
				}
			}
		}

		private void OnModelGhostDisplayChanged()
		{
			if(HasModel3d &&
				(ShowModelGhost || IsModelViewActive)) {
				QueueMissingModelGhostLoads();
			}
			QueueActiveBitmapRefresh();
		}

		private VoxelGlbModel LoadPreviewModel(VoxelModelSliceReference reference)
		{
			if(_previewGlbModel != null && string.Equals(
				_previewGlbModel.Sha256,
				reference.Sha256,
				StringComparison.OrdinalIgnoreCase
			)) {
				return _previewGlbModel;
			}
			if(_previewGlbModels.TryGetValue(reference.Sha256, out VoxelGlbModel? cached)) {
				return cached;
			}
			string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(_profilePath))!;
			string modelPath = Path.GetFullPath(Path.Combine(profileDirectory, reference.Asset));
			VoxelGlbModel model = VoxelGlbLoader.Load(modelPath);
			if(!string.Equals(model.Sha256, reference.Sha256, StringComparison.OrdinalIgnoreCase)) {
				throw new InvalidDataException($"GLB SHA-256 changed for {reference.Asset}.");
			}
			_previewGlbModels[model.Sha256] = model;
			QueueActiveBitmapRefresh();
			return model;
		}

		private static VoxelModelSliceReference? CloneModelReference(VoxelModelSliceReference? source)
		{
			return source == null ? null : new VoxelModelSliceReference {
				Asset = source.Asset,
				Sha256 = source.Sha256,
				ClipOffset = source.ClipOffset.ToArray(),
				Translation = source.Translation.ToArray(),
				RotationDegrees = source.RotationDegrees.ToArray(),
				Scale = source.Scale
			};
		}

		private static void UpdateModelDirty(VoxelAreaTileAsset asset)
		{
			asset.ModelDirty = !ModelReferencesEqual(asset.Model3d, asset.SavedModel3d);
		}

		private static bool ModelReferencesEqual(VoxelModelSliceReference? left, VoxelModelSliceReference? right)
		{
			if(left == null || right == null) {
				return left == right;
			}
			return string.Equals(left.Asset, right.Asset, StringComparison.OrdinalIgnoreCase) &&
				string.Equals(left.Sha256, right.Sha256, StringComparison.OrdinalIgnoreCase) &&
				left.ClipOffset.SequenceEqual(right.ClipOffset) &&
				left.Translation.SequenceEqual(right.Translation) &&
				left.RotationDegrees.SequenceEqual(right.RotationDegrees) &&
				Math.Abs(left.Scale - right.Scale) <= 0.000001;
		}

	}
}
