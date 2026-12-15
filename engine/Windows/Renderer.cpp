#include "Common.h"
#include "Renderer.h"
#include "DirectXTK/SpriteBatch.h"
#include "Core/Shared/Emulator.h"
#include "Core/Shared/Video/VideoDecoder.h"
#include "Core/Shared/Video/VideoRenderer.h"
#include "Core/Shared/MessageManager.h"
#include "Core/Shared/SettingTypes.h"
#include "Core/Shared/EmuSettings.h"
#include "Utilities/UTF8Util.h"
#include "VoxelRenderer/Scene/ChronoVoxelResolver.h"
#include "VoxelRenderer/Backend/DiligentVoxelRenderer.h"
#include "VoxelRenderer/Runtime/VoxelRuntimeStatus.h"

#include <algorithm>
#include <chrono>

using namespace DirectX;

Renderer::Renderer(Emulator* emu, HWND hWnd)
{
	_emu = emu;
	_hWnd = hWnd;
	_chronoVoxelResolver.reset(new VoxelRenderer::ChronoVoxelResolver());
	_voxelRenderer.reset(new VoxelRenderer::DiligentVoxelRenderer());

	SetScreenSize(256, 224);
}

Renderer::~Renderer()
{
	VideoRenderer* videoRenderer = _emu->GetVideoRenderer();
	if(videoRenderer) {
		videoRenderer->UnregisterRenderingDevice(this);
	}
	CleanupDevice();
}

void Renderer::OnRendererThreadStarted()
{
	const DWORD currentThreadId = GetCurrentThreadId();
	const DWORD previousThreadId = _renderThreadId.exchange(
		currentThreadId,
		std::memory_order_acq_rel
	);
	if(previousThreadId != 0 && previousThreadId != currentThreadId) {
		MessageManager::LogDiagnostic(
			"Renderer: video-thread owner changed from " +
			std::to_string(previousThreadId) + " to " +
			std::to_string(currentThreadId) + "."
		);
	}
}

void Renderer::SetExclusiveFullscreenMode(bool fullscreen, void* windowHandle)
{
	if(fullscreen != _fullscreen || _hWnd != (HWND)windowHandle) {
		int counter = _resetCounter;

		_hWnd = (HWND)windowHandle;
		_monitorWidth = _emu->GetSettings()->GetVideoConfig().FullscreenResWidth;
		_monitorHeight = _emu->GetSettings()->GetVideoConfig().FullscreenResHeight;

		_newFullscreen = fullscreen;

		while(_resetCounter <= counter) {
			std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(10));
		}
	}
}

DXGI_FORMAT Renderer::GetTextureFormat()
{
	return _useSrgbTextureFormat ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_B8G8R8A8_UNORM;
}

void Renderer::SetScreenSize(
	uint32_t width,
	uint32_t height,
	uint32_t rendererWidth,
	uint32_t rendererHeight
)
{
	VideoConfig cfg = _emu->GetSettings()->GetVideoConfig();
	FrameInfo rendererSize = {};
	if(rendererWidth != 0 && rendererHeight != 0) {
		rendererSize.Width = rendererWidth;
		rendererSize.Height = rendererHeight;
	} else {
		rendererSize = _emu->GetVideoRenderer()->GetRendererSize();
	}
	uint32_t refreshRate = _emu->GetFps() < 55 ? cfg.ExclusiveFullscreenRefreshRatePal : cfg.ExclusiveFullscreenRefreshRateNtsc;

	auto hasImmediateChange = [=] {
		return
			_emuFrameHeight != height ||
			_emuFrameWidth != width ||
			_newFullscreen != _fullscreen ||
			_useSrgbTextureFormat != cfg.UseSrgbTextureFormat ||
			(_fullscreen && _fullscreenRefreshRate != refreshRate) ||
			(_fullscreen && (_realScreenHeight != _monitorHeight || _realScreenWidth != _monitorWidth));
	};
	auto hasPresentationSizeChange = [=] {
		return VoxelRenderer::PresentationResizeDebouncer::
			IsMeaningfullyDifferent(
				_screenWidth,
				_screenHeight,
				rendererSize.Width,
				rendererSize.Height
			);
	};
	auto needUpdate = [&] {
		return hasImmediateChange() || hasPresentationSizeChange();
	};
	// UpdateFrame calls SetScreenSize for every emulated frame. Check whether
	// anything actually changed before publishing a cross-thread request;
	// otherwise _resizePending would make UpdateFrame discard every correctly
	// sized frame and the swap chain would remain permanently black.
	if(!needUpdate()) {
		return;
	}

	// Swap-chain, render-target, and voxel-device teardown must stay on the
	// video/render owner. UpdateFrame can arrive from the emulation thread while
	// the previous frame is still being composed; defer only a real resize
	// instead of releasing D3D resources underneath that command list.
	const DWORD currentThreadId = GetCurrentThreadId();
	const DWORD renderOwnerThreadId = _renderThreadId.load(
		std::memory_order_acquire
	);
	if(renderOwnerThreadId != 0 && currentThreadId != renderOwnerThreadId) {
		if(!hasImmediateChange() &&
			hasPresentationSizeChange() &&
			!_presentationResizeDebouncer.Observe(
				_screenWidth,
				_screenHeight,
				rendererSize.Width,
				rendererSize.Height
			)) {
			return;
		}
		if(hasImmediateChange()) {
			_presentationResizeDebouncer.Reset();
		}
		_pendingEmuFrameWidth.store(width, std::memory_order_release);
		_pendingEmuFrameHeight.store(height, std::memory_order_release);
		_pendingRendererWidth.store(
			rendererSize.Width,
			std::memory_order_release
		);
		_pendingRendererHeight.store(
			rendererSize.Height,
			std::memory_order_release
		);
		const bool wasPending = _resizePending.exchange(
			true,
			std::memory_order_acq_rel
		);
		if(!wasPending) {
			MessageManager::LogDiagnostic(
				"Renderer: deferred resize to the video thread (requested " +
				std::to_string(width) + "x" + std::to_string(height) +
				", output " + std::to_string(_screenWidth) + "x" +
				std::to_string(_screenHeight) + "->" +
				std::to_string(rendererSize.Width) + "x" +
				std::to_string(rendererSize.Height) + ")."
			);
		}
		return;
	}

	if(needUpdate()) {
		MessageManager::LogDiagnostic(
			"Renderer resize: applying request on video owner " +
			std::to_string(currentThreadId) + "."
		);
		auto frameLock = _frameLock.AcquireSafe();
		auto textureLock = _textureLock.AcquireSafe();
		if(needUpdate()) {
			MessageManager::LogDiagnostic(
				"Renderer resize: frame and texture locks acquired."
			);
			_emuFrameHeight = height;
			_emuFrameWidth = width;

			bool needReset = _fullscreen != _newFullscreen;
			bool fullscreenResizeMode = _fullscreen && _newFullscreen;

			if(_pSwapChain && _fullscreen && !_newFullscreen) {
				HRESULT hr = _pSwapChain->SetFullscreenState(FALSE, NULL);
				if(FAILED(hr)) {
					MessageManager::Log("SetFullscreenState(FALSE) failed - Error:" + std::to_string(hr));
				}
			}

			if(_useSrgbTextureFormat != cfg.UseSrgbTextureFormat) {
				_useSrgbTextureFormat = cfg.UseSrgbTextureFormat;
				needReset = true;
			}

			_fullscreen = _newFullscreen;
			if(_fullscreenRefreshRate != refreshRate) {
				_fullscreenRefreshRate = refreshRate;
				needReset = true;
			}

			_screenHeight = rendererSize.Height;
			_screenWidth = rendererSize.Width;

			if(_fullscreen) {
				if(_realScreenHeight != _monitorHeight) {
					_realScreenHeight = _monitorHeight;
					needReset = true;
				}

				if(_realScreenWidth != _monitorWidth) {
					_realScreenWidth = _monitorWidth;
					needReset = true;
				}

				//Ensure the screen width/height is smaller or equal to the fullscreen resolution, no matter the requested scale
				if(_monitorHeight < _screenHeight || _monitorWidth < _screenWidth) {
					double scale = (double)width / (double)height;
					_screenHeight = _monitorHeight;
					_screenWidth = (uint32_t)(scale * _screenHeight);
					if(_monitorWidth < _screenWidth) {
						_screenWidth = _monitorWidth;
						_screenHeight = (uint32_t)(_screenWidth / scale);
					}
				}
			} else {
				_realScreenHeight = _screenHeight;
				_realScreenWidth = _screenWidth;
			}

			_leftMargin = (_realScreenWidth - _screenWidth) / 2;
			_topMargin = (_realScreenHeight - _screenHeight) / 2;

			_screenBufferSize = _realScreenHeight * _realScreenWidth;

			if(!_pSwapChain || needReset) {
				MessageManager::LogDiagnostic(
					"Renderer resize: resetting the D3D11 device/swap chain."
				);
				Reset();
				MessageManager::LogDiagnostic(
					"Renderer resize: D3D11 device/swap-chain reset completed."
				);
			} else {
				if(fullscreenResizeMode) {
					ResetTextureBuffers();
					CreateEmuTextureBuffers();
				} else {
					ResetTextureBuffers();
					ReleaseRenderTargetView();
					MessageManager::LogDiagnostic(
						"Renderer resize: calling IDXGISwapChain::ResizeBuffers."
					);
					const HRESULT resizeResult = _pSwapChain->ResizeBuffers(
						1,
						_realScreenWidth,
						_realScreenHeight,
						GetTextureFormat(),
						0
					);
					MessageManager::LogDiagnostic(
						"Renderer resize: ResizeBuffers result=" +
						std::to_string((long)resizeResult) + "."
					);
					if(FAILED(resizeResult)) {
						MessageManager::Log(
							"SwapChain::ResizeBuffers() failed - Error:" +
							std::to_string((long)resizeResult)
						);
						Reset();
					} else {
						CreateRenderTargetView();
						CreateEmuTextureBuffers();
					}
				}
			}
		}
	}
}

