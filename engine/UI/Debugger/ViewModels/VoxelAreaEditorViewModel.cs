using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Mesen.Interop;
using Mesen.Utilities;
using Mesen.ViewModels;
using Mesen.Voxel;
using ReactiveUI;
using ReactiveUI.Fody.Helpers;
using SkiaSharp;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Linq;
using System.Reactive.Linq;

namespace Mesen.Debugger.ViewModels
{

	public sealed partial class VoxelAreaEditorViewModel :
		DisposableViewModel
	{
		private enum TileNumericProperty
		{
			Displace,
			Weight,
			DepthMultiplier,
			Density,
			Randomness
		}

		private const int CaptureWidth = 256;
		private const int CaptureHeight = 240;
		private const int LayerCount = 5;
		private const int LivePreviewIntervalMs = 125;
		private const long MaximumCapturePrivateBytes =
			6L * 1024 * 1024 * 1024;
		private const long MaximumEditorPrivateGrowthBytes =
			1L * 1024 * 1024 * 1024;
		private static readonly byte[] UnoptimizedPreviewFaceMasks =
			new byte[64];
		private const int BlurApplyDelayMs = 250;
		private SnesVoxelAuthoringPixel[][]
			_snapshotLayers = CreateLayerBuffers();
		private readonly Dictionary<UInt64, VoxelAreaTileAsset>
			_assets = new();
		private readonly HashSet<UInt64>
			_pendingPreview = new();
		private readonly List<UInt64>
			_previewBatch = new();
		private VoxelProfile? _profile;
		private string _profilePath = "";
		private UInt64 _latestFrame;
		private int _latestHeight;
		private PixelPoint? _firstPoint;
		private PixelRect _selection;
		private bool _captureEnabled;
		private bool _authoringCaptureEnabled;
		private bool _authoringEnablePending;
		private DateTime _authoringEnableDeadlineUtc;
		private DateTime _nextAuthoringEnableRetryUtc;
		private bool _snapshotPending;
		private UInt64 _captureAfterFrame;
		private bool _pausedByEditor;
		private bool _canvasAreaSelectionArmed;
		private long _editorStartPrivateBytes;
		private bool _capturePreviewOnly;
		private DateTime _nextPreviewUtc;
		private DateTime _nextMemoryTelemetryUtc;
		private bool _activeBitmapRefreshPending;
		private long _estimatedBitmapBytes = LayerCount * 4L;
		private long _bitmapReplacementCount;
		private long _bitmapDisposalCount;
		private long _bitmapRefreshCount;
		private long _previewFlushCount;
		private long _previewBumpUploadCount;
		private long _previewMaterialUploadCount;
		private long _previewTransformUploadCount;
		private long _previewUploadFailureCount;
		private long _editedTexelCount;
		private double _lastPreviewFlushMilliseconds;
		private double _maxPreviewFlushMilliseconds;
		private double _lastBitmapRefreshMilliseconds;
		private double _maxBitmapRefreshMilliseconds;
		private int _activeLayerIndex;
		private VoxelAreaPaintChannel _activePaintChannel =
			VoxelAreaPaintChannel.Bump;
		private readonly HashSet<(
			UInt64 Signature,
			int PixelIndex
		)> _relativePaintedPixels = new();
		private bool _relativePaintSessionActive;
		private readonly HashSet<UInt64>
			_activePivotSignatures = new();
		private readonly HashSet<UInt64>
			_activeTransformSignatures = new();
		private readonly VoxelAreaTileSelectionMask
			_transformSelectionMask = new();
		private readonly Dictionary<
			(UInt64 Signature, int PixelIndex),
			byte
		> _valueAdjustmentBase = new();
		private PixelPoint? _batchPivotPosition;
		private bool _updatingPivotPresentation;
		private bool _updatingTransformPresentation;
		private bool _updatingValueAdjustmentPresentation;
		private bool _updatingBlurPresentation;
		private VoxelAreaPaintChannel _valueAdjustmentChannel;
		private double _valueAdjustmentMean;
		private VoxelGlbModel? _previewGlbModel;
		private readonly Dictionary<string, VoxelGlbModel> _previewGlbModels =
			new(StringComparer.OrdinalIgnoreCase);
		private readonly HashSet<UInt64> _uploadedPreviewModelAssets = new();
		private bool _updatingModelPresentation;
		private PixelPoint? _modelMoveStart;
		private double _modelMoveStartX;
		private double _modelMoveStartY;

		[Reactive] public string Status { get; private set; } =
			"Editor stopped";
		[Reactive] public string SelectionStatus {
			get;
			private set;
		} = "No area selected";
		[Reactive] public string DirtyStatus {
			get;
			private set;
		} = "No modified maps";
		[Reactive] public string AssetCollectionName {
			get;
			set;
		} = "";
		[Reactive] public VoxelAreaSavedAssetViewModel?
			SelectedSavedAsset {
				get;
				set;
			}
		[Reactive] public string ActivePaintChannelTitle {
			get;
			private set;
		} = "Bump map (paint here)";
		[Reactive] public bool IsModelViewActive {
			get;
			private set;
		}
		[Reactive] public bool IsBumpChannelActive {
			get;
			private set;
		} = true;
		[Reactive] public int BrushGray { get; set; } = 192;
		[Reactive] public int BrushSize { get; set; } = 1;
		[Reactive] public int RelativeBrushStep {
			get;
			set;
		} = 8;
		[Reactive] public int GradientStartGray {
			get;
			set;
		} = 0;
		[Reactive] public int GradientEndGray {
			get;
			set;
		} = 255;
		[Reactive] public int GradientDirectionIndex {
			get;
			set;
		}
		[Reactive] public bool GradientOvalFalloff {
			get;
			set;
		}
		[Reactive] public int ValueAdjustmentOffset {
			get;
			set;
		}
		[Reactive] public double ValueAdjustmentDispersion {
			get;
			set;
		}
		[Reactive] public int BlurRadius { get; set; }
		[Reactive] public double Zoom { get; set; } = 8;
		[Reactive] public bool ShowTextureOverlay {
			get;
			set;
		} = true;
		[Reactive] public int TextureOverlayOpacity {
			get;
			set;
		} = 50;
		[Reactive] public bool SoftEdgesSelected {
			get;
			private set;
		}
		[Reactive] public bool PivotPlacementArmed {
			get;
			private set;
		}
		[Reactive] public bool HasActivePivot {
			get;
			private set;
		}
		[Reactive] public double PivotRotation {
			get;
			set;
		}
		[Reactive] public string PivotStatus {
			get;
			private set;
		} = "No pivot tile selected";
		[Reactive] public bool HasActiveTileTransforms {
			get;
			private set;
		}
		[Reactive] public double Displace {
			get;
			set;
		}
		[Reactive] public double Weight {
			get;
			set;
		}
		[Reactive] public double DepthMultiplier {
			get;
			set;
		} = 1.0;
		[Reactive] public int Density {
			get;
			set;
		} = 1;
		[Reactive] public double Randomness {
			get;
			set;
		}
		[Reactive] public string TileTransformStatus {
			get;
			private set;
		} = "No shared tiles selected";
		[Reactive] public bool HasModel3d { get; private set; }
		[Reactive] public bool ModelMoveArmed { get; set; }
		[Reactive] public string Model3dStatus { get; private set; } =
			"No GLB assigned";
		[Reactive] public string ModelsDirectoryStatus { get; private set; } = "";
		[Reactive] public bool ShowModelGhost { get; set; } = true;
		[Reactive] public int ModelGhostOpacity { get; set; } = 45;
		[Reactive] public double ModelTranslationX { get; set; }
		[Reactive] public double ModelTranslationY { get; set; }
		[Reactive] public double ModelTranslationZ { get; set; }
		[Reactive] public double ModelRotationX { get; set; }
		[Reactive] public double ModelRotationY { get; set; }
		[Reactive] public double ModelRotationZ { get; set; }
		[Reactive] public double ModelScale { get; set; } = 1.0;
		[Reactive] public string ActiveLayerName {
			get;
			private set;
		} = "BG1";
		[Reactive] public DynamicBitmap ActiveBumpBitmap {
			get;
			private set;
		} = null!;
		[Reactive] public int ActiveLayerTileCount {
			get;
			private set;
		}
		[Reactive] public bool CanExportSelection {
			get;
			private set;
		}

		public List<VoxelAreaLayerViewModel> Layers {
			get;
		} = new() {
			new(0, "BG1") { Editable = true },
			new(1, "BG2"),
			new(2, "BG3"),
			new(3, "BG4"),
			new(4, "OBJ")
		};
		public ObservableCollection<
			VoxelAreaSavedAssetViewModel
		> SavedAssets { get; } = new();
		public IReadOnlyList<string> GradientDirections {
			get;
		} = new[] {
			"Left to Right",
			"Right to Left",
			"Top to Bottom",
			"Bottom to Top",
			"Top-left to Bottom-right",
			"Bottom-right to Top-left",
			"Top-right to Bottom-left",
			"Bottom-left to Top-right"
		};

		public VoxelAreaEditorViewModel()
		{
			InitializeMaskAndProcedural();
			AddDisposable(
				this.WhenAnyValue(
					x => x.ShowTextureOverlay,
					x => x.TextureOverlayOpacity
				).Subscribe(_ => QueueActiveBitmapRefresh())
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.ShowModelGhost,
					x => x.ModelGhostOpacity
				).Subscribe(_ => OnModelGhostDisplayChanged())
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.ModelTranslationX,
					x => x.ModelTranslationY,
					x => x.ModelTranslationZ,
					x => x.ModelRotationX,
					x => x.ModelRotationY,
					x => x.ModelRotationZ,
					x => x.ModelScale
				).Skip(1).Subscribe(_ => OnModelTransformChanged())
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.ValueAdjustmentOffset,
					x => x.ValueAdjustmentDispersion
				).
					Skip(1).
					Subscribe(_ =>
						OnValueAdjustmentChanged()
					)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.BlurRadius
				).
					Skip(1).
					Throttle(
						TimeSpan.FromMilliseconds(
							BlurApplyDelayMs
						),
						RxApp.MainThreadScheduler
					).
					Where(radius => radius > 0).
					Subscribe(ApplyBlur)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.Displace
				).
					Skip(1).
					Subscribe(OnDisplaceChanged)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.Weight
				).
					Skip(1).
					Subscribe(OnWeightChanged)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.DepthMultiplier
				).
					Skip(1).
					Subscribe(OnDepthMultiplierChanged)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.Density
				).
					Skip(1).
					Subscribe(OnDensityChanged)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.Randomness
				).
					Skip(1).
					Subscribe(OnRandomnessChanged)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.PivotRotation
				).
					Skip(1).
					Subscribe(
						OnPivotRotationChanged
					)
			);
			UpdateActiveLayerPresentation();
		}

		public bool Start()
		{
			using(Process process = Process.GetCurrentProcess()) {
				_editorStartPrivateBytes = process.PrivateMemorySize64;
			}
			LogEditorStage("start-begin");
			RomInfo rom = EmuApi.GetRomInfo();
			LogEditorStage("rom-info-complete");
			if(rom.Format == RomFormat.Unknown ||
				rom.ConsoleType != ConsoleType.Snes) {
				Status =
					"Load a SNES ROM before opening the area editor.";
				return false;
			}
			LogEditorStage("capture-enable-begin");
			_captureEnabled =
				VoxelApi.SetSnesVoxelCaptureEnabled(true);
			LogEditorStage(
				_captureEnabled
					? "capture-enable-complete"
					: "capture-enable-rejected"
			);
			if(!_captureEnabled) {
				Status =
					"The core rejected detailed voxel authoring capture.";
				return false;
			}

			string profilesRoot =
				VoxelProfileLoader.GetDefaultProfilesRoot();
			LogEditorStage("profile-load-or-create-begin");
			string onboardingError =
				VoxelProfileNativeBridge.LoadOrCreateForCurrentRom(
					profilesRoot,
					out VoxelProfileLoadResult result,
					out _
				);
			LogEditorStage("profile-load-or-create-complete");
			if(onboardingError.Length > 0) {
				Status = onboardingError;
				return false;
			}
			if(!result.Success ||
				result.Profile == null) {
				Status = result.Error;
				return false;
			}
			_profile = result.Profile;
			_profilePath = result.ProfilePath;
			ModelsDirectoryStatus =
				$"Use models/ searches the active profile and parent workspace folders. Imported copy: {GetModelsDirectory()}";
			LogEditorStage("saved-assets-refresh-begin");
			RefreshSavedAssets();
			LogEditorStage("saved-assets-refresh-complete");
			_nextMemoryTelemetryUtc = DateTime.MinValue;
			LogMemoryTelemetry("started");
			Status =
				"Ready. Select area captures a detailed frame, then accepts two points in this editor.";
			return true;
		}

		public void Stop()
		{
			CancelProceduralPreview();
			CancelMaskGesture();
			CommitEditTransaction();
			FinishValueAdjustmentSession();
			LogMemoryTelemetry("stopping");
			EndRelativePaintSession();
			_canvasAreaSelectionArmed = false;
			_firstPoint = null;
			if(_assets.Values.Any(asset =>
				asset.Dirty ||
				asset.TransformPreviewPending
			)) {
				VoxelProfileNativeBridge.ApplyForCurrentRom();
			}
			if(_captureEnabled) {
				if(_authoringCaptureEnabled ||
					_authoringEnablePending) {
					VoxelApi.
						SetSnesVoxelAuthoringCaptureEnabled(
							false
						);
					_authoringCaptureEnabled = false;
				}
				_authoringEnablePending = false;
				_captureEnabled = false;
			}
			if(_pausedByEditor && EmuApi.IsPaused()) {
				EmuApi.Resume();
			}
			_pausedByEditor = false;
		}

		public void Refresh()
		{
			if(_activeBitmapRefreshPending) {
				RefreshActiveBumpBitmap();
			}
			if(DateTime.UtcNow >=
				_nextMemoryTelemetryUtc) {
				LogMemoryTelemetry("periodic");
			}
			VoxelApi.GetVoxelRendererStatus(
				out VoxelRendererStatus renderer
			);
			if(_authoringEnablePending) {
				if(DateTime.UtcNow <
					_nextAuthoringEnableRetryUtc) {
					return;
				}
				_nextAuthoringEnableRetryUtc =
					DateTime.UtcNow.AddMilliseconds(100);
				LogSelectionStage("authoring-enable-retry");
				_authoringCaptureEnabled =
					VoxelApi.
						SetSnesVoxelAuthoringCaptureEnabled(
							true
						);
				if(_authoringCaptureEnabled) {
					_authoringEnablePending = false;
					_captureAfterFrame = renderer.CaptureFrame;
					_snapshotPending = true;
					LogSelectionStage(
						"authoring-enable-retry-complete"
					);
					Status =
						"Capturing one detailed BG1-BG4/OBJ frame...";
					SelectionStatus =
						"Waiting for the next complete frame.";
				} else if(DateTime.UtcNow >=
					_authoringEnableDeadlineUtc) {
					_authoringEnablePending = false;
					VoxelApi.
						SetSnesVoxelAuthoringCaptureEnabled(
							false
						);
					LogSelectionStage(
						"authoring-enable-retry-timeout"
					);
					Status =
						"The detailed capture buffers stayed busy for two seconds; retry Select area.";
					SelectionStatus =
						"Detailed capture timed out without blocking emulation.";
				}
				if(_authoringEnablePending ||
					!_authoringCaptureEnabled) {
					return;
				}
			}
			FlushLivePreview();
			if(!_captureEnabled ||
				!_snapshotPending) {
				return;
			}
			UInt64 frameNumber = renderer.CaptureFrame;
			if(frameNumber == 0 ||
				frameNumber == _captureAfterFrame) {
				return;
			}
			LogSelectionStage("frame-ready");
			bool wasPaused = EmuApi.IsPaused();
			if(!wasPaused) {
				LogSelectionStage("pause-begin");
				EmuApi.Pause();
				LogSelectionStage("pause-complete");
				_pausedByEditor = true;
			}
			LogSelectionStage("snapshot-copy-begin");
			if(!TryCaptureSnapshot(frameNumber)) {
				LogSelectionStage("snapshot-copy-missed");
				if(!wasPaused) {
					EmuApi.Resume();
					if(_pausedByEditor) {
						_pausedByEditor = false;
					}
				}
				_captureAfterFrame = frameNumber;
				Status =
					"Detailed frame rotated out before it could be frozen; retrying next frame.";
				return;
			}
			LogSelectionStage("snapshot-copy-complete");
			_snapshotPending = false;
			if(_authoringCaptureEnabled) {
				LogSelectionStage("authoring-disable-begin");
				VoxelApi.
					SetSnesVoxelAuthoringCaptureEnabled(
						false
					);
				_authoringCaptureEnabled = false;
				LogSelectionStage("authoring-disable-complete");
			}
			StartPointSelection();
		}

		public void SetSoftEdges(bool enabled)
		{
			if(_activeTransformSignatures.Count == 0) {
				UpdateTileTransformPresentation();
				Status = "Select at least one reusable 8x8 tile before changing edge lighting.";
				return;
			}
			int changedCount = 0;
			foreach(UInt64 signature in _activeTransformSignatures) {
				VoxelAreaTileAsset asset = _assets[signature];
				if(asset.SoftEdges == enabled) {
					continue;
				}
				asset.SoftEdges = enabled;
				UpdateTransformDirty(asset);
				asset.TransformPreviewPending = true;
				_pendingPreview.Add(signature);
				changedCount++;
			}
			SoftEdgesSelected = enabled;
			UpdateDirtyStatus();
			Status = changedCount == 0
				? $"The selected tiles already use {(enabled ? "soft" : "hard")} edge lighting."
				: $"Previewing {(enabled ? "soft" : "hard")} edge lighting on {changedCount} selected reusable 8x8 tiles.";
		}

		public void AdjustBrushGray(int delta)
		{
			BrushGray = Math.Clamp(
				BrushGray + delta,
				0,
				255
			);
		}

		public void AdjustZoom(int direction)
		{
			if(direction == 0) {
				return;
			}
			Zoom = Math.Clamp(
				Zoom + direction,
				1,
				24
			);
		}
	}
}
