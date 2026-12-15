using Mesen.Interop;
using Mesen.ViewModels;
using Mesen.Voxel;
using ReactiveUI;
using ReactiveUI.Fody.Helpers;
using System;
using System.ComponentModel;
using System.Reactive;

namespace Mesen.Debugger.ViewModels
{
	public sealed class VoxelProfileSettingsViewModel : DisposableViewModel
	{
		private readonly string _profilesRoot;
		private VoxelProfile? _profile;
		private bool _loadingFields;
		private bool _profileReloadPending;
		private bool _previewApplied;
		private DateTime _profileReloadNotBeforeUtc;
		private static readonly TimeSpan ProfileReloadDebounce =
			TimeSpan.FromMilliseconds(450);

		[Reactive] public string Status { get; private set; } = "Load a SNES game to edit its voxel profile.";
		[Reactive] public string ProfilePath { get; private set; } = "";
		[Reactive] public int RuntimeModeOptionIndex { get; set; }
		[Reactive] public bool LivePreviewEnabled { get; set; } = true;
		[Reactive] public bool IsDirty { get; private set; }
		[Reactive] public string PathDetailStatus { get; private set; } =
			"Presentation mode follows the enabled Direct and Enhanced features.";
		[Reactive] public int AntiAliasingOptionIndex { get; set; }
		[Reactive] public int InternalResolutionScaleOptionIndex { get; set; } = 1;
		[Reactive] public int DownsampleFilterOptionIndex { get; set; } = 1;
		[Reactive] public int VisibilityOrderingOptionIndex { get; set; } = 3;
		[Reactive] public double PriorityAdvantageVoxelsPerLevel { get; set; } = 10.0;
		public bool IsHybridVisibility =>
			VisibilityOrderingOptionIndex == 1 ||
			VisibilityOrderingOptionIndex == 3;
		public string VisibilityOrderingStatus =>
			VisibilityOrderingOptionIndex switch {
				0 => "Camera depth alone chooses the visible surface.",
				1 => $"Each SNES priority level grants " +
					$"{PriorityAdvantageVoxelsPerLevel:0.##} voxels of " +
					"camera-depth advantage; geometry can still overtake it.",
				2 => "SNES composition priority always wins; camera depth " +
					"orders surfaces only inside the same priority.",
				_ => $"Camera depth alone orders surfaces inside one BG or " +
					$"among OBJs. Between different BGs and BG/OBJ, each SNES " +
					$"priority level grants {PriorityAdvantageVoxelsPerLevel:0.##} " +
					"voxels of advantage."
			};
		public ReactiveCommand<Unit, Unit> ApplyDioramaPresetCommand { get; }
		public ReactiveCommand<Unit, Unit> ResetCameraCommand { get; }

		[Reactive] public bool EnvironmentEnabled { get; set; } = true;
		[Reactive] public double SkyColorR { get; set; } = 0.35;
		[Reactive] public double SkyColorG { get; set; } = 0.50;
		[Reactive] public double SkyColorB { get; set; } = 0.80;
		[Reactive] public double HorizonColorR { get; set; } = 0.80;
		[Reactive] public double HorizonColorG { get; set; } = 0.65;
		[Reactive] public double HorizonColorB { get; set; } = 0.50;
		[Reactive] public double GroundColorR { get; set; } = 0.12;
		[Reactive] public double GroundColorG { get; set; } = 0.10;
		[Reactive] public double GroundColorB { get; set; } = 0.09;
		[Reactive] public double EnvironmentIntensity { get; set; } = 0.75;
		[Reactive] public double SunDiskIntensity { get; set; } = 0.22;
		[Reactive] public double EnvironmentSunAngularRadiusDegrees { get; set; } = 2.0;
		[Reactive] public bool MicroBevelEnabled { get; set; } = true;
		[Reactive] public double MicroBevelWidthVoxels { get; set; } = 0.08;
		[Reactive] public double MicroBevelStrength { get; set; } = 0.40;
		[Reactive] public bool SpecularAaEnabled { get; set; } = true;
		[Reactive] public double SpecularAaStrength { get; set; } = 0.60;
		[Reactive] public bool RayShadowsEnabled { get; set; } = true;
		[Reactive] public double RayShadowAngularRadiusDegrees { get; set; } = 1.5;
		[Reactive] public double ContactShadowStrength { get; set; } = 0.60;
		[Reactive] public bool GtaoEnabled { get; set; } = true;
		[Reactive] public double GtaoRadiusVoxels { get; set; } = 8.0;
		[Reactive] public double GtaoIntensity { get; set; } = 2.0;
		[Reactive] public int GtaoQuality { get; set; } = 3;
		[Reactive] public double GtaoDirectOcclusionStrength { get; set; } = 0.30;
		[Reactive] public double PathUpsampleEdgeSharpness { get; set; } = 0.25;
		[Reactive] public bool BloomEnabled { get; set; } = true;
		[Reactive] public double BloomThreshold { get; set; } = 0.90;
		[Reactive] public double BloomSoftKnee { get; set; } = 0.50;
		[Reactive] public double BloomIntensity { get; set; } = 0.20;
		[Reactive] public double BloomSpread { get; set; } = 1.20;
		[Reactive] public bool ColorGradingEnabled { get; set; } = true;
		[Reactive] public int ToneMapperOptionIndex { get; set; }
		[Reactive] public double GradingContrast { get; set; } = 1.04;
		[Reactive] public double GradingSaturation { get; set; } = 1.04;
		[Reactive] public double GradingTemperature { get; set; }
		[Reactive] public double ShadowTintR { get; set; } = 0.97;
		[Reactive] public double ShadowTintG { get; set; } = 0.99;
		[Reactive] public double ShadowTintB { get; set; } = 1.03;
		[Reactive] public double HighlightTintR { get; set; } = 1.03;
		[Reactive] public double HighlightTintG { get; set; } = 1.01;
		[Reactive] public double HighlightTintB { get; set; } = 0.97;
		[Reactive] public double HighlightSaturation { get; set; } = 1.0;
		[Reactive] public double ReflectionTint { get; set; } = 0.70;
		[Reactive] public bool FresnelEnabled { get; set; } = true;
		[Reactive] public double FresnelStrength { get; set; } = 0.18;
		[Reactive] public double FresnelPower { get; set; } = 3.0;
		[Reactive] public bool EmissionFlickerEnabled { get; set; } = true;
		[Reactive] public double EmissionFlickerStrength { get; set; } = 0.035;
		[Reactive] public double EmissionFlickerSpeedHz { get; set; } = 0.80;
		[Reactive] public bool AerialPerspectiveEnabled { get; set; } = true;
		[Reactive] public double AerialPerspectiveStrength { get; set; } = 0.08;
		[Reactive] public double AerialPerspectiveStartPercent { get; set; } = 45.0;
		[Reactive] public double AerialPerspectiveEndPercent { get; set; } = 90.0;
		[Reactive] public bool VolumetricLightingEnabled { get; set; } = true;
		[Reactive] public double VolumetricScatteringStrength { get; set; } = 0.38;
		[Reactive] public double VolumetricDensity { get; set; } = 0.22;
		[Reactive] public double VolumetricAnisotropy { get; set; } = 0.55;
		[Reactive] public double VolumetricMaxDistanceVoxels { get; set; } = 256.0;
		[Reactive] public double VolumetricNoiseStrength { get; set; } = 0.18;
		[Reactive] public double VolumetricNoiseScaleVoxels { get; set; } = 72.0;
		[Reactive] public double VolumetricNoiseSpeedVoxelsPerSecond { get; set; } = 0.35;

