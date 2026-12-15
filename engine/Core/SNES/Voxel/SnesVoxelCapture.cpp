#include "pch.h"
#include "SNES/Voxel/SnesVoxelCapture.h"
#include "SNES/Voxel/SnesVoxelSignatureDictionary.h"

#include <array>

namespace
{
	uint64_t RotateLeft(uint64_t value, int count)
	{
		return (value << count) | (value >> (64 - count));
	}

	uint64_t ReadLittleEndian64(const uint8_t* data)
	{
		uint64_t value = 0;
		for(int index = 7; index >= 0; index--) {
			value = (value << 8) | data[index];
		}
		return value;
	}

	uint32_t ReadLittleEndian32(const uint8_t* data)
	{
		return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
	}

	uint64_t XxHashRound(uint64_t accumulator, uint64_t lane)
	{
		constexpr uint64_t Prime1 = 11400714785074694791ULL;
		constexpr uint64_t Prime2 = 14029467366897019727ULL;
		accumulator += lane * Prime2;
		accumulator = RotateLeft(accumulator, 31);
		return accumulator * Prime1;
	}

	uint64_t XxHash64(const uint8_t* data, size_t length)
	{
		constexpr uint64_t Prime1 = 11400714785074694791ULL;
		constexpr uint64_t Prime2 = 14029467366897019727ULL;
		constexpr uint64_t Prime3 = 1609587929392839161ULL;
		constexpr uint64_t Prime4 = 9650029242287828579ULL;
		constexpr uint64_t Prime5 = 2870177450012600261ULL;
		size_t offset = 0;
		uint64_t hash = 0;

		if(length >= 32) {
			uint64_t v1 = Prime1 + Prime2;
			uint64_t v2 = Prime2;
			uint64_t v3 = 0;
			uint64_t v4 = 0 - Prime1;
			size_t limit = length - 32;
			do {
				v1 = XxHashRound(v1, ReadLittleEndian64(data + offset)); offset += 8;
				v2 = XxHashRound(v2, ReadLittleEndian64(data + offset)); offset += 8;
				v3 = XxHashRound(v3, ReadLittleEndian64(data + offset)); offset += 8;
				v4 = XxHashRound(v4, ReadLittleEndian64(data + offset)); offset += 8;
			} while(offset <= limit);

			hash = RotateLeft(v1, 1) + RotateLeft(v2, 7) + RotateLeft(v3, 12) + RotateLeft(v4, 18);
			for(uint64_t value : { v1, v2, v3, v4 }) {
				hash ^= XxHashRound(0, value);
				hash = hash * Prime1 + Prime4;
			}
		} else {
			hash = Prime5;
		}

		hash += length;
		while(offset + 8 <= length) {
			hash ^= XxHashRound(0, ReadLittleEndian64(data + offset));
			hash = RotateLeft(hash, 27) * Prime1 + Prime4;
			offset += 8;
		}
		if(offset + 4 <= length) {
			hash ^= (uint64_t)ReadLittleEndian32(data + offset) * Prime1;
			hash = RotateLeft(hash, 23) * Prime2 + Prime3;
			offset += 4;
		}
		while(offset < length) {
			hash ^= (uint64_t)data[offset] * Prime5;
			hash = RotateLeft(hash, 11) * Prime1;
			offset++;
		}

		hash ^= hash >> 33;
		hash *= Prime2;
		hash ^= hash >> 29;
		hash *= Prime3;
		hash ^= hash >> 32;
		return hash;
	}

	uint64_t ComputeSceneSignature(const SnesVoxelFrame& frame)
	{
		if(!frame.HasNoObjColors || frame.Height == 0 || frame.Height > SnesVoxelFrame::MaxHeight) {
			return 0;
		}

		// Versioned payload: version, little-endian dimensions, then the complete
		// OBJ-free RGB555 surface in little-endian order. The reusable thread-local
		// buffer avoids per-frame allocation in the emulation thread.
		thread_local std::array<uint8_t, 5 + SnesVoxelFrame::PixelCount * 2> payload = {};
		payload[0] = 1;
		uint16_t width = SnesVoxelFrame::Width;
		payload[1] = (uint8_t)width;
		payload[2] = (uint8_t)(width >> 8);
		payload[3] = (uint8_t)frame.Height;
		payload[4] = (uint8_t)(frame.Height >> 8);
		size_t pixelCount = (size_t)SnesVoxelFrame::Width * frame.Height;
		for(size_t index = 0; index < pixelCount; index++) {
			uint16_t color = frame.NoObjColors[index];
			payload[5 + index * 2] = (uint8_t)color;
			payload[6 + index * 2] = (uint8_t)(color >> 8);
		}
		return XxHash64(payload.data(), 5 + pixelCount * 2);
	}

	uint8_t ReadTransformedPixel(
		const uint8_t* pixels,
		uint8_t width,
		uint8_t height,
		uint8_t transform,
		uint16_t index
	)
	{
		uint8_t x = (uint8_t)(index % width);
		uint8_t y = (uint8_t)(index / width);
		if(transform & 0x01) {
			x = width - x - 1;
		}
		if(transform & 0x02) {
			y = height - y - 1;
		}
		return pixels[(uint16_t)y * width + x];
	}

	uint8_t SelectCanonicalTransform(const uint8_t* pixels, uint8_t width, uint8_t height)
	{
		uint8_t bestTransform = 0;
		uint16_t count = (uint16_t)width * height;
		for(uint8_t candidate = 1; candidate < 4; candidate++) {
			for(uint16_t index = 0; index < count; index++) {
				uint8_t candidatePixel = ReadTransformedPixel(pixels, width, height, candidate, index);
				uint8_t bestPixel = ReadTransformedPixel(pixels, width, height, bestTransform, index);
				if(candidatePixel < bestPixel) {
					bestTransform = candidate;
					break;
				}
				if(candidatePixel > bestPixel) {
					break;
				}
			}
		}
		return bestTransform;
	}

}

// The Inspector refreshes at 10 Hz, while a HardwareSprite can exist for a
// single 60 Hz frame. This bounded journal is intentionally private to this
// translation unit so the large fixed authoring entries do not inflate every
// SNES source file that includes SnesPpu.h. The emulation thread only takes the
// journal lock with try_lock and therefore never waits for authoring I/O.
class SnesVoxelHardwareObservationJournal
{
private:
	static constexpr uint16_t Capacity = 256;
	static constexpr uint16_t RecentCapacity = 2048;
	static constexpr uint16_t RecentProbeCount = 8;
	static constexpr uint64_t RepeatFrames = 300;
	static_assert(
		(RecentCapacity & (RecentCapacity - 1)) == 0,
		"Hardware observation recent capacity must remain a power of two"
	);

	struct Entry
	{
		uint64_t FrameNumber = 0;
		SnesVoxelHardwareSprite Sprite = {};
		uint8_t Pixels[64 * 64] = {};
		uint16_t Colors[64 * 64] = {};
	};

	struct RecentEntry
	{
		uint64_t Signature = 0;
		uint64_t FrameNumber = 0;
	};

	std::unique_ptr<Entry[]> _entries;
	std::unique_ptr<RecentEntry[]> _recent;
	mutable std::mutex _lock;
	std::atomic<bool> _enabled = false;
	std::atomic<uint64_t> _dropCount = 0;
	uint16_t _readIndex = 0;
	uint16_t _writeIndex = 0;
	uint16_t _count = 0;

	void ResetLocked()
	{
		_readIndex = 0;
		_writeIndex = 0;
		_count = 0;
		_dropCount.store(0, std::memory_order_release);
		if(_recent != nullptr) {
			memset(
				_recent.get(),
				0,
				sizeof(RecentEntry) * RecentCapacity
			);
		}
	}

