using Avalonia;
using Mesen.Interop;
using Mesen.Voxel;
using ReactiveUI;
using ReactiveUI.Fody.Helpers;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Reactive.Linq;

namespace Mesen.Debugger.ViewModels
{
	public enum VoxelAreaMaskTool
	{
		Brush,
		Rectangle,
		Ellipse,
		FreehandLasso,
		PolygonLasso,
		Connected
	}

	public sealed partial class VoxelAreaEditorViewModel
	{
		private readonly VoxelAreaPixelSelectionMask
			_pixelSelectionMask = new();
		private readonly VoxelAreaEditHistory _editHistory = new();
		private VoxelAreaEditTransactionBuilder?
			_activeEditTransaction;
		private PixelPoint? _maskGestureStart;
		private PixelPoint? _maskGestureLast;
		private readonly List<PixelPoint> _maskGesturePoints = new();
		private VoxelAreaMaskCombineMode _maskGestureCombineMode;
		private bool _maskGestureActive;
		private readonly Dictionary<
			(UInt64 Signature, int PixelIndex),
			byte
		> _proceduralPreviewValues = new();
		private readonly HashSet<UInt64>
			_proceduralPreviewSignatures = new();
		private VoxelAreaPaintChannel _proceduralPreviewChannel;

		[Reactive] public bool IsMaskEditMode { get; set; }
		[Reactive] public int MaskToolIndex { get; set; }
		[Reactive] public int MaskCombineModeIndex { get; set; }
		[Reactive] public int MaskBrushSize { get; set; } = 1;
		[Reactive] public bool MaskEightConnected { get; set; }
		[Reactive] public string PixelMaskStatus {
			get;
			private set;
		} = "No pixel mask";
		[Reactive] public bool CanUndo { get; private set; }
		[Reactive] public bool CanRedo { get; private set; }
		[Reactive] public bool IsProceduralPreviewActive {
			get;
			private set;
		}
		[Reactive] public int ProceduralPresetIndex { get; set; } =
			(int)VoxelProceduralPreset.EdgeToCenter;
		[Reactive] public int ProceduralScopeIndex { get; set; }
		[Reactive] public int ProceduralCurveIndex { get; set; } =
			(int)VoxelProceduralCurve.Smoothstep;
		[Reactive] public int ProceduralBlendIndex { get; set; }
		[Reactive] public int ProceduralLow { get; set; }
		[Reactive] public int ProceduralHigh { get; set; } = 255;
		[Reactive] public double ProceduralStrength { get; set; } = 100.0;
		[Reactive] public double ProceduralFeather { get; set; } = 1.0;
		[Reactive] public double ProceduralRotation { get; set; }
		[Reactive] public double ProceduralCenterX { get; set; }
		[Reactive] public double ProceduralCenterY { get; set; }
		[Reactive] public double ProceduralScaleX { get; set; } = 1.0;
		[Reactive] public double ProceduralScaleY { get; set; } = 1.0;
		[Reactive] public double ProceduralFrequency { get; set; } = 2.0;
		[Reactive] public double ProceduralPhase { get; set; }
		[Reactive] public double ProceduralPower { get; set; } = 2.0;
		[Reactive] public double ProceduralRoundness { get; set; } = 0.5;
		[Reactive] public double ProceduralPlateau { get; set; } = 0.45;
		[Reactive] public double ProceduralRingRadius { get; set; } = 0.58;
		[Reactive] public double ProceduralRingWidth { get; set; } = 0.18;
		[Reactive] public double ProceduralCornerTopLeft { get; set; }
		[Reactive] public double ProceduralCornerTopRight { get; set; } = 100.0;
		[Reactive] public double ProceduralCornerBottomLeft { get; set; }
		[Reactive] public double ProceduralCornerBottomRight { get; set; } = 100.0;
		[Reactive] public int ProceduralTerraces { get; set; }
		[Reactive] public int ProceduralOctaves { get; set; } = 4;
		[Reactive] public int ProceduralSeed { get; set; } = 1;
		[Reactive] public bool ProceduralInvert { get; set; }
		[Reactive] public string ProceduralStatus {
			get;
			private set;
		} = "Choose a preset, then Preview.";
		[Reactive] public string ProceduralPresetHelp {
			get;
			private set;
		} = "Build height from the distance between the selected object's edge and center.";

		public IReadOnlyList<string> MaskTools { get; } = new[] {
			"Brush", "Rectangle", "Ellipse", "Freehand lasso",
			"Polygon lasso", "Connected object"
		};
		public IReadOnlyList<string> MaskCombineModes { get; } = new[] {
			"Replace", "Add", "Subtract", "Intersect"
		};
		public IReadOnlyList<string> ProceduralScopes { get; } = new[] {
			"Each island", "Whole mask"
		};
		public IReadOnlyList<string> ProceduralCurves { get; } = new[] {
			"Linear", "Smoothstep", "Smootherstep", "Ease in",
			"Ease out", "Power"
		};
		public IReadOnlyList<string> ProceduralBlendModes { get; } = new[] {
			"Replace", "Add", "Subtract", "Maximum", "Minimum",
			"Multiply"
		};
		public IReadOnlyList<string> ProceduralPresets { get; } =
			Enum.GetValues<VoxelProceduralPreset>().
				Select(GetProceduralPresetName).
				ToArray();

