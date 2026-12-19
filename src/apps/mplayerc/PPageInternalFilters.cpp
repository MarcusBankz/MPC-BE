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
#include "PPageInternalFilters.h"
#include "MainFrm.h"
#include "filters/switcher/AudioSwitcher/IAudioSwitcherFilter.h"
#include "ComPropertySheet.h"
#include "filters/parser/AviSplitter/AviSplitter.h"
#include "filters/parser/MpegSplitter/MpegSplitter.h"
#include "filters/parser/MatroskaSplitter/MatroskaSplitter.h"
#include "filters/reader/CDDAReader/CDDAReader.h"
#include "filters/reader/VTSReader/VTSReader.h"
#include "filters/transform/MPCVideoDec/MPCVideoDec.h"
#include "filters/transform/DVDVideoDecoder/MpcDvdVideoDecoder.h"
#include "filters/transform/MpaDecFilter/MpaDecFilter.h"

static filter_t s_source_filters[] = {
	{L"AC3",						SOURCE_FILTER, SRC_AC3,				0},
	{L"AIFF",						SOURCE_FILTER, SRC_AIFF,			0},
	{L"AMR",						SOURCE_FILTER, SRC_AMR,				0},
	{L"AVI",						SOURCE_FILTER, SRC_AVI,				IDS_SRC_AVI},
	{L"APE",						SOURCE_FILTER, SRC_APE,				0},
	{L"Bink Video",					SOURCE_FILTER, SRC_BINK,			0 },
	{L"CDDA (Audio CD)",			SOURCE_FILTER, SRC_CDDA,			IDS_SRC_CDDA},
	{L"CDXA (VCD/SVCD/XCD)",		SOURCE_FILTER, SRC_CDXA,			0},
	{L"DirectShow Media",			SOURCE_FILTER, SRC_DSM,				0},
	{L"DSD (DSF/DFF)",				SOURCE_FILTER, SRC_DSD,				0},
	{L"DTS/DTS-HD",					SOURCE_FILTER, SRC_DTS,				0},
	{L"DVD Video Title Set",		SOURCE_FILTER, SRC_VTS,				IDS_SRC_VTS},
	{L"FLAC",						SOURCE_FILTER, SRC_FLAC,			0},
	{L"FLIC animation",				SOURCE_FILTER, SRC_FLIC,			0},
	{L"FLV",						SOURCE_FILTER, SRC_FLV,				0},
	{L"Matroska/WebM",				SOURCE_FILTER, SRC_MATROSKA,		0},
	{L"MP4/MOV",					SOURCE_FILTER, SRC_MP4,				0},
	{L"MPEG Audio",					SOURCE_FILTER, SRC_MPA,				IDS_SRC_MPA},
	{L"MPEG PS/TS/PVA",				SOURCE_FILTER, SRC_MPEG,			0},
	{L"MusePack",					SOURCE_FILTER, SRC_MUSEPACK,		0},
	{L"Ogg/Opus/Speex",				SOURCE_FILTER, SRC_OGG,				0},
	{L"RAW Video",					SOURCE_FILTER, SRC_RAWVIDEO,		0},
	{L"RealMedia",					SOURCE_FILTER, SRC_REAL,			0},
	{L"RoQ",						SOURCE_FILTER, SRC_ROQ,				IDS_SRC_ROQ},
	{L"SHOUTcast",					SOURCE_FILTER, SRC_SHOUTCAST,		0},
	{L"Std input",					SOURCE_FILTER, SRC_STDINPUT,		0},
	{L"TAK",						SOURCE_FILTER, SRC_TAK,				0},
	{L"TTA",						SOURCE_FILTER, SRC_TTA,				0},
	{L"WAV/Wave64/RF64",			SOURCE_FILTER, SRC_WAV,				0},
	{L"WavPack",					SOURCE_FILTER, SRC_WAVPACK,			0},
	{L"UDP/HTTP",					SOURCE_FILTER, SRC_UDP,				0},
	{L"DVR Video",					SOURCE_FILTER, SRC_DVR,				0},
};

