using System;
using System.Collections.Generic;

namespace Mesen.Voxel
{
	public enum VoxelProceduralPreset
	{
		Flat,
		DirectionalGradient,
		FourCornerPlane,
		EdgeToCenter,
		AdaptiveRelief,
		Quadtree,
		CircleCone,
		EllipseCone,
		HemisphereDome,
		Bowl,
		Ring,
		Crater,
		RadialRipple,
		RectangleEdgeToCenter,
		RoundedBoxPillow,
		SquarePyramid,
		DiamondPyramid,
		Plateau,
		Frame,
		InsetSteps,
		CapsuleHorizontal,
		CapsuleVertical,
		ConeHorizontal,
		ConeVertical,
		CylinderHorizontal,
		CylinderVertical,
		DirectionalWedge,
		RidgeHorizontal,
		RidgeVertical,
		BilateralRamp,
		SineWave,
		RadialWave,
		SpiralWave,
		Stripes,
		Checker,
		Terraces,
		WhiteNoise,
		SmoothNoise,
		FbmTerrain,
		RidgedNoise,
		Cellular,
		Blobs
	}

	public enum VoxelProceduralScope
	{
		EachIsland,
		WholeMask
	}

	public enum VoxelProceduralCurve
	{
		Linear,
		Smoothstep,
		Smootherstep,
		EaseIn,
		EaseOut,
		Power
	}

	public enum VoxelProceduralBlendMode
	{
		Replace,
		Add,
		Subtract,
		Maximum,
		Minimum,
		Multiply
	}

	public sealed class VoxelProceduralRequest
	{
		public int Width { get; init; }
		public int Height { get; init; }
		public IReadOnlyList<bool> Mask { get; init; } =
			Array.Empty<bool>();
		public IReadOnlyList<byte> BaseValues { get; init; } =
			Array.Empty<byte>();
		public VoxelProceduralPreset Preset { get; init; }
		public VoxelProceduralScope Scope { get; init; } =
			VoxelProceduralScope.EachIsland;
		public VoxelProceduralCurve Curve { get; init; } =
			VoxelProceduralCurve.Smoothstep;
		public VoxelProceduralBlendMode BlendMode { get; init; } =
			VoxelProceduralBlendMode.Replace;
		public int Low { get; init; }
		public int High { get; init; } = 255;
		public double Strength { get; init; } = 1.0;
		public double FeatherPixels { get; init; } = 1.0;
		public double RotationDegrees { get; init; }
		public double CenterX { get; init; }
		public double CenterY { get; init; }
		public double ScaleX { get; init; } = 1.0;
		public double ScaleY { get; init; } = 1.0;
		public double Frequency { get; init; } = 2.0;
		public double Phase { get; init; }
		public double Power { get; init; } = 2.0;
		public double Roundness { get; init; } = 0.5;
		public double Plateau { get; init; } = 0.45;
		public double RingRadius { get; init; } = 0.58;
		public double RingWidth { get; init; } = 0.18;
		public int TerraceLevels { get; init; }
		public int NoiseOctaves { get; init; } = 4;
		public UInt64 Seed { get; init; } = 1;
		public bool Invert { get; init; }
		public double CornerTopLeft { get; init; }
		public double CornerTopRight { get; init; } = 1.0;
		public double CornerBottomLeft { get; init; }
		public double CornerBottomRight { get; init; } = 1.0;
	}

	public sealed class VoxelProceduralResult
	{
		public byte[] Values { get; init; } = Array.Empty<byte>();
		public bool[] ApplyMask { get; init; } = Array.Empty<bool>();
	}

	public static class VoxelProceduralGenerator
	{
		private const double Pi2 = Math.PI * 2.0;
		public const int RecommendedReliefEdgeGray = 64;
		public const int RecommendedReliefCenterGray = 255;
		public const double RecommendedReliefPlateauDistance = 0.8;
		private static readonly (int X, int Y)[] _cardinal = {
			(-1, 0), (1, 0), (0, -1), (0, 1)
		};
		private static readonly (int X, int Y, double Cost)[]
			_distanceNeighbors = {
				(-1, 0, 1.0), (1, 0, 1.0),
				(0, -1, 1.0), (0, 1, 1.0),
				(-1, -1, 1.4142135623730951),
				(1, -1, 1.4142135623730951),
				(-1, 1, 1.4142135623730951),
				(1, 1, 1.4142135623730951)
			};