void Renderer::Reset()
{
	auto lock = _frameLock.AcquireSafe();
	CleanupDevice();
	if(FAILED(InitDevice())) {
		CleanupDevice();
	} else {
		_emu->GetVideoRenderer()->RegisterRenderingDevice(this);
	}

	_resetCounter++;
}

void Renderer::CleanupDevice()
{
	_voxelRenderer->Shutdown();
	// Cleanup can run on the render/UI owner while UpdateFrame belongs to the
	// video producer. Request producer-side scratch reclamation instead of
	// mutating its vectors from this thread.
	_voxelBuildMemoryTrimRequested.store(true, std::memory_order_release);
	_voxelCacheTelemetryCount = 0;
	_voxelBuildTimeSampleCount = 0;
	_voxelBuildTimeSampleIndex = 0;
	_voxelBuildTimeUs.fill(0);
	// Device reset does not end ownership of the VideoRenderer thread. Clearing
	// this ID lets UpdateFrame perform swap-chain work on the emulation thread
	// before the next Render call. A real thread restart publishes its new owner
	// through OnRendererThreadStarted().
	_resizePending.store(false, std::memory_order_release);
	_pendingEmuFrameWidth.store(0, std::memory_order_release);
	_pendingEmuFrameHeight.store(0, std::memory_order_release);
	_pendingRendererWidth.store(0, std::memory_order_release);
	_pendingRendererHeight.store(0, std::memory_order_release);
	_voxelCuboidsPresentedCount = 0;
	_voxelVisualDropCount = 0;
	{
		auto voxelStateLock = _textureLock.AcquireSafe();
		for(uint32_t slot = 0; slot < 2; slot++) {
			std::vector<VoxelRenderer::GpuVoxelInstance>().swap(
				_voxelInstances[slot]
			);
			VoxelRenderer::CompactGpuTileFramePacket emptyCompact;
			std::swap(_voxelCompact[slot], emptyCompact);
			_voxelCompactAssets[slot].reset();
			_voxelCompactColors[slot].reset();
			std::vector<VoxelRenderer::GpuModelSliceInstance>().swap(
				_voxelModelSlices[slot]
			);
			_voxelFrameNumber[slot] = 0;
			_voxelGenerated[slot] = {};
			_voxelCamera[slot] = VoxelRenderer::Camera {};
			_voxelLighting[slot] = VoxelRenderer::Lighting {};
			_voxelAntiAliasingSamples[slot] = 1;
			_voxelSupersampling[slot] = VoxelRenderer::SupersamplingSettings {};
			_voxelPathTracing[slot] = VoxelRenderer::PathTracing {};
			_voxelVisualEffects[slot] = VoxelRenderer::VisualEffects {};
			_voxelPathQuality[slot] = VoxelRenderer::PathQualitySettings {};
			_voxelPathLook[slot] = VoxelRenderer::PathLookSettings {};
			_voxelWorldAtmosphere[slot] =
				VoxelRenderer::WorldAtmosphereSettings {};
			_voxelVisibilityOrdering[slot] =
				VoxelRenderer::VisibilityOrderingSettings {};
			_voxelLayerOffsets[slot] =
				VoxelRenderer::LayerOffsetsSettings {};
			_voxelAdvancedLighting[slot] =
				VoxelRenderer::AdvancedLightingSettings {};
			_voxelVolumetricLighting[slot] =
				VoxelRenderer::VolumetricLightingSettings {};
			_voxelRuntimeMode[slot] =
				VoxelRenderer::ProfileRuntimeMode::Production;
			_voxelReplacesFullFrame[slot] = false;
			_videoFrameNumber[slot] = 0;
		}
		_needFlip = false;
		_voxelNeedFlip = false;
	}
	ResetTextureBuffers();
	ReleaseRenderTargetView();
	if(_pSwapChain) {
		_pSwapChain->SetFullscreenState(false, nullptr);
		_pSwapChain->Release();
		_pSwapChain = nullptr;
	}
	if(_pDeviceContext) {
		_pDeviceContext->Release();
		_pDeviceContext = nullptr;
	}
	if(_pd3dDevice) {
		_pd3dDevice->Release();
		_pd3dDevice = nullptr;
	}
	if(_emuHud.Texture) {
		_emuHud.Texture->Release();
		_emuHud.Texture = nullptr;
	}
	if(_emuHud.Shader) {
		_emuHud.Shader->Release();
		_emuHud.Shader = nullptr;
	}
	if(_scriptHud.Texture) {
		_scriptHud.Texture->Release();
		_scriptHud.Texture = nullptr;
	}
	if(_scriptHud.Shader) {
		_scriptHud.Shader->Release();
		_scriptHud.Shader = nullptr;
	}
}

void Renderer::ResetTextureBuffers()
{
	if(_pTexture) {
		_pTexture->Release();
		_pTexture = nullptr;
	}
	if(_pTextureSrv) {
		_pTextureSrv->Release();
		_pTextureSrv = nullptr;
	}

	delete[] _textureBuffer[0];
	_textureBuffer[0] = nullptr;
	delete[] _textureBuffer[1];
	_textureBuffer[1] = nullptr;
}

void Renderer::ReleaseRenderTargetView()
{
	MessageManager::LogDiagnostic(
		"Renderer resize: releasing voxel render-target references."
	);
	_voxelRenderer->SetRenderTarget(nullptr);
	MessageManager::LogDiagnostic(
		"Renderer resize: D3D11 voxel target released."
	);
	if(_pRenderTargetView) {
		_pRenderTargetView->Release();
		_pRenderTargetView = nullptr;
	}
	MessageManager::LogDiagnostic(
		"Renderer resize: swap-chain render-target view released."
	);
}

