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
#include "PPagePlayback.h"

// CPPagePlayback dialog

IMPLEMENT_DYNAMIC(CPPagePlayback, CPPageBase)
CPPagePlayback::CPPagePlayback()
	: CPPageBase(CPPagePlayback::IDD, CPPagePlayback::IDD)
{
}

CPPagePlayback::~CPPagePlayback()
{
}

void CPPagePlayback::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);

	DDX_Radio(pDX, IDC_RADIO1, m_iLoopForever);
	DDX_Control(pDX, IDC_EDIT1, m_loopnumctrl);
	DDX_Text(pDX, IDC_EDIT1, m_nLoops);
	DDX_Check(pDX, IDC_CHECK1, m_fRewind);

	DDX_Control(pDX, IDC_COMBOVOLUME, m_nVolumeStepCtrl);
	DDX_Control(pDX, IDC_COMBOSPEEDSTEP, m_nSpeedStepCtrl);
	DDX_Check(pDX, IDC_CHECK9, m_bSpeedNotReset);
	DDX_Check(pDX, IDC_REMEMBER_ROTATION, m_bRememberRotation);

	DDX_Check(pDX, IDC_CHECK4, m_fUseInternalSelectTrackLogic);
	DDX_Text(pDX, IDC_EDIT2, m_subtitlesLanguageOrder);
	DDX_Text(pDX, IDC_EDIT3, m_audiosLanguageOrder);

	DDX_Control(pDX, IDC_COMBO4, m_cbAudioWindowMode);
	DDX_Control(pDX, IDC_COMBO5, m_cbAddSimilarFiles);
	DDX_Check(pDX, IDC_CHECK7, m_fEnableWorkerThreadForOpening);
	DDX_Check(pDX, IDC_CHECK6, m_fReportFailedPins);
	DDX_Check(pDX, IDC_CHECK8, m_bRememberSelectedTracks);

	DDX_Check(pDX, IDC_CHECK3, m_bFastSeek);
	DDX_Check(pDX, IDC_CHECK5, m_bPauseMinimizedVideo);
}

BEGIN_MESSAGE_MAP(CPPagePlayback, CPPageBase)
	ON_CONTROL_RANGE(BN_CLICKED, IDC_RADIO1, IDC_RADIO2, OnBnClickedRadio12)
	ON_CBN_SELCHANGE(IDC_COMBOVOLUME, OnVolumeStepChanged)
	ON_CBN_SELCHANGE(IDC_VOLUME_SMALL, OnVolumeStepChanged)
	ON_CBN_SELCHANGE(IDC_VOLUME_LARGE, OnVolumeStepChanged)
	ON_UPDATE_COMMAND_UI(IDC_EDIT1, OnUpdateLoopNum)
	ON_UPDATE_COMMAND_UI(IDC_STATIC1, OnUpdateLoopNum)
	ON_UPDATE_COMMAND_UI(IDC_EDIT2, OnUpdateTrackOrder)
	ON_UPDATE_COMMAND_UI(IDC_EDIT3, OnUpdateTrackOrder)
END_MESSAGE_MAP()

// CPPagePlayback message handlers

BOOL CPPagePlayback::OnInitDialog()
{
	__super::OnInitDialog();

	SetCursor(m_hWnd, IDC_COMBO4, IDC_HAND);

	CAppSettings& s = AfxGetAppSettings();

	m_iLoopForever	= s.fLoopForever ? 1 : 0;
	m_nLoops		= s.nLoops;
	m_fRewind		= s.fRewind;

	CStringW str;
	// Extra dropdowns also work with localized legacy dialog templates.
	CRect original;
	m_nVolumeStepCtrl.GetWindowRect(&original);
	ScreenToClient(&original);
	if (auto* percent = GetDlgItem(IDC_STATIC2)) percent->ShowWindow(SW_HIDE);
	CRect bounds(120, 76, 290, 155);
	MapDialogRect(&bounds);
	const int width = bounds.Width() / 3;
	const DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST;
	CRect smallRect(bounds.left, original.top, bounds.left + width - 2, original.top + bounds.Height());
	CRect mediumRect(smallRect); mediumRect.OffsetRect(width, 0);
	CRect largeRect(mediumRect); largeRect.OffsetRect(width, 0);
	m_volumeSmallCtrl.Create(style, smallRect, this, IDC_VOLUME_SMALL);
	m_nVolumeStepCtrl.MoveWindow(mediumRect);
	m_volumeLargeCtrl.Create(style, largeRect, this, IDC_VOLUME_LARGE);
	m_volumeSmallCtrl.SetFont(GetFont());
	m_volumeLargeCtrl.SetFont(GetFont());
	const auto fill = [&](CComboBox& combo, LPCWSTR label, int current) {
		for (int step = 1; step <= 50; ++step) {
			if (step > 10 && step != 15 && step != 20 && step != 25 && step != 50 && step != current) continue;
			str.Format(L"%s: %d%%", label, step);
			AddStringData(combo, str, step);
		}
		SelectByItemData(combo, current);
	};
	fill(m_volumeSmallCtrl, L"Small", s.nVolumeStepSmall);
	fill(m_nVolumeStepCtrl, L"Medium", s.nVolumeStep);
	fill(m_volumeLargeCtrl, L"Large", s.nVolumeStepLarge);

	AddStringData(m_nSpeedStepCtrl, ResStr(IDS_AG_AUTO), 0);
	for (const auto step : g_SpeedSteps) {
		str.Format(L"%d", step);
		AddStringData(m_nSpeedStepCtrl, str, step);
	}
	SelectByItemData(m_nSpeedStepCtrl, s.nSpeedStep);
	m_bSpeedNotReset = s.bSpeedNotReset;
	m_bRememberRotation = s.bRememberRotation;

	m_fUseInternalSelectTrackLogic	= s.fUseInternalSelectTrackLogic;
	m_subtitlesLanguageOrder		= s.strSubtitlesLanguageOrder;
	m_audiosLanguageOrder			= s.strAudiosLanguageOrder;

	m_cbAudioWindowMode.AddString(ResStr(IDS_AUDIOWINDOW_NONE));
	m_cbAudioWindowMode.AddString(ResStr(IDS_AUDIOWINDOW_COVER));
	m_cbAudioWindowMode.AddString(ResStr(IDS_AUDIOWINDOW_HIDE));
	m_cbAudioWindowMode.SetCurSel(s.nAudioWindowMode);

	m_cbAddSimilarFiles.AddString(ResStr(IDS_ADDTOPLS_FROMDIR_NONE));
	m_cbAddSimilarFiles.AddString(ResStr(IDS_ADDTOPLS_FROMDIR_SIMILAR));
	m_cbAddSimilarFiles.AddString(ResStr(IDS_ADDTOPLS_FROMDIR_ALL));
	m_cbAddSimilarFiles.SetCurSel(s.nAddSimilarFiles);

	m_fEnableWorkerThreadForOpening = s.fEnableWorkerThreadForOpening;
	m_fReportFailedPins = s.fReportFailedPins;
	m_bRememberSelectedTracks = s.bRememberSelectedTracks;

	m_bFastSeek = s.fFastSeek;
	m_bPauseMinimizedVideo = s.bPauseMinimizedVideo;

	CorrectCWndWidth(GetDlgItem(IDC_CHECK4));

	UpdateData(FALSE);

	return TRUE;
}