		private sealed class Domain
		{
			public int MinimumX = Int32.MaxValue;
			public int MinimumY = Int32.MaxValue;
			public int MaximumX = Int32.MinValue;
			public int MaximumY = Int32.MinValue;
			public double MaximumBoundaryDistance;
		}

		public static VoxelProceduralResult Generate(
			VoxelProceduralRequest request
		)
		{
			ArgumentNullException.ThrowIfNull(request);
			int pixelCount = checked(
				request.Width * request.Height
			);
			if(request.Width <= 0 || request.Height <= 0 ||
				request.Mask.Count != pixelCount ||
				request.BaseValues.Count != pixelCount) {
				throw new ArgumentException(
					"Procedural request dimensions do not match its buffers.",
					nameof(request)
				);
			}
			ValidateFinite(request);

			bool[] applyMask = new bool[pixelCount];
			for(int index = 0; index < pixelCount; index++) {
				applyMask[index] = request.Mask[index];
			}
			byte[] result = new byte[pixelCount];
			for(int index = 0; index < pixelCount; index++) {
				result[index] = request.BaseValues[index];
			}
			if(Array.FindIndex(applyMask, selected => selected) < 0) {
				return new VoxelProceduralResult {
					Values = result,
					ApplyMask = applyMask
				};
			}

			(int[] labels, List<Domain> domains) =
				BuildDomains(
					applyMask,
					request.Width,
					request.Height,
					request.Scope
				);
			double[] boundaryDistances =
				BuildBoundaryDistances(
					applyMask,
					labels,
					domains,
					request.Width,
					request.Height
				);
			byte[]? quadtree = request.Preset ==
				VoxelProceduralPreset.Quadtree
					? VoxelGradient.BuildQuadtreeBump(
						applyMask,
						request.Width,
						request.Height
					)
					: null;

			double low = Math.Clamp(request.Low, 0, 255);
			double high = Math.Clamp(request.High, 0, 255);
			double strength = Math.Clamp(
				request.Strength, 0.0, 1.0
			);
			double feather = Math.Clamp(
				request.FeatherPixels, 0.0, 16.0
			);
			for(int index = 0; index < pixelCount; index++) {
				if(!applyMask[index]) {
					continue;
				}
				int domainIndex = labels[index];
				Domain domain = domains[domainIndex];
				int x = index % request.Width;
				int y = index / request.Width;
				(double X, double Y, double CircleX, double CircleY) local =
					GetLocalCoordinates(
						x,
						y,
						domain,
						request
					);
				double edgeField =
					domain.MaximumBoundaryDistance <= 0.0
						? 0.0
						: boundaryDistances[index] /
							domain.MaximumBoundaryDistance;
				double field = EvaluatePreset(
					request,
					local.X,
					local.Y,
					local.CircleX,
					local.CircleY,
					edgeField,
					x,
					y,
					domainIndex,
					quadtree == null
						? 0.0
						: quadtree[index] / 255.0
				);
				field = Math.Clamp(field, 0.0, 1.0);
				field = ApplyCurve(
					field,
					request.Curve,
					request.Power
				);
				if(request.Invert) {
					field = 1.0 - field;
				}
				if(feather > 0.0) {
					field *= Smoothstep(
						0.0,
						feather,
						boundaryDistances[index]
					);
				}
				int terraces = Math.Clamp(
					request.TerraceLevels,
					0,
					16
				);
				if(terraces >= 2) {
					field = Math.Round(
						field * (terraces - 1),
						MidpointRounding.AwayFromZero
					) / (terraces - 1);
				}
				double generated = low +
					(high - low) * field;
				double blended = Blend(
					request.BaseValues[index],
					generated,
					request.BlendMode,
					strength
				);
				result[index] = (byte)Math.Clamp(
					(int)Math.Round(
						blended,
						MidpointRounding.AwayFromZero
					),
					0,
					255
				);
			}

			return new VoxelProceduralResult {
				Values = result,
				ApplyMask = applyMask
			};
		}

