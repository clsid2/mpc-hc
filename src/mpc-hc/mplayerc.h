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

#ifndef __AFXWIN_H__
#error include 'stdafx.h' before including this file for PCH
#endif

#include "EventDispatcher.h"
#include "DpiHelper.h"
#include "AppSettings.h"
#include "MpcApi.h"
#include "Profile.h"
#include "ShellDropTarget.h"
#include "../filters/renderer/VideoRenderers/RenderersSettings.h"
#include "resource.h"

#include <atlsync.h>
#include <d3d9.h>
#include <dxva2api.h>
#include <vmr9.h>

#include <map>
#include <memory>
#include <mutex>
#include <afxwinappex.h>

#define MPC_WND_CLASS_NAME L"MediaPlayerClassicW"
#define MPC_RECOVERY_MUTEX_NAME L"MediaPlayerClassicW_RedirectRecovery"

// define the default logo we use
#define DEF_LOGO IDF_LOGO3

#define MIN_MODERN_SEEKBAR_HEIGHT 8
#define DEF_MODERN_SEEKBAR_HEIGHT 16
#define MAX_MODERN_SEEKBAR_HEIGHT 64

#define MIN_TOOLBAR_HEIGHT 16
#define DEF_TOOLBAR_HEIGHT 24
#define MAX_TOOLBAR_HEIGHT 128


#define MIN_FULLSCREEN_DELAY 0
#define MAX_FULLSCREEN_DELAY 500
#define MAX_REGKEY_LEN 255

extern HICON LoadIcon(CString fn, bool bSmallIcon, DpiHelper* pDpiHelper = nullptr);
extern bool LoadType(CString fn, CString& type);
extern bool LoadResource(UINT resid, CStringA& str, LPCTSTR restype);
extern CString GetContentType(CString fn, std::list<CString>* redir = nullptr);
extern WORD AssignedToCmd(UINT keyValue);
extern std::map<CStringW, CStringW> GetAudioDeviceList();
extern void SetAudioRenderer(int AudioDevNo);
extern void SetHandCursor(HWND m_hWnd, UINT nID);

__inline DXVA2_Fixed32 IntToFixed(__in const int _int_, __in const short divisor = 1)
{
    // special converter that is resistant to MS bugs
    DXVA2_Fixed32 _fixed_;
    _fixed_.Value = SHORT(_int_ / divisor);
    _fixed_.Fraction = USHORT((_int_ % divisor * 0x10000 + divisor / 2) / divisor);
    return _fixed_;
}

__inline int FixedToInt(__in const DXVA2_Fixed32& _fixed_, __in const short factor = 1)
{
    // special converter that is resistant to MS bugs
    return (int)_fixed_.Value * factor + ((int)_fixed_.Fraction * factor + 0x8000) / 0x10000;
}

enum {
    WM_GRAPHNOTIFY = WM_RESET_DEVICE_PREVIEW + 1,
    WM_POSTOPEN,
    WM_OPENFAILED,
    WM_SAVESETTINGS,
    WM_TUNER_SCAN_PROGRESS,
    WM_TUNER_SCAN_END,
    WM_TUNER_STATS,
    WM_TUNER_NEW_CHANNEL,
    WM_DVB_EIT_DATA_READY,
    WM_LOADSUBTITLES,
    WM_GETSUBTITLES,
    WM_OSD_HIDE,
    WM_OSD_DRAW,
    WM_MPC_STANDBY,
    WM_MPC_HIBERNATE,
    WM_MPC_SHUTDOWN,
    WM_MPC_LOGOFF,
    WM_MPC_OPENCURPLAYLIST,
    WM_MPC_CMDLINE, // deliberately outside the range purged while closing: a command line must not be dropped
    WM_MPC_RUN_DEFERRED, // run an open/close/OnClose recorded while a CMainFrame::CDeferredActionScope holder was on the stack
    WM_MPC_UPDATE_CHECK_DONE, // posted by the update check thread with a heap UpdateCheckResult the frame takes ownership of
    WM_MPC_UI_REQUEST, // sent (never posted) by the web server's thread with a CMainFrame::UIRequest to run here
    WM_LAV_PROPPAGE_CALLBACK,
    WM_INFOBAR_SHOWN, // posted by a CPlayerInfoBar when it is shown, with the bar in lParam
    WM_CAST_STATE_CHANGED,
    WM_MPCVR_SWITCH_FULLSCREEN = WM_APP + 4096,
};

enum ControlType {
    ProcAmp_Brightness = 0x1,
    ProcAmp_Contrast   = 0x2,
    ProcAmp_Hue        = 0x4,
    ProcAmp_Saturation = 0x8,
    ProcAmp_All = ProcAmp_Brightness | ProcAmp_Contrast | ProcAmp_Hue | ProcAmp_Saturation
};

