/*
 * (C) 2026 see Authors.txt
 *
 * This file is part of MPC-BE.
 *
 * MPC-BE is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * MPC-BE is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "stdafx.h"
#include "FrankyAllocatorPresenter.h"
#include <cmath>
#include "SubPic/DX9SubPic.h"
#include "SubPic/DX11SubPic.h"
#include "SubPic/SubPicQueueImpl.h"
#include "Variables.h"
#include <clsids.h>
#include "IPinHook.h"
#include <FilterInterfaces.h>

using namespace DSObjects;

//
// CFrankyAllocatorPresenter
//

CFrankyAllocatorPresenter::CFrankyAllocatorPresenter(HWND hWnd, HRESULT& hr, CString &_Error)
	: CAllocatorPresenterImpl(hWnd, hr, &_Error)
{
	if (FAILED(hr)) {
		_Error += L"IAllocatorPresenterImpl failed\n";
		return;
	}

	hr = S_OK;
}

CFrankyAllocatorPresenter::~CFrankyAllocatorPresenter()
{
	// the order is important here
	m_pSubPicQueue.Release();
	m_pSubPicAllocator.Release();
	m_pFrankyRenderer.Release();
}

STDMETHODIMP CFrankyAllocatorPresenter::NonDelegatingQueryInterface(REFIID riid, void** ppv)
{
	if (riid == __uuidof(IMpcBounceLead))
		return GetInterface(static_cast<IMpcBounceLead*>(this), ppv);
	if (riid == __uuidof(IMpcBouncePresentation)) {
		return GetInterface(static_cast<IMpcBouncePresentation*>(this), ppv);
	}
	if (riid != IID_IUnknown && m_pFrankyRenderer) {
		if (SUCCEEDED(m_pFrankyRenderer->QueryInterface(riid, ppv))) {
			return S_OK;
		}
	}

	return QI(ISubRenderCallback)
		   QI(ISubRenderCallback2)
		   QI(ISubRenderCallback3)
		   QI(ISubRenderCallback4)
		   QI(ISubRender11Callback)
		   __super::NonDelegatingQueryInterface(riid, ppv);
}

HRESULT CFrankyAllocatorPresenter::SetDevice(IDirect3DDevice9* pD3DDev)
{
	{
		CAutoLock lock(&m_bounceLock);
		ClearBounce();
		m_device9 = pD3DDev;
		if (pD3DDev) m_device11 = nullptr;
	}
	if (!pD3DDev) {
		// release all resources
		m_pSubPicQueue.Release();
		m_pSubPicAllocator.Release();
		return S_OK;
	}

	CSize screenSize;
	MONITORINFO mi = { sizeof(MONITORINFO) };
	if (GetMonitorInfoW(MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &mi)) {
		screenSize.SetSize(mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top);
	}
	InitMaxSubtitleTextureSize(m_SubpicSets.iMaxTexWidth, screenSize);

	if (m_pSubPicAllocator) {
		m_pSubPicAllocator->ChangeDevice(pD3DDev);
	} else {
		m_pSubPicAllocator = DNew CDX9SubPicAllocator(pD3DDev, m_maxSubtitleTextureSize, true);
		if (!m_pSubPicAllocator) {
			return E_FAIL;
		}
	}

	HRESULT hr = S_OK;
	if (!m_pSubPicQueue) {
		CAutoLock cAutoLock(this);
		m_pSubPicQueue = m_SubpicSets.nCount > 0
						 ? (ISubPicQueue*)DNew CSubPicQueue(m_SubpicSets.nCount, !m_SubpicSets.bAnimationWhenBuffering, m_SubpicSets.bAllowDrop, m_pSubPicAllocator, &hr)
						 : (ISubPicQueue*)DNew CSubPicQueueNoThread(!m_SubpicSets.bAnimationWhenBuffering, m_pSubPicAllocator, &hr);
	} else {
		m_pSubPicQueue->Invalidate();
	}

	if (SUCCEEDED(hr) && m_pSubPicQueue && m_pSubPicProvider) {
		m_pSubPicQueue->SetSubPicProvider(m_pSubPicProvider);
	}

	return hr;
}

// Franky calls us on its rendering thread with the video target bound, before
// subtitle blending. Keep independent system-memory copies, never swap-chain
// buffers. All GPU commands stay in the callback, including paused redraws.
// Endpoint is restricted to the callback path; it never calls IPin::Receive.
// Submit retains the sample until End or replacement after a successful callback.
// The callback acknowledgment means rendering commands were submitted, NOT that
// the external renderer's swap-chain Present succeeded. Do not use it as proof
// of displayed FPS. Caller must verify SDR BT.709, source geometry and graph pause.
void CFrankyAllocatorPresenter::ClearNativeBounce()
{
    m_nativeGeneration = 0;
    m_nativeQueuedAt = 0;
    m_nativePts = -1;
    m_nativeResult = E_ABORT;
    m_nativeSample.Release();
}

STDMETHODIMP CFrankyAllocatorPresenter::BeginBounce(ULONGLONG generation)
{
    CAutoLock lock(&m_bounceLock);
    if (!generation || !m_device11 || FAILED(m_device11->GetDeviceRemovedReason()))
        return VFW_E_WRONG_STATE;
    if (!m_enabled || m_replaying || m_segment != g_tSegmentStart || m_rate != g_dRate) {
        ClearBounce();
        m_enabled = false;
    } else {
        ClearNativeBounce();
    }
    m_segment = g_tSegmentStart;
    m_rate = g_dRate;
    m_nativeGeneration = generation;
    return S_OK;
}

STDMETHODIMP CFrankyAllocatorPresenter::PlayBounceLead(ULONGLONG generation,
    REFERENCE_TIME target, REFERENCE_TIME* last, REFERENCE_TIME* boundary)
{
    if (!last || !boundary) return E_POINTER;
    *boundary = -1;
    {
        CAutoLock lock(&m_bounceLock);
        if (!generation || generation != m_nativeGeneration || m_nativeSample ||
            m_segment != g_tSegmentStart || m_rate != g_dRate) return VFW_E_WRONG_STATE;
        if (!m_enabled) return S_FALSE;
        if (m_replaying && !m_pendingSince) *last = m_displayTime;
    }

    // Paint can re-enter ProcessBounce. Only advance the exclusive boundary
    // after the callback confirms transfer, never on redraw acceptance.
    const bool accepted = PresentBounce(target);
    CAutoLock lock(&m_bounceLock);
    if (generation != m_nativeGeneration || m_segment != g_tSegmentStart ||
        m_rate != g_dRate) return VFW_E_WRONG_STATE;
    if (m_replaying && !m_pendingSince) *last = m_displayTime;
    if (accepted) {
        if (m_replaying) *boundary = m_frames.leadBoundary(m_frameBytes);
        return S_OK;
    }

    // Release remaining cache leases before switching presentation.
    m_frames.clear();
    m_current = {};
    m_pendingSince = m_frameBytes = 0;
    m_replaying = m_enabled = false;
    return S_FALSE;
}

STDMETHODIMP CFrankyAllocatorPresenter::SubmitBounce(ULONGLONG generation,
    IMediaSample* sample, REFERENCE_TIME mediaPts)
{
    {
        CAutoLock lock(&m_bounceLock);
        if (!generation || generation != m_nativeGeneration || !sample || mediaPts < 0 ||
            m_nativeResult == S_FALSE || (m_nativePts >= 0 && mediaPts >= m_nativePts))
            return VFW_E_WRONG_STATE;
        m_nativeSample = sample;
        m_nativePts = mediaPts;
        m_nativeQueuedAt = GetTickCount64();
        m_nativeResult = S_FALSE;
    }
    // Never request redraw with the callback lock held. Redraw may re-enter.
    if (!Paint(true)) {
        CAutoLock lock(&m_bounceLock);
        if (generation == m_nativeGeneration) ClearNativeBounce();
        return E_FAIL;
    }
    return S_FALSE; // Poll observes callback completion, not mere redraw acceptance.
}

STDMETHODIMP CFrankyAllocatorPresenter::PollBounce(ULONGLONG generation, REFERENCE_TIME mediaPts)
{
    CAutoLock lock(&m_bounceLock);
    if (!generation || generation != m_nativeGeneration || mediaPts != m_nativePts ||
        m_segment != g_tSegmentStart || m_rate != g_dRate) return VFW_E_WRONG_STATE;
    if (m_nativeResult == S_FALSE && GetTickCount64() - m_nativeQueuedAt >= 250) {
        ClearNativeBounce();
        return E_ABORT;
    }
    return m_nativeResult;
}

STDMETHODIMP CFrankyAllocatorPresenter::EndBounce(ULONGLONG generation)
{
    CAutoLock lock(&m_bounceLock);
    if (generation == m_nativeGeneration) {
        ClearBounce();
        m_enabled = false;
    }
    return S_OK;
}

REFERENCE_TIME CFrankyAllocatorPresenter::RenderNativeBounce(const RECT& source, const RECT& dest)
{
    CAutoLock lock(&m_bounceLock);
    if (!m_nativeGeneration || !m_nativeSample) return -1;
    if (m_segment != g_tSegmentStart || m_rate != g_dRate || !m_device11) {
        ClearNativeBounce();
        return -1;
    }
    if (!ConvertNativeBounce11(m_nativeSample, source, dest)) {
        m_nativeResult = E_FAIL;
        return -1;
    }
    m_nativeResult = S_OK;
    return m_nativePts;
}

void CFrankyAllocatorPresenter::ClearBounce()
{
    ClearNativeBounce();
	m_frames.clear();
	m_current = {};
	m_replaying = false;
	m_pendingSince = 0;
	m_frameBytes = 0;
}

bool CFrankyAllocatorPresenter::SetBounceRange(REFERENCE_TIME a, REFERENCE_TIME b)
{
	CAutoLock lock(&m_bounceLock);
	ClearBounce();
	m_frames.range(a, b);
	m_segment = g_tSegmentStart;
	m_rate = g_dRate;
	m_enabled = a < b && (m_device11 || m_device9);
	return m_enabled;
}

bool CFrankyAllocatorPresenter::PresentBounce(REFERENCE_TIME target)
{
	{
		CAutoLock lock(&m_bounceLock);
		if (!m_enabled || m_segment != g_tSegmentStart || m_rate != g_dRate) return false;
		// Some renderer versions queue redraws. Allow one outstanding request.
		if (m_pendingSince) return GetTickCount64() - m_pendingSince < 100;
		Frame next;
		if (!m_frames.sample(target, next, m_displayTime)) return false;
		if (!next.dx11 && !next.dx9) return m_replaying;
		m_current = next;
		m_replaying = true;
		m_pendingSince = GetTickCount64();
	}
	// cmd_redraw may synchronously re-enter Render11 or RenderEx3.
	if (!Paint(true)) return false;
	CAutoLock lock(&m_bounceLock);
	return m_enabled && m_replaying;
}

// GPU-only NV12 -> RGB conversion. No raw copy between incompatible formats.
// The caller must retain the lease and serialize use of the immediate context.
// This primitive does not acknowledge a swap-chain Present or alter playback.
bool CFrankyAllocatorPresenter::ConvertNativeBounce11(IMediaSample* sample,
    const RECT& sourceRect, const RECT& destRect)
{
    if (!m_device11 || !sample) return false;
    CComQIPtr<IMediaSampleD3D11> native(sample);
    CComPtr<ID3D11Texture2D> input;
    UINT slice = 0;
    if (!native || FAILED(native->GetD3D11Texture(0, &input, &slice)) || !input) return false;
    CComPtr<ID3D11Device> device;
    input->GetDevice(&device);
    if (device.p != m_device11) return false;
    CComPtr<ID3D11DeviceContext> context;
    m_device11->GetImmediateContext(&context);
    CComPtr<ID3D11RenderTargetView> rtv;
    context->OMGetRenderTargets(1, &rtv, nullptr);
    if (!rtv) return false;
    CComPtr<ID3D11Resource> resource;
    rtv->GetResource(&resource);
    CComQIPtr<ID3D11Texture2D> output(resource);
    if (!output) return false;
    D3D11_TEXTURE2D_DESC src{}, dst{};
    input->GetDesc(&src);
    output->GetDesc(&dst);
    const auto validRect = [](const RECT& r, UINT w, UINT h) {
        return r.left >= 0 && r.top >= 0 && r.right > r.left && r.bottom > r.top
            && static_cast<UINT>(r.right) <= w && static_cast<UINT>(r.bottom) <= h;
    };
    if (src.Format != DXGI_FORMAT_NV12 || slice >= src.ArraySize ||
        src.MipLevels != 1 || src.SampleDesc.Count != 1 ||
        dst.ArraySize != 1 || dst.MipLevels != 1 || dst.SampleDesc.Count != 1 ||
        (dst.Format != DXGI_FORMAT_B8G8R8A8_UNORM && dst.Format != DXGI_FORMAT_R8G8B8A8_UNORM) ||
        !validRect(sourceRect, src.Width, src.Height) || !validRect(destRect, dst.Width, dst.Height))
        return false;
    CComQIPtr<ID3D11VideoDevice> vd(m_device11);
    CComQIPtr<ID3D11VideoContext> vc(context);
    if (!vd || !vc) return false;
    D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
    content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
    content.InputWidth = src.Width; content.InputHeight = src.Height;
    content.OutputWidth = dst.Width; content.OutputHeight = dst.Height;
    content.InputFrameRate.Numerator = content.OutputFrameRate.Numerator = 60;
    content.InputFrameRate.Denominator = content.OutputFrameRate.Denominator = 1;
    content.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
    CComPtr<ID3D11VideoProcessorEnumerator> enumerator;
    if (FAILED(vd->CreateVideoProcessorEnumerator(&content, &enumerator))) return false;
    UINT inFlags = 0, outFlags = 0;
    if (FAILED(enumerator->CheckVideoProcessorFormat(src.Format, &inFlags)) ||
        FAILED(enumerator->CheckVideoProcessorFormat(dst.Format, &outFlags)) ||
        !(inFlags & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) ||
        !(outFlags & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT)) return false;
    CComPtr<ID3D11VideoProcessor> processor;
    if (FAILED(vd->CreateVideoProcessor(enumerator, 0, &processor))) return false;
    D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC iv{};
    iv.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
    iv.Texture2D.ArraySlice = slice;
    CComPtr<ID3D11VideoProcessorInputView> inputView;
    if (FAILED(vd->CreateVideoProcessorInputView(input, enumerator, &iv, &inputView))) return false;
    D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC ov{};
    ov.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
    CComPtr<ID3D11VideoProcessorOutputView> outputView;
    if (FAILED(vd->CreateVideoProcessorOutputView(output, enumerator, &ov, &outputView))) return false;
    vc->VideoProcessorSetStreamFrameFormat(processor, 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
    vc->VideoProcessorSetStreamAutoProcessingMode(processor, 0, FALSE);
    vc->VideoProcessorSetStreamSourceRect(processor, 0, TRUE, &sourceRect);
    vc->VideoProcessorSetStreamDestRect(processor, 0, TRUE, &destRect);
    vc->VideoProcessorSetOutputTargetRect(processor, TRUE, &destRect);
    // Initial conversion primitive is limited to explicitly verified SDR BT.709
    // limited-range NV12 -> full-range RGB. Caller must gate color metadata.
    D3D11_VIDEO_PROCESSOR_COLOR_SPACE inColor{}, outColor{};
    inColor.YCbCr_Matrix = 1; inColor.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
    outColor.RGB_Range = 0; outColor.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
    vc->VideoProcessorSetStreamColorSpace(processor, 0, &inColor);
    vc->VideoProcessorSetOutputColorSpace(processor, &outColor);
    D3D11_VIDEO_PROCESSOR_STREAM stream{};
    stream.Enable = TRUE;
    stream.pInputSurface = inputView;
    return SUCCEEDED(vc->VideoProcessorBlt(processor, outputView, 0, 1, &stream))
        && SUCCEEDED(m_device11->GetDeviceRemovedReason());
}

bool CFrankyAllocatorPresenter::Transfer11(Frame& frame)
{
	CComPtr<ID3D11DeviceContext> context;
	m_device11->GetImmediateContext(&context);
	CComPtr<ID3D11RenderTargetView> view;
	context->OMGetRenderTargets(1, &view, nullptr);
	if (!view) return false;
	CComPtr<ID3D11Resource> resource;
	view->GetResource(&resource);
	CComQIPtr<ID3D11Texture2D> target(resource);
	if (!target) return false;
	D3D11_TEXTURE2D_DESC d = {};
	target->GetDesc(&d);
	if (d.SampleDesc.Count != 1 || d.ArraySize != 1 || d.MipLevels != 1
			|| d.Usage != D3D11_USAGE_DEFAULT || FAILED(m_device11->GetDeviceRemovedReason())) return false;
	if (m_frameBytes && (m_width != d.Width || m_height != d.Height || m_format != UINT(d.Format))) return false;
	if (m_replaying) {
		if (!frame.dx11) return false;
		context->CopyResource(target, frame.dx11);
		return SUCCEEDED(m_device11->GetDeviceRemovedReason());
	}

	if (!frame.dx11) {
		d.Usage = D3D11_USAGE_STAGING;
		d.BindFlags = d.MiscFlags = 0;
		d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (FAILED(m_device11->CreateTexture2D(&d, nullptr, &frame.dx11))) return false;
	}
	context->CopyResource(frame.dx11, target);
	// Measure actual row alignment once. Later copies remain asynchronous.
	if (!m_frameBytes) {
		D3D11_MAPPED_SUBRESOURCE mapped = {};
		if (FAILED(context->Map(frame.dx11, 0, D3D11_MAP_READ, 0, &mapped))) return false;
		m_frameBytes = size_t(mapped.RowPitch) * d.Height;
		context->Unmap(frame.dx11, 0);
		m_width = d.Width;
		m_height = d.Height;
		m_format = UINT(d.Format);
	}
	return true;
}

bool CFrankyAllocatorPresenter::Transfer9(Frame& frame)
{
	CComPtr<IDirect3DSurface9> target;
	D3DSURFACE_DESC d = {};
	if (FAILED(m_device9->GetRenderTarget(0, &target)) || FAILED(target->GetDesc(&d))
			|| d.MultiSampleType != D3DMULTISAMPLE_NONE) return false;
	if (m_frameBytes && (m_width != d.Width || m_height != d.Height || m_format != UINT(d.Format))) return false;
	if (m_replaying) {
		return frame.dx9 && SUCCEEDED(m_device9->UpdateSurface(frame.dx9, nullptr, target, nullptr));
	}
	if (!frame.dx9 && FAILED(m_device9->CreateOffscreenPlainSurface(d.Width, d.Height,
			d.Format, D3DPOOL_SYSTEMMEM, &frame.dx9, nullptr))) return false;
	if (FAILED(m_device9->GetRenderTargetData(target, frame.dx9))) return false;
	if (!m_frameBytes) {
		D3DLOCKED_RECT rect = {};
		if (FAILED(frame.dx9->LockRect(&rect, nullptr, D3DLOCK_READONLY))) return false;
		if (FAILED(frame.dx9->UnlockRect()) || rect.Pitch <= 0) return false;
		m_frameBytes = size_t(rect.Pitch) * d.Height;
		m_width = d.Width;
		m_height = d.Height;
		m_format = UINT(d.Format);
	}
	return true;
}

REFERENCE_TIME CFrankyAllocatorPresenter::ProcessBounce(REFERENCE_TIME time)
{
	CAutoLock lock(&m_bounceLock);
	if (!m_enabled) return -1;
	if (m_segment != g_tSegmentStart || m_rate != g_dRate) {
		ClearBounce();
		m_segment = g_tSegmentStart;
		m_rate = g_dRate;
	}
	const auto pts = m_segment + std::llround((time - m_segment) * m_rate);
	if (!m_replaying && !m_frames.accepts(pts)) return -1;
	try {
		auto frame = m_replaying ? m_current : m_frames.acquire();
		bool ready = true;
		if (!frame.dx11 && !frame.dx9) {
			MEMORYSTATUSEX memory = {};
			memory.dwLength = sizeof(memory);
			ready = GlobalMemoryStatusEx(&memory) && memory.ullAvailPhys >= 512ull * 1024 * 1024;
		}
		if (ready && (m_device11 ? Transfer11(frame) : m_device9 && Transfer9(frame))) {
			if (m_replaying) {
				m_pendingSince = 0;
				return m_displayTime;
			}
			if (m_frames.append(pts, frame, m_frameBytes)) return -1;
		}
	} catch (const std::bad_alloc&) {
		// Continue normal presentation and let the player use reverse seeks.
	}
	m_enabled = false;
	ClearBounce();
	return -1;
}

// ISubRenderCallback4

HRESULT CFrankyAllocatorPresenter::RenderEx3(REFERENCE_TIME rtStart,
											REFERENCE_TIME rtStop,
											REFERENCE_TIME atpf,
											RECT croppedVideoRect,
											RECT originalVideoRect,
											RECT viewportRect,
											const double videoStretchFactor,
											int xOffsetInPixels, DWORD flags)
{
	const auto nativeTime = RenderNativeBounce(originalVideoRect, croppedVideoRect);
	const auto replayTime = nativeTime >= 0 ? nativeTime : ProcessBounce(rtStart);
	CheckPointer(m_pSubPicQueue, E_UNEXPECTED);

	if (replayTime >= 0) {
		SetTime(replayTime);
	} else if (!g_bExternalSubtitleTime) {
		if (g_bExternalSubtitle && g_dRate != 0.0) {
			const REFERENCE_TIME sampleTime = rtStart - g_tSegmentStart;
			SetTime(g_tSegmentStart + sampleTime * g_dRate);
		} else {
			SetTime(rtStart);
		}
	}
	if (atpf > 0) {
		m_fps = 10000000.0 / atpf;
		m_pSubPicQueue->SetFPS(m_fps);
	}

	return AlphaBltSubPic(viewportRect, croppedVideoRect, xOffsetInPixels);
}

// ISubRender11Callback

HRESULT CFrankyAllocatorPresenter::SetDevice11(ID3D11Device* pD3DDev)
{
	{
		CAutoLock lock(&m_bounceLock);
		ClearBounce();
		m_device11 = pD3DDev;
		if (pD3DDev) m_device9 = nullptr;
	}
	if (!pD3DDev) {
		// release all resources
		m_pSubPicQueue.Release();
		m_pSubPicAllocator.Release();
		return S_OK;
	}

	CSize screenSize;
	MONITORINFO mi = { sizeof(MONITORINFO) };
	if (GetMonitorInfoW(MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &mi)) {
		screenSize.SetSize(mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top);
	}
	InitMaxSubtitleTextureSize(m_SubpicSets.iMaxTexWidth, screenSize);

	if (m_pSubPicAllocator) {
		m_pSubPicAllocator->ChangeDevice(pD3DDev);
	}
	else {
		m_pSubPicAllocator = DNew CDX11SubPicAllocator(pD3DDev, m_maxSubtitleTextureSize);
		if (!m_pSubPicAllocator) {
			return E_FAIL;
		}
	}

	HRESULT hr = S_OK;
	if (!m_pSubPicQueue) {
		CAutoLock cAutoLock(this);
		m_pSubPicQueue = m_SubpicSets.nCount > 0
			? (ISubPicQueue*)DNew CSubPicQueue(m_SubpicSets.nCount, !m_SubpicSets.bAnimationWhenBuffering, m_SubpicSets.bAllowDrop, m_pSubPicAllocator, &hr)
			: (ISubPicQueue*)DNew CSubPicQueueNoThread(!m_SubpicSets.bAnimationWhenBuffering, m_pSubPicAllocator, &hr);
	}
	else {
		m_pSubPicQueue->Invalidate();
	}

	if (SUCCEEDED(hr) && m_pSubPicQueue && m_pSubPicProvider) {
		m_pSubPicQueue->SetSubPicProvider(m_pSubPicProvider);
	}

	return hr;
}

HRESULT CFrankyAllocatorPresenter::Render11(
	REFERENCE_TIME rtStart,
	REFERENCE_TIME rtStop,
	REFERENCE_TIME atpf,
	RECT croppedVideoRect,
	RECT originalVideoRect,
	RECT viewportRect,
	const double videoStretchFactor,
	int xOffsetInPixels, DWORD flags)
{
	return RenderEx3(rtStart, rtStop, atpf, croppedVideoRect, originalVideoRect, viewportRect, videoStretchFactor, xOffsetInPixels, flags);
}

// IAllocatorPresenter

STDMETHODIMP CFrankyAllocatorPresenter::CreateRenderer(IUnknown** ppRenderer)
{
	CheckPointer(ppRenderer, E_POINTER);
	ASSERT(!m_pFrankyRenderer);

	HRESULT hr = m_pFrankyRenderer.CoCreateInstance(CLSID_FrankyRenderer, GetOwner());
	if (FAILED(hr)) {
		return hr;
	}

	if (CComQIPtr<ISubRender> pSR = m_pFrankyRenderer.p) {
		VERIFY(SUCCEEDED(pSR->SetCallback(this)));
	}
	if (CComQIPtr<ISubRender11> pSR11 = m_pFrankyRenderer.p) {
		VERIFY(SUCCEEDED(pSR11->SetCallback11(this)));
	}

	(*ppRenderer = (IUnknown*)(INonDelegatingUnknown*)(this))->AddRef();

	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		hr = pIExFilterConfig->Flt_SetBool("lessRedraws", true);
		hr = pIExFilterConfig->Flt_SetBool("d3dFullscreenControl", m_bFrankyFullscreenControl);
		hr = pIExFilterConfig->Flt_SetBool("allowDeepColorBitmaps", true);
	}

	CComQIPtr<IBaseFilter> pBF(m_pFrankyRenderer);
	HookNewSegmentAndReceive(GetFirstPin(pBF), true);

	return S_OK;
}

STDMETHODIMP_(CLSID) CFrankyAllocatorPresenter::GetAPCLSID()
{
	return CLSID_FrankyAllocatorPresenter;
}

STDMETHODIMP_(void) CFrankyAllocatorPresenter::SetPosition(RECT w, RECT v)
{
	if (CComQIPtr<IBasicVideo> pBV = m_pFrankyRenderer.p) {
		pBV->SetDefaultSourcePosition();
		pBV->SetDestinationPosition(v.left, v.top, v.right - v.left, v.bottom - v.top);
	}

	if (CComQIPtr<IVideoWindow> pVW = m_pFrankyRenderer.p) {
		pVW->SetWindowPosition(w.left, w.top, w.right - w.left, w.bottom - w.top);
	}

	__super::SetPosition(w, v);
}

STDMETHODIMP CFrankyAllocatorPresenter::SetRotation(int rotation)
{
	if (AngleStep90(rotation)) {
		HRESULT hr = E_NOTIMPL;
		if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
			int curRotation = rotation;
			hr = pIExFilterConfig->Flt_GetInt("rotation", &curRotation);
			if (SUCCEEDED(hr) && rotation != curRotation) {
				hr = pIExFilterConfig->Flt_SetInt("rotation", rotation);
				if (SUCCEEDED(hr)) {
					m_bOtherTransform = true;
				}
			}
		}
		return hr;
	}
	return E_INVALIDARG;
}

STDMETHODIMP_(int) CFrankyAllocatorPresenter::GetRotation()
{
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		int rotation = 0;
		if (SUCCEEDED(pIExFilterConfig->Flt_GetInt("rotation", &rotation))) {
			return rotation;
		}
	}
	return 0;
}

STDMETHODIMP CFrankyAllocatorPresenter::SetFlip(bool flip)
{
	HRESULT hr = E_NOTIMPL;
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		bool curFlip = false;
		hr = pIExFilterConfig->Flt_GetBool("flip", &curFlip);
		if (SUCCEEDED(hr) && flip != curFlip) {
			hr = pIExFilterConfig->Flt_SetBool("flip", flip);
			if (SUCCEEDED(hr)) {
				m_bOtherTransform = true;
			}
		}
	}
	return hr;
}

STDMETHODIMP_(bool) CFrankyAllocatorPresenter::GetFlip()
{
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		bool flip = false;
		if (SUCCEEDED(pIExFilterConfig->Flt_GetBool("flip", &flip))) {
			return flip;
		}
	}
	return false;
}

STDMETHODIMP_(SIZE) CFrankyAllocatorPresenter::GetVideoSize()
{
	SIZE size = {};
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		static_assert(sizeof(__int64) == sizeof(size));
		if (SUCCEEDED(pIExFilterConfig->Flt_GetInt64("originalVideoSize", (__int64*)&size))) {
			return size;
		}
	}
	if (CComQIPtr<IBasicVideo> pBV = m_pFrankyRenderer.p) {
		// Final size of the video, after all scaling and cropping operations
		// This is also aspect ratio adjusted
		pBV->GetVideoSize(&size.cx, &size.cy);
	}
	return size;
}

STDMETHODIMP_(SIZE) CFrankyAllocatorPresenter::GetVideoSizeAR()
{
	SIZE size = {0, 0};
	if (CComQIPtr<IBasicVideo2> pBV2 = m_pFrankyRenderer.p) {
		pBV2->GetPreferredAspectRatio(&size.cx, &size.cy);
	}
	return size;
}

STDMETHODIMP_(bool) CFrankyAllocatorPresenter::Paint(bool /*bAll*/)
{
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		return SUCCEEDED(pIExFilterConfig->Flt_SetBool("cmd_redraw", true));
	}
	return false;
}

