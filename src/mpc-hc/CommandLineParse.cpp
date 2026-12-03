/*
 * (C) 2026 see Authors.txt
 *
 * This file is part of MPC-HC.
 *
 * MPC-HC is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * MPC-HC is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "stdafx.h"
#include "CommandLine.h"

// The parts of CCommandLine that do not need the frame, kept apart from it so they
// build on their own.

void CCommandLine::UnpackCommandLine(const COPYDATASTRUCT* pCDS, std::list<CString>& cmdln)
{
    DWORD len = *((DWORD*)pCDS->lpData);
    TCHAR* pBuff = (TCHAR*)((DWORD*)pCDS->lpData + 1);
    TCHAR* pBuffEnd = pBuff + (pCDS->cbData - sizeof(DWORD)) / sizeof(TCHAR);

    while (len-- > 0 && pBuff < pBuffEnd) {
        // the sender is another process, so do not trust it to terminate the last string
        size_t n = wcsnlen(pBuff, pBuffEnd - pBuff);
        CString str(pBuff, (int)n);
        pBuff += n + 1;

        cmdln.push_back(str);
    }
}

static const CString ydl_whitelist[] = {
    _T("youtube.com/"),
    _T("youtu.be/"),
    _T("twitch.tv/"),
    _T("twitch.com/"),
    _T("instagram.com/"),
    _T("facebook.com/"),
    _T("tiktok.com/"),
    _T("vimeo.com/"),
    _T("dailymotion.com/"),
    _T("crunchyroll.com/"),
    _T("bbc.co.uk/"),
    _T("pornhub.com/"),
    _T("xvideos.com/"),
    _T("xhamster.com/"),
    _T("youporn.com/"),
    _T("tnaflix.com/"),
};

bool CCommandLine::IsOnYDLWhitelist(CString url) {
    for (int i = 0; i < _countof(ydl_whitelist); i++) {
        if (url.Find(ydl_whitelist[i]) >= 0) {
            return true;
        }
    }
    return false;
}
