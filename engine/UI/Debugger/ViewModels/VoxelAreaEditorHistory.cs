using System;
using System.Collections.Generic;

namespace Mesen.Debugger.ViewModels
{
	internal readonly record struct VoxelAreaMapEditKey(
		UInt64 Signature,
		VoxelAreaPaintChannel Channel,
		int PixelIndex
	);

	internal readonly record struct VoxelAreaMapEditDelta(
		VoxelAreaMapEditKey Key,
		byte Before,
		byte After
	);

	internal readonly record struct VoxelAreaMaskEditKey(
		int Layer,
		int PixelIndex
	);

	internal readonly record struct VoxelAreaMaskEditDelta(
		VoxelAreaMaskEditKey Key,
		bool Before,
		bool After
	);

	internal sealed class VoxelAreaEditTransaction
	{
		public string Name { get; }
		public IReadOnlyList<VoxelAreaMapEditDelta> MapDeltas {
			get;
		}
		public IReadOnlyList<VoxelAreaMaskEditDelta> MaskDeltas {
			get;
		}
		public long EstimatedBytes =>
			64L + MapDeltas.Count * 32L +
			MaskDeltas.Count * 16L;

		public VoxelAreaEditTransaction(
			string name,
			IReadOnlyList<VoxelAreaMapEditDelta> mapDeltas,
			IReadOnlyList<VoxelAreaMaskEditDelta> maskDeltas
		)
		{
			Name = name;
			MapDeltas = mapDeltas;
			MaskDeltas = maskDeltas;
		}
	}

	internal sealed class VoxelAreaEditTransactionBuilder
	{
		private readonly Dictionary<
			VoxelAreaMapEditKey,
			(byte Before, byte After)
		> _mapDeltas = new();
		private readonly Dictionary<
			VoxelAreaMaskEditKey,
			(bool Before, bool After)
		> _maskDeltas = new();

		public string Name { get; }

		public VoxelAreaEditTransactionBuilder(string name)
		{
			Name = String.IsNullOrWhiteSpace(name)
				? "Edit"
				: name.Trim();
		}

		public void RecordMap(
			VoxelAreaMapEditKey key,
			byte before,
			byte after
		)
		{
			if(_mapDeltas.TryGetValue(key, out var existing)) {
				if(existing.Before == after) {
					_mapDeltas.Remove(key);
				} else {
					_mapDeltas[key] = (existing.Before, after);
				}
			} else if(before != after) {
				_mapDeltas.Add(key, (before, after));
			}
		}

		public void RecordMask(
			VoxelAreaMaskEditKey key,
			bool before,
			bool after
		)
		{
			if(_maskDeltas.TryGetValue(key, out var existing)) {
				if(existing.Before == after) {
					_maskDeltas.Remove(key);
				} else {
					_maskDeltas[key] = (existing.Before, after);
				}
			} else if(before != after) {
				_maskDeltas.Add(key, (before, after));
			}
		}

		public VoxelAreaEditTransaction? Build()
		{
			if(_mapDeltas.Count == 0 && _maskDeltas.Count == 0) {
				return null;
			}
			List<VoxelAreaMapEditDelta> mapDeltas = new(
				_mapDeltas.Count
			);
			foreach(KeyValuePair<
				VoxelAreaMapEditKey,
				(byte Before, byte After)
			> pair in _mapDeltas) {
				mapDeltas.Add(new VoxelAreaMapEditDelta(
					pair.Key,
					pair.Value.Before,
					pair.Value.After
				));
			}
			List<VoxelAreaMaskEditDelta> maskDeltas = new(
				_maskDeltas.Count
			);
			foreach(KeyValuePair<
				VoxelAreaMaskEditKey,
				(bool Before, bool After)
			> pair in _maskDeltas) {
				maskDeltas.Add(new VoxelAreaMaskEditDelta(
					pair.Key,
					pair.Value.Before,
					pair.Value.After
				));
			}
			mapDeltas.Sort((left, right) => {
				int signature = left.Key.Signature.CompareTo(
					right.Key.Signature
				);
				if(signature != 0) return signature;
				int channel = left.Key.Channel.CompareTo(
					right.Key.Channel
				);
				return channel != 0
					? channel
					: left.Key.PixelIndex.CompareTo(
						right.Key.PixelIndex
					);
			});
			maskDeltas.Sort((left, right) => {
				int layer = left.Key.Layer.CompareTo(
					right.Key.Layer
				);
				return layer != 0
					? layer
					: left.Key.PixelIndex.CompareTo(
						right.Key.PixelIndex
					);
			});
			return new VoxelAreaEditTransaction(
				Name,
				mapDeltas,
				maskDeltas
			);
		}
	}

	internal sealed class VoxelAreaEditHistory
	{
		private const int MaximumTransactions = 128;
		private const long MaximumBytes = 32L * 1024 * 1024;
		private readonly List<VoxelAreaEditTransaction> _undo = new();
		private readonly List<VoxelAreaEditTransaction> _redo = new();
		private long _undoBytes;

		public bool CanUndo => _undo.Count > 0;
		public bool CanRedo => _redo.Count > 0;

		public void Push(VoxelAreaEditTransaction transaction)
		{
			ArgumentNullException.ThrowIfNull(transaction);
			_undo.Add(transaction);
			_undoBytes += transaction.EstimatedBytes;
			_redo.Clear();
			while(_undo.Count > MaximumTransactions ||
				_undoBytes > MaximumBytes) {
				_undoBytes -= _undo[0].EstimatedBytes;
				_undo.RemoveAt(0);
			}
		}

		public bool TryUndo(out VoxelAreaEditTransaction transaction)
		{
			if(_undo.Count == 0) {
				transaction = null!;
				return false;
			}
			int index = _undo.Count - 1;
			transaction = _undo[index];
			_undo.RemoveAt(index);
			_undoBytes -= transaction.EstimatedBytes;
			_redo.Add(transaction);
			return true;
		}

		public bool TryRedo(out VoxelAreaEditTransaction transaction)
		{
			if(_redo.Count == 0) {
				transaction = null!;
				return false;
			}
			int index = _redo.Count - 1;
			transaction = _redo[index];
			_redo.RemoveAt(index);
			_undo.Add(transaction);
			_undoBytes += transaction.EstimatedBytes;
			return true;
		}

		public void Clear()
		{
			_undo.Clear();
			_redo.Clear();
			_undoBytes = 0;
		}
	}
}
