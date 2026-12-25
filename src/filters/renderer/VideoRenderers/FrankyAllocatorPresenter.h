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

#pragma once

#include "BounceCache.h"
#include "AllocatorCommon.h"
#include "AllocatorPresenterImpl.h"
#include "SubPic/ISubRender.h"
#include <d3d11_1.h>
#include "SubPic/ISubRender11.h"
#include "../../transform/MPCVideoDec/D3D11Decoder/ID3DVideoMemoryConfiguration.h"
#include "../../transform/MPCVideoDec/D3D11Decoder/IMpcBouncePresentation.h"

namespace DSObjects
{
	class CFrankyAllocatorPresenter
		: public CAllocatorPresenterImpl
		, ISubRenderCallback4
		, ISubRender11Callback
		, public IMpcBouncePresentation
		, public IMpcBounceLead
	{
		CComPtr<IUnknown> m_pFrankyRenderer;
		bool m_bFrankyFullscreenControl = false;

		struct Frame {
			CComPtr<ID3D11Texture2D> dx11;
			CComPtr<IDirect3DSurface9> dx9;
		};
		CCritSec m_bounceLock;
		BounceCache<Frame> m_frames;
		Frame m_current;
		// Borrowed only for the duration of the renderer's device registration.
		ID3D11Device* m_device11 = nullptr;
		IDirect3DDevice9* m_device9 = nullptr;
		bool m_enabled = false, m_replaying = false;
		ULONGLONG m_pendingSince = 0;
		REFERENCE_TIME m_displayTime = 0, m_segment = 0;
		double m_rate = 1.0;
		size_t m_frameBytes = 0;
		UINT m_width = 0, m_height = 0, m_format = 0;

		// Conversion primitive: invoked only on the renderer callback thread.
		bool ConvertNativeBounce11(IMediaSample* sample, const RECT& sourceRect, const RECT& destRect);
		ULONGLONG m_nativeGeneration = 0, m_nativeQueuedAt = 0;
		REFERENCE_TIME m_nativePts = -1;
		HRESULT m_nativeResult = E_ABORT;
		CComPtr<IMediaSample> m_nativeSample;
		void ClearNativeBounce();
		REFERENCE_TIME RenderNativeBounce(const RECT& source, const RECT& dest);
		void ClearBounce();
		bool Transfer11(Frame& frame);
		bool Transfer9(Frame& frame);
		REFERENCE_TIME ProcessBounce(REFERENCE_TIME time);

	public:
		STDMETHODIMP PlayBounceLead(ULONGLONG generation, REFERENCE_TIME target, REFERENCE_TIME* last, REFERENCE_TIME* boundary) override;
		STDMETHODIMP BeginBounce(ULONGLONG generation) override;
		STDMETHODIMP SubmitBounce(ULONGLONG generation, IMediaSample* sample, REFERENCE_TIME mediaPts) override;
		STDMETHODIMP PollBounce(ULONGLONG generation, REFERENCE_TIME mediaPts) override;
		STDMETHODIMP EndBounce(ULONGLONG generation) override;
		bool SetBounceRange(REFERENCE_TIME a, REFERENCE_TIME b) override;
		bool PresentBounce(REFERENCE_TIME target) override;
		CFrankyAllocatorPresenter(HWND hWnd, HRESULT& hr, CString& _Error);
		virtual ~CFrankyAllocatorPresenter();

		DECLARE_IUNKNOWN
		STDMETHODIMP NonDelegatingQueryInterface(REFIID riid, void** ppv) override;

		// ISubRenderCallback
		STDMETHODIMP SetDevice(IDirect3DDevice9* pD3DDev) override;
		STDMETHODIMP Render(REFERENCE_TIME rtStart, int left, int top, int right,
							int bottom, int width, int height) override {
			return RenderEx(rtStart, 0, 0, left, top, right, bottom, width, height);
		};

		// ISubRenderCallback2
		STDMETHODIMP RenderEx(REFERENCE_TIME rtStart, REFERENCE_TIME rtStop, REFERENCE_TIME atpf,
							  int left, int top, int right, int bottom, int width, int height) override {
			return RenderEx2(rtStart, rtStop, atpf, { left, top, right, bottom },
			{ left, top, right, bottom }, { 0, 0, width, height });
		};

		// ISubRenderCallback3
		STDMETHODIMP RenderEx2(REFERENCE_TIME rtStart, REFERENCE_TIME rtStop,
							   REFERENCE_TIME atpf, RECT croppedVideoRect,
							   RECT originalVideoRect, RECT viewportRect,
							   const double videoStretchFactor = 1.0) override {
			return RenderEx3(rtStart, rtStop, atpf, croppedVideoRect, originalVideoRect, viewportRect, videoStretchFactor);
		}

		// ISubRenderCallback4
		STDMETHODIMP RenderEx3(REFERENCE_TIME rtStart, REFERENCE_TIME rtStop,
							   REFERENCE_TIME atpf, RECT croppedVideoRect,
							   RECT originalVideoRect, RECT viewportRect,
							   const double videoStretchFactor = 1.0,
							   int xOffsetInPixels = 0, DWORD flags = 0) override;


		// ISubRender11Callback
		STDMETHODIMP SetDevice11(ID3D11Device* pD3DDev);

		STDMETHODIMP Render11(REFERENCE_TIME rtStart, REFERENCE_TIME rtStop,
							  REFERENCE_TIME atpf, RECT croppedVideoRect,
							  RECT originalVideoRect, RECT viewportRect,
							  const double videoStretchFactor = 1.0,
							  int xOffsetInPixels = 0, DWORD flags = 0) override;

		// IAllocatorPresenter
		STDMETHODIMP CreateRenderer(IUnknown** ppRenderer) override;
		STDMETHODIMP_(CLSID) GetAPCLSID() override;
		STDMETHODIMP_(SIZE) GetVideoSize() override;
		STDMETHODIMP_(SIZE) GetVideoSizeAR() override;
		STDMETHODIMP_(void) SetPosition(RECT w, RECT v) override;
		STDMETHODIMP SetRotation(int rotation) override;
		STDMETHODIMP_(int) GetRotation() override;
		STDMETHODIMP SetFlip(bool flip) override;
		STDMETHODIMP_(bool) GetFlip() override;
		STDMETHODIMP_(bool) Paint(bool bAll) override;
		STDMETHODIMP GetDIB(BYTE* lpDib, DWORD* size) override;
		STDMETHODIMP GetDisplayedImage(LPVOID* dibImage) override;
		STDMETHODIMP_(int) GetPixelShaderMode() override;
		STDMETHODIMP ClearPixelShaders(int target) override;
		STDMETHODIMP AddPixelShader(int target, LPCWSTR name, LPCSTR profile, LPCSTR sourceCode) override;
		STDMETHODIMP_(bool) IsRendering() override;
		STDMETHODIMP_(void) SetStereo3DSettings(Stereo3DSettings* pStereo3DSets) override;
		STDMETHODIMP_(void) SetExtraSettings(ExtraRendererSettings* pExtraSets) override;
	};
}