	bool WasRecentlyQueued(
		uint64_t signature,
		uint64_t frameNumber,
		uint16_t& recentIndex
	) const
	{
		const uint16_t mask = RecentCapacity - 1;
		const uint16_t firstIndex =
			(uint16_t)((signature ^ (signature >> 32)) & mask);
		uint16_t oldestIndex = firstIndex;
		uint64_t oldestFrame = UINT64_MAX;
		for(uint16_t probe = 0; probe < RecentProbeCount; probe++) {
			const uint16_t index = (firstIndex + probe) & mask;
			const RecentEntry& recent = _recent[index];
			if(recent.Signature == signature) {
				recentIndex = index;
				return frameNumber >= recent.FrameNumber &&
					frameNumber - recent.FrameNumber < RepeatFrames;
			}
			if(recent.Signature == 0) {
				recentIndex = index;
				return false;
			}
			if(recent.FrameNumber < oldestFrame) {
				oldestFrame = recent.FrameNumber;
				oldestIndex = index;
			}
		}
		recentIndex = oldestIndex;
		return false;
	}

public:
	void SetEnabled(bool enabled)
	{
		if(!enabled) {
			_enabled.store(false, std::memory_order_release);
			std::lock_guard<std::mutex> lock(_lock);
			ResetLocked();
			_entries.reset();
			_recent.reset();
			return;
		}

		std::lock_guard<std::mutex> lock(_lock);
		if(_entries == nullptr) {
			_entries = std::make_unique<Entry[]>(Capacity);
		}
		if(_recent == nullptr) {
			_recent = std::make_unique<RecentEntry[]>(RecentCapacity);
		}
		ResetLocked();
		_enabled.store(true, std::memory_order_release);
	}

	void Reset()
	{
		std::lock_guard<std::mutex> lock(_lock);
		ResetLocked();
	}

	void Publish(const SnesVoxelFrame& frame)
	{
		if(!_enabled.load(std::memory_order_acquire)) {
			return;
		}
		std::unique_lock<std::mutex> lock(_lock, std::try_to_lock);
		if(!lock.owns_lock()) {
			_dropCount.fetch_add(1, std::memory_order_relaxed);
			return;
		}
		if(_entries == nullptr || _recent == nullptr) {
			return;
		}

		for(uint16_t spriteIndex = 0;
			spriteIndex < SnesVoxelFrame::HardwareSpriteCount;
			spriteIndex++) {
			const SnesVoxelHardwareSprite& sprite =
				frame.HardwareSprites[spriteIndex];
			if(sprite.Observed == 0 || sprite.Signature == 0 ||
				sprite.PixelCount == 0 || sprite.PixelCount > 64 * 64 ||
				sprite.PixelOffset > frame.HardwareSpritePixelCount ||
				sprite.PixelCount >
					frame.HardwareSpritePixelCount - sprite.PixelOffset) {
				continue;
			}

			uint16_t recentIndex = 0;
			if(WasRecentlyQueued(
				sprite.Signature,
				frame.FrameNumber,
				recentIndex
			)) {
				continue;
			}
			if(_count >= Capacity) {
				// Do not mark it as recent: a later frame can retry after a drain.
				_dropCount.fetch_add(1, std::memory_order_relaxed);
				continue;
			}

			Entry& destination = _entries[_writeIndex];
			destination.FrameNumber = frame.FrameNumber;
			destination.Sprite = sprite;
			destination.Sprite.PixelOffset = 0;
			memcpy(
				destination.Pixels,
				frame.HardwareSpritePixels + sprite.PixelOffset,
				sprite.PixelCount
			);
			memcpy(
				destination.Colors,
				frame.HardwareSpriteColors + sprite.PixelOffset,
				(size_t)sprite.PixelCount * sizeof(uint16_t)
			);
			_writeIndex = (_writeIndex + 1) % Capacity;
			_count++;
			_recent[recentIndex].Signature = sprite.Signature;
			_recent[recentIndex].FrameNumber = frame.FrameNumber;
		}
	}

	uint32_t Drain(
		uint64_t* frameNumbers,
		SnesVoxelHardwareSprite* sprites,
		uint32_t spriteCapacity,
		uint8_t* canonicalPixels,
		uint16_t* canonicalColors,
		uint32_t pixelCapacity,
		uint32_t& pixelCount,
		uint64_t& dropCount
	)
	{
		pixelCount = 0;
		dropCount = _dropCount.load(std::memory_order_acquire);
		if(frameNumbers == nullptr || sprites == nullptr ||
			canonicalPixels == nullptr || canonicalColors == nullptr ||
			spriteCapacity == 0 || pixelCapacity == 0) {
			return 0;
		}

		std::lock_guard<std::mutex> lock(_lock);
		if(_entries == nullptr) {
			return 0;
		}
		uint32_t outputCount = 0;
		while(outputCount < spriteCapacity && _count > 0) {
			const Entry& source = _entries[_readIndex];
			const uint32_t sourcePixelCount = source.Sprite.PixelCount;
			if(sourcePixelCount == 0 ||
				sourcePixelCount > pixelCapacity - pixelCount) {
				break;
			}

			frameNumbers[outputCount] = source.FrameNumber;
			sprites[outputCount] = source.Sprite;
			sprites[outputCount].PixelOffset = pixelCount;
			memcpy(
				canonicalPixels + pixelCount,
				source.Pixels,
				sourcePixelCount
			);
			memcpy(
				canonicalColors + pixelCount,
				source.Colors,
				(size_t)sourcePixelCount * sizeof(uint16_t)
			);
			pixelCount += sourcePixelCount;
			outputCount++;
			_readIndex = (_readIndex + 1) % Capacity;
			_count--;
		}
		return outputCount;
	}
};

SnesVoxelCapture::SnesVoxelCapture() = default;
SnesVoxelCapture::~SnesVoxelCapture() = default;

uint64_t SnesVoxelCapture::ComputeBgTileSignature(const uint16_t* vram, uint16_t tileStart, uint8_t bpp)
{
	if(vram == nullptr || (bpp != 2 && bpp != 4 && bpp != 8)) {
		return 0;
	}
	std::array<uint8_t, 66> payload;
	payload[0] = 1;
	payload[1] = bpp;
	for(uint8_t y = 0; y < 8; y++) {
		for(uint8_t x = 0; x < 8; x++) {
			uint8_t color = 0;
			uint8_t shift = 7 - x;
			for(uint8_t pair = 0; pair < bpp / 2; pair++) {
				uint16_t planes = vram[(tileStart + y + (pair << 3)) & 0x7FFF];
				color |= ((planes >> shift) & 0x01) << (pair * 2);
				color |= ((planes >> (shift + 8)) & 0x01) << (pair * 2 + 1);
			}
			payload[2 + y * 8 + x] = color;
		}
	}
	return XxHash64(payload.data(), payload.size());
}

uint64_t SnesVoxelCapture::ComputeBgTileOpaqueMask(
	const uint16_t* vram,
	uint16_t tileStart,
	uint8_t bpp
)
{
	if(vram == nullptr || (bpp != 2 && bpp != 4 && bpp != 8)) {
		return 0;
	}
	uint64_t opaqueMask = 0;
	for(uint8_t y = 0; y < 8; y++) {
		for(uint8_t x = 0; x < 8; x++) {
			uint8_t color = 0;
			const uint8_t shift = 7 - x;
			for(uint8_t pair = 0; pair < bpp / 2; pair++) {
				const uint16_t planes =
					vram[(tileStart + y + (pair << 3)) & 0x7FFF];
				color |= ((planes >> shift) & 0x01) << (pair * 2);
				color |= ((planes >> (shift + 8)) & 0x01) <<
					(pair * 2 + 1);
			}
			if(color != 0) {
				opaqueMask |= uint64_t(1) << (y * 8 + x);
			}
		}
	}
	return opaqueMask;
}

void SnesVoxelCapture::RecordBgTileIdentity(
	BgTileSignatureCacheEntry& entry
)
{
	if(!_frameStarted || entry.Signature == 0) {
		return;
	}
	SnesVoxelFrame& frame = _frames[_writeIndex];
	if(entry.RecordedFrameNumber == frame.FrameNumber &&
		entry.RecordedSignature == entry.Signature) {
		return;
	}
	entry.RecordedFrameNumber = frame.FrameNumber;
	entry.RecordedSignature = entry.Signature;
	if(frame.BgTileIdentityCount >=
		SnesVoxelFrame::MaxBgTileIdentityCount) {
		return;
	}
	SnesVoxelBgTileIdentity& identity =
		frame.BgTileIdentities[frame.BgTileIdentityCount++];
	identity.Signature = entry.Signature;
	identity.OpaqueMask = entry.OpaqueMask;
}

