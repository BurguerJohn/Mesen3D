using Avalonia;
using Mesen.Interop;
using Mesen.Voxel;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public void BeginSelection()
		{
			LogSelectionStage("requested");
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			if(_canvasAreaSelectionArmed ||
				_authoringEnablePending ||
				_snapshotPending) {
				Status =
					"Area selection is already active.";
				return;
			}
			using(Process process = Process.GetCurrentProcess()) {
				long privateBytes = process.PrivateMemorySize64;
				long editorGrowthBytes = Math.Max(
					0,
					privateBytes - _editorStartPrivateBytes
				);
				if(privateBytes > MaximumCapturePrivateBytes ||
					editorGrowthBytes >
						MaximumEditorPrivateGrowthBytes) {
					double privateMiB = ToMiB(
						privateBytes
					);
					double growthMiB = ToMiB(
						editorGrowthBytes
					);
					Status =
						$"Area capture was not started because memory pressure is abnormal: process={privateMiB:0} MiB, editor growth={growthMiB:0} MiB. Close and reopen this build before retrying.";
					SelectionStatus =
						"Capture blocked by critical process memory pressure.";
					LogSelectionStage(
						$"rejected-memory-{privateMiB:0}-MiB-growth-{growthMiB:0}-MiB"
					);
					return;
				}
			}
			VoxelApi.GetVoxelRendererStatus(
				out VoxelRendererStatus renderer
			);
			if(EmuApi.IsPaused()) {
				LogSelectionStage("paused-frame-probe");
				UInt32 pixelCount =
					VoxelApi.GetLatestSnesVoxelFrameInfo(
						out SnesVoxelFrameInfo pausedFrame
					);
				if(pixelCount != 0 &&
					pausedFrame.FrameNumber != 0 &&
					pausedFrame.Width == CaptureWidth &&
					pausedFrame.Height != 0 &&
					pausedFrame.Height <= CaptureHeight &&
					TryCaptureSnapshot(
						pausedFrame.FrameNumber
					)) {
					LogSelectionStage(
						"paused-frame-copy-complete"
					);
					StartPointSelection();
					return;
				}

				LogSelectionStage("paused-frame-unavailable");
				Status =
					"The current paused state has no complete voxel capture. Resume the game, pause again on the desired frame, then choose Select area; the editor will not advance emulation automatically.";
				SelectionStatus =
					"No exact capture exists for this paused frame.";
				return;
			}
			_captureAfterFrame = renderer.CaptureFrame;
			LogSelectionStage("authoring-enable-begin");
			_authoringCaptureEnabled =
				VoxelApi.
					SetSnesVoxelAuthoringCaptureEnabled(
						true
					);
			LogSelectionStage(
				_authoringCaptureEnabled
					? "authoring-enable-complete"
					: "authoring-enable-busy"
			);
			if(!_authoringCaptureEnabled) {
				_authoringEnablePending = true;
				_authoringEnableDeadlineUtc =
					DateTime.UtcNow.AddSeconds(2);
				_nextAuthoringEnableRetryUtc =
					DateTime.UtcNow.AddMilliseconds(100);
				Status =
					"Detailed capture buffers are busy; retrying without blocking the game...";
				SelectionStatus =
					"Waiting for a free detailed-capture buffer.";
				return;
			}
			_snapshotPending = true;
			LogSelectionStage("waiting-for-frame");
			Status =
				"Capturing one detailed BG1-BG4/OBJ frame...";
			SelectionStatus =
				"Waiting for the next complete frame.";
		}

		private bool TryCaptureSnapshot(
			UInt64 frameNumber
		)
		{
			int height = 0;
			for(int layer = 0;
				layer < LayerCount;
				layer++) {
				UInt32 count =
					VoxelApi.
						GetSnesVoxelAuthoringLayerFrame(
							out SnesVoxelFrameInfo info,
							(UInt32)layer,
							_snapshotLayers[layer],
							(UInt32)_snapshotLayers[
								layer
							].Length,
							frameNumber
						);
				if(count == 0 ||
					info.FrameNumber != frameNumber ||
					info.Width != CaptureWidth ||
					info.Height == 0 ||
					info.Height > CaptureHeight ||
					(height != 0 &&
						height != info.Height)) {
					return false;
				}
				height = (int)info.Height;
			}
			_latestFrame = frameNumber;
			_latestHeight = height;
			return true;
		}

		private void StartPointSelection()
		{
			CancelProceduralPreview();
			ClearEditHistory();
			CanExportSelection = false;
			_firstPoint = null;
			_selection = new PixelRect(
				0,
				0,
				CaptureWidth,
				_latestHeight
			);
			_transformSelectionMask.Reset(
				_selection.Width,
				_selection.Height,
				LayerCount,
				selected: false
			);
			_pixelSelectionMask.Reset(
				_selection.Width,
				_selection.Height,
				LayerCount,
				selected: false
			);
			_canvasAreaSelectionArmed = true;
			_capturePreviewOnly = true;
			ClearActivePivotBatch();
			LogSelectionStage("preview-build-begin");
			BuildCapturePreviewBitmaps();
			LogSelectionStage(
				$"preview-ready-{_selection.Width}x{_selection.Height}"
			);
			Zoom = Math.Min(Zoom, 3);
			SelectionStatus =
				"Click the first point inside the editor canvas.";
			Status =
				$"Frame {_latestFrame} frozen. Choose two corners here; the result is aligned to complete 8x8 screen cells.";
		}

		public bool TrySelectAreaPoint(
			PixelPoint point
		)
		{
			if(!_canvasAreaSelectionArmed ||
				_selection.Width <= 0 ||
				_selection.Height <= 0) {
				return false;
			}
			point = new PixelPoint(
				Math.Clamp(
					point.X,
					0,
					_selection.Width - 1
				),
				Math.Clamp(
					point.Y,
					0,
					_selection.Height - 1
				)
			);
			if(_firstPoint == null) {
				_firstPoint = point;
				SelectionStatus =
					$"First point: {point.X},{point.Y}. Click the opposite corner.";
				return true;
			}

			PixelPoint first = _firstPoint.Value;
			PixelRect sourceSelection = _selection;
			int left =
				Math.Min(first.X, point.X) / 8 * 8;
			int top =
				Math.Min(first.Y, point.Y) / 8 * 8;
			int right = Math.Min(
				sourceSelection.Width,
				(Math.Max(first.X, point.X) / 8 + 1) *
					8
			);
			int bottom = Math.Min(
				sourceSelection.Height,
				(Math.Max(first.Y, point.Y) / 8 + 1) *
					8
			);
			_selection = new PixelRect(
				sourceSelection.X + left,
				sourceSelection.Y + top,
				Math.Max(1, right - left),
				Math.Max(1, bottom - top)
			);
			_canvasAreaSelectionArmed = false;
			_capturePreviewOnly = false;
			_firstPoint = null;
			LoadSelection();
			if(_pausedByEditor && EmuApi.IsPaused()) {
				EmuApi.Resume();
				_pausedByEditor = false;
				Status +=
					" Emulation resumed for live preview.";
			} else if(EmuApi.IsPaused()) {
				Status +=
					" Emulation remains paused because it was already paused; resume it to refresh the game preview.";
			}
			return true;
		}

		private bool LoadSelection()
		{
			if(_profile == null ||
				_profilePath.Length == 0) {
				return false;
			}
			try {
				CancelProceduralPreview();
				ClearEditHistory();
				// The future per-cell selection tool starts with every 8x8
				// cell included. All reusable tile properties consume this mask.
				_transformSelectionMask.Reset(
					_selection.Width,
					_selection.Height,
					LayerCount,
					selected: false
				);
				_transformSelectionMask.SelectOnlyLayer(
					_activeLayerIndex
				);
				// Keep the authoring-only pixel mask synchronized even when the
				// selected rectangle contains no reusable tiles and LoadSelection
				// returns early. Layer buttons must never observe the previous
				// rectangle's mask dimensions.
				ResetPixelSelectionMask();
				Dictionary<UInt64, VoxelBgTileCatalogEntry>
					entries = new();
				for(int layer = 0;
					layer < LayerCount;
					layer++) {
					for(int y = 0;
						y < _selection.Height;
						y++) {
						int sourceY =
							_selection.Y + y;
						for(int x = 0;
							x < _selection.Width;
							x++) {
							int sourceX =
								_selection.X + x;
							SnesVoxelAuthoringPixel pixel =
								_snapshotLayers[layer][
									sourceY *
										CaptureWidth +
									sourceX
								];
							if(!pixel.IsAvailable) {
								continue;
							}
							if(!entries.TryGetValue(
								pixel.TileSignature,
								out VoxelBgTileCatalogEntry?
									entry
							)) {
								entry =
									new VoxelBgTileCatalogEntry(
										pixel.TileSignature,
										_latestFrame
									);
								entries.Add(
									pixel.TileSignature,
									entry
								);
							}
							entry.Observe(
								pixel.Uv,
								pixel.Color,
								_latestFrame
							);
						}
					}
				}
				if(entries.Count == 0) {
					BuildLayerBitmaps();
					SelectionStatus =
						$"{_selection.X},{_selection.Y} - {_selection.Right - 1},{_selection.Bottom - 1} " +
						$"({_selection.Width}x{_selection.Height}); 0 shared tiles.";
					Status =
						"The selected area contains no reusable 8x8 tile pixels.";
					return false;
				}
				VoxelElementExportResult ensured =
					VoxelElementExporter.
						EnsureMissingAssets(
							_profilePath,
							Array.Empty<
								VoxelElementCatalogEntry
							>(),
							Array.Empty<
								VoxelSceneCatalogEntry
							>(),
							entries.Values.ToArray()
						);
				if(ensured.BackgroundTileCount > 0) {
					// The exporter writes element.json beside the maps. Reload the
					// overlay before LoadAsset so newly created properties resolve
					// through the same profile path as pre-existing tiles.
					ReloadProfileForSelection();
				}
				ClearActivePivotBatch();
				foreach(UInt64 signature in entries.Keys) {
					if(_assets.ContainsKey(signature)) {
						continue;
					}
					VoxelAreaTileAsset asset =
						LoadAsset(signature);
					_assets.Add(signature, asset);
				}
				BuildLayerBitmaps();
				if(HasModel3d &&
					(ShowModelGhost || IsModelViewActive)) {
					// Restoring a saved selection reloads the lightweight tile
					// metadata first. Queue the referenced GLB as well so the
					// editor ghost is repopulated instead of depending on an
					// earlier import in this process.
					QueueMissingModelGhostLoads();
				}
				SelectionStatus =
					$"{_selection.X},{_selection.Y} - {_selection.Right - 1},{_selection.Bottom - 1} " +
					$"({_selection.Width}x{_selection.Height}); {entries.Count} shared tiles.";
				UpdateDirtyStatus();
				Status = ensured.BackgroundTileCount > 0
					? $"Area ready. Created properties for {ensured.BackgroundTileCount} missing shared 8x8 tile(s); choose a layer and paint bump, luminosity, or reflection."
					: "Area ready. Choose a layer and paint bump, luminosity, or reflection.";
				return true;
			} catch(Exception ex) {
				Status =
					$"Unable to prepare selected tile assets: {ex.Message}";
				return false;
			}
		}

	}
}