		[Reactive] public double CameraYawDegrees { get; set; } = -8.0;
		[Reactive] public double CameraPitchDegrees { get; set; } = 65.0;
		[Reactive] public double CameraFieldOfViewDegrees { get; set; } = 50.0;
		[Reactive] public double CameraDistance { get; set; } = 300.0;
		[Reactive] public double CameraNearPlane { get; set; } = 1.0;
		[Reactive] public double CameraFarPlane { get; set; } = 512.0;
		[Reactive] public double CameraTargetX { get; set; } = 128.0;
		[Reactive] public double CameraTargetY { get; set; } = 112.0;
		[Reactive] public double CameraTargetZ { get; set; }

		[Reactive] public double LightDirectionX { get; set; } = -0.4;
		[Reactive] public double LightDirectionY { get; set; } = 0.5;
		[Reactive] public double LightDirectionZ { get; set; } = -0.8;
		[Reactive] public double DirectionalColorR { get; set; } = 1.0;
		[Reactive] public double DirectionalColorG { get; set; } = 0.96;
		[Reactive] public double DirectionalColorB { get; set; } = 0.90;
		[Reactive] public double DirectionalIntensity { get; set; } = 1.0;
		[Reactive] public double AmbientColorR { get; set; } = 0.35;
		[Reactive] public double AmbientColorG { get; set; } = 0.45;
		[Reactive] public double AmbientColorB { get; set; } = 0.65;
		[Reactive] public double AmbientIntensity { get; set; } = 0.18;
		[Reactive] public double CameraLightColorR { get; set; } = 1.0;
		[Reactive] public double CameraLightColorG { get; set; } = 0.95;
		[Reactive] public double CameraLightColorB { get; set; } = 0.88;
		[Reactive] public double CameraLightIntensity { get; set; } = 0.15;
		[Reactive] public double CameraLightRange { get; set; } = 512.0;
		[Reactive] public double EmissionIntensity { get; set; } = 1.5;
		[Reactive] public double ExposureCompensationEv { get; set; }
		[Reactive] public double GiIntensity { get; set; } = 0.9;
		[Reactive] public double TransmissionStrength { get; set; } = 0.45;

		[Reactive] public double ProfileMinDepth { get; set; } = 0.25;
		[Reactive] public double ProfileMaxDepth { get; set; } = 1.0;
		[Reactive] public double ProfileOffsetX { get; set; }
		[Reactive] public double ProfileOffsetY { get; set; }
		[Reactive] public double ProfileOffsetZ { get; set; }
		[Reactive] public double Bg1LayerOffsetX { get; set; }
		[Reactive] public double Bg1LayerOffsetY { get; set; }
		[Reactive] public double Bg1LayerOffsetZ { get; set; }
		[Reactive] public double Bg2LayerOffsetX { get; set; }
		[Reactive] public double Bg2LayerOffsetY { get; set; }
		[Reactive] public double Bg2LayerOffsetZ { get; set; }
		[Reactive] public double Bg3LayerOffsetX { get; set; }
		[Reactive] public double Bg3LayerOffsetY { get; set; }
		[Reactive] public double Bg3LayerOffsetZ { get; set; }
		[Reactive] public double Bg4LayerOffsetX { get; set; }
		[Reactive] public double Bg4LayerOffsetY { get; set; }
		[Reactive] public double Bg4LayerOffsetZ { get; set; }
		[Reactive] public double ObjLayerOffsetX { get; set; }
		[Reactive] public double ObjLayerOffsetY { get; set; }
		[Reactive] public double ObjLayerOffsetZ { get; set; }
		[Reactive] public int TileBump { get; set; } = 255;
		[Reactive] public int TileEmission { get; set; }
		[Reactive] public int TileReflection { get; set; }
		[Reactive] public double TileRoughness { get; set; } = 0.75;
		[Reactive] public double TileOffsetX { get; set; }
		[Reactive] public double TileOffsetY { get; set; }
		[Reactive] public double TileOffsetZ { get; set; }
		[Reactive] public bool TileHasPivot { get; set; }
		[Reactive] public double TilePivotX { get; set; }
		[Reactive] public double TilePivotY { get; set; }
		[Reactive] public double TileRotation { get; set; }
		[Reactive] public double TileDisplace { get; set; }
		[Reactive] public double TileWeight { get; set; }
		[Reactive] public double TileDepthMultiplier { get; set; } = 1.0;
		[Reactive] public int TileDensity { get; set; } = 1;
		[Reactive] public double TileRandomness { get; set; }
		[Reactive] public bool TileCurvedVoxels { get; set; }
		[Reactive] public bool TileSoftEdges { get; set; }