		private static double EvaluatePreset(
			VoxelProceduralRequest request,
			double x,
			double y,
			double circleX,
			double circleY,
			double edgeField,
			int pixelX,
			int pixelY,
			int domainIndex,
			double quadtree
		)
		{
			double radius = Math.Sqrt(x * x + y * y);
			double circleRadius = Math.Sqrt(
				circleX * circleX + circleY * circleY
			);
			double maximum = Math.Max(Math.Abs(x), Math.Abs(y));
			double frequency = Math.Clamp(
				request.Frequency, 0.05, 64.0
			);
			double phase = request.Phase * Pi2;
			double ringRadius = Math.Clamp(
				request.RingRadius, 0.0, 1.5
			);
			double ringWidth = Math.Clamp(
				request.RingWidth, 0.01, 1.0
			);
			double plateau = Math.Clamp(
				request.Plateau, 0.0, 0.95
			);

			return request.Preset switch {
				VoxelProceduralPreset.Flat => 1.0,
				VoxelProceduralPreset.DirectionalGradient =>
					Saturate((x + 1.0) * 0.5),
				VoxelProceduralPreset.FourCornerPlane =>
					BilinearCorners(request, x, y),
				VoxelProceduralPreset.EdgeToCenter => edgeField,
				VoxelProceduralPreset.AdaptiveRelief =>
					Saturate(
						edgeField /
						RecommendedReliefPlateauDistance
					),
				VoxelProceduralPreset.Quadtree => quadtree,
				VoxelProceduralPreset.CircleCone =>
					Saturate(1.0 - circleRadius),
				VoxelProceduralPreset.EllipseCone =>
					Saturate(1.0 - radius),
				VoxelProceduralPreset.HemisphereDome =>
					Math.Sqrt(Math.Max(0.0, 1.0 - radius * radius)),
				VoxelProceduralPreset.Bowl =>
					Saturate(radius),
				VoxelProceduralPreset.Ring =>
					Saturate(1.0 - Math.Abs(radius - ringRadius) /
						ringWidth),
				VoxelProceduralPreset.Crater =>
					Crater(radius, ringRadius, ringWidth),
				VoxelProceduralPreset.RadialRipple =>
					0.5 + 0.5 * Math.Cos(radius *
						frequency * Pi2 + phase),
				VoxelProceduralPreset.RectangleEdgeToCenter =>
					edgeField,
				VoxelProceduralPreset.RoundedBoxPillow =>
					RoundedBox(x, y, request.Roundness),
				VoxelProceduralPreset.SquarePyramid =>
					Saturate(1.0 - maximum),
				VoxelProceduralPreset.DiamondPyramid =>
					Saturate(1.0 - Math.Abs(x) - Math.Abs(y)),
				VoxelProceduralPreset.Plateau =>
					1.0 - Smoothstep(plateau, 1.0, radius),
				VoxelProceduralPreset.Frame =>
					Saturate(1.0 - edgeField * 3.0),
				VoxelProceduralPreset.InsetSteps =>
					Math.Floor(Saturate(edgeField) * 5.0 + 0.000001) /
						5.0,
				VoxelProceduralPreset.CapsuleHorizontal =>
					Capsule(x, y, horizontal: true),
				VoxelProceduralPreset.CapsuleVertical =>
					Capsule(x, y, horizontal: false),
				VoxelProceduralPreset.ConeHorizontal =>
					DirectionalWedge(x, y),
				VoxelProceduralPreset.ConeVertical =>
					DirectionalWedge(y, x),
				VoxelProceduralPreset.CylinderHorizontal =>
					Cylinder(x, y, horizontal: true),
				VoxelProceduralPreset.CylinderVertical =>
					Cylinder(x, y, horizontal: false),
				VoxelProceduralPreset.DirectionalWedge =>
					DirectionalWedge(x, y),
				VoxelProceduralPreset.RidgeHorizontal =>
					Saturate(1.0 - Math.Abs(y)),
				VoxelProceduralPreset.RidgeVertical =>
					Saturate(1.0 - Math.Abs(x)),
				VoxelProceduralPreset.BilateralRamp =>
					Saturate(1.0 - Math.Abs(x)),
				VoxelProceduralPreset.SineWave =>
					0.5 + 0.5 * Math.Sin(
						(x + 1.0) * 0.5 * frequency * Pi2 + phase
					),
				VoxelProceduralPreset.RadialWave =>
					0.5 + 0.5 * Math.Sin(radius *
						frequency * Pi2 + phase),
				VoxelProceduralPreset.SpiralWave =>
					0.5 + 0.5 * Math.Sin(
						radius * frequency * Pi2 +
						Math.Atan2(y, x) * 2.0 + phase
					),
				VoxelProceduralPreset.Stripes =>
					Math.Sin((x + 1.0) * 0.5 *
						frequency * Pi2 + phase) >= 0.0 ? 1.0 : 0.0,
				VoxelProceduralPreset.Checker =>
					Checker(x, y, frequency),
				VoxelProceduralPreset.Terraces =>
					Math.Floor(Saturate(edgeField) *
						Math.Max(2.0, frequency)) /
						Math.Max(1.0, Math.Max(2.0, frequency) - 1.0),
				VoxelProceduralPreset.WhiteNoise =>
					HashToUnit(request.Seed, pixelX, pixelY, 0),
				VoxelProceduralPreset.SmoothNoise =>
					ValueNoise(
						(x + 1.0) * frequency,
						(y + 1.0) * frequency,
						request.Seed
					),
				VoxelProceduralPreset.FbmTerrain =>
					Fbm(x, y, frequency, request),
				VoxelProceduralPreset.RidgedNoise =>
					1.0 - Math.Abs(
						2.0 * Fbm(x, y, frequency, request) - 1.0
					),
				VoxelProceduralPreset.Cellular =>
					Cellular(x, y, frequency, request.Seed),
				VoxelProceduralPreset.Blobs =>
					Blobs(x, y, request.Seed, domainIndex),
				_ => 0.0
			};
		}