static filter_t s_video_decoders[] = {
	{L"AMV Video",					VIDEO_DECODER, VDEC_AMV,			0},
	{L"Apple ProRes",				VIDEO_DECODER, VDEC_PRORES,			0},
	{L"AOMedia Video 1 (AV1)",		VIDEO_DECODER, VDEC_AV1,			0},
	{L"AVS3",						VIDEO_DECODER, VDEC_AVS3,			0},
	{L"Avid DNxHD",					VIDEO_DECODER, VDEC_DNXHD,			0},
	{L"Bink Video",					VIDEO_DECODER, VDEC_BINK,			0},
	{L"Canopus Lossless/HQ/HQX",	VIDEO_DECODER, VDEC_CANOPUS,		0},
	{L"CineForm",					VIDEO_DECODER, VDEC_CINEFORM,		0},
	{L"Cinepak",					VIDEO_DECODER, VDEC_CINEPAK,		0},
	{L"Dirac",						VIDEO_DECODER, VDEC_DIRAC,			0},
	{L"DivX",						VIDEO_DECODER, VDEC_DIVX,			0},
	{L"DV Video",					VIDEO_DECODER, VDEC_DV,				0},
	{L"FLV1/4",						VIDEO_DECODER, VDEC_FLV,			0},
	{L"H.263",						VIDEO_DECODER, VDEC_H263,			0},
	{L"H.264/AVC",					VIDEO_DECODER, VDEC_H264,			0},
	{L"H.264 (MVC 3D)",				VIDEO_DECODER, VDEC_H264_MVC,		IDS_TRA_INTEL_MSDK},
	{L"H.265/HEVC",					VIDEO_DECODER, VDEC_HEVC,			0},
	{L"H.266/VVC",					VIDEO_DECODER, VDEC_VVC,			0},
	{L"Indeo 3/4/5",				VIDEO_DECODER, VDEC_INDEO,			0},
	{L"Lossless video (HuffYUV, FFV1, Lagarith, MagicYUV)", VIDEO_DECODER, VDEC_LOSSLESS, 0},
	{L"MJPEG",						VIDEO_DECODER, VDEC_MJPEG,			0},
	{L"MPEG-1 Video",				VIDEO_DECODER, VDEC_MPEG1,			IDS_TRA_FFMPEG},
	{L"MPEG-2 Video",				VIDEO_DECODER, VDEC_MPEG2,			IDS_TRA_FFMPEG},
	{L"DVD-Video",					VIDEO_DECODER, VDEC_DVD,			IDS_TRA_DVD_VIDEO},
	{L"MS MPEG-4",					VIDEO_DECODER, VDEC_MSMPEG4,		0},
	{L"PNG",						VIDEO_DECODER, VDEC_PNG,			0},
	{L"QuickTime video (8BPS, QTRle, rpza)", VIDEO_DECODER, VDEC_QT,		0},
	{L"Screen Recorder (CSCD, MS, TSCC, VMnc, G2M)", VIDEO_DECODER, VDEC_SCREEN, 0},
	{L"SpeedHQ",					VIDEO_DECODER, VDEC_SHQ,			0},
	{L"SVQ1/3",						VIDEO_DECODER, VDEC_SVQ,			0},
	{L"Theora",						VIDEO_DECODER, VDEC_THEORA,			0},
	{L"Ut Video",					VIDEO_DECODER, VDEC_UT,				0},
	{L"VC-1",						VIDEO_DECODER, VDEC_VC1,			0},
	{L"Vidvox Hap",					VIDEO_DECODER, VDEC_HAP,			0},
	{L"VP3/5/6",					VIDEO_DECODER, VDEC_VP356,			0},
	{L"VP7/8/9",					VIDEO_DECODER, VDEC_VP789,			0},
	{L"WMV1/2/3",					VIDEO_DECODER, VDEC_WMV,			0},
	{L"Xvid/MPEG-4",				VIDEO_DECODER, VDEC_XVID,			0},
	{L"RealVideo",					VIDEO_DECODER, VDEC_REAL,			0},
	{L"Uncompressed video (v210, Y8, I420, \x2026)", VIDEO_DECODER, VDEC_UNCOMPRESSED, 0},
};