		public VoxelProfileSettingsViewModel()
		{
			_profilesRoot = VoxelProfileLoader.GetDefaultProfilesRoot();
			ApplyDioramaPresetCommand = AddDisposable(
				ReactiveCommand.Create(ApplyDioramaPreset)
			);
			ResetCameraCommand = AddDisposable(
				ReactiveCommand.Create(ResetCameraToDefaults)
			);
			PropertyChanged += OnPropertyChanged;
		}

		public bool Start()
		{
			RomInfo romInfo = EmuApi.GetRomInfo();
			if(romInfo.Format == RomFormat.Unknown || romInfo.ConsoleType != ConsoleType.Snes) {
				Status = "Load a SNES ROM before opening Voxel Profile Settings.";
				return false;
			}
			return ReloadFromDisk();
		}

		public bool ReloadFromDisk()
		{
			RestoreSavedProfile();
			string onboardingError =
				VoxelProfileNativeBridge.LoadOrCreateForCurrentRom(
				_profilesRoot,
				out VoxelProfileLoadResult result,
				out _
			);
			if(onboardingError.Length > 0) {
				ProfilePath = result.ProfilePath;
				Status = onboardingError;
				return false;
			}
			if(!result.Success || result.Profile == null) {
				_profile = null;
				ProfilePath = result.ProfilePath;
				Status = result.Error.Length > 0 ? result.Error : "No voxel profile matched the running ROM.";
				return false;
			}

			string nativeError = VoxelProfileNativeBridge.Apply(
				result.Profile,
				result.ProfilePath
			);
			if(nativeError.Length > 0) {
				_profile = null;
				ProfilePath = result.ProfilePath;
				Status = nativeError;
				return false;
			}

			_profile = result.Profile;
			ProfilePath = result.ProfilePath;
			LoadFields(
				result.Profile.RuntimeMode,
				result.Profile.Camera,
				result.Profile.Lighting,
				result.Profile.LayerOffsets,
				result.Profile.Rendering,
				result.Profile.Defaults,
				result.Profile.TileDefaults
			);
			IsDirty = false;
			_profileReloadPending = false;
			_previewApplied = false;
			UpdatePathDetailStatus();
			Status = $"Loaded {result.Profile.Rom.Title}. " +
				$"{PathDetailStatus} Edit a value to preview it live.";
			return true;
		}

		public void ApplyPendingPreview()
		{
			if(!LivePreviewEnabled || _profile == null) {
				return;
			}
			if(!_profileReloadPending ||
				DateTime.UtcNow < _profileReloadNotBeforeUtc) {
				return;
			}
			_profileReloadPending = false;
			ApplyProfilePreview();
		}

		public void SetLivePreview(bool enabled)
		{
			LivePreviewEnabled = enabled;
			if(enabled) {
				ScheduleProfileReload();
				Status = "Live preview enabled; complete profile reload queued.";
			} else {
				RestoreSavedProfile();
				Status = "Live preview paused; renderer restored to the saved profile.";
			}
		}

		public void UpdateCameraFromLiveInput(in VoxelCameraConfig camera)
		{
			bool valid = _profile != null &&
				float.IsFinite(camera.YawDegrees) &&
				float.IsFinite(camera.PitchDegrees) &&
				float.IsFinite(camera.FieldOfViewDegrees) &&
				float.IsFinite(camera.Distance) &&
				float.IsFinite(camera.NearPlane) &&
				float.IsFinite(camera.FarPlane) &&
				float.IsFinite(camera.TargetX) &&
				float.IsFinite(camera.TargetY) &&
				float.IsFinite(camera.TargetZ) &&
				camera.PitchDegrees > 0.0f &&
				camera.PitchDegrees < 90.0f &&
				camera.FieldOfViewDegrees >= 10.0f &&
				camera.FieldOfViewDegrees <= 120.0f &&
				camera.NearPlane > 0.0f &&
				camera.Distance > camera.NearPlane &&
				camera.FarPlane > camera.Distance;
			if(!valid) {
				return;
			}

			_loadingFields = true;
			try {
				CameraYawDegrees = camera.YawDegrees;
				CameraPitchDegrees = camera.PitchDegrees;
				CameraFieldOfViewDegrees = camera.FieldOfViewDegrees;
				CameraDistance = camera.Distance;
				CameraNearPlane = camera.NearPlane;
				CameraFarPlane = camera.FarPlane;
				CameraTargetX = camera.TargetX;
				CameraTargetY = camera.TargetY;
				CameraTargetZ = camera.TargetZ;
			} finally {
				_loadingFields = false;
			}
			IsDirty = true;
			ScheduleProfileReload();
			Status = "Camera position captured from the emulator. Live preview queued; " +
				"click Save profile.json to persist it.";
		}

		public bool Save()
		{
			if(_profile == null || ProfilePath.Length == 0) {
				Status = "No voxel profile is loaded.";
				return false;
			}
			if(!TryGetEditedSettings(
				out VoxelCameraDefinition camera,
				out VoxelLightingDefinition lighting,
				out VoxelRenderingDefinition rendering,
				out VoxelBumpMapConfig defaults,
				out VoxelTileDefaults tileDefaults,
				out VoxelLayerOffsetsDefinition layerOffsets,
				out string validationError
			)) {
				Status = validationError;
				return false;
			}

			string saveError = VoxelProfileGlobalSettings.Save(
				ProfilePath,
				_profile,
				camera,
				lighting,
				defaults,
				tileDefaults,
				rendering,
				layerOffsets,
				RuntimeModeFromIndex(RuntimeModeOptionIndex)
			);
			if(saveError.Length > 0) {
				Status = saveError;
				return false;
			}

			_previewApplied = false;
			_profileReloadPending = false;
			if(!ReloadFromDisk()) {
				return false;
			}
			Status = $"Saved profile.json and applied it at {DateTime.Now:HH:mm:ss}.";
			return true;
		}