uint64_t SnesVoxelCapture::GetBgTileSignature(
	const uint16_t* vram,
	uint16_t tileStart,
	uint8_t bpp
)
{
	if(vram == nullptr || (bpp != 2 && bpp != 4 && bpp != 8)) {
		return 0;
	}

	const uint16_t normalizedTileStart =
		tileStart & 0x7FFF;
	const uint32_t cacheHash =
		(uint32_t)normalizedTileStart * 2654435761U ^
		(uint32_t)bpp * 2246822519U;
	BgTileSignatureCacheEntry& entry =
		_bgTileSignatureCache[
			cacheHash & (BgTileSignatureCacheSize - 1)
		];
	const uint8_t wordCount = bpp * 4;
	bool unchanged =
		entry.Valid &&
		entry.TileStart == normalizedTileStart &&
		entry.Bpp == bpp;
	if(unchanged) {
		for(uint8_t wordIndex = 0;
			wordIndex < wordCount;
			wordIndex++) {
			if(entry.Words[wordIndex] !=
				vram[
					(normalizedTileStart + wordIndex) &
					0x7FFF
				]) {
				unchanged = false;
				break;
			}
		}
	}
	if(unchanged) {
		RecordBgTileIdentity(entry);
		return entry.Signature;
	}

	entry.TileStart = normalizedTileStart;
	entry.Bpp = bpp;
	entry.Valid = true;
	for(uint8_t wordIndex = 0;
		wordIndex < wordCount;
		wordIndex++) {
		entry.Words[wordIndex] =
			vram[
				(normalizedTileStart + wordIndex) &
				0x7FFF
			];
	}
	entry.Signature =
		ComputeBgTileSignature(vram, normalizedTileStart, bpp);
	entry.OpaqueMask =
		ComputeBgTileOpaqueMask(vram, normalizedTileStart, bpp);
	RecordBgTileIdentity(entry);
	return entry.Signature;
}

void SnesVoxelCapture::SetEnabled(bool enabled)
{
	if(enabled) {
		// The renderer asserts ownership every frame and authoring tools may do so
		// from the UI thread. Once enabled, the optional full-BG buffers already
		// have their required capacity; do not reacquire all three frame locks.
		if(IsEnabled()) {
			_fullBgReleasePending.store(
				false,
				std::memory_order_release
			);
			return;
		}
		_fullBgReleasePending.store(false, std::memory_order_release);
		const size_t fullBgCapacity =
			(size_t)SnesVoxelFrame::BgLayerCount *
			SnesVoxelFrame::PixelCount;
		for(uint8_t index = 0;
			index < FrameBufferCount;
			index++) {
			std::lock_guard<std::mutex> lock(_frameLocks[index]);
			if(_frames[index].FullBgLayers.size() !=
				fullBgCapacity) {
				_frames[index].FullBgLayers.resize(
					fullBgCapacity
				);
			}
		}
		_enabled.store(true, std::memory_order_release);
		return;
	}
	_enabled.store(false, std::memory_order_release);
	_fullBgReleasePending.store(true, std::memory_order_release);
	TryReleaseOptionalBuffers();
}

bool SnesVoxelCapture::IsEnabled() const
{
	return _enabled.load(std::memory_order_acquire);
}

bool SnesVoxelCapture::SetAuthoringEnabled(bool enabled)
{
	if(enabled) {
		_authoringReleasePending.store(false, std::memory_order_release);
		for(uint8_t index = 0; index < FrameBufferCount; index++) {
			std::unique_lock<std::mutex> lock(
				_frameLocks[index],
				std::try_to_lock
			);
			if(!lock.owns_lock()) {
				return false;
			}
			if(_authoringLayers[index] == nullptr) {
				try {
					_authoringLayers[index] =
						std::make_unique<SnesVoxelAuthoringPixel[]>(
							(size_t)AuthoringLayerCount *
							SnesVoxelFrame::PixelCount
						);
				} catch(const std::bad_alloc&) {
					return false;
				}
			}
		}
		_authoringEnabled.store(true, std::memory_order_release);
		return true;
	}
	// Stop new scanline writes before attempting to reclaim any slot. A slot
	// currently owned by the PPU or an authoring reader is skipped, never waited
	// on, and retried at a later frame boundary.
	_authoringEnabled.store(false, std::memory_order_release);
	_authoringReleasePending.store(true, std::memory_order_release);
	TryReleaseOptionalBuffers();
	return true;
}

bool SnesVoxelCapture::IsAuthoringEnabled() const
{
	return _authoringEnabled.load(std::memory_order_acquire);
}

void SnesVoxelCapture::SetSceneSignatureEnabled(bool enabled)
{
	_sceneSignatureEnabled.store(enabled, std::memory_order_release);
}

void SnesVoxelCapture::SetCompressedSignatureShadowEnabled(bool enabled)
{
	if(enabled) {
		// Allocate lazily: the authoritative capture ABI does not need either
		// object while the compression experiment is disabled.
		std::array<std::unique_lock<std::mutex>, FrameBufferCount> locks;
		for(uint8_t index = 0; index < FrameBufferCount; index++) {
			locks[index] = std::unique_lock<std::mutex>(_frameLocks[index]);
		}
		if(_compressedSignatures == nullptr) {
			_compressedSignatures =
				std::make_unique<SnesVoxelCompressedSignatureFrame[]>(
					FrameBufferCount
				);
		}
		if(_signatureDictionaryBuilder == nullptr) {
			_signatureDictionaryBuilder =
				std::make_unique<SnesVoxelSignatureDictionaryBuilder>();
		}
		_compressedSignatureReleasePending.store(
			false,
			std::memory_order_release
		);
		_compressedSignatureShadowEnabled.store(
			true,
			std::memory_order_release
		);
		return;
	}
	_compressedSignatureShadowEnabled.store(
		false,
		std::memory_order_release
	);
	_compressedSignatureReleasePending.store(
		true,
		std::memory_order_release
	);
	TryReleaseOptionalBuffers();
}

bool SnesVoxelCapture::IsCompressedSignatureShadowEnabled() const
{
	return _compressedSignatureShadowEnabled.load(std::memory_order_acquire);
}

void SnesVoxelCapture::TryReleaseOptionalBuffers()
{
	if(_fullBgReleasePending.load(std::memory_order_acquire) &&
		!IsEnabled()) {
		std::array<std::unique_lock<std::mutex>, FrameBufferCount> locks;
		for(uint8_t index = 0; index < FrameBufferCount; index++) {
			locks[index] = std::unique_lock<std::mutex>(
				_frameLocks[index], std::try_to_lock
			);
		}
		const bool complete = std::all_of(
			locks.begin(), locks.end(),
			[](const std::unique_lock<std::mutex>& lock) {
				return lock.owns_lock();
			}
		);
		if(complete) {
			for(SnesVoxelFrame& frame : _frames) {
				std::vector<SnesVoxelBgLayerPixel>().swap(frame.FullBgLayers);
			}
			_fullBgReleasePending.store(false, std::memory_order_release);
		}
	}

	if(_authoringReleasePending.load(std::memory_order_acquire) &&
		!IsAuthoringEnabled()) {
		std::array<std::unique_lock<std::mutex>, FrameBufferCount> locks;
		for(uint8_t index = 0; index < FrameBufferCount; index++) {
			locks[index] = std::unique_lock<std::mutex>(
				_frameLocks[index],
				std::try_to_lock
			);
		}
		const bool complete = std::all_of(
			locks.begin(), locks.end(),
			[](const std::unique_lock<std::mutex>& lock) {
				return lock.owns_lock();
			}
		);
		if(complete) {
			for(auto& layer : _authoringLayers) layer.reset();
			_authoringReleasePending.store(
				false,
				std::memory_order_release
			);
		}
	}

	if(_compressedSignatureReleasePending.load(
			std::memory_order_acquire
		) && !IsCompressedSignatureShadowEnabled()) {
		std::array<std::unique_lock<std::mutex>, FrameBufferCount> locks;
		for(uint8_t index = 0; index < FrameBufferCount; index++) {
			locks[index] = std::unique_lock<std::mutex>(
				_frameLocks[index],
				std::try_to_lock
			);
		}
		const bool complete = std::all_of(
			locks.begin(), locks.end(),
			[](const std::unique_lock<std::mutex>& lock) {
				return lock.owns_lock();
			}
		);
		if(complete) {
			// All slots remain locked while both the frame-local dictionaries and
			// shared builder scratch are released. Keep the tiny owner objects
			// allocated after first use: readers can test the feature flag without
			// racing a unique_ptr reset, while every payload capacity is returned.
			if(_compressedSignatures != nullptr) {
				for(uint8_t index = 0; index < FrameBufferCount; index++) {
					_compressedSignatures[index].Clear(true);
				}
			}
			if(_signatureDictionaryBuilder != nullptr) {
				_signatureDictionaryBuilder->ReleaseScratch();
			}
			_compressedSignatureReleasePending.store(
				false,
				std::memory_order_release
			);
		}
	}
}

