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
#include <IntShCut.h>
#include <random>
#include <atomic>
#include <set>
#include <map>
#include <climits>
#include "MainFrm.h"
#include "Misc.h"
#include "DSUtil/SysVersion.h"
#include "DSUtil/Filehandle.h"
#include "DSUtil/std_helper.h"
#include "DSUtil/UrlParser.h"
#include "SaveTextFileDialog.h"
#include "PlayerPlaylistBar.h"
#include "PlaylistThumbnails.h"
#include "controls/DarkTheme.h"
#include <dwmapi.h>
#include "FileDialogs.h"
#include "Content.h"
#include "PlaylistNameDlg.h"
#include "./Controls/MenuEx.h"
#include "TorrentInfo.h"
#include "PlayerYouTube.h"
#include "PlaylistWindow.h"

#define ID_PLSMENU_ADD_PLAYLIST    2001
#define ID_PLSMENU_ADD_EXPLORER    2002
#define ID_PLSMENU_RENAME_PLAYLIST 2003
#define ID_PLSMENU_DELETE_PLAYLIST 2004

#define ID_PLSMENU_POSITION_LEFT   2005
#define ID_PLSMENU_POSITION_TOP    2006
#define ID_PLSMENU_POSITION_RIGHT  2007
#define ID_PLSMENU_POSITION_BOTTOM 2008
#define ID_PLSMENU_POSITION_FLOAT  2009

static WCHAR LastChar(const CStringW& str)
{
	int len = str.GetLength();
	return len > 0 ? str.GetAt(len - 1) : 0;
}

static CStringW MakePath(CStringW path)
{
	if (ConvertFileUriToPath(path)) {
		return path;
	}

	if (::PathIsURLW(path) || YT_DLP::CheckVideoURL(path)) { // skip URLs
		return path;
	}

	path.Replace('/', '\\');

	CStringW c = GetFullCannonFilePath(path);

	return c;
}

static void GetLabelFromURL(CStringW url, CStringW& outputLabel)
{
	int k = url.Find('#');
	if (k >= 0) {
		url.Truncate(k); // remove #fragment
	}
	k = url.Find('/', url.Find(L"://") + 3);
	if (k < 0 || k + 1 == url.GetLength() || url[k + 1] == '?') {
		outputLabel = url;
	} else {
		k = url.Find('?');
		if (k >= 0) {
			url.Truncate(k); // remove ?query
		}
		url.TrimRight('/');
		k = url.ReverseFind('/');
		if (k >= 0) {
			url.Delete(0, k + 1);
		}
		if (url.GetLength()) {
			Unescape(url);
			outputLabel = url;
		}
	}
}

struct CUETrack {
	REFERENCE_TIME m_rt = _I64_MIN;
	UINT m_trackNum = 0;
	CString m_fn;
	CString m_Title;
	CString m_Performer;

	CUETrack(const CString& fn, const REFERENCE_TIME rt, const UINT trackNum, const CString& Title, const CString& Performer) {
		m_rt        = rt;
		m_trackNum  = trackNum;
		m_fn        = fn;
		m_Title     = Title;
		m_Performer = Performer;
	}
};

static bool ParseCUESheetFile(CString fn, std::list<CUETrack> &CUETrackList, CString& Title, CString& Performer)
{
	CTextFile f(CP_UTF8, CP_ACP);
	if (!f.Open(fn) || f.GetLength() > 32 * 1024) {
		return false;
	}

	Title.Empty();
	Performer.Empty();

	CString cueLine;

	std::vector<CString> sFilesArray;
	std::vector<CString> sTrackArray;
	while (f.ReadString(cueLine)) {
		CString cmd = GetCUECommand(cueLine);
		if (cmd == L"TRACK") {
			sTrackArray.emplace_back(cueLine);
		} else if (cmd == L"FILE") {
			int a = cueLine.Find('\"');
			int b = cueLine.Find('\"', a + 1);
			int len = b - 1 - a;
			if (len > 0) {
				CStringW fn = cueLine.Mid(a + 1, len);
				fn.Trim();
				sFilesArray.emplace_back(fn);
			}
		}
	};

	if (sTrackArray.empty() || sFilesArray.empty()) {
		return false;
	}

	BOOL bMultiple = (sTrackArray.size() == sFilesArray.size());

	CString sTitle, sPerformer, sFileName, sFileName2;
	REFERENCE_TIME rt = _I64_MIN;
	BOOL fAudioTrack = FALSE;
	UINT trackNum = 0;

	UINT idx = 0;
	f.Seek(0, CFile::SeekPosition::begin);
	while (f.ReadString(cueLine)) {
		const CString cmd = GetCUECommand(cueLine);

		if (cmd == L"TRACK") {
			if (rt != _I64_MIN) {
				const CString& fName = bMultiple ? sFilesArray[idx++] : sFilesArray.size() == 1 ? sFilesArray[0] : sFileName;
				CUETrackList.emplace_back(fName, rt, trackNum, sTitle, sPerformer);
			}
			rt = _I64_MIN;
			sFileName = sFileName2;
			if (!Performer.IsEmpty()) {
				sPerformer = Performer;
			}

			WCHAR type[256] = {};
			trackNum = 0;
			fAudioTrack = FALSE;
			if (2 == swscanf_s(cueLine, L"%u %s", &trackNum, type, (unsigned)std::size(type))) {
				fAudioTrack = (wcscmp(type, L"AUDIO") == 0);
			}
		} else if (cmd == L"TITLE") {
			cueLine.Trim(L" \"");
			sTitle = cueLine;

			if (sFileName2.IsEmpty()) {
				Title = sTitle;
			}
		} else if (cmd == L"PERFORMER") {
			cueLine.Trim(L" \"");
			sPerformer = cueLine;

			if (sFileName2.IsEmpty() && Performer.IsEmpty()) {
				Performer = sPerformer;
			}
		} else if (cmd == L"FILE") {
			int a = cueLine.Find('\"');
			int b = cueLine.Find('\"', a + 1);
			int len = b - 1 - a;
			if (len > 0) {
				CStringW fn = cueLine.Mid(a + 1, len);
				fn.Trim();
				sFileName2 = fn;
				if (sFileName.IsEmpty()) {
					sFileName = fn;
				}
			}
		} else if (cmd == L"INDEX") {
			unsigned mm, ss, ff;
			if (3 == swscanf_s(cueLine, L"01 %u:%u:%u", &mm, &ss, &ff) && fAudioTrack) {
				// "INDEX 01" is required and denotes the start of the track
				rt = UNITS * (mm * 60LL + ss) + UNITS * ff / 75;
			}
		}
	}

	if (rt != _I64_MIN) {
		const CString& fName = bMultiple ? sFilesArray[idx] : sFilesArray.size() == 1 ? sFilesArray[0] : sFileName2;
		CUETrackList.emplace_back(fName, rt, trackNum, sTitle, sPerformer);
	}

	return CUETrackList.size() > 0;
}

//
// CPlaylistItem
//

CPlaylistItem::CPlaylistItem()
{
	m_id = m_globalid++;
}

CPlaylistItem& CPlaylistItem::operator = (const CPlaylistItem& pli)
{
	if (this != &pli) {
		m_id         = pli.m_id;
		manualRank=pli.manualRank; fileBytes=pli.fileBytes; pixels=pli.pixels;
		previewAspect=pli.previewAspect;
		dimensions=pli.dimensions; metadataReady=pli.metadataReady;
		m_label      = pli.m_label;
		m_autolabel  = pli.m_autolabel;
		m_fi         = pli.m_fi;
		m_auds       = pli.m_auds;
		m_subs       = pli.m_subs;
		m_type       = pli.m_type;
		m_bInvalid   = pli.m_bInvalid;
		m_bDirectory = pli.m_bDirectory;
		m_duration   = pli.m_duration;
		m_vinput     = pli.m_vinput;
		m_vchannel   = pli.m_vchannel;
		m_ainput     = pli.m_ainput;
		m_country    = pli.m_country;
	}
	return(*this);
}

bool CPlaylistItem::FindFile(LPCWSTR path)
{
	if (m_fi.GetPath().CompareNoCase(path) == 0) {
		return true;
	}

	for (const auto& fi : m_auds) {
		if (fi.GetPath().CompareNoCase(path) == 0) {
			return true;
		}
	}

	return false;
}

bool CPlaylistItem::FindFolder(LPCWSTR path) const
{
	CString str = m_fi.GetPath();
	str.TrimRight(L'>');
	str.TrimRight(L'<');
	if (str.CompareNoCase(path) == 0) {
		return true;
	}

	for (const auto& fi : m_auds) {
		str = fi.GetPath();
		str.TrimRight(L'>');
		str.TrimRight(L'<');
		if (str.CompareNoCase(path) == 0) {
			return true;
		}
	}

	return false;
}

CString CPlaylistItem::GetLabel(int i) const
{
	if (i == 0) {
		if (m_label.GetLength()) {
			return m_label;
		}
		if (m_fi.Valid()) {
			if (::PathIsURLW(m_fi)) {
				CStringW label = m_fi.GetPath();
				GetLabelFromURL(m_fi, label);
				return label;
			} else {
				return GetFileName(m_fi);
			}
		}
	} else if (i == 1) {
		if (m_bInvalid) {
			return ResStr(IDS_PLAYLIST_INVALID);
		}

		if (m_type == file) {
			const REFERENCE_TIME rt = m_duration;
			if (rt > 0) {
				return ReftimeToString2(rt);
			}
		} else if (m_type == device) {
			// TODO
		}
	}

	return {};
}

template<class T>
static bool FindFileInList(std::list<T>& sl, const CString& fn)
{
	for (const auto& item : sl) {
		if (CString(item).CompareNoCase(fn) == 0) {
			return true;
		}
	}

	return false;
}

static void StringToExistDirPaths(const CStringW& curentdir, const CStringW& str, std::vector<CStringW>& existDirs)
{
	int pos = 0;
	do {
		CStringW s = str.Tokenize(L";", pos);
		if (s.IsEmpty()) {
			continue;
		}
		AddExistDirPaths(curentdir, s, existDirs);
	} while (pos > 0);
}

void CPlaylistItem::AutoLoadFiles()
{
	if (!m_fi.Valid()) {
		return;
	}

	auto& fpath = m_fi.GetPath();
	if (fpath.Find(L"://") >= 0) { // skip URLs
		return;
	}

	auto curdir = GetFolderPath(fpath);
	auto name   = GetRemoveFileExt(GetFileName(fpath));
	auto ext    = GetFileExt(fpath);

	CStringW BDLabel, empty;
	AfxGetMainFrame()->MakeBDLabel(fpath, empty, &BDLabel);
	if (BDLabel.GetLength()) {
		FixFilename(BDLabel);
	}

	CAppSettings& s = AfxGetAppSettings();

	if (s.fAutoloadAudio) {
		std::vector<CStringW> paths;
		StringToExistDirPaths(curdir, s.strAudioPaths, paths);

		for (const auto& apa : s.slAudioPathsAddons) {
			paths.emplace_back(apa);
		}

		CMediaFormats& mf = s.m_Formats;
		if (!mf.FindAudioExt(ext)) {
			for (const auto& path : paths) {
				std::vector<CStringW> searchPattern;
				searchPattern.emplace_back(path + name + L".*"); // more general filename mask, clarification will follow
				if (BDLabel.GetLength()) {
					searchPattern.emplace_back(path + BDLabel + L".*");
				}

				WIN32_FIND_DATAW fd = {};
				HANDLE hFind;

				for (const auto& pattern : searchPattern) {
					hFind = FindFirstFileW(pattern, &fd);

					if (hFind != INVALID_HANDLE_VALUE) {
						do {
							if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
								continue;
							}
							CStringW fn(fd.cFileName);
							if (fn[name.GetLength()] != L'.') {
								continue;
							}
							const CStringW ext2 = GetFileExt(fn);
							if (ext.CompareNoCase(ext2) == 0 || !mf.FindAudioExt(ext2)) {
								continue;
							}
							fn = path + fn;
							if (!FindFileInList(m_auds, fn)) {
								m_auds.emplace_back(fn);
							}
						} while (FindNextFileW(hFind, &fd));

						FindClose(hFind);
					}
				}
			}
		}
	}

	if (s.IsISRAutoLoadEnabled()) {
		std::vector<CStringW> paths;
		StringToExistDirPaths(curdir, s.strSubtitlePaths, paths);

		for (const auto& spa : s.slSubtitlePathsAddons) {
			paths.emplace_back(spa);
		}

		std::vector<CStringW> ret;
		Subtitle::GetSubFileNames(fpath, paths, ret);

		for (const auto& sub_fn : ret) {
			if (!FindFileInList(m_subs, sub_fn)) {
				m_subs.emplace_back(sub_fn);
			}
		}

		if (BDLabel.GetLength()) {
			ret.clear();
			Subtitle::GetSubFileNames(BDLabel, paths, ret);

			for (const auto& sub_fn : ret) {
				if (!FindFileInList(m_subs, sub_fn)) {
					m_subs.emplace_back(sub_fn);
				}
			}
		}
	}

	// cue-sheet file auto-load
	const CString cuefn = GetRenameFileExt(fpath, L".cue");
	if (::PathFileExistsW(cuefn)) {
		CStringW filter;
		std::vector<CStringW> mask;
		s.m_Formats.GetAudioFilter(filter, mask);
		std::list<CStringW> sl;
		Explode(mask[0], sl, L';');

		bool bExists = false;
		for (auto _mask : sl) {
			_mask.Delete(0, 2);
			_mask.MakeLower();
			if (_mask == ext) {
				bExists = true;
				break;
			}
		}

		if (bExists) {
			CFileItem* fi = &m_fi;
			if (!fi->GetChapterCount()) {

				CStringW Title, Performer;
				std::list<CUETrack> CUETrackList;
				if (ParseCUESheetFile(cuefn, CUETrackList, Title, Performer)) {
					std::list<CStringW> fileNames;

					for (const auto& cueTrack : CUETrackList) {
						if (std::find(fileNames.cbegin(), fileNames.cend(), cueTrack.m_fn) == fileNames.cend()) {
							fileNames.emplace_back(cueTrack.m_fn);
						}
					}

					if (fileNames.size() == 1) {
						// support opening cue-sheet file with only a single file inside, even if its name differs from the current
						MakeCUETitle(m_label, Title, Performer);

						for (const auto& cueTrack : CUETrackList) {
							CStringW cueTrackTitle;
							MakeCUETitle(cueTrackTitle, cueTrack.m_Title, cueTrack.m_Performer, cueTrack.m_trackNum);
							fi->AddChapter(cueTrackTitle, cueTrack.m_rt);
						}
						fi->SetTitle(m_label);

						ChaptersList chaplist;
						fi->GetChapters(chaplist);
						bool bTrustedChap = false;
						for (size_t i = 0; i < chaplist.size(); i++) {
							if (chaplist[i].rt > 0) {
								bTrustedChap = true;
								break;
							}
						}
						if (!bTrustedChap) {
							fi->ClearChapter();
						}
					}
				}
			}
		}
	}
}

//
// CPlaylist
//

POSITION CPlaylist::Append(CPlaylistItem& item, const bool bParseDuration)
{
	if (bParseDuration && !item.m_duration && item.m_fi.Valid()) {
		const auto& fn = item.m_fi.GetPath();
		if (!::PathIsURLW(item.m_fi) && ::PathFileExistsW(item.m_fi)) {
			MediaInfoLib::MediaInfo MI;
			MI.Option(L"ParseSpeed", L"0");
			if (MI.Open(fn.GetString())) {
				using namespace MediaInfoLib;

				String duration = MI.Get(Stream_General, 0, L"Duration", Info_Text, Info_Name);
				if (!duration.empty() && StrToInt64(duration.c_str(), item.m_duration)) {
					item.m_duration *= 10000LL;
				}
			}
		}
	}

	return AddTail(item);
}

bool CPlaylist::RemoveAll()
{
	shuffleBag.clear();
	__super::RemoveAll();
	bool bWasPlaying = (m_pos != nullptr);
	m_pos = nullptr;
	return bWasPlaying;
}

bool CPlaylist::RemoveAt(POSITION pos)
{
	if (pos) {
		shuffleBag.clear();
		__super::RemoveAt(pos);
		if (m_pos == pos) {
			m_pos = nullptr;
			return true;
		}
	}

	return false;
}

struct plsort_str_t {
	CString str;
	POSITION pos;
};

void CPlaylist::SortByName()
{
	std::vector<plsort_str_t> a;
	a.reserve(GetCount());

	POSITION pos = GetHeadPosition();
	while (pos) {
		const plsort_str_t item = { GetAt(pos).GetLabel(), pos };
		a.emplace_back(item);

		GetNext(pos);
	}

	std::sort(a.begin(), a.end(), [](const plsort_str_t& a, const plsort_str_t& b) {
		return (StrCmpLogicalW(a.str, b.str) < 0);
	});

	for (size_t i = 0; i < a.size(); i++) {
		AddTail(GetAt(a[i].pos));
		shuffleBag.clear();
		__super::RemoveAt(a[i].pos);
		if (m_pos == a[i].pos) {
			m_pos = GetTailPosition();
		}
	}
}

void CPlaylist::SortByPath()
{
	std::vector<plsort_str_t> a;
	a.reserve(GetCount());

	POSITION pos = GetHeadPosition();
	while (pos) {
		const plsort_str_t item = { GetAt(pos).m_fi, pos };
		a.emplace_back(item);

		GetNext(pos);
	}

	std::sort(a.begin(), a.end(), [](const plsort_str_t& a, const plsort_str_t& b) {
		return (StrCmpLogicalW(a.str, b.str) < 0);
	});

	for (size_t i = 0; i < a.size(); i++) {
		AddTail(GetAt(a[i].pos));
		shuffleBag.clear();
		__super::RemoveAt(a[i].pos);
		if (m_pos == a[i].pos) {
			m_pos = GetTailPosition();
		}
	}
}

struct plsort_t {
	UINT n;
	POSITION pos;
};

void CPlaylist::SortById()
{
	std::vector<plsort_t> a;
	a.reserve(GetCount());

	POSITION pos = GetHeadPosition();
	for (int i = 0; pos; i++, GetNext(pos)) {
		plsort_t item = { GetAt(pos).m_id, pos };
		a.emplace_back(item);
	}

	std::sort(a.begin(), a.end(), [](const plsort_t& a, const plsort_t& b) {
		return a.n < b.n;
	});

	for (size_t i = 0; i < a.size(); i++) {
		AddTail(GetAt(a[i].pos));
		shuffleBag.clear();
		__super::RemoveAt(a[i].pos);
		if (m_pos == a[i].pos) {
			m_pos = GetTailPosition();
		}
	}
}

void CPlaylist::Randomize()
{
	std::vector<plsort_t> a;
	a.reserve(GetCount());

	srand((unsigned int)time(nullptr));
	POSITION pos = GetHeadPosition();
	for (int i = 0; pos; i++, GetNext(pos)) {
		plsort_t item = { rand(), pos };
		a.emplace_back(item);
	}

	std::sort(a.begin(), a.end(), [](const plsort_t& a, const plsort_t& b) {
		return a.n < b.n;
	});

	for (size_t i = 0; i < a.size(); i++) {
		AddTail(GetAt(a[i].pos));
		shuffleBag.clear();
		__super::RemoveAt(a[i].pos);
		if (m_pos == a[i].pos) {
			m_pos = GetTailPosition();
		}
	}
}

void CPlaylist::ReverseSort()
{
	std::vector<plsort_str_t> a;
	a.reserve(GetCount());

	POSITION pos = GetHeadPosition();
	while (pos) {
		const plsort_str_t item = { GetAt(pos).m_fi, pos };
		a.emplace_back(item);

		GetNext(pos);
	}

	for (const auto& item : a) {
		AddHead(GetAt(item.pos));
		shuffleBag.clear();
		__super::RemoveAt(item.pos);
		if (m_pos == item.pos) {
			m_pos = GetHeadPosition();
		}
	}
}

POSITION CPlaylist::GetPos() const
{
	return m_pos;
}

void CPlaylist::SetPos(POSITION pos)
{
	m_pos = pos;
}

void CPlaylist::CalcCountFiles()
{
	m_nFilesCount = 0;
	POSITION pos = GetHeadPosition();
	while (pos) {
		const auto& playlist = GetNext(pos);
		if (!playlist.m_bDirectory) {
			m_nFilesCount++;
		}
	}
}

INT_PTR CPlaylist::GetCountInternal()
{
	return m_nFilesCount != -1 ? m_nFilesCount : GetCount();
}

POSITION CPlaylist::Shuffle()
{
	const auto CountInternal = GetCountInternal();
	ASSERT(CountInternal > 2);

	if (shuffleCount != GetCount() || shuffleBag.empty()) {
		shuffleBag.clear();
		shuffleCount = GetCount();
		for (POSITION pos = GetHeadPosition(); pos; GetNext(pos)) {
			if (pos != m_pos && !GetAt(pos).m_bDirectory) shuffleBag.push_back(pos);
		}
		std::shuffle(shuffleBag.begin(), shuffleBag.end(), std::default_random_engine((unsigned)GetTickCount64()));
	}
	if (shuffleBag.empty()) return m_pos ? m_pos : GetHeadPosition();
	const auto next = shuffleBag.back();
	shuffleBag.pop_back();
	return next;
}

CPlaylistItem& CPlaylist::GetNextWrap(POSITION& pos)
{
	if (AfxGetAppSettings().bShufflePlaylistItems && GetCountInternal() > 2) {
		pos = Shuffle();
	} else {
		GetNext(pos);
		if (!pos) {
			pos = GetHeadPosition();
		}
	}

	return(GetAt(pos));
}

CPlaylistItem& CPlaylist::GetPrevWrap(POSITION& pos)
{
	GetPrev(pos);
	if (!pos) {
		pos = GetTailPosition();
	}
	return(GetAt(pos));
}

static unsigned GetNextId()
{
	static unsigned id = 1;
	return id++;
}

//
// CPlayerPlaylistBar
//

IMPLEMENT_DYNAMIC(CPlayerPlaylistBar, CPlayerBar)

CPlayerPlaylistBar::CPlayerPlaylistBar(CMainFrame* pMainFrame)
	: m_pMainFrame(pMainFrame)
	, m_list(0)
{
	CAppSettings& s = AfxGetAppSettings();
	m_bUseDarkTheme = s.bUseDarkTheme;

	SetColor();
	TGetSettings();
}

CPlayerPlaylistBar::~CPlayerPlaylistBar()
{
	TEnsureVisible(m_nCurPlayListIndex); // save selected tab visible
	TSaveSettings();

	for (auto& pl : m_pls) {
		SAFE_DELETE(pl);
	}
}

BOOL CPlayerPlaylistBar::Create(CWnd* pParentWnd, UINT defDockBarID)
{
	if (!__super::Create(ResStr(IDS_PLAYLIST_CAPTION), pParentWnd, ID_VIEW_PLAYLIST, defDockBarID, L"Playlist")) {
		return FALSE;
	}

	m_list.CreateEx(
		0, //less margins//WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_TABSTOP
		| LVS_OWNERDRAWFIXED | LVS_SHAREIMAGELISTS
		| LVS_NOCOLUMNHEADER
		| LVS_EDITLABELS
		| LVS_REPORT | LVS_AUTOARRANGE,
		CRect(0, 0, 100, 100), this, IDC_PLAYLIST);

	m_list.SetExtendedStyle(m_list.GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP);
	ThemePlaylist();

	AfxGetProfile().ReadInt(L"Playlist View",L"Flags",displayFlags,0,127);
	AfxGetProfile().ReadInt(L"Playlist View",L"Layout",galleryLayout,0,2);
	AfxGetProfile().ReadBool(L"Playlist View",L"FilteredTabs",filteredTabs);
	gallery.bar=this;
	gallery.CreateEx(0,AfxRegisterWndClass(CS_DBLCLKS,::LoadCursor(nullptr,IDC_ARROW)),
		L"Playlist thumbnails",WS_CHILD|WS_TABSTOP|WS_CLIPSIBLINGS,CRect(0,0,0,0),this,0x7E41);
	clearSearch.Create(L"Clear search",WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,CRect(0,0,0,0),this,0x7E43);
	DarkTheme::ThemeScrollbars(gallery.GetSafeHwnd(),AfxGetAppSettings().bUseDarkTheme);
	searchAll.Create(L"All",WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,CRect(0,0,0,0),this,0x7E42);
	if(searchHint.Create(this,TTS_ALWAYSTIP)) searchHint.AddTool(&searchAll,L"Search across all playlist tabs");
	bool all=false;
	AfxGetProfile().ReadBool(L"Playlist View",L"SearchAll",all);
	allTabs=all;
	m_FilterEdit.Create(WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_TABSTOP, CRect(10, 10, 100, 10), this, IDC_FINDINPLAYLIST);
	if (AfxGetAppSettings().bUseDarkTheme) {
		m_FilterEdit.SetBkColor(m_crBND);
		m_FilterEdit.SetTextColor(m_crTH);
	} else {
		m_FilterEdit.SetBkColor(::GetSysColor(COLOR_WINDOW));
		m_FilterEdit.SetTextColor(::GetSysColor(COLOR_WINDOWTEXT));
	}
	m_FilterEdit.SetSel(0, 0);
	SHAutoComplete(m_FilterEdit, SHACF_AUTOAPPEND_FORCE_OFF | SHACF_AUTOSUGGEST_FORCE_OFF);

	ScaleFontInternal();

	// The mini-frame treats fixed float as min == max, blocking OS snap.
	m_bFixedFloat = FALSE;
	TCalcLayout();
	ResizeListColumn();
	TCalcREdit();

	return TRUE;
}

void CPlayerPlaylistBar::ReloadTranslatableResources()
{
	SetWindowTextW(ResStr(IDS_PLAYLIST_CAPTION));

	if (!m_tabs.empty()) {
		m_tabs[MainIndex()].name = ResStr(IDS_PLAYLIST_MAIN_NAME);
		TCalcLayout();
		TDrawBar();
	}
}

void CPlayerPlaylistBar::OnDestroy()
{
	if(choices.GetSafeHwnd()) choices.DestroyWindow();
	KillTimer(73); KillTimer(74);
	SaveColumns();
	CancelProbe();
	if (m_thumbnails) m_thumbnails->Close();
	m_thumbnails.reset();
	__super::OnDestroy();
}

int CPlayerPlaylistBar::ThumbnailHeight()
{
	if (m_nCurPlayListIndex >= m_tabs.size() || !GetCurTab().Browser()) return 0;
	return AfxGetAppSettings().playlistView ? ScaleY(MulDiv(ViewWidth(),9,16)) : 0;
}

void CPlayerPlaylistBar::UpdateRowHeight()
{
	const int preview = ThumbnailHeight();
	const auto mask=AfxGetAppSettings().playlistInfo;
	const int lines=!!(mask&5) + !!(mask&8) + !!(mask&114) + !!(mask&128);
	const int height = preview ? std::max(preview,lines*(m_iTFontSize+ScaleY(5))) + ScaleY(8)
	                           : m_iTFontSize + ScaleY(4);
	if (preview && !m_thumbnails) m_thumbnails = std::make_shared<PlaylistThumbnails>(m_list.GetSafeHwnd());
	if (!preview && m_thumbnails) {
		m_thumbnails->Close();
		m_thumbnails.reset();
	}
	if (height != rowHeight) {
		CImageList replacement;
		if (replacement.Create(1, height, ILC_COLOR4, 1, 1)) {
			m_list.SetImageList(&replacement, LVSIL_SMALL);
			m_fakeImageList.DeleteImageList();
			m_fakeImageList.Attach(replacement.Detach());
			rowHeight=height;
		}
	}
	const auto& s=AfxGetAppSettings();
	const bool text=GetCurTab().Browser() && !s.playlistView;
	const int maskNow=text ? (s.playlistColumns | (s.playlistHeader<<9)) : 0;
	if (maskNow!=columnMask || columnDpi!=ScaleX(96)) {
		ConfigureColumns();
		columnMask=maskNow;
		columnDpi=ScaleX(96);
	}
}

void CPlayerPlaylistBar::SetPlaylistView(int view)
{
	auto& current = AfxGetAppSettings().playlistView;
	if (view < 0 || view >= int(_countof(ViewNames)) || view == current) return;
	current = view;
	ZoomText();
	ApplyPlaylistView();
}

int CPlayerPlaylistBar::ViewWidth()
{
	const auto& s=AfxGetAppSettings();
	constexpr int preset[]={0,80,128,176};
	return s.playlistView>=1 && s.playlistView<=3 ? preset[s.playlistView] : s.playlistWidth;
}

void CPlayerPlaylistBar::ZoomText()
{
	auto& s=AfxGetAppSettings();
	if(!s.autoPlaylistText) return;
	const int width=s.playlistView ? ViewWidth() : 48;
	// Anchor the smallest thumbnail at the minimum and 1024 px at the maximum.
	s.iPlsFontPercent=s.zoomMin+MulDiv(width-48,s.zoomMax-s.zoomMin,1024-48);
}

void CPlayerPlaylistBar::AdjustPlaylistSize(UINT id)
{
	auto& s=AfxGetAppSettings();
	if(id<=ID_NX_THUMB_RESET) {
		if(id==ID_NX_THUMB_RESET) {
			s.playlistWidth=128; s.playlistView=4;
		} else if(!s.playlistView && s.zoomToText) {
			if(id==ID_NX_THUMB_DOWN) return;
			s.playlistWidth=48; s.playlistView=4;
		} else {
			const int target=ViewWidth()+(id==ID_NX_THUMB_UP ? s.thumbnailStep : -s.thumbnailStep);
			s.playlistWidth=std::clamp(target,48,1024);
			s.playlistView=(target<48 && s.zoomToText)?0:4;
		}
		if(id!=ID_NX_THUMB_RESET) ZoomText();
	} else {
		s.iPlsFontPercent=id==ID_NX_TEXT_RESET ? 100 :
			std::clamp(s.iPlsFontPercent+(id==ID_NX_TEXT_UP ? s.playlistTextStep : -s.playlistTextStep),50,250);
	}
	ApplyPlaylistView();
}

