/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2026 see Authors.txt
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
#include "PPageInterface.h"
#include "DSUtil/SysVersion.h"
#include "controls/DarkTheme.h"
#include <ExtLib/ui/TreePropSheet/PropPageFrameDefault.h>

// CPPageInterface dialog

IMPLEMENT_DYNAMIC(CPPageInterface, CPPageLogo)
CPPageInterface::CPPageInterface(UINT id)
	: CPPageLogo(id), m_pageId(id)
{
}

CPPageInterface::~CPPageInterface()
{
}

void CPPageInterface::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);
	if (m_pageId == IDD_PREF_TIMELINE) {
		DDX_Control(pDX, IDC_COMBO2, m_seekBarText);
		DDX_Check(pDX, IDC_CHECK8, m_fUseTimeTooltip);
		DDX_Control(pDX, IDC_COMBO3, m_TimeTooltipPosition);
		DDX_Check(pDX, IDC_CHECK_PRV, m_fSmartSeek);
		DDX_Check(pDX, IDC_CHECK6, m_bSmartSeekOnline);
		DDX_Control(pDX, IDC_EDIT1, m_edSmartSeekSize);
		DDX_Control(pDX, IDC_COMBO4, m_SmartSeekVR);
		DDX_Check(pDX, IDC_CHECK_CHM, m_fChapterMarker);
		DDX_Check(pDX, IDC_CHECK_FLYBAR, m_fFlybar);
		DDX_Control(pDX, IDC_CONTROLS_SIZE_COMBO, m_cbToolbarSize);
		return;
	}
	if (m_pageId == IDD_PREF_PLAYLIST_APPEARANCE) {
		DDX_Control(pDX, IDC_EDIT2, m_edPlsFontPercent);
		return;
	}

	DDX_Control(pDX, IDC_CHECK3, m_UseDarkThemeCtrl);
	DDX_Slider(pDX, IDC_SLIDER1, m_nThemeBrightness);
	DDX_Slider(pDX, IDC_SLIDER2, m_nThemeRed);
	DDX_Slider(pDX, IDC_SLIDER3, m_nThemeGreen);
	DDX_Slider(pDX, IDC_SLIDER4, m_nThemeBlue);
	DDX_Control(pDX, IDC_CHECK4, m_chkDarkMenu);
	DDX_Control(pDX, IDC_CHECK5, m_chkDarkTitle);
	DDX_Control(pDX, IDC_CHECK_DARKDIALOGS, m_chkDarkDialogs);

	DDX_Control(pDX, IDC_SLIDER1, m_ThemeBrightnessCtrl);
	DDX_Control(pDX, IDC_SLIDER2, m_ThemeRedCtrl);
	DDX_Control(pDX, IDC_SLIDER3, m_ThemeGreenCtrl);
	DDX_Control(pDX, IDC_SLIDER4, m_ThemeBlueCtrl);
	DDX_Check(pDX, IDC_CHECK_WIN7, m_fUseWin7TaskBar);


}

BOOL CPPageInterface::OnInitDialog()
{
	__super::OnInitDialog();
	if (m_pageId == IDD_PREF_TIMELINE) {
		const auto& s = AfxGetAppSettings();
		m_seekBarText.AddString(ResStr(IDS_TEXTBAR_NOTHING));
		m_seekBarText.AddString(ResStr(IDS_TEXTBAR_FILENANE));
		m_seekBarText.AddString(ResStr(IDS_TEXTBAR_TITLE));
		m_seekBarText.AddString(ResStr(IDS_TEXTBAR_FULLPATH));
		CorrectComboListWidth(m_seekBarText);
		m_fUseTimeTooltip = s.fUseTimeTooltip;
		m_TimeTooltipPosition.AddString(ResStr(IDS_TIME_TOOLTIP_ABOVE));
		m_TimeTooltipPosition.AddString(ResStr(IDS_TIME_TOOLTIP_BELOW));
		m_TimeTooltipPosition.SetCurSel(s.nTimeTooltipPosition);
	
		m_fSmartSeek		= s.fSmartSeek;
		m_bSmartSeekOnline	= s.bSmartSeekOnline;
		m_edSmartSeekSize.SetRange(5, 30);
		m_edSmartSeekSize	= s.iSmartSeekSize;
		m_SmartSeekVR.AddString(L"EVR");
		m_SmartSeekVR.AddString(L"EVR-CP");
		m_SmartSeekVR.SetCurSel(s.iSmartSeekVR);
		// Use unused space below the existing controls, including localized templates.
		CRect labelRect(12, 163, 120, 175), comboRect(127, 161, 279, 237);
		MapDialogRect(&labelRect);
		MapDialogRect(&comboRect);
		m_previewIntervalLabel.Create(L"Preview interval:", WS_CHILD | WS_VISIBLE | SS_LEFT, labelRect, this);
		m_previewIntervalLabel.SetFont(GetFont());
		m_previewInterval.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, comboRect, this, IDC_PREVIEW_INTERVAL);
		m_previewInterval.SetFont(GetFont());
		const int intervals[] = {0, 250, 500, 1000, 2000, 3000, 5000, 10000};
		const LPCWSTR labels[] = {L"Frame (keyframe limited)", L"0.25 sec", L"0.5 sec", L"1 sec", L"2 sec", L"3 sec", L"5 sec", L"10 sec"};
		for (int i = 0; i < _countof(intervals); ++i) {
			const int index = m_previewInterval.AddString(labels[i]);
			if (index >= 0) {
				m_previewInterval.SetItemData(index, intervals[i]);
				if (intervals[i] == s.iPreviewIntervalMs) m_previewInterval.SetCurSel(index);
			}
		}
		m_previewInterval.EnableWindow(m_fSmartSeek);
		m_previewIntervalLabel.EnableWindow(m_fSmartSeek);
	
		m_fChapterMarker	= s.fChapterMarker;
		RevertPending();
		return TRUE;
	}
	if (m_pageId != IDD_PPAGEINTERFACE) { RevertPending(); return TRUE; }

	SetCursor(m_hWnd, IDC_COMBO1, IDC_HAND);
	CorrectCWndWidth(&m_UseDarkThemeCtrl);

	CAppSettings& s = AfxGetAppSettings();

	m_UseDarkThemeCtrl.SetCheck(s.bUseDarkTheme);
	m_nThemeBrightness		= m_nThemeBrightness_Old	= s.nThemeBrightness;
	m_nThemeRed				= m_nThemeRed_Old			= s.nThemeRed;
	m_nThemeGreen			= m_nThemeGreen_Old			= s.nThemeGreen;
	m_nThemeBlue			= m_nThemeBlue_Old			= s.nThemeBlue;
	m_chkDarkMenu.SetCheck(s.bDarkMenu);
	m_chkDarkTitle.SetCheck(s.bDarkTitle);
	m_chkDarkDialogs.SetCheck(s.bDarkDialogs);

	m_ThemeBrightnessCtrl.SetRange	(0, 100, TRUE);
	m_ThemeRedCtrl.SetRange			(0, 255, TRUE);
	m_ThemeGreenCtrl.SetRange		(0, 255, TRUE);
	m_ThemeBlueCtrl.SetRange		(0, 255, TRUE);

	// Owner-draw the theme sliders deterministically. Relying on NM_CUSTOMDRAW left the active
	// slider's background unpainted (white) on some repaints and didn't refresh the others; the
	// subclass always fills the themed background, so all four stay consistent.
	DarkTheme::MakeTrackbarOwnerDrawn(m_ThemeBrightnessCtrl.GetSafeHwnd(), true);
	DarkTheme::MakeTrackbarOwnerDrawn(m_ThemeRedCtrl.GetSafeHwnd(), true);
	DarkTheme::MakeTrackbarOwnerDrawn(m_ThemeGreenCtrl.GetSafeHwnd(), true);
	DarkTheme::MakeTrackbarOwnerDrawn(m_ThemeBlueCtrl.GetSafeHwnd(), true);
	DarkTheme::CommitThemeColors(); // initial snapshot for the sliders

	m_clrFaceABGR			= m_clrFaceABGR_Old			= s.clrFaceABGR;
	m_clrOutlineABGR		= m_clrOutlineABGR_Old		= s.clrOutlineABGR;
	m_fUseWin7TaskBar		= s.fUseWin7TaskBar;

	EnableToolTips(TRUE);


	if (!SysVersion::IsWin10v1809orLater()) {
		m_chkDarkTitle.EnableWindow(FALSE);
		m_chkDarkDialogs.EnableWindow(FALSE);
	}

	UpdateData(FALSE);

	CreateToolTip();

	return TRUE;
}

