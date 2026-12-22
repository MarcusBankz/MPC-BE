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
#include "CompactABTips.h"
#include <ExtLib/ui/TreePropSheet/PropPageFrameDefault.h>
#include <HighDPI.h>

namespace {
constexpr UINT WM_PREF_REFRESH_FOOTER = WM_APP + 0x5A1;
constexpr UINT WM_PREF_LAYOUT = WM_APP + 0x5A2;
// Native page initialization and restoration can emit EN_CHANGE/CBN_SELCHANGE.
// Preserve the outer guard during nested property-sheet messages.
class ScopedPageRefresh {
	bool& m_flag;
	const bool m_previous;
public:
	explicit ScopedPageRefresh(bool& flag) : m_flag(flag), m_previous(flag) { m_flag = true; }
	~ScopedPageRefresh() { m_flag = m_previous; }
};
}

BOOL CCompactAudioTrackPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	RevertPending();
	return TRUE;
}

BOOL CCompactAudioTrackPrefs::OnSetActive()
{
	SyncAudioShift();
	return CPPageBase::OnSetActive();
}

void CCompactAudioTrackPrefs::SyncAudioShift()
{
	if (!GetSafeHwnd()) return;
	const auto& s = AfxGetAppSettings();
	const bool loading = m_loading;
	m_loading = true;
	if ((IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED) == m_initialShiftEnabled) {
		CheckDlgButton(IDC_CHECK1, s.bAudioTimeShift ? BST_CHECKED : BST_UNCHECKED);
	}
	BOOL valid = FALSE;
	const int value = static_cast<int>(GetDlgItemInt(IDC_EDIT1, &valid, TRUE));
	if (valid && value == m_initialShift) SetDlgItemInt(IDC_EDIT1, s.iAudioTimeShift, TRUE);
	m_initialShiftEnabled = s.bAudioTimeShift;
	m_initialShift = s.iAudioTimeShift;
	int current = 0;
	CString label;
	if (AfxGetMainFrame()->GetCurrentAudioDelay(current)) label.Format(L"Current playback delay: %d ms", current);
	else label = L"Current playback delay: unavailable";
	SetDlgItemText(IDC_STATIC1, label);
	UpdateDependencies();
	m_loading = loading;
}

void CCompactAudioTrackPrefs::UpdateDependencies()
{
	const bool select = IsDlgButtonChecked(IDC_CHECK4) == BST_CHECKED;
	GetDlgItem(IDC_EDIT2)->EnableWindow(select);
	GetDlgItem(IDC_EDIT3)->EnableWindow(select);
	GetDlgItem(IDC_EDIT1)->EnableWindow(IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED);
}

void CCompactAudioTrackPrefs::RevertPending()
{
	if (!GetSafeHwnd()) return;
	m_loading = true;
	const auto& s = AfxGetAppSettings();
	CheckDlgButton(IDC_CHECK4, s.fUseInternalSelectTrackLogic ? BST_CHECKED : BST_UNCHECKED);
	SetDlgItemText(IDC_EDIT2, s.strSubtitlesLanguageOrder);
	SetDlgItemText(IDC_EDIT3, s.strAudiosLanguageOrder);
	CheckDlgButton(IDC_CHECK2, s.fAutoloadAudio ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_CHECK3, s.fPrioritizeExternalAudio ? BST_CHECKED : BST_UNCHECKED);
	SetDlgItemText(IDC_EDIT4, s.strAudioPaths);
	m_initialShiftEnabled = s.bAudioTimeShift;
	m_initialShift = s.iAudioTimeShift;
	CheckDlgButton(IDC_CHECK1, m_initialShiftEnabled ? BST_CHECKED : BST_UNCHECKED);
	SetDlgItemInt(IDC_EDIT1, m_initialShift, TRUE);
	SyncAudioShift();
	UpdateDependencies();
	m_loading = false;
	SetModified(FALSE);
}

BOOL CCompactAudioTrackPrefs::OnCommand(WPARAM w, LPARAM l)
{
	if (!m_loading && l) {
		if (HIWORD(w) == BN_CLICKED && LOWORD(w) == IDC_BUTTON2) {
			CString paths = DEFAULT_AUDIO_PATHS;
			paths.Append(ResStr(IDS_ADDITIONAL_AUDIO_PATHS));
			SetDlgItemText(IDC_EDIT4, paths);
			SetModified();
			return TRUE;
		}
		if (HIWORD(w) == BN_CLICKED || HIWORD(w) == EN_CHANGE) {
			UpdateDependencies();
			SetModified();
		}
	}
	return CPPageBase::OnCommand(w, l);
}

BOOL CCompactAudioTrackPrefs::OnApply()
{
	auto& s = AfxGetAppSettings();
	BOOL valid = FALSE;
	const int shift = static_cast<int>(GetDlgItemInt(IDC_EDIT1, &valid, TRUE));
	if (!valid || shift < APP_AUDIOTIMESHIFT_MIN || shift > APP_AUDIOTIMESHIFT_MAX) {
		AfxMessageBox(L"Enter an audio time shift between -600000 and 600000 milliseconds.");
		return FALSE;
	}
	const bool enabled = IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED;
	s.fUseInternalSelectTrackLogic = IsDlgButtonChecked(IDC_CHECK4) == BST_CHECKED;
	GetDlgItemText(IDC_EDIT2, s.strSubtitlesLanguageOrder);
	GetDlgItemText(IDC_EDIT3, s.strAudiosLanguageOrder);
	s.fAutoloadAudio = IsDlgButtonChecked(IDC_CHECK2) == BST_CHECKED;
	s.fPrioritizeExternalAudio = IsDlgButtonChecked(IDC_CHECK3) == BST_CHECKED;
	GetDlgItemText(IDC_EDIT4, s.strAudioPaths);
	// Preserve hotkey/menu changes made while this modeless page is open.
	const bool shiftChanged = shift != m_initialShift || enabled != m_initialShiftEnabled;
	if (shiftChanged) {
		if (shift != m_initialShift) s.iAudioTimeShift = shift;
		if (enabled != m_initialShiftEnabled) s.bAudioTimeShift = enabled;
		AfxGetMainFrame()->ApplyAudioTimeShiftPreference();
	}
	RevertPending();
	return CPPageBase::OnApply();
}

void CCompactABPrefs::SyncModes()
{
	if(!GetSafeHwnd()) return;
	const auto& s=AfxGetAppSettings();
	const UINT ids[] = {IDC_AB_AUTO, IDC_AB_ONLY, IDC_AB_SWITCH, IDC_AB_PAUSE, IDC_AB_IGNORE, IDC_AB_BOUNCE};
	const bool current[] = {s.abAutomatic, s.abOnly, s.abSwitch, s.abPauseList, !!s.ignoreTransform, s.abBounce};
	for (size_t i = 0; i < _countof(ids); ++i) {
		const bool checked = IsDlgButtonChecked(ids[i]) == BST_CHECKED;
		// An unrelated live command must not erase an unapplied local edit.
		if (m_loading || !m_modesInitialized || checked == m_lastModes[i] || current[i] != m_lastModes[i]) {
			CheckDlgButton(ids[i], current[i] ? BST_CHECKED : BST_UNCHECKED);
		}
		m_lastModes[i] = current[i];
	}
	m_modesInitialized = true;
	if (!m_loading) RefreshPending();
}
BOOL CCompactABPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	CreateToolTip();
	ConfigureABTips(m_wndToolTip, this);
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
		|| (IsDlgButtonChecked(IDC_AB_BOUNCE) == BST_CHECKED) != s.abBounce
		|| (IsDlgButtonChecked(IDC_AB_PAUSE) == BST_CHECKED) != s.abPauseList
		|| (IsDlgButtonChecked(IDC_AB_IGNORE)==BST_CHECKED) != !!s.ignoreTransform;
	SetModified(m_pending);
}

BOOL CCompactABPrefs::OnCommand(WPARAM w, LPARAM l)
{
	const UINT id = LOWORD(w);
	if (l && HIWORD(w)==BN_CLICKED && (id==IDC_AB_AUTO || id==IDC_AB_ONLY) && IsDlgButtonChecked(id)==BST_CHECKED)
		CheckDlgButton(id==IDC_AB_AUTO ? IDC_AB_ONLY : IDC_AB_AUTO, BST_UNCHECKED);
	if (l && ((LOWORD(w) >= IDC_AB_AUTO && LOWORD(w) <= IDC_AB_RATE) || LOWORD(w)==IDC_AB_SWITCH || LOWORD(w)==IDC_AB_BOUNCE || LOWORD(w)==IDC_AB_PAUSE || LOWORD(w)==IDC_AB_IGNORE) &&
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
	s.abAutomatic = !s.abOnly && IsDlgButtonChecked(IDC_AB_AUTO) == BST_CHECKED;
	s.abSwitch = IsDlgButtonChecked(IDC_AB_SWITCH) == BST_CHECKED;
	s.ignoreTransform = IsDlgButtonChecked(IDC_AB_IGNORE)==BST_CHECKED;
	s.abBounce = IsDlgButtonChecked(IDC_AB_BOUNCE) == BST_CHECKED;
	s.abPauseList = IsDlgButtonChecked(IDC_AB_PAUSE) == BST_CHECKED;
	s.abRepeats = repeats; if(value!=Rate2String(s.abRate)) s.abRate=std::round(rate*1000.0)/1000.0;
	AfxGetMainFrame()->UpdateCompactABPreferences();
	RevertPending();
	return CPPageBase::OnApply();
}

int CompactRepeatMode();

void CCompactRepeatPrefs::SyncModes()
{
	if (!GetSafeHwnd()) return;
	CheckRadioButton(IDC_PREF_REPEAT_OFF, IDC_PREF_REPEAT_ONE, IDC_PREF_REPEAT_OFF + CompactRepeatMode());
	GetDlgItem(IDC_EDIT1)->EnableWindow(CompactRepeatMode() == 0);
	CheckDlgButton(IDC_PREF_SHUFFLE, AfxGetAppSettings().bShufflePlaylistItems ? BST_CHECKED : BST_UNCHECKED);
}

BOOL CCompactRepeatPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	RevertPending();
	return TRUE;
}

void CCompactRepeatPrefs::RevertPending()
{
	if (!GetSafeHwnd()) return;
	m_loading = true;
	const auto& settings = AfxGetAppSettings();
	SetDlgItemInt(IDC_EDIT1, settings.nLoops, FALSE);
	CheckDlgButton(IDC_CHECK1, settings.fRewind ? BST_CHECKED : BST_UNCHECKED);
	SyncModes();
	m_loading = false;
	SetModified(FALSE);
}

BOOL CCompactRepeatPrefs::OnApply()
{
	BOOL valid = FALSE;
	const UINT loops = GetDlgItemInt(IDC_EDIT1, &valid, FALSE);
	if (!valid || loops > 2147483647u) {
		AfxMessageBox(L"Enter a valid non-negative playback count.");
		return FALSE;
	}
	auto& settings = AfxGetAppSettings();
	settings.nLoops = static_cast<int>(loops);
	settings.fRewind = IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED;
	return CPPageBase::OnApply();
}

BOOL CCompactRepeatPrefs::OnCommand(WPARAM w, LPARAM l)
{
	if (!m_loading && l && ((LOWORD(w) == IDC_EDIT1 && HIWORD(w) == EN_CHANGE)
		|| (LOWORD(w) == IDC_CHECK1 && HIWORD(w) == BN_CLICKED))) SetModified();
	if (l && HIWORD(w) == BN_CLICKED) {
		const UINT id = LOWORD(w);
		if (id >= IDC_PREF_REPEAT_OFF && id <= IDC_PREF_REPEAT_ONE) {
			Preview(IDC_PREF_REPEAT_OFF,[mode=CompactRepeatMode()] {
				AfxGetMainFrame()->SendMessage(WM_COMMAND,ID_REPEAT_OFF+mode);
			});
			AfxGetMainFrame()->SendMessage(WM_COMMAND, ID_REPEAT_OFF + id - IDC_PREF_REPEAT_OFF);
			return TRUE;
		}
		if (id == IDC_PREF_SHUFFLE) {
			Preview(id,[old=AfxGetAppSettings().bShufflePlaylistItems] { AfxGetMainFrame()->SetPlaylistShuffle(old); });
			AfxGetMainFrame()->SetPlaylistShuffle(IsDlgButtonChecked(id) == BST_CHECKED);
			return TRUE;
		}
	}
	return CPPageBase::OnCommand(w, l);
}

void CCompactSettingPrefs::FillCombo(UINT id, int current, bool speed)
{
	auto* combo = static_cast<CComboBox*>(GetDlgItem(id));
	if (!combo) return;
	combo->ResetContent();
	const auto add = [&](int value) {
		CString label;
		if (speed && value == 0) label = ResStr(IDS_AG_AUTO);
		else label.Format(L"%d%%", value);
		const int row = combo->AddString(label);
		if (row >= 0) combo->SetItemData(row, value);
	};
	if (speed) {
		add(0);
		for (auto step : g_SpeedSteps) add(step);
	} else {
		for (int step = 1; step <= 50; ++step)
			if (step <= 10 || step == 15 || step == 20 || step == 25 || step == 50 || step == current) add(step);
	}
	for (int row = 0; row < combo->GetCount(); ++row) {
		if (combo->GetItemData(row) == static_cast<DWORD_PTR>(current)) {
			combo->SetCurSel(row); return;
		}
	}
	add(current);
	combo->SetCurSel(combo->GetCount() - 1);
}

