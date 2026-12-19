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
#include "PPageSheet.h"
#include "MainFrm.h"
#include "RateControl.h"
#include "controls/DarkTheme.h"
#include <ExtLib/ui/TreePropSheet/PropPageFrameDefault.h>
#include <HighDPI.h>

void CCompactABPrefs::SyncModes()
{
	if(!GetSafeHwnd()) return;
	const auto& s=AfxGetAppSettings();
	CheckDlgButton(IDC_AB_AUTO,s.abAutomatic?BST_CHECKED:BST_UNCHECKED);
	CheckDlgButton(IDC_AB_ONLY,s.abOnly?BST_CHECKED:BST_UNCHECKED);
	CheckDlgButton(IDC_AB_SWITCH,s.abSwitch?BST_CHECKED:BST_UNCHECKED);
	CheckDlgButton(IDC_AB_SEEK_ACROSS,s.abSeekAcross?BST_CHECKED:BST_UNCHECKED);
	CheckDlgButton(IDC_AB_PAUSE,s.abPauseList?BST_CHECKED:BST_UNCHECKED);
	if (!m_loading) RefreshPending();
}
BOOL CCompactABPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	CreateToolTip();
	RevertPending();
	return TRUE;
}
void CCompactABPrefs::RevertPending()
{
	if (!GetSafeHwnd()) return;
	m_loading = true;
	const auto& s = AfxGetAppSettings();
	SyncModes();
	SetDlgItemInt(IDC_AB_REPEATS, s.abRepeats, TRUE);
	SetDlgItemText(IDC_AB_RATE, Rate2String(s.abRate));
	m_loading = false;
	RefreshPending();
}

void CCompactABPrefs::RefreshPending()
{
	if (m_loading || !GetSafeHwnd()) return;
	const auto& s = AfxGetAppSettings();
	BOOL valid = FALSE;
	const int passes = static_cast<int>(GetDlgItemInt(IDC_AB_REPEATS, &valid, TRUE));
	CString rate;
	GetDlgItemText(IDC_AB_RATE, rate);
	m_pending = !valid || passes != s.abRepeats || rate != Rate2String(s.abRate)
		|| (IsDlgButtonChecked(IDC_AB_AUTO) == BST_CHECKED) != s.abAutomatic
		|| (IsDlgButtonChecked(IDC_AB_ONLY) == BST_CHECKED) != s.abOnly
		|| (IsDlgButtonChecked(IDC_AB_SWITCH) == BST_CHECKED) != s.abSwitch
		|| (IsDlgButtonChecked(IDC_AB_SEEK_ACROSS) == BST_CHECKED) != s.abSeekAcross
		|| (IsDlgButtonChecked(IDC_AB_PAUSE) == BST_CHECKED) != s.abPauseList;
	SetModified(m_pending);
}

BOOL CCompactABPrefs::OnCommand(WPARAM w, LPARAM l)
{
	if (l && ((LOWORD(w) >= IDC_AB_AUTO && LOWORD(w) <= IDC_AB_RATE) || LOWORD(w)==IDC_AB_SWITCH || LOWORD(w)==IDC_AB_SEEK_ACROSS || LOWORD(w)==IDC_AB_PAUSE) &&
		(HIWORD(w) == BN_CLICKED || HIWORD(w) == EN_CHANGE)) RefreshPending();
	return CPPageBase::OnCommand(w,l);
}
BOOL CCompactABPrefs::OnApply()
{
	BOOL ok = FALSE;
	const int repeats = static_cast<int>(GetDlgItemInt(IDC_AB_REPEATS, &ok, TRUE));
	CString value; GetDlgItemText(IDC_AB_RATE, value);
	wchar_t* end = nullptr;
	const double rate = wcstod(value.GetString(), &end);
	if (!ok || repeats < -1 || repeats > 100000 || !end || *end || !std::isfinite(rate) || rate < 0.125 || rate > 8.0) {
		AfxMessageBox(L"Enter a pass count from -1 to 100000 and a speed from 0.125 to 8.");
		return FALSE;
	}
	auto& s = AfxGetAppSettings();
	s.abOnly = IsDlgButtonChecked(IDC_AB_ONLY) == BST_CHECKED;
	s.abAutomatic = IsDlgButtonChecked(IDC_AB_AUTO) == BST_CHECKED;
	s.abSwitch = IsDlgButtonChecked(IDC_AB_SWITCH) == BST_CHECKED;
	s.abSeekAcross = IsDlgButtonChecked(IDC_AB_SEEK_ACROSS) == BST_CHECKED;
	s.abPauseList = IsDlgButtonChecked(IDC_AB_PAUSE) == BST_CHECKED;
	s.abRepeats = repeats; if(value!=Rate2String(s.abRate)) s.abRate=std::round(rate*1000.0)/1000.0;
	AfxGetMainFrame()->UpdateCompactABPreferences();
	RevertPending();
	return CPPageBase::OnApply();
}

