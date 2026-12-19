/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2025 see Authors.txt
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
#include "MainFrm.h"
#include "DSUtil/DXVAState.h"
#include "DSUtil/FileHandle.h"
#include "WicUtils.h"
#include "PlayerToolBar.h"
#include "RateControl.h"

constexpr auto ID_GPU = 99999999;
int CompactRepeatMode();

// Compact controls occupy the flexible separator, leaving the native play and mute buttons intact.
static CRect CompactControlRect(const CRect& area, int index)
{
	const int unit = std::max(22, static_cast<int>(area.Height()));
	const int left = area.left + index * unit;
	return CRect(left, area.top, left + (index == 4 ? unit * 2 : unit), area.bottom);
}

static CRect CompactTimelineRect(const CRect& area, bool controlsInCaption)
{
	const int unit = std::max(22, static_cast<int>(area.Height()));
	return CRect(area.left + (controlsInCaption ? 1 : 6) * unit + 66, area.top, area.right - 144, area.bottom);
}

static CString CompactTime(REFERENCE_TIME rt)
{
	const auto seconds = std::max<REFERENCE_TIME>(0, rt) / 10000000;
	CString value;
	value.Format(L"%02lld:%02lld:%02lld", seconds / 3600, (seconds / 60) % 60, seconds % 60);
	return value;
}

// CPlayerToolBar

typedef HRESULT (__stdcall * SetWindowThemeFunct)(HWND hwnd, LPCWSTR pszSubAppName, LPCWSTR pszSubIdList);

IMPLEMENT_DYNAMIC(CPlayerToolBar, CToolBar)

CPlayerToolBar::CPlayerToolBar(CMainFrame* pMainFrame)
	: m_pMainFrame(pMainFrame)
{
	bool ok = m_svgToolbar.Load(::GetProgramDir() + L"toolbar.svg");
	if (ok) {
		int w, h;
		ok = m_svgToolbar.GetOriginalSize(w, h);
		if (!ok || (w != h * 15 && w != h * 16)) {
			DLog(L"CPlayerToolBar::CPlayerToolBar() Incorrect toolbar.svg");
			m_svgToolbar.Clear();
		}
	}
}

CPlayerToolBar::~CPlayerToolBar()
{
	if (m_hGPUIcon) {
		DestroyIcon(m_hGPUIcon);
	}
}

struct HLS {
	double H, L, S;

	HLS(const RGBQUAD& rgb) {
		double R = rgb.rgbRed / 255.0;
		double G = rgb.rgbGreen / 255.0;
		double B = rgb.rgbBlue / 255.0;
		double max = std::max({ R, G, B });
		double min = std::min({ R, G, B });

		L = (max + min) / 2.0;

		if (max == min) {
			S = H = 0.0;
		} else {
			double d = max - min;

			S = (L < 0.5) ? (d / (max + min)) : (d / (2.0 - max - min));

			if (R == max) {
				H = (G - B) / d;
			} else if (G == max) {
				H = 2.0 + (B - R) / d;
			} else { // if (B == max)
				H = 4.0 + (R - G) / d;
			}
			H /= 6.0;
			if (H < 0.0) {
				H += 1.0;
			}
		}
	}

	RGBQUAD toRGBQUAD() {
		RGBQUAD rgb;
		rgb.rgbReserved = 255;

		if (S == 0.0) {
			rgb.rgbRed = rgb.rgbGreen = rgb.rgbBlue = BYTE(L * 255);
		} else {
			auto hue2rgb = [](double p, double q, double h) {
				if (h < 0.0) {
					h += 1.0;
				} else if (h > 1.0) {
					h -= 1.0;
				}

				if (h < 1.0 / 6.0) {
					return p + (q - p) * 6.0 * h;
				} else if (h < 0.5) {
					return q;
				} else if (h < 2.0 / 3.0) {
					return p + (q - p) * (2.0 / 3.0 - h) * 6.0;
				}
				return p;
			};

			double q = (L < 0.5) ? (L * (1 + S)) : (L + S - L * S);
			double p = 2 * L - q;

			rgb.rgbRed = BYTE(hue2rgb(p, q, H + 1.0 / 3.0) * 255);
			rgb.rgbGreen = BYTE(hue2rgb(p, q, H) * 255);
			rgb.rgbBlue = BYTE(hue2rgb(p, q, H - 1.0 / 3.0) * 255);
		}

		return rgb;
	}
};

