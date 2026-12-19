/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2024 see Authors.txt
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
#include "PPageSubRend.h"
#include "PPageSheet.h"
#include <clsids.h>
#include "ComPropertySheet.h"


// CPPageSubRend dialog

IMPLEMENT_DYNAMIC(CPPageSubRend, CPPageBase)
CPPageSubRend::CPPageSubRend()
	: CPPageBase(CPPageSubRend::IDD, CPPageSubRend::IDD)
{
}

CPPageSubRend::~CPPageSubRend()
{
}

void CPPageSubRend::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);

	DDX_Control(pDX, IDC_COMBO2, m_cbSubtitleRenderer);
	DDX_Check(pDX, IDC_CHECK3, m_fOverridePlacement);
	DDX_Control(pDX, IDC_EDIT2, m_edtHorPos);
	DDX_Control(pDX, IDC_EDIT3, m_edtVerPos);
	DDX_Control(pDX, IDC_SPIN2, m_nHorPosCtrl);
	DDX_Control(pDX, IDC_SPIN3, m_nVerPosCtrl);
	DDX_Text(pDX, IDC_EDIT1, m_nSPCSize);
	DDX_Control(pDX, IDC_SPIN1, m_nSPCSizeCtrl);
	DDX_Control(pDX, IDC_COMBO1, m_spmaxres);
	DDX_Check(pDX, IDC_CHECK_SPCANIMWITHBUFFER, m_bSPCAllowAnimationWhenBuffering);
	DDX_Check(pDX, IDC_CHECK_ALLOW_DROPPING_SUBPIC, m_bbSPAllowDropSubPic);
	DDX_Text(pDX, IDC_EDIT4, m_nSubDelayInterval);

	m_nSPCSize = std::clamp(m_nSPCSize, RS_SPCSIZE_MIN, RS_SPCSIZE_MAX);
}

BEGIN_MESSAGE_MAP(CPPageSubRend, CPPageBase)
	ON_BN_CLICKED(IDC_BUTTON2, OnSubRendPropClick)
	ON_CBN_SELCHANGE(IDC_COMBO2, OnSubtitleRendererChange)
	ON_UPDATE_COMMAND_UI(IDC_EDIT2, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_SPIN2, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_EDIT3, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_SPIN3, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_STATIC1, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_STATIC2, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_STATIC3, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_STATIC4, OnUpdatePosOverride)
	ON_UPDATE_COMMAND_UI(IDC_CHECK_ALLOW_DROPPING_SUBPIC, OnUpdateAllowDropSubPic)
	ON_EN_CHANGE(IDC_EDIT4, OnSubDelayInterval)
END_MESSAGE_MAP()

// CPPageSubRend message handlers

static struct MAX_TEX_RES {
	const int width;
	const LPCWSTR name;
}
s_maxTexRes[] = {
	{   0, L"Desktop" },
	{2560, L"2560x1440"},
	{1920, L"1920x1080"},
	{1600, L"1600x900" },
	{1280, L"1280x720" },
	{1024, L"1024x768" },
	{ 800, L"800x600"  },
	{ 640, L"640x480"  },
	{ 512, L"512x384"  },
};

int TexWidth2Index(int w)
{
	for (int i = 0; i < (int)std::size(s_maxTexRes); i++) {
		if (s_maxTexRes[i].width == w) {
			return i;
		}
	}
	ASSERT(s_maxTexRes[4].width == 1280);
	return 4; // default 1280x720
}

int TexIndex2Width(unsigned i)
{
	if (i < std::size(s_maxTexRes)) {
		return s_maxTexRes[i].width;
	}

	return 1280; // default 1280x720
}