void CPPageInterface::PreviewPlaylist()
{
	const auto& s=AfxGetAppSettings();
	auto& current=AfxGetMainFrame()->m_wndPlaylistBar;
	Preview(IDC_COMBO1,[colors=s.playlistColors,flags=current.displayFlags,layout=current.galleryLayout,
		all=current.allTabs,source=s.showPlaylistSource,filtered=current.filteredTabs,
		pin=s.playlistPinned,opacity=s.playlistOpacity,view=s.playlistView,width=s.playlistWidth,font=s.iPlsFontPercent,
		step=s.thumbnailStep,textStep=s.playlistTextStep,info=s.playlistInfo,columns=s.playlistColumns,header=s.playlistHeader,
		autoText=s.autoPlaylistText,zoom=s.zoomToText,lo=s.zoomMin,hi=s.zoomMax,
		tips=s.bShowPlaylistTooltip,search=s.bShowPlaylistSearchBar] {
		auto& settings=AfxGetAppSettings();
		settings.playlistColors=colors;
		settings.playlistView=view; settings.playlistWidth=width; settings.iPlsFontPercent=font;
		settings.thumbnailStep=step; settings.playlistTextStep=textStep;
		settings.playlistColumns=columns;
		settings.playlistInfo=info; settings.playlistHeader=header;
		settings.autoPlaylistText=autoText; settings.zoomToText=zoom;
		settings.zoomMin=lo; settings.zoomMax=hi;
		auto& bar=AfxGetMainFrame()->m_wndPlaylistBar;
		settings.playlistPinned=pin;
		settings.playlistOpacity=opacity;
		bar.displayFlags=flags;
		bar.galleryLayout=layout;
		bar.filteredTabs=filtered;
		bar.allTabs=all;
		bar.searchAll.Invalidate(FALSE);
		settings.showPlaylistSource=source;
		bar.SavePresentation();
		bar.ApplyFloatingAppearance();
		bar.SetPlaylistDisplayOptions(tips,search);
		bar.SearchChanged();
		bar.ApplyPlaylistView();
	});
}

