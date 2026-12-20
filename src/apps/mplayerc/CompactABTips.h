#pragma once

#include "controls/DarkTheme.h"

// Measure the explicit lines in the tooltip's own font. Leave room for
// rounding at fractional DPI and let the native control wrap on small screens.
inline void ConfigureABTips(CToolTipCtrl& tips, CWnd* owner)
{
	if (!tips.GetSafeHwnd()) return;
	if (DarkTheme::IsActive()) {
		::SetWindowTheme(tips.GetSafeHwnd(), L"", L"");
		tips.SetTipBkColor(RGB(32,32,32));
		tips.SetTipTextColor(RGB(230,230,230));
	}
	CClientDC dc(&tips);
	CFont* font = tips.GetFont();
	CFont* old = font ? dc.SelectObject(font) : nullptr;
	const int pad = dc.GetTextExtent(L"M", 1).cx;
	int width = 36 * pad;
	for (UINT id : {IDC_AB_AUTO, IDC_AB_ONLY, IDC_AB_SWITCH}) {
		CString value;
		value.LoadString(id);
		int pos = 0;
		while (pos >= 0) {
			CString line = value.Tokenize(L"\r\n", pos);
			if (!line.IsEmpty()) width = std::max(width, (int)dc.GetTextExtent(line).cx);
		}
	}
	if (old) dc.SelectObject(old);
	MONITORINFO mi = {sizeof(mi)};
	width += 3 * pad;
	if (::GetMonitorInfoW(::MonitorFromWindow(owner->GetSafeHwnd(), MONITOR_DEFAULTTONEAREST), &mi))
		width = std::min(width, (int)(mi.rcWork.right - mi.rcWork.left) * 3 / 4);
	CRect margin(pad, pad/2, pad, pad/2);
	tips.SetMargin(&margin);
	tips.SetMaxTipWidth(width);
	tips.SetDelayTime(TTDT_AUTOPOP, 15000);
}