void SnesVoxelCapture::BuildCompressedSignatureShadow(
	SnesVoxelFrame& frame
)
{
	if(_compressedSignatures == nullptr ||
		_signatureDictionaryBuilder == nullptr) {
		return;
	}
	SnesVoxelCompressedSignatureFrame& output =
		_compressedSignatures[_writeIndex];
	if(!IsCompressedSignatureShadowEnabled() || frame.Height == 0 ||
		frame.Height > SnesVoxelFrame::MaxHeight) {
		output.Clear();
		return;
	}

	SnesVoxelSignatureSurfaceView surfaces[
		SnesVoxelCompressedSignatureFrame::MaximumSurfaceCount
	] = {};
	surfaces[0] = {
		reinterpret_cast<const uint8_t*>(frame.BgTileSignatures),
		sizeof(uint64_t)
	};
	surfaces[1] = {
		reinterpret_cast<const uint8_t*>(frame.ObjTileSignatures),
		sizeof(uint64_t)
	};
	for(uint8_t layer = 0; layer < SnesVoxelFrame::BgLayerCount; layer++) {
		const SnesVoxelBgLayerPixel* pixels = frame.GetFullBgLayer(layer);
		if(pixels == nullptr) {
			output.Clear();
			return;
		}
		surfaces[2 + layer] = {
			reinterpret_cast<const uint8_t*>(&pixels[0].TileSignature),
			sizeof(SnesVoxelBgLayerPixel)
		};
	}
	_signatureDictionaryBuilder->Build(
		surfaces,
		SnesVoxelCompressedSignatureFrame::MaximumSurfaceCount,
		SnesVoxelFrame::Width,
		frame.Height,
		output
	);
}

void SnesVoxelCapture::SetHardwareObservationJournalEnabled(bool enabled)
{
	if(enabled && _hardwareObservationJournal == nullptr) {
		_hardwareObservationJournal =
			std::make_unique<SnesVoxelHardwareObservationJournal>();
	}
	if(_hardwareObservationJournal != nullptr) {
		_hardwareObservationJournal->SetEnabled(enabled);
		if(!enabled) {
			_hardwareObservationJournal.reset();
		}
	}
}

void SnesVoxelCapture::ResetHardwareObservationJournal()
{
	if(_hardwareObservationJournal != nullptr) {
		_hardwareObservationJournal->Reset();
	}
}

void SnesVoxelCapture::PublishHardwareObservations(
	const SnesVoxelFrame& frame
)
{
	if(_hardwareObservationJournal != nullptr) {
		_hardwareObservationJournal->Publish(frame);
	}
}

uint32_t SnesVoxelCapture::DrainHardwareObservations(
	uint64_t* frameNumbers,
	SnesVoxelHardwareSprite* sprites,
	uint32_t spriteCapacity,
	uint8_t* canonicalPixels,
	uint16_t* canonicalColors,
	uint32_t pixelCapacity,
	uint32_t& pixelCount,
	uint64_t& dropCount
)
{
	if(_hardwareObservationJournal != nullptr) {
		return _hardwareObservationJournal->Drain(
			frameNumbers,
			sprites,
			spriteCapacity,
			canonicalPixels,
			canonicalColors,
			pixelCapacity,
			pixelCount,
			dropCount
		);
	}
	pixelCount = 0;
	dropCount = 0;
	return 0;
}

void SnesVoxelCapture::BeginFrame(uint64_t frameNumber)
{
	TryReleaseOptionalBuffers();
	if(!IsEnabled()) {
		return;
	}

	_frameStarted = false;
	uint8_t publishedIndex = _publishedIndex.load(std::memory_order_acquire);
	for(uint8_t offset = 1; offset <= FrameBufferCount; offset++) {
		uint8_t candidateIndex = (_writeIndex + offset) % FrameBufferCount;
		if(candidateIndex == publishedIndex) {
			continue;
		}

		std::unique_lock<std::mutex> candidateLock(_frameLocks[candidateIndex], std::try_to_lock);
		if(candidateLock.owns_lock()) {
			_writeIndex = candidateIndex;
			_writeLock = std::move(candidateLock);
			_frameStarted = true;
			break;
		}
	}

	if(!_frameStarted) {
		// Rendering/debug readers must never stall the emulation thread. If all
		// history slots are in use, drop this visual capture frame.
		return;
	}

	SnesVoxelFrame& frame = _frames[_writeIndex];
	frame.FrameNumber = frameNumber;
	frame.SceneSignature = 0;
	frame.Height = 0;
	frame.HasNoObjColors = true;
	frame.HasFullBgLayers = true;
	if(frame.FullBgLayers.size() !=
		(size_t)SnesVoxelFrame::BgLayerCount *
			SnesVoxelFrame::PixelCount) {
		frame.FullBgLayers.resize(
			(size_t)SnesVoxelFrame::BgLayerCount *
				SnesVoxelFrame::PixelCount
		);
	}
	frame.VisibleObjPixelCount = 0;
	frame.HardwareSpritePixelCount = 0;
	frame.BgTileIdentityCount = 0;
	memset(frame.HardwareSprites, 0, sizeof(frame.HardwareSprites));
	memset(
		_hardwareTileIdentities[_writeIndex],
		0,
		sizeof(_hardwareTileIdentities[_writeIndex])
	);
}