void CPlayerPlaylistBar::ApplyPlaylistView()
{
	if(layoutBusy || !::IsWindow(m_list.GetSafeHwnd())) return;
	layoutBusy=true;
	const int top=m_list.GetTopIndex();
	m_list.SetRedraw(FALSE);
	if(appliedFont!=AfxGetAppSettings().iPlsFontPercent) ScaleFont();
	else {
		UpdateRowHeight();
		ResizeListColumn();
	}
	if(top>=0 && top<m_list.GetItemCount()) {
		CRect row;
		if(m_list.GetItemRect(top,&row,LVIR_BOUNDS))
			m_list.Scroll(CSize(0,(top-m_list.GetTopIndex())*row.Height()));
	}
	m_list.SetRedraw(TRUE);
	layoutBusy=false;
	SyncGallery();
	ProbeRows();
	m_list.RedrawWindow(nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::ScaleFontInternal()
{
	NONCLIENTMETRICSW ncm = { sizeof(NONCLIENTMETRICSW) };
	VERIFY(SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, 0));

	auto& lf = ncm.lfMessageFont;
	lf.lfHeight = m_pMainFrame->ScaleSystemToMonitorY(lf.lfHeight);
	if(detached) lf.lfHeight=MulDiv(lf.lfHeight,standalone->Dpi(),m_pMainFrame->ScaleY(96));
	tabFontHeight = abs(lf.lfHeight);
	CFont uiFont;
	if (uiFont.CreateFontIndirectW(&lf)) {
		m_FilterEdit.SetFont(&uiFont,FALSE);
		searchAll.SetFont(&uiFont,FALSE);
		if(auto h=m_list.GetHeaderCtrl()) h->SetFont(&uiFont,FALSE);
		tabFont.DeleteObject();
		tabFont.Attach(uiFont.Detach());
	}
	lf.lfHeight = MulDiv(lf.lfHeight, AfxGetAppSettings().iPlsFontPercent, 100);
	m_iTFontSize = abs(lf.lfHeight);

	CFont replacement;
	if (replacement.CreateFontIndirectW(&lf)) {
		m_list.SetFont(&replacement,FALSE);
		if(auto h=m_list.GetHeaderCtrl()) h->SetFont(&tabFont,FALSE);
		m_font.DeleteObject();
		m_font.Attach(replacement.Detach());
		appliedFont=AfxGetAppSettings().iPlsFontPercent;
	}

	UpdateRowHeight();

	m_nSearchBarHeight = ScaleY(20);
}

void CPlayerPlaylistBar::ScaleFont()
{
	ScaleFontInternal();
	TCalcLayout();
	ResizeListColumn();
	TCalcREdit();
}

bool CPlayerPlaylistBar::IsShuffle() const
{
	return AfxGetAppSettings().bShufflePlaylistItems && PlaybackList().GetCountInternal() > 2;
}

void CPlayerPlaylistBar::SelectDefaultPlaylist()
{
	curPlayList.m_nFocused_idx = TGetFocusedElement();
	m_nCurPlayListIndex = MainIndex();

	m_pMainFrame->m_bRememberSelectedTracks = false;
	curPlayList.m_nSelectedAudioTrack = curPlayList.m_nSelectedSubtitleTrack = -1;

	TEnsureVisible(m_nCurPlayListIndex);
	TSelectTab();
}

bool CPlayerPlaylistBar::CheckAudioInCurrent(const CString& fn)
{
	auto pli = GetCur();
	if (pli) {
		return FindFileInList(pli->m_auds, fn);
	}

	return false;
}

void CPlayerPlaylistBar::AddAudioToCurrent(const CString& fn)
{
	auto pli = GetCur();
	if (pli) {
		if (!FindFileInList(pli->m_auds, fn)) {
			pli->m_auds.emplace_back(fn);
		}
	}
}

void CPlayerPlaylistBar::AddSubtitleToCurrent(const CString& fn)
{
	auto pli = GetCur();
	if (pli) {
		if (!FindFileInList(pli->m_subs, fn)) {
			pli->m_subs.emplace_back(fn);
		}
	}
}

BOOL CPlayerPlaylistBar::PreCreateWindow(CREATESTRUCT& cs)
{
	if (!CSizingControlBarG::PreCreateWindow(cs)) {
		return FALSE;
	}

	cs.style |= WS_CLIPCHILDREN;
	cs.dwExStyle |= WS_EX_ACCEPTFILES;

	return TRUE;
}

BOOL CPlayerPlaylistBar::PreTranslateMessage(MSG* pMsg)
{
	if(pMsg->message==WM_KEYDOWN && !m_bEdit && (::GetKeyState(VK_CONTROL)&0x8000)
		&& (pMsg->hwnd==gallery.GetSafeHwnd() || pMsg->hwnd==m_list.GetSafeHwnd()) && GetCurTab().Browser()) {
		switch(pMsg->wParam) {
		case 'A': SelectVisible(); return TRUE;
		case 'C': CopyToClipboard(); return TRUE;
		case 'V': PasteFromClipboard(); return TRUE;
		}
	}
	if(detached && pMsg->message==WM_KEYDOWN && pMsg->wParam==VK_ESCAPE && standalone->Fullscreen()) {
		standalone->Mode(ID_PLWIN_FULLSCREEN);
		return TRUE;
	}
	if(pMsg->message==WM_KEYDOWN && detached && !SearchTarget(pMsg->hwnd) &&
		::TranslateAcceleratorW(m_pMainFrame->GetSafeHwnd(),AfxGetAppSettings().hAccel,pMsg)) return TRUE;

	UINT action=0;
	switch(pMsg->message) {
	case WM_XBUTTONUP: action=GET_XBUTTON_WPARAM(pMsg->wParam)==XBUTTON1?MOUSE_CLICK_X1:MOUSE_CLICK_X2; break;
	case WM_MOUSEWHEEL: action=GET_WHEEL_DELTA_WPARAM(pMsg->wParam)>0?MOUSE_WHEEL_UP:MOUSE_WHEEL_DOWN; break;
	case WM_MOUSEHWHEEL: action=GET_WHEEL_DELTA_WPARAM(pMsg->wParam)>0?MOUSE_WHEEL_RIGHT:MOUSE_WHEEL_LEFT; break;
	case WM_MBUTTONUP: action=MOUSE_CLICK_MIDLE; break;
	}
	if(action) {
		WORD command=AssignedMouseToCmd(action,GET_KEYSTATE_WPARAM(pMsg->wParam));
		if((command>=ID_NX_THUMB_UP && command<=ID_NX_TEXT_RESET) || (command>=ID_PLWIN_DOCK && command<=ID_FOLDER_ROOT)) {
			m_pMainFrame->SendMessageW(WM_COMMAND,command);
			return TRUE;
		}
	}
	if(pMsg->hwnd==gallery.GetSafeHwnd() && pMsg->message==WM_MOUSEMOVE) gallery.TrackSource(pMsg);
	if(searchHint.GetSafeHwnd() && pMsg->hwnd==searchAll.GetSafeHwnd()) searchHint.RelayEvent(pMsg);
	if(pMsg->hwnd==clearSearch.GetSafeHwnd() && pMsg->message==WM_KEYDOWN &&
		(pMsg->wParam==VK_RETURN || pMsg->wParam==VK_SPACE)) {
		ClearSearch();
		return TRUE;
	}
	if(pMsg->hwnd==searchAll.GetSafeHwnd()) return FALSE;
	if(pMsg->hwnd==gallery.GetSafeHwnd() && pMsg->message>=WM_KEYFIRST && pMsg->message<=WM_KEYLAST) return FALSE;
	if (pMsg->message == WM_MOUSEWHEEL) {
		if(gallery.GetSafeHwnd() && gallery.IsWindowVisible()) {
			CRect area; gallery.GetWindowRect(area);
			if(area.PtInRect(CPoint(pMsg->lParam))) {
				gallery.SendMessageW(WM_MOUSEWHEEL,pMsg->wParam,pMsg->lParam);
				return TRUE;
			}
		}
		const POINT point = { GET_X_LPARAM(pMsg->lParam), GET_Y_LPARAM(pMsg->lParam) };
		CRect rect;
		GetWindowRect(&rect);
		if (!rect.PtInRect(point)) {
			m_pMainFrame->GetWindowRect(&rect);
			if (rect.PtInRect(point)) {
				m_pMainFrame->SendMessageW(pMsg->message, pMsg->wParam, pMsg->lParam);
				SetFocus();
				return TRUE;
			}
		}
	}

	if (pMsg->message == WM_MBUTTONDOWN || pMsg->message == WM_MBUTTONUP || pMsg->message == WM_MBUTTONDBLCLK) {
		m_pMainFrame->PostMessageW(pMsg->message, pMsg->wParam, pMsg->lParam);
		return TRUE;
	}

	if (IsWindow(pMsg->hwnd) && IsVisible() && pMsg->message >= WM_KEYFIRST && pMsg->message <= WM_KEYLAST) {
		if (pMsg->hwnd == m_FilterEdit.GetSafeHwnd()) {
			if(m_nCurPlayListIndex<m_tabs.size() && GetCurTab().Browser()) {
				if(pMsg->message==WM_KEYDOWN && pMsg->wParam=='A' && (::GetKeyState(VK_CONTROL)&0x8000)) {
					m_FilterEdit.SetSel(0,-1); return TRUE;
				}
				if(pMsg->message==WM_KEYDOWN && pMsg->wParam==VK_ESCAPE) {
					m_FilterEdit.SetWindowTextW(L""); return TRUE;
				}
				if(pMsg->message==WM_KEYDOWN && pMsg->wParam==VK_RETURN && !query.IsEmpty()) {
					gallery.UpdateWindow(); gallery.Choose(0,true); return TRUE;
				}
				return FALSE;
			}
			IsDialogMessageW(pMsg);

			auto& playlist = GetCurPlayList();
			auto& curTab = GetCurTab();

			if (playlist.GetCount() > 1
					&& (pMsg->message == WM_CHAR
						|| (pMsg->message == WM_KEYDOWN && (pMsg->wParam == VK_RETURN || pMsg->wParam == VK_F3 || pMsg->wParam == VK_DELETE || pMsg->wParam == VK_BACK)))) {
				CString text; m_FilterEdit.GetWindowTextW(text);
				if (!text.IsEmpty()) {
					::CharLowerBuffW(text.GetBuffer(), text.GetLength());

					POSITION pos = playlist.GetHeadPosition();
					if (curTab.type == PL_EXPLORER) {
						playlist.GetNext(pos);
					}
					POSITION cur_pos = nullptr;
					if (pMsg->wParam == VK_RETURN || pMsg->wParam == VK_F3) {
						auto item = TGetFocusedElement();
						if (item == 0 && curTab.type == PL_EXPLORER) {
							item++;
						}
						cur_pos = FindPos(item);
						pos = FindPos(item + 1);
						if (!pos) {
							pos = playlist.GetHeadPosition();
							if (curTab.type == PL_EXPLORER) {
								playlist.GetNext(pos);
							}
						}
					}
					while (pos != cur_pos) {
						auto& pl = playlist.GetAt(pos);
						auto label = pl.GetLabel();
						::CharLowerBuffW(label.GetBuffer(), label.GetLength());
						if (label.Find(text) >= 0) {
							EnsureVisible(pos);
							break;
						}

						playlist.GetNext(pos);
						if (!pos && cur_pos) {
							pos = playlist.GetHeadPosition();
							if (curTab.type == PL_EXPLORER) {
								playlist.GetNext(pos);
							}
						}
					}
				}
			}

			if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_ESCAPE) {
				m_FilterEdit.SetSel(0, -1);
				m_FilterEdit.Clear();
				m_FilterEdit.SetSel(0, 0);

				if(gallery.IsWindowVisible()) gallery.SetFocus(); else m_list.SetFocus();
			}

			return TRUE;
		}

		if (!m_bEdit) {
			if (pMsg->message == WM_SYSKEYDOWN
					&& (HIWORD(pMsg->lParam) & KF_ALTDOWN)) {
				m_pMainFrame->PostMessageW(pMsg->message, pMsg->wParam, pMsg->lParam);
				return TRUE;
			}

			if (pMsg->message == WM_KEYDOWN) {
				auto& curTab = GetCurTab();

				switch (pMsg->wParam) {
				case VK_RETURN:
					if (GetKeyState(VK_CONTROL) < 0) {
						m_pMainFrame->PostMessageW(pMsg->message, pMsg->wParam, pMsg->lParam);
						return TRUE;
					}
					if (m_list.GetSelectedCount() == 1) {
						if (TNavigate()) {
							break;// return FALSE;
						}
						const int item = m_list.GetNextItem(-1, LVNI_SELECTED);
						curPlayList.SetPos(FindPos(item));
						m_pMainFrame->OpenCurPlaylistItem();

						return TRUE;
					}
					break;
				case 'A':
					if (curTab.type == PL_EXPLORER) {
						break;
					}
					if (GetKeyState(VK_CONTROL) < 0) {
						m_list.SetItemState(-1, LVIS_SELECTED, LVIS_SELECTED);
					}
					break;
				case 'I':
					if (curTab.type == PL_EXPLORER) {
						break;
					}
					if (GetKeyState(VK_CONTROL) < 0) {
						for (int nItem = 0; nItem < m_list.GetItemCount(); nItem++) {
							m_list.SetItemState(nItem, ~m_list.GetItemState(nItem, LVIS_SELECTED), LVIS_SELECTED);
						}
					}
					break;
				case 'C':
					if (GetKeyState(VK_CONTROL) < 0) {
						CopyToClipboard();
					}
					break;
				case 'V':
					if (curTab.type == PL_EXPLORER) {
						break;
					}
					if (GetKeyState(VK_CONTROL) < 0) {
						PasteFromClipboard();
					}
					break;
				case VK_BACK:
					if(ReadOnlyTab()) { FolderCommand(ID_FOLDER_UP); return TRUE; }
					if (curTab.type == PL_EXPLORER) {
						auto path = curPlayList.GetHead().m_fi.GetPath();
						if (LastChar(path) == L'<') {
							auto oldPath = path;
							oldPath.TrimRight(L"\\<");

							path.TrimRight(L"\\<");
							RemoveFileSpec(path);
							if (LastChar(path) == L':') {
								path = L".";
							}
							AddSlash(path);

							curPlayList.RemoveAll();
							TParseFolder(path);
							Refresh();

							TSelectFolder(oldPath);
						}
					}
					break;
				case VK_UP:
				case VK_DOWN:
				case VK_HOME:
				case VK_END:
				case VK_PRIOR:
				case VK_NEXT:
					if (GetKeyState(VK_CONTROL) < 0 || m_list.GetItemCount() == 1) {
						m_pMainFrame->PostMessageW(pMsg->message, pMsg->wParam, pMsg->lParam);
						return TRUE;
					}
					break;
				case VK_DELETE:
				case VK_APPS: // "Menu key"
					break;
				case VK_F2:
					if (m_list.GetSelectedCount() == 1) {
						const auto nItem = m_list.GetNextItem(-1, LVNI_SELECTED);
						m_list.EditLabel(nItem);
					}
					break;
				default:
					m_pMainFrame->PostMessageW(pMsg->message, pMsg->wParam, pMsg->lParam);
					return TRUE;
				}
			}
		}

		if (IsDialogMessageW(pMsg)) {
			return TRUE;
		}
	}

	return CSizingControlBarG::PreTranslateMessage(pMsg);
}

COLORREF CPlayerPlaylistBar::ColorThemeRGB(const int iR, const int iG, const int iB) const
{
	return ThemeRGB(iR, iG,iB);
}

int CPlayerPlaylistBar::ScaleX(const int x) const
{
	return detached ? MulDiv(x,standalone->Dpi(),96) : m_pMainFrame->ScaleX(x);
}

int CPlayerPlaylistBar::ScaleY(const int y) const
{
	return detached ? MulDiv(y,standalone->Dpi(),96) : m_pMainFrame->ScaleY(y);
}

void CPlayerPlaylistBar::LoadState(CFrameWnd *pParent)
{
	CString section = L"ToolBars\\" + m_strSettingName;

	bool visible = false;
	AfxGetProfile().ReadBool(section, L"Visible", visible);
	AfxGetProfile().ReadInt(section,L"PreferredDock",m_preferredDock);
	AfxGetProfile().ReadBool(section,L"NeverSnap",m_neverSnap);
	if(m_preferredDock!=AFX_IDW_DOCKBAR_LEFT && m_preferredDock!=AFX_IDW_DOCKBAR_TOP && m_preferredDock!=AFX_IDW_DOCKBAR_BOTTOM) m_preferredDock=AFX_IDW_DOCKBAR_RIGHT;
	int side=m_preferredDock;
	AfxGetProfile().ReadInt(section,L"DockState",side);
	AfxGetProfile().ReadInt(section,L"DockPosX",reinterpret_cast<int&>(m_lastFloatingPoint.x));
	AfxGetProfile().ReadInt(section,L"DockPosY",reinterpret_cast<int&>(m_lastFloatingPoint.y));
	if (visible) {
		ShowWindow(SW_SHOW);
		m_bVisible = true;
	}

	__super::LoadState(pParent);
	if(side==AFX_IDW_DOCKBAR_FLOAT) ToggleManualDock();
}

void CPlayerPlaylistBar::SaveState()
{
	__super::SaveState();
	if(standalone) standalone->Save();

	const CString section = L"ToolBars\\" + m_strSettingName;
	AfxGetProfile().WriteInt(section,L"PreferredDock",m_preferredDock);
	AfxGetProfile().WriteBool(section,L"NeverSnap",m_neverSnap);
	if(!detached && m_lastFloatingPoint!=CPoint(-1,-1)) { AfxGetProfile().WriteInt(section,L"DockPosX",m_lastFloatingPoint.x); AfxGetProfile().WriteInt(section,L"DockPosY",m_lastFloatingPoint.y); }
	AfxGetProfile().WriteBool(section, L"Visible", IsWindowVisible() || m_bVisible || (AfxGetAppSettings().bHidePlaylistFullScreen && m_bHiddenDueToFullscreen));
}

bool CPlayerPlaylistBar::IsHiddenDueToFullscreen() const
{
	return m_bHiddenDueToFullscreen;
}

void CPlayerPlaylistBar::SetHiddenDueToFullscreen(bool bHiddenDueToFullscreen)
{
	m_bHiddenDueToFullscreen = bHiddenDueToFullscreen;
}

void CPlayerPlaylistBar::AddItem(std::list<CString>& fns, CSubtitleItemList* subs)
{
	CPlaylistItem pli;

	auto it = fns.cbegin();
	pli.m_fi = *it++;
	while (it != fns.cend()) {
		pli.m_auds.emplace_back(*it++);
	}

	if (subs) {
		for (CString sub : *subs) {
			if (!sub.Trim().IsEmpty()) {
				pli.m_subs.emplace_back(sub);
			}
		}
	}

	const CAppSettings& s = AfxGetAppSettings();

	pli.AutoLoadFiles();
	if (pli.m_auds.empty() && s.bPlaylistDetermineDuration) {
		// Get the title and duration of a YouTube video.
		// If you have network problems, the player may freeze for 10 seconds.
		Youtube::YoutubeFields y_fields;
		if (Youtube::ParseMetadata(pli.m_fi, y_fields)) {
			pli.m_label = y_fields.title;
			pli.m_duration = y_fields.duration;
		}
	}

	if (pli.m_label.IsEmpty()) {
		if (::PathIsURLW(pli.m_fi)) {
			GetLabelFromURL(pli.m_fi, pli.m_label);
		}
		else {
			pli.m_label = GetFileName(pli.m_fi);
		}

		pli.m_autolabel = true;
	}

	curPlayList.Append(pli, s.bPlaylistDetermineDuration);
}

static bool SearchFiles(CString path, std::list<CString>& sl, bool bSingleElement)
{
	if (path.Find(L"://") >= 0
			|| !::PathIsDirectoryW(path)) {
		return false;
	}

	sl.clear();

	CMediaFormats& mf = AfxGetAppSettings().m_Formats;

	path.Trim();
	AddSlash(path);
	const CString mask = path + L"*.*";

	{
		WIN32_FIND_DATAW fd;
		HANDLE h = FindFirstFileW(mask, &fd);
		if (h != INVALID_HANDLE_VALUE) {
			do {
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
					if (bSingleElement
							&& (_wcsicmp(fd.cFileName, L"VIDEO_TS") == 0 || _wcsicmp(fd.cFileName, L"BDMV") == 0)) {
						SearchFiles(path + fd.cFileName, sl, bSingleElement);
					}
					continue;
				}

				const CString ext = GetFileExt(fd.cFileName).MakeLower();
				if (mf.FindExt(ext)) {
					for (auto& mfc : mf) {
						/* playlist files are skipped when playing the contents of an entire directory */
						if (mfc.FindExt(ext) && mfc.GetFileType() != TPlaylist) {
							sl.emplace_back(path + fd.cFileName);
							break;
						}
					}
				}

			} while (FindNextFileW(h, &fd));

			FindClose(h);

			if (sl.size() == 0 && StartsWith(mask, L":\\", 1)) {
				if (CDROM_VideoCD == GetCDROMType(mask[0], sl)) {
					sl.clear();
				}
			}
		}
	}

	sl.sort([](const CString& a, const CString& b) {
		return (StrCmpLogicalW(a, b) < 0);
	});

	return(sl.size() > 1
		   || sl.size() == 1 && sl.front().CompareNoCase(mask)
		   || sl.size() == 0 && mask.FindOneOf(L"?*") >= 0);
}

void CPlayerPlaylistBar::ParsePlayList(CString fn, CSubtitleItemList* subs, bool bCheck/* = true*/)
{
	std::list<CString> sl;
	sl.emplace_back(fn);
	ParsePlayList(sl, subs, bCheck);
}

// Resolve .lnk and .url files.
void CPlayerPlaylistBar::ResolveLinkFiles(std::list<CString> &fns)
{
	for (auto& fn : fns) {
		const CString extension = GetFileExt(fn).MakeLower();

		// Regular shortcut file.
		if (extension == L".lnk") {
			CComPtr<IShellLinkW> pShellLink;
			if (SUCCEEDED(pShellLink.CoCreateInstance(CLSID_ShellLink))) {
				if (CComQIPtr<IPersistFile> pPersistFile = pShellLink.p) {
					WCHAR buffer[MAX_PATH] = {};
					if (SUCCEEDED(pPersistFile->Load(fn, STGM_READ))
							// Possible recontruction of path.
							&& SUCCEEDED(pShellLink->Resolve(nullptr, SLR_ANY_MATCH | SLR_NO_UI))
							// Retrieve path.
							&& SUCCEEDED(pShellLink->GetPath(buffer, std::size(buffer), nullptr, 0))
							// non-empty buffer
							&& wcslen(buffer)) {
						fn = buffer;
					}
				}
			}

		// Internet shortcut file.
		} else if (extension == L".url" || extension == L".website") {
			CComPtr<IUniformResourceLocatorW> pUniformResourceLocator;
			if (SUCCEEDED(pUniformResourceLocator.CoCreateInstance(CLSID_InternetShortcut))) {
				if (CComQIPtr<IPersistFile> pPersistFile = pUniformResourceLocator.p) {
					WCHAR* buffer;
					if (SUCCEEDED(pPersistFile->Load(fn, STGM_READ))
							// Retrieve URL (foreign-allocated).
							&& SUCCEEDED(pUniformResourceLocator->GetURL(&buffer))) {
						if (wcslen(buffer)) {
							fn = buffer;
						}

						// Free foreign-allocated memory.
						IMalloc* pMalloc;
						if (SUCCEEDED(SHGetMalloc(&pMalloc))) {
							pMalloc->Free(buffer);
							pMalloc->Release();
						}
					}
				}
			}
		}
		else {
			ConvertLongPath(fn);
		}
	}
}

void CPlayerPlaylistBar::ParsePlayList(std::list<CString>& fns, CSubtitleItemList* subs, bool bCheck/* = true*/)
{
	if (fns.empty()) {
		return;
	}

	CAppSettings& s = AfxGetAppSettings();

	ResolveLinkFiles(fns);

	if (bCheck && !YT_DLP::CheckVideoURL(fns.front())) {
		std::list<CString> sl;
		if (SearchFiles(fns.front(), sl, m_bSingleElement)) {
			bool bDVD_BD = false;
			for (const auto& fn : sl) {
				if (m_pMainFrame->IsBDStartFile(fn) || m_pMainFrame->IsDVDStartFile(fn)) {
					fns.clear();
					fns.emplace_front(fn);
					bDVD_BD = true;
					break;
				}
			}

			if (!bDVD_BD) {
				if (sl.size() > 1) {
					subs = nullptr;
				}
				for (const auto& fn : sl) {
					ParsePlayList(fn, subs);
				}
				return;
			}
		}

		const CString fn = fns.front();
		Content::Online::Clear(fn);

		std::list<CString> redir;
		const CString ct = Content::GetType(fn, &redir);
		if (!redir.empty()) {
			Content::Online::Disconnect(fn);
			for (const auto& r : redir) {
				ParsePlayList(r, subs, !::PathIsURLW(r));
			}
			return;
		}

		if (m_pMainFrame->IsBDStartFile(fn) || m_pMainFrame->IsBDPlsFile(fn)) {
			AddItem(fns, subs);
			CString empty, label;
			m_pMainFrame->MakeBDLabel(fn, empty, &label);
			curPlayList.GetTail().m_label = label;
			return;
		} else if (m_pMainFrame->IsDVDStartFile(fn)) {
			AddItem(fns, subs);
			CString empty, label;
			m_pMainFrame->MakeDVDLabel(fn, empty, &label);
			curPlayList.GetTail().m_label = label;
			return;
		} else if (ct == Content::kMPCPlaylistType) {
			if (ParseMPCPlayList(fn)) {
				return;
			}
		} else if (ct == Content::kM3UPlaylistType || ct == Content::kM3ULivePlaylistType) {
			if (ParseM3UPlayList(fn)) {
				return;
			}
		} else if (ct == Content::kCUEPlaylistType) {
			if (ParseCUEPlayList(fn)) {
				return;
			}
		} else if (ct == Content::kASXPlaylistType) {
			if (ParseASXPlayList(fn)) {
				return;
			}
		} else if (ct == Content::kDPLPlaylistType) {
			if (ParseDplPlayList(fn)) {
				return;
			}
		}
	}

	AddItem(fns, subs);
}

static CString CombinePath(CStringW base, const CStringW& relative)
{
	if (StartsWith(relative, L":\\", 1) || StartsWith(relative, L"\\") || StartsWith(relative, L"file://")) {
		return relative;
	}

	CUrlParser urlParser(relative.GetString());
	if (urlParser.IsValid()) {
		return relative;
	}

	if (urlParser.Parse(base)) {
		return CUrlParser::CombineUrl(base, relative);
	}

	CombineFilePath(base, relative);
	return base;
}

bool CPlayerPlaylistBar::ParseMPCPlayList(const CString& fn)
{
	Content::Online::Disconnect(fn);

	CString str;
	std::map<int, CPlaylistItem> pli;
	std::vector<int> idx;
	int selected_idx = -1;

	auto& PlayList = GetCurPlayList();
	auto& curTab = GetCurTab();

	CWebTextFile f(CP_UTF8, CP_ACP);
	if (!f.Open(fn) || f.GetLength() > 10 * MEGABYTE || !f.ReadString(str) || str != L"MPCPLAYLIST") {
		if (curTab.type == PL_EXPLORER) {
			TParseFolder(L".\\");
		}
		return false;
	}

	CStringW base = GetFolderPath(fn);

	PlayList.m_nSelectedAudioTrack = PlayList.m_nSelectedSubtitleTrack = -1;

	while (f.ReadString(str)) {
		std::list<CString> sl;
		Explode(str, sl, L',', 3);
		if (sl.size() == 2) {
			auto it = sl.cbegin();
			const auto& key = (*it++);
			int value = -1;
			StrToInt32((*it), value);

			if (key == L"audio") {
				PlayList.m_nSelectedAudioTrack = value;
			} else if (key == L"subtitles") {
				PlayList.m_nSelectedSubtitleTrack = value;
			}

			continue;
		} else if (sl.size() != 3) {
			continue;
		}

		auto it = sl.cbegin();
		if (int i = _wtoi(*it++)) {
			const auto& key = (*it++);
			auto value = (*it);

			if (key == L"type") {
				pli[i].m_type = (CPlaylistItem::type_t)_wtol(value);
				idx.emplace_back(i);
			} else if (key == L"manualrank") {
				pli[i].manualRank=(UINT)std::max(0,_wtoi(value));
			} else if (key == L"label") {
				pli[i].m_label = value;
			} else if (key == L"time") {
				pli[i].m_duration = StringToReftime2(value);
			} else if (key == L"selected") {
				if (value == L"1") {
					selected_idx = i - 1;
				}
			} else if (key == L"filename") {
				value = (curTab.type == PL_BASIC) ? MakePath(CombinePath(base, value)) : value;
				if (!pli[i].m_fi.Valid()) {
					pli[i].m_fi = value;
				} else {
					pli[i].m_auds.emplace_back(value);
				}
			} else if (key == L"subtitle") {
				value = CombinePath(base, value);
				pli[i].m_subs.emplace_back(value);
			/*
			} else if (key == L"video") {
				while (pli[i].m_fns.size() < 2) {
					pli[i].m_fns.emplace_back(L"");
				}
				pli[i].m_fns = value;
			} else if (key == L"audio") {
				while (pli[i].m_fns.size() < 2) {
					pli[i].m_fns.emplace_back(L"");
				}
				pli[i].m_fns.back() = value;
			*/
			} else if (key == L"vinput") {
				pli[i].m_vinput = _wtol(value);
			} else if (key == L"vchannel") {
				pli[i].m_vchannel = _wtol(value);
			} else if (key == L"ainput") {
				pli[i].m_ainput = _wtol(value);
			} else if (key == L"country") {
				pli[i].m_country = _wtol(value);
			}
		}
	}

	const BOOL bIsEmpty = PlayList.IsEmpty();

	std::sort(idx.begin(), idx.end());

	const bool bParseDuration = AfxGetAppSettings().bPlaylistDetermineDuration && curTab.type == PL_BASIC;
	for (size_t i = 0; i < idx.size(); i++) {
		// A new tab restores the saved numbering. Appends continue the destination sequence.
		if(!bIsEmpty) pli[idx[i]].manualRank=0;
		PlayList.Append(pli[idx[i]], bParseDuration);
	}

	if (curTab.type == PL_EXPLORER) {
		CString selected_path;
		if (bIsEmpty && selected_idx >= 0 && selected_idx < PlayList.GetCount()) {
			POSITION pos = PlayList.FindIndex(selected_idx);
			if (pos) {
				selected_path = PlayList.GetAt(pos).m_fi.GetPath();
			}
		}
		selected_idx = 0;

		if (PlayList.IsEmpty()) {
			TParseFolder(L".\\");
		}
		else {
			auto path = PlayList.GetHead().m_fi.GetPath();
			if (LastChar(path) == L'<') {
				path.TrimRight(L'<');
				PlayList.RemoveAll();
				if (::PathFileExistsW(path)) {
					TParseFolder(path);
				}
				else {
					TParseFolder(L".\\");
				}
			}
			else {
				PlayList.RemoveAll();
				TParseFolder(L".\\");
			}
		}

		if (!selected_path.IsEmpty()) {
			int idx = 0;
			POSITION pos = PlayList.GetHeadPosition();
			while (pos) {
				CPlaylistItem& pli = PlayList.GetAt(pos);
				if (pli.FindFile(selected_path)) {
					selected_idx = idx;
					break;
				}
				PlayList.GetNext(pos);
				idx++;
			}
		}
	}

	if (bIsEmpty && selected_idx >= 0 && selected_idx < PlayList.GetCount()) {
		PlayList.m_nSelected_idx = selected_idx - 1;
		PlayList.m_nFocused_idx = PlayList.m_nSelected_idx + 1;
	}

	return pli.size() > 0;
}

bool CPlayerPlaylistBar::SaveMPCPlayList(const CString& fn, const UINT e, const bool bRemovePath)
{
	CTextFile f;
	if (!f.Save(fn, e)) {
		return false;
	}

	f.WriteString(L"MPCPLAYLIST\n");

	CString fmt;
	fmt.Format(L"audio,%d\n", curPlayList.m_nSelectedAudioTrack);
	f.WriteString(fmt);
	fmt.Format(L"subtitles,%d\n", curPlayList.m_nSelectedSubtitleTrack);
	f.WriteString(fmt);

	POSITION cur_pos = curPlayList.GetPos();

	POSITION pos = curPlayList.GetHeadPosition();
	for (int i = 1; pos; i++) {
		bool selected = (cur_pos == pos) && (curPlayList.GetCount() > 1);
		CPlaylistItem& pli = curPlayList.GetNext(pos);

		CString idx;
		idx.Format(L"%d", i);

		CString str;
		str.Format(L"%d,type,%d", i, pli.m_type);
		f.WriteString(str + L"\n");

		if (pli.manualRank) {
			CString rank; rank.Format(L"%d,manualrank,%u\n",i,pli.manualRank); f.WriteString(rank);
		}
		if (pli.m_label.GetLength() && !pli.m_autolabel) {
			f.WriteString(idx + L",label," + pli.m_label + L"\n");
		}

		if (pli.m_duration > 0) {
			f.WriteString(idx + L",time," + pli.GetLabel(1) + L"\n");
		}

		if (selected) {
			f.WriteString(idx + L",selected,1\n");
		}

		if (pli.m_type == CPlaylistItem::file) {
			CString fn = pli.m_fi.GetPath();
			if (bRemovePath) {
				fn = GetFileName(fn);
			}
			f.WriteString(idx + L",filename," + fn + L"\n");

			for (const auto& ai : pli.m_auds) {
				fn = ai.GetPath();
				if (bRemovePath) {
					fn = GetFileName(fn);
				}
				f.WriteString(idx + L",filename," + fn + L"\n");
			}

			for (const auto& si : pli.m_subs) {
				fn = si.GetPath();
				if (bRemovePath) {
					fn = GetFileName(fn);
				}
				f.WriteString(idx + L",subtitle," + fn + L"\n");
			}
		} else if (pli.m_type == CPlaylistItem::device && pli.m_fi.Valid()) {
			f.WriteString(idx + L",video," + pli.m_fi.GetPath() + L"\n");
			if (pli.m_auds.size()) {
				f.WriteString(idx + L",audio," + pli.m_auds.front().GetPath() + L"\n");
			}
			str.Format(L"%d,vinput,%d", i, pli.m_vinput);
			f.WriteString(str + L"\n");
			str.Format(L"%d,vchannel,%d", i, pli.m_vchannel);
			f.WriteString(str + L"\n");
			str.Format(L"%d,ainput,%d", i, pli.m_ainput);
			f.WriteString(str + L"\n");
			str.Format(L"%d,country,%d", i, pli.m_country);
			f.WriteString(str + L"\n");
		}
	}

	return true;
}

bool CPlayerPlaylistBar::ParseM3UPlayList(CString fn)
{
	Content::Online::Disconnect(fn);

	CWebTextFile f(CP_UTF8, CP_ACP, false, 3 * MEGABYTE);
	if (!f.Open(fn)) {
		return false;
	}

	CStringW base;
	if (f.GetRedirectURL().GetLength()) {
		base = f.GetRedirectURL();
	}
	else {
		base = fn;
	}

	if (fn.Find(L"://") > 0) {
		base.Truncate(base.ReverseFind('/'));
	} else {
		RemoveFileSpec(base);
	}

	std::map<CString, CAudioItemList> audio_fns;
	CString audioId;

	std::vector<CPlaylistItem> playlist;

	CStringW title;
	CStringW album;
	REFERENCE_TIME duration = 0;

	INT_PTR c = curPlayList.GetCount();
	CStringW str;
	while (f.ReadString(str)) {
		FastTrim(str);

		if (str.IsEmpty() || (StartsWith(str, L"#EXTM3U"))) {
			continue;
		}

		if (str.GetAt(0) == L'#') {
			auto DeleteLeft = [](const auto pos, auto& str) {
				str = str.Mid(pos, str.GetLength() - pos);
				str.TrimLeft();
			};

			if (StartsWith(str, L"#EXTINF:")) {
				DeleteLeft(8, str);

				int pos = str.Find(L',');
				if (pos > 0) {
					const auto tmp = str.Left(pos);
					int dur = 0;
					if (swscanf_s(tmp, L"%dx", &dur) == 1) {
						pos++;
						str = str.Mid(pos, str.GetLength() - pos);

						if (dur > 0) {
							duration = UNITS * dur;
						}
					}
				}
				title = str.TrimLeft();
			}
			else if (StartsWith(str, L"#EXTALB:")) {
				DeleteLeft(8, str);
				album = str;
			}
			else if (StartsWith(str, L"#EXT-X-STREAM-INF:")) {
				DeleteLeft(18, str);
				title = str;

				audioId = RegExpParse(str.GetString(), LR"(AUDIO=\"(\S*?)\")");
			}
			else if (StartsWith(str, L"#EXT-X-MEDIA:") && str.Find(L"TYPE=AUDIO") >= 13) {
				const auto id = RegExpParse(str.GetString(), LR"(GROUP-ID=\"(\S*?)\")");
				if (!id.IsEmpty()) {
					const auto url = RegExpParse(str.GetString(), LR"(URI=\"(.*?)\")");
					if (!url.IsEmpty()) {
						auto& audio_items = audio_fns[id];
						audio_items.emplace_back(MakePath(CombinePath(base, url)));
					}
				}
			}
			else if (StartsWith(str, L"#EXT-X-MEDIA-SEQUENCE:")) {
				return false;
			}
		} else {
			const auto path = MakePath(CombinePath(base, str));
			if (!fn.CompareNoCase(path)) {
				continue;
			}

			if (!::PathIsURLW(path)) {
				const auto ext = GetFileExt(path).MakeLower();
				if (ext == L".m3u" || ext == L".m3u8") {
					if (ParseM3UPlayList(path)) {
						continue;
					}
				} else if (ext == L".mpcpl") {
					if (ParseMPCPlayList(path)) {
						continue;
					}
				} else {
					std::list<CString> redir;
					const auto ct = Content::GetType(path, &redir);
					if (!redir.empty()) {
						for (const auto& r : redir) {
							ParsePlayList(r, nullptr);
						}
						continue;
					}
				}
			}

			CPlaylistItem pli;

			pli.m_fi = path;
			if (!audioId.IsEmpty()) {
				const auto it = audio_fns.find(audioId);
				if (it != audio_fns.cend()) {
					const auto& audio_items = it->second;
					pli.m_auds.insert(pli.m_auds.end(), audio_items.begin(), audio_items.end());
				}
				audioId.Empty();
			}

			if (title.GetLength()) {
				if (album.GetLength()) {
					pli.m_label = album + L" - " + title;
				} else {
					pli.m_label = title;
				}
			} else if (album.GetLength()) {
				pli.m_label = album;
			}

			pli.m_duration = duration;

			playlist.emplace_back(pli);

			title.Empty();
			album.Empty();
			duration = 0;
		}
	}

	bool bNeedParse = false;
	if (playlist.size() == 1) {
		const auto& pli = playlist.front();
		const auto& fn = pli.m_fi;
		const auto ext = GetFileExt(fn).MakeLower();

		if (ext == L".m3u" || ext == L".m3u8") {
			Content::Online::Clear(fn);
			std::list<CString> redir;
			const auto ct = Content::GetType(fn, &redir);
			if (ct == Content::kM3UPlaylistType || ct == Content::kM3ULivePlaylistType) {
				bNeedParse = ParseM3UPlayList(fn);
			}
		}
	}

	if (!bNeedParse) {
		for (auto& pli : playlist) {
			const auto& fn = pli.m_fi;
			if (::PathIsURLW(fn) && m_pMainFrame->OpenYoutubePlaylist(fn, TRUE)) {
				continue;
			}
			curPlayList.Append(pli, AfxGetAppSettings().bPlaylistDetermineDuration);
		}
	}

	return (curPlayList.GetCount() > c);
}

bool CPlayerPlaylistBar::ParseCUEPlayList(CString fn)
{
	CString Title, Performer;
	std::list<CUETrack> CUETrackList;
	if (!ParseCUESheetFile(fn, CUETrackList, Title, Performer)) {
		return false;
	}

	std::list<CString> fileNames;
	for (const auto& cueTrack : CUETrackList) {
		if (std::find(fileNames.cbegin(), fileNames.cend(), cueTrack.m_fn) == fileNames.cend()) {
			fileNames.emplace_back(cueTrack.m_fn);
		}
	}

	CStringW base = GetFolderPath(fn);
	AddSlash(base);

	INT_PTR c = curPlayList.GetCount();

	for (const auto& fName : fileNames){
		CString fullPath = MakePath(base + fName);
		BOOL bExists = TRUE;
		if (!::PathFileExistsW(fullPath)) {
			CString ext = GetFileExt(fullPath);
			bExists = FALSE;

			CString filter;
			std::vector<CString> mask;
			AfxGetAppSettings().m_Formats.GetAudioFilter(filter, mask);
			std::list<CString> sl;
			Explode(mask[0], sl, L';');

			for (CString _mask : sl) {
				_mask.Delete(0, 1);

				CString newPath = fullPath;
				newPath.Replace(ext, _mask);

				if (::PathFileExistsW(newPath)) {
					fullPath = newPath;
					bExists = TRUE;
					break;
				}
			}
		}

		if (bExists) {
			CPlaylistItem pli;
			MakeCUETitle(pli.m_label, Title, Performer);

			CFileItem fi = fullPath;
			BOOL bFirst = TRUE;
			for (const auto& cueTrack : CUETrackList) {
				if (cueTrack.m_fn == fName) {
					CString cueTrackTitle;
					MakeCUETitle(cueTrackTitle, cueTrack.m_Title, cueTrack.m_Performer, cueTrack.m_trackNum);
					fi.AddChapter(cueTrackTitle, cueTrack.m_rt);

					if (bFirst && fileNames.size() > 1) {
						MakeCUETitle(pli.m_label, cueTrack.m_Title, cueTrack.m_Performer);
					}
					bFirst = FALSE;
				}
			}

			fi.SetTitle(pli.m_label);

			ChaptersList chaplist;
			fi.GetChapters(chaplist);
			BOOL bTrustedChap = FALSE;
			for (size_t i = 0; i < chaplist.size(); i++) {
				if (chaplist[i].rt > 0) {
					bTrustedChap = TRUE;
					break;
				}
			}
			if (!bTrustedChap) {
				fi.ClearChapter();
			}

			pli.m_fi = fi;

			curPlayList.Append(pli, AfxGetAppSettings().bPlaylistDetermineDuration);
		}
	}

	return (curPlayList.GetCount() > c);
}

bool CPlayerPlaylistBar::ParseASXPlayList(CString fn)
{
	Content::Online::Disconnect(fn);

	CWebTextFile f(CP_UTF8, CP_ACP, false, 3 * MEGABYTE);
	if (!f.Open(fn)) {
		return false;
	}

	CStringW base;
	if (f.GetRedirectURL().GetLength()) {
		base = f.GetRedirectURL();
	} else {
		base = fn;
	}

	if (fn.Find(L"://") > 0) {
		base.Truncate(base.ReverseFind('/'));
	} else {
		RemoveFileSpec(base);
	}

	INT_PTR c = curPlayList.GetCount();

	CStringW str;
	CStringW allContents;
	while (f.ReadString(str)) {
		FastTrim(str);
		if (str.IsEmpty() || (allContents.IsEmpty() && !StartsWith(str, L"<ASX"))) {
			continue;
		}

		allContents.Append(str);
	}

	if (!allContents.IsEmpty()) {
		auto bPlaylistDetermineDuration = AfxGetAppSettings().bPlaylistDetermineDuration;

		const std::wregex entryRegex(L"<Entry>(.+?)</Entry>", std::regex_constants::icase);
		const std::wregex titleRegex(L"<title>(.+?)</title>", std::regex_constants::icase);
		const std::wregex refRegex(L"<REF HREF[ \\t]*=[ \\t]*\"([^\"\\n]+)\"", std::regex_constants::icase);

		auto getMatch = [](const wchar_t* str, const std::wregex& regex) -> CStringW {
			std::wcmatch match;
			if (std::regex_search(str, match, regex) && match.size() == 2) {
				CStringW entry(match[1].first, match[1].length());
				return entry;
			}

			return {};
		};

		std::wcmatch match;
		auto start = allContents.GetString();
		while (std::regex_search(start, match, entryRegex) && match.size() == 2) {
			start = match[0].second;

			CStringW entry(match[1].first, match[1].length());
			if (!entry.IsEmpty()) {
				auto path = getMatch(entry.GetString(), refRegex);
				if (!path.IsEmpty()) {
					path = MakePath(CombinePath(base, path));
					if (!fn.CompareNoCase(path)) {
						continue;
					}

					auto title = getMatch(entry.GetString(), titleRegex);

					CPlaylistItem pli;
					pli.m_fi = path;
					pli.m_label = title;
					curPlayList.Append(pli, bPlaylistDetermineDuration);
				}
			}
		}
	}

	return (curPlayList.GetCount() > c);
}