// CPPageSheet

IMPLEMENT_DYNAMIC(CPPageSheet, CTreePropSheet)

CPPageSheet::CPPageSheet(LPCWSTR pszCaption, CWnd* pParentWnd, UINT idPage)
	: CTreePropSheet(pszCaption, pParentWnd, 0)
{
	int nWidth = 210;

	if (CDPI* pDpi = dynamic_cast<CDPI*>(AfxGetMainWnd())) {
		nWidth = pDpi->ScaleX(nWidth);
	} else {
		// this panel can be created without the main window.
		pDpi = DNew CDPI();
		nWidth = pDpi->ScaleX(nWidth);
		delete pDpi;
	}

	SetTreeWidth(nWidth);

	AddPage(&m_player);
	AddPage(&m_formats);
	AddPage(&m_interface);
	AddPage(&m_logo);
	AddPage(&m_windowsize);
	AddPage(&m_fullscreen);
	AddPage(&m_playback);
	AddPage(&m_abPrefs);
	AddPage(&m_dvd);
	AddPage(&m_video);
	AddPage(&m_color);
	AddPage(&m_sync);
	AddPage(&m_audio);
	AddPage(&m_soundprocessing);
	AddPage(&m_subtitles);
	AddPage(&m_substyle);
	AddPage(&m_osd);
	AddPage(&m_acceltbl);
	AddPage(&m_mouse);
	AddPage(&m_subMisc);
	AddPage(&m_internalfilters);
	AddPage(&m_externalfilters);
	AddPage(&m_filterspriority);
	AddPage(&m_youtube);
	AddPage(&m_webserver);
	AddPage(&m_tuner);
	AddPage(&m_misc);

	EnableStackedTabs(FALSE);

	SetTreeViewMode(TRUE, TRUE, FALSE);

	if (!idPage) {
		idPage = AfxGetAppSettings().nLastUsedPage;
	}

	if (idPage) {
		for (int i = 0; i < GetPageCount(); i++) {
			if (GetPage(i)->m_pPSP->pszTemplate == MAKEINTRESOURCEW(idPage)) {
				SetActivePage(i);

				break;
			}
		}
	}
}

CPPageSheet::~CPPageSheet()
{
}

CTreeCtrl* CPPageSheet::CreatePageTreeObject()
{
	return DNew CTreePropSheetTreeCtrl();
}

BEGIN_MESSAGE_MAP(CPPageSheet, CTreePropSheet)
	ON_WM_CONTEXTMENU()
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

