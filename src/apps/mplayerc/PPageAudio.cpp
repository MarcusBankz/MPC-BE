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
#include "filters/renderer/MpcAudioRenderer/MpcAudioRenderer.h"
#include "ComPropertySheet.h"
#include "PPageAudio.h"
#include "MainFrm.h"
#include "clsids.h"

// CPPageAudio dialog

IMPLEMENT_DYNAMIC(CPPageAudio, CPPageBase)
CPPageAudio::CPPageAudio(UINT id)
	: CPPageBase(id), m_pageId(id)
{
}

CPPageAudio::~CPPageAudio()
{
}

void CPPageAudio::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);

	if (m_pageId == IDD_PPAGEAUDIO) {
		DDX_Control(pDX, IDC_AUDRND_COMBO, m_iAudioRendererCtrl);
		DDX_Control(pDX, IDC_COMBO1, m_iSecAudioRendererCtrl);
		DDX_Control(pDX, IDC_BUTTON1, m_audRendPropButton);
		DDX_Control(pDX, IDC_CHECK1, m_DualAudioOutput);

		return;
	}
	DDX_Control(pDX, IDC_VOLUME_SMALL, m_smallStep);
	DDX_Control(pDX, IDC_COMBOVOLUME, m_mediumStep);
	DDX_Control(pDX, IDC_VOLUME_LARGE, m_largeStep);
	DDX_Control(pDX, IDC_SLIDER1, m_volumectrl);
	DDX_Control(pDX, IDC_SLIDER2, m_balancectrl);
	DDX_Control(pDX, IDC_SLIDER3, m_ampctrl);
	DDX_Control(pDX, IDC_CHECK4, m_dangerctrl);
	DDX_Slider(pDX, IDC_SLIDER1, m_nVolume);
	DDX_Slider(pDX, IDC_SLIDER2, m_nBalance);


}

BOOL CPPageAudio::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN && (pMsg->wParam == 'C' || pMsg->wParam == 'c') && GetKeyState(VK_CONTROL) < 0) {
		if (pMsg->hwnd == m_iAudioRendererCtrl.m_hWnd) {
			CStringW text;
			m_iAudioRendererCtrl.GetWindowText(text);
			CopyStringToClipboard(this->m_hWnd, text);
			return TRUE;
		}
	}

	return CPPageBase::PreTranslateMessage(pMsg);
}

BEGIN_MESSAGE_MAP(CPPageAudio, CPPageBase)
	ON_CBN_SELCHANGE(IDC_VOLUME_SMALL, OnVolumeStepChanged)
	ON_CBN_SELCHANGE(IDC_COMBOVOLUME, OnVolumeStepChanged)
	ON_CBN_SELCHANGE(IDC_VOLUME_LARGE, OnVolumeStepChanged)
	ON_WM_HSCROLL()
	ON_BN_CLICKED(IDC_CHECK4, OnDangerousVolume)
	ON_BN_CLICKED(IDC_CHECK5, OnMuteChanged)
	ON_CBN_SELCHANGE(IDC_AUDRND_COMBO, OnAudioRendererChange)
	ON_BN_CLICKED(IDC_BUTTON1, OnAudioRenderPropClick)
	ON_BN_CLICKED(IDC_CHECK1, OnDualAudioOutputCheck)
	ON_STN_DBLCLK(IDC_STATIC_BALANCE, OnBalanceTextDblClk)
	ON_BN_CLICKED(IDC_BUTTON2, OnBnClickedResetAudioPaths)
	ON_NOTIFY_EX(TTN_NEEDTEXTW, 0, OnToolTipNotify)
END_MESSAGE_MAP()

// CPPageAudio message handlers

