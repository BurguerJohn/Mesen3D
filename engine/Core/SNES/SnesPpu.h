#pragma once
#include "pch.h"
#include "PackGraphics.h"
#include "SNES/SnesPpuTypes.h"
#include "SNES/Voxel/SnesVoxelCapture.h"
#include "Utilities/ISerializable.h"
#include "Utilities/Timer.h"

class Emulator;
class SnesConsole;
class InternalRegisters;
class SnesMemoryManager;
class Spc;
class EmuSettings;

class SnesPpu : public ISerializable
{
public:
	constexpr static uint32_t SpriteRamSize = 544;
	constexpr static uint32_t CgRamSize = 512;
	constexpr static uint32_t VideoRamSize = 0x10000;

private:
	PackGraphics _hd;
	void DrawLegacyPixel2x();
	constexpr static int SpriteLayerIndex = 4;
	constexpr static int ColorWindowIndex = 5;

	Emulator* _emu;
	SnesConsole* _console;
	InternalRegisters* _regs;
	SnesMemoryManager* _memoryManager;
	Spc* _spc;
	EmuSettings* _settings;

	//Temporary data used for the tilemap/tile fetching
	LayerData _layerData[4] = {};
	uint16_t _hOffset = 0;
	uint16_t _vOffset = 0;
	uint16_t _fetchBgStart = 0;
	uint16_t _fetchBgEnd = 0;

	//Temporary data used by the sprite evaluation/fetching
	SpriteInfo _currentSprite = {};
	uint8_t _oamEvaluationIndex = 0;
	uint8_t _oamTimeIndex = 0;
	uint16_t _fetchSpriteStart = 0;
	uint16_t _fetchSpriteEnd = 0;
	uint16_t _spriteEvalStart = 0;
	uint16_t _spriteEvalEnd = 0;
	bool _spriteFetchingDone = false;
	uint8_t _spriteIndexes[32] = {};
	uint8_t _spriteCount = 0;
	uint8_t _spriteTileCount = 0;
	uint8_t _fetchedSpriteOamIndex = 0xFF;
	bool _hasSpritePriority[4] = {};

	uint16_t _scanline = 0;
	uint32_t _frameCount = 0;

	uint16_t _vblankStartScanline;
	uint16_t _vblankEndScanline;
	uint16_t _baseVblankEndScanline;
	uint16_t _adjustedVblankEndScanline;
	uint16_t _nmiScanline;
	bool _overclockEnabled;
	bool _inOverclockedScanline = false;

	uint8_t _oddFrame = 0;

	SnesPpuState _state;

	uint16_t _drawStartX = 0;
	uint16_t _drawEndX = 0;

	uint16_t* _vram = nullptr;
	uint16_t _cgram[SnesPpu::CgRamSize >> 1] = {};
	uint8_t _oamRam[SnesPpu::SpriteRamSize] = {};

	uint16_t* _outputBuffers[2] = {};
	uint16_t* _currentBuffer = nullptr;
	bool _useHighResOutput = false;
	bool _interlacedFrame = false;
	bool _overscanFrame = false;

	uint8_t _mainScreenFlags[256] = {};
	uint16_t _mainScreenBuffer[256] = {};

	uint8_t _subScreenPriority[256] = {};
	uint16_t _subScreenBuffer[256] = {};

	// Background/main-sub result produced by the same PPU rules while omitting
	// OBJ pixels. This is populated only while voxel capture is enabled and lets
	// the frontend replace a matched OBJ without guessing what was behind it.
	uint8_t _voxelMainScreenFlags[256] = {};
	uint16_t _voxelMainScreenBuffer[256] = {};
	uint8_t _voxelSubScreenPriority[256] = {};
	uint16_t _voxelSubScreenBuffer[256] = {};
	uint8_t _voxelObjPresentationFlags[256] = {};
	uint16_t _voxelObjPresentationBuffer[256] = {};
	uint16_t _voxelBgPresentationBuffer[256] = {};
	uint64_t _voxelMainBgSignature[256] = {};
	uint8_t _voxelMainBgUv[256] = {};
	uint8_t _voxelMainBgLayer[256] = {};
	SnesVoxelAuthoringPixel _voxelAuthoringBgPixels[4][256] = {};
	bool _voxelNoObjScanlineValid = false;
	bool _voxelFullBgScanlineValid = false;
	bool _voxelAuthoringScanlineEnabled = false;

	uint32_t _mosaicColor[4] = {};
	uint32_t _mosaicPriority[4] = {};
	uint16_t _mosaicScanlineCounter = 0;