BOOL CPPageSubRend::OnInitDialog()
{
	if (!GetDlgItem(IDC_COMBO2)) {
		auto create = [this](DWORD style, LPCWSTR cls, LPCWSTR title, int id, CRect r) {
			MapDialogRect(&r);
			HWND h = ::CreateWindowExW(0, cls, title, WS_CHILD | WS_VISIBLE | style, r.left, r.top, r.Width(), r.Height(), GetSafeHwnd(), reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), AfxGetInstanceHandle(), nullptr);
			if (h && GetFont()) ::SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(GetFont()->GetSafeHandle()), TRUE);
		};
		create(SS_LEFT, L"STATIC", L"Subtitle renderer:", IDC_STATIC, CRect(10,166,84,176));
		create(CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, L"COMBOBOX", L"", IDC_COMBO2, CRect(89,164,234,229));
		create(BS_PUSHBUTTON | WS_TABSTOP, L"BUTTON", L"Properties", IDC_BUTTON2, CRect(237,163,287,177));
	}
	__super::OnInitDialog();

	SetCursor(m_hWnd, IDC_COMBO1, IDC_HAND);

	CAppSettings& s = AfxGetAppSettings();

	m_fOverridePlacement = s.fOverridePlacement;
	m_edtHorPos = s.nHorPos;
	m_edtHorPos.SetRange(-10,110);
	m_nHorPosCtrl.SetRange(-10,110);
	m_edtVerPos = s.nVerPos;
	m_edtVerPos.SetRange(-10,110);
	m_nVerPosCtrl.SetRange(-10, 110);
	m_nSPCSize = s.m_VRSettings.SubpicSets.nCount;
	m_nSPCSizeCtrl.SetRange(RS_SPCSIZE_MIN, RS_SPCSIZE_MAX);
	for (unsigned i = 0; i < std::size(s_maxTexRes); i++) {
		m_spmaxres.AddString(s_maxTexRes[i].name);
	}
	m_spmaxres.SetCurSel(TexWidth2Index(s.m_VRSettings.SubpicSets.iMaxTexWidth));
	m_bSPCAllowAnimationWhenBuffering = s.m_VRSettings.SubpicSets.bAnimationWhenBuffering;
	m_bbSPAllowDropSubPic = s.m_VRSettings.SubpicSets.bAllowDrop;
	m_nSubDelayInterval = s.nSubDelayInterval;

	CorrectCWndWidth(GetDlgItem(IDC_CHECK3));
	for (UINT id : {IDC_CHECK3, IDC_EDIT2, IDC_EDIT3, IDC_SPIN2, IDC_SPIN3, IDC_STATIC1, IDC_STATIC2, IDC_STATIC3, IDC_STATIC4, IDC_EDIT4}) {
		if (auto* wnd = GetDlgItem(id)) wnd->ShowWindow(SW_HIDE);
	}
	CRect band(0, 0, 296, 36); MapDialogRect(&band);
	for (CWnd* child = GetWindow(GW_CHILD); child; child = child->GetWindow(GW_HWNDNEXT)) {
		if (child->GetDlgCtrlID() != IDC_STATIC) continue;
		CRect rect; child->GetWindowRect(&rect); ScreenToClient(&rect);
		if (band.PtInRect(rect.TopLeft())) child->ShowWindow(SW_HIDE);
	}

	UpdateSubRenderersList(s.iSubtitleRenderer);
	OnSubtitleRendererChange();
	UpdateData(FALSE);

	CreateToolTip();
	SetModified(FALSE);

	return TRUE;
}

void CPPageSubRend::RevertPending()
{
	if (!GetSafeHwnd()) return;
	const auto& s = AfxGetAppSettings();
	UpdateSubRenderersList(s.iSubtitleRenderer);
	OnSubtitleRendererChange();
	m_nSPCSize = s.m_VRSettings.SubpicSets.nCount;
	m_spmaxres.SetCurSel(TexWidth2Index(s.m_VRSettings.SubpicSets.iMaxTexWidth));
	m_bSPCAllowAnimationWhenBuffering = s.m_VRSettings.SubpicSets.bAnimationWhenBuffering;
	m_bbSPAllowDropSubPic = s.m_VRSettings.SubpicSets.bAllowDrop;
	UpdateData(FALSE);
	SetModified(FALSE);
}

BOOL CPPageSubRend::OnApply()
{
	UpdateData();

	CAppSettings& s = AfxGetAppSettings();
	s.iSubtitleRenderer = m_cbSubtitleRenderer.GetCurSel();

	if (s.m_VRSettings.SubpicSets.nCount != m_nSPCSize
			|| s.m_VRSettings.SubpicSets.iMaxTexWidth != TexIndex2Width(m_spmaxres.GetCurSel())
			|| s.m_VRSettings.SubpicSets.bAllowDrop != !!m_bbSPAllowDropSubPic
			|| s.m_VRSettings.SubpicSets.bAnimationWhenBuffering != !!m_bSPCAllowAnimationWhenBuffering) {
		s.m_VRSettings.SubpicSets.nCount = m_nSPCSize;
		s.m_VRSettings.SubpicSets.iMaxTexWidth = TexIndex2Width(m_spmaxres.GetCurSel());
		s.m_VRSettings.SubpicSets.bAllowDrop = !!m_bbSPAllowDropSubPic;
		s.m_VRSettings.SubpicSets.bAnimationWhenBuffering = !!m_bSPCAllowAnimationWhenBuffering;

		AfxGetMainFrame()->ApplySubpicSettings();

		AfxGetMainFrame()->UpdateSubtitle();
	}

	return __super::OnApply();
}