bool CPlayerPlaylistBar::ParseDplPlayList(CString fn)
{
	CTextFile f(CP_UTF8, CP_ACP, false);
	if (!f.Open(fn)) {
		return false;
	}

	CStringW str;
	if (!f.ReadString(str) || str != "DAUMPLAYLIST") {
		return false;
	}

	CStringW base = GetFolderPath(fn);
	INT_PTR c = curPlayList.GetCount();

	auto submatch_compare = [](const std::wcsub_match submatch, const wchar_t* str)
		{
			const size_t len = std::char_traits<wchar_t>::length(str);
			if (len == (size_t)submatch.length() && wcsncmp(submatch.first, str, len) == 0) {
				return true;
			}
			return false;
		};

	const std::wregex entrylineRegex(L"(\\d+)\\*([a-z]+)\\*(.+)");
	UINT cur_idx = 0;
	CStringW path;
	CStringW title;

	while (f.ReadString(str)) {
		FastTrim(str);
		if (str.IsEmpty()) {
			continue;
		}

		std::wcmatch match;
		if (std::regex_match(str.GetString(), match, entrylineRegex) && match.size() == 4) {
			UINT idx;
			if (StrToUInt32(match[1].first, idx)) {
				if (idx != cur_idx) {
					if (path.GetLength()) {
						CPlaylistItem pli;
						pli.m_fi = path;
						pli.m_label = title;
						curPlayList.Append(pli, false);
					}
					path.Empty();
					title.Empty();
					cur_idx = idx;
				}
				if (submatch_compare(match[2], L"file")) {
					path.SetString(match[3].first, match[3].length());
				}
				else if (submatch_compare(match[2], L"title")) {
					title.SetString(match[3].first, match[3].length());
				}
			}
		}
	}
	if (path.GetLength()) {
		CPlaylistItem pli;
		pli.m_fi = path;
		pli.m_label = title;
		curPlayList.Append(pli, false);
	}

	return (curPlayList.GetCount() > c);
}

void CPlayerPlaylistBar::Refresh()
{
	SetupList();
	ResizeListColumn();
}

bool CPlayerPlaylistBar::Empty()
{
	if (GetCurTab().type == PL_EXPLORER) {
		return false;
	}

	CancelProbe();
	m_list.DeleteAllItems();
	bool bWasPlaying = curPlayList.RemoveAll();
	gallery.tiles.clear();
	if(gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);
	SavePlaylist();

	return bWasPlaying;
}

void CPlayerPlaylistBar::RemoveMissingFiles()
{
	if (GetCurTab().type == PL_BASIC) {
		auto& PlayList = GetCurPlayList();

		int n = 0;

		POSITION pos = PlayList.GetHeadPosition();
		while (pos) {
			POSITION cur = pos;
			CPlaylistItem& pli = PlayList.GetNext(pos);
			if (pli.m_type == CPlaylistItem::file) {
				LPCWSTR path = pli.m_fi;
				if (!::PathIsURLW(path) && !::PathFileExistsW(path)) {
					displayedTab=0;
					PlayList.RemoveAt(cur);
					n++;
				}
			}
		}

		if (n) {
			SetupList();
			SavePlaylist();
		}
	}
}

void CPlayerPlaylistBar::Remove(const std::vector<int>& items)
{
	if(ReadOnlyTab()) return;
	if (!items.empty()) {
		m_list.SetRedraw(FALSE);

		bool removedPlaying=false;
		for (int i = (int)items.size() - 1; i >= 0; --i) {
			POSITION pos = FindPos(items[i]);

			m_list.DeleteItem(items[i]);
			if (curPlayList.RemoveAt(pos)) {
				removedPlaying=true;
			}
		}

		m_list.SetItemState(-1, 0, LVIS_SELECTED);
		m_list.SetItemState(std::max(std::min(items.front(), m_list.GetItemCount() - 1), 0), LVIS_SELECTED, LVIS_SELECTED);

		ResizeListColumn();
		SavePlaylist();
		UpdateList();

		m_list.SetRedraw();
		if(removedPlaying) CloseMedia();
		SetFocus();
	}
}

bool CPlayerPlaylistBar::IsSavedPlaylist(const CString& path)
{
	const CString ext=GetFileExt(path).MakeLower();
	return ext==L".mpcpl" || ext==L".m3u" || ext==L".m3u8" ||
		ext==L".pls" || ext==L".asx" || ext==L".dpl";
}

void CPlayerPlaylistBar::Open(const CString& fn)
{
	std::list<CString> fns;
	fns.emplace_front(fn);

	m_bSingleElement = true;
	Open(fns, false);
	m_bSingleElement = false;
}

void CPlayerPlaylistBar::Open(std::list<CString>& fns, const bool bMulti, CSubtitleItemList* subs/* = nullptr*/, bool bCheck/* = true*/)
{
	ResolveLinkFiles(fns);
	if(fns.size()==1 && IsSavedPlaylist(fns.front()) && ::PathFileExistsW(fns.front())) {
		const CString path=fns.front();
		NewBasicTab(GetRemoveFileExt(GetFileName(path)),path);
		Append(fns,bMulti,subs,true);
		return;
	}
	SelectDefaultPlaylist();
	Empty();
	Append(fns, bMulti, subs, bCheck);
}

void CPlayerPlaylistBar::Append(const CString& fn)
{
	std::list<CString> fns;
	fns.emplace_front(fn);
	Append(fns, false);
}

static void CorrectPaths(std::list<CString>& fns)
{
	for (auto& fn : fns) {
		if (std::regex_match(fn.GetString(), std::wregex(LR"(magnet:\?xt=urn:btih:[0-9a-fA-F]+(?:&\S+|$))"))) {
			fn.Format(AfxGetAppSettings().strTorrServerAddress, fn.GetString());
		} else if (fn.Right(8) == L".torrent" && ::PathFileExistsW(fn)) {
			CTorrentInfo torrentInfo;
			if (torrentInfo.Read(fn)) {
				const auto magnet = torrentInfo.Magnet();
				if (!magnet.empty()) {
					fn.Format(AfxGetAppSettings().strTorrServerAddress, magnet.c_str());
				}
			}
		}
	}
}

void CPlayerPlaylistBar::Append(std::list<CString>& fns, const bool bMulti, CSubtitleItemList* subs/* = nullptr*/, bool bCheck/* = true*/)
{
	const INT_PTR idx = curPlayList.GetCount();

	CorrectPaths(fns);

	if (GetCurTab().type == PL_EXPLORER) {
		curPlayList.m_nFocused_idx = TGetFocusedElement();
		m_nCurPlayListIndex = MainIndex();

		TEnsureVisible(m_nCurPlayListIndex);
		TSelectTab();
	}

	for (auto& fn : fns) {
		ConvertFileUriToPath(fn);
		/*
		if (!ConvertFileUriToPath(fn)) {
			if (::PathIsURLW(fn)) {
				Unescape(fn);
			}
		}
		*/
	}

	if (bMulti) {
		ASSERT(subs == nullptr || subs->size() == 0);

		for (const auto& fn : fns) {
			ParsePlayList(fn, nullptr, bCheck);
		}
	} else {
		ParsePlayList(fns, subs, bCheck);
	}

	Refresh();
	if(!idx && curPlayList.m_nSelected_idx!=INT_MAX)
		SetSelIdx(curPlayList.m_nSelected_idx+1,true);
	else EnsureVisible(curPlayList.FindIndex(idx));
	if (!idx && AfxGetAppSettings().bShufflePlaylistItems && GetCount() > 2) {
		SetNext(false);
	}
	SavePlaylist();

	UpdateList();

	curPlayList.m_nSelected_idx = INT_MAX;
}

void CPlayerPlaylistBar::Append(const CFileItemList& fis)
{
	if (GetCurTab().type == PL_EXPLORER) {
		curPlayList.m_nFocused_idx = TGetFocusedElement();
		m_nCurPlayListIndex = MainIndex();

		TEnsureVisible(m_nCurPlayListIndex);
		TSelectTab();
	}

	INT_PTR idx = curPlayList.GetCount();
	if (idx != 0) {
		idx++;
	}

	for (const auto& fi : fis) {
		CPlaylistItem pli;
		pli.m_fi = fi.GetPath();
		pli.m_label = fi.GetTitle();
		pli.m_duration = fi.GetDuration();
		curPlayList.Append(pli, AfxGetAppSettings().bPlaylistDetermineDuration);
	}

	Refresh();
	EnsureVisible(curPlayList.FindIndex(idx));
	SavePlaylist();

	UpdateList();
}

void CPlayerPlaylistBar::Open(const CStringW& vdn, const CStringW& adn, const int vinput, const int vchannel, const int ainput)
{
	Empty();
	Append(vdn, adn, vinput, vchannel, ainput);
}

void CPlayerPlaylistBar::Append(const CStringW& vdn, const CStringW& adn, const int vinput, const int vchannel, const int ainput)
{
	CPlaylistItem pli;
	pli.m_type = CPlaylistItem::device;
	pli.m_fi       = vdn;
	pli.m_auds.emplace_back(adn);
	pli.m_vinput   = vinput;
	pli.m_vchannel = vchannel;
	pli.m_ainput   = ainput;
	std::list<CStringW> sl;
	CStringW vfn = GetFriendlyName(vdn);
	CStringW afn = GetFriendlyName(adn);
	if (!vfn.IsEmpty()) {
		sl.emplace_back(vfn);
	}
	if (!afn.IsEmpty()) {
		sl.emplace_back(afn);
	}
	CStringW label = Implode(sl, '|');
	label.Replace(L"|", L" - ");
	pli.m_label = CString(label);
	curPlayList.AddTail(pli);

	Refresh();
	EnsureVisible(curPlayList.GetTailPosition());
	SavePlaylist();
}

// Metadata is read off the window thread. Only immutable paths cross into
// the worker. The UI resolves results against the current tab by path.
struct PlaylistProbe {
	struct Data {
		ULONGLONG bytes=0;
		int width=0,height=0;
		REFERENCE_TIME duration=0;
	};
	unsigned tab=0;
	std::vector<std::wstring> paths;
	std::map<std::wstring,Data> results;
	std::atomic<bool> done{false};

	static void CALLBACK Run(PTP_CALLBACK_INSTANCE,void* context)
	{
		std::unique_ptr<std::shared_ptr<PlaylistProbe>> job(static_cast<std::shared_ptr<PlaylistProbe>*>(context));
		auto& batch=**job;
		for(const auto& path:batch.paths) {
			if(job->use_count()==1) break;
			if(batch.results.count(path)) continue;
			auto& d=batch.results[path];
			if(path.size()<3 || path[1]!=L':' || path[2]!=L'\\') continue;
			WIN32_FILE_ATTRIBUTE_DATA attr={};
			if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&attr) || (attr.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)) continue;
			d.bytes=(ULONGLONG(attr.nFileSizeHigh)<<32)|attr.nFileSizeLow;
			try {
				using namespace MediaInfoLib;
				MediaInfoLib::MediaInfo mi;
				mi.Option(L"ParseSpeed",L"0");
				if(mi.Open(path.c_str())) {
					d.width=_wtoi(mi.Get(Stream_Video,0,L"Width",Info_Text,Info_Name).c_str());
					d.height=_wtoi(mi.Get(Stream_Video,0,L"Height",Info_Text,Info_Name).c_str());
					const int rotation=_wtoi(mi.Get(Stream_Video,0,L"Rotation",Info_Text,Info_Name).c_str())%180;
					if(rotation==90 || rotation==-90) std::swap(d.width,d.height);
					auto ms=_wtoi64(mi.Get(Stream_General,0,L"Duration",Info_Text,Info_Name).c_str());
					if(ms>0 && ms<LLONG_MAX/10000) d.duration=ms*10000;
				}
			} catch(...) { /* Missing fields remain unavailable. */ }
		}
		batch.done.store(true);
	}
};

void CPlayerPlaylistBar::CancelProbe()
{
	KillTimer(71);
	probe.reset();
}

void CPlayerPlaylistBar::ProbeRows()
{
	if(!GetCurTab().Browser() || GetCurTab().id!=displayedTab) return;
	const auto& s=AfxGetAppSettings();
	const int field=GetCurTab().sort&255;
	const int mask=s.playlistView ? s.playlistInfo : s.playlistColumns;
	if(orientationFilter<0 && !(mask&(1<<SORT_ORIENTATION)) && !(s.playlistView && (displayFlags&(Only|Uniform|Resolution|Duration))) && !(mask & ((1<<COL_RES)|(1<<COL_BYTES))) && field!=COL_RES && field!=COL_BYTES && field!=COL_TIME && field!=SORT_ORIENTATION) {
		CancelProbe();
		return;
	}
	if(probe) return;
	auto work=std::make_shared<PlaylistProbe>();
	work->tab=displayedTab;
	for(auto pos=curPlayList.GetHeadPosition();pos;) {
		const auto& item=curPlayList.GetNext(pos);
		if(!item.m_bDirectory && !item.metadataReady && item.m_fi.Valid()) work->paths.emplace_back(item.m_fi.GetPath().GetString());
	}
	if(work->paths.empty()) return;
	probe=work;
	auto context=new std::shared_ptr<PlaylistProbe>(work);
	if(::TrySubmitThreadpoolCallback(PlaylistProbe::Run,context,nullptr)) SetTimer(71,200,nullptr);
	else { delete context; probe.reset(); }
}

void CPlayerPlaylistBar::CollectMetadata()
{
	if(!probe) { KillTimer(71); return; }
	if(probe->tab!=displayedTab || GetCurTab().id!=displayedTab) { CancelProbe(); return; }
	const auto state=m_pMainFrame->GetLoadState();
	if(!probe->done.load() || state==MLS_LOADING || state==MLS_CLOSING ||
		layoutBusy || m_bDragging || dragTab>=0 || m_bEdit || bTMenuPopup || ::GetCapture() ||
		m_list.GetItemCount()!=curPlayList.GetCount()) return;
	KillTimer(71);
	auto batch=std::move(probe);
	if(!GetCurTab().Browser()) return;
	bool changed=false;
	for(auto pos=curPlayList.GetHeadPosition();pos;) {
		auto& item=curPlayList.GetNext(pos);
		auto it=batch->results.find(item.m_fi.GetPath().GetString());
		if(it==batch->results.end() || item.metadataReady) continue;
		const auto& d=it->second;
		item.metadataReady=changed=true;
		item.fileBytes=d.bytes;
		if(!item.m_duration) item.m_duration=d.duration;
		if(d.width>0 && d.height>0) {
			item.previewAspect=std::clamp(double(d.width)/d.height,0.05,20.0);
			item.pixels=ULONGLONG(d.width)*d.height;
			item.dimensions.Format(L"%d x %d",d.width,d.height);
		}
	}
	if(changed && gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);
	const int field=GetCurTab().sort&255;
	if(changed && (field==COL_TIME || field==COL_RES || field==COL_BYTES || field==SORT_ORIENTATION)) SortRows(GetCurTab().sort);
	else if(changed) {
		// Owner-drawn rows read metadata directly. Avoid rewriting every
		// native list item and firing change notifications on completion.
		m_list.Invalidate(FALSE);
	}
	ProbeRows();
}

int CPlayerPlaylistBar::Orientation(const CPlaylistItem& item)
{
	if(!item.pixels) return 0;
	return item.previewAspect>1.01 ? 1 : item.previewAspect<0.99 ? 2 : 3;
}

CString CPlayerPlaylistBar::FieldText(const CPlaylistItem& item,int field)
{
	CString text;
	const auto& path=item.m_fi.GetPath();
	switch(field) {
	case COL_NAME: return item.GetLabel();
	case COL_TIME: return item.GetLabel(1);
	case COL_NUMBER: text.Format(L"%u",item.manualRank); break;
	case COL_FILENAME: return GetFileName(path);
	case COL_EXT: text=GetFileExt(path); text.TrimLeft(L'.'); text.MakeUpper(); break;
	case COL_RES: return item.dimensions;
	case COL_BYTES:
		if(item.fileBytes) {
			WCHAR buf[64]={};
			::StrFormatByteSizeW(item.fileBytes,buf,_countof(buf)); text=buf;
		}
		break;
	case COL_PATH: return path;
	case SORT_ORIENTATION: {
		static constexpr LPCWSTR labels[]={L"Unknown",L"Landscape",L"Portrait",L"Square"};
		return labels[Orientation(item)];
	}
	}
	return text;
}

void CPlayerPlaylistBar::RankRows(bool reset)
{
	UINT last=0;
	if(!reset) for(auto p=curPlayList.GetHeadPosition();p;) {
		const auto& item=curPlayList.GetNext(p);
		last=std::max(last,item.manualRank);
	}
	for(auto p=curPlayList.GetHeadPosition();p;) {
		auto& rank=curPlayList.GetNext(p).manualRank;
		if(reset || !rank) rank=++last;
	}
}

void CPlayerPlaylistBar::SortRows(int sort,bool save)
{
	if(!GetCurTab().Browser()) return;
	// The low byte selects a field. Bit 8 reverses direction and bit 9
	// distinguishes ascending Title (field zero) from an unsorted tab.
	const int field=sort&255;
	if(field>=FIELD_COUNT) return;
	const bool desc=(sort&256)!=0;
	RankRows(false);
	struct Row {
		CPlaylistItem item;
		CString text;
		ULONGLONG key=0;
		UINT state=0;
		bool playing=false,top=false;
		int oldIndex=0;
	};
	std::vector<Row> rows;
	rows.reserve(curPlayList.GetCount());
	const int top=m_list.GetTopIndex();
	const int pendingSelection=curPlayList.m_nSelected_idx;
	const int focused=curPlayList.m_nFocused_idx;
	int index=0;
	for(auto p=curPlayList.GetHeadPosition();p;++index) {
		const bool playing=p==curPlayList.GetPos();
		const auto& item=curPlayList.GetNext(p);
		Row r{item};
		r.oldIndex=index;
		r.playing=playing;
		r.top=index==top;
		if(save) r.state=m_list.GetItemState(index,LVIS_SELECTED|LVIS_FOCUSED);
		switch(field) {
		case COL_NUMBER: r.key=item.manualRank; break;
		case COL_TIME: r.key=item.m_duration>0 ? item.m_duration : 0; break;
		case COL_RES: r.key=item.pixels; break;
		case SORT_ORIENTATION: r.key=Orientation(item); break;
		case COL_BYTES: r.key=item.fileBytes; break;
		default: r.text=FieldText(item,field); break;
		}
		rows.push_back(r);
	}
	const bool foldersFirst=ReadOnlyTab() && (GetCurTab().folderFlags&16);
	std::stable_sort(rows.begin(),rows.end(),[desc,foldersFirst](const Row& a,const Row& b){
		if(foldersFirst && a.item.m_bDirectory!=b.item.m_bDirectory) return a.item.m_bDirectory;
		const bool missingA=!a.key && a.text.IsEmpty(),missingB=!b.key && b.text.IsEmpty();
		if(missingA!=missingB) return !missingA;
		int cmp=a.key!=b.key ? (a.key<b.key?-1:1) : ::StrCmpLogicalW(a.text,b.text);
		return cmp ? (desc ? cmp>0 : cmp<0) : a.item.manualRank<b.item.manualRank;
	});
	auto p=curPlayList.GetHeadPosition();
	int newTop=0;
	index=0;
	for(const auto& r:rows) {
		if(r.playing) curPlayList.SetPos(p);
		if(r.top) newTop=index;
		if(pendingSelection!=INT_MAX && r.oldIndex==pendingSelection+1) curPlayList.m_nSelected_idx=index-1;
		if(r.oldIndex==focused) curPlayList.m_nFocused_idx=index;
		curPlayList.GetNext(p)=r.item;
		++index;
	}
	GetCurTab().sort=(WORD)(512|sort);
	if(!save) return;
	m_list.SetRedraw(FALSE);
	UpdateList();
	m_list.SetItemState(-1,0,LVIS_SELECTED|LVIS_FOCUSED);
	for(int i=0;i<(int)rows.size();++i) if(rows[i].state)
		m_list.SetItemState(i,rows[i].state,LVIS_SELECTED|LVIS_FOCUSED);
	CRect rect;
	if(!rows.empty() && m_list.GetItemRect(0,&rect,LVIR_BOUNDS))
		m_list.Scroll(CSize(0,(newTop-top)*rect.Height()));
	m_list.SetRedraw(TRUE);
	m_list.Invalidate(FALSE);
	UpdateArrow(); ProbeRows(); SavePlaylist(); TSaveSettings();
}

void CPlayerPlaylistBar::UpdateArrow()
{
	auto header=m_list.GetHeaderCtrl();
	if(!header || !columnsActive) return;
	for(int i=0;i<columnCount;++i) {
		HDITEM h={}; h.mask=HDI_FORMAT;
		if(!header->GetItem(i,&h)) continue;
		h.fmt&=~(HDF_SORTUP|HDF_SORTDOWN);
		if(GetCurTab().sort && (GetCurTab().sort&255)==columnField[i]) h.fmt|=(GetCurTab().sort&256)?HDF_SORTDOWN:HDF_SORTUP;
		header->SetItem(i,&h);
	}
}

// The list has compact native indices. Saved settings and sorting use
// stable field IDs, including fields that are currently absent.
void CPlayerPlaylistBar::SaveColumns()
{
	if(!columnsActive || !columnCount || !::IsWindow(m_list.GetSafeHwnd())) return;
	int order[FIELD_COUNT]={};
	if(!m_list.SendMessage(LVM_GETCOLUMNORDERARRAY,columnCount,(LPARAM)order)) return;
	int used=0;
	for(int i=0;i<columnCount;++i) {
		if(order[i]<0 || order[i]>=columnCount || (used&(1<<order[i]))) return;
		used|=1<<order[i];
	}
	int slot=0;
	for(int i=0;i<FIELD_COUNT;++i) {
		if(!(columnMask & (1<<savedOrder[i]))) continue;
		if(slot>=columnCount) return;
		savedOrder[i]=columnField[order[slot++]];
		CString key; key.Format(L"Order%d",i);
		AfxGetProfile().WriteInt(L"Playlist Columns",key,savedOrder[i]);
	}
	for(int i=0;i<columnCount;++i) {
		int width=m_list.GetColumnWidth(i);
		if(i==fillColumn && width==fillWidth) width=fillBase;
		if(width<=0) continue;
		CString key; key.Format(L"Width%d",columnField[i]);
		AfxGetProfile().WriteInt(L"Playlist Columns",key,MulDiv(width,96,std::max(1,columnDpi)));
	}
}

void CPlayerPlaylistBar::ConfigureColumns()
{
	SaveColumns();
	const auto& s=AfxGetAppSettings();
	columnsActive=GetCurTab().Browser() && !s.playlistView;
	const bool header=columnsActive && s.playlistHeader;
	m_list.ModifyStyle(header?LVS_NOCOLUMNHEADER:0,header?0:LVS_NOCOLUMNHEADER,SWP_FRAMECHANGED);
	fillColumn=-1;
	// Keep native item zero for label editing, selection and drag/drop.
	// Only owner drawing uses the field mapped to this cell.
	while(columnCount>1) {
		if(!m_list.DeleteColumn(columnCount-1)) return;
		--columnCount;
	}
	const int defaults[]={2,0,1,3,4,5,6,7,8};
	int widths[]={185,75,48,180,80,100,95,250,110};
	int used=0;
	for(int i=0;i<FIELD_COUNT;++i) {
		CString key; key.Format(L"Order%d",i);
		savedOrder[i]=defaults[i];
		AfxGetProfile().ReadInt(L"Playlist Columns",key,savedOrder[i],0,FIELD_COUNT-1);
		used|=1<<savedOrder[i];
	}
	if(used!=511) std::copy(defaults,defaults+FIELD_COUNT,savedOrder);
	const int mask=columnsActive ? ((s.playlistColumns&511) ? s.playlistColumns&511 : 7) : 1;
	int count=0;
	for(int field=0;field<FIELD_COUNT;++field) {
		if(!(mask&(1<<field))) continue;
		CString key; key.Format(L"Width%d",field);
		AfxGetProfile().ReadInt(L"Playlist Columns",key,widths[field],24,4096);
		int width=ScaleX(widths[field]);
		if(count==0 && columnCount) {
			LVCOLUMN col={};
			col.mask=LVCF_TEXT|LVCF_WIDTH;
			col.pszText=const_cast<LPWSTR>(fieldNames[field]);
			col.cx=width;
			m_list.SetColumn(0,&col);
		} else if(m_list.InsertColumn(count,fieldNames[field],LVCFMT_LEFT,width)<0) break;
		columnField[count++]=field;
	}
	columnCount=count;
	int order[FIELD_COUNT]={}, slot=0;
	for(int field:savedOrder)
		for(int i=0;i<columnCount;++i)
			if(columnField[i]==field) order[slot++]=i;
	if(columnCount) m_list.SendMessage(LVM_SETCOLUMNORDERARRAY,columnCount,(LPARAM)order);
	if(auto h=m_list.GetHeaderCtrl()) h->SetFont(&tabFont,FALSE);
	UpdateArrow();
}

void CPlayerPlaylistBar::FitColumns()
{
	if(!columnCount) return;
	CRect client;
	m_list.GetClientRect(client);
	if(client.Width()<=0) return;
	int target=0, others=0;
	if(columnsActive) {
		for(int i=0;i<columnCount;++i) {
			if(columnField[i]==COL_NAME || (columnField[target]!=COL_NAME && columnField[i]==COL_FILENAME)) target=i;
		}
		for(int i=0;i<columnCount;++i) if(i!=target) others+=m_list.GetColumnWidth(i);
	}
	const int current=m_list.GetColumnWidth(target);
	if(target!=fillColumn || current!=fillWidth) fillBase=current;
	fillColumn=target;
	fillWidth=columnsActive ? std::max(fillBase,client.Width()-others) : client.Width();
	if(ThumbnailHeight()) {
		const int text=AfxGetAppSettings().playlistInfo ? std::max(240,22*m_iTFontSize) : 0;
		fillWidth=std::max(fillWidth,ScaleX(ViewWidth()+18)+text);
	}
	if(current!=fillWidth) m_list.SetColumnWidth(target,fillWidth);
}

void CPlayerPlaylistBar::OnColumnClick(NMHDR* hdr,LRESULT* result)
{
	*result=0;
	if(layoutBusy || !columnsActive || displayedTab!=GetCurTab().id) return;
	int field=reinterpret_cast<NMLISTVIEW*>(hdr)->iSubItem;
	if(field<0 || field>=columnCount) return;
	field=columnField[field];
	int old=GetCurTab().sort;
	SortRows(field | (old && (old&255)==field ? ((old^256)&256) : 0));
}

void CPlayerPlaylistBar::SetupList()
{
	CancelProbe();
	m_list.SetRedraw(FALSE);
	displayedTab=0;
	m_list.DeleteAllItems();
	if(GetCurTab().Browser()) {
		RankRows(false);
		if(GetCurTab().sort) SortRows(GetCurTab().sort,false);
	}
	auto& PlayList = GetCurPlayList();

	POSITION pos = PlayList.GetHeadPosition();
	for (int i = 0; pos; i++) {
		DWORD_PTR dwData = (DWORD_PTR)pos;
		CPlaylistItem& pli = PlayList.GetNext(pos);
		const int row=m_list.InsertItem(i, pli.GetLabel(0));
		if(row<0) break;
		m_list.SetItemData(row,dwData);
	}
	displayedTab=GetCurTab().id;
	m_list.SetRedraw(TRUE);
	SyncGallery();
	m_list.Invalidate(FALSE);
	ProbeRows();
}

void CPlayerPlaylistBar::UpdateList()
{
	if(gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);
	auto& PlayList = GetCurPlayList();

	POSITION pos = PlayList.GetHeadPosition();
	for (int i = 0, len = m_list.GetItemCount(); pos && i < len; i++) {
		DWORD_PTR dwData = (DWORD_PTR)pos;
		CPlaylistItem& pli = PlayList.GetNext(pos);
		m_list.SetItemData(i, dwData);
		m_list.SetItemText(i, COL_NAME, pli.GetLabel(0));
	}
}

void CPlayerPlaylistBar::EnsureVisible(POSITION pos, bool bMatchPos)
{
	if (pos == nullptr) {
		return;
	}

	int i = FindItem(pos);
	if (i < 0) {
		return;
	}

	m_list.SetItemState(-1, 0, LVIS_SELECTED);
	m_list.EnsureVisible(i - 1 + bMatchPos, TRUE);
	if(gallery.GetSafeHwnd() && gallery.IsWindowVisible()) {
		gallery.reveal=i; gallery.Invalidate(FALSE);
	}
	m_list.SetItemState(i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);

	m_list.Invalidate();
}

int CPlayerPlaylistBar::FindItem(POSITION pos)
{
	for (int i = 0; i < m_list.GetItemCount(); i++) {
		if ((POSITION)m_list.GetItemData(i) == pos) {
			return i;
		}
	}

	return -1;
}

POSITION CPlayerPlaylistBar::FindPos(int i)
{
	if (!displayedTab || m_nCurPlayListIndex>=m_tabs.size() || GetCurTab().id!=displayedTab) return nullptr;
	return (i < 0 || i >= m_list.GetItemCount()) ? nullptr : (POSITION)m_list.GetItemData(i);
}

int CPlayerPlaylistBar::GetCount(const bool bOnlyFiles/* = false*/)
{
	if (bOnlyFiles && GetCurTab().type == PL_EXPLORER) {
		return curPlayList.m_nFilesCount;
	}

	return curPlayList.GetCount();
}

int CPlayerPlaylistBar::GetSelIdx()
{
	return FindItem(curPlayList.GetPos());
}

void CPlayerPlaylistBar::SetSelIdx(int i, bool bUpdatePos/* = false*/)
{
	POSITION pos = FindPos(i);
	curPlayList.SetPos(pos);
	if (bUpdatePos) {
		EnsureVisible(pos, false);
	}
}

void CPlayerPlaylistBar::SetPlaybackOwner(bool playing)
{
	m_nCurPlaybackListId=playing ? GetCurTab().id : 0;
	if(GetSafeHwnd()) CWnd::Invalidate(FALSE);
	if(m_list.GetSafeHwnd()) m_list.Invalidate(FALSE);
	if(gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);
}

size_t CPlayerPlaylistBar::PlaybackIndex() const
{
	for(size_t i=0;i<m_tabs.size();++i)
		if(m_tabs[i].id==m_nCurPlaybackListId) return i;
	return m_nCurPlayListIndex;
}

int CPlayerPlaylistBar::PlaybackCount(bool files) const
{
	const auto index=PlaybackIndex();
	if(index>=m_pls.size()) return 0;
	return files && m_tabs[index].type==PL_EXPLORER ? m_pls[index]->m_nFilesCount : int(m_pls[index]->GetCount());
}

bool CPlayerPlaylistBar::IsAtEnd()
{
	auto& list=PlaybackList();
	// Inspect the remaining rows without consuming or cycling the shuffle bag.
	POSITION pos=list.GetPos();
	if (!pos) return false;
	list.GetNext(pos);
	while (pos) {
		const auto& item=list.GetNext(pos);
		if (!item.MustBeSkipped() && !item.m_bDirectory) return false;
	}
	return true;
}

// Directory stepping replaces only the single entry of the playback owner.
bool CPlayerPlaylistBar::AdvanceSingleFile(const CString& path)
{
	const auto index=PlaybackIndex();
	if(index>=m_tabs.size() || m_tabs[index].type!=PL_BASIC || PlaybackCount()!=1) return false;
	auto& list=*m_pls[index];
	auto pos=list.GetHeadPosition();
	CPlaylistItem item;
	item.m_fi=path;
	item.m_label=GetFileName(path);
	item.m_autolabel=true;
	item.manualRank=1;
	list.GetAt(pos)=item;
	list.SetPos(pos);
	if(index==m_nCurPlayListIndex) {
		CancelProbe();
		UpdateList();
		ProbeRows();
		SavePlaylist();
	}
	return true;
}

bool CPlayerPlaylistBar::GetCur(CPlaylistItem& pli,bool playback)
{
	auto& list=playback ? PlaybackList() : curPlayList;
	if (!list.GetPos()) {
		return false;
	}
	pli = list.GetAt(list.GetPos());
	return true;
}

CPlaylistItem* CPlayerPlaylistBar::GetCur()
{
	auto& list=PlaybackList();
	return list.GetPos() ? &list.GetAt(list.GetPos()) : nullptr;
}

CString CPlayerPlaylistBar::GetCurFileName()
{
	CString fn;
	CPlaylistItem* pli = GetCur();
	if (pli && pli->m_fi.Valid()) {
		fn = pli->m_fi.GetPath();
	}
	return fn;
}

bool CPlayerPlaylistBar::SetNext(bool playback)
{
	auto& list=playback ? PlaybackList() : curPlayList;
	if (list.IsEmpty()) return false;
	POSITION pos = list.GetPos(), org = pos;
	if (!pos) {
		org = pos = list.GetHeadPosition();
	}

	for (INT_PTR left=list.GetCount(); left>0; --left) {
		const auto& playlist = list.GetNextWrap(pos);
		if (playlist.MustBeSkipped() || playlist.m_bDirectory) {
			if (left==1) return false;
			continue;
		}
		break;
	}
	list.SetPos(pos);
	m_list.Invalidate(FALSE);
	if(gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);

	return (pos != org);
}

bool CPlayerPlaylistBar::SetPrev()
{
	auto& list=PlaybackList();
	if (list.IsEmpty()) return false;
	POSITION pos = list.GetPos(), org = pos;
	if (!pos) {
		org = pos = list.GetHeadPosition();
	}

	for (;;) {
		const auto& playlist = list.GetPrevWrap(pos);
		if ((playlist.MustBeSkipped() || playlist.m_bDirectory) && pos != org) {
			continue;
		}
		break;
	}
	list.SetPos(pos);
	m_list.Invalidate(FALSE);
	if(gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);

	return (pos != org);
}

void CPlayerPlaylistBar::SetFirstSelected()
{
	if (curPlayList.IsEmpty()) return;
	POSITION pos = m_list.GetFirstSelectedItemPosition();
	if (pos) {
		pos = FindPos(m_list.GetNextSelectedItem(pos));
	} else {
		pos = curPlayList.GetTailPosition();
		for (INT_PTR left=curPlayList.GetCount(); left>0; --left) {
			const auto& playlist = curPlayList.GetNextWrap(pos);
			if (playlist.MustBeSkipped() || playlist.m_bDirectory) {
				if (left==1) return;
				continue;
			}
			break;
		}
	}
	curPlayList.SetPos(pos);
	EnsureVisible(pos);
}

void CPlayerPlaylistBar::SetFirst()
{
	if (curPlayList.IsEmpty()) return;
	POSITION pos = curPlayList.GetTailPosition();
	for (INT_PTR left=curPlayList.GetCount(); left>0; --left) {
		const auto& playlist = curPlayList.GetNextWrap(pos);
		if (playlist.MustBeSkipped() || playlist.m_bDirectory) {
			if (left==1) return;
			continue;
		}
		break;
	}
	curPlayList.SetPos(pos);
	m_list.Invalidate(FALSE);
	if(gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);
}

void CPlayerPlaylistBar::SetLast()
{
	if (curPlayList.IsEmpty()) return;
	POSITION pos = curPlayList.GetHeadPosition(), org = pos;
	for (;;) {
		const auto& playlist = curPlayList.GetPrevWrap(pos);
		if ((playlist.MustBeSkipped() || playlist.m_bDirectory) && pos != org) {
			continue;
		}
		break;
	}
	curPlayList.SetPos(pos);
	m_list.Invalidate(FALSE);
	if(gallery.GetSafeHwnd()) gallery.Invalidate(FALSE);
}

void CPlayerPlaylistBar::SetCurValid(const bool bValid)
{
	for (size_t i = 0; i < m_tabs.size(); i++) {
		if (m_nCurPlaybackListId == m_tabs[i].id) {
			POSITION pos = m_pls[i]->GetPos();
			if (pos) {
				auto& pli = m_pls[i]->GetAt(pos);
				pli.m_bInvalid = !bValid;
				if (i == m_nCurPlayListIndex) {
					auto index = FindItem(pos);
					if (index >= 0) {
						m_list.SetItemText(index, COL_NAME, pli.GetLabel(0));
					}
				}
			}
			break;
		}
	}
}

void CPlayerPlaylistBar::SetCurLabel(const CString& label)
{
	for (size_t i = 0; i < m_tabs.size(); i++) {
		if (m_nCurPlaybackListId == m_tabs[i].id) {
			POSITION pos = m_pls[i]->GetPos();
			if (pos) {
				auto& pli = m_pls[i]->GetAt(pos);
				pli.m_label = label;
				pli.m_autolabel = false;

				if (i == m_nCurPlayListIndex) {
					auto index = FindItem(pos);
					if (index >= 0) {
						m_list.SetItemText(index, COL_NAME, pli.GetLabel(0));
					}
				}
			}
			break;
		}
	}
}

