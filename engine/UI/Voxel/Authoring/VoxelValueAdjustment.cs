using System;

namespace Mesen.Voxel
{
	public static class VoxelValueAdjustment
	{
		public static byte Apply(
			byte value,
			double mean,
			int offset,
			double dispersion
		)
		{
			if(!Double.IsFinite(mean)) {
				throw new ArgumentOutOfRangeException(
					nameof(mean)
				);
			}
			if(!Double.IsFinite(dispersion) ||
				dispersion < 0) {
				throw new ArgumentOutOfRangeException(
					nameof(dispersion)
				);
			}
			double adjusted =
				mean +
				(value - mean) * dispersion +
				offset;
			return (byte)Math.Clamp(
				(int)Math.Round(
					adjusted,
					MidpointRounding.AwayFromZero
				),
				0,
				255
			);
		}
	}
}
