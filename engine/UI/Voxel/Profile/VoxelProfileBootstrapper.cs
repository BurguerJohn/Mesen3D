using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Mesen.Voxel
{
	// Creates a minimal authoring profile for a loaded SNES ROM. Loading,
	// validation and migration remain independent so bootstrap cannot silently
	// repair or overwrite an existing malformed profile.
	public static class VoxelProfileBootstrapper
	{
		public static string EnsureRomProfile(
			string profilesRoot,
			VoxelRomIdentity identity,
			out string profilePath,
			out bool created
		)
		{
			profilePath = "";
			created = false;
			if(identity == null || !IsHex(identity.Sha1, 40) ||
				!IsHex(identity.Sha256, 64) || identity.Size <= 0) {
				return "Unable to create bootstrap voxel profile: the loaded " +
					"SNES ROM identity is incomplete.";
			}

			string normalizedSha1 = identity.Sha1.ToLowerInvariant();
			string normalizedSha256 = identity.Sha256.ToLowerInvariant();
			string profileDirectory = Path.Combine(
				Path.GetFullPath(profilesRoot),
				normalizedSha256
			);
			profilePath = Path.Combine(profileDirectory, "profile.json");
			if(File.Exists(profilePath)) {
				return "";
			}

			string title = string.IsNullOrWhiteSpace(identity.Title)
				? $"SNES {normalizedSha1[..12]}"
				: identity.Title.Trim();
			string temporaryPath = profilePath + ".tmp-" +
				Guid.NewGuid().ToString("N");
			try {
				Directory.CreateDirectory(profileDirectory);
				VoxelProfile profile = new VoxelProfile() {
					SchemaVersion = VoxelProfileLoader.CurrentSchemaVersion,
					Rom = new VoxelRomIdentity() {
						Title = title,
						Sha256 = normalizedSha256,
						Sha1 = normalizedSha1,
						Size = identity.Size,
						// Hashes and size describe the header-free PRG image exposed
						// by the loaded SNES core, including archive/patch handling.
						CopierHeaderBytes = 0,
						SourceArchiveEntry = identity.SourceArchiveEntry ?? ""
					},
					Scope = new VoxelProfileScope() {
						HardwareObj = true,
						BackgroundTileGroups = true,
						UnmatchedBehavior = "original2d"
					},
					Defaults = new VoxelBumpMapConfig() {
						MinDepth = 0.25,
						MaxDepth = 1.0,
						DepthAnchor = "back",
						Offset = new[] { 0.0, 0.0, 0.0 }
					},
					TileDefaults = new VoxelTileDefaults(),
					Camera = new VoxelCameraDefinition(),
					Scenes = new List<VoxelSceneDefinition>(),
					Rules = new List<VoxelRule>()
				};
				using(FileStream output = new FileStream(
					temporaryPath,
					FileMode.CreateNew,
					FileAccess.Write,
					FileShare.None
				)) {
					JsonSerializer.Serialize(
						output,
						profile,
						VoxelJsonSerializerContext.Default.VoxelProfile
					);
					output.Flush(true);
				}
				File.Move(temporaryPath, profilePath, false);
				created = true;
				return "";
			} catch(IOException) when(File.Exists(profilePath)) {
				return "";
			} catch(Exception ex) {
				return $"Unable to create bootstrap voxel profile " +
					$"'{profilePath}': {ex.Message}";
			} finally {
				try {
					if(File.Exists(temporaryPath)) {
						File.Delete(temporaryPath);
					}
				} catch {
					// A failed best-effort cleanup must not hide the creation error.
				}
			}
		}

		private static bool IsHex(string value, int length)
		{
			return value != null && value.Length == length &&
				value.All(Uri.IsHexDigit);
		}
	}
}