HRESULT Renderer::CreateRenderTargetView()
{
	// Create a render target view
	ID3D11Texture2D* pBackBuffer = nullptr;
	HRESULT hr = _pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)&pBackBuffer);
	if(FAILED(hr)) {
		MessageManager::Log("SwapChain::GetBuffer() failed - Error:" + std::to_string(hr));
		return hr;
	}

	hr = _pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &_pRenderTargetView);
	if(SUCCEEDED(hr) && _voxelRenderer->IsReady()) {
		_voxelRenderer->SetRenderTarget(pBackBuffer);
	}
	pBackBuffer->Release();
	if(FAILED(hr)) {
		MessageManager::Log("D3DDevice::CreateRenderTargetView() failed - Error:" + std::to_string(hr));
		return hr;
	}

	_pDeviceContext->OMSetRenderTargets(1, &_pRenderTargetView, nullptr);

	return S_OK;
}

HRESULT Renderer::CreateEmuTextureBuffers()
{
	// Setup the viewport
	D3D11_VIEWPORT vp;
	vp.Width = (FLOAT)_realScreenWidth;
	vp.Height = (FLOAT)_realScreenHeight;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	vp.TopLeftX = 0;
	vp.TopLeftY = 0;
	_pDeviceContext->RSSetViewports(1, &vp);

	_textureBuffer[0] = new uint8_t[_emuFrameWidth * _emuFrameHeight * 4];
	_textureBuffer[1] = new uint8_t[_emuFrameWidth * _emuFrameHeight * 4];
	memset(_textureBuffer[0], 0, _emuFrameWidth * _emuFrameHeight * 4);
	memset(_textureBuffer[1], 0, _emuFrameWidth * _emuFrameHeight * 4);

	_pTexture = CreateTexture(_emuFrameWidth, _emuFrameHeight);
	if(!_pTexture) {
		return S_FALSE;
	}
	_pTextureSrv = GetShaderResourceView(_pTexture);
	if(!_pTextureSrv) {
		return S_FALSE;
	}

	////////////////////////////////////////////////////////////////////////////
	_spriteBatch.reset(new SpriteBatch(_pDeviceContext));

	return S_OK;
}

//--------------------------------------------------------------------------------------
// Create Direct3D device and swap chain
//--------------------------------------------------------------------------------------
HRESULT Renderer::InitDevice()
{
	HRESULT hr = S_OK;

	UINT createDeviceFlags = 0;
#ifdef _DEBUG
	createDeviceFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

	D3D_DRIVER_TYPE driverTypes[] = {
		D3D_DRIVER_TYPE_HARDWARE,
		D3D_DRIVER_TYPE_WARP,
		D3D_DRIVER_TYPE_REFERENCE,
	};
	UINT numDriverTypes = ARRAYSIZE(driverTypes);

	D3D_FEATURE_LEVEL featureLevels[] = {
		D3D_FEATURE_LEVEL_11_1,
		D3D_FEATURE_LEVEL_11_0,
		D3D_FEATURE_LEVEL_10_1,
		D3D_FEATURE_LEVEL_10_0,
	};
	UINT numFeatureLevels = ARRAYSIZE(featureLevels);

	DXGI_SWAP_CHAIN_DESC sd;
	ZeroMemory(&sd, sizeof(sd));
	sd.BufferCount = 1;
	sd.BufferDesc.Width = _realScreenWidth;
	sd.BufferDesc.Height = _realScreenHeight;
	sd.BufferDesc.Format = GetTextureFormat();
	sd.BufferDesc.RefreshRate.Numerator = _fullscreenRefreshRate;
	sd.BufferDesc.RefreshRate.Denominator = 1;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.Flags = _fullscreen ? DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH : 0;
	sd.OutputWindow = _hWnd;
	sd.SampleDesc.Count = 1;
	sd.SampleDesc.Quality = 0;
	sd.Windowed = TRUE;

	D3D_DRIVER_TYPE driverType = D3D_DRIVER_TYPE_NULL;
	D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_1;
	for(UINT driverTypeIndex = 0; driverTypeIndex < numDriverTypes; driverTypeIndex++) {
		driverType = driverTypes[driverTypeIndex];
		featureLevel = D3D_FEATURE_LEVEL_11_1;
		hr = D3D11CreateDeviceAndSwapChain(nullptr, driverType, nullptr, createDeviceFlags, featureLevels, numFeatureLevels, D3D11_SDK_VERSION, &sd, &_pSwapChain, &_pd3dDevice, &featureLevel, &_pDeviceContext);

		/*if(FAILED(hr)) {
			MessageManager::Log("D3D11CreateDeviceAndSwapChain() failed - Error:" + std::to_string(hr));
		}*/

		if(hr == E_INVALIDARG) {
			// DirectX 11.0 platforms will not recognize D3D_FEATURE_LEVEL_11_1 so we need to retry without it
			featureLevel = D3D_FEATURE_LEVEL_11_0;
			hr = D3D11CreateDeviceAndSwapChain(nullptr, driverType, nullptr, createDeviceFlags, &featureLevels[1], numFeatureLevels - 1, D3D11_SDK_VERSION, &sd, &_pSwapChain, &_pd3dDevice, &featureLevel, &_pDeviceContext);
		}

		if(SUCCEEDED(hr)) {
			break;
		}
	}

	if(FAILED(hr)) {
		MessageManager::Log("D3D11CreateDeviceAndSwapChain() failed - Error:" + std::to_string(hr));
		return hr;
	}

	if(_fullscreen) {
		hr = _pSwapChain->SetFullscreenState(TRUE, NULL);
		if(FAILED(hr)) {
			MessageManager::Log("SetFullscreenState(true) failed - Error:" + std::to_string(hr));
			MessageManager::Log("Switching back to windowed mode");
			hr = _pSwapChain->SetFullscreenState(FALSE, NULL);
			if(FAILED(hr)) {
				MessageManager::Log("SetFullscreenState(false) failed - Error:" + std::to_string(hr));
				return hr;
			}
		} else {
			//Get actual monitor resolution (which might differ from the one that was requested)
			HMONITOR monitor = MonitorFromWindow(_hWnd, MONITOR_DEFAULTTOPRIMARY);
			MONITORINFO info = {};
			info.cbSize = sizeof(MONITORINFO);
			GetMonitorInfo(monitor, &info);

			uint32_t monitorWidth = info.rcMonitor.right - info.rcMonitor.left;
			uint32_t monitorHeight = info.rcMonitor.bottom - info.rcMonitor.top;

			if(_monitorHeight != monitorHeight || _monitorWidth != monitorWidth) {
				MessageManager::Log(
					"Requested resolution (" + std::to_string(_monitorWidth) + "x" + std::to_string(_monitorHeight) + ") is not available. Resetting to nearest match instead: " +
					std::to_string(monitorWidth) + "x" + std::to_string(monitorHeight));
				_monitorWidth = monitorWidth;
				_monitorHeight = monitorHeight;

				//Make UI wait until this 2nd reset is over
				_resetCounter--;
			}
		}
	}

	hr = CreateRenderTargetView();
	if(FAILED(hr)) {
		return hr;
	}
	hr = CreateEmuTextureBuffers();
	if(FAILED(hr)) {
		return hr;
	}

	char disableVoxelGpu[2] = {};
	_voxelGpuDisabled =
		GetEnvironmentVariableA("MESEN_DISABLE_VOXEL_GPU", disableVoxelGpu, _countof(disableVoxelGpu)) > 0;
	if(!_voxelGpuDisabled &&
		_voxelRenderer->Initialize(_pd3dDevice, _pDeviceContext)) {
		ID3D11Texture2D* pBackBuffer = nullptr;
		if(SUCCEEDED(_pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)&pBackBuffer))) {
			_voxelRenderer->SetRenderTarget(pBackBuffer);
			pBackBuffer->Release();
			_pDeviceContext->OMSetRenderTargets(1, &_pRenderTargetView, nullptr);
		}
	}
	if(_voxelGpuDisabled) {
		MessageManager::Log(
			"VoxelRenderer: GPU backends disabled by MESEN_DISABLE_VOXEL_GPU for diagnostics."
		);
	} else {
		MessageManager::Log(
			"VoxelRenderer: Cuboids is the default backend. "
			"Use Shift+1 for original 2D or Shift+2 for cuboids."
		);
	}

	return S_OK;
}