void CPPageInterface::SyncPlaylistDisplay()
{
	if (!GetSafeHwnd() || m_pageId != IDD_PREF_PLAYLIST_APPEARANCE) return;
	const auto& s = AfxGetAppSettings();
	if (!SendDlgItemMessage(IDC_COMBO1, CB_GETCOUNT)) {
		for (auto name : CPlayerPlaylistBar::ViewNames)
			SendDlgItemMessage(IDC_COMBO1, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
	}
	SendDlgItemMessage(IDC_COMBO1, CB_SETCURSEL, s.playlistView);
	const int width=CPlayerPlaylistBar::ViewWidth();
	SetDlgItemInt(IDC_PL_SIZE,width);
	auto& bar=AfxGetMainFrame()->m_wndPlaylistBar;
	if(!SendDlgItemMessage(IDC_GALLERY_LAYOUT,CB_GETCOUNT)) {
		for(auto name : {L"Vertical list",L"Horizontal strip",L"Justified grid"})
			SendDlgItemMessage(IDC_GALLERY_LAYOUT,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
	}
	SendDlgItemMessage(IDC_GALLERY_LAYOUT,CB_SETCURSEL,bar.galleryLayout);
	for(int i=0;i<7;++i) CheckDlgButton(IDC_GALLERY_ONLY+i,(bar.displayFlags>>i)&1);
	CheckDlgButton(IDC_GALLERY_PIN,s.playlistPinned);
	CheckDlgButton(IDC_GALLERY_ALL,bar.allTabs);
	CheckDlgButton(IDC_GALLERY_SOURCE,s.showPlaylistSource);
	for(int i=0;i<CAppSettings::InkCount;++i)
		if(auto button=GetDlgItem(IDC_PL_COLOR0+i)) button->Invalidate(FALSE);
	for(int i=0;i<CPlayerPlaylistBar::FIELD_COUNT;++i) {
		CheckDlgButton(IDC_TEXT_COL0+i,(s.playlistColumns>>i)&1);
		GetDlgItem(IDC_TEXT_COL0+i)->EnableWindow(s.playlistColumns!=(1<<i));
	}
	CheckDlgButton(IDC_GALLERY_FILTER,bar.filteredTabs);
	SendDlgItemMessage(IDC_GALLERY_OPACITY,TBM_SETRANGE,TRUE,MAKELONG(20,100));
	SendDlgItemMessage(IDC_GALLERY_OPACITY,TBM_SETPOS,TRUE,s.playlistOpacity);
	CheckDlgButton(IDC_NX_AUTO_TEXT,s.autoPlaylistText);
	CheckDlgButton(IDC_NX_ZOOM_SWITCH,s.zoomToText);
	SetDlgItemInt(IDC_NX_AUTO_MIN,s.zoomMin);
	SetDlgItemInt(IDC_NX_AUTO_MAX,s.zoomMax);
	SetDlgItemInt(IDC_PL_STEP,s.thumbnailStep);
	SetDlgItemInt(IDC_PL_FONTSTEP,s.playlistTextStep);
	SetDlgItemInt(IDC_EDIT2,s.iPlsFontPercent);
	SendDlgItemMessage(IDC_PL_SLIDE,TBM_SETRANGE,TRUE,MAKELONG(s.zoomToText?47:48,1024));
	SendDlgItemMessage(IDC_PL_FONTSLIDE,TBM_SETRANGE,TRUE,MAKELONG(50,250));
	SendDlgItemMessage(IDC_PL_SLIDE,TBM_SETPOS,TRUE,(!s.playlistView && s.zoomToText)?47:width);
	SendDlgItemMessage(IDC_PL_FONTSLIDE,TBM_SETPOS,TRUE,s.iPlsFontPercent);
	CheckDlgButton(IDC_PL_HEADER,s.playlistHeader);
	for(int i=0;i<8;++i) CheckDlgButton(IDC_PL_INFO0+i,(s.playlistInfo>>i)&1);
	CheckDlgButton(IDC_CHECK1, s.bShowPlaylistTooltip ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_CHECK2, s.bShowPlaylistSearchBar ? BST_CHECKED : BST_UNCHECKED);
}

static COLORREF PlaylistSwatch(int slot)
{
	const auto& s=AfxGetAppSettings();
	const COLORREF defaults[]={s.bUseDarkTheme?RGB(185,185,185):RGB(0,0,0),
		s.bUseDarkTheme?RGB(168,175,184):RGB(90,95,101),RGB(255,255,255),
		s.bUseDarkTheme?RGB(170,131,230):RGB(255,0,0),
		s.bUseDarkTheme?RGB(220,210,235):RGB(0,0,0),RGB(177,91,255)};
	return s.PlaylistColor(slot,defaults[slot]);
}

BOOL CPPageInterface::OnCommand(WPARAM w, LPARAM l)
{
	if (m_pageId==IDD_PREF_PLAYLIST_APPEARANCE && l) {
		auto& s=AfxGetAppSettings();
		const int id=LOWORD(w);
		auto& bar=AfxGetMainFrame()->m_wndPlaylistBar;
		if(HIWORD(w)==BN_CLICKED && id>=IDC_PL_COLOR0 && id<=IDC_PL_COLOR_RESET) {
			if(id==IDC_PL_COLOR_RESET) {
				PreviewPlaylist();
				s.playlistColors.fill(-1);
			} else {
				const int slot=id-IDC_PL_COLOR0;
				CColorDialog picker(PlaylistSwatch(slot),CC_FULLOPEN|CC_RGBINIT,this);
				if(picker.DoModal()!=IDOK) return TRUE;
				PreviewPlaylist();
				s.playlistColors[slot]=int(picker.GetColor());
			}
			SyncPlaylistDisplay();
			bar.RedrawWindow(nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
			return TRUE;
		}
		if(id>=IDC_TEXT_COL0 && id<IDC_TEXT_COL0+CPlayerPlaylistBar::FIELD_COUNT && HIWORD(w)==BN_CLICKED) {
			PreviewPlaylist();
			const int mask=s.playlistColumns^(1<<(id-IDC_TEXT_COL0));
			if(mask) s.playlistColumns=mask;
			bar.ApplyPlaylistView();
			return TRUE;
		}
		if((id==IDC_GALLERY_LAYOUT && HIWORD(w)==CBN_SELCHANGE) ||
			(id>=IDC_GALLERY_ONLY && id<=IDC_GALLERY_SOURCE && HIWORD(w)==BN_CLICKED)) {
			PreviewPlaylist();
			if(id==IDC_GALLERY_LAYOUT) bar.galleryLayout=(int)SendDlgItemMessage(id,CB_GETCURSEL);
			else if(id==IDC_GALLERY_PIN) {
				s.playlistPinned=IsDlgButtonChecked(id);
				bar.ApplyFloatingAppearance();
			} else if(id==IDC_GALLERY_ALL) {
				bar.allTabs=!!IsDlgButtonChecked(id);
				bar.searchAll.Invalidate(FALSE);
			} else if(id==IDC_GALLERY_SOURCE) s.showPlaylistSource=IsDlgButtonChecked(id);
			else if(id==IDC_GALLERY_FILTER) bar.filteredTabs=!!IsDlgButtonChecked(id);
			else bar.displayFlags^=1<<(id-IDC_GALLERY_ONLY);
			bar.SavePresentation();
			bar.SearchChanged();
			bar.ApplyPlaylistView();
			return TRUE;
		}
		if(HIWORD(w)==BN_CLICKED && (id==IDC_NX_AUTO_TEXT || id==IDC_NX_ZOOM_SWITCH)) {
			PreviewPlaylist();
			s.autoPlaylistText=IsDlgButtonChecked(IDC_NX_AUTO_TEXT);
			s.zoomToText=IsDlgButtonChecked(IDC_NX_ZOOM_SWITCH);
			if(id==IDC_NX_AUTO_TEXT) bar.ZoomText();
			bar.ApplyPlaylistView(); return TRUE;
		}
		if(HIWORD(w)==BN_CLICKED && (id==IDC_PL_HEADER || id==IDC_PL_RESET || (id>=IDC_PL_INFO0 && id<=IDC_PL_INFO7))) {
			PreviewPlaylist();
			if(id==IDC_PL_HEADER) s.playlistHeader=IsDlgButtonChecked(id);
			else if(id==IDC_PL_RESET) {
				s.playlistView=4; s.playlistWidth=128; s.iPlsFontPercent=100;
				s.thumbnailStep=8; s.playlistTextStep=5;
			} else s.playlistInfo^=1<<(id-IDC_PL_INFO0);
			bar.ApplyPlaylistView(); return TRUE;
		}
		if((HIWORD(w)==EN_KILLFOCUS || HIWORD(w)==EN_CHANGE) && (id==IDC_PL_SIZE || id==IDC_EDIT2 || id==IDC_PL_STEP ||
			id==IDC_PL_FONTSTEP || id==IDC_NX_AUTO_MIN || id==IDC_NX_AUTO_MAX)) {
			if(HIWORD(w)==EN_CHANGE) {
				if(::GetFocus()==reinterpret_cast<HWND>(l)) SetModified();
				return TRUE;
			}
			BOOL ok=FALSE; const int value=(int)GetDlgItemInt(id,&ok,FALSE);
			if(ok) {
				const int old=id==IDC_PL_SIZE?bar.ViewWidth():id==IDC_EDIT2?s.iPlsFontPercent:id==IDC_PL_STEP?s.thumbnailStep:
					id==IDC_PL_FONTSTEP?s.playlistTextStep:id==IDC_NX_AUTO_MIN?s.zoomMin:s.zoomMax;
				if(old==value) return TRUE;
				PreviewPlaylist();
				if(id==IDC_NX_AUTO_MIN || id==IDC_NX_AUTO_MAX) {
					if(id==IDC_NX_AUTO_MIN) s.zoomMin=std::clamp(value,50,s.zoomMax);
					else s.zoomMax=std::clamp(value,s.zoomMin,250);
					bar.ZoomText();
				} else if(id==IDC_PL_SIZE && value!=CPlayerPlaylistBar::ViewWidth()) {
					s.playlistWidth=std::clamp(value,48,1024); s.playlistView=4; bar.ZoomText();
				} else if(id==IDC_EDIT2) s.iPlsFontPercent=std::clamp(value,50,250);
				else if(id==IDC_PL_STEP) s.thumbnailStep=std::clamp(value,1,64);
				else if(id==IDC_PL_FONTSTEP) s.playlistTextStep=std::clamp(value,1,50);
			}
			bar.ApplyPlaylistView(); return TRUE;
		}
	}
	if (m_pageId == IDD_PREF_PLAYLIST_APPEARANCE && l && LOWORD(w)==IDC_COMBO1 && HIWORD(w)==CBN_SELCHANGE) {
		PreviewPlaylist();
		AfxGetMainFrame()->m_wndPlaylistBar.SetPlaylistView((int)SendDlgItemMessage(IDC_COMBO1, CB_GETCURSEL));
		return TRUE;
	}
	if (m_pageId == IDD_PREF_PLAYLIST_APPEARANCE && l && HIWORD(w) == BN_CLICKED
		&& (LOWORD(w) == IDC_CHECK1 || LOWORD(w) == IDC_CHECK2)) {
		PreviewPlaylist();
		AfxGetMainFrame()->m_wndPlaylistBar.SetPlaylistDisplayOptions(
			IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED, IsDlgButtonChecked(IDC_CHECK2) == BST_CHECKED);
		return TRUE;
	}
	return CPPageBase::OnCommand(w, l);
}

void CPPageInterface::RevertPending()
{
	if (!GetSafeHwnd()) return;
	const auto& s = AfxGetAppSettings();
	if (m_pageId == IDD_PREF_TIMELINE) {
		m_fFlybar = s.fFlybar;
		m_cbToolbarSize.ResetContent();
		for (unsigned i = 12; i <= 64; i += 4) {
			const int row = m_cbToolbarSize.AddString(std::to_wstring(i).c_str());
			if (row >= 0) {
				m_cbToolbarSize.SetItemData(row, i);
				if (i == s.iToolbarSize) m_cbToolbarSize.SetCurSel(row);
			}
		}
		m_seekBarText.SetCurSel(s.iSeekBarTextStyle);
		if (m_seekBarText.GetCurSel() == CB_ERR) m_seekBarText.SetCurSel(TEXTBAR_TITLE);
		m_fUseTimeTooltip = s.fUseTimeTooltip;
		m_TimeTooltipPosition.SetCurSel(s.nTimeTooltipPosition);
		m_fSmartSeek = s.fSmartSeek;
		m_bSmartSeekOnline = s.bSmartSeekOnline;
		m_edSmartSeekSize = s.iSmartSeekSize;
		m_SmartSeekVR.SetCurSel(s.iSmartSeekVR);
		for (int i = 0; i < m_previewInterval.GetCount(); ++i) {
			if (m_previewInterval.GetItemData(i) == static_cast<DWORD_PTR>(s.iPreviewIntervalMs)) m_previewInterval.SetCurSel(i);
		}
		m_fChapterMarker = s.fChapterMarker;
		UpdateData(FALSE);
		OnUsePreview();
	} else if (m_pageId == IDD_PREF_PLAYLIST_APPEARANCE) {
		m_edPlsFontPercent.SetRange(50, 250);
		m_edPlsFontPercent = s.iPlsFontPercent;
		SyncPlaylistDisplay();
	} else if (m_pageId == IDD_PPAGEINTERFACE) {
		OnCancel();
		CPPageLogo::RevertPending();
		m_UseDarkThemeCtrl.SetCheck(s.bUseDarkTheme);
		m_chkDarkMenu.SetCheck(s.bDarkMenu);
		m_chkDarkTitle.SetCheck(s.bDarkTitle);
		m_chkDarkDialogs.SetCheck(s.bDarkDialogs);
		m_fUseWin7TaskBar = s.fUseWin7TaskBar;
		m_nThemeBrightness = m_nThemeBrightness_Old;
		m_nThemeRed = m_nThemeRed_Old;
		m_nThemeGreen = m_nThemeGreen_Old;
		m_nThemeBlue = m_nThemeBlue_Old;
		m_clrFaceABGR = m_clrFaceABGR_Old;
		m_clrOutlineABGR = m_clrOutlineABGR_Old;
		DarkTheme::CommitThemeColors();
		if (DarkTheme::IsActive()) {
			TreePropSheet::CPropPageFrameDefault::s_clrFace = DarkTheme::FaceColor();
			DarkTheme::RefreshColors(::GetAncestor(GetSafeHwnd(), GA_ROOT));
		}
		Invalidate();
	} else return;
	UpdateData(FALSE);
	SetModified(FALSE);
}

BOOL CPPageInterface::OnApply()
{
	if (!UpdateData()) return FALSE;
	if (m_pageId != IDD_PPAGEINTERFACE) {
		auto& s = AfxGetAppSettings();
		auto pFrame = AfxGetMainFrame();
		if (m_pageId == IDD_PREF_TIMELINE) {
			s.fFlybar = !!m_fFlybar;
			if (m_cbToolbarSize.GetCurSel() != CB_ERR) {
				const int toolbarSize = static_cast<int>(GetCurItemData(m_cbToolbarSize));
				if (s.iToolbarSize != toolbarSize) {
					s.iToolbarSize = toolbarSize;
					pFrame->m_wndToolBar.ScaleToolbar();
					pFrame->RecalcLayout();
					pFrame->m_wndFlyBar.UpdateButtonImages();
					pFrame->m_OSD.UpdateButtonImages();
				}
			}
			if (s.fFlybar && !pFrame->m_wndFlyBar) pFrame->CreateFlyBar();
			else if (!s.fFlybar && pFrame->m_wndFlyBar) pFrame->DestroyFlyBar();
			s.iSeekBarTextStyle = m_seekBarText.GetCurSel();
			s.fUseTimeTooltip		= !!m_fUseTimeTooltip;
			s.nTimeTooltipPosition	= m_TimeTooltipPosition.GetCurSel();
		
			s.fSmartSeek			= !!m_fSmartSeek;
			s.bSmartSeekOnline		= !!m_bSmartSeekOnline;
			s.iSmartSeekSize		= m_edSmartSeekSize;
			s.iSmartSeekVR	= m_SmartSeekVR.GetCurSel();
			if (m_previewInterval.GetCurSel() != CB_ERR) s.iPreviewIntervalMs = static_cast<int>(m_previewInterval.GetItemData(m_previewInterval.GetCurSel()));
			if (!s.fSmartSeek) pFrame->PreviewWindowHide();
		
			s.fChapterMarker		= !!m_fChapterMarker;
			pFrame->m_wndPreView.SetRelativeSize(s.iSmartSeekSize);
		} else if (m_pageId == IDD_PREF_PLAYLIST_APPEARANCE) {
			if (s.iPlsFontPercent != m_edPlsFontPercent) {
				s.iPlsFontPercent = m_edPlsFontPercent;
				pFrame->m_wndPlaylistBar.ScaleFont();
			}
		}
		return CPPageBase::OnApply();
	}

	CAppSettings& s = AfxGetAppSettings();

	s.clrFaceABGR			= m_clrFaceABGR;
	s.clrOutlineABGR		= m_clrOutlineABGR;
	s.nThemeBrightness		= m_nThemeBrightness;
	s.nThemeRed				= m_nThemeRed;
	s.nThemeGreen			= m_nThemeGreen;
	s.nThemeBlue			= m_nThemeBlue;

	ApplyOSDTransparent();

	auto pFrame			= AfxGetMainFrame();
	BOOL bUseDarkTheme	= s.bUseDarkTheme;
	s.bUseDarkTheme	= !!m_UseDarkThemeCtrl.GetCheck();
	if (::IsWindow(pFrame->m_hWnd_toolbar) && (s.bUseDarkTheme != !!bUseDarkTheme)) {
		::PostMessageW(pFrame->m_hWnd_toolbar, WM_SIZE, s.nLastWindowType, MAKELPARAM(s.szLastWindowSize.cx, s.szLastWindowSize.cx));
		::PostMessageW(pFrame->m_hWnd,         WM_SIZE, s.nLastWindowType, MAKELPARAM(s.szLastWindowSize.cx, s.szLastWindowSize.cy));
	}
	s.bDarkMenu = !!m_chkDarkMenu.GetCheck();
	s.bDarkTitle = !!m_chkDarkTitle.GetCheck();
	const bool bDarkDialogs = s.bDarkDialogs;
	s.bDarkDialogs = !!m_chkDarkDialogs.GetCheck();

	// If either toggle that decides the dialog theme changed while the Options dialog is still
	// open, re-theme the whole property sheet so it doesn't end up a mix of light and dark
	// controls. GA_ROOT gives the sheet's top-level window (the pages live under it).
	if (!!s.bUseDarkTheme != !!bUseDarkTheme || s.bDarkDialogs != bDarkDialogs) {
		TreePropSheet::CPropPageFrameDefault::s_bDarkMode = DarkTheme::IsActive();
		TreePropSheet::CPropPageFrameDefault::s_clrFace   = DarkTheme::FaceColor();
		TreePropSheet::CPropPageFrameDefault::s_clrText   = DarkTheme::TextColor();
		DarkTheme::RefreshTheme(::GetAncestor(GetSafeHwnd(), GA_ROOT));
	}

	s.fUseWin7TaskBar		= !!m_fUseWin7TaskBar;

	pFrame->CreateThumbnailToolbar();
	pFrame->UpdateThumbarButton();
	pFrame->UpdateThumbnailClip();
	pFrame->SetAudioPicture();


	// Update every docking bar's dark-frame flag (not just the playlist bar) so the Shader Editor,
	// Capture, Navigation and Subresync bar frames follow the theme toggle too, then repaint them.
	for (const auto& pDockingBar : pFrame->m_dockingbars) {
		pDockingBar->m_bUseDarkTheme = (pDockingBar == &pFrame->m_wndPlaylistBar) ? s.bUseDarkTheme : DarkTheme::IsActive();
		// The frame flag above doesn't reach what the bar hosts: the Shader editor and Capture
		// dialogs and the Subresync list are created once at startup and themed then, so a dialog
		// created with the option off stayed light inside a dark frame after turning it on (and the
		// list stayed dark after turning it off). Re-apply or strip to match.
		if (auto* pPlayerBar = dynamic_cast<CPlayerBar*>(pDockingBar)) {
			pPlayerBar->RefreshDarkTheme();
		}
		if (pDockingBar->IsWindowVisible()) {
			pDockingBar->SendMessageW(WM_NCPAINT, 1, NULL);
			pDockingBar->RedrawWindow(nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE);
			pDockingBar->Invalidate();
		}
	}
	pFrame->SetColor();
	pFrame->SetColorTitle();

	pFrame->ResetMenu();
	pFrame->m_wndStatusBar.SetMenu();
	pFrame->Invalidate();

	m_nThemeBrightness_Old	= s.nThemeBrightness;
	m_nThemeRed_Old			= s.nThemeRed;
	m_nThemeGreen_Old		= s.nThemeGreen;
	m_nThemeBlue_Old		= s.nThemeBlue;

	m_clrFaceABGR_Old		= s.clrFaceABGR;
	m_clrOutlineABGR_Old	= s.clrOutlineABGR;

	return __super::OnApply();
}

void CPPageInterface::OnCancel()
{
	if (m_pageId != IDD_PPAGEINTERFACE) { CPPageBase::OnCancel(); return; }
	CAppSettings& s = AfxGetAppSettings();

	s.nThemeBrightness	= m_nThemeBrightness_Old;
	s.nThemeRed			= m_nThemeRed_Old;
	s.nThemeGreen		= m_nThemeGreen_Old;
	s.nThemeBlue		= m_nThemeBlue_Old;

	s.clrFaceABGR		= m_clrFaceABGR_Old;
	s.clrOutlineABGR	= m_clrOutlineABGR_Old;

	OnThemeChange();
	ApplyOSDTransparent();
}

void CPPageInterface::ApplyOSDTransparent()
{
	auto pFrame = AfxGetMainFrame();
	if (pFrame->m_OSD) {
		CAppSettings& s = AfxGetAppSettings();

		pFrame->m_OSD.SetLayeredWindowAttributes(RGB(255, 0, 255), 255 - s.nOSDTransparent, LWA_ALPHA | LWA_COLORKEY);
		pFrame->m_OSD.ClearMessage();
	}
}

void CPPageInterface::OnThemeChange()
{
	const auto pFrame = AfxGetMainFrame();

	pFrame->SetColor();
	pFrame->SetColorTitle();

	if (::IsWindow(pFrame->m_hWnd_toolbar)) {
		::PostMessageW(pFrame->m_hWnd_toolbar, WM_SIZE, SIZE_RESTORED, MAKELPARAM(320, 240));
	}
	if (pFrame->m_wndPlaylistBar.IsWindowVisible()) {
		pFrame->m_wndPlaylistBar.SendMessageW(WM_NCPAINT, 1, NULL);
		pFrame->m_wndPlaylistBar.RedrawWindow(nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE);
	}

	if (AfxGetAppSettings().bUseDarkTheme && AfxGetAppSettings().bDarkMenu) {
		pFrame->SetColorMenu();
	}

	pFrame->Invalidate();
	pFrame->m_wndPlaylistBar.Invalidate();

	// OnThemeChange runs on every slider tick to keep the player live. The Options sheet is
	// re-tinted separately, when the drag ends (see OnHScroll), because repainting its standard
	// controls on every tick flickers (they aren't double-buffered like the player's).
}

BEGIN_MESSAGE_MAP(CPPageInterface, CPPageLogo)
	ON_UPDATE_COMMAND_UI(IDC_CHECK3, OnUpdateCheck3)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_PL_COLOR0, OnCustomDrawBtns)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_PL_COLOR1, OnCustomDrawBtns)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_PL_COLOR2, OnCustomDrawBtns)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_PL_COLOR3, OnCustomDrawBtns)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_PL_COLOR4, OnCustomDrawBtns)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_PL_COLOR5, OnCustomDrawBtns)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_BUTTON_CLRFACE, OnCustomDrawBtns)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_BUTTON_CLROUTLINE, OnCustomDrawBtns)
	ON_BN_CLICKED(IDC_BUTTON_CLRFACE, OnClickClrFace)
	ON_BN_CLICKED(IDC_BUTTON_CLROUTLINE, OnClickClrOutline)
	ON_BN_CLICKED(IDC_BUTTON_CLRDEFAULT, OnClickClrDefault)
	ON_BN_CLICKED(IDC_CHECK8, OnUseTimeTooltipClicked)
	ON_BN_CLICKED(IDC_CHECK_PRV, OnUsePreview)
	ON_CBN_SELCHANGE(IDC_PREVIEW_INTERVAL, OnPreviewIntervalChanged)
	ON_BN_CLICKED(IDC_CHECK_WIN7, OnUseWin7TaskBar)
	ON_UPDATE_COMMAND_UI(IDC_SLIDER1, OnUpdateThemeBrightness)
	ON_UPDATE_COMMAND_UI(IDC_SLIDER2, OnUpdateThemeRed)
	ON_UPDATE_COMMAND_UI(IDC_SLIDER3, OnUpdateThemeGreen)
	ON_UPDATE_COMMAND_UI(IDC_SLIDER4, OnUpdateThemeBlue)
	ON_WM_HSCROLL()