void CPPagePlayback::RevertPending()
{
	if (!GetSafeHwnd()) return;
	const auto& s = AfxGetAppSettings();
	m_iLoopForever = s.fLoopForever ? 1 : 0;
	m_nLoops = s.nLoops;
	m_fRewind = s.fRewind;
	SelectByItemData(m_volumeSmallCtrl, s.nVolumeStepSmall);
	SelectByItemData(m_nVolumeStepCtrl, s.nVolumeStep);
	SelectByItemData(m_volumeLargeCtrl, s.nVolumeStepLarge);
	SelectByItemData(m_nSpeedStepCtrl, s.nSpeedStep);
	m_bSpeedNotReset = s.bSpeedNotReset;
	m_bRememberRotation = s.bRememberRotation;
	m_fUseInternalSelectTrackLogic = s.fUseInternalSelectTrackLogic;
	m_subtitlesLanguageOrder = s.strSubtitlesLanguageOrder;
	m_audiosLanguageOrder = s.strAudiosLanguageOrder;
	m_cbAudioWindowMode.SetCurSel(s.nAudioWindowMode);
	m_cbAddSimilarFiles.SetCurSel(s.nAddSimilarFiles);
	m_fEnableWorkerThreadForOpening = s.fEnableWorkerThreadForOpening;
	m_fReportFailedPins = s.fReportFailedPins;
	m_bRememberSelectedTracks = s.bRememberSelectedTracks;
	m_bFastSeek = s.fFastSeek;
	m_bPauseMinimizedVideo = s.bPauseMinimizedVideo;
	UpdateData(FALSE);
	SetModified(FALSE);
}

BOOL CPPagePlayback::OnApply()
{
	if (!UpdateData()) return FALSE;

	CAppSettings& s = AfxGetAppSettings();

	s.fLoopForever = !!m_iLoopForever;
	s.nLoops = m_nLoops;
	s.fRewind = !!m_fRewind;
	s.nAudioWindowMode = m_cbAudioWindowMode.GetCurSel();
	s.nAddSimilarFiles = m_cbAddSimilarFiles.GetCurSel();
	s.fEnableWorkerThreadForOpening = !!m_fEnableWorkerThreadForOpening;
	s.fReportFailedPins = !!m_fReportFailedPins;
	s.strSubtitlesLanguageOrder = m_subtitlesLanguageOrder;
	s.strAudiosLanguageOrder = m_audiosLanguageOrder;
	if (m_volumeSmallCtrl.GetCurSel() != CB_ERR) s.nVolumeStepSmall = GetCurItemData(m_volumeSmallCtrl);
	if (m_nVolumeStepCtrl.GetCurSel() != CB_ERR) s.nVolumeStep = GetCurItemData(m_nVolumeStepCtrl);
	if (m_volumeLargeCtrl.GetCurSel() != CB_ERR) s.nVolumeStepLarge = GetCurItemData(m_volumeLargeCtrl);
	AfxGetMainFrame()->m_wndToolBar.m_volctrl.SetPageSize(s.nVolumeStep);

	s.nSpeedStep = GetCurItemData(m_nSpeedStepCtrl);
	s.bSpeedNotReset = !!m_bSpeedNotReset;
	s.bRememberRotation = !!m_bRememberRotation;

	s.fUseInternalSelectTrackLogic = !!m_fUseInternalSelectTrackLogic;

	s.bRememberSelectedTracks = !!m_bRememberSelectedTracks;

	s.fFastSeek = !!m_bFastSeek;
	s.bPauseMinimizedVideo = !!m_bPauseMinimizedVideo;

	return __super::OnApply();
}

void CPPagePlayback::OnVolumeStepChanged()
{
	SetModified();
}

void CPPagePlayback::OnBnClickedRadio12(UINT nID)
{
	SetModified();
}

void CPPagePlayback::OnUpdateLoopNum(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(!!IsDlgButtonChecked(IDC_RADIO1));
}

void CPPagePlayback::OnUpdateTrackOrder(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(!!IsDlgButtonChecked(IDC_CHECK4));
}