BOOL CPPageSheet::OnInitDialog()
{
	// Tell the TreePropSheet page frame which palette to use before it paints.
	TreePropSheet::CPropPageFrameDefault::s_bDarkMode = DarkTheme::IsActive();
	TreePropSheet::CPropPageFrameDefault::s_clrFace   = DarkTheme::FaceColor();
	TreePropSheet::CPropPageFrameDefault::s_clrText   = DarkTheme::TextColor();

	// Enable per-process dark mode before the standard controls are created.
	DarkTheme::AllowDarkModeForApp();

	BOOL bResult = __super::OnInitDialog();

	if(modelessOptions) {
		// Transitional navigation: retain every native page and its existing bindings.
		// Full control migration and control-level search remain separate steps.
		const wchar_t* paths[] = {
			L"General::Startup, History & Memory",
			L"General::File Associations",
			L"Interface::Theme & Appearance",
			L"Interface::Logo",
			L"Interface::Window Sizing & Behavior",
			L"Interface::Fullscreen",
			L"Playback::General Playback & Increments",
			L"Playback::A/B Segments",
			L"Playback::DVD & Blu-ray",
			L"Video::Video Rendering & Sizing",
			L"Video::Color Adjustments",
			L"Video::Synchronization",
			L"Audio::Audio Output",
			L"Audio::Audio Processing",
			L"Subtitles::General Behavior & Selection",
			L"Subtitles::Appearance",
			L"OSD::General Behavior & Layout",
			L"Controls::Keyboard & Hotkeys",
			L"Controls::Mouse Controls",
			L"Filters & Renderers::Subtitle Rendering",
			L"Filters & Renderers::Internal Filters",
			L"Filters & Renderers::External Filters",
			L"Filters & Renderers::Source Filter Priority",
			L"Advanced::Online Video",
			L"Advanced::Web Server",
			L"Advanced::Capture & Tuner",
			L"Advanced::Miscellaneous & Settings Management",
		};
		if (auto* tabs = GetTabControl(); tabs && tabs->GetItemCount() == static_cast<int>(sizeof(paths) / sizeof(paths[0]))) {
			const int active = tabs->GetCurSel();
			for (int i = 0; i < tabs->GetItemCount(); ++i) {
				CString title(paths[i]);
				TCITEM item = {};
				item.mask = TCIF_TEXT;
				item.pszText = title.GetBuffer();
				tabs->SetItem(i, &item);
				title.ReleaseBuffer();
			}
			RefillPageTree();
			if (active >= 0) SelectPageTreeItem(active);
		}
		// Native modeless property sheets hide their standard buttons.
		CRect client, window; GetClientRect(&client); GetWindowRect(&window);
		CRect units(0,0,50,14); ::MapDialogRect(GetSafeHwnd(),&units);
		const int bw=units.Width(), bh=units.Height(), gap=std::max(6,bw/8);
		const int y=client.bottom+gap;
		// Search the current navigation paths without constructing hidden property pages.
		if (auto* tree = GetPageTreeControl(); tree && !m_bLockPage) {
			CRect rect; tree->GetWindowRect(&rect); ScreenToClient(&rect);
			if (rect.Height() > bh + gap) {
				CRect search(rect.left, rect.top, rect.right, rect.top + bh);
				if (m_preferencesSearch.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, search, this, 0x7F01)) {
					m_preferencesSearch.SetFont(GetFont());
					m_preferencesSearch.SendMessage(EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Find page (Enter)"));
					rect.top += bh + gap;
					tree->MoveWindow(&rect);
				}
			}
		}
		SetWindowPos(nullptr,0,0,window.Width(),window.Height()+bh+2*gap,SWP_NOMOVE|SWP_NOZORDER);
		const UINT ids[]={IDOK,IDCANCEL,ID_APPLY_NOW};
		const wchar_t* names[]={L"OK",L"Cancel",L"Apply"};
		CButton* buttons[]={&m_modelessOK,&m_modelessCancel,&m_modelessApply};
		for(int i=0;i<3;++i) {
			const int x=client.right-gap-(3-i)*bw-(2-i)*gap;
			CRect rect(x,y,x+bw,y+bh);
			if(auto old=GetDlgItem(ids[i])) { old->SetDlgCtrlID(0); old->ShowWindow(SW_HIDE); }
			buttons[i]->Create(names[i],WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,rect,this,ids[i]);
			buttons[i]->SetFont(GetFont());
		}
		// Initially supported only on the A/B page; never offer a destructive generic reset.
		const int revertWidth = bw + bw / 2;
		CRect revertRect(gap, y, gap + revertWidth, y + bh);
		if (revertRect.right + gap < client.right - 3 * bw - 3 * gap &&
			m_revertPage.Create(L"Revert Page", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, revertRect, this, 0x7F02)) {
			m_revertPage.SetFont(GetFont());
			m_revertPage.EnableWindow(FALSE);
		}
	}

	if (CTreeCtrl* pTree = GetPageTreeControl()) {
		for (HTREEITEM node = pTree->GetRootItem(); node; node = pTree->GetNextSiblingItem(node)) {
			pTree->Expand(node, TVE_EXPAND);
		}
	}

	if (m_bLockPage) {
		GetPageTreeControl()->EnableWindow (FALSE);
	}

	if (DarkTheme::IsActive()) {
		DarkTheme::EnableForWindow(GetSafeHwnd());
		DarkTheme::ApplyThemeToChildren(GetSafeHwnd());

		if (CTreeCtrl* pTree = GetPageTreeControl()) {
			pTree->SetBkColor(DarkTheme::FaceColor());
			pTree->SetTextColor(DarkTheme::TextColor());
			// Double-buffer the nav tree so it doesn't flicker during the live slider re-tint.
			pTree->SendMessage(TVM_SETEXTENDEDSTYLE, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
		}
	}

	return bResult;
}

HBRUSH CPPageSheet::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	HBRUSH hbr = __super::OnCtlColor(pDC, pWnd, nCtlColor);

	if (HBRUSH hbrDark = DarkTheme::OnCtlColor(pDC, nCtlColor)) {
		return hbrDark;
	}

	return hbr;
}