struct COLORPROPERTY_RANGE {
    DWORD dwProperty;
    int   MinValue;
    int   MaxValue;
    int   DefaultValue;
    int   StepSize;
};

class CAppSettings;

class CMPlayerCApp : public CWinAppEx
{
    HMODULE m_hNTDLL;

    ATL::CMutex m_mutexOneInstance;

    enum class RedirectResult { Redirected, OpenNormally, ExitSilently };

    std::list<CString> m_cmdln;
    // Latched from the switches once they are parsed, rather than read from
    // them on demand: the switch itself is consumed by the code paths that act
    // on it, and the run stays headless after that, right through the exit.
    bool m_bHeadlessCmdLine = false;
    CShellDropTargetServer m_shellDropTargetServer;
    void PreProcessCommandLine();
    bool SendCommandLine(HWND hWnd);
    HWND FindOtherInstance();
    RedirectResult RedirectToOtherInstance();
    UINT GetVKFromAppCommand(UINT nAppCommand);

    COLORPROPERTY_RANGE     m_ColorControl[4];
    VMR9ProcAmpControlRange m_VMR9ColorControl[4];
    DXVA2_ValueRange        m_EVRColorControl[4];

    static UINT GetRemoteControlCodeMicrosoft(UINT nInputcode, HRAWINPUT hRawInput);
    static UINT GetRemoteControlCodeSRM7500(UINT nInputcode, HRAWINPUT hRawInput);

    bool m_bDelayingIdle;
    void DelayedIdle();
    virtual BOOL IsIdleMessage(MSG* pMsg) override;
    virtual BOOL OnIdle(LONG lCount) override;
    virtual BOOL PumpMessage() override;

public:
    CMPlayerCApp();
    ~CMPlayerCApp();

    int DoMessageBox(LPCTSTR lpszPrompt, UINT nType, UINT nIDPrompt);

    // True for the whole run of a command line mode that has nobody in front of
    // it (currently /thumbnails). Such a run must report failures to its caller
    // instead of raising a modal that will never be dismissed.
    bool IsHeadlessCmdLine() const;
    // Write a line to stderr and fail the run (see m_nExitCode).
    void ReportCmdLineError(LPCTSTR msg);

    EventRouter m_eventd;

    void ShowCmdlnSwitches() const;

    bool StoreSettingsToIni(bool bKeepRegistryCopy = false);
    bool StoreSettingsToRegistry();
    CString GetIniPath() const;
    bool IsIniValid() const;
    // True when settings are stored in the registry (as opposed to an INI file).
    bool IsUsingRegistry() const;
    // Keep the cached HistoryInAppData option in sync when it is changed
    // through the advanced options (see UseAppDataForHistory).
    void SetHistoryInAppData(bool inAppData);
    bool ChangeSettingsLocation(bool useIni);
    bool ExportSettings(CString savePath, CString subKey = _T(""));
    bool ExportSettingsZip(const CString& zipPath);

private:
    // Cached HistoryInAppData option; -1 until first read.
    int m_iHistoryInAppData = -1;
    // True when the HistoryInAppData option is set in the settings store. The
    // first call reads the raw value (it happens before LoadSettings() has
    // run); afterwards the cached copy is used, kept in sync by
    // SetHistoryInAppData().
    bool UseAppDataForHistory();
    // Resolved location of the MediaHistory INI (portable mode): next to the
    // executable by default, %APPDATA%\MPC-HC when the HistoryInAppData option
    // is set or the program folder is not writable. Carries an existing file
    // over when the location changes.
    CStringW ResolveHistoryIniPath();
    // Set up the settings store: in portable (INI) mode, create the separate
    // MediaHistory store and perform the one-time split out of the main file.
    void SetupSettingsStore();
    // Set up the separate MediaHistory store (portable/INI mode) incl. the
    // one-time split of MediaHistory out of the main settings file.
    void SetupHistoryStore();
    // User-visible settings policies deferred until a normal launch is committed
    // (skipped for /help, /close, file-association and other utility switches):
    // currently just the HKLM machine-defaults import.
    void ApplySettingsPolicies();
    // Route a section to the MediaHistory store when applicable, else m_Profile.
    CProfile& ProfileForSection(LPCWSTR lpszSection);
    // Import machine-wide default settings from HKLM\Software\MPC-HC into the
    // user store once, gated by SettingsReset / SettingsTimestamp (issue #2347).
    void ApplyHKLMDefaults();
    void ImportHKLMTree(HKEY hKey, const CStringW& section);

public:
    // The settings store (HKCU\Software\MPC-HC\MPC-HC or <exe>.ini). All
    // GetProfile*/WriteProfile* overrides below delegate to it (via
    // ProfileForSection).
    CProfile m_Profile;
    // Separate MediaHistory store (INI mode only; registry installs keep
    // history in the registry). Null in registry mode.
    std::unique_ptr<CProfile> m_HistoryProfile;