ID3D11Texture2D* Renderer::CreateTexture(uint32_t width, uint32_t height)
{
	ID3D11Texture2D* texture;

	D3D11_TEXTURE2D_DESC desc;
	ZeroMemory(&desc, sizeof(D3D11_TEXTURE2D_DESC));
	desc.ArraySize = 1;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	desc.Format = GetTextureFormat();
	desc.MipLevels = 1;
	desc.MiscFlags = 0;
	desc.SampleDesc.Count = 1;
	desc.SampleDesc.Quality = 0;
	desc.Usage = D3D11_USAGE_DYNAMIC;
	desc.Width = width;
	desc.Height = height;
	desc.MiscFlags = 0;

	HRESULT hr = _pd3dDevice->CreateTexture2D(&desc, nullptr, &texture);
	if(FAILED(hr)) {
		MessageManager::Log("D3DDevice::CreateTexture() failed - Error:" + std::to_string(hr));
		return nullptr;
	}
	return texture;
}

ID3D11ShaderResourceView* Renderer::GetShaderResourceView(ID3D11Texture2D* texture)
{
	ID3D11ShaderResourceView* shaderResourceView = nullptr;
	HRESULT hr = _pd3dDevice->CreateShaderResourceView(texture, nullptr, &shaderResourceView);
	if(FAILED(hr)) {
		MessageManager::Log("D3DDevice::CreateShaderResourceView() failed - Error:" + std::to_string(hr));
		return nullptr;
	}

	return shaderResourceView;
}

void Renderer::ClearFrame()
{
	//Clear current output and display black frame
	auto lock = _textureLock.AcquireSafe();
	if(_textureBuffer[0]) {
		//_textureBuffer[0] may be null if directx failed to initialize properly
		memset(_textureBuffer[0], 0, _emuFrameWidth * _emuFrameHeight * sizeof(uint32_t));
		_needFlip = true;
		_frameChanged = true;
		_voxelInstances[0].clear();
		_voxelCompact[0].Clear();
		_voxelCompactAssets[0].reset();
		_voxelCompactColors[0].reset();
		_voxelModelSlices[0].clear();
		_voxelFrameNumber[0] = 0;
		_voxelGenerated[0] = {};
		_voxelCamera[0] = VoxelRenderer::Camera {};
		_voxelLighting[0] = VoxelRenderer::Lighting {};
		_voxelAntiAliasingSamples[0] = 1;
		_voxelSupersampling[0] = VoxelRenderer::SupersamplingSettings {};
		_voxelPathTracing[0] = VoxelRenderer::PathTracing {};
		_voxelVisualEffects[0] = VoxelRenderer::VisualEffects {};
		_voxelPathQuality[0] = VoxelRenderer::PathQualitySettings {};
		_voxelPathLook[0] = VoxelRenderer::PathLookSettings {};
		_voxelWorldAtmosphere[0] =
			VoxelRenderer::WorldAtmosphereSettings {};
		_voxelVisibilityOrdering[0] =
			VoxelRenderer::VisibilityOrderingSettings {};
		_voxelLayerOffsets[0] = VoxelRenderer::LayerOffsetsSettings {};
		_voxelAdvancedLighting[0] =
			VoxelRenderer::AdvancedLightingSettings {};
		_voxelVolumetricLighting[0] =
			VoxelRenderer::VolumetricLightingSettings {};
		_voxelRuntimeMode[0] =
			VoxelRenderer::ProfileRuntimeMode::Production;
		_voxelReplacesFullFrame[0] = false;
		_videoFrameNumber[0] = 0;
		_voxelNeedFlip = true;
	}
}