BOOL CPPageAudio::OnInitDialog()
{
	__super::OnInitDialog();

	SetCursor(m_hWnd, IDC_AUDRND_COMBO, IDC_HAND);

	CAppSettings& s = AfxGetAppSettings();
	CString str;

	if (m_pageId == IDD_PPAGEAUDIO) {
		m_iAudioRendererCtrl.SetRedraw(FALSE);
		m_iSecAudioRendererCtrl.SetRedraw(FALSE);
	
		m_audioDevices.emplace_back(audioDeviceInfo_t{ AUDRNDT_MPC, CLSID_MpcAudioRenderer, GUID_NULL, AUDRNDT_MPC });
		str.Format(L"DirectSound: %s", ResStr(IDS_PPAGE_OUTPUT_SYS_DEF));
		m_audioDevices.emplace_back(audioDeviceInfo_t{ str, CLSID_DSoundRender, GUID_NULL, ""});
	
		// other DirectSound devices
		BeginEnumSysDev(CLSID_AudioRendererCategory, pMoniker) {
			CComPtr<IPropertyBag> pPB;
			if (SUCCEEDED(pMoniker->BindToStorage(0, 0, IID_IPropertyBag, (void**)&pPB))) {
				CComVariant var;
				// skip WaveOut
				if (pPB->Read(CComBSTR(L"WaveOutId"), &var, nullptr) == S_OK) {
					continue;
				}
	
				audioDeviceInfo_t audioDevice;
	
				var.Clear();
				if (pPB->Read(CComBSTR(L"CLSID"), &var, nullptr) == S_OK && var.vt == VT_BSTR) {
					audioDevice.clsid = GUIDFromCString(var.bstrVal);
				} else {
					continue;
				}
	
				var.Clear();
				if (pPB->Read(CComBSTR(L"DSGuid"), &var, nullptr) == S_OK && var.vt == VT_BSTR) {
					if (CString(var.bstrVal) == "{00000000-0000-0000-0000-000000000000}") {
						// skip Default DirectSound Device
						continue;
					}
					audioDevice.dsGuid = GUIDFromCString(var.bstrVal);
				}
	
				var.Clear();
				if (pPB->Read(CComBSTR(L"FriendlyName"), &var, nullptr) == S_OK && var.vt == VT_BSTR) {
					audioDevice.friendlyName = var.bstrVal;
					if (audioDevice.clsid == CLSID_MpcAudioRenderer) {
						audioDevice.friendlyName.AppendFormat(L" (%s)", ResStr(IDS_EXTERNAL));
					}
				} else {
					continue;
				}
	
				LPOLESTR olestr = nullptr;
				if (FAILED(pMoniker->GetDisplayName(0, 0, &olestr))) {
					continue;
				}
				audioDevice.displayName = olestr;
				CoTaskMemFree(olestr);
	
				m_audioDevices.emplace_back(audioDevice);
			}
		}
		EndEnumSysDev;
	
		m_audioDevices.emplace_back(audioDeviceInfo_t{ AUDRNDT_NULL_COMP, CLSID_NullAudioRenderer, GUID_NULL, AUDRNDT_NULL_COMP });
		m_audioDevices.emplace_back(audioDeviceInfo_t{ AUDRNDT_NULL_UNCOMP, CLSID_NullUAudioRenderer, GUID_NULL, AUDRNDT_NULL_UNCOMP });
	
		m_iAudioRenderer = 0;
		for (size_t idx = 0; idx < m_audioDevices.size(); idx++) {
			if (s.strAudioRendererDisplayName == m_audioDevices[idx].displayName) {
				m_iAudioRenderer = idx;
				break;
			}
		}
	
		m_iSecAudioRenderer = (m_iAudioRenderer == 0) ? 1 : 0;
		for (size_t idx = 0; idx < m_audioDevices.size(); idx++) {
			if (s.strAudioRendererDisplayName2 == m_audioDevices[idx].displayName) {
				if (idx != m_iAudioRenderer) {
					m_iSecAudioRenderer = idx;
				}
				break;
			}
		}
	
		DLog(L"Audio devices:");
		for (size_t i = 0; i < m_audioDevices.size(); i++) {
			const auto& audioDevice = m_audioDevices[i];
			DLog(L"%s, %s, %s, %s", CStringFromGUID(audioDevice.clsid), CStringFromGUID(audioDevice.dsGuid), audioDevice.displayName, audioDevice.friendlyName);
	
			m_iAudioRendererCtrl.AddString(audioDevice.friendlyName);
			if (i != m_iAudioRenderer) {
				AddStringData(m_iSecAudioRendererCtrl, audioDevice.friendlyName, i);
			}
		}
		m_iAudioRendererCtrl.SetCurSel(m_iAudioRenderer);
		SelectByItemData(m_iSecAudioRendererCtrl, m_iSecAudioRenderer);
	
		CorrectComboListWidth(m_iAudioRendererCtrl);
		m_iAudioRendererCtrl.SetRedraw(TRUE);
		m_iAudioRendererCtrl.Invalidate();
		m_iAudioRendererCtrl.UpdateWindow();
	
		m_iSecAudioRendererCtrl.SetDroppedWidth(m_iAudioRendererCtrl.GetDroppedWidth());
		m_iSecAudioRendererCtrl.SetRedraw(TRUE);
		m_iSecAudioRendererCtrl.Invalidate();
		m_iSecAudioRendererCtrl.UpdateWindow();
	
		m_DualAudioOutput.SetCheck(s.fDualAudioOutput);
		OnDualAudioOutputCheck();
		// Other audio controls now belong to the dedicated volume/output page.
		for (UINT id : {IDC_SLIDER1, IDC_SLIDER2, IDC_SLIDER3, IDC_CHECK4, IDC_STATIC4,
			IDC_STATIC_BALANCE, IDC_CHECK2, IDC_EDIT4, IDC_BUTTON2, IDC_CHECK3}) {
			if (auto* wnd = GetDlgItem(id)) wnd->ShowWindow(SW_HIDE);
		}
		CRect band(0, 52, 296, 210); MapDialogRect(&band);
		for (CWnd* child = GetWindow(GW_CHILD); child; child = child->GetWindow(GW_HWNDNEXT)) {
			if (child->GetDlgCtrlID() != IDC_STATIC) continue;
			CRect rect; child->GetWindowRect(&rect); ScreenToClient(&rect);
			if (band.PtInRect(rect.TopLeft())) child->ShowWindow(SW_HIDE);
		}
		OnAudioRendererChange();
		SetModified(FALSE);
		return TRUE;
	}
	LoadVolumeSteps();

	m_dangerctrl.SetCheck(s.bCompactDangerousVolume);
	m_ampctrl.SetRange(100, s.bCompactDangerousVolume ? 500 : 200);
	m_ampctrl.SetPos(s.CompactVolumeLimit());
	RefreshAmplification();
	m_volumectrl.SetTicFreq(10);
	m_balancectrl.SetRange(-100, 100);
	m_balancectrl.SetLineSize(2);
	m_balancectrl.SetPageSize(2);
	m_balancectrl.SetTicFreq(20);
	m_nVolume = m_oldVolume = s.nVolume;
	m_nBalance = s.nBalance;
	CheckDlgButton(IDC_CHECK5, AfxGetAppSettings().fMute ? BST_CHECKED : BST_UNCHECKED);

	UpdateData(FALSE);

	CreateToolTip();

	return TRUE;
}