void SnesVoxelCapture::CaptureHardwareSprites(
	const uint8_t* oamRam,
	const uint16_t* vram,
	const uint16_t* cgram,
	uint8_t oamMode,
	uint16_t oamBaseAddress,
	uint16_t oamAddressOffset
)
{
	if(!IsEnabled() || !_frameStarted || oamRam == nullptr || vram == nullptr || cgram == nullptr) {
		return;
	}

	static constexpr uint8_t OamWidth[16] = { 8, 8, 8, 16, 16, 32, 16, 16, 16, 32, 64, 32, 64, 64, 32, 32 };
	static constexpr uint8_t OamHeight[16] = { 8, 8, 8, 16, 16, 32, 32, 32, 16, 32, 64, 32, 64, 64, 64, 32 };
	static constexpr uint16_t Sign[2] = { 0x0000, 0xFF00 };
	std::array<uint8_t, 64 * 64> displayedPixels;
	std::array<uint8_t, 64 * 64> croppedPixels;
	std::array<uint8_t, 5 + 64 * 64> signaturePayload;
	SnesVoxelFrame& frame = _frames[_writeIndex];

	for(uint16_t oamIndex = 0; oamIndex < SnesVoxelFrame::HardwareSpriteCount; oamIndex++) {
		SnesVoxelHardwareSprite& output = frame.HardwareSprites[oamIndex];
		uint8_t highTableValue = oamRam[0x200 | (oamIndex >> 2)] >> ((oamIndex << 1) & 0x06);
		int16_t hardwareX = (int16_t)(Sign[highTableValue & 0x01] | oamRam[oamIndex << 2]);
		uint8_t hardwareY = oamRam[(oamIndex << 2) + 1];
		uint8_t mode = oamMode | ((highTableValue & 0x02) << 2);
		uint8_t hardwareWidth = OamWidth[mode];
		uint8_t hardwareHeight = OamHeight[mode];
		uint8_t tile = oamRam[(oamIndex << 2) + 2];
		uint8_t flags = oamRam[(oamIndex << 2) + 3];
		uint8_t palette = (flags >> 1) & 0x07;
		bool useSecondTable = (flags & 0x01) != 0;
		bool flipX = (flags & 0x40) != 0;
		bool flipY = (flags & 0x80) != 0;
		HardwareTileIdentity& tileIdentity =
			_hardwareTileIdentities[_writeIndex][oamIndex];
		tileIdentity.TileColumns = (hardwareWidth + 7) >> 3;
		tileIdentity.TileRows = (hardwareHeight + 7) >> 3;
		tileIdentity.Width = hardwareWidth;
		tileIdentity.Height = hardwareHeight;
		tileIdentity.FlipX = flipX;
		tileIdentity.FlipY = flipY;

		uint8_t minX = hardwareWidth;
		uint8_t minY = hardwareHeight;
		uint8_t maxX = 0;
		uint8_t maxY = 0;
		uint16_t opaqueCount = 0;
		for(uint8_t y = 0; y < hardwareHeight; y++) {
			int sourceY = y;
			if(flipY) {
				sourceY = y < hardwareWidth ? hardwareWidth - 1 - y : hardwareWidth * 3 - 1 - y;
			}
			uint8_t tileRow = (uint8_t)(((tile >> 4) + (sourceY >> 3)) & 0x0F);
			uint8_t pixelY = sourceY & 0x07;
			bool hasCachedTile = false;
			uint16_t cachedTileStart = 0;
			uint16_t planes01 = 0;
			uint16_t planes23 = 0;
			for(uint8_t x = 0; x < hardwareWidth; x++) {
				uint8_t sourceX = flipX ? hardwareWidth - x - 1 : x;
				uint8_t tileColumn = (uint8_t)(((tile & 0x0F) + (sourceX >> 3)) & 0x0F);
				uint8_t tileIndex = (tileRow << 4) | tileColumn;
				uint16_t tileStart = oamBaseAddress + (tileIndex << 4) +
					(useSecondTable ? oamAddressOffset : 0);
				uint8_t tileSlot =
					(uint8_t)((sourceY >> 3) * 8 + (sourceX >> 3));
				if(tileIdentity.Signatures[tileSlot] == 0) {
					tileIdentity.Signatures[tileSlot] =
						GetBgTileSignature(vram, tileStart, 4);
				}
				if(!hasCachedTile || tileStart != cachedTileStart) {
					cachedTileStart = tileStart;
					planes01 =
						vram[(tileStart + pixelY) & 0x7FFF];
					planes23 =
						vram[(tileStart + pixelY + 8) & 0x7FFF];
					hasCachedTile = true;
				}
				const uint8_t shift =
					7 - (sourceX & 0x07);
				uint8_t color =
					(planes01 >> shift) & 0x01;
				color |=
					(planes01 >> (7 + shift)) & 0x02;
				color |=
					((planes23 >> shift) & 0x01) << 2;
				color |=
					((planes23 >> (7 + shift)) & 0x02) << 2;
				displayedPixels[(uint16_t)y * hardwareWidth + x] = color;
				if(color != 0) {
					minX = std::min(minX, x);
					minY = std::min(minY, y);
					maxX = std::max(maxX, x);
					maxY = std::max(maxY, y);
					opaqueCount++;
				}
			}
		}

		output.OamIndex = (uint8_t)oamIndex;
		output.Palette = palette;
		output.Priority = (flags >> 4) & 0x03;
		output.HardwareX = hardwareX;
		output.HardwareY = hardwareY;
		if(opaqueCount == 0) {
			continue;
		}

		uint8_t width = maxX - minX + 1;
		uint8_t height = maxY - minY + 1;
		uint16_t pixelCount = (uint16_t)width * height;
		if(frame.HardwareSpritePixelCount + pixelCount > SnesVoxelFrame::MaxHardwareSpritePixels) {
			break;
		}
		for(uint8_t y = 0; y < height; y++) {
			for(uint8_t x = 0; x < width; x++) {
				croppedPixels[(uint16_t)y * width + x] =
					displayedPixels[(uint16_t)(minY + y) * hardwareWidth + minX + x];
			}
		}

		uint8_t canonicalTransform = SelectCanonicalTransform(croppedPixels.data(), width, height);
		output.PixelOffset = frame.HardwareSpritePixelCount;
		output.X = hardwareX + minX;
		output.Y = hardwareY + minY;
		output.PixelCount = pixelCount;
		output.OpaquePixelCount = opaqueCount;
		output.Width = width;
		output.Height = height;
		output.CanonicalTransform = canonicalTransform;
		output.CropX = minX;
		output.CropY = minY;
		signaturePayload[0] = 1;
		signaturePayload[1] = width;
		signaturePayload[2] = 0;
		signaturePayload[3] = height;
		signaturePayload[4] = 0;
		for(uint16_t index = 0; index < pixelCount; index++) {
			uint8_t color = ReadTransformedPixel(croppedPixels.data(), width, height, canonicalTransform, index);
			frame.HardwareSpritePixels[output.PixelOffset + index] = color;
			frame.HardwareSpriteColors[output.PixelOffset + index] =
				color == 0 ? 0 : cgram[128 + (palette << 4) + color];
			signaturePayload[5 + index] = color;
		}
		output.Signature = XxHash64(signaturePayload.data(), 5 + pixelCount);
		frame.HardwareSpritePixelCount += pixelCount;
	}
}

