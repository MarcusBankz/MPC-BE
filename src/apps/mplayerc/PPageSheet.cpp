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
#include "controls/DarkTheme.h"
#include <ExtLib/ui/TreePropSheet/PropPageFrameDefault.h>
#include <HighDPI.h>

BOOL CCompactABPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	const auto& s = AfxGetAppSettings();
	CheckDlgButton(IDC_AB_AUTO, s.abAutomatic ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_AB_ONLY, s.abOnly ? BST_CHECKED : BST_UNCHECKED);
	SetDlgItemInt(IDC_AB_REPEATS, s.abRepeats, FALSE);
	CString rate; rate.Format(L"%.3g", s.abRate);
	SetDlgItemText(IDC_AB_RATE, rate);
	return TRUE;
}
BOOL CCompactABPrefs::OnCommand(WPARAM w, LPARAM l)
{
	if (l && HIWORD(w) == BN_CLICKED) {
		if (LOWORD(w) == IDC_AB_ONLY && IsDlgButtonChecked(IDC_AB_ONLY) == BST_CHECKED)
			CheckDlgButton(IDC_AB_AUTO, BST_CHECKED);
		if (LOWORD(w) == IDC_AB_AUTO && IsDlgButtonChecked(IDC_AB_AUTO) != BST_CHECKED)
			CheckDlgButton(IDC_AB_ONLY, BST_UNCHECKED);
	}
	if (l && LOWORD(w) >= IDC_AB_AUTO && LOWORD(w) <= IDC_AB_RATE &&
		(HIWORD(w) == BN_CLICKED || HIWORD(w) == EN_CHANGE)) SetModified();
	return CPPageBase::OnCommand(w,l);
}
BOOL CCompactABPrefs::OnApply()
{
	BOOL ok = FALSE;
	const UINT repeats = GetDlgItemInt(IDC_AB_REPEATS, &ok, FALSE);
	CString value; GetDlgItemText(IDC_AB_RATE, value);
	wchar_t* end = nullptr;
	const double rate = wcstod(value.GetString(), &end);
	if (!ok || repeats > 100000 || !end || *end || !std::isfinite(rate) || rate < 0.125 || rate > 8.0) {
		AfxMessageBox(L"Enter a repeat count from 0 to 100000 and a speed from 0.125 to 8.");
		return FALSE;
	}
	auto& s = AfxGetAppSettings();
	s.abOnly = IsDlgButtonChecked(IDC_AB_ONLY) == BST_CHECKED;
	s.abAutomatic = s.abOnly || IsDlgButtonChecked(IDC_AB_AUTO) == BST_CHECKED;
	s.abRepeats = repeats; s.abRate = rate;
	AfxGetMainFrame()->UpdateCompactABPreferences();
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
	AddPage(&m_acceltbl);
	AddPage(&m_mouse);
	AddPage(&m_logo);
	AddPage(&m_interface);
	AddPage(&m_osd);
	AddPage(&m_windowsize);
	AddPage(&m_webserver);
	AddPage(&m_playback);
	AddPage(&m_abPrefs);
	AddPage(&m_dvd);
	AddPage(&m_tuner);
	AddPage(&m_youtube);
	AddPage(&m_video);
	AddPage(&m_color);
	AddPage(&m_sync);
	AddPage(&m_fullscreen);
	AddPage(&m_audio);
	AddPage(&m_soundprocessing);
	AddPage(&m_subtitles);
	AddPage(&m_subMisc);
	AddPage(&m_substyle);
	AddPage(&m_internalfilters);
	AddPage(&m_externalfilters);
	AddPage(&m_filterspriority);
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

LRESULT CPPageSheet::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	if(modelessOptions && message==WM_APP+97) {
		if(!GetActivePage()) DestroyWindow();
		return 0;
	}
	const LRESULT result=__super::WindowProc(message,wParam,lParam);
	if(modelessOptions && GetSafeHwnd() && (message==WM_CLOSE ||
		(message==WM_COMMAND && (LOWORD(wParam)==IDOK || LOWORD(wParam)==IDCANCEL)))) {
		PostMessageW(WM_APP+97);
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