void Renderer::UpdateFrame(RenderedFrame& frame)
{
	SetScreenSize(frame.Width, frame.Height);
	// The frame producer must not write into texture buffers whose dimensions
	// are about to be replaced by the render thread. The existing image remains
	// available for one presentation while the deferred resize is applied.
	if(_resizePending.load(std::memory_order_acquire)) {
		return;
	}
	if(_voxelBuildMemoryTrimRequested.exchange(
		false, std::memory_order_acq_rel
	)) {
		// Producer-owned scratch is released only here. CleanupDevice may run on
		// the UI/render owner and must never mutate these vectors concurrently.
		std::vector<VoxelRenderer::GpuVoxelInstance>().swap(
			_voxelBuildInstances
		);
		std::vector<VoxelRenderer::GpuModelSliceInstance>().swap(
			_voxelBuildModelSlices
		);
		VoxelRenderer::CompactGpuTileFramePacket emptyCompact;
		std::swap(_voxelBuildCompact, emptyCompact);
		_voxelBuildCompactAssets.reset();
		_voxelBuildCompactColors.reset();
		_chronoVoxelResolver->RequestMemoryTrim();
	}
	uint64_t voxelFrameNumber = 0;
	VoxelRenderer::Camera voxelCamera;
	VoxelRenderer::Lighting voxelLighting;
	uint32_t voxelAntiAliasingSamples = 1;
	VoxelRenderer::SupersamplingSettings voxelSupersampling;
	VoxelRenderer::PathTracing voxelPathTracing;
	VoxelRenderer::VisualEffects voxelVisualEffects;
	VoxelRenderer::PathQualitySettings voxelPathQuality;
	VoxelRenderer::PathLookSettings voxelPathLook;
	VoxelRenderer::WorldAtmosphereSettings voxelWorldAtmosphere;
	VoxelRenderer::VisibilityOrderingSettings voxelVisibilityOrdering;
	VoxelRenderer::LayerOffsetsSettings voxelLayerOffsets;
	VoxelRenderer::AdvancedLightingSettings voxelAdvancedLighting;
	VoxelRenderer::VolumetricLightingSettings voxelVolumetricLighting;
	VoxelRenderer::ProfileRuntimeMode voxelRuntimeMode =
		VoxelRenderer::ProfileRuntimeMode::Production;
	bool voxelReplacesFullFrame = false;
	const auto voxelBuildStarted = std::chrono::steady_clock::now();
	const VoxelRenderer::FrameBuildDisposition voxelBuildDisposition =
		_chronoVoxelResolver->BuildFrame(
		_emu,
		frame,
		_voxelBuildInstances,
		_voxelBuildModelSlices,
		_voxelBuildCompact,
		_voxelBuildCompactAssets,
		_voxelBuildCompactColors,
		voxelFrameNumber,
		_voxelBuildGenerated,
		voxelCamera,
		voxelLighting,
		voxelAntiAliasingSamples,
		voxelSupersampling,
		voxelPathTracing,
		voxelVisualEffects,
		voxelPathQuality,
		voxelPathLook,
		voxelWorldAtmosphere,
		voxelVisibilityOrdering,
		voxelLayerOffsets,
		voxelAdvancedLighting,
		voxelVolumetricLighting,
		voxelRuntimeMode,
		voxelReplacesFullFrame
		);
	const auto voxelBuildElapsed = std::chrono::duration_cast<
		std::chrono::microseconds
	>(std::chrono::steady_clock::now() - voxelBuildStarted).count();
	_voxelBuildTimeUs[_voxelBuildTimeSampleIndex] = (uint32_t)std::min<
		uint64_t
	>((uint64_t)std::max<int64_t>(0, voxelBuildElapsed), UINT32_MAX);
	_voxelBuildTimeSampleIndex =
		(_voxelBuildTimeSampleIndex + 1) % _voxelBuildTimeUs.size();
	_voxelBuildTimeSampleCount = std::min(
		_voxelBuildTimeSampleCount + 1,
		_voxelBuildTimeUs.size()
	);
	_voxelCacheTelemetryCount++;
	if(_voxelCacheTelemetryCount == 1 ||
		_voxelCacheTelemetryCount % 600 == 0) {
		const VoxelRenderer::VoxelCacheMemoryStats cacheStats =
			_chronoVoxelResolver->GetCacheMemoryStats();
		std::vector<uint32_t> buildTimes(
			_voxelBuildTimeUs.begin(),
			_voxelBuildTimeUs.begin() + _voxelBuildTimeSampleCount
		);
		std::sort(buildTimes.begin(), buildTimes.end());
		auto percentile = [&buildTimes](size_t percent) {
			if(buildTimes.empty()) return uint32_t(0);
			const size_t index = std::min(
				buildTimes.size() - 1,
				((buildTimes.size() - 1) * percent) / 100
			);
			return buildTimes[index];
		};
		const VoxelRenderer::GpuTileStreamPacket& compactBg =
			_voxelBuildCompact.GetBackgroundStream();
		const size_t compactOccurrenceCount =
			compactBg.Occurrences.size() +
			_voxelBuildCompact.Object.Occurrences.size();
		const size_t compactReferenceCount =
			compactBg.GetReferenceCount() +
			_voxelBuildCompact.Object.GetReferenceCount();
		const size_t compactPacketBytes =
			compactOccurrenceCount *
				sizeof(VoxelRenderer::GpuTileOccurrence) +
			compactReferenceCount * sizeof(VoxelRenderer::GpuVoxelRef);
		auto streamCapacityBytes = [](
			const VoxelRenderer::GpuTileStreamPacket& stream
		) {
			size_t bytes = stream.Occurrences.capacity() *
				sizeof(VoxelRenderer::GpuTileOccurrence) +
				stream.ModelOccurrenceIndices.capacity() * sizeof(uint32_t);
			for(const auto& references : stream.RefsByDensity) {
				bytes += references.capacity() *
					sizeof(VoxelRenderer::GpuVoxelRef);
			}
			return bytes;
		};
		std::array<const VoxelRenderer::GpuTileStreamPacket*, 3>
			seenSharedBackgrounds = {};
		size_t seenSharedBackgroundCount = 0;
		auto packetCapacityBytes = [&](
			const VoxelRenderer::CompactGpuTileFramePacket& packet
		) {
			size_t bytes = streamCapacityBytes(packet.Background) +
				streamCapacityBytes(packet.Object);
			if(packet.SharedBackground != nullptr) {
				const auto* address = packet.SharedBackground.get();
				bool seen = false;
				for(size_t index = 0;
					index < seenSharedBackgroundCount; index++) {
					seen |= seenSharedBackgrounds[index] == address;
				}
				if(!seen && seenSharedBackgroundCount <
					seenSharedBackgrounds.size()) {
					seenSharedBackgrounds[seenSharedBackgroundCount++] = address;
					bytes += streamCapacityBytes(*address);
				}
			}
			return bytes;
		};
		const size_t compactRingCapacityBytes =
			packetCapacityBytes(_voxelBuildCompact) +
			packetCapacityBytes(_voxelCompact[0]) +
			packetCapacityBytes(_voxelCompact[1]);
		const size_t legacyFrameCapacityBytes =
			(_voxelBuildInstances.capacity() +
				_voxelInstances[0].capacity() +
				_voxelInstances[1].capacity()) *
				sizeof(VoxelRenderer::GpuVoxelInstance);
		const size_t modelFrameCapacityBytes =
			(_voxelBuildModelSlices.capacity() +
				_voxelModelSlices[0].capacity() +
				_voxelModelSlices[1].capacity()) *
				sizeof(VoxelRenderer::GpuModelSliceInstance);
		const size_t rendererFrameCapacityBytes =
			legacyFrameCapacityBytes + compactRingCapacityBytes +
			modelFrameCapacityBytes;
		MessageManager::LogDiagnostic(
			"VoxelRenderer CPU cache telemetry: sample=" +
			std::to_string(_voxelCacheTelemetryCount) +
			", bgTiles=" + std::to_string(cacheStats.BgTileEntries) +
			"/" + std::to_string(cacheStats.BgTileBytes) + " bytes" +
			", objAssets=" + std::to_string(cacheStats.ObjEntries) +
			"/" + std::to_string(cacheStats.ObjBytes) + " bytes" +
			", bgState=" + std::to_string(cacheStats.BackgroundStateBytes) +
			", surfaces=" + std::to_string(cacheStats.CachedSurfaceBytes) +
			", colorBuffers=" + std::to_string(cacheStats.ColorBufferBytes) +
			", visibleObj=" + std::to_string(cacheStats.VisibleObjectBytes) +
			", compactInput=" + std::to_string(cacheStats.CompactInputBytes) +
			", compactReference=" +
				std::to_string(cacheStats.CompactReferenceBytes) +
			", compactAssembler=" +
				std::to_string(cacheStats.CompactAssemblerBytes) +
			", compactRegistry=" +
				std::to_string(cacheStats.CompactRegistryBytes) +
			", compactRegistrySnapshot=" +
				std::to_string(cacheStats.CompactRegistrySnapshotBytes) +
			", compactColorLut=" +
				std::to_string(cacheStats.CompactColorLookupBytes) +
			", compactCachedBg=" +
				std::to_string(cacheStats.CompactCachedBackgroundBytes) +
			", capture=" + std::to_string(cacheStats.CaptureTotalBytes) +
			" bytes(fixed=" +
				std::to_string(cacheStats.CaptureFixedFrameBytes) +
			", fullBg=" + std::to_string(cacheStats.CaptureFullBgBytes) +
			", authoring=" +
				std::to_string(cacheStats.CaptureAuthoringBytes) +
			", compressedShadow=" +
				std::to_string(cacheStats.CaptureCompressedSignatureBytes) +
			", compressionScratch=" +
				std::to_string(cacheStats.CaptureCompressionScratchBytes) +
			", metadata=" +
				std::to_string(cacheStats.CaptureMetadataBytes) +
			", resolverSnapshot=" +
				std::to_string(cacheStats.CaptureResolverSnapshotBytes) +
			", complete=" +
				(cacheStats.CaptureStatsComplete ? "yes" : "no") + ")" +
			", total=" + std::to_string(cacheStats.TotalBytes) +
			", rendererFrameCapacity=" +
				std::to_string(rendererFrameCapacityBytes) +
			"(legacy=" + std::to_string(legacyFrameCapacityBytes) +
			", compact=" + std::to_string(compactRingCapacityBytes) +
			", models=" + std::to_string(modelFrameCapacityBytes) + ")" +
			", processScopedUpperBound=" + std::to_string(
				cacheStats.TotalBytes + rendererFrameCapacityBytes
			) +
			", compactPacket=" + std::to_string(compactPacketBytes) +
			" bytes/" + std::to_string(compactOccurrenceCount) +
			" occurrences/" + std::to_string(compactReferenceCount) + " refs" +
			", assemblerLast=" +
				std::to_string(cacheStats.CompactOccurrenceCount) + "/" +
				std::to_string(cacheStats.CompactReferenceCount) +
			", duplicates=" +
				std::to_string(cacheStats.CompactDuplicateCellCount) +
			", ambiguous=" +
				std::to_string(cacheStats.CompactAmbiguousOccurrenceCount) +
			", probes=" + std::to_string(cacheStats.CompactHashProbeCount) +
			"/" +
				std::to_string(cacheStats.CompactMaximumHashProbeLength) +
			", assemblerUs=" +
				std::to_string(cacheStats.LastCompactAssemblerMicroseconds) +
			", registry=" +
				std::to_string(cacheStats.CompactRegistryAssetCount) + " assets/" +
				std::to_string(cacheStats.CompactRegistrySourceCount) + " sources/" +
				std::to_string(cacheStats.CompactRegistryDefaultSourceCount) +
				" explicit-default/" +
				std::to_string(cacheStats.CompactObservedSourceCount) +
				" observed/" +
				std::to_string(cacheStats.CompactRegistryRetiredAssetCount) +
				" retired-assets/" +
				std::to_string(cacheStats.CompactRegistryFreeAssetCount) +
				" free-assets/" +
				std::to_string(cacheStats.CompactRegistryActivePayloadBytes) +
				" active/" +
				std::to_string(cacheStats.CompactRegistryResidentPayloadBytes) +
				" resident/" +
				std::to_string(cacheStats.CompactRegistryCapacityPayloadBytes) +
				" capacity/" +
				std::to_string(cacheStats.CompactRegistryRetiredPayloadBytes) +
				" retired" +
			", dedup=" +
				std::to_string(cacheStats.CompactRegistryDeduplicationHits) +
			", cow=" +
				std::to_string(cacheStats.CompactRegistryCopyOnWriteForks) +
			", rejected=" +
				std::to_string(cacheStats.CompactRegistryRejectedOperations) +
			", buildUs=p50/" + std::to_string(percentile(50)) +
			" p95/" + std::to_string(percentile(95)) +
			" p99/" + std::to_string(percentile(99)) +
			" max/" +
				std::to_string(buildTimes.empty() ? 0 : buildTimes.back()) +
			", buildInstances=" +
			std::to_string(_voxelBuildInstances.size()) + "/" +
			std::to_string(_voxelBuildInstances.capacity()) + "."
		);
	}

	auto lock = _textureLock.AcquireSafe();
	if(_textureBuffer[0]) {
		//_textureBuffer[0] may be null if directx failed to initialize properly
		memcpy(_textureBuffer[0], frame.FrameBuffer, frame.Width * frame.Height * sizeof(uint32_t));
		_needFlip = true;
		_frameChanged = true;
		_videoFrameNumber[0] = frame.FrameNumber;
		if(voxelBuildDisposition ==
			VoxelRenderer::FrameBuildDisposition::Fallback2D) {
			// Keep the producer's generation cache intact, but publish no voxel
			// geometry for this video frame. The exact 2D fallback cannot contain
			// a stale moving OBJ.
			_voxelInstances[0].clear();
			_voxelCompact[0].Clear();
			_voxelCompactAssets[0].reset();
			_voxelCompactColors[0].reset();
			_voxelModelSlices[0].clear();
			_voxelFrameNumber[0] = 0;
			_voxelGenerated[0] = {};
			_voxelCamera[0] = VoxelRenderer::Camera {};
			_voxelLighting[0] = VoxelRenderer::Lighting {};
			_voxelAntiAliasingSamples[0] = 1;
			_voxelSupersampling[0] = VoxelRenderer::SupersamplingSettings {};
			_voxelPathTracing[0] = VoxelRenderer::PathTracing {};
			_voxelVisualEffects[0] = VoxelRenderer::VisualEffects {};
			_voxelPathQuality[0] = VoxelRenderer::PathQualitySettings {};
			_voxelPathLook[0] = VoxelRenderer::PathLookSettings {};
			_voxelWorldAtmosphere[0] =
				VoxelRenderer::WorldAtmosphereSettings {};
			_voxelVisibilityOrdering[0] =
				VoxelRenderer::VisibilityOrderingSettings {};
			_voxelLayerOffsets[0] =
				VoxelRenderer::LayerOffsetsSettings {};
			_voxelAdvancedLighting[0] =
				VoxelRenderer::AdvancedLightingSettings {};
			_voxelVolumetricLighting[0] =
				VoxelRenderer::VolumetricLightingSettings {};
			_voxelRuntimeMode[0] =
				VoxelRenderer::ProfileRuntimeMode::Production;
			_voxelReplacesFullFrame[0] = false;
			_voxelNeedFlip = true;
		} else {
			_voxelInstances[0].swap(_voxelBuildInstances);
			std::swap(_voxelCompact[0], _voxelBuildCompact);
			std::swap(
				_voxelCompactAssets[0],
				_voxelBuildCompactAssets
			);
			std::swap(
				_voxelCompactColors[0],
				_voxelBuildCompactColors
			);
			_voxelModelSlices[0].swap(_voxelBuildModelSlices);
			_voxelFrameNumber[0] = voxelFrameNumber;
			std::swap(
				_voxelGenerated[0],
				_voxelBuildGenerated
			);
			_voxelCamera[0] = voxelCamera;
			_voxelLighting[0] = voxelLighting;
			_voxelAntiAliasingSamples[0] = voxelAntiAliasingSamples;
			_voxelSupersampling[0] = voxelSupersampling;
			_voxelPathTracing[0] = voxelPathTracing;
			_voxelVisualEffects[0] = voxelVisualEffects;
			_voxelPathQuality[0] = voxelPathQuality;
			_voxelPathLook[0] = voxelPathLook;
			_voxelWorldAtmosphere[0] = voxelWorldAtmosphere;
			_voxelVisibilityOrdering[0] = voxelVisibilityOrdering;
			_voxelLayerOffsets[0] = voxelLayerOffsets;
			_voxelAdvancedLighting[0] = voxelAdvancedLighting;
			_voxelVolumetricLighting[0] = voxelVolumetricLighting;
			_voxelRuntimeMode[0] = voxelRuntimeMode;
			_voxelReplacesFullFrame[0] = voxelReplacesFullFrame;
			_voxelNeedFlip = true;
		}
	}
}