STDMETHODIMP CFrankyAllocatorPresenter::GetDIB(BYTE* lpDib, DWORD* size)
{
	HRESULT hr = E_NOTIMPL;
	if (CComQIPtr<IBasicVideo> pBV = m_pFrankyRenderer.p) {
		hr = pBV->GetCurrentImage((long*)size, (long*)lpDib);
	}
	return hr;
}

STDMETHODIMP CFrankyAllocatorPresenter::GetDisplayedImage(LPVOID* dibImage)
{
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		unsigned size = 0;
		HRESULT hr = pIExFilterConfig->Flt_GetBin("displayedImage", dibImage, &size);

		return hr;
	}

	return E_FAIL;
}

STDMETHODIMP_(int) CFrankyAllocatorPresenter::GetPixelShaderMode()
{
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		int rtype = 0;
		if (S_OK == pIExFilterConfig->Flt_GetInt("renderType", &rtype)) {
			return rtype;
		}
	}
	return -1;
}

STDMETHODIMP CFrankyAllocatorPresenter::ClearPixelShaders(int target)
{
	HRESULT hr = E_FAIL;

	if (TARGET_SCREEN == target) {
		if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
			hr = pIExFilterConfig->Flt_SetBool("cmd_clearPostScaleShaders", true);
		}
	}
	return hr;
}