static filter_t s_audio_decoders[] = {
	{L"AAC",						AUDIO_DECODER, ADEC_AAC,			0},
	{L"AC3/E-AC3/TrueHD/MLP",		AUDIO_DECODER, ADEC_AC3,			0},
	{L"AC-4 (Experimental)",		AUDIO_DECODER, ADEC_AC4,			0},
	{L"ALAC",						AUDIO_DECODER, ADEC_ALAC,			0},
	{L"ALS",						AUDIO_DECODER, ADEC_ALS,			0},
	{L"AMR",						AUDIO_DECODER, ADEC_AMR,			0},
	{L"APE",						AUDIO_DECODER, ADEC_APE,			0},
	{L"Bink Audio",					AUDIO_DECODER, ADEC_BINK,			0},
	{L"DSP Group TrueSpeech",		AUDIO_DECODER, ADEC_TRUESPEECH,		0},
	{L"DTS",						AUDIO_DECODER, ADEC_DTS,			0},
	{L"DSD/DST",					AUDIO_DECODER, ADEC_DSD,			0},
	{L"FLAC",						AUDIO_DECODER, ADEC_FLAC,			0},
	{L"Indeo Audio",				AUDIO_DECODER, ADEC_INDEO,			0},
	{L"LPCM",						AUDIO_DECODER, ADEC_LPCM,			IDS_TRA_LPCM},
	{L"MPEG Audio",					AUDIO_DECODER, ADEC_MPA,			0},
	{L"MusePack SV7/SV8",			AUDIO_DECODER, ADEC_MUSEPACK,		0},
	{L"Nellymoser",					AUDIO_DECODER, ADEC_NELLY,			0},
	{L"Opus",						AUDIO_DECODER, ADEC_OPUS,			0},
	{L"PS2 Audio (PCM/ADPCM)",		AUDIO_DECODER, ADEC_PS2,			IDS_TRA_PS2AUD},
	{L"QDesign Music Codec",		AUDIO_DECODER, ADEC_QDMC,			0},
	{L"RealAudio",					AUDIO_DECODER, ADEC_REAL,			0},
	{L"Shorten",					AUDIO_DECODER, ADEC_SHORTEN,		0},
	{L"Speex",						AUDIO_DECODER, ADEC_SPEEX,			0},
	{L"TAK",						AUDIO_DECODER, ADEC_TAK,			0},
	{L"TTA",						AUDIO_DECODER, ADEC_TTA,			0},
	{L"Vorbis",						AUDIO_DECODER, ADEC_VORBIS,			0},
	{L"Voxware MetaSound",			AUDIO_DECODER, ADEC_VOXWARE,		0},
	{L"WavPack lossless audio",		AUDIO_DECODER, ADEC_WAVPACK,		0},
	{L"WMA v.1/v.2",				AUDIO_DECODER, ADEC_WMA,			0},
	{L"WMA v.9 Professional",		AUDIO_DECODER, ADEC_WMA9,			0},
	{L"WMA Lossless",				AUDIO_DECODER, ADEC_WMALOSSLESS,	0},
	{L"WMA Voice",					AUDIO_DECODER, ADEC_WMAVOICE,		0},
	{L"Other PCM/ADPCM",			AUDIO_DECODER, ADEC_PCM_ADPCM,		0},
};

IMPLEMENT_DYNAMIC(CPPageInternalFiltersListBox, CDarkCheckListBox)
CPPageInternalFiltersListBox::CPPageInternalFiltersListBox(int n)
	: CDarkCheckListBox()
	, m_n(n)
{
	for (int i = 0; i < FILTER_TYPE_NB; i++) {
		m_nbFiltersPerType[i] = m_nbChecked[i] = 0;
	}
}