void Renderer::DrawScreen()
{
	//Swap buffers - emulator always writes to _textureBuffer[0], screen always draws _textureBuffer[1]
	if(_needFlip) {
		auto lock = _textureLock.AcquireSafe();
		uint8_t* textureBuffer = _textureBuffer[0];
		_textureBuffer[0] = _textureBuffer[1];
		_textureBuffer[1] = textureBuffer;
		std::swap(
			_videoFrameNumber[0],
			_videoFrameNumber[1]
		);
		if(_voxelNeedFlip) {
			_voxelInstances[0].swap(_voxelInstances[1]);
			std::swap(_voxelCompact[0], _voxelCompact[1]);
			std::swap(
				_voxelCompactAssets[0],
				_voxelCompactAssets[1]
			);
			std::swap(
				_voxelCompactColors[0],
				_voxelCompactColors[1]
			);
			_voxelModelSlices[0].swap(_voxelModelSlices[1]);
			std::swap(
				_voxelFrameNumber[0],
				_voxelFrameNumber[1]
			);
			std::swap(
				_voxelGenerated[0],
				_voxelGenerated[1]
			);
			std::swap(_voxelCamera[0], _voxelCamera[1]);
			std::swap(
				_voxelLighting[0],
				_voxelLighting[1]
			);
			std::swap(
				_voxelAntiAliasingSamples[0],
				_voxelAntiAliasingSamples[1]
			);
			std::swap(_voxelSupersampling[0], _voxelSupersampling[1]);
			std::swap(_voxelPathTracing[0], _voxelPathTracing[1]);
			std::swap(_voxelVisualEffects[0], _voxelVisualEffects[1]);
			std::swap(_voxelPathQuality[0], _voxelPathQuality[1]);
			std::swap(_voxelPathLook[0], _voxelPathLook[1]);
			std::swap(
				_voxelWorldAtmosphere[0],
				_voxelWorldAtmosphere[1]
			);
			std::swap(
				_voxelVisibilityOrdering[0],
				_voxelVisibilityOrdering[1]
			);
			std::swap(_voxelLayerOffsets[0], _voxelLayerOffsets[1]);
			std::swap(
				_voxelAdvancedLighting[0],
				_voxelAdvancedLighting[1]
			);
			std::swap(
				_voxelVolumetricLighting[0],
				_voxelVolumetricLighting[1]
			);
			std::swap(_voxelRuntimeMode[0], _voxelRuntimeMode[1]);
			std::swap(
				_voxelReplacesFullFrame[0],
				_voxelReplacesFullFrame[1]
			);
			_voxelNeedFlip = false;
		}
		_needFlip = false;

		if(_frameChanged) {
			_frameChanged = false;
		}
	}

	//Copy buffer to texture
	uint32_t bpp = 4;
	uint32_t rowPitch = _emuFrameWidth * bpp;
	D3D11_MAPPED_SUBRESOURCE dd;
	HRESULT hr = _pDeviceContext->Map(_pTexture, 0, D3D11_MAP_WRITE_DISCARD, 0, &dd);
	if(FAILED(hr)) {
		MessageManager::Log("DeviceContext::Map() failed - Error:" + std::to_string(hr));
		return;
	}
	uint8_t* surfacePointer = (uint8_t*)dd.pData;
	uint8_t* videoBuffer = _textureBuffer[1];
	if(rowPitch != dd.RowPitch) {
		for(uint32_t i = 0, iMax = _emuFrameHeight; i < iMax; i++) {
			memcpy(surfacePointer, videoBuffer, rowPitch);
			videoBuffer += rowPitch;
			surfacePointer += dd.RowPitch;
		}
	} else {
		memcpy(surfacePointer, videoBuffer, rowPitch * _emuFrameHeight);
	}
	_pDeviceContext->Unmap(_pTexture, 0);

	RECT destRect;
	destRect.left = _leftMargin;
	destRect.top = _topMargin;
	destRect.right = _screenWidth + _leftMargin;
	destRect.bottom = _screenHeight + _topMargin;

	// Keep the original frame underneath the voxel pass.  A successful
	// full-frame voxel renderer overwrites this viewport, while a rejected or
	// unavailable voxel backend leaves the emulator's safe 2D fallback visible.
	_spriteBatch->Draw(_pTextureSrv, destRect);
}