void CPPageAudio::SyncLiveVolume()
{
	if (!GetSafeHwnd() || m_pageId != IDD_PREF_VOLUME_STEPS) return;
	const auto& s = AfxGetAppSettings();
	m_nVolume = m_oldVolume = s.nVolume;
	m_volumectrl.SetRange(0, s.CompactVolumeLimit());
	m_volumectrl.SetPos(m_nVolume);
	m_nBalance = s.nBalance;
	m_balancectrl.SetPos(m_nBalance);
	CheckDlgButton(IDC_CHECK5, AfxGetAppSettings().fMute ? BST_CHECKED : BST_UNCHECKED);
}

void CPPageAudio::RevertPending()
{
	if (!GetSafeHwnd()) return;
	const auto& s = AfxGetAppSettings();
	if (m_pageId == IDD_PPAGEAUDIO) {
		int primary = 0;
		for (size_t i = 0; i < m_audioDevices.size(); ++i) {
			if (m_audioDevices[i].displayName == s.strAudioRendererDisplayName) { primary = static_cast<int>(i); break; }
		}
		m_iAudioRendererCtrl.SetCurSel(primary);
		OnAudioRendererChange();
		for (size_t i = 0; i < m_audioDevices.size(); ++i) {
			if (m_audioDevices[i].displayName == s.strAudioRendererDisplayName2 && static_cast<int>(i) != primary) {
				SelectByItemData(m_iSecAudioRendererCtrl, i); break;
			}
		}
		m_DualAudioOutput.SetCheck(s.fDualAudioOutput);
		OnDualAudioOutputCheck();
	} else {
		LoadVolumeSteps();
		m_dangerctrl.SetCheck(s.bCompactDangerousVolume);
		m_ampctrl.SetRange(100, s.bCompactDangerousVolume ? 500 : 200);
		m_ampctrl.SetPos(s.CompactVolumeLimit());
		RefreshAmplification();
		SyncLiveVolume();
	}
	SetModified(FALSE);
}

