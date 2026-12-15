using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace Mesen.Voxel
{
	// Runtime matching is deliberately separate from profile parsing. It consumes
	// only an already validated immutable-by-convention profile snapshot.
	public sealed class VoxelProfileMatcher
	{
		private readonly VoxelProfile _profile;

		public VoxelProfileMatcher(VoxelProfile profile)
		{
			_profile = profile;
		}

		public IReadOnlyList<VoxelRule> Match(VoxelObjObservation observation)
		{
			return _profile.Rules
				.Where(rule => Matches(rule.Match, observation))
				.ToArray();
		}

		private static bool Matches(
			VoxelRuleSelector selector,
			VoxelObjObservation observation
		)
		{
			return string.Equals(
				selector.IndexedPixelHash,
				observation.Signature,
				StringComparison.OrdinalIgnoreCase
			) && (!selector.Width.HasValue ||
				selector.Width == observation.Width) &&
				(!selector.Height.HasValue ||
					selector.Height == observation.Height) &&
				(!selector.OamIndex.HasValue ||
					selector.OamIndex == observation.OamIndex) &&
				(!selector.Palette.HasValue ||
					selector.Palette == observation.Palette) &&
				(!selector.Priority.HasValue ||
					selector.Priority == observation.Priority);
		}
	}

	public static class VoxelRuleTemplate
	{
		public static string Create(VoxelObjObservation observation)
		{
			StringBuilder json = new StringBuilder();
			json.AppendLine("{");
			json.AppendLine("  \"id\": \"chrono.obj.todo\",");
			json.AppendLine("  \"match\": {");
			json.AppendLine(
				$"    \"indexedPixelHash\": \"{observation.Signature}\","
			);
			json.AppendLine($"    \"width\": {observation.Width},");
			json.AppendLine($"    \"height\": {observation.Height},");
			json.AppendLine($"    \"oamIndex\": {observation.OamIndex},");
			json.AppendLine($"    \"palette\": {observation.Palette},");
			json.AppendLine($"    \"priority\": {observation.Priority}");
			json.AppendLine("  },");
			json.AppendLine("  \"voxel\": {");
			json.AppendLine("    \"bumpmap\": \"bumpmaps/TODO.png\",");
			json.AppendLine("    \"minDepth\": 0.25,");
			json.AppendLine("    \"maxDepth\": 1.0,");
			json.AppendLine("    \"depthAnchor\": \"back\"");
			json.AppendLine("  },");
			json.AppendLine("  \"offset\": [0.0, 0.0, 0.0]");
			json.Append("}");
			return json.ToString();
		}
	}
}
