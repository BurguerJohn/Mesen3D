#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <stdint.h>
#include <vector>

// The frame-local signature dictionary is an optional experiment. Keep its
// vector-heavy implementation out of this broadly included capture header so
// ordinary SNES core translation units do not pay its parsing/template-memory
// cost. The complete types are owned out-of-line in SnesVoxelCapture.cpp.
struct SnesVoxelCompressedSignatureFrame;
class SnesVoxelSignatureDictionaryBuilder;

struct SnesVoxelObjPixel
{
	uint8_t ColorIndex = 0;
	uint8_t Palette = 0;
	uint8_t Priority = 0;
	uint8_t OamIndex = 0;

	bool IsOpaque() const { return ColorIndex != 0 && Priority <= 3; }
};

static_assert(sizeof(SnesVoxelObjPixel) == 4, "OBJ capture pixels must stay compact");

#pragma pack(push, 1)
struct SnesVoxelHardwareSprite
{
	uint64_t Signature = 0;
	uint32_t PixelOffset = 0;
	int16_t X = 0;
	int16_t Y = 0;
	uint16_t PixelCount = 0;
	uint16_t OpaquePixelCount = 0;
	uint8_t Width = 0;
	uint8_t Height = 0;
	uint8_t OamIndex = 0;
	uint8_t Palette = 0;
	uint8_t Priority = 0;
	uint8_t CanonicalTransform = 0;
	uint8_t HardwareY = 0;
	uint8_t CropX = 0;
	uint8_t CropY = 0;
	int16_t HardwareX = 0;
	uint8_t Observed = 0;
};
#pragma pack(pop)

static_assert(sizeof(SnesVoxelHardwareSprite) == 32, "Hardware OBJ capture ABI must remain stable");

#pragma pack(push, 1)
struct SnesVoxelAuthoringPixel
{
	uint64_t TileSignature = 0;
	uint16_t Color = 0;
	uint8_t Uv = 0;
	uint8_t Priority = 0;
	uint8_t OamIndex = 0xFF;

	bool IsAvailable() const { return TileSignature != 0; }
};
#pragma pack(pop)

static_assert(sizeof(SnesVoxelAuthoringPixel) == 13, "Authoring pixels must remain compact");

struct SnesVoxelBgTileIdentity
{
	uint64_t Signature = 0;
	uint64_t OpaqueMask = 0;
};

static_assert(sizeof(SnesVoxelBgTileIdentity) == 16, "BG tile identity ABI must remain stable");

enum class SnesVoxelFrameCopyResult : uint8_t
{
	Success,
	NotFound,
	SlotBusy
};

struct SnesVoxelCaptureMemoryStats
{
	size_t FixedFrameBytes = 0;
	size_t FullBgLayerBytes = 0;
	size_t AuthoringLayerBytes = 0;
	size_t CompressedSignatureBytes = 0;
	size_t CompressionScratchBytes = 0;
	size_t CaptureMetadataBytes = 0;
	size_t TotalBytes = 0;
	bool Complete = true;
};

#pragma pack(push, 1)
struct SnesVoxelBgLayerPixel
{
	uint64_t TileSignature = 0;
	uint16_t Color = 0;
	uint8_t Uv = 0;
	uint8_t CompositionPriority = 0;

	bool IsOpaque() const
	{
		return TileSignature != 0 && CompositionPriority != 0;
	}
};
#pragma pack(pop)

static_assert(sizeof(SnesVoxelBgLayerPixel) == 12, "Renderer BG pixels must remain compact");

struct SnesVoxelFrame
{
	static constexpr uint16_t Width = 256;
	static constexpr uint16_t MaxHeight = 240;
	static constexpr uint32_t PixelCount = Width * MaxHeight;
	static constexpr uint8_t BgLayerCount = 4;
	static constexpr uint32_t HardwareSpriteCount = 128;
	static constexpr uint32_t MaxBgTileIdentityCount = 1024;
	static constexpr uint32_t MaxHardwareSpritePixels = HardwareSpriteCount * 64 * 64;
	static_assert(
		PixelCount <= UINT16_MAX,
		"Compact visible OBJ offsets require a 16-bit capture surface"
	);

