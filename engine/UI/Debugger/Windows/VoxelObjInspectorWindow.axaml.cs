using Avalonia;
using Avalonia.Controls;
using Avalonia.Markup.Xaml;
using Avalonia.Threading;
using Mesen.Debugger.ViewModels;
using Mesen.Utilities;
using System;

namespace Mesen.Debugger.Windows
{
	public sealed class VoxelObjInspectorWindow : MesenWindow
	{
		private readonly DispatcherTimer _timer;
		private readonly VoxelObjInspectorViewModel _model;

		public VoxelObjInspectorWindow()
		{
			InitializeComponent();
#if DEBUG
			this.AttachDevTools();
#endif
			_model = new VoxelObjInspectorViewModel();
			DataContext = _model;
			_timer = new DispatcherTimer(
				TimeSpan.FromMilliseconds(100),
				DispatcherPriority.Background,
				(_, _) => _model.Refresh()
			);
		}

		private void InitializeComponent()
		{
			AvaloniaXamlLoader.Load(this);
		}

		protected override void OnOpened(EventArgs e)
		{
			base.OnOpened(e);
			if(Design.IsDesignMode) {
				return;
			}

			if(_model.StartCapture()) {
				_timer.Start();
				_model.Refresh();
			}
		}

		protected override void OnClosing(WindowClosingEventArgs e)
		{
			_timer.Stop();
			_model.StopCapture();
			base.OnClosing(e);
		}

		private void OnReloadProfileClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.ReloadProfile();
		}

		private void OnClearElementsClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.ClearObservedElements();
		}

		private void OnCopySignatureClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			if(_model.SelectedObject != null) {
				ApplicationHelper.GetMainWindow()?.Clipboard?.SetTextAsync(_model.SelectedObject.Signature);
			}
		}

		private void OnCopyRuleClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			string rule = _model.GetSelectedRuleTemplate();
			if(rule.Length > 0) {
				ApplicationHelper.GetMainWindow()?.Clipboard?.SetTextAsync(rule);
			}
		}

		private void OnCopySceneSignatureClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			if(_model.SceneSignature != "unavailable") {
				ApplicationHelper.GetMainWindow()?.Clipboard?.SetTextAsync(_model.SceneSignature);
			}
		}

		private void OnCopyDiagnosticsClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			ApplicationHelper.GetMainWindow()?.Clipboard?.SetTextAsync(_model.GetDiagnosticText());
		}

		private void OnSoftEdgesClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			if(sender is CheckBox checkBox) {
				_model.SetSoftEdges(checkBox.IsChecked == true);
			}
		}

		private void OnApplyCameraClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.ApplyLiveCamera();
		}

		private void OnClearCameraClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.ClearLiveCamera();
		}

		private void OnSaveCameraClick(object? sender, Avalonia.Interactivity.RoutedEventArgs e)
		{
			_model.SaveCameraToProfile();
		}
	}
}