BOOL CPPageSheet::OnEraseBkgnd(CDC* pDC)
{
	if (DarkTheme::IsActive()) {
		CRect rc;
		GetClientRect(rc);
		pDC->FillSolidRect(rc, DarkTheme::FaceColor());
		return TRUE;
	}

	return __super::OnEraseBkgnd(pDC);
}

void CPPageSheet::FindPreferencesPage()
{
	CString query;
	m_preferencesSearch.GetWindowText(query);
	query.Trim();
	query.MakeLower();
	if (query.IsEmpty()) return;
	auto* tabs = GetTabControl();
	if (!tabs) return;
	const int count = tabs->GetItemCount();
	if (count <= 0) return;
	const int active = tabs->GetCurSel();
	// Repeated Enter cycles matching pages; include the active page last.
	for (int offset = 1; offset <= count; ++offset) {
		const int index = (active + offset) % count;
		wchar_t buffer[MAX_PATH] = {};
		TCITEM item = {};
		item.mask = TCIF_TEXT;
		item.pszText = buffer;
		item.cchTextMax = MAX_PATH;
		if (!tabs->GetItem(index, &item)) continue;
		CString path(buffer);
		path.MakeLower();
		if (path.Find(query) >= 0) {
			SelectPageTreeItem(index);
			if (auto* tree = GetPageTreeControl()) {
				if (auto node = GetPageTreeItem(index)) tree->EnsureVisible(node);
			}
			m_preferencesSearch.SetFocus();
			return;
		}
	}
	MessageBeep(MB_OK);
}

BOOL CPPageSheet::PreTranslateMessage(MSG* msg)
{
	if (modelessOptions && m_preferencesSearch.GetSafeHwnd() && msg->hwnd == m_preferencesSearch.GetSafeHwnd() && msg->message == WM_KEYDOWN && msg->wParam == VK_RETURN) {
		FindPreferencesPage();
		return TRUE;
	}
	if(modelessOptions && (msg->message==WM_KEYDOWN || msg->message==WM_SYSKEYDOWN)) {
		const BYTE mods=(GetKeyState(VK_CONTROL)<0?FCONTROL:0)|(GetKeyState(VK_SHIFT)<0?FSHIFT:0)|(GetKeyState(VK_MENU)<0?FALT:0);
		for(const auto& cmd:AfxGetAppSettings().wmcmds) {
			if(cmd.cmd==ID_VIEW_OPTIONS && cmd.key && cmd.key==msg->wParam && (cmd.fVirt&(FCONTROL|FSHIFT|FALT))==mods) {
				if(!(msg->lParam&(1L<<30))) PostMessageW(WM_COMMAND,IDCANCEL);
				return TRUE;
			}
		}
	}
	return __super::PreTranslateMessage(msg);
}

