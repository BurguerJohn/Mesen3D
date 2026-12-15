using Avalonia;
using Avalonia.Controls;
using Avalonia.Markup.Xaml;
using Avalonia.Threading;
using Mesen.Debugger.ViewModels;
using Mesen.Interop;
using Mesen.Voxel;
using System;

namespace Mesen.Debugger.Windows
{
	public sealed class VoxelProfileSettingsWindow : MesenWindow
	{
		private readonly DispatcherTimer _previewTimer;
		private readonly VoxelProfileSettingsViewModel _model;
		private bool _cameraSessionSubscribed;

		public VoxelProfileSettingsWindow()
		{
			InitializeComponent();
#if DEBUG
			this.AttachDevTools();
#endif
			_model = new VoxelProfileSettingsViewModel();
			DataContext = _model;
			_previewTimer = new DispatcherTimer(
				TimeSpan.FromMilliseconds(100),
				DispatcherPriority.Background,
				(_, _) => _model.ApplyPendingPreview()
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
			if(!_cameraSessionSubscribed) {
				VoxelLiveCameraSession.CameraChanged += OnLiveCameraChanged;
				_cameraSessionSubscribed = true;
			}
			if(_model.Start()) {
				_previewTimer.Start();
			}
		}

		protected override void OnClosing(WindowClosingEventArgs e)
		{
			_previewTimer.Stop();
			_model.Stop();
			base.OnClosing(e);
		}

		protected override void OnClosed(EventArgs e)
		{
			if(_cameraSessionSubscribed) {
				VoxelLiveCameraSession.CameraChanged -= OnLiveCameraChanged;
				_cameraSessionSubscribed = false;
			}
			base.OnClosed(e);
		}

		private void OnLiveCameraChanged(VoxelCameraConfig camera)
		{
			_model.UpdateCameraFromLiveInput(in camera);
		}

		private void OnLivePreviewClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			if(sender is CheckBox checkBox) {
				_model.SetLivePreview(checkBox.IsChecked == true);
			}
		}

		private void OnReloadClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.ReloadFromDisk();
		}

		private void OnSaveClick(
			object? sender,
			Avalonia.Interactivity.RoutedEventArgs e
		)
		{
			_model.Save();
		}
	}
}