void CPlayerPlaylistBar::Randomize()
{
	if(ReadOnlyTab()) return;
	displayedTab=0;
	curPlayList.Randomize();
	GetCurTab().sort=0; UpdateArrow(); TSaveSettings();
	SetupList();
	SavePlaylist();
	EnsureVisible(curPlayList.GetPos(), true);
}

void CPlayerPlaylistBar::SetCurTime(REFERENCE_TIME rt)
{
	for (size_t i = 0; i < m_tabs.size(); i++) {
		if (m_nCurPlaybackListId == m_tabs[i].id) {
			POSITION pos = m_pls[i]->GetPos();
			if (pos) {
				auto& pli = m_pls[i]->GetAt(pos);
				pli.m_duration = rt;
				if (i == m_nCurPlayListIndex) {
					auto index = FindItem(pos);
					if (index >= 0) {
						m_list.RedrawItems(index,index);
					}
				}
			}
			break;
		}
	}
}

OpenMediaData* CPlayerPlaylistBar::GetCurOMD(REFERENCE_TIME rtStart)
{
	auto& list=PlaybackList();
	auto* pli=list.GetPos() ? &list.GetAt(list.GetPos()) : nullptr;
	if (!pli || pli->m_bDirectory) {
		return nullptr;
	}

	pli->AutoLoadFiles();

	CStringW fn = pli->m_fi.GetPath();
	fn.MakeLower();

	if (TGetPathType(fn) != IT_FILE) {
		return nullptr;
	}

	if (fn.Find(L"video_ts.ifo") >= 0) {
		if (OpenDVDData* p = DNew OpenDVDData()) {
			p->path = pli->m_fi.GetPath();
			p->subs = pli->m_subs;
			return p;
		}
	}

	if (pli->m_type == CPlaylistItem::device) {
		if (OpenDeviceData* p = DNew OpenDeviceData()) {
			p->DisplayName[0] = pli->m_fi.GetPath();
			auto it = pli->m_auds.cbegin();
			for (unsigned i = 1; i < std::size(p->DisplayName) && it != pli->m_auds.cend(); ++i, ++it) {
				p->DisplayName[i] = (*it).GetPath();
			}

			p->vinput = pli->m_vinput;
			p->vchannel = pli->m_vchannel;
			p->ainput = pli->m_ainput;
			return p;
		}
	} else {
		if (OpenFileData* p = DNew OpenFileData()) {
			p->fi = pli->m_fi;
			p->auds = pli->m_auds;
			p->subs = pli->m_subs;
			p->rtStart = rtStart;
			return p;
		}
	}

	return nullptr;
}

bool CPlayerPlaylistBar::SelectFileInPlaylist(const CString& filename)
{
	if (filename.IsEmpty()) {
		return false;
	}
	POSITION pos = curPlayList.GetHeadPosition();
	while (pos) {
		CPlaylistItem& pli = curPlayList.GetAt(pos);
		if (pli.FindFile(filename)) {
			curPlayList.SetPos(pos);
			EnsureVisible(pos, false);
			return true;
		}
		curPlayList.GetNext(pos);
	}
	return false;
}

void CPlayerPlaylistBar::LoadPlaylist(const CString& filename)
{
	const CAppSettings& s = AfxGetAppSettings();

	CStringW base;
	if (AfxGetMyApp()->GetAppSavePath(base)) {
		int curpl = m_nCurPlayListIndex;
		for (size_t i = 0; i < m_tabs.size(); i++) {
			m_nCurPlayListIndex = i;
			if(m_tabs[i].Folder()) { SetTimer(73,350,nullptr); continue; }
			const CStringW pl_path = base + m_tabs[i].mpcpl_fn;

			if (::PathFileExistsW(pl_path)) {
				if (m_nCurPlayListIndex != MainIndex() || s.bRememberPlaylistItems) {
					ParseMPCPlayList(pl_path);
				}
				else {
					::DeleteFileW(pl_path);
				}
			}
			else if (m_tabs[i].type == PL_EXPLORER) {
				TParseFolder(L".\\");
			}
		}
		m_nCurPlayListIndex = curpl;
	}

	Refresh();

	if (curPlayList.m_nSelected_idx != INT_MAX) {
		SetSelIdx(curPlayList.m_nSelected_idx + 1, true);
		curPlayList.m_nFocused_idx = curPlayList.m_nSelected_idx;
		curPlayList.m_nSelected_idx = INT_MAX;
	}
	else {
		if (!SelectFileInPlaylist(filename)) {
			EnsureVisible(FindPos(0));
		}
	}

	TDrawBar();
}

void CPlayerPlaylistBar::SavePlaylist()
{
	if(ReadOnlyTab()) return;
	const CAppSettings& s = AfxGetAppSettings();

	CString base;
	if (AfxGetMyApp()->GetAppSavePath(base)) {
		CString file = base + GetCurTab().mpcpl_fn;

		if (m_nCurPlayListIndex != MainIndex() || s.bRememberPlaylistItems) {
			// create this folder when needed only
			if (!::PathFileExistsW(base)) {
				::CreateDirectoryW(base, nullptr);
			}

			SaveMPCPlayList(file, CP_UTF8, false);
		}
		else if (::PathFileExistsW(file)) {
			::DeleteFileW(file);
		}
	}
}

HBRUSH CPlayerPlaylistBar::OnCtlColor(CDC* dc,CWnd* control,UINT type)
{
	if(control && control->GetSafeHwnd()==searchAll.GetSafeHwnd() && AfxGetAppSettings().bUseDarkTheme) {
		dc->SetTextColor(m_crTH);
		dc->SetBkColor(m_crBND);
		::SetDCBrushColor(dc->GetSafeHdc(),m_crBND);
		return (HBRUSH)::GetStockObject(DC_BRUSH);
	}
	return __super::OnCtlColor(dc,control,type);
}

BEGIN_MESSAGE_MAP(CPlayerPlaylistBar, CSizingControlBarG)
	ON_WM_CTLCOLOR()
	ON_BN_CLICKED(0x7E42, ToggleAll)
	ON_BN_CLICKED(0x7E43, ClearSearch)
	ON_EN_CHANGE(IDC_FINDINPLAYLIST, SearchChanged)
	ON_WM_DESTROY()
	ON_WM_CAPTURECHANGED()
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_PLAYLIST, OnSelectionChanged)
	ON_NOTIFY(LVN_COLUMNCLICK, IDC_PLAYLIST, OnColumnClick)
	ON_WM_WINDOWPOSCHANGED()
	ON_WM_SIZE()
	ON_NOTIFY(LVN_KEYDOWN, IDC_PLAYLIST, OnLvnKeyDown)
	ON_NOTIFY(NM_DBLCLK, IDC_PLAYLIST, OnNMDblclkList)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_PLAYLIST, OnCustomdrawList)
	ON_WM_DRAWITEM()
	ON_COMMAND_EX(ID_PLAY_PLAY, OnPlayPlay)
	ON_NOTIFY(LVN_BEGINDRAG, IDC_PLAYLIST, OnBeginDrag)
	ON_WM_MOUSEMOVE()
	ON_WM_PAINT()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_NOTIFY_EX_RANGE(TTN_NEEDTEXTW, 0, 0xFFFF, OnToolTipNotify)
	ON_WM_TIMER()
	ON_WM_CONTEXTMENU()
	ON_NOTIFY(LVN_BEGINLABELEDITW, IDC_PLAYLIST, OnLvnBeginlabeleditList)
	ON_NOTIFY(LVN_ENDLABELEDITW, IDC_PLAYLIST, OnLvnEndlabeleditList)
	ON_WM_MEASUREITEM()
	ON_WM_SETFOCUS()
END_MESSAGE_MAP()

// CPlayerPlaylistBar message handlers

void CPlayerPlaylistBar::ResizeListColumn()
{
	if (!::IsWindow(m_list.GetSafeHwnd())) return;
	CRect bounds, current;
	GetClientRect(bounds);
	bounds.DeflateRect(2,2);
	bounds.top+=m_rcTPage.Height()+2+ScaleY(24);
	if (AfxGetAppSettings().bShowPlaylistSearchBar) bounds.bottom-=m_nSearchBarHeight;
	bounds.right=std::max(bounds.right,bounds.left);
	bounds.bottom=std::max(bounds.bottom,bounds.top);
	m_list.GetWindowRect(current);
	ScreenToClient(current);
	const bool changed=bounds!=current;
	if (changed) {
		m_list.SetWindowPos(nullptr,bounds.left,bounds.top,bounds.Width(),bounds.Height(),
			SWP_NOACTIVATE|SWP_NOZORDER);
		CWnd::Invalidate(FALSE);
	}
	SyncGallery();
	if(!gallery.IsWindowVisible()) {
		FitColumns();
		if(changed) m_list.Invalidate(FALSE);
	}
}