void CPlayerToolBar::SwitchTheme()
{
	CAppSettings& s = AfxGetAppSettings();

	CToolBarCtrl& tb = GetToolBarCtrl();
	m_nButtonHeight = 16;

	if (m_imgListActive.GetSafeHandle()) {
		m_imgListActive.DeleteImageList();
	}

	if (m_imgListDisabled.GetSafeHandle()) {
		m_imgListDisabled.DeleteImageList();
	}

	if (m_nUseDarkTheme != (int)s.bUseDarkTheme) {
		VERIFY(LoadToolBar(IDB_PLAYERTOOLBAR));

		ModifyStyleEx(WS_EX_LAYOUTRTL, WS_EX_NOINHERITLAYOUT);

		tb.SetExtendedStyle(TBSTYLE_EX_DRAWDDARROWS);
		tb.DeleteButton(1);
		tb.DeleteButton(tb.GetButtonCount() - 1);
		tb.DeleteButton(tb.GetButtonCount() - 1);

		SetMute(s.fMute);

		UINT styles[] = {
			TBBS_CHECKGROUP, TBBS_CHECKGROUP,
			TBBS_SEPARATOR,
			TBBS_BUTTON, TBBS_BUTTON, TBBS_BUTTON, TBBS_BUTTON,
			TBBS_SEPARATOR,
			TBBS_BUTTON,
			TBBS_BUTTON,
			TBBS_SEPARATOR,
			TBBS_SEPARATOR,
			TBBS_CHECKBOX,
		};

		for (unsigned i = 0; i < std::size(styles); i++) {
			SetButtonStyle(i, styles[i] | TBBS_DISABLED);
		}

		// Keep the stock indexes intact while removing nonessential visible controls.
		if (s.bUseDarkTheme) {
			for (const UINT id : {ID_PLAY_STOP, ID_NAVIGATE_SKIPBACK, ID_NAVIGATE_SKIPFORWARD, ID_PLAY_FRAMESTEP, ID_FILE_OPENFILE, ID_NAVIGATE_AUDIO, ID_NAVIGATE_SUBTITLES}) {
				tb.HideButton(id, TRUE);
			}
		}
		m_nUseDarkTheme = (int)s.bUseDarkTheme;
	}

	if (HMODULE h = LoadLibraryW(L"uxtheme.dll")) {
		SetWindowThemeFunct pfSetWindowTheme = (SetWindowThemeFunct)GetProcAddress(h, "SetWindowTheme");

		if (pfSetWindowTheme) {
			if (s.bUseDarkTheme) {
				pfSetWindowTheme(m_hWnd, L" ", L" ");
			} else {
				pfSetWindowTheme(m_hWnd, L"Explorer", nullptr);
			}
		}

		FreeLibrary(h);
	}

	if (s.bUseDarkTheme) {
		COLORSCHEME cs = { sizeof(COLORSCHEME) };
		cs.clrBtnHighlight = 0x0046413c;
		cs.clrBtnShadow    = 0x0037322d;

		tb.SetColorScheme(&cs);
		tb.SetIndent(5);
	} else {
		COLORSCHEME cs = { sizeof(COLORSCHEME) };
		cs.clrBtnHighlight = GetSysColor(COLOR_BTNFACE);
		cs.clrBtnShadow    = GetSysColor(COLOR_BTNSHADOW);

		tb.SetColorScheme(&cs);
		tb.SetIndent(0);
	}

	HRESULT hr = E_FAIL;
	HBITMAP hBitmap = nullptr;
	UINT width, height;

	// load toolbar image
	if (s.bUseDarkTheme && m_svgToolbar.IsLoad()) {
		int w = 0;
		int h = m_pMainFrame->ScaleY(s.iToolbarSize);
		hBitmap = m_svgToolbar.Rasterize(w, h);
		if (hBitmap) {
			hr = S_OK;
			width = w;
			height = h;
		}
	}

	if (!hBitmap) {
		CComPtr<IWICBitmap> pBitmap;
		// don't use premultiplied alpha here
		hr = WicLoadImage(&pBitmap, false, (::GetProgramDir() + L"toolbar.png").GetString());
		if (SUCCEEDED(hr)) {
			hr = pBitmap->GetSize(&width, &height);
			if (width != height * 15 && width != height * 16) {
				hr = E_INVALIDARG;
			}
		}
		if (SUCCEEDED(hr)) {
			hr = WicCreateHBitmap(hBitmap, pBitmap);
		}
		pBitmap.Release();

		if (FAILED(hr) && s.bUseDarkTheme) {
			bool ok = m_svgToolbar.Load(IDF_SVG_TOOLBAR);
			if (ok) {
				int w = 0;
				int h = m_pMainFrame->ScaleY(s.iToolbarSize);
				hBitmap = m_svgToolbar.Rasterize(w, h);
				if (hBitmap) {
					hr = S_OK;
					width = w;
					height = h;
				}
			}
		}
	}

	if (SUCCEEDED(hr)) {
		CBitmap bmp;
		bmp.Attach(hBitmap);

		SetSizes({ (LONG)height + 7, s.bUseDarkTheme ? std::max((LONG)height + 6, (LONG)m_pMainFrame->ScaleY(30)) : (LONG)height + 6 }, SIZE{ (LONG)height, (LONG)height });
		VERIFY(m_imgListActive.Create(height, height, ILC_COLOR32 | ILC_MASK, 1, 0));
		VERIFY(m_imgListActive.Add(&bmp, nullptr) != -1);

		m_nButtonHeight = height;

		const UINT bitmapsize = width * height * 4;

		BYTE* bmpBuffer = (BYTE*)GlobalAlloc(GMEM_FIXED, bitmapsize);
		if (bmpBuffer) {
			DWORD dwValue = bmp.GetBitmapBits(bitmapsize, bmpBuffer);
			if (dwValue) {
				auto adjustBrightness = [](BYTE c, double p) {
					int cAdjusted;
					if (c == 0 && p > 1.0) {
						cAdjusted = std::lround((p - 1.0) * 255);
					} else {
						cAdjusted = std::lround(c * p);
					}

					return BYTE(std::min(cAdjusted, 255));
				};

				BYTE* bits = bmpBuffer;
				for (UINT y = 0; y < height; y++, bits += width*4) {
					RGBQUAD* p = reinterpret_cast<RGBQUAD*>(bits);
					for (UINT x = 0; x < width; x++) {
						HLS hls(p[x]);
						hls.S = 0.0; // Make the color gray

						RGBQUAD rgb = hls.toRGBQUAD();
						p[x].rgbRed = BYTE(adjustBrightness(rgb.rgbRed, 0.55) * p[x].rgbReserved / 255);
						p[x].rgbGreen = BYTE(adjustBrightness(rgb.rgbGreen, 0.55) * p[x].rgbReserved / 255);
						p[x].rgbBlue = BYTE(adjustBrightness(rgb.rgbBlue, 0.55) * p[x].rgbReserved / 255);
					}
				}

				CBitmap bmpDisabled;
				bmpDisabled.CreateBitmap(width, height, 1, 32, bmpBuffer);

				VERIFY(m_imgListDisabled.Create(height, height, ILC_COLOR32 | ILC_MASK, 1, 0));
				VERIFY(m_imgListDisabled.Add(&bmpDisabled, nullptr) != 1);
			}

			GlobalFree((HGLOBAL)bmpBuffer);
		}

		DeleteObject(hBitmap);
		hBitmap = nullptr;
	}

	// load GPU/DXVA indicator
	if (s.bUseDarkTheme) {
		if (m_hGPUIcon) {
			DestroyIcon(m_hGPUIcon);
			m_hGPUIcon = nullptr;
		}
		m_nGPUIconWidth = m_nGPUIconHeight = 0;

		if (m_imgListActive.GetImageCount() == 16) {
			m_hGPUIcon = m_imgListActive.ExtractIconW(15);
			m_nGPUIconWidth = height;
			m_nGPUIconHeight = height;
		}
		else {
			CSvgImage svgImage;
			if (svgImage.Load(IDF_SVG_GPU_INDICATOR)) {
				int w = 0;
				int h = height;
				hBitmap = svgImage.Rasterize(w, h);
				if (hBitmap) {
					CImageList imgListDXVAIcon;
					imgListDXVAIcon.Create(w, h, ILC_COLOR32 | ILC_MASK, 1, 0);
					ImageList_Add(imgListDXVAIcon.GetSafeHandle(), hBitmap, nullptr);

					m_hGPUIcon = imgListDXVAIcon.ExtractIconW(0);
					m_nGPUIconWidth = w;
					m_nGPUIconHeight = h;

					DeleteObject(hBitmap);
				}
			}
		}
	}

	if (!s.bUseDarkTheme && !m_imgListActive.GetSafeHandle()) {
		static COLORMAP cmActive[] = {
			0x00c0c0c0, 0x00ff00ff //background = transparency mask
		};

		static COLORMAP cmDisabled[] = {
			0x00000000, 0x00A0A0A0, //button_face -> black to gray
			0x00c0c0c0, 0x00ff00ff  //background = transparency mask
		};

		auto CreateImageList = [](CImageList& imageList, LPCOLORMAP colorMap, const int mapSize) {
			CBitmap bm;
			VERIFY(bm.LoadMappedBitmap(IDB_PLAYERTOOLBAR, CMB_MASKED, colorMap, mapSize));
			BITMAP bmInfo;
			VERIFY(bm.GetBitmap(&bmInfo));
			VERIFY(imageList.Create(bmInfo.bmHeight, bmInfo.bmHeight, bmInfo.bmBitsPixel | ILC_MASK, 1, 0));
			VERIFY(imageList.Add(&bm, RGB(255, 0, 255)) != -1);
		};

		CreateImageList(m_imgListActive, cmActive, std::size(cmActive));
		CreateImageList(m_imgListDisabled, cmDisabled, std::size(cmDisabled));
	}

	tb.SetImageList(&m_imgListActive);
	tb.SetDisabledImageList(&m_imgListDisabled);

	if (::IsWindow(m_volctrl.GetSafeHwnd())) {
		m_volctrl.Invalidate();
	}

	OAFilterState fs = m_pMainFrame->GetMediaState();

	TBBUTTONINFOW bi;
	bi.cbSize = sizeof(bi);
	bi.dwMask = TBIF_IMAGE;

	if (fs == State_Running) {
		bi.iImage = 1;
	} else {
		bi.iImage = 0;
	}

	tb.SetButtonInfo(ID_PLAY_PLAY, &bi);
}

