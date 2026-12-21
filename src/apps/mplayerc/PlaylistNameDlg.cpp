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
		CRect window,edit;
		GetWindowRect(window);
		m_namectrl.GetWindowRect(edit);
		ScreenToClient(edit);
		const int row=edit.Height()+8;
		const int extra=2*row;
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
		kind.SetCurSel(existing?1:0);
		edit.OffsetRect(0,row);
		int split=edit.right-4*edit.Height();
		file.CreateEx(WS_EX_CLIENTEDGE,L"EDIT",L"",style|ES_READONLY|ES_AUTOHSCROLL,
			CRect(edit.left,edit.top,split-4,edit.bottom),this,0x7E52);
		file.SetFont(GetFont());
		browse.Create(L"Browse...",style|BS_PUSHBUTTON,CRect(split,edit.top,edit.right,edit.bottom),this,0x7E53);
		browse.SetFont(GetFont());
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

	pCmdUI->Enable(!m_name.IsEmpty() && (!existing || !path.IsEmpty()));
}

void CPlaylistNameDlg::OnKind()
{
	existing=kind.GetCurSel()==1;
	file.EnableWindow(existing);
	browse.EnableWindow(existing);
	file.SetWindowTextW(existing?path.GetString():L"");
}

void CPlaylistNameDlg::OnBrowse()
{
	CFileDialog dlg(TRUE,nullptr,nullptr,OFN_FILEMUSTEXIST|OFN_HIDEREADONLY|OFN_NOCHANGEDIR,
		L"Saved playlists|*.mpcpl;*.m3u;*.m3u8;*.pls;*.asx;*.dpl||",this);
	if(dlg.DoModal()!=IDOK) return;
	path=dlg.GetPathName();
	file.SetWindowTextW(path);
	m_namectrl.SetWindowTextW(dlg.GetFileTitle());
}