END_MESSAGE_MAP()

// CPPageInterface message handlers

void CPPageInterface::OnUpdateCheck3(CCmdUI* pCmdUI)
{
	BOOL bUseDarkTheme = m_UseDarkThemeCtrl.GetCheck();
	GetDlgItem(IDC_STATIC1)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_STATIC2)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_STATIC3)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_STATIC4)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_STATIC5)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_BUTTON_CLRFACE)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_BUTTON_CLROUTLINE)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_BUTTON_CLRDEFAULT)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_STATIC_CLRFACE)->EnableWindow(bUseDarkTheme);
	GetDlgItem(IDC_STATIC_CLROUTLINE)->EnableWindow(bUseDarkTheme);
	m_chkDarkMenu.EnableWindow(bUseDarkTheme);
	if (SysVersion::IsWin10v1809orLater()) {
		m_chkDarkTitle.EnableWindow(bUseDarkTheme);
		m_chkDarkDialogs.EnableWindow(bUseDarkTheme);
	}
}

void CPPageInterface::OnClickClrDefault()
{
	CAppSettings& s = AfxGetAppSettings();

	m_clrFaceABGR = 0x00ffffff;
	m_clrOutlineABGR = 0x00868686;
	GetDlgItem(IDC_BUTTON_CLRFACE)->Invalidate();
	GetDlgItem(IDC_BUTTON_CLROUTLINE)->Invalidate();
	PostMessageW(WM_COMMAND, IDC_CHECK3);

	s.nThemeBrightness		= m_nThemeBrightness	= 15;
	s.nThemeRed				= m_nThemeRed			= 255;
	s.nThemeGreen			= m_nThemeGreen			= 255;
	s.nThemeBlue			= m_nThemeBlue			= 255;

	OnThemeChange();



	UpdateData(FALSE);
	SetModified();

	// Reset is a one-shot (not a drag), so re-tint the Options sheet to the default colours here.
	if (DarkTheme::IsActive()) {
		DarkTheme::CommitThemeColors();
		if (HWND hSheet = ::GetAncestor(GetSafeHwnd(), GA_ROOT)) {
			TreePropSheet::CPropPageFrameDefault::s_clrFace = DarkTheme::FaceColor();
			DarkTheme::RefreshColors(hSheet);
		}
		m_ThemeBrightnessCtrl.Invalidate();
		m_ThemeRedCtrl.Invalidate();
		m_ThemeGreenCtrl.Invalidate();
		m_ThemeBlueCtrl.Invalidate();
	}
}

