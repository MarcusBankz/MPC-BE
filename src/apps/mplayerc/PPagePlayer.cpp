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
#include "MainFrm.h"
#include "PPagePlayer.h"
#include "DSUtil/Filehandle.h"

// CPPagePlayer dialog

IMPLEMENT_DYNAMIC(CPPagePlayer, CPPageBase)
CPPagePlayer::CPPagePlayer(UINT id)
	: CPPageBase(id), m_id(id)
{
}

void CPPagePlayer::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);

	if (m_id == IDD_PREF_HISTORY) {
		DDX_Check(pDX, IDC_CHECK11,  m_bSavePnSZoom);
		DDX_Check(pDX, IDC_REMEMBER_ROTATION, m_bRememberRotation);
		DDX_Check(pDX, IDC_CHECK1,   m_bKeepHistory);
		DDX_Check(pDX, IDC_DVD_POS,  m_bRememberDVDPos);
		DDX_Check(pDX, IDC_FILE_POS, m_bRememberFilePos);
		DDX_Check(pDX, IDC_CHECK2,   m_bRememberPlaylistItems);
		DDX_Check(pDX, IDC_CHECK4,   m_bRecentFilesShowUrlTitle);
		DDX_Control(pDX, IDC_EDIT3,  m_edtHistoryEntriesMax);
		DDX_Control(pDX, IDC_SPIN3,  m_spnHistoryEntriesMax);
		DDX_Control(pDX, IDC_EDIT1,  m_edtRecentFiles);
		DDX_Control(pDX, IDC_SPIN1,  m_spnRecentFiles);
		DDX_Check(pDX, IDC_CHECK8, m_bRememberSelectedTracks);
	} else if (m_id == IDD_PREF_STORAGE) {
		DDX_Radio(pDX, IDC_RADIO4,   m_iSetsLocation);
	} else if (m_id == IDD_PREF_MENUS) {
		DDX_Control(pDX, IDC_COMBO1, m_cbTitleBarPrefix);
	} else if (m_id == IDD_PREF_TIMELINE) {
		DDX_Control(pDX, IDC_COMBO2, m_cbSeekBarText);
	} else {
		DDX_Radio(pDX, IDC_RADIO1,   m_iMultipleInst);
		DDX_Check(pDX, IDC_CHECK10,  m_bHideCDROMsSubMenu);
		DDX_Control(pDX, IDC_EDIT2,  m_edtNetworkTimeout);
		DDX_Control(pDX, IDC_SPIN2,  m_spnNetworkTimeout);
		DDX_Control(pDX, IDC_EDIT4,  m_edtNetworkReceiveTimeout);
		DDX_Control(pDX, IDC_SPIN4,  m_spnNetworkReceiveTimeout);
	}
}

BEGIN_MESSAGE_MAP(CPPagePlayer, CPPageBase)
	ON_BN_CLICKED(IDC_RESET_SETTINGS, OnResetSettings)
	ON_BN_CLICKED(IDC_EXPORT_SETTINGS, OnExportSettings)
	ON_UPDATE_COMMAND_UI(IDC_DVD_POS, OnUpdateKeepHistory)
	ON_UPDATE_COMMAND_UI(IDC_FILE_POS, OnUpdateKeepHistory)
END_MESSAGE_MAP()

// CPPagePlayer message handlers