BOOL CPlayerToolBar::Create(CWnd* pParentWnd)
{
	VERIFY(__super::CreateEx(pParentWnd,
		   TBSTYLE_FLAT | TBSTYLE_TRANSPARENT | TBSTYLE_AUTOSIZE | TBSTYLE_CUSTOMERASE,
		   WS_CHILD | WS_VISIBLE | CBRS_ALIGN_BOTTOM | CBRS_TOOLTIPS));

	m_volctrl.Create(this);
	m_volctrl.SetRange(0, AfxGetAppSettings().CompactVolumeLimit());

	m_nUseDarkTheme = 2; // needed for the first call SwitchTheme()
	m_bMute = false;

	SwitchTheme();
	SetColor();

	return TRUE;
}

BOOL CPlayerToolBar::PreCreateWindow(CREATESTRUCT& cs)
{
	VERIFY(__super::PreCreateWindow(cs));

	m_dwStyle &= ~CBRS_BORDER_TOP;
	m_dwStyle &= ~CBRS_BORDER_BOTTOM;

	return TRUE;
}

void CPlayerToolBar::SetMute(bool fMute)
{
	TBBUTTONINFOW bi;
	bi.cbSize = sizeof(bi);
	bi.dwMask = TBIF_IMAGE;
	bi.iImage = fMute ? 13 : 12;

	GetToolBarCtrl().SetButtonInfo(ID_VOLUME_MUTE, &bi);

	AfxGetAppSettings().fMute = fMute;
	if (m_pMainFrame && m_pMainFrame->GetSafeHwnd()) m_pMainFrame->SyncPreferencesVolume();
}

bool CPlayerToolBar::IsMuted()
{
	TBBUTTONINFOW bi;
	bi.cbSize = sizeof(bi);
	bi.dwMask = TBIF_IMAGE;

	GetToolBarCtrl().GetButtonInfo(ID_VOLUME_MUTE, &bi);

	return (bi.iImage == 13);
}

int CPlayerToolBar::GetVolume()
{
	int volume = m_volctrl.GetPos(), type = 0;

	if (volume < 1 && !m_bMute) {
		if (!IsMuted()) {
			type++;
		}
		m_bMute = true;
	} else if (IsMuted() && volume > 0 && m_bMute) {
		type++;
		m_bMute = false;
	}

	/*
	if (type) {
		OnVolumeMute(0);
		SendMessageW(WM_COMMAND, ID_VOLUME_MUTE);
	}
	*/

	if (IsMuted() || volume < 1) {
		volume = -10000;
	} else {
		volume = std::min((int)(4000 * log10(volume / 100.0f)), 0);
	}

	return volume;
}

int CPlayerToolBar::GetMinWidth()
{
	return m_nButtonHeight * 12 + 470 + m_nWidthIncrease;
}

void CPlayerToolBar::SetVolume(int volume)
{
	m_volctrl.SetPosInternal(volume);
}

void CPlayerToolBar::ScaleToolbar()
{
	if (AfxGetAppSettings().bUseDarkTheme) {
		m_volctrl.m_nUseDarkTheme = 1;

		m_nUseDarkTheme = 2;
		SwitchTheme();

		OnInitialUpdate();
	}
}

void CPlayerToolBar::SetColor()
{
	const auto& s = AfxGetAppSettings();
	if (s.bUseDarkTheme) {
		int R, G, B;

		if (m_pMainFrame->m_BackGroundGradient.Size()) {
			ThemeRGB(s.nThemeRed, s.nThemeGreen, s.nThemeBlue, m_crBackground.R, m_crBackground.G, m_crBackground.B);
		} else {
			ThemeRGB(50, 55, 60, R, G, B);
			tvBackground[0] = { 0, 0, COLOR16(R * 256), COLOR16(G * 256), COLOR16(B * 256), 255 * 256 };
			ThemeRGB(20, 25, 30, R, G, B);
			tvBackground[1] = { 0, 0, COLOR16(R * 256), COLOR16(G * 256), COLOR16(B * 256), 255 * 256 };
		}

		m_penFrHot.DeleteObject();
		m_penFrHot.CreatePen(PS_SOLID, 0, 0x00E9E9E9);
	}
}

BEGIN_MESSAGE_MAP(CPlayerToolBar, CToolBar)
	ON_NOTIFY_REFLECT(NM_CUSTOMDRAW, OnCustomDraw)
	ON_WM_SIZE()
	ON_MESSAGE_VOID(WM_INITIALUPDATE, OnInitialUpdate)
	ON_COMMAND_EX(ID_VOLUME_MUTE, OnVolumeMute)
	ON_UPDATE_COMMAND_UI(ID_VOLUME_MUTE, OnUpdateVolumeMute)

	ON_COMMAND_EX(ID_PLAY_PAUSE, OnPause)
	ON_COMMAND_EX(ID_PLAY_PLAY, OnPlay)
	ON_COMMAND_EX(ID_PLAY_STOP, OnStop)
	ON_COMMAND_EX(ID_FILE_CLOSEMEDIA, OnStop)

	ON_COMMAND_EX(ID_VOLUME_UP, OnVolumeUp)
	ON_COMMAND_EX(ID_VOLUME_DOWN, OnVolumeDown)

	ON_WM_NCPAINT()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_CAPTURECHANGED()
	ON_WM_RBUTTONDOWN()
	ON_NOTIFY_EX_RANGE(TTN_NEEDTEXTW, 0, 0xFFFF, OnToolTipNotify)
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_TIMER()
	ON_WM_SHOWWINDOW()

	ON_UPDATE_COMMAND_UI(ID_NAVIGATE_AUDIO, OnUpdateAudio)
	ON_UPDATE_COMMAND_UI(ID_NAVIGATE_SUBTITLES, OnUpdateSubtitle)