		public void Stop()
		{
			RestoreSavedProfile();
		}

		private void RestoreSavedProfile()
		{
			_profileReloadPending = false;
			if(!_previewApplied || _profile == null || ProfilePath.Length == 0) {
				return;
			}
			string error = VoxelProfileNativeBridge.Apply(_profile, ProfilePath);
			_previewApplied = false;
			if(error.Length > 0) {
				Status = $"Unable to restore the saved profile: {error}";
			}
		}

		private void ApplyProfilePreview()
		{
			if(_profile == null) {
				Status = "No voxel profile is loaded.";
				return;
			}
			if(!TryGetEditedSettings(
				out VoxelCameraDefinition camera,
				out VoxelLightingDefinition lighting,
				out VoxelRenderingDefinition rendering,
				out VoxelBumpMapConfig defaults,
				out VoxelTileDefaults tileDefaults,
				out VoxelLayerOffsetsDefinition layerOffsets,
				out string validationError
			)) {
				Status = validationError;
				return;
			}

			VoxelProfile candidate = VoxelProfileGlobalSettings.CreateAuthoredProfile(
				_profile,
				camera,
				lighting,
				defaults,
				tileDefaults,
				rendering,
				layerOffsets,
				RuntimeModeFromIndex(RuntimeModeOptionIndex)
			);
			VoxelElementProfileOverlayResult overlay = VoxelElementProfileOverlay.Apply(
				candidate,
				ProfilePath
			);
			if(!overlay.Success) {
				Status = overlay.Error;
				return;
			}
			string nativeError = VoxelProfileNativeBridge.Apply(candidate, ProfilePath);
			if(nativeError.Length > 0) {
				Status = nativeError;
				return;
			}
			_previewApplied = true;
			UpdatePathDetailStatus();
			Status = $"Complete dirty profile reloaded at {DateTime.Now:HH:mm:ss}. " +
				$"{PathDetailStatus} Click Save to persist it.";
		}

		private void UpdatePathDetailStatus()
		{
			if(HasEnhancedCuboidsRequest()) {
				PathDetailStatus =
					"Deterministic Enhanced Cuboids is active " +
					$"(stable shadows={(RayShadowsEnabled ? "on" : "off")}, " +
					$"GTAO={(GtaoEnabled ? "on" : "off")}, " +
					$"bloom={(BloomEnabled ? "on" : "off")}, " +
					$"aerial={(AerialPerspectiveEnabled ? "on" : "off")}, " +
					$"volumetric={(VolumetricLightingEnabled ? "on" : "off")}).";
				return;
			}
			PathDetailStatus = "Direct Cuboids is active. Enable hybrid AO or " +
				"stable directional shadows for the deterministic Enhanced raster " +
				"pipeline.";
		}

		private bool HasEnhancedCuboidsRequest()
		{
			return (RayShadowsEnabled && ContactShadowStrength > 0.0001) ||
				(GtaoEnabled && GtaoIntensity > 0.0001) ||
				(BloomEnabled && BloomIntensity > 0.0001) ||
				(AerialPerspectiveEnabled &&
					AerialPerspectiveStrength > 0.0001) ||
				(VolumetricLightingEnabled &&
					VolumetricScatteringStrength > 0.0001 &&
					VolumetricDensity > 0.0001);
		}

		private void ScheduleProfileReload()
		{
			_profileReloadPending = true;
			_profileReloadNotBeforeUtc = DateTime.UtcNow +
				ProfileReloadDebounce;
		}

