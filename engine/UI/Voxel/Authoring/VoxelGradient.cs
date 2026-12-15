using System;
using System.Collections.Generic;

namespace Mesen.Voxel
{
	public enum VoxelGradientDirection
	{
		LeftToRight,
		RightToLeft,
		TopToBottom,
		BottomToTop,
		TopLeftToBottomRight,
		BottomRightToTopLeft,
		TopRightToBottomLeft,
		BottomLeftToTopRight
	}

	public static class VoxelGradient
	{
		private static readonly (
			int X,
			int Y
		)[] _cardinalNeighbors = {
			(-1, 0),
			(1, 0),
			(0, -1),
			(0, 1)
		};
		private static readonly (
			int X,
			int Y,
			double Cost
		)[] _distanceNeighbors = {
			(-1, 0, 1.0),
			(1, 0, 1.0),
			(0, -1, 1.0),
			(0, 1, 1.0),
			(-1, -1, 1.4142135623730951),
			(1, -1, 1.4142135623730951),
			(-1, 1, 1.4142135623730951),
			(1, 1, 1.4142135623730951)
		};

		public static byte Sample(
			int x,
			int y,
			int width,
			int height,
			int startGray,
			int endGray,
			VoxelGradientDirection direction,
			bool ovalFalloff = false
		)
		{
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(
					nameof(width),
					"Gradient dimensions must be positive."
				);
			}
			x = Math.Clamp(x, 0, width - 1);
			y = Math.Clamp(y, 0, height - 1);
			(int dx, int dy) = direction switch {
				VoxelGradientDirection.LeftToRight =>
					(1, 0),
				VoxelGradientDirection.RightToLeft =>
					(-1, 0),
				VoxelGradientDirection.TopToBottom =>
					(0, 1),
				VoxelGradientDirection.BottomToTop =>
					(0, -1),
				VoxelGradientDirection.TopLeftToBottomRight =>
					(1, 1),
				VoxelGradientDirection.BottomRightToTopLeft =>
					(-1, -1),
				VoxelGradientDirection.TopRightToBottomLeft =>
					(-1, 1),
				VoxelGradientDirection.BottomLeftToTopRight =>
					(1, -1),
				_ => (1, 0)
			};
			int xDistance = width - 1;
			int yDistance = height - 1;
			int minimumProjection =
				Math.Min(0, dx * xDistance) +
				Math.Min(0, dy * yDistance);
			int maximumProjection =
				Math.Max(0, dx * xDistance) +
				Math.Max(0, dy * yDistance);
			int projection = dx * x + dy * y;
			double amount =
				maximumProjection == minimumProjection
					? 0.0
					: (double)(
						projection - minimumProjection
					) / (
						maximumProjection -
						minimumProjection
					);
			double value =
				Math.Clamp(startGray, 0, 255) +
				(
					Math.Clamp(endGray, 0, 255) -
					Math.Clamp(startGray, 0, 255)
				) * amount;
			if(ovalFalloff) {
				// Work in normalized selection coordinates so a diagonal axis
				// always joins the corresponding corners, even in a non-square
				// selection. The central longitudinal axis retains 100% of the
				// original gradient from start to end. Only the perpendicular
				// distance contributes the elliptical edge falloff.
				double normalizedX =
					width == 1
						? 0.0
						: x * 2.0 / (width - 1) - 1.0;
				double normalizedY =
					height == 1
						? 0.0
						: y * 2.0 / (height - 1) - 1.0;
				double maximumPerpendicular =
					Math.Abs(dx) + Math.Abs(dy);
				double perpendicularDistance = Math.Abs(
					-dy * normalizedX +
					dx * normalizedY
				) / maximumPerpendicular;
				double ovalStrength = Math.Sqrt(
					Math.Max(
						0.0,
						1.0 -
							perpendicularDistance *
							perpendicularDistance
					)
				);
				value *= ovalStrength;
			}
			return (byte)Math.Clamp(
				(int)Math.Round(
					value,
					MidpointRounding.AwayFromZero
				),
				0,
				255
			);
		}

		public static byte[] BuildEdgeToCenter(
			IReadOnlyList<bool> occupied,
			int width,
			int height,
			int edgeGray,
			int centerGray
		)
		{
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(
					nameof(width),
					"Gradient dimensions must be positive."
				);
			}
			int pixelCount = checked(width * height);
			if(occupied.Count != pixelCount) {
				throw new ArgumentException(
					"The occupied mask dimensions do not match the gradient.",
					nameof(occupied)
				);
			}