		private static (int[] Labels, List<Domain> Domains)
			BuildDomains(
				IReadOnlyList<bool> mask,
				int width,
				int height,
				VoxelProceduralScope scope
			)
		{
			int[] labels = new int[mask.Count];
			Array.Fill(labels, -1);
			List<Domain> domains = new();
			Queue<int> pending = new();
			if(scope == VoxelProceduralScope.WholeMask) {
				Domain domain = new();
				domains.Add(domain);
				for(int index = 0; index < mask.Count; index++) {
					if(mask[index]) {
						labels[index] = 0;
						Observe(domain, index % width, index / width);
					}
				}
				return (labels, domains);
			}

			for(int start = 0; start < mask.Count; start++) {
				if(!mask[start] || labels[start] >= 0) {
					continue;
				}
				int label = domains.Count;
				Domain domain = new();
				domains.Add(domain);
				labels[start] = label;
				pending.Enqueue(start);
				while(pending.TryDequeue(out int index)) {
					int x = index % width;
					int y = index / width;
					Observe(domain, x, y);
					foreach((int X, int Y) offset in _cardinal) {
						int neighborX = x + offset.X;
						int neighborY = y + offset.Y;
						if(neighborX < 0 || neighborY < 0 ||
							neighborX >= width || neighborY >= height) {
							continue;
						}
						int neighbor = neighborY * width + neighborX;
						if(mask[neighbor] && labels[neighbor] < 0) {
							labels[neighbor] = label;
							pending.Enqueue(neighbor);
						}
					}
				}
			}
			return (labels, domains);
		}

		private static double[] BuildBoundaryDistances(
			IReadOnlyList<bool> mask,
			IReadOnlyList<int> labels,
			IReadOnlyList<Domain> domains,
			int width,
			int height
		)
		{
			double[] distances = new double[mask.Count];
			Array.Fill(distances, Double.PositiveInfinity);
			PriorityQueue<int, double> pending = new();
			for(int index = 0; index < mask.Count; index++) {
				if(!mask[index]) {
					continue;
				}
				int x = index % width;
				int y = index / width;
				bool boundary = false;
				foreach((int X, int Y, double Cost) offset in
					_distanceNeighbors) {
					int neighborX = x + offset.X;
					int neighborY = y + offset.Y;
					if(neighborX < 0 || neighborY < 0 ||
						neighborX >= width || neighborY >= height ||
						!mask[neighborY * width + neighborX]) {
						boundary = true;
						break;
					}
				}
				if(boundary) {
					distances[index] = 0.0;
					pending.Enqueue(index, 0.0);
				}
			}
			while(pending.TryDequeue(
				out int index,
				out double distance
			)) {
				if(distance > distances[index]) {
					continue;
				}
				int x = index % width;
				int y = index / width;
				foreach((int X, int Y, double Cost) offset in
					_distanceNeighbors) {
					int neighborX = x + offset.X;
					int neighborY = y + offset.Y;
					if(neighborX < 0 || neighborY < 0 ||
						neighborX >= width || neighborY >= height) {
						continue;
					}
					int neighbor = neighborY * width + neighborX;
					if(!mask[neighbor] ||
						labels[neighbor] != labels[index]) {
						continue;
					}
					double candidate = distance + offset.Cost;
					if(candidate < distances[neighbor]) {
						distances[neighbor] = candidate;
						pending.Enqueue(neighbor, candidate);
					}
				}
			}
			for(int index = 0; index < mask.Count; index++) {
				if(mask[index]) {
					domains[labels[index]].MaximumBoundaryDistance =
						Math.Max(
							domains[labels[index]].MaximumBoundaryDistance,
							distances[index]
						);
				}
			}
			return distances;
		}

