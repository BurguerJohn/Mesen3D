using Mesen.Interop;
using Mesen.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;

namespace Mesen.Voxel
{
	public static class VoxelProfileNativeBridge
	{
		private const string ObjPrefix = "xxh64-v1:";
		private const string BgTilePrefix = "xxh64-bg-v1:";

		public static bool IsSupportedRom(RomInfo romInfo)
		{
			return romInfo.ConsoleType == ConsoleType.Snes &&
				romInfo.Format == RomFormat.Sfc;
		}

		public static bool IsCurrentRomSupported()
		{
			return IsSupportedRom(EmuApi.GetRomInfo());
		}

		public static string GetRomSupportError(RomInfo romInfo)
		{
			if(IsSupportedRom(romInfo)) {
				return "";
			}
			if(romInfo.Format == RomFormat.Unknown) {
				return "Load an SNES cartridge ROM before using the voxel tools.";
			}
			if(romInfo.ConsoleType != ConsoleType.Snes) {
				return $"Voxel authoring currently supports SNES cartridges only; " +
					$"the loaded console is {romInfo.ConsoleType}.";
			}
			return romInfo.Format switch {
				RomFormat.Spc => "SPC audio playback does not expose an SNES world " +
					"that can be voxel-authored.",
				RomFormat.Gb => "Super Game Boy content is not yet supported by the " +
					"SNES voxel authoring tools.",
				_ => $"The loaded SNES format ({romInfo.Format}) is not yet " +
					"supported by the voxel authoring tools."
			};
		}

		public static string GetCurrentRomMenuHint()
		{
			RomInfo romInfo = EmuApi.GetRomInfo();
			if(IsSupportedRom(romInfo)) {
				return "";
			}
			if(romInfo.Format == RomFormat.Unknown) {
				return "load an SNES cartridge";
			}
			if(romInfo.ConsoleType != ConsoleType.Snes) {
				return "SNES cartridges only";
			}
			return $"{romInfo.Format} is not voxel-editable";
		}

		public static string ApplyForCurrentRom()
		{
			// Never let the next console render one frame with the previous ROM's
			// profile while its identity is being resolved and published.
			VoxelApi.ClearVoxelProfileConfiguration();
			string loadError = LoadOrCreateForCurrentRom(
				VoxelProfileLoader.GetDefaultProfilesRoot(),
				out VoxelProfileLoadResult result,
				out bool created
			);
			if(loadError.Length > 0 || !result.Success ||
				result.Profile == null) {
				EmuApi.WriteLogEntry(
					$"[VoxelProfile] Load/create failed: {loadError}"
				);
				return loadError;
			}
			if(created) {
				EmuApi.WriteLogEntry(
					$"[VoxelProfile] Created profile for " +
					$"'{result.Profile.Rom.Title}' at {result.ProfilePath}."
				);
			}
			string applyError = Apply(result.Profile, result.ProfilePath);
			if(applyError.Length > 0) {
				EmuApi.WriteLogEntry(
					$"[VoxelProfile] Native publication failed: {applyError}"
				);
				// A ROM load must never retain the previous ROM's native profile.
				// Interactive profile previews call Apply directly and therefore keep
				// their last complete publication when a candidate is invalid.
				VoxelApi.ClearVoxelProfileConfiguration();
			}
			return applyError;
		}

		public static string LoadOrCreateForCurrentRom(
			string profilesRoot,
			out VoxelProfileLoadResult result,
			out bool created
		)
		{
			created = false;
			RomInfo romInfo = EmuApi.GetRomInfo();
			if(!IsSupportedRom(romInfo)) {
				result = new VoxelProfileLoadResult();
				return GetRomSupportError(romInfo);
			}

			string runtimeSha1 = EmuApi.GetRomHash(HashType.Sha1).Trim()
				.ToLowerInvariant();
			result = VoxelProfileLoader.LoadForRomSha1(
				profilesRoot,
				runtimeSha1
			);

			VoxelRomIdentity? identity = null;
			if(!result.Success) {
				string identityError = CaptureCurrentSnesRomIdentity(
					romInfo,
					out identity
				);
				if(identityError.Length > 0 || identity == null) {
					return identityError;
				}

				// Profiles created before normalized bootstrap may use the core's
				// historical source-file SHA-1. Prefer one of those when present, but
				// use the normalized PRG identity for every newly created profile.
				if(!string.Equals(
					identity.Sha1,
					runtimeSha1,
					StringComparison.OrdinalIgnoreCase
				)) {
					result = VoxelProfileLoader.LoadForRomSha1(
						profilesRoot,
						identity.Sha1
					);
				}
			}

			if(!result.Success) {
				identity ??= new VoxelRomIdentity();
				string bootstrapError = VoxelProfileBootstrapper.EnsureRomProfile(
					profilesRoot,
					identity,
					out _,
					out created
				);
				if(bootstrapError.Length > 0) {
					return bootstrapError;
				}
				result = VoxelProfileLoader.LoadForRomSha1(
					profilesRoot,
					identity.Sha1
				);
			}

			if(!result.Success || result.Profile == null) {
				return result.Error;
			}
			return "";
		}