BOOL CPPageAudio::OnApply()
{
	if (!UpdateData()) return FALSE;

	CAppSettings& s = AfxGetAppSettings();

	if (m_pageId == IDD_PPAGEAUDIO) {
		m_iAudioRenderer = m_iAudioRendererCtrl.GetCurSel();
		m_iSecAudioRenderer = (int)GetCurItemData(m_iSecAudioRendererCtrl);
		if (m_iAudioRenderer < 0 || m_iSecAudioRenderer < 0 ||
			static_cast<size_t>(m_iAudioRenderer) >= m_audioDevices.size() ||
			static_cast<size_t>(m_iSecAudioRenderer) >= m_audioDevices.size()) {
			return FALSE;
		}
	
		s.strAudioRendererDisplayName  = m_audioDevices[m_iAudioRenderer].displayName;
		s.strAudioRendererDisplayName2 = m_audioDevices[m_iSecAudioRenderer].displayName;
		s.fDualAudioOutput             = !!m_DualAudioOutput.GetCheck();
		return __super::OnApply();
	}
	if (m_smallStep.GetCurSel() != CB_ERR) s.nVolumeStepSmall = GetCurItemData(m_smallStep);
	if (m_mediumStep.GetCurSel() != CB_ERR) s.nVolumeStep = GetCurItemData(m_mediumStep);
	if (m_largeStep.GetCurSel() != CB_ERR) s.nVolumeStepLarge = GetCurItemData(m_largeStep);
	AfxGetMainFrame()->m_wndToolBar.m_volctrl.SetPageSize(s.nVolumeStep);

	s.bCompactDangerousVolume = !!m_dangerctrl.GetCheck();
	s.nCompactVolumeMax = m_ampctrl.GetPos();
	s.nVolume = m_oldVolume = std::clamp(s.nVolume, 0, s.CompactVolumeLimit());
	auto& toolbar = AfxGetMainFrame()->m_wndToolBar;
	toolbar.m_volctrl.SetRange(0, s.CompactVolumeLimit());
	toolbar.Volume = s.nVolume;
	toolbar.m_volctrl.Invalidate(FALSE);
	SyncLiveVolume();

	return __super::OnApply();
}

void CPPageAudio::LoadVolumeSteps()
{
	const auto& s = AfxGetAppSettings();
	const auto fill = [](CComboBox& combo, int current) {
		combo.ResetContent();
		for (int step = 1; step <= 50; ++step) {
			if (step > 10 && step != 15 && step != 20 && step != 25 && step != 50 && step != current) continue;
			CString label; label.Format(L"%d%%", step);
			AddStringData(combo, label, step);
		}
		SelectByItemData(combo, current);
	};
	fill(m_smallStep, s.nVolumeStepSmall);
	fill(m_mediumStep, s.nVolumeStep);
	fill(m_largeStep, s.nVolumeStepLarge);
}

void CPPageAudio::RefreshAmplification()
{
	const int limit = m_dangerctrl.GetCheck() ? 500 : 200;
	const int value = std::clamp(m_ampctrl.GetPos(), 100, limit);
	m_ampctrl.SetRange(100, limit);
	m_ampctrl.SetTicFreq(limit == 500 ? 50 : 10);
	m_ampctrl.SetPos(value);
	CString label;
	label.Format(L"%d%%", value);
	SetDlgItemText(IDC_STATIC4, label);
	// The proposed amplification ceiling is staged; live volume follows the applied ceiling.
	const auto& s = AfxGetAppSettings();
	m_volumectrl.SetRange(0, s.CompactVolumeLimit());
	m_volumectrl.SetPos(s.nVolume);
}