		private void LoadFields(
			string runtimeMode,
			VoxelCameraDefinition camera,
			VoxelLightingDefinition lighting,
			VoxelLayerOffsetsDefinition layerOffsets,
			VoxelRenderingDefinition rendering,
			VoxelBumpMapConfig defaults,
			VoxelTileDefaults tileDefaults
		)
		{
			_loadingFields = true;
			try {
				RuntimeModeOptionIndex = runtimeMode == "development" ? 1 : 0;
				LoadCameraFields(camera);
				LightDirectionX = lighting.Direction[0];
				LightDirectionY = lighting.Direction[1];
				LightDirectionZ = lighting.Direction[2];
				DirectionalColorR = lighting.DirectionalColor[0];
				DirectionalColorG = lighting.DirectionalColor[1];
				DirectionalColorB = lighting.DirectionalColor[2];
				DirectionalIntensity = lighting.DirectionalIntensity;
				AmbientColorR = lighting.AmbientColor[0];
				AmbientColorG = lighting.AmbientColor[1];
				AmbientColorB = lighting.AmbientColor[2];
				AmbientIntensity = lighting.AmbientIntensity;
				CameraLightColorR = lighting.CameraLightColor[0];
				CameraLightColorG = lighting.CameraLightColor[1];
				CameraLightColorB = lighting.CameraLightColor[2];
				CameraLightIntensity = lighting.CameraLightIntensity;
				CameraLightRange = lighting.CameraLightRange;
				EmissionIntensity = lighting.EmissionIntensity;
				ExposureCompensationEv = lighting.ExposureCompensationEv;
				GiIntensity = lighting.GiIntensity;
				TransmissionStrength = lighting.TransmissionStrength;
				Bg1LayerOffsetX = layerOffsets.Bg1[0];
				Bg1LayerOffsetY = layerOffsets.Bg1[1];
				Bg1LayerOffsetZ = layerOffsets.Bg1[2];
				Bg2LayerOffsetX = layerOffsets.Bg2[0];
				Bg2LayerOffsetY = layerOffsets.Bg2[1];
				Bg2LayerOffsetZ = layerOffsets.Bg2[2];
				Bg3LayerOffsetX = layerOffsets.Bg3[0];
				Bg3LayerOffsetY = layerOffsets.Bg3[1];
				Bg3LayerOffsetZ = layerOffsets.Bg3[2];
				Bg4LayerOffsetX = layerOffsets.Bg4[0];
				Bg4LayerOffsetY = layerOffsets.Bg4[1];
				Bg4LayerOffsetZ = layerOffsets.Bg4[2];
				ObjLayerOffsetX = layerOffsets.Obj[0];
				ObjLayerOffsetY = layerOffsets.Obj[1];
				ObjLayerOffsetZ = layerOffsets.Obj[2];
				AntiAliasingOptionIndex =
					rendering.PostAntiAliasing == "fxaa" ? 1 : 0;
				InternalResolutionScaleOptionIndex =
					rendering.InternalResolutionScale switch { 2 => 1, 4 => 2, _ => 0 };
				DownsampleFilterOptionIndex =
					rendering.DownsampleFilter == "nearest" ? 1 : 0;
				VisibilityOrderingOptionIndex =
					rendering.VisibilityOrdering.Mode switch {
						"cameraDepth" => 0,
						"hybrid" => 1,
						"snesPriority" => 2,
						_ => 3
					};
				PriorityAdvantageVoxelsPerLevel = rendering.VisibilityOrdering
					.PriorityAdvantageVoxelsPerLevel;
				this.RaisePropertyChanged(nameof(IsHybridVisibility));
				this.RaisePropertyChanged(nameof(VisibilityOrderingStatus));
				VoxelVisualEffectsDefinition visual = rendering.VisualEffects;
				EnvironmentEnabled = visual.EnvironmentEnabled;
				SkyColorR = visual.SkyColor[0];
				SkyColorG = visual.SkyColor[1];
				SkyColorB = visual.SkyColor[2];
				HorizonColorR = visual.HorizonColor[0];
				HorizonColorG = visual.HorizonColor[1];
				HorizonColorB = visual.HorizonColor[2];
				GroundColorR = visual.GroundColor[0];
				GroundColorG = visual.GroundColor[1];
				GroundColorB = visual.GroundColor[2];
				EnvironmentIntensity = visual.EnvironmentIntensity;
				SunDiskIntensity = visual.SunDiskIntensity;
				EnvironmentSunAngularRadiusDegrees =
					visual.EnvironmentSunAngularRadiusDegrees;
				MicroBevelEnabled = visual.MicroBevelEnabled;
				MicroBevelWidthVoxels = visual.MicroBevelWidthVoxels;
				MicroBevelStrength = visual.MicroBevelStrength;
				SpecularAaEnabled = visual.SpecularAaEnabled;
				SpecularAaStrength = visual.SpecularAaStrength;
				RayShadowsEnabled = visual.RayShadowsEnabled;
				RayShadowAngularRadiusDegrees =
					visual.RayShadowAngularRadiusDegrees;
				ContactShadowStrength = visual.ContactShadowStrength;
				GtaoEnabled = visual.GtaoEnabled;
				GtaoRadiusVoxels = visual.GtaoRadiusVoxels;
				GtaoIntensity = visual.GtaoIntensity;
				GtaoQuality = visual.GtaoQuality;
				GtaoDirectOcclusionStrength =
					visual.GtaoDirectOcclusionStrength;
				PathUpsampleEdgeSharpness =
					visual.PathUpsampleEdgeSharpness;
				BloomEnabled = visual.BloomEnabled;
				BloomThreshold = visual.BloomThreshold;
				BloomSoftKnee = visual.BloomSoftKnee;
				BloomIntensity = visual.BloomIntensity;
				BloomSpread = visual.BloomSpread;
				ColorGradingEnabled = visual.ColorGradingEnabled;
				ToneMapperOptionIndex = visual.ToneMapper == "agx" ? 1 : 0;
				GradingContrast = visual.GradingContrast;
				GradingSaturation = visual.GradingSaturation;
				GradingTemperature = visual.GradingTemperature;
				ShadowTintR = visual.ShadowTint[0];
				ShadowTintG = visual.ShadowTint[1];
				ShadowTintB = visual.ShadowTint[2];
				HighlightTintR = visual.HighlightTint[0];
				HighlightTintG = visual.HighlightTint[1];
				HighlightTintB = visual.HighlightTint[2];
				HighlightSaturation = visual.HighlightSaturation;
				ReflectionTint = visual.ReflectionTint;
				FresnelEnabled = visual.FresnelEnabled;
				FresnelStrength = visual.FresnelStrength;
				FresnelPower = visual.FresnelPower;
				EmissionFlickerEnabled = visual.EmissionFlickerEnabled;
				EmissionFlickerStrength = visual.EmissionFlickerStrength;
				EmissionFlickerSpeedHz = visual.EmissionFlickerSpeedHz;
				AerialPerspectiveEnabled = visual.AerialPerspectiveEnabled;
				AerialPerspectiveStrength = visual.AerialPerspectiveStrength;
				AerialPerspectiveStartPercent =
					visual.AerialPerspectiveStartDepthRatio * 100.0;
				AerialPerspectiveEndPercent =
					visual.AerialPerspectiveEndDepthRatio * 100.0;
				VolumetricLightingEnabled = visual.VolumetricLightingEnabled;
				VolumetricScatteringStrength =
					visual.VolumetricScatteringStrength;
				VolumetricDensity = visual.VolumetricDensity;
				VolumetricAnisotropy = visual.VolumetricAnisotropy;
				VolumetricMaxDistanceVoxels =
					visual.VolumetricMaxDistanceVoxels;
				VolumetricNoiseStrength = visual.VolumetricNoiseStrength;
				VolumetricNoiseScaleVoxels =
					visual.VolumetricNoiseScaleVoxels;
				VolumetricNoiseSpeedVoxelsPerSecond =
					visual.VolumetricNoiseSpeedVoxelsPerSecond;
				ProfileMinDepth = defaults.MinDepth;
				ProfileMaxDepth = defaults.MaxDepth;
				ProfileOffsetX = defaults.Offset[0];
				ProfileOffsetY = defaults.Offset[1];
				ProfileOffsetZ = defaults.Offset[2];
				TileBump = tileDefaults.Bump;
				TileEmission = tileDefaults.Emission;
				TileReflection = tileDefaults.Reflection;
				TileRoughness = tileDefaults.Roughness;
				TileOffsetX = tileDefaults.Offset[0];
				TileOffsetY = tileDefaults.Offset[1];
				TileOffsetZ = tileDefaults.Offset[2];
				TileHasPivot = tileDefaults.HasPivot;
				TilePivotX = tileDefaults.Pivot[0];
				TilePivotY = tileDefaults.Pivot[1];
				TileRotation = tileDefaults.Rotation;
				TileDisplace = tileDefaults.Displace;
				TileWeight = tileDefaults.Weight;
				TileDepthMultiplier = tileDefaults.DepthMultiplier;
				TileDensity = tileDefaults.Density;
				TileRandomness = tileDefaults.Randomness;
				TileCurvedVoxels = tileDefaults.CurvedVoxels;
				TileSoftEdges = tileDefaults.SoftEdges;
			} finally {
				_loadingFields = false;
			}
		}