static BYTE* WriteChunk(BYTE* dst, const uint32_t code, const int32_t size, BYTE* data)
{
	memcpy(dst, &code, 4);
	dst += 4;
	memcpy(dst, &size, 4);
	dst += 4;
	memcpy(dst, data, size);
	dst += size;

	return dst;
}

STDMETHODIMP CFrankyAllocatorPresenter::AddPixelShader(int target, LPCWSTR name, LPCSTR profile, LPCSTR sourceCode)
{
	int iProfile = 0;
	if (strcmp(profile, "ps_3_0") == 0
			|| strcmp(profile, "ps_2_0") == 0
			|| strcmp(profile, "ps_2_a") == 0
			|| strcmp(profile, "ps_2_b") == 0) {
		iProfile = 3;
	}
	else if (!strcmp(profile, "ps_4_0")) {
		iProfile = 4;
	}
	else {
		return E_INVALIDARG;
	}

	HRESULT hr = E_ABORT;
	const int namesize = wcslen(name) * sizeof(wchar_t);
	const int codesize = strlen(sourceCode);

	if (codesize && TARGET_SCREEN == target) {
		if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
			int rtype = 0;
			hr = pIExFilterConfig->Flt_GetInt("renderType", &rtype);
			if (S_OK == hr && (rtype == 9 && iProfile == 3 || rtype == 11 && iProfile == 4)) {
				int size = 8 + codesize;
				if (namesize) {
					size += 8 + namesize;
				}

				BYTE* pBuf = (BYTE*)LocalAlloc(LMEM_FIXED, size);
				if (pBuf) {
					BYTE* p = pBuf;
					if (namesize) {
						p = WriteChunk(p, FCC('NAME'), namesize, (BYTE*)name);
					}
					p = WriteChunk(p, FCC('CODE'), codesize, (BYTE*)sourceCode);

					hr = pIExFilterConfig->Flt_SetBin("cmd_addPostScaleShader", (LPVOID)pBuf, size);
					LocalFree(pBuf);
				}
			}
		}
	}

	return hr;
}

STDMETHODIMP_(bool) CFrankyAllocatorPresenter::IsRendering()
{
	if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
		int playbackState;
		if (SUCCEEDED(pIExFilterConfig->Flt_GetInt("playbackState", &playbackState))) {
			return playbackState == State_Running;
		}
	}

	return false;
}

STDMETHODIMP_(void) CFrankyAllocatorPresenter::SetStereo3DSettings(Stereo3DSettings* pStereo3DSets)
{
	if (pStereo3DSets) {
		m_Stereo3DSets = *pStereo3DSets;
		if (CComQIPtr<IExFilterConfig> pIExFilterConfig = m_pFrankyRenderer.p) {
			pIExFilterConfig->Flt_SetInt("stereo3dTransform", m_Stereo3DSets.iTransform);
		}
	}
}

STDMETHODIMP_(void) CFrankyAllocatorPresenter::SetExtraSettings(ExtraRendererSettings* pExtraSets)
{
	if (pExtraSets && !m_pFrankyRenderer) {
		m_bFrankyFullscreenControl = pExtraSets->bMPCVRFullscreenControl;
	}
}
