using System;
using System.Collections.Generic;

namespace Mesen.Voxel
{
	public enum VoxelAreaMaskCombineMode
	{
		Replace,
		Add,
		Subtract,
		Intersect
	}

	// Editor-only selection state. This mask deliberately operates at source
	// pixel resolution and is independent from VoxelAreaTileSelectionMask,
	// which remains responsible for reusable 8x8 transforms and model slices.
	public sealed class VoxelAreaPixelSelectionMask
	{
		private bool[] _selected = Array.Empty<bool>();

		public int Width { get; private set; }
		public int Height { get; private set; }
		public int LayerCount { get; private set; }
		public int PixelsPerLayer => checked(Width * Height);

		public void Reset(
			int width,
			int height,
			int layerCount,
			bool selected = true
		)
		{
			if(width < 0 || height < 0 || layerCount < 0) {
				throw new ArgumentOutOfRangeException(
					width < 0
						? nameof(width)
						: height < 0
							? nameof(height)
							: nameof(layerCount)
				);
			}
			Width = width;
			Height = height;
			LayerCount = layerCount;
			_selected = new bool[
				checked(layerCount * width * height)
			];
			Array.Fill(_selected, selected);
		}

		public bool IsSelected(int layer, int x, int y)
		{
			return IsValid(layer, x, y) &&
				_selected[GetIndex(layer, x, y)];
		}

		public bool SetSelected(
			int layer,
			int x,
			int y,
			bool selected
		)
		{
			if(!IsValid(layer, x, y)) {
				return false;
			}
			int index = GetIndex(layer, x, y);
			if(_selected[index] == selected) {
				return false;
			}
			_selected[index] = selected;
			return true;
		}

		public void SetAll(bool selected)
		{
			Array.Fill(_selected, selected);
		}

		public bool SetLayer(int layer, bool selected)
		{
			if(layer < 0 || layer >= LayerCount) {
				return false;
			}
			Array.Fill(
				_selected,
				selected,
				layer * PixelsPerLayer,
				PixelsPerLayer
			);
			return true;
		}

		public bool[] CopyLayer(int layer)
		{
			if(layer < 0 || layer >= LayerCount) {
				throw new ArgumentOutOfRangeException(
					nameof(layer)
				);
			}
			bool[] result = new bool[PixelsPerLayer];
			Array.Copy(
				_selected,
				layer * PixelsPerLayer,
				result,
				0,
				result.Length
			);
			return result;
		}

		public int CountSelected(
			int layer,
			IReadOnlyList<bool>? available = null
		)
		{
			if(layer < 0 || layer >= LayerCount) {
				return 0;
			}
			if(available != null &&
				available.Count != PixelsPerLayer) {
				throw new ArgumentException(
					"The availability mask dimensions do not match the pixel selection.",
					nameof(available)
				);
			}
			int count = 0;
			int start = layer * PixelsPerLayer;
			for(int index = 0;
				index < PixelsPerLayer;
				index++) {
				if(_selected[start + index] &&
					(available == null ||
						available[index])) {
					count++;
				}
			}
			return count;
		}

		public int Apply(
			int layer,
			IReadOnlyList<bool> candidate,
			IReadOnlyList<bool> available,
			VoxelAreaMaskCombineMode combineMode,
			Action<int, bool, bool>? changed = null
		)
		{
			ArgumentNullException.ThrowIfNull(candidate);
			ArgumentNullException.ThrowIfNull(available);
			if(layer < 0 || layer >= LayerCount) {
				throw new ArgumentOutOfRangeException(
					nameof(layer)
				);
			}
			if(candidate.Count != PixelsPerLayer ||
				available.Count != PixelsPerLayer) {
				throw new ArgumentException(
					"Mask dimensions do not match the pixel selection."
				);
			}

			int changedCount = 0;
			int start = layer * PixelsPerLayer;
			for(int index = 0;
				index < PixelsPerLayer;
				index++) {
				bool before = _selected[start + index];
				bool operand = candidate[index] &&
					available[index];
				bool after = combineMode switch {
					VoxelAreaMaskCombineMode.Add =>
						before || operand,
					VoxelAreaMaskCombineMode.Subtract =>
						before && !operand,
					VoxelAreaMaskCombineMode.Intersect =>
						before && operand,
					_ => operand
				};
				// Unavailable source pixels can never become effective paint
				// selections, including through a previous or malformed mask.
				after &= available[index];
				if(before == after) {
					continue;
				}
				_selected[start + index] = after;
				changed?.Invoke(index, before, after);
				changedCount++;
			}
			return changedCount;
		}

		private bool IsValid(int layer, int x, int y)
		{
			return layer >= 0 && layer < LayerCount &&
				x >= 0 && y >= 0 &&
				x < Width && y < Height;
		}

		private int GetIndex(int layer, int x, int y)
		{
			return checked(
				layer * PixelsPerLayer + y * Width + x
			);
		}
	}
}
