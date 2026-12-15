using Avalonia;
using System;
using System.Collections.Generic;

namespace Mesen.Voxel
{
	public static class VoxelAreaMaskOperations
	{
		private static readonly (int X, int Y)[] _cardinal = {
			(-1, 0), (1, 0), (0, -1), (0, 1)
		};
		private static readonly (int X, int Y)[] _diagonal = {
			(-1, -1), (1, -1), (-1, 1), (1, 1)
		};

		public static bool[] Rectangle(
			int width,
			int height,
			PixelPoint first,
			PixelPoint second
		)
		{
			bool[] result = CreateResult(width, height);
			int left = Math.Clamp(
				Math.Min(first.X, second.X), 0, width - 1
			);
			int right = Math.Clamp(
				Math.Max(first.X, second.X), 0, width - 1
			);
			int top = Math.Clamp(
				Math.Min(first.Y, second.Y), 0, height - 1
			);
			int bottom = Math.Clamp(
				Math.Max(first.Y, second.Y), 0, height - 1
			);
			for(int y = top; y <= bottom; y++) {
				Array.Fill(
					result,
					true,
					y * width + left,
					right - left + 1
				);
			}
			return result;
		}

		public static bool[] Ellipse(
			int width,
			int height,
			PixelPoint first,
			PixelPoint second
		)
		{
			bool[] result = CreateResult(width, height);
			int left = Math.Clamp(
				Math.Min(first.X, second.X), 0, width - 1
			);
			int right = Math.Clamp(
				Math.Max(first.X, second.X), 0, width - 1
			);
			int top = Math.Clamp(
				Math.Min(first.Y, second.Y), 0, height - 1
			);
			int bottom = Math.Clamp(
				Math.Max(first.Y, second.Y), 0, height - 1
			);
			double centerX = (left + right + 1) * 0.5;
			double centerY = (top + bottom + 1) * 0.5;
			double radiusX = Math.Max(0.5, (right - left + 1) * 0.5);
			double radiusY = Math.Max(0.5, (bottom - top + 1) * 0.5);
			for(int y = top; y <= bottom; y++) {
				for(int x = left; x <= right; x++) {
					double normalizedX =
						(x + 0.5 - centerX) / radiusX;
					double normalizedY =
						(y + 0.5 - centerY) / radiusY;
					result[y * width + x] =
						normalizedX * normalizedX +
						normalizedY * normalizedY <= 1.0;
				}
			}
			return result;
		}

		public static bool[] Brush(
			int width,
			int height,
			PixelPoint center,
			int size
		)
		{
			size = Math.Clamp(size, 1, 64);
			int offset = -(size - 1) / 2;
			return Rectangle(
				width,
				height,
				new PixelPoint(
					center.X + offset,
					center.Y + offset
				),
				new PixelPoint(
					center.X + offset + size - 1,
					center.Y + offset + size - 1
				)
			);
		}

		public static bool[] Polygon(
			int width,
			int height,
			IReadOnlyList<PixelPoint> points
		)
		{
			bool[] result = CreateResult(width, height);
			ArgumentNullException.ThrowIfNull(points);
			if(points.Count == 0) {
				return result;
			}
			if(points.Count == 1) {
				PixelPoint point = points[0];
				if(point.X >= 0 && point.Y >= 0 &&
					point.X < width && point.Y < height) {
					result[point.Y * width + point.X] = true;
				}
				return result;
			}

			int minimumX = width - 1;
			int minimumY = height - 1;
			int maximumX = 0;
			int maximumY = 0;
			foreach(PixelPoint point in points) {
				minimumX = Math.Min(minimumX, point.X);
				minimumY = Math.Min(minimumY, point.Y);
				maximumX = Math.Max(maximumX, point.X);
				maximumY = Math.Max(maximumY, point.Y);
			}
			minimumX = Math.Clamp(minimumX, 0, width - 1);
			minimumY = Math.Clamp(minimumY, 0, height - 1);
			maximumX = Math.Clamp(maximumX, 0, width - 1);
			maximumY = Math.Clamp(maximumY, 0, height - 1);
			for(int y = minimumY; y <= maximumY; y++) {
				for(int x = minimumX; x <= maximumX; x++) {
					double sampleX = x + 0.5;
					double sampleY = y + 0.5;
					bool inside = false;
					int previous = points.Count - 1;
					for(int current = 0;
						current < points.Count;
						current++) {
						PixelPoint a = points[current];
						PixelPoint b = points[previous];
						bool crosses =
							(a.Y + 0.5 > sampleY) !=
							(b.Y + 0.5 > sampleY);
						if(crosses) {
							double intersectionX =
								(b.X - a.X) *
								(sampleY - a.Y - 0.5) /
								(b.Y - a.Y) +
								a.X + 0.5;
							if(sampleX < intersectionX) {
								inside = !inside;
							}
						}
						previous = current;
					}
					result[y * width + x] = inside;
				}
			}
			return result;
		}