	uint8_t _oamWriteBuffer = 0;

	bool _timeOver = false;
	bool _rangeOver = false;

	uint8_t _hvScrollLatchValue = 0;
	uint8_t _hScrollLatchValue = 0;

	uint16_t _horizontalLocation = 0;
	bool _horizontalLocToggle = false;
	uint16_t _verticalLocation = 0;
	bool _verticalLocationToggle = false;
	bool _locationLatched = false;
	bool _latchRequest = false;
	uint16_t _latchRequestX = 0;
	uint16_t _latchRequestY = 0;

	uint16_t _prevMainPixel = 0;

	Timer _frameSkipTimer;
	bool _skipRender = false;
	uint8_t _configVisibleLayers = 0xFF;

	uint8_t _spritePriority[256] = {};
	uint8_t _spritePalette[256] = {};
	uint8_t _spriteColors[256] = {};
	uint8_t _spritePriorityCopy[256] = {};
	uint8_t _spritePaletteCopy[256] = {};
	uint8_t _spriteColorsCopy[256] = {};
	uint8_t _spriteOamIndex[256] = {};
	uint8_t _spriteOamIndexCopy[256] = {};
	uint8_t _voxelSpriteCompositionPriority[256] = {};
	SnesVoxelCapture _voxelCapture;

	int32_t _debugMode7StartX = 0;
	int32_t _debugMode7StartY = 0;
	int32_t _debugMode7EndX = 0;
	int32_t _debugMode7EndY = 0;

	bool _needFullFrame = false;

	void RenderSprites(const uint8_t priorities[4]);

	template<bool hiResMode>
	void GetTilemapData(uint8_t layerIndex, uint8_t columnIndex);

	template<bool hiResMode, uint8_t bpp, bool secondTile = false>
	void GetChrData(uint8_t layerIndex, uint8_t column, uint8_t plane);

	uint16_t GetHvOffsetByteAddress(uint8_t columnIndex, bool forVertOffset);
	void GetHorizontalOffsetByte(uint8_t columnIndex);
	void GetVerticalOffsetByte(uint8_t columnIndex);
	void FetchTileData();

	void RenderMode0();
	void RenderMode1();
	void RenderMode2();
	void RenderMode3();
	void RenderMode4();
	void RenderMode5();
	void RenderMode6();
	void RenderMode7();

	void RenderBgColor();

	template<uint8_t layerIndex, uint8_t bpp, uint8_t normalPriority, uint8_t highPriority, uint16_t basePaletteOffset = 0>
	__forceinline void RenderTilemap();

	template<uint8_t layerIndex, uint8_t bpp, uint8_t normalPriority, uint8_t highPriority, uint16_t basePaletteOffset, bool hiResMode>
	__forceinline void RenderTilemap();

	template<uint8_t layerIndex, uint8_t bpp, uint8_t normalPriority, uint8_t highPriority, uint16_t basePaletteOffset, bool hiResMode, bool applyMosaic>
	__forceinline void RenderTilemap();

	template<uint8_t layerIndex, uint8_t bpp, uint8_t normalPriority, uint8_t highPriority, uint16_t basePaletteOffset, bool hiResMode, bool applyMosaic, bool directColorMode>
	void RenderTilemap();

	template<uint8_t bpp, bool directColorMode, uint8_t basePaletteOffset>
	__forceinline uint16_t GetRgbColor(uint8_t paletteIndex, uint8_t colorIndex);

	__forceinline bool IsRenderRequired(uint8_t layerIndex);

	template<uint8_t bpp>
	__forceinline uint8_t GetTilePixelColor(const uint16_t chrData[4], const uint8_t shift);

	template<uint8_t layerIndex, uint8_t normalPriority, uint8_t highPriority>
	__forceinline void RenderTilemapMode7();

	template<uint8_t layerIndex, uint8_t normalPriority, uint8_t highPriority, bool applyMosaic>
	__forceinline void RenderTilemapMode7();

	template<uint8_t layerIndex, uint8_t normalPriority, uint8_t highPriority, bool applyMosaic, bool directColorMode>
	void RenderTilemapMode7();

	__forceinline void DrawMainPixel(uint8_t x, uint16_t color, uint8_t flags);
	__forceinline void DrawSubPixel(uint8_t x, uint16_t color, uint8_t priority);
	__forceinline void DrawVoxelMainPixel(
		uint8_t x,
		uint16_t color,
		uint8_t flags,
		uint64_t bgSignature = 0,
		uint8_t bgUv = 0,
		uint8_t bgLayer = 0xFF
	);
	__forceinline void DrawVoxelSubPixel(uint8_t x, uint16_t color, uint8_t priority);