void CPPageAudio::OnMuteChanged()
{
	if (m_pageId != IDD_PREF_VOLUME_STEPS) return;
	auto* frame = AfxGetMainFrame();
	if (AfxGetAppSettings().fMute != (IsDlgButtonChecked(IDC_CHECK5) == BST_CHECKED)) {
		Preview(IDC_CHECK5,[frame,old=AfxGetAppSettings().fMute] {
			if(AfxGetAppSettings().fMute!=old) frame->SendMessageW(WM_COMMAND,ID_VOLUME_MUTE);
		});
		frame->SendMessageW(WM_COMMAND, ID_VOLUME_MUTE);
	}
	SyncLiveVolume();
}

void CPPageAudio::OnDangerousVolume()
{
	RefreshAmplification();
	SetModified();
}

void CPPageAudio::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	if (pScrollBar && *pScrollBar == m_ampctrl) {
		RefreshAmplification();
	}
	else if (pScrollBar && *pScrollBar == m_volumectrl) {
		UpdateData();
		Preview(IDC_SLIDER1,[old=AfxGetAppSettings().nVolume] { AfxGetMainFrame()->m_wndToolBar.Volume=old; });
		AfxGetMainFrame()->m_wndToolBar.Volume = m_nVolume;
		SyncLiveVolume();
		return;
	}
	else if (pScrollBar && *pScrollBar == m_balancectrl) {
		UpdateData();
		Preview(IDC_SLIDER2,[old=AfxGetAppSettings().nBalance] {
			AfxGetAppSettings().nBalance=old; AfxGetMainFrame()->SetBalance(old);
		});
		AfxGetAppSettings().nBalance = m_nBalance;
		AfxGetMainFrame()->SetBalance(m_nBalance);
		return;
	}

	SetModified();

	__super::OnHScroll(nSBCode, nPos, pScrollBar);
}

void CPPageAudio::ShowPPage(CUnknown* (WINAPI * CreateInstance)(LPUNKNOWN lpunk, HRESULT* phr))
{
	if (!CreateInstance) {
		return;
	}

	HRESULT hr;
	CUnknown* pObj = CreateInstance(nullptr, &hr);

	if (!pObj) {
		return;
	}

	CComPtr<IUnknown> pUnk = (IUnknown*)(INonDelegatingUnknown*)pObj;

	if (SUCCEEDED(hr)) {
		if (CComQIPtr<ISpecifyPropertyPages> pSPP = pUnk.p) {
			CComPropertySheet ps(ResStr(IDS_PROPSHEET_PROPERTIES), this);
			ps.AddPages(pSPP);
			ps.DoModal();
		}
	}
}

void CPPageAudio::OnAudioRendererChange()
{
	UpdateData();

	m_iAudioRenderer = m_iAudioRendererCtrl.GetCurSel();

	BOOL flag = FALSE;
	auto& displayName = m_audioDevices[m_iAudioRenderer].displayName;
	if (displayName == AUDRNDT_MPC) {
		flag = TRUE;
	} else {
		BeginEnumSysDev(CLSID_AudioRendererCategory, pMoniker) {
			LPOLESTR olestr = nullptr;
			if (FAILED(pMoniker->GetDisplayName(0, 0, &olestr))) {
				continue;
			}

			CStringW str(olestr);
			CoTaskMemFree(olestr);

			if (str == m_audioDevices[m_iAudioRenderer].displayName) {
				CComPtr<IBaseFilter> pBF;
				HRESULT hr = pMoniker->BindToObject(nullptr, nullptr, IID_PPV_ARGS(&pBF));
				if (SUCCEEDED(hr)) {
					if (CComQIPtr<ISpecifyPropertyPages> pSPP = pBF.p) {
						flag = TRUE;
						break;
					}
				}
			}
		}
		EndEnumSysDev
	}

	m_audRendPropButton.EnableWindow(flag);

	m_iSecAudioRenderer = static_cast<int>(GetCurItemData(m_iSecAudioRendererCtrl));
	m_iSecAudioRendererCtrl.ResetContent();

	if (m_iSecAudioRenderer == m_iAudioRenderer) {
		m_iSecAudioRenderer = (m_iAudioRenderer == 0) ? 1 : 0;
	}

	for (size_t i = 0; i < m_audioDevices.size(); i++) {
		const auto& audioDevice = m_audioDevices[i];
		if (i != m_iAudioRenderer) {
			AddStringData(m_iSecAudioRendererCtrl, audioDevice.friendlyName, i);
		}
	}

	SelectByItemData(m_iSecAudioRendererCtrl, m_iSecAudioRenderer);

	SetModified();
}

