#pragma once

#include "Common.h"
#include "Core/Shared/Interfaces/IRenderingDevice.h"
#include "Core/Shared/Interfaces/IMessageManager.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/SimpleLock.h"
#include "Utilities/Timer.h"
#include "VoxelRenderer/Backend/PresentationResizeDebouncer.h"
#include "VoxelRenderer/Compact/GpuTileAssetRegistry.h"
#include "VoxelRenderer/Compact/GpuTileSceneTypes.h"
#include "VoxelRenderer/Runtime/VoxelRenderTypes.h"

#include <array>

using namespace DirectX;

class Emulator;

namespace VoxelRenderer
{
	class ChronoVoxelResolver;
	class DiligentVoxelRenderer;
}

namespace DirectX
{
	class SpriteBatch;
}

struct HudRenderInfo
{
	ID3D11Texture2D* Texture = nullptr;
	ID3D11ShaderResourceView* Shader = nullptr;
	uint32_t Width = 0;
	uint32_t Height = 0;
};

class Renderer final : public IRenderingDevice
{
private:
	Emulator* _emu;

	HWND _hWnd = nullptr;

	ID3D11Device* _pd3dDevice = nullptr;
	ID3D11DeviceContext* _pDeviceContext = nullptr;
	IDXGISwapChain* _pSwapChain = nullptr;
	ID3D11RenderTargetView* _pRenderTargetView = nullptr;

	atomic<bool> _needFlip = false;
	bool _voxelNeedFlip = false;
	uint8_t* _textureBuffer[2] = { nullptr, nullptr };
	ID3D11Texture2D* _pTexture = nullptr;
	ID3D11ShaderResourceView* _pTextureSrv = nullptr;

	HudRenderInfo _emuHud = {};
	HudRenderInfo _scriptHud = {};

	bool _frameChanged = true;
	SimpleLock _frameLock;
	SimpleLock _textureLock;

	unique_ptr<SpriteBatch> _spriteBatch;
	unique_ptr<VoxelRenderer::ChronoVoxelResolver> _chronoVoxelResolver;
	unique_ptr<VoxelRenderer::DiligentVoxelRenderer> _voxelRenderer;
	bool _voxelGpuDisabled = false;
	uint64_t _voxelOutputFailureCount = 0;
	uint64_t _lastVoxelOutputFailureLogFrame = 0;
	uint64_t _voxelCuboidsPresentedCount = 0;
	uint64_t _voxelVisualDropCount = 0;
	uint64_t _voxelCacheTelemetryCount = 0;
	std::array<uint32_t, 1024> _voxelBuildTimeUs = {};
	size_t _voxelBuildTimeSampleCount = 0;
	size_t _voxelBuildTimeSampleIndex = 0;
	atomic<DWORD> _renderThreadId = 0;
	atomic<bool> _resizePending = false;
	atomic<uint32_t> _pendingEmuFrameWidth = 0;
	atomic<uint32_t> _pendingEmuFrameHeight = 0;
	atomic<uint32_t> _pendingRendererWidth = 0;
	atomic<uint32_t> _pendingRendererHeight = 0;
	// Accessed by the UpdateFrame producer before it publishes a deferred
	// presentation-only resize.
	VoxelRenderer::PresentationResizeDebouncer _presentationResizeDebouncer;
	atomic<bool> _voxelBuildMemoryTrimRequested = false;
	vector<VoxelRenderer::GpuVoxelInstance> _voxelBuildInstances;
	VoxelRenderer::CompactGpuTileFramePacket _voxelBuildCompact;
	shared_ptr<const VoxelRenderer::GpuTileAssetRegistrySnapshot>
		_voxelBuildCompactAssets;
	shared_ptr<const VoxelRenderer::GpuTileColorLookupSnapshot>
		_voxelBuildCompactColors;
	vector<VoxelRenderer::GpuModelSliceInstance> _voxelBuildModelSlices;
	VoxelRenderer::GeneratedFrameInfo _voxelBuildGenerated = {};
	vector<VoxelRenderer::GpuVoxelInstance> _voxelInstances[2];
	VoxelRenderer::CompactGpuTileFramePacket _voxelCompact[2];
	shared_ptr<const VoxelRenderer::GpuTileAssetRegistrySnapshot>
		_voxelCompactAssets[2];
	shared_ptr<const VoxelRenderer::GpuTileColorLookupSnapshot>
		_voxelCompactColors[2];
	vector<VoxelRenderer::GpuModelSliceInstance> _voxelModelSlices[2];
	uint64_t _voxelFrameNumber[2] = {};
	VoxelRenderer::GeneratedFrameInfo _voxelGenerated[2] = {};
	VoxelRenderer::Camera _voxelCamera[2] = {};
	VoxelRenderer::Lighting _voxelLighting[2] = {};
	uint32_t _voxelAntiAliasingSamples[2] = { 1, 1 };
	VoxelRenderer::SupersamplingSettings _voxelSupersampling[2] = {};
	VoxelRenderer::PathTracing _voxelPathTracing[2] = {};
	VoxelRenderer::VisualEffects _voxelVisualEffects[2] = {};
	VoxelRenderer::PathQualitySettings _voxelPathQuality[2] = {};
	VoxelRenderer::PathLookSettings _voxelPathLook[2] = {};
	VoxelRenderer::WorldAtmosphereSettings _voxelWorldAtmosphere[2] = {};
	VoxelRenderer::VisibilityOrderingSettings _voxelVisibilityOrdering[2] = {};
	VoxelRenderer::LayerOffsetsSettings _voxelLayerOffsets[2] = {};
	VoxelRenderer::AdvancedLightingSettings _voxelAdvancedLighting[2] = {};
	VoxelRenderer::VolumetricLightingSettings _voxelVolumetricLighting[2] = {};
	VoxelRenderer::ProfileRuntimeMode _voxelRuntimeMode[2] = {};
	bool _voxelReplacesFullFrame[2] = {};
	uint64_t _videoFrameNumber[2] = {};

