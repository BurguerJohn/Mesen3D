using Mesen.Interop;
using Mesen.Utilities;
using Mesen.Voxel;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		private void LogMemoryTelemetry(
			string reason
		)
		{
			_nextMemoryTelemetryUtc =
				DateTime.UtcNow.AddSeconds(10);
			try {
				using Process process =
					Process.GetCurrentProcess();
				long managedBytes =
					GC.GetTotalMemory(false);
				int dirtyAssets = _assets.Values.Count(
					asset => asset.Dirty
				);
				EmuApi.WriteLogEntry(
					"[Diagnostic] Voxel Area Editor memory telemetry: " +
					$"reason={reason}, " +
					$"private={ToMiB(process.PrivateMemorySize64):0.0} MiB, " +
					$"workingSet={ToMiB(process.WorkingSet64):0.0} MiB, " +
					$"managed={ToMiB(managedBytes):0.0} MiB, " +
					$"gc={GC.CollectionCount(0)}/{GC.CollectionCount(1)}/{GC.CollectionCount(2)}, " +
					$"bitmaps={Layers.Count}/{ToMiB(_estimatedBitmapBytes):0.00} MiB, " +
					$"bitmapReplaced={_bitmapReplacementCount}, " +
					$"bitmapDisposed={_bitmapDisposalCount}, " +
					$"bitmapRefreshes={_bitmapRefreshCount}, " +
					$"bitmapRefreshMs={_lastBitmapRefreshMilliseconds:0.00}/{_maxBitmapRefreshMilliseconds:0.00} last/max, " +
					$"previewFlushes={_previewFlushCount}, " +
					$"previewUploads={_previewBumpUploadCount}/{_previewMaterialUploadCount}/{_previewTransformUploadCount} bump/material/transform, " +
					$"previewFailures={_previewUploadFailureCount}, " +
					$"previewFlushMs={_lastPreviewFlushMilliseconds:0.00}/{_maxPreviewFlushMilliseconds:0.00} last/max, " +
					$"editedTexels={_editedTexelCount}, " +
					$"assets={_assets.Count}, dirtyAssets={dirtyAssets}, " +
					$"pendingPreview={_pendingPreview.Count}, " +
					$"selection={_selection.Width}x{_selection.Height}, " +
					$"uiRefreshPending={(_activeBitmapRefreshPending ? "yes" : "no")}."
				);
			} catch {
				// Diagnostics must never interfere with editing or emulation.
			}
		}

		private void LogSelectionStage(string stage)
		{
			try {
				using Process process =
					Process.GetCurrentProcess();
				EmuApi.WriteLogEntry(
					"[Diagnostic] Voxel Area Editor selection: " +
					$"stage={stage}, private={ToMiB(process.PrivateMemorySize64):0.0} MiB, " +
					$"workingSet={ToMiB(process.WorkingSet64):0.0} MiB, " +
					$"latestFrame={_latestFrame}, latestHeight={_latestHeight}, " +
					$"snapshotPending={(_snapshotPending ? "yes" : "no")}."
				);
			} catch {
				// Diagnostics must never interfere with selection.
			}
		}

		private void LogEditorStage(string stage)
		{
			try {
				using Process process =
					Process.GetCurrentProcess();
				EmuApi.WriteLogEntry(
					"[Diagnostic] Voxel Area Editor startup: " +
					$"stage={stage}, private={ToMiB(process.PrivateMemorySize64):0.0} MiB, " +
					$"workingSet={ToMiB(process.WorkingSet64):0.0} MiB."
				);
			} catch {
				// Diagnostics must never interfere with editor startup.
			}
		}

		private static double ToMiB(
			long bytes
		)
		{
			return bytes / (1024.0 * 1024.0);
		}

		private void DisposeBitmaps(
			IEnumerable<DynamicBitmap> bitmaps
		)
		{
			foreach(DynamicBitmap bitmap in
				bitmaps.Distinct()) {
				bitmap.Dispose();
				_bitmapDisposalCount++;
			}
		}

		protected override void DisposeView()
		{
			DisposeBitmaps(
				Layers.Select(layer => layer.BumpBitmap)
			);
			_estimatedBitmapBytes = 0;
			_activeBitmapRefreshPending = false;
			_pendingPreview.Clear();
			_previewBatch.Clear();
			_relativePaintedPixels.Clear();
			_activePivotSignatures.Clear();
			_activeTransformSignatures.Clear();
			_valueAdjustmentBase.Clear();
			_previewGlbModels.Clear();
			_uploadedPreviewModelAssets.Clear();
			_previewGlbModel = null;
			_modelMoveStart = null;
			_assets.Clear();
			SavedAssets.Clear();
			_snapshotLayers =
				Array.Empty<SnesVoxelAuthoringPixel[]>();
			LogMemoryTelemetry("disposed");
		}

		private void UpdateDirtyStatus()
		{
			int dirtyAssetCount =
				_assets.Values.Count(asset => asset.Dirty);
			int dirtyMapCount =
				_assets.Values.Sum(asset =>
					(asset.BumpDirty ? 1 : 0) +
					(asset.EmissionDirty ? 1 : 0) +
					(asset.ReflectionDirty ? 1 : 0)
				);
			int dirtyTransformCount =
				_assets.Values.Count(
					asset =>
						asset.TransformDirty
				);
			int dirtyModelCount = _assets.Values.Count(asset => asset.ModelDirty);
			DirtyStatus =
				dirtyMapCount == 0 &&
					dirtyTransformCount == 0 && dirtyModelCount == 0
					? "No modified maps, tile transforms, or models"
					: $"{dirtyMapCount} maps, {dirtyTransformCount} transforms, {dirtyModelCount} model slices modified across {dirtyAssetCount} shared tiles";
		}

		private static void WriteElementMetadataAtomic(
			string path,
			VoxelElementMetadata metadata
		)
		{
			string temporaryPath =
				path + "." +
				Guid.NewGuid().ToString("N") +
				".tmp";
			try {
				File.WriteAllText(
					temporaryPath,
					JsonSerializer.Serialize(
						metadata,
						VoxelJsonSerializerContext.Default.
							VoxelElementMetadata
					)
				);
				File.Move(
					temporaryPath,
					path,
					true
				);
			} finally {
				if(File.Exists(temporaryPath)) {
					File.Delete(temporaryPath);
				}
			}
		}

		private static string GetElementRelativeMapPath(
			VoxelAreaTileAsset asset,
			VoxelAreaPaintChannel channel
		)
		{
			string elementDirectory = Path.GetDirectoryName(
				Path.GetFullPath(asset.ManifestPath)
			) ?? throw new InvalidDataException("Element manifest has no directory.");
			string mapPath = Path.GetFullPath(asset.GetPath(channel));
			string prefix = elementDirectory.TrimEnd(
				Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar
			) + Path.DirectorySeparatorChar;
			StringComparison comparison = OperatingSystem.IsWindows()
				? StringComparison.OrdinalIgnoreCase
				: StringComparison.Ordinal;
			if(!mapPath.StartsWith(prefix, comparison)) {
				throw new InvalidDataException("An edited 8x8 map must remain inside its element directory.");
			}
			return Path.GetRelativePath(elementDirectory, mapPath).Replace('\\', '/');
		}

		private void ForEachSelectionPixel(
			int layer,
			Action<int, int, SnesVoxelAuthoringPixel>
				action
		)
		{
			for(int y = 0; y < _selection.Height; y++) {
				int sourceY = _selection.Y + y;
				for(int x = 0;
					x < _selection.Width;
					x++) {
					action(
						x,
						y,
						_snapshotLayers[layer][
							sourceY * CaptureWidth +
							_selection.X + x
						]
					);
				}
			}
		}

		private static SnesVoxelAuthoringPixel[][]
			CreateLayerBuffers()
		{
			return Enumerable.Range(0, LayerCount).
				Select(
					_ => new SnesVoxelAuthoringPixel[
						CaptureWidth * CaptureHeight
					]
				).
				ToArray();
		}

		private static UInt32 ConvertRgb555(UInt16 color)
		{
			UInt32 red =
				(UInt32)((color & 0x1F) * 255 / 31);
			UInt32 green =
				(UInt32)(
					((color >> 5) & 0x1F) *
					255 / 31
				);
			UInt32 blue =
				(UInt32)(
					((color >> 10) & 0x1F) *
					255 / 31
				);
			return 0xFF000000U |
				(red << 16) |
				(green << 8) |
				blue;
		}

		private static UInt32 BlendColors(
			UInt32 background,
			UInt32 foreground,
			int opacityPercent
		)
		{
			int foregroundWeight = Math.Clamp(
				opacityPercent,
				0,
				100
			);
			int backgroundWeight =
				100 - foregroundWeight;
			int backgroundRed =
				(int)((background >> 16) & 0xFF);
			int backgroundGreen =
				(int)((background >> 8) & 0xFF);
			int backgroundBlue =
				(int)(background & 0xFF);
			int foregroundRed =
				(int)((foreground >> 16) & 0xFF);
			int foregroundGreen =
				(int)((foreground >> 8) & 0xFF);
			int foregroundBlue =
				(int)(foreground & 0xFF);
			UInt32 red = (UInt32)(
				(
					backgroundRed *
						backgroundWeight +
					foregroundRed *
						foregroundWeight +
					50
				) / 100
			);
			UInt32 green = (UInt32)(
				(
					backgroundGreen *
						backgroundWeight +
					foregroundGreen *
						foregroundWeight +
					50
				) / 100
			);
			UInt32 blue = (UInt32)(
				(
					backgroundBlue *
						backgroundWeight +
					foregroundBlue *
						foregroundWeight +
					50
				) / 100
			);
			return
				0xFF000000U |
				(red << 16) |
				(green << 8) |
				blue;
		}
	}
}
