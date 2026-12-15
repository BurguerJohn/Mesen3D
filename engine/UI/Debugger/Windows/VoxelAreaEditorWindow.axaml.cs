using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Markup.Xaml;
using Avalonia.Threading;
using Mesen.Debugger.Controls;
using Mesen.Debugger.ViewModels;
using Mesen.Interop;
using Mesen.Utilities;
using Mesen.Windows;
using System;
using System.IO;

namespace Mesen.Debugger.Windows
{
	public sealed class VoxelAreaEditorWindow : MesenWindow
	{
		private readonly DispatcherTimer _timer;
		private readonly VoxelAreaEditorViewModel _model;
		private bool _suppressPaintUntilLeftRelease;

		public VoxelAreaEditorWindow()
		{
			LogStartupStage("window-constructor-begin");
			InitializeComponent();
			LogStartupStage("xaml-load-complete");
#if DEBUG
			this.AttachDevTools();
#endif
			_model = new VoxelAreaEditorViewModel();
			LogStartupStage("view-model-constructor-complete");
			DataContext = _model;
			_timer = new DispatcherTimer(
				TimeSpan.FromMilliseconds(33),
				DispatcherPriority.Background,
				(_, _) => _model.Refresh()
			);
			LogStartupStage("window-constructor-complete");
		}

		private static void LogStartupStage(string stage)
		{
			try {
				EmuApi.WriteLogEntry(
					"[Diagnostic] Voxel Area Editor window: stage=" +
					stage + "."
				);
			} catch {
				// Diagnostics must never interfere with opening the window.
			}
		}

		private void InitializeComponent()
		{
			AvaloniaXamlLoader.Load(this);
		}

		protected override void OnOpened(EventArgs e)
		{
			base.OnOpened(e);
			LogStartupStage("opened-event-begin");
			if(Design.IsDesignMode) {
				return;
			}
			if(_model.Start()) {
				LogStartupStage("view-model-start-complete");
				_timer.Start();
				_model.Refresh();
				LogStartupStage("first-refresh-complete");
			}
		}

		protected override void OnClosing(
			WindowClosingEventArgs e
		)
		{
			_timer.Stop();
			_model.Stop();
			base.OnClosing(e);
		}

		private void OnSelectAreaClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.BeginSelection();
		}