	uint64_t FrameNumber = 0;
	uint64_t SceneSignature = 0;
	uint16_t Height = 0;
	bool HasNoObjColors = false;
	bool HasFullBgLayers = false;
	SnesVoxelObjPixel ObjPixels[PixelCount] = {};
	uint16_t ObjColors[PixelCount] = {};
	// Exact PPU presentation color for each eligible OBJ pixel after color
	// windows, main/sub or fixed-color math, and screen brightness. ObjColors
	// remains the raw CGRAM color used by authoring and sprite identity.
	uint16_t ObjPresentationColors[PixelCount] = {};
	uint16_t NoObjColors[PixelCount] = {};
	// The resolved OBJ-free main BG surface after applying color math against
	// the real SNES subscreen. Unlike NoObjColors, this can therefore contain
	// the contribution of an OBJ placed behind a translucent foreground BG.
	uint16_t BgPresentationColors[PixelCount] = {};
	uint8_t ObjCompositionPriorities[PixelCount] = {};
	uint8_t BgCompositionPriorities[PixelCount] = {};
	uint8_t BgLayerIndexes[PixelCount] = {};
	uint64_t BgTileSignatures[PixelCount] = {};
	uint8_t BgTileUv[PixelCount] = {};
	uint16_t BackdropColors[PixelCount] = {};
	std::vector<SnesVoxelBgLayerPixel> FullBgLayers;
	uint64_t ObjTileSignatures[PixelCount] = {};
	uint8_t ObjTileUv[PixelCount] = {};
	uint16_t ObjCanonicalIndexes[PixelCount] = {};
	uint32_t VisibleObjPixelCount = 0;
	uint16_t VisibleObjPixelOffsets[PixelCount] = {};
	uint32_t HardwareSpritePixelCount = 0;
	SnesVoxelHardwareSprite HardwareSprites[HardwareSpriteCount] = {};
	uint8_t HardwareSpritePixels[MaxHardwareSpritePixels] = {};
	uint16_t HardwareSpriteColors[MaxHardwareSpritePixels] = {};
	uint16_t BgTileIdentityCount = 0;
	SnesVoxelBgTileIdentity BgTileIdentities[MaxBgTileIdentityCount] = {};

	const SnesVoxelObjPixel& GetObjPixel(uint16_t x, uint16_t y) const
	{
		return ObjPixels[y * Width + x];
	}

	uint16_t GetNoObjColor(uint16_t x, uint16_t y) const
	{
		return NoObjColors[y * Width + x];
	}

	uint16_t GetObjColor(uint16_t x, uint16_t y) const
	{
		return ObjColors[y * Width + x];
	}

	uint16_t GetObjPresentationColor(uint16_t x, uint16_t y) const
	{
		return ObjPresentationColors[y * Width + x];
	}

	uint8_t GetObjCompositionPriority(uint16_t x, uint16_t y) const
	{
		return ObjCompositionPriorities[y * Width + x];
	}

	uint8_t GetBgCompositionPriority(uint16_t x, uint16_t y) const
	{
		return BgCompositionPriorities[y * Width + x];
	}

	uint8_t GetBgLayerIndex(uint16_t x, uint16_t y) const
	{
		return BgLayerIndexes[y * Width + x];
	}

	uint64_t GetBgTileSignature(uint16_t x, uint16_t y) const
	{
		return BgTileSignatures[y * Width + x];
	}

	uint8_t GetBgTileUv(uint16_t x, uint16_t y) const
	{
		return BgTileUv[y * Width + x];
	}

	uint64_t GetObjTileSignature(uint16_t x, uint16_t y) const
	{
		return ObjTileSignatures[y * Width + x];
	}

	uint8_t GetObjTileUv(uint16_t x, uint16_t y) const
	{
		return ObjTileUv[y * Width + x];
	}

	uint16_t GetObjCanonicalIndex(uint16_t x, uint16_t y) const
	{
		return ObjCanonicalIndexes[y * Width + x];
	}

	SnesVoxelBgLayerPixel* GetFullBgLayer(uint8_t layer)
	{
		return
			layer < BgLayerCount &&
				FullBgLayers.size() ==
					(size_t)BgLayerCount * PixelCount
				? FullBgLayers.data() +
					(size_t)layer * PixelCount
				: nullptr;
	}

	const SnesVoxelBgLayerPixel* GetFullBgLayer(
		uint8_t layer
	) const
	{
		return
			layer < BgLayerCount &&
				FullBgLayers.size() ==
					(size_t)BgLayerCount * PixelCount
				? FullBgLayers.data() +
					(size_t)layer * PixelCount
				: nullptr;
	}
};

class SnesVoxelHardwareObservationJournal;

// Captures both stable OAM/VRAM-decoded HardwareSprites and the already-resolved
// OBJ winner mask without changing PPU output.
// The published frame remains immutable while the following frame is written.
// Readers must not retain a frame reference across a subsequent frame publish.
class SnesVoxelCapture
{
private:
	static constexpr uint8_t FrameBufferCount = 3;
	static constexpr uint8_t AuthoringLayerCount = 5;
	static constexpr uint16_t BgTileSignatureCacheSize = 1024;
	static_assert(
		(BgTileSignatureCacheSize &
			(BgTileSignatureCacheSize - 1)) == 0,
		"BG tile signature cache size must remain a power of two"
	);
	struct BgTileSignatureCacheEntry
	{
		uint64_t Signature = 0;
		uint64_t OpaqueMask = 0;
		uint64_t RecordedFrameNumber = 0;
		uint64_t RecordedSignature = 0;
		uint16_t Words[32] = {};
		uint16_t TileStart = 0;
		uint8_t Bpp = 0;
		bool Valid = false;
	};

	struct HardwareTileIdentity
	{
		uint64_t Signatures[64] = {};
		uint8_t TileColumns = 0;
		uint8_t TileRows = 0;
		uint8_t Width = 0;
		uint8_t Height = 0;
		bool FlipX = false;
		bool FlipY = false;
	};

