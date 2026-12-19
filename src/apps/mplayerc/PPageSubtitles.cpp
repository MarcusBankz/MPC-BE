/*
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
#include <clsids.h>
#include "MainFrm.h"
#include "PPageSubtitles.h"
#include "PPageSheet.h"
#include "ComPropertySheet.h"

const static uint16_t codepages[] = {
	1250,
	1251,
	1253,
	1252,
	1254,
	1255,
	1256,
	1257,
	1258,
	1361,
	874,
	932,
	936,
	949,
	950,
	54936,
};

// CPPageSubtitles dialog

IMPLEMENT_DYNAMIC(CPPageSubtitles, CPPageBase)

CPPageSubtitles::CPPageSubtitles()
	: CPPageBase(CPPageSubtitles::IDD, CPPageSubtitles::IDD)
{
}

CPPageSubtitles::~CPPageSubtitles()
{
}

void CPPageSubtitles::DoDataExchange(CDataExchange* pDX)
{
	CPPageBase::DoDataExchange(pDX);

	DDX_Check(pDX, IDC_CHECK1, m_fPrioritizeExternalSubtitles);
	DDX_Check(pDX, IDC_CHECK2, m_fDisableInternalSubtitles);
	DDX_Check(pDX, IDC_CHECK3, m_fAutoReloadExtSubtitles);
	DDX_Text(pDX, IDC_EDIT1, m_szAutoloadPaths);
	DDX_Control(pDX, IDC_COMBO3, m_cbDefaultEncoding);
	DDX_Check(pDX, IDC_CHECK5, m_bAutoDetectCodePage);
}

BOOL CPPageSubtitles::OnInitDialog()
{
	__super::OnInitDialog();


	const CAppSettings& s = AfxGetAppSettings();

	m_fPrioritizeExternalSubtitles = s.fPrioritizeExternalSubtitles;
	m_fDisableInternalSubtitles    = s.fDisableInternalSubtitles;
	m_fAutoReloadExtSubtitles      = s.fAutoReloadExtSubtitles;
	m_szAutoloadPaths              = s.strSubtitlePaths;

	CStringW str;
	str.Format(ResStr(IDS_SUBTITLES_SYSTEM_CODEPAGE), GetSystemCodePage());
	AddStringData(m_cbDefaultEncoding, str, CP_ACP);

	CPINFOEX cpinfoex;
	for (const auto& codepage : codepages) {
		if (GetCPInfoExW(codepage, 0, &cpinfoex)) {
			AddStringData(m_cbDefaultEncoding, cpinfoex.CodePageName, codepage);
		}
	}
	SelectByItemData(m_cbDefaultEncoding, s.iSubtitleDefaultCodePage);

	m_bAutoDetectCodePage = s.bSubtitleAutoDetectCodePage;

	UpdateData(FALSE);

	for (UINT id : {IDC_COMBO2, IDC_BUTTON2, IDC_CHECK_SUBRESYNC}) if (auto* wnd = GetDlgItem(id)) wnd->ShowWindow(SW_HIDE);
	CRect band(0, 0, 296, 19); MapDialogRect(&band);
	for (CWnd* child = GetWindow(GW_CHILD); child; child = child->GetWindow(GW_HWNDNEXT)) {
		if (child->GetDlgCtrlID() != IDC_STATIC) continue;
		CRect r; child->GetWindowRect(&r); ScreenToClient(&r);
		if (band.PtInRect(r.TopLeft())) child->ShowWindow(SW_HIDE);
	}

	CreateToolTip();
	SetModified(FALSE);

	return TRUE;
}

void CPPageSubtitles::RevertPending()
{
	if (!GetSafeHwnd()) return;
	const auto& s = AfxGetAppSettings();
	m_fPrioritizeExternalSubtitles = s.fPrioritizeExternalSubtitles;
	m_fDisableInternalSubtitles = s.fDisableInternalSubtitles;
	m_fAutoReloadExtSubtitles = s.fAutoReloadExtSubtitles;
	m_szAutoloadPaths = s.strSubtitlePaths;
	SelectByItemData(m_cbDefaultEncoding, s.iSubtitleDefaultCodePage);
	m_bAutoDetectCodePage = s.bSubtitleAutoDetectCodePage;
	UpdateData(FALSE);
	SetModified(FALSE);
}

BOOL CPPageSubtitles::OnApply()
{
	UpdateData();

	CAppSettings& s = AfxGetAppSettings();

	const bool fAutoReloadExtSubtitles = s.fAutoReloadExtSubtitles;

	s.fPrioritizeExternalSubtitles = !!m_fPrioritizeExternalSubtitles;
	s.fDisableInternalSubtitles    = !!m_fDisableInternalSubtitles;
	s.fAutoReloadExtSubtitles      = !!m_fAutoReloadExtSubtitles;
	s.strSubtitlePaths             = m_szAutoloadPaths;
	s.iSubtitleDefaultCodePage     = GetCurItemData(m_cbDefaultEncoding);
	s.bSubtitleAutoDetectCodePage  = !!m_bAutoDetectCodePage;

	if (fAutoReloadExtSubtitles != s.fAutoReloadExtSubtitles) {
		auto pFrame = AfxGetMainFrame();
		if (s.fAutoReloadExtSubtitles) {
			if (!pFrame->subChangeNotifyThread.joinable()) {
				pFrame->subChangeNotifyThreadStart();
			}
		} else {
			if (pFrame->subChangeNotifyThread.joinable()) {
				pFrame->m_EventSubChangeRefreshNotify.Reset();
				pFrame->m_EventSubChangeStopNotify.Set();
				pFrame->subChangeNotifyThread.join();
			}
		}
	}

	return __super::OnApply();
}

BEGIN_MESSAGE_MAP(CPPageSubtitles, CPPageBase)
	ON_BN_CLICKED(IDC_BUTTON1, OnBnClickedButton1)
	ON_UPDATE_COMMAND_UI(IDC_CHECK2, OnUpdateISRSelect)
	ON_UPDATE_COMMAND_UI(IDC_CHECK3, OnUpdateISRSelect)
END_MESSAGE_MAP()

void CPPageSubtitles::OnBnClickedButton1()
{
	m_szAutoloadPaths = DEFAULT_SUBTITLE_PATHS;

	UpdateData(FALSE);

	SetModified();
}

void CPPageSubtitles::OnUpdateISRSelect(CCmdUI* pCmdUI)
{
	auto* sheet = DYNAMIC_DOWNCAST(CPPageSheet, GetParent());
	pCmdUI->Enable((sheet ? sheet->PendingSubtitleRenderer() : AfxGetAppSettings().iSubtitleRenderer) == SUBRNDT_ISR);
}

BOOL CPPageSubtitles::OnSetActive()
{

	return CPPageBase::OnSetActive();
}