void CPPageSheet::UpdateModifiedPage(HWND page, bool modified)
{
	auto* tree = GetPageTreeControl();
	if (!tree || !tree->GetSafeHwnd() || !page) return;
	for (int i = 0; i < GetPageCount(); ++i) {
		if (GetPage(i)->GetSafeHwnd() != page) continue;
		if (auto node = GetPageTreeItem(i)) {
			tree->SetItemState(node, modified ? TVIS_BOLD : 0, TVIS_BOLD);
		}
		break;
	}
}

void CPPageSheet::ClearModifiedPages()
{
	for (int i = 0; i < GetPageCount(); ++i) {
		UpdateModifiedPage(GetPage(i)->GetSafeHwnd(), false);
	}
}

void CPPageSheet::UpdateRevertPage()
{
	if (m_revertPage.GetSafeHwnd()) {
		m_revertPage.EnableWindow(GetActivePage() == &m_abPrefs && m_abPrefs.IsWindowVisible() && m_abPrefs.HasPending());
	}
}

LRESULT CPPageSheet::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	if(modelessOptions && GetSafeHwnd()) {
		if (message == WM_COMMAND && LOWORD(wParam) == 0x7F02 && reinterpret_cast<HWND>(lParam) == m_revertPage.GetSafeHwnd()) {
			if (GetActivePage() == &m_abPrefs && m_abPrefs.HasPending()) m_abPrefs.RevertPending();
			UpdateRevertPage();
			return 0;
		}
		if(message==WM_CLOSE || (message==WM_COMMAND && LOWORD(wParam)==IDCANCEL)) {
			__super::WindowProc(WM_COMMAND,MAKEWPARAM(IDCANCEL,BN_CLICKED),0);
			if(GetSafeHwnd() && !GetActivePage()) DestroyWindow();
			return 0;
		}
		if(message==WM_COMMAND && (LOWORD(wParam)==IDOK || LOWORD(wParam)==ID_APPLY_NOW)) {
			const bool close=LOWORD(wParam)==IDOK;
			if (SendMessage(PSM_APPLY) && GetSafeHwnd()) {
				ClearModifiedPages();
				if (close) DestroyWindow();
			}
			if (GetSafeHwnd()) UpdateRevertPage();
			return 0;
		}
	}
	const LRESULT result = __super::WindowProc(message,wParam,lParam);
	if (modelessOptions && GetSafeHwnd()) {
		if (message == PSM_CHANGED || message == PSM_UNCHANGED) {
			UpdateModifiedPage(reinterpret_cast<HWND>(wParam), message == PSM_CHANGED);
		}
		if (message == PSM_CHANGED || message == PSM_UNCHANGED || message == PSM_SETCURSEL || message == WM_NOTIFY) UpdateRevertPage();
	}
	return result;
}

void CPPageSheet::OnContextMenu(CWnd* /*pWnd*/, CPoint /*point*/)
{
}

// CTreePropSheetTreeCtrl

IMPLEMENT_DYNAMIC(CTreePropSheetTreeCtrl, CTreeCtrl)
CTreePropSheetTreeCtrl::CTreePropSheetTreeCtrl()
{
}

CTreePropSheetTreeCtrl::~CTreePropSheetTreeCtrl()
{
}

BEGIN_MESSAGE_MAP(CTreePropSheetTreeCtrl, CTreeCtrl)
END_MESSAGE_MAP()

// CTreePropSheetTreeCtrl message handlers

BOOL CTreePropSheetTreeCtrl::PreCreateWindow(CREATESTRUCT& cs)
{
	cs.dwExStyle |= WS_EX_CLIENTEDGE;
	//cs.style &= ~TVS_LINESATROOT;

	return __super::PreCreateWindow(cs);
}
