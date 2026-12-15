using Mesen.Interop;
using System;

namespace Mesen.Voxel
{
	public static class VoxelLiveCameraSession
	{
		public static event Action<VoxelCameraConfig>? CameraChanged;

		public static void Publish(in VoxelCameraConfig camera)
		{
			CameraChanged?.Invoke(camera);
		}
	}

	public enum VoxelCameraDragMode
	{
		None,
		Orbit,
		Pan
	}

	public sealed class VoxelMouseCameraController
	{
		public const float DegreesPerPixel = 0.30f;
		public const float MinimumPitchDegrees = 1.0f;
		public const float MaximumPitchDegrees = 89.0f;
		public const float ZoomFactorPerWheelStep = 0.90f;

		public VoxelCameraDragMode DragMode { get; private set; }
		public bool IsDragging => DragMode != VoxelCameraDragMode.None;
		public bool IsOrbitDragging => DragMode == VoxelCameraDragMode.Orbit;
		public bool IsPanDragging => DragMode == VoxelCameraDragMode.Pan;
		public VoxelCameraConfig Camera { get; private set; }

		public bool TryBegin(in VoxelRendererStatus status)
		{
			return TryBegin(in status, VoxelCameraDragMode.Orbit);
		}

		public bool TryBeginPan(in VoxelRendererStatus status)
		{
			return TryBegin(in status, VoxelCameraDragMode.Pan);
		}

		private bool TryBegin(in VoxelRendererStatus status, VoxelCameraDragMode dragMode)
		{
			if(!TryReadCamera(in status, out VoxelCameraConfig camera)) {
				return false;
			}

			Camera = camera;
			DragMode = dragMode;
			return true;
		}

		public bool TryRotate(int deltaX, int deltaY, out VoxelCameraConfig camera)
		{
			camera = Camera;
			if(!IsOrbitDragging || (deltaX == 0 && deltaY == 0)) {
				return false;
			}

			camera.YawDegrees = NormalizeYaw(camera.YawDegrees + deltaX * DegreesPerPixel);
			camera.PitchDegrees = Math.Clamp(
				camera.PitchDegrees - deltaY * DegreesPerPixel,
				MinimumPitchDegrees,
				MaximumPitchDegrees
			);
			Camera = camera;
			return true;
		}

		public bool TryPan(
			int deltaX,
			int deltaY,
			int viewportHeight,
			out VoxelCameraConfig camera
		)
		{
			camera = Camera;
			if(!IsPanDragging ||
				(deltaX == 0 && deltaY == 0) ||
				viewportHeight <= 0) {
				return false;
			}

			const float Pi = MathF.PI;
			float yawRadians = camera.YawDegrees * Pi / 180.0f;
			float pitchRadians = camera.PitchDegrees * Pi / 180.0f;
			float yawSin = MathF.Sin(yawRadians);
			float yawCos = MathF.Cos(yawRadians);
			float pitchSin = MathF.Sin(pitchRadians);
			float pitchCos = MathF.Cos(pitchRadians);
			float worldUnitsPerPixel =
				2.0f *
				camera.Distance *
				MathF.Tan(camera.FieldOfViewDegrees * Pi / 360.0f) /
				viewportHeight;

			float horizontalMovement = -deltaX * worldUnitsPerPixel;
			float verticalMovement = deltaY * worldUnitsPerPixel;
			camera.TargetX +=
				horizontalMovement * yawCos +
				verticalMovement * -yawSin * pitchSin;
			camera.TargetY +=
				horizontalMovement * -yawSin +
				verticalMovement * -yawCos * pitchSin;
			camera.TargetZ += verticalMovement * pitchCos;

			if(!float.IsFinite(camera.TargetX) ||
				!float.IsFinite(camera.TargetY) ||
				!float.IsFinite(camera.TargetZ)) {
				camera = Camera;
				return false;
			}

			Camera = camera;
			return true;
		}

		public bool TryZoom(
			in VoxelRendererStatus status,
			double wheelDelta,
			out VoxelCameraConfig camera
		)
		{
			camera = default;
			if(!double.IsFinite(wheelDelta) ||
				wheelDelta == 0.0 ||
				!TryReadCamera(in status, out camera)) {
				return false;
			}

			float minimumDistance = MathF.Max(
				camera.NearPlane * 1.05f,
				camera.NearPlane + 0.01f
			);
			float maximumDistance = MathF.Min(
				camera.FarPlane * 0.95f,
				camera.FarPlane - 0.01f
			);
			if(maximumDistance <= minimumDistance) {
				return false;
			}

			float clampedWheelDelta = Math.Clamp((float)wheelDelta, -16.0f, 16.0f);
			float newDistance = Math.Clamp(
				camera.Distance * MathF.Pow(ZoomFactorPerWheelStep, clampedWheelDelta),
				minimumDistance,
				maximumDistance
			);
			if(MathF.Abs(newDistance - camera.Distance) < 0.0001f) {
				return false;
			}

			camera.Distance = newDistance;
			Camera = camera;
			return true;
		}

		public void End()
		{
			DragMode = VoxelCameraDragMode.None;
		}

		private static bool TryReadCamera(
			in VoxelRendererStatus status,
			out VoxelCameraConfig camera
		)
		{
			camera = default;
			bool profileActive =
				(status.Flags & VoxelRendererFlags.ProfileActive) != 0;
			bool valid = profileActive &&
				float.IsFinite(status.CameraYawDegrees) &&
				float.IsFinite(status.CameraPitchDegrees) &&
				float.IsFinite(status.CameraFieldOfViewDegrees) &&
				float.IsFinite(status.CameraDistance) &&
				float.IsFinite(status.CameraNearPlane) &&
				float.IsFinite(status.CameraFarPlane) &&
				float.IsFinite(status.CameraTargetX) &&
				float.IsFinite(status.CameraTargetY) &&
				float.IsFinite(status.CameraTargetZ) &&
				status.CameraPitchDegrees > 0.0f &&
				status.CameraPitchDegrees < 90.0f &&
				status.CameraFieldOfViewDegrees >= 10.0f &&
				status.CameraFieldOfViewDegrees <= 120.0f &&
				status.CameraNearPlane > 0.0f &&
				status.CameraDistance > status.CameraNearPlane &&
				status.CameraFarPlane > status.CameraDistance;
			if(!valid) {
				return false;
			}

			camera = new VoxelCameraConfig() {
				YawDegrees = status.CameraYawDegrees,
				PitchDegrees = status.CameraPitchDegrees,
				FieldOfViewDegrees = status.CameraFieldOfViewDegrees,
				Distance = status.CameraDistance,
				NearPlane = status.CameraNearPlane,
				FarPlane = status.CameraFarPlane,
				TargetX = status.CameraTargetX,
				TargetY = status.CameraTargetY,
				TargetZ = status.CameraTargetZ
			};
			return true;
		}

		private static float NormalizeYaw(float degrees)
		{
			float normalized = degrees % 360.0f;
			if(normalized >= 180.0f) {
				normalized -= 360.0f;
			} else if(normalized < -180.0f) {
				normalized += 360.0f;
			}
			return normalized;
		}
	}
}
