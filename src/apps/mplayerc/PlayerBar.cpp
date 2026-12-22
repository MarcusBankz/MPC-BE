/*
 * (C) 2014-2021 see Authors.txt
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
#include "PlayerBar.h"
#include <dwmapi.h>
#include "MainFrm.h"
#include "Misc.h" // ThemeRGB
#include "controls/DarkTheme.h"

IMPLEMENT_DYNAMIC(CPlayerBar, CSizingControlBarG)

COLORREF CPlayerBar::ColorThemeRGB(const int iR, const int iG, const int iB) const
{
	return ThemeRGB(iR, iG, iB);
}

CPlayerBar::CPlayerBar(void)
	: m_defDockBarID(0)
{
}

CPlayerBar::~CPlayerBar(void)
{
}

BEGIN_MESSAGE_MAP(CPlayerBar, CSizingControlBarG)
	ON_WM_WINDOWPOSCHANGED()
END_MESSAGE_MAP()

BOOL CPlayerBar::Create(LPCWSTR lpszWindowName, CWnd* pParentWnd, UINT nID, UINT defDockBarID, CString const& strSettingName)
{
	m_defDockBarID = defDockBarID;
	m_strSettingName = strSettingName;

	return __super::Create(lpszWindowName, pParentWnd, nID);
}

void CPlayerBar::LoadState(CFrameWnd *pParent)
{
	CProfile& profile = AfxGetProfile();

	CRect r;
	pParent->GetWindowRect(r);
	CRect rDesktop;
	GetDesktopWindow()->GetWindowRect(&rDesktop);

	CString section = L"ToolBars\\" + m_strSettingName;

	__super::LoadState(section);

	UINT dockBarID = m_defDockBarID;
	profile.ReadInt(section, L"DockState", *(int*)&dockBarID);

	if (dockBarID == AFX_IDW_DOCKBAR_FLOAT) {
		CPoint p(r.right, r.top);
		profile.ReadInt(section, L"DockPosX", *(int*)&p.x);
		profile.ReadInt(section, L"DockPosY", *(int*)&p.y);

		if (p.x < rDesktop.left) {
			p.x = rDesktop.left;
		}

		if (p.y < rDesktop.top) {
			p.y = rDesktop.top;
		}

		if (p.x >= rDesktop.right) {
			p.x = rDesktop.left;
		}

		if (p.y >= rDesktop.bottom) {
			p.y = rDesktop.top;
		}

		pParent->FloatControlBar(this, p);
	} else {
		pParent->DockControlBar(this, dockBarID);
	}
}

void CPlayerBar::SaveState()
{
	CProfile& profile = AfxGetProfile();

	CString section = L"ToolBars\\" + m_strSettingName;

	__super::SaveState(section);

	UINT dockBarID = GetParent()->GetDlgCtrlID();

	if (dockBarID == AFX_IDW_DOCKBAR_FLOAT) {
		CRect r;
		GetParent()->GetParent()->GetWindowRect(r);
		profile.WriteInt(section, L"DockPosX", r.left);
		profile.WriteInt(section, L"DockPosY", r.top);
	}

	profile.WriteInt(section, L"DockState", dockBarID);
}

void CPlayerBar::OnWindowPosChanged(WINDOWPOS* lpwndpos)
{
	__super::OnWindowPosChanged(lpwndpos);

	if (lpwndpos->flags & SWP_HIDEWINDOW) {
		GetParentFrame()->SetFocus();
	}

	ThemeMiniFrame(false);
}

// Mini-frame coordinates include the non-client border. Keep the system
// buttons and a caption drag area free, including at narrow widths.
struct PlaylistCaption {
	CRect slider, pin, title, zoom, close;
	CPoint origin;
	explicit PlaylistCaption(HWND frame) {
		CRect bounds;
		::GetWindowRect(frame,&bounds);
		origin=bounds.TopLeft();
		POINT pt={};
		::ClientToScreen(frame,&pt);
		const int border=std::max(0,int(pt.x-origin.x));
		const int bottom=int(pt.y-origin.y);
		const int size=std::max(1,bottom-border);
		const int right=bounds.Width()-border-2*size;
		title.SetRect(border,border,bounds.Width()-border,bottom);
		zoom.SetRect(right,border,right+size,bottom);
		close.SetRect(right+size,border,right+2*size,bottom);
		pin.SetRect(right-size,border,right,bottom);
		slider.SetRect(std::max(2*size,right-6*size),border,pin.left-4,bottom);
		if(pin.left<2*size || size<10) pin.SetRectEmpty();
		if(pin.IsRectEmpty() || slider.Width()<size*2) slider.SetRectEmpty();
	}
	void Draw(HWND frame) const {
		if(title.Height()<2) return;
		HDC h=::GetWindowDC(frame);
		if(!h) return;
		auto dc=CDC::FromHandle(h);
		const auto& s=AfxGetAppSettings();
		const COLORREF bg=DarkTheme::IsActive()?RGB(34,35,40) : ::GetSysColor(COLOR_ACTIVECAPTION);
		const COLORREF ink=DarkTheme::IsActive()?RGB(222,222,229) : ::GetSysColor(COLOR_CAPTIONTEXT);
		const COLORREF accent=RGB(181,99,255);
		dc->FillSolidRect(title,bg);
		dc->SetBkMode(TRANSPARENT);
		dc->SetTextColor(ink);
		CFont font;
		font.CreateFontW(-MulDiv(12,title.Height(),22),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
		auto oldFont=font.GetSafeHandle()?dc->SelectObject(&font):nullptr;
		CRect label=title;
		label.left+=5;
		label.right=slider.IsRectEmpty()?(pin.IsRectEmpty()?zoom.left:pin.left):slider.left;
		wchar_t name[256]={};
		::GetWindowTextW(frame,name,256);
		dc->DrawTextW(name,-1,label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
		CRect z=zoom,x=close;
		dc->DrawTextW(::IsZoomed(frame)?L"\u2750":L"\u25a1",-1,z,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
		dc->DrawTextW(L"\u00d7",-1,x,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
		if(oldFont) dc->SelectObject(oldFont);
		if(pin.IsRectEmpty()) { ::ReleaseDC(frame,h); return; }
		auto c=pin.CenterPoint();
		const int a=std::max(2,pin.Height()/5);
		const auto color=s.playlistPinned?accent:ink;
		dc->FillSolidRect(c.x-a,c.y-a-2,2*a,2,color);
		dc->FillSolidRect(c.x-a/2,c.y-a,a,a+1,color);
		dc->FillSolidRect(c.x-a-1,c.y,2*a+2,2,color);
		dc->FillSolidRect(c.x-1,c.y+2,2,a,color);
		if(!slider.IsRectEmpty()) {
			dc->FillSolidRect(slider,bg);
			const int x=slider.left+4+MulDiv(slider.Width()-8,s.playlistOpacity-20,80);
			dc->FillSolidRect(slider.left+4,c.y-1,slider.Width()-8,2,ink);
			dc->FillSolidRect(slider.left+4,c.y-1,x-slider.left-4,2,accent);
			dc->FillSolidRect(x-3,c.y-a,6,2*a+1,accent);
		}
		::ReleaseDC(frame,h);
	}
};

void CPlayerPlaylistBar::ApplyFloatingAppearance()
{
	auto frame=GetParentFrame();
	if(!IsFloating() || !frame || !frame->IsKindOf(RUNTIME_CLASS(CMiniDockFrameWnd))) return;
	HWND wnd=frame->GetSafeHwnd();
	const auto& s=AfxGetAppSettings();
	auto ex=::GetWindowLongPtrW(wnd,GWL_EXSTYLE);
	if(s.playlistOpacity<100) {
		if(!(ex&WS_EX_LAYERED)) ::SetWindowLongPtrW(wnd,GWL_EXSTYLE,ex|WS_EX_LAYERED);
		::SetLayeredWindowAttributes(wnd,0,BYTE(MulDiv(s.playlistOpacity,255,100)),LWA_ALPHA);
	} else if(ex&WS_EX_LAYERED) {
		::SetWindowLongPtrW(wnd,GWL_EXSTYLE,ex&~LONG_PTR(WS_EX_LAYERED));
		::RedrawWindow(wnd,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
	}
	if(!!(ex&WS_EX_TOPMOST)!=!!s.playlistPinned)
		::SetWindowPos(wnd,s.playlistPinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
	PlaylistCaption(wnd).Draw(wnd);
}

// Native MFC and replacement mini-frames can both start a dock drag
// directly from their caption, bypassing the bar's mouse handlers.
static LRESULT CALLBACK ManualDockCaption(HWND wnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
{
	const HWND target=reinterpret_cast<HWND>(id);
	constexpr auto dragging=L"MPC.NX.Playlist.Opacity";
	if(msg==WM_CAPTURECHANGED || msg==WM_NCDESTROY) ::RemovePropW(wnd,dragging);
	if(::IsChild(wnd,target)) {
		auto* owner=DYNAMIC_DOWNCAST(CPlayerPlaylistBar,CWnd::FromHandlePermanent(target));
		if(owner && owner->IsFloating()) {
			// Let Windows run the live resize loop instead of the docking
			// context's screen-space XOR tracker. Record the new size before
			// the mini-frame asks CalcDynamicLayout for its preferred size.
			if(msg==WM_NCLBUTTONDBLCLK && wp==HTCAPTION) {
				PlaylistCaption layout(wnd);
				CPoint p(lp);
				p-=layout.origin;
				if(!layout.pin.PtInRect(p) && !layout.slider.PtInRect(p)) {
					::ShowWindow(wnd,::IsZoomed(wnd)?SW_RESTORE:SW_MAXIMIZE);
					return 0;
				}
			}
			if(msg==WM_SIZE && wp!=SIZE_MINIMIZED)
				owner->AcceptFloatingSize(LOWORD(lp),HIWORD(lp));
			if(msg==WM_NCLBUTTONDOWN && wp>=HTLEFT && wp<=HTBOTTOMRIGHT)
				return ::DefWindowProcW(wnd,msg,wp,lp);
			if(msg==WM_NCLBUTTONDOWN && wp==HTMAXBUTTON) {
				::ShowWindow(wnd,::IsZoomed(wnd)?SW_RESTORE:SW_MAXIMIZE);
				return 0;
			}
			if(msg==WM_NCLBUTTONDOWN && wp==HTCLOSE) {
				::PostMessageW(wnd,WM_CLOSE,0,0);
				return 0;
			}
			if(msg==WM_NCPAINT || msg==WM_NCACTIVATE || msg==WM_SETTEXT || msg==WM_SIZE ||
				msg==WM_NCMOUSELEAVE || msg==WM_NCMOUSEMOVE || msg==WM_DPICHANGED) {
				auto result=::DefSubclassProc(wnd,msg,wp,lp);
				if(::IsChild(wnd,target)) PlaylistCaption(wnd).Draw(wnd);
				return result;
			}
			const bool tracking=(msg==WM_MOUSEMOVE || msg==WM_LBUTTONUP) && ::GetPropW(wnd,dragging);
			if(tracking || msg==WM_NCLBUTTONDOWN || msg==WM_NCLBUTTONDBLCLK || msg==WM_NCHITTEST) {
				PlaylistCaption ui(wnd);
				CPoint point(lp);
				if(tracking) ::ClientToScreen(wnd,&point);
				point-=ui.origin;
				if(msg==WM_NCHITTEST) {
					if(ui.zoom.PtInRect(point)) return HTMAXBUTTON;
					if(ui.close.PtInRect(point)) return HTCLOSE;
					if(ui.title.PtInRect(point)) return HTCAPTION;
					auto hit=::DefWindowProcW(wnd,msg,wp,lp);
					if(hit>=HTLEFT && hit<=HTBOTTOMRIGHT) return hit;
				} else if(tracking || ui.slider.PtInRect(point) || ui.pin.PtInRect(point)) {
					auto& s=AfxGetAppSettings();
					if(!tracking && ui.pin.PtInRect(point)) {
						if(msg==WM_NCLBUTTONDOWN) s.playlistPinned=!s.playlistPinned;
					} else {
						if(msg==WM_NCLBUTTONDOWN && ::SetPropW(wnd,dragging,target)) ::SetCapture(wnd);
						if(msg==WM_LBUTTONUP) ::ReleaseCapture();
						if(!ui.slider.IsRectEmpty()) s.playlistOpacity=msg==WM_NCLBUTTONDBLCLK?100:
							std::clamp(20+MulDiv(point.x-ui.slider.left-4,80,ui.slider.Width()-8),20,100);
					}
					owner->ApplyFloatingAppearance();
					if(msg!=WM_MOUSEMOVE) AfxGetMainFrame()->SyncPlaylistDockPreferences();
					return 0;
				}
			}
		}
	}
	if(msg==WM_ENTERSIZEMOVE || msg==WM_EXITSIZEMOVE || msg==WM_MOVING || msg==WM_SIZING) {
		HWND child=reinterpret_cast<HWND>(id);
		auto* playlist=DYNAMIC_DOWNCAST(CPlayerPlaylistBar,CWnd::FromHandlePermanent(child));
		if(playlist && ::IsChild(wnd,child)) {
			const auto result=::DefSubclassProc(wnd,msg,wp,lp);
			playlist->SnapFloatingFrame(wnd,msg,wp,lp);
			return (msg==WM_MOVING || msg==WM_SIZING)?TRUE:result;
		}
	}
	if (msg == WM_NCDESTROY) {
		::RemoveWindowSubclass(wnd, ManualDockCaption, id);
	} else if ((msg == WM_NCLBUTTONDOWN || msg == WM_NCLBUTTONDBLCLK) && wp == HTCAPTION) {
		HWND child = reinterpret_cast<HWND>(id);
		auto* bar = DYNAMIC_DOWNCAST(CPlayerBar, CWnd::FromHandlePermanent(child));
		// MFC docking drags can bypass WM_MOVING entirely. Check the
		// floating frame after the dock loop, leaving successful docks alone.
		auto* playlist=DYNAMIC_DOWNCAST(CPlayerPlaylistBar,bar);
		if(playlist && ::IsChild(wnd,child) && msg==WM_NCLBUTTONDOWN && !bar->ManualDockOnly() && AfxGetAppSettings().playlistSnap) {
			playlist->SnapFloatingFrame(wnd,WM_ENTERSIZEMOVE,0,0);
			const auto result=::DefSubclassProc(wnd,msg,wp,lp);
			if(::IsChild(wnd,child) && CWnd::FromHandlePermanent(child)==playlist && playlist->IsFloating()) {
				CRect rect;
				::GetWindowRect(wnd,&rect);
				CRect before=rect;
				playlist->SnapFloatingFrame(wnd,WM_MOVING,0,reinterpret_cast<LPARAM>(&rect));
				if(rect!=before) ::SetWindowPos(wnd,nullptr,rect.left,rect.top,rect.Width(),rect.Height(),SWP_NOACTIVATE|SWP_NOZORDER);
				playlist->SnapFloatingFrame(wnd,WM_EXITSIZEMOVE,0,0);
			}
			return result;
		}
		if (bar && ::IsChild(wnd, child) && bar->ManualDockOnly()) {
			return ::DefWindowProcW(wnd, msg, wp, lp);
		}
	}
	return ::DefSubclassProc(wnd, msg, wp, lp);
}

void CPlayerBar::ThemeMiniFrame(bool bForce)
{
	// When floated, the bar lives in an MFC mini-frame that is an independent top-level window whose
	// caption Windows paints light. Give it the dark title bar (immersive dark mode + themed caption
	// colour) whenever the dialogs are dark, like the Options sheet and the auxiliary dialogs get -
	// they all follow the option, not "Enable dark title", which is the main window's own switch.
	// Do it once per mini-frame, not on every position change: dragging a floating bar fires this
	// continuously, and re-running EnableForWindow each time floods the DWM (RefreshImmersiveColor
	// PolicyState + DwmSetWindowAttribute) and leaves the window smearing across the screen.
	// bForce = the option was just toggled: re-apply or undo on the frame we already handled.
	// IsFloating() alone is not enough: it only says the bar is not docked on one of the four sides,
	// which is also true for a bar that has just been created and not laid out yet - and at that point
	// GetParentFrame() is still the MAIN window, so this used to give the player's own title bar the
	// dark caption at startup, ignoring "Enable dark title". Require a real floating mini-frame, the
	// way sizecbar itself does it (see CSizingControlBar::OnSetText).
	if (!IsFloating()) {
		m_hThemedMiniFrame = nullptr; // redocked / hidden - handle it again next time it floats
		return;
	}
	CFrameWnd* pMiniFrame = GetParentFrame();
	if (!pMiniFrame || !pMiniFrame->IsKindOf(RUNTIME_CLASS(CMiniDockFrameWnd))) {
		m_hThemedMiniFrame = nullptr;
		return;
	}
	HWND hMiniFrame = pMiniFrame->GetSafeHwnd();
	if (hMiniFrame == m_hThemedMiniFrame && !bForce) {
		return;
	}
	::SetWindowSubclass(hMiniFrame, ManualDockCaption, reinterpret_cast<UINT_PTR>(m_hWnd), 0);
	if (DarkTheme::IsActive()) {
		DarkTheme::EnableForWindow(hMiniFrame);
	} else if (bForce) {
		DarkTheme::DisableForWindow(hMiniFrame);
	}
	m_hThemedMiniFrame = hMiniFrame;
	if(auto* playlist=DYNAMIC_DOWNCAST(CPlayerPlaylistBar,this)) {
		// This caption is painted and hit-tested here. DWM would otherwise
		// composite its own caption over the pin and slider.
		const DWMNCRENDERINGPOLICY policy=DWMNCRP_DISABLED;
		::DwmSetWindowAttribute(hMiniFrame,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
		pMiniFrame->ModifyStyle(MFS_4THICKFRAME|FWS_SNAPTOBARS,WS_CAPTION|WS_THICKFRAME|WS_MAXIMIZEBOX|WS_SYSMENU,SWP_FRAMECHANGED);
		playlist->ApplyFloatingAppearance();
	}
}

void CPlayerBar::RefreshDarkTheme()
{
	ThemeMiniFrame(true);
}

CSize CPlayerBar::CalcFixedLayout(BOOL bStretch, BOOL bHorz)
{
	CSize ret = __super::CalcFixedLayout(bStretch, bHorz);
	if (bStretch == TRUE && bHorz == TRUE && IsVertDocked()) {
		ret.cy += m_cyGripper + 5;
	}
	return ret;
}