		private static string CaptureCurrentSnesRomIdentity(
			RomInfo romInfo,
			out VoxelRomIdentity? identity
		)
		{
			identity = null;
			try {
				int romSize = DebugApi.GetMemorySize(MemoryType.SnesPrgRom);
				if(romSize <= 0) {
					return "The loaded SNES ROM did not expose PRG memory.";
				}
				byte[] normalizedRom = DebugApi.GetMemoryState(
					MemoryType.SnesPrgRom
				);
				if(normalizedRom.Length != romSize) {
					return "The loaded SNES PRG snapshot changed size while its " +
						"identity was being captured.";
				}

				ResourcePath source = (ResourcePath)romInfo.RomPath;
				string sha1 = Convert.ToHexString(
					SHA1.HashData(normalizedRom)
				).ToLowerInvariant();
				string sha256 = Convert.ToHexString(
					SHA256.HashData(normalizedRom)
				).ToLowerInvariant();
				identity = new VoxelRomIdentity {
					Title = romInfo.GetRomName(),
					Sha1 = sha1,
					Sha256 = sha256,
					Size = normalizedRom.LongLength,
					CopierHeaderBytes = 0,
					SourceArchiveEntry = source.FileName
				};
				return "";
			} catch(Exception ex) {
				return $"Unable to capture the loaded SNES ROM identity: " +
					$"{ex.Message}";
			}
		}

		public static string Apply(VoxelProfile profile)
		{
			string profilePath = Path.Combine(VoxelProfileLoader.GetDefaultProfilesRoot(), profile.Rom.Sha256, "profile.json");
			return Apply(profile, profilePath);
		}