END_MESSAGE_MAP()

// CPlayerToolBar message handlers

void CPlayerToolBar::OnUpdateAudio(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_bAudioEnable);
}

void CPlayerToolBar::OnUpdateSubtitle(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_bSubtitleEnable);
}

void CPlayerToolBar::OnCustomDraw(NMHDR *pNMHDR, LRESULT *pResult)
{
	LPNMTBCUSTOMDRAW pTBCD = reinterpret_cast<LPNMTBCUSTOMDRAW>(pNMHDR);
	LRESULT lr = CDRF_DODEFAULT;

	const auto& s = AfxGetAppSettings();
	const auto bGPUIconShow = (m_pMainFrame->GetMediaState() != -1) && DXVAState::GetState() && m_hGPUIcon;
	if (!bGPUIconShow) {
		m_bGPUIconShow = false;
	}

	static const int sep[] = {2, 7, 10, 11};

	if (s.bUseDarkTheme) {
		GRADIENT_RECT gr = { 0, 1 };

		switch(pTBCD->nmcd.dwDrawStage)
		{
		case CDDS_PREERASE:
			m_volctrl.Invalidate();
			lr = CDRF_SKIPDEFAULT;
			break;
		case CDDS_PREPAINT: {
				CDC dc;
				dc.Attach(pTBCD->nmcd.hdc);

				CRect r;
				GetClientRect(&r);

				dc.FillSolidRect(r, RGB(32, 32, 32));

				dc.Detach();
			}
			lr |= CDRF_NOTIFYITEMDRAW;
			break;
		case CDDS_ITEMPREPAINT:
			lr |= TBCDRF_NOETCHEDEFFECT;
			lr |= TBCDRF_NOBACKGROUND;
			lr |= TBCDRF_NOEDGES;
			lr |= TBCDRF_NOOFFSET;

			lr |= CDRF_NOTIFYPOSTPAINT;
			lr |= CDRF_NOTIFYITEMDRAW;
			break;
		case CDDS_ITEMPOSTPAINT:
			CDC dc;
			dc.Attach(pTBCD->nmcd.hdc);

			CRect r(pTBCD->nmcd.rc);

			if (CDIS_HOT == pTBCD->nmcd.uItemState || CDIS_CHECKED + CDIS_HOT == pTBCD->nmcd.uItemState) {
				const int gWidth  = 8;
				const int gHeight = 8;

				CDC memdc;
				memdc.CreateCompatibleDC(&dc);

				CBitmap *bmOld, bmGlassLike;
				bmGlassLike.CreateCompatibleBitmap(&dc, gWidth, gHeight);
				bmOld = memdc.SelectObject(&bmGlassLike);

				TRIVERTEX tv[2] = {
					{0, 0, 255 * 256, 255 * 256, 255 * 256, 255 * 256},
					{gWidth, gHeight, 0, 0, 0, 0},
				};
				memdc.GradientFill(tv, 2, &gr, 1, GRADIENT_FILL_RECT_V);

				BLENDFUNCTION bf;
				bf.AlphaFormat         = AC_SRC_ALPHA;
				bf.BlendFlags          = 0;
				bf.BlendOp             = AC_SRC_OVER;
				bf.SourceConstantAlpha = 90;

				CBrush* brushSaved = (CBrush*)dc.SelectStockObject(NULL_BRUSH);
				CPen* penSaved = dc.SelectObject(&m_penFrHot);

				dc.RoundRect(r.left + 1, r.top + 1, r.right - 2, r.bottom - 1, 6, 4);
				AlphaBlend(dc.m_hDC, r.left + 2, r.top + 2, r.Width() - 4, 0.7 * r.Height() - 2, memdc, 0, 0, gWidth, gHeight, bf);

				dc.SelectObject(&penSaved);
				dc.SelectObject(&brushSaved);

				DeleteObject(memdc.SelectObject(bmOld));
				memdc.DeleteDC();
			}

			for (size_t j = 0; j < std::size(sep); j++) {
				GetItemRect(sep[j], &r);

				dc.FillSolidRect(r, RGB(32, 32, 32));
			}

			if (bGPUIconShow && !s.bUseDarkTheme) {
				CRect rSub;
				GetItemRect(10, &rSub);

				CRect rVolume;
				GetItemRect(12, &rVolume);

				m_bGPUIconShow = false;
				m_GPUIconRect.SetRectEmpty();

				if (rSub.right < rVolume.left - m_nGPUIconWidth) {
					m_bGPUIconShow = true;

					const int xLeft = rVolume.left - 8 - m_nGPUIconWidth;
					const int yTop  = r.CenterPoint().y - (m_nGPUIconHeight / 2);
					m_GPUIconRect.SetRect(xLeft, yTop, xLeft + m_nGPUIconWidth, yTop + m_nGPUIconHeight);

					DrawIconEx(dc.m_hDC, xLeft, yTop, m_hGPUIcon, 0, 0, 0, nullptr, DI_NORMAL);
				}
			}

			// Paint custom controls after the native item/separator background.
			CRect area;
			GetItemRect(11, &area);
			const COLORREF normal = RGB(210, 210, 210);
			const COLORREF active = RGB(170, 131, 230);
			const COLORREF inactive = normal;
			// Replace the stock boxed play/pause bitmap with a clean monochrome glyph.
			CRect play;
			GetItemRect(0, &play);
			dc.FillSolidRect(play, RGB(32, 32, 32));
			const int px = play.CenterPoint().x, py = play.CenterPoint().y;
			if (m_pMainFrame->GetMediaState() == State_Running) {
				const int half = std::max(6, m_pMainFrame->ScaleY(8));
				const int bar = std::max(2, m_pMainFrame->ScaleY(3));
				dc.FillSolidRect(px - half + 2, py - half, bar, 2 * half, normal);
				dc.FillSolidRect(px + half - bar - 2, py - half, bar, 2 * half, normal);
			} else {
				const int half = std::max(6, m_pMainFrame->ScaleY(8));
				POINT triangle[] = {{px - half + 2, py - half}, {px - half + 2, py + half}, {px + half, py}};
				CBrush brush(normal);
				CBrush* oldBrush = dc.SelectObject(&brush);
				CPen pen(PS_SOLID, 1, normal);
				CPen* oldPen = dc.SelectObject(&pen);
				dc.Polygon(triangle, 3);
				dc.SelectObject(oldPen);
				dc.SelectObject(oldBrush);
			}
			REFERENCE_TIME aPos = 0, bPos = 0;
			bool a = false, b = false;
			m_pMainFrame->CheckABRepeat(aPos, bPos, a, b);
			const int repeat = CompactRepeatMode();
			for (int index = 0; index < (m_pMainFrame->CompactControlsInCaption() ? 1 : 5); ++index) {
				CRect cell = CompactControlRect(area, index);
				if (cell.right > area.right) break;
				const int x = cell.CenterPoint().x, y = cell.CenterPoint().y;
				const int h = std::max(4, static_cast<int>(cell.Height() * 8 / 30));
				const COLORREF color = index == 0 ? (s.bShufflePlaylistItems ? active : inactive) :
					index == 1 ? (repeat ? active : inactive) :
					index == 2 ? (a ? active : normal) : index == 3 ? (b ? active : normal) :
					(std::abs(m_pMainFrame->CompactPlaybackRate() - 1.0) > 0.000001 ? active : normal);
				CPen pen(PS_SOLID, 2, color);
				CPen* old = dc.SelectObject(&pen);
				auto line = [&](int x1, int y1, int x2, int y2) {
					dc.MoveTo(x1, y1); dc.LineTo(x2, y2);
				};
				if (index == 0) {
					line(x-h,y-h,x-h/2,y-h); line(x-h/2,y-h,x+h/2,y+h);
					line(x+h/2,y+h,x+h,y+h); line(x+h-3,y+h-3,x+h,y+h); line(x+h-3,y+h+3,x+h,y+h);
					line(x-h,y+h,x-h/2,y+h); line(x-h/2,y+h,x+h/2,y-h);
					line(x+h/2,y-h,x+h,y-h); line(x+h-3,y-h-3,x+h,y-h); line(x+h-3,y-h+3,x+h,y-h);
				} else if (index == 1) {
					line(x-h,y,x-h,y-h); line(x-h,y-h,x+h,y-h); line(x+h,y-h,x+h,y-1);
					line(x+h-3,y-4,x+h,y-1); line(x+h+3,y-4,x+h,y-1);
					line(x+h,y,x+h,y+h); line(x+h,y+h,x-h,y+h); line(x-h,y+h,x-h,y+1);
					line(x-h-3,y+4,x-h,y+1); line(x-h+3,y+4,x-h,y+1);
					if (repeat == 2) {
						dc.SetBkMode(TRANSPARENT); dc.SetTextColor(color);
						dc.DrawTextW(L"1", &cell, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
					}
				} else {
					CString label;
					if (index == 2) label = L"A";
					else if (index == 3) label = L"B";
					else label = Rate2String(m_pMainFrame->CompactPlaybackRate()) + L"x";
					dc.SetBkMode(TRANSPARENT); dc.SetTextColor(color);
					dc.DrawTextW(label, &cell, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
				}
				dc.SelectObject(old);
			}
			const CRect timeline = CompactTimelineRect(area, m_pMainFrame->CompactControlsInCaption());
			if (timeline.Width() >= 24) {
				const REFERENCE_TIME duration = m_pMainFrame->GetDur();
				const REFERENCE_TIME position = std::clamp<REFERENCE_TIME>(m_pMainFrame->GetPos(), 0, std::max<REFERENCE_TIME>(0, duration));
				CRect elapsed(timeline.left - 64, area.top, timeline.left - 4, area.bottom);
				CRect remaining(timeline.right + 4, area.top, timeline.right + 66, area.bottom);
				CRect slash(timeline.right + 66, area.top, timeline.right + 78, area.bottom);
				CRect total(timeline.right + 80, area.top, area.right, area.bottom);
				dc.SetBkMode(TRANSPARENT);
				dc.SetTextColor(normal);
				dc.DrawTextW(CompactTime(position), &elapsed, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
				CString remainingText = L"-";
				remainingText += CompactTime(duration - position);
				dc.DrawTextW(remainingText, &remaining, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
				dc.DrawTextW(L"/", &slash, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
				dc.DrawTextW(CompactTime(duration), &total, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
				const int trackHalf = std::max(2, m_pMainFrame->ScaleY(3));
				CRect track(timeline.left, timeline.CenterPoint().y - trackHalf, timeline.right, timeline.CenterPoint().y + trackHalf);
				dc.FillSolidRect(track, RGB(68, 68, 68));
				if (duration > 0) {
					REFERENCE_TIME a = 0, b = 0;
					const auto xAt = [&](REFERENCE_TIME pos) {
						return track.left + static_cast<int>(static_cast<double>(pos) / duration * track.Width());
					};
					if (m_pMainFrame->CompactActiveABRange(a, b) && b <= duration) {
						dc.FillSolidRect(track.left, track.top, xAt(a) - track.left, track.Height(), RGB(119, 119, 124));
						dc.FillSolidRect(xAt(a), track.top, xAt(b) - xAt(a), track.Height(), RGB(73, 55, 95));
						const auto progress = xAt(std::clamp(position, a, b));
						if (progress > xAt(a)) dc.FillSolidRect(xAt(a), track.top, progress - xAt(a), track.Height(), RGB(148, 97, 217));
					} else {
						const int played = xAt(position) - track.left;
						if (played > 0) dc.FillSolidRect(track.left, track.top, played, track.Height(), RGB(148, 97, 217));
					}
					REFERENCE_TIME pa=0,pb=0;
					if(m_pMainFrame->CompactPreviewABRange(pa,pb) && pb<=duration) {
						const COLORREF teal=RGB(96,185,191);
						const int x1=xAt(pa),x2=xAt(pb);
						dc.FillSolidRect(x1,track.bottom-2,std::max(1,static_cast<int>(x2-x1)),2,teal);
						const int half=std::max(trackHalf+1,m_pMainFrame->ScaleY(5));
						for(auto t:{pa,pb}) {
							const int x=std::clamp(static_cast<int>(xAt(t)),static_cast<int>(timeline.left),static_cast<int>(timeline.right)-1);
							dc.FillSolidRect(x,timeline.CenterPoint().y-half,1,half*2,teal);
						}
					}
					bool hasA = false, hasB = false;
					if (m_pMainFrame->CheckABRepeat(a, b, hasA, hasB) && timeline.Width() > 0) {
						const int width = std::min(static_cast<int>(timeline.Width()), std::max(1, m_pMainFrame->ScaleY(2)));
						const int half = std::max(trackHalf + 1, m_pMainFrame->ScaleY(5));
						for (const auto pos : {hasA ? a : REFERENCE_TIME(-1), hasB ? b : REFERENCE_TIME(-1)}) {
							if (pos < 0 || pos > duration) continue;
							const int x = timeline.left + static_cast<int>(static_cast<double>(pos) / duration * (timeline.Width() - 1));
							const int left = std::clamp(x - width / 2, static_cast<int>(timeline.left), static_cast<int>(timeline.right) - width);
							dc.FillSolidRect(left, timeline.CenterPoint().y - half, width, half * 2, RGB(255, 255, 255));
						}
					}
				}
			}
			dc.Detach();

			lr |= CDRF_SKIPDEFAULT;
			break;
		}
	} else {
		switch(pTBCD->nmcd.dwDrawStage)
		{
		case CDDS_PREERASE:
			m_volctrl.Invalidate();
			lr = CDRF_SKIPDEFAULT;
			break;
		case CDDS_PREPAINT: {
				CDC dc;
				dc.Attach(pTBCD->nmcd.hdc);
				CRect r;
				GetClientRect(&r);
				dc.FillSolidRect(r, GetSysColor(COLOR_BTNFACE));
				dc.Detach();
			}
			lr |= CDRF_NOTIFYITEMDRAW;
			break;
		case CDDS_ITEMPREPAINT:
			lr |= CDRF_NOTIFYPOSTPAINT;
			lr |= CDRF_NOTIFYITEMDRAW;
			break;
		case CDDS_ITEMPOSTPAINT:
			CDC dc;
			dc.Attach(pTBCD->nmcd.hdc);
			CRect r;

			for (size_t j = 0; j < std::size(sep); j++) {
				GetItemRect(sep[j], &r);
				dc.FillSolidRect(r, GetSysColor(COLOR_BTNFACE));
			}

			dc.Detach();

			lr |= CDRF_SKIPDEFAULT;
			break;
		}
	}

	*pResult = lr;
}

void CPlayerToolBar::OnSize(UINT nType, int cx, int cy)
{
	__super::OnSize(nType, cx, cy);

	OnInitialUpdate();
}

void CPlayerToolBar::OnInitialUpdate()
{
	if (!::IsWindow(m_volctrl.m_hWnd)) {
		return;
	}

	m_nWidthIncrease = 0;

	CRect r, br, vr2;

	GetClientRect(&r);
	br = GetBorders();

	const int offset_right = 6;
	int offset = 60;
	if (AfxGetAppSettings().bUseDarkTheme) {
		offset = 150;
		if (r.Height() > 30) {
			offset = (150 + offset_right) * r.Height() / 30 - offset_right;
			m_nWidthIncrease = offset - 150;
		}
		vr2.SetRect(r.right - offset - 4, r.top, r.right - 4, r.bottom);
	} else {
		vr2.SetRect(r.right + br.right - offset, r.bottom - 25, r.right + br.right + offset_right, r.bottom);
	}

	if (m_nUseDarkTheme != (int)AfxGetAppSettings().bUseDarkTheme) {
		SwitchTheme();
	}

	m_volctrl.MoveWindow(vr2);

	SetButtonInfo(7, GetItemID(7), TBBS_SEPARATOR | TBBS_DISABLED, AfxGetAppSettings().bUseDarkTheme ? 1 : 48);
	CRect r10, r12;
	GetItemRect(10, &r10);
	GetItemRect(12, &r12);
	SetButtonInfo(11, GetItemID(11), TBBS_SEPARATOR | TBBS_DISABLED, std::max(0L, vr2.left - r10.right - r12.Width()));
}

BOOL CPlayerToolBar::OnVolumeMute(UINT nID)
{
	SetMute(!IsMuted());

	if (::IsWindow(m_volctrl.GetSafeHwnd())) {
		m_volctrl.Invalidate();
	}

	return FALSE;
}

void CPlayerToolBar::OnUpdateVolumeMute(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(true);
	pCmdUI->SetCheck(IsMuted());
}

BOOL CPlayerToolBar::OnVolumeUp(UINT nID)
{
	m_volctrl.IncreaseVolume();

	return FALSE;
}

BOOL CPlayerToolBar::OnVolumeDown(UINT nID)
{
	m_volctrl.DecreaseVolume();

	return FALSE;
}

void CPlayerToolBar::OnNcPaint()
{
	CRect	wr, cr;
	CDC*	pDC = CDC::FromHandle(::GetWindowDC(m_hWnd));

	GetClientRect(&cr);
	ClientToScreen(&cr);
	GetWindowRect(&wr);

	cr.OffsetRect(-wr.left, -wr.top);
	wr.OffsetRect(-wr.left, -wr.top);

	pDC->ExcludeClipRect(&cr);

	if (!AfxGetAppSettings().bUseDarkTheme) {
		pDC->FillSolidRect(wr, GetSysColor(COLOR_BTNFACE));
	}

	::ReleaseDC(m_hWnd, pDC->m_hDC);
}

void CPlayerToolBar::StopCompactPreview()
{
	if (m_previewTimer) {
		KillTimer(m_previewTimer);
		m_previewTimer = 0;
		m_pMainFrame->PreviewWindowHide();
	}
	m_previewPosition = -1;
}

void CPlayerToolBar::UpdateCompactPreview()
{
	CPoint pt;
	GetCursorPos(&pt);
	ScreenToClient(&pt);
	CRect area;
	GetItemRect(11, &area);
	const CRect timeline = CompactTimelineRect(area, m_pMainFrame->CompactControlsInCaption());
	const REFERENCE_TIME duration = m_pMainFrame->GetDur();
	if (!IsWindowVisible() || !AfxGetAppSettings().bUseDarkTheme || !m_pMainFrame->CanPreviewUse()
		|| m_compactSeeking || GetCapture() || duration <= 0 || timeline.Width() < 24
		|| !timeline.PtInRect(pt)) {
		StopCompactPreview();
		return;
	}
	const double fraction = std::clamp(static_cast<double>(pt.x - timeline.left) / timeline.Width(), 0.0, 1.0);
	const REFERENCE_TIME sampled = m_pMainFrame->PreviewSamplePosition(static_cast<REFERENCE_TIME>(fraction * duration));
	auto& preview = m_pMainFrame->m_wndPreView;
	const bool visible = !!preview.IsWindowVisible();
	if (!visible) preview.SetWindowSize();
	CRect bounds;
	preview.GetWindowRect(&bounds);
	CPoint anchor(pt.x, timeline.top);
	ClientToScreen(&anchor);
	MONITORINFO monitor = {sizeof(monitor)};
	if (!::GetMonitorInfoW(::MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST), &monitor)) return;
	const LONG left = std::min(monitor.rcWork.right - bounds.Width(), std::max(monitor.rcWork.left, anchor.x - bounds.Width() / 2));
	const LONG top = std::max(monitor.rcWork.top, anchor.y - bounds.Height() - m_pMainFrame->ScaleY(6));
	if (bounds.left != left || bounds.top != top) preview.SetWindowPos(nullptr, left, top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	if (visible && m_previewPosition == sampled) return;
	CStringW timestamp;
	if (m_pMainFrame->GetTimeFormat() == TIME_FORMAT_MEDIA_TIME) {
		const LONGLONG ms = sampled / 10000;
		timestamp.Format(L"%02lld:%02lld:%02lld.%03lld", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, ms % 1000);
	} else {
		timestamp.Format(L"%lld", sampled);
	}
	preview.SetWindowTextW(timestamp);
	if (SUCCEEDED(m_pMainFrame->PreviewWindowShow(sampled))) m_previewPosition = sampled;
}

void CPlayerToolBar::OnTimer(UINT_PTR nIDEvent)
{
	if (m_previewTimer && nIDEvent == m_previewTimer) {
		UpdateCompactPreview();
		return;
	}
	__super::OnTimer(nIDEvent);
}

void CPlayerToolBar::OnMouseLeave()
{
	StopCompactPreview();
	__super::OnMouseLeave();
}

void CPlayerToolBar::OnShowWindow(BOOL bShow, UINT nStatus)
{
	if (!bShow) StopCompactPreview();
	__super::OnShowWindow(bShow, nStatus);
}

void CPlayerToolBar::OnMouseMove(UINT nFlags, CPoint point)
{
	if (AfxGetAppSettings().bUseDarkTheme) {
		CRect area;
		GetItemRect(11, &area);
		const CRect timeline = CompactTimelineRect(area, m_pMainFrame->CompactControlsInCaption());
		if (m_compactSeeking && GetCapture() == this && timeline.Width() >= 24) {
			const double fraction = std::clamp(static_cast<double>(point.x - timeline.left) / timeline.Width(), 0.0, 1.0);
			if (m_pMainFrame->GetDur() > 0) m_pMainFrame->SeekTo(static_cast<REFERENCE_TIME>(fraction * m_pMainFrame->GetDur()), false);
			Invalidate(FALSE);
			return;
		}
		if (timeline.Width() >= 24 && timeline.PtInRect(point)) {
			::SetCursor(AfxGetApp()->LoadStandardCursor(IDC_HAND));
			if (!m_previewTimer && !GetCapture() && m_pMainFrame->CanPreviewUse() && m_pMainFrame->GetDur() > 0) {
				TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, m_hWnd, 0};
				::TrackMouseEvent(&tme);
				m_previewTimer = SetTimer(0x4AB5, 150, nullptr);
			}
			return;
		}
		StopCompactPreview();
		for (int index = 0; index < (m_pMainFrame->CompactControlsInCaption() ? 1 : 5); ++index) {
			const CRect cell = CompactControlRect(area, index);
			if (cell.right <= area.right && cell.PtInRect(point)) {
				::SetCursor(AfxGetApp()->LoadStandardCursor(IDC_HAND));
				return;
			}
		}
	}
	int i = getHitButtonIdx(point);

	if (i == -1 || (GetButtonStyle(i) & (TBBS_SEPARATOR | TBBS_DISABLED))) {
	} else {
		if (i > 10 || i < 2 || i == 6 || (i < 10 && (m_pMainFrame->IsSomethingLoaded() || m_pMainFrame->IsD3DFullScreenMode()))) {
			::SetCursor(AfxGetApp()->LoadStandardCursor(IDC_HAND));
		}
	}

	__super::OnMouseMove(nFlags, point);
}

BOOL CPlayerToolBar::OnPlay(UINT nID)
{
	OAFilterState fs	= m_pMainFrame->GetMediaState();
	CToolBarCtrl& tb	= GetToolBarCtrl();

	TBBUTTONINFOW bi;
	bi.cbSize = sizeof(bi);
	bi.dwMask = TBIF_IMAGE;

	tb.GetButtonInfo(ID_PLAY_PLAY, &bi);

	if (!bi.iImage) {
		bi.iImage = 1;
	} else {
		bi.iImage = (fs == State_Paused || fs == State_Stopped) ? 1 : 0;
	}

	tb.SetButtonInfo(ID_PLAY_PLAY, &bi);

	return FALSE;
}

BOOL CPlayerToolBar::OnStop(UINT nID)
{
	StopCompactPreview();
	TBBUTTONINFOW bi;
	bi.cbSize = sizeof(bi);
	bi.dwMask = TBIF_IMAGE;
	bi.iImage = 0;

	GetToolBarCtrl().SetButtonInfo(ID_PLAY_PLAY, &bi);

	return FALSE;
}

BOOL CPlayerToolBar::OnPause(UINT nID)
{
	OAFilterState fs = m_pMainFrame->GetMediaState();

	TBBUTTONINFOW bi;
	bi.cbSize = sizeof(bi);
	bi.dwMask = TBIF_IMAGE;
	bi.iImage = (fs == State_Paused) ? 1 : 0;

	GetToolBarCtrl().SetButtonInfo(ID_PLAY_PLAY, &bi);

	return FALSE;
}

void CPlayerToolBar::OnLButtonDown(UINT nFlags, CPoint point)
{
	StopCompactPreview();
	if (AfxGetAppSettings().bUseDarkTheme) {
		CRect area;
		GetItemRect(11, &area);
		const CRect timeline = CompactTimelineRect(area, m_pMainFrame->CompactControlsInCaption());
		if (timeline.Width() >= 24 && timeline.PtInRect(point) && m_pMainFrame->GetDur() > 0) {
			m_compactSeeking = true;
			SetCapture();
			const double fraction = std::clamp(static_cast<double>(point.x - timeline.left) / timeline.Width(), 0.0, 1.0);
			m_pMainFrame->SeekTo(static_cast<REFERENCE_TIME>(fraction * m_pMainFrame->GetDur()));
			Invalidate(FALSE);
			return;
		}
		for (int index = 0; index < (m_pMainFrame->CompactControlsInCaption() ? 1 : 5); ++index) {
			const CRect cell = CompactControlRect(area, index);
			if (cell.right > area.right || !cell.PtInRect(point)) continue;
			switch (index) {
			case 0: AfxGetAppSettings().bShufflePlaylistItems = !AfxGetAppSettings().bShufflePlaylistItems; break;
			case 1: m_pMainFrame->SendMessageW(WM_COMMAND, ID_REPEAT_FOREVER); break;
			case 2: m_pMainFrame->SendMessageW(WM_COMMAND, ID_PLAY_REPEAT_AB_MARK_A); break;
			case 3: m_pMainFrame->SendMessageW(WM_COMMAND, ID_PLAY_REPEAT_AB_MARK_B); break;
			case 4: m_pMainFrame->SendMessageW(WM_COMMAND, ID_PLAY_RESETRATE); break;
			}
			Invalidate(FALSE);
			return;
		}
	}
	OAFilterState fs = m_pMainFrame->GetMediaState();
	int i = getHitButtonIdx(point);

	if (i == 0 && fs != -1) {
		m_pMainFrame->PostMessageW(WM_COMMAND, ID_PLAY_PLAYPAUSE);
	} else if (i == -1 || (GetButtonStyle(i) & (TBBS_SEPARATOR | TBBS_DISABLED))) {
		if (!m_pMainFrame->m_bFullScreen && !m_pMainFrame->IsZoomed()) {
			MapWindowPoints(m_pMainFrame, &point, 1);
			m_pMainFrame->PostMessageW(WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(point.x, point.y));
		}
	} else {
		if (i > 10 || (i < 10 && (m_pMainFrame->IsSomethingLoaded() || m_pMainFrame->IsD3DFullScreenMode()))) {
			::SetCursor(AfxGetApp()->LoadStandardCursor(IDC_HAND));
		}

		__super::OnLButtonDown(nFlags, point);
	}
}

void CPlayerToolBar::OnLButtonUp(UINT nFlags, CPoint point)
{
	if (m_compactSeeking) {
		m_compactSeeking = false;
		if (GetCapture() == this) ReleaseCapture();
		Invalidate(FALSE);
		return;
	}
	__super::OnLButtonUp(nFlags, point);
}

void CPlayerToolBar::OnCaptureChanged(CWnd* pWnd)
{
	m_compactSeeking = false;
	__super::OnCaptureChanged(pWnd);
}

int CPlayerToolBar::getHitButtonIdx(CPoint point)
{
	int hit = -1;
	CRect r;

	for (int i = 0, j = GetToolBarCtrl().GetButtonCount(); i < j; i++) {
		if (GetToolBarCtrl().IsButtonHidden(GetItemID(i))) continue;
		GetItemRect(i, r);

		if (r.PtInRect(point)) {
			hit = i;
			break;
		}
	}

	return hit;
}

BOOL CPlayerToolBar::OnToolTipNotify(UINT id, NMHDR* pNMHDR, LRESULT* pResult)
{
	TOOLTIPTEXTW* pTTT = (TOOLTIPTEXTW*)pNMHDR;
	static CString s_strTipText;

	switch (pNMHDR->idFrom) {
	case ID_PLAY_PLAY:
		s_strTipText = (m_pMainFrame->GetMediaState() == State_Running) ? ResStr(IDS_AG_PAUSE) : ResStr(IDS_AG_PLAY);
		break;
	case ID_PLAY_STOP:
		s_strTipText = ResStr(IDS_AG_STOP) + L" | " + ResStr(IDS_AG_CLOSE);
		break;
	case ID_PLAY_FRAMESTEP:
		s_strTipText = ResStr(IDS_AG_STEP) + L" | " + ResStr(IDS_AG_JUMP_TO);
		break;
	case ID_VOLUME_MUTE:
		{
			TBBUTTONINFOW bi = { sizeof(bi), TBIF_IMAGE };
			GetToolBarCtrl().GetButtonInfo(ID_VOLUME_MUTE, &bi);

			if (bi.iImage == 12) {
				s_strTipText = ResStr(ID_VOLUME_MUTE);
			}
			else if (bi.iImage == 13) {
				s_strTipText = ResStr(ID_VOLUME_MUTE_OFF);
			}
			else if (bi.iImage == 14) {
				s_strTipText = ResStr(ID_VOLUME_MUTE_DISABLED);
			}

			int i = s_strTipText.Find('\n'); // TODO: remove it
			if (i > 0) {
				s_strTipText = s_strTipText.Left(i);
			}
		}
		break;
	case ID_FILE_OPENFILE:
		s_strTipText = ResStr(IDS_AG_OPEN_FILE) + L" | " + ResStr(IDS_RECENT_FILES);
		break;
	case ID_NAVIGATE_SKIPBACK:
		s_strTipText = ResStr(IDS_AG_PREVIOUS) + L" | " + ResStr(IDS_AG_PREVIOUS_FILE);
		break;
	case ID_NAVIGATE_SKIPFORWARD:
		s_strTipText = ResStr(IDS_AG_NEXT) + L" | " + ResStr(IDS_AG_NEXT_FILE);
		break;
	case ID_NAVIGATE_SUBTITLES:
		s_strTipText = ResStr(IDS_AG_SUBTITLELANG) + L" | " + ResStr(IDS_AG_OPTIONS);
		break;
	case ID_NAVIGATE_AUDIO:
		s_strTipText = ResStr(IDS_AG_AUDIOLANG) + L" | " + ResStr(IDS_AG_OPTIONS);
		break;
	case ID_GPU:
		s_strTipText = DXVAState::GetDescription();
		break;
	default:
		return FALSE;
	}

	pTTT->lpszText = s_strTipText.GetBuffer();
	*pResult = 0;

	return TRUE;
}

void CPlayerToolBar::OnRButtonDown(UINT nFlags, CPoint point)
{
	if (AfxGetAppSettings().bUseDarkTheme) {
		CRect area;
		GetItemRect(11, &area);
		if (!m_pMainFrame->CompactControlsInCaption() &&
			(CompactControlRect(area, 2).PtInRect(point) || CompactControlRect(area, 3).PtInRect(point))) {
			m_pMainFrame->SendMessageW(WM_COMMAND, ID_PLAY_REPEAT_AB);
			Invalidate(FALSE);
			return;
		}
	}
	int Idx = getHitButtonIdx(point);

	if (Idx == 1) {
		m_pMainFrame->PostMessageW(WM_COMMAND, ID_FILE_CLOSEPLAYLIST);
	} else if (Idx == 3) {
		m_pMainFrame->PostMessageW(WM_COMMAND, ID_NAVIGATE_SKIPBACKFILE);
	} else if (Idx == 4) {
		m_pMainFrame->PostMessageW(WM_COMMAND, ID_NAVIGATE_SKIPFORWARDFILE);
	} else if (Idx == 5) {
		m_pMainFrame->OnMenuNavJumpTo();
	} else if (Idx == 6) {
		m_pMainFrame->OnMenuRecentFiles();
	} else if (Idx == 8) {
		m_pMainFrame->OnMenuNavAudioOptions();
	} else if (Idx == 9) {
		m_pMainFrame->OnMenuNavSubtitleOptions();
	}

	__super::OnRButtonDown(nFlags, point);
}

INT_PTR CPlayerToolBar::OnToolHitTest(CPoint point, TOOLINFO* pTI) const
{
	auto id = __super::OnToolHitTest(point, pTI);
	if (id == -1 && pTI) {
		if (m_bGPUIconShow && m_GPUIconRect.PtInRect(point)) {
			id = ID_GPU;

			pTI->hwnd     = m_hWnd;
			pTI->uId      = id;
			pTI->rect     = m_GPUIconRect;
			pTI->lpszText = LPSTR_TEXTCALLBACKW;
		}
	}

	return id;
}