	SnesVoxelFrame _frames[FrameBufferCount] = {};
	std::unique_ptr<SnesVoxelAuthoringPixel[]> _authoringLayers[FrameBufferCount];
	HardwareTileIdentity
		_hardwareTileIdentities[FrameBufferCount][SnesVoxelFrame::HardwareSpriteCount] = {};
	mutable std::mutex _frameLocks[FrameBufferCount];
	std::unique_lock<std::mutex> _writeLock;
	std::atomic<uint8_t> _publishedIndex = 0;
	// Frame numbers are published separately from the large frame payload so a
	// non-blocking reader can distinguish an overwritten frame from the exact
	// slot temporarily being held by another reader/writer.
	std::atomic<uint64_t> _publishedFrameNumbers[FrameBufferCount] = {};
	std::atomic<bool> _enabled = false;
	std::atomic<bool> _fullBgReleasePending = false;
	std::atomic<bool> _authoringEnabled = false;
	std::atomic<bool> _authoringReleasePending = false;
	std::atomic<bool> _sceneSignatureEnabled = false;
	std::atomic<bool> _compressedSignatureShadowEnabled = false;
	std::atomic<bool> _compressedSignatureReleasePending = false;
	std::unique_ptr<SnesVoxelCompressedSignatureFrame[]>
		_compressedSignatures;
	std::unique_ptr<SnesVoxelSignatureDictionaryBuilder>
		_signatureDictionaryBuilder;
	std::unique_ptr<SnesVoxelHardwareObservationJournal>
		_hardwareObservationJournal;
	uint8_t _writeIndex = 0;
	bool _frameStarted = false;
	BgTileSignatureCacheEntry
		_bgTileSignatureCache[BgTileSignatureCacheSize] = {};

	void PublishHardwareObservations(const SnesVoxelFrame& frame);
	void RecordBgTileIdentity(BgTileSignatureCacheEntry& entry);
	void TryReleaseOptionalBuffers();
	void BuildCompressedSignatureShadow(SnesVoxelFrame& frame);

public:
	SnesVoxelCapture();
	~SnesVoxelCapture();
	static uint64_t ComputeBgTileSignature(const uint16_t* vram, uint16_t tileStart, uint8_t bpp);
	static uint64_t ComputeBgTileOpaqueMask(const uint16_t* vram, uint16_t tileStart, uint8_t bpp);
	uint64_t GetBgTileSignature(
		const uint16_t* vram,
		uint16_t tileStart,
		uint8_t bpp
	);
	void SetEnabled(bool enabled);
	bool IsEnabled() const;
	bool SetAuthoringEnabled(bool enabled);
	bool IsAuthoringEnabled() const;
	void SetSceneSignatureEnabled(bool enabled);
	void SetCompressedSignatureShadowEnabled(bool enabled);
	bool IsCompressedSignatureShadowEnabled() const;
	void SetHardwareObservationJournalEnabled(bool enabled);
	void ResetHardwareObservationJournal();
	void BeginFrame(uint64_t frameNumber);
	void CaptureHardwareSprites(
		const uint8_t* oamRam,
		const uint16_t* vram,
		const uint16_t* cgram,
		uint8_t oamMode,
		uint16_t oamBaseAddress,
		uint16_t oamAddressOffset
	);
	void CaptureScanline(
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
	);
	void PublishFrame();

	bool TryCopyPublishedFrame(SnesVoxelFrame& output) const;
	bool TryGetPublishedFrameInfo(
		uint64_t& frameNumber,
		uint16_t& height
	) const;
	bool TryCopyFrame(uint64_t frameNumber, SnesVoxelFrame& output) const;
	uint32_t DrainHardwareObservations(
		uint64_t* frameNumbers,
		SnesVoxelHardwareSprite* sprites,
		uint32_t spriteCapacity,
		uint8_t* canonicalPixels,
		uint16_t* canonicalColors,
		uint32_t pixelCapacity,
		uint32_t& pixelCount,
		uint64_t& dropCount
	);
	bool TryCopyAuthoringLayer(
		uint64_t frameNumber,
		uint8_t layer,
		SnesVoxelAuthoringPixel* output,
		uint32_t capacity,
		uint16_t& height
	) const;
	// Renderer-only snapshot. Only the active scanline surfaces and hardware
	// sprite metadata are copied; authoring-only WRAM samples and canonical
	// hardware pixel/color pools remain available through the full-copy APIs.
	bool TryCopyRendererFrame(uint64_t frameNumber, SnesVoxelFrame& output) const;
	SnesVoxelFrameCopyResult TryCopyRendererFrameDetailed(
		uint64_t frameNumber,
		SnesVoxelFrame& output
	) const;
	bool TryCopyCompressedSignatureFrame(
		uint64_t frameNumber,
		SnesVoxelCompressedSignatureFrame& output
	) const;
	SnesVoxelCaptureMemoryStats GetMemoryStats() const;
};