		private void InitializeMaskAndProcedural()
		{
			AddDisposable(
				this.WhenAnyValue(x => x.IsMaskEditMode).
					Subscribe(enabled => {
						CancelMaskGesture();
						if(enabled) {
							FinishValueAdjustmentSession();
							EndRelativePaintSession();
							CommitEditTransaction();
							CancelProceduralPreview();
						}
						QueueActiveBitmapRefresh();
					})
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.ProceduralPresetIndex,
					x => x.ProceduralScopeIndex,
					x => x.ProceduralCurveIndex,
					x => x.ProceduralBlendIndex,
					x => x.ProceduralLow,
					x => x.ProceduralHigh,
					x => x.ProceduralStrength
				).Skip(1).Subscribe(_ => {
					UpdateProceduralPresetHelp();
					RefreshProceduralPreviewIfActive();
				})
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.ProceduralFeather,
					x => x.ProceduralRotation,
					x => x.ProceduralCenterX,
					x => x.ProceduralCenterY,
					x => x.ProceduralScaleX,
					x => x.ProceduralScaleY,
					x => x.ProceduralFrequency
				).Skip(1).Subscribe(_ =>
					RefreshProceduralPreviewIfActive()
				)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.ProceduralPhase,
					x => x.ProceduralPower,
					x => x.ProceduralRoundness,
					x => x.ProceduralPlateau,
					x => x.ProceduralRingRadius,
					x => x.ProceduralRingWidth,
					x => x.ProceduralTerraces
				).Skip(1).Subscribe(_ =>
					RefreshProceduralPreviewIfActive()
				)
			);
			AddDisposable(
				this.WhenAnyValue(
					x => x.ProceduralOctaves,
					x => x.ProceduralSeed,
					x => x.ProceduralInvert,
					x => x.ProceduralCornerTopLeft,
					x => x.ProceduralCornerTopRight,
					x => x.ProceduralCornerBottomLeft,
					x => x.ProceduralCornerBottomRight
				).Skip(1).Subscribe(_ =>
					RefreshProceduralPreviewIfActive()
				)
			);
		}

		private void ResetPixelSelectionMask()
		{
			_pixelSelectionMask.Reset(
				_selection.Width,
				_selection.Height,
				LayerCount,
				selected: false
			);
			if(_selection.Width <= 0 || _selection.Height <= 0) {
				UpdatePixelMaskStatus();
				return;
			}
			for(int layer = 0; layer < LayerCount; layer++) {
				ForEachSelectionPixel(layer, (x, y, pixel) => {
					if(pixel.IsAvailable) {
						_pixelSelectionMask.SetSelected(
							layer, x, y, true
						);
					}
				});
			}
			UpdatePixelMaskStatus();
		}

		private void RestorePixelMask(
			IReadOnlyList<VoxelAreaMaskSpan> spans
		)
		{
			ArgumentNullException.ThrowIfNull(spans);
			_pixelSelectionMask.SetAll(false);
			foreach(VoxelAreaMaskSpan span in spans) {
				for(int x = span.X; x < span.X + span.Length; x++) {
					_pixelSelectionMask.SetSelected(
						span.Layer,
						x,
						span.Y,
						true
					);
				}
			}
			UpdatePixelMaskStatus();
			QueueActiveBitmapRefresh();
		}

		private bool IsPaintPixelSelected(int layer, int x, int y)
		{
			return _pixelSelectionMask.IsSelected(layer, x, y);
		}

		private Rect GetMaskPointerPreviewRect(PixelPoint position)
		{
			VoxelAreaMaskTool tool =
				(VoxelAreaMaskTool)Math.Clamp(
					MaskToolIndex,
					0,
					Enum.GetValues<VoxelAreaMaskTool>().Length - 1
				);
			if(tool != VoxelAreaMaskTool.Brush) {
				return new Rect(position.X, position.Y, 1, 1);
			}
			int size = Math.Clamp(MaskBrushSize, 1, 32);
			int offset = -(size - 1) / 2;
			int left = Math.Clamp(position.X + offset, 0, _selection.Width);
			int top = Math.Clamp(position.Y + offset, 0, _selection.Height);
			int right = Math.Clamp(
				position.X + offset + size,
				0,
				_selection.Width
			);
			int bottom = Math.Clamp(
				position.Y + offset + size,
				0,
				_selection.Height
			);
			return new Rect(
				left,
				top,
				Math.Max(0, right - left),
				Math.Max(0, bottom - top)
			);
		}

		private bool IsPixelMaskBoundary(int layer, int x, int y)
		{
			if(!IsPaintPixelSelected(layer, x, y)) {
				return false;
			}
			(int X, int Y)[] neighbors = {
				(-1, 0), (1, 0), (0, -1), (0, 1)
			};
			foreach((int X, int Y) offset in neighbors) {
				int neighborX = x + offset.X;
				int neighborY = y + offset.Y;
				if(neighborX < 0 || neighborY < 0 ||
					neighborX >= _selection.Width ||
					neighborY >= _selection.Height ||
					!IsPaintPixelSelected(
						layer,
						neighborX,
						neighborY
					)) {
					return true;
				}
			}
			return false;
		}

		private bool TryGetSelectedAssetPixel(
			int layer,
			int x,
			int y,
			out VoxelAreaTileAsset asset,
			out int index
		)
		{
			asset = null!;
			index = 0;
			return IsPaintPixelSelected(layer, x, y) &&
				TryGetAssetPixel(layer, x, y, out asset, out index);
		}

		private bool[] GetAvailablePixelMask(int layer)
		{
			int pixelCount = checked(
				_selection.Width * _selection.Height
			);
			bool[] available = new bool[pixelCount];
			if(layer < 0 || layer >= LayerCount || pixelCount == 0) {
				return available;
			}
			ForEachSelectionPixel(layer, (x, y, pixel) => {
				available[y * _selection.Width + x] =
					pixel.IsAvailable;
			});
			return available;
		}

		public bool HandleMaskPointer(
			PixelPoint position,
			bool pointerPressed,
			bool rightButton,
			bool addModifier,
			bool subtractModifier,
			bool intersectModifier,
			int clickCount
		)
		{
			if(!IsMaskEditMode || _capturePreviewOnly ||
				_selection.Width <= 0 || _selection.Height <= 0) {
				return false;
			}
			position = new PixelPoint(
				Math.Clamp(position.X, 0, _selection.Width - 1),
				Math.Clamp(position.Y, 0, _selection.Height - 1)
			);
			VoxelAreaMaskCombineMode combine =
				rightButton || subtractModifier
					? VoxelAreaMaskCombineMode.Subtract
					: intersectModifier
						? VoxelAreaMaskCombineMode.Intersect
						: addModifier
							? VoxelAreaMaskCombineMode.Add
							: (VoxelAreaMaskCombineMode)Math.Clamp(
								MaskCombineModeIndex,
								0,
								Enum.GetValues<VoxelAreaMaskCombineMode>().Length - 1
							);
			VoxelAreaMaskTool tool =
				(VoxelAreaMaskTool)Math.Clamp(
					MaskToolIndex,
					0,
					Enum.GetValues<VoxelAreaMaskTool>().Length - 1
				);
			_maskGestureLast = position;

			if(tool == VoxelAreaMaskTool.Connected && pointerPressed) {
				bool[] available = GetAvailablePixelMask(_activeLayerIndex);
				ApplyMaskCandidate(
					VoxelAreaMaskOperations.Connected(
						available,
						_selection.Width,
						_selection.Height,
						position,
						MaskEightConnected
					),
					combine,
					"Connected mask"
				);
				return true;
			}

			if(tool == VoxelAreaMaskTool.PolygonLasso) {
				if(pointerPressed) {
					if(!_maskGestureActive) {
						_maskGestureActive = true;
						_maskGestureCombineMode = combine;
						_maskGesturePoints.Clear();
					}
					if(_maskGesturePoints.Count == 0 ||
						_maskGesturePoints[^1] != position) {
						_maskGesturePoints.Add(position);
					}
					if(clickCount >= 2 && _maskGesturePoints.Count >= 3) {
						FinishPolygonMask();
					} else {
						Status = $"Polygon mask: {_maskGesturePoints.Count} point(s). Double-click to close; Escape cancels.";
					}
				}
				return true;
			}

			if(pointerPressed) {
				_maskGestureStart = position;
				_maskGestureActive = true;
				_maskGestureCombineMode = combine;
				_maskGesturePoints.Clear();
				_maskGesturePoints.Add(position);
				if(tool == VoxelAreaMaskTool.Brush) {
					CommitEditTransaction();
					BeginEditTransaction("Mask brush");
					if(combine == VoxelAreaMaskCombineMode.Replace) {
						ApplyMaskCandidateInActiveTransaction(
							new bool[checked(_selection.Width * _selection.Height)],
							VoxelAreaMaskCombineMode.Replace
						);
						_maskGestureCombineMode = VoxelAreaMaskCombineMode.Add;
					}
				}
			}

			if(tool == VoxelAreaMaskTool.Brush && _maskGestureActive) {
				ApplyMaskCandidateInActiveTransaction(
					VoxelAreaMaskOperations.Brush(
						_selection.Width,
						_selection.Height,
						position,
						Math.Clamp(MaskBrushSize, 1, 32)
					),
					_maskGestureCombineMode
				);
				RefreshMaskPresentation("Mask brush");
			} else if(tool == VoxelAreaMaskTool.FreehandLasso &&
				_maskGestureActive &&
				(_maskGesturePoints.Count == 0 ||
					_maskGesturePoints[^1] != position)) {
				_maskGesturePoints.Add(position);
			}
			return true;
		}

		public void EndMaskGesture()
		{
			if(!_maskGestureActive || !IsMaskEditMode) {
				return;
			}
			VoxelAreaMaskTool tool =
				(VoxelAreaMaskTool)Math.Clamp(
					MaskToolIndex,
					0,
					Enum.GetValues<VoxelAreaMaskTool>().Length - 1
				);
			if(tool == VoxelAreaMaskTool.PolygonLasso) {
				return;
			}
			if(tool == VoxelAreaMaskTool.Brush) {
				CommitEditTransaction();
				CancelMaskGesture();
				return;
			}
			PixelPoint start = _maskGestureStart ??
				_maskGestureLast ?? default;
			PixelPoint end = _maskGestureLast ?? start;
			bool[] candidate = tool switch {
				VoxelAreaMaskTool.Rectangle =>
					VoxelAreaMaskOperations.Rectangle(
						_selection.Width,
						_selection.Height,
						start,
						end
					),
				VoxelAreaMaskTool.Ellipse =>
					VoxelAreaMaskOperations.Ellipse(
						_selection.Width,
						_selection.Height,
						start,
						end
					),
				VoxelAreaMaskTool.FreehandLasso =>
					VoxelAreaMaskOperations.Polygon(
						_selection.Width,
						_selection.Height,
						_maskGesturePoints
					),
				_ => Array.Empty<bool>()
			};
			if(candidate.Length > 0) {
				ApplyMaskCandidate(
					candidate,
					_maskGestureCombineMode,
					$"{tool} mask"
				);
			}
			CancelMaskGesture();
		}

		public void CancelMaskGesture()
		{
			_maskGestureActive = false;
			_maskGestureStart = null;
			_maskGestureLast = null;
			_maskGesturePoints.Clear();
		}

		private void FinishPolygonMask()
		{
			ApplyMaskCandidate(
				VoxelAreaMaskOperations.Polygon(
					_selection.Width,
					_selection.Height,
					_maskGesturePoints
				),
				_maskGestureCombineMode,
				"Polygon mask"
			);
			CancelMaskGesture();
		}

		public void SelectAllMask()
		{
			if(!CanEditPixelMask()) return;
			ApplyMaskCandidate(
				GetAvailablePixelMask(_activeLayerIndex),
				VoxelAreaMaskCombineMode.Replace,
				"Select all pixels"
			);
		}

		public void ClearPixelMask()
		{
			if(!CanEditPixelMask()) return;
			ApplyMaskCandidate(
				new bool[checked(_selection.Width * _selection.Height)],
				VoxelAreaMaskCombineMode.Replace,
				"Clear pixel mask"
			);
		}

		public void InvertPixelMask()
		{
			if(!CanEditPixelMask()) return;
			bool[] current = _pixelSelectionMask.CopyLayer(
				_activeLayerIndex
			);
			bool[] available = GetAvailablePixelMask(_activeLayerIndex);
			ApplyMaskCandidate(
				VoxelAreaMaskOperations.Invert(
					current,
					available,
					_selection.Width,
					_selection.Height
				),
				VoxelAreaMaskCombineMode.Replace,
				"Invert pixel mask"
			);
		}

		public void GrowPixelMask()
		{
			MorphPixelMask(grow: true);
		}

		public void ShrinkPixelMask()
		{
			MorphPixelMask(grow: false);
		}

		private void MorphPixelMask(bool grow)
		{
			if(!CanEditPixelMask()) return;
			bool[] current = _pixelSelectionMask.CopyLayer(
				_activeLayerIndex
			);
			bool[] available = GetAvailablePixelMask(_activeLayerIndex);
			ApplyMaskCandidate(
				grow
					? VoxelAreaMaskOperations.Grow(
						current, available,
						_selection.Width, _selection.Height,
						MaskEightConnected
					)
					: VoxelAreaMaskOperations.Shrink(
						current, available,
						_selection.Width, _selection.Height,
						MaskEightConnected
					),
				VoxelAreaMaskCombineMode.Replace,
				grow ? "Grow pixel mask" : "Shrink pixel mask"
			);
		}

		public void OutlinePixelMask()
		{
			if(!CanEditPixelMask()) return;
			ApplyMaskCandidate(
				VoxelAreaMaskOperations.Outline(
					_pixelSelectionMask.CopyLayer(_activeLayerIndex),
					_selection.Width,
					_selection.Height,
					MaskEightConnected
				),
				VoxelAreaMaskCombineMode.Replace,
				"Outline pixel mask"
			);
		}

		private void ApplyMaskCandidate(
			bool[] candidate,
			VoxelAreaMaskCombineMode combine,
			string name
		)
		{
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			CommitEditTransaction();
			CancelProceduralPreview();
			BeginEditTransaction(name);
			ApplyMaskCandidateInActiveTransaction(candidate, combine);
			CommitEditTransaction();
			RefreshMaskPresentation(name);
		}

		private void ApplyMaskCandidateInActiveTransaction(
			bool[] candidate,
			VoxelAreaMaskCombineMode combine
		)
		{
			bool[] available = GetAvailablePixelMask(_activeLayerIndex);
			_pixelSelectionMask.Apply(
				_activeLayerIndex,
				candidate,
				available,
				combine,
				(index, before, after) =>
					_activeEditTransaction?.RecordMask(
						new VoxelAreaMaskEditKey(
							_activeLayerIndex,
							index
						),
						before,
						after
					)
			);
		}

		private void RefreshMaskPresentation(string operation)
		{
			CancelProceduralPreview();
			UpdatePixelMaskStatus();
			QueueActiveBitmapRefresh();
			Status = $"{operation}. {PixelMaskStatus}";
		}

		private bool CanEditPixelMask()
		{
			bool ready = _selection.Width > 0 &&
				_selection.Height > 0 &&
				_pixelSelectionMask.Width == _selection.Width &&
				_pixelSelectionMask.Height == _selection.Height &&
				_activeLayerIndex >= 0 &&
				_activeLayerIndex < _pixelSelectionMask.LayerCount;
			if(!ready) {
				Status = "Select an area and editing layer before changing the pixel mask.";
			}
			return ready;
		}

		private void UpdatePixelMaskStatus()
		{
			if(_selection.Width <= 0 || _selection.Height <= 0 ||
				_pixelSelectionMask.LayerCount != LayerCount ||
				_pixelSelectionMask.Width != _selection.Width ||
				_pixelSelectionMask.Height != _selection.Height) {
				PixelMaskStatus = "No pixel mask";
				CanExportSelection = false;
				return;
			}
			bool[] available = GetAvailablePixelMask(_activeLayerIndex);
			int selectedScreen = _pixelSelectionMask.CountSelected(
				_activeLayerIndex,
				available
			);
			int availableScreen = available.Count(value => value);
			HashSet<(UInt64 Signature, int PixelIndex)> selectedTexels =
				new();
			ForEachSelectionPixel(_activeLayerIndex, (x, y, pixel) => {
				if(!_pixelSelectionMask.IsSelected(
					_activeLayerIndex, x, y
				) || !pixel.IsAvailable) {
					return;
				}
				int uvX = pixel.Uv & 0x07;
				int uvY = (pixel.Uv >> 4) & 0x07;
				if(uvX < 8 && uvY < 8) {
					selectedTexels.Add((
						pixel.TileSignature,
						uvY * 8 + uvX
					));
				}
			});
			int aliasCount = 0;
			for(int y = 0; y < _latestHeight; y++) {
				for(int x = 0; x < CaptureWidth; x++) {
					SnesVoxelAuthoringPixel pixel =
						_snapshotLayers[_activeLayerIndex][
							y * CaptureWidth + x
						];
					if(!pixel.IsAvailable) continue;
					int uvX = pixel.Uv & 0x07;
					int uvY = (pixel.Uv >> 4) & 0x07;
					if(uvX >= 8 || uvY >= 8 ||
						!selectedTexels.Contains((
							pixel.TileSignature,
							uvY * 8 + uvX
						))) {
						continue;
					}
					int localX = x - _selection.X;
					int localY = y - _selection.Y;
					bool selectedOccurrence =
						localX >= 0 && localY >= 0 &&
						localX < _selection.Width &&
						localY < _selection.Height &&
						_pixelSelectionMask.IsSelected(
							_activeLayerIndex,
							localX,
							localY
						);
					if(!selectedOccurrence) aliasCount++;
				}
			}
			PixelMaskStatus =
				$"{selectedScreen}/{availableScreen} pixels; " +
				$"{selectedTexels.Count} shared texels" +
				(aliasCount > 0
					? $"; {aliasCount} alias occurrence(s) in this frame"
					: "");
			CanExportSelection = !_capturePreviewOnly &&
				_profile != null && selectedScreen > 0;
		}

		public void PreviewProcedural()
		{
			if(IsModelViewActive || _selection.Width <= 0 ||
				_selection.Height <= 0) {
				Status = "Select an editable map before previewing a generator.";
				return;
			}
			FinishValueAdjustmentSession();
			EndRelativePaintSession();
			CommitEditTransaction();
			int pixelCount = checked(
				_selection.Width * _selection.Height
			);
			bool[] mask = new bool[pixelCount];
			byte[] baseValues = new byte[pixelCount];
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					int screenIndex = y * _selection.Width + x;
					if(!TryGetSelectedAssetPixel(
						_activeLayerIndex,
						x,
						y,
						out VoxelAreaTileAsset asset,
						out int assetIndex
					)) {
						continue;
					}
					mask[screenIndex] = true;
					baseValues[screenIndex] =
						asset.GetValues(_activePaintChannel)[assetIndex];
				}
			}
			if(!mask.Any(selected => selected)) {
				Status = "The active pixel mask contains no editable texels.";
				return;
			}

			VoxelProceduralResult generated =
				VoxelProceduralGenerator.Generate(
					CreateProceduralRequest(mask, baseValues)
				);
			Dictionary<
				(UInt64 Signature, int PixelIndex),
				(long Sum, int Count)
			> samples = new();
			for(int y = 0; y < _selection.Height; y++) {
				for(int x = 0; x < _selection.Width; x++) {
					int screenIndex = y * _selection.Width + x;
					if(!generated.ApplyMask[screenIndex] ||
						!TryGetSelectedAssetPixel(
							_activeLayerIndex,
							x,
							y,
							out VoxelAreaTileAsset asset,
							out int assetIndex
						)) {
						continue;
					}
					var key = (asset.Signature, PixelIndex: assetIndex);
					samples.TryGetValue(key, out var sample);
					samples[key] = (
						sample.Sum + generated.Values[screenIndex],
						sample.Count + 1
					);
				}
			}

			QueueProceduralPreviewRestore();
			_proceduralPreviewValues.Clear();
			_proceduralPreviewSignatures.Clear();
			_proceduralPreviewChannel = _activePaintChannel;
			foreach(KeyValuePair<
				(UInt64 Signature, int PixelIndex),
				(long Sum, int Count)
			> pair in samples) {
				_proceduralPreviewValues[pair.Key] =
					(byte)Math.Clamp(
						(int)Math.Round(
							(double)pair.Value.Sum /
								pair.Value.Count,
							MidpointRounding.AwayFromZero
						),
						0,
						255
					);
				_proceduralPreviewSignatures.Add(pair.Key.Signature);
			}
			IsProceduralPreviewActive = true;
			QueueProceduralPreviewUpload();
			QueueActiveBitmapRefresh();
			ProceduralStatus =
				$"Previewing {GetProceduralPresetName((VoxelProceduralPreset)Math.Clamp(ProceduralPresetIndex, 0, ProceduralPresets.Count - 1))} on {_proceduralPreviewValues.Count} shared texels.";
			Status = ProceduralStatus + " Apply commits one undoable edit; Cancel restores the base.";
		}

		public void PreviewRecommendedInitial()
		{
			if(!IsBumpChannelActive ||
				_activePaintChannel != VoxelAreaPaintChannel.Bump) {
				Status = "Select Bump / height before previewing the recommended initial relief.";
				return;
			}
			CancelProceduralPreview();
			bool isObjLayer = _activeLayerIndex == LayerCount - 1;
			ProceduralPresetIndex = (int)(
				isObjLayer
					? VoxelProceduralPreset.AdaptiveRelief
					: VoxelProceduralPreset.Flat
			);
			ProceduralScopeIndex =
				(int)VoxelProceduralScope.EachIsland;
			ProceduralCurveIndex = (int)(
				isObjLayer
					? VoxelProceduralCurve.Smootherstep
					: VoxelProceduralCurve.Linear
			);
			ProceduralBlendIndex =
				(int)VoxelProceduralBlendMode.Replace;
			ProceduralLow = isObjLayer
				? VoxelProceduralGenerator.RecommendedReliefEdgeGray
				: Byte.MaxValue;
			ProceduralHigh = Byte.MaxValue;
			ProceduralStrength = 100.0;
			ProceduralFeather = 0.0;
			ProceduralTerraces = 0;
			ProceduralInvert = false;
			PreviewProcedural();
		}

		private VoxelProceduralRequest CreateProceduralRequest(
			bool[] mask,
			byte[] baseValues
		)
		{
			return new VoxelProceduralRequest {
				Width = _selection.Width,
				Height = _selection.Height,
				Mask = mask,
				BaseValues = baseValues,
				Preset = (VoxelProceduralPreset)Math.Clamp(
					ProceduralPresetIndex, 0, ProceduralPresets.Count - 1
				),
				Scope = (VoxelProceduralScope)Math.Clamp(
					ProceduralScopeIndex, 0, ProceduralScopes.Count - 1
				),
				Curve = (VoxelProceduralCurve)Math.Clamp(
					ProceduralCurveIndex, 0, ProceduralCurves.Count - 1
				),
				BlendMode = (VoxelProceduralBlendMode)Math.Clamp(
					ProceduralBlendIndex, 0, ProceduralBlendModes.Count - 1
				),
				Low = Math.Clamp(ProceduralLow, 0, 255),
				High = Math.Clamp(ProceduralHigh, 0, 255),
				Strength = Math.Clamp(ProceduralStrength, 0.0, 100.0) / 100.0,
				FeatherPixels = Math.Clamp(ProceduralFeather, 0.0, 16.0),
				RotationDegrees = ProceduralRotation,
				CenterX = Math.Clamp(ProceduralCenterX, -1.0, 1.0),
				CenterY = Math.Clamp(ProceduralCenterY, -1.0, 1.0),
				ScaleX = Math.Clamp(ProceduralScaleX, 0.05, 4.0),
				ScaleY = Math.Clamp(ProceduralScaleY, 0.05, 4.0),
				Frequency = Math.Clamp(ProceduralFrequency, 0.05, 64.0),
				Phase = ProceduralPhase,
				Power = Math.Clamp(ProceduralPower, 0.05, 16.0),
				Roundness = Math.Clamp(ProceduralRoundness, 0.0, 1.0),
				Plateau = Math.Clamp(ProceduralPlateau, 0.0, 0.95),
				RingRadius = Math.Clamp(ProceduralRingRadius, 0.0, 1.5),
				RingWidth = Math.Clamp(ProceduralRingWidth, 0.01, 1.0),
				TerraceLevels = Math.Clamp(ProceduralTerraces, 0, 16),
				NoiseOctaves = Math.Clamp(ProceduralOctaves, 1, 8),
				Seed = unchecked((UInt64)(UInt32)ProceduralSeed),
				Invert = ProceduralInvert,
				CornerTopLeft = Math.Clamp(
					ProceduralCornerTopLeft, 0.0, 100.0
				) / 100.0,
				CornerTopRight = Math.Clamp(
					ProceduralCornerTopRight, 0.0, 100.0
				) / 100.0,
				CornerBottomLeft = Math.Clamp(
					ProceduralCornerBottomLeft, 0.0, 100.0
				) / 100.0,
				CornerBottomRight = Math.Clamp(
					ProceduralCornerBottomRight, 0.0, 100.0
				) / 100.0
			};
		}

		private void RefreshProceduralPreviewIfActive()
		{
			if(IsProceduralPreviewActive) {
				PreviewProcedural();
			}
		}

		public void ApplyProceduralPreview()
		{
			if(!IsProceduralPreviewActive ||
				_proceduralPreviewValues.Count == 0) {
				Status = "Start a procedural preview before applying it.";
				return;
			}
			BeginEditTransaction("Procedural generator");
			foreach(KeyValuePair<
				(UInt64 Signature, int PixelIndex),
				byte
			> pair in _proceduralPreviewValues) {
				if(!_assets.TryGetValue(
					pair.Key.Signature,
					out VoxelAreaTileAsset? asset
				)) {
					continue;
				}
				byte[] values = asset.GetValues(_proceduralPreviewChannel);
				byte before = values[pair.Key.PixelIndex];
				byte after = pair.Value;
				if(before == after) continue;
				RecordMapEdit(
					asset,
					_proceduralPreviewChannel,
					pair.Key.PixelIndex,
					before,
					after
				);
				values[pair.Key.PixelIndex] = after;
				UpdateMapDirty(asset, _proceduralPreviewChannel);
				asset.SetPreviewPending(_proceduralPreviewChannel, true);
				_pendingPreview.Add(asset.Signature);
			}
			int count = _proceduralPreviewValues.Count;
			_proceduralPreviewValues.Clear();
			_proceduralPreviewSignatures.Clear();
			IsProceduralPreviewActive = false;
			CommitEditTransaction();
			QueueActiveBitmapRefresh();
			UpdateDirtyStatus();
			ProceduralStatus = $"Applied generator to {count} shared texels.";
			Status = ProceduralStatus;
		}

		public void CancelProceduralPreview()
		{
			if(!IsProceduralPreviewActive &&
				_proceduralPreviewValues.Count == 0) {
				return;
			}
			QueueProceduralPreviewRestore();
			_proceduralPreviewValues.Clear();
			_proceduralPreviewSignatures.Clear();
			IsProceduralPreviewActive = false;
			QueueActiveBitmapRefresh();
			ProceduralStatus = "Procedural preview canceled.";
			Status = ProceduralStatus;
		}

		public void RandomizeProceduralSeed()
		{
			ProceduralSeed = unchecked(
				ProceduralSeed * 1664525 + 1013904223
			);
			if(ProceduralSeed == 0) ProceduralSeed = 1;
		}

		private byte GetEffectiveMapValue(
			VoxelAreaTileAsset asset,
			VoxelAreaPaintChannel channel,
			int index
		)
		{
			if(IsProceduralPreviewActive &&
				channel == _proceduralPreviewChannel &&
				_proceduralPreviewValues.TryGetValue(
					(asset.Signature, index),
					out byte preview
				)) {
				return preview;
			}
			return asset.GetValues(channel)[index];
		}

		private void QueueProceduralPreviewUpload()
		{
			foreach(UInt64 signature in _proceduralPreviewSignatures) {
				if(_assets.TryGetValue(signature, out VoxelAreaTileAsset? asset)) {
					asset.SetPreviewPending(_proceduralPreviewChannel, true);
					_pendingPreview.Add(signature);
				}
			}
		}

		private void QueueProceduralPreviewRestore()
		{
			foreach(UInt64 signature in _proceduralPreviewSignatures) {
				if(_assets.TryGetValue(signature, out VoxelAreaTileAsset? asset)) {
					asset.SetPreviewPending(_proceduralPreviewChannel, true);
					_pendingPreview.Add(signature);
				}
			}
		}

		public void BeginPaintStroke()
		{
			if(!IsMaskEditMode) {
				CancelProceduralPreview();
				FinishValueAdjustmentSession();
				CommitEditTransaction();
				BeginEditTransaction("Brush stroke");
			}
		}

		public void EndPaintStroke()
		{
			if(!IsMaskEditMode) {
				CommitEditTransaction();
			}
		}

		private bool BeginEditTransaction(string name)
		{
			if(_activeEditTransaction != null) {
				return false;
			}
			_activeEditTransaction =
				new VoxelAreaEditTransactionBuilder(name);
			return true;
		}

		private void CommitEditTransaction()
		{
			VoxelAreaEditTransaction? transaction =
				_activeEditTransaction?.Build();
			_activeEditTransaction = null;
			if(transaction != null) {
				_editHistory.Push(transaction);
			}
			UpdateHistoryPresentation();
		}

		private void RecordMapEdit(
			VoxelAreaTileAsset asset,
			VoxelAreaPaintChannel channel,
			int index,
			byte before,
			byte after
		)
		{
			_activeEditTransaction?.RecordMap(
				new VoxelAreaMapEditKey(
					asset.Signature,
					channel,
					index
				),
				before,
				after
			);
		}

		public void Undo()
		{
			CancelProceduralPreview();
			CommitEditTransaction();
			if(!_editHistory.TryUndo(out VoxelAreaEditTransaction transaction)) {
				Status = "Nothing to undo.";
				UpdateHistoryPresentation();
				return;
			}
			ApplyHistoryTransaction(transaction, useAfter: false);
			Status = $"Undid {transaction.Name}.";
		}

		public void Redo()
		{
			CancelProceduralPreview();
			CommitEditTransaction();
			if(!_editHistory.TryRedo(out VoxelAreaEditTransaction transaction)) {
				Status = "Nothing to redo.";
				UpdateHistoryPresentation();
				return;
			}
			ApplyHistoryTransaction(transaction, useAfter: true);
			Status = $"Redid {transaction.Name}.";
		}

		private void ApplyHistoryTransaction(
			VoxelAreaEditTransaction transaction,
			bool useAfter
		)
		{
			foreach(VoxelAreaMapEditDelta delta in transaction.MapDeltas) {
				if(!_assets.TryGetValue(
					delta.Key.Signature,
					out VoxelAreaTileAsset? asset
				)) {
					continue;
				}
				asset.GetValues(delta.Key.Channel)[delta.Key.PixelIndex] =
					useAfter ? delta.After : delta.Before;
				UpdateMapDirty(asset, delta.Key.Channel);
				asset.SetPreviewPending(delta.Key.Channel, true);
				_pendingPreview.Add(asset.Signature);
			}
			foreach(VoxelAreaMaskEditDelta delta in transaction.MaskDeltas) {
				int x = delta.Key.PixelIndex % _selection.Width;
				int y = delta.Key.PixelIndex / _selection.Width;
				_pixelSelectionMask.SetSelected(
					delta.Key.Layer,
					x,
					y,
					useAfter ? delta.After : delta.Before
				);
			}
			UpdateHistoryPresentation();
			UpdatePixelMaskStatus();
			QueueActiveBitmapRefresh();
			UpdateDirtyStatus();
		}

		private void ClearEditHistory()
		{
			_activeEditTransaction = null;
			_editHistory.Clear();
			UpdateHistoryPresentation();
		}

		private void UpdateHistoryPresentation()
		{
			CanUndo = _editHistory.CanUndo;
			CanRedo = _editHistory.CanRedo;
		}

		private static string GetProceduralPresetName(
			VoxelProceduralPreset preset
		)
		{
			return preset switch {
				VoxelProceduralPreset.Flat => "Base / Fill",
				VoxelProceduralPreset.DirectionalGradient => "Base / Directional gradient",
				VoxelProceduralPreset.FourCornerPlane => "Base / Four-corner plane",
				VoxelProceduralPreset.EdgeToCenter => "Base / Edge to center",
				VoxelProceduralPreset.AdaptiveRelief => "Base / Adaptive relief",
				VoxelProceduralPreset.Quadtree => "Stylized / Quadtree",
				VoxelProceduralPreset.CircleCone => "Round / Circle cone",
				VoxelProceduralPreset.EllipseCone => "Round / Ellipse cone",
				VoxelProceduralPreset.HemisphereDome => "Round / Hemisphere dome",
				VoxelProceduralPreset.Bowl => "Round / Bowl",
				VoxelProceduralPreset.Ring => "Round / Ring",
				VoxelProceduralPreset.Crater => "Round / Crater",
				VoxelProceduralPreset.RadialRipple => "Round / Radial ripple",
				VoxelProceduralPreset.RectangleEdgeToCenter => "Box / Edge to center",
				VoxelProceduralPreset.RoundedBoxPillow => "Box / Rounded pillow",
				VoxelProceduralPreset.SquarePyramid => "Box / Square pyramid",
				VoxelProceduralPreset.DiamondPyramid => "Box / Diamond pyramid",
				VoxelProceduralPreset.Plateau => "Box / Beveled plateau",
				VoxelProceduralPreset.Frame => "Box / Raised frame",
				VoxelProceduralPreset.InsetSteps => "Box / Inset steps",
				VoxelProceduralPreset.CapsuleHorizontal => "Round / Horizontal capsule",
				VoxelProceduralPreset.CapsuleVertical => "Round / Vertical capsule",
				VoxelProceduralPreset.ConeHorizontal => "Directional / Horizontal cone",
				VoxelProceduralPreset.ConeVertical => "Directional / Vertical cone",
				VoxelProceduralPreset.CylinderHorizontal => "Round / Horizontal cylinder",
				VoxelProceduralPreset.CylinderVertical => "Round / Vertical cylinder",
				VoxelProceduralPreset.DirectionalWedge => "Directional / Cone wedge",
				VoxelProceduralPreset.RidgeHorizontal => "Directional / Horizontal ridge",
				VoxelProceduralPreset.RidgeVertical => "Directional / Vertical ridge",
				VoxelProceduralPreset.BilateralRamp => "Directional / Bilateral ramp",
				VoxelProceduralPreset.SineWave => "Pattern / Linear wave",
				VoxelProceduralPreset.RadialWave => "Pattern / Radial wave",
				VoxelProceduralPreset.SpiralWave => "Pattern / Spiral wave",
				VoxelProceduralPreset.Stripes => "Pattern / Stripes",
				VoxelProceduralPreset.Checker => "Pattern / Checker",
				VoxelProceduralPreset.Terraces => "Pattern / Terraces",
				VoxelProceduralPreset.WhiteNoise => "Organic / White noise",
				VoxelProceduralPreset.SmoothNoise => "Organic / Smooth noise",
				VoxelProceduralPreset.FbmTerrain => "Organic / FBM terrain",
				VoxelProceduralPreset.RidgedNoise => "Organic / Ridged noise",
				VoxelProceduralPreset.Cellular => "Organic / Voronoi pebbles",
				VoxelProceduralPreset.Blobs => "Organic / Blobs",
				_ => preset.ToString()
			};
		}

		private void UpdateProceduralPresetHelp()
		{
			VoxelProceduralPreset preset =
				(VoxelProceduralPreset)Math.Clamp(
					ProceduralPresetIndex,
					0,
					ProceduralPresets.Count - 1
				);
			ProceduralPresetHelp = preset switch {
				VoxelProceduralPreset.AdaptiveRelief =>
					"Create the recommended rounded OBJ base: a 25% contour, smooth core and broad central plateau.",
				VoxelProceduralPreset.FourCornerPlane =>
					"Interpolate the four corner percentages below; angle and scale can skew the plane.",
				VoxelProceduralPreset.EdgeToCenter or
				VoxelProceduralPreset.RectangleEdgeToCenter =>
					"Raise every connected object's center from its own irregular boundary.",
				VoxelProceduralPreset.CircleCone or
				VoxelProceduralPreset.EllipseCone or
				VoxelProceduralPreset.HemisphereDome or
				VoxelProceduralPreset.Bowl =>
					"Create a centered round relief; Center, Scale and Edge feather control its silhouette.",
				VoxelProceduralPreset.Ring or
				VoxelProceduralPreset.Crater =>
					"Use Ring and Width for the raised rim; Edge feather softens the selected boundary.",
				VoxelProceduralPreset.ConeHorizontal or
				VoxelProceduralPreset.ConeVertical or
				VoxelProceduralPreset.DirectionalWedge =>
					"Create a tapered directional cone. Angle rotates it; Edge feather switches between hard and soft boundaries.",
				VoxelProceduralPreset.CylinderHorizontal or
				VoxelProceduralPreset.CylinderVertical or
				VoxelProceduralPreset.CapsuleHorizontal or
				VoxelProceduralPreset.CapsuleVertical =>
					"Create a rounded tube/capsule relief; Scale changes its proportions.",
				VoxelProceduralPreset.WhiteNoise or
				VoxelProceduralPreset.SmoothNoise or
				VoxelProceduralPreset.FbmTerrain or
				VoxelProceduralPreset.RidgedNoise or
				VoxelProceduralPreset.Cellular or
				VoxelProceduralPreset.Blobs =>
					"Seed makes the organic pattern reproducible; Frequency, Octaves and Edge feather shape it.",
				VoxelProceduralPreset.SineWave or
				VoxelProceduralPreset.RadialWave or
				VoxelProceduralPreset.SpiralWave or
				VoxelProceduralPreset.RadialRipple =>
					"Frequency sets wave count, Phase moves the wave and Angle rotates directional patterns.",
				VoxelProceduralPreset.Quadtree =>
					"Create blocky, nested plateaus from the active mask for a stylized voxel base.",
				_ =>
					"Generate a reusable starting relief inside the active pixel mask, then refine it with the brush."
			};
		}
	}
}