BOOL CPPagePlayer::OnInitDialog()
{
	__super::OnInitDialog();
	const auto& s = AfxGetAppSettings();
	if (m_id == IDD_PREF_HISTORY) {
		UDACCEL acc;
		m_edtHistoryEntriesMax.SetRange(100, 900);
		m_spnHistoryEntriesMax.SetRange(100, 900);
		m_spnHistoryEntriesMax.SetPos(s.nHistoryEntriesMax);
		acc = { 0, 100 };
		m_spnHistoryEntriesMax.SetAccel(1, &acc);
		m_edtRecentFiles.SetRange(APP_RECENTFILES_MIN, APP_RECENTFILES_MAX);
		m_spnRecentFiles.SetRange(APP_RECENTFILES_MIN, APP_RECENTFILES_MAX);
		m_spnRecentFiles.SetPos(s.iRecentFilesNumber);
		acc = {0, 5};
		m_spnRecentFiles.SetAccel(1, &acc);
	} else if (m_id == IDD_PREF_STORAGE) {
		CProfile& profile = AfxGetProfile();
		m_iCurSetsLocation = profile.GetSettingsLocation();
		m_iSetsLocation = m_iCurSetsLocation;
		UpdateData(FALSE);
		if (m_iSetsLocation != SETS_REGISTRY && ::PathFileExistsW(profile.GetIniPath())) {
			HANDLE hDir = CreateFileW(profile.GetIniPath(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
				OPEN_EXISTING, 0, nullptr);
			if (hDir == INVALID_HANDLE_VALUE) {
				GetDlgItem(IDC_RADIO4)->EnableWindow(FALSE);
				if (m_iSetsLocation == SETS_PROGRAMDIR) {
					GetDlgItem(IDC_RADIO5)->EnableWindow(FALSE);
					ExplainStorage(L"The current settings file cannot be opened for writing. Check its permissions or whether another program has locked it.");
				}
				return TRUE;
			}
			CloseHandle(hDir);
		}
	
		{
			CString iniDirPath = GetProgramDir();
			HANDLE hDir = CreateFileW(iniDirPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
				OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
			if (hDir == INVALID_HANDLE_VALUE) {
				ExplainStorage(L"The player folder is not writable. Choose User profile or move the portable player to a writable folder.");
			} else CloseHandle(hDir);
		}
		return TRUE;
	} else if (m_id == IDD_PREF_MENUS) {
		SetDlgItemInt(IDC_CAPTION_SCALE,s.captionScale);
		m_cbTitleBarPrefix.AddString(ResStr(IDS_TEXTBAR_NOTHING));
		m_cbTitleBarPrefix.AddString(ResStr(IDS_TEXTBAR_FILENANE));
		m_cbTitleBarPrefix.AddString(ResStr(IDS_TEXTBAR_TITLE));
		m_cbTitleBarPrefix.AddString(ResStr(IDS_TEXTBAR_FULLPATH));
		CorrectComboListWidth(m_cbTitleBarPrefix);
		if (CB_ERR == m_cbTitleBarPrefix.SetCurSel(s.iTitleBarTextStyle)) {
			m_cbTitleBarPrefix.SetCurSel(TEXTBAR_FILENAME);
		}
	} else if (m_id == IDD_PREF_TIMELINE) {
		m_cbSeekBarText.AddString(ResStr(IDS_TEXTBAR_NOTHING));
		m_cbSeekBarText.AddString(ResStr(IDS_TEXTBAR_FILENANE));
		m_cbSeekBarText.AddString(ResStr(IDS_TEXTBAR_TITLE));
		m_cbSeekBarText.AddString(ResStr(IDS_TEXTBAR_FULLPATH));
		CorrectComboListWidth(m_cbSeekBarText);
		if (CB_ERR == m_cbSeekBarText.SetCurSel(s.iSeekBarTextStyle)) {
			m_cbSeekBarText.SetCurSel(TEXTBAR_TITLE);
		}
	} else {
		// Keep legacy localized resources, but hide migrated sections.
		const UINT ids[] = {IDC_RADIO4, IDC_RADIO5, IDC_RADIO6, IDC_COMBO1, IDC_COMBO2,
			IDC_CHECK9, IDC_CHECK11, IDC_CHECK1, IDC_DVD_POS, IDC_FILE_POS, IDC_CHECK2, IDC_CHECK4,
			IDC_EDIT3, IDC_SPIN3, IDC_EDIT1, IDC_SPIN1, IDC_EDIT2, IDC_EDIT4, IDC_SPIN2, IDC_SPIN4, IDC_CHECK3};
		for (UINT id : ids) if (auto* wnd = GetDlgItem(id)) wnd->ShowWindow(SW_HIDE);
		CRect left(0, 77, 122, 191), history(123, 0, 296, 134);
		CRect network(123, 191, 296, 264);
		MapDialogRect(&left); MapDialogRect(&history); MapDialogRect(&network);
		for (CWnd* child = GetWindow(GW_CHILD); child; child = child->GetWindow(GW_HWNDNEXT)) {
			if (child->GetDlgCtrlID() != IDC_STATIC) continue;
			CRect rect; child->GetWindowRect(&rect); ScreenToClient(&rect);
			if (left.PtInRect(rect.TopLeft()) || history.PtInRect(rect.TopLeft()) || network.PtInRect(rect.TopLeft())) child->ShowWindow(SW_HIDE);
		}
		// Reflow the two surviving groups after hiding migrated controls.
		// Identify group boxes by template positions, independent of localized text.
		if (m_id == IDD_PPAGEPLAYER) {
			auto move = [this](CWnd* wnd, CRect rect) {
				if (wnd) { MapDialogRect(&rect); wnd->MoveWindow(rect); }
			};
			CRect open(5, 5, 120, 76), other(124, 135, 291, 190);
			MapDialogRect(&open); MapDialogRect(&other);
			for (CWnd* child = GetWindow(GW_CHILD); child; child = child->GetWindow(GW_HWNDNEXT)) {
				if (child->GetDlgCtrlID() != IDC_STATIC) continue;
				CRect rect; child->GetWindowRect(&rect); ScreenToClient(&rect);
				if (rect.TopLeft() == open.TopLeft()) move(child, CRect(5, 5, 291, 76));
				else if (rect.TopLeft() == other.TopLeft()) move(child, CRect(5, 83, 291, 119));
			}
			move(GetDlgItem(IDC_RADIO2), CRect(12, 17, 282, 33));
			move(GetDlgItem(IDC_RADIO3), CRect(12, 35, 282, 51));
			move(GetDlgItem(IDC_RADIO1), CRect(12, 53, 282, 69));
			move(GetDlgItem(IDC_CHECK10), CRect(12, 97, 282, 112));
		}
	}
	RevertPending();
	return TRUE;
}

void CPPagePlayer::RevertPending()
{
	if (!GetSafeHwnd()) return;
	m_loading = true;
	const auto& s = AfxGetAppSettings();
	if (m_id == IDD_PREF_HISTORY) {
		m_bKeepHistory = s.bKeepHistory;
		m_bRememberDVDPos = s.bRememberDVDPos;
		m_bRememberFilePos = s.bRememberFilePos;
		m_bSavePnSZoom = s.bSavePnSZoom;
		m_bRememberRotation = s.bRememberRotation;
		m_bRememberPlaylistItems = s.bRememberPlaylistItems;
		m_bRecentFilesShowUrlTitle = s.bRecentFilesShowUrlTitle;
		m_bRememberSelectedTracks = s.bRememberSelectedTracks;
		m_spnHistoryEntriesMax.SetPos(s.nHistoryEntriesMax);
		m_spnRecentFiles.SetPos(s.iRecentFilesNumber);
	} else if (m_id == IDD_PREF_STORAGE) {
		m_iCurSetsLocation = AfxGetProfile().GetSettingsLocation();
		m_iSetsLocation = m_iCurSetsLocation;
	} else if (m_id == IDD_PREF_MENUS) {
		m_cbTitleBarPrefix.SetCurSel(s.iTitleBarTextStyle);
		SetDlgItemInt(IDC_CAPTION_SCALE,s.captionScale);
	} else if (m_id == IDD_PREF_TIMELINE) {
		m_cbSeekBarText.SetCurSel(s.iSeekBarTextStyle);
	} else {
		m_iMultipleInst = s.iMultipleInst;
		m_bHideCDROMsSubMenu = s.bHideCDROMsSubMenu;
		m_edtNetworkTimeout = s.iNetworkTimeout;
		m_edtNetworkTimeout.SetRange(APP_NETTIMEOUT_MIN, APP_NETTIMEOUT_MAX);
		m_spnNetworkTimeout.SetRange(APP_NETTIMEOUT_MIN, APP_NETTIMEOUT_MAX);
	
		m_edtNetworkReceiveTimeout = s.iNetworkReceiveTimeout;
		m_edtNetworkReceiveTimeout.SetRange(APP_NETRECEIVETIMEOUT_MIN, APP_NETRECEIVETIMEOUT_MAX);
		m_spnNetworkReceiveTimeout.SetRange(APP_NETRECEIVETIMEOUT_MIN, APP_NETRECEIVETIMEOUT_MAX);
	}
	UpdateData(FALSE);
	m_loading = false;
	SetModified(FALSE);
}

void CPPagePlayer::ExplainStorage(LPCWSTR reason)
{
	auto radio=GetDlgItem(IDC_RADIO6);
	radio->EnableWindow(FALSE);
	CRect rect;
	radio->GetWindowRect(rect);
	ScreenToClient(rect);
	if(storageTip.Create(this,TTS_ALWAYSTIP|TTS_NOPREFIX)) {
		storageTip.SetMaxTipWidth(360);
		storageTip.AddTool(this,reason,rect,1);
	}
}

BOOL CPPagePlayer::PreTranslateMessage(MSG* msg)
{
	if(storageTip.GetSafeHwnd()) storageTip.RelayEvent(msg);
	return CPPageBase::PreTranslateMessage(msg);
}

BOOL CPPagePlayer::OnCommand(WPARAM w, LPARAM l)
{
	if(m_id==IDD_PREF_MENUS && LOWORD(w)==IDC_CAPTION_DEFAULT && HIWORD(w)==BN_CLICKED)
		SetDlgItemInt(IDC_CAPTION_SCALE,100);
	if (!m_loading && l && (HIWORD(w) == BN_CLICKED || HIWORD(w) == CBN_SELCHANGE || HIWORD(w) == EN_CHANGE)) SetModified();
	return CPPageBase::OnCommand(w, l);
}

BOOL CPPagePlayer::OnApply()
{
	if (!UpdateData()) return FALSE;
	auto& s = AfxGetAppSettings();
	auto pFrame = AfxGetMainFrame();
	if (m_id == IDD_PREF_HISTORY) {
		s.bKeepHistory = !!m_bKeepHistory;
		s.bRememberDVDPos = !!m_bRememberDVDPos;
		s.bRememberFilePos = !!m_bRememberFilePos;
		s.bSavePnSZoom = !!m_bSavePnSZoom;
		s.bRememberRotation = !!m_bRememberRotation;
		s.bRememberPlaylistItems = !!m_bRememberPlaylistItems;
		s.bRecentFilesShowUrlTitle = !!m_bRecentFilesShowUrlTitle;
		s.bRememberSelectedTracks = !!m_bRememberSelectedTracks;
		if (!m_bKeepHistory) {
			// Empty the "Recent" jump list
			CComPtr<IApplicationDestinations> pDests;
			HRESULT hr = pDests.CoCreateInstance(CLSID_ApplicationDestinations, nullptr, CLSCTX_INPROC_SERVER);
			if (SUCCEEDED(hr)) {
				hr = pDests->RemoveAllDestinations();
			}
	
			// Don't clear AfxGetAppSettings().strLastOpenFile here.
			// Don't clear AfxGetMyApp()->m_HistoryFile here.
		}
	
		const unsigned hemax = std::clamp(RoundUp(m_edtHistoryEntriesMax, 100), 100u, 900u);
		if (s.nHistoryEntriesMax != hemax) {
			auto& historyFile = AfxGetMyApp()->m_HistoryFile;
			const unsigned n = historyFile.GetSessionsCount();
			if (hemax < n) {
				CStringW message;
				message.Format(IDS_HISTORY_REDUCE_QUESTION, n, hemax);
				if (IDYES == AfxMessageBox(message, MB_ICONQUESTION | MB_YESNO)) {
					s.nHistoryEntriesMax = hemax;
					historyFile.TrunkFile(hemax);
				}
				else {
					m_spnHistoryEntriesMax.SetPos(s.nHistoryEntriesMax);
				}
			}
			else {
				s.nHistoryEntriesMax = hemax;
				historyFile.SetMaxCount(hemax);
			}
		}
	
		s.iRecentFilesNumber = m_edtRecentFiles;
	} else if (m_id == IDD_PREF_STORAGE) {
		// Check if the settings location needs to be changed
		CProfile& profile = AfxGetProfile();
		if (m_iSetsLocation != m_iCurSetsLocation) {
			pFrame->m_wndPlaylistBar.TDeleteAllPlaylists();
			AfxGetMyApp()->ChangeSettingsLocation((SettingsLocation)m_iSetsLocation);
			pFrame->m_wndPlaylistBar.TSaveAllPlaylists();
			m_iCurSetsLocation = m_iSetsLocation;
		}
	} else if (m_id == IDD_PREF_MENUS) {
		BOOL valid=FALSE;
		const UINT scale=GetDlgItemInt(IDC_CAPTION_SCALE,&valid,FALSE);
		if(valid) s.captionScale=(int)std::clamp<UINT>(scale,75,200);
		SetDlgItemInt(IDC_CAPTION_SCALE,s.captionScale);
		pFrame->RecalcLayout();
		pFrame->RedrawWindow(nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
		int i = m_cbTitleBarPrefix.GetCurSel();
		if (s.iTitleBarTextStyle != i) {
			s.iTitleBarTextStyle = i;
			pFrame->UpdateWindowTitle();
		}
	} else if (m_id == IDD_PREF_TIMELINE) {
		s.iSeekBarTextStyle = m_cbSeekBarText.GetCurSel();
	} else {
		if (s.iMultipleInst != m_iMultipleInst && CPPageFormats::ShellExtExists()) {
			CRegKey key;
			if (ERROR_SUCCESS == key.Create(HKEY_CURRENT_USER, shellExtKeyName)) {
				key.SetDWORDValue(IDS_RS_MULTIINST, m_iMultipleInst);
				key.Close();
			}
	
			if (ERROR_SUCCESS == key.Create(HKEY_LOCAL_MACHINE, shellExtKeyName)) {
				key.SetDWORDValue(IDS_RS_MULTIINST, m_iMultipleInst);
				key.Close();
			}
		}
	
		s.iMultipleInst = m_iMultipleInst;
		s.bHideCDROMsSubMenu = !!m_bHideCDROMsSubMenu;
	}
	return CPPageBase::OnApply();
}

void CPPagePlayer::OnUpdateKeepHistory(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED);
}

void CPPagePlayer::OnResetSettings()
{
	if (MessageBoxW(ResStr(IDS_RESET_SETTINGS_WARNING), ResStr(IDS_RESET_SETTINGS), MB_ICONEXCLAMATION | MB_YESNO | MB_DEFBUTTON2) == IDYES) {
		AfxGetAppSettings().bResetSettings = true;
		AfxGetMainFrame()->m_wndPlaylistBar.TDeleteAllPlaylists();
		GetParent()->PostMessageW(WM_CLOSE);
	}
}

void CPPagePlayer::OnExportSettings()
{
	if (GetParent()->GetDlgItem(ID_APPLY_NOW)->IsWindowEnabled()) {
		int ret = MessageBoxW(ResStr(IDS_EXPORT_SETTINGS_WARNING), ResStr(IDS_EXPORT_SETTINGS), MB_ICONEXCLAMATION | MB_YESNOCANCEL);

		if (ret == IDCANCEL) {
			return;
		} else if (ret == IDYES) {
			if (!GetParent()->SendMessage(PSM_APPLY)) return;
		}
	}

	AfxGetMyApp()->ExportSettings();
	SetFocus();
}