		public static string Apply(VoxelProfile profile, string profilePath)
		{
			Dictionary<UInt64, VoxelBumpMap> objBumpMaps = new Dictionary<UInt64, VoxelBumpMap>();
			Dictionary<UInt64, VoxelBumpMap> bgTileBumpMaps = new();
			Dictionary<UInt64, VoxelMaterialMap> objMaterialMaps = new();
			Dictionary<UInt64, VoxelMaterialMap> bgTileMaterialMaps = new();
			Dictionary<UInt64, VoxelCompiledSurface> objCompiledSurfaces = new();
			Dictionary<UInt64, VoxelCompiledSurface> bgTileCompiledSurfaces = new();
			Dictionary<UInt64, VoxelGlbModel> modelAssets = new();
			Dictionary<string, VoxelGlbModel> modelsBySha256 =
				new(StringComparer.OrdinalIgnoreCase);
			string profileDirectory = Path.GetDirectoryName(Path.GetFullPath(profilePath))!;
			foreach(VoxelBackgroundTileDefinition tile in profile.BackgroundTiles) {
				if(tile.IsIncompleteGeneratedElement) {
					// Keep incomplete auto-export entries in the managed profile so
					// the area editor can author shape/generation properties. Until
					// the luminance bump exists, do not send the tile-default 255
					// fallback to the native renderer.
					continue;
				}
				UInt64 signature = ParseBgTileHash(tile.Signature);
				VoxelBumpMapLoadResult loadResult = VoxelBumpMapLoader.LoadTileOrDefault(
					profilePath, tile.Properties.Voxel, 8, 8, tile.Properties.Bump
				);
				if(!loadResult.Success || loadResult.BumpMap == null) {
					return $"Background tile '{tile.Id}': {loadResult.Error}";
				}
				bgTileBumpMaps[signature] = loadResult.BumpMap;
				VoxelMaterialMapLoadResult materialResult = VoxelMaterialMapLoader.Load(
					profilePath, tile.Properties.Material, 8, 8
				);
				if(!materialResult.Success || materialResult.MaterialMap == null) {
					return $"Background tile '{tile.Id}': {materialResult.Error}";
				}
				bgTileMaterialMaps[signature] = materialResult.MaterialMap;
				if(VoxelCompiledSurfaceCompiler.RuntimeEnabled &&
					VoxelCompiledSurfaceCompiler.TryLoadCurrent(
					tile.ElementManifestPath,
					out VoxelCompiledSurface? compiledSurface
				) && compiledSurface != null &&
					compiledSurface.Width == 8 &&
					compiledSurface.Height == 8) {
					bgTileCompiledSurfaces[signature] = compiledSurface;
				}
				VoxelModelSliceReference? modelReference = tile.Properties.Model3d;
				if(modelReference != null) {
					if(!modelsBySha256.TryGetValue(modelReference.Sha256, out VoxelGlbModel? model)) {
						string modelPath = Path.GetFullPath(Path.Combine(profileDirectory, modelReference.Asset));
						model = VoxelGlbLoader.Load(modelPath);
						modelsBySha256[model.Sha256] = model;
					}
					if(!string.Equals(model.Sha256, modelReference.Sha256, StringComparison.OrdinalIgnoreCase)) {
						return $"Background tile '{tile.Id}': GLB SHA-256 changed for {modelReference.Asset}.";
					}
					if(modelAssets.TryGetValue(model.AssetId, out VoxelGlbModel? existingModel) &&
						!string.Equals(existingModel.Sha256, model.Sha256, StringComparison.OrdinalIgnoreCase)) {
						return $"Background tile '{tile.Id}': truncated GLB asset-id collision.";
					}
					modelAssets[model.AssetId] = model;
				}
			}
			foreach(VoxelRule rule in profile.Rules) {
				UInt64 signature = ParseObjHash(rule.Match.IndexedPixelHash);
				int width = rule.Match.Width!.Value;
				int height = rule.Match.Height!.Value;
				VoxelMaterialMapLoadResult materialResult =
					VoxelMaterialMapLoader.Load(profilePath, rule.Material, width, height);
				if(!materialResult.Success || materialResult.MaterialMap == null) {
					return $"Rule '{rule.Id}': {materialResult.Error}";
				}
				objMaterialMaps[signature] = materialResult.MaterialMap;
				if(VoxelCompiledSurfaceCompiler.RuntimeEnabled &&
					!string.IsNullOrWhiteSpace(rule.ElementManifestPath) &&
					VoxelCompiledSurfaceCompiler.TryLoadCurrent(
						rule.ElementManifestPath,
						out VoxelCompiledSurface? compiledSurface
					) && compiledSurface != null &&
					compiledSurface.Width == width &&
					compiledSurface.Height == height) {
					objCompiledSurfaces[signature] = compiledSurface;
				}
				if(string.IsNullOrWhiteSpace(rule.Voxel.Bumpmap)) {
					continue;
				}
				VoxelBumpMapLoadResult loadResult = VoxelBumpMapLoader.Load(
					profilePath,
					rule.Voxel,
					width,
					height
				);
				if(!loadResult.Success || loadResult.BumpMap == null) {
					return $"Rule '{rule.Id}': {loadResult.Error}";
				}
				objBumpMaps[signature] = loadResult.BumpMap;
			}
			VoxelProfileConfigV13 nativeProfile = ToNativeProfileV13(profile);
			if(!VoxelApi.BeginVoxelProfileUpdate()) {
				return "The native renderer is already applying another voxel profile update.";
			}
			bool committed = false;
			try {
				bool configured = VoxelApi.ConfigureVoxelProfileV13(
					in nativeProfile
				);
				if(!configured) {
					return "The native renderer rejected the complete versioned voxel profile configuration.";
				}
				foreach(KeyValuePair<UInt64, VoxelBumpMap> entry in objBumpMaps) {
					VoxelBumpMap bumpMap = entry.Value;
					if(!VoxelApi.ConfigureVoxelObjBumpMap(
						entry.Key,
						(UInt32)bumpMap.Width,
						(UInt32)bumpMap.Height,
						bumpMap.Depths,
						(UInt32)bumpMap.Depths.Length
					)) {
						return $"The native renderer rejected OBJ bumpmap signature {entry.Key:x16}.";
					}
				}
				foreach(KeyValuePair<UInt64, VoxelBumpMap> entry in bgTileBumpMaps) {
					VoxelBumpMap bumpMap = entry.Value;
					if(!VoxelApi.ConfigureVoxelBgTileBumpMap(
						entry.Key, 8, 8, bumpMap.Depths, (UInt32)bumpMap.Depths.Length
					)) {
						return $"The native renderer rejected BG tile bumpmap signature {entry.Key:x16}.";
					}
				}
				foreach(KeyValuePair<UInt64, VoxelMaterialMap> entry in objMaterialMaps) {
					VoxelMaterialMap materialMap = entry.Value;
					if(!VoxelApi.ConfigureVoxelObjMaterialMap(
						entry.Key,
						(UInt32)materialMap.Width,
						(UInt32)materialMap.Height,
						materialMap.PackedValues,
						(UInt32)materialMap.PackedValues.Length
					)) {
						return $"The native renderer rejected OBJ material signature {entry.Key:x16}.";
					}
				}
				foreach(KeyValuePair<UInt64, VoxelMaterialMap> entry in bgTileMaterialMaps) {
					VoxelMaterialMap materialMap = entry.Value;
					if(!VoxelApi.ConfigureVoxelBgTileMaterialMap(
						entry.Key, 8, 8, materialMap.PackedValues, (UInt32)materialMap.PackedValues.Length
					)) {
						return $"The native renderer rejected BG tile material signature {entry.Key:x16}.";
					}
				}
				foreach(KeyValuePair<UInt64, VoxelCompiledSurface> entry in objCompiledSurfaces) {
					VoxelCompiledSurface surface = entry.Value;
					if(!VoxelApi.ConfigureVoxelObjFaceMasks(
						entry.Key,
						(UInt32)surface.Width,
						(UInt32)surface.Height,
						surface.FaceMasks,
						(UInt32)surface.FaceMasks.Length
					)) {
						return $"The native renderer rejected compiled OBJ surface {entry.Key:x16}.";
					}
				}
				foreach(KeyValuePair<UInt64, VoxelCompiledSurface> entry in bgTileCompiledSurfaces) {
					VoxelCompiledSurface surface = entry.Value;
					if(!VoxelApi.ConfigureVoxelBgTileFaceMasks(
						entry.Key,
						8,
						8,
						surface.FaceMasks,
						(UInt32)surface.FaceMasks.Length
					)) {
						return $"The native renderer rejected compiled BG tile surface {entry.Key:x16}.";
					}
				}
				foreach(VoxelGlbModel model in modelAssets.Values) {
					if(!VoxelApi.ConfigureVoxelModelAsset(
						model.AssetId,
						model.Vertices,
						(UInt32)model.Vertices.Length,
						(UInt32)model.TextureWidth,
						(UInt32)model.TextureHeight,
						model.TextureRgba,
						(UInt32)model.TextureRgba.Length
					)) {
						return $"The native renderer rejected GLB asset {model.Sha256}.";
					}
				}
				foreach(VoxelBackgroundTileDefinition tile in
					profile.BackgroundTiles) {
					UInt64 signature =
						ParseBgTileHash(
							tile.Signature
						);
					VoxelTileTransform transform = tile.Properties.Transform;
					bool hasPivot = transform.HasPivot && transform.Pivot.Length == 2;
					if(!VoxelApi.
						ConfigureVoxelBgTileTransform(
							signature,
							hasPivot
								? (Single)transform.Pivot[0]
								: 0.0f,
							hasPivot
								? (Single)transform.Pivot[1]
								: 0.0f,
							hasPivot
								? (Single)transform.Rotation
								: 0.0f,
							hasPivot,
							(Single)transform.Displace,
							(Single)transform.Weight,
							(Single)transform.DepthMultiplier,
							transform.SoftEdges,
							(UInt32)tile.Properties.Density,
							(Single)tile.Properties.Randomness
						)) {
						return $"The native renderer rejected BG tile transform signature {signature:x16}.";
					}
					VoxelModelSliceReference? modelReference = tile.Properties.Model3d;
					if(modelReference != null) {
						VoxelGlbModel model = modelsBySha256[modelReference.Sha256];
						if(!VoxelApi.ConfigureVoxelBgTileModel(
							signature,
							model.AssetId,
							(Single)modelReference.ClipOffset[0],
							(Single)modelReference.ClipOffset[1],
							(Single)modelReference.Translation[0],
							(Single)modelReference.Translation[1],
							(Single)modelReference.Translation[2],
							(Single)modelReference.RotationDegrees[0],
							(Single)modelReference.RotationDegrees[1],
							(Single)modelReference.RotationDegrees[2],
							(Single)modelReference.Scale
						)) {
							return $"The native renderer rejected BG tile model signature {signature:x16}.";
						}
					}
				}
				if(!VoxelApi.CommitVoxelProfileUpdate()) {
					return "The native renderer could not atomically publish the voxel profile update.";
				}
				committed = true;
				return "";
			} finally {
				if(!committed) {
					VoxelApi.CancelVoxelProfileUpdate();
				}
			}
		}

