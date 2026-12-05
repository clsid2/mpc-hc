/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2017 see Authors.txt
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

#pragma once

#include <atlcoll.h>
#include <string>
#include <list>

template<class T, typename SEP>
T Explode(const T& str, CAtlList<T>& sl, SEP sep, size_t limit = 0)
{
    sl.RemoveAll();

    for (int i = 0, j = 0; ; i = j + 1) {
        j = str.Find(sep, i);

        if (j < 0 || sl.GetCount() == limit - 1) {
            sl.AddTail(str.Mid(i).Trim());
            break;
        } else {
            sl.AddTail(str.Mid(i, j - i).Trim());
        }
    }

    return sl.GetHead();
}

template<class T, typename SEP>
T ExplodeNoTrim(const T& str, CAtlList<T>& sl, SEP sep, size_t limit = 0)
{
    sl.RemoveAll();

    for (int i = 0, j = 0; ; i = j + 1) {
        j = str.Find(sep, i);

        if (j < 0 || sl.GetCount() == limit - 1) {
            sl.AddTail(str.Mid(i));
            break;
        } else {
            sl.AddTail(str.Mid(i, j - i));
        }
    }

    return sl.GetHead();
}

template<class T, typename SEP>
T ExplodeMin(const T& str, CAtlList<T>& sl, SEP sep, size_t limit = 0)
{
    Explode(str, sl, sep, limit);
    POSITION pos = sl.GetHeadPosition();
    while (pos) {
        POSITION tmp = pos;
        if (sl.GetNext(pos).IsEmpty()) {
            sl.RemoveAt(tmp);
        }
    }
    if (sl.IsEmpty()) {
        sl.AddTail(T());    // eh
    }

    return sl.GetHead();
}

template<class T, typename SEP>
T Explode(const T& str, std::list<T>& sl, SEP sep, size_t limit = 0)
{
    sl.clear();

    for (int i = 0, j = 0; ; i = j + 1) {
        j = str.Find(sep, i);

        if (j < 0 || sl.size() == limit - 1) {
            sl.push_back(str.Mid(i).Trim());
            break;
        } else {
            sl.push_back(str.Mid(i, j - i).Trim());
        }
    }

    return sl.front();
}

template<class T, typename SEP>
T ExplodeMin(const T& str, std::list<T>& sl, SEP sep, size_t limit = 0)
{
    Explode(str, sl, sep, limit);
    sl.remove_if([](const T& s) { return s.IsEmpty(); });
    if (sl.empty()) {
        sl.push_back(T());    // eh
    }

    return sl.front();
}

template<class T, typename SEP>
T ExplodeEsc(T str, CAtlList<T>& sl, SEP sep, size_t limit = 0, SEP esc = _T('\\'))
{
    sl.RemoveAll();

    int split = 0;
    for (int i = 0, j = 0; ; i = j + 1) {
        j = str.Find(sep, i);
        if (j < 0) {
            break;
        }

        // Skip this separator if it is escaped
        if (j > 0 && str.GetAt(j - 1) == esc) {
            // Delete the escape character
            str.Delete(j - 1);
            continue;
        }

        if (sl.GetCount() < limit - 1) {
            sl.AddTail(str.Mid(split, j - split).Trim());

            // Save new splitting position
            split = j + 1;
        }
    }
    sl.AddTail(str.Mid(split).Trim());

    return sl.GetHead();
}

template<class T, typename SEP>
std::enable_if_t<(std::is_same_v<T, CStringW> || std::is_same_v<T, CStringA>), T>
ExplodeEsc(T str, std::list<T>& sl, SEP sep, size_t limit = 0, SEP esc = '\\') {
    sl.clear();
    if (str.IsEmpty()) {
        return T();
    }

    int split = 0;
    for (int i = 0, j = 0; ; i = j + 1) {
        j = str.Find(sep, i);
        if (j < 0) {
            break;
        }

        // Skip this separator if it is escaped
        if (j > 0 && str.GetAt(j - 1) == esc) {
            // Delete the escape character
            str.Delete(j - 1);
            continue;
        }

        if (sl.size() < limit - 1) {
            sl.push_back(str.Mid(split, j - split).Trim());

            // Save new splitting position
            split = j + 1;
        }
    }
    sl.push_back(str.Mid(split).Trim());

    return sl.front();
}

template<class T, typename SEP>
T Implode(const CAtlList<T>& sl, SEP sep)
{
    T ret;
    POSITION pos = sl.GetHeadPosition();
    while (pos) {
        ret += sl.GetNext(pos);
        if (pos) {
            ret += sep;
        }
    }
    return ret;
}

template<class T, typename SEP>
T ImplodeEsc(const CAtlList<T>& sl, SEP sep, SEP esc = _T('\\'))
{
    T ret;
    T escsep = T(esc) + T(sep);
    POSITION pos = sl.GetHeadPosition();
    while (pos) {
        T str = sl.GetNext(pos);
        str.Replace(T(sep), escsep);
        ret += str;
        if (pos) {
            ret += sep;
        }
    }
    return ret;
}

