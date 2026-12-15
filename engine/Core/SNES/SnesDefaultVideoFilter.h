#pragma once

#include "pch.h"
#include "Shared/Video/BaseVideoFilter.h"
#include "Shared/SettingTypes.h"

class SnesDefaultVideoFilter : public BaseVideoFilter
{
private:
	static constexpr uint32_t ColorLookupTableSize = 0x8000;
	uint32_t _calculatedPalette[0x8000] = {};
	std::atomic<uint64_t> _colorConversionRevision { 0 };
	VideoConfig _videoConfig = {};

	SnesHighResBlendMode _highResBlendMode = SnesHighResBlendMode::None;
	bool _forceFixedRes = false;

	void InitLookupTable();

	__forceinline static uint32_t BlendPixels(uint32_t a, uint32_t b);
	__forceinline uint32_t GetPixel(uint16_t* ppuFrame, uint32_t offset);

	void ApplyBlend(FrameInfo frameInfo, uint32_t* out);

protected:
	void OnBeforeApplyFilter() override;
	FrameInfo GetFrameInfo() override;

public:
	SnesDefaultVideoFilter(Emulator* emu);

	void ApplyFilter(uint16_t* ppuOutputBuffer) override;
	bool TryConvertPixels(
		const uint16_t* pixels,
		uint32_t* argbColors,
		uint32_t count
	) const override;
	bool TryCopyColorLookupTable(
		uint32_t* argbColors,
		uint32_t capacity,
		uint64_t& revision
	) const override;
	uint64_t GetColorConversionRevision() const override;
	OverscanDimensions GetOverscan() override;
};
