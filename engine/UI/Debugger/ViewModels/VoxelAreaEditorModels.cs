using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Mesen.Utilities;
using Mesen.Voxel;
using ReactiveUI.Fody.Helpers;
using System;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public enum VoxelAreaPaintChannel
	{
		Bump = 0,
		Luminosity = 1,
		Reflection = 2
	}

	public sealed class VoxelAreaLayerViewModel
	{
		public int Index { get; }
		public string Name { get; }
		[Reactive] public bool Visible { get; set; } = true;
		[Reactive] public bool Editable { get; set; }
		[Reactive] public DynamicBitmap BumpBitmap { get; set; }
		[Reactive] public int TileCount { get; set; }

		public VoxelAreaLayerViewModel(
			int index,
			string name
		)
		{
			Index = index;
			Name = name;
			BumpBitmap = CreateBitmap(1, 1);
		}

		public static DynamicBitmap CreateBitmap(
			int width,
			int height
		)
		{
			return new DynamicBitmap(
				new PixelSize(width, height),
				new Vector(96, 96),
				PixelFormat.Bgra8888,
				AlphaFormat.Premul
			);
		}
	}

	public sealed class VoxelAreaSavedAssetViewModel
	{
		internal string Path { get; }
		public string Name { get; }
		public string Details { get; }

		internal VoxelAreaSavedAssetViewModel(
			string path,
			VoxelAreaAssetCollection collection
		)
		{
			Path = path;
			Name = collection.Name;
			int tileCount = collection.Pixels.
				Select(pixel => pixel.TileSignature).
				Distinct().
				Count();
			Details =
				$"{collection.Width}x{collection.Height}, " +
				$"{tileCount} shared 8x8 tiles, " +
				$"{collection.MaskSpans.Sum(span => span.Length)} masked pixels";
		}
	}

	internal sealed class VoxelAreaTileAsset
	{
		public float[] PreviewDepths { get; } =
			new float[64];
		public UInt32[] PreviewMaterials { get; } =
			new UInt32[64];
		public UInt64 Signature { get; init; }
		public string ManifestPath { get; init; } = "";
		public string BumpPath { get; init; } = "";
		public string EmissionPath { get; init; } = "";
		public string ReflectionPath { get; init; } = "";
		public double MinDepth { get; init; } = 0.25;
		public double MaxDepth { get; init; } = 1.0;
		public byte[] Grayscale { get; } =
			new byte[64];
		public byte[] SavedGrayscale { get; } =
			new byte[64];
		public byte[] Emission { get; } =
			new byte[64];
		public byte[] SavedEmission { get; } =
			new byte[64];
		public byte[] Reflection { get; } =
			new byte[64];
		public byte[] SavedReflection { get; } =
			new byte[64];
		public byte Roughness { get; init; } = 191;
		public bool HasPivot { get; set; }
		public bool SavedHasPivot { get; set; }
		public double PivotX { get; set; }
		public double PivotY { get; set; }
		public double SavedPivotX { get; set; }
		public double SavedPivotY { get; set; }
		public double PivotRotation { get; set; }
		public double SavedPivotRotation { get; set; }
		public double Displace { get; set; }
		public double SavedDisplace { get; set; }
		public double Weight { get; set; }
		public double SavedWeight { get; set; }
		public double DepthMultiplier { get; set; } = 1.0;
		public double SavedDepthMultiplier { get; set; } = 1.0;
		public bool SoftEdges { get; set; }
		public bool SavedSoftEdges { get; set; }
		public int Density { get; set; } = 1;
		public int SavedDensity { get; set; } = 1;
		public double Randomness { get; set; }
		public double SavedRandomness { get; set; }
		public VoxelModelSliceReference? Model3d { get; set; }
		public VoxelModelSliceReference? SavedModel3d { get; set; }
		public bool ModelDirty { get; set; }
		public bool TransformDirty { get; set; }
		public bool TransformPreviewPending { get; set; }
		public bool ModelPreviewPending { get; set; }
		public bool BumpPreviewPending { get; set; }
		public bool MaterialPreviewPending { get; set; }
		public bool BumpDirty { get; set; }
		public bool EmissionDirty { get; set; }
		public bool ReflectionDirty { get; set; }
		public bool Dirty =>
			BumpDirty ||
			EmissionDirty ||
			ReflectionDirty ||
			TransformDirty ||
			ModelDirty;
		public bool HasPreviewPending =>
			BumpPreviewPending ||
			MaterialPreviewPending ||
			TransformPreviewPending ||
			ModelPreviewPending;

		public byte[] GetValues(
			VoxelAreaPaintChannel channel
		)
		{
			return channel switch {
				VoxelAreaPaintChannel.Luminosity =>
					Emission,
				VoxelAreaPaintChannel.Reflection =>
					Reflection,
				_ => Grayscale
			};
		}

		public byte[] GetSavedValues(
			VoxelAreaPaintChannel channel
		)
		{
			return channel switch {
				VoxelAreaPaintChannel.Luminosity =>
					SavedEmission,
				VoxelAreaPaintChannel.Reflection =>
					SavedReflection,
				_ => SavedGrayscale
			};
		}

		public string GetPath(
			VoxelAreaPaintChannel channel
		)
		{
			return channel switch {
				VoxelAreaPaintChannel.Luminosity =>
					EmissionPath,
				VoxelAreaPaintChannel.Reflection =>
					ReflectionPath,
				_ => BumpPath
			};
		}

		public bool IsDirty(
			VoxelAreaPaintChannel channel
		)
		{
			return channel switch {
				VoxelAreaPaintChannel.Luminosity =>
					EmissionDirty,
				VoxelAreaPaintChannel.Reflection =>
					ReflectionDirty,
				_ => BumpDirty
			};
		}

		public void SetDirty(
			VoxelAreaPaintChannel channel,
			bool dirty
		)
		{
			switch(channel) {
				case VoxelAreaPaintChannel.Luminosity:
					EmissionDirty = dirty;
					break;
				case VoxelAreaPaintChannel.Reflection:
					ReflectionDirty = dirty;
					break;
				default:
					BumpDirty = dirty;
					break;
			}
		}

		public void SetPreviewPending(
			VoxelAreaPaintChannel channel,
			bool pending
		)
		{
			if(channel == VoxelAreaPaintChannel.Bump) {
				BumpPreviewPending = pending;
			} else {
				MaterialPreviewPending = pending;
			}
		}

		public void ClearPreviewPending()
		{
			BumpPreviewPending = false;
			MaterialPreviewPending = false;
			TransformPreviewPending = false;
		}
	}
}
