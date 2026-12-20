/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2021 see Authors.txt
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
#include <functional>
#include <map>

#include <ExtLib/ui/ResizableLib/ResizableDialog.h>


// CPPageBase dialog

class CPPageBase : public CCmdUIPropertyPage
{
	DECLARE_DYNAMIC(CPPageBase)

protected:
	// Capture the pre-edit value once per preview. Only a successful
	// sheet-wide Apply advances the rollback point.
	std::map<UINT,std::function<void()>> undoPreviews;
	void Preview(UINT key,std::function<void()> undo) {
		undoPreviews.emplace(key,std::move(undo));
		SetModified();
	}
	CToolTipCtrl m_wndToolTip;
	void CreateToolTip();

	// dark theme: apply the dark visual style to child controls once, on first activation
	bool m_bDarkThemeApplied = false;

public:
	CPPageBase(UINT nIDTemplate, UINT nIDCaption = 0);
	virtual ~CPPageBase();
	bool HasPreviews() const { return !undoPreviews.empty(); }
	void FinishPreviews(bool commit) {
		auto pending=std::move(undoPreviews);
		undoPreviews.clear();
		if(!commit) for(auto& entry:pending) entry.second();
	}

protected:
	virtual void DoDataExchange(CDataExchange* pDX);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual BOOL OnInitDialog();
	virtual BOOL OnSetActive();
	virtual BOOL OnApply();
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult);

	int ScaleY(int y);

	DECLARE_MESSAGE_MAP()

public:
	afx_msg void OnDestroy();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
};