void CPlayerPlaylistBar::SetPreferredDockSide(int side)
{
	if (side != AFX_IDW_DOCKBAR_LEFT && side != AFX_IDW_DOCKBAR_RIGHT && side != AFX_IDW_DOCKBAR_TOP && side != AFX_IDW_DOCKBAR_BOTTOM) return;
	m_preferredDock = side;
	if (!detached && GetParent()->GetDlgCtrlID() != side) {
		m_pMainFrame->DockControlBar(this, m_preferredDock);
		m_pMainFrame->RecalcLayout();
	}
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::ApplyFloatingAppearance()
{
	if(detached) standalone->Appearance();
}

void CPlayerPlaylistBar::ShowStandalone(bool visible)
{
	if(!detached) return;
	m_bVisible=visible;
	if(visible) {
		ShowWindow(SW_SHOWNA);
		standalone->Present(true);
	} else {
		standalone->Present(false);
		ShowWindow(SW_HIDE);
	}
}

void CPlayerPlaylistBar::ShutdownStandalone()
{
	if(!standalone) return;
	// Return ownership of the child HWND to the player before destroying
	// the host. SaveState already wrote the user's preferred window mode.
	if(detached && GetSafeHwnd()) {
		transferring=true;
		standalone->ShowWindow(SW_HIDE);
		ShowWindow(SW_HIDE);
		standalone->UnbindFiles();
		standalone->UnbindFiles();
		detached=false;
		m_pMainFrame->DockControlBar(this,m_preferredDock);
		transferring=false;
	}
	if(standalone->GetSafeHwnd()) standalone->DestroyWindow();
	standalone.reset();
}

void CPlayerPlaylistBar::WindowCommand(UINT id)
{
	if(transferring) return;
	if(id>=ID_PLSMENU_POSITION_LEFT && id<=ID_PLSMENU_POSITION_BOTTOM) {
		const int sides[]={AFX_IDW_DOCKBAR_LEFT,AFX_IDW_DOCKBAR_TOP,AFX_IDW_DOCKBAR_RIGHT,AFX_IDW_DOCKBAR_BOTTOM};
		SetPreferredDockSide(sides[id-ID_PLSMENU_POSITION_LEFT]);
		SetManualFloating(false);
		return;
	}
	if(id==ID_PLWIN_DOCK) {
		ToggleManualDock();
		if(detached && !IsWindowVisible()) ShowStandalone(true);
		return;
	}
	if(!detached) SetManualFloating(true);
	if(!detached) return;
	if(!IsWindowVisible() || standalone->IsIconic()) ShowStandalone(true);
	auto& s=AfxGetAppSettings();
	switch(id) {
	case ID_PLWIN_FULLSCREEN: case ID_PLWIN_BORDERLESS: standalone->Mode(id); break;
	case ID_PLWIN_PIN: s.playlistPinned=!s.playlistPinned; break;
	case ID_PLWIN_FADE_UP: s.playlistOpacity=std::min(100,s.playlistOpacity+5); break;
	case ID_PLWIN_FADE_DOWN: s.playlistOpacity=std::max(20,s.playlistOpacity-5); break;
	case ID_PLWIN_OPAQUE: s.playlistOpacity=100; break;
	}
	ApplyFloatingAppearance();
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::AttachWindowMenu(CMenu& menu)
{
	CMenu window;
	window.CreatePopupMenu();
	auto item=[&](UINT id,LPCWSTR label,bool checked=false) {
		window.AppendMenuW(MF_STRING|(checked?MF_CHECKED:0),id,label);
	};
	item(ID_PLWIN_DOCK,detached?L"Dock to player":L"Open standalone window");
	item(ID_PLSMENU_POSITION_LEFT,L"Dock left",!detached && m_preferredDock==AFX_IDW_DOCKBAR_LEFT);
	item(ID_PLSMENU_POSITION_RIGHT,L"Dock right",!detached && m_preferredDock==AFX_IDW_DOCKBAR_RIGHT);
	item(ID_PLSMENU_POSITION_TOP,L"Dock top",!detached && m_preferredDock==AFX_IDW_DOCKBAR_TOP);
	item(ID_PLSMENU_POSITION_BOTTOM,L"Dock bottom",!detached && m_preferredDock==AFX_IDW_DOCKBAR_BOTTOM);
	window.AppendMenuW(MF_SEPARATOR);
	item(ID_PLWIN_FULLSCREEN,L"Fullscreen",detached && standalone->Fullscreen());
	item(ID_PLWIN_BORDERLESS,L"Borderless",detached && standalone->Borderless());
	window.AppendMenuW(MF_SEPARATOR);
	item(ID_PLWIN_PIN,L"Always on top",!!AfxGetAppSettings().playlistPinned);
	item(ID_PLWIN_FADE_UP,L"Increase opacity");
	item(ID_PLWIN_FADE_DOWN,L"Decrease opacity");
	item(ID_PLWIN_OPAQUE,L"Reset opacity");
	menu.AppendMenuW(MF_POPUP,(UINT_PTR)window.Detach(),L"Playlist window");
}

void CPlayerPlaylistBar::SetNeverSnap(bool enabled)
{
	m_neverSnap = enabled;
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::SetManualFloating(bool floating)
{
	if (detached != floating) ToggleManualDock();
}

void CPlayerPlaylistBar::SetPlaylistDisplayOptions(bool tooltips, bool search)
{
	auto& s = AfxGetAppSettings();
	const bool changed = s.bShowPlaylistSearchBar != search;
	s.bShowPlaylistTooltip = tooltips;
	s.bShowPlaylistSearchBar = search;
	if(changed) SearchChanged();
	if (changed) {
		TCalcLayout();
		ResizeListColumn();
		TCalcREdit();
		TDrawBar();
		TDrawSearchBar();
	}
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::SetPlaylistNavigationOptions(bool nextOnError, bool skipInvalid, bool duration)
{
	auto& s = AfxGetAppSettings();
	s.bPlaylistNextOnError = nextOnError;
	s.bPlaylistSkipInvalid = skipInvalid;
	s.bPlaylistDetermineDuration = duration;
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::SetHideInFullscreen(bool enabled)
{
	AfxGetAppSettings().bHidePlaylistFullScreen = enabled;
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::ToggleManualDock()
{
	if(transferring || !GetSafeHwnd()) return;
	const bool visible=m_bVisible || !!IsWindowVisible();
	if(!detached) {
		if(!standalone) standalone=std::make_unique<CPlaylistWindow>(*this);
		if(!standalone->Initialize()) return;
	}
	transferring=true;
	ShowWindow(SW_HIDE);
	if(detached) {
		standalone->Save();
		standalone->Present(false);
		detached=false;
		m_pMainFrame->DockControlBar(this,m_preferredDock);
	} else {
		const int side=GetParent()->GetDlgCtrlID();
		if(side==AFX_IDW_DOCKBAR_LEFT || side==AFX_IDW_DOCKBAR_RIGHT || side==AFX_IDW_DOCKBAR_TOP || side==AFX_IDW_DOCKBAR_BOTTOM) m_preferredDock=side;
		detached=true;
		if(!standalone->Attach()) {
			detached=false;
			m_pMainFrame->DockControlBar(this,m_preferredDock);
		}
	}
	m_bVisible=visible;
	if(visible) ShowWindow(SW_SHOWNA);
	ScaleFont();
	m_pMainFrame->RecalcLayout();
	if(detached) standalone->Present(visible);
	else if(visible) SetFocus();
	transferring=false;
	m_pMainFrame->SyncPlaylistDockPreferences();
}

void CPlayerPlaylistBar::SelectManualDock(CPoint point)
{
	CMenu menu; menu.CreatePopupMenu();
	menu.AppendMenuW(MF_STRING | (m_preferredDock==AFX_IDW_DOCKBAR_LEFT?MF_CHECKED:0),1,L"Dock Left");
	menu.AppendMenuW(MF_STRING | (m_preferredDock==AFX_IDW_DOCKBAR_RIGHT?MF_CHECKED:0),2,L"Dock Right");
	menu.AppendMenuW(MF_STRING | (m_preferredDock==AFX_IDW_DOCKBAR_TOP?MF_CHECKED:0),3,L"Dock Top");
	menu.AppendMenuW(MF_STRING | (m_preferredDock==AFX_IDW_DOCKBAR_BOTTOM?MF_CHECKED:0),4,L"Dock Bottom");
	bTMenuPopup=true;
	const auto cmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,this);
	bTMenuPopup=false;
	if(!cmd) return;
	SetPreferredDockSide(cmd==3 ? AFX_IDW_DOCKBAR_TOP : cmd==4 ? AFX_IDW_DOCKBAR_BOTTOM : cmd==1 ? AFX_IDW_DOCKBAR_LEFT : AFX_IDW_DOCKBAR_RIGHT);
	SetManualFloating(false);
}

LRESULT CPlayerPlaylistBar::WindowProc(UINT msg,WPARAM wp,LPARAM lp)
{
	// The standalone frame owns the only caption, close button and resize
	// border. Do not let the previous dock's gripper intercept client clicks.
	if(detached) {
		if(msg==WM_NCHITTEST) return HTCLIENT;
		if(msg==WM_NCCALCSIZE || msg==WM_NCPAINT) return 0;
	}
	return __super::WindowProc(msg,wp,lp);
}

void CPlayerPlaylistBar::OnWindowPosChanged(WINDOWPOS* lpwndpos)
{
	__super::OnWindowPosChanged(lpwndpos);
	if(transferring) return;
	if (lpwndpos->flags & SWP_HIDEWINDOW) {
		if(choices.GetSafeHwnd()) choices.ShowWindow(SW_HIDE);
		m_bVisible = false;
		if(::GetForegroundWindow()==m_pMainFrame->GetSafeHwnd()) m_pMainFrame->SetFocus();
	} else if (lpwndpos->flags & SWP_SHOWWINDOW) {
		m_bVisible = true;
	}
}

void CPlayerPlaylistBar::OnSize(UINT nType, int cx, int cy)
{
	CSizingControlBarG::OnSize(nType, cx, cy);
	// Coalesce rapid dock-divider changes and paint the final bounds.
	if(!detached && !transferring && ::GetCapture() && (::GetKeyState(VK_LBUTTON)&0x8000)) {
		if(!resizePending) resizePending=!!SetTimer(74,16,nullptr);
		if(resizePending) return;
	}
	KillTimer(74); resizePending=false;
	TCalcLayout();
	ResizeListColumn();
	TCalcREdit();
}

void CPlayerPlaylistBar::OnLvnKeyDown(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMLVKEYDOWN pLVKeyDown = reinterpret_cast<LPNMLVKEYDOWN>(pNMHDR);

	*pResult = FALSE;

	switch (pLVKeyDown->wVKey) {
	case VK_DELETE:
		if (GetCurTab().type == PL_BASIC && m_list.GetSelectedCount() > 0) {
			if (GetKeyState(VK_SHIFT) >= 0) RemoveSelected();
			*pResult = TRUE;
		}
		break;
	}
}

void CPlayerPlaylistBar::OnNMDblclkList(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)pNMHDR;
	auto& curTab = GetCurTab();

	if (curTab.type == PL_BASIC) {
		if (lpnmlv->iItem >= 0 && lpnmlv->iSubItem >= 0) {
			POSITION pos = FindPos(lpnmlv->iItem);
			// If the file is already playing, don't try to restore a previously saved position
			if (m_pMainFrame->GetPlaybackMode() == PM_FILE && GetCurTab().id==m_nCurPlaybackListId && pos == curPlayList.GetPos()) {
				const CPlaylistItem& pli = curPlayList.GetAt(pos);
				//AfxGetAppSettings().RemoveFile(pli.m_fns);
			}
			else {
				curPlayList.SetPos(pos);
			}

			m_list.Invalidate();
			m_pMainFrame->OpenCurPlaylistItem();
		}
	}
	else if (curTab.type == PL_EXPLORER) {
		if (TNavigate()) {
		}
		else if (lpnmlv->iItem >= 0 && lpnmlv->iSubItem >= 0) {
			POSITION pos = FindPos(lpnmlv->iItem);
			// If the file is already playing, don't try to restore a previously saved position
			if (m_pMainFrame->GetPlaybackMode() == PM_FILE && GetCurTab().id==m_nCurPlaybackListId && pos == curPlayList.GetPos()) {
				const CPlaylistItem& pli = curPlayList.GetAt(pos);
				//AfxGetAppSettings().RemoveFile(pli.m_fns);
			}
			else {
				curPlayList.SetPos(pos);
			}

			m_list.Invalidate();
			m_pMainFrame->OpenCurPlaylistItem();
		}
	}

	*pResult = 0;
}

void CPlayerPlaylistBar::OnMouseLeave()
{
	m_tab_idx = -1;
	m_button_idx = -1;
	TDrawBar();
}

void CPlayerPlaylistBar::OnSelectionChanged(NMHDR* header,LRESULT* result)
{
	const auto change=reinterpret_cast<NMLISTVIEW*>(header);
	if((change->uOldState^change->uNewState)&LVIS_SELECTED) {
		const auto counts=CommandRect(3);
		InvalidateRect(&counts,FALSE);
	}
	*result=0;
}

void CPlayerPlaylistBar::OnPaint()
{
	CPaintDC dc(this);
	TDrawBar();
	TDrawSearchBar();
}

void CPlayerPlaylistBar::OnCustomdrawList(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMLVCUSTOMDRAW* pLVCD = reinterpret_cast<NMLVCUSTOMDRAW*>(pNMHDR);
	*pResult = CDRF_DODEFAULT;

	if (CDDS_PREPAINT == pLVCD->nmcd.dwDrawStage) {
		// Painting must never resize the control or change its scrollbars.
		CRect r;
		m_list.GetClientRect(&r);
		FillRect(pLVCD->nmcd.hdc, &r, CBrush(m_crBackground));

		*pResult = CDRF_NOTIFYPOSTPAINT | CDRF_NOTIFYITEMDRAW;

	}
}

static void DrawPlaylistSelection(CDC& dc, CRect rect)
{
	rect.DeflateRect(2,2);
	if(rect.IsRectEmpty()) return;
	CPen outline(PS_SOLID,3,AfxGetAppSettings().PlaylistColor(CAppSettings::SelectionBorder,RGB(177,91,255)));
	auto pen=dc.SelectObject(&outline);
	auto brush=dc.SelectStockObject(NULL_BRUSH);
	dc.RoundRect(rect,CPoint(10,10));
	dc.SelectObject(brush);
	dc.SelectObject(pen);
}

void CPlayerPlaylistBar::OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct)
{
	if(nIDCtl==0x7E43) {
		auto dc=CDC::FromHandle(lpDrawItemStruct->hDC);
		CRect r=lpDrawItemStruct->rcItem;
		const auto center=r.CenterPoint();
		const int d=std::max(2,r.Height()/5);
		dc->FillSolidRect(r,m_crBND);
		const auto state=lpDrawItemStruct->itemState;
		const COLORREF ink=(state&ODS_SELECTED)?RGB(180,104,255):
			(state&ODS_HOTLIGHT) && AfxGetAppSettings().bUseDarkTheme?RGB(255,255,255):m_crTH;
		CPen pen(PS_SOLID,std::max(1,ScaleX(1)),ink);
		auto old=dc->SelectObject(&pen);
		dc->MoveTo(center.x-d,center.y-d); dc->LineTo(center.x+d+1,center.y+d+1);
		dc->MoveTo(center.x+d,center.y-d); dc->LineTo(center.x-d-1,center.y+d+1);
		dc->SelectObject(old);
		if(lpDrawItemStruct->itemState&ODS_FOCUS) dc->DrawFocusRect(r);
		return;
	}
	if(nIDCtl==0x7E42) {
		auto dc=CDC::FromHandle(lpDrawItemStruct->hDC);
		int saved=dc->SaveDC();
		CRect r=lpDrawItemStruct->rcItem;
		dc->FillSolidRect(r,m_crBND);
		const int side=std::min(r.Height(),ScaleY(14));
		CRect square(r.left,r.CenterPoint().y-side/2,r.left+side,r.CenterPoint().y-side/2+side);
		dc->DrawFrameControl(square,DFC_BUTTON,DFCS_BUTTONCHECK|(allTabs?DFCS_CHECKED:0));
		r.left+=side+4;
		dc->SetBkMode(TRANSPARENT);
		dc->SetTextColor(AfxGetAppSettings().bUseDarkTheme?RGB(242,242,245):m_crTH);
		dc->DrawTextW(L"All",-1,r,DT_SINGLELINE|DT_VCENTER);
		if(lpDrawItemStruct->itemState&ODS_FOCUS) dc->DrawFocusRect(r);
		dc->RestoreDC(saved);
		return;
	}
	if (nIDCtl != IDC_PLAYLIST) {
		if (!nIDCtl && lpDrawItemStruct->CtlType == ODT_MENU && AfxGetAppSettings().bUseDarkTheme && AfxGetAppSettings().bDarkMenu) {
			CMenuEx::DrawItem(lpDrawItemStruct);
			return;
		}

		__super::OnDrawItem(nIDCtl, lpDrawItemStruct);
		return;
	}

	const int nItem = lpDrawItemStruct->itemID;
	const CRect& rcItem = lpDrawItemStruct->rcItem;
	CRect rcText(rcItem);

	POSITION pos = FindPos(nItem);
	if (!pos || layoutBusy) return;

	const CAppSettings& s = AfxGetAppSettings();
	const auto bSelected = GetCurTab().id==m_nCurPlaybackListId && pos == curPlayList.GetPos();
	const CPlaylistItem& pli = curPlayList.GetAt(pos);

	CDC* pDC = CDC::FromHandle(lpDrawItemStruct->hDC);
	int oldDC = pDC->SaveDC();

	if (!!m_list.GetItemState(nItem, LVIS_SELECTED)) {
		if (s.bUseDarkTheme) {
			GRADIENT_RECT gr = { 0, 1 };
			tvSelected[0].x = rcItem.left; tvSelected[0].y = rcItem.top;
			tvSelected[1].x = rcItem.right; tvSelected[1].y = rcItem.bottom;
			pDC->GradientFill(tvSelected, 2, &gr, 1, GRADIENT_FILL_RECT_V);
			pDC->Draw3dRect(rcItem, m_crAvtiveItem3dRectTopLeft, m_crAvtiveItem3dRectBottomRight);
		}
		else {
			FillRect(pDC->m_hDC, rcItem, CBrush(0x00F1DACC));
			pDC->SetBkColor(0x00F1DACC);
			FrameRect(pDC->m_hDC, rcItem, CBrush(0xC56A31));
		}
	} else {
		if (s.bUseDarkTheme) {
			GRADIENT_RECT gr = { 0, 1 };
			tvNormal[0].x = rcItem.left; tvNormal[0].y = rcItem.top;
			tvNormal[1].x = rcItem.right; tvNormal[1].y = rcItem.bottom;
			pDC->GradientFill(tvNormal, 2, &gr, 1, GRADIENT_FILL_RECT_V);
		}
		else {
			FillRect(pDC->m_hDC, rcItem, CBrush(m_crBackground));
			pDC->SetBkColor(m_crBackground);
		}
	}

	if (s.bUseDarkTheme && m_bDrawDragImage) {
		FillRect(pDC->m_hDC, rcItem, CBrush(m_crDragImage));
		pDC->SetBkColor(m_crDragImage);
	}

	COLORREF textcolor = bSelected ? 0xFF : 0;

	if (s.bUseDarkTheme) {
		textcolor = bSelected ? m_crActiveItem : (!!m_list.GetItemState(nItem, LVIS_SELECTED) ? m_crSelectedItem : m_crNormalItem);
	}

	const bool marked=!!m_list.GetItemState(nItem,LVIS_SELECTED);
	const int ink=bSelected?CAppSettings::PlayingText:marked?CAppSettings::SelectedText:
		ThumbnailHeight()?CAppSettings::ThumbInfo:CAppSettings::ListText;
	textcolor=s.PlaylistColor(ink,textcolor);
	if (pli.m_bInvalid) {
		textcolor |= 0xA0A0A0;
	}

	pDC->SetTextColor(textcolor);
	if(marked && s.playlistColors[CAppSettings::SelectionBorder]>=0 && !ThumbnailHeight())
		DrawPlaylistSelection(*pDC,rcItem);

	if(columnsActive) {
		int order[FIELD_COUNT]={0,1,2,3,4,5,6,7,8};
		m_list.SendMessage(LVM_GETCOLUMNORDERARRAY,columnCount,(LPARAM)order);
		int left=rcItem.left;
		pDC->SetBkMode(TRANSPARENT);
		for(int slot=0;slot<columnCount;++slot) {
			const int i=order[slot];
			if(i<0 || i>=columnCount) continue;
			CRect cell(left,rcItem.top,left+m_list.GetColumnWidth(i),rcItem.bottom);
			left=cell.right;
			cell.DeflateRect(4,0);
			if(cell.Width()<=0) continue;
			CString value=FieldText(pli,columnField[i]);
			pDC->DrawTextW(value,&cell,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
		}
		pDC->RestoreDC(oldDC);
		return;
	}
	CString time = pli.GetLabel(1);
	const int preview = ThumbnailHeight();
	if (preview && m_thumbnails) {
		const int pad = ScaleX(6);
		const int width=ScaleX(ViewWidth());
		const int mid = rcItem.CenterPoint().y;
		CRect box(rcItem.left+pad, mid-preview/2, rcItem.left+pad+width, mid-preview/2+preview);
		const CStringW& path = pli.m_fi.GetPath();
		if (width > 0) {
			if(pli.m_bDirectory) DrawFolder(*pDC,box,pli);
			else { m_thumbnails->Draw(*pDC, box, path); DrawOverlay(*pDC,box,pli); }
			if(m_list.GetItemState(nItem,LVIS_SELECTED)) DrawPlaylistSelection(*pDC,box);
		}
		pDC->SetBkMode(TRANSPARENT);
		const int line = pDC->GetTextExtent(L"Ag",2).cy;
		const int mask=s.playlistInfo;
		std::vector<CString> lines;
		CString title, details;
		if(mask&(1<<COL_NUMBER)) title.Format(L"%u.",pli.manualRank);
		if(mask&(1<<COL_NAME)) {
			if(!title.IsEmpty()) title+=L" ";
			title+=pli.GetLabel();
		}
		if(!title.IsEmpty()) lines.push_back(title);
		if(mask&(1<<COL_FILENAME)) lines.push_back(FieldText(pli,COL_FILENAME));
		for(int field : {COL_TIME,COL_EXT,COL_RES,COL_BYTES}) {
			if(!(mask&(1<<field))) continue;
			CString value=FieldText(pli,field);
			if(value.IsEmpty()) continue;
			if(!details.IsEmpty()) details+=L"   |   ";
			details+=value;
		}
		if(!details.IsEmpty()) lines.push_back(details);
		if(mask&(1<<COL_PATH)) lines.push_back(path);
		const int y=mid-line*(int)lines.size()/2;
		CRect text(box.right+pad,y,rcItem.right-pad,y+line);
		for(auto& value:lines) {
			if(text.Width()>0) pDC->DrawTextW(value,&text,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
			text.OffsetRect(0,line);
			if(!bSelected && !m_list.GetItemState(nItem,LVIS_SELECTED))
				pDC->SetTextColor(s.PlaylistColor(CAppSettings::ThumbInfo,s.bUseDarkTheme ? RGB(168,175,184) : RGB(90,95,101)));
		}
		pDC->RestoreDC(oldDC);
		return;
	}
	if (time.GetLength()) {
		CSize timesize = pDC->GetTextExtent(time);
		if ((3 + timesize.cx + 3) < rcItem.Width() / 2) {
			CRect rc(rcItem);
			rc.left = rc.right - (3 + timesize.cx + 3);
			pDC->DrawTextW(time, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

			rcText.right -= (timesize.cx + 6);
		}
	}

	CString fmt, file;
	fmt.Format(L"%%0%dd. %%s", (int)log10(0.1 + curPlayList.GetCount()) + 1);
	file.Format(fmt, nItem + 1, m_list.GetItemText(nItem, COL_NAME));

	int offset = 0;
	if (GetCurTab().type == PL_EXPLORER) {
		file = m_list.GetItemText(nItem, COL_NAME);
		const int w = rcItem.Height() - 4;

		bool bfsFolder = false;
		if (LastChar(file) == L'<') {
			file = L"[..]";
			bfsFolder = true;
		}
		else if (LastChar(file) == L'>'){
			file.TrimRight(L'>');
			file = L"[" + file + L"]";
			bfsFolder = true;
		}

		HICON hIcon = nullptr;
		if (bfsFolder) { // draw Folder Icon
			hIcon = w > 24 ? m_icons_large[L"_folder_"].get() : m_icons[L"_folder_"].get();
		}
		else { // draw Files Icon
			CString path;
			if (POSITION pos = FindPos(nItem); pos) {
				const CPlaylistItem& pli = curPlayList.GetAt(pos);
				if (pli.m_fi.Valid()) {
					path = pli.m_fi.GetPath();
				}
			}

			auto ext = GetFileExt(path).MakeLower();
			if (ext.IsEmpty() && LastChar(path) == L':') {
				ext = path;
			}

			hIcon = w > 24 ? m_icons_large[ext].get() : m_icons[ext].get();
		}

		DrawIconEx(pDC->m_hDC, rcItem.left + 2, rcItem.top + 2, hIcon, w, w, 0, nullptr, DI_NORMAL);

		offset = rcItem.Height();
	}

	rcText.left += (3 + offset);
	rcText.right -= 6;
	pDC->DrawTextW(file, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

	pDC->RestoreDC(oldDC);
}

BOOL CPlayerPlaylistBar::OnPlayPlay(UINT nID)
{
	m_list.Invalidate();
	return FALSE;
}

void CPlayerPlaylistBar::DropFiles(std::list<CString>& slFiles)
{
	if (GetCurTab().type == PL_EXPLORER) {
		return;
	}

	SetForegroundWindow();
	if(gallery.IsWindowVisible()) gallery.SetFocus(); else m_list.SetFocus();

	m_pMainFrame->ParseDirs(slFiles);

	Append(slFiles, true);
}

void CPlayerPlaylistBar::OnBeginDrag(NMHDR* pNMHDR, LRESULT* pResult)
{
	if (GetCurTab().type == PL_EXPLORER) {
		return;
	}

	ModifyStyle(WS_EX_ACCEPTFILES, 0);

	m_nDragIndex = ((LPNMLISTVIEW)pNMHDR)->iItem;

	UINT nSelected = m_list.GetSelectedCount();
	m_DragIndexes.clear();
	m_DragIndexes.reserve(nSelected);

	int nItem = -1;
	bool valid = false;
	for (UINT i = 0; i < nSelected; i++) {
		nItem = m_list.GetNextItem(nItem, LVNI_SELECTED);
		m_DragIndexes.emplace_back(nItem);
		if (nItem == m_nDragIndex) {
			valid = true;
		}
	}

	if (!valid) {
		ASSERT(0);
		m_DragIndexes.resize(1);
		m_DragIndexes.front() = m_nDragIndex;
	}

	const auto& s = AfxGetAppSettings();

	m_bDrawDragImage = true;
	CPoint p;
	m_pDragImage = m_list.CreateDragImageEx(&p);
	m_bDrawDragImage = false;
	if(!m_pDragImage) { *pResult=0; return; }

	CPoint p2 = ((LPNMLISTVIEW)pNMHDR)->ptAction;

	m_pDragImage->BeginDrag(0, p2 - p);
	m_pDragImage->DragEnter(GetDesktopWindow(), ((LPNMLISTVIEW)pNMHDR)->ptAction);

	m_bDragging = TRUE;
	m_nDropIndex = -1;

	SetCapture();
}

void CPlayerPlaylistBar::OnMouseMove(UINT nFlags, CPoint point)
{
	if(dragTab>=0) {
		if(insertTab>=0 || abs(point.x-tabOrigin.x)>=GetSystemMetrics(SM_CXDRAG)) TrackTab(point);
		return;
	}
	TRACKMOUSEEVENT tme;
	tme.cbSize = sizeof(tme);
	tme.hwndTrack = GetSafeHwnd();
	tme.dwFlags = TME_LEAVE;
	TrackMouseEvent(&tme);

	TDrawBar();

	if (m_bDragging) {
		m_ptDropPoint = point;
		ClientToScreen(&m_ptDropPoint);

		m_pDragImage->DragMove(m_ptDropPoint);
		m_pDragImage->DragShowNolock(FALSE);

		const auto CWnd = WindowFromPoint(m_ptDropPoint);
		if (CWnd && CWnd->GetSafeHwnd() == m_list.GetSafeHwnd()) {
			CWnd->ScreenToClient(&m_ptDropPoint);

			m_pDragImage->DragShowNolock(TRUE);

			int iOverItem = m_list.HitTest(m_ptDropPoint);
			int iTopItem = m_list.GetTopIndex();
			int iBottomItem = m_list.GetBottomIndex();

			if (iOverItem == iTopItem && iTopItem != 0) { // top of list
				SetTimer(1, 100, nullptr);
			} else {
				KillTimer(1);
			}

			if ((iOverItem >= iBottomItem && iBottomItem != (m_list.GetItemCount() - 1))) { // bottom of list
				SetTimer(2, 100, nullptr);
			} else {
				KillTimer(2);
			}
		} else {
			m_pDragImage->DragShowNolock(TRUE);
			KillTimer(1);
			KillTimer(2);
		}
	}

	__super::OnMouseMove(nFlags, point);
}

void CPlayerPlaylistBar::OnTimer(UINT_PTR nIDEvent)
{
	if(nIDEvent==74) {
		KillTimer(74); resizePending=false;
		TCalcLayout(); ResizeListColumn(); TCalcREdit();
		CWnd::Invalidate(FALSE);
		return;
	}
	if(nIDEvent==73) { ScanFolders(); return; }
	if(nIDEvent==71) { CollectMetadata(); return; }
	if(nIDEvent==72) {
		CPoint pt; GetCursorPos(&pt); ScreenToClient(&pt);
		if(pt.x<=m_rcTPage.left+8 || pt.x>=m_rcTPage.right-8) {
			TSetOffset(pt.x<=m_rcTPage.left+8); TCalcLayout(); TrackTab(pt);
		}
		return;
	}
	int iTopItem = m_list.GetTopIndex();
	int iBottomItem = iTopItem + m_list.GetCountPerPage() - 1;

	if (m_bDragging) {
		m_pDragImage->DragShowNolock(FALSE);

		if (nIDEvent == 1) {
			m_list.EnsureVisible(iTopItem - 1, false);
			m_list.UpdateWindow();
			if (m_list.GetTopIndex() == 0) {
				KillTimer(1);
			}
		} else if (nIDEvent == 2) {
			m_list.EnsureVisible(iBottomItem + 1, false);
			m_list.UpdateWindow();
			if (m_list.GetBottomIndex() == (m_list.GetItemCount() - 1)) {
				KillTimer(2);
			}
		}

		m_pDragImage->DragShowNolock(TRUE);
	}

	__super::OnTimer(nIDEvent);
}

void CPlayerPlaylistBar::OnLButtonDblClk(UINT nFlags, CPoint point)
{
	CRect rcBar;
	GetClientRect(&rcBar);

	if (!rcBar.PtInRect(point)) return; // docking is explicit
}

void CPlayerPlaylistBar::OnLButtonDown(UINT nFlags, CPoint point)
{
	CRect rcBar;
	GetClientRect(&rcBar);

	if (!rcBar.PtInRect(point)) return;
	for(int slot=0;slot<3;++slot) {
		if(CommandRect(slot).PtInRect(point)) { ShowCommands(slot); return; }
	}
	if (m_tab_buttons[DOCK].r.PtInRect(point)) { ToggleManualDock(); return; }

	if (m_tab_buttons[MENU].r.PtInRect(point)) {
		TOnMenu();
		return;
	} else if (point.x < m_tab_buttons[MENU].r.left) {
		if (m_tab_buttons[RIGHT].bVisible && m_tab_buttons[RIGHT].r.PtInRect(point)) {
			TSetOffset();
			TCalcLayout();
			TDrawBar();
		} else if (m_tab_buttons[LEFT].bVisible && m_tab_buttons[LEFT].r.PtInRect(point)) {
			TSetOffset(true);
			TCalcLayout();
			TDrawBar();
		} else {
			for (size_t i = 0; i < m_tabs.size(); i++) {
				if (m_tabs[i].r.PtInRect(point)) {
					dragTab=(int)i; tabOrigin=point; SetCapture();
					return;
				}
			}
		}
	}
	if(gallery.IsWindowVisible()) gallery.SetFocus(); else m_list.SetFocus();
}

void CPlayerPlaylistBar::OnLButtonUp(UINT nFlags, CPoint point)
{
	if(dragTab>=0) {
		const int from=dragTab, slot=insertTab;
		ReleaseCapture();
		if(slot>=0) MoveTab(from,slot-(slot>from));
		else if(from<(int)m_tabs.size() && m_tabs[from].r.PtInRect(point) && from!=(int)m_nCurPlayListIndex) {
			SavePlaylist(); curPlayList.m_nFocused_idx=TGetFocusedElement();
			m_nCurPlayListIndex=from; TSelectTab();
		}
		return;
	}
	if (m_bDragging) {
		::ReleaseCapture();

		m_bDragging = FALSE;
		m_pDragImage->DragLeave(GetDesktopWindow());
		m_pDragImage->EndDrag();

		delete m_pDragImage;
		m_pDragImage = nullptr;

		KillTimer(1);
		KillTimer(2);

		CPoint pt(point);
		ClientToScreen(&pt);

		if (WindowFromPoint(pt) == &m_list) {
			DropItemOnList();
		}
	}

	ModifyStyle(0, WS_EX_ACCEPTFILES);

	__super::OnLButtonUp(nFlags, point);
}

void CPlayerPlaylistBar::DropItemOnList()
{
	m_ptDropPoint.y += 10;
	m_nDropIndex = m_list.HitTest(CPoint(10, m_ptDropPoint.y));

	if (m_nDropIndex == m_nDragIndex || m_DragIndexes.empty()) {
		return;
	}
	if (m_nDropIndex < 0) {
		m_nDropIndex = m_list.GetItemCount();
	}

	WCHAR szLabel[MAX_PATH];
	LVITEMW lvi = {};
	lvi.stateMask = LVIS_DROPHILITED | LVIS_FOCUSED | LVIS_SELECTED;
	lvi.pszText = szLabel;
	lvi.cchTextMax = MAX_PATH;

	const int nColumnCount = ((CHeaderCtrl*)m_list.GetDlgItem(0))->GetItemCount();

	int dropIdx = m_nDropIndex;
	// copy dragged items to new positions
	for (const auto& dragIdx : m_DragIndexes) {
		lvi.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_STATE | LVIF_PARAM;
		lvi.iItem = dragIdx;
		lvi.iSubItem = 0;
		m_list.GetItem(&lvi);

		lvi.iItem = dropIdx;
		m_list.InsertItem(&lvi);

		// update m_DragIndexes
		for (auto& idx : m_DragIndexes) {
			if (idx >= dropIdx) {
				idx += 1;
			}
		}

		// copy data from other columns
		for (int col = 1; col < nColumnCount; col++) {
			lvi.mask = LVIF_TEXT;
			wcscpy_s(lvi.pszText, MAX_PATH, (LPCWSTR)(m_list.GetItemText(dragIdx, col)));
			lvi.iSubItem = col;
			m_list.SetItem(&lvi);
		}

		dropIdx++;
	}

	// delete dragged items in old positions
	for (int i = (int)m_DragIndexes.size()-1; i >= 0; --i) {
		m_list.DeleteItem(m_DragIndexes[i]);
	}

	std::vector<CPlaylistItem> pli_tmp;
	pli_tmp.reserve(m_list.GetItemCount());

	UINT id = (UINT)-1;
	for (int i = 0; i < m_list.GetItemCount(); i++) {
		POSITION pos = (POSITION)m_list.GetItemData(i);
		CPlaylistItem& pli = curPlayList.GetAt(pos);
		pli_tmp.emplace_back(pli);
		if (pos == curPlayList.GetPos()) {
			id = pli.m_id;
		}
	}
	curPlayList.RemoveAll();

	for (size_t i = 0; i < pli_tmp.size(); i++) {
		CPlaylistItem& pli = pli_tmp[i];
		curPlayList.AddTail(pli);
		if (pli.m_id == id) {
			curPlayList.SetPos(curPlayList.GetTailPosition());
		}
		m_list.SetItemData((int)i, (DWORD_PTR)curPlayList.GetTailPosition());
	}

	RankRows(true);
	GetCurTab().sort=0;
	UpdateArrow(); TSaveSettings(); SavePlaylist();
	ResizeListColumn();
}

BOOL CPlayerPlaylistBar::OnToolTipNotify(UINT id, NMHDR* pNMHDR, LRESULT* pResult)
{
	TOOLTIPTEXTW* pTTT = (TOOLTIPTEXTW*)pNMHDR;

	if ((HWND)pTTT->lParam != m_list.m_hWnd || !AfxGetAppSettings().bShowPlaylistTooltip) {
		return FALSE;
	}

	const int row = ((pNMHDR->idFrom - 1) >> 10) & 0x3fffff;
	const int col = (pNMHDR->idFrom - 1) & 0x3ff;

	if (row < 0 || row >= curPlayList.GetCount() || (columnsActive && col>=0 && col<columnCount && columnField[col]==COL_TIME)) {
		return FALSE;
	}

	const auto pos=FindPos(row);
	if(!pos || layoutBusy) return FALSE;
	const CPlaylistItem& pli = curPlayList.GetAt(pos);

	static CString strTipText; // static string
	strTipText.Empty();

	strTipText = pli.m_fi.GetPath();
	if (pli.m_bDirectory) {
		strTipText.TrimRight(L"<>");
	}
	for (const auto& fi : pli.m_auds) {
		strTipText += L"\n" + fi.GetPath();
	}

	if (pli.m_type == CPlaylistItem::device) {
		if (pli.m_vinput >= 0) {
			strTipText.AppendFormat(L"\nVideo Input %d", pli.m_vinput);
		}
		if (pli.m_vchannel >= 0) {
			strTipText.AppendFormat(L"\nVideo Channel %d", pli.m_vchannel);
		}
		if (pli.m_ainput >= 0) {
			strTipText.AppendFormat(L"\nAudio Input %d", pli.m_ainput);
		}
	} else {
		if (PathIsURLW(strTipText)) {
			EllipsisURL(strTipText, 300);
		} else {
			EllipsisPath(strTipText, 300);
		}
	}

	::SendMessageW(pNMHDR->hwndFrom, TTM_SETMAXTIPWIDTH, 0, (LPARAM)(INT)800);

	static auto wndStyle = ::GetWindowLongPtrW(pNMHDR->hwndFrom, GWL_STYLE);
	if ((wndStyle & TTS_NOPREFIX) == 0) {
		wndStyle |= TTS_NOPREFIX;
		::SetWindowLongPtrW(pNMHDR->hwndFrom, GWL_STYLE, wndStyle);
	}

	pTTT->lpszText = (LPWSTR)strTipText.GetString();

	*pResult = 0;

	return TRUE;
}

void CPlayerPlaylistBar::OnContextMenu(CWnd* /*pWnd*/, CPoint p)
{
	if (bTMenuPopup) {
		return;
	}

	CRect rcBar;
	GetClientRect(&rcBar);
	rcBar.bottom = rcBar.top + m_rcTPage.Height() + 2;

	CPoint pt;
	GetCursorPos(&pt);
	ScreenToClient(&pt);

	if (rcBar.PtInRect(pt)) {
		if (m_tab_buttons[DOCK].r.PtInRect(pt)) { SelectManualDock(p); return; }
		TOnMenu(true);
		return;
	}
	//else if (WindowFromPoint(pt) == &m_list) {
	//
	//}

	if (p.x == -1 && p.y == -1 && m_list.GetSelectedCount()) {
		// hack for the menu invoked with the VK_APPS key
		POSITION pos = m_list.GetFirstSelectedItemPosition();
		int nItem = m_list.GetNextSelectedItem(pos);
		RECT r;
		if (m_list.GetItemRect(nItem, &r, LVIR_LABEL)) {
			p.x = r.left;
			p.y = r.bottom;
			m_list.ClientToScreen(&p);
		}
	}

	auto& curTab = GetCurTab();

	LVHITTESTINFO lvhti;
	lvhti.pt = p;
	m_list.ScreenToClient(&lvhti.pt);
	m_list.SubItemHitTest(&lvhti);
	if(gallery.GetSafeHwnd() && gallery.IsWindowVisible()) {
		CPoint local=p; gallery.ScreenToClient(&local);
		int hit=gallery.Hit(local);
		lvhti.iItem=hit>=0 && gallery.tiles[hit].tab==displayedTab ? gallery.tiles[hit].row : -1;
		lvhti.flags=lvhti.iItem>=0 ? LVHT_ONITEMLABEL : LVHT_NOWHERE;
		if(!CombinedSearch() && lvhti.iItem>=0 && !m_list.GetItemState(lvhti.iItem,LVIS_SELECTED)) gallery.Choose(hit,false);
	}

	POSITION pos = FindPos(lvhti.iItem);

	ItemType item_type = IT_NONE;
	CString sCurrentPath;

	if (pos) {
		CPlaylistItem& pli = curPlayList.GetAt(pos);
		if (pli.m_fi.Valid()) {
			sCurrentPath = pli.m_fi.GetPath();

			if (curTab.type == PL_EXPLORER) {
				item_type = (ItemType)TGetPathType(sCurrentPath);
			}
			else if (::PathIsURLW(sCurrentPath)) {
				item_type = IT_URL;
			}
			else if (sCurrentPath == L"pipe://stdin") {
				item_type = IT_PIPE;
			}
			else if (::PathFileExistsW(sCurrentPath)) {
				item_type = IT_FILE;
			}
		}
	}
	const bool bOnItem = !!(lvhti.flags & LVHT_ONITEM);

	CMenu m;
	m.CreatePopupMenu();

	enum operation {
		M_OPEN = 1,
		M_ADD,
		M_REMOVE,
		M_CLEAR,
		M_REMOVEMISSINGFILES,
		M_TOCLIPBOARD,
		M_FROMCLIPBOARD,
		M_SAVEAS,
		M_SORTBYNAME,
		M_SORTBYPATH,
		M_SORTBYDATE,
		M_SORTBYDATECREATED,
		M_SORTBYSIZE,
		M_SORTREVERSE,
		M_RANDOMIZE,
		M_SORTBYID, // restore
		M_SHUFFLE,
		M_REFRESH,
		M_OPENFOLDER,
		M_MEDIAINFO,
		M_SHOWTOOLTIP,
		M_SHOWSEARCHBAR,
		M_HIDEFULLSCREEN,
		M_NEXTONERROR,
		M_SKIPINVALID,
		M_DURATION,
		M_VIEW_FIRST,
		M_VIEW_SETTINGS=50, M_HEADER, M_ASC, M_DESC, M_DUPLICATES=55, M_SORT_FIRST=60, M_COLUMN_FIRST=70
	};

	CAppSettings& s = AfxGetAppSettings();

	m.AppendMenuW(MF_STRING | (bOnItem ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_OPEN, ResStr(IDS_PLAYLIST_OPEN) + L"\tEnter");
	if (curTab.type == PL_BASIC) {
		m.AppendMenuW(MF_STRING | MF_ENABLED, M_ADD, ResStr(IDS_PLAYLIST_ADD));
		m.AppendMenuW(MF_STRING | (bOnItem && !CombinedSearch() ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_REMOVE, ResStr(IDS_PLAYLIST_REMOVE) + L"\tDelete");
		m.AppendMenuW(MF_SEPARATOR);
		m.AppendMenuW(MF_STRING | (curPlayList.GetCount() ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_CLEAR, ResStr(IDS_PLAYLIST_CLEAR));
		m.AppendMenuW(MF_STRING | (curPlayList.GetCount() ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_REMOVEMISSINGFILES, ResStr(IDS_PLAYLIST_REMOVEMISSINGFILES));
		m.AppendMenuW(MF_STRING | (curPlayList.GetCount()>1 && !CombinedSearch() ? MF_ENABLED : MF_GRAYED), M_DUPLICATES, L"Remove Duplicates");
		m.AppendMenuW(MF_SEPARATOR);
	}
	m.AppendMenuW(MF_STRING | ((CombinedSearch() ? !gallery.results.empty() : m_list.GetSelectedCount()!=0) ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_TOCLIPBOARD, ResStr(IDS_PLAYLIST_COPYTOCLIPBOARD) + L"\tCtrl+C");
	if (curTab.type == PL_EXPLORER && !curTab.Folder()) {
		const bool bReverse = !!(curTab.sort >> 8);
		const auto sort = (SORT)(curTab.sort & 0xF);

		m.AppendMenuW(MF_SEPARATOR);
		CMenu submenu2;
		submenu2.CreatePopupMenu();
		submenu2.AppendMenuW(MF_STRING | MF_ENABLED | (sort == SORT::NAME ? (MFT_RADIOCHECK | MFS_CHECKED) : 0), M_SORTBYNAME, ResStr(IDS_PLAYLIST_SORTBYNAME));
		submenu2.AppendMenuW(MF_STRING | MF_ENABLED | (sort == SORT::DATE ? (MFT_RADIOCHECK | MFS_CHECKED) : 0), M_SORTBYDATE, ResStr(IDS_PLAYLIST_SORTBYDATE));
		submenu2.AppendMenuW(MF_STRING | MF_ENABLED | (sort == SORT::DATE_CREATED ? (MFT_RADIOCHECK | MFS_CHECKED) : 0), M_SORTBYDATECREATED, ResStr(IDS_PLAYLIST_SORTBYDATECREATED));
		submenu2.AppendMenuW(MF_STRING | MF_ENABLED | (sort == SORT::SIZE ? (MFT_RADIOCHECK | MFS_CHECKED) : 0), M_SORTBYSIZE, ResStr(IDS_PLAYLIST_SORTBYSIZE));
		submenu2.AppendMenuW(MF_SEPARATOR);
		submenu2.AppendMenuW(MF_STRING | MF_ENABLED | (bReverse ? MF_CHECKED : MF_UNCHECKED), M_SORTREVERSE, ResStr(IDS_PLAYLIST_SORTREVERSE));
		m.AppendMenuW(MF_STRING | MF_POPUP | (curPlayList.GetCount() ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), (UINT_PTR)submenu2.Detach(), ResStr(IDS_PLAYLIST_SORT));
		m.AppendMenuW(MF_SEPARATOR);

		m.AppendMenuW(MF_STRING | MF_ENABLED, M_REFRESH, ResStr(IDS_PLAYLIST_EXPLORER_REFRESH));
		m.AppendMenuW(MF_SEPARATOR);
		m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bShufflePlaylistItems ? MF_CHECKED : MF_UNCHECKED), M_SHUFFLE, ResStr(IDS_PLAYLIST_SHUFFLE));
		m.AppendMenuW(MF_SEPARATOR);
	}
	else {
		if(!ReadOnlyTab()) {
		m.AppendMenuW(MF_STRING | ((::IsClipboardFormatAvailable(CF_UNICODETEXT) || ::IsClipboardFormatAvailable(CF_HDROP)) ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_FROMCLIPBOARD, ResStr(IDS_PLAYLIST_PASTEFROMCLIPBOARD) + L"\tCtrl+V");
		m.AppendMenuW(MF_STRING | (curPlayList.GetCount() ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_SAVEAS, ResStr(IDS_PLAYLIST_SAVEAS));
		}
		m.AppendMenuW(MF_SEPARATOR);
		CMenu submenu2;
		submenu2.CreatePopupMenu();
		const int order=CombinedSearch()?combinedSort:curTab.sort;
		const int current=order ? order&255 : COL_NUMBER;
		for(int i : {COL_NUMBER,COL_NAME,COL_FILENAME,COL_EXT,COL_TIME,COL_RES,COL_BYTES,COL_PATH}) {
			submenu2.AppendMenuW(MF_STRING|(current==i?MF_CHECKED:0),M_SORT_FIRST+i,
				i==COL_NUMBER?L"Playlist Number (Original Order)":fieldNames[i]);
		}
		submenu2.AppendMenuW(MF_STRING|(current==SORT_ORIENTATION?MF_CHECKED:0),M_SORT_FIRST+SORT_ORIENTATION,L"Orientation");
		if(CombinedSearch()) submenu2.AppendMenuW(MF_STRING|(current==FIELD_COUNT?MF_CHECKED:0),
			M_SORT_FIRST+FIELD_COUNT,L"Source playlist");
		submenu2.AppendMenuW(MF_SEPARATOR);
		submenu2.AppendMenuW(MF_STRING|(order&256?0:MF_CHECKED),M_ASC,L"Ascending");
		submenu2.AppendMenuW(MF_STRING|(order&256?MF_CHECKED:0),M_DESC,L"Descending");
		m.AppendMenuW(MF_POPUP,(UINT_PTR)submenu2.Detach(),L"Sort By");
		if(!ReadOnlyTab()) m.AppendMenuW(MF_STRING | (curPlayList.GetCount() ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_RANDOMIZE, ResStr(IDS_PLAYLIST_RANDOMIZE));
		m.AppendMenuW(MF_STRING | (curPlayList.GetCount() ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_SORTBYID, ResStr(IDS_PLAYLIST_RESTORE));
		m.AppendMenuW(MF_SEPARATOR);
		m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bShufflePlaylistItems ? MF_CHECKED : MF_UNCHECKED), M_SHUFFLE, ResStr(IDS_PLAYLIST_SHUFFLE));
		m.AppendMenuW(MF_SEPARATOR);
	}
	m.AppendMenuW(MF_STRING | (bOnItem && item_type == IT_FILE ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)), M_MEDIAINFO, L"MediaInfo");
	if (item_type == IT_FILE) {
		m.AppendMenuW(MF_STRING | MF_ENABLED, M_OPENFOLDER, ResStr(IDS_PLAYLIST_OPENFOLDER));
	}
	m.AppendMenuW(MF_SEPARATOR);
	if (curTab.Browser()) {
		CMenu views;
		views.CreatePopupMenu();
		for (int i = 0; i < int(_countof(ViewNames)); ++i) {
			views.AppendMenuW(MF_STRING | (s.playlistView == i ? MFT_RADIOCHECK | MFS_CHECKED : 0),
				M_VIEW_FIRST+i, ViewNames[i]);
		}
		views.AppendMenuW(MF_SEPARATOR);
		auto option=[&](CMenu& menu,int id,LPCWSTR name,bool checked) {
			menu.AppendMenuW(MF_STRING|(checked?MF_CHECKED:0),id,name);
		};
		option(views,100,L"Thumbnail Only",s.playlistView && (displayFlags&Only));
		CMenu layouts,overlays;
		layouts.CreatePopupMenu(); overlays.CreatePopupMenu();
		option(layouts,101,L"Vertical List",galleryLayout==0);
		option(layouts,102,L"Horizontal Strip",galleryLayout==1);
		option(layouts,103,L"Justified Grid",galleryLayout==2);
		views.AppendMenuW(MF_POPUP,(UINT_PTR)layouts.Detach(),L"Thumbnail Layout");
		option(views,104,L"Uniform Width (Vertical List)",displayFlags&Uniform);
		option(overlays,105,L"Playlist Number",displayFlags&Number);
		option(overlays,106,L"Resolution",displayFlags&Resolution);
		option(overlays,107,L"Filename",displayFlags&Filename);
		option(overlays,108,L"Include File Extension",displayFlags&Extension);
		option(overlays,109,L"Duration",displayFlags&Duration);
		views.AppendMenuW(MF_POPUP,(UINT_PTR)overlays.Detach(),L"Thumbnail Overlays");
		views.AppendMenuW(MF_STRING,M_VIEW_SETTINGS,L"Appearance & Thumbnails...");
		m.AppendMenuW(MF_POPUP, (UINT_PTR)views.Detach(), L"Playlist View");
		if(columnsActive) {
			CMenu columns; columns.CreatePopupMenu();
			columns.AppendMenuW(MF_STRING|(s.playlistHeader?MF_CHECKED:0),M_HEADER,L"Show Header");
			columns.AppendMenuW(MF_SEPARATOR);
			for(int i=0;i<FIELD_COUNT;++i)
				columns.AppendMenuW(MF_STRING|((s.playlistColumns&(1<<i))?MF_CHECKED:0)|
					(s.playlistColumns==(1<<i)?MF_GRAYED:0),M_COLUMN_FIRST+i,fieldNames[i]);
			m.AppendMenuW(MF_POPUP,(UINT_PTR)columns.Detach(),L"Columns");
		}
	}
	m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bShowPlaylistTooltip ? MF_CHECKED : MF_UNCHECKED), M_SHOWTOOLTIP, ResStr(IDS_PLAYLIST_SHOWTOOLTIP));
	CMenu modes;
	modes.CreatePopupMenu();
	modes.AppendMenuW(MF_STRING|(!filteredTabs?MF_CHECKED:0),110,L"Combined Results");
	modes.AppendMenuW(MF_STRING|(filteredTabs?MF_CHECKED:0),111,L"Filtered Tabs");
	m.AppendMenuW(MF_POPUP,(UINT_PTR)modes.Detach(),L"Search Across All Playlist Tabs");
	m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bShowPlaylistSearchBar ? MF_CHECKED : MF_UNCHECKED), M_SHOWSEARCHBAR, ResStr(IDS_PLAYLIST_SHOWSEARCHBAR));
	m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bHidePlaylistFullScreen ? MF_CHECKED : MF_UNCHECKED), M_HIDEFULLSCREEN, ResStr(IDS_PLAYLIST_HIDEFS));
	m.AppendMenuW(MF_SEPARATOR);
	m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bPlaylistNextOnError ? MF_CHECKED : MF_UNCHECKED), M_NEXTONERROR, ResStr(IDS_PLAYLIST_NEXTONERROR));
	m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bPlaylistSkipInvalid ? MF_CHECKED : MF_UNCHECKED), M_SKIPINVALID, ResStr(IDS_PLAYLIST_SKIPINVALID));

	if (curTab.type == PL_BASIC) {
		m.AppendMenuW(MF_SEPARATOR);
		m.AppendMenuW(MF_STRING | MF_ENABLED | (s.bPlaylistDetermineDuration ? MF_CHECKED : MF_UNCHECKED), M_DURATION, ResStr(IDS_PLAYLIST_DETERMINEDURATION));
	}

	if(ReadOnlyTab()) {
		CMenu folder; folder.CreatePopupMenu();
		folder.AppendMenuW(MF_STRING,ID_FOLDER_REFRESH,L"Refresh");
		folder.AppendMenuW(MF_STRING,ID_FOLDER_UP,L"Parent folder");
		folder.AppendMenuW(MF_STRING,ID_FOLDER_ROOT,L"Return to root");
		folder.AppendMenuW(MF_STRING,59018,L"Open folder in Windows Explorer");
		folder.AppendMenuW(MF_SEPARATOR);
		const wchar_t* options[]={L"Show folders",L"Include files from subfolders",L"Automatically refresh",
			L"Supported media only",L"Folders first",L"Hide empty folders",L"Remember last directory"};
		for(int i=0;i<7;++i) folder.AppendMenuW(MF_STRING|((curTab.folderFlags&(1<<i))?MF_CHECKED:0),59010+i,options[i]);
		m.AppendMenuW(MF_POPUP,(UINT_PTR)folder.Detach(),L"Folder");
	}
	AttachWindowMenu(m);
	m_pMainFrame->SetColorMenu(m);

	bTMenuPopup=true;
	int nID = (int)m.TrackPopupMenu(TPM_LEFTBUTTON | TPM_RETURNCMD, p.x, p.y, this);
	bTMenuPopup=false;
	if(ReadOnlyTab()) {
		if(nID>=ID_FOLDER_REFRESH && nID<=ID_FOLDER_ROOT) { FolderCommand(nID); return; }
		if(nID==59018) { ::ShellExecuteW(m_hWnd,L"explore",curTab.location,nullptr,nullptr,SW_SHOWNORMAL); return; }
		if(nID>=59010 && nID<=59016) {
			curTab.folderFlags^=1<<(nID-59010);
			TSaveSettings();
			FolderCommand(ID_FOLDER_REFRESH);
			return;
		}
		if(nID==M_REMOVE || nID==M_CLEAR || nID==M_FROMCLIPBOARD || nID==M_RANDOMIZE ||
			nID==M_SAVEAS || nID==M_REMOVEMISSINGFILES) return;
	}
	if((nID>=ID_PLWIN_DOCK && nID<=ID_PLWIN_OPAQUE) ||
		(nID>=ID_PLSMENU_POSITION_LEFT && nID<=ID_PLSMENU_POSITION_BOTTOM)) {
		WindowCommand(nID);
		return;
	}
	if(nID>=100 && nID<=111) {
		if(nID>=110) {
			filteredTabs=nID==111;
			SavePresentation();
			m_pMainFrame->SyncPlaylistDockPreferences();
			SearchChanged();
			return;
		}
		if(nID==100) {
			if(!s.playlistView) displayFlags|=Only;
			else displayFlags^=Only;
		}
		else if(nID<=103) { galleryLayout=nID-101; }
		else displayFlags^=1<<(nID-103);
		SavePresentation();
		gallery.offset=0;
		if(!s.playlistView && (galleryLayout || (displayFlags&(Only|Uniform)))) SetPlaylistView(2);
		else ApplyPlaylistView();
		return;
	}
	if(nID==M_VIEW_SETTINGS) { m_pMainFrame->ShowOptions(IDD_PREF_PLAYLIST_APPEARANCE); return; }
	if(nID==M_HEADER || (nID>=M_COLUMN_FIRST && nID<M_COLUMN_FIRST+FIELD_COUNT)) {
		if(nID==M_HEADER) s.playlistHeader=!s.playlistHeader;
		else s.playlistColumns^=1<<(nID-M_COLUMN_FIRST);
		ApplyPlaylistView(); return;
	}
	// A combined search owns its presentation order, never the source rows.
	if(CombinedSearch() && ((nID>=M_SORT_FIRST && nID<=M_SORT_FIRST+FIELD_COUNT) ||
			nID==M_ASC || nID==M_DESC || nID==M_SORTBYID)) {
		const int field=nID>=M_SORT_FIRST ? nID-M_SORT_FIRST : (combinedSort?combinedSort&255:COL_NUMBER);
		int direction=nID==M_DESC?256:nID==M_ASC?0:combinedSort&256;
		combinedSort=nID==M_SORTBYID?0:512|field|direction;
		SearchChanged();
		return;
	}
	if(!CombinedSearch() && nID==M_SORT_FIRST+SORT_ORIENTATION) {
		SortRows(SORT_ORIENTATION); return;
	}
	if(nID>=M_SORT_FIRST && nID<M_SORT_FIRST+FIELD_COUNT) {
		const int field=nID-M_SORT_FIRST;
		SortRows(field | (field==COL_NUMBER?0:curTab.sort&256)); return;
	}
	if(nID==M_ASC || nID==M_DESC) {
		SortRows((curTab.sort ? curTab.sort&255 : COL_NUMBER) | (nID==M_DESC?256:0)); return;
	}

	if (nID >= M_VIEW_FIRST && nID < M_VIEW_FIRST + int(_countof(ViewNames))) {
		SetPlaylistView(nID - M_VIEW_FIRST);
		return;
	}

	switch (nID) {
		case M_OPEN:
			if (!TNavigate()) {
				curPlayList.SetPos(pos);
				m_list.Invalidate();
				m_pMainFrame->OpenCurPlaylistItem();
			}
			break;
		case M_ADD:
			if (curTab.type == PL_BASIC) {
				if (m_pMainFrame->GetPlaybackMode() == PM_CAPTURE) {
					m_pMainFrame->AddCurDevToPlaylist();
					curPlayList.SetPos(curPlayList.GetTailPosition());
				} else {
					CString filter;
					std::vector<CString> mask;
					s.m_Formats.GetFilter(filter, mask);

					DWORD dwFlags = OFN_EXPLORER | OFN_ENABLESIZING | OFN_HIDEREADONLY | OFN_ALLOWMULTISELECT | OFN_ENABLEINCLUDENOTIFY | OFN_NOCHANGEDIR;
					if (!s.bKeepHistory) {
						dwFlags |= OFN_DONTADDTORECENT;
					}

					COpenFileDialog fd(nullptr, nullptr, dwFlags, filter, this);
					if (fd.DoModal() == IDOK) {
						std::list<CString> fns;
						fd.GetFilePaths(fns);

						Append(fns, fns.size() > 1, nullptr);
					}
				}
			}
			break;
		case M_REMOVE:
			RemoveSelected();
			break;
		case M_CLEAR:
			if (curTab.type == PL_BASIC) {
				if (Empty()) {
					CloseMedia();
				}
			}
			break;
		case M_DUPLICATES: RemoveDuplicates(); break;
		case M_REMOVEMISSINGFILES:
			RemoveMissingFiles();
			break;
		case M_SORTBYID:
			if (curTab.Browser()) {
				SortRows(COL_NUMBER);
			}
			break;
		case M_SORTBYNAME:
			if (curTab.type == PL_EXPLORER) {
				const auto sort = (SORT)(curTab.sort & 0xF);
				if (sort != SORT::NAME) {
					const auto bReverse = curTab.sort >> 8;
					curTab.sort = (bReverse << 8) | SORT::NAME;
					TSaveSettings();
					TFillPlaylist();
				}
			}
			else { // (curTab.type == PL_BASIC)
				curPlayList.SortByName();
				SetupList();
				SavePlaylist();
				EnsureVisible(curPlayList.GetPos(), true);
			}
			break;
		case M_SORTBYPATH:
			if (curTab.type == PL_BASIC) {
				curPlayList.SortByPath();
				SetupList();
				SavePlaylist();
				EnsureVisible(curPlayList.GetPos(), true);
			}
			break;
		case M_SORTBYDATE:
			if (curTab.type == PL_EXPLORER) {
				const auto sort = (SORT)(curTab.sort & 0xF);
				if (sort != SORT::DATE) {
					const auto bReverse = curTab.sort >> 8;
					curTab.sort = (bReverse << 8) | SORT::DATE;
					TSaveSettings();
					TFillPlaylist();
				}
			}
			break;
		case M_SORTBYDATECREATED:
			if (curTab.type == PL_EXPLORER) {
				const auto sort = (SORT)(curTab.sort & 0xF);
				if (sort != SORT::DATE_CREATED) {
					const auto bReverse = curTab.sort >> 8;
					curTab.sort = (bReverse << 8) | SORT::DATE_CREATED;
					TSaveSettings();
					TFillPlaylist();
				}
			}
			break;
		case M_SORTBYSIZE:
			if (curTab.type == PL_EXPLORER) {
				const auto sort = (SORT)(curTab.sort & 0xF);
				if (sort != SORT::SIZE) {
					const auto bReverse = curTab.sort >> 8;
					curTab.sort = (bReverse << 8) | SORT::SIZE;
					TSaveSettings();
					TFillPlaylist();
				}
			}
			break;
		case M_SORTREVERSE:
			if (curTab.type == PL_EXPLORER) {
				const auto bReverse = curTab.sort >> 8;
				const auto sort = (SORT)(curTab.sort & 0xF);
				curTab.sort = (!bReverse << 8) | sort;
				TSaveSettings();
				TFillPlaylist();
			}
			else { // (curTab.type == PL_BASIC)
				curPlayList.ReverseSort();
				SetupList();
				SavePlaylist();
				EnsureVisible(curPlayList.GetPos(), true);
			}
			break;
		case M_RANDOMIZE:
			if (curTab.type == PL_BASIC) {
				Randomize();
			}
			break;
		case M_TOCLIPBOARD:
			CopyToClipboard();
			break;
		case M_FROMCLIPBOARD:
			PasteFromClipboard();
			break;
		case M_SAVEAS: {
			if (curTab.type == PL_BASIC) {
				CSaveTextFileDialog fd(
					CP_UTF8, nullptr, nullptr,
					L"MPC-BE playlist (*.mpcpl)|*.mpcpl|Playlist (*.pls)|*.pls|Winamp playlist (*.m3u)|*.m3u|Windows Media playlist (*.asx)|*.asx||",
					this);

				fd.m_ofn.lpstrInitialDir = s.strLastSavedPlaylistDir;
				if (fd.DoModal() != IDOK) {
					break;
				}

				UINT encoding = fd.GetEncoding();
				if (encoding == CP_ASCII) {
					encoding = CP_ACP;
				}

				int idx = fd.m_pOFN->nFilterIndex;

				CStringW path(fd.GetPathName());
				CStringW base = GetFolderPath(path);
				s.strLastSavedPlaylistDir = GetAddSlash(base);

				if (GetFileExt(path).IsEmpty()) {
					switch (idx) {
					case 1:
						path.Append(L".mpcpl");
						break;
					case 2:
						path.Append(L".pls");
						break;
					case 3:
						path.Append(L".m3u");
						break;
					case 4:
						path.Append(L".asx");
						break;
					default:
						break;
					}
				}

				bool fRemovePath = true;

				pos = curPlayList.GetHeadPosition();
				while (pos && fRemovePath) {
					CPlaylistItem& pli = curPlayList.GetNext(pos);

					if (pli.m_type != CPlaylistItem::file) {
						fRemovePath = false;
					} else {
						{
							CStringW fpath = GetFolderPath(pli.m_fi);
							if (base != fpath) {
								fRemovePath = false;
							}
						}
						auto it_a = pli.m_auds.begin();
						while (it_a != pli.m_auds.end() && fRemovePath) {
							CStringW apath = GetFolderPath(*it_a++);
							if (base != apath) {
								fRemovePath = false;
							}
						}
						auto it_s = pli.m_subs.begin();
						while (it_s != pli.m_subs.end() && fRemovePath) {
							CStringW spath = GetFolderPath(*it_s++);
							if (base != spath) {
								fRemovePath = false;
							}
						}
					}
				}

				if (idx == 1) {
					SaveMPCPlayList(path, encoding, fRemovePath);
					break;
				}

				CTextFile f;
				if (!f.Save(path, encoding)) {
					break;
				}

				if (idx == 2) {
					f.WriteString(L"[playlist]\n");
				} else if (idx == 3) {
					f.WriteString(L"#EXTM3U\n");
				} else if (idx == 4) {
					f.WriteString(L"<ASX version = \"3.0\">\n");
				}

				pos = curPlayList.GetHeadPosition();
				CString str;
				int i;
				for (i = 0; pos; i++) {
					CPlaylistItem& pli = curPlayList.GetNext(pos);

					if (pli.m_type != CPlaylistItem::file) {
						continue;
					}

					CString fn = pli.m_fi;

					//if (fRemovePath) {
					//	fn = GetFileOnly(fn);
					//}
					LPCWSTR labelstr = (pli.m_label.GetLength() && !pli.m_autolabel) ? pli.m_label.GetString() : L"";

					switch (idx) {
					case 2:
						str.Format(L"File%d=%s\n", i + 1, fn.GetString());
						if (labelstr[0]) {
							str.AppendFormat(L"Title%d=%s\n", i + 1, labelstr);
						}
						if (pli.m_duration > 0) {
							str.AppendFormat(L"Length%d=%I64d\n", i + 1, (pli.m_duration + UNITS / 2) / UNITS);
						}
						break;
					case 3:
						str.Empty();
						if (labelstr[0] || pli.m_duration > 0) {
							str.AppendFormat(L"#EXTINF:%I64d,%s\n",
								pli.m_duration > 0 ? (pli.m_duration + UNITS / 2) / UNITS : -1LL,
								labelstr);
						}
						str.AppendFormat(L"%s\n", fn.GetString());
						break;
					case 4:
						str = L"<Entry>";
						if (labelstr[0]) {
							str.AppendFormat(L"<title>%s</title>", labelstr);
						}
						str.AppendFormat(L"<Ref href = \"%s\"/>", fn.GetString());
						str.Append(L"</Entry>\n");
						break;
					default:
						break;
					}
					f.WriteString(str.GetString());
				}

				if (idx == 2) {
					str.Format(L"NumberOfEntries=%d\n", i);
					f.WriteString(str.GetString());
					f.WriteString(L"Version=2\n");
				} else if (idx == 4) {
					f.WriteString(L"</ASX>\n");
				}
			}
		}
		break;
		case M_SHUFFLE:
			AfxGetMainFrame()->SetPlaylistShuffle(!s.bShufflePlaylistItems);
			break;
		case M_REFRESH:
			if (curTab.type == PL_EXPLORER) {
				CString selected_path;
				const auto focusedElement = TGetFocusedElement();
				POSITION pos = curPlayList.FindIndex(focusedElement);
				if (pos) {
					selected_path = curPlayList.GetAt(pos).m_fi.GetPath();
				}

				auto path = curPlayList.GetHead().m_fi.GetPath();
				if (LastChar(path) == L'<') {
					path.TrimRight(L'<');
					curPlayList.RemoveAll();
					if (::PathFileExistsW(path)) {
						TParseFolder(path);
					} else {
						TParseFolder(L".\\");
					}
				} else {
					curPlayList.RemoveAll();
					TParseFolder(L".\\");
				}

				Refresh();

				if (!SelectFileInPlaylist(selected_path)) {
					EnsureVisible(curPlayList.GetHeadPosition());
				}
			}
			break;
		case M_MEDIAINFO:
			{
				const auto nID = s.nLastFileInfoPage;
				s.nLastFileInfoPage = IDD_FILEMEDIAINFO;
				std::list<CString> files = { sCurrentPath };
				CPPageFileInfoSheet fileInfo(files, m_pMainFrame, m_pMainFrame, true);
				fileInfo.DoModal();
				s.nLastFileInfoPage = nID;
			}
			break;
		case M_OPENFOLDER:
			ShellExecuteW(nullptr, nullptr, L"explorer.exe", L"/select,\"" + sCurrentPath + L"\"", nullptr, SW_SHOWNORMAL);
			break;
		case M_SHOWTOOLTIP:
			SetPlaylistDisplayOptions(!s.bShowPlaylistTooltip, s.bShowPlaylistSearchBar);
			break;
		case M_SHOWSEARCHBAR:
			SetPlaylistDisplayOptions(s.bShowPlaylistTooltip, !s.bShowPlaylistSearchBar);
			break;
		case M_HIDEFULLSCREEN:
			SetHideInFullscreen(!s.bHidePlaylistFullScreen);
			break;
		case M_NEXTONERROR:
			SetPlaylistNavigationOptions(!s.bPlaylistNextOnError, s.bPlaylistSkipInvalid, s.bPlaylistDetermineDuration);
			break;
		case M_SKIPINVALID:
			SetPlaylistNavigationOptions(s.bPlaylistNextOnError, !s.bPlaylistSkipInvalid, s.bPlaylistDetermineDuration);
			break;
		case M_DURATION:
			SetPlaylistNavigationOptions(s.bPlaylistNextOnError, s.bPlaylistSkipInvalid, !s.bPlaylistDetermineDuration);
			break;
	}
}

void CPlayerPlaylistBar::OnLvnBeginlabeleditList(NMHDR* pNMHDR, LRESULT* pResult)
{
	if(ReadOnlyTab()) { *pResult=TRUE; return; }
	auto hwnd = (HWND)m_list.SendMessage(LVM_GETEDITCONTROL);
	if (::IsWindow(hwnd)) {
		m_bEdit = true;
	}
}

void CPlayerPlaylistBar::OnLvnEndlabeleditList(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMLVDISPINFO* pDispInfo = reinterpret_cast<NMLVDISPINFO*>(pNMHDR);
	if(ReadOnlyTab()) { *pResult=FALSE; return; }

	if (pDispInfo->item.iItem >= 0 && pDispInfo->item.pszText) {
		auto pos=FindPos(pDispInfo->item.iItem);
		if(!pos) { m_bEdit=false; *pResult=0; return; }
		CPlaylistItem& pli = curPlayList.GetAt(pos);
		pli.m_label = pDispInfo->item.pszText;
		pli.m_autolabel = false;
		m_list.SetItemText(pDispInfo->item.iItem, 0, pDispInfo->item.pszText);
	}
	m_bEdit = false;

	*pResult = 0;
}

void CPlayerPlaylistBar::OnMeasureItem(int nIDCtl, LPMEASUREITEMSTRUCT lpMeasureItemStruct)
{
	if (!nIDCtl && lpMeasureItemStruct->CtlType == ODT_MENU && AfxGetAppSettings().bUseDarkTheme && AfxGetAppSettings().bDarkMenu) {
		CMenuEx::MeasureItem(lpMeasureItemStruct);
		return;
	}

	__super::OnMeasureItem(nIDCtl, lpMeasureItemStruct);
}

void CPlayerPlaylistBar::OnSetFocus(CWnd* pOldWnd)
{
	__super::OnSetFocus(pOldWnd);

	if (IsWindow(m_list.GetSafeHwnd())) {
		if(gallery.IsWindowVisible()) gallery.SetFocus(); else m_list.SetFocus();
	}
}

void CPlayerPlaylistBar::RemoveDuplicates()
{
	if(GetCurTab().type!=PL_BASIC || ReadOnlyTab() || CombinedSearch()) return;
	// Exact cached duration and case-insensitive filename; no disk deletion.
	// Preserve the current item and entries with distinct attached tracks.
	std::set<std::pair<std::wstring,REFERENCE_TIME>> seen;
	auto key=[](const CPlaylistItem& item) {
		CString name=GetFileName(item.m_fi.GetPath()); name.MakeLower();
		return std::make_pair(std::wstring(name.GetString()),item.m_duration);
	};
	auto eligible=[](const CPlaylistItem& item) {
		return item.m_type==CPlaylistItem::file && !item.m_bDirectory && item.m_fi.Valid() && item.m_duration>0 && item.m_auds.empty() && item.m_subs.empty() && !::PathIsURLW(item.m_fi.GetPath());
	};
	const auto current=curPlayList.GetPos();
	if(current && eligible(curPlayList.GetAt(current))) seen.insert(key(curPlayList.GetAt(current)));
	std::vector<int> duplicates;
	for(int row=0;row<m_list.GetItemCount();++row) {
		auto pos=FindPos(row);
		if(!pos || pos==current) continue;
		const auto& item=curPlayList.GetAt(pos);
		if(eligible(item) && !seen.insert(key(item)).second) duplicates.push_back(row);
	}
	Remove(duplicates);
}

CRect CPlayerPlaylistBar::CommandRect(int slot) const
{
	CRect client;
	GetClientRect(client);
	const int top=m_rcTPage.Height()+2;
	const int unit=std::min(ScaleX(76),client.Width()/4);
	return CRect(slot*unit,top,slot==3 ? client.Width() : (slot+1)*unit,top+ScaleY(24));
}

// A modeless list keeps focus and scroll position while several choices change.
void CPlayerPlaylistBar::PopulateChoices()
{
	auto& s=AfxGetAppSettings();
	const int selected=choices.GetCurSel(), top=choices.GetTopIndex();
	choices.SetRedraw(FALSE);
	choices.ResetContent();
	auto add=[&](LPCWSTR label,bool checked) {
		choices.AddString(CString(checked ? L"[x]  " : L"[ ]  ")+label);
	};
	if(choices.slot==0) {
		for(int i=0;i<int(_countof(ViewNames));++i) add(ViewNames[i],s.playlistView==i);
		add(L"Vertical list",galleryLayout==0);
		add(L"Horizontal strip",galleryLayout==1);
		add(L"Justified grid",galleryLayout==2);
		add(L"Thumbnail only",s.playlistView && (displayFlags&Only));
		add(L"Uniform width",displayFlags&Uniform);
		add(L"All orientations",orientationFilter<0);
		add(L"Unknown",orientationFilter==0);
		add(L"Landscape",orientationFilter==1);
		add(L"Portrait",orientationFilter==2);
		add(L"Square",orientationFilter==3);
	} else {
		add(L"Show header",s.playlistHeader);
		for(int i=0;i<FIELD_COUNT;++i) add(fieldNames[i],s.playlistColumns&(1<<i));
	}
	choices.SetCurSel(std::clamp(selected,0,choices.GetCount()-1));
	choices.SetTopIndex(std::max(0,top));
	choices.SetRedraw(TRUE);
	choices.Invalidate(FALSE);
}

void CPlayerPlaylistBar::Choices::Apply()
{
	const int row=GetCurSel();
	if(row<0 || bar->m_nCurPlayListIndex>=bar->m_tabs.size() || tab!=bar->GetCurTab().id) return;
	auto& s=AfxGetAppSettings();
	const int views=int(_countof(CPlayerPlaylistBar::ViewNames));
	if(slot==1) {
		if(!row) s.playlistHeader=!s.playlistHeader;
		else if(s.playlistColumns!=(1<<(row-1))) s.playlistColumns^=1<<(row-1);
		bar->ApplyPlaylistView();
	} else if(row<views) bar->SetPlaylistView(row);
	else if(row<views+5) {
		if(row<views+3) bar->galleryLayout=row-views;
		else bar->displayFlags^=(row==views+3 ? Only : Uniform);
		bar->SavePresentation();
		if(!s.playlistView) bar->SetPlaylistView(2);
		else bar->ApplyPlaylistView();
	} else {
		bar->orientationFilter=row-views-6;
		bar->SearchChanged();
		bar->ProbeRows();
	}
	if(IsWindowVisible()) { SetFont(&bar->tabFont); bar->PopulateChoices(); }
}

BOOL CPlayerPlaylistBar::Choices::PreTranslateMessage(MSG* msg)
{
	if(msg->message==WM_KEYDOWN) {
		if(msg->wParam==VK_ESCAPE) { ShowWindow(SW_HIDE); bar->SetFocus(); return TRUE; }
		if(msg->wParam==VK_RETURN || msg->wParam==VK_SPACE) { Apply(); return TRUE; }
	}
	return CListBox::PreTranslateMessage(msg);
}

LRESULT CPlayerPlaylistBar::Choices::WindowProc(UINT msg,WPARAM wp,LPARAM lp)
{
	const auto result=CListBox::WindowProc(msg,wp,lp);
	if(msg==WM_KILLFOCUS || msg==WM_CANCELMODE) ShowWindow(SW_HIDE);
	if(msg==WM_LBUTTONUP && IsWindowVisible()) {
		CRect client;
		GetClientRect(client);
		if(client.PtInRect(CPoint(lp))) Apply();
	}
	return result;
}

void CPlayerPlaylistBar::ShowCommands(int slot)
{
	if(!GetCurTab().Browser() || bTMenuPopup) return;
	const auto tab=GetCurTab().id;
	CRect button=CommandRect(slot);
	ClientToScreen(button);
	if(choices.GetSafeHwnd() && choices.IsWindowVisible()) {
		choices.ShowWindow(SW_HIDE);
		if(slot==choices.slot) return;
	}
	if(slot<2) {
		choices.bar=this;
		choices.slot=slot;
		choices.tab=tab;
		if(!choices.GetSafeHwnd() && !choices.CreateEx(WS_EX_TOOLWINDOW,L"LISTBOX",L"",
			WS_POPUP|WS_BORDER|WS_VSCROLL|LBS_NOINTEGRALHEIGHT,button,this,0)) return;
		choices.SetFont(&tabFont);
		choices.SetCurSel(0);
		choices.SetTopIndex(0);
		PopulateChoices();
		MONITORINFO info={sizeof(info)};
		if(!GetMonitorInfoW(MonitorFromRect(button,MONITOR_DEFAULTTONEAREST),&info)) return;
		CRect work(info.rcWork);
		const int width=std::min(work.Width(),ScaleX(222));
		const int height=std::min(work.Height(),int(choices.GetItemHeight(0))*choices.GetCount()+2*GetSystemMetrics(SM_CYBORDER));
		const int x=std::clamp<int>(button.left,work.left,work.right-width);
		const int y=button.bottom+height<=work.bottom ? int(button.bottom) : std::max<int>(work.top,button.top-height);
		choices.SetWindowPos(&wndTop,x,y,width,height,SWP_SHOWWINDOW);
		choices.SetFocus();
		return;
	}
	CMenu menu;
	if(!menu.CreatePopupMenu()) return;
	auto add=[&](int id,LPCWSTR title,bool enabled=true) {
		menu.AppendMenuW(MF_STRING|(enabled?0:MF_GRAYED),id,title);
	};
	const bool edit=GetCurTab().type==PL_BASIC && !ReadOnlyTab();
	add(50,L"Copy",CombinedSearch()?!gallery.results.empty():m_list.GetSelectedCount()!=0);
	add(51,L"Paste",edit);
	add(52,L"Select all");
	add(53,L"Remove selected entries",edit && !CombinedSearch() && m_list.GetSelectedCount());
	add(54,L"Remove Duplicates",edit && !CombinedSearch() && curPlayList.GetCount()>1);
	add(55,L"Restore manual order",edit && !CombinedSearch());
	bTMenuPopup=true;
	const int id=menu.TrackPopupMenu(TPM_LEFTALIGN|TPM_RETURNCMD|TPM_NONOTIFY,button.left,button.bottom,this);
	bTMenuPopup=false;
	if(!id || m_nCurPlayListIndex>=m_tabs.size() || GetCurTab().id!=tab) return;
	if(id==50) CopyToClipboard();
	if(id==51) PasteFromClipboard();
	if(id==52) SelectVisible();
	if(id==53) RemoveSelected();
	if(id==54) RemoveDuplicates();
	if(id==55 && !ReadOnlyTab()) SortRows(COL_NUMBER);
}

void CPlayerPlaylistBar::TCalcLayout()
{
	CClientDC dc(this);
	CDC mdc;
	mdc.CreateCompatibleDC(&dc);
	mdc.SelectObject(&tabFont);

	CRect rcTabBar;
	GetClientRect(&rcTabBar);

	rcTabBar.bottom = rcTabBar.top + tabFontHeight + ScaleY(WIDTH_TABBUTTON / 2);
	rcTabBar.DeflateRect(2, 1, 2, 1);

	const int wSysButton = rcTabBar.Height();

	m_rcTPage = rcTabBar;
	m_rcTPage.right = rcTabBar.right - wSysButton * 2;

	m_tab_buttons[RIGHT].bVisible = false;
	m_tab_buttons[LEFT].bVisible = false;

	int wTsSize = 0;
	for (size_t i = 0; i < m_tabs.size(); i++) {
		wTsSize += mdc.GetTextExtent(m_tabs[i].name).cx + WIDTH_TABBUTTON;
	}
	m_tab_buttons[MENU].r = rcTabBar;
	m_tab_buttons[MENU].r.left = rcTabBar.right - wSysButton;
	m_tab_buttons[MENU].r.right = m_tab_buttons[MENU].r.left + wSysButton;
	m_tab_buttons[DOCK].r = m_tab_buttons[MENU].r;
	m_tab_buttons[DOCK].r.OffsetRect(-wSysButton,0);


	if (wTsSize > rcTabBar.right - wSysButton * 2 || m_cntOffset > 0) {
		m_rcTPage.left = rcTabBar.left + wSysButton;
		m_rcTPage.right = rcTabBar.right - wSysButton * 3 - 3;
		m_tab_buttons[LEFT].r = rcTabBar;
		m_tab_buttons[RIGHT].r = rcTabBar;
		m_tab_buttons[LEFT].bVisible = true;
		m_tab_buttons[RIGHT].bVisible = true;
		m_tab_buttons[RIGHT].r.left = rcTabBar.right - wSysButton * 3;
		m_tab_buttons[RIGHT].r.right = m_tab_buttons[RIGHT].r.left + wSysButton;
		m_tab_buttons[LEFT].r.left = rcTabBar.left;
		m_tab_buttons[LEFT].r.right = m_tab_buttons[LEFT].r.left + wSysButton;

	}
	else if (wTsSize <= rcTabBar.right - wSysButton * 2) {
		m_rcTPage.left = rcTabBar.left;
	}

	for (size_t i = 0; i < m_tabs.size(); i++) {
		auto& tab = m_tabs[i];

		tab.r = rcTabBar;
		int wTab = mdc.GetTextExtent(tab.name).cx + WIDTH_TABBUTTON;
		if (i == 0) {
			tab.r.left = m_rcTPage.left - TGetOffset();
			tab.r.right = tab.r.left + wTab;
		}
		else {
			tab.r.left = m_tabs[i - 1].r.right;
			tab.r.right = tab.r.left + wTab;
		}
	}

	mdc.DeleteDC();

	CRect rcWindow, rcClient;
	GetWindowRect(&rcWindow);
	GetClientRect(&rcClient);
	const int width = wSysButton * (m_tabs.size() > 1 ? 4 : 2) + m_tabs[MainIndex()].r.Width() + (rcWindow.Width() - rcClient.Width()) * 2 - 3;
	const CSize cz(width + (SysVersion::IsWin8orLater() ? m_pMainFrame->GetSystemMetricsDPI(SM_CXVSCROLL) : SM_CXVSCROLL),
				   rcTabBar.Height() * 3 + ScaleY(24) + (AfxGetAppSettings().bShowPlaylistSearchBar ? m_nSearchBarHeight * 2 : 0));
	m_szMinHorz = m_szMinVert = cz;
	m_szMinFloat=CSize(std::max<int>(ScaleX(220),cz.cx),cz.cy);
}

void CPlayerPlaylistBar::TCalcREdit()
{
	if(!m_FilterEdit.GetSafeHwnd()) return;
	bool visible=AfxGetAppSettings().bShowPlaylistSearchBar;
	auto visibility=[](CWnd& control,bool show) {
		if(control.GetSafeHwnd() && bool(control.GetStyle()&WS_VISIBLE)!=show)
			control.ShowWindow(show?SW_SHOWNA:SW_HIDE);
	};
	visibility(m_FilterEdit,visible);
	visibility(searchAll,visible);
	const bool clear=visible && ::GetWindowTextLengthW(m_FilterEdit.GetSafeHwnd())>0;
	visibility(clearSearch,clear);
	if(visible) {
		CRect rcTabBar;
		GetClientRect(&rcTabBar);

		CRect rc(rcTabBar);
		rc.DeflateRect(3, 1);
		rc.top = rc.bottom - m_nSearchBarHeight + 2;
		int area=ScaleX(46);
		const int button=clear?ScaleX(22):0;
		const int width=std::max(0,rc.Width()-area-button);
		auto position=[&](CWnd& ctrl,int x,int cx) {
			if(!ctrl.GetSafeHwnd()) return;
			CRect actual; ctrl.GetWindowRect(actual); ScreenToClient(actual);
			CRect desired(x,rc.top,x+cx,rc.bottom);
			if(actual!=desired) ctrl.SetWindowPos(nullptr,x,rc.top,cx,rc.Height(),SWP_NOZORDER|SWP_NOACTIVATE);
		};
		position(m_FilterEdit,rc.left,width);
		position(clearSearch,rc.left+width,button);
		position(searchAll,rc.right-area,area);
	}
}

void CPlayerPlaylistBar::TIndexHighighted()
{
	CPoint p;
	GetCursorPos(&p);
	ScreenToClient(&p);

	m_tab_idx = -1;
	m_button_idx = -1;
	for (size_t i = 0; i < m_tabs.size(); i++) {
		if (m_tabs[i].r.PtInRect(p) && m_rcTPage.PtInRect(p)) {
			m_tab_idx = i;
			return;
		}
	}
	for (size_t i = 0; i < std::size(m_tab_buttons); i++) {
		if (m_tab_buttons[i].bVisible && m_tab_buttons[i].r.PtInRect(p)) {
			m_button_idx = i;
			return;
		}
	}
}

void CPlayerPlaylistBar::TDrawBar()
{
	CClientDC dc(this);
	if (IsWindowVisible()) {
		TIndexHighighted();

		CDC mdc;
		mdc.CreateCompatibleDC(&dc);
		mdc.SelectObject(&tabFont);

		CRect rcTabBar;
		GetClientRect(&rcTabBar);
		rcTabBar.bottom = rcTabBar.top + m_rcTPage.Height() + 2;

		CBitmap bm;
		bm.CreateCompatibleBitmap(&dc, rcTabBar.Width(), rcTabBar.Height());
		CBitmap* pOldBm = mdc.SelectObject(&bm);
		mdc.SetBkMode(TRANSPARENT);

		// background Tab bar
		mdc.FillSolidRect(rcTabBar, m_crBkBar);

		for (size_t i = 0; i < std::size(m_tab_buttons); i++) {
			auto& button = m_tab_buttons[i];
			if (button.bVisible) {
				// Buttons
				mdc.Draw3dRect(button.r, m_crBNL, m_crBND);
				mdc.SetTextColor(m_crTN);
				mdc.DrawText(button.name, button.name.GetLength(), &button.r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

				// Highlighted Buttons
				if (i == m_button_idx) {
					mdc.SetTextColor(m_crTH);
					mdc.FillSolidRect(button.r, m_crBH);
					mdc.Draw3dRect(button.r, m_crBHL, m_crBHD);
					mdc.DrawText(button.name, button.name.GetLength(), &button.r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
				}
			}
		}
		//HRGN hrgn;
		//GetClipRgn(mdc, hrgn);

		HRGN hRgnExclude = ::CreateRectRgnIndirect(&m_rcTPage);
		SelectClipRgn(mdc, hRgnExclude);
		for (size_t i = 0; i < m_tabs.size(); i++) {
			auto& tab = m_tabs[i];
			CString tabTitle=tab.unavailable?CString(L"! ")+tab.name:tab.name;
			CRect rcText = tab.r;
			rcText.DeflateRect(2, 2, 2, 2);
			// tab
			mdc.SetTextColor(m_crTN);
			mdc.DrawText(tabTitle.GetString(), tabTitle.GetLength(), &rcText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
			// higjlighted tab
			if (i == m_tab_idx && m_tab_idx != m_nCurPlayListIndex) {
				mdc.SetTextColor(m_crTH);
				mdc.FillSolidRect(tab.r, m_crBH);
				mdc.Draw3dRect(tab.r, m_crBHL, m_crBHL);
				mdc.DrawText(tabTitle.GetString(), tabTitle.GetLength(), &rcText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
			}
			// current activetab
			if (i == m_nCurPlayListIndex) {
				if (i == m_tab_idx) { // selected and highlighted
					mdc.SetTextColor(m_crTS);
					mdc.FillSolidRect(tab.r, m_crBSH);
					mdc.Draw3dRect(tab.r, m_crBSHL, m_crBSHL);
					mdc.DrawText(tabTitle.GetString(), tabTitle.GetLength(), &rcText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
				}
				else { // selected
					mdc.FillSolidRect(tab.r, m_crBS);
					mdc.SetTextColor(m_crTS);
					mdc.Draw3dRect(tab.r, m_crBSL, m_crBSL);
					mdc.DrawText(tabTitle.GetString(), tabTitle.GetLength(), &rcText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
				}
			}
			if(tab.id==m_nCurPlaybackListId && i<m_pls.size() && m_pls[i]->GetPos())
				mdc.FillSolidRect(tab.r.left+2,tab.r.top,tab.r.Width()-4,ScaleY(3),m_crActiveItem);
			if(filteredTabs && allTabs && !query.IsEmpty() &&
				std::find(matchingTabs.begin(),matchingTabs.end(),tab.id)!=matchingTabs.end())
				mdc.FillSolidRect(tab.r.left,tab.r.bottom-2,tab.r.Width(),2,RGB(75,172,255));
		}
		if(insertTab>=0 && !m_tabs.empty()) {
			const int x=insertTab<(int)m_tabs.size() ? m_tabs[insertTab].r.left : m_tabs.back().r.right;
			mdc.FillSolidRect(x-1,m_rcTPage.top,3,m_rcTPage.Height(),RGB(75,172,255));
		}
		//SelectClipRgn(mdc, hrgn);

		dc.BitBlt(0, 0, rcTabBar.Width(), rcTabBar.Height(), &mdc, 0, 0, SRCCOPY);
		if(m_list.GetSafeHwnd() && m_nCurPlayListIndex<m_tabs.size()) {
			auto old=dc.SelectObject(&tabFont);
			dc.SetBkMode(TRANSPARENT);
			dc.SetTextColor(m_crTN);
			CString count;
			count.Format(L"%u / %u",CombinedSearch()?UINT(gallery.results.size()):m_list.GetSelectedCount(),
				CombinedSearch()?UINT(gallery.tiles.size()):UINT(m_list.GetItemCount()));
			for(int i=0;i<4;++i) {
				auto area=CommandRect(i);
				dc.FillSolidRect(area,i==0 && orientationFilter>=0 ? m_crBS : m_crBkBar);
				CString label=i==0?L"View":i==1?L"Columns":area.Width()<ScaleX(74)?L"Edit":L"Edit Playlist";
				if(i==3) label=area.Width()>=ScaleX(154) ? CString(L"Selected / total  ")+count : count;
				dc.DrawText(label,area,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
			}
			dc.SelectObject(old);
		}

		mdc.SelectObject(pOldBm);
		bm.DeleteObject();
		mdc.DeleteDC();
		DeleteObject(hRgnExclude);
	}
}

void CPlayerPlaylistBar::TDrawSearchBar()
 {
	CClientDC dc(this);
	if (IsWindowVisible() && AfxGetAppSettings().bShowPlaylistSearchBar) {
		CRect rc;
		GetClientRect(&rc);
		rc.DeflateRect(2, 0);
		rc.top = rc.bottom - m_nSearchBarHeight;

		CDC mdc;
		mdc.CreateCompatibleDC(&dc);
		CBitmap bm;
		bm.CreateCompatibleBitmap(&dc, rc.Width(), rc.Height());

		CBitmap* pOldBm = mdc.SelectObject(&bm);
		mdc.SetBkMode(TRANSPARENT);

		mdc.FillSolidRect(0, 0, rc.Width(), rc.Height(), m_crBND);
		mdc.Draw3dRect(0, 0, rc.Width(), rc.Height(), m_crBNL, m_crBNL);
		dc.BitBlt(rc.left, rc.top, rc.Width(), rc.Height(), &mdc, 0, 0, SRCCOPY);

		mdc.SelectObject(pOldBm);
		bm.DeleteObject();
		mdc.DeleteDC();
	}
}

void CPlayerPlaylistBar::TOnMenu(bool bUnderCursor)
{
	m_button_idx = -1;
	bTMenuPopup = true;

	CPoint p;
	if (bUnderCursor) {
		GetCursorPos(&p);
	}
	else {
		p.x = m_tab_buttons[MENU].r.left;
		p.y = m_tab_buttons[MENU].r.bottom;
		ClientToScreen(&p);
	}

	CMenu menu;
	menu.CreatePopupMenu();

	CAppSettings& s = AfxGetAppSettings();

	for (size_t i = 0; i < m_tabs.size(); i++) {
		UINT flags = MF_BYPOSITION | MF_STRING | MF_ENABLED;
		if (i == m_nCurPlayListIndex) {
			flags |= MF_CHECKED | MFT_RADIOCHECK;
		}
		menu.AppendMenuW(flags, 1 + i, m_tabs[i].name);
	}
	menu.AppendMenuW(MF_SEPARATOR);

	size_t target=m_nCurPlayListIndex;
	if(bUnderCursor) {
		CPoint local=p; ScreenToClient(&local);
		for(size_t i=0;i<m_tabs.size();++i) if(m_tabs[i].r.PtInRect(local)) target=i;
	}
	constexpr int moveBase=59000;
	menu.AppendMenuW(MF_STRING|(target?0:MF_GRAYED),moveBase,L"Move Playlist Left");
	menu.AppendMenuW(MF_STRING|(target+1<m_tabs.size()?0:MF_GRAYED),moveBase+1,L"Move Playlist Right");
	menu.AppendMenuW(MF_STRING|(target?0:MF_GRAYED),moveBase+2,L"Move Playlist to Beginning");
	menu.AppendMenuW(MF_STRING|(target+1<m_tabs.size()?0:MF_GRAYED),moveBase+3,L"Move Playlist to End");
	menu.AppendMenuW(MF_SEPARATOR);
	CMenu addPlaylistSubMenu;
	addPlaylistSubMenu.CreatePopupMenu();
	addPlaylistSubMenu.AppendMenuW(MF_BYPOSITION | MF_STRING | MF_ENABLED, ID_PLSMENU_ADD_PLAYLIST, L"General Playlist...");
	addPlaylistSubMenu.AppendMenuW(MF_STRING,59004,L"Existing Playlist...");
	addPlaylistSubMenu.AppendMenuW(MF_BYPOSITION | MF_STRING | MF_ENABLED, ID_PLSMENU_ADD_EXPLORER, L"Folder...");
	menu.AppendMenuW(MF_BYPOSITION | MF_STRING | MF_POPUP | MF_ENABLED, (UINT_PTR)addPlaylistSubMenu.Detach(), ResStr(IDS_PLAYLIST_ADD_NEW));
	menu.AppendMenuW(MF_BYPOSITION | MF_STRING | ((m_nCurPlayListIndex != MainIndex()) ? MF_ENABLED : (MF_DISABLED | MF_GRAYED))
		, ID_PLSMENU_RENAME_PLAYLIST, ResStr(IDS_PLAYLIST_RENAME_CURRENT));
	menu.AppendMenuW(MF_BYPOSITION | MF_STRING | ((m_nCurPlayListIndex != MainIndex()) ? MF_ENABLED : (MF_DISABLED | MF_GRAYED))
		, ID_PLSMENU_DELETE_PLAYLIST, ResStr(IDS_PLAYLIST_DELETE_CURRENT));

	auto dockBarID = GetParent()->GetDlgCtrlID();

	menu.AppendMenuW(MF_SEPARATOR);
	AttachWindowMenu(menu);
	CMenu positionPlaylistSubMenu;
	positionPlaylistSubMenu.CreatePopupMenu();

	UINT flags = MF_BYPOSITION | MF_STRING | MF_ENABLED;
	if (dockBarID == AFX_IDW_DOCKBAR_LEFT) {
		flags |= MF_CHECKED | MFT_RADIOCHECK;
	}
	positionPlaylistSubMenu.AppendMenuW(flags, ID_PLSMENU_POSITION_LEFT, ResStr(IDS_PLAYLIST_POSITION_LEFT));

	flags = MF_BYPOSITION | MF_STRING | MF_ENABLED;
	if (dockBarID == AFX_IDW_DOCKBAR_TOP) {
		flags |= MF_CHECKED | MFT_RADIOCHECK;
	}
	positionPlaylistSubMenu.AppendMenuW(flags, ID_PLSMENU_POSITION_TOP, ResStr(IDS_PLAYLIST_POSITION_TOP));

	flags = MF_BYPOSITION | MF_STRING | MF_ENABLED;
	if (dockBarID == AFX_IDW_DOCKBAR_RIGHT) {
		flags |= MF_CHECKED | MFT_RADIOCHECK;
	}
	positionPlaylistSubMenu.AppendMenuW(flags, ID_PLSMENU_POSITION_RIGHT, ResStr(IDS_PLAYLIST_POSITION_RIGHT));

	flags = MF_BYPOSITION | MF_STRING | MF_ENABLED;
	if (dockBarID == AFX_IDW_DOCKBAR_BOTTOM) {
		flags |= MF_CHECKED | MFT_RADIOCHECK;
	}
	positionPlaylistSubMenu.AppendMenuW(flags, ID_PLSMENU_POSITION_BOTTOM, ResStr(IDS_PLAYLIST_POSITION_BOTTOM));

	flags = MF_BYPOSITION | MF_STRING | MF_ENABLED;
	if (dockBarID == AFX_IDW_DOCKBAR_FLOAT) {
		flags |= MF_CHECKED | MFT_RADIOCHECK;
	}
	positionPlaylistSubMenu.AppendMenuW(flags, ID_PLSMENU_POSITION_FLOAT, ResStr(IDS_PLAYLIST_POSITION_FLOAT));

	menu.AppendMenuW(MF_BYPOSITION | MF_STRING | MF_POPUP | MF_ENABLED, (UINT_PTR)positionPlaylistSubMenu.Detach(), ResStr(IDS_PLAYLIST_POSITION));

	m_pMainFrame->SetColorMenu(menu);

	int nID = (int)menu.TrackPopupMenu(TPM_LEFTBUTTON | TPM_RETURNCMD, p.x, p.y, this);
	int size = m_tabs.size();

	bTMenuPopup = false;

	if((nID>=ID_PLWIN_DOCK && nID<=ID_PLWIN_OPAQUE) ||
		(nID>=ID_PLSMENU_POSITION_LEFT && nID<=ID_PLSMENU_POSITION_BOTTOM)) {
		WindowCommand(nID);
		return;
	}
	if(nID>=moveBase && nID<=moveBase+3) {
		MoveTab(target,nID==moveBase?target-1:nID==moveBase+1?target+1:nID==moveBase+2?0:m_tabs.size()-1);
		return;
	}
	bool bNewExplorer = false;

	if (nID > 0 && nID <= size) {
		SavePlaylist();
		curPlayList.m_nFocused_idx = TGetFocusedElement();
		m_nCurPlayListIndex = nID - 1;
		TEnsureVisible(m_nCurPlayListIndex);
		TSelectTab();
	} else {
		CString strDefName;
		CString strGetName;

		switch (nID) {
			case 59004:
			case ID_PLSMENU_ADD_PLAYLIST:
			case ID_PLSMENU_ADD_EXPLORER:
				AddTabDialog(nID==59004?1:nID==ID_PLSMENU_ADD_EXPLORER?2:0);
				return;
			case ID_PLSMENU_RENAME_PLAYLIST:
				{
					strDefName = GetCurTab().name;
					CPlaylistNameDlg dlg(strDefName);
					if (dlg.DoModal() != IDOK) {
						return;
					}
					strGetName = dlg.m_name;
					if (strGetName.IsEmpty()) {
						return;
					}
					GetCurTab().name = strGetName;
					SavePlaylist();
					TSaveSettings();
				}
				break;
			case ID_PLSMENU_DELETE_PLAYLIST:
				{
					if(ReadOnlyTab()) {
						const CString section=CString(L"Folder tab ")+GetCurTab().mpcpl_fn;
						AfxGetProfile().WriteString(section,L"Root",CString());
						AfxGetProfile().WriteString(section,L"Location",CString());
						if(GetCurTab().id==m_nCurPlaybackListId) CloseMedia();
					} else if (Empty()) {
						CloseMedia();
					}

					CString base;
					if (!ReadOnlyTab() && AfxGetMyApp()->GetAppSavePath(base)) {
						base.Append(GetCurTab().mpcpl_fn);

						if (::PathFileExistsW(base)) {
							::DeleteFileW(base);
						}
					}

					if(GetCurTab().id==m_nCurPlaybackListId) m_nCurPlaybackListId=0;
					m_tabs.erase(m_tabs.begin() + m_nCurPlayListIndex);
					SAFE_DELETE(m_pls[m_nCurPlayListIndex]);
					m_pls.erase(m_pls.begin() + m_nCurPlayListIndex);

					if (m_tabs.size() <= m_nCurPlayListIndex) {
						m_nCurPlayListIndex--;
					}

					TSelectTab();
					TEnsureVisible(m_nCurPlayListIndex);
					TCalcLayout();
				}
				break;
			case ID_PLSMENU_POSITION_FLOAT:
				SetManualFloating(true);
				break;
			case 0:
			default:
				return;
		}
	}

	Refresh();
	TCalcLayout();
	TDrawBar();

	if (bNewExplorer) {
		EnsureVisible(FindPos(0));
	}
	else {
		EnsureVisible(FindPos(curPlayList.m_nFocused_idx));
	}
}

void CPlayerPlaylistBar::TDeleteAllPlaylists()
{
	m_pMainFrame->SendMessageW(WM_COMMAND, ID_FILE_CLOSEMEDIA);

	CStringW base;
	if (AfxGetMyApp()->GetAppSavePath(base)) {
		for (size_t i = 0; i < m_tabs.size(); i++) {
			if(m_tabs[i].Folder()) continue;
			const CStringW pl_path = base + m_tabs[i].mpcpl_fn;
			::DeleteFileW(pl_path);
		}
	}
}

void CPlayerPlaylistBar::TSaveAllPlaylists()
{
	const auto nCurPlayListIndex = m_nCurPlayListIndex;

	for (size_t i = 0; i < m_tabs.size(); i++) {
		m_nCurPlayListIndex = i;
		SavePlaylist();
	}

	m_nCurPlayListIndex = nCurPlayListIndex;
}

size_t CPlayerPlaylistBar::MainIndex() const
{
	for(size_t i=0;i<m_tabs.size();++i)
		if(!m_tabs[i].mpcpl_fn.CompareNoCase(L"Default.mpcpl")) return i;
	return 0;
}

void CPlayerPlaylistBar::OnCaptureChanged(CWnd* wnd)
{
	KillTimer(72); dragTab=insertTab=-1;
	TDrawBar(); __super::OnCaptureChanged(wnd);
}

void CPlayerPlaylistBar::TrackTab(CPoint point)
{
	if(insertTab<0) SetTimer(72,180,nullptr);
	insertTab=0;
	while(insertTab<(int)m_tabs.size() && point.x>m_tabs[insertTab].r.CenterPoint().x) ++insertTab;
	TDrawBar();
}

void CPlayerPlaylistBar::MoveTab(size_t from,size_t to)
{
	if(from>=m_tabs.size() || to>=m_tabs.size() || from==to) return;
	const auto active=GetCurTab().id;
	for(size_t i=from;i!=to;) {
		size_t next=i<to?i+1:i-1;
		std::swap(m_tabs[i],m_tabs[next]);
		std::swap(m_pls[i],m_pls[next]);
		i=next;
	}
	for(size_t i=0;i<m_tabs.size();++i) if(m_tabs[i].id==active) m_nCurPlayListIndex=i;
	TCalcLayout(); TEnsureVisible((int)to); TCalcLayout(); TDrawBar(); TSaveSettings();
}

void CPlayerPlaylistBar::TSelectTab()
{
	if(choices.GetSafeHwnd()) choices.ShowWindow(SW_HIDE);
	gallery.selected=gallery.reveal=gallery.anchor=-1;
	gallery.offset=0;
	gallery.tiles.clear();
	// Rows contain POSITIONs owned by the old playlist. Bind the new
	// rows before any font, image-list or column changes can repaint.
	TSaveSettings();
	SetupList();
	UpdateRowHeight();
	UpdateArrow();
	ResizeListColumn();

	if (curPlayList.m_nSelected_idx != INT_MAX) {
		SetSelIdx(curPlayList.m_nSelected_idx + 1, true);
		curPlayList.m_nSelected_idx = INT_MAX;
	}

	TCalcLayout();
	EnsureVisible(FindPos(curPlayList.m_nFocused_idx));
	if (IsWindowVisible()) {
		TDrawBar();
		if(gallery.IsWindowVisible()) gallery.SetFocus(); else m_list.SetFocus();
	}
}

void CPlayerPlaylistBar::TParseFolder(const CString& path)
{
	CAppSettings& s = AfxGetAppSettings();
	CMediaFormats& mf = s.m_Formats;

	SHFILEINFOW shFileInfo = {};
	UINT uFlags = SHGFI_ICON | SHGFI_SMALLICON;
	UINT uFlagsLargeIcon = SHGFI_ICON | SHGFI_LARGEICON;

	if (path == L".\\") { // root
		int nPos = 0;
		CString strDrive = "?:\\";
		DWORD dwDriveList = ::GetLogicalDrives();

		while (dwDriveList) {
			if (dwDriveList & 1) {
				strDrive.SetAt(0, 0x41 + nPos);
				strDrive = strDrive.Left(2);

				CPlaylistItem pli;
				pli.m_bDirectory = true;
				pli.m_fi = strDrive;
				curPlayList.AddTail(pli);

				if (m_icons.find(strDrive) == m_icons.cend()) {
					SHGetFileInfoW(strDrive, 0, &shFileInfo, sizeof(SHFILEINFOW), uFlags);
					m_icons.emplace(strDrive, shFileInfo.hIcon);

					SHGetFileInfoW(strDrive, 0, &shFileInfo, sizeof(SHFILEINFOW), uFlagsLargeIcon);
					m_icons_large.emplace(strDrive, shFileInfo.hIcon);
				}
			}
			dwDriveList >>= 1;
			nPos++;
		}

		curPlayList.CalcCountFiles();

		return;
	}

	CPlaylistItem pli;
	pli.m_bDirectory = true;
	pli.m_fi = GetRemoveSlash(path) + L"<"; // Parent folder mark;
	curPlayList.AddTail(pli);

	const CString folder(L"_folder_");
	if (m_icons.find(folder) == m_icons.cend()) {
		SHGetFileInfoW(folder, FILE_ATTRIBUTE_DIRECTORY, &shFileInfo, sizeof(SHFILEINFOW), uFlags | SHGFI_USEFILEATTRIBUTES);
		m_icons.emplace(folder, shFileInfo.hIcon);

		SHGetFileInfoW(folder, FILE_ATTRIBUTE_DIRECTORY, &shFileInfo, sizeof(SHFILEINFOW), uFlagsLargeIcon | SHGFI_USEFILEATTRIBUTES);
		m_icons_large.emplace(folder, shFileInfo.hIcon);
	}

	auto& curTab = GetCurTab();
	auto& directory = curTab.directory; directory.clear();
	auto& files = curTab.files; files.clear();

	const CString mask = GetAddSlash(path) + L"*.*";
	WIN32_FIND_DATAW FindFileData = {};
	HANDLE hFind = FindFirstFileW(mask, &FindFileData);
	if (hFind != INVALID_HANDLE_VALUE) {
		do {
			const CString fileName = FindFileData.cFileName;

			if (FindFileData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				if (!(FindFileData.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) && fileName != L"." && fileName != L"..") {
					file_data_t file_data;
					file_data.name = GetAddSlash(path) + fileName;
					file_data.time_created.LowPart  = FindFileData.ftCreationTime.dwLowDateTime;
					file_data.time_created.HighPart = FindFileData.ftCreationTime.dwHighDateTime;
					file_data.time.LowPart  = FindFileData.ftLastWriteTime.dwLowDateTime;
					file_data.time.HighPart = FindFileData.ftLastWriteTime.dwHighDateTime;
					file_data.size.LowPart  = FindFileData.nFileSizeLow;
					file_data.size.HighPart = FindFileData.nFileSizeHigh;
					directory.emplace_back(file_data);
				}
			}
			else {
				const CString ext = GetFileExt(FindFileData.cFileName).MakeLower();
				auto mfc = mf.FindMediaByExt(ext);
				if (ext == L".iso" || (mfc && mfc->GetFileType() != TPlaylist)) {
					file_data_t file_data;
					file_data.name = GetAddSlash(path) + fileName;
					file_data.time_created.LowPart  = FindFileData.ftCreationTime.dwLowDateTime;
					file_data.time_created.HighPart = FindFileData.ftCreationTime.dwHighDateTime;
					file_data.time.LowPart  = FindFileData.ftLastWriteTime.dwLowDateTime;
					file_data.time.HighPart = FindFileData.ftLastWriteTime.dwHighDateTime;
					file_data.size.LowPart  = FindFileData.nFileSizeLow;
					file_data.size.HighPart = FindFileData.nFileSizeHigh;
					files.emplace_back(file_data);
				}
			}
		} while (::FindNextFileW(hFind, &FindFileData));
		::FindClose(hFind);
	}

	TFillPlaylist(true);
}

void CPlayerPlaylistBar::TFillPlaylist(const bool bFirst/* = false*/)
{
	auto& curTab = GetCurTab();
	auto& directory = curTab.directory;
	auto& files = curTab.files;

	if (directory.empty() && files.empty()) {
		return;
	}

	CString selected_path;
	if (!bFirst) {
		const auto focusedElement = TGetFocusedElement();
		POSITION pos = curPlayList.FindIndex(focusedElement);
		if (pos) {
			selected_path = curPlayList.GetAt(pos).m_fi.GetPath();
		}

		CPlaylistItem pli = curPlayList.GetHead(); // parent
		curPlayList.RemoveAll();
		curPlayList.AddTail(pli);
	}

	const bool bReverse = !!(curTab.sort >> 8);
	const auto sort = (SORT)(curTab.sort & 0xF);

	if (sort == SORT::NAME) {
		std::sort(directory.begin(), directory.end(), [&](const file_data_t& a, const file_data_t& b) {
			return (!bReverse ? StrCmpLogicalW(a.name, b.name) < 0 : StrCmpLogicalW(a.name, b.name) > 0);
		});

		std::sort(files.begin(), files.end(), [&](const file_data_t& a, const file_data_t& b) {
			return (!bReverse ? StrCmpLogicalW(a.name, b.name) < 0 : StrCmpLogicalW(a.name, b.name) > 0);
		});
	}
	else if (sort == SORT::DATE) {
		std::sort(directory.begin(), directory.end(), [&](const file_data_t& a, const file_data_t& b) {
			return (!bReverse ? a.time.QuadPart < b.time.QuadPart : a.time.QuadPart > b.time.QuadPart);
		});

		std::sort(files.begin(), files.end(), [&](const file_data_t& a, const file_data_t& b) {
			return (!bReverse ? a.time.QuadPart < b.time.QuadPart : a.time.QuadPart > b.time.QuadPart);
		});
	}
	else if (sort == SORT::DATE_CREATED) {
		std::sort(directory.begin(), directory.end(), [&](const file_data_t& a, const file_data_t& b) {
			return (!bReverse ? a.time_created.QuadPart < b.time_created.QuadPart : a.time_created.QuadPart > b.time_created.QuadPart);
		});

		std::sort(files.begin(), files.end(), [&](const file_data_t& a, const file_data_t& b) {
			return (!bReverse ? a.time_created.QuadPart < b.time_created.QuadPart : a.time_created.QuadPart > b.time_created.QuadPart);
		});
	}
	else if (sort == SORT::SIZE) {
		std::sort(directory.begin(), directory.end(), [](const file_data_t& a, const file_data_t& b) {
			return (StrCmpLogicalW(a.name, b.name) < 0);
		});

		std::sort(files.begin(), files.end(), [&](const file_data_t& a, const file_data_t& b) {
			return (!bReverse ? a.size.QuadPart < b.size.QuadPart : a.size.QuadPart > b.size.QuadPart);
		});
	}

	for (const auto& dir : directory) {
		CPlaylistItem pli;
		pli.m_bDirectory = true;
		pli.m_fi = dir.name + L">"; // Folders mark
		curPlayList.AddTail(pli);
	}

	for (const auto& file : files) {
		CPlaylistItem pli;
		pli.m_fi = file.name;
		curPlayList.AddTail(pli);

		if (bFirst) {
			const auto ext = GetFileExt(file.name).MakeLower();
			if (m_icons.find(ext) == m_icons.cend()) {
				SHFILEINFOW shFileInfo = {};

				SHGetFileInfoW(file.name, 0, &shFileInfo, sizeof(SHFILEINFOW), SHGFI_ICON | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES);
				m_icons.emplace(ext, shFileInfo.hIcon);

				SHGetFileInfoW(file.name, 0, &shFileInfo, sizeof(SHFILEINFOW), SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES);
				m_icons_large.emplace(ext, shFileInfo.hIcon);
			}
		}
	}

	curPlayList.CalcCountFiles();

	if (!bFirst) {
		Refresh();

		if (!SelectFileInPlaylist(selected_path)) {
			EnsureVisible(curPlayList.GetHeadPosition());
		}
	}
}

int CPlayerPlaylistBar::TGetPathType(const CString& path) const
{
	if (path.IsEmpty()) {
		return -1;
	}

	const auto suffix = LastChar(path);
	if (suffix == L':') {
		return IT_DRIVE;
	}
	else if (suffix == L'<') {
		return IT_PARENT;
	}
	else if (suffix == L'>') {
		return IT_FOLDER;
	}

	return IT_FILE;
}

void CPlayerPlaylistBar::TTokenizer(const CString& strFields, LPCWSTR strDelimiters, std::vector<CString>& arFields)
{
	arFields.clear();

	int curPos = 0;
	CString token = strFields.Tokenize(strDelimiters, curPos);
	while (!token.IsEmpty()) {
		arFields.emplace_back(token);
		token = strFields.Tokenize(strDelimiters, curPos);
	}
}

void CPlayerPlaylistBar::TSaveSettings()
{
	CString str;

	if (!m_tabs.empty()) {
		// the first stroke has only saved last active playlist index and tabs offset (first visible tab on tabbar)
		str.AppendFormat(L"%zu;%zu;|", m_nCurPlayListIndex, m_cntOffset);
		const auto last = m_tabs.size() - 1;
		const auto main=MainIndex();
		for (size_t i = 0; i <= last; i++) {
			const auto& tab = m_tabs[i];
			if(tab.Folder()) {
				const CString section=CString(L"Folder tab ")+tab.mpcpl_fn;
				auto& profile=AfxGetProfile();
				profile.WriteString(section,L"Root",tab.root);
				profile.WriteString(section,L"Location",(tab.folderFlags&64)?tab.location:tab.root);
				profile.WriteInt(section,L"Flags",tab.folderFlags);
			}
			str.AppendFormat(L"%d;%s;%u%s%s", tab.type, GetRemoveFileExt(tab.mpcpl_fn.GetString()).GetString(), tab.sort, i != main ? CString(L";" + tab.name).GetString() : L"", i < last ? L"|" : L"");
		}
	}

	AfxGetAppSettings().strTabs = str;
	AfxGetAppSettings().SavePlaylistTabSetting();
}

void CPlayerPlaylistBar::TGetSettings()
{
	std::vector<CString> arStrokes, arFields;
	// parse strokes
	TTokenizer(AfxGetAppSettings().strTabs, L"|", arStrokes);

	for (size_t i = 0; i < arStrokes.size(); i++) {
		// parse fields in stroke
		TTokenizer(arStrokes[i], L";", arFields);
		if (arFields.size() < 2) {
			continue;
		}

		if (i == 0) { // the first stroke has only saved last active playlist index and tabs offset (first visible tab on tabbar)
			m_nCurPlayListIndex = _wtoi(arFields[0]);
			m_cntOffset = _wtoi(arFields[1]);
			continue;
		}

		// add tab
		tab_t tab;
		tab.type = (PLAYLIST_TYPE)_wtoi(arFields[0]);
		const bool main = !arFields[1].CompareNoCase(L"Default");
		tab.name = main ? ResStr(IDS_PLAYLIST_MAIN_NAME) : arFields[1];
		tab.mpcpl_fn = arFields[1] + (L".mpcpl");
		tab.id = GetNextId();
		if (arFields.size() >= 3) {
			tab.sort = _wtoi(arFields[2]);
			// Earlier builds stored Orientation at index 9, above the eight text fields.
			if(tab.type==PL_BASIC && (tab.sort&255)==9) tab.sort=(tab.sort&~255)|SORT_ORIENTATION;
		}
		if (!main && arFields.size() >= 4) {
			tab.name = arFields[3];
		}
		if(tab.type==PL_EXPLORER && !main && !tab.mpcpl_fn.Left(6).CompareNoCase(L"Folder")) {
			const CString section=CString(L"Folder tab ")+tab.mpcpl_fn;
			auto& profile=AfxGetProfile();
			profile.ReadString(section,L"Root",tab.root);
			if(!tab.root.IsEmpty()) {
				tab.root=GetAddSlash(tab.root);
				tab.folderFlags=AfxGetAppSettings().folderDefaults;
				profile.ReadInt(section,L"Flags",tab.folderFlags,0,127);
				if(tab.folderFlags&64) profile.ReadString(section,L"Location",tab.location);
				if(tab.location.Left(tab.root.GetLength()).CompareNoCase(tab.root) || tab.location.Right(3)==L"\\.." ||
					tab.location.Find(L"\\..\\")>=0 || tab.location.Find(L'/')>=0)
					tab.location=tab.root;
				tab.location=GetAddSlash(tab.location);
			}
		}
		m_tabs.emplace_back(tab);

		// add playlist
		CPlaylist* pl = DNew CPlaylist;
		m_pls.emplace_back(pl);
	}

	// if we have no tabs settings, create "Main"
	if (m_tabs.size() == 0) {
		tab_t tab;
		tab.type = PL_BASIC;
		tab.name = ResStr(IDS_PLAYLIST_MAIN_NAME);
		tab.mpcpl_fn = L"Default.mpcpl";
		tab.id = GetNextId();
		m_tabs.emplace_back(tab);

		// add playlist
		CPlaylist* pl = DNew CPlaylist;
		m_pls.emplace_back(pl);
	}

	if (m_cntOffset >= m_tabs.size()) {
		m_cntOffset = 0;
	}

	if (m_nCurPlayListIndex >= m_tabs.size()) {
		m_nCurPlayListIndex = MainIndex();
	}
}

void CPlayerPlaylistBar::TSetOffset(bool toRight)
{
	if (toRight) {
		for (size_t i = 1; i < m_tabs.size(); i++) {
			if (m_tabs[i].r.left == m_rcTPage.left) {
				if (m_cntOffset > 0) {
					m_cntOffset--;
				}
				return;
			}
		}
		return;
	}

	for (size_t i = 0; i < m_tabs.size() - 1; i++) {
		if (m_tabs[i].r.left == m_rcTPage.left) {
			m_cntOffset++;
			return;
		}
	}
}

void CPlayerPlaylistBar::TEnsureVisible(int idx)
{
	if (m_tabs[idx].r.left >= m_rcTPage.left && m_tabs[idx].r.right <= m_rcTPage.right) {
		return;
	}

	if (m_tabs[idx].r.left < m_rcTPage.left) {
		for (size_t i = idx; i < m_tabs.size(); i++) {
			if (m_cntOffset > 0) {
				m_cntOffset--;
			}
			if (m_tabs[i].r.left + m_tabs[i].r.Width() == m_rcTPage.left) {
				return;
			}
		}
	} else if (m_tabs[idx].r.left > m_rcTPage.left && m_tabs[idx].r.right > m_rcTPage.right) {
		int ftab = TGetFirstVisible();
		int tempOffset = 0;
		do {
			tempOffset += m_tabs[ftab].r.Width();
			ftab++;
			m_cntOffset++;
		} while (m_tabs[idx].r.right - tempOffset > m_rcTPage.right && m_tabs[idx].r.Width() <= m_rcTPage.Width());
	}
}

int CPlayerPlaylistBar::TGetFirstVisible()
{
	int idx = -1;
	for (size_t i = 0; i < m_tabs.size(); i++) {
		idx++;
		if (m_tabs[i].r.left == m_rcTPage.left) {
			return idx;
		}

	}
	return idx;
}

static COLORREF ColorBrightness(const int lSkale, const COLORREF color)
{
	const int R = std::clamp(GetRValue(color) + lSkale, 0, 255);
	const int G = std::clamp(GetGValue(color) + lSkale, 0, 255);
	const int B = std::clamp(GetBValue(color) + lSkale, 0, 255);

	return RGB(R, G, B);
}

// The header notifies the report control directly. Keep all painting
// here independent of the optional dark-dialog preference.
static LRESULT CALLBACK PlaylistHeaderProc(HWND list, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
{
	if (msg==WM_NCDESTROY) ::RemoveWindowSubclass(list,PlaylistHeaderProc,id);
	if (msg==WM_NOTIFY && lp) {
		auto hdr=reinterpret_cast<NMHDR*>(lp);
		HWND header=ListView_GetHeader(list);
		if (hdr->hwndFrom==header && (hdr->code==HDN_ENDDRAG || hdr->code==HDN_ENDTRACKW || hdr->code==HDN_ITEMCHANGEDW)) {
			::InvalidateRect(list,nullptr,FALSE);
		}
		if (hdr->hwndFrom==header && hdr->code==NM_CUSTOMDRAW) {
			auto draw=reinterpret_cast<NMCUSTOMDRAW*>(lp);
			auto dc=CDC::FromHandle(draw->hdc);
			CRect rect;
			::GetClientRect(header,rect);
			const COLORREF face=RGB(35,38,43);
			if (draw->dwDrawStage==CDDS_PREPAINT) {
				dc->FillSolidRect(rect,face);
				return CDRF_NOTIFYITEMDRAW|CDRF_NOTIFYPOSTPAINT;
			}
			if (draw->dwDrawStage==CDDS_POSTPAINT) {
				const int last=Header_GetItemCount(header)-1;
				CRect edge;
				if(last>=0 && Header_GetItemRect(header,Header_OrderToIndex(header,last),&edge))
					rect.left=edge.right;
				if(rect.Width()>0) dc->FillSolidRect(rect,face);
			}
			if (draw->dwDrawStage==CDDS_ITEMPREPAINT) {
				rect=draw->rc;
				if(rect.Width()<=0) return CDRF_SKIPDEFAULT;
				const int state=dc->SaveDC();
				dc->IntersectClipRect(rect);
				dc->FillSolidRect(rect,(draw->uItemState&CDIS_HOT)?RGB(53,57,63):face);
				dc->FillSolidRect(rect.right-1,rect.top,1,rect.Height(),RGB(66,69,74));
				wchar_t title[128]={};
				HDITEM item={};
				item.mask=HDI_TEXT|HDI_FORMAT;
				item.pszText=title; item.cchTextMax=_countof(title);
				Header_GetItem(header,(int)draw->dwItemSpec,&item);
				auto font=reinterpret_cast<HFONT>(::SendMessageW(header,WM_GETFONT,0,0));
				if(font) ::SelectObject(draw->hdc,font);
				dc->SetTextColor(RGB(220,223,228)); dc->SetBkMode(TRANSPARENT);
				rect.DeflateRect(5,0);
				if(item.fmt&(HDF_SORTUP|HDF_SORTDOWN)) {
					dc->DrawTextW((item.fmt&HDF_SORTUP)?L"\x25B2":L"\x25BC",rect,DT_RIGHT|DT_SINGLELINE|DT_VCENTER);
					rect.right-=dc->GetTextExtent(L"\x25B2",1).cx+3;
				}
				if(rect.Width()>0) dc->DrawTextW(title,rect,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
				dc->RestoreDC(state);
				return CDRF_SKIPDEFAULT;
			}
		}
	}
	return ::DefSubclassProc(list,msg,wp,lp);
}

void CPlayerPlaylistBar::ThemePlaylist()
{
	const HWND list=m_list.GetSafeHwnd();
	const bool dark=AfxGetAppSettings().bUseDarkTheme;
	DarkTheme::ThemeScrollbars(list,dark);
	DarkTheme::ThemeScrollbars(gallery.GetSafeHwnd(),dark);
	if(dark) ::SetWindowSubclass(list,PlaylistHeaderProc,1,0);
	else ::RemoveWindowSubclass(list,PlaylistHeaderProc,1);
	m_list.SetBkColor(m_crBackground);
	m_list.SetTextBkColor(m_crBackground);
	m_list.RedrawWindow(nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN);
}

void CPlayerPlaylistBar::SetColor()
{
	if (AfxGetAppSettings().bUseDarkTheme) {
		m_crBkBar = RGB(32, 32, 32);           // background tab bar

		m_crBN = m_crBkBar;                         // backgroung normal
		m_crBNL = ColorBrightness(+15, m_crBN);     // backgroung normal lighten (for light edge)
		m_crBND = ColorBrightness(-15, m_crBN);     // backgroung normal darken (for dark edge)

		m_crBS = RGB(48,38,62);      // backgroung selected background
		m_crBSL = RGB(120,91,165);     // backgroung selected lighten (for light edge)
		m_crBSD = ColorBrightness(-15, m_crBS);     // backgroung selected darken (for dark edge)

		m_crBH = ColorBrightness(+20, m_crBN);      // backgroung highlighted background
		m_crBHL = ColorBrightness(+15, m_crBH);     // backgroung highlighted lighten (for light edge)
		m_crBHD = ColorBrightness(-30, m_crBH);     // backgroung highlighted darken (for dark edge)

		m_crBSH = ColorBrightness(-20, m_crBN);     // backgroung selected highlighted background
		m_crBSHL = ColorBrightness(+40, m_crBSL);   // backgroung selected highlighted lighten (for light edge)
		m_crBSHD = ColorBrightness(-0, m_crBSH);    // backgroung selected highlighted darken (for dark edge)

		m_crTN = ColorBrightness(+60, m_crBN);      // text normal
		m_crTH = ColorBrightness(+80, m_crTN);      // text normal lighten
		m_crTS = RGB(170,131,230);        // text selected

		m_crBackground = RGB(25,25,25);      // background
		m_crDragImage = m_crBackground;             // drag'n'drop image
		m_crActiveItem = m_crTS;                    // active item
		m_crSelectedItem = RGB(220,210,235); // selected item
		m_crNormalItem = RGB(185,185,185);   // normal item

		m_crAvtiveItem3dRectTopLeft = RGB(120,91,165);
		m_crAvtiveItem3dRectBottomRight = RGB(75,56,105);

		// gradients
		int R, G, B;
		R=62; G=47; B=86;
		tvSelected[0] = { 0, 0, COLOR16(R * 256), COLOR16(G * 256), COLOR16(B * 256), 255 * 256 };
		R=52; G=40; B=73;
		tvSelected[1] = { 0, 0, COLOR16(R * 256), COLOR16(G * 256), COLOR16(B * 256), 255 * 256 };

		R=25; G=25; B=25;
		tvNormal[0] = tvNormal[1] = { 0, 0, COLOR16(R * 256), COLOR16(G * 256), COLOR16(B * 256), 255 * 256 };
	}
	else {
		m_crBkBar = GetSysColor(COLOR_BTNFACE);   // background tab bar

		m_crBN = m_crBkBar;                       // backgroung normal
		m_crBNL = ColorBrightness(+15, m_crBN);   // backgroung normal lighten (for light edge)
		m_crBND = ColorBrightness(-15, m_crBN);   // backgroung normal darken (for dark edge)

		m_crBS = 0x00f1dacc;                      // backgroung selected background
		m_crBSL = 0xc56a31;                       // backgroung selected lighten (for light edge)
		m_crBSD = ColorBrightness(-15, m_crBS);   // backgroung selected darken (for dark edge)

		m_crBH = 0x00f1dacc;                      // backgroung highlighted background
		m_crBHL = ColorBrightness(+15, m_crBH);   // backgroung highlighted lighten (for light edge)
		m_crBHD = ColorBrightness(-30, m_crBH);   // backgroung highlighted darken (for dark edge)

		m_crBSH = ColorBrightness(+20, m_crBS);   // backgroung selected highlighted background
		m_crBSHL =ColorBrightness(-20, m_crBSL);  // backgroung selected highlighted lighten (for light edge)
		m_crBSHD = ColorBrightness(-0, m_crBSH);  // backgroung selected highlighted darken (for dark edge)

		m_crTN = RGB(50, 50, 50);                 // text normal
		m_crTH = RGB(0, 0, 0);                    // text normal lighten
		m_crTS = 0xff;                            // text selected

		m_crBackground = RGB(255, 255, 255);      // background
	}

	if (::IsWindow(m_list.GetSafeHwnd())) ThemePlaylist();
	if (IsWindow(m_FilterEdit.GetSafeHwnd())) {
		if (AfxGetAppSettings().bUseDarkTheme) {
			m_FilterEdit.SetBkColor(m_crBND);
			m_FilterEdit.SetTextColor(m_crTH);
		} else {
			m_FilterEdit.SetBkColor(::GetSysColor(COLOR_WINDOW));
			m_FilterEdit.SetTextColor(::GetSysColor(COLOR_WINDOWTEXT));
		}
	}
}

int CPlayerPlaylistBar::TGetOffset()
{
	CClientDC dc(this);
	CDC mdc;
	mdc.CreateCompatibleDC(&dc);
	mdc.SelectObject(&tabFont);

	int widthOffset = 0;
	for (size_t i = 0; i < m_cntOffset; i++) {
		widthOffset += mdc.GetTextExtent(m_tabs[i].name).cx + WIDTH_TABBUTTON;
	}

	mdc.DeleteDC();

	return widthOffset;
}

bool CPlayerPlaylistBar::TNavigate()
{
	if (GetCurTab().type == PL_EXPLORER) {
		if(gallery.IsWindowVisible()) gallery.SetFocus(); else m_list.SetFocus();

		int item = m_list.GetNextItem(-1, LVNI_SELECTED);
		if (item < 0) {
			item++;
		}

		POSITION pos = FindPos(item);
		if (pos) {
			const auto& pli = curPlayList.GetAt(pos);
			if (pli.m_bDirectory && pli.m_fi.Valid()) {
				if(ReadOnlyTab()) { EnterFolder(pli.m_fi.GetPath()); return true; }
				CString path = pli.m_fi.GetPath();
				if (!path.IsEmpty()) {
					auto oldPath = path;

					const auto type = TGetPathType(path);
					switch (type) {
						case IT_DRIVE:
							break;
						case IT_PARENT:
							path.TrimRight(L"\\<");
							RemoveFileSpec(path);
							if (LastChar(path) == L':') {
								path = L".";
							}
							oldPath.TrimRight(L"\\<");
							break;
						case IT_FOLDER:
							path.TrimRight(L'>');
							break;
						default:
							return false;
					}
					AddSlash(path);

					curPlayList.RemoveAll();
					m_list.DeleteAllItems();

					TParseFolder(path);
					Refresh();

					if (type == IT_PARENT) {
						TSelectFolder(oldPath);
					} else {
						EnsureVisible(curPlayList.GetHeadPosition());
					}

					return true;
				}
			}
		}
	}

	return false;
}

bool CPlayerPlaylistBar::TSelectFolder(const CString& path)
{
	if (path.IsEmpty()) {
		return false;
	}

	POSITION pos = curPlayList.GetHeadPosition();
	while (pos) {
		const auto& pli = curPlayList.GetAt(pos);
		if (pli.m_bDirectory && pli.FindFolder(path)) {
			curPlayList.SetPos(pos);
			EnsureVisible(pos, false);
			return true;
		}
		curPlayList.GetNext(pos);
	}
	return false;
}

int CPlayerPlaylistBar::TGetFocusedElement() const
{
	for (int i = 0; i < m_list.GetItemCount(); i++) {
		if (m_list.GetItemState(i, LVIS_FOCUSED)) {
			return i;
		}
	}

	return 0;
}

void CPlayerPlaylistBar::CloseMedia() const
{
	if (m_nCurPlaybackListId == m_tabs[m_nCurPlayListIndex].id) {
		m_pMainFrame->SendMessageW(WM_COMMAND, ID_FILE_CLOSEPLAYLIST);
	}
}

std::vector<int> CPlayerPlaylistBar::SelectedRows()
{
	std::vector<int> rows;
	if(CombinedSearch() || m_nCurPlayListIndex>=m_tabs.size() || displayedTab!=GetCurTab().id) return rows;
	rows.reserve(m_list.GetSelectedCount());
	if(gallery.IsWindowVisible()) {
		// A metadata refresh can reorder rows between a click and the next paint.
		for(const auto& tile:gallery.tiles) {
			if(tile.tab!=displayedTab || !m_list.GetItemState(tile.row,LVIS_SELECTED)) continue;
			const auto pos=FindPos(tile.row);
			if(pos && curPlayList.GetAt(pos).m_id==tile.id) rows.push_back(tile.row);
		}
		std::sort(rows.begin(),rows.end());
	} else {
		for(auto p=m_list.GetFirstSelectedItemPosition();p;) rows.push_back(m_list.GetNextSelectedItem(p));
	}
	return rows;
}

void CPlayerPlaylistBar::RemoveSelected()
{
	if(m_nCurPlayListIndex>=m_tabs.size() || ReadOnlyTab() || CombinedSearch() || GetCurTab().type!=PL_BASIC) return;
	const auto rows=SelectedRows();
	if(rows.empty()) return;
	gallery.selected=gallery.anchor=gallery.reveal=-1;
	gallery.tiles.clear();
	Remove(rows);
}

void CPlayerPlaylistBar::SelectVisible()
{
	if(!gallery.IsWindowVisible()) m_list.SetItemState(-1,LVIS_SELECTED,LVIS_SELECTED);
	else {
		gallery.results.clear();
		m_list.SetItemState(-1,0,LVIS_SELECTED);
		for(const auto& tile:gallery.tiles) {
			if(CombinedSearch()) gallery.results.emplace(tile.tab,tile.id);
			else if(tile.tab==displayedTab) {
				const auto pos=FindPos(tile.row);
				if(pos && curPlayList.GetAt(pos).m_id==tile.id) m_list.SetItemState(tile.row,LVIS_SELECTED,LVIS_SELECTED);
			}
		}
		gallery.Invalidate(FALSE);
	}
	CWnd::Invalidate(FALSE);
}

void CPlayerPlaylistBar::CopyToClipboard()
{
	if(CombinedSearch()) {
		CString paths;
		std::map<std::pair<unsigned,UINT>,CString> selected;
		for(size_t i=0;i<m_tabs.size();++i) {
			auto& list=*m_pls[i];
			for(auto p=list.GetHeadPosition();p;) {
				const auto& item=list.GetNext(p);
				auto key=std::make_pair(m_tabs[i].id,item.m_id);
				if(gallery.results.count(key)) selected[key]=item.m_fi.GetPath();
			}
		}
		for(const auto& tile:gallery.tiles) {
			auto it=selected.find({tile.tab,tile.id});
			if(it==selected.end()) continue;
			if(!paths.IsEmpty()) paths+=L"\r\n";
			paths+=it->second;
		}
		if(!paths.IsEmpty()) CopyStringToClipboard(m_hWnd,paths);
		return;
	}
	const auto items=SelectedRows();
	if (items.size()) {
		CString str;
		for (const auto& item : items) {
			auto row=FindPos(item);
			if(!row) continue;
			CPlaylistItem& pli = curPlayList.GetAt(row);
			str = str.IsEmpty() ? pli.m_fi.GetPath() : str + L"\r\n" + pli.m_fi.GetPath();
			if (items.size() == 1) {
				for (const auto& fi : pli.m_auds) {
					str += L"\r\n" + fi.GetPath();
				}
			}
		}

		CopyStringToClipboard(this->m_hWnd, str);
	}
}

void CPlayerPlaylistBar::PasteFromClipboard()
{
	if(ReadOnlyTab() || GetCurTab().type!=PL_BASIC) return;
	std::list<CString> sl;
	if (m_pMainFrame->GetFromClipboard(sl)) {
		if (!(sl.size() == 1 && m_pMainFrame->OpenYoutubePlaylist(sl.front(), TRUE))) {
			// Append can re-sort the list. Restore selected entries by identity.
			const auto tab=displayedTab;
			std::map<UINT,UINT> states;
			int row=0;
			for(auto p=curPlayList.GetHeadPosition();p;++row) {
				const auto& item=curPlayList.GetNext(p);
				const UINT flags=m_list.GetItemState(row,LVIS_SELECTED|LVIS_FOCUSED);
				if(flags) states[item.m_id]=flags;
			}
			Append(sl, sl.size() > 1, nullptr);
			if(tab!=displayedTab || states.empty()) return;
			m_list.SetItemState(-1,0,LVIS_SELECTED|LVIS_FOCUSED);
			row=0;
			for(auto p=curPlayList.GetHeadPosition();p;++row) {
				auto found=states.find(curPlayList.GetNext(p).m_id);
				if(found!=states.end()) m_list.SetItemState(row,found->second,LVIS_SELECTED|LVIS_FOCUSED);
			}
			gallery.Invalidate(FALSE);
		}
	}
}

// Workers only enumerate. They never retain window handles, CPlaylist
// positions or references to tabs that can be moved/closed during a scan.
struct FolderScan {
	struct Entry {
		std::wstring path;
		bool directory;
		ULONGLONG bytes,stamp;
		bool operator==(const Entry& e) const {
			return path==e.path && directory==e.directory && bytes==e.bytes && stamp==e.stamp;
		}
	};
	std::wstring location;
	std::set<std::wstring> extensions;
	std::vector<Entry> rows;
	int flags=0;
	bool available=false;
	std::atomic<bool> done{false};
	bool Enumerate(const std::wstring& path,unsigned level) {
		if(level>128) return false;
		WIN32_FIND_DATAW data={};
		HANDLE handle=::FindFirstFileW((path+L"*").c_str(),&data);
		if(handle==INVALID_HANDLE_VALUE) return false;
		struct Close { HANDLE h; ~Close(){::FindClose(h);} } close{handle};
		bool any=false;
		do {
			if(data.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM)) continue;
			std::wstring name=data.cFileName;
			if(name==L"." || name==L"..") continue;
			const auto full=path+name;
			if(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) {
				const bool show=!level && (flags&1);
				bool nested=false;
				if((flags&2) || ((flags&32) && (show || level)))
					nested=Enumerate(full+L"\\",level+1);
				if(show && (!(flags&32) || nested)) rows.push_back({full,true,0,0});
				any|=nested;
			} else {
				const auto dot=name.rfind(L'.');
				std::wstring ext=dot==std::wstring::npos?L"":name.substr(dot+1);
				if(!ext.empty()) ::CharLowerBuffW(&ext[0],DWORD(ext.size()));
				if((flags&8) && !extensions.count(ext)) continue;
				any=true;
				if(!level || (flags&2)) rows.push_back({full,false,
					(ULONGLONG(data.nFileSizeHigh)<<32)|data.nFileSizeLow,
					(ULONGLONG(data.ftLastWriteTime.dwHighDateTime)<<32)|data.ftLastWriteTime.dwLowDateTime});
				if(level && !(flags&2)) return true;
			}
		} while(::FindNextFileW(handle,&data));
		if(!level) available=::GetLastError()==ERROR_NO_MORE_FILES;
		return any;
	}
	static void CALLBACK Run(PTP_CALLBACK_INSTANCE,void* context) {
		std::unique_ptr<std::shared_ptr<FolderScan>> work(static_cast<std::shared_ptr<FolderScan>*>(context));
		auto& job=**work;
		try { job.Enumerate(job.location,0); }
		catch(...) { job.available=false; }
		job.done.store(true);
	}
};

void CPlayerPlaylistBar::ScanFolders()
{
	if(layoutBusy || bTMenuPopup || m_bDragging || m_bEdit || dragTab>=0 || ::GetCapture() ||
		m_pMainFrame->GetLoadState()==MLS_LOADING || m_pMainFrame->GetLoadState()==MLS_CLOSING) return;
	const auto now=::GetTickCount64();
	bool hasFolders=false;
	for(size_t i=0;i<m_tabs.size();++i) {
		auto& tab=m_tabs[i];
		if(!tab.Folder()) continue;
		hasFolders=true;
		if(tab.scan) {
			if(tab.scan->done.load()) ApplyFolder(i);
			continue;
		}
		if(tab.nextScan && (!(tab.folderFlags&4) || now<tab.nextScan)) continue;
		auto job=std::make_shared<FolderScan>();
		job->location=tab.location.GetString();
		job->flags=tab.folderFlags;
		job->extensions.insert(L"iso");
		for(const auto& format:AfxGetAppSettings().m_Formats) {
			if(format.GetFileType()==TPlaylist) continue;
			CString types=format.GetExts(); types.MakeLower();
			int at=0;
			while(at>=0) {
				CString ext=types.Tokenize(L" ",at);
				if(!ext.IsEmpty()) job->extensions.insert(ext.GetString());
			}
		}
		auto ctx=new std::shared_ptr<FolderScan>(job);
		if(::TrySubmitThreadpoolCallback(FolderScan::Run,ctx,nullptr)) tab.scan=job;
		else delete ctx;
	}
	if(!hasFolders) KillTimer(73);
}

void CPlayerPlaylistBar::ApplyFolder(size_t index)
{
	auto& tab=m_tabs[index];
	auto job=std::move(tab.scan);
	tab.nextScan=::GetTickCount64()+3000;
	bool active=index==m_nCurPlayListIndex;
	if(!job->available) {
		if(!tab.unavailable) {
			tab.unavailable=true;
			gallery.Invalidate(FALSE);
			TDrawBar();
		}
		return; // An unplugged drive must not erase the last good view.
	}
	if(tab.unavailable) { tab.unavailable=false; TDrawBar(); gallery.Invalidate(FALSE); }
	if(tab.snapshot && tab.snapshot->flags==job->flags && tab.snapshot->location==job->location &&
		tab.snapshot->rows==job->rows) return;
	auto last=std::move(tab.snapshot);
	tab.snapshot=job;
	std::map<std::wstring,ULONGLONG> stamps;
	if(last) for(const auto& row:last->rows) stamps.emplace(row.path,row.stamp);
	auto& list=*m_pls[index];
	CString playing,selected;
	const int top=active?m_list.GetTopIndex():0;
	const int offset=gallery.offset;
	if(auto p=list.GetPos()) playing=list.GetAt(p).m_fi.GetPath();
	if(active) {
		if(auto p=FindPos(TGetFocusedElement())) selected=list.GetAt(p).m_fi.GetPath();
		CancelProbe();
		displayedTab=0;
		m_list.DeleteAllItems();
	}
	std::map<std::wstring,CPlaylistItem> previous;
	for(auto p=list.GetHeadPosition();p;) {
		const auto& item=list.GetNext(p);
		previous.emplace(item.m_fi.GetPath().GetString(),item);
	}
	list.RemoveAll();
	UINT rank=0;
	for(const auto& entry:job->rows) {
		CPlaylistItem item;
		auto found=previous.find(entry.path);
		if(found!=previous.end() && found->second.fileBytes==entry.bytes && stamps[entry.path]==entry.stamp) item=found->second;
		item.m_fi=CStringW(entry.path.c_str());
		item.m_bDirectory=entry.directory;
		item.fileBytes=entry.bytes;
		item.manualRank=++rank;
		if(entry.directory) item.m_label=CString(L"[")+GetFileName(item.m_fi.GetPath())+L"]";
		auto pos=list.AddTail(item);
		if(!playing.IsEmpty() && !playing.CompareNoCase(entry.path.c_str())) list.SetPos(pos);
	}
	list.CalcCountFiles();
	if(!active && !CombinedSearch()) return;
	gallery.tiles.clear();
	gallery.selected=gallery.reveal=gallery.anchor=-1;
	if(active) {
		Refresh();
		if(!selected.IsEmpty()) {
			int selectedRow=0;
			for(auto p=list.GetHeadPosition();p;++selectedRow) {
				const auto row=p;
				if(!list.GetNext(p).m_fi.GetPath().CompareNoCase(selected)) {
					EnsureVisible(row,false);
					gallery.selected=selectedRow;
					break;
				}
			}
		}
		CRect row;
		if(top>=0 && m_list.GetItemRect(0,row,LVIR_BOUNDS))
			m_list.Scroll(CSize(0,(top-m_list.GetTopIndex())*row.Height()));
		gallery.offset=offset;
		if(!query.IsEmpty()) gallery.selected=-1;
		gallery.reveal=-1;
	}
	gallery.Invalidate(FALSE);
}

void CPlayerPlaylistBar::EnterFolder(CString path)
{
	if(!ReadOnlyTab()) return;
	auto& tab=GetCurTab();
	path=GetAddSlash(path);
	if(path.Left(tab.root.GetLength()).CompareNoCase(tab.root) || path.Find(L"\\..\\")>=0) return;
	if(path.CompareNoCase(tab.location)) {
		tab.location=path;
		tab.snapshot.reset();
		CancelProbe();
		displayedTab=0;
		m_list.DeleteAllItems();
		curPlayList.RemoveAll();
		curPlayList.CalcCountFiles();
		gallery.offset=0;
		gallery.tiles.clear();
		Refresh();
		TSaveSettings();
	}
	tab.nextScan=0;
	tab.scan.reset();
	SetTimer(73,350,nullptr);
	ScanFolders();
}

void CPlayerPlaylistBar::FolderCommand(UINT id)
{
	if(id==ID_FOLDER_OPEN) { AddTabDialog(2); return; }
	if(!ReadOnlyTab()) return;
	auto& tab=GetCurTab();
	if(id==ID_FOLDER_ROOT) EnterFolder(tab.root);
	else if(id==ID_FOLDER_UP) {
		if(tab.location.GetLength()<=tab.root.GetLength()) return;
		CString parent=tab.location;
		parent.TrimRight(L'\\');
		EnterFolder(parent.Left(parent.ReverseFind(L'\\')+1));
	} else EnterFolder(tab.location);
}

void CPlayerPlaylistBar::AddTabDialog(int kind)
{
	CString name;
	name.Format(L"%s %u",ResStr(IDS_PLAYLIST_NAME).GetString(),unsigned(m_tabs.size()+1));
	CPlaylistNameDlg dlg(name,this);
	dlg.addMode=true;
	dlg.existing=kind==1;
	dlg.folder=kind==2;
	if(dlg.DoModal()!=IDOK || dlg.m_name.IsEmpty()) return;
	if(dlg.folder) {
		if(!::PathIsDirectoryW(dlg.path)) return;
		SavePlaylist();
		curPlayList.m_nFocused_idx=TGetFocusedElement();
		tab_t tab;
		tab.type=PL_EXPLORER;
		tab.id=GetNextId();
		tab.name=dlg.m_name;
		tab.name.Replace(L';',L'_'); tab.name.Replace(L'|',L'_');
		tab.root=tab.location=GetAddSlash(dlg.path);
		tab.folderFlags=dlg.flags;
		tab.sort=WORD(512|AfxGetAppSettings().folderOrder);
		unsigned n=0;
		do {
			tab.mpcpl_fn.Format(L"Folder%u.mpcpl",++n);
		} while(std::any_of(m_tabs.begin(),m_tabs.end(),[&](const tab_t& t){return !t.mpcpl_fn.CompareNoCase(tab.mpcpl_fn);}));
		const size_t index=m_nCurPlayListIndex+1;
		m_tabs.insert(m_tabs.begin()+index,tab);
		m_pls.insert(m_pls.begin()+index,DNew CPlaylist);
		m_nCurPlayListIndex=index;
		TSelectTab();
		TEnsureVisible(index);
		EnterFolder(tab.root);
	} else if(dlg.existing) {
		if(!IsSavedPlaylist(dlg.path) || !::PathFileExistsW(dlg.path)) return;
		NewBasicTab(dlg.m_name,dlg.path);
		Append(dlg.path);
	} else {
		NewBasicTab(dlg.m_name,L"");
		SavePlaylist();
	}
}

void CPlayerPlaylistBar::DrawFolder(CDC& dc,CRect rect,const CPlaylistItem& item)
{
	const int saved=dc.SaveDC();
	dc.IntersectClipRect(rect);
	dc.FillSolidRect(rect,RGB(32,33,38));
	const auto c=rect.CenterPoint();
	const int unit=std::max(1,std::min(rect.Width()/10,rect.Height()/9));
	dc.FillSolidRect(c.x-3*unit,c.y-3*unit,3*unit,unit,RGB(176,124,232));
	dc.FillSolidRect(c.x-3*unit,c.y-2*unit,6*unit,3*unit,RGB(203,165,250));
	rect.top=c.y+unit;
	dc.SetTextColor(RGB(240,240,240));
	dc.SetBkMode(TRANSPARENT);
	dc.DrawTextW(item.GetLabel(),rect,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
	dc.RestoreDC(saved);
}

void CPlayerPlaylistBar::NewBasicTab(const CString& name, const CString& source)
{
	SavePlaylist();
	curPlayList.m_nFocused_idx=TGetFocusedElement();
	tab_t tab;
	tab.name=name;
	tab.id=GetNextId();
	CString base;
	AfxGetMyApp()->GetAppSavePath(base);
	for(unsigned n=1;;++n) {
		tab.mpcpl_fn.Format(L"Playlist%u.mpcpl",n);
		if((!source.IsEmpty() && !tab.mpcpl_fn.CompareNoCase(GetFileName(source))) ||
			(!base.IsEmpty() && ::PathFileExistsW(base+tab.mpcpl_fn))) continue;
		if(std::none_of(m_tabs.begin(),m_tabs.end(),[&](const tab_t& t){
			return !t.mpcpl_fn.CompareNoCase(tab.mpcpl_fn);
		})) break;
	}
	const size_t index=m_nCurPlayListIndex+1;
	m_tabs.insert(m_tabs.begin()+index,tab);
	m_pls.insert(m_pls.begin()+index,DNew CPlaylist);
	m_nCurPlayListIndex=index;
	TSelectTab();
	TEnsureVisible(index);
	TCalcLayout();
}

void CPlayerPlaylistBar::SavePresentation()
{
	auto& profile=AfxGetProfile();
	profile.WriteInt(L"Playlist View",L"Flags",displayFlags);
	profile.WriteInt(L"Playlist View",L"Layout",galleryLayout);
	profile.WriteBool(L"Playlist View",L"FilteredTabs",filteredTabs);
	profile.WriteBool(L"Playlist View",L"SearchAll",allTabs);
}

void CPlayerPlaylistBar::ToggleAll()
{
	allTabs=!allTabs;
	searchAll.Invalidate(FALSE);
	SavePresentation();
	m_pMainFrame->SyncPlaylistDockPreferences();
	SearchChanged();
}

void CPlayerPlaylistBar::ClearSearch()
{
	m_FilterEdit.SetWindowTextW(L"");
	m_FilterEdit.SetFocus();
}

void CPlayerPlaylistBar::SearchChanged()
{
	if(clearSearch.GetSafeHwnd() && m_FilterEdit.GetSafeHwnd() &&
		!!(clearSearch.GetStyle()&WS_VISIBLE)!=!!(AfxGetAppSettings().bShowPlaylistSearchBar && ::GetWindowTextLengthW(m_FilterEdit.GetSafeHwnd())))
		TCalcREdit();
	if(!gallery.GetSafeHwnd() || m_nCurPlayListIndex>=m_tabs.size()) return;
	query.Empty();
	if(AfxGetAppSettings().bShowPlaylistSearchBar && GetCurTab().Browser()) {
		m_FilterEdit.GetWindowTextW(query);
		query.Trim().MakeLower();
	}
	gallery.offset=0;
	gallery.selected=gallery.reveal=gallery.anchor=-1;
	if(gallery.hint.GetSafeHwnd()) { gallery.hint.Pop(); gallery.hint.DelTool(&gallery); }
	gallery.hovered=-1;
	gallery.tiles.clear();
	gallery.results.clear();
	if(orientationFilter>=0 || !query.IsEmpty()) m_list.SetItemState(-1,0,LVIS_SELECTED);
	matchingTabs.clear();
	SyncGallery();
	TDrawBar();
}

void CPlayerPlaylistBar::SyncGallery()
{
	if(!gallery.GetSafeHwnd() || m_nCurPlayListIndex>=m_tabs.size()) return;
	const bool show=GetCurTab().Browser() &&
		(orientationFilter>=0 || !query.IsEmpty() || (ThumbnailHeight() && (galleryLayout || (displayFlags&(Only|Uniform)))));
	if(show) {
		CRect r; m_list.GetWindowRect(r); ScreenToClient(r);
		const DWORD scroll=ThumbnailHeight() && galleryLayout==1 ? WS_HSCROLL : WS_VSCROLL;
		if((gallery.GetStyle()&(WS_HSCROLL|WS_VSCROLL))!=scroll)
			gallery.ModifyStyle(WS_HSCROLL|WS_VSCROLL,scroll,SWP_FRAMECHANGED);
		CRect current; gallery.GetWindowRect(current); ScreenToClient(current);
		if(current!=r || !(gallery.GetStyle()&WS_VISIBLE))
			gallery.SetWindowPos(&wndTop,r.left,r.top,r.Width(),r.Height(),SWP_NOACTIVATE|SWP_SHOWWINDOW);
		gallery.Invalidate(FALSE);
	} else if(gallery.GetStyle()&WS_VISIBLE) gallery.ShowWindow(SW_HIDE);
	if(bool(m_list.GetStyle()&WS_VISIBLE)==show) m_list.ShowWindow(show?SW_HIDE:SW_SHOWNA);
	if(show && GetFocus()==&m_list) gallery.SetFocus();
	if(!show && GetFocus()==&gallery) m_list.SetFocus();
}

void CPlayerPlaylistBar::DrawOverlay(CDC& dc, CRect box, const CPlaylistItem& item)
{
	if(!(displayFlags&(Number|Resolution|Filename|Duration))) return;
	int saved=dc.SaveDC();
	dc.IntersectClipRect(box);
	dc.SetBkMode(TRANSPARENT);
	box.DeflateRect(3,2);
	const int line=dc.GetTextExtent(L"Ag",2).cy;
	auto draw=[&](CString left,CString right,int y,bool preferLeft) {
		CRect row(box.left,y,box.right,y+line);
		if(row.Width()<1) return;
		int width=right.IsEmpty()?0:dc.GetTextExtent(right).cx;
		if(width>row.Width() || (preferLeft && width+dc.GetTextExtent(left).cx+4>row.Width())) {
			right.Empty(); width=0;
		}
		auto label=[&](const CString& value,CRect area,UINT align) {
			if(value.IsEmpty() || area.Width()<=0) return;
			UINT flags=DT_NOPREFIX|DT_SINGLELINE|DT_END_ELLIPSIS|align;
			area.OffsetRect(1,1); dc.SetTextColor(RGB(0,0,0)); dc.DrawText(value,area,flags);
			area.OffsetRect(-1,-1); dc.SetTextColor(AfxGetAppSettings().PlaylistColor(CAppSettings::OverlayText,RGB(255,255,255))); dc.DrawText(value,area,flags);
		};
		label(right,row,DT_RIGHT);
		if(width) row.right-=width+5;
		label(left,row,DT_LEFT);
	};
	CString number,res,name,time;
	if(displayFlags&Number) number.Format(L"#%u",item.manualRank);
	if(displayFlags&Resolution) {
		int i=item.dimensions.Find(L" x ");
		if(i>=0) res=item.dimensions.Mid(i+3)+L"p";
	}
	if(displayFlags&Filename) {
		name=GetFileName(item.m_fi.GetPath());
		if(!(displayFlags&Extension)) name=GetRemoveFileExt(name);
	}
	if(displayFlags&Duration) time=item.GetLabel(1);
	draw(number,res,box.top,true);
	if(box.Height()>=2*line || (number.IsEmpty() && res.IsEmpty())) draw(name,time,box.bottom-line,false);
	dc.RestoreDC(saved);
}

void CPlayerPlaylistBar::Gallery::Paint()
{
	CPaintDC screen(this);
	CRect client; GetClientRect(client);
	const int w=client.Width(), h=client.Height();
	if(w<1 || h<1 || !bar->displayedTab || bar->m_nCurPlayListIndex>=bar->m_tabs.size() ||
		bar->GetCurTab().id!=bar->displayedTab) return;
	CDC dc; CBitmap buffer;
	if(!dc.CreateCompatibleDC(&screen) || !buffer.CreateCompatibleBitmap(&screen,w,h)) return;
	auto old=dc.SelectObject(&buffer);
	auto font=dc.SelectObject(&bar->m_font);
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(bar->m_crTH);
	dc.FillSolidRect(client,bar->m_crBND);
	const int line=dc.GetTextExtent(L"Ag",2).cy+4;
	const bool search=!bar->query.IsEmpty();
	const bool only=bar->ThumbnailHeight() && (bar->displayFlags&Only);
	const bool textResults=!bar->ThumbnailHeight();
	const int mode=textResults ? 0 : bar->galleryLayout;
	const bool combined=bar->CombinedSearch();
	const bool showSource=combined && !only && AfxGetAppSettings().showPlaylistSource;
	const int caption=mode && !only ? line*(showSource?2:1) : 0;
	horizontal=mode==1;
	const int width=bar->ScaleX(bar->ViewWidth());
	const int height=std::max(1,bar->ThumbnailHeight());
	const int gap=3;
	struct Source { const CPlaylistItem* item; size_t tab; double ratio; bool playing; int row;
		ULONGLONG key=0; CString text;
	};
	std::vector<Source> sources;
	std::vector<unsigned> matches;
	tiles.clear();
	for(size_t t=0;t<bar->m_tabs.size();++t) {
		const auto& tab=bar->m_tabs[t];
		if(!tab.Browser() || ((!search || !bar->allTabs) && t!=bar->m_nCurPlayListIndex)) continue;
		auto& list=*bar->m_pls[t];
		int row=0;
		bool found=false;
		for(auto p=list.GetHeadPosition();p;++row) {
			const bool playing=tab.id==bar->m_nCurPlaybackListId && p==list.GetPos();
			const auto& item=list.GetNext(p);
			if(bar->orientationFilter>=0 && !item.m_bDirectory && Orientation(item)!=bar->orientationFilter) continue;
			if(search) {
				if(item.m_bDirectory) continue;
				CString key=item.GetLabel()+L" "+item.m_fi.GetPath();
				if(key.MakeLower().Find(bar->query)<0) continue;
				if(!found) matches.push_back(tab.id);
				found=true;
				if(bar->filteredTabs && t!=bar->m_nCurPlayListIndex) break;
			}
			sources.push_back({&item,t,item.previewAspect,playing,row});
		}
	}
	if(combined && bar->combinedSort) {
		const int field=bar->combinedSort&255;
		const bool desc=!!(bar->combinedSort&256);
		for(auto& source:sources) {
			const auto& item=*source.item;
			switch(field) {
			case COL_NUMBER: source.key=item.manualRank; break;
			case COL_TIME: source.key=item.m_duration>0?item.m_duration:0; break;
			case COL_RES: source.key=item.pixels; break;
			case COL_BYTES: source.key=item.fileBytes; break;
			case SORT_ORIENTATION: source.key=Orientation(item); break;
			case FIELD_COUNT: source.text=bar->m_tabs[source.tab].name; break;
			default: source.text=bar->FieldText(item,field); break;
			}
		}
		std::stable_sort(sources.begin(),sources.end(),[desc](const Source& a,const Source& b){
			const bool missingA=!a.key && a.text.IsEmpty(),missingB=!b.key && b.text.IsEmpty();
			if(missingA!=missingB) return !missingA;
			int cmp=a.key!=b.key?(a.key<b.key?-1:1) : ::StrCmpLogicalW(a.text,b.text);
			return desc?cmp>0:cmp<0;
		});
	}
	for(const auto& source:sources)
		tiles.push_back({bar->m_tabs[source.tab].id,source.item->m_id,source.row,CRect(0,0,0,0)});
	if(combined) {
		std::set<std::pair<unsigned,UINT>> visibleSelection;
		for(const auto& tile:tiles) if(results.count({tile.tab,tile.id})) visibleSelection.emplace(tile.tab,tile.id);
		results.swap(visibleSelection);
		auto counts=bar->CommandRect(3);
		bar->InvalidateRect(&counts,FALSE);
	}
	if(matches!=bar->matchingTabs) { bar->matchingTabs.swap(matches); bar->TDrawBar(); }
	int extent=0;
	const int thumbWidth=std::min(width,only?w:std::max(1,w*2/3));
	const auto infoMask=AfxGetAppSettings().playlistInfo;
	const bool fixedVertical=only && !(bar->displayFlags&Uniform);
	for(size_t i=0;i<tiles.size();) {
		if(mode==2) {
			size_t end=i;
			double sum=0;
			while(end<tiles.size()) {
				double next=sum+sources[end].ratio;
				if(end>i && ((next+sum)*height>2*w || next*8+gap*int(end-i)>w)) break;
				sum=next; ++end;
			}
			const int usable=std::max(1,w-gap*(int(end-i)-1));
			double scale=usable/sum;
			if(end==tiles.size()) scale=std::min(scale,double(height));
			int rowHeight=std::max(1,int(scale+0.5)),left=0;
			double edge=0;
			for(;i<end;++i) {
				edge+=scale*sources[i].ratio;
				int right=int(edge+0.5);
				tiles[i].box.SetRect(left,extent,right,extent+rowHeight+caption);
				left=right+gap; edge+=gap;
			}
			extent+=rowHeight+caption+gap;
		} else {
			double ratio=sources[i].ratio;
			auto& box=tiles[i++].box;
			if(horizontal) {
				const int cy=std::max(1,std::min(width,h-caption));
				int cx=std::max(1,int(cy*ratio+0.5));
				box.SetRect(extent,(h-cy-caption)/2,extent+cx,(h+cy+caption)/2);
				extent+=cx+gap;
			} else {
				int cy=textResults?line*2+6:fixedVertical?height:std::max(1,int(thumbWidth/ratio+0.5));
				if(!only && !textResults) {
					int lines=showSource?1:0;
					for(int f=0;f<FIELD_COUNT;++f) if(infoMask&(1<<f)) ++lines;
					cy=std::max(cy,lines*line);
				}
				int left=only && !textResults?(w-thumbWidth)/2:0;
				box.SetRect(left,extent,w-left,extent+cy);
				extent+=cy+gap;
			}
		}
	}
	const int page=horizontal?w:h;
	limit=std::max(0,extent-gap-page);
	for(int i=0;i<int(tiles.size());++i) {
		auto& tile=tiles[i];
		if(tile.row==reveal && tile.tab==bar->displayedTab) {
			int start=horizontal?tile.box.left:tile.box.top;
			int end=horizontal?tile.box.right:tile.box.bottom;
			if(start<offset || end>offset+page) offset=std::max(start,end-page);
			break;
		}
	}
	reveal=-1;
	offset=std::clamp(offset,0,limit);
	SCROLLINFO info={sizeof(info),SIF_RANGE|SIF_POS|SIF_PAGE|SIF_DISABLENOSCROLL};
	info.nMax=limit+page-1;
	info.nPage=page;
	info.nPos=offset;
	SetScrollInfo(horizontal?SB_HORZ:SB_VERT,&info,TRUE);
	if(!textResults) {
		if(!images) images=std::make_shared<PlaylistThumbnails>(GetSafeHwnd());
		size_t visibleCount=0;
		for(const auto& tile:tiles) {
			const auto& box=tile.box;
			if(horizontal ? (box.right>offset && box.left<offset+w) : (box.bottom>offset && box.top<offset+h))
				++visibleCount;
		}
		images->SetViewport(visibleCount);
	}
	for(int i=0;i<int(tiles.size());++i) {
		auto& tile=tiles[i];
		auto& r=tile.box;
		r.OffsetRect(horizontal?-offset:0,horizontal?0:-offset);
		CRect visible;
		if(!visible.IntersectRect(client,r)) continue;
		const auto& source=sources[i];
		const auto& item=*source.item;
		const auto& settings=AfxGetAppSettings();
		const bool chosen=combined ? results.count({tile.tab,tile.id})!=0 : bar->displayedTab==bar->m_tabs[source.tab].id ?
			!!bar->m_list.GetItemState(source.row,LVIS_SELECTED) : i==selected;
		const int ink=source.playing?CAppSettings::PlayingText:chosen?CAppSettings::SelectedText:
			textResults?CAppSettings::ListText:CAppSettings::ThumbInfo;
		dc.SetTextColor(settings.PlaylistColor(ink,bar->m_crTH));
		auto text=[&](CString value,int x,int y) {
			CRect area(x,y,r.right-4,y+line);
			dc.DrawText(value,area,DT_NOPREFIX|DT_SINGLELINE|DT_END_ELLIPSIS);
		};
		if(textResults) {
			text(item.GetLabel(),6,r.top+3);
			text(bar->m_tabs[source.tab].name+L"  /  "+bar->FieldText(item,COL_NUMBER),6,r.top+3+line);
		} else {
			CRect image=r;
			if(caption) {
				image.bottom-=caption;
				text(item.GetLabel(),r.left+3,image.bottom);
				if(showSource) text(bar->m_tabs[source.tab].name,r.left+3,image.bottom+line);
			} else if(!only) {
				image.right=thumbWidth;
				int y=r.top;
				if(showSource) { text(bar->m_tabs[source.tab].name,image.right+6,y); y+=line; }
				const auto mask=AfxGetAppSettings().playlistInfo;
				for(int f=0;f<FIELD_COUNT;++f) if(mask&(1<<f)) {
					CString value=bar->FieldText(item,f);
					if(!value.IsEmpty()) { text(value,image.right+6,y); y+=line; }
				}
			}
			if(item.m_bDirectory) bar->DrawFolder(dc,image,item);
			else { images->Draw(dc,image,item.m_fi.GetPath()); bar->DrawOverlay(dc,image,item); }
		}
		if(chosen) DrawPlaylistSelection(dc,r);
		if(source.playing) {
			const COLORREF playing=settings.PlaylistColor(CAppSettings::PlayingText,RGB(80,198,143));
			CRect outline=r;
			for(int stroke=0;stroke<3 && outline.Width()>2 && outline.Height()>2;++stroke) {
				dc.Draw3dRect(outline,playing,playing);
				outline.DeflateRect(1,1);
			}
		}
	}
	if(!search && bar->orientationFilter<0 && tiles.empty() && bar->ReadOnlyTab()) {
		const auto& tab=bar->GetCurTab();
		dc.DrawText(tab.unavailable?L"Folder unavailable":tab.scan?L"Reading folder...":L"No media",-1,client,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	}
	if((search || bar->orientationFilter>=0) && tiles.empty()) dc.DrawText(L"No matches",-1,client,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	screen.BitBlt(0,0,w,h,&dc,0,0,SRCCOPY);
	dc.SelectObject(font); dc.SelectObject(old);
}

int CPlayerPlaylistBar::Gallery::Hit(CPoint point) const
{
	for(int i=0;i<int(tiles.size());++i) if(tiles[i].box.PtInRect(point)) return i;
	return -1;
}

void CPlayerPlaylistBar::Gallery::TrackSource(MSG* message)
{
	const int index=(bar->ReadOnlyTab() || (bar->CombinedSearch() && (bar->displayFlags&Only))) && AfxGetAppSettings().bShowPlaylistTooltip?
		Hit(CPoint(message->lParam)):-1;
	if(index!=hovered) {
		if(hint.GetSafeHwnd()) { hint.Pop(); hint.DelTool(this); }
		hovered=index;
		if(index>=0 && (hint.GetSafeHwnd() || hint.Create(this,TTS_ALWAYSTIP|TTS_NOPREFIX))) {
			for(const auto& tab:bar->m_tabs) if(tab.id==tiles[index].tab) {
				hint.AddTool(this,tab.Folder()?tab.location:tab.name);
				break;
			}
		}
	}
	if(hint.GetSafeHwnd() && index>=0) hint.RelayEvent(message);
}

void CPlayerPlaylistBar::Gallery::ScrollTo(int value)
{
	if(hint.GetSafeHwnd()) { hint.Pop(); hint.DelTool(this); }
	hovered=-1;
	offset=std::clamp(value,0,limit);
	Invalidate(FALSE);
	UpdateWindow();
}

void CPlayerPlaylistBar::Gallery::Choose(int index,bool play)
{
	if(index<0 || index>=int(tiles.size())) return;
	const Tile tile=tiles[index];
	selected=index;
	Invalidate(FALSE);
	if(!play && bar->CombinedSearch()) {
		const bool ctrl=::GetKeyState(VK_CONTROL)<0;
		const bool shift=::GetKeyState(VK_SHIFT)<0;
		if(!ctrl) results.clear();
		if(shift && anchor>=0 && anchor<int(tiles.size())) {
			for(int i=std::min(anchor,index);i<=std::max(anchor,index);++i)
				results.emplace(tiles[i].tab,tiles[i].id);
		} else {
			const auto key=std::make_pair(tile.tab,tile.id);
			if(!ctrl || !results.erase(key)) results.insert(key);
			anchor=index;
		}
		bar->CWnd::Invalidate(FALSE);
		return;
	}
	if(tile.tab!=bar->displayedTab) {
		if(!play) {
			CRect client; GetClientRect(client);
			if(tile.box.top<0) ScrollTo(offset+tile.box.top);
			else if(tile.box.bottom>client.bottom) ScrollTo(offset+tile.box.bottom-client.bottom);
			return;
		}
		size_t t=0;
		while(t<bar->m_tabs.size() && bar->m_tabs[t].id!=tile.tab) ++t;
		if(t==bar->m_tabs.size()) return;
		bar->SavePlaylist();
		bar->GetCurPlayList().m_nFocused_idx=bar->TGetFocusedElement();
		bar->m_nCurPlayListIndex=t;
		bar->TSelectTab();
		bar->TEnsureVisible(t);
	}
	auto& list=bar->GetCurPlayList();
	auto p=list.FindIndex(tile.row);
	if(!p || list.GetAt(p).m_id!=tile.id) {
		for(p=list.GetHeadPosition();p && list.GetAt(p).m_id!=tile.id;) list.GetNext(p);
	}
	if(!p) return;
	if(play && !bar->query.IsEmpty()) bar->m_FilterEdit.SetWindowTextW(L"");
	const int row=bar->FindItem(p);
	if(row>=0 && !(play && bar->m_list.GetItemState(row,LVIS_SELECTED))) {
		auto& native=bar->m_list;
		const bool ctrl=!play && (::GetKeyState(VK_CONTROL)&0x8000)!=0;
		const bool shift=!play && (::GetKeyState(VK_SHIFT)&0x8000)!=0;
		if(!ctrl) native.SetItemState(-1,0,LVIS_SELECTED);
		if(shift && anchor>=0 && anchor<int(tiles.size()) && tiles[anchor].tab==tile.tab) {
			const int first=std::min(anchor,index),last=std::max(anchor,index);
			for(int i=first;i<=last;++i)
				if(tiles[i].tab==tile.tab) native.SetItemState(tiles[i].row,LVIS_SELECTED,LVIS_SELECTED);
		} else {
			const bool wasSelected=!!native.GetItemState(row,LVIS_SELECTED);
			native.SetItemState(row,ctrl && wasSelected?0:LVIS_SELECTED,LVIS_SELECTED);
			anchor=index;
		}
		native.SetItemState(-1,0,LVIS_FOCUSED);
		native.SetItemState(row,LVIS_FOCUSED,LVIS_FOCUSED);
	}
	if(play) {
		if(list.GetAt(p).m_bDirectory) { bar->EnterFolder(list.GetAt(p).m_fi.GetPath()); return; }
		list.SetPos(p);
		bar->m_pMainFrame->OpenCurPlaylistItem();
	}
}

LRESULT CPlayerPlaylistBar::Gallery::WindowProc(UINT message,WPARAM wp,LPARAM lp)
{
	switch(message) {
	case WM_VSCROLL: case WM_HSCROLL: {
		SCROLLINFO info={sizeof(info),SIF_PAGE|SIF_TRACKPOS};
		::GetScrollInfo(m_hWnd,horizontal?SB_HORZ:SB_VERT,&info);
		switch(LOWORD(wp)) {
		case SB_THUMBTRACK: case SB_THUMBPOSITION: ScrollTo(info.nTrackPos); break;
		case SB_LINEUP: ScrollTo(offset-48); break;
		case SB_LINEDOWN: ScrollTo(offset+48); break;
		case SB_PAGEUP: ScrollTo(offset-int(info.nPage)); break;
		case SB_PAGEDOWN: ScrollTo(offset+int(info.nPage)); break;
		case SB_TOP: ScrollTo(0); break;
		case SB_BOTTOM: ScrollTo(limit); break;
		}
		return 0;
	}
	case WM_PAINT: Paint(); return 0;
	case WM_ERASEBKGND: return 1;
	case WM_DESTROY:
		if(images) images->Close();
		images.reset();
		break;
	case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
		SetFocus();
		Choose(Hit(CPoint(lp)),message==WM_LBUTTONDBLCLK);
		return 0;
	case WM_CONTEXTMENU:
		bar->OnContextMenu(this,CPoint(lp));
		return 0;
	case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
		ScrollTo(offset+MulDiv(GET_WHEEL_DELTA_WPARAM(wp),message==WM_MOUSEWHEEL?-96:96,WHEEL_DELTA));
		return 0;
	case WM_GETDLGCODE: return DLGC_WANTARROWS|DLGC_WANTCHARS;
	case WM_RBUTTONDOWN: {
		const int hit=Hit(CPoint(lp));
		if(hit>=0 && (bar->CombinedSearch() ? !results.count({tiles[hit].tab,tiles[hit].id}) : (tiles[hit].tab!=bar->displayedTab ||
			!bar->m_list.GetItemState(tiles[hit].row,LVIS_SELECTED)))) Choose(hit,false);
		return 0;
	}
	case WM_KEYDOWN: {
		CRect r; GetClientRect(r);
		int page=horizontal?r.Width():r.Height();
		switch(wp) {
		case 'C':
			if(::GetKeyState(VK_CONTROL)&0x8000) { bar->CopyToClipboard(); return 0; }
			break;
		case 'V':
			if(::GetKeyState(VK_CONTROL)&0x8000) {
				if(bar->GetCurTab().type==PL_BASIC) bar->PasteFromClipboard();
				return 0;
			}
			break;
		case 'A':
			if(::GetKeyState(VK_CONTROL)&0x8000) {
				bar->SelectVisible();
				Invalidate(FALSE);
				return 0;
			}
			break;
		case VK_HOME: ScrollTo(0); return 0;
		case VK_END: ScrollTo(limit); return 0;
		case VK_NEXT: ScrollTo(offset+page); return 0;
		case VK_PRIOR: ScrollTo(offset-page); return 0;
		case VK_BACK: if(bar->ReadOnlyTab()) bar->FolderCommand(ID_FOLDER_UP); return 0;
		case VK_DELETE:
			if(GetKeyState(VK_SHIFT)>=0) bar->RemoveSelected();
			return 0;
		case VK_LEFT: case VK_UP: Choose(std::max(0,selected-1),false); return 0;
		case VK_RIGHT: case VK_DOWN: Choose(selected+1,false); return 0;
		case VK_RETURN: Choose(std::max(0,selected),true); return 0;
		case VK_ESCAPE: bar->m_FilterEdit.SetWindowTextW(L""); return 0;
		}
		break;
	}
	}
	return CWnd::WindowProc(message,wp,lp);
}
