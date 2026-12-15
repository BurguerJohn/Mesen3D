using Mesen.Config;
using Mesen.Interop;
using Mesen.ViewModels;
using Mesen.Voxel;
using ReactiveUI.Fody.Helpers;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Mesen.Debugger.ViewModels
{
	public sealed class VoxelObjInspectorItem
	{
		public VoxelObjObservation Observation { get; }
		public VoxelRuntimeEvaluation Evaluation { get; }
		public IReadOnlyList<VoxelRule> Matches => Evaluation.Matches;

		public VoxelObjInspectorItem(VoxelObjObservation observation, VoxelRuntimeEvaluation evaluation)
		{
			Observation = observation;
			Evaluation = evaluation;
		}

		public int OamIndex => Observation.OamIndex;
		public int Palette => Observation.Palette;
		public int Priority => Observation.Priority;
		public int PixelCount => Observation.PixelCount;
		public string Bounds => Observation.Bounds;
		public string Transform => Observation.Transform;
		public string Signature => Observation.Signature;
		public string AsciiPreview => Observation.AsciiPreview;
		public int CuboidCount => Evaluation.Model?.Instances.Count ?? 0;
		public string BumpMapPath => Evaluation.BumpMap?.SourcePath ?? "";
		public string DepthSource => Evaluation.DepthSource;
		public string RuleId => Matches.Count == 1 ? Matches[0].Id : Matches.Count > 1 ? $"AMBIGUOUS ({Matches.Count})" : "unmatched";
		public string MatchStatus => Matches.Count switch {
			0 => "unmatched",
			1 when Evaluation.Error.Length > 0 => $"{Matches[0].Id}: ERROR",
			1 => $"{Matches[0].Id} ({CuboidCount} voxels)",
			_ => $"AMBIGUOUS ({Matches.Count})"
		};
		public string VoxelStatus => Evaluation.Error.Length > 0
			? Evaluation.Error
			: Evaluation.Model == null
				? "No unambiguous voxel model"
				: Evaluation.BumpMap == null
					? $"{CuboidCount} cuboids; uniform depth from {DepthSource}"
					: $"{CuboidCount} cuboids from {Path.GetFileName(BumpMapPath)}";
	}

	public sealed class VoxelObjInspectorViewModel : DisposableViewModel
	{
		private readonly SnesVoxelObjPixel[] _pixels = new SnesVoxelObjPixel[256 * 240];
		private readonly UInt16[] _noObjColors = new UInt16[256 * 240];
		private readonly UInt16[] _objColors = new UInt16[256 * 240];
		private readonly UInt64[] _bgTileSignatures = new UInt64[256 * 240];
		private readonly Byte[] _bgTileUv = new Byte[256 * 240];
		private readonly SnesVoxelBgTileIdentity[] _bgTileIdentities =
			new SnesVoxelBgTileIdentity[1024];
		private readonly Dictionary<UInt64, UInt64> _bgTileOpaqueMasks = new();
		private readonly SnesVoxelHardwareSprite[] _hardwareSprites = new SnesVoxelHardwareSprite[128];
		private readonly Byte[] _hardwareSpritePixels = new Byte[128 * 64 * 64];
		private readonly UInt16[] _hardwareSpriteColors = new UInt16[128 * 64 * 64];
		private readonly UInt64[] _hardwareObservationFrames = new UInt64[128];
		private readonly string _profilesRoot;
		private readonly Dictionary<string, VoxelElementCatalogEntry> _elementCatalog = new(StringComparer.Ordinal);
		private readonly Dictionary<string, VoxelBgTileCatalogEntry> _bgTileCatalog = new(StringComparer.Ordinal);
		private readonly HashSet<string> _pendingObjExports = new(StringComparer.Ordinal);
		private readonly HashSet<string> _pendingBgTileExports = new(StringComparer.Ordinal);
		private UInt64 _catalogRevision;
		private UInt64 _lastAutoExportRevision = UInt64.MaxValue;
		private Task<AutoExportTaskResult>? _autoExportTask;
		private DateTime _nextAutoExportStartUtc;
		private bool _autoExportReloadPending;
		private DateTime _autoExportReloadUtc;
		private VoxelProfileRuntime? _runtime;
		private VoxelProfile? _profile;
		private bool _captureEnabled;
		private bool _profileReloading;
		private UInt64 _lastFrameNumber = UInt64.MaxValue;
		private readonly Dictionary<string, WatchedProfileFile> _watchedProfileFiles = new(StringComparer.OrdinalIgnoreCase);
		private DateTime _nextHotReloadPollUtc;
		private DateTime? _scheduledHotReloadUtc;
		private string? _scheduledProfilesRoot;
		private DateTime _nextAutoExportAuditUtc;
		private UInt64 _hardwareObservationDropCount;
		private static readonly TimeSpan HotReloadPollInterval = TimeSpan.FromMilliseconds(250);
		private static readonly TimeSpan HotReloadDebounce = TimeSpan.FromMilliseconds(400);
		private static readonly TimeSpan AutoExportObjBatchDelay = TimeSpan.Zero;
		private static readonly TimeSpan AutoExportBgBatchDelay = TimeSpan.FromMilliseconds(250);
		private static readonly TimeSpan AutoExportRetryDelay = TimeSpan.FromSeconds(1);
		private static readonly TimeSpan AutoExportReloadDelay = TimeSpan.FromMilliseconds(250);
		private static readonly TimeSpan AutoExportAuditInterval = TimeSpan.FromSeconds(30);
		private const int MaxAutoExportEntriesPerBatch = 32;

		private readonly record struct WatchedFileState(bool Exists, long Length, DateTime LastWriteUtc);
		private readonly record struct WatchedProfileFile(WatchedFileState State, string ProfilesRoot);
		private sealed record AutoExportTaskResult(
			UInt64 Revision,
			string[] ObjKeys,
			string[] BgTileKeys,
			VoxelElementExportResult? ExportResult,
			bool Exported,
			string Error
		);

		[Reactive] public List<VoxelObjInspectorItem> Objects { get; private set; } = new List<VoxelObjInspectorItem>();
		[Reactive] public VoxelObjInspectorItem? SelectedObject { get; set; }
		[Reactive] public string Status { get; private set; } = "Inspector stopped";
		[Reactive] public string ProfileStatus { get; private set; } = "No profile loaded";
		[Reactive] public string HotReloadStatus { get; private set; } = "Hot reload: inactive";
		[Reactive] public string CatalogStatus { get; private set; } = "Observed OBJ catalog: 0 unique elements";
		[Reactive] public string ProfilePath { get; private set; } = "";
		[Reactive] public string RomSha1 { get; private set; } = "";
		[Reactive] public string NativeRendererStatus { get; private set; } = "Native renderer: inactive";
		[Reactive] public string SceneSignature { get; private set; } = "unavailable";
		[Reactive] public string SceneStatus { get; private set; } = "Scene: unavailable";
		[Reactive] public double CameraYawDegrees { get; set; } = -8.0;
		[Reactive] public double CameraPitchDegrees { get; set; } = 65.0;
		[Reactive] public double CameraFieldOfViewDegrees { get; set; } = 50.0;
		[Reactive] public double CameraDistance { get; set; } = 300.0;
		[Reactive] public double CameraNearPlane { get; set; } = 1.0;
		[Reactive] public double CameraFarPlane { get; set; } = 2048.0;
		[Reactive] public double CameraTargetX { get; set; } = 128.0;
		[Reactive] public double CameraTargetY { get; set; } = 112.0;
		[Reactive] public double CameraTargetZ { get; set; }
		[Reactive] public UInt64 FrameNumber { get; private set; }
		[Reactive] public int ObjectCount { get; private set; }
		[Reactive] public int ObservedElementCount { get; private set; }
		[Reactive] public int ObservedSceneCount { get; private set; }
		[Reactive] public bool AutoExportElements { get; set; } = true;
		[Reactive] public bool SoftEdgesSelected { get; private set; }

		public VoxelObjInspectorViewModel()
		{
			_profilesRoot = VoxelProfileLoader.GetDefaultProfilesRoot();
		}

		public string GetDiagnosticText()
		{
			RefreshNativeRendererStatus();
			VoxelApi.GetVoxelRendererStatus(out VoxelRendererStatus native);
			using Process process = Process.GetCurrentProcess();
			StringBuilder text = new StringBuilder();
			text.AppendLine("Mesen SNES voxel diagnostics");
			text.AppendLine($"Timestamp UTC: {DateTime.UtcNow:O}");
			text.AppendLine($"ROM SHA-1: {RomSha1}");
			text.AppendLine($"Profile path: {ProfilePath}");
			text.AppendLine($"Persistent problem log: {Path.Combine(ConfigManager.HomeFolder, "Diagnostics", "mesen-problems.log")}");
			text.AppendLine($"Capture: {Status}");
			text.AppendLine($"Profile: {ProfileStatus}");
			text.AppendLine($"Hot reload: {HotReloadStatus}");
			text.AppendLine($"Catalog: {CatalogStatus}");
			text.AppendLine(NativeRendererStatus);
			text.AppendLine($"Native raw: stage={(UInt32)native.Stage}; flags=0x{(UInt32)native.Flags:X8}; captureFrame={native.CaptureFrame}; rendererFrame={native.RendererFrame}; queuedFrame={native.LastQueuedFrame}; queuedCount={native.LastQueuedCount}; drawnFrame={native.LastDrawnFrame}; drawnCount={native.LastDrawnCount}; dropped={native.DroppedCaptureCount}");
			text.AppendLine($"Frame: {FrameNumber}; visibleOBJ={ObjectCount}; observedOBJ={ObservedElementCount}; observedScenes={ObservedSceneCount}");
			text.AppendLine($"Fast HardwareSprite journal: dropped={_hardwareObservationDropCount}");
			text.AppendLine($"Scene: {SceneSignature}; {SceneStatus}");
			text.AppendLine($"Camera: yaw={CameraYawDegrees}; pitch={CameraPitchDegrees}; fov={CameraFieldOfViewDegrees}; distance={CameraDistance}; near={CameraNearPlane}; far={CameraFarPlane}; target=[{CameraTargetX},{CameraTargetY},{CameraTargetZ}]");
			if(_profile?.Lighting != null) {
				VoxelLightingDefinition lighting = _profile.Lighting;
				text.AppendLine($"Lighting: direction=[{string.Join(",", lighting.Direction)}]; directionalIntensity={lighting.DirectionalIntensity}; ambientIntensity={lighting.AmbientIntensity}; cameraIntensity={lighting.CameraLightIntensity}; cameraRange={lighting.CameraLightRange}; emission={lighting.EmissionIntensity}; exposure={lighting.Exposure}; indirectEnabled={lighting.GiEnabled}; indirectIntensity={lighting.GiIntensity}; transmission={lighting.TransmissionIntensity}");
			}
			text.AppendLine($"Process memory: workingSet={process.WorkingSet64}; private={process.PrivateMemorySize64}; managed={GC.GetTotalMemory(false)}");
			if(SelectedObject != null) {
				text.AppendLine($"Selected OBJ: OAM={SelectedObject.OamIndex}; bounds={SelectedObject.Bounds}; palette={SelectedObject.Palette}; priority={SelectedObject.Priority}; signature={SelectedObject.Signature}; rule={SelectedObject.RuleId}; voxels={SelectedObject.CuboidCount}; voxelStatus={SelectedObject.VoxelStatus}");
			} else {
				text.AppendLine("Selected OBJ: none");
			}
			return text.ToString();
		}

		public void SetSoftEdges(bool enabled)
		{
			VoxelApi.SetVoxelEdgeMode(
				enabled
					? VoxelEdgeMode.SoftEdges
					: VoxelEdgeMode.HardEdges
			);
			RefreshNativeRendererStatus();
		}

		public bool StartCapture()
		{
			RomInfo romInfo = EmuApi.GetRomInfo();
			if(romInfo.Format == RomFormat.Unknown || romInfo.ConsoleType != ConsoleType.Snes) {
				Status = "Load a SNES ROM before opening the voxel OBJ inspector.";
				return false;
			}

			_captureEnabled = VoxelApi.SetSnesVoxelCaptureEnabled(true);
			if(!_captureEnabled) {
				Status = "The core rejected SNES voxel capture.";
				return false;
			}
			if(!VoxelApi.SetSnesVoxelHardwareObservationJournalEnabled(true)) {
				VoxelApi.SetSnesVoxelCaptureEnabled(false);
				_captureEnabled = false;
				Status = "The core rejected the fast HardwareSprite observation journal.";
				return false;
			}
			if(!VoxelApi.SetSnesVoxelSceneSignatureEnabled(true)) {
				VoxelApi.SetSnesVoxelHardwareObservationJournalEnabled(false);
				VoxelApi.SetSnesVoxelCaptureEnabled(false);
				_captureEnabled = false;
				Status = "The core rejected SNES scene diagnostics.";
				return false;
			}

			ReloadProfile();
			Status = "Waiting for a published SNES frame...";
			return true;
		}

		public void StopCapture()
		{
			if(_captureEnabled) {
				VoxelApi.SetSnesVoxelSceneSignatureEnabled(false);
				VoxelApi.SetSnesVoxelHardwareObservationJournalEnabled(false);
				VoxelApi.SetSnesVoxelCaptureEnabled(false);
				_captureEnabled = false;
			}
			_watchedProfileFiles.Clear();
			_scheduledHotReloadUtc = null;
			_scheduledProfilesRoot = null;
			HotReloadStatus = "Hot reload: inactive";
			Status = "Inspector stopped";
		}

		public void ReloadProfile()
		{
			ReloadProfile(false, _profilesRoot);
		}

		private void ReloadProfile(bool automatic, string profilesRoot)
		{
			if(_profileReloading) {
				return;
			}
			_profileReloading = true;
			try {
				string onboardingError =
					VoxelProfileNativeBridge.LoadOrCreateForCurrentRom(
					profilesRoot,
					out VoxelProfileLoadResult result,
					out bool profileCreated
				);
				if(onboardingError.Length > 0) {
					HandleReloadError(
						onboardingError,
						result.ProfilePath,
						automatic
					);
					return;
				}
				if(result.Success && result.Profile != null) {
					RomSha1 = result.Profile.Rom.Sha1;
					VoxelProfileRuntimeLoadResult runtimeResult = VoxelProfileRuntime.Create(result.Profile, result.ProfilePath);
					if(runtimeResult.Success) {
						string nativeError = VoxelProfileNativeBridge.Apply(result.Profile, result.ProfilePath);
						if(nativeError.Length == 0) {
							_runtime = runtimeResult.Runtime;
							_profile = result.Profile;
							ProfilePath = result.ProfilePath;
							LoadCameraFields(result.Profile.Camera);
							ConfigureHotReloadFiles(result.Profile, result.ProfilePath);
							_lastAutoExportRevision = UInt64.MaxValue;
							_nextAutoExportAuditUtc = DateTime.MinValue;
							string reloadPrefix = automatic ? $"Hot reloaded at {DateTime.Now:HH:mm:ss}. " : "";
							string bootstrapPrefix = profileCreated ? "Created missing profile.json. " : "";
							ProfileStatus = $"{reloadPrefix}{bootstrapPrefix}{result.Profile.Rom.Title}: " +
								$"{result.Profile.BackgroundTiles.Count} BG tile(s), {result.Profile.Rules.Count} OBJ rule(s)";
						} else {
							HandleReloadError(nativeError, result.ProfilePath, automatic);
						}
					} else {
						HandleReloadError(runtimeResult.Error, result.ProfilePath, automatic);
					}
				} else {
					HandleReloadError(result.Error, result.ProfilePath, automatic);
				}

				_lastFrameNumber = UInt64.MaxValue;
				if(!automatic) {
					Refresh();
				}
			} finally {
				_profileReloading = false;
			}
		}

		public void Refresh()
		{
			CompleteAutoExport();
			if(TryApplyAutoExportReload()) {
				return;
			}
			if(CheckForProfileFileChanges()) {
				return;
			}
			RefreshNativeRendererStatus();
			RefreshSceneStatus();
			if(!_captureEnabled) {
				return;
			}
			try {
				DrainObservedHardwareSprites();
				// Keep disk work progressing even when the emulator is paused or the
				// latest presentation frame has already been inspected.
				TryAutoExportMissingElements();
			} catch(Exception ex) {
				Status = "Fast OBJ capture failed: " + ex.Message;
			}

			UInt32 capturedPixels = VoxelApi.GetSnesVoxelFrame(out SnesVoxelFrameInfo frame, _pixels);
			if(capturedPixels == 0 || frame.Height == 0) {
				Status = "Waiting for a published SNES frame...";
				return;
			}
			if(frame.PixelStride != 4 || capturedPixels != frame.PixelCount || capturedPixels > _pixels.Length) {
				Status = $"Invalid capture ABI frame: count={capturedPixels}, stride={frame.PixelStride}.";
				return;
			}
			if(frame.FrameNumber == _lastFrameNumber) {
				return;
			}

			try {
				UInt32 colorCount = VoxelApi.GetSnesVoxelColorFrame(
					out SnesVoxelFrameInfo colorFrame,
					_noObjColors,
					_objColors,
					(UInt32)_objColors.Length
				);
				bool colorsMatch = colorCount == capturedPixels && colorFrame.FrameNumber == frame.FrameNumber &&
					colorFrame.Width == frame.Width && colorFrame.Height == frame.Height;
				UInt32 hardwareSpriteCount = VoxelApi.GetSnesVoxelHardwareSpriteFrame(
					out SnesVoxelFrameInfo hardwareFrame,
					_hardwareSprites,
					(UInt32)_hardwareSprites.Length,
					_hardwareSpritePixels,
					_hardwareSpriteColors,
					(UInt32)_hardwareSpritePixels.Length,
					frame.FrameNumber
				);
				bool hardwareMatches = hardwareSpriteCount == _hardwareSprites.Length &&
					hardwareFrame.FrameNumber == frame.FrameNumber &&
					hardwareFrame.Width == _hardwareSprites.Length &&
					hardwareFrame.PixelCount <= _hardwareSpritePixels.Length;
				List<VoxelObjObservation> observations = hardwareMatches
					? VoxelObjAnalyzer.AnalyzeHardwareSprites(
						hardwareFrame,
						_hardwareSprites,
						_hardwareSpritePixels,
						_hardwareSpriteColors
					)
					: colorsMatch
						? VoxelObjAnalyzer.Analyze(frame, _pixels, _objColors)
						: VoxelObjAnalyzer.Analyze(frame, _pixels);
				AccumulateObservedElements(observations, frame.FrameNumber);
				UInt32 bgTileCount = VoxelApi.GetSnesVoxelBgTileFrame(
					out SnesVoxelFrameInfo bgTileFrame,
					_bgTileSignatures,
					_bgTileUv,
					(UInt32)_bgTileSignatures.Length,
					frame.FrameNumber
				);
				UInt32 bgIdentityCount =
					VoxelApi.GetSnesVoxelBgTileIdentityFrame(
						out SnesVoxelFrameInfo bgIdentityFrame,
						_bgTileIdentities,
						(UInt32)_bgTileIdentities.Length,
						frame.FrameNumber
					);
				_bgTileOpaqueMasks.Clear();
				if(bgIdentityFrame.FrameNumber == frame.FrameNumber &&
					bgIdentityCount <= _bgTileIdentities.Length) {
					for(int index = 0; index < bgIdentityCount; index++) {
						SnesVoxelBgTileIdentity identity =
							_bgTileIdentities[index];
						_bgTileOpaqueMasks[identity.Signature] =
							identity.OpaqueMask;
					}
				}
				if(colorsMatch && bgTileCount == capturedPixels && bgTileFrame.FrameNumber == frame.FrameNumber) {
					AccumulateObservedBgTiles(frame.FrameNumber, (int)capturedPixels);
				}
				TryAutoExportMissingElements();
				List<VoxelObjInspectorItem> items = observations
					.Select(observation => new VoxelObjInspectorItem(
						observation,
						_runtime?.Evaluate(observation) ?? new VoxelRuntimeEvaluation()
					))
					.ToList();

				VoxelObjInspectorItem? previousSelection = SelectedObject;
				Objects = items;
				SelectedObject = previousSelection == null
					? items.FirstOrDefault()
					: items.FirstOrDefault(item =>
						item.OamIndex == previousSelection.OamIndex &&
						item.Signature == previousSelection.Signature
					) ?? items.FirstOrDefault(item => item.OamIndex == previousSelection.OamIndex) ?? items.FirstOrDefault();

				FrameNumber = frame.FrameNumber;
				ObjectCount = items.Count;
				_lastFrameNumber = frame.FrameNumber;
				int matched = items.Count(item => item.Matches.Count == 1);
				int ambiguous = items.Count(item => item.Matches.Count > 1);
				Status = $"Frame {FrameNumber}: {ObjectCount} visible OBJ(s), {matched} matched, {ambiguous} ambiguous";
			} catch(Exception ex) {
				Status = "Capture analysis failed: " + ex.Message;
			}
		}

		private void AccumulateObservedElements(IEnumerable<VoxelObjObservation> observations, UInt64 frameNumber)
		{
			foreach(VoxelObjObservation observation in observations) {
				AccumulateObservedElement(observation, frameNumber);
			}
			UpdateCatalogStatus();
		}

		private void AccumulateObservedElement(
			VoxelObjObservation observation,
			UInt64 frameNumber
		)
		{
			if(_elementCatalog.TryGetValue(observation.Signature, out VoxelElementCatalogEntry? entry)) {
				bool hadTexture = entry.CanonicalRgb555.Length == entry.CanonicalPixels.Length;
				entry.Observe(observation, frameNumber);
				if(!hadTexture && entry.CanonicalRgb555.Length == entry.CanonicalPixels.Length) {
					_catalogRevision++;
					QueueObjExport(observation.Signature);
				}
			} else {
				_elementCatalog.Add(observation.Signature, new VoxelElementCatalogEntry(observation, frameNumber));
				_catalogRevision++;
				QueueObjExport(observation.Signature);
			}
		}

		private void DrainObservedHardwareSprites()
		{
			UInt32 observationCount =
				VoxelApi.DrainSnesVoxelHardwareObservations(
					out SnesVoxelFrameInfo journalFrame,
					_hardwareObservationFrames,
					_hardwareSprites,
					(UInt32)_hardwareSprites.Length,
					_hardwareSpritePixels,
					_hardwareSpriteColors,
					(UInt32)_hardwareSpritePixels.Length,
					out _hardwareObservationDropCount
				);
			if(observationCount == 0) {
				return;
			}
			if(observationCount > _hardwareSprites.Length ||
				journalFrame.Width != observationCount ||
				journalFrame.PixelStride != 32 ||
				journalFrame.PixelCount > _hardwareSpritePixels.Length) {
				throw new InvalidDataException(
					$"Invalid fast HardwareSprite journal batch: count={observationCount}, " +
					$"width={journalFrame.Width}, pixels={journalFrame.PixelCount}, " +
					$"stride={journalFrame.PixelStride}."
				);
			}

			List<VoxelObjObservation> observations =
				VoxelObjAnalyzer.AnalyzeHardwareSprites(
					journalFrame,
					_hardwareSprites,
					_hardwareSpritePixels,
					_hardwareSpriteColors
				);
			for(int index = 0; index < observations.Count; index++) {
				AccumulateObservedElement(
					observations[index],
					_hardwareObservationFrames[index]
				);
			}
			UpdateCatalogStatus();
		}

		private void UpdateCatalogStatus()
		{
			ObservedElementCount = _elementCatalog.Count;
			ObservedSceneCount = 0;
			int queued = _pendingObjExports.Count + _pendingBgTileExports.Count;
			string exportState = _autoExportTask != null
				? $"; auto-export writing a batch ({queued} queued)"
				: queued > 0
					? $"; auto-export queued {queued}"
					: _autoExportReloadPending
						? "; auto-export complete; waiting for one hot reload"
						: "";
			string dropState = _hardwareObservationDropCount > 0
				? $"; fast-capture drops={_hardwareObservationDropCount}"
				: "";
			CatalogStatus = $"Observed catalog: {ObservedElementCount} OBJ, {_bgTileCatalog.Count} canonical BG tile(s){exportState}{dropState}";
		}

		private void AccumulateObservedBgTiles(UInt64 frameNumber, int pixelCount)
		{
			for(int index = 0; index < pixelCount; index++) {
				UInt64 signature = _bgTileSignatures[index];
				if(signature == 0) {
					continue;
				}
				string key = $"xxh64-bg-v1:{signature:x16}";
				bool changed = false;
				if(!_bgTileCatalog.TryGetValue(key, out VoxelBgTileCatalogEntry? entry)) {
					if(!_bgTileOpaqueMasks.TryGetValue(
						signature,
						out UInt64 opaqueMask
					)) {
						continue;
					}
					entry = new VoxelBgTileCatalogEntry(
						signature,
						frameNumber,
						opaqueMask
					);
					_bgTileCatalog.Add(key, entry);
					changed = true;
				}
				if(entry.Observe(_bgTileUv[index], _noObjColors[index], frameNumber)) {
					changed = true;
				}
				if(changed) {
					_catalogRevision++;
					QueueBgTileExport(key);
				}
			}
			UpdateCatalogStatus();
		}

		public void ExportObservedElements()
		{
			if(ProfilePath.Length == 0) {
				CatalogStatus = "Export failed: no active voxel profile path.";
				return;
			}
			try {
				VoxelElementExportResult result = VoxelElementExporter.Export(
					ProfilePath, _elementCatalog.Values, Array.Empty<VoxelSceneCatalogEntry>(), _bgTileCatalog.Values);
				_lastAutoExportRevision = _catalogRevision;
				_nextAutoExportAuditUtc = DateTime.UtcNow + AutoExportAuditInterval;
				CatalogStatus = $"Exported {result.ObjElementCount} OBJ and {result.BackgroundTileCount} canonical BG tile element(s): " +
					$"{result.BumpMapsCreated} new grayscale bump map(s), " +
					$"{result.TexturesCreated} texture(s), " +
					$"{result.ExistingAssetsPreserved} existing asset(s) preserved. {result.RootPath}";
				_scheduledHotReloadUtc = DateTime.UtcNow + HotReloadDebounce;
				_scheduledProfilesRoot = _profilesRoot;
				HotReloadStatus = "Hot reload: applying exported element manifests and bump maps";
			} catch(Exception ex) {
				CatalogStatus = "Export failed: " + ex.Message;
			}
		}

		private void TryAutoExportMissingElements()
		{
			if(!AutoExportElements || ProfilePath.Length == 0 || _elementCatalog.Count + _bgTileCatalog.Count == 0) {
				return;
			}
			if(_autoExportTask != null) {
				return;
			}

			DateTime now = DateTime.UtcNow;
			bool audit = _pendingObjExports.Count + _pendingBgTileExports.Count == 0;
			if(audit) {
				if(_autoExportReloadPending) {
					return;
				}
				if(now < _nextAutoExportAuditUtc) {
					return;
				}
				_nextAutoExportAuditUtc = now + AutoExportAuditInterval;
			} else if(now < _nextAutoExportStartUtc) {
				return;
			}

			StartAutoExportBatch(audit);
		}

		public void ClearObservedElements()
		{
			_elementCatalog.Clear();
			_bgTileCatalog.Clear();
			_pendingObjExports.Clear();
			_pendingBgTileExports.Clear();
			VoxelApi.ResetSnesVoxelHardwareObservationJournal();
			_hardwareObservationDropCount = 0;
			ObservedElementCount = 0;
			ObservedSceneCount = 0;
			_catalogRevision++;
			CatalogStatus = "Observed OBJ/BG tile catalog cleared; continue playing to collect elements.";
		}

		private void QueueObjExport(string signature)
		{
			if(_pendingObjExports.Add(signature)) {
				ScheduleAutoExport(AutoExportObjBatchDelay);
			}
		}

		private void QueueBgTileExport(string signature)
		{
			if(_pendingBgTileExports.Add(signature)) {
				ScheduleAutoExport(AutoExportBgBatchDelay);
			}
		}

		private void ScheduleAutoExport(TimeSpan delay)
		{
			DateTime requestedStart = DateTime.UtcNow + delay;
			if(_pendingObjExports.Count + _pendingBgTileExports.Count == 1 ||
				requestedStart < _nextAutoExportStartUtc) {
				_nextAutoExportStartUtc = requestedStart;
			}
		}

		private void StartAutoExportBatch(bool audit)
		{
			List<string> objKeys = new List<string>();
			List<string> bgTileKeys = new List<string>();
			List<VoxelElementCatalogEntry> objEntries = new List<VoxelElementCatalogEntry>();
			List<VoxelBgTileCatalogEntry> bgTileEntries = new List<VoxelBgTileCatalogEntry>();

			if(audit) {
				foreach(KeyValuePair<string, VoxelElementCatalogEntry> pair in _elementCatalog) {
					objKeys.Add(pair.Key);
					objEntries.Add(pair.Value.Snapshot());
				}
				foreach(KeyValuePair<string, VoxelBgTileCatalogEntry> pair in _bgTileCatalog) {
					bgTileKeys.Add(pair.Key);
					bgTileEntries.Add(pair.Value.Snapshot());
				}
			} else {
				int remaining = MaxAutoExportEntriesPerBatch;
				foreach(string key in _pendingObjExports.OrderBy(value => value, StringComparer.Ordinal).Take(remaining).ToArray()) {
					_pendingObjExports.Remove(key);
					if(_elementCatalog.TryGetValue(key, out VoxelElementCatalogEntry? entry)) {
						objKeys.Add(key);
						objEntries.Add(entry.Snapshot());
						remaining--;
					}
				}
				foreach(string key in _pendingBgTileExports.OrderBy(value => value, StringComparer.Ordinal).Take(remaining).ToArray()) {
					_pendingBgTileExports.Remove(key);
					if(_bgTileCatalog.TryGetValue(key, out VoxelBgTileCatalogEntry? entry)) {
						bgTileKeys.Add(key);
						bgTileEntries.Add(entry.Snapshot());
						remaining--;
					}
				}
			}

			if(objEntries.Count + bgTileEntries.Count == 0) {
				return;
			}

			string profilePath = ProfilePath;
			UInt64 revision = _catalogRevision;
			string[] objKeySnapshot = objKeys.ToArray();
			string[] bgTileKeySnapshot = bgTileKeys.ToArray();
			_autoExportTask = Task.Factory.StartNew(
				() => RunAutoExport(
					profilePath,
					revision,
					objKeySnapshot,
					bgTileKeySnapshot,
					objEntries,
					bgTileEntries
				),
				CancellationToken.None,
				TaskCreationOptions.LongRunning,
				TaskScheduler.Default
			);
			_nextAutoExportStartUtc = DateTime.UtcNow +
				(_pendingObjExports.Count > 0
					? AutoExportObjBatchDelay
					: AutoExportBgBatchDelay);
			UpdateCatalogStatus();
		}

		private static AutoExportTaskResult RunAutoExport(
			string profilePath,
			UInt64 revision,
			string[] objKeys,
			string[] bgTileKeys,
			IReadOnlyCollection<VoxelElementCatalogEntry> objEntries,
			IReadOnlyCollection<VoxelBgTileCatalogEntry> bgTileEntries
		)
		{
			Thread currentThread = Thread.CurrentThread;
			ThreadPriority? previousPriority = null;
			try {
				try {
					previousPriority = currentThread.Priority;
					currentThread.Priority = ThreadPriority.BelowNormal;
				} catch {
					// Thread priority is only a scheduling hint and may be unavailable.
				}

				VoxelElementExportResult result =
					VoxelElementExporter.EnsureMissingAssets(
						profilePath,
						objEntries,
						Array.Empty<VoxelSceneCatalogEntry>(),
						bgTileEntries
					);
				if(result.ElementCount == 0) {
					return new AutoExportTaskResult(
						revision,
						objKeys,
						bgTileKeys,
						null,
						false,
						""
					);
				}

				return new AutoExportTaskResult(
					revision,
					objKeys,
					bgTileKeys,
					result,
					true,
					""
				);
			} catch(Exception ex) {
				return new AutoExportTaskResult(
					revision,
					objKeys,
					bgTileKeys,
					null,
					false,
					ex.Message
				);
			} finally {
				if(previousPriority.HasValue) {
					try {
						currentThread.Priority = previousPriority.Value;
					} catch {
					}
				}
			}
		}

		private void CompleteAutoExport()
		{
			if(_autoExportTask == null || !_autoExportTask.IsCompleted) {
				return;
			}

			AutoExportTaskResult completed = _autoExportTask.GetAwaiter().GetResult();
			_autoExportTask = null;
			if(completed.Error.Length > 0) {
				foreach(string key in completed.ObjKeys) {
					if(_elementCatalog.ContainsKey(key)) {
						_pendingObjExports.Add(key);
					}
				}
				foreach(string key in completed.BgTileKeys) {
					if(_bgTileCatalog.ContainsKey(key)) {
						_pendingBgTileExports.Add(key);
					}
				}
				_autoExportReloadPending = true;
				_autoExportReloadUtc = DateTime.UtcNow + AutoExportRetryDelay;
				_nextAutoExportStartUtc = DateTime.UtcNow + AutoExportRetryDelay;
				CatalogStatus = $"Auto-export failed in background; retry queued: {completed.Error}";
				return;
			}

			if(completed.Exported) {
				_lastAutoExportRevision = completed.Revision;
				_autoExportReloadPending = true;
				_autoExportReloadUtc = DateTime.UtcNow + AutoExportReloadDelay;
			}
			UpdateCatalogStatus();
		}

		private bool TryApplyAutoExportReload()
		{
			if(!_autoExportReloadPending || _autoExportTask != null ||
				DateTime.UtcNow < _autoExportReloadUtc) {
				return false;
			}
			if(AutoExportElements && _pendingObjExports.Count + _pendingBgTileExports.Count > 0) {
				return false;
			}

			_autoExportReloadPending = false;
			_scheduledHotReloadUtc = null;
			_scheduledProfilesRoot = null;
			ReloadProfile(true, _profilesRoot);
			_lastAutoExportRevision = _catalogRevision;
			_nextAutoExportAuditUtc = DateTime.UtcNow + AutoExportAuditInterval;
			return true;
		}

		private void HandleReloadError(string error, string profilePath, bool automatic)
		{
			if(automatic && _profile != null) {
				ProfileStatus = $"Hot reload failed; keeping the last valid bump map: {error}";
				HotReloadStatus = "Hot reload: waiting for the next file save";
				return;
			}
			_runtime = null;
			_profile = null;
			ProfilePath = profilePath;
			ProfileStatus = error;
			HotReloadStatus = "Hot reload: unavailable until a valid profile is loaded";
		}

		private void ConfigureHotReloadFiles(VoxelProfile profile, string profilePath)
		{
			_watchedProfileFiles.Clear();
			AddProfileTreeHotReloadFiles(profile, profilePath);

			_scheduledHotReloadUtc = null;
			_scheduledProfilesRoot = null;
			_nextHotReloadPollUtc = DateTime.UtcNow + HotReloadPollInterval;
			HotReloadStatus = $"Hot reload: watching {_watchedProfileFiles.Count} runtime profile and PNG file(s); save to apply automatically";
		}

		private void AddProfileTreeHotReloadFiles(VoxelProfile profile, string profilePath)
		{
			string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(profilePath))!;
			string profilesRoot = Directory.GetParent(profileDirectory)!.FullName;
			AddHotReloadFile(profilePath, profilesRoot);
			foreach(VoxelRule rule in profile.Rules) {
				if(rule.ElementManifestPath.Length > 0) {
					AddHotReloadFile(rule.ElementManifestPath, profilesRoot);
				}
				if(!string.IsNullOrWhiteSpace(rule.Voxel.Bumpmap)) {
					AddHotReloadFile(Path.Combine(profileDirectory, rule.Voxel.Bumpmap), profilesRoot);
				}
				if(!string.IsNullOrWhiteSpace(rule.Material.ReflectionMap)) {
					AddHotReloadFile(Path.Combine(profileDirectory, rule.Material.ReflectionMap), profilesRoot);
				}
				if(!string.IsNullOrWhiteSpace(rule.Material.EmissionMap)) {
					AddHotReloadFile(Path.Combine(profileDirectory, rule.Material.EmissionMap), profilesRoot);
				}
			}
			foreach(VoxelBackgroundTileDefinition tile in profile.BackgroundTiles) {
				AddHotReloadFile(tile.ElementManifestPath, profilesRoot);
				if(!string.IsNullOrWhiteSpace(tile.Properties.Voxel.Bumpmap)) {
					AddHotReloadFile(Path.Combine(profileDirectory, tile.Properties.Voxel.Bumpmap), profilesRoot);
				}
				if(!string.IsNullOrWhiteSpace(tile.Properties.Material.ReflectionMap)) {
					AddHotReloadFile(Path.Combine(profileDirectory, tile.Properties.Material.ReflectionMap), profilesRoot);
				}
				if(!string.IsNullOrWhiteSpace(tile.Properties.Material.EmissionMap)) {
					AddHotReloadFile(Path.Combine(profileDirectory, tile.Properties.Material.EmissionMap), profilesRoot);
				}
			}
		}

		private void AddHotReloadFile(string path, string profilesRoot)
		{
			string fullPath = Path.GetFullPath(path);
			_watchedProfileFiles[fullPath] = new WatchedProfileFile(ReadWatchedFileState(fullPath), profilesRoot);
		}

		private bool CheckForProfileFileChanges()
		{
			if(_profileReloading || _watchedProfileFiles.Count == 0) {
				return false;
			}

			DateTime now = DateTime.UtcNow;
			if(_scheduledHotReloadUtc.HasValue && now >= _scheduledHotReloadUtc.Value) {
				if(_autoExportTask != null || _autoExportReloadPending) {
					_scheduledHotReloadUtc = null;
					_scheduledProfilesRoot = null;
					_autoExportReloadPending = true;
					_autoExportReloadUtc = now + AutoExportReloadDelay;
					return false;
				}
				_scheduledHotReloadUtc = null;
				string profilesRoot = _scheduledProfilesRoot ?? _profilesRoot;
				_scheduledProfilesRoot = null;
				ReloadProfile(true, profilesRoot);
				return true;
			}
			if(now < _nextHotReloadPollUtc) {
				return false;
			}

			_nextHotReloadPollUtc = now + HotReloadPollInterval;
			foreach(string path in _watchedProfileFiles.Keys.ToArray()) {
				WatchedProfileFile watched = _watchedProfileFiles[path];
				WatchedFileState current = ReadWatchedFileState(path);
				if(current != watched.State) {
					_watchedProfileFiles[path] = new WatchedProfileFile(current, watched.ProfilesRoot);
					if(_autoExportTask != null || _autoExportReloadPending) {
						HotReloadStatus = "Hot reload: waiting for the background auto-export queue";
						continue;
					}
					_scheduledHotReloadUtc = now + HotReloadDebounce;
					_scheduledProfilesRoot = watched.ProfilesRoot;
					HotReloadStatus = $"Hot reload: change detected in {Path.GetFileName(path)}; validating...";
				}
			}
			return false;
		}

		private static WatchedFileState ReadWatchedFileState(string path)
		{
			try {
				FileInfo file = new FileInfo(path);
				return new WatchedFileState(file.Exists, file.Exists ? file.Length : 0, file.Exists ? file.LastWriteTimeUtc : DateTime.MinValue);
			} catch {
				return new WatchedFileState(false, 0, DateTime.MinValue);
			}
		}

		private void RefreshNativeRendererStatus()
		{
			VoxelApi.GetVoxelRendererStatus(out VoxelRendererStatus native);
			bool profile = native.Flags.HasFlag(VoxelRendererFlags.ProfileActive);
			bool backend = native.Flags.HasFlag(VoxelRendererFlags.BackendReady);
			bool target = native.Flags.HasFlag(VoxelRendererFlags.TargetReady);
			bool replace2d = native.Flags.HasFlag(VoxelRendererFlags.ObjReplacementActive);
			bool original2dSelected = native.Flags.HasFlag(
				VoxelRendererFlags.Original2DSelected
			);
			bool cuboidsSelected = native.Flags.HasFlag(
				VoxelRendererFlags.CuboidsSelected
			);
			SoftEdgesSelected = native.Flags.HasFlag(
				VoxelRendererFlags.SoftEdgesSelected
			);
			string selectedBackend = original2dSelected
				? "original 2D"
				: cuboidsSelected
					? "cuboids"
					: "unknown";

			string state = native.Stage switch {
				VoxelRendererStage.Inactive => "inactive (the native Chrono profile was not selected)",
				VoxelRendererStage.ProfileActive => "profile active; waiting for an exact capture frame",
				VoxelRendererStage.CaptureUnavailable => $"exact capture unavailable for frame {native.RendererFrame}",
				VoxelRendererStage.CaptureReady => $"capture ready for frame {native.CaptureFrame}",
				VoxelRendererStage.SelectorMiss => $"frame {native.CaptureFrame}: OAM selectors do not match",
				VoxelRendererStage.SignatureMiss => $"frame {native.CaptureFrame}: OAM signature does not match",
				VoxelRendererStage.BumpMapError => "matched rule has an invalid or missing bump map",
				VoxelRendererStage.InstancesQueued => $"queued {native.LastQueuedCount} voxel columns for frame {native.LastQueuedFrame}",
				VoxelRendererStage.BackendUnavailable => "voxel columns queued, but Diligent is unavailable",
				VoxelRendererStage.TargetUnavailable => "voxel columns queued, but the GPU render target/pipeline is unavailable",
				VoxelRendererStage.Drawn => $"DRAW OK: {native.LastDrawnCount} voxel columns on frame {native.LastDrawnFrame}",
				_ => $"unknown stage {(UInt32)native.Stage}"
			};

			string lastDraw = native.LastDrawnCount > 0 && native.Stage != VoxelRendererStage.Drawn
				? $"; last draw {native.LastDrawnCount} voxel columns on frame {native.LastDrawnFrame}"
				: "";
			string renderPath = cuboidsSelected && backend
					? "D3D11 instanced"
					: "original 2D";
			NativeRendererStatus = $"Native renderer: {state} [selected={selectedBackend}, geometry=block cuboids, path={renderPath}, profile={(profile ? "yes" : "no")}, target={(target ? "ready" : "off")}, replace2d={(replace2d ? "yes" : "no")}, fallback={(replace2d ? "no" : "yes")}, dropped={native.DroppedCaptureCount}]{lastDraw}";
		}

		private void RefreshSceneStatus()
		{
			if(!VoxelApi.GetSnesVoxelSceneInfo(out SnesVoxelSceneInfo sceneInfo)) {
				SceneSignature = "unavailable";
				SceneStatus = "Scene: waiting for an OBJ-free PPU surface";
				return;
			}

			SceneSignature = sceneInfo.Signature;
			SceneStatus = $"BG frame diagnostic only (frame {sceneInfo.FrameNumber}); bump maps are selected exclusively by canonical 8x8 tile identity.";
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

		private bool TryGetEditedCamera(out VoxelCameraDefinition camera)
		{
			camera = new VoxelCameraDefinition() {
				YawDegrees = CameraYawDegrees,
				PitchDegrees = CameraPitchDegrees,
				FieldOfViewDegrees = CameraFieldOfViewDegrees,
				Distance = CameraDistance,
				NearPlane = CameraNearPlane,
				FarPlane = CameraFarPlane,
				Target = new[] { CameraTargetX, CameraTargetY, CameraTargetZ }
			};
			return double.IsFinite(camera.YawDegrees) && double.IsFinite(camera.PitchDegrees) &&
				double.IsFinite(camera.FieldOfViewDegrees) && double.IsFinite(camera.Distance) &&
				double.IsFinite(camera.NearPlane) && double.IsFinite(camera.FarPlane) &&
				camera.Target.All(double.IsFinite) &&
				camera.PitchDegrees > 0 && camera.PitchDegrees < 90 &&
				camera.FieldOfViewDegrees >= 10 && camera.FieldOfViewDegrees <= 120 &&
				camera.NearPlane > 0 && camera.Distance > camera.NearPlane && camera.FarPlane > camera.Distance;
		}

		public void ApplyLiveCamera()
		{
			if(!TryGetEditedCamera(out VoxelCameraDefinition camera)) {
				SceneStatus = "Camera rejected: require 0 < pitch < 90, FOV 10..120, and 0 < near < distance < far.";
				return;
			}
			VoxelCameraConfig native = VoxelProfileNativeBridge.ToNative(camera);
			VoxelApi.SetVoxelLiveCamera(in native, true);
			SceneStatus = "Live camera override applied for the current session.";
		}

		public void ClearLiveCamera()
		{
			VoxelCameraConfig native = default;
			VoxelApi.SetVoxelLiveCamera(in native, false);
			SceneStatus = "Live camera override cleared; profile camera is active.";
		}

		public void SaveCameraToProfile()
		{
			if(_profile == null || ProfilePath.Length == 0 || !TryGetEditedCamera(out VoxelCameraDefinition camera)) {
				SceneStatus = "Camera could not be saved: no valid loaded profile/camera.";
				return;
			}

			_profile.Camera = camera;

			VoxelProfile authoredProfile = new VoxelProfile() {
				SchemaVersion = _profile.SchemaVersion,
				Rom = _profile.Rom,
				Scope = _profile.Scope,
				Defaults = _profile.Defaults,
				TileDefaults = _profile.TileDefaults,
				Camera = _profile.Camera,
				Lighting = _profile.Lighting,
				Scenes = new List<VoxelSceneDefinition>(),
				Rules = _profile.Rules.Where(item => !item.IsGeneratedElement).ToList()
			};
			string json = JsonSerializer.Serialize(authoredProfile, VoxelJsonSerializerContext.Default.VoxelProfile);
			File.WriteAllText(ProfilePath, json + Environment.NewLine);
			ReloadProfile();
			SceneStatus = "Saved as global profile camera.";
		}

		public string GetSelectedRuleTemplate()
		{
			return SelectedObject == null ? "" : VoxelRuleTemplate.Create(SelectedObject.Observation);
		}

		protected override void DisposeView()
		{
			StopCapture();
		}
	}
}
