using Mesen.Interop;
using Mesen.Voxel;
using System;

namespace Mesen.Debugger.ViewModels
{
	public sealed partial class VoxelAreaEditorViewModel
	{
		public bool ExportSelectedPng()
		{
			if(!CanExportSelection || _profile == null ||
				_capturePreviewOnly || _selection.Width <= 0 ||
				_selection.Height <= 0) {
				Status =
					"Select an area, choose a layer, and keep at least one pixel in the mask before exporting a PNG.";
				return false;
			}
			try {
				SnesVoxelAuthoringPixel[] pixels = new
					SnesVoxelAuthoringPixel[checked(
						_selection.Width * _selection.Height
					)];
				ForEachSelectionPixel(
					_activeLayerIndex,
					(x, y, pixel) => pixels[
						y * _selection.Width + x
					] = pixel
				);
				VoxelAreaPngExportResult result =
					VoxelAreaPngExporter.Export(
						VoxelAreaPngExporter.
							GetDefaultPrintsRoot(),
						_profile.Rom.Sha256,
						DateTime.Now,
						_selection.Width,
						_selection.Height,
						pixels,
						_pixelSelectionMask.CopyLayer(
							_activeLayerIndex
						)
					);
				Status =
					$"Saved {ActiveLayerName} selection as {result.Width}x{result.Height} transparent PNG ({result.OpaquePixelCount} pixels): {result.Path}";
				return true;
			} catch(Exception ex) {
				Status = $"Unable to export selected PNG: {ex.Message}";
				return false;
			}
		}
	}
}