		public static VoxelCameraConfig ToNative(VoxelCameraDefinition camera)
		{
			return new VoxelCameraConfig() {
				YawDegrees = (Single)camera.YawDegrees,
				PitchDegrees = (Single)camera.PitchDegrees,
				FieldOfViewDegrees = (Single)camera.FieldOfViewDegrees,
				Distance = (Single)camera.Distance,
				NearPlane = (Single)camera.NearPlane,
				FarPlane = (Single)camera.FarPlane,
				TargetX = (Single)camera.Target[0],
				TargetY = (Single)camera.Target[1],
				TargetZ = (Single)camera.Target[2]
			};
		}

		public static VoxelProfileConfigV2 ToNativeProfileV2(VoxelProfile profile)
		{
			Single tileDepth = VoxelBumpMapLoader.
				MapGrayscaleToDepth(
					profile.TileDefaults.Bump,
					profile.Defaults.MinDepth,
					profile.Defaults.MaxDepth
			);
			UInt32 tileRoughness = (UInt32)Math.Round(
				profile.TileDefaults.Roughness * 255.0
			);
			UInt32 tileMaterial =
				profile.TileDefaults.Reflection |
				((UInt32)profile.TileDefaults.Emission << 8) |
				(tileRoughness << 16);
			return new VoxelProfileConfigV2 {
				Version = 2,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV2>(),
				GlobalCamera = ToNative(profile.Camera),
				GlobalLighting = ToNative(profile.Lighting),
				CurvedVoxels = profile.TileDefaults.CurvedVoxels ? 1U : 0U,
				DefaultObjDepth = (Single)profile.Defaults.MaxDepth,
				DefaultObjOffsetX = (Single)profile.Defaults.Offset[0],
				DefaultObjOffsetY = (Single)profile.Defaults.Offset[1],
				DefaultObjOffsetZ = (Single)profile.Defaults.Offset[2],
				TileDepth = tileDepth,
				TilePackedMaterial = tileMaterial,
				TileOffsetX = (Single)profile.TileDefaults.Offset[0],
				TileOffsetY = (Single)profile.TileDefaults.Offset[1],
				TileOffsetZ = (Single)profile.TileDefaults.Offset[2],
				TilePivotX = (Single)profile.TileDefaults.Pivot[0],
				TilePivotY = (Single)profile.TileDefaults.Pivot[1],
				TileRotation = (Single)profile.TileDefaults.Rotation,
				TileHasPivot = profile.TileDefaults.HasPivot ? 1U : 0U,
				TileDisplace = (Single)profile.TileDefaults.Displace,
				TileWeight = (Single)profile.TileDefaults.Weight,
				TileDepthMultiplier = (Single)profile.TileDefaults.DepthMultiplier,
				TileSoftEdges = profile.TileDefaults.SoftEdges ? 1U : 0U,
				TileDensity = (UInt32)profile.TileDefaults.Density,
				TileRandomness = (Single)profile.TileDefaults.Randomness,
				AntiAliasingSamples = (UInt32)profile.Rendering.AntiAliasingSamples
			};
		}