bool Renderer::CreateHudTexture(HudRenderInfo& hud, uint32_t newWidth, uint32_t newHeight)
{
	if(hud.Texture) {
		hud.Texture->Release();
		hud.Texture = nullptr;
	}
	if(hud.Shader) {
		hud.Shader->Release();
		hud.Shader = nullptr;
	}

	hud.Width = newWidth;
	hud.Height = newHeight;

	hud.Texture = CreateTexture(hud.Width, hud.Height);
	if(!hud.Texture) {
		return false;
	}
	hud.Shader = GetShaderResourceView(hud.Texture);
	if(!hud.Shader) {
		return false;
	}

	return true;
}

void Renderer::DrawHud(HudRenderInfo& hud, RenderSurfaceInfo& hudSurface)
{
	uint32_t* hudBuffer = hudSurface.Buffer;
	uint32_t newWidth = hudSurface.Width;
	uint32_t newHeight = hudSurface.Height;

	if(newWidth == 0 && newHeight == 0) {
		return;
	}

	bool needRedraw = hudSurface.IsDirty;
	if(hud.Width != newWidth || hud.Height != newHeight || !hud.Texture || !hud.Shader) {
		needRedraw = true;
		if(!CreateHudTexture(hud, newWidth, newHeight)) {
			return;
		}
	}

	if(needRedraw) {
		//Copy buffer to texture
		uint32_t rowPitch = hud.Width * sizeof(uint32_t);
		D3D11_MAPPED_SUBRESOURCE dd;
		HRESULT hr = _pDeviceContext->Map(hud.Texture, 0, D3D11_MAP_WRITE_DISCARD, 0, &dd);
		if(FAILED(hr)) {
			MessageManager::Log("DeviceContext::Map() failed - Error:" + std::to_string(hr));
			return;
		}
		uint8_t* surfacePointer = (uint8_t*)dd.pData;
		uint8_t* videoBuffer = (uint8_t*)hudBuffer;
		if(rowPitch != dd.RowPitch) {
			for(uint32_t i = 0, iMax = hud.Height; i < iMax; i++) {
				memcpy(surfacePointer, videoBuffer, rowPitch);
				videoBuffer += rowPitch;
				surfacePointer += dd.RowPitch;
			}
		} else {
			memcpy(surfacePointer, videoBuffer, hud.Height * rowPitch);
		}
		_pDeviceContext->Unmap(hud.Texture, 0);
	}

	RECT destRect;
	destRect.left = _leftMargin;
	destRect.top = _topMargin;
	destRect.right = _screenWidth + _leftMargin;
	destRect.bottom = _screenHeight + _topMargin;

	_spriteBatch->Draw(hud.Shader, destRect);
}

