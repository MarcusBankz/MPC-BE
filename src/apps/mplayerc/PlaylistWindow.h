#pragma once

// Owned by CPlayerPlaylistBar. The dock site is only a bridge for transferring
// the existing control. The top-level window owns all sizing and chrome.
class CPlaylistWindow final : public CFrameWnd
{
	CPlayerPlaylistBar& bar;
	// Register the actual child surfaces too. OLE can resolve a list
	// or gallery HWND directly while the standalone host is active.
	class Files final : public COleDropTarget {
	public:
		CPlayerPlaylistBar* target=nullptr;
		bool bound=false;
		void Bind(CWnd* wnd,CPlayerPlaylistBar& playlist) {
			target=&playlist;
			bound=!!Register(wnd);
		}
		void Unbind() {
			if(bound) Revoke();
			bound=false;
			target=nullptr;
		}
		DROPEFFECT OnDragOver(CWnd*,COleDataObject* data,DWORD,CPoint) override {
			return target && target->IsStandalone() && !target->ReadOnlyTab() &&
				data->IsDataAvailable(CF_HDROP)?DROPEFFECT_COPY:DROPEFFECT_NONE;
		}
		DROPEFFECT OnDragEnter(CWnd* wnd,COleDataObject* data,DWORD keys,CPoint point) override {
			return OnDragOver(wnd,data,keys,point);
		}
		BOOL OnDrop(CWnd* wnd,COleDataObject* data,DROPEFFECT,CPoint point) override {
			if(!OnDragOver(wnd,data,0,point)) return FALSE;
			HGLOBAL copy=data->GetGlobalData(CF_HDROP);
			if(!copy) return FALSE;
			auto drop=reinterpret_cast<HDROP>(copy);
			std::list<CString> names;
			const UINT count=::DragQueryFileW(drop,UINT_MAX,nullptr,0);
			for(UINT i=0;i<count;++i) {
				CString path=GetDragQueryFileName(drop,i);
				if(!path.IsEmpty()) names.push_back(path);
			}
			::GlobalFree(copy);
			if(names.empty()) return FALSE;
			target->DropFiles(names);
			return TRUE;
		}
	} listFiles,galleryFiles,barFiles;
	CFileDropTarget dropTarget;
	bool registered=false;
	CControlBar* site=nullptr;
	bool layingOut=false, changing=false, dragging=false;
	bool maximized=false, full=false, borderless=false;
	int pressed=0;
	bool moving=false;
	CRect normal{0,0,0,0};
	UINT dpi=96;
	static constexpr LPCWSTR section=L"Playlist Window";
	static constexpr DWORD frameStyle=WS_OVERLAPPEDWINDOW;