		public static VoxelProfileConfigV3 ToNativeProfileV3(VoxelProfile profile)
		{
			return new VoxelProfileConfigV3 {
				Version = 3,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV3>(),
				Base = ToNativeProfileV2(profile),
				VoxelPathTracing = new VoxelPathTracingConfig {
					Enabled = 0U,
					SamplesPerPixel = 1U,
					DiffuseBounces = 0U,
					ReflectionBounces = 0U,
					HistoryFrames = 1U,
					// V6 publishes the two independent gains. Frozen V3 receives
					// neutral values so its historical slots remain coherent.
					Intensity = 1.0f,
					TraceAtSnesResolution = 1U,
					Padding = 0
				}
			};
		}

		public static VoxelProfileConfigV4 ToNativeProfileV4(
			VoxelProfile profile
		)
		{
			VoxelVisualEffectsDefinition source =
				profile.Rendering.VisualEffects;
			return new VoxelProfileConfigV4 {
				Version = 4,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV4>(),
				Base = ToNativeProfileV3(profile),
				VisualEffects = new VoxelVisualEffectsConfig {
					EnvironmentEnabled = source.EnvironmentEnabled ? 1U : 0U,
					MicroBevelEnabled = source.MicroBevelEnabled ? 1U : 0U,
					SpecularAaEnabled = source.SpecularAaEnabled ? 1U : 0U,
					SoftShadowsEnabled = source.RayShadowsEnabled ? 1U : 0U,
					GtaoEnabled = source.GtaoEnabled ? 1U : 0U,
					BloomEnabled = source.BloomEnabled ? 1U : 0U,
					ColorGradingEnabled = source.ColorGradingEnabled ? 1U : 0U,
					ToneMapper = source.ToneMapper == "agx" ? 1U : 0U,
					SkyColorR = (Single)source.SkyColor[0],
					SkyColorG = (Single)source.SkyColor[1],
					SkyColorB = (Single)source.SkyColor[2],
					EnvironmentIntensity = (Single)source.EnvironmentIntensity,
					HorizonColorR = (Single)source.HorizonColor[0],
					HorizonColorG = (Single)source.HorizonColor[1],
					HorizonColorB = (Single)source.HorizonColor[2],
					SunDiskIntensity = (Single)source.SunDiskIntensity,
					GroundColorR = (Single)source.GroundColor[0],
					GroundColorG = (Single)source.GroundColor[1],
					GroundColorB = (Single)source.GroundColor[2],
					SunAngularRadius = (Single)(
						source.EnvironmentSunAngularRadiusDegrees * Math.PI / 180.0
					),
					MicroBevelWidth = (Single)source.MicroBevelWidthVoxels,
					MicroBevelStrength = (Single)source.MicroBevelStrength,
					SpecularAaStrength = (Single)source.SpecularAaStrength,
					ShadowAngularRadius = (Single)(
						source.RayShadowAngularRadiusDegrees * Math.PI / 180.0
					),
					GtaoRadius = (Single)source.GtaoRadiusVoxels,
					GtaoIntensity = (Single)source.GtaoIntensity,
					GtaoQuality = (UInt32)source.GtaoQuality,
					BloomThreshold = (Single)source.BloomThreshold,
					BloomSoftKnee = (Single)source.BloomSoftKnee,
					BloomIntensity = (Single)source.BloomIntensity,
					BloomRadius = (Single)source.BloomSpread,
					GradingExposure = 0.0f,
					GradingContrast = (Single)source.GradingContrast,
					GradingSaturation = (Single)source.GradingSaturation,
					GradingTemperature = (Single)source.GradingTemperature,
					ShadowTintR = (Single)source.ShadowTint[0],
					ShadowTintG = (Single)source.ShadowTint[1],
					ShadowTintB = (Single)source.ShadowTint[2],
					HighlightSaturation = (Single)source.HighlightSaturation,
					HighlightTintR = (Single)source.HighlightTint[0],
					HighlightTintG = (Single)source.HighlightTint[1],
					HighlightTintB = (Single)source.HighlightTint[2],
					ReflectionTint = (Single)source.ReflectionTint
				}
			};
		}