		private void LoadCameraFields(VoxelCameraDefinition camera)
		{
			CameraYawDegrees = camera.YawDegrees;
			CameraPitchDegrees = camera.PitchDegrees;
			CameraFieldOfViewDegrees = camera.FieldOfViewDegrees;
			CameraDistance = camera.Distance;
			CameraNearPlane = camera.NearPlane;
			CameraFarPlane = camera.FarPlane;
			CameraTargetX = camera.Target[0];
			CameraTargetY = camera.Target[1];
			CameraTargetZ = camera.Target[2];
		}

		private bool TryGetEditedSettings(
			out VoxelCameraDefinition camera,
			out VoxelLightingDefinition lighting,
			out VoxelRenderingDefinition rendering,
			out VoxelBumpMapConfig defaults,
			out VoxelTileDefaults tileDefaults,
			out VoxelLayerOffsetsDefinition layerOffsets,
			out string error
		)
		{
			camera = new VoxelCameraDefinition {
				YawDegrees = CameraYawDegrees,
				PitchDegrees = CameraPitchDegrees,
				FieldOfViewDegrees = CameraFieldOfViewDegrees,
				Distance = CameraDistance,
				NearPlane = CameraNearPlane,
				FarPlane = CameraFarPlane,
				Target = new[] { CameraTargetX, CameraTargetY, CameraTargetZ }
			};
			lighting = new VoxelLightingDefinition {
				Direction = new[] { LightDirectionX, LightDirectionY, LightDirectionZ },
				DirectionalColor = new[] { DirectionalColorR, DirectionalColorG, DirectionalColorB },
				DirectionalIntensity = DirectionalIntensity,
				AmbientColor = new[] { AmbientColorR, AmbientColorG, AmbientColorB },
				AmbientIntensity = AmbientIntensity,
				CameraLightColor = new[] { CameraLightColorR, CameraLightColorG, CameraLightColorB },
				CameraLightIntensity = CameraLightIntensity,
				CameraLightRange = CameraLightRange,
				EmissionIntensity = EmissionIntensity,
				ExposureCompensationEv = ExposureCompensationEv,
				GiIntensity = GiIntensity,
				TransmissionStrength = TransmissionStrength
			};
			layerOffsets = new VoxelLayerOffsetsDefinition {
				Bg1 = new[] { Bg1LayerOffsetX, Bg1LayerOffsetY, Bg1LayerOffsetZ },
				Bg2 = new[] { Bg2LayerOffsetX, Bg2LayerOffsetY, Bg2LayerOffsetZ },
				Bg3 = new[] { Bg3LayerOffsetX, Bg3LayerOffsetY, Bg3LayerOffsetZ },
				Bg4 = new[] { Bg4LayerOffsetX, Bg4LayerOffsetY, Bg4LayerOffsetZ },
				Obj = new[] { ObjLayerOffsetX, ObjLayerOffsetY, ObjLayerOffsetZ }
			};
			rendering = new VoxelRenderingDefinition {
				PostAntiAliasing = AntiAliasingOptionIndex > 0 ? "fxaa" : "off",
				InternalResolutionScale = InternalResolutionScaleOptionIndex switch {
					1 => 2, 2 => 4, _ => 1
				},
				DownsampleFilter = DownsampleFilterOptionIndex > 0
					? "nearest" : "box",
				VisibilityOrdering = new VoxelVisibilityOrderingDefinition {
					Mode = VisibilityOrderingOptionIndex switch {
						0 => "cameraDepth",
						1 => "hybrid",
						2 => "snesPriority",
						_ => "sourceDepthHybrid"
					},
					PriorityAdvantageVoxelsPerLevel = Math.Clamp(
						PriorityAdvantageVoxelsPerLevel, 0.0, 32.0
					)
				},
				VoxelPathTracing = new VoxelPathTracingDefinition {
					Enabled = false,
					SamplesPerPixel = 1,
					DiffuseBounces = 0,
					ReflectionBounces = 0,
					HistoryFrames = 1,
					TracedDiffuseIntensity = 0.0,
					TracedReflectionIntensity = 0.0,
					QualityMode = "manual",
					TargetGpuMilliseconds = 12.5,
					MinimumQualityTier = "safe",
					MaximumQualityTier = "ultra"
				},
				VisualEffects = new VoxelVisualEffectsDefinition {
					EnvironmentEnabled = EnvironmentEnabled,
					SkyColor = new[] { SkyColorR, SkyColorG, SkyColorB },
					HorizonColor = new[] { HorizonColorR, HorizonColorG, HorizonColorB },
					GroundColor = new[] { GroundColorR, GroundColorG, GroundColorB },
					EnvironmentIntensity = EnvironmentIntensity,
					SunDiskIntensity = SunDiskIntensity,
					EnvironmentSunAngularRadiusDegrees =
						EnvironmentSunAngularRadiusDegrees,
					MicroBevelEnabled = MicroBevelEnabled,
					MicroBevelWidthVoxels = MicroBevelWidthVoxels,
					MicroBevelStrength = MicroBevelStrength,
					SpecularAaEnabled = SpecularAaEnabled,
					SpecularAaStrength = SpecularAaStrength,
					RayShadowsEnabled = RayShadowsEnabled,
					RayShadowAngularRadiusDegrees =
						RayShadowAngularRadiusDegrees,
					ContactShadowStrength = ContactShadowStrength,
					GtaoEnabled = GtaoEnabled,
					GtaoRadiusVoxels = GtaoRadiusVoxels,
					GtaoIntensity = GtaoIntensity,
					GtaoQuality = Math.Clamp(GtaoQuality, 1, 3),
					GtaoDirectOcclusionStrength =
						GtaoDirectOcclusionStrength,
					PathUpsampleEdgeSharpness =
						PathUpsampleEdgeSharpness,
					BloomEnabled = BloomEnabled,
					BloomThreshold = BloomThreshold,
					BloomSoftKnee = BloomSoftKnee,
					BloomIntensity = BloomIntensity,
					BloomSpread = BloomSpread,
					ColorGradingEnabled = ColorGradingEnabled,
					ToneMapper = ToneMapperOptionIndex > 0 ? "agx" : "pbrNeutral",
					GradingContrast = GradingContrast,
					GradingSaturation = GradingSaturation,
					GradingTemperature = GradingTemperature,
					ShadowTint = new[] { ShadowTintR, ShadowTintG, ShadowTintB },
					HighlightTint = new[] { HighlightTintR, HighlightTintG, HighlightTintB },
					HighlightSaturation = HighlightSaturation,
					ReflectionTint = ReflectionTint,
					FresnelEnabled = FresnelEnabled,
					FresnelStrength = FresnelStrength,
					FresnelPower = FresnelPower,
					AtmosphericShadowEnabled = false,
					AtmosphericShadowStrength = 0.0,
					AtmosphericShadowScaleVoxels = 128.0,
					AtmosphericShadowSpeedVoxelsPerSecond = 1.5,
					AtmosphericShadowDirectionDegrees = 20.0,
					AtmosphericShadowCoverage = 0.55,
					AtmosphericShadowSoftness = 0.80,
					AtmosphericShadowSeed = 1337,
					EmissionFlickerEnabled = EmissionFlickerEnabled,
					EmissionFlickerStrength = EmissionFlickerStrength,
					EmissionFlickerSpeedHz = EmissionFlickerSpeedHz,
					AerialPerspectiveEnabled = AerialPerspectiveEnabled,
					AerialPerspectiveStrength = AerialPerspectiveStrength,
					AerialPerspectiveStartDepthRatio =
						AerialPerspectiveStartPercent / 100.0,
					AerialPerspectiveEndDepthRatio =
						AerialPerspectiveEndPercent / 100.0,
					VolumetricLightingEnabled = VolumetricLightingEnabled,
					VolumetricScatteringStrength =
						VolumetricScatteringStrength,
					VolumetricDensity = VolumetricDensity,
					VolumetricAnisotropy = VolumetricAnisotropy,
					VolumetricMaxDistanceVoxels =
						VolumetricMaxDistanceVoxels,
					VolumetricNoiseStrength = VolumetricNoiseStrength,
					VolumetricNoiseScaleVoxels =
						VolumetricNoiseScaleVoxels,
					VolumetricNoiseSpeedVoxelsPerSecond =
						VolumetricNoiseSpeedVoxelsPerSecond
				}
			};
			defaults = new VoxelBumpMapConfig {
				Bumpmap = _profile?.Defaults.Bumpmap ?? "",
				MinDepth = ProfileMinDepth,
				MaxDepth = ProfileMaxDepth,
				DepthAnchor = "back",
				Offset = new[] { ProfileOffsetX, ProfileOffsetY, ProfileOffsetZ }
			};
			tileDefaults = new VoxelTileDefaults {
				Bump = (byte)Math.Clamp(TileBump, 0, 255),
				Emission = (byte)Math.Clamp(TileEmission, 0, 255),
				Reflection = (byte)Math.Clamp(TileReflection, 0, 255),
				Roughness = TileRoughness,
				MinDepth = ProfileMinDepth,
				MaxDepth = ProfileMaxDepth,
				DepthAnchor = "back",
				Offset = new[] { TileOffsetX, TileOffsetY, TileOffsetZ },
				HasPivot = TileHasPivot,
				Pivot = new[] { TilePivotX, TilePivotY },
				Rotation = TileRotation,
				Displace = TileDisplace,
				Weight = TileWeight,
				DepthMultiplier = TileDepthMultiplier,
				Density = TileDensity,
				Randomness = TileRandomness,
				// Retired schema fields remain explicit for backward-compatible
				// profile loading, but block-only rendering never enables them.
				CurvedVoxels = false,
				SoftEdges = false
			};

			if(_profile == null) {
				error = "No voxel profile is loaded.";
				return false;
			}
			VoxelProfile candidate = VoxelProfileGlobalSettings.CreateAuthoredProfile(
				_profile,
				camera,
				lighting,
				defaults,
				tileDefaults,
				rendering,
				layerOffsets,
				RuntimeModeFromIndex(RuntimeModeOptionIndex)
			);
			error = VoxelProfileLoader.Validate(candidate, ProfilePath);
			return error.Length == 0;
		}