void CPPageInterface::OnClickClrFace()
{
	CColorDialog clrpicker;
	clrpicker.m_cc.Flags |= CC_FULLOPEN | CC_RGBINIT;
	clrpicker.m_cc.rgbResult = m_clrFaceABGR;

	if (clrpicker.DoModal() == IDOK) {
		if (m_clrFaceABGR != clrpicker.GetColor()) {
			UpdateData(FALSE);
			PostMessageW(WM_COMMAND, IDC_CHECK3);
		}
		m_clrFaceABGR = clrpicker.GetColor();
	}
}

void CPPageInterface::OnClickClrOutline()
{
	CColorDialog clrpicker;
	clrpicker.m_cc.Flags |= CC_FULLOPEN | CC_RGBINIT;
	clrpicker.m_cc.rgbResult = m_clrOutlineABGR;

	if (clrpicker.DoModal() == IDOK) {
		if (m_clrOutlineABGR != clrpicker.GetColor()) {
			UpdateData(FALSE);
			PostMessageW(WM_COMMAND, IDC_CHECK3);
		}
		m_clrOutlineABGR = clrpicker.GetColor();
	}
}

void CPPageInterface::OnCustomDrawBtns(NMHDR *pNMHDR, LRESULT *pResult)
{
	LPNMCUSTOMDRAW pNMCD = reinterpret_cast<LPNMCUSTOMDRAW>(pNMHDR);
	*pResult = CDRF_DODEFAULT;

	if (pNMCD->dwDrawStage == CDDS_PREPAINT) {
		const int slot=int(pNMHDR->idFrom)-IDC_PL_COLOR0;
		const bool swatch=slot>=0 && slot<CAppSettings::InkCount;
		if (swatch || pNMCD->dwItemSpec == IDC_BUTTON_CLRFACE || pNMCD->dwItemSpec == IDC_BUTTON_CLROUTLINE) {
			CDC dc;
			dc.Attach(pNMCD->hdc);
			CRect r;
			CopyRect(&r,&pNMCD->rc);
			const bool bDark = DarkTheme::IsActive();
			CPen penFrEnabled (PS_SOLID, 0, bDark ? DarkTheme::CtrlBorderColor() : GetSysColor(COLOR_BTNTEXT));
			CPen penFrDisabled (PS_SOLID, 0, bDark ? DarkTheme::CtrlBorderColor() : GetSysColor(COLOR_BTNSHADOW));
			CPen *penOld = dc.SelectObject(&penFrEnabled);
			CBrush brBack(bDark ? DarkTheme::FaceColor() : GetSysColor(COLOR_3DFACE));
			CBrush* pOldBrush = dc.SelectObject(&brBack);
			if (bDark) {
				dc.FillSolidRect(&r, DarkTheme::FaceColor()); // avoid a light ring around the rounded swatch
			}

			if (CDIS_HOT == pNMCD->uItemState || CDIS_HOT + CDIS_FOCUS == pNMCD->uItemState || CDIS_DISABLED == pNMCD->uItemState) {
				dc.SelectObject(&penFrDisabled);
			}

			dc.RoundRect(r.left, r.top, r.right, r.bottom, 6, 4);
			r.DeflateRect(2,2,2,2);
			if(swatch) {
				dc.FillSolidRect(&r,PlaylistSwatch(slot));
				if(pNMCD->uItemState&CDIS_FOCUS) dc.DrawFocusRect(r);
			} else if (pNMCD->dwItemSpec == IDC_BUTTON_CLRFACE) {
				dc.FillSolidRect(&r, m_clrFaceABGR);
			}
			else if (pNMCD->dwItemSpec == IDC_BUTTON_CLROUTLINE) {
				dc.FillSolidRect(&r, m_clrOutlineABGR);
			}

			dc.SelectObject(penOld);
			dc.SelectObject(pOldBrush);
			dc.Detach();

			*pResult = CDRF_SKIPDEFAULT;
		}
	}
}