void CPPageAudio::OnAudioRenderPropClick()
{
	auto& displayName = m_audioDevices[m_iAudioRenderer].displayName;

	if (displayName == AUDRNDT_MPC) {
		ShowPPage(CreateInstance<CMpcAudioRenderer>);
	} else {
		BeginEnumSysDev(CLSID_AudioRendererCategory, pMoniker) {
			LPOLESTR olestr = nullptr;
			if (FAILED(pMoniker->GetDisplayName(0, 0, &olestr))) {
				continue;
			}

			CStringW str(olestr);
			CoTaskMemFree(olestr);

			if (str == displayName) {
				CComPtr<IBaseFilter> pBF;
				HRESULT hr = pMoniker->BindToObject(nullptr, nullptr, IID_PPV_ARGS(&pBF));
				if (SUCCEEDED(hr)) {
					if (CComQIPtr<ISpecifyPropertyPages> pSPP = pBF.p) {
						CComPropertySheet ps(ResStr(IDS_PROPSHEET_PROPERTIES), this);
						ps.AddPages(pSPP);
						ps.DoModal();
					}
				}
				break;
			}
		}
		EndEnumSysDev
	}
}

void CPPageAudio::OnDualAudioOutputCheck()
{
	m_iSecAudioRendererCtrl.EnableWindow(!!m_DualAudioOutput.GetCheck());

	SetModified();
}

void CPPageAudio::OnBalanceTextDblClk()
{
	// double click on text "Balance" resets the balance to zero
	m_nBalance = 0;
	m_balancectrl.SetPos(m_nBalance);

	Preview(IDC_SLIDER2,[old=AfxGetAppSettings().nBalance] {
			AfxGetAppSettings().nBalance=old; AfxGetMainFrame()->SetBalance(old);
		});
		AfxGetAppSettings().nBalance = m_nBalance;
	AfxGetMainFrame()->SetBalance(m_nBalance);
}

void CPPageAudio::OnBnClickedResetAudioPaths()
{
	CAppSettings& s = AfxGetAppSettings();

	m_sAudioPaths = DEFAULT_AUDIO_PATHS;
	m_sAudioPaths.Append(ResStr(IDS_ADDITIONAL_AUDIO_PATHS));

	UpdateData(FALSE);

	SetModified();
}

void CPPageAudio::OnCancel()
{
	__super::OnCancel();
}

BOOL CPPageAudio::OnToolTipNotify(UINT id, NMHDR* pNMHDR, LRESULT* pResult)
{
	TOOLTIPTEXTW* pTTT = (TOOLTIPTEXTW*)pNMHDR;

	UINT_PTR nID = pNMHDR->idFrom;

	if (pTTT->uFlags & TTF_IDISHWND) {
		nID = ::GetDlgCtrlID((HWND)nID);
	}

	if (nID == 0) {
		return FALSE;
	}

	static CString strTipText;

	if (nID == IDC_SLIDER1) {
		strTipText.Format(L"%d%%", m_nVolume);
	}
	else if (nID == IDC_SLIDER3) {
		strTipText.Format(L"%d%%", m_ampctrl.GetPos());
	}
	else if (nID == IDC_SLIDER2) {
		if (m_nBalance > 0) {
			strTipText.Format(L"R +%d%%", m_nBalance);
		}
		else if (m_nBalance < 0) {
			strTipText.Format(L"L +%d%%", -m_nBalance);
		}
		else { //if (m_nBalance == 0)
			strTipText = L"L = R";
		}
	}
	else {
		return FALSE;
	}

	pTTT->lpszText = (LPWSTR)(LPCWSTR)strTipText;

	*pResult = 0;

	return TRUE;
}

