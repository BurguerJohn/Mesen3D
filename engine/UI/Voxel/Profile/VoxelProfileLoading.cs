using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Mesen.Voxel
{
	public static partial class VoxelProfileLoader
	{
		public const int CurrentSchemaVersion = 29;

		public static string GetDefaultProfilesRoot()
		{
			return GetProfilesRoot(AppContext.BaseDirectory);
		}

		public static string GetProfilesRoot(string executableDirectory)
		{
			return Path.Combine(
				Path.GetFullPath(executableDirectory),
				"VoxelInspectorRuntime",
				"VoxelProfiles"
			);
		}

		public static VoxelProfileLoadResult LoadForRomSha1(
			string profilesRoot,
			string romSha1
		)
		{
			if(string.IsNullOrWhiteSpace(romSha1)) {
				return Error("The running ROM did not provide a SHA-1 hash.");
			}
			if(!Directory.Exists(profilesRoot)) {
				return Error($"Profile directory not found: {profilesRoot}");
			}

			List<(VoxelProfile Profile, string Path)> matches = new();
			List<string> errors = new();
			foreach(string profilePath in Directory.EnumerateFiles(
				profilesRoot,
				"profile.json",
				SearchOption.AllDirectories
			)) {
				try {
					string json = NormalizeBlockOnlyProfileJson(
						File.ReadAllText(profilePath)
					);
					VoxelProfile? profile = JsonSerializer.Deserialize(
						json,
						VoxelJsonSerializerContext.Default.VoxelProfile
					);
					if(profile == null) {
						errors.Add($"{profilePath}: empty profile");
						continue;
					}

					string migrationError = MigrateProfile(
						profile,
						json,
						profilePath
					);
					if(migrationError.Length > 0) {
						errors.Add(migrationError);
						continue;
					}

					string validationError = Validate(profile, profilePath);
					if(validationError.Length > 0) {
						errors.Add(validationError);
						continue;
					}

					if(!string.Equals(
						profile.Rom.Sha1,
						romSha1,
						StringComparison.OrdinalIgnoreCase
					)) {
						continue;
					}

				VoxelElementProfileOverlayResult overlay =
						VoxelElementProfileOverlay.Apply(profile, profilePath);
					if(!overlay.Success) {
						errors.Add(overlay.Error);
						continue;
					}

					validationError = Validate(profile, profilePath);
					if(validationError.Length > 0) {
						errors.Add(validationError);
						continue;
					}

					string bumpMapError = VoxelBumpMapLoader.ValidateProfile(
						profile,
						profilePath
					);
					if(bumpMapError.Length > 0) {
						errors.Add(bumpMapError);
						continue;
					}

					string materialMapError =
							VoxelMaterialMapLoader.ValidateProfile(profile, profilePath);
					if(materialMapError.Length > 0) {
						errors.Add(materialMapError);
						continue;
					}

					matches.Add((profile, profilePath));
				} catch(Exception ex) {
					errors.Add($"{profilePath}: {ex.Message}");
				}
			}

			if(matches.Count == 1) {
				return new VoxelProfileLoadResult {
					Profile = matches[0].Profile,
					ProfilePath = matches[0].Path
				};
			}
			if(matches.Count > 1) {
				return Error(
					$"Ambiguous ROM profile: {matches.Count} profiles use SHA-1 {romSha1}."
				);
			}
			if(errors.Count > 0) {
				return Error(
					"No valid profile matched this ROM. " +
					string.Join(" | ", errors)
				);
			}
			return Error($"No voxel profile matched ROM SHA-1 {romSha1}.");
		}

		private static string NormalizeBlockOnlyProfileJson(string json)
		{
			JsonNode? parsed = JsonNode.Parse(json);
			if(parsed is not JsonObject root ||
				root["schemaVersion"]?.GetValue<int>() != 24) {
				return json;
			}

			// Schema 24 introduced an experimental analytic rounded surface.
			// The active engine is block-only again, so translate that profile to
			// the current schema contract without modifying the user's file.
			root["schemaVersion"] = CurrentSchemaVersion;
			root["runtimeMode"] = "production";
			if(root["tileDefaults"] is JsonObject tileDefaults) {
				tileDefaults["curvedVoxels"] = false;
				tileDefaults["softEdges"] = false;
			}
			if(root["rendering"] is JsonObject rendering) {
				rendering.Remove("voxelSurface");
			}
			return root.ToJsonString(new JsonSerializerOptions {
				WriteIndented = true
			});
		}

		private static VoxelProfileLoadResult Error(string message)
		{
			return new VoxelProfileLoadResult { Error = message };
		}
	}
}