int CCompactSettingPrefs::ReadCombo(UINT id, int fallback)
{
	auto* combo = static_cast<CComboBox*>(GetDlgItem(id));
	if (!combo || combo->GetCurSel() == CB_ERR) return fallback;
	return static_cast<int>(combo->GetItemData(combo->GetCurSel()));
}

BOOL CCompactSettingPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	RevertPending();
	return TRUE;
}

BOOL CFolderPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	const auto& s=AfxGetAppSettings();
	for(int i=0;i<7;++i) CheckDlgButton(IDC_FOLDER_OPT0+i,(s.folderDefaults>>i)&1);
	for(auto name:{L"Title",L"Duration",L"Original order",L"Filename",L"Extension",L"Resolution",L"File size",L"Path"})
		SendDlgItemMessage(IDC_FOLDER_ORDER,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
	SendDlgItemMessage(IDC_FOLDER_ORDER,CB_SETCURSEL,s.folderOrder);
	return TRUE;
}

BOOL CFolderPrefs::OnCommand(WPARAM w,LPARAM l)
{
	if(l && (HIWORD(w)==BN_CLICKED || HIWORD(w)==CBN_SELCHANGE)) SetModified();
	return CPPageBase::OnCommand(w,l);
}

BOOL CFolderPrefs::OnApply()
{
	auto& s=AfxGetAppSettings();
	s.folderDefaults=0;
	for(int i=0;i<7;++i) if(IsDlgButtonChecked(IDC_FOLDER_OPT0+i)) s.folderDefaults|=1<<i;
	s.folderOrder=std::clamp(int(SendDlgItemMessage(IDC_FOLDER_ORDER,CB_GETCURSEL)),0,7);
	return CPPageBase::OnApply();
}

void CCompactPlaylistDockPrefs::SyncDock()
{
	if (!GetSafeHwnd()) return;
	auto& bar = AfxGetMainFrame()->m_wndPlaylistBar;
	const int sides[]={AFX_IDW_DOCKBAR_LEFT,AFX_IDW_DOCKBAR_RIGHT,AFX_IDW_DOCKBAR_TOP,AFX_IDW_DOCKBAR_BOTTOM};
	for(int i=0;i<4;++i) CheckDlgButton(IDC_RADIO1+i,bar.PreferredDockSide()==sides[i]);
	CheckDlgButton(IDC_CHECK1, bar.IsStandalone() ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_NX_SCREEN_SNAP,AfxGetAppSettings().playlistSnap);
	CheckDlgButton(IDC_CHECK3, bar.ManualDockOnly() ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_CHECK2, AfxGetAppSettings().bHidePlaylistFullScreen ? BST_CHECKED : BST_UNCHECKED);
}

BOOL CCompactPlaylistDockPrefs::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	SyncDock();
	return TRUE;
}

BOOL CCompactPlaylistDockPrefs::OnCommand(WPARAM w, LPARAM l)
{
	if (l && HIWORD(w) == BN_CLICKED) {
		auto& bar = AfxGetMainFrame()->m_wndPlaylistBar;
		auto& s=AfxGetAppSettings();
		Preview(1,[side=bar.PreferredDockSide(),floating=!!bar.IsStandalone(),manual=bar.ManualDockOnly(),
			hide=s.bHidePlaylistFullScreen,snap=s.playlistSnap] {
			auto& target=AfxGetMainFrame()->m_wndPlaylistBar;
			AfxGetAppSettings().playlistSnap=snap;
			target.SetPreferredDockSide(side); target.SetManualFloating(floating);
			target.SetNeverSnap(manual); target.SetHideInFullscreen(hide);
		});
		switch (LOWORD(w)) {
		case IDC_NX_SCREEN_SNAP: s.playlistSnap=IsDlgButtonChecked(IDC_NX_SCREEN_SNAP); return TRUE;
		case IDC_RADIO1: bar.SetPreferredDockSide(AFX_IDW_DOCKBAR_LEFT); bar.SetManualFloating(false); return TRUE;
		case IDC_RADIO3: bar.SetPreferredDockSide(AFX_IDW_DOCKBAR_TOP); bar.SetManualFloating(false); return TRUE;
		case IDC_RADIO4: bar.SetPreferredDockSide(AFX_IDW_DOCKBAR_BOTTOM); bar.SetManualFloating(false); return TRUE;
		case IDC_RADIO2: bar.SetPreferredDockSide(AFX_IDW_DOCKBAR_RIGHT); bar.SetManualFloating(false); return TRUE;
		case IDC_CHECK1: bar.SetManualFloating(IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED); return TRUE;
		case IDC_CHECK3: bar.SetNeverSnap(IsDlgButtonChecked(IDC_CHECK3) == BST_CHECKED); return TRUE;
		case IDC_CHECK2: bar.SetHideInFullscreen(IsDlgButtonChecked(IDC_CHECK2) == BST_CHECKED); return TRUE;
		}
	}
	return CPPageBase::OnCommand(w, l);
}

void CPPageSheet::SyncPlaylistDock()
{
	m_playlistDockPrefs.SyncDock();
	m_playlistAppearancePrefs.SyncPlaylistDisplay();
	m_playlistNavPrefs.SyncPlaylistNavigation();
}

void CCompactSettingPrefs::SyncPlaylistNavigation()
{
	if (!GetSafeHwnd() || m_id != IDD_PREF_PLAYLIST_NAV) return;
	const auto& s = AfxGetAppSettings();
	CheckDlgButton(IDC_CHECK1, s.bPlaylistNextOnError ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_CHECK2, s.bPlaylistSkipInvalid ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_CHECK3, s.bPlaylistDetermineDuration ? BST_CHECKED : BST_UNCHECKED);
}

void CCompactSettingPrefs::SyncSubtitleDelay()
{
	if (!GetSafeHwnd() || m_id != IDD_PREF_SUB_SYNC) return;
	const bool loading = m_loading;
	m_loading = true;
	int delay = 0;
	const bool available = AfxGetMainFrame()->GetCurrentSubtitleDelay(delay);
	if (available) SetDlgItemInt(IDC_EDIT1, delay, TRUE);
	else SetDlgItemText(IDC_EDIT1, L"");
	GetDlgItem(IDC_EDIT1)->EnableWindow(available);
	GetDlgItem(IDC_BUTTON1)->EnableWindow(available);
	m_loading = loading;
}

// Synchronize only immediate-action OSD controls; do not discard staged edits.
void CCompactSettingPrefs::SyncOSDInfo()
{
	if (!GetSafeHwnd() || m_id != IDD_PREF_OSD_INFO) return;
	const bool loading = m_loading;
	m_loading = true;
	const auto& s = AfxGetAppSettings();
	CheckDlgButton(IDC_CHECK1, s.bOSDRemainingTime ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_CHECK2, s.bOSDLocalTime ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_CHECK3, s.bOSDFileName ? BST_CHECKED : BST_UNCHECKED);
	m_loading = loading;
}

