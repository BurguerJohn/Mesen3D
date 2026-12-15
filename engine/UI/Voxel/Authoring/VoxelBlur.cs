using System;
using System.Collections.Generic;

namespace Mesen.Voxel
{
	public static class VoxelBlur
	{
		public static byte[] Apply(
			IReadOnlyList<byte> values,
			IReadOnlyList<bool> selected,
			int width,
			int height,
			int radius
		)
		{
			if(width <= 0) {
				throw new ArgumentOutOfRangeException(
					nameof(width)
				);
			}
			if(height <= 0) {
				throw new ArgumentOutOfRangeException(
					nameof(height)
				);
			}
			if(radius < 0) {
				throw new ArgumentOutOfRangeException(
					nameof(radius)
				);
			}
			int pixelCount = checked(width * height);
			if(values.Count != pixelCount) {
				throw new ArgumentException(
					"The value count must match width * height.",
					nameof(values)
				);
			}
			if(selected.Count != pixelCount) {
				throw new ArgumentException(
					"The selection count must match width * height.",
					nameof(selected)
				);
			}

			byte[] result = new byte[pixelCount];
			for(int index = 0; index < pixelCount; index++) {
				result[index] = values[index];
			}
			if(radius == 0 || pixelCount == 0) {
				return result;
			}

			double[] kernel = BuildGaussianKernel(radius);
			int[] components = BuildComponents(
				selected,
				width,
				height
			);
			double[] horizontal = new double[pixelCount];
			for(int y = 0; y < height; y++) {
				for(int x = 0; x < width; x++) {
					int index = y * width + x;
					if(!selected[index]) {
						horizontal[index] = values[index];
						continue;
					}
					double sum = 0.0;
					double weight = 0.0;
					for(int offset = -radius;
						offset <= radius;
						offset++) {
						int sampleX = x + offset;
						if(sampleX < 0 || sampleX >= width) {
							continue;
						}
						int sampleIndex =
							y * width + sampleX;
						if(!selected[sampleIndex] ||
							components[sampleIndex] != components[index]) {
							continue;
						}
						double sampleWeight =
							kernel[offset + radius];
						sum += values[sampleIndex] *
							sampleWeight;
						weight += sampleWeight;
					}
					horizontal[index] =
						weight > 0.0
							? sum / weight
							: values[index];
				}
			}

			for(int y = 0; y < height; y++) {
				for(int x = 0; x < width; x++) {
					int index = y * width + x;
					if(!selected[index]) {
						continue;
					}
					double sum = 0.0;
					double weight = 0.0;
					for(int offset = -radius;
						offset <= radius;
						offset++) {
						int sampleY = y + offset;
						if(sampleY < 0 || sampleY >= height) {
							continue;
						}
						int sampleIndex =
							sampleY * width + x;
						if(!selected[sampleIndex] ||
							components[sampleIndex] != components[index]) {
							continue;
						}
						double sampleWeight =
							kernel[offset + radius];
						sum += horizontal[sampleIndex] *
							sampleWeight;
						weight += sampleWeight;
					}
					result[index] = (byte)Math.Clamp(
						(int)Math.Round(
							weight > 0.0
								? sum / weight
								: values[index],
							MidpointRounding.AwayFromZero
						),
						0,
						255
					);
				}
			}
			return result;
		}

		private static int[] BuildComponents(
			IReadOnlyList<bool> selected,
			int width,
			int height
		)
		{
			int[] components = new int[selected.Count];
			Array.Fill(components, -1);
			Queue<int> pending = new();
			(int X, int Y)[] neighbors = {
				(-1, 0), (1, 0), (0, -1), (0, 1)
			};
			int component = 0;
			for(int start = 0; start < selected.Count; start++) {
				if(!selected[start] || components[start] >= 0) {
					continue;
				}
				components[start] = component;
				pending.Enqueue(start);
				while(pending.TryDequeue(out int index)) {
					int x = index % width;
					int y = index / width;
					foreach((int X, int Y) offset in neighbors) {
						int neighborX = x + offset.X;
						int neighborY = y + offset.Y;
						if(neighborX < 0 || neighborY < 0 ||
							neighborX >= width || neighborY >= height) {
							continue;
						}
						int neighbor = neighborY * width + neighborX;
						if(selected[neighbor] && components[neighbor] < 0) {
							components[neighbor] = component;
							pending.Enqueue(neighbor);
						}
					}
				}
				component++;
			}
			return components;
		}

		private static double[] BuildGaussianKernel(
			int radius
		)
		{
			double sigma = Math.Max(0.6, radius * 0.65);
			double denominator = 2.0 * sigma * sigma;
			double[] kernel = new double[radius * 2 + 1];
			for(int offset = -radius;
				offset <= radius;
				offset++) {
				kernel[offset + radius] = Math.Exp(
					-(offset * offset) / denominator
				);
			}
			return kernel;
		}
	}
}