		private static (double X, double Y, double CircleX, double CircleY)
			GetLocalCoordinates(
				int x,
				int y,
				Domain domain,
				VoxelProceduralRequest request
			)
		{
			double halfWidth = Math.Max(
				0.5,
				(domain.MaximumX - domain.MinimumX + 1) * 0.5
			);
			double halfHeight = Math.Max(
				0.5,
				(domain.MaximumY - domain.MinimumY + 1) * 0.5
			);
			double centerX =
				(domain.MinimumX + domain.MaximumX + 1) * 0.5 +
				request.CenterX * halfWidth;
			double centerY =
				(domain.MinimumY + domain.MaximumY + 1) * 0.5 +
				request.CenterY * halfHeight;
			double scaleX = Math.Max(0.01, Math.Abs(request.ScaleX));
			double scaleY = Math.Max(0.01, Math.Abs(request.ScaleY));
			double localX = (x + 0.5 - centerX) /
				(halfWidth * scaleX);
			double localY = (y + 0.5 - centerY) /
				(halfHeight * scaleY);
			double circleHalf = Math.Max(0.5, Math.Min(
				halfWidth * scaleX,
				halfHeight * scaleY
			));
			double circleX = (x + 0.5 - centerX) / circleHalf;
			double circleY = (y + 0.5 - centerY) / circleHalf;
			double angle = request.RotationDegrees * Math.PI / 180.0;
			double cosine = Math.Cos(angle);
			double sine = Math.Sin(angle);
			return (
				localX * cosine + localY * sine,
				-localX * sine + localY * cosine,
				circleX * cosine + circleY * sine,
				-circleX * sine + circleY * cosine
			);
		}

		private static void Observe(Domain domain, int x, int y)
		{
			domain.MinimumX = Math.Min(domain.MinimumX, x);
			domain.MinimumY = Math.Min(domain.MinimumY, y);
			domain.MaximumX = Math.Max(domain.MaximumX, x);
			domain.MaximumY = Math.Max(domain.MaximumY, y);
		}

		private static double ApplyCurve(
			double value,
			VoxelProceduralCurve curve,
			double power
		)
		{
			value = Saturate(value);
			return curve switch {
				VoxelProceduralCurve.Smoothstep =>
					value * value * (3.0 - 2.0 * value),
				VoxelProceduralCurve.Smootherstep =>
					value * value * value *
					(value * (value * 6.0 - 15.0) + 10.0),
				VoxelProceduralCurve.EaseIn => value * value,
				VoxelProceduralCurve.EaseOut =>
					1.0 - (1.0 - value) * (1.0 - value),
				VoxelProceduralCurve.Power => Math.Pow(
					value,
					Math.Clamp(power, 0.05, 16.0)
				),
				_ => value
			};
		}

		private static double Blend(
			double original,
			double generated,
			VoxelProceduralBlendMode mode,
			double strength
		)
		{
			double target = mode switch {
				VoxelProceduralBlendMode.Add =>
					Math.Clamp(original + generated, 0.0, 255.0),
				VoxelProceduralBlendMode.Subtract =>
					Math.Clamp(original - generated, 0.0, 255.0),
				VoxelProceduralBlendMode.Maximum =>
					Math.Max(original, generated),
				VoxelProceduralBlendMode.Minimum =>
					Math.Min(original, generated),
				VoxelProceduralBlendMode.Multiply =>
					original * generated / 255.0,
				_ => generated
			};
			return original + (target - original) * strength;
		}