	void ApplyColorMath();
	void ApplyColorMathToPixel(
		uint16_t& pixelA,
		uint16_t pixelB,
		int x,
		bool isInsideWindow,
		const uint8_t* mainScreenFlags,
		const uint8_t* subScreenPriority
	);

	template<bool forMainScreen>
	void ApplyBrightness();
	void ApplyBrightness(uint16_t* buffer);

	void ConvertToHiRes();
	void ApplyHiResMode();

	template<uint8_t layerIndex>
	bool ProcessMaskWindow(uint8_t activeWindowCount, int x);

	void ProcessWindowMaskSettings(uint8_t value, uint8_t offset);

	void UpdateVramReadBuffer();
	uint16_t GetVramAddress();

	void SendFrame();

	bool IsDoubleHeight();
	bool IsDoubleWidth();

	bool CanAccessCgram();
	bool CanAccessVram();

	void EvaluateNextLineSprites();
	void FetchSpriteData();
	__forceinline void FetchSpritePosition(uint8_t oamAddress);
	void FetchSpriteAttributes(uint16_t oamAddress);
	void FetchSpriteTile(bool secondCycle);

	void UpdateOamAddress();
	uint16_t GetOamAddress();

	void RandomizeState();

	__noinline void DebugProcessMode7Overlay();
	__noinline void DebugProcessMainSubScreenViews();

	__noinline void FillInterlacedFrame();

public:
	SnesPpu(Emulator* emu, SnesConsole* console);
	virtual ~SnesPpu();

	void PowerOn();
	void Reset();

	void RenderScanline();

	uint32_t GetFrameCount();
	uint16_t GetRealScanline();
	uint16_t GetVblankEndScanline();
	uint16_t GetScanline();
	uint16_t GetCycle();
	uint16_t GetNmiScanline();
	uint16_t GetVblankStart();

	SnesPpuState GetState();
	SnesPpuState& GetStateRef();
	void GetState(SnesPpuState& state, bool returnPartialState);

	bool ProcessEndOfScanline(uint16_t& hClock);
	bool IsInOverclockedScanline();
	void UpdateSpcState();
	void UpdateNmiScanline();
	uint16_t GetLastScanline();

	bool IsHighResOutput();
	uint16_t* GetScreenBuffer();
	uint16_t* GetPreviousScreenBuffer();
	uint8_t* GetVideoRam();
	uint8_t* GetCgRam();
	uint8_t* GetSpriteRam();
	void SetVoxelCaptureEnabled(bool enabled);
	bool IsVoxelCaptureEnabled() const;
	bool SetVoxelAuthoringEnabled(bool enabled);
	void SetVoxelSceneSignatureEnabled(bool enabled);
	SnesVoxelCaptureMemoryStats GetVoxelCaptureMemoryStats() const;
	void SetVoxelHardwareObservationJournalEnabled(bool enabled);
	void ResetVoxelHardwareObservationJournal();
	bool TryCopyPublishedVoxelFrame(SnesVoxelFrame& output) const;
	bool TryGetPublishedVoxelFrameInfo(
		uint64_t& frameNumber,
		uint16_t& height
	) const;
	bool TryCopyVoxelFrame(uint64_t frameNumber, SnesVoxelFrame& output) const;
	uint32_t DrainVoxelHardwareObservations(
		uint64_t* frameNumbers,
		SnesVoxelHardwareSprite* sprites,
		uint32_t spriteCapacity,
		uint8_t* canonicalPixels,
		uint16_t* canonicalColors,
		uint32_t pixelCapacity,
		uint32_t& pixelCount,
		uint64_t& dropCount
	);
	bool TryCopyVoxelAuthoringLayer(
		uint64_t frameNumber,
		uint8_t layer,
		SnesVoxelAuthoringPixel* output,
		uint32_t capacity,
		uint16_t& height
	) const;
	bool TryCopyVoxelRendererFrame(uint64_t frameNumber, SnesVoxelFrame& output) const;
	SnesVoxelFrameCopyResult TryCopyVoxelRendererFrameDetailed(
		uint64_t frameNumber,
		SnesVoxelFrame& output
	) const;

	void DebugSendFrame();

	void SetLocationLatchRequest(uint16_t x, uint16_t y);
	void ProcessLocationLatchRequest();
	void LatchLocationValues();

	uint8_t Read(uint16_t addr);
	void Write(uint32_t addr, uint8_t value);

	void Serialize(Serializer& s) override;
};
