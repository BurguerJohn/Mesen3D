using System;

namespace Mesen.Voxel
{
	// Internal authoring selection, stored by 8x8 cell rather than by tile
	// signature. Layer and cell bits are independent, so a future editor tool
	// can build single- or multi-layer selections without changing the shared
	// asset or element.json formats.
	public sealed class VoxelAreaTileSelectionMask
	{
		public const int CellSize = 8;

		private bool[] _selected = Array.Empty<bool>();

		public int ColumnCount { get; private set; }
		public int RowCount { get; private set; }
		public int LayerCount { get; private set; }

		public void Reset(
			int pixelWidth,
			int pixelHeight,
			int layerCount,
			bool selected = true
		)
		{
			if(pixelWidth < 0 || pixelHeight < 0 ||
				layerCount < 0) {
				throw new ArgumentOutOfRangeException(
					pixelWidth < 0
						? nameof(pixelWidth)
						: pixelHeight < 0
							? nameof(pixelHeight)
							: nameof(layerCount)
				);
			}
			ColumnCount =
				(pixelWidth + CellSize - 1) / CellSize;
			RowCount =
				(pixelHeight + CellSize - 1) / CellSize;
			LayerCount = layerCount;
			_selected = new bool[
				LayerCount * ColumnCount * RowCount
			];
			SetAll(selected);
		}

		public bool IsPixelSelected(
			int layer,
			int x,
			int y
		)
		{
			return x >= 0 && y >= 0 &&
				IsCellSelected(
					layer,
					x / CellSize,
					y / CellSize
				);
		}

		public bool IsCellSelected(
			int layer,
			int column,
			int row
		)
		{
			return layer >= 0 &&
				layer < LayerCount &&
				column >= 0 && row >= 0 &&
				column < ColumnCount && row < RowCount &&
				_selected[GetIndex(layer, column, row)];
		}

		public bool SetCellSelected(
			int layer,
			int column,
			int row,
			bool selected
		)
		{
			if(layer < 0 || layer >= LayerCount ||
				column < 0 || row < 0 ||
				column >= ColumnCount || row >= RowCount) {
				return false;
			}
			int index = GetIndex(layer, column, row);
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

		public bool SetLayerSelected(
			int layer,
			bool selected
		)
		{
			if(layer < 0 || layer >= LayerCount) {
				return false;
			}
			int start = layer * ColumnCount * RowCount;
			Array.Fill(
				_selected,
				selected,
				start,
				ColumnCount * RowCount
			);
			return true;
		}

		public bool SelectOnlyLayer(int layer)
		{
			if(layer < 0 || layer >= LayerCount) {
				return false;
			}
			SetAll(false);
			SetLayerSelected(layer, true);
			return true;
		}

		private int GetIndex(
			int layer,
			int column,
			int row
		)
		{
			return
				(layer * RowCount + row) *
					ColumnCount + column;
		}
	}
}