		private static double BilinearCorners(
			VoxelProceduralRequest request,
			double x,
			double y
		)
		{
			double u = Saturate((x + 1.0) * 0.5);
			double v = Saturate((y + 1.0) * 0.5);
			double top = Lerp(
				request.CornerTopLeft,
				request.CornerTopRight,
				u
			);
			double bottom = Lerp(
				request.CornerBottomLeft,
				request.CornerBottomRight,
				u
			);
			return Saturate(Lerp(top, bottom, v));
		}

		private static double RoundedBox(
			double x,
			double y,
			double roundness
		)
		{
			double exponent = Lerp(
				2.0,
				16.0,
				Saturate(roundness)
			);
			double distance = Math.Pow(
				Math.Pow(Math.Abs(x), exponent) +
				Math.Pow(Math.Abs(y), exponent),
				1.0 / exponent
			);
			return Saturate(1.0 - distance);
		}

		private static double Capsule(
			double x,
			double y,
			bool horizontal
		)
		{
			double axis = horizontal ? x : y;
			double perpendicular = horizontal ? y : x;
			double segment = 0.48;
			double closestAxis = Math.Clamp(axis, -segment, segment);
			double deltaAxis = axis - closestAxis;
			double distance = Math.Sqrt(
				deltaAxis * deltaAxis +
				perpendicular * perpendicular
			) / (1.0 - segment);
			return Saturate(1.0 - distance);
		}

		private static double DirectionalWedge(double x, double y)
		{
			double progress = Saturate((x + 1.0) * 0.5);
			double availableHalfWidth = Math.Max(0.02, progress);
			double side = Saturate(
				1.0 - Math.Abs(y) / availableHalfWidth
			);
			return progress * side;
		}

		private static double Cylinder(
			double x,
			double y,
			bool horizontal
		)
		{
			double crossSection = horizontal ? y : x;
			return Math.Sqrt(Math.Max(
				0.0,
				1.0 - crossSection * crossSection
			));
		}

		private static double Crater(
			double radius,
			double ringRadius,
			double ringWidth
		)
		{
			double ring = Math.Exp(
				-Math.Pow(
					(radius - ringRadius) /
						Math.Max(0.02, ringWidth),
					2.0
				) * 2.0
			);
			double basin = Smoothstep(
				0.0,
				ringRadius,
				radius
			);
			return Saturate(ring * 0.8 + basin * 0.2);
		}

		private static double Checker(
			double x,
			double y,
			double frequency
		)
		{
			int cellX = (int)Math.Floor((x + 1.0) * 0.5 * frequency);
			int cellY = (int)Math.Floor((y + 1.0) * 0.5 * frequency);
			return ((cellX + cellY) & 1) == 0 ? 1.0 : 0.0;
		}

		private static double Fbm(
			double x,
			double y,
			double frequency,
			VoxelProceduralRequest request
		)
		{
			int octaves = Math.Clamp(request.NoiseOctaves, 1, 8);
			double amplitude = 0.5;
			double sum = 0.0;
			double total = 0.0;
			double sampleX = (x + 1.0) * frequency;
			double sampleY = (y + 1.0) * frequency;
			for(int octave = 0; octave < octaves; octave++) {
				sum += ValueNoise(
					sampleX,
					sampleY,
					request.Seed + (UInt64)octave *
						0x9e3779b97f4a7c15UL
				) * amplitude;
				total += amplitude;
				sampleX *= 2.0;
				sampleY *= 2.0;
				amplitude *= 0.5;
			}
			return total <= 0.0 ? 0.0 : sum / total;
		}

		private static double ValueNoise(
			double x,
			double y,
			UInt64 seed
		)
		{
			int x0 = (int)Math.Floor(x);
			int y0 = (int)Math.Floor(y);
			double fractionX = x - x0;
			double fractionY = y - y0;
			double u = fractionX * fractionX *
				(3.0 - 2.0 * fractionX);
			double v = fractionY * fractionY *
				(3.0 - 2.0 * fractionY);
			double top = Lerp(
				HashToUnit(seed, x0, y0, 0),
				HashToUnit(seed, x0 + 1, y0, 0),
				u
			);
			double bottom = Lerp(
				HashToUnit(seed, x0, y0 + 1, 0),
				HashToUnit(seed, x0 + 1, y0 + 1, 0),
				u
			);
			return Lerp(top, bottom, v);
		}