		public static bool[] Connected(
			IReadOnlyList<bool> available,
			int width,
			int height,
			PixelPoint start,
			bool includeDiagonals
		)
		{
			ValidateSource(available, width, height);
			bool[] result = new bool[checked(width * height)];
			if(start.X < 0 || start.Y < 0 ||
				start.X >= width || start.Y >= height ||
				!available[start.Y * width + start.X]) {
				return result;
			}
			Queue<int> pending = new();
			int first = start.Y * width + start.X;
			result[first] = true;
			pending.Enqueue(first);
			while(pending.TryDequeue(out int index)) {
				int x = index % width;
				int y = index / width;
				VisitNeighbors(
					x,
					y,
					width,
					height,
					includeDiagonals,
					(neighborX, neighborY) => {
						int neighbor =
							neighborY * width + neighborX;
						if(!available[neighbor] ||
							result[neighbor]) {
							return;
						}
						result[neighbor] = true;
						pending.Enqueue(neighbor);
					}
				);
			}
			return result;
		}

		public static bool[] Invert(
			IReadOnlyList<bool> source,
			IReadOnlyList<bool> available,
			int width,
			int height
		)
		{
			ValidateSource(source, width, height);
			ValidateSource(available, width, height);
			bool[] result = new bool[source.Count];
			for(int index = 0; index < result.Length; index++) {
				result[index] = available[index] &&
					!source[index];
			}
			return result;
		}

		public static bool[] Grow(
			IReadOnlyList<bool> source,
			IReadOnlyList<bool> available,
			int width,
			int height,
			bool includeDiagonals
		)
		{
			ValidateSource(source, width, height);
			ValidateSource(available, width, height);
			bool[] result = new bool[source.Count];
			for(int index = 0; index < result.Length; index++) {
				result[index] = source[index] &&
					available[index];
			}
			for(int index = 0; index < source.Count; index++) {
				if(!source[index]) {
					continue;
				}
				int x = index % width;
				int y = index / width;
				VisitNeighbors(
					x, y, width, height, includeDiagonals,
					(neighborX, neighborY) => {
						int neighbor =
							neighborY * width + neighborX;
						if(available[neighbor]) {
							result[neighbor] = true;
						}
					}
				);
			}
			return result;
		}

		public static bool[] Shrink(
			IReadOnlyList<bool> source,
			IReadOnlyList<bool> available,
			int width,
			int height,
			bool includeDiagonals
		)
		{
			ValidateSource(source, width, height);
			ValidateSource(available, width, height);
			bool[] result = new bool[source.Count];
			for(int index = 0; index < source.Count; index++) {
				if(!source[index] || !available[index]) {
					continue;
				}
				int x = index % width;
				int y = index / width;
				bool keep = true;
				VisitNeighbors(
					x, y, width, height, includeDiagonals,
					(neighborX, neighborY) => {
						if(!source[neighborY * width + neighborX]) {
							keep = false;
						}
					},
					() => keep = false
				);
				result[index] = keep;
			}
			return result;
		}

		public static bool[] Outline(
			IReadOnlyList<bool> source,
			int width,
			int height,
			bool includeDiagonals
		)
		{
			ValidateSource(source, width, height);
			bool[] result = new bool[source.Count];
			for(int index = 0; index < source.Count; index++) {
				if(!source[index]) {
					continue;
				}
				int x = index % width;
				int y = index / width;
				bool boundary = false;
				VisitNeighbors(
					x, y, width, height, includeDiagonals,
					(neighborX, neighborY) => {
						if(!source[neighborY * width + neighborX]) {
							boundary = true;
						}
					},
					() => boundary = true
				);
				result[index] = boundary;
			}
			return result;
		}

		private static bool[] CreateResult(
			int width,
			int height
		)
		{
			if(width <= 0 || height <= 0) {
				throw new ArgumentOutOfRangeException(
					width <= 0 ? nameof(width) : nameof(height)
				);
			}
			return new bool[checked(width * height)];
		}

		private static void ValidateSource(
			IReadOnlyList<bool> source,
			int width,
			int height
		)
		{
			ArgumentNullException.ThrowIfNull(source);
			if(width <= 0 || height <= 0 ||
				source.Count != checked(width * height)) {
				throw new ArgumentException(
					"Mask dimensions do not match the source."
				);
			}
		}

		private static void VisitNeighbors(
			int x,
			int y,
			int width,
			int height,
			bool includeDiagonals,
			Action<int, int> visit,
			Action? outside = null
		)
		{
			foreach((int X, int Y) offset in _cardinal) {
				VisitNeighbor(
					x + offset.X,
					y + offset.Y,
					width,
					height,
					visit,
					outside
				);
			}
			if(includeDiagonals) {
				foreach((int X, int Y) offset in _diagonal) {
					VisitNeighbor(
						x + offset.X,
						y + offset.Y,
						width,
						height,
						visit,
						outside
					);
				}
			}
		}

		private static void VisitNeighbor(
			int x,
			int y,
			int width,
			int height,
			Action<int, int> visit,
			Action? outside
		)
		{
			if(x < 0 || y < 0 || x >= width || y >= height) {
				outside?.Invoke();
			} else {
				visit(x, y);
			}
		}
	}
}
