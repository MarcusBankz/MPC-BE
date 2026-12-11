/*
 * (C) 2013-2026 see Authors.txt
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
#include <afxinet.h>
#include "DSUtil/SysVersion.h"
#include "DSUtil/text.h"
#include "DSUtil/HTTPAsync.h"
#include "rapidjsonHelper.h"
#include "UpdateChecker.h"
#include "controls/DarkTheme.h"

#include "Version.h"

// UpdateChecker

// Compact builds are updated manually. Never contact an update service.
bool UpdateChecker::IsTimeToAutoUpdate(int, time_t)
{
	return false;
}

void UpdateChecker::CheckForUpdate(bool)
{
}

Update_Status UpdateChecker::CheckNewVersion()
{
	m_UpdateURL.Empty();
	m_UpdateVersion = {};
	return UPDATER_ERROR_CONNECT;
}

UINT UpdateChecker::RunCheckForUpdateThread(LPVOID)
{
	return 0;
}