		private void OnLayerClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			if(sender is Control control &&
				control.Tag is object tag &&
				Int32.TryParse(
					tag.ToString(),
					out int layerIndex
				)) {
				_model.SetEditableLayer(layerIndex);
			}
		}

		private void OnPaintChannelClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			if(sender is Control control &&
				control.Tag is object tag &&
				Int32.TryParse(
					tag.ToString(),
					out int channelIndex
				)) {
				_model.SetPaintChannel(channelIndex);
				if(this.FindControl<TabControl>(
					"ToolsTabControl"
				) is TabControl toolsTabs) {
					toolsTabs.SelectedIndex =
						channelIndex == 3 ? 2 : 0;
				}
			}
		}

		private void OnBumpPositionClicked(
			object? sender,
			PositionClickedEventArgs e
		)
		{
			if(e.Properties.IsLeftButtonPressed &&
				e.OriginalEvent is PointerPressedEventArgs &&
				_model.TryBeginModelMove(e.Position)) {
				_suppressPaintUntilLeftRelease = true;
				e.Handled = true;
				return;
			}
			if(e.Properties.IsLeftButtonPressed &&
				e.OriginalEvent is
					PointerPressedEventArgs &&
				_model.TrySelectAreaPoint(
					e.Position
				)) {
				_suppressPaintUntilLeftRelease =
					true;
				e.Handled = true;
				return;
			}
			if(_suppressPaintUntilLeftRelease) {
				e.Handled = true;
				return;
			}
			if((e.Properties.IsLeftButtonPressed ||
				e.Properties.IsRightButtonPressed) &&
				_model.HandleMaskPointer(
					e.Position,
					e.OriginalEvent is PointerPressedEventArgs,
					e.Properties.IsRightButtonPressed,
					e.OriginalEvent.KeyModifiers.HasFlag(
						KeyModifiers.Shift
					),
					e.OriginalEvent.KeyModifiers.HasFlag(
						KeyModifiers.Alt
					),
					e.OriginalEvent.KeyModifiers.HasFlag(
						KeyModifiers.Control
					),
					e.OriginalEvent is PointerPressedEventArgs pressed
						? pressed.ClickCount
						: 0
				)) {
				e.Handled = true;
				return;
			}
			if(e.Properties.IsLeftButtonPressed &&
				_model.TryPlacePivot(e.Position)) {
				e.Handled = true;
				return;
			}
			bool shiftPressed =
				e.OriginalEvent.KeyModifiers.HasFlag(
					KeyModifiers.Shift
				);
			if(shiftPressed &&
				(
					e.Properties.IsLeftButtonPressed ||
					e.Properties.IsRightButtonPressed
				)) {
				if(e.OriginalEvent is PointerPressedEventArgs) {
					_model.BeginPaintStroke();
				}
				_model.PaintRelativeActive(
					e.Position,
					e.Properties.IsLeftButtonPressed
						? 1
						: -1
				);
				e.Handled = true;
			} else if(e.Properties.IsLeftButtonPressed) {
				if(e.OriginalEvent is PointerPressedEventArgs) {
					_model.BeginPaintStroke();
				}
				_model.PaintActive(e.Position);
				e.Handled = true;
			}
		}

		protected override void OnKeyDown(KeyEventArgs e)
		{
			base.OnKeyDown(e);
			if(e.KeyModifiers.HasFlag(KeyModifiers.Control) &&
				(e.Key == Key.Y ||
					(e.Key == Key.Z && e.KeyModifiers.HasFlag(
						KeyModifiers.Shift
					)))) {
				_model.Redo();
				e.Handled = true;
				return;
			}
			if(e.KeyModifiers.HasFlag(KeyModifiers.Control) &&
				e.Key == Key.Z) {
				_model.Undo();
				e.Handled = true;
				return;
			}
			if(e.Key == Key.Escape) {
				_model.CancelMaskGesture();
				_model.CancelProceduralPreview();
				e.Handled = true;
				return;
			}
			if(e.Key == Key.LeftShift ||
				e.Key == Key.RightShift) {
				_model.BeginRelativePaintSession();
			}
		}

		protected override void OnKeyUp(KeyEventArgs e)
		{
			base.OnKeyUp(e);
			if((e.Key == Key.LeftShift ||
				e.Key == Key.RightShift) &&
				!e.KeyModifiers.HasFlag(
					KeyModifiers.Shift
				)) {
				_model.EndRelativePaintSession();
			}
		}

		private void OnBumpPointerMoved(
			object? sender,
			PointerEventArgs e
		)
		{
			if(sender is not PictureViewer viewer) {
				return;
			}
			PointerPoint point =
				e.GetCurrentPoint(viewer);
			if(!point.Properties.
				IsLeftButtonPressed) {
				_suppressPaintUntilLeftRelease =
					false;
			}
			PixelPoint? position =
				viewer.GetGridPointFromMousePoint(
					point.Position
				);
			if(point.Properties.IsLeftButtonPressed && position.HasValue &&
				_model.UpdateModelMove(position.Value)) {
				_suppressPaintUntilLeftRelease = true;
			}
			viewer.MouseOverRect =
				position.HasValue
					? _model.GetPointerPreviewRect(
						position.Value
					)
					: null;
		}

		private void OnBumpPointerReleased(
			object? sender,
			PointerReleasedEventArgs e
		)
		{
			_suppressPaintUntilLeftRelease = false;
			_model.EndMaskGesture();
			_model.EndPaintStroke();
			_model.EndModelMove();
			_model.FlushLivePreviewNow();
		}

		private void OnBumpPointerExited(
			object? sender,
			PointerEventArgs e
		)
		{
			if(sender is PictureViewer viewer) {
				viewer.MouseOverRect = null;
			}
		}

		private void OnCanvasPointerWheelChanged(
			object? sender,
			PointerWheelEventArgs e
		)
		{
			int direction = Math.Sign(e.Delta.Y);
			if(direction != 0) {
				_model.AdjustZoom(direction);
				e.Handled = true;
			}
		}

		private void OnSoftEdgesClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			if(sender is CheckBox checkBox) {
				_model.SetSoftEdges(
					checkBox.IsChecked == true
				);
			}
		}

		private void OnApplyGradientClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.ApplyGradient();
		}

		private void OnApplyEdgeGradientClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.ApplyEdgeGradient();
		}

		private void OnApplyQuadtreeClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.ApplyQuadtree();
		}

		private void OnMaskAllClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.SelectAllMask();
		}

		private void OnMaskClearClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.ClearPixelMask();
		}

		private void OnMaskInvertClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.InvertPixelMask();
		}

		private void OnMaskGrowClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.GrowPixelMask();
		}

		private void OnMaskShrinkClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.ShrinkPixelMask();
		}

		private void OnMaskOutlineClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.OutlinePixelMask();
		}

		private void OnUndoClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.Undo();
		}

		private void OnRedoClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.Redo();
		}

		private void OnProceduralPreviewClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.PreviewProcedural();
		}

		private void OnRecommendedInitialPreviewClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.PreviewRecommendedInitial();
		}

		private void OnProceduralApplyClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.ApplyProceduralPreview();
		}

		private void OnProceduralCancelClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.CancelProceduralPreview();
		}

		private void OnProceduralSeedClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.RandomizeProceduralSeed();
		}

		private void OnSaveAssetClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.SaveAssetCollection();
		}

		private void OnLoadAssetClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.LoadSelectedAssetCollection();
		}

		private void OnDeleteAssetClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.DeleteSelectedAssetCollection();
		}

		private void OnPlacePivotClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.BeginPivotPlacement();
		}

		private async void OnImportModelClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			string modelsDirectory = _model.GetModelsDirectory();
			if(modelsDirectory.Length != 0) {
				Directory.CreateDirectory(modelsDirectory);
			}
			string? path = await FileDialogHelper.OpenFile(
				modelsDirectory.Length != 0 ? modelsDirectory : null,
				this,
				"glb"
			);
			if(!string.IsNullOrWhiteSpace(path)) {
				if(!_model.ImportModel3d(path)) {
					await Mesen.Windows.MessageBox.Show(
						this,
						_model.Status,
						"GLB import",
						MessageBoxButtons.OK,
						MessageBoxIcon.Error
					);
				}
			}
		}

		private async void OnUseProfileModelClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			if(!_model.ImportSingleModelFromProfileDirectory()) {
				await Mesen.Windows.MessageBox.Show(
					this,
					_model.Status,
					"GLB import",
					MessageBoxButtons.OK,
					MessageBoxIcon.Error
				);
			}
		}

		private void OnClearModelClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.ClearModel3d();
		}

		private void OnSaveClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.Save();
		}

		private void OnExportPngClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.ExportSelectedPng();
		}

		private void OnRevertClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.Revert();
		}
	}
}