		private static double Cellular(
			double x,
			double y,
			double frequency,
			UInt64 seed
		)
		{
			double sampleX = (x + 1.0) * 0.5 * frequency;
			double sampleY = (y + 1.0) * 0.5 * frequency;
			int cellX = (int)Math.Floor(sampleX);
			int cellY = (int)Math.Floor(sampleY);
			double nearest = Double.PositiveInfinity;
			for(int offsetY = -1; offsetY <= 1; offsetY++) {
				for(int offsetX = -1; offsetX <= 1; offsetX++) {
					int candidateX = cellX + offsetX;
					int candidateY = cellY + offsetY;
					double featureX = candidateX +
						HashToUnit(seed, candidateX, candidateY, 1);
					double featureY = candidateY +
						HashToUnit(seed, candidateX, candidateY, 2);
					double deltaX = sampleX - featureX;
					double deltaY = sampleY - featureY;
					nearest = Math.Min(
						nearest,
						Math.Sqrt(deltaX * deltaX + deltaY * deltaY)
					);
				}
			}
			return Saturate(1.0 - nearest);
		}

		private static double Blobs(
			double x,
			double y,
			UInt64 seed,
			int domain
		)
		{
			double field = 0.0;
			for(int blob = 0; blob < 6; blob++) {
				int salt = domain * 31 + blob * 3;
				double centerX =
					HashToUnit(seed, salt, blob, 3) * 1.6 - 0.8;
				double centerY =
					HashToUnit(seed, salt, blob, 4) * 1.6 - 0.8;
				double radius = 0.22 +
					HashToUnit(seed, salt, blob, 5) * 0.35;
				double deltaX = x - centerX;
				double deltaY = y - centerY;
				double distance = Math.Sqrt(
					deltaX * deltaX + deltaY * deltaY
				);
				field = Math.Max(
					field,
					Saturate(1.0 - distance / radius)
				);
			}
			return field;
		}

		private static double HashToUnit(
			UInt64 seed,
			int x,
			int y,
			int salt
		)
		{
			UInt64 value = seed ^
				(unchecked((UInt64)(Int64)x) *
					0x9e3779b97f4a7c15UL) ^
				(unchecked((UInt64)(Int64)y) *
					0xbf58476d1ce4e5b9UL) ^
				((UInt64)(UInt32)salt *
					0x94d049bb133111ebUL);
			value += 0x9e3779b97f4a7c15UL;
			value = (value ^ (value >> 30)) *
				0xbf58476d1ce4e5b9UL;
			value = (value ^ (value >> 27)) *
				0x94d049bb133111ebUL;
			value ^= value >> 31;
			return (value >> 11) *
				(1.0 / 9007199254740992.0);
		}

		private static double Smoothstep(
			double edge0,
			double edge1,
			double value
		)
		{
			if(edge1 <= edge0) {
				return value >= edge1 ? 1.0 : 0.0;
			}
			double amount = Saturate(
				(value - edge0) / (edge1 - edge0)
			);
			return amount * amount * (3.0 - 2.0 * amount);
		}

		private static double Lerp(
			double start,
			double end,
			double amount
		)
		{
			return start + (end - start) * amount;
		}

		private static double Saturate(double value)
		{
			return Math.Clamp(value, 0.0, 1.0);
		}

		private static void ValidateFinite(
			VoxelProceduralRequest request
		)
		{
			double[] values = {
				request.Strength,
				request.FeatherPixels,
				request.RotationDegrees,
				request.CenterX,
				request.CenterY,
				request.ScaleX,
				request.ScaleY,
				request.Frequency,
				request.Phase,
				request.Power,
				request.Roundness,
				request.Plateau,
				request.RingRadius,
				request.RingWidth,
				request.CornerTopLeft,
				request.CornerTopRight,
				request.CornerBottomLeft,
				request.CornerBottomRight
			};
			if(Array.Exists(values, value => !Double.IsFinite(value))) {
				throw new ArgumentException(
					"Procedural parameters must be finite.",
					nameof(request)
				);
			}
		}
	}
}
