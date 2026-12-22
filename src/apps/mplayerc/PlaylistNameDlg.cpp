/*
 * (C) 2019-2021 see Authors.txt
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
#include "PlaylistNameDlg.h"
#include "MainFrm.h"
#include <afxdlgs.h>
#include "controls/DarkTheme.h"

IMPLEMENT_DYNAMIC(CPlaylistNameDlg, CCmdUIDialog)
CPlaylistNameDlg::CPlaylistNameDlg(const CString& str, CWnd* pParent/* = nullptr*/)
	: CCmdUIDialog(CPlaylistNameDlg::IDD, pParent)
	, m_name(str)
{
}

void CPlaylistNameDlg::DoDataExchange(CDataExchange* pDX)
{
	__super::DoDataExchange(pDX);
	DDX_Text(pDX, IDC_EDIT1, m_name);
	DDX_Control(pDX, IDC_EDIT1, m_namectrl);
}

BOOL CPlaylistNameDlg::OnInitDialog()
{
	__super::OnInitDialog();

	UpdateData(FALSE);

	m_namectrl.SetFocus();
	m_namectrl.SetWindowText(m_name);
	m_namectrl.SetSel(0, -1);

	if(addMode) {
		SetWindowTextW(L"Add Playlist");
		SetDlgItemText(IDOK,L"Add");
		CRect window,edit;
		GetWindowRect(window);
		m_namectrl.GetWindowRect(edit);
		ScreenToClient(edit);
		const int row=edit.Height()+8;
		const int extra=5*row;
		SetWindowPos(nullptr,0,0,window.Width(),window.Height()+extra,SWP_NOMOVE|SWP_NOZORDER);
		for(CWnd* child=GetWindow(GW_CHILD);child;child=child->GetNextWindow()) {
			CRect r; child->GetWindowRect(r); ScreenToClient(r);
			child->SetWindowPos(nullptr,r.left,r.top+extra,0,0,SWP_NOSIZE|SWP_NOZORDER);
		}
		const DWORD style=WS_CHILD|WS_TABSTOP|WS_VISIBLE;
		kind.Create(style|CBS_DROPDOWNLIST,CRect(edit.left,edit.top,edit.right,edit.top+5*row),this,0x7E51);
		kind.SetFont(GetFont());
		kind.AddString(L"General Playlist");
		kind.AddString(L"Existing Playlist");
		kind.AddString(L"Folder");
		kind.SetCurSel(folder?2:existing?1:0);
		edit.OffsetRect(0,row);
		int split=edit.right-4*edit.Height();
		file.CreateEx(WS_EX_CLIENTEDGE,L"EDIT",L"",style|ES_READONLY|ES_AUTOHSCROLL,
			CRect(edit.left,edit.top,split-4,edit.bottom),this,0x7E52);
		file.SetFont(GetFont());
		browse.Create(L"Browse...",style|BS_PUSHBUTTON,CRect(split,edit.top,edit.right,edit.bottom),this,0x7E53);
		browse.SetFont(GetFont());
		flags=AfxGetAppSettings().folderDefaults;
		const wchar_t* labels[]={L"Show folders",L"Include files from subfolders",L"Automatically refresh"};
		for(int i=0;i<3;++i) {
			edit.OffsetRect(0,row);
			choices[i].Create(labels[i],WS_CHILD|WS_TABSTOP|BS_AUTOCHECKBOX,edit,this,0x7E54+i);
			choices[i].SetFont(GetFont());
			choices[i].SetCheck((flags>>i)&1);
		}
		OnKind();
	}
	DarkTheme::ThemeDialog(GetSafeHwnd());

	return FALSE;
}

BEGIN_MESSAGE_MAP(CPlaylistNameDlg, CCmdUIDialog)
	ON_CBN_SELCHANGE(0x7E51,OnKind)
	ON_BN_CLICKED(0x7E53,OnBrowse)
	ON_UPDATE_COMMAND_UI(IDOK, OnUpdateOk)
END_MESSAGE_MAP()

void CPlaylistNameDlg::OnUpdateOk(CCmdUI *pCmdUI)
{
	UpdateData();

	pCmdUI->Enable(!m_name.IsEmpty() && (!(existing || folder) || !path.IsEmpty()));
}

void CPlaylistNameDlg::OnKind()
{
	folder=kind.GetCurSel()==2;
	existing=kind.GetCurSel()==1;
	path.Empty();
	for(auto& choice:choices) choice.ShowWindow(folder?SW_SHOWNA:SW_HIDE);
	file.EnableWindow(existing || folder);
	browse.EnableWindow(existing || folder);
	file.SetWindowTextW(L"");
}

void CPlaylistNameDlg::OnOK()
{
	if(addMode && (folder || existing) && path.IsEmpty()) return;
	if(folder) {
		flags&=~7;
		for(int i=0;i<3;++i) if(choices[i].GetCheck()) flags|=1<<i;
	}
	__super::OnOK();
}

void CPlaylistNameDlg::OnBrowse()
{
	if(folder) {
		CFolderPickerDialog picker(nullptr,OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR,this);
		if(picker.DoModal()!=IDOK) return;
		path=picker.GetPathName();
		file.SetWindowTextW(path);
		CString label=path; label.TrimRight(L"\\");
		m_namectrl.SetWindowTextW(label.Mid(label.ReverseFind(L'\\')+1));
		return;
	}
	CFileDialog dlg(TRUE,nullptr,nullptr,OFN_FILEMUSTEXIST|OFN_HIDEREADONLY|OFN_NOCHANGEDIR,
		L"Saved playlists|*.mpcpl;*.m3u;*.m3u8;*.pls;*.asx;*.dpl||",this);
	if(dlg.DoModal()!=IDOK) return;
	path=dlg.GetPathName();
	file.SetWindowTextW(path);
	m_namectrl.SetWindowTextW(dlg.GetFileTitle());
}
