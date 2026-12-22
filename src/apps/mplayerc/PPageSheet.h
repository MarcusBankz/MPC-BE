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

#pragma once

#include <set>

#include "PPagePlayer.h"
#include "PPageFormats.h"
#include "PPageAccelTbl.h"
#include "PPageMouse.h"
#include "PPageLogo.h"
#include "PPagePlayback.h"
#include "PPageBase.h"
class CCompactABPrefs : public CPPageBase {
public:
	CCompactABPrefs() : CPPageBase(IDD_COMPACT_AB_PREFS, IDD_COMPACT_AB_PREFS) {}
	void SyncModes();
	void RevertPending();
	bool HasPending() const { return m_pending; }
private:
	bool m_loading = false;
	bool m_modesInitialized = false;
	bool m_lastModes[5] = {};
	bool m_pending = false;
	void RefreshPending();
protected:
	BOOL OnInitDialog() override;
	BOOL OnApply() override;
	BOOL OnCommand(WPARAM w, LPARAM l) override;
};
class CCompactRepeatPrefs : public CPPageBase {
public:
	CCompactRepeatPrefs() : CPPageBase(IDD_COMPACT_REPEAT_PREFS) {}
	void SyncModes();
	void RevertPending();
protected:
	BOOL OnInitDialog() override;
	BOOL OnApply() override;
	BOOL OnCommand(WPARAM w, LPARAM l) override;
private:
	bool m_loading = false;
};
class CFolderPrefs : public CPPageBase {
public:
	CFolderPrefs():CPPageBase(IDD_PREF_FOLDER) {}
	BOOL OnInitDialog() override;
	BOOL OnCommand(WPARAM w,LPARAM l) override;
	BOOL OnApply() override;
};
class CCompactPlaylistDockPrefs : public CPPageBase {
public:
	CCompactPlaylistDockPrefs() : CPPageBase(IDD_PREF_PLAYLIST_DOCK) {}
	void SyncDock();
protected:
	BOOL OnInitDialog() override;
	BOOL OnCommand(WPARAM w, LPARAM l) override;
};

class CCompactAudioTrackPrefs : public CPPageBase {
public:
	CCompactAudioTrackPrefs() : CPPageBase(IDD_PREF_AUDIO_TRACKS) {}
	void RevertPending();
	void SyncAudioShift();
protected:
	BOOL OnSetActive() override;
	BOOL OnInitDialog() override;
	BOOL OnApply() override;
	BOOL OnCommand(WPARAM w, LPARAM l) override;
private:
	bool m_loading = false;
	bool m_initialShiftEnabled = false;
	int m_initialShift = 0;
	void UpdateDependencies();
};

class CCompactSettingPrefs : public CPPageBase {
public:
	explicit CCompactSettingPrefs(UINT id) : CPPageBase(id), m_id(id) {}
	void RevertPending();
	void SyncPlaylistNavigation();
	void SyncSubtitleDelay();
	void SyncOSDInfo();
	BOOL OnSetActive() override;
protected:
	BOOL OnInitDialog() override;
	BOOL OnApply() override;
	BOOL OnCommand(WPARAM w, LPARAM l) override;
private:
	UINT m_id;
	bool m_loading = false;
	bool m_initialShowZeroHours = false;
	void FillCombo(UINT id, int current, bool speed);
	int ReadCombo(UINT id, int fallback);
};
#include "PPageDVD.h"
#include "PPageVideo.h"
#include "PPageColor.h"
#include "PPageYoutube.h"
#include "PPageFullscreen.h"
#include "PPageSync.h"
#include "PPageWebServer.h"
#include "PPageInternalFilters.h"
#include "PPageAudio.h"
#include "PPageSoundProcessing.h"
#include "PPageFiltersPriority.h"
#include "PPageExternalFilters.h"
#include "PPageSubtitles.h"
#include "PPageSubStyle.h"
#include "PPageSubRend.h"
#include "PPageInterface.h"
#include "PPageOSD.h"
#include "PPageWindowSize.h"
#include "PPageMisc.h"
#include "PPageCapture.h"
#include <ExtLib/ui/TreePropSheet/TreePropSheet.h>

// CTreePropSheetTreeCtrl

class CTreePropSheetTreeCtrl : public CTreeCtrl
{
	DECLARE_DYNAMIC(CTreePropSheetTreeCtrl)

public:
	CTreePropSheetTreeCtrl();
	virtual ~CTreePropSheetTreeCtrl();

protected:
	DECLARE_MESSAGE_MAP()
	virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
	afx_msg void OnLButtonDown(UINT flags, CPoint point);
	afx_msg void OnLButtonDblClk(UINT flags, CPoint point);
	afx_msg void OnKeyDown(UINT key, UINT repeat, UINT flags);
};

// CPPageSheet

class CPPageSheet : public TreePropSheet::CTreePropSheet
{
	DECLARE_DYNAMIC(CPPageSheet)

private:
	bool m_bLockPage = false;

	CPPagePlayer          m_player;
	CPPagePlayer m_historyPrefs{IDD_PREF_HISTORY};
	CPPagePlayer m_storagePrefs{IDD_PREF_STORAGE};
	CPPagePlayer m_menuPrefs{IDD_PREF_MENUS};
	CPPageFormats         m_formats;
	CPPageAccelTbl        m_acceltbl;
	CPPageMouse           m_mouse;