			int[] components = new int[pixelCount];
			Array.Fill(components, -1);
			Queue<int> pending = new();
			int componentCount = 0;
			for(int start = 0; start < pixelCount; start++) {
				if(!occupied[start] ||
					components[start] >= 0) {
					continue;
				}
				components[start] = componentCount;
				pending.Enqueue(start);
				while(pending.TryDequeue(out int index)) {
					int x = index % width;
					int y = index / width;
					foreach((
						int X,
						int Y
					) neighbor in _cardinalNeighbors) {
						int neighborX = x + neighbor.X;
						int neighborY = y + neighbor.Y;
						if(neighborX < 0 ||
							neighborY < 0 ||
							neighborX >= width ||
							neighborY >= height) {
							continue;
						}
						int neighborIndex =
							neighborY * width +
							neighborX;
						if(occupied[neighborIndex] &&
							components[neighborIndex] <
								0) {
							components[neighborIndex] =
								componentCount;
							pending.Enqueue(
								neighborIndex
							);
						}
					}
				}
				componentCount++;
			}

			double[] distances = new double[pixelCount];
			Array.Fill(
				distances,
				double.PositiveInfinity
			);
			PriorityQueue<int, double> distanceQueue =
				new();
			for(int index = 0;
				index < pixelCount;
				index++) {
				if(!occupied[index] ||
					!IsBoundaryPixel(
						occupied,
						index % width,
						index / width,
						width,
						height
					)) {
					continue;
				}
				distances[index] = 0.0;
				distanceQueue.Enqueue(index, 0.0);
			}
			while(distanceQueue.TryDequeue(
				out int index,
				out double queuedDistance
			)) {
				if(queuedDistance >
					distances[index]) {
					continue;
				}
				int x = index % width;
				int y = index / width;
				foreach((
					int X,
					int Y,
					double Cost
				) neighbor in _distanceNeighbors) {
					int neighborX = x + neighbor.X;
					int neighborY = y + neighbor.Y;
					if(neighborX < 0 ||
						neighborY < 0 ||
						neighborX >= width ||
						neighborY >= height) {
						continue;
					}
					int neighborIndex =
						neighborY * width +
						neighborX;
					if(!occupied[neighborIndex] ||
						components[neighborIndex] !=
							components[index]) {
						continue;
					}
					double distance =
						queuedDistance +
						neighbor.Cost;
					if(distance >=
						distances[neighborIndex]) {
						continue;
					}
					distances[neighborIndex] =
						distance;
					distanceQueue.Enqueue(
						neighborIndex,
						distance
					);
				}
			}

			double[] maximumDistances =
				new double[componentCount];
			for(int index = 0;
				index < pixelCount;
				index++) {
				if(components[index] >= 0) {
					maximumDistances[
						components[index]
					] = Math.Max(
						maximumDistances[
							components[index]
						],
						distances[index]
					);
				}
			}