void CCompactSettingPrefs::RevertPending()
{
	if (!GetSafeHwnd()) return;
	m_loading = true;
	const auto& s = AfxGetAppSettings();
	if (m_id == IDD_PREF_NETWORK) {
		SetDlgItemInt(IDC_EDIT2, s.iNetworkTimeout, FALSE);
		SetDlgItemInt(IDC_EDIT4, s.iNetworkReceiveTimeout, FALSE);
	} else if (m_id == IDD_PREF_SHADERS) {
		auto* frame = AfxGetMainFrame();
		const bool preAvailable = !s.ShaderList.empty();
		const bool postAvailable = !s.ShaderListScreenSpace.empty() || !s.Shaders11PostScale.empty();
		CheckDlgButton(IDC_CHECK1, preAvailable && frame->m_bToggleShader ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(IDC_CHECK2, postAvailable && frame->m_bToggleShaderScreenSpace ? BST_CHECKED : BST_UNCHECKED);
		GetDlgItem(IDC_CHECK1)->EnableWindow(preAvailable);
		GetDlgItem(IDC_CHECK2)->EnableWindow(postAvailable);
	} else if (m_id == IDD_PREF_REMOTE) {
		CheckDlgButton(IDC_CHECK1, s.bWinLirc ? BST_CHECKED : BST_UNCHECKED);
		SetDlgItemText(IDC_EDIT1, s.strWinLircAddr);
		GetDlgItem(IDC_EDIT1)->EnableWindow(s.bWinLirc);
		CheckDlgButton(IDC_CHECK_LCD, s.fLCDSupport ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(IDC_CHECK9, s.bWinMediaControls ? BST_CHECKED : BST_UNCHECKED);
	} else if (m_id == IDD_PREF_SUB_POSITION) {
		CheckDlgButton(IDC_CHECK3, s.fOverridePlacement ? BST_CHECKED : BST_UNCHECKED);
		SetDlgItemInt(IDC_EDIT2, s.nHorPos, TRUE);
		SetDlgItemInt(IDC_EDIT3, s.nVerPos, TRUE);
		const auto& st = s.subdefstyle;
		SetDlgItemInt(IDC_EDIT4, static_cast<int>(fmod(fmod(st.fontAngleZ, 360.0) + 360.0, 360.0)), FALSE);
		SetDlgItemInt(IDC_EDIT5, static_cast<int>(st.fontScaleX), TRUE);
		SetDlgItemInt(IDC_EDIT6, static_cast<int>(st.fontScaleY), TRUE);
		SetDlgItemInt(IDC_EDIT7, st.marginRect.left, TRUE);
		SetDlgItemInt(IDC_EDIT8, st.marginRect.right, TRUE);
		SetDlgItemInt(IDC_EDIT9, st.marginRect.top, TRUE);
		SetDlgItemInt(IDC_EDIT10, st.marginRect.bottom, TRUE);
		CheckRadioButton(IDC_RADIO3, IDC_RADIO11, IDC_RADIO3 + st.scrAlignment - 1);
		CheckDlgButton(IDC_CHECK_RELATIVETO, st.relativeTo);
		GetDlgItem(IDC_EDIT2)->EnableWindow(s.fOverridePlacement);
		GetDlgItem(IDC_EDIT3)->EnableWindow(s.fOverridePlacement);
	} else if (m_id == IDD_PREF_SUB_SYNC) {
		SetDlgItemInt(IDC_EDIT4, s.nSubDelayInterval, TRUE);
		CheckDlgButton(IDC_CHECK_SUBRESYNC, s.fUseSybresync ? BST_CHECKED : BST_UNCHECKED);
		auto* sheet = DYNAMIC_DOWNCAST(CPPageSheet, GetParent());
		GetDlgItem(IDC_CHECK_SUBRESYNC)->EnableWindow((sheet ? sheet->PendingSubtitleRenderer() : s.iSubtitleRenderer) == SUBRNDT_ISR);
		SyncSubtitleDelay();
	} else if (m_id == IDD_PREF_OSD_INFO) {
		SyncOSDInfo();
		m_initialShowZeroHours = s.bShowZeroHours;
		CheckDlgButton(IDC_CHECK8, m_initialShowZeroHours ? BST_CHECKED : BST_UNCHECKED);
	} else if (m_id == IDD_PREF_PLAYLIST_NAV) {
		auto* combo = static_cast<CComboBox*>(GetDlgItem(IDC_COMBO5));
		combo->ResetContent();
		combo->AddString(ResStr(IDS_ADDTOPLS_FROMDIR_NONE));
		combo->AddString(ResStr(IDS_ADDTOPLS_FROMDIR_SIMILAR));
		combo->AddString(ResStr(IDS_ADDTOPLS_FROMDIR_ALL));
		combo->SetCurSel(s.nAddSimilarFiles);
		SyncPlaylistNavigation();
	} else if (m_id == IDD_PREF_VIDEO_NAV) {
		CheckDlgButton(IDC_CHECK7, s.fDontUseSearchInFolder ? BST_CHECKED : BST_UNCHECKED);
		SendDlgItemMessage(IDC_SPIN2, UDM_SETRANGE32, 0, 20);
		SetDlgItemInt(IDC_EDIT5, s.nMinMPlsDuration, FALSE);
	} else if (m_id == IDD_PREF_SPEED) {
		FillCombo(IDC_COMBOSPEEDSTEP, s.nSpeedStep, true);
		CheckDlgButton(IDC_CHECK9, s.bSpeedNotReset ? BST_CHECKED : BST_UNCHECKED);

	} else if (m_id == IDD_PREF_SEEKING) {
		CheckDlgButton(IDC_CHECK3, s.fFastSeek ? BST_CHECKED : BST_UNCHECKED);
		SetDlgItemInt(IDC_EDIT1, s.nJumpDistS, FALSE);
		SetDlgItemInt(IDC_EDIT2, s.nJumpDistM, FALSE);
		SetDlgItemInt(IDC_EDIT3, s.nJumpDistL, FALSE);
	}
	m_loading = false;
	SetModified(FALSE);
}

BOOL CCompactSettingPrefs::OnCommand(WPARAM w, LPARAM l)
{
	if (!m_loading && l && HIWORD(w) == BN_CLICKED) {
		if (m_id == IDD_PREF_SHADERS) {
			auto* frame = AfxGetMainFrame();
			switch (LOWORD(w)) {
			case IDC_CHECK1:
				Preview(IDC_CHECK1,[frame,old=frame->m_bToggleShader] { if(frame->m_bToggleShader!=old) frame->OnShaderToggle1(); });
				if (frame->m_bToggleShader != (IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED)) frame->OnShaderToggle1();
				break;
			case IDC_CHECK2:
				Preview(IDC_CHECK2,[frame,old=frame->m_bToggleShaderScreenSpace] { if(frame->m_bToggleShaderScreenSpace!=old) frame->OnShaderToggle2(); });
				if (frame->m_bToggleShaderScreenSpace != (IsDlgButtonChecked(IDC_CHECK2) == BST_CHECKED)) frame->OnShaderToggle2();
				break;
			case IDC_BUTTON1:
				frame->OnSelectShaders();
				break;
			case IDC_BUTTON2:
				frame->OnViewShaderEditor();
				break;
			default: return CPPageBase::OnCommand(w, l);
			}
			RevertPending();
			if(HasPreviews()) SetModified();
			return TRUE;
		}
		if (m_id == IDD_PREF_REMOTE && LOWORD(w) == IDC_CHECK1) {
			GetDlgItem(IDC_EDIT1)->EnableWindow(IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED);
		}
		if (m_id == IDD_PREF_SUB_POSITION && LOWORD(w) == IDC_RESET) {
			STSStyle defaults;
			defaults.SetDefault();
			SetDlgItemInt(IDC_EDIT4, static_cast<int>(defaults.fontAngleZ), TRUE);
			SetDlgItemInt(IDC_EDIT5, static_cast<int>(defaults.fontScaleX), TRUE);
			SetDlgItemInt(IDC_EDIT6, static_cast<int>(defaults.fontScaleY), TRUE);
			SetDlgItemInt(IDC_EDIT7, defaults.marginRect.left, TRUE);
			SetDlgItemInt(IDC_EDIT8, defaults.marginRect.right, TRUE);
			SetDlgItemInt(IDC_EDIT9, defaults.marginRect.top, TRUE);
			SetDlgItemInt(IDC_EDIT10, defaults.marginRect.bottom, TRUE);
			CheckRadioButton(IDC_RADIO3, IDC_RADIO11, IDC_RADIO3 + defaults.scrAlignment - 1);
			CheckDlgButton(IDC_CHECK_RELATIVETO, defaults.relativeTo);
			SetModified();
			return TRUE;
		}
		if (m_id == IDD_PREF_SUB_POSITION && LOWORD(w) == IDC_CHECK3) {
			const bool enabled = IsDlgButtonChecked(IDC_CHECK3) == BST_CHECKED;
			GetDlgItem(IDC_EDIT2)->EnableWindow(enabled);
			GetDlgItem(IDC_EDIT3)->EnableWindow(enabled);
		}
		if (m_id == IDD_PREF_SUB_SYNC && LOWORD(w) == IDC_BUTTON1) {
			BOOL valid = FALSE;
			const int delay = static_cast<int>(GetDlgItemInt(IDC_EDIT1, &valid, TRUE));
			if (!valid || !AfxGetMainFrame()->ApplyCurrentSubtitleDelay(delay)) {
				AfxMessageBox(L"Enter a valid delay while subtitles are available.");
			}
			SyncSubtitleDelay();
			return TRUE;
		}
		if (m_id == IDD_PREF_OSD_INFO) {
			auto* frame = AfxGetMainFrame();
			auto& s = AfxGetAppSettings();
			switch (LOWORD(w)) {
			case IDC_CHECK1:
				Preview(IDC_CHECK1,[frame,old=s.bOSDRemainingTime] { if(AfxGetAppSettings().bOSDRemainingTime!=old) frame->OnViewRemainingTime(); });
				if (s.bOSDRemainingTime != (IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED)) frame->OnViewRemainingTime();
				return TRUE;
			case IDC_CHECK2:
				Preview(IDC_CHECK2,[frame,old=s.bOSDLocalTime] { if(AfxGetAppSettings().bOSDLocalTime!=old) frame->OnViewOSDLocalTime(); });
				if (s.bOSDLocalTime != (IsDlgButtonChecked(IDC_CHECK2) == BST_CHECKED)) frame->OnViewOSDLocalTime();
				return TRUE;
			case IDC_CHECK3:
				Preview(IDC_CHECK3,[frame,old=s.bOSDFileName] { if(AfxGetAppSettings().bOSDFileName!=old) frame->OnViewOSDFileName(); });
				if (s.bOSDFileName != (IsDlgButtonChecked(IDC_CHECK3) == BST_CHECKED)) frame->OnViewOSDFileName();
				return TRUE;
			}
		}
	}
	if (!m_loading && m_id == IDD_PREF_PLAYLIST_NAV && l && HIWORD(w) == BN_CLICKED
		&& (LOWORD(w) == IDC_CHECK1 || LOWORD(w) == IDC_CHECK2 || LOWORD(w) == IDC_CHECK3)) {
		const auto& s=AfxGetAppSettings();
		Preview(IDC_CHECK1,[next=s.bPlaylistNextOnError,skip=s.bPlaylistSkipInvalid,duration=s.bPlaylistDetermineDuration] {
			AfxGetMainFrame()->m_wndPlaylistBar.SetPlaylistNavigationOptions(next,skip,duration);
		});
		AfxGetMainFrame()->m_wndPlaylistBar.SetPlaylistNavigationOptions(
			IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED, IsDlgButtonChecked(IDC_CHECK2) == BST_CHECKED,
			IsDlgButtonChecked(IDC_CHECK3) == BST_CHECKED);
		return TRUE;
	}
	if (!m_loading && l) {
		if (m_id == IDD_PREF_SEEKING && LOWORD(w) == IDC_BUTTON1 && HIWORD(w) == BN_CLICKED) {
			SetDlgItemInt(IDC_EDIT1, DEFAULT_JUMPDISTANCE_1, FALSE);
			SetDlgItemInt(IDC_EDIT2, DEFAULT_JUMPDISTANCE_2, FALSE);
			SetDlgItemInt(IDC_EDIT3, DEFAULT_JUMPDISTANCE_3, FALSE);
			SetModified();
			return TRUE;
		}
		if (m_id == IDD_PREF_SUB_SYNC && LOWORD(w) == IDC_EDIT1 && HIWORD(w) == EN_CHANGE) return TRUE;
		if (HIWORD(w) == BN_CLICKED || HIWORD(w) == CBN_SELCHANGE || HIWORD(w) == EN_CHANGE) SetModified();
	}
	return CPPageBase::OnCommand(w, l);
}

BOOL CCompactSettingPrefs::OnSetActive()
{
	if (m_id == IDD_PREF_OSD_INFO) SyncOSDInfo();
	if (m_id == IDD_PREF_SHADERS) { RevertPending(); if(HasPreviews()) SetModified(); }
	if (m_id == IDD_PREF_SUB_SYNC) {
		SyncSubtitleDelay();
		auto* sheet = DYNAMIC_DOWNCAST(CPPageSheet, GetParent());
		GetDlgItem(IDC_CHECK_SUBRESYNC)->EnableWindow((sheet ? sheet->PendingSubtitleRenderer() : AfxGetAppSettings().iSubtitleRenderer) == SUBRNDT_ISR);
	}
	return CPPageBase::OnSetActive();
}

BOOL CCompactSettingPrefs::OnApply()
{
	auto& s = AfxGetAppSettings();
	if (m_id == IDD_PREF_OSD_INFO) {
		const bool showZeroHours = IsDlgButtonChecked(IDC_CHECK8) == BST_CHECKED;
		if (showZeroHours != m_initialShowZeroHours) s.bShowZeroHours = showZeroHours;
		m_initialShowZeroHours = s.bShowZeroHours;
		CheckDlgButton(IDC_CHECK8, m_initialShowZeroHours ? BST_CHECKED : BST_UNCHECKED);
	} else if (m_id == IDD_PREF_NETWORK) {
		BOOL validConnection = FALSE, validReceive = FALSE;
		const UINT connection = GetDlgItemInt(IDC_EDIT2, &validConnection, FALSE);
		const UINT receive = GetDlgItemInt(IDC_EDIT4, &validReceive, FALSE);
		if (!validConnection || !validReceive || connection < APP_NETTIMEOUT_MIN || connection > APP_NETTIMEOUT_MAX
			|| receive < APP_NETRECEIVETIMEOUT_MIN || receive > APP_NETRECEIVETIMEOUT_MAX) {
			AfxMessageBox(L"Connection timeout must be 2-60 seconds; receiving timeout must be 2-10 seconds.");
			return FALSE;
		}
		s.iNetworkTimeout = static_cast<int>(connection);
		s.iNetworkReceiveTimeout = static_cast<int>(receive);
	} else if (m_id == IDD_PREF_REMOTE) {
		s.bWinLirc = IsDlgButtonChecked(IDC_CHECK1) == BST_CHECKED;
		GetDlgItemText(IDC_EDIT1, s.strWinLircAddr);
		if (s.bWinLirc) s.WinLircClient.Connect(s.strWinLircAddr);
		else s.WinLircClient.DisConnect();
		s.fLCDSupport = IsDlgButtonChecked(IDC_CHECK_LCD) == BST_CHECKED;
		s.bWinMediaControls = IsDlgButtonChecked(IDC_CHECK9) == BST_CHECKED;
	} else if (m_id == IDD_PREF_SUB_POSITION) {
		BOOL validX = FALSE, validY = FALSE;
		const int x = static_cast<int>(GetDlgItemInt(IDC_EDIT2, &validX, TRUE));
		const int y = static_cast<int>(GetDlgItemInt(IDC_EDIT3, &validY, TRUE));
		if (!validX || !validY || x < -10 || x > 110 || y < -10 || y > 110) {
			AfxMessageBox(L"Enter subtitle placement percentages between -10 and 110.");
			return FALSE;
		}
		int values[7] = {};
		const UINT ids[] = {IDC_EDIT4, IDC_EDIT5, IDC_EDIT6, IDC_EDIT7, IDC_EDIT8, IDC_EDIT9, IDC_EDIT10};
		for (int k = 0; k < 7; ++k) {
			BOOL valid = FALSE;
			values[k] = static_cast<int>(GetDlgItemInt(ids[k], &valid, TRUE));
			if (!valid || values[k] < (k == 0 ? 0 : -10000) || values[k] > (k == 0 ? 359 : 10000)) {
				AfxMessageBox(L"Invalid subtitle angle, scale or margin.");
				return FALSE;
			}
		}
		auto& st = s.subdefstyle;
		st.fontAngleZ = values[0]; st.fontScaleX = values[1]; st.fontScaleY = values[2];
		st.marginRect = CRect(values[3], values[5], values[4], values[6]);
		for (int k = 0; k < 9; ++k) if (IsDlgButtonChecked(IDC_RADIO3 + k) == BST_CHECKED) st.scrAlignment = k + 1;
		st.relativeTo = static_cast<STSStyle::RelativeTo>(IsDlgButtonChecked(IDC_CHECK_RELATIVETO));
		AfxGetMainFrame()->UpdateSubDefaultStyle();
		s.fOverridePlacement = IsDlgButtonChecked(IDC_CHECK3) == BST_CHECKED;
		s.nHorPos = x;
		s.nVerPos = y;
		AfxGetMainFrame()->ApplySubpicSettings();
		AfxGetMainFrame()->UpdateSubtitle();
	} else if (m_id == IDD_PREF_SUB_SYNC) {
		BOOL valid = FALSE;
		const int interval = static_cast<int>(GetDlgItemInt(IDC_EDIT4, &valid, TRUE));
		if (!valid || interval < 0) {
			AfxMessageBox(L"Enter a non-negative subtitle delay interval in milliseconds.");
			return FALSE;
		}
		s.nSubDelayInterval = interval;
		auto* sheet = DYNAMIC_DOWNCAST(CPPageSheet, GetParent());
		if ((sheet ? sheet->PendingSubtitleRenderer() : s.iSubtitleRenderer) == SUBRNDT_ISR) s.fUseSybresync = IsDlgButtonChecked(IDC_CHECK_SUBRESYNC) == BST_CHECKED;
	} else if (m_id == IDD_PREF_PLAYLIST_NAV) {
		auto* combo = static_cast<CComboBox*>(GetDlgItem(IDC_COMBO5));
		if (combo->GetCurSel() != CB_ERR) s.nAddSimilarFiles = combo->GetCurSel();
	} else if (m_id == IDD_PREF_VIDEO_NAV) {
		BOOL valid = FALSE;
		const int duration = static_cast<int>(GetDlgItemInt(IDC_EDIT5, &valid, TRUE));
		if (!valid) {
			AfxMessageBox(L"Enter a valid Blu-ray playlist duration in minutes.");
			return FALSE;
		}
		s.nMinMPlsDuration = std::clamp(duration, 0, 20);
		m_loading = true;
		SetDlgItemInt(IDC_EDIT5, s.nMinMPlsDuration, FALSE);
		m_loading = false;
		s.fDontUseSearchInFolder = IsDlgButtonChecked(IDC_CHECK7) == BST_CHECKED;
	} else if (m_id == IDD_PREF_SPEED) {
		s.nSpeedStep = ReadCombo(IDC_COMBOSPEEDSTEP, s.nSpeedStep);
		s.bSpeedNotReset = IsDlgButtonChecked(IDC_CHECK9) == BST_CHECKED;
	} else if (m_id == IDD_PREF_SEEKING) {
		BOOL validS = FALSE, validM = FALSE, validL = FALSE;
		const UINT smallJump = GetDlgItemInt(IDC_EDIT1, &validS, FALSE);
		const UINT medium = GetDlgItemInt(IDC_EDIT2, &validM, FALSE);
		const UINT large = GetDlgItemInt(IDC_EDIT3, &validL, FALSE);
		if (!validS || !validM || !validL || smallJump > 2147483647u || medium > 2147483647u || large > 2147483647u) {
			AfxMessageBox(L"Enter valid non-negative jump distances in milliseconds.");
			return FALSE;
		}
		s.nJumpDistS = static_cast<int>(smallJump);
		s.nJumpDistM = static_cast<int>(medium);
		s.nJumpDistL = static_cast<int>(large);
		s.fFastSeek = IsDlgButtonChecked(IDC_CHECK3) == BST_CHECKED;
	}
	return CPPageBase::OnApply();
}

// CPPageSheet

IMPLEMENT_DYNAMIC(CPPageSheet, CTreePropSheet)

UINT CPPageSheet::ResolvePageId(UINT idPage)
{
	if (idPage == IDD_PPAGELOGO) return IDD_PPAGEINTERFACE;
	if (idPage == IDD_PPAGEDVD) return IDD_PPAGEPLAYBACK;
	if (idPage == IDD_PREF_TRANSFORM) return IDD_PREF_HISTORY;
	if (idPage == IDD_PREF_TOOLBAR) return IDD_PREF_TIMELINE;
	return idPage;
}

CPPageSheet::CPPageSheet(LPCWSTR pszCaption, CWnd* pParentWnd, UINT idPage)
	: CTreePropSheet(pszCaption, pParentWnd, 0)
{
	int nWidth = 260; // DPI-scaled fixed width; native tree label tooltips remain available.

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
	AddPage(&m_historyPrefs);
	AddPage(&m_storagePrefs);
	AddPage(&m_interface);
	AddPage(&m_menuPrefs);
	AddPage(&m_timelinePrefs);

	AddPage(&m_windowsize);
	AddPage(&m_fullscreen);
	AddPage(&m_playback);
	AddPage(&m_speedPrefs);
	AddPage(&m_seekingPrefs);
	AddPage(&m_repeatPrefs);
	AddPage(&m_abPrefs);
	AddPage(&m_videoNavPrefs);
	AddPage(&m_videoSizingPrefs);
	AddPage(&m_color);
	AddPage(&m_shaderPrefs);
	AddPage(&m_sync);
	AddPage(&m_volumePrefs);
	AddPage(&m_audio);
	AddPage(&m_soundprocessing);
	AddPage(&m_audioTrackPrefs);
	AddPage(&m_subtitles);
	AddPage(&m_substyle);
	AddPage(&m_subPositionPrefs);
	AddPage(&m_subSyncPrefs);
	AddPage(&m_playlistAppearancePrefs);
	AddPage(&m_playlistDockPrefs);
	AddPage(&folderPrefs);
	AddPage(&m_playlistNavPrefs);
	AddPage(&m_osd);
	AddPage(&m_osdInfoPrefs);
	AddPage(&m_acceltbl);
	AddPage(&m_mouse);
	AddPage(&m_remotePrefs);
	AddPage(&m_video);
	AddPage(&m_videoDecodingPrefs);
	AddPage(&m_audioDecodingPrefs);
	AddPage(&m_subMisc);
	AddPage(&m_internalfilters);
	AddPage(&m_externalfilters);
	AddPage(&m_filterspriority);
	AddPage(&m_perfPlayback);
	AddPage(&m_perfRAM);
	AddPage(&m_perfGPU);
	AddPage(&m_perfMemory);
	AddPage(&m_youtube);
	AddPage(&m_webserver);
	AddPage(&m_tuner);
	AddPage(&m_misc);

	EnableStackedTabs(FALSE);

	SetTreeViewMode(TRUE, TRUE, FALSE);

	if (!idPage) {
		idPage = AfxGetAppSettings().nLastUsedPage;
	}
	// Redirect retired template IDs without changing still-registered page IDs.
	idPage = ResolvePageId(idPage);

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
		// Reserve the existing footer gap for a native section switch. If it cannot
		// be created, leave the two original navigation entries accessible.
		CRect sectionClient; GetClientRect(&sectionClient);
		CRect sectionUnits(0,0,50,14); ::MapDialogRect(GetSafeHwnd(), &sectionUnits);
		const int sectionBW = sectionUnits.Width(), sectionBH = sectionUnits.Height();
		const int sectionGap = std::max(6, sectionBW / 8);
		const int sectionLeft = 2 * sectionGap + sectionBW + sectionBW / 2;
		const int sectionRight = sectionClient.right - 3 * sectionBW - 4 * sectionGap;
		if (!m_bLockPage && sectionRight - sectionLeft >= 2 * sectionBW &&
			m_sectionSwitch.Create(L"", WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
				CRect(sectionLeft, sectionClient.bottom + sectionGap, sectionRight, sectionClient.bottom + sectionGap + sectionBH), this, 0x7F04)) {
			m_sectionSwitch.SetFont(GetFont());
		}
		// Presentation order is independent of native property-page registration and Apply order.
		// Keep native pages, templates and settings bindings intact until their controls are migrated.
		const struct { CPropertyPage* page; const wchar_t* path; } entries[] = {
			{ &m_player, L"General::Startup & File Opening" },
			{ &m_formats, L"General::File Associations" },
			{ &m_historyPrefs, L"General::History & Playback Memory" },
			{ &m_storagePrefs, L"General::Settings Storage & Management" },
			{ &m_interface, L"Interface::Theme & Appearance" },

			{ &m_menuPrefs, L"Interface::Menus & Title Bar" },
			{ &m_timelinePrefs, L"Interface::Playback Toolbar & Timeline" },
			{ &m_windowsize, L"Interface::Window Sizing & Behavior" },
			{ &m_fullscreen, L"Interface::Fullscreen" },
			{ &m_playback, L"Playback::General Playback" },
			{ &m_speedPrefs, L"Playback::Playback Speed & Increments" },
			{ &m_seekingPrefs, L"Playback::Seeking & Frame Stepping" },
			{ &m_repeatPrefs, L"Playback::Repeat & Shuffle" },
			{ &m_abPrefs, L"Playback::A/B Segments" },
			{ &m_videoNavPrefs, L"Playback::Video Navigation" },
			{ &m_videoSizingPrefs, L"Video::Video Sizing & Aspect Ratio" },
			{ &m_color, L"Video::Color Adjustments" },
			{ &m_shaderPrefs, L"Video::Shaders" },
			{ &m_volumePrefs, L"Audio::Volume & Amplification" },
			{ &m_soundprocessing, L"Audio::Normalization & Audio Processing" },
			{ &m_audioTrackPrefs, L"Audio::Track Selection & Synchronization" },
			{ &m_subtitles, L"Subtitles::General Behavior & Selection" },
			{ &m_substyle, L"Subtitles::Appearance" },
			{ &m_subPositionPrefs, L"Subtitles::Position & Sizing" },
			{ &m_subSyncPrefs, L"Subtitles::Synchronization" },
			{ &m_playlistAppearancePrefs, L"Playlist::Appearance & Thumbnails" },
			{ &m_playlistDockPrefs, L"Playlist::Docking & Window Behavior" },
			{ &folderPrefs,L"Playlist::Folder" },
			{ &m_playlistNavPrefs, L"Playlist::Navigation & File Handling" },
			{ &m_osd, L"On-Screen Display::General Behavior & Appearance" },
			{ &m_osdInfoPrefs, L"On-Screen Display::Displayed Information & Notifications" },
			{ &m_acceltbl, L"Controls::Keyboard & Hotkeys" },
			{ &m_mouse, L"Controls::Mouse Controls" },
			{ &m_remotePrefs, L"Controls::Remote Control" },
			{ &m_video, L"Filters & Renderers::Video Rendering" },
			{ &m_sync, m_sectionSwitch.GetSafeHwnd() ? L"Filters & Renderers::Video Rendering | Synchronization" : L"Filters & Renderers::Video Rendering Synchronization" },
			{ &m_videoDecodingPrefs, L"Filters & Renderers::Video Decoding" },
			{ &m_audio, L"Filters & Renderers::Audio Rendering" },
			{ &m_audioDecodingPrefs, L"Filters & Renderers::Audio Decoding" },
			{ &m_subMisc, L"Filters & Renderers::Subtitle Rendering" },
			{ &m_internalfilters, L"Filters & Renderers::Internal Filters" },
			{ &m_externalfilters, L"Filters & Renderers::External Filters" },
			{ &m_filterspriority, m_sectionSwitch.GetSafeHwnd() ? L"Filters & Renderers::External Filters | Source Filter Priority" : L"Filters & Renderers::Source Filter Priority" },
			{ &m_perfPlayback, L"Performance::Playback & Video Switching" },
			{ &m_perfRAM, L"Performance::RAM Preloading" },
			{ &m_perfGPU, L"Performance::GPU Preloading" },
			{ &m_perfMemory, L"Performance::Memory & Resource Management" },
			{ &m_youtube, L"Advanced::Network & Streaming" },
			{ &m_webserver, L"Advanced::Web Server" },
			{ &m_tuner, L"Advanced::Capture & Tuner" },
			{ &m_misc, L"Advanced::Compatibility & Diagnostics" },
		};
		constexpr int count = static_cast<int>(sizeof(entries) / sizeof(entries[0]));
		if (auto* tabs = GetTabControl(); tabs && tabs->GetItemCount() == count && GetPageCount() == count) {
			int displayOrder[count] = {};
			bool valid = true;
			for (int i = 0; i < count && valid; ++i) {
				displayOrder[i] = GetPageIndex(entries[i].page);
				if (displayOrder[i] < 0 || displayOrder[i] >= count) valid = false;
				for (int j = 0; j < i; ++j) {
					if (displayOrder[j] == displayOrder[i]) valid = false;
				}
			}
			if (valid) {
				const int active = tabs->GetCurSel();
				for (int i = 0; i < count; ++i) {
					CString title(entries[i].path);
					TCITEM item = {};
					item.mask = TCIF_TEXT;
					item.pszText = title.GetBuffer();
					tabs->SetItem(displayOrder[i], &item);
					title.ReleaseBuffer();
				}
				RefillPageTree(displayOrder, count);
				if (active >= 0) SelectPageTreeItem(active);
			}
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
					m_preferencesSearch.SendMessage(EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Find setting (Enter)"));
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
		if (m_modelessApply.GetSafeHwnd()) m_modelessApply.EnableWindow(FALSE);
		// Enable only pages with explicit, non-destructive restoration handlers.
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

	m_refreshingPage = false;
	QueueFooterRefresh();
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

// Resource-derived search index: does not instantiate inactive pages or read user data.
static CString PreferencesResourceLabels(UINT_PTR id)
{
	static const struct { UINT id; const wchar_t* labels; } index[] = {
		{ IDD_PPAGEAUDIO, L"Audio renderer | Properties | Dual output" },
		{ IDD_PPAGESOUNDPROCESSING, L"Channel Mixer | Mix channels to: | Request stereo from the decoder | Redirect bass to LFE | Volume control | Auto volume control | Boost audio | FFmpeg filters | Presets | Don't use for stereo and mono sources | Small stereo speakers | Default" },
		{ IDD_PPAGEPLAYER, L"Open options | Force a single process | Use same process for every file | New process for every file | Disable Open Disc menu" },
		{ IDD_PREF_FOLDER,L"Folder playlists | Show folders | Include subfolders | Automatically refresh | Supported media | Folders first | Hide empty folders | Remember last directory | Sort" },
		{ IDD_PREF_PLAYLIST_DOCK, L"Preferred docking side | Dock left | Dock right | Dock top | Dock bottom | Floating playlist | Never Snap | Snap floating playlist to screen edges | Hide playlist in fullscreen" },
		{ IDD_PREF_PLAYLIST_NAV, L"Additionally add to playlist | Similar files | Next on error | Skip invalid files | Determine duration" },
		{ IDD_PREF_PLAYLIST_APPEARANCE, L"Playlist font size | Show tooltips | Show search bar | Playlist View | Thumbnails | Text only | Small | Medium | Large | Custom | Thumbnail size | Text size | Auto-scale text with thumbnails | Automatic text scaling | Horizontal strip | Vertical list | Justified grid | Thumbnail only | Uniform width | Overlays | Filename | Extension | Duration | Always on top | Pin | Opacity | Search all tabs | Source playlist | Playlist colors | Playlist text | Thumbnail information | Thumbnail overlays | Currently playing | Selected item | Selection outline | Text view columns | Filtered tabs | Zoom out to text only | Step | Columns | Resolution | File size | File path" },
		{ IDD_PREF_HISTORY, L"History | Keep history | Maximum number of entries | Number of recent files | Remember DVD position | Remember file position | Remember last Pan-n-Scan Zoom | Remember video rotation between videos | Remember main playlist | Remember selected tracks in playlist | Display title for URL in recent files" },
		{ IDD_PREF_STORAGE, L"Location of settings | Windows registry | User profile | Player folder | Reset All Settings | Export Settings" },
		{ IDD_PREF_MENUS, L"Title bar size | Caption scale | Title bar text | Upcoming Video Indicator | Only when preloading is enabled | Always | Off" },
		{ IDD_PREF_TIMELINE, L"Playback Toolbar | Timeline & Seek Bar | Controls size | Toolbar size | Flybar | Seek bar text | Time tooltips | Preview | Size relative to screen width | Online | Chapter markers | Preview interval" },
		{ IDD_PREF_SPEED, L"Playback speed increments | Do not reset speed for session" },
		{ IDD_PREF_VOLUME_STEPS, L"Volume | Balance | Amplification | Maximum volume | Allow dangerous levels | Small | Medium | Large | Volume increments" },
		{ IDD_PREF_SHADERS, L"Video Processing | Shaders | Pre-resize | Post-resize | Shader Combiner | Shader Editor" },
		{ IDD_PREF_REMOTE, L"WinLIRC | Remote control | Server address | Enable Logitech LCD support | Use Windows Media Controls | Use Window Media Controls | System integration" },
		{ IDD_PREF_PERF_PLAYBACK, L"Coming in V3 | Playback & Video Switching | Performance" },
		{ IDD_PREF_PERF_RAM, L"Coming in V3 | RAM Preloading | Memory limit | Delay | Duration" },
		{ IDD_PREF_PERF_GPU, L"Coming in V3 | GPU Preloading" },
		{ IDD_PREF_PERF_MEMORY, L"Coming in V3 | Memory & Resource Management" },
		{ IDD_PREF_SUB_POSITION, L"Override placement | Horizontal | Vertical | Position & Sizing | Angle (z,°) | Angle (degrees) | Horizontal scale | Vertical scale | Scale (x,%) | Scale (y,%) | Screen alignment | Left / right margin | Top / bottom margin | Position subtitles relative to video frame | Position subtitles relative to the video frame | Reset geometry" },
		{ IDD_PREF_SUB_SYNC, L"Subtitle delay interval | Synchronization | milliseconds | Current delay | Set now | Use Subresync" },
		{ IDD_PREF_OSD_INFO, L"Remaining time | Local time | Persistent media filename | Media filename | Show zero hours in status bar and OSD | Displayed Information & Notifications" },
		{ IDD_PREF_AUDIO_TRACKS, L"Default track preference | Audio language | Subtitle language | Auto-load audio files | Search paths | Prefer external audio files over embedded audio track | Audio time shift (ms)" },
		{ IDD_PREF_SEEKING, L"Fast seek on keyframe | Jump distances | Small jump | Medium jump | Large jump | milliseconds | Default" },
		{ IDD_COMPACT_REPEAT_PREFS, L"Repeat mode | Off | All | One | Shuffle playlist items | Playback count | Rewind when done playing" },
		{ IDD_COMPACT_AB_PREFS, L"Saved segments | Automatically Play Saved A/B Segments | Automatically Play Next Saved A/B Segment | Automatically Play Saved A/B Segments When Switching Videos | Default passes (0 = infinite, -1 = skip): | Default segment speed (x): | Pause video while A/B Segments List is open | Ignore saved video transformations | Storage | Each video folder has one MPC-BE Data subfolder containing a separate JSON file for each video with saved segments." },
		{ IDD_PPAGEPLAYBACK, L"Open settings | When opening an audio file, | Use worker thread to construct the filter graph | Report pins which fail to render | Pause the video playback when minimized | DVD & Blu-ray | Location of the DVD drive or the \"\"VIDEO_TS\"\" folder | Default | User defined path: | Preferred language for DVD Navigator | Menu | Audio | Subtitles | Additional settings | Allow closed captions in 'Line 21 Decoder' | Start playback from Main Title" },
		{ IDD_PREF_VIDEO_NAV, L"Folder navigation | Disable folder search on Previous/Next when playlist has only one item | Search in folder | Previous | Next | Minimum Blu-ray Playlist Duration | Do not show 000xx.mpls shorter than | min" },
		{ IDD_PPAGESUBRENDERING, L"Subtitle renderer: | Properties | Texture settings (open the video again to see the changes) | Sub pictures to buffer: | Maximum texture resolution: | Allow animation when buffering | Allow dropping some subpictures if the queue is running late | Warning | If you override and enable full-screen antialiasing somewhere at your videocard's settings, subtitles aren't going to look any better but it will surely eat your cpu." },
		{ IDD_PPAGEFORMATS, L"File extensions | Default | Set | Association | &Video | A&udio | &Modify | A&ll | &None | With icons | Autoplay | Video | Music | DVD | Audio CD | Explorer Context Menu | Directory | Files" },
		{ IDD_PPAGEINTERFACE, L"Use \"\"dark\"\" theme (default) | Brightness: | Volume indicator colors: | Fill: | Background: | Default | Enable dark menu | Enable dark title (Windows 10 or later) | Enable dark dialogs (Windows 10 or later) | Use Windows 7 (or later) Taskbar features | Logo | Internal: | External: | Browse..." },
		{ IDD_PPAGEOSD, L"Show OSD | Show filename at playback start | Show seek time notification | Show name of media file | Show seek time | Font: | Background: | Transparent: | Border Size: | Shadow | Anti-aliasing | Default" },
		{ IDD_PPAGEWINDOWSIZE, L"Window size at startup | Standard window size | Remember last window size | Set specified window size | Set specified video area | Current size | After starting playback | not change | scale to video size | fit window to screen | Larger only | Return initial window position and size after closing file | Remember last window position | Limit window proportions on resize | Snap to desktop edges | Tray icon | Prevent minimize when fullscreen on a non-default monitor" },
		{ IDD_PPAGEEXTERNALFILTERS, L"Add Filter... | Remove | Prefer | Block | Set merit: | Down | Add Media Type... | Add Sub Type... | Delete | Reset List" },
		{ IDD_PPAGEACCELTBL, L"Filter: | Search by hotkey | Remote command assignments | Global Media Keys | Select All | Reset Selected" },
		{ IDD_PPAGESUBSTYLE, L"Font | Spacing | Border Style | Outline | Opaque box | Border width | Shadow depth | Colors && Transparency | Primary | PRI | Secondary | SEC | OUTL | Shadow | SHAD | Link alpha channels | Reset appearance" },
		{ IDD_PPAGEMOUSE, L"Left button | Click | If nothing is loaded, open recent file | Double click | Move window by the video area | Enable long press speed-up | Long press speed | Long press delay | Right click | Auto-hide cursor during windowed playback | Auto-hide the pointer during playback in windowed mode | Default" },
		{ IDD_PPAGEINTERNALFILTERS, L"Source filters | Buffer length | Splitter configuration | AC3 | AIFF | AMR | AVI | APE | Bink Video | CDDA (Audio CD) | CDXA (VCD/SVCD/XCD) | DirectShow Media | DSD (DSF/DFF) | DTS/DTS-HD | DVD Video Title Set | FLAC | FLIC animation | FLV | Matroska/WebM | MP4/MOV | MPEG Audio | MPEG PS/TS/PVA | MusePack | Ogg/Opus/Speex | RAW Video | RealMedia | RoQ | SHOUTcast | Std input | TAK | TTA | WAV/Wave64/RF64 | WavPack | UDP/HTTP | DVR Video" },
		{ IDD_PREF_VIDEO_DECODING, L"Video decoder configuration | DVD-Video decoder configuration | Hardware acceleration | AMV Video | Apple ProRes | AOMedia Video 1 (AV1) | AVS3 | Avid DNxHD | Bink Video | Canopus Lossless/HQ/HQX | CineForm | Cinepak | Dirac | DivX | DV Video | FLV1/4 | H.263 | H.264/AVC | H.264 (MVC 3D) | H.265/HEVC | H.266/VVC | Indeo 3/4/5 | Lossless video (HuffYUV, FFV1, Lagarith, MagicYUV) | MJPEG | MPEG-1 Video | MPEG-2 Video | DVD-Video | MS MPEG-4 | PNG | QuickTime video (8BPS, QTRle, rpza) | Screen Recorder (CSCD, MS, TSCC, VMnc, G2M) | SpeedHQ | SVQ1/3 | Theora | Ut Video | VC-1 | Vidvox Hap | VP3/5/6 | VP7/8/9 | WMV1/2/3 | Xvid/MPEG-4 | RealVideo | Uncompressed video (v210, Y8, I420, \x2026)" },
		{ IDD_PREF_AUDIO_DECODING, L"Audio decoder configuration | Output sample format: | Int16 | Int24 | Int32 | Float | AAC | AC3/E-AC3/TrueHD/MLP | AC-4 (Experimental) | ALAC | ALS | AMR | APE | Bink Audio | DSP Group TrueSpeech | DTS | DSD/DST | FLAC | Indeo Audio | LPCM | MPEG Audio | MusePack SV7/SV8 | Nellymoser | Opus | PS2 Audio (PCM/ADPCM) | QDesign Music Codec | RealAudio | Shorten | Speex | TAK | TTA | Vorbis | Voxware MetaSound | WavPack lossless audio | WMA v.1/v.2 | WMA v.9 Professional | WMA Lossless | WMA Voice | Other PCM/ADPCM" },
		{ IDD_PPAGEFILTERSPRIORITY, L"Source Filters | HTTP: | UDP: | AVI: | MKV: | MPEG-TS: | MPEG-PS: | MP4: | FLV: | WMV: | To use this functionality, add the desired source filters to 'External Filters' and click 'Apply'. After that, you can specify the desired source filter for a specific file format." },

		{ IDD_PREF_VIDEO_SIZING, L"Framing | Framing mode | Default mode | Do not scale at small frame size increases | Do not scale at small frame size decreases | Default | Keep aspect ratio | Override aspect ratio | 4:3 | 5:4 | 16:9 | 2.35:1 | 1.85:1" },
		{ IDD_PPAGEVIDEO, L"Video renderer | Properties | EVR-CP and EVR Sync settings | Select D3D9 Render Device | Exclusive full screen on an additional window | 10-bit RGB output | Reset when changing display | EVR Buffers: | Surface format: | Resizer: | Downscaling <50%: | Output range: | MPC Video Renderer settings | Exclusive full screen on an additional window (experimental) | Default | Presentation mode:" },
		{ IDD_PPAGEYOUTUBE, L"Network timeouts | Connection | Receiving data | Preferred video format: | 50/60 fps | HDR | Preferred audio format: | Preferred audio track language: | Load playlist | Use the built-in YouTube playlist parser | yt-dlp | Executable file: | Select max bitrate | AceStream address: | MatriX (TorrServer) address: | User agent: | Default" },
		{ IDD_PPAGEWEBSERVER, L"Listen on port: | Image quality %: | Enable compression | Allow access from localhost only | Enable preview | Print debug information | Launch in web browser... | Serve pages from: | Browse... | Deploy... | Default page: | CGI handlers: (.ext1=path1;.ext2=path2;...)" },
		{ IDD_PPAGECOLOR, L"Color controls (for EVR, madVR and MPC VR) | Brightness | Contrast | Hue | Saturation | Reset | Color Management | (for EVR-CP, surface 10/16-bit) | Input type: | Ambient Light: | Rendering Intent:" },
		{ IDD_PPAGEMISC, L"Process priority above normal | Enable MiniDump | FFmpeg executable file | Manual updates" },
		{ IDD_PPAGECAPTURE, L"Default Device | Analog | Digital | Analog settings | Video | Audio | Country | Digital settings (BDA) | Network Provider | Tuner | Receiver" },
		{ IDD_PPAGESYNC, L"EVR (custom presenter) settings | VSync | Internal VSync | Enable frame time correction | Flush GPU before VSync | Flush GPU after Present | Wait for flushes | EVR Sync settings | Sync video to display | Present at nearest VSync | Frequency adjustment: | Target sync offset: | Control limits: | +/- | Changes take effect after the playback has been closed and restarted." },
		{ IDD_PPAGEFULLSCREEN, L"Launch files in fullscreen | Always show playback controls | Show controls in fullscreen for | sec. | 0: auto-hide; -1: don't hide | Exit fullscreen at the end of playback | Exit fullscreen when focus lost | Fullscreen monitor | Use autochange fullscreen monitor mode | Add | Del | Down | Delay: | Change display mode before starting playback | Apply default monitor mode on fullscreen exit | Restore resolution on program exit" },
		{ IDD_PPAGESUBTITLES, L"Autoload paths | Reset | Prefer external subtitles over embedded subtitles | Ignore embedded subtitles | Auto-reload subtitle files after detecting modification | Default code page: | Automatically detect code page" },
	};
	for (const auto& entry : index) {
		if (entry.id == id) return CString(entry.labels);
	}
	return CString();
}

void CPPageSheet::ClearPreferenceHighlight()
{
	if (m_searchOutline.GetSafeHwnd()) m_searchOutline.DestroyWindow();
}

void CPPageSheet::HighlightPreference(CPropertyPage* page, const CString& query)
{
	ClearPreferenceHighlight();
	if (!page || !page->GetSafeHwnd() || !page->IsWindowVisible()) return;
	for (CWnd* child = page->GetWindow(GW_CHILD); child; child = child->GetWindow(GW_HWNDNEXT)) {
		if (!child->IsWindowVisible()) continue;
		CString label;
		child->GetWindowText(label);
		label.Remove(L'&');
		label.MakeLower();
		if (label.IsEmpty() || label.Find(query) < 0) continue;
		// A transparent, non-interactive border highlights the existing control
		// without modifying its text, focus, value or enabled state.
		CRect rect, bounds;
		child->GetWindowRect(&rect);
		page->ScreenToClient(&rect);
		page->GetClientRect(&bounds);
		rect.InflateRect(2, 2);
		rect.IntersectRect(&rect, &bounds);
		if (rect.IsRectEmpty()) return;
		if (m_searchOutline.CreateEx(WS_EX_TRANSPARENT | WS_EX_NOPARENTNOTIFY, L"STATIC", nullptr,
			WS_CHILD | WS_VISIBLE | SS_ETCHEDFRAME, rect, page, 0x7F03)) {
			m_searchOutline.SetWindowPos(&CWnd::wndTop, 0, 0, 0, 0,
				SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}
		return;
	}
}

void CPPageSheet::FindPreferencesPage()
{
	CString query;
	m_preferencesSearch.GetWindowText(query);
	query.Trim();
	query.MakeLower();
	ClearPreferenceHighlight();
	if (query.IsEmpty()) return;
	auto* tabs = GetTabControl();
	if (!tabs || !tabs->GetSafeHwnd()) return;
	const int count = tabs->GetItemCount();
	if (count <= 0 || count != GetPageCount()) return;
	const int active = tabs->GetCurSel();
	if (active < -1 || active >= count) return;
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
		path += L" | ";
		path += PreferencesResourceLabels(reinterpret_cast<UINT_PTR>(GetPage(index)->m_pPSP->pszTemplate));
		path.MakeLower();
		if (path.Find(query) >= 0) {
			// Select the native page first, including hidden secondary sections.
			if (!SetActivePage(index)) return;
			SelectPageTreeItem(index);
			if (auto* tree = GetPageTreeControl()) {
				if (auto node = GetPageTreeItem(index)) tree->EnsureVisible(node);
			}
			if (GetActivePage() == GetPage(index)) HighlightPreference(GetPage(index), query);
			m_preferencesSearch.SetFocus();
			return;
		}
	}
	MessageBeep(MB_OK);
}

BOOL CPPageSheet::PreTranslateMessage(MSG* msg)
{
	if (modelessOptions && msg->message == WM_KEYDOWN && (msg->wParam == VK_RETURN || msg->wParam == VK_SPACE)) {
		if (auto* tree = GetPageTreeControl(); tree && msg->hwnd == tree->GetSafeHwnd()) {
			if (auto item = tree->GetSelectedItem(); item && tree->ItemHasChildren(item) && static_cast<int>(tree->GetItemData(item)) < 0) {
				if (!(msg->lParam & (1L << 30))) tree->Expand(item, TVE_TOGGLE);
				return TRUE;
			}
		}
	}
	// Keep search editing local: returning FALSE would let the MFC message
	// walk reach the main frame's accelerator table (including Options).
	if (modelessOptions && m_preferencesSearch.GetSafeHwnd() &&
		msg->hwnd == m_preferencesSearch.GetSafeHwnd() &&
		::GetFocus() == m_preferencesSearch.GetSafeHwnd() &&
		msg->message >= WM_KEYFIRST && msg->message <= WM_KEYLAST) {
		if (msg->message == WM_KEYDOWN && msg->wParam == VK_RETURN) {
			FindPreferencesPage();
			return TRUE;
		}
		// Preserve dialog traversal and Cancel semantics for Tab and Escape.
		if (msg->message == WM_KEYDOWN &&
			(msg->wParam == VK_TAB || msg->wParam == VK_ESCAPE) &&
			__super::PreTranslateMessage(msg)) return TRUE;
		::TranslateMessage(msg);
		::DispatchMessageW(msg);
		return TRUE;
	}
	if(modelessOptions && msg->message==WM_KEYDOWN && msg->wParam==VK_RETURN) {
		const HWND focus=::GetFocus();
		if(focus && focus==msg->hwnd) {
			wchar_t type[64]={};
			::GetClassNameW(focus,type,64);
			if(!_wcsicmp(type,L"Button")) {
				if(!(msg->lParam&(1L<<30))) ::SendMessageW(focus,BM_CLICK,0,0);
				return TRUE;
			}
		}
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

bool CPPageSheet::HasPreviews()
{
	for(int i=0;i<GetPageCount();++i) {
		auto page=DYNAMIC_DOWNCAST(CPPageBase,GetPage(i));
		if(page && page->HasPreviews()) return true;
	}
	return false;
}

void CPPageSheet::FinishPreviews(bool commit)
{
	for(int i=0;i<GetPageCount();++i) {
		auto page=DYNAMIC_DOWNCAST(CPPageBase,GetPage(i));
		if(page && page->HasPreviews()) page->FinishPreviews(commit);
	}
}

void CPPageSheet::SyncPinnedControls()
{
	if(m_fullscreen.GetSafeHwnd()) m_fullscreen.CheckDlgButton(IDC_NX_PIN_CONTROLS,AfxGetAppSettings().pinControls);
}

void CPPageSheet::SyncRepeatMode()
{
	m_repeatPrefs.SyncModes();
}

int CPPageSheet::SectionIndex(const CPropertyPage* page) const
{
	if (page == &m_video) return 0;
	if (page == &m_sync) return 1;
	if (page == &m_externalfilters) return 2;
	if (page == &m_filterspriority) return 3;
	return -1;
}

int CPPageSheet::NavigationPageIndex(int nPage)
{
	if (m_sectionSwitch.GetSafeHwnd() && nPage >= 0 && nPage < GetPageCount()) {
		const int section = SectionIndex(GetPage(nPage));
		const int primary = section == 1 ? GetPageIndex(&m_video) :
			section == 3 ? GetPageIndex(&m_externalfilters) : nPage;
		if (primary >= 0 && primary < GetPageCount()) return primary;
	}
	return nPage;
}

void CPPageSheet::UpdateSectionSwitch()
{
	if (!m_sectionSwitch.GetSafeHwnd()) return;
	const int active = GetActiveIndex();
	const int section = active >= 0 && active < GetPageCount() ? SectionIndex(GetPage(active)) : -1;
	if (section < 0) {
		if(m_sectionSwitch.IsWindowVisible()) m_sectionSwitch.ShowWindow(SW_HIDE);
		return;
	}
	const wchar_t* labels[] = { L"Synchronization >", L"< Renderer settings", L"Source filter priority >", L"< External filters" };
	CString label; m_sectionSwitch.GetWindowText(label);
	if(label!=labels[section]) m_sectionSwitch.SetWindowText(labels[section]);
	if(!m_sectionSwitch.IsWindowVisible()) m_sectionSwitch.ShowWindow(SW_SHOW);
}

void CPPageSheet::UpdateModifiedPage(HWND page, bool modified)
{
	if (!page) return;
	for (int i = 0; i < GetPageCount(); ++i) {
		auto* nativePage = GetPage(i);
		if (nativePage->GetSafeHwnd() != page) continue;
		if (modified) m_dirtyPages.insert(nativePage);
		else m_dirtyPages.erase(nativePage);
		const int section = SectionIndex(nativePage);
		if (section >= 0) m_sectionDirty[section] = modified;
		break;
	}
}

void CPPageSheet::RefreshModifiedPages()
{
	if (m_modelessApply.GetSafeHwnd()) m_modelessApply.EnableWindow(!m_dirtyPages.empty());
	auto* tree = GetPageTreeControl();
	if (!tree || !tree->GetSafeHwnd()) return;
	for (int i = 0; i < GetPageCount(); ++i) {
		const int section = SectionIndex(GetPage(i));
		bool modified = m_dirtyPages.count(GetPage(i)) != 0;
		if (m_sectionSwitch.GetSafeHwnd() && section >= 0) {
			modified = m_sectionDirty[section & ~1] || m_sectionDirty[(section & ~1) + 1];
		}
		if (auto node = GetPageTreeItem(i)) tree->SetItemState(node, modified ? TVIS_BOLD : 0, TVIS_BOLD);
	}
}

void CPPageSheet::ClearModifiedPages()
{
	m_dirtyPages.clear();
	for (auto& dirty : m_sectionDirty) dirty = false;
	RefreshModifiedPages();
}

int CPPageSheet::PendingSubtitleRenderer()
{
	if (m_subMisc.GetSafeHwnd()) {
		const int selected = m_subMisc.m_cbSubtitleRenderer.GetCurSel();
		if (selected != CB_ERR) return selected;
	}
	return AfxGetAppSettings().iSubtitleRenderer;
}

void CPPageSheet::RefreshSubtitleDependencies()
{
	if (m_subSyncPrefs.GetSafeHwnd()) {
		m_subSyncPrefs.GetDlgItem(IDC_CHECK_SUBRESYNC)->EnableWindow(PendingSubtitleRenderer() == SUBRNDT_ISR);
	}
}

void CPPageSheet::UpdateRevertPage()
{
	if (m_revertPage.GetSafeHwnd()) {
		const int index = GetActiveIndex();
		if (index < 0 || index >= GetPageCount() || !GetPage(index)->GetSafeHwnd()) {
			m_revertPage.EnableWindow(FALSE);
			return;
		}
		auto* activePage = GetPage(index);
		bool enabled = activePage == &m_abPrefs && m_abPrefs.IsWindowVisible() && m_abPrefs.HasPending();
		if (activePage == &m_internalfilters || activePage == &m_videoDecodingPrefs || activePage == &m_audioDecodingPrefs || activePage == &m_repeatPrefs || activePage == &m_videoSizingPrefs || activePage == &m_volumePrefs || activePage == &m_audio || activePage == &m_soundprocessing || activePage == &m_substyle || activePage == &m_subtitles || activePage == &m_subMisc || activePage == &m_mouse || activePage == &m_misc || activePage == &m_sync || activePage == &m_videoNavPrefs || activePage == &m_webserver || activePage == &m_formats || activePage == &m_interface || activePage == &m_acceltbl || activePage == &m_video || activePage == &m_windowsize || activePage == &m_tuner || activePage == &m_fullscreen || activePage == &m_color || activePage == &m_externalfilters || activePage == &m_filterspriority || activePage == &m_osd || activePage == &m_youtube || activePage == &m_remotePrefs || activePage == &m_subPositionPrefs || activePage == &m_subSyncPrefs || activePage == &m_audioTrackPrefs || activePage == &m_playlistNavPrefs || activePage == &m_playlistAppearancePrefs || activePage == &m_player || activePage == &m_historyPrefs || activePage == &m_storagePrefs || activePage == &m_menuPrefs || activePage == &m_timelinePrefs || activePage == &m_playback || activePage == &m_speedPrefs || activePage == &m_seekingPrefs) {
			const int section = SectionIndex(activePage);
			enabled = m_dirtyPages.count(activePage) != 0;
			if (m_sectionSwitch.GetSafeHwnd() && section >= 0) {
				enabled = m_sectionDirty[section & ~1] || m_sectionDirty[(section & ~1) + 1];
			}
		}
		if (activePage == &m_osdInfoPrefs || activePage==&m_playlistDockPrefs || activePage==&m_shaderPrefs) {
			enabled = m_dirtyPages.count(activePage) != 0;
		}
		m_revertPage.EnableWindow(enabled);
	}
}

// Scroll only the active property page. Keep the tree, search box and
// modeless footer outside the viewport and preserve the page's tab order.
// The stored offset describes the physical displacement, not the scrollbar
// position (which Windows may clamp when the viewport changes).
static int PreferenceOffset(HWND page)
{
	return static_cast<int>(reinterpret_cast<INT_PTR>(::GetPropW(page,L"MPC.Options.Offset")));
}

static void ScrollPreferencePage(HWND page,int target)
{
	SCROLLINFO info={sizeof(info),SIF_ALL};
	if(!::GetScrollInfo(page,SB_VERT,&info)) return;
	const int pos=std::clamp(target,info.nMin,std::max(info.nMin,info.nMax+1-int(info.nPage)));
	if(pos!=info.nPos) ::SetScrollPos(page,SB_VERT,pos,TRUE);
	const int actual=::GetScrollPos(page,SB_VERT);
	const int old=PreferenceOffset(page);
	if(actual==old) return;
	// Move immediate children without scrolling stale pixels in the viewport.
	for(HWND child=::GetWindow(page,GW_CHILD);child;child=::GetWindow(child,GW_HWNDNEXT)) {
		RECT r; if(!::GetWindowRect(child,&r)) continue;
		::MapWindowPoints(nullptr,page,reinterpret_cast<POINT*>(&r),2);
		::SetWindowPos(child,nullptr,r.left,r.top+old-actual,0,0,
			SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
	}
	if(actual) ::SetPropW(page,L"MPC.Options.Offset",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(actual)));
	else ::RemovePropW(page,L"MPC.Options.Offset");
	::InvalidateRect(page,nullptr,FALSE);
}

static LRESULT CALLBACK PreferenceViewport(HWND page,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR)
{
	if(msg==WM_NCDESTROY) {
		::RemovePropW(page,L"MPC.Options.ScrollTheme");
		::RemovePropW(page,L"MPC.Options.Offset");
		::RemoveWindowSubclass(page,PreferenceViewport,id);
	}
	if((msg==WM_VSCROLL && !lp) || msg==WM_MOUSEWHEEL) {
		SCROLLINFO info={sizeof(info),SIF_ALL};
		if(::GetScrollInfo(page,SB_VERT,&info) && info.nMax+1>int(info.nPage)) {
			int pos=info.nPos;
			if(msg==WM_MOUSEWHEEL) pos-=MulDiv(short(HIWORD(wp)),54,WHEEL_DELTA);
			else switch(LOWORD(wp)) {
			case SB_LINEUP: pos-=18; break;
			case SB_LINEDOWN: pos+=18; break;
			case SB_PAGEUP: pos-=int(info.nPage); break;
			case SB_PAGEDOWN: pos+=int(info.nPage); break;
			case SB_TOP: pos=0; break;
			case SB_BOTTOM: pos=info.nMax; break;
			case SB_THUMBTRACK: case SB_THUMBPOSITION: pos=info.nTrackPos; break;
			default: return 0;
			}
			ScrollPreferencePage(page,pos);
			return 0;
		}
	}
	return ::DefSubclassProc(page,msg,wp,lp);
}

static UINT OptionsDpi(HWND wnd)
{
	using DpiFn=UINT (WINAPI*)(HWND);
	static const auto get=reinterpret_cast<DpiFn>(::GetProcAddress(::GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
	const UINT dpi=get?get(wnd):0;
	return dpi?dpi:96;
}

// Resolve the saved monitor before scaling logical dimensions. Load Shcore
// dynamically to retain compatibility with older Windows versions.
static UINT OptionsMonitorDpi(HMONITOR monitor,UINT fallback)
{
	using MonitorDpiFn=HRESULT (WINAPI*)(HMONITOR,int,UINT*,UINT*);
	static const HMODULE module=::LoadLibraryW(L"shcore.dll");
	static const auto get=module?reinterpret_cast<MonitorDpiFn>(::GetProcAddress(module,"GetDpiForMonitor")):nullptr;
	UINT x=0,y=0;
	return get && SUCCEEDED(get(monitor,0,&x,&y)) && y ? y : fallback;
}

void CPPageSheet::RestoreBounds(CWnd* owner)
{
	ScopedPageRefresh restoring(restoringBounds);
	CenterWindow(owner);
	auto page=GetActivePage();
	if(!page || !page->GetSafeHwnd()) return;
	CRect client,window;
	GetClientRect(client);
	optionsDpi=OptionsDpi(m_hWnd);
	ModifyStyle(0,WS_THICKFRAME|WS_MAXIMIZEBOX|WS_CLIPCHILDREN,SWP_FRAMECHANGED);
	GetWindowRect(window);
	minimumWindow=CSize(1,1);
	int x=window.left,y=window.top,w=window.Width(),h=window.Height();
	auto& profile=AfxGetProfile();
	profile.ReadInt(L"Options window",L"Left",x,-100000,100000);
	profile.ReadInt(L"Options window",L"Top",y,-100000,100000);
	int logicalW=MulDiv(w,96,optionsDpi),logicalH=MulDiv(h,96,optionsDpi);
	profile.ReadInt(L"Options window",L"Width96",logicalW,1,32768);
	profile.ReadInt(L"Options window",L"Height96",logicalH,1,32768);
	const HMONITOR destination=::MonitorFromPoint(POINT{x,y},MONITOR_DEFAULTTONEAREST);
	const UINT targetDpi=OptionsMonitorDpi(destination,optionsDpi);
	w=MulDiv(logicalW,targetDpi,96);
	h=MulDiv(logicalH,targetDpi,96);
	MONITORINFO monitor={sizeof(monitor)};
	if(::GetMonitorInfoW(destination,&monitor)) {
		CRect work=monitor.rcWork;
		w=std::min(work.Width(),std::max(MulDiv(792,targetDpi,96),w));
		h=std::min(work.Height(),std::max(MulDiv(390,targetDpi,96),h));
		x=std::clamp<int>(x,work.left,work.right-w);
		y=std::clamp<int>(y,work.top,work.bottom-h);
	}
	SetWindowPos(nullptr,x,y,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
	optionsDpi=OptionsDpi(m_hWnd);
	QueueOptionsLayout();
}

void CPPageSheet::QueueOptionsLayout()
{
	if(destroyingOptions || !GetSafeHwnd() || !minimumWindow.cx) return;
	layoutPending=true;
	if(!layoutPosted && !resizing && !dpiTransitionInProgress)
		layoutPosted=PostMessage(WM_PREF_LAYOUT)!=FALSE;
}

void CPPageSheet::LayoutOptions()
{
	if(resizing || dpiTransitionInProgress || restoringBounds) {
		layoutPending=true;
		return;
	}
	if(!minimumWindow.cx || IsIconic() || destroyingOptions) return;
	layoutPending=false;
	ScopedPageRefresh layoutGuard(resizing);
	optionsDpi=OptionsDpi(m_hWnd);
	CRect client;
	GetClientRect(client);
	// Rebuild from the current sheet client rectangle. A DPI transition
	// can already have moved the children before WM_SIZE reaches MFC.
	auto px=[&](int n){return MulDiv(n,optionsDpi,96);};
	const int w=client.Width(),h=client.Height(),gap=px(8),bh=px(26),bw=px(82);
	if(w<=0 || h<=0) return;
	const int footer=std::max(gap,h-gap-bh), bottom=std::max(gap,footer-gap);
	const int treeWidth=std::min(std::clamp(w/4,px(180),px(340)),std::max(1,w/3));
	const int left=treeWidth+2*gap;
	CRect window; GetWindowRect(window);
	minimumWindow=CSize(px(792)+window.Width()-w,px(390)+window.Height()-h);
	MONITORINFO monitor={sizeof(monitor)};
	if(::GetMonitorInfoW(::MonitorFromWindow(m_hWnd,MONITOR_DEFAULTTONEAREST),&monitor)) {
		minimumWindow.cx=std::min<LONG>(minimumWindow.cx,monitor.rcWork.right-monitor.rcWork.left);
		minimumWindow.cy=std::min<LONG>(minimumWindow.cy,monitor.rcWork.bottom-monitor.rcWork.top);
	}
	struct Placement { HWND hwnd; CRect rect; };
	Placement moves[9];
	int count=0;
	auto place=[&](CWnd* child,int x,int y,int width,int height) {
		if(!child || !child->GetSafeHwnd()) return;
		HWND hwnd=child->GetSafeHwnd();
		CRect requested(x,y,x+std::max(1,width),y+std::max(1,height)), actual;
		if(!::GetWindowRect(hwnd,&actual)) return;
		::MapWindowPoints(nullptr,::GetParent(hwnd),reinterpret_cast<POINT*>(&actual),2);
		if(actual!=requested) moves[count++]={hwnd,requested};
	};
	place(&m_preferencesSearch,gap,gap,treeWidth,bh);
	const int treeY=m_preferencesSearch.GetSafeHwnd()?2*gap+bh:gap;
	place(GetPageTreeControl(),gap,treeY,treeWidth,bottom-treeY);
	place(GetDlgItem(0xffff),left,gap,w-left-gap,bottom-gap);
	place(&m_revertPage,gap,footer,px(124),bh);
	const int buttons=std::max(gap,w-3*(bw+gap));
	place(&m_sectionSwitch,2*gap+px(124),footer,buttons-3*gap-px(124),bh);
	place(&m_modelessOK,buttons,footer,bw,bh);
	place(&m_modelessCancel,buttons+bw+gap,footer,bw,bh);
	place(&m_modelessApply,buttons+2*(bw+gap),footer,bw,bh);
	// All chrome controls share the sheet as parent.
	const UINT flags=SWP_NOZORDER|SWP_NOACTIVATE;
	HDWP batch=count?::BeginDeferWindowPos(count):nullptr;
	for(int i=0;batch && i<count;++i) {
		const auto& m=moves[i];
		batch=::DeferWindowPos(batch,m.hwnd,nullptr,m.rect.left,m.rect.top,m.rect.Width(),m.rect.Height(),flags);
	}
	if(count && (!batch || !::EndDeferWindowPos(batch))) {
		for(int i=0;i<count;++i) {
			const auto& m=moves[i];
			::SetWindowPos(m.hwnd,nullptr,m.rect.left,m.rect.top,m.rect.Width(),m.rect.Height(),flags);
		}
	}
	auto page=GetActivePage();
	if(page && page->GetSafeHwnd()) {
		CRect view(left+gap,gap+px(34),std::max(left+gap+1,w-2*gap),std::max(gap+px(34)+1,bottom-gap));
		HWND wnd=page->GetSafeHwnd();
		if(!::GetPropW(wnd,L"MPC.Options.ScrollTheme")) {
			DarkTheme::ThemeScrollbars(wnd,DarkTheme::IsActive());
			::SetPropW(wnd,L"MPC.Options.ScrollTheme",wnd);
		}
		::SetWindowSubclass(wnd,PreferenceViewport,1,0);
		CRect units(0,0,296,page==&m_playlistAppearancePrefs?400:264);
		::MapDialogRect(wnd,&units);
		int content=units.Height();
		const int previous=PreferenceOffset(wnd);
		for(HWND item=::GetWindow(wnd,GW_CHILD);item;item=::GetWindow(item,GW_HWNDNEXT)) {
			if(!(::GetWindowLongW(item,GWL_STYLE)&WS_VISIBLE)) continue;
			CRect bounds; ::GetWindowRect(item,&bounds);
			::MapWindowPoints(nullptr,wnd,reinterpret_cast<POINT*>(&bounds),2);
			content=std::max(content,int(bounds.bottom)+previous+gap);
		}
		CRect actual;
		page->GetWindowRect(actual);
		::MapWindowPoints(nullptr,::GetParent(wnd),reinterpret_cast<POINT*>(&actual),2);
		if(actual!=view) page->SetWindowPos(nullptr,view.left,view.top,view.Width(),view.Height(),flags);
		CRect viewport; page->GetClientRect(viewport);
		const int height=std::max(1,viewport.Height());
		SCROLLINFO info={sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS};
		info.nMax=std::max(0,content-1);
		info.nPage=height;
		info.nPos=std::clamp(previous,0,std::max(0,content-height));
		::SetScrollInfo(wnd,SB_VERT,&info,TRUE);
		ScrollPreferencePage(wnd,info.nPos);
	}
}

LRESULT CPPageSheet::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	if(modelessOptions && GetSafeHwnd()) {
		if(message==WM_DPICHANGED && lParam && minimumWindow.cx) {
			if(dpiTransitionInProgress) return __super::WindowProc(message,wParam,lParam);
			LRESULT result;
			{
				ScopedPageRefresh transition(dpiTransitionInProgress);
				const CRect suggested=*reinterpret_cast<RECT*>(lParam);
				CRect before; GetWindowRect(before);
				// Unscroll before native DPI processing so offsets are not scaled twice.
				for(int i=0;i<GetPageCount();++i) {
					HWND page=GetPage(i)->GetSafeHwnd();
					if(page && PreferenceOffset(page)) ScrollPreferencePage(page,0);
				}
				result=__super::WindowProc(message,wParam,lParam);
				if(!GetSafeHwnd()) return result;
				CRect actual; GetWindowRect(actual);
				// Native processing owns geometry when it has already moved the sheet.
				if(actual==before && actual!=suggested && !restoringBounds)
					SetWindowPos(nullptr,suggested.left,suggested.top,suggested.Width(),suggested.Height(),SWP_NOZORDER|SWP_NOACTIVATE);
				optionsDpi=OptionsDpi(m_hWnd);
			}
			QueueOptionsLayout();
			return result;
		}
		if(message==WM_PREF_LAYOUT) {
			layoutPosted=false;
			if(layoutPending) LayoutOptions();
			if(layoutPending && !restoringBounds && !dpiTransitionInProgress && !resizing && !IsIconic()) QueueOptionsLayout();
			return 0;
		}
		if(message==WM_DESTROY) {
			destroyingOptions=true;
			layoutPending=false;
		}
		if(message==WM_DESTROY && minimumWindow.cx && !dpiTransitionInProgress && !restoringBounds && !IsIconic() && !IsZoomed()) {
			CRect r; GetWindowRect(r);
			auto& profile=AfxGetProfile();
			profile.WriteInt(L"Options window",L"Left",r.left);
			profile.WriteInt(L"Options window",L"Top",r.top);
			profile.WriteInt(L"Options window",L"Width96",MulDiv(r.Width(),96,optionsDpi));
			profile.WriteInt(L"Options window",L"Height96",MulDiv(r.Height(),96,optionsDpi));
		}
		// Reject spurious native dirty messages before they reach the property sheet.
		// Do not clear previously pending edits when switching pages.
		if (message == PSM_CHANGED && m_refreshingPage) return 0;
		if (message == WM_PREF_REFRESH_FOOTER) {
			m_footerRefreshPending = false;
			RefreshModifiedPages();
			UpdateRevertPage();
			UpdateSectionSwitch();
			return 0;
		}
		if (message == WM_COMMAND && LOWORD(wParam) == 0x7F04 && m_sectionSwitch.GetSafeHwnd() && reinterpret_cast<HWND>(lParam) == m_sectionSwitch.GetSafeHwnd()) {
			const int section = SectionIndex(GetActivePage());
			CPropertyPage* pages[] = { &m_video, &m_sync, &m_externalfilters, &m_filterspriority };
			if (section >= 0) {
				ClearPreferenceHighlight();
				SetActivePage(pages[section ^ 1]);
				QueueFooterRefresh();
			}
			return 0;
		}
		if (message == WM_COMMAND && LOWORD(wParam) == 0x7F02 && m_revertPage.GetSafeHwnd() && reinterpret_cast<HWND>(lParam) == m_revertPage.GetSafeHwnd()) {
			ScopedPageRefresh refresh(m_refreshingPage);
			const bool revertEnabled=m_revertPage.IsWindowEnabled()!=FALSE;
			if(auto page=DYNAMIC_DOWNCAST(CPPageBase,GetActivePage()); page && page->HasPreviews()) {
				page->FinishPreviews(false);
				page->SetModified(FALSE);
			}
			if (GetActivePage() == &m_abPrefs && m_abPrefs.HasPending()) m_abPrefs.RevertPending();
			else if (revertEnabled) {
				const int section = SectionIndex(GetActivePage());
				if (m_sectionSwitch.GetSafeHwnd() && section >= 0) {
					// Revert both sections of the visible logical page, but only dirty ones.
					if (section < 2) {
						if (m_sectionDirty[0]) m_video.RevertPending();
						if (m_sectionDirty[1]) m_sync.RevertPending();
					} else {
						if (m_sectionDirty[2]) m_externalfilters.RevertPending();
						if (m_sectionDirty[3]) m_filterspriority.RevertPending();
					}
				}
				else if (GetActivePage() == &m_internalfilters) m_internalfilters.RevertPending();
				else if (GetActivePage() == &m_videoDecodingPrefs) m_videoDecodingPrefs.RevertPending();
				else if (GetActivePage() == &m_audioDecodingPrefs) m_audioDecodingPrefs.RevertPending();
				else if (GetActivePage() == &m_repeatPrefs) m_repeatPrefs.RevertPending();
				else if (GetActivePage() == &m_videoSizingPrefs) m_videoSizingPrefs.RevertPending();
				else if (GetActivePage() == &m_volumePrefs) m_volumePrefs.RevertPending();
				else if (GetActivePage() == &m_audio) m_audio.RevertPending();
				else if (GetActivePage() == &m_soundprocessing) m_soundprocessing.RevertPending();
				else if (GetActivePage() == &m_substyle) m_substyle.RevertPending();
				else if (GetActivePage() == &m_subtitles) m_subtitles.RevertPending();
				else if (GetActivePage() == &m_subMisc) m_subMisc.RevertPending();
				else if (GetActivePage() == &m_mouse) m_mouse.RevertPending();
				else if (GetActivePage() == &m_misc) m_misc.RevertPending();
				else if (GetActivePage() == &m_sync) m_sync.RevertPending();
				else if (GetActivePage() == &m_videoNavPrefs) m_videoNavPrefs.RevertPending();
				else if (GetActivePage() == &m_webserver) m_webserver.RevertPending();
				else if (GetActivePage() == &m_formats) m_formats.RevertPending();
				else if (GetActivePage() == &m_interface) m_interface.RevertPending();
				else if (GetActivePage() == &m_acceltbl) m_acceltbl.RevertPending();
				else if (GetActivePage() == &m_video) m_video.RevertPending();
				else if (GetActivePage() == &m_windowsize) m_windowsize.RevertPending();
				else if (GetActivePage() == &m_tuner) m_tuner.RevertPending();
				else if (GetActivePage() == &m_fullscreen) m_fullscreen.RevertPending();
				else if (GetActivePage() == &m_color) m_color.RevertPending();

				else if (GetActivePage() == &m_externalfilters) m_externalfilters.RevertPending();
				else if (GetActivePage() == &m_filterspriority) m_filterspriority.RevertPending();
				else if (GetActivePage() == &m_osd) m_osd.RevertPending();
				else if (GetActivePage() == &m_osdInfoPrefs) m_osdInfoPrefs.RevertPending();
				else if (GetActivePage() == &m_youtube) m_youtube.RevertPending();
				else if (GetActivePage() == &m_remotePrefs) m_remotePrefs.RevertPending();
				else if (GetActivePage() == &m_subPositionPrefs) m_subPositionPrefs.RevertPending();
				else if (GetActivePage() == &m_subSyncPrefs) m_subSyncPrefs.RevertPending();
				else if (GetActivePage() == &m_audioTrackPrefs) m_audioTrackPrefs.RevertPending();
				else if (GetActivePage() == &m_playlistNavPrefs) m_playlistNavPrefs.RevertPending();
				else if (GetActivePage() == &m_playlistAppearancePrefs) m_playlistAppearancePrefs.RevertPending();
				else if (GetActivePage() == &m_player) m_player.RevertPending();
				else if (GetActivePage() == &m_historyPrefs) m_historyPrefs.RevertPending();
				else if (GetActivePage() == &m_storagePrefs) m_storagePrefs.RevertPending();
				else if (GetActivePage() == &m_menuPrefs) m_menuPrefs.RevertPending();
				else if (GetActivePage() == &m_timelinePrefs) m_timelinePrefs.RevertPending();
				else if (GetActivePage() == &m_playback) m_playback.RevertPending();
				else if (GetActivePage() == &m_speedPrefs) m_speedPrefs.RevertPending();
				else if (GetActivePage() == &m_seekingPrefs) m_seekingPrefs.RevertPending();
			}
			RefreshModifiedPages();
			UpdateRevertPage();
			return 0;
		}
		if(message==WM_CLOSE || (message==WM_SYSCOMMAND && (wParam&0xfff0)==SC_CLOSE) ||
			(message==WM_COMMAND && LOWORD(wParam)==IDCANCEL)) {
			FinishPreviews(false);
			__super::WindowProc(WM_COMMAND,MAKEWPARAM(IDCANCEL,BN_CLICKED),0);
			if(GetSafeHwnd()) DestroyWindow();
			AfxGetMainFrame()->PostMessage(WM_SAVESETTINGS);
			return 0;
		}
		if(message==WM_COMMAND && (LOWORD(wParam)==IDOK || LOWORD(wParam)==ID_APPLY_NOW)) {
			const bool close=LOWORD(wParam)==IDOK;
			// A native property page can synthesize IDOK before the sheet
			// sees Enter. Only the explicit footer button may close it.
			if(close && ::GetFocus()!=m_modelessOK.GetSafeHwnd() &&
				(!lParam || (::GetKeyState(VK_RETURN)&0x8000))) return 0;
			SetRedraw(FALSE);
			const bool applied=SendMessage(PSM_APPLY)!=0;
			if(GetSafeHwnd()) {
				LayoutOptions();
				SetRedraw(TRUE);
				RedrawWindow(nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
			}
			if (applied && GetSafeHwnd()) {
				FinishPreviews(true);
				ClearModifiedPages();
				AfxGetMainFrame()->PostMessage(WM_SAVESETTINGS);
				if (close) DestroyWindow();
			}
			if (GetSafeHwnd()) {
				UpdateRevertPage();
				QueueOptionsLayout();
			}
			return 0;
		}
	}
	// Guard only synchronous native page activation, not ordinary control edits.
	bool activating = message == PSM_SETCURSEL || message == PSM_SETCURSELID;
	if (message == WM_NOTIFY && lParam) {
		const auto* notification = reinterpret_cast<const NMHDR*>(lParam);
		auto* tree = GetPageTreeControl();
		activating = tree && notification->hwndFrom == tree->GetSafeHwnd() &&
			(notification->code == TVN_SELCHANGINGA || notification->code == TVN_SELCHANGINGW);
	}
	LRESULT result;
	if (modelessOptions && activating) {
		ScopedPageRefresh refresh(m_refreshingPage);
		result = __super::WindowProc(message,wParam,lParam);
	} else {
		result = __super::WindowProc(message,wParam,lParam);
	}
	if (modelessOptions && GetSafeHwnd()) {
		if(message==WM_SIZE && wParam!=SIZE_MINIMIZED) QueueOptionsLayout();
		if(message==WM_GETMINMAXINFO && minimumWindow.cx && !resizing && lParam) {
			auto& size=reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize;
			size.x=minimumWindow.cx;
			size.y=minimumWindow.cy;
		}
		if (message == WM_NOTIFY && lParam) {
			const auto* notification = reinterpret_cast<const NMHDR*>(lParam);
			auto* tree = GetPageTreeControl();
			if (tree && notification->hwndFrom == tree->GetSafeHwnd() &&
				(notification->code == TVN_SELCHANGEDA || notification->code == TVN_SELCHANGEDW)) {
				const auto* selection = reinterpret_cast<const NMTREEVIEW*>(notification);
				if (selection->itemNew.hItem && static_cast<int>(tree->GetItemData(selection->itemNew.hItem)) >= 0)
					ClearPreferenceHighlight();
				QueueFooterRefresh();
				QueueOptionsLayout();
			}
		}
		if (message == PSM_CHANGED || message == PSM_UNCHANGED) {
			UpdateModifiedPage(reinterpret_cast<HWND>(wParam), message == PSM_CHANGED);
			QueueFooterRefresh();
		}
		if (message == PSM_SETCURSEL || message == PSM_SETCURSELID) {
			QueueFooterRefresh();
			QueueOptionsLayout();
		}
	}
	return result;
}

void CPPageSheet::QueueFooterRefresh()
{
	// Do not query or repaint active-page controls from nested notifications
	// while the property sheet is still creating/activating a native page.
	if (!m_footerRefreshPending && GetSafeHwnd()) {
		m_footerRefreshPending = PostMessage(WM_PREF_REFRESH_FOOTER) != FALSE;
	}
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
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_KEYDOWN()
END_MESSAGE_MAP()

// CTreePropSheetTreeCtrl message handlers

BOOL CTreePropSheetTreeCtrl::PreCreateWindow(CREATESTRUCT& cs)
{
	cs.dwExStyle |= WS_EX_CLIENTEDGE;
	//cs.style &= ~TVS_LINESATROOT;

	return __super::PreCreateWindow(cs);
}

void CTreePropSheetTreeCtrl::OnLButtonDown(UINT flags, CPoint point)
{
	UINT hit = 0;
	const auto item = HitTest(point, &hit);
	if (item && (hit & (TVHT_ONITEMLABEL | TVHT_ONITEMICON)) &&
		ItemHasChildren(item) && static_cast<int>(GetItemData(item)) < 0) {
		SetFocus();
		Expand(item, TVE_TOGGLE);
		return;
	}
	CTreeCtrl::OnLButtonDown(flags, point);
}

void CTreePropSheetTreeCtrl::OnLButtonDblClk(UINT flags, CPoint point)
{
	UINT hit = 0;
	const auto item = HitTest(point, &hit);
	// The first click already toggled the group; don't toggle it twice.
	if (item && (hit & (TVHT_ONITEMLABEL | TVHT_ONITEMICON)) &&
		ItemHasChildren(item) && static_cast<int>(GetItemData(item)) < 0) return;
	CTreeCtrl::OnLButtonDblClk(flags, point);
}

void CTreePropSheetTreeCtrl::OnKeyDown(UINT key, UINT repeat, UINT flags)
{
	const auto item = GetSelectedItem();
	if ((key == VK_RETURN || key == VK_SPACE) && item && ItemHasChildren(item) &&
		static_cast<int>(GetItemData(item)) < 0) {
		Expand(item, TVE_TOGGLE);
		return;
	}
	CTreeCtrl::OnKeyDown(key, repeat, flags);
}