		public static VoxelProfileConfigV5 ToNativeProfileV5(
			VoxelProfile profile
		)
		{
			VoxelVisualEffectsDefinition visual =
				profile.Rendering.VisualEffects;
			return new VoxelProfileConfigV5 {
				Version = 5,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV5>(),
				Base = ToNativeProfileV4(profile),
				PathQuality = new VoxelPathQualityConfig {
					QualityMode = VoxelPathQualityMode.Manual,
					TargetGpuMilliseconds = 12.5f,
					MinimumQualityTier = VoxelPathQualityTier.Safe,
					MaximumQualityTier = VoxelPathQualityTier.Ultra,
					GtaoDirectStrength =
						(Single)visual.GtaoDirectOcclusionStrength,
					PathUpsampleSharpness =
						(Single)visual.PathUpsampleEdgeSharpness
				}
			};
		}

		public static VoxelProfileConfigV6 ToNativeProfileV6(
			VoxelProfile profile
		)
		{
			return new VoxelProfileConfigV6 {
				Version = 6,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV6>(),
				Base = ToNativeProfileV5(profile),
				PathLook = new VoxelPathLookConfig {
					TracedDiffuseIntensity = 0.0f,
					TracedReflectionIntensity = 0.0f,
					ContactShadowStrength =
						(Single)profile.Rendering.VisualEffects.ContactShadowStrength,
					ExposureCompensationEv =
						(Single)profile.Lighting.ExposureCompensationEv
				}
			};
		}