template<class T, typename SEP>
T ImplodeEsc(const std::list<T>& sl, SEP sep, SEP esc = _T('\\'))
{
    T ret;
    T escsep = T(esc) + T(sep);
    for (auto it = sl.begin(); it != sl.end(); ++it) {
        T str = *it;
        str.Replace(T(sep), escsep);
        ret += str;
        if (std::next(it) != sl.end()) {
            ret += sep;
        }
    }
    return ret;
}

extern CString ExtractTag(CString tag, CMapStringToString& attribs, bool& fClosing);
extern CStringA ConvertMBCS(CStringA str, DWORD SrcCharSet, DWORD DstCharSet);
extern CStringA UrlEncode(const CStringA& strIn);
/**
 * @brief Escape the characters that JSON reserves as special.
 * @param str The string that needs escaping.
 * @return The input string with the special characters escaped.
 */
extern CStringA EscapeJSONString(const CStringA& str);
extern CStringA UrlDecode(const CStringA& strIn);
extern CStringW UrlDecodeWithUTF8(const CStringW in, bool keepEncodedSpecialChar = false);
extern CStringW URLGetHostName(const CStringW in);
extern CStringW ShortenURL(const CStringW url, int targetLength = 100, bool returnHostnameIfTooLong = false);
// How much of an externally supplied name (a track title, a disc label, a
// channel name, ...) a menu item shows. Long enough for any real name, short
// enough to bound a pathological one.
#define MENU_NAME_MAX 256
// Makes an arbitrary, possibly untrusted string safe to use as the label of a
// menu item. What it guarantees:
//   - every '&' is escaped to "&&", so the text cannot silently claim a
//     mnemonic (or lose a character to one);
//   - tabs, which would otherwise split the label into a right-aligned
//     accelerator column, every other control character, the C1 controls and
//     the bidi overrides and isolates that would reorder it, are replaced by a
//     space, and leading and trailing whitespace is dropped;
//   - the result is at most maxChars characters, truncated with a trailing
//     ellipsis and never in the middle of a surrogate pair;
//   - the result is never empty, so a menu item always has something to
//     measure.
// The length is counted before the escaping, so the label is as long as it
// looks. maxChars <= 0 means no truncation, and it defaults to MENU_NAME_MAX.
// With allowColumn the first tab is kept, so that a caller composing its own
// right-aligned column keeps it: both halves are sanitized separately, any
// further tab still becomes a space, and only the left half is truncated.
extern CStringW SanitizeMenuLabel(const CStringW& text, int maxChars = MENU_NAME_MAX, bool allowColumn = false);
extern CStringA HtmlSpecialChars(CStringA str, bool bQuotes = false);
extern CStringA HtmlSpecialCharsDecode(CStringA str);
extern DWORD CharSetToCodePage(DWORD dwCharSet);
extern CAtlList<CString>& MakeLower(CAtlList<CString>& sl);
extern CAtlList<CString>& MakeUpper(CAtlList<CString>& sl);
extern int LastIndexOfCString(const CString& text, const CString& pattern);
extern bool IsNameSimilar(const CString& title, const CString& fileName);
extern CStringW ToUnicode(CStringW str, DWORD CharSet);
extern void AppendWithDelimiter(CStringW& output, CStringW append, wchar_t delim = L' ');
extern bool EndsWith(CStringW str, CStringW suffix);
extern bool StartsWith(CStringW str, CStringW prefix);
extern bool EndsWithNoCase(CStringW str, CStringW suffix);
extern bool StartsWithNoCase(CStringW str, CStringW prefix);
extern CString FormatNumber(CString szNumber, bool bNoFractionalDigits = true);
extern void GetLocaleString(LCID lcid, LCTYPE type, CString& output);
extern CStringW& TrimLeadingUTF16BOM(CStringW& str);

template<class T>
T& FastTrimRight(T& str)
{
    if (!str.IsEmpty()) {
        typename T::PCXSTR szStart = str;
        typename T::PCXSTR szEnd   = szStart + str.GetLength() - 1;
        typename T::PCXSTR szCur   = szEnd;
        for (; szCur >= szStart; szCur--) {
            if (!T::StrTraits::IsSpace(*szCur) || *szCur == 133) { // allow ellipsis character
                break;
            }
        }

        if (szCur != szEnd) {
            str.Truncate(int(szCur - szStart + 1));
        }
    }

    return str;
}

template<class T>
T& FastTrim(T& str)
{
    return FastTrimRight(str).TrimLeft();
}

template<class T>
int FindOneOf(const T& str, typename T::PCXSTR pszCharSet, int iStart) throw()
{
    ATLASSERT(AtlIsValidString(pszCharSet));
    ATLASSERT(iStart >= 0);

    if (iStart < 0 || iStart >= str.GetLength()) {
        return -1;
    }

    typename T::PCXSTR psz = T::StrTraits::StringScanSet(str.GetString() + iStart, pszCharSet);
    return ((psz == NULL) ? -1 : int(psz - str.GetString()));
}

template<typename T>
CString NumToCString(T num)
{
    static_assert(std::numeric_limits<T>::is_specialized, "NumToCString can be used only for numeric types.");
    return std::to_string(num).c_str();
}