void CPPageInterface::OnUseWin7TaskBar()
{
	SetModified();
}

void CPPageInterface::OnUseTimeTooltipClicked()
{
	m_TimeTooltipPosition.EnableWindow(IsDlgButtonChecked(IDC_CHECK8));

	SetModified();
}

void CPPageInterface::OnPreviewIntervalChanged()
{
	SetModified();
}

void CPPageInterface::OnUsePreview()
{
	UpdateData();

	GetDlgItem(IDC_CHECK8)->EnableWindow(!m_fSmartSeek);
	GetDlgItem(IDC_COMBO3)->EnableWindow(!m_fSmartSeek && m_fUseTimeTooltip);

	GetDlgItem(IDC_STATIC6)->EnableWindow(m_fSmartSeek);
	GetDlgItem(IDC_EDIT1)->EnableWindow(m_fSmartSeek);
	GetDlgItem(IDC_STATIC7)->EnableWindow(m_fSmartSeek);
	m_SmartSeekVR.EnableWindow(m_fSmartSeek);
	GetDlgItem(IDC_CHECK6)->EnableWindow(m_fSmartSeek);
	m_previewInterval.EnableWindow(m_fSmartSeek);
	m_previewIntervalLabel.EnableWindow(m_fSmartSeek);

	SetModified();
}