			byte[] result = new byte[pixelCount];
			double edge =
				Math.Clamp(edgeGray, 0, 255);
			double center =
				Math.Clamp(centerGray, 0, 255);
			for(int index = 0;
				index < pixelCount;
				index++) {
				int component = components[index];
				if(component < 0) {
					continue;
				}
				double maximumDistance =
					maximumDistances[component];
				double amount =
					maximumDistance <= 0.0
						? 0.0
						: distances[index] /
							maximumDistance;
				// Ease Out Quad rounds the contour-to-center profile into an
				// oval: it gains height quickly after the edge, then approaches
				// the deepest center smoothly without changing either endpoint.
				amount =
					1.0 -
					(1.0 - amount) *
						(1.0 - amount);
				result[index] = (byte)Math.Clamp(
					(int)Math.Round(
						edge +
							(center - edge) *
								amount,
						MidpointRounding.
							AwayFromZero
					),
					0,
					255
				);
			}
			return result;
		}

		public static byte[] BuildDefaultBump(
			IReadOnlyList<bool> occupied,
			int width,
			int height
		)
		{
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(
					nameof(width),
					"Default bump dimensions must be positive."
				);
			}
			int pixelCount = checked(width * height);
			if(occupied.Count != pixelCount) {
				throw new ArgumentException(
					"The occupied mask dimensions do not match the default bump.",
					nameof(occupied)
				);
			}
			return VoxelProceduralGenerator.Generate(
				new VoxelProceduralRequest {
					Width = width,
					Height = height,
					Mask = occupied,
					BaseValues = new byte[pixelCount],
					Preset = VoxelProceduralPreset.AdaptiveRelief,
					Scope = VoxelProceduralScope.EachIsland,
					Curve = VoxelProceduralCurve.Smootherstep,
					BlendMode = VoxelProceduralBlendMode.Replace,
					Low = VoxelProceduralGenerator.
						RecommendedReliefEdgeGray,
					High = VoxelProceduralGenerator.
						RecommendedReliefCenterGray,
					Strength = 1.0,
					FeatherPixels = 0.0
				}
			).Values;
		}

		public static byte[] BuildDefaultBackgroundBump(
			int width,
			int height
		)
		{
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(
					nameof(width),
					"Default background bump dimensions must be positive."
				);
			}
			byte[] result = new byte[checked(width * height)];
			Array.Fill(result, Byte.MaxValue);
			return result;
		}

		public static byte[] BuildQuadtreeBump(
			IReadOnlyList<bool> occupied,
			int width,
			int height
		)
		{
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(
					nameof(width),
					"Quadtree dimensions must be positive."
				);
			}
			int pixelCount = checked(width * height);
			if(occupied.Count != pixelCount) {
				throw new ArgumentException(
					"The occupied mask dimensions do not match the quadtree.",
					nameof(occupied)
				);
			}

			int minimumX = width;
			int minimumY = height;
			int maximumX = -1;
			int maximumY = -1;
			int prefixStride = checked(width + 1);
			int[] occupiedPrefix = new int[
				checked(prefixStride * (height + 1))
			];
			for(int y = 0; y < height; y++) {
				int rowOccupied = 0;
				for(int x = 0; x < width; x++) {
					if(occupied[y * width + x]) {
						rowOccupied++;
						minimumX = Math.Min(minimumX, x);
						minimumY = Math.Min(minimumY, y);
						maximumX = Math.Max(maximumX, x);
						maximumY = Math.Max(maximumY, y);
					}
					occupiedPrefix[
						(y + 1) * prefixStride + x + 1
					] = occupiedPrefix[
						y * prefixStride + x + 1
					] + rowOccupied;
				}
			}
			byte[] result = new byte[pixelCount];
			if(maximumX < minimumX || maximumY < minimumY) {
				return result;
			}

			int rootSize = 1;
			int occupiedWidth = maximumX - minimumX + 1;
			int occupiedHeight = maximumY - minimumY + 1;
			while(rootSize < Math.Max(
				occupiedWidth,
				occupiedHeight
			)) {
				rootSize = checked(rootSize * 2);
			}

			int[] leafSizes = new int[pixelCount];
			int maximumLeafSize = 0;
			int CountOccupied(int x, int y, int size)
			{
				int left = Math.Clamp(x, 0, width);
				int top = Math.Clamp(y, 0, height);
				int right = Math.Clamp(x + size, 0, width);
				int bottom = Math.Clamp(y + size, 0, height);
				if(right <= left || bottom <= top) {
					return 0;
				}
				return occupiedPrefix[
					bottom * prefixStride + right
				] - occupiedPrefix[
					top * prefixStride + right
				] - occupiedPrefix[
					bottom * prefixStride + left
				] + occupiedPrefix[
					top * prefixStride + left
				];
			}

			void StoreLeaf(int x, int y, int size)
			{
				maximumLeafSize = Math.Max(
					maximumLeafSize,
					size
				);
				for(int leafY = y; leafY < y + size; leafY++) {
					for(int leafX = x; leafX < x + size; leafX++) {
						leafSizes[leafY * width + leafX] = size;
					}
				}
			}

			void Decompose(int x, int y, int size)
			{
				int occupiedCount = CountOccupied(x, y, size);
				if(occupiedCount == 0) {
					return;
				}
				if(x >= 0 && y >= 0 &&
					x + size <= width &&
					y + size <= height &&
					occupiedCount == checked(size * size)) {
					StoreLeaf(x, y, size);
					return;
				}
				if(size == 1) {
					// A size-one node with one occupied pixel is necessarily
					// inside the source mask.
					StoreLeaf(x, y, 1);
					return;
				}
				int half = size / 2;
				Decompose(x, y, half);
				Decompose(x + half, y, half);
				Decompose(x, y + half, half);
				Decompose(x + half, y + half, half);
			}

			Decompose(minimumX, minimumY, rootSize);
			for(int index = 0; index < pixelCount; index++) {
				int leafSize = leafSizes[index];
				if(leafSize == 0) {
					continue;
				}
				int currentSize = maximumLeafSize;
				int gray = Byte.MaxValue;
				while(currentSize > leafSize) {
					currentSize /= 2;
					gray = (gray + 1) / 2;
				}
				result[index] = (byte)gray;
			}
			return result;
		}

		private static bool IsBoundaryPixel(
			IReadOnlyList<bool> occupied,
			int x,
			int y,
			int width,
			int height
		)
		{
			foreach((
				int X,
				int Y,
				double Cost
			) neighbor in _distanceNeighbors) {
				int neighborX = x + neighbor.X;
				int neighborY = y + neighbor.Y;
				if(neighborX < 0 ||
					neighborY < 0 ||
					neighborX >= width ||
					neighborY >= height ||
					!occupied[
						neighborY * width +
						neighborX
					]) {
					return true;
				}
			}
			return false;
		}
	}
}