		public static VoxelProfileConfigV7 ToNativeProfileV7(
			VoxelProfile profile
		)
		{
			VoxelVisualEffectsDefinition visual =
				profile.Rendering.VisualEffects;
			return new VoxelProfileConfigV7 {
				Version = 7,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV7>(),
				Base = ToNativeProfileV6(profile),
				WorldAtmosphere = new VoxelWorldAtmosphereConfig {
					AtmosphericShadowEnabled = 0U,
					AtmosphericShadowStrength = 0.0f,
					AtmosphericShadowScaleVoxels = 128.0f,
					AtmosphericShadowSpeedVoxelsPerSecond = 0.0f,
					AtmosphericShadowDirectionX = 1.0f,
					AtmosphericShadowDirectionY = 0.0f,
					AtmosphericShadowCoverage = 0.0f,
					AtmosphericShadowSoftness = 1.0f,
					AtmosphericShadowSeed = 0U,
					EmissionFlickerEnabled =
						visual.EmissionFlickerEnabled ? 1U : 0U,
					EmissionFlickerStrength =
						(Single)visual.EmissionFlickerStrength,
					EmissionFlickerSpeedHz =
						(Single)visual.EmissionFlickerSpeedHz
				}
			};
		}

		public static VoxelProfileConfigV8 ToNativeProfileV8(
			VoxelProfile profile
		)
		{
			VoxelVisibilityOrderingDefinition visibility =
				profile.Rendering.VisibilityOrdering;
			return new VoxelProfileConfigV8 {
				Version = 8,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV8>(),
				Base = ToNativeProfileV7(profile),
				VisibilityOrdering = new VoxelVisibilityOrderingConfig {
					Mode = visibility.Mode switch {
						"cameraDepth" => VoxelVisibilityMode.CameraDepth,
						"hybrid" => VoxelVisibilityMode.Hybrid,
							"snesPriority" => VoxelVisibilityMode.SnesPriority,
							"sourceDepthHybrid" =>
								VoxelVisibilityMode.SourceDepthHybrid,
						_ => throw new ArgumentOutOfRangeException(
							nameof(visibility.Mode), visibility.Mode,
							"Unknown visibility-ordering mode."
						)
					},
					PriorityAdvantageVoxelsPerLevel = (Single)
						visibility.PriorityAdvantageVoxelsPerLevel
				}
			};
		}

		public static VoxelProfileConfigV9 ToNativeProfileV9(
			VoxelProfile profile
		)
		{
			VoxelLayerOffsetsDefinition offsets = profile.LayerOffsets;
			return new VoxelProfileConfigV9 {
				Version = 9,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV9>(),
				Base = ToNativeProfileV8(profile),
				LayerOffsets = new VoxelLayerOffsetsConfig {
					Bg1 = ToNativeLayerOffset(offsets.Bg1),
					Bg2 = ToNativeLayerOffset(offsets.Bg2),
					Bg3 = ToNativeLayerOffset(offsets.Bg3),
					Bg4 = ToNativeLayerOffset(offsets.Bg4),
					Obj = ToNativeLayerOffset(offsets.Obj)
				}
			};
		}

		public static VoxelProfileConfigV10 ToNativeProfileV10(
			VoxelProfile profile
		)
		{
			VoxelVisualEffectsDefinition visual =
				profile.Rendering.VisualEffects;
			return new VoxelProfileConfigV10 {
				Version = 10,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV10>(),
				Base = ToNativeProfileV9(profile),
				AdvancedLighting = new VoxelAdvancedLightingConfig {
					FresnelEnabled = visual.FresnelEnabled ? 1U : 0U,
					FresnelStrength = (Single)visual.FresnelStrength,
					FresnelPower = (Single)visual.FresnelPower,
					AerialPerspectiveEnabled =
						visual.AerialPerspectiveEnabled ? 1U : 0U,
					AerialPerspectiveStrength =
						(Single)visual.AerialPerspectiveStrength,
					AerialPerspectiveStartDepthRatio =
						(Single)visual.AerialPerspectiveStartDepthRatio,
					AerialPerspectiveEndDepthRatio =
						(Single)visual.AerialPerspectiveEndDepthRatio
				}
			};
		}