void CPPageInterface::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	CAppSettings& s = AfxGetAppSettings();

	if(m_pageId==IDD_PREF_PLAYLIST_APPEARANCE && pScrollBar) {
		const int id=pScrollBar->GetDlgCtrlID();
		PreviewPlaylist();
		if(id==IDC_GALLERY_OPACITY) {
			s.playlistOpacity=(int)SendDlgItemMessage(id,TBM_GETPOS);
			AfxGetMainFrame()->m_wndPlaylistBar.ApplyFloatingAppearance();
			return;
		}
		if(id==IDC_PL_SLIDE) {
			const int width=(int)SendDlgItemMessage(id,TBM_GETPOS);
			s.playlistView=(width<48 && s.zoomToText)?0:4;
			s.playlistWidth=std::max(48,width);
			CPlayerPlaylistBar::ZoomText();
		} else if(id==IDC_PL_FONTSLIDE) s.iPlsFontPercent=(int)SendDlgItemMessage(id,TBM_GETPOS);
		else return;
		AfxGetMainFrame()->m_wndPlaylistBar.ApplyPlaylistView();
		return;
	}
	if (!pScrollBar) return;
	if (*pScrollBar == m_ThemeBrightnessCtrl) {
		UpdateData();
		s.nThemeBrightness	= m_nThemeBrightness;
		OnThemeChange();
	}
	else if (*pScrollBar == m_ThemeRedCtrl) {
		UpdateData();
		s.nThemeRed			= m_nThemeRed;
		OnThemeChange();
	}
	else if (*pScrollBar == m_ThemeGreenCtrl) {
		UpdateData();
		s.nThemeGreen		= m_nThemeGreen;
		OnThemeChange();
	}
	else if (*pScrollBar == m_ThemeBlueCtrl) {
		UpdateData();
		s.nThemeBlue		= m_nThemeBlue;
		OnThemeChange();
	}

	// Re-tint the open Options sheet to match the new colours when the drag ends (SB_ENDSCROLL).
	// It is done on release, not on every tick: continuously repainting the sheet's standard
	// controls flickers (they are not owner-drawn / double-buffered like the player's). The player
	// follows live via OnThemeChange above.
	const bool bThemeSlider = (*pScrollBar == m_ThemeBrightnessCtrl || *pScrollBar == m_ThemeRedCtrl
		|| *pScrollBar == m_ThemeGreenCtrl || *pScrollBar == m_ThemeBlueCtrl);
	if (bThemeSlider && nSBCode == SB_ENDSCROLL && DarkTheme::IsActive()) {
		DarkTheme::CommitThemeColors(); // snapshot the final colour so all four sliders move together
		if (HWND hSheet = ::GetAncestor(GetSafeHwnd(), GA_ROOT)) {
			TreePropSheet::CPropPageFrameDefault::s_clrFace = DarkTheme::FaceColor();
			DarkTheme::RefreshColors(hSheet);
		}
		// Repaint the four sliders so they all move to the final (committed) colour on release.
		m_ThemeBrightnessCtrl.Invalidate();
		m_ThemeRedCtrl.Invalidate();
		m_ThemeGreenCtrl.Invalidate();
		m_ThemeBlueCtrl.Invalidate();
	}

	SetModified();

	__super::OnHScroll(nSBCode, nPos, pScrollBar);
}

void CPPageInterface::OnUpdateThemeBrightness(CCmdUI* pCmdUI)
{
	UpdateData();

	pCmdUI->Enable(IsDlgButtonChecked(IDC_CHECK3));
}

void CPPageInterface::OnUpdateThemeRed(CCmdUI* pCmdUI)
{
	UpdateData();

	pCmdUI->Enable(IsDlgButtonChecked(IDC_CHECK3));
}

void CPPageInterface::OnUpdateThemeGreen(CCmdUI* pCmdUI)
{
	UpdateData();

	pCmdUI->Enable(IsDlgButtonChecked(IDC_CHECK3));
}

void CPPageInterface::OnUpdateThemeBlue(CCmdUI* pCmdUI)
{
	UpdateData();

	pCmdUI->Enable(IsDlgButtonChecked(IDC_CHECK3));
}
