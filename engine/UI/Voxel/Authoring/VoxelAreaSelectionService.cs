using Avalonia;
using Mesen.Interop;
using System;
using System.Numerics;

namespace Mesen.Voxel
{
	public static class VoxelAreaSelectionService
	{
		private static Action<PixelPoint>? _pointSelected;

		public static bool IsSelecting =>
			_pointSelected != null;

		public static void Begin(
			Action<PixelPoint> pointSelected
		)
		{
			ArgumentNullException.ThrowIfNull(pointSelected);
			_pointSelected = pointSelected;
		}

		public static void Cancel()
		{
			_pointSelected = null;
		}

		public static bool TrySubmitRendererPoint(
			double normalizedRendererX,
			double normalizedRendererY,
			in VoxelRendererStatus status,
			out PixelPoint sourcePoint
		)
		{
			sourcePoint = default;
			if(_pointSelected == null ||
				status.ViewportWidth == 0 ||
				status.ViewportHeight == 0 ||
				status.RenderTargetWidth == 0 ||
				status.RenderTargetHeight == 0 ||
				status.SourceWidth == 0 ||
				status.SourceHeight == 0) {
				return false;
			}

			double targetX =
				normalizedRendererX *
				status.RenderTargetWidth;
			double targetY =
				normalizedRendererY *
				status.RenderTargetHeight;
			double viewportX =
				(targetX - status.ViewportX) /
				status.ViewportWidth;
			double viewportY =
				(targetY - status.ViewportY) /
				status.ViewportHeight;
			if(viewportX < 0 || viewportX >= 1 ||
				viewportY < 0 || viewportY >= 1) {
				return false;
			}

			float yaw =
				status.CameraYawDegrees *
				MathF.PI / 180.0f;
			float pitch =
				status.CameraPitchDegrees *
				MathF.PI / 180.0f;
			float yawSin = MathF.Sin(yaw);
			float yawCos = MathF.Cos(yaw);
			float pitchSin = MathF.Sin(pitch);
			float pitchCos = MathF.Cos(pitch);
			Vector3 cameraPosition = new(
				status.CameraTargetX +
					yawSin * pitchCos *
					status.CameraDistance,
				status.CameraTargetY +
					yawCos * pitchCos *
					status.CameraDistance,
				status.CameraTargetZ +
					pitchSin *
					status.CameraDistance
			);
			Vector3 cameraRight =
				new(yawCos, -yawSin, 0);
			Vector3 cameraUp = new(
				-yawSin * pitchSin,
				-yawCos * pitchSin,
				pitchCos
			);
			Vector3 cameraForward = new(
				-yawSin * pitchCos,
				-yawCos * pitchCos,
				-pitchSin
			);
			float ndcX =
				(float)(viewportX * 2.0 - 1.0);
			float ndcY =
				(float)(1.0 - viewportY * 2.0);
			float aspect =
				(float)status.ViewportWidth /
				status.ViewportHeight;
			float tanHalfFov = MathF.Tan(
				status.CameraFieldOfViewDegrees *
				MathF.PI / 360.0f
			);
			Vector3 rayDirection =
				Vector3.Normalize(
					cameraForward +
					cameraRight *
						(ndcX * aspect * tanHalfFov) +
					cameraUp *
						(ndcY * tanHalfFov)
				);
			if(!float.IsFinite(rayDirection.Z) ||
				MathF.Abs(rayDirection.Z) < 0.00001f) {
				return false;
			}
			float distance =
				-cameraPosition.Z /
				rayDirection.Z;
			if(!float.IsFinite(distance) ||
				distance <= 0) {
				return false;
			}
			Vector3 world =
				cameraPosition +
				rayDirection * distance;
			int x = (int)MathF.Floor(world.X);
			int y = (int)MathF.Floor(world.Y);
			if(x < 0 || y < 0 ||
				x >= status.SourceWidth ||
				y >= status.SourceHeight) {
				return false;
			}

			sourcePoint = new PixelPoint(x, y);
			_pointSelected(sourcePoint);
			return true;
		}
	}
}