void CPPageInternalFiltersListBox::PreSubclassWindow()
{
	__super::PreSubclassWindow();
	EnableToolTips(TRUE);
}

INT_PTR CPPageInternalFiltersListBox::OnToolHitTest(CPoint point, TOOLINFO* pTI) const
{
	BOOL b = FALSE;
	int row = ItemFromPoint(point, b);

	if (row < 0) {
		return -1;
	}

	CRect r;
	GetItemRect(row, r);
	pTI->rect = r;
	pTI->hwnd = m_hWnd;
	pTI->uId  = (UINT_PTR)row;
	pTI->lpszText = LPSTR_TEXTCALLBACKW;
	pTI->uFlags |= TTF_ALWAYSTIP;

	return pTI->uId;
}

BEGIN_MESSAGE_MAP(CPPageInternalFiltersListBox, CDarkCheckListBox)
	ON_NOTIFY_EX_RANGE(TTN_NEEDTEXTW, 0, 0xFFFF, OnToolTipNotify)
	ON_WM_RBUTTONDOWN()
END_MESSAGE_MAP()

BOOL CPPageInternalFiltersListBox::OnToolTipNotify(UINT id, NMHDR* pNMHDR, LRESULT* pResult)
{
	TOOLTIPTEXTW* pTTT = (TOOLTIPTEXTW*)pNMHDR;

	filter_t* f = (filter_t*)GetItemDataPtr(static_cast<int>(pNMHDR->idFrom));

	if (f->nHintID == 0) {
		return FALSE;
	}

	::SendMessageW(pNMHDR->hwndFrom, TTM_SETMAXTIPWIDTH, 0, (LPARAM)(INT)800);

	static CString s_strTipText;

	s_strTipText = ResStr(f->nHintID);

	pTTT->lpszText = s_strTipText.GetBuffer();

	*pResult = 0;

	return TRUE;
}

int CPPageInternalFiltersListBox::AddFilter(filter_t* filter, bool checked)
{
	int index = AddString(filter->label);
	// SetItemDataPtr must be called before SetCheck
	SetItemDataPtr(index, filter);
	SetCheck(index, checked);

	return index;
}

void CPPageInternalFiltersListBox::UpdateCheckState()
{
	for (int i = 0; i < FILTER_TYPE_NB; i++) {
		m_nbFiltersPerType[i] = m_nbChecked[i] = 0;
	}

	for (int i = 0; i < GetCount(); i++) {
		filter_t* filter = (filter_t*) GetItemDataPtr(i);

		m_nbFiltersPerType[filter->type]++;

		if (GetCheck(i)) {
			m_nbChecked[filter->type]++;
		}
	}
}

void CPPageInternalFiltersListBox::OnRButtonDown(UINT nFlags, CPoint point)
{
	CCheckListBox::OnRButtonDown(nFlags, point);

	CMenu m;
	m.CreatePopupMenu();

	enum {
		ENABLE_ALL = 1,
		DISABLE_ALL,
	};

	int totalFilters = 0, totalChecked = 0;

	for (int i = 0; i < FILTER_TYPE_NB; i++) {
		totalFilters += m_nbFiltersPerType[i];
		totalChecked += m_nbChecked[i];
	}

	UINT state = (totalChecked != totalFilters) ? MF_ENABLED : MF_GRAYED;
	m.AppendMenuW(MF_STRING | state, ENABLE_ALL, ResStr(IDS_ENABLE_ALL_FILTERS));
	state = (totalChecked != 0) ? MF_ENABLED : MF_GRAYED;
	m.AppendMenuW(MF_STRING | state, DISABLE_ALL, ResStr(IDS_DISABLE_ALL_FILTERS));

	CPoint p = point;
	::MapWindowPoints(m_hWnd, HWND_DESKTOP, &p, 1);

	UINT id = m.TrackPopupMenu(TPM_LEFTBUTTON|TPM_RETURNCMD, p.x, p.y, this);

	if (id == 0) {
		return;
	}

	switch (m_n) {
	case SOURCE:
		for (size_t i = 0; i < std::size(s_source_filters); i++) {
			if (id == ENABLE_ALL) {
				SetCheck(i, TRUE);
			}
			else if (id == DISABLE_ALL) {
				SetCheck(i, FALSE);
			}
		}
		break;
	case VIDEO:
		for (size_t i = 0; i < std::size(s_video_decoders); i++) {
			switch (id) {
			case ENABLE_ALL:
				SetCheck(i, TRUE);
				break;
			case DISABLE_ALL:
				SetCheck(i, FALSE);
				break;
			}
		}
		break;
	case AUDIO:
		for (size_t i = 0; i < std::size(s_audio_decoders); i++) {
			if (id == ENABLE_ALL) {
				SetCheck(i, TRUE);
			}
			else if (id == DISABLE_ALL) {
				SetCheck(i, FALSE);
			}
		}
		break;
	}

	GetParent()->SendMessageW(WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(), CLBN_CHKCHANGE), (LPARAM)m_hWnd);
}