		private static string RuntimeModeFromIndex(int index)
		{
			return index == 1 ? "development" : "production";
		}

		private void ResetCameraToDefaults()
		{
			if(_profile == null) {
				Status = "No voxel profile is loaded.";
				return;
			}

			_loadingFields = true;
			try {
				LoadCameraFields(new VoxelCameraDefinition());
			} finally {
				_loadingFields = false;
			}
			IsDirty = true;
			ScheduleProfileReload();
			Status = "Camera reset to the renderer defaults. Live preview queued; " +
				"click Save profile.json to persist it.";
		}

		private void ApplyDioramaPreset()
		{
			if(_profile == null) {
				Status = "No voxel profile is loaded.";
				return;
			}
			_loadingFields = true;
			try {
				AntiAliasingOptionIndex = 0;
				InternalResolutionScaleOptionIndex = 0;
				DownsampleFilterOptionIndex = 0;
				VisibilityOrderingOptionIndex = 1;
				PriorityAdvantageVoxelsPerLevel = 10.0;

				LightDirectionX = -0.4;
				LightDirectionY = 0.5;
				LightDirectionZ = -0.8;
				DirectionalColorR = 1.0;
				DirectionalColorG = 0.96;
				DirectionalColorB = 0.90;
				DirectionalIntensity = 1.0;
				AmbientColorR = 0.35;
				AmbientColorG = 0.45;
				AmbientColorB = 0.65;
				AmbientIntensity = 0.18;
				CameraLightColorR = 1.0;
				CameraLightColorG = 0.95;
				CameraLightColorB = 0.88;
				CameraLightIntensity = 0.15;
				CameraLightRange = 512.0;
				EmissionIntensity = 1.5;
				ExposureCompensationEv = 0.0;
				GiIntensity = 0.9;
				TransmissionStrength = 0.45;

				EnvironmentEnabled = true;
				SkyColorR = 0.35;
				SkyColorG = 0.50;
				SkyColorB = 0.80;
				HorizonColorR = 0.80;
				HorizonColorG = 0.65;
				HorizonColorB = 0.50;
				GroundColorR = 0.12;
				GroundColorG = 0.10;
				GroundColorB = 0.09;
				EnvironmentIntensity = 0.75;
				SunDiskIntensity = 0.22;
				EnvironmentSunAngularRadiusDegrees = 2.0;
				MicroBevelEnabled = true;
				MicroBevelWidthVoxels = 0.08;
				MicroBevelStrength = 0.40;
				SpecularAaEnabled = true;
				SpecularAaStrength = 0.60;
				RayShadowsEnabled = true;
				RayShadowAngularRadiusDegrees = 1.5;
				ContactShadowStrength = 0.60;
				GtaoEnabled = true;
				GtaoRadiusVoxels = 8.0;
				GtaoIntensity = 2.0;
				GtaoQuality = 3;
				GtaoDirectOcclusionStrength = 0.30;
				PathUpsampleEdgeSharpness = 0.25;
				BloomEnabled = true;
				BloomThreshold = 0.90;
				BloomSoftKnee = 0.50;
				BloomIntensity = 0.20;
				BloomSpread = 1.20;
				ColorGradingEnabled = true;
				ToneMapperOptionIndex = 0;
				GradingContrast = 1.04;
				GradingSaturation = 1.04;
				GradingTemperature = 0.0;
				ShadowTintR = 0.97;
				ShadowTintG = 0.99;
				ShadowTintB = 1.03;
				HighlightTintR = 1.03;
				HighlightTintG = 1.01;
				HighlightTintB = 0.97;
				HighlightSaturation = 1.0;
				ReflectionTint = 0.70;
				FresnelEnabled = true;
				FresnelStrength = 0.18;
				FresnelPower = 3.0;
				EmissionFlickerEnabled = true;
				EmissionFlickerStrength = 0.035;
				EmissionFlickerSpeedHz = 0.80;
				AerialPerspectiveEnabled = true;
				AerialPerspectiveStrength = 0.08;
				AerialPerspectiveStartPercent = 45.0;
				AerialPerspectiveEndPercent = 90.0;
				VolumetricLightingEnabled = true;
				VolumetricScatteringStrength = 0.38;
				VolumetricDensity = 0.22;
				VolumetricAnisotropy = 0.55;
				VolumetricMaxDistanceVoxels = 256.0;
				VolumetricNoiseStrength = 0.18;
				VolumetricNoiseScaleVoxels = 72.0;
				VolumetricNoiseSpeedVoxelsPerSecond = 0.35;
			} finally {
				_loadingFields = false;
			}
			this.RaisePropertyChanged(nameof(IsHybridVisibility));
			this.RaisePropertyChanged(nameof(VisibilityOrderingStatus));
			UpdatePathDetailStatus();
			IsDirty = true;
			ScheduleProfileReload();
			Status = "Diorama preset applied in memory. Live preview queued; " +
				"click Save profile.json to persist it.";
		}