		public static VoxelProfileConfigV11 ToNativeProfileV11(
			VoxelProfile profile
		)
		{
			return new VoxelProfileConfigV11 {
				Version = 11,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV11>(),
				Base = ToNativeProfileV10(profile),
				RuntimeMode = profile.RuntimeMode == "development"
					? VoxelProfileRuntimeMode.Development
					: VoxelProfileRuntimeMode.Production
			};
		}

		public static VoxelProfileConfigV12 ToNativeProfileV12(
			VoxelProfile profile
		)
		{
			return new VoxelProfileConfigV12 {
				Version = 12,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV12>(),
				Base = ToNativeProfileV11(profile),
				Supersampling = new VoxelSupersamplingConfig {
					InternalResolutionScale =
						(UInt32)profile.Rendering.InternalResolutionScale,
					Filter = profile.Rendering.DownsampleFilter == "nearest"
						? VoxelDownsampleFilter.Nearest
						: VoxelDownsampleFilter.Box
				}
			};
		}

		public static VoxelProfileConfigV13 ToNativeProfileV13(
			VoxelProfile profile
		)
		{
			VoxelVisualEffectsDefinition visual =
				profile.Rendering.VisualEffects;
			return new VoxelProfileConfigV13 {
				Version = 13,
				StructSize = (UInt32)Marshal.SizeOf<VoxelProfileConfigV13>(),
				Base = ToNativeProfileV12(profile),
				VolumetricLighting = new VoxelVolumetricLightingConfig {
					Enabled = visual.VolumetricLightingEnabled ? 1U : 0U,
					ScatteringStrength =
						(Single)visual.VolumetricScatteringStrength,
					Density = (Single)visual.VolumetricDensity,
					Anisotropy = (Single)visual.VolumetricAnisotropy,
					MaxDistanceVoxels =
						(Single)visual.VolumetricMaxDistanceVoxels,
					NoiseStrength = (Single)visual.VolumetricNoiseStrength,
					NoiseScaleVoxels =
						(Single)visual.VolumetricNoiseScaleVoxels,
					NoiseSpeedVoxelsPerSecond =
						(Single)visual.VolumetricNoiseSpeedVoxelsPerSecond
				}
			};
		}

		private static VoxelLayerOffsetConfig ToNativeLayerOffset(
			double[] value
		)
		{
			return new VoxelLayerOffsetConfig {
				X = (Single)value[0],
				Y = (Single)value[1],
				Z = (Single)value[2]
			};
		}

		public static VoxelLightingConfig ToNative(VoxelLightingDefinition lighting)
		{
			return new VoxelLightingConfig() {
				DirectionX = (Single)lighting.Direction[0],
				DirectionY = (Single)lighting.Direction[1],
				DirectionZ = (Single)lighting.Direction[2],
				DirectionalIntensity = (Single)lighting.DirectionalIntensity,
				DirectionalColorR = (Single)lighting.DirectionalColor[0],
				DirectionalColorG = (Single)lighting.DirectionalColor[1],
				DirectionalColorB = (Single)lighting.DirectionalColor[2],
				AmbientIntensity = (Single)lighting.AmbientIntensity,
				AmbientColorR = (Single)lighting.AmbientColor[0],
				AmbientColorG = (Single)lighting.AmbientColor[1],
				AmbientColorB = (Single)lighting.AmbientColor[2],
				EmissionIntensity = (Single)lighting.EmissionIntensity,
				CameraLightColorR = (Single)lighting.CameraLightColor[0],
				CameraLightColorG = (Single)lighting.CameraLightColor[1],
				CameraLightColorB = (Single)lighting.CameraLightColor[2],
				CameraLightIntensity = (Single)lighting.CameraLightIntensity,
				CameraLightRange = (Single)lighting.CameraLightRange,
				// V6 applies exposure once in EV. Frozen V2 lighting remains neutral.
				Exposure = 1.0f,
				GiIntensity = (Single)lighting.GiIntensity,
				GiEnabled = lighting.GiIntensity > 0.0 ? 1U : 0U,
				TransmissionIntensity = (Single)lighting.TransmissionStrength
			};
		}

		private static UInt64 ParseObjHash(string hash)
		{
			return UInt64.Parse(hash.AsSpan(ObjPrefix.Length), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
		}

		private static UInt64 ParseBgTileHash(string hash)
		{
			return UInt64.Parse(hash.AsSpan(BgTilePrefix.Length), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
		}
	}
}