// CPPageInternalFilters dialog

IMPLEMENT_DYNAMIC(CPPageInternalFilters, CPPageBase)
CPPageInternalFilters::CPPageInternalFilters(UINT id)
	: CPPageBase(id)
	, m_listSrc(SOURCE)
	, m_listVideo(VIDEO)
	, m_listAudio(AUDIO)
	, m_pageId(id)
{
}

CPPageInternalFilters::~CPPageInternalFilters()
{
}

void CPPageInternalFilters::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);

	if (m_pageId == IDD_PREF_VIDEO_DECODING) {
		DDX_Control(pDX, IDC_LIST2, m_listVideo);
		DDX_Control(pDX, IDC_BUTTON2, m_btnVideoCfg);
		DDX_Control(pDX, IDC_BUTTON3, m_btnMPEG2Cfg);
	} else if (m_pageId == IDD_PREF_AUDIO_DECODING) {
		DDX_Control(pDX, IDC_LIST3, m_listAudio);
		DDX_Control(pDX, IDC_BUTTON4, m_btnAudioCfg);
	} else {
		DDX_Control(pDX, IDC_LIST1, m_listSrc);
		DDX_Control(pDX, IDC_BUTTON5, m_btnAviCfg);
		DDX_Control(pDX, IDC_BUTTON1, m_btnMpegCfg);
		DDX_Control(pDX, IDC_BUTTON6, m_btnMatroskaCfg);
		DDX_Control(pDX, IDC_BUTTON8, m_btnCDDACfg);
		DDX_Control(pDX, IDC_BUTTON7, m_btnVTSCfg);
		DDX_Control(pDX, IDC_EDIT1, m_edtBufferDuration);
		DDX_Control(pDX, IDC_SPIN1, m_spnBufferDuration);
	}
}

BEGIN_MESSAGE_MAP(CPPageInternalFilters, CPPageBase)
	ON_LBN_SELCHANGE(IDC_LIST1, OnSelChange)
	ON_LBN_SELCHANGE(IDC_LIST2, OnSelChange)
	ON_LBN_SELCHANGE(IDC_LIST3, OnSelChange)
	ON_CLBN_CHKCHANGE(IDC_LIST1, OnCheckBoxChange)
	ON_CLBN_CHKCHANGE(IDC_LIST2, OnCheckBoxChange)
	ON_CLBN_CHKCHANGE(IDC_LIST3, OnCheckBoxChange)
	ON_BN_CLICKED(IDC_BUTTON5, OnAviSplitterConfig)
	ON_BN_CLICKED(IDC_BUTTON1, OnMpegSplitterConfig)
	ON_BN_CLICKED(IDC_BUTTON6, OnMatroskaSplitterConfig)
	ON_BN_CLICKED(IDC_BUTTON8, OnCDDAReaderConfig)
	ON_BN_CLICKED(IDC_BUTTON7, OnVTSReaderConfig)
	ON_BN_CLICKED(IDC_BUTTON2, OnVideoDecConfig)
	ON_BN_CLICKED(IDC_BUTTON3, OnMPEG2DecConfig)
	ON_BN_CLICKED(IDC_BUTTON4, OnAudioDecConfig)
	ON_CONTROL_RANGE(BN_CLICKED, IDC_PREF_SAMPLE_INT16, IDC_PREF_SAMPLE_FLOAT, OnSampleFormatCheck)
	ON_BN_CLICKED(IDC_PREF_SAMPLE_DEFAULT, OnSampleFormatDefault)