void SnesVoxelCapture::CaptureScanline(
	uint16_t scanline,
	const uint8_t* colors,
	const uint8_t* palettes,
	const uint8_t* priorities,
	const uint8_t* oamIndexes,
	const uint16_t* cgram,
	const uint16_t* noObjColors,
	const uint16_t* objPresentationColors,
	const uint16_t* bgPresentationColors,
	const uint8_t* objCompositionPriorities,
	const uint8_t* bgMainScreenFlags,
	const uint8_t* bgLayerIndexes,
	const uint64_t* bgTileSignatures,
	const uint8_t* bgTileUv,
	const SnesVoxelAuthoringPixel* bgAuthoringPixels,
	bool noObjColorsValid,
	bool fullBgLayersValid,
	uint8_t screenBrightness
)
{
	if(!IsEnabled() || !_frameStarted || scanline >= SnesVoxelFrame::MaxHeight) {
		return;
	}

	SnesVoxelFrame& frame = _frames[_writeIndex];
	const size_t scanlineOffset =
		(size_t)scanline * SnesVoxelFrame::Width;
	SnesVoxelObjPixel* output =
		frame.ObjPixels + scanlineOffset;
	uint16_t* objColors =
		frame.ObjColors + scanlineOffset;
	uint16_t* presentationColors =
		frame.ObjPresentationColors + scanlineOffset;
	uint8_t* objPriorities =
		frame.ObjCompositionPriorities + scanlineOffset;
	uint16_t* canonicalIndexes =
		frame.ObjCanonicalIndexes + scanlineOffset;
	uint64_t* objTileSignatures =
		frame.ObjTileSignatures + scanlineOffset;
	uint8_t* objTileUv =
		frame.ObjTileUv + scanlineOffset;
	// Initialize only the scanline that is about to be published. The former
	// BeginFrame clears touched every maximum-size surface and then overwrote
	// most BG data immediately below, wasting over a megabyte of writes/frame.
	memset(
		output,
		0,
		SnesVoxelFrame::Width * sizeof(SnesVoxelObjPixel)
	);
	memset(
		objColors,
		0,
		SnesVoxelFrame::Width * sizeof(uint16_t)
	);
	memset(objPriorities, 0, SnesVoxelFrame::Width);
	memset(
		canonicalIndexes,
		0xFF,
		SnesVoxelFrame::Width * sizeof(uint16_t)
	);
	memset(
		objTileSignatures,
		0,
		SnesVoxelFrame::Width * sizeof(uint64_t)
	);
	memset(objTileUv, 0, SnesVoxelFrame::Width);
	for(uint16_t x = 0; x < SnesVoxelFrame::Width; x++) {
		if(colors[x] != 0 && priorities[x] <= 3) {
			output[x].ColorIndex = colors[x];
			output[x].Palette = palettes[x];
			output[x].Priority = priorities[x];
			output[x].OamIndex = oamIndexes[x];
			objColors[x] = cgram[128 + (palettes[x] << 4) + colors[x]];
			presentationColors[x] = objPresentationColors != nullptr
				? objPresentationColors[x]
				: objColors[x];
			if(frame.VisibleObjPixelCount <
				SnesVoxelFrame::PixelCount) {
				frame.VisibleObjPixelOffsets[
					frame.VisibleObjPixelCount++
				] = (uint16_t)(scanlineOffset + x);
			}
			if(objCompositionPriorities != nullptr) {
				objPriorities[x] =
					objCompositionPriorities[x] & 0x0F;
			}
			if(oamIndexes[x] <
				SnesVoxelFrame::HardwareSpriteCount) {
				uint64_t candidateTileSignature = 0;
				uint8_t candidateTileUv = 0;
				const HardwareTileIdentity& tileIdentity =
					_hardwareTileIdentities[_writeIndex][oamIndexes[x]];
				const SnesVoxelHardwareSprite& hardware =
					frame.HardwareSprites[oamIndexes[x]];
				int displayedX = (int)x - hardware.HardwareX;
				int displayedY =
					(uint8_t)(scanline - hardware.HardwareY);
				if(displayedX >= 0 && displayedY >= 0 &&
					displayedX < tileIdentity.Width &&
					displayedY < tileIdentity.Height) {
					int sourceX = tileIdentity.FlipX
						? tileIdentity.Width - displayedX - 1
						: displayedX;
					int sourceY = displayedY;
					if(tileIdentity.FlipY) {
						sourceY =
							displayedY < tileIdentity.Width
								? tileIdentity.Width -
									displayedY - 1
								: tileIdentity.Width * 3 -
									displayedY - 1;
					}
					uint8_t tileSlot =
						(uint8_t)(
							(sourceY >> 3) * 8 +
							(sourceX >> 3)
						);
					candidateTileSignature =
						tileIdentity.Signatures[tileSlot];
					candidateTileUv =
						(uint8_t)(
							((sourceY & 0x07) << 4) |
							(sourceX & 0x07) |
							(tileIdentity.FlipX
								? 0x08
								: 0) |
							(tileIdentity.FlipY
								? 0x80
								: 0)
						);
				}
				if(hardware.Signature == 0) {
					continue;
				}
				int localX = (int)x - hardware.HardwareX - hardware.CropX;
				int hardwareLocalY = (uint8_t)(scanline - hardware.HardwareY);
				int localY = hardwareLocalY - hardware.CropY;
				if(localX >= 0 && localY >= 0 && localX < hardware.Width && localY < hardware.Height) {
					int canonicalX = (hardware.CanonicalTransform & 0x01) ? hardware.Width - localX - 1 : localX;
					int canonicalY = (hardware.CanonicalTransform & 0x02) ? hardware.Height - localY - 1 : localY;
					uint16_t canonicalIndex = (uint16_t)(canonicalY * hardware.Width + canonicalX);
					if(frame.HardwareSpritePixels[
						hardware.PixelOffset + canonicalIndex
					] == colors[x]) {
						canonicalIndexes[x] = canonicalIndex;
						objTileSignatures[x] =
							candidateTileSignature;
						objTileUv[x] =
							candidateTileUv;
						frame.HardwareSprites[oamIndexes[x]].Observed = 1;
					}
				}
			}
		}
	}
	if(IsAuthoringEnabled() &&
		_authoringLayers[_writeIndex] != nullptr) {
		SnesVoxelAuthoringPixel* authoring =
			_authoringLayers[_writeIndex].get();
		for(uint8_t layer = 0; layer < 4; layer++) {
			SnesVoxelAuthoringPixel* destination =
				authoring +
				(size_t)layer * SnesVoxelFrame::PixelCount +
				scanlineOffset;
			if(bgAuthoringPixels != nullptr) {
				memcpy(
					destination,
					bgAuthoringPixels +
						(size_t)layer * SnesVoxelFrame::Width,
					SnesVoxelFrame::Width *
						sizeof(SnesVoxelAuthoringPixel)
				);
			} else {
				memset(
					destination,
					0,
					SnesVoxelFrame::Width *
						sizeof(SnesVoxelAuthoringPixel)
				);
			}
		}
		SnesVoxelAuthoringPixel* objDestination =
			authoring +
			(size_t)4 * SnesVoxelFrame::PixelCount +
			scanlineOffset;
		memset(
			objDestination,
			0,
			SnesVoxelFrame::Width *
				sizeof(SnesVoxelAuthoringPixel)
		);
		for(uint16_t x = 0; x < SnesVoxelFrame::Width; x++) {
			if(objTileSignatures[x] == 0 || !output[x].IsOpaque()) {
				continue;
			}
			objDestination[x].TileSignature =
				objTileSignatures[x];
			objDestination[x].Color = objColors[x];
			objDestination[x].Uv = objTileUv[x];
			objDestination[x].Priority = objPriorities[x];
			objDestination[x].OamIndex = output[x].OamIndex;
		}
	}

	uint16_t backdropColor =
		cgram != nullptr ? cgram[0] : 0;
	if(screenBrightness != 15) {
		uint16_t r =
			(backdropColor & 0x1F) * screenBrightness / 15;
		uint16_t g =
			((backdropColor >> 5) & 0x1F) *
				screenBrightness / 15;
		uint16_t b =
			((backdropColor >> 10) & 0x1F) *
				screenBrightness / 15;
		backdropColor = r | (g << 5) | (b << 10);
	}
	uint16_t* backdropDestination =
		frame.BackdropColors + scanlineOffset;
	for(uint16_t x = 0; x < SnesVoxelFrame::Width; x++) {
		backdropDestination[x] = backdropColor;
	}

	for(uint8_t layer = 0;
		layer < SnesVoxelFrame::BgLayerCount;
		layer++) {
		SnesVoxelBgLayerPixel* destination =
			frame.GetFullBgLayer(layer);
		if(destination == nullptr) {
			frame.HasFullBgLayers = false;
			continue;
		}
		destination += scanlineOffset;
		if(fullBgLayersValid &&
			bgAuthoringPixels != nullptr) {
			const SnesVoxelAuthoringPixel* source =
				bgAuthoringPixels +
				(size_t)layer * SnesVoxelFrame::Width;
			for(uint16_t x = 0;
				x < SnesVoxelFrame::Width;
				x++) {
				const SnesVoxelAuthoringPixel& input =
					source[x];
				SnesVoxelBgLayerPixel& outputPixel =
					destination[x];
				outputPixel.TileSignature =
					input.TileSignature;
				outputPixel.Color = input.Color;
				outputPixel.Uv = input.Uv;
				outputPixel.CompositionPriority =
					input.Priority & 0x0F;
				if(screenBrightness != 15 &&
					outputPixel.TileSignature != 0) {
					uint16_t r =
						(outputPixel.Color & 0x1F) *
							screenBrightness / 15;
					uint16_t g =
						((outputPixel.Color >> 5) &
							0x1F) *
							screenBrightness / 15;
					uint16_t b =
						((outputPixel.Color >> 10) &
							0x1F) *
							screenBrightness / 15;
					outputPixel.Color =
						r | (g << 5) | (b << 10);
				}
			}
		} else {
			memset(
				destination,
				0,
				SnesVoxelFrame::Width *
					sizeof(SnesVoxelBgLayerPixel)
			);
		}
	}
	if(!fullBgLayersValid) {
		frame.HasFullBgLayers = false;
	}

	if(noObjColorsValid && noObjColors != nullptr) {
		memcpy(
			frame.NoObjColors + scanlineOffset,
			noObjColors,
			SnesVoxelFrame::Width * sizeof(uint16_t)
		);
		memcpy(
			frame.BgPresentationColors + scanlineOffset,
			bgPresentationColors != nullptr
				? bgPresentationColors
				: noObjColors,
			SnesVoxelFrame::Width * sizeof(uint16_t)
		);
		uint8_t* bgPriorities =
			frame.BgCompositionPriorities + scanlineOffset;
		if(bgMainScreenFlags != nullptr) {
			for(uint16_t x = 0; x < SnesVoxelFrame::Width; x++) {
				bgPriorities[x] = bgMainScreenFlags[x] & 0x0F;
			}
		} else {
			memset(bgPriorities, 0, SnesVoxelFrame::Width);
		}
		if(bgLayerIndexes != nullptr) {
			memcpy(
				frame.BgLayerIndexes + scanlineOffset,
				bgLayerIndexes,
				SnesVoxelFrame::Width
			);
		} else {
			memset(
				frame.BgLayerIndexes + scanlineOffset,
				0xFF,
				SnesVoxelFrame::Width
			);
		}
		if(bgTileSignatures != nullptr && bgTileUv != nullptr) {
			memcpy(
				frame.BgTileSignatures + scanlineOffset,
				bgTileSignatures,
				SnesVoxelFrame::Width * sizeof(uint64_t)
			);
			memcpy(
				frame.BgTileUv + scanlineOffset,
				bgTileUv,
				SnesVoxelFrame::Width
			);
		} else {
			memset(
				frame.BgTileSignatures + scanlineOffset,
				0,
				SnesVoxelFrame::Width * sizeof(uint64_t)
			);
			memset(
				frame.BgTileUv + scanlineOffset,
				0,
				SnesVoxelFrame::Width
			);
		}
	} else {
		memset(
			frame.NoObjColors + scanlineOffset,
			0,
			SnesVoxelFrame::Width * sizeof(uint16_t)
		);
		memset(
			frame.BgPresentationColors + scanlineOffset,
			0,
			SnesVoxelFrame::Width * sizeof(uint16_t)
		);
		memset(
			frame.BgCompositionPriorities + scanlineOffset,
			0,
			SnesVoxelFrame::Width
		);
		memset(
			frame.BgLayerIndexes + scanlineOffset,
			0xFF,
			SnesVoxelFrame::Width
		);
		memset(
			frame.BgTileSignatures + scanlineOffset,
			0,
			SnesVoxelFrame::Width * sizeof(uint64_t)
		);
		memset(
			frame.BgTileUv + scanlineOffset,
			0,
			SnesVoxelFrame::Width
		);
		frame.HasNoObjColors = false;
	}

	frame.Height =
		std::max<uint16_t>(frame.Height, scanline + 1);
}

