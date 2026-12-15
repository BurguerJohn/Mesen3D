using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;

namespace Mesen.Voxel
{
	public readonly record struct VoxelModelLibraryEntry(
		string FullPath,
		bool Reused
	);

	// Profile-local, content-addressed GLB storage. Element manifests keep only
	// the relative asset reference plus their per-8x8 slice/transform data.
	public static class VoxelModelLibrary
	{
		public static VoxelModelLibraryEntry StoreOrReuse(
			string profileDirectory,
			string sourcePath,
			string expectedSha256
		)
		{
			if(expectedSha256.Length != 64 || !expectedSha256.All(character =>
				character is >= '0' and <= '9' or >= 'a' and <= 'f' or >= 'A' and <= 'F')) {
				throw new InvalidDataException("A model-library entry requires a complete SHA-256 hash.");
			}
			string normalizedHash = expectedSha256.ToLowerInvariant();
			string modelsDirectory = Path.Combine(
				Path.GetFullPath(profileDirectory),
				"models"
			);
			Directory.CreateDirectory(modelsDirectory);
			string canonicalPath = Path.Combine(modelsDirectory, $"{normalizedHash}.glb");

			if(File.Exists(canonicalPath)) {
				ValidateHash(canonicalPath, normalizedHash);
				return new VoxelModelLibraryEntry(canonicalPath, true);
			}

			// Reuse legacy human-named entries too. This avoids creating a second
			// copy when a profile imported the same GLB before content-addressed
			// filenames were introduced.
			foreach(string existingPath in Directory
				.EnumerateFiles(modelsDirectory, "*.glb", SearchOption.TopDirectoryOnly)
				.OrderBy(path => path, StringComparer.OrdinalIgnoreCase)) {
				if(string.Equals(
					ComputeSha256(existingPath),
					normalizedHash,
					StringComparison.OrdinalIgnoreCase
				)) {
					return new VoxelModelLibraryEntry(existingPath, true);
				}
			}

			if(!File.Exists(sourcePath)) {
				throw new FileNotFoundException("The imported GLB no longer exists.", sourcePath);
			}
			ValidateHash(sourcePath, normalizedHash);
			File.Copy(sourcePath, canonicalPath, false);
			return new VoxelModelLibraryEntry(canonicalPath, false);
		}

		public static string ComputeSha256(string path)
		{
			using FileStream stream = File.OpenRead(path);
			return Convert.ToHexString(SHA256.HashData(stream)).ToLowerInvariant();
		}

		private static void ValidateHash(string path, string expectedSha256)
		{
			if(!string.Equals(
				ComputeSha256(path),
				expectedSha256,
				StringComparison.OrdinalIgnoreCase
			)) {
				throw new InvalidDataException(
					$"Model-library file has unexpected contents: {path}"
				);
			}
		}
	}
}