END_MESSAGE_MAP()

// CPPageInternalFilters message handlers

CPPageInternalFiltersListBox& CPPageInternalFilters::ActiveList()
{
	if (m_pageId == IDD_PREF_VIDEO_DECODING) return m_listVideo;
	if (m_pageId == IDD_PREF_AUDIO_DECODING) return m_listAudio;
	return m_listSrc;
}

BOOL CPPageInternalFilters::OnInitDialog()
{
	CPPageBase::OnInitDialog();
	auto& list = ActiveList();
	list.SetItemHeight(0, ScaleY(13) + 3);
	const auto& settings = AfxGetAppSettings();
	if (m_pageId == IDD_PREF_VIDEO_DECODING) {
		for (auto& item : s_video_decoders) list.AddFilter(&item, settings.VideoFilters[item.flag]);
	} else if (m_pageId == IDD_PREF_AUDIO_DECODING) {
		for (auto& item : s_audio_decoders) list.AddFilter(&item, settings.AudioFilters[item.flag]);
		LoadSampleFormats(settings.iAudioSampleFormats);
	} else {
		for (auto& item : s_source_filters) list.AddFilter(&item, settings.SrcFilters[item.flag]);
		// Legacy translated resource templates still contain the old tab and decoder lists.
		for (UINT id : {IDC_TAB1, IDC_LIST2, IDC_LIST3, IDC_BUTTON2, IDC_BUTTON3, IDC_BUTTON4, IDC_BUTTON7}) {
			if (auto* control = GetDlgItem(id)) control->ShowWindow(SW_HIDE);
		}
		m_edtBufferDuration.SetRange(APP_BUFDURATION_MIN / 1000, APP_BUFDURATION_MAX / 1000);
		m_spnBufferDuration.SetRange(APP_BUFDURATION_MIN / 1000, APP_BUFDURATION_MAX / 1000);
		m_edtBufferDuration = std::clamp(settings.iBufferDuration, APP_BUFDURATION_MIN, APP_BUFDURATION_MAX) / 1000;
	}
	list.UpdateCheckState();
	UpdateData(FALSE);
	SetModified(FALSE);
	return TRUE;
}

void CPPageInternalFilters::RevertPending()
{
	if (!GetSafeHwnd()) return;
	auto& list = ActiveList();
	const auto& settings = AfxGetAppSettings();
	for (int i = 0; i < list.GetCount(); ++i) {
		const auto* item = static_cast<const filter_t*>(list.GetItemDataPtr(i));
		switch (item->type) {
		case SOURCE_FILTER: list.SetCheck(i, settings.SrcFilters[item->flag]); break;
		case VIDEO_DECODER: list.SetCheck(i, settings.VideoFilters[item->flag]); break;
		case AUDIO_DECODER: list.SetCheck(i, settings.AudioFilters[item->flag]); break;
		}
	}
	if (m_pageId == IDD_PPAGEINTERNALFILTERS) {
		m_edtBufferDuration = std::clamp(settings.iBufferDuration, APP_BUFDURATION_MIN, APP_BUFDURATION_MAX) / 1000;
	}
	if (m_pageId == IDD_PREF_AUDIO_DECODING) LoadSampleFormats(settings.iAudioSampleFormats);
	list.UpdateCheckState();
	SetModified(FALSE);
}