	const uint32_t _bytesPerPixel = 4;
	uint32_t _screenBufferSize = 0;

	bool _newFullscreen = false;
	bool _fullscreen = false;
	uint32_t _fullscreenRefreshRate = 60;
	bool _useSrgbTextureFormat = false;

	uint32_t _screenWidth = 0;
	uint32_t _screenHeight = 0;

	uint32_t _realScreenHeight = 240;
	uint32_t _realScreenWidth = 256;
	uint32_t _leftMargin = 0;
	uint32_t _topMargin = 0;
	uint32_t _monitorWidth = 0;
	uint32_t _monitorHeight = 0;

	uint32_t _emuFrameHeight = 0;
	uint32_t _emuFrameWidth = 0;

	atomic<int> _resetCounter = 0;

	HRESULT InitDevice();
	void CleanupDevice();

	void SetScreenSize(
		uint32_t width,
		uint32_t height,
		uint32_t rendererWidth = 0,
		uint32_t rendererHeight = 0
	);

	ID3D11Texture2D* CreateTexture(uint32_t width, uint32_t height);
	ID3D11ShaderResourceView* GetShaderResourceView(ID3D11Texture2D* texture);
	void DrawScreen();

	bool CreateHudTexture(HudRenderInfo& hud, uint32_t newWidth, uint32_t newHeight);
	void DrawHud(HudRenderInfo& hud, RenderSurfaceInfo& hudSurface);

	HRESULT CreateRenderTargetView();
	void ReleaseRenderTargetView();
	HRESULT CreateEmuTextureBuffers();
	void ResetTextureBuffers();

	DXGI_FORMAT GetTextureFormat();

public:
	Renderer(Emulator* emu, HWND hWnd);
	~Renderer();

	void SetExclusiveFullscreenMode(bool fullscreen, void* windowHandle) override;

	void Reset() override;
	void Render(RenderSurfaceInfo& emuHud, RenderSurfaceInfo& scriptHud) override;
	void OnRendererThreadStarted() override;
	void ClearFrame() override;

	void UpdateFrame(RenderedFrame& frame) override;
};