		private void OnPropertyChanged(object? sender, PropertyChangedEventArgs e)
		{
			if(e.PropertyName == nameof(PathDetailStatus) ||
				e.PropertyName == nameof(IsHybridVisibility) ||
				e.PropertyName == nameof(VisibilityOrderingStatus)) {
				return;
			}
			if(_loadingFields || e.PropertyName == nameof(Status) ||
				e.PropertyName == nameof(ProfilePath) || e.PropertyName == nameof(IsDirty) ||
				e.PropertyName == nameof(LivePreviewEnabled)) {
				return;
			}
			if(e.PropertyName == nameof(VisibilityOrderingOptionIndex)) {
				this.RaisePropertyChanged(nameof(IsHybridVisibility));
				this.RaisePropertyChanged(nameof(VisibilityOrderingStatus));
			} else if(e.PropertyName ==
				nameof(PriorityAdvantageVoxelsPerLevel)) {
				this.RaisePropertyChanged(nameof(VisibilityOrderingStatus));
			}
			if(e.PropertyName == nameof(GiIntensity) ||
				e.PropertyName == nameof(RayShadowsEnabled) ||
				e.PropertyName == nameof(ContactShadowStrength) ||
				e.PropertyName == nameof(GtaoEnabled) ||
				e.PropertyName == nameof(GtaoIntensity) ||
				e.PropertyName == nameof(BloomEnabled) ||
				e.PropertyName == nameof(BloomIntensity) ||
				e.PropertyName == nameof(AerialPerspectiveEnabled) ||
				e.PropertyName == nameof(AerialPerspectiveStrength) ||
				e.PropertyName == nameof(VolumetricLightingEnabled) ||
				e.PropertyName == nameof(VolumetricScatteringStrength) ||
				e.PropertyName == nameof(VolumetricDensity)) {
				UpdatePathDetailStatus();
			}
			IsDirty = true;
			ScheduleProfileReload();
		}

		protected override void DisposeView()
		{
			PropertyChanged -= OnPropertyChanged;
			Stop();
		}
	}
}