BOOL CPPageInternalFilters::OnApply()
{
	if (!UpdateData()) return FALSE;
	auto& settings = AfxGetAppSettings();
	auto& list = ActiveList();
	for (int i = 0; i < list.GetCount(); ++i) {
		const auto* item = static_cast<const filter_t*>(list.GetItemDataPtr(i));
		switch (item->type) {
		case SOURCE_FILTER: settings.SrcFilters[item->flag] = !!list.GetCheck(i); break;
		case VIDEO_DECODER: settings.VideoFilters[item->flag] = !!list.GetCheck(i); break;
		case AUDIO_DECODER: settings.AudioFilters[item->flag] = !!list.GetCheck(i); break;
		}
	}
	if (m_pageId == IDD_PREF_AUDIO_DECODING) {
		const int formats = GetSampleFormats();
		if (!formats) return FALSE;
		settings.iAudioSampleFormats = formats;
		if (CComQIPtr<IAudioSwitcherFilter> pASF = AfxGetMainFrame()->m_pSwitcherFilter.p) pASF->SetOutputFormats(formats);
	}
	if (m_pageId == IDD_PPAGEINTERNALFILTERS) settings.iBufferDuration = m_edtBufferDuration * 1000;
	return CPPageBase::OnApply();
}

int CPPageInternalFilters::GetSampleFormats() const
{
	int formats = 0;
	if (IsDlgButtonChecked(IDC_PREF_SAMPLE_INT16) == BST_CHECKED) formats |= SFMT_INT16;
	if (IsDlgButtonChecked(IDC_PREF_SAMPLE_INT24) == BST_CHECKED) formats |= SFMT_INT24;
	if (IsDlgButtonChecked(IDC_PREF_SAMPLE_INT32) == BST_CHECKED) formats |= SFMT_INT32;
	if (IsDlgButtonChecked(IDC_PREF_SAMPLE_FLOAT) == BST_CHECKED) formats |= SFMT_FLOAT;
	return formats;
}

void CPPageInternalFilters::LoadSampleFormats(int formats)
{
	CheckDlgButton(IDC_PREF_SAMPLE_INT16, formats & SFMT_INT16 ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_PREF_SAMPLE_INT24, formats & SFMT_INT24 ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_PREF_SAMPLE_INT32, formats & SFMT_INT32 ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_PREF_SAMPLE_FLOAT, formats & SFMT_FLOAT ? BST_CHECKED : BST_UNCHECKED);
}

void CPPageInternalFilters::OnSampleFormatCheck(UINT id)
{
	if (!GetSampleFormats()) CheckDlgButton(id, BST_CHECKED);
	else SetModified();
}

void CPPageInternalFilters::OnSampleFormatDefault()
{
	LoadSampleFormats(SFMT_MASK);
	SetModified();
}

void CPPageInternalFilters::ShowPPage(CUnknown* (WINAPI * CreateInstance)(LPUNKNOWN lpunk, HRESULT* phr))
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

void CPPageInternalFilters::OnSelChange()
{
}

void CPPageInternalFilters::OnCheckBoxChange()
{
	ActiveList().UpdateCheckState();

	SetModified();
}


void CPPageInternalFilters::OnAviSplitterConfig()
{
	ShowPPage(CreateInstance<CAviSplitterFilter>);
}

void CPPageInternalFilters::OnMpegSplitterConfig()
{
	ShowPPage(CreateInstance<CMpegSplitterFilter>);
}

void CPPageInternalFilters::OnMatroskaSplitterConfig()
{
	ShowPPage(CreateInstance<CMatroskaSplitterFilter>);
}

void CPPageInternalFilters::OnCDDAReaderConfig()
{
	ShowPPage(CreateInstance<CCDDAReader>);
}

void CPPageInternalFilters::OnVTSReaderConfig()
{
	ShowPPage(CreateInstance<CVTSReader>);
}

void CPPageInternalFilters::OnVideoDecConfig()
{
	ShowPPage(CreateInstance<CMPCVideoDecFilter>);
}

void CPPageInternalFilters::OnMPEG2DecConfig()
{
	ShowPPage(CreateInstance<CMpeg2DecFilter>);
}

void CPPageInternalFilters::OnAudioDecConfig()
{
	ShowPPage(CreateInstance<CMpaDecFilter>);
}