	void PostNcDestroy() override {} // lifetime belongs to the playlist
	int Px(int units) const { return MulDiv(units,dpi,96); }
	int Height() const { return full || borderless ? 0 : Px(34); }
	int Edge() const { return full || IsZoomed() ? 0 : Px(5); }
	struct Chrome {
		CRect title, slider, pin, minimize, zoom, close;
	};
	Chrome Geometry() const {
		CRect client;
		GetClientRect(client);
		const int h=Height(),right=client.Width(),w=Px(38);
		Chrome c;
		c.title.SetRect(0,0,right,h);
		c.close.SetRect(right-w,0,right,h);
		c.zoom.SetRect(right-2*w,0,right-w,h);
		c.minimize.SetRect(right-3*w,0,right-2*w,h);
		c.pin.SetRect(right-4*w,0,right-3*w,h);
		c.slider.SetRect(std::max(Px(42),right-4*w-Px(112)),Px(6),c.pin.left-Px(8),h-Px(4));
		if(!h || c.slider.Width()<Px(28)) c.slider.SetRectEmpty();
		return c;
	}
	void Paint() {
		CPaintDC dc(this);
		CRect client; GetClientRect(client);
		dc.FillSolidRect(client,RGB(24,24,27));
		if(!Height()) return;
		const Chrome c=Geometry();
		const auto& s=AfxGetAppSettings();
		const COLORREF ink=RGB(232,232,236), accent=RGB(181,106,255);
		dc.FillSolidRect(c.title,RGB(33,33,37));
		CFont font;
		font.CreateFontW(-Px(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
		auto oldFont=font.GetSafeHandle()?dc.SelectObject(&font):nullptr;
		dc.SetBkMode(TRANSPARENT);
		dc.SetTextColor(ink);
		CRect label=c.title;
		label.left=Px(10);
		label.right=(c.slider.IsRectEmpty()?c.pin.left:c.slider.left)-Px(5);
		CString title; GetWindowTextW(title);
		dc.DrawTextW(title,label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
		if(oldFont) dc.SelectObject(oldFont);
		const int y=Height()/2;
		if(!c.slider.IsRectEmpty()) {
			const int x=c.slider.left+MulDiv(c.slider.Width(),s.playlistOpacity-20,80);
			dc.FillSolidRect(c.slider.left,y-Px(1),c.slider.Width(),Px(2),RGB(133,133,145));
			dc.FillSolidRect(c.slider.left,y-Px(1),x-c.slider.left,Px(2),accent);
			CBrush thumb(accent);
			auto prev=dc.SelectObject(&thumb);
			auto pen=dc.SelectStockObject(NULL_PEN);
			dc.Ellipse(x-Px(5),y-Px(5),x+Px(5),y+Px(5));
			dc.SelectObject(pen);
			dc.SelectObject(prev);
		}
		const int a=Px(5),x=c.pin.CenterPoint().x;
		const COLORREF pin=s.playlistPinned?accent:ink;
		dc.FillSolidRect(x-a,y-a-Px(2),2*a,Px(2),pin);
		dc.FillSolidRect(x-a/2,y-a,a,a+Px(1),pin);
		dc.FillSolidRect(x-a-Px(1),y,2*a+Px(2),Px(2),pin);
		dc.FillSolidRect(x-Px(1),y+Px(2),Px(2),a,pin);
		const int m=c.minimize.CenterPoint().x,z=c.zoom.CenterPoint().x,b=c.close.CenterPoint().x;
		dc.FillSolidRect(m-a,y,2*a,Px(1),ink);
		CPen stroke(PS_SOLID,Px(1),ink);
		auto old=dc.SelectObject(&stroke);
		auto brush=dc.SelectStockObject(NULL_BRUSH);
		if(IsZoomed()) {
			dc.Rectangle(z-a+Px(2),y-a,z+a,y+a-Px(2));
			dc.FillSolidRect(z-a,y-a+Px(2),2*a-Px(2),2*a-Px(2),RGB(33,33,37));
		}
		const int d=IsZoomed()?Px(2):0;
		dc.Rectangle(z-a,y-a+d,z+a-d,y+a);
		dc.MoveTo(b-a,y-a); dc.LineTo(b+a,y+a);
		dc.MoveTo(b-a,y+a); dc.LineTo(b+a,y-a);
		dc.SelectObject(brush); dc.SelectObject(old);
	}
	int Hit(CPoint p) const {
		if(full) return HTCLIENT;
		const auto c=Geometry();
		CRect client; GetClientRect(client);
		const int e=Edge();
		if(p.y<e) return p.x<e?HTTOPLEFT:p.x>=client.right-e?HTTOPRIGHT:HTTOP;
		if(p.y>=client.bottom-e) return p.x<e?HTBOTTOMLEFT:p.x>=client.right-e?HTBOTTOMRIGHT:HTBOTTOM;
		if(p.x<e) return HTLEFT;
		if(p.x>=client.right-e) return HTRIGHT;
		if(!c.title.PtInRect(p)) return HTCLIENT;
		if(c.zoom.PtInRect(p)) return HTMAXBUTTON;
		if(c.close.PtInRect(p) || c.minimize.PtInRect(p) || c.pin.PtInRect(p) || c.slider.PtInRect(p)) return HTCLIENT;
		return HTCAPTION;
	}
	void ChangeOpacity(int x) {
		const CRect track=Geometry().slider;
		if(track.IsRectEmpty()) return;
		AfxGetAppSettings().playlistOpacity=std::clamp(20+MulDiv(x-track.left,80,track.Width()),20,100);
		Appearance();
	}
	void Remember() {
		if(changing || full || !IsWindowVisible() || IsIconic()) return;
		maximized=!!IsZoomed();
		if(!maximized) {
			CRect bounds; GetWindowRect(bounds);
			if(bounds.Width()>=Px(240) && bounds.Height()>=Px(140)) normal=bounds;
		}
	}
	void FitMonitor() {
		MONITORINFO info={sizeof(info)};
		if(::GetMonitorInfoW(::MonitorFromWindow(m_hWnd,MONITOR_DEFAULTTONEAREST),&info)) {
			CRect r=info.rcMonitor;
			SetWindowPos(nullptr,r.left,r.top,r.Width(),r.Height(),SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
		}
	}
	void SwitchFullscreen() {
		Remember();
		changing=true;
		if(!full) {
			if(IsZoomed()) ShowWindow(SW_RESTORE);
			full=true;
			ModifyStyle(frameStyle,WS_POPUP);
			FitMonitor();
		} else {
			full=false;
			ModifyStyle(WS_POPUP,frameStyle);
			SetWindowPos(nullptr,normal.left,normal.top,normal.Width(),normal.Height(),SWP_NOZORDER|SWP_FRAMECHANGED);
			if(maximized) ShowWindow(SW_MAXIMIZE);
		}
		changing=false;
		RecalcLayout();
		Invalidate(FALSE);
	}
public:
	explicit CPlaylistWindow(CPlayerPlaylistBar& playlist):bar(playlist),dropTarget(playlist.m_pMainFrame) {}
	UINT Dpi() const { return dpi; }
	bool Fullscreen() const { return full; }
	bool Borderless() const { return borderless; }

	bool Initialize() {
		if(GetSafeHwnd()) return site!=nullptr;
		auto& profile=AfxGetProfile();
		dpi=bar.m_pMainFrame->ScaleY(96);
		CRect player; bar.m_pMainFrame->GetWindowRect(player);
		int x=player.left+Px(48),y=player.top+Px(48),w=Px(560),h=Px(640);
		if(bar.m_lastFloatingPoint!=CPoint(-1,-1)) {
			x=bar.m_lastFloatingPoint.x; y=bar.m_lastFloatingPoint.y;
		}
		profile.ReadInt(section,L"X",x,-100000,100000);
		profile.ReadInt(section,L"Y",y,-100000,100000);
		profile.ReadInt(section,L"Width",w,1,32768);
		profile.ReadInt(section,L"Height",h,1,32768);
		profile.ReadBool(section,L"Maximized",maximized);
		profile.ReadBool(section,L"Borderless",borderless);
		profile.ReadBool(section,L"Fullscreen",full);
		CRect proposed(x,y,x+w,y+h);
		MONITORINFO mi={sizeof(mi)};
		if(!::GetMonitorInfoW(::MonitorFromRect(proposed,MONITOR_DEFAULTTONEAREST),&mi)) return false;
		CRect work=mi.rcWork;
		// Never propagate a collapsed legacy rectangle into a new session.
		if(w<Px(260) || h<Px(160)) { w=Px(560); h=Px(640); }
		w=std::min(w,work.Width()); h=std::min(h,work.Height());
		x=std::clamp<int>(x,work.left,work.right-w);
		y=std::clamp<int>(y,work.top,work.bottom-h);
		normal.SetRect(x,y,x+w,y+h);
		LPCTSTR cls=AfxRegisterWndClass(CS_DBLCLKS,::LoadCursor(nullptr,IDC_ARROW),nullptr,::LoadIcon(nullptr,IDI_APPLICATION));
		if(!Create(cls,ResStr(IDS_PLAYLIST_CAPTION),frameStyle|WS_CLIPCHILDREN,normal,nullptr,nullptr,WS_EX_APPWINDOW)) return false;
		using DpiFn=UINT(WINAPI*)(HWND);
		auto getDpi=reinterpret_cast<DpiFn>(::GetProcAddress(::GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
		if(getDpi && getDpi(m_hWnd)) dpi=getDpi(m_hWnd);
		EnableDocking(CBRS_ALIGN_LEFT);
		site=GetControlBar(AFX_IDW_DOCKBAR_LEFT);
		if(!site) return false;
		site->ModifyStyle(0,WS_CLIPCHILDREN);
		// OLE walks up to a registered ancestor. The detached frame is
		// outside the main frame's HWND tree, so it needs its own target.
		registered=!!dropTarget.Register(this);
		if(!registered) DragAcceptFiles(TRUE);
		if(DarkTheme::IsActive()) DarkTheme::EnableForWindow(m_hWnd);
		if(full) { ModifyStyle(frameStyle,WS_POPUP); FitMonitor(); }
		Appearance();
		return true;
	}
	void Save() {
		if(!GetSafeHwnd()) return;
		Remember();
		auto& profile=AfxGetProfile();
		profile.WriteInt(section,L"X",normal.left);
		profile.WriteInt(section,L"Y",normal.top);
		profile.WriteInt(section,L"Width",normal.Width());
		profile.WriteInt(section,L"Height",normal.Height());
		profile.WriteBool(section,L"Maximized",maximized);
		profile.WriteBool(section,L"Borderless",borderless);
		profile.WriteBool(section,L"Fullscreen",full);
	}
	void UnbindFiles() {
		listFiles.Unbind();
		galleryFiles.Unbind();
		barFiles.Unbind();
	}
	bool Attach() {
		site->SetDlgCtrlID(AFX_IDW_DOCKBAR_LEFT);
		DockControlBar(&bar,AFX_IDW_DOCKBAR_LEFT);
		if(::GetParent(bar.GetSafeHwnd())!=site->GetSafeHwnd()) return false;
		// Tell sizecbar to omit its docked gripper and edge trackers.
		site->SetDlgCtrlID(AFX_IDW_DOCKBAR_FLOAT);
		barFiles.Bind(&bar,bar);
		listFiles.Bind(&bar.m_list,bar);
		galleryFiles.Bind(&bar.gallery,bar);
		site->ShowWindow(SW_SHOWNA);
		RecalcLayout();
		return true;
	}
	void RecalcLayout(BOOL notify=TRUE) override {
		if(!site || !bar.detached || layingOut || !GetSafeHwnd() || IsIconic() ||
			!bar.GetSafeHwnd() || ::GetParent(bar.GetSafeHwnd())!=site->GetSafeHwnd()) return;
		layingOut=true;
		CRect r; GetClientRect(r);
		const int e=Edge();
		r.DeflateRect(e,std::max(e,Height()),e,e);
		if(!r.IsRectEmpty()) {
			site->SetWindowPos(nullptr,r.left,r.top,r.Width(),r.Height(),SWP_NOZORDER|SWP_NOACTIVATE);
			CRect inside; site->GetClientRect(inside);
			bar.SetWindowPos(nullptr,0,0,inside.Width(),inside.Height(),SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
		}
		layingOut=false;
	}
	void Present(bool visible) {
		if(!visible) { Remember(); ShowWindow(SW_HIDE); return; }
		Appearance();
		if(IsIconic()) ShowWindow(SW_RESTORE);
		else ShowWindow(maximized && !full?SW_SHOWMAXIMIZED:SW_SHOW);
		RecalcLayout();
		SetForegroundWindow();
		bar.SetFocus();
	}
	void Appearance() {
		auto& s=AfxGetAppSettings();
		if(s.playlistOpacity<100) {
			ModifyStyleEx(0,WS_EX_LAYERED);
			::SetLayeredWindowAttributes(m_hWnd,0,BYTE(MulDiv(s.playlistOpacity,255,100)),LWA_ALPHA);
		} else if(ModifyStyleEx(WS_EX_LAYERED,0)) {
			RedrawWindow(nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
		}
		if(!!(GetExStyle()&WS_EX_TOPMOST)!=!!s.playlistPinned)
			SetWindowPos(s.playlistPinned?&wndTopMost:&wndNoTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
		Invalidate(FALSE);
	}
	void Mode(UINT id) {
		if(id==ID_PLWIN_FULLSCREEN) SwitchFullscreen();
		else if(id==ID_PLWIN_BORDERLESS) {
			if(full) SwitchFullscreen();
			borderless=!borderless;
			RecalcLayout(); Invalidate(FALSE);
		}
	}
protected:
	BOOL PreTranslateMessage(MSG* msg) override {
		if(msg->message==WM_KEYDOWN && msg->wParam==VK_ESCAPE && full) {
			SwitchFullscreen();
			return TRUE;
		}
		if(msg->message==WM_KEYDOWN && !bar.SearchTarget(msg->hwnd) &&
			::TranslateAcceleratorW(bar.m_pMainFrame->GetSafeHwnd(),AfxGetAppSettings().hAccel,msg)) return TRUE;
		return CFrameWnd::PreTranslateMessage(msg);
	}
	LRESULT WindowProc(UINT msg,WPARAM wp,LPARAM lp) override {
		switch(msg) {
		case WM_DROPFILES: {
			// Shell fallback for hosts on which OLE registration failed.
			auto drop=reinterpret_cast<HDROP>(wp);
			const UINT count=::DragQueryFileW(drop,UINT_MAX,nullptr,0);
			std::list<CString> files;
			for(UINT i=0;i<count;++i) {
				CString name=GetDragQueryFileName(drop,i);
				if(!name.IsEmpty()) files.push_back(name);
			}
			::DragFinish(drop);
			if(bar.detached && !files.empty()) bar.DropFiles(files);
			return 0;
		}
		case WM_DESTROY:
			UnbindFiles();
			if(registered) { dropTarget.Revoke(); registered=false; }
			break;
		case WM_CLOSE:
			bar.ShowStandalone(false);
			return 0;
		case WM_ERASEBKGND: return TRUE;
		case WM_PAINT: Paint(); return 0;
		case WM_NCCALCSIZE:
			if(lp && !full && IsZoomed()) {
				auto rect=reinterpret_cast<RECT*>(lp);
				MONITORINFO mi={sizeof(mi)};
				if(::GetMonitorInfoW(::MonitorFromRect(rect,MONITOR_DEFAULTTONEAREST),&mi)) *rect=mi.rcWork;
			}
			return 0;
		case WM_NCHITTEST: {
			CPoint p(lp); ScreenToClient(&p);
			return Hit(p);
		}
		case WM_NCLBUTTONDOWN:
			if(wp==HTMAXBUTTON) {
				ShowWindow(IsZoomed()?SW_RESTORE:SW_MAXIMIZE);
				return 0;
			}
			return ::DefWindowProcW(m_hWnd,msg,wp,lp);
		case WM_NCLBUTTONDBLCLK:
			if(wp==HTCAPTION) { ShowWindow(IsZoomed()?SW_RESTORE:SW_MAXIMIZE); return 0; }
			break;
		case WM_GETMINMAXINFO:
			if(lp) {
				auto& info=*reinterpret_cast<MINMAXINFO*>(lp);
				info.ptMinTrackSize={Px(260),Px(160)};
			}
			return 0;
		case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
			const auto c=Geometry();
			CPoint p(lp);
			if(c.slider.PtInRect(p)) {
				if(msg==WM_LBUTTONDBLCLK) bar.WindowCommand(ID_PLWIN_OPAQUE);
				else { dragging=true; SetCapture(); ChangeOpacity(p.x); }
			} else {
				pressed=c.pin.PtInRect(p)?1:c.minimize.PtInRect(p)?2:c.close.PtInRect(p)?3:0;
				if(pressed) SetCapture();
			}
			return 0;
		}
		case WM_MOUSEMOVE:
			if(dragging) ChangeOpacity(CPoint(lp).x);
			return 0;
		case WM_LBUTTONUP: {
			const auto c=Geometry();
			const CPoint p(lp);
			const int button=pressed;
			const bool slide=dragging;
			if(GetCapture()==this) ReleaseCapture();
			if(slide) bar.m_pMainFrame->SyncPlaylistDockPreferences();
			if(button==1 && c.pin.PtInRect(p)) bar.WindowCommand(ID_PLWIN_PIN);
			if(button==2 && c.minimize.PtInRect(p)) ShowWindow(SW_MINIMIZE);
			if(button==3 && c.close.PtInRect(p)) bar.ShowStandalone(false);
			return 0;
		}
		case WM_CAPTURECHANGED: dragging=false; pressed=0; break;
		case WM_DPICHANGED:
			dpi=HIWORD(wp);
			if(full) FitMonitor();
			else if(lp) MoveWindow(reinterpret_cast<RECT*>(lp));
			if(bar.detached) bar.ScaleFont();
			RecalcLayout(); Invalidate(FALSE);
			return 0;
		case WM_ENTERSIZEMOVE:
			moving=false;
			break;
		case WM_MOVING:
			moving=true;
			if(lp && !full && AfxGetAppSettings().playlistSnap) {
				auto& rect=*reinterpret_cast<RECT*>(lp);
				MONITORINFO mi={sizeof(mi)};
				if(::GetMonitorInfoW(::MonitorFromRect(&rect,MONITOR_DEFAULTTONEAREST),&mi)) {
					const auto& w=mi.rcWork;
					auto align=[&](int first,int last) {
						return abs(first)<=Px(8)?first:abs(last)<=Px(8)?last:0;
					};
					::OffsetRect(&rect,align(w.left-rect.left,w.right-rect.right),
						align(w.top-rect.top,w.bottom-rect.bottom));
				}
				return TRUE;
			}
			break;
		case WM_EXITSIZEMOVE:
			if(moving && !full && !IsZoomed() && !bar.ManualDockOnly() && bar.m_pMainFrame->IsWindowVisible()) {
				CRect player;
				bar.m_pMainFrame->GetWindowRect(player);
				CPoint cursor;
				::GetCursorPos(&cursor);
				if(cursor.y>player.top && cursor.y<player.bottom &&
					(abs(cursor.x-player.left)<=Px(10) || abs(cursor.x-player.right)<=Px(10))) {
					bar.m_preferredDock=abs(cursor.x-player.left)<=Px(10)?AFX_IDW_DOCKBAR_LEFT:AFX_IDW_DOCKBAR_RIGHT;
					bar.m_pMainFrame->PostMessageW(WM_COMMAND,ID_PLWIN_DOCK);
				}
			}
			moving=false;
			break;
		case WM_DISPLAYCHANGE:
			if(full) FitMonitor();
			break;
		case WM_MOVE: case WM_SIZE: {
			auto result=CFrameWnd::WindowProc(msg,wp,lp);
			if(msg==WM_SIZE) { RecalcLayout(); Invalidate(FALSE); }
			Remember();
			return result;
		}
		case WM_ENDSESSION:
			if(wp) Save();
			break;
		case WM_SETFOCUS:
			if(bar.detached && bar.IsWindowVisible()) { bar.SetFocus(); return 0; }
			break;
		}
		return CFrameWnd::WindowProc(msg,wp,lp);
	}
};