void SnesVoxelCapture::PublishFrame()
{
	if(!_frameStarted) {
		return;
	}

	if(IsEnabled()) {
		SnesVoxelFrame& frame = _frames[_writeIndex];
		PublishHardwareObservations(frame);
		BuildCompressedSignatureShadow(frame);
		// The renderer identifies backgrounds by canonical 8x8 tiles and never
		// consumes this whole-surface hash. Pay its ~115 KiB payload/hash cost
		// only while an authoring/diagnostic client explicitly requests it.
		frame.SceneSignature =
			_sceneSignatureEnabled.load(std::memory_order_acquire)
				? ComputeSceneSignature(frame)
				: 0;
		_publishedFrameNumbers[_writeIndex].store(
			frame.FrameNumber,
			std::memory_order_release
		);
		_publishedIndex.store(_writeIndex, std::memory_order_release);
	}
	_frameStarted = false;
	if(_writeLock.owns_lock()) {
		_writeLock.unlock();
	}
	TryReleaseOptionalBuffers();
}

bool SnesVoxelCapture::TryCopyPublishedFrame(SnesVoxelFrame& output) const
{
	uint8_t publishedIndex = _publishedIndex.load(std::memory_order_acquire);
	std::unique_lock<std::mutex> lock(_frameLocks[publishedIndex], std::try_to_lock);
	if(!lock.owns_lock()) {
		return false;
	}
	output = _frames[publishedIndex];
	return true;
}

bool SnesVoxelCapture::TryGetPublishedFrameInfo(
	uint64_t& frameNumber,
	uint16_t& height
) const
{
	frameNumber = 0;
	height = 0;
	uint8_t publishedIndex =
		_publishedIndex.load(std::memory_order_acquire);
	std::unique_lock<std::mutex> lock(
		_frameLocks[publishedIndex],
		std::try_to_lock
	);
	if(!lock.owns_lock()) {
		return false;
	}
	const SnesVoxelFrame& frame = _frames[publishedIndex];
	if(frame.FrameNumber == 0 || frame.Height == 0 ||
		frame.Height > SnesVoxelFrame::MaxHeight) {
		return false;
	}
	frameNumber = frame.FrameNumber;
	height = frame.Height;
	return true;
}

bool SnesVoxelCapture::TryCopyFrame(uint64_t frameNumber, SnesVoxelFrame& output) const
{
	for(uint8_t index = 0; index < FrameBufferCount; index++) {
		std::unique_lock<std::mutex> lock(_frameLocks[index], std::try_to_lock);
		if(lock.owns_lock() && _frames[index].FrameNumber == frameNumber && _frames[index].Height > 0) {
			output = _frames[index];
			return true;
		}
	}
	return false;
}

bool SnesVoxelCapture::TryCopyAuthoringLayer(
	uint64_t frameNumber,
	uint8_t layer,
	SnesVoxelAuthoringPixel* output,
	uint32_t capacity,
	uint16_t& height
) const
{
	height = 0;
	if(layer >= AuthoringLayerCount || output == nullptr) {
		return false;
	}
	for(uint8_t index = 0; index < FrameBufferCount; index++) {
		std::unique_lock<std::mutex> lock(
			_frameLocks[index],
			std::try_to_lock
		);
		const SnesVoxelFrame& frame = _frames[index];
		if(!lock.owns_lock() ||
			frame.FrameNumber != frameNumber ||
			frame.Height == 0 ||
			frame.Height > SnesVoxelFrame::MaxHeight) {
			continue;
		}
		uint32_t pixelCount =
			(uint32_t)SnesVoxelFrame::Width * frame.Height;
		if(capacity < pixelCount) {
			return false;
		}

		// The ordinary immutable voxel frame already retains the exact reusable
		// BG surfaces and resolved OBJ winner metadata. Reconstruct from those
		// fields first so an authoring client can inspect the frame at which the
		// emulator was paused without enabling a new capture and advancing the
		// game. The optional authoring allocation remains as a fallback for BG
		// modes that cannot publish complete reusable layer surfaces.
		if(layer < SnesVoxelFrame::BgLayerCount &&
			frame.HasFullBgLayers) {
			const SnesVoxelBgLayerPixel* source =
				frame.GetFullBgLayer(layer);
			if(source != nullptr) {
				for(uint32_t pixel = 0;
					pixel < pixelCount;
					pixel++) {
					output[pixel].TileSignature =
						source[pixel].TileSignature;
					output[pixel].Color = source[pixel].Color;
					output[pixel].Uv = source[pixel].Uv;
					output[pixel].Priority =
						source[pixel].CompositionPriority;
					output[pixel].OamIndex = 0xFF;
				}
				height = frame.Height;
				return true;
			}
		}

		if(layer == SnesVoxelFrame::BgLayerCount) {
			for(uint32_t pixel = 0;
				pixel < pixelCount;
				pixel++) {
				output[pixel] = {};
				const SnesVoxelObjPixel& obj =
					frame.ObjPixels[pixel];
				if(frame.ObjTileSignatures[pixel] == 0 ||
					!obj.IsOpaque()) {
					continue;
				}
				output[pixel].TileSignature =
					frame.ObjTileSignatures[pixel];
				output[pixel].Color = frame.ObjColors[pixel];
				output[pixel].Uv = frame.ObjTileUv[pixel];
				output[pixel].Priority = obj.Priority;
				output[pixel].OamIndex = obj.OamIndex;
			}
			height = frame.Height;
			return true;
		}

		if(!IsAuthoringEnabled() ||
			_authoringLayers[index] == nullptr) {
			return false;
		}
		memcpy(
			output,
			_authoringLayers[index].get() +
				(size_t)layer * SnesVoxelFrame::PixelCount,
			(size_t)pixelCount *
				sizeof(SnesVoxelAuthoringPixel)
		);
		height = frame.Height;
		return true;
	}
	return false;
}

