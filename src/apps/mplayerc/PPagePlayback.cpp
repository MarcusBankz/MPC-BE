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

IMPLEMENT_DYNAMIC(CPPagePlayback, CPPageDVD)
CPPagePlayback::CPPagePlayback()
	: CPPageDVD(CPPagePlayback::IDD)
{
}

CPPagePlayback::~CPPagePlayback()
{
}

void CPPagePlayback::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);

	DDX_Control(pDX, IDC_COMBO4, m_cbAudioWindowMode);
	DDX_Check(pDX, IDC_CHECK7, m_fEnableWorkerThreadForOpening);
	DDX_Check(pDX, IDC_CHECK6, m_fReportFailedPins);

	DDX_Check(pDX, IDC_CHECK5, m_bPauseMinimizedVideo);
}

BEGIN_MESSAGE_MAP(CPPagePlayback, CPPageDVD)
END_MESSAGE_MAP()

// CPPagePlayback message handlers

BOOL CPPagePlayback::OnInitDialog()
{
	__super::OnInitDialog();

	SetCursor(m_hWnd, IDC_COMBO4, IDC_HAND);

	CAppSettings& s = AfxGetAppSettings();

	m_cbAudioWindowMode.AddString(ResStr(IDS_AUDIOWINDOW_NONE));
	m_cbAudioWindowMode.AddString(ResStr(IDS_AUDIOWINDOW_COVER));
	m_cbAudioWindowMode.AddString(ResStr(IDS_AUDIOWINDOW_HIDE));
	m_cbAudioWindowMode.SetCurSel(s.nAudioWindowMode);

	m_fEnableWorkerThreadForOpening = s.fEnableWorkerThreadForOpening;
	m_fReportFailedPins = s.fReportFailedPins;

	m_bPauseMinimizedVideo = s.bPauseMinimizedVideo;

	UpdateData(FALSE);

	return TRUE;
}

void CPPagePlayback::RevertPending()
{
	if (!GetSafeHwnd()) return;
	CPPageDVD::RevertPending();
	const auto& s = AfxGetAppSettings();

	m_cbAudioWindowMode.SetCurSel(s.nAudioWindowMode);
	m_fEnableWorkerThreadForOpening = s.fEnableWorkerThreadForOpening;
	m_fReportFailedPins = s.fReportFailedPins;
	m_bPauseMinimizedVideo = s.bPauseMinimizedVideo;
	UpdateData(FALSE);
	SetModified(FALSE);
}

BOOL CPPagePlayback::OnApply()
{
	if (!UpdateData()) return FALSE;

	CAppSettings& s = AfxGetAppSettings();

	s.nAudioWindowMode = m_cbAudioWindowMode.GetCurSel();
	s.fEnableWorkerThreadForOpening = !!m_fEnableWorkerThreadForOpening;
	s.fReportFailedPins = !!m_fReportFailedPins;

	s.bPauseMinimizedVideo = !!m_bPauseMinimizedVideo;

	return __super::OnApply();
}