	CPPageInterface       m_interface;
	CPPageInterface m_timelinePrefs{IDD_PREF_TIMELINE};
	CPPageInterface m_playlistAppearancePrefs{IDD_PREF_PLAYLIST_APPEARANCE};
	CPPageOSD             m_osd;
	CPPageWindowSize      m_windowsize;
	CPPageWebServer       m_webserver;
	CPPagePlayback        m_playback;
	CCompactABPrefs       m_abPrefs;
	CCompactRepeatPrefs   m_repeatPrefs;
	CCompactSettingPrefs m_speedPrefs{IDD_PREF_SPEED};
	CPPageAudio m_volumePrefs{IDD_PREF_VOLUME_STEPS};
	CCompactSettingPrefs m_seekingPrefs{IDD_PREF_SEEKING};
	CCompactSettingPrefs m_videoNavPrefs{IDD_PREF_VIDEO_NAV};
	CCompactSettingPrefs m_playlistNavPrefs{IDD_PREF_PLAYLIST_NAV};
	CCompactPlaylistDockPrefs m_playlistDockPrefs;
	CFolderPrefs folderPrefs;

	CPPageCapture         m_tuner;
	CPPageYoutube         m_youtube;
	CPPageVideo           m_video;
	CPPageVideo m_videoSizingPrefs{IDD_PREF_VIDEO_SIZING};
	CPPageColor           m_color;
	CPPageSync            m_sync;
	CPPageFullscreen      m_fullscreen;
	CPPageAudio           m_audio;
	CPPageSoundProcessing m_soundprocessing;
	CCompactAudioTrackPrefs m_audioTrackPrefs;
	CCompactSettingPrefs m_subPositionPrefs{IDD_PREF_SUB_POSITION};
	CCompactSettingPrefs m_subSyncPrefs{IDD_PREF_SUB_SYNC};
	CCompactSettingPrefs m_osdInfoPrefs{IDD_PREF_OSD_INFO};
	CCompactSettingPrefs m_remotePrefs{IDD_PREF_REMOTE};
	CCompactSettingPrefs m_shaderPrefs{IDD_PREF_SHADERS};
	CPPageBase m_perfPlayback{IDD_PREF_PERF_PLAYBACK};
	CPPageBase m_perfRAM{IDD_PREF_PERF_RAM};
	CPPageBase m_perfGPU{IDD_PREF_PERF_GPU};
	CPPageBase m_perfMemory{IDD_PREF_PERF_MEMORY};
	CPPageSubtitles       m_subtitles;
	CPPageSubRend         m_subMisc;
	CPPageSubStyle        m_substyle;
	CPPageInternalFilters m_internalfilters;
	CPPageInternalFilters m_videoDecodingPrefs{IDD_PREF_VIDEO_DECODING};
	CPPageInternalFilters m_audioDecodingPrefs{IDD_PREF_AUDIO_DECODING};
	CPPageExternalFilters m_externalfilters;
	CPPageFiltersPriority m_filterspriority;
	CPPageMisc            m_misc;

	CTreeCtrl* CreatePageTreeObject();

public:
	CPPageSheet(LPCWSTR pszCaption, CWnd* pParentWnd, UINT idPage = 0);
	virtual ~CPPageSheet();
	static UINT ResolvePageId(UINT idPage);
	afx_msg void OnContextMenu(CWnd *pWnd, CPoint point);

	void LockPage() {m_bLockPage = true;};
	bool modelessOptions = false;
	void RestoreBounds(CWnd* owner);
	void SyncABModes() { m_abPrefs.SyncModes(); }
	void SyncRepeatMode();
	void SyncPinnedControls();
	bool HasPreviews();
	void FinishPreviews(bool commit);
	void SyncPlaylistDock();
	void SyncOSDInfo() { m_osdInfoPrefs.SyncOSDInfo(); }
	void SyncAudioShift() { m_audioTrackPrefs.SyncAudioShift(); }
	void SyncLiveVolume() { m_volumePrefs.SyncLiveVolume(); }
	void SyncLiveFraming() { m_videoSizingPrefs.SyncLiveFraming(); }
	void SyncShaderPrefs() { m_shaderPrefs.RevertPending(); }
	void SyncSubtitleDelay() { m_subSyncPrefs.SyncSubtitleDelay(); }
	int PendingSubtitleRenderer();
	void RefreshSubtitleDependencies();
	BOOL PreTranslateMessage(MSG* msg) override;
private:
	CSize minimumWindow{0,0};
	UINT optionsDpi=96;
	bool resizing=false;
	bool dpiTransitionInProgress=false;
	bool layoutPosted=false;
	bool layoutPending=false;
	bool restoringBounds=false;
	bool destroyingOptions=false;
	void QueueOptionsLayout();
	void LayoutOptions();
	CButton m_modelessOK, m_modelessCancel, m_modelessApply;
	CEdit m_preferencesSearch;
	CButton m_revertPage;
	CButton m_sectionSwitch;
	bool m_sectionDirty[4] = {};
	std::set<CPropertyPage*> m_dirtyPages;
	bool m_refreshingPage = true;
	void RefreshModifiedPages();
	int SectionIndex(const CPropertyPage* page) const;
	void UpdateSectionSwitch();
	bool m_footerRefreshPending = false;
	void QueueFooterRefresh();
	int NavigationPageIndex(int nPage) override;
	void UpdateRevertPage();
	void UpdateModifiedPage(HWND page, bool modified);
	void ClearModifiedPages();
	void FindPreferencesPage();
	void HighlightPreference(CPropertyPage* page, const CString& query);
	void ClearPreferenceHighlight();
	CWnd m_searchOutline;
protected:
	LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam) override;
public:
protected:
	DECLARE_MESSAGE_MAP()
public:
	virtual BOOL OnInitDialog();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
};