bool SnesVoxelCapture::TryCopyCompressedSignatureFrame(
	uint64_t frameNumber,
	SnesVoxelCompressedSignatureFrame& output
) const
{
	if(!IsCompressedSignatureShadowEnabled() ||
		_compressedSignatures == nullptr) return false;
	for(uint8_t index = 0; index < FrameBufferCount; index++) {
		if(_publishedFrameNumbers[index].load(std::memory_order_acquire) !=
			frameNumber) {
			continue;
		}
		std::unique_lock<std::mutex> lock(
			_frameLocks[index],
			std::try_to_lock
		);
		if(!lock.owns_lock()) return false;
		if(_frames[index].FrameNumber != frameNumber ||
			!_compressedSignatures[index].Valid) {
			continue;
		}
		output = _compressedSignatures[index];
		return true;
	}
	return false;
}

SnesVoxelCaptureMemoryStats SnesVoxelCapture::GetMemoryStats() const
{
	SnesVoxelCaptureMemoryStats stats;
	stats.FixedFrameBytes = sizeof(_frames);
	stats.CaptureMetadataBytes =
		sizeof(_hardwareTileIdentities) +
		sizeof(_bgTileSignatureCache) +
		sizeof(_publishedFrameNumbers) +
		sizeof(_frameLocks);
	std::array<std::unique_lock<std::mutex>, FrameBufferCount> locks;
	for(uint8_t index = 0; index < FrameBufferCount; index++) {
		locks[index] = std::unique_lock<std::mutex>(
			_frameLocks[index],
			std::try_to_lock
		);
	}
	stats.Complete = std::all_of(
		locks.begin(), locks.end(),
		[](const std::unique_lock<std::mutex>& lock) {
			return lock.owns_lock();
		}
	);
	if(!stats.Complete) {
		stats.TotalBytes = stats.FixedFrameBytes + stats.CaptureMetadataBytes;
		return stats;
	}
	for(uint8_t index = 0; index < FrameBufferCount; index++) {
		stats.FullBgLayerBytes +=
			_frames[index].FullBgLayers.capacity() *
				sizeof(SnesVoxelBgLayerPixel);
		if(_authoringLayers[index] != nullptr) {
			stats.AuthoringLayerBytes +=
				(size_t)AuthoringLayerCount *
				SnesVoxelFrame::PixelCount *
				sizeof(SnesVoxelAuthoringPixel);
		}
		if(_compressedSignatures != nullptr) {
			stats.CompressedSignatureBytes +=
				_compressedSignatures[index].GetCapacityBytes();
		}
	}
	if(_signatureDictionaryBuilder != nullptr) {
		stats.CompressionScratchBytes =
			_signatureDictionaryBuilder->GetScratchCapacityBytes();
	}
	stats.TotalBytes = stats.FixedFrameBytes + stats.FullBgLayerBytes +
		stats.AuthoringLayerBytes + stats.CompressedSignatureBytes +
		stats.CompressionScratchBytes + stats.CaptureMetadataBytes;
	return stats;
}

bool SnesVoxelCapture::TryCopyRendererFrame(uint64_t frameNumber, SnesVoxelFrame& output) const
{
	return TryCopyRendererFrameDetailed(frameNumber, output) ==
		SnesVoxelFrameCopyResult::Success;
}

SnesVoxelFrameCopyResult SnesVoxelCapture::TryCopyRendererFrameDetailed(
	uint64_t frameNumber,
	SnesVoxelFrame& output
) const
{
	for(uint8_t index = 0; index < FrameBufferCount; index++) {
		if(_publishedFrameNumbers[index].load(std::memory_order_acquire) !=
			frameNumber) {
			continue;
		}
		std::unique_lock<std::mutex> lock(_frameLocks[index], std::try_to_lock);
		if(!lock.owns_lock()) {
			return SnesVoxelFrameCopyResult::SlotBusy;
		}
		const SnesVoxelFrame& source = _frames[index];
		if(source.FrameNumber != frameNumber ||
			source.Height == 0 || source.Height > SnesVoxelFrame::MaxHeight) {
			continue;
		}

		output.FrameNumber = source.FrameNumber;
		output.SceneSignature = source.SceneSignature;
		output.Height = source.Height;
		output.HasNoObjColors = source.HasNoObjColors;
		output.HasFullBgLayers = source.HasFullBgLayers;
		if(output.FullBgLayers.size() !=
			(size_t)SnesVoxelFrame::BgLayerCount *
				SnesVoxelFrame::PixelCount) {
			output.FullBgLayers.resize(
				(size_t)SnesVoxelFrame::BgLayerCount *
					SnesVoxelFrame::PixelCount
			);
		}
		// These pools are intentionally omitted from renderer snapshots. Reset
		// their counts so stale data from a previous full snapshot is never
		// presented as part of this compact copy.
		output.HardwareSpritePixelCount = 0;
		output.VisibleObjPixelCount = std::min<uint32_t>(
			source.VisibleObjPixelCount,
			SnesVoxelFrame::PixelCount
		);

		const size_t pixelCount = (size_t)SnesVoxelFrame::Width * source.Height;
		memcpy(output.ObjPixels, source.ObjPixels, pixelCount * sizeof(SnesVoxelObjPixel));
		memcpy(output.ObjColors, source.ObjColors, pixelCount * sizeof(uint16_t));
		memcpy(output.NoObjColors, source.NoObjColors, pixelCount * sizeof(uint16_t));
		memcpy(
			output.BgPresentationColors,
			source.BgPresentationColors,
			pixelCount * sizeof(uint16_t)
		);
		memcpy(
			output.ObjCompositionPriorities,
			source.ObjCompositionPriorities,
			pixelCount * sizeof(uint8_t)
		);
		memcpy(
			output.BgCompositionPriorities,
			source.BgCompositionPriorities,
			pixelCount * sizeof(uint8_t)
		);
		memcpy(
			output.BgLayerIndexes,
			source.BgLayerIndexes,
			pixelCount * sizeof(uint8_t)
		);
		memcpy(output.BgTileSignatures, source.BgTileSignatures, pixelCount * sizeof(uint64_t));
		memcpy(output.BgTileUv, source.BgTileUv, pixelCount * sizeof(uint8_t));
		memcpy(
			output.BackdropColors,
			source.BackdropColors,
			pixelCount * sizeof(uint16_t)
		);
		for(uint8_t layer = 0;
			layer < SnesVoxelFrame::BgLayerCount;
			layer++) {
			memcpy(
				output.GetFullBgLayer(layer),
				source.GetFullBgLayer(layer),
				pixelCount *
					sizeof(SnesVoxelBgLayerPixel)
			);
		}
		memcpy(output.ObjTileSignatures, source.ObjTileSignatures, pixelCount * sizeof(uint64_t));
		memcpy(output.ObjTileUv, source.ObjTileUv, pixelCount * sizeof(uint8_t));
		memcpy(
			output.ObjCanonicalIndexes,
			source.ObjCanonicalIndexes,
			pixelCount * sizeof(uint16_t)
		);
		memcpy(
			output.VisibleObjPixelOffsets,
			source.VisibleObjPixelOffsets,
			output.VisibleObjPixelCount * sizeof(uint16_t)
		);
		for(uint32_t visibleIndex = 0;
			visibleIndex < output.VisibleObjPixelCount;
			visibleIndex++) {
			const uint16_t pixelOffset =
				output.VisibleObjPixelOffsets[visibleIndex];
			output.ObjPresentationColors[pixelOffset] =
				source.ObjPresentationColors[pixelOffset];
		}
		memcpy(
			output.HardwareSprites,
			source.HardwareSprites,
			sizeof(source.HardwareSprites)
		);
		return SnesVoxelFrameCopyResult::Success;
	}
	return SnesVoxelFrameCopyResult::NotFound;
}