    void FlushProfile(bool bForce = true);
    virtual BOOL GetProfileBinary(LPCTSTR lpszSection, LPCTSTR lpszEntry, LPBYTE* ppData, UINT* pBytes) override;
    virtual UINT GetProfileInt(LPCTSTR lpszSection, LPCTSTR lpszEntry, int nDefault) override;

    std::list<CStringW> GetSectionSubKeys(LPCWSTR lpszSection);
    virtual CString GetProfileString(LPCTSTR lpszSection, LPCTSTR lpszEntry, LPCTSTR lpszDefault = nullptr) override;
    virtual BOOL WriteProfileBinary(LPCTSTR lpszSection, LPCTSTR lpszEntry, LPBYTE pData, UINT nBytes) override;
    virtual LONG RemoveProfileKey(LPCWSTR lpszSection, LPCWSTR lpszEntry);
    virtual BOOL WriteProfileInt(LPCTSTR lpszSection, LPCTSTR lpszEntry, int nValue) override;
    virtual BOOL WriteProfileString(LPCTSTR lpszSection, LPCTSTR lpszEntry, LPCTSTR lpszValue) override;
    bool HasProfileEntry(LPCTSTR lpszSection, LPCTSTR lpszEntry);
    std::vector<int> GetProfileVectorInt(CString strSection, CString strKey);
    void WriteProfileVectorInt(CString strSection, CString strKey, std::vector<int> vData);

    bool GetAppSavePath(CString& path);
    bool GetAppDataPath(CString& path);
    // Folder for the saved playlist (default.mpcpl). Follows the MediaHistory
    // store's folder in portable mode, so the HistoryInAppData option (and the
    // unwritable-program-folder fallback) relocates both together.
    bool GetPlaylistSavePath(CString& path);

    bool m_fClosingState;
    // Process exit code. Stays 0 except for the headless command line modes
    // (/dvbscan, /thumbnails), which have no other way to tell their caller
    // that the job did not get done.
    int m_nExitCode = 0;
    // set by Reset in Options: ExitInstance starts a new instance with /reset
    bool m_bRelaunchWithReset = false;
    bool m_bThemeLoaded;
    bool m_bNativeMenus;
    CRenderersData m_Renderers;
    CString     m_strVersion;
    CString     m_AudioRendererDisplayName_CL;

    std::unique_ptr<CAppSettings> m_s;

    typedef UINT(*PTR_GetRemoteControlCode)(UINT nInputcode, HRAWINPUT hRawInput);

    PTR_GetRemoteControlCode    GetRemoteControlCode;
    COLORPROPERTY_RANGE*        GetColorControl(ControlType nFlag);
    void                        ResetColorControlRange();
    void                        UpdateColorControlRange(bool isEVR);
    VMR9ProcAmpControlRange*    GetVMR9ColorControl(ControlType nFlag);
    DXVA2_ValueRange*           GetEVRColorControl(ControlType nFlag);

    static void RunAsAdministrator(LPCTSTR strCommand, LPCTSTR strArgs, bool bWaitProcess);

    void RegisterHotkeys();
    void UnregisterHotkeys();

public:
    virtual BOOL InitInstance() override;
    virtual int ExitInstance() override;
    virtual BOOL SaveAllModified() override;

public:
    void HookModuleLoading();
    void SetClosingState();

public:
    DECLARE_MESSAGE_MAP()
    afx_msg void OnAppAbout();
    afx_msg void OnFileExit();
    afx_msg void OnHelpShowcommandlineswitches();
};

bool ReadRegistryDWORD(HKEY hKeyRoot, const wchar_t* subKey, const wchar_t* valueName, DWORD& value);
bool ReadRegistryString(HKEY hKeyRoot, LPCWSTR subKey, LPCWSTR valueName, CString& value);
bool WriteRegistryDWORD(HKEY hKeyRoot, LPCWSTR subKey, LPCWSTR valueName, DWORD value);
bool WriteRegistryString(HKEY hKeyRoot, LPCWSTR subKey, LPCWSTR valueName, const CString& value);

#define AfxGetAppSettings() (*static_cast<CMPlayerCApp*>(AfxGetApp())->m_s.get())
#define AfxGetMyApp()       static_cast<CMPlayerCApp*>(AfxGetApp())

#define GetEventd() AfxGetMyApp()->m_eventd

#define AppIsThemeLoaded() (static_cast<CMPlayerCApp*>(AfxGetApp())->m_bThemeLoaded)
#define AppNeedsThemedControls() (AppIsThemeLoaded() && CMPCTheme::drawThemedControls)
#define AppNeedsThemedMenus() (AppIsThemeLoaded() && !static_cast<CMPlayerCApp*>(AfxGetApp())->m_bNativeMenus)

#define AfxGetMainFrame()   static_cast<CMainFrame*>(AfxGetMainWnd())
#define AfxFindMainFrame()  dynamic_cast<CMainFrame*>(AfxGetMainWnd())