void CPPageSubRend::UpdateSubRenderersList(int select)
{
	m_cbSubtitleRenderer.ResetContent();

	CAppSettings& s = AfxGetAppSettings();
	CRenderersSettings& rs = s.m_VRSettings;

	m_cbSubtitleRenderer.AddString(ResStr(IDS_SUB_NOT_USE)); // SUBRNDT_NONE

	CString str = ResStr(IDS_SUB_USE_INTERNAL);
	int iVideoRenderer = rs.iVideoRenderer;
	if (s.iSelectedVideoRenderer != -1) {
		rs.iVideoRenderer = s.iSelectedVideoRenderer;
	}
	if (!s.IsISRSelect()) {
		str += L" " + ResStr(IDS_REND_NOT_AVAILABLE);
	}
	m_cbSubtitleRenderer.AddString(str); // SUBRNDT_ISR

	bool VRwithSR =
		rs.iVideoRenderer == VIDRNDT_EVR_CP ||
		rs.iVideoRenderer == VIDRNDT_SYNC   ||
		rs.iVideoRenderer == VIDRNDT_MPCVR  ||
		rs.iVideoRenderer == VIDRNDT_MADVR  ||
		rs.iVideoRenderer == VIDRNDT_FRANKY;

	str = L"VSFilter/xy-VSFilter";
	if (!IsCLSIDRegistered(CLSID_VSFilter_autoloading)) {
		str += L" " + ResStr(IDS_REND_NOT_INSTALLED);
	}
	m_cbSubtitleRenderer.AddString(str); // SUBRNDT_VSFILTER

	str = L"XySubFilter";
	if (!IsCLSIDRegistered(CLSID_XySubFilter)) {
		str += L" " + ResStr(IDS_REND_NOT_INSTALLED);
	} else if (!VRwithSR) {
		str += L" " + ResStr(IDS_REND_NOT_AVAILABLE);
	}
	m_cbSubtitleRenderer.AddString(str); // SUBRNDT_XYSUBFILTER

	if (m_cbSubtitleRenderer.SetCurSel(select) == CB_ERR) {
		m_cbSubtitleRenderer.SetCurSel(1);
	}

	rs.iVideoRenderer = iVideoRenderer;
}

void CPPageSubRend::OnSubtitleRendererChange()
{
	BOOL EnablePropButton = FALSE;

	switch (m_cbSubtitleRenderer.GetCurSel()) {
	case 2:
		if (IsCLSIDRegistered(CLSID_VSFilter_autoloading)) {
			EnablePropButton = TRUE;
		}
		break;
	case 3:
		if (IsCLSIDRegistered(CLSID_XySubFilter)) {
			EnablePropButton = TRUE;
		}
		break;
	}

	GetDlgItem(IDC_BUTTON2)->EnableWindow(EnablePropButton);
	if (auto* sheet = DYNAMIC_DOWNCAST(CPPageSheet, GetParent())) sheet->RefreshSubtitleDependencies();

	SetModified();
}

void CPPageSubRend::OnSubRendPropClick()
{
	CLSID clsid;
	switch (m_cbSubtitleRenderer.GetCurSel()) {
	case 2: clsid = CLSID_VSFilter_autoloading; break;
	case 3: clsid = CLSID_XySubFilter;          break;
	default:
		return;
	}

	CComPtr<IBaseFilter> pBF;
	if (SUCCEEDED(pBF.CoCreateInstance(clsid))) {
		CComQIPtr<ISpecifyPropertyPages> pSPP = pBF.p;
		if (pSPP) {
			CComPropertySheet ps(ResStr(IDS_PROPSHEET_PROPERTIES), this);
			ps.AddPages(pSPP);
			ps.DoModal();
		}
	}
}

BOOL CPPageSubRend::OnSetActive()
{
	UpdateSubRenderersList(m_cbSubtitleRenderer.GetCurSel());
	return CPPageBase::OnSetActive();
}

void CPPageSubRend::OnUpdatePosOverride(CCmdUI* pCmdUI)
{
	UpdateData();

	pCmdUI->Enable(m_fOverridePlacement);
}

void CPPageSubRend::OnUpdateAllowDropSubPic(CCmdUI* pCmdUI)
{
	UpdateData();

	pCmdUI->Enable(m_nSPCSize);
}

void CPPageSubRend::OnSubDelayInterval()
{
	// If incorrect number, revert modifications

	if (!UpdateData()) {
		UpdateData(FALSE);
	}

	SetModified();
}