void Renderer::Render(RenderSurfaceInfo& emuHud, RenderSurfaceInfo& scriptHud)
{
	const DWORD currentRenderThreadId = GetCurrentThreadId();
	DWORD expectedRenderThreadId = 0;
	_renderThreadId.compare_exchange_strong(
		expectedRenderThreadId,
		currentRenderThreadId,
		std::memory_order_acq_rel
	);
	if(_resizePending.exchange(false, std::memory_order_acq_rel)) {
		const uint32_t pendingWidth = _pendingEmuFrameWidth.load(
			std::memory_order_acquire
		);
		const uint32_t pendingHeight = _pendingEmuFrameHeight.load(
			std::memory_order_acquire
		);
		const uint32_t pendingRendererWidth =
			_pendingRendererWidth.load(std::memory_order_acquire);
		const uint32_t pendingRendererHeight =
			_pendingRendererHeight.load(std::memory_order_acquire);
		if(pendingWidth != 0 && pendingHeight != 0) {
			MessageManager::LogDiagnostic(
				"Renderer resize: consuming deferred request " +
				std::to_string(pendingWidth) + "x" +
				std::to_string(pendingHeight) + ", output=" +
				std::to_string(pendingRendererWidth) + "x" +
				std::to_string(pendingRendererHeight) + "."
			);
			SetScreenSize(
				pendingWidth,
				pendingHeight,
				pendingRendererWidth,
				pendingRendererHeight
			);
			MessageManager::LogDiagnostic(
				"Renderer resize: deferred request completed."
			);
		}
	}
	if(_newFullscreen != _fullscreen) {
		SetScreenSize(_emuFrameWidth, _emuFrameHeight);
	}
	// Complete the owner-thread handoff and resize before locking the frame that
	// will use the new resources. SimpleLock is recursive, but doing this work at
	// the boundary keeps swap-chain ownership explicit and prevents the producer
	// from observing a half-applied target generation.
	auto lock = _frameLock.AcquireSafe();

	if(_pDeviceContext == nullptr) {
		//DirectX failed to initialize, try to init
		Reset();
		if(_pDeviceContext == nullptr) {
			//Can't init, prevent crash
			return;
		}
	}

	VideoConfig cfg = _emu->GetSettings()->GetVideoConfig();
	const VoxelRenderer::BackendMode requestedBackend =
		VoxelRenderer::GetRequestedBackend();
	const VoxelRenderer::EdgeMode requestedEdgeMode =
		VoxelRenderer::GetRequestedEdgeMode();

	// Clear the back buffer
	_pDeviceContext->ClearRenderTargetView(_pRenderTargetView, Colors::Black);

	// Draw the original frame first so incomplete voxel packets and transient
	// renderer failures retain the exact emulator output as their safety path.
	// A complete Cuboids packet clears it immediately before the 3D draw below.
	auto drawOriginalScreen = [&]() {
		_spriteBatch->Begin(
			SpriteSortMode_Immediate,
			cfg.UseBilinearInterpolation
		);
		DrawScreen();
		_spriteBatch->End();
	};
	drawOriginalScreen();

	VoxelRenderer::FrameView voxelFrame;
	// The video presentation number remains monotonic even for an explicit 2D
	// fallback packet, which contains no voxel instances.
	voxelFrame.FrameNumber = _videoFrameNumber[1] != 0
		? _videoFrameNumber[1]
		: _voxelFrameNumber[1];
	voxelFrame.Instances = _voxelInstances[1].data();
	voxelFrame.InstanceCount = _voxelInstances[1].size();
	if(_voxelCompact[1].Valid &&
		_voxelCompactAssets[1] != nullptr &&
		_voxelCompactColors[1] != nullptr) {
		voxelFrame.CompactTiles = &_voxelCompact[1];
		voxelFrame.CompactAssets =
			_voxelCompactAssets[1].get();
		voxelFrame.CompactColors =
			_voxelCompactColors[1].get();
	}
	voxelFrame.ModelSlices = _voxelModelSlices[1].data();
	voxelFrame.ModelSliceCount = _voxelModelSlices[1].size();
	voxelFrame.SourceWidth = _emuFrameWidth;
	voxelFrame.SourceHeight = _emuFrameHeight;
	voxelFrame.ViewportX = _leftMargin;
	voxelFrame.ViewportY = _topMargin;
	voxelFrame.ViewportWidth = _screenWidth;
	voxelFrame.ViewportHeight = _screenHeight;
	voxelFrame.AntiAliasingSamples = _voxelAntiAliasingSamples[1];
	voxelFrame.ActiveSupersampling = _voxelSupersampling[1];
	voxelFrame.ActivePathTracing = _voxelPathTracing[1];
	voxelFrame.ActiveVisualEffects = _voxelVisualEffects[1];
	voxelFrame.ActivePathQuality = _voxelPathQuality[1];
	voxelFrame.ActivePathLook = _voxelPathLook[1];
	voxelFrame.ActiveWorldAtmosphere = _voxelWorldAtmosphere[1];
	voxelFrame.ActiveVisibilityOrdering = _voxelVisibilityOrdering[1];
	voxelFrame.ActiveLayerOffsets = _voxelLayerOffsets[1];
	voxelFrame.ActiveAdvancedLighting = _voxelAdvancedLighting[1];
	voxelFrame.ActiveVolumetricLighting = _voxelVolumetricLighting[1];
	voxelFrame.RuntimeMode = _voxelRuntimeMode[1];
	voxelFrame.EmulatedFramesPerSecond = std::max(1.0, _emu->GetFps());
	voxelFrame.ReplacesFullFrame = _voxelReplacesFullFrame[1];
	voxelFrame.ActiveEdgeMode = requestedEdgeMode;
	voxelFrame.Generated = _voxelGenerated[1];
	voxelFrame.ActiveCamera = _voxelCamera[1];
	voxelFrame.ActiveLighting = _voxelLighting[1];
	VoxelRenderer::RecordRuntimeViewport(
		voxelFrame.ViewportX,
		voxelFrame.ViewportY,
		voxelFrame.ViewportWidth,
		voxelFrame.ViewportHeight,
		_realScreenWidth,
		_realScreenHeight,
		voxelFrame.SourceWidth,
		voxelFrame.SourceHeight
	);
	const bool hasCompactCuboids =
		voxelFrame.CompactTiles != nullptr &&
		voxelFrame.CompactTiles->Valid;
	const bool hideOriginal2dForCuboids =
		requestedBackend == VoxelRenderer::BackendMode::Cuboids &&
		voxelFrame.ReplacesFullFrame &&
		(voxelFrame.InstanceCount != 0 ||
			voxelFrame.ModelSliceCount != 0 ||
			hasCompactCuboids);
	if(hideOriginal2dForCuboids) {
		// Camera rotation can expose space between/around the voxelized surface.
		// Clear the original framebuffer so those areas show the neutral output
		// background instead of a second, flat copy of the SNES scene.
		_pDeviceContext->ClearRenderTargetView(
			_pRenderTargetView,
			Colors::Black
		);
	}

	bool voxelDrawn = false;
	switch(requestedBackend) {
		case VoxelRenderer::BackendMode::Original2D:
			break;
		case VoxelRenderer::BackendMode::Cuboids:
			voxelDrawn = _voxelRenderer->Render(
				voxelFrame,
				VoxelRenderer::RenderPath::Instanced
			);
			if(voxelDrawn) {
				_voxelCuboidsPresentedCount++;
			}
			break;
	}
	if(hideOriginal2dForCuboids && !voxelDrawn) {
		VoxelRenderer::RejectFallbackInDevelopment(
			voxelFrame.RuntimeMode,
			"selected voxel backend failed and would restore the original 2D frame"
		);
		// The clear is conditional on an expected complete Cuboids frame. If its
		// GPU draw is rejected, restore the original frame before HUD composition
		// rather than presenting an empty or partially rendered viewport.
		drawOriginalScreen();
	}
	if(!voxelDrawn) {
		if(requestedBackend != VoxelRenderer::BackendMode::Original2D &&
			(voxelFrame.InstanceCount != 0 ||
				voxelFrame.ModelSliceCount != 0 ||
				hasCompactCuboids)) {
			_voxelOutputFailureCount++;
			if(_voxelOutputFailureCount == 1 ||
				voxelFrame.FrameNumber >=
					_lastVoxelOutputFailureLogFrame + 120) {
				_lastVoxelOutputFailureLogFrame = voxelFrame.FrameNumber;
				MessageManager::LogDiagnostic(
					"VoxelRenderer: neither the selected backend nor its safety "
					"path produced a 3D frame; frame=" +
					std::to_string(voxelFrame.FrameNumber) +
					", instances=" +
					std::to_string(voxelFrame.InstanceCount) +
					", modelSlices=" +
					std::to_string(voxelFrame.ModelSliceCount) +
					", failureCount=" +
					std::to_string(_voxelOutputFailureCount) + "."
				);
			}
			_voxelVisualDropCount++;
			if(_voxelVisualDropCount == 1 ||
				_voxelVisualDropCount % 600 == 0) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer frame accounting: visualDrops=" +
					std::to_string(_voxelVisualDropCount) +
					", cuboidsPresented=" +
					std::to_string(_voxelCuboidsPresentedCount) + "."
				);
			}
		}
	}
	VoxelRenderer::SetRuntimeObjReplacementActive(
		voxelDrawn && voxelFrame.ReplacesFullFrame
	);
	_pDeviceContext->OMSetRenderTargets(1, &_pRenderTargetView, nullptr);

	//Draw HUD
	_spriteBatch->Begin(SpriteSortMode_Immediate, false);
	DrawHud(_scriptHud, scriptHud);
	DrawHud(_emuHud, emuHud);
	_spriteBatch->End();

	// Present the information rendered to the back buffer to the front buffer (the screen)
	HRESULT hr = _pSwapChain->Present(cfg.VerticalSync ? 1 : 0, 0);
	if(FAILED(hr)) {
		MessageManager::Log("SwapChain::Present() failed - Error:" + std::to_string(hr));
		if(hr == DXGI_ERROR_DEVICE_REMOVED) {
			MessageManager::Log("D3DDevice: GetDeviceRemovedReason: " + std::to_string(_pd3dDevice->GetDeviceRemovedReason()));
		}
		MessageManager::Log("Trying to reset DX...");
		Reset();
	}
}
