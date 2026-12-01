#include "stdafx.h"
#include "CMPCThemeUtil.h"
#include "CMPCTheme.h"
#include "mplayerc.h"
#include "MainFrm.h"
#include "CMPCThemeStatic.h"
#include "CMPCThemeDialog.h"
#include "CMPCThemeSliderCtrl.h"
#include "CMPCThemeTabCtrl.h"
#include "VersionHelpersInternal.h"
#include "CMPCThemeTitleBarControlButton.h"
#include "CMPCThemeInternalPropertyPageWnd.h"
#include "CMPCThemeWin10Api.h"
#include "Translations.h"
#include "ImageGrayer.h"
#include "CMPCThemePropPageButton.h"
#include "CMPCThemeMenu.h"
#include "CMPCThemePropPageFrame.h"
#include <dwmapi.h>
#undef SubclassWindow

using DLGTEMPLATEEX = _DialogSplitHelper::DLGTEMPLATEEX;
using DLGITEMTEMPLATEEX = _DialogSplitHelper::DLGITEMTEMPLATEEX;

const UINT CMPCThemeUtil::WM_MPCTHEMECHANGED = RegisterWindowMessage(_T("MPC-HC Theme Changed"));

CBrush CMPCThemeUtil::contentBrush;
CBrush CMPCThemeUtil::windowBrush;
CBrush CMPCThemeUtil::controlAreaBrush;
CBrush CMPCThemeUtil::W10DarkThemeFileDialogInjectedBGBrush;
NONCLIENTMETRICS CMPCThemeUtil::nonClientMetrics = { 0 };
bool CMPCThemeUtil::metricsNeedCalculation = true;

CMPCThemeUtil::CMPCThemeUtil():
    themedDialogToolTipParent(nullptr)
{
}

CMPCThemeUtil::~CMPCThemeUtil()
{
    for (u_int i = 0; i < allocatedWindows.size(); i++) {
        delete allocatedWindows[i];
    }
}

void CMPCThemeUtil::fulfillThemeReqs(CWnd* wnd, SpecialThemeCases specialCase /* = 0 */)
{
    if (AppIsThemeLoaded()) {

        initHelperObjects();

        CWnd* pChild = wnd->GetWindow(GW_CHILD);
        while (pChild) {
            LRESULT lRes = pChild->SendMessage(WM_GETDLGCODE, 0, 0);
            CWnd* tChild = pChild;
            pChild = pChild->GetNextWindow(); //increment before any unsubclassing
            CString runtimeClass = tChild->GetRuntimeClass()->m_lpszClassName;
            TCHAR windowClass[MAX_PATH];
            ::GetClassName(tChild->GetSafeHwnd(), windowClass, _countof(windowClass));
            DWORD style = tChild->GetStyle();
            DWORD buttonType = (style & BS_TYPEMASK);
            DWORD staticStyle = (style & SS_TYPEMASK);
            CString windowTitle;

            if (tChild->m_hWnd) {
                tChild->GetWindowText(windowTitle);
            }
            bool canSubclass = (CWnd::FromHandlePermanent(tChild->GetSafeHwnd()) == NULL); //refuse to subclass if already subclassed.  in this case the member class should be updated rather than dynamically subclassing

            if (canSubclass) {
                if (DLGC_BUTTON == (lRes & DLGC_BUTTON)) {
                    if (DLGC_DEFPUSHBUTTON == (lRes & DLGC_DEFPUSHBUTTON) || DLGC_UNDEFPUSHBUTTON == (lRes & DLGC_UNDEFPUSHBUTTON)) {
                        CMPCThemeButton* pObject;
                        if (specialCase == ExternalPropertyPageWithDefaultButton && windowTitle == "Default" && AppNeedsThemedControls()) {
                            pObject = DEBUG_NEW CMPCThemePropPageButton();
                        } else {
                            pObject = DEBUG_NEW CMPCThemeButton();
                        }
                        makeThemed(pObject, tChild);
                    } else if (DLGC_BUTTON == (lRes & DLGC_BUTTON) && (buttonType == BS_CHECKBOX || buttonType == BS_AUTOCHECKBOX)) {
                        CMPCThemeRadioOrCheck* pObject = DEBUG_NEW CMPCThemeRadioOrCheck();
                        makeThemed(pObject, tChild);
                    } else if (DLGC_BUTTON == (lRes & DLGC_BUTTON) && (buttonType == BS_3STATE || buttonType == BS_AUTO3STATE)) {
                        CMPCThemeRadioOrCheck* pObject = DEBUG_NEW CMPCThemeRadioOrCheck();
                        makeThemed(pObject, tChild);
                    } else if (DLGC_RADIOBUTTON == (lRes & DLGC_RADIOBUTTON) && (buttonType == BS_RADIOBUTTON || buttonType == BS_AUTORADIOBUTTON)) {
                        CMPCThemeRadioOrCheck* pObject = DEBUG_NEW CMPCThemeRadioOrCheck();
                        makeThemed(pObject, tChild);
                    } else { //what other buttons?
                        //                        int a = 1;
                    }
                } else if (0 == _tcsicmp(windowClass, WC_SCROLLBAR)) {
                } else if (0 == _tcsicmp(windowClass, WC_BUTTON) && buttonType == BS_GROUPBOX) {
                    CMPCThemeGroupBox* pObject = DEBUG_NEW CMPCThemeGroupBox();
                    makeThemed(pObject, tChild);
                    if (AppNeedsThemedControls()) { //only strip the visual style when we take over the painting
                        SetWindowTheme(tChild->GetSafeHwnd(), L"", L"");
                    }
                } else if (0 == _tcsicmp(windowClass, WC_STATIC) && SS_ICON == staticStyle) { //don't touch icons for now
                } else if (0 == _tcsicmp(windowClass, WC_STATIC) && SS_BITMAP == staticStyle) { //don't touch BITMAPS for now
                } else if (0 == _tcsicmp(windowClass, WC_STATIC) && SS_OWNERDRAW == staticStyle) { //don't touch OWNERDRAW for now
                } else if (0 == _tcsicmp(windowClass, WC_STATIC) && (staticStyle < SS_OWNERDRAW || SS_ETCHEDHORZ == staticStyle || SS_ETCHEDVERT == staticStyle || SS_ETCHEDFRAME == staticStyle)) {
                    LITEM li = { 0 };
                    li.mask = LIF_ITEMINDEX | LIF_ITEMID;
                    if (::SendMessage(tChild->GetSafeHwnd(), LM_GETITEM, 0, (LPARAM)& li)) { //we appear to have a linkctrl
                        CMPCThemeLinkCtrl* pObject = DEBUG_NEW CMPCThemeLinkCtrl();
                        makeThemed(pObject, tChild);
                    } else {
                        CMPCThemeStatic* pObject = DEBUG_NEW CMPCThemeStatic();
                        if (0 == (style & SS_LEFTNOWORDWRAP) && 0 == windowTitle.Left(20).Compare(_T("Select which output "))) {
                            //this is a hack for LAVFilters to avoid wrapping the statics
                            //FIXME by upstreaming a change to dialog layout of lavfilters, or by developing a dynamic re-layout engine
                            CRect wr;
                            tChild->GetWindowRect(wr);
                            wnd->ScreenToClient(wr);
                            wr.right += 5;
                            tChild->MoveWindow(wr);
                        }
                        makeThemed(pObject, tChild);
                        if (ExternalPropertyPageWithAnalogCaptureSliders == specialCase && 0x416 == GetDlgCtrlID(tChild->m_hWnd)) {
                            CStringW str;
                            pObject->GetWindowTextW(str);
                            str.Replace(L" \r\n ", L"\r\n"); //this prevents double-wrapping due to the space wrapping before the carriage return
                            pObject->SetWindowTextW(str);
                            pObject->ModifyStyle(0, TBS_DOWNISLEFT);
                        }
                    }
                } else if (0 == _tcsicmp(windowClass, WC_EDIT)) {
                    CMPCThemeEdit* pObject = DEBUG_NEW CMPCThemeEdit();
                    makeThemed(pObject, tChild);
                } else if (0 == _tcsicmp(windowClass, UPDOWN_CLASS)) {
                    CMPCThemeSpinButtonCtrl* pObject = DEBUG_NEW CMPCThemeSpinButtonCtrl();
                    makeThemed(pObject, tChild);
                } else if (0 == _tcsicmp(windowClass, _T("#32770"))) { //dialog class
                    CMPCThemeDialog* pObject = DEBUG_NEW CMPCThemeDialog(windowTitle == "");
                    pObject->SetSpecialCase(specialCase);
                    makeThemed(pObject, tChild);
                } else if (0 == _tcsicmp(windowClass, WC_COMBOBOX)) {
                    CMPCThemeComboBox* pObject = DEBUG_NEW CMPCThemeComboBox();
                    makeThemed(pObject, tChild);
                } else if (0 == _tcsicmp(windowClass, WC_LISTVIEW)) {
                    CMPCThemePlayerListCtrl* pObject = DEBUG_NEW CMPCThemePlayerListCtrl();
                    makeThemed(pObject, tChild);
                } else if (0 == _tcsicmp(windowClass, WC_LISTBOX)) {
                    CMPCThemeListBox* pObject = DEBUG_NEW CMPCThemeListBox();
                    makeThemed(pObject, tChild);
                } else if (0 == _tcsicmp(windowClass, TRACKBAR_CLASS)) {
                    CMPCThemeSliderCtrl* pObject = DEBUG_NEW CMPCThemeSliderCtrl();
                    makeThemed(pObject, tChild);
                    if (ExternalPropertyPageWithAnalogCaptureSliders == specialCase) {
                        pObject->ModifyStyle(0, TBS_DOWNISLEFT);
                    }
                } else if (0 == _tcsicmp(windowClass, WC_TABCONTROL)) {
                    CMPCThemeTabCtrl* pObject = DEBUG_NEW CMPCThemeTabCtrl();
                    makeThemed(pObject, tChild);
                } else if (windowTitle == _T("CInternalPropertyPageWnd")) { //only seems to be needed for windows from external filters?
                    CMPCThemeInternalPropertyPageWnd* pObject = DEBUG_NEW CMPCThemeInternalPropertyPageWnd();
                    makeThemed(pObject, tChild);
                }
            }
            if (0 == _tcsicmp(windowClass, _T("#32770"))) { //dialog class
                fulfillThemeReqs(tChild, specialCase);
            } else if (windowTitle == _T("CInternalPropertyPageWnd")) { //internal window encompassing property pages
                fulfillThemeReqs(tChild);
            }
        }
    }
}

void CMPCThemeUtil::initHelperObjects()
{
    if (contentBrush.m_hObject == nullptr) {
        contentBrush.CreateSolidBrush(CMPCTheme::ContentBGColor);
    }
    if (windowBrush.m_hObject == nullptr) {
        windowBrush.CreateSolidBrush(CMPCTheme::WindowBGColor);
    }
    if (controlAreaBrush.m_hObject == nullptr) {
        controlAreaBrush.CreateSolidBrush(CMPCTheme::ControlAreaBGColor);
    }
    if (W10DarkThemeFileDialogInjectedBGBrush.m_hObject == nullptr) {
        W10DarkThemeFileDialogInjectedBGBrush.CreateSolidBrush(CMPCTheme::W10DarkThemeFileDialogInjectedBGColor);
    }
}

void CMPCThemeUtil::makeThemed(CWnd* pObject, CWnd* tChild)
{
    allocatedWindows.push_back(pObject);
    pObject->SubclassWindow(tChild->GetSafeHwnd());
}

void CMPCThemeUtil::EnableThemedDialogTooltips(CDialog* wnd)
{
    if (AppNeedsThemedControls()) {
        if (themedDialogToolTip.m_hWnd) {
            themedDialogToolTip.DestroyWindow();
        }
        themedDialogToolTipParent = wnd;
        themedDialogToolTip.Create(wnd, TTS_NOPREFIX | TTS_ALWAYSTIP);
        themedDialogToolTip.Activate(TRUE);
        themedDialogToolTip.SetDelayTime(TTDT_AUTOPOP, 10000);
        //enable tooltips for all child windows
        CWnd* pChild = wnd->GetWindow(GW_CHILD);
        while (pChild) {
            themedDialogToolTip.AddTool(pChild, LPSTR_TEXTCALLBACK);
            pChild = pChild->GetNextWindow();
        }
    } else {
        wnd->EnableToolTips(TRUE);
    }
}

void CMPCThemeUtil::RedrawDialogTooltipIfVisible() {
    if (AppNeedsThemedControls() && themedDialogToolTip.m_hWnd) {
        themedDialogToolTip.RedrawIfVisible();
    } else {
        AFX_MODULE_THREAD_STATE* pModuleThreadState = AfxGetModuleThreadState();
        CToolTipCtrl* pToolTip = pModuleThreadState->m_pToolTip;
        if (pToolTip && ::IsWindow(pToolTip->m_hWnd) && pToolTip->IsWindowVisible()) {
            pToolTip->Update();
        }
    }
}

void CMPCThemeUtil::PlaceThemedDialogTooltip(UINT_PTR nID)
{
    if (AppNeedsThemedControls() && IsWindow(themedDialogToolTip)) {
        if (::IsWindow(themedDialogToolTipParent->GetSafeHwnd())) {
            CWnd* controlWnd = themedDialogToolTipParent->GetDlgItem(nID);
            themedDialogToolTip.SetHoverPosition(controlWnd);
        }
    }
}

void CMPCThemeUtil::RelayThemedDialogTooltip(MSG* pMsg)
{
    if (AppNeedsThemedControls() && IsWindow(themedDialogToolTip)) {
        themedDialogToolTip.RelayEvent(pMsg);
    }
}

LRESULT CALLBACK wndProcFileDialog(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    WNDPROC wndProcSink = NULL;
    wndProcSink = (WNDPROC)GetProp(hWnd, _T("WNDPROC_SINK"));
    if (!wndProcSink) {
        return 0;
    }
    if (WM_CTLCOLOREDIT == uMsg) {
        return (LRESULT)CMPCThemeUtil::getCtlColorFileDialog((HDC)wParam, CTLCOLOR_EDIT);
    }
    return ::CallWindowProc(wndProcSink, hWnd, uMsg, wParam, lParam);
}

void CMPCThemeUtil::subClassFileDialogWidgets(HWND widget, HWND parent, wchar_t* childWindowClass) {
    if (0 == _wcsicmp(childWindowClass, WC_STATIC)) {
        CWnd* c = CWnd::FromHandle(widget);
        c->UnsubclassWindow();
        CMPCThemeStatic* pObject = DEBUG_NEW CMPCThemeStatic();
        pObject->setFileDialogChild(true);
        allocatedWindows.push_back(pObject);
        pObject->SubclassWindow(widget);
    } else if (0 == _wcsicmp(childWindowClass, WC_BUTTON)) {
        CWnd* c = CWnd::FromHandle(widget);
        DWORD style = c->GetStyle();
        DWORD buttonType = (style & BS_TYPEMASK);
        if (buttonType == BS_CHECKBOX || buttonType == BS_AUTOCHECKBOX) {
            c->UnsubclassWindow();
            CMPCThemeRadioOrCheck* pObject = DEBUG_NEW CMPCThemeRadioOrCheck();
            pObject->setFileDialogChild(true);
            allocatedWindows.push_back(pObject);
            pObject->SubclassWindow(widget);
        }
    } else if (0 == _wcsicmp(childWindowClass, WC_EDIT)) {
        CWnd* c = CWnd::FromHandle(widget);
        c->UnsubclassWindow();
        CMPCThemeEdit* pObject = DEBUG_NEW CMPCThemeEdit();
        pObject->setFileDialogChild(true);
        allocatedWindows.push_back(pObject);
        pObject->SubclassWindow(widget);
        if (nullptr == GetProp(parent, _T("WNDPROC_SINK"))) {
            LONG_PTR wndProcOld = ::SetWindowLongPtr(parent, GWLP_WNDPROC, (LONG_PTR)wndProcFileDialog);
            SetProp(parent, _T("WNDPROC_SINK"), (HANDLE)wndProcOld);
        }
    }
}

//called from the dialog's own OnFolderChange, the first callback at which the injected controls exist;
//the dialog is not visible yet, so this does not depend on the player being the active window.
//hard coded behavior for windows 10 dark theme file dialogs, irrespective of theme loaded by user (fixing windows bugs)
void CMPCThemeUtil::subClassFileDialog(IFileDialog* pfd) {
    if (fileDialogSubclassed || !pfd || !AfxGetAppSettings().bWindows10DarkThemeActive) { //OnFolderChange fires again on every navigation
        return;
    }
    HWND dialogHandle = nullptr;
    CComQIPtr<IOleWindow> pOleWindow(pfd);
    if (!pOleWindow || FAILED(pOleWindow->GetWindow(&dialogHandle)) || !dialogHandle) {
        return;
    }
    initHelperObjects();

    HWND duiview = ::FindWindowExW(dialogHandle, NULL, L"DUIViewWndClassName", NULL);
    HWND duihwnd = ::FindWindowExW(duiview, NULL, L"DirectUIHWND", NULL);

    if (duihwnd) { //we found the FileDialog
        if (dialogProminentControlStringID) { //if this is set, we assume there is a single prominent control (note, it's in the filedialog main window)
            subClassFileDialogRecurse(dialogHandle, ProminentControlIDWidget);
        } else {
            subClassFileDialogRecurse(duihwnd, RecurseSinkWidgets);
        }
        fileDialogSubclassed = true;
        ::RedrawWindow(duiview, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    }
}

void CMPCThemeUtil::subClassFileDialogRecurse(HWND hWnd, FileDialogWidgetSearch searchType) {
    HWND pChild = ::GetWindow(hWnd, GW_CHILD);
    while (pChild) {
        WCHAR childWindowClass[MAX_PATH];
        ::GetClassName(pChild, childWindowClass, _countof(childWindowClass));
        if (searchType == RecurseSinkWidgets) {
            if (0 == _wcsicmp(childWindowClass, L"FloatNotifySink")) { //children are the injected controls
                subClassFileDialogRecurse(pChild, ThemeAllChildren); //recurse and theme all children of sink
            }
        } else if (searchType == ThemeAllChildren) {
            subClassFileDialogWidgets(pChild, hWnd, childWindowClass);
        } else if (searchType == ProminentControlIDWidget){
            WCHAR str[MAX_PATH];
            ::GetWindowText(pChild, str, _countof(str));
            if (0 == _wcsicmp(str, ResStr(dialogProminentControlStringID))) {
                subClassFileDialogWidgets(pChild, hWnd, childWindowClass);
                return;
            }
        }
        pChild = ::GetNextWindow(pChild, GW_HWNDNEXT);
    }
}

void CMPCThemeUtil::redrawAllThemedWidgets() {
    for (auto w : allocatedWindows) {
        w->RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    }
}

AFX_STATIC DLGITEMTEMPLATE* AFXAPI _AfxFindNextDlgItem(DLGITEMTEMPLATE* pItem, BOOL bDialogEx);
AFX_STATIC DLGITEMTEMPLATE* AFXAPI _AfxFindFirstDlgItem(const DLGTEMPLATE* pTemplate);

AFX_STATIC inline BOOL IsDialogEx(const DLGTEMPLATE* pTemplate)
{
    return ((DLGTEMPLATEEX*)pTemplate)->signature == 0xFFFF;
}

static inline WORD& DlgTemplateItemCount(DLGTEMPLATE* pTemplate)
{
    if (IsDialogEx(pTemplate)) {
        return reinterpret_cast<DLGTEMPLATEEX*>(pTemplate)->cDlgItems;
    } else {
        return pTemplate->cdit;
    }
}

static inline const WORD& DlgTemplateItemCount(const DLGTEMPLATE* pTemplate)
{
    if (IsDialogEx(pTemplate)) {
        return reinterpret_cast<const DLGTEMPLATEEX*>(pTemplate)->cDlgItems;
    } else {
        return pTemplate->cdit;
    }
}

bool CMPCThemeUtil::ModifyTemplates(CPropertySheet* sheet, CRuntimeClass* pageClass, DWORD id, DWORD addStyle, DWORD removeStyle)
{
    //the patch lands in the loaded resource, so it outlives the theme it was made for;
    //with the theme off, take it back out again
    if (!AppNeedsThemedControls()) {
        std::swap(addStyle, removeStyle);
    }
    PROPSHEETHEADER m_psh = sheet->m_psh;
    for (int i = 0; i < sheet->GetPageCount(); i++) {
        CPropertyPage* pPage = sheet->GetPage(i);
        if (nullptr == AfxDynamicDownCast(pageClass, pPage)) {
            continue;
        }
        PROPSHEETPAGE* tpsp = &pPage->m_psp;

        const DLGTEMPLATE* pTemplate;
        if (tpsp->dwFlags & PSP_DLGINDIRECT) {
            pTemplate = tpsp->pResource;
        } else {
            HRSRC hResource = ::FindResource(tpsp->hInstance, tpsp->pszTemplate, RT_DIALOG);
            if (hResource == NULL) {
                return false;
            }
            HGLOBAL hTemplate = LoadResource(tpsp->hInstance, hResource);
            if (hTemplate == NULL) {
                return false;
            }
            pTemplate = (LPCDLGTEMPLATE)LockResource(hTemplate);
            if (pTemplate == NULL) {
                return false;
            }
        }

        if (afxOccManager != NULL) {
            DLGITEMTEMPLATE* pItem = _AfxFindFirstDlgItem(pTemplate);
            DLGITEMTEMPLATE* pNextItem;
            BOOL bDialogEx = IsDialogEx(pTemplate);

            int iItem, iItems = DlgTemplateItemCount(pTemplate);

            for (iItem = 0; iItem < iItems; iItem++) {
                pNextItem = _AfxFindNextDlgItem(pItem, bDialogEx);
                DWORD dwOldProtect, tp;
                if (bDialogEx) {
                    auto* pItemEx = (DLGITEMTEMPLATEEX*)pItem;
                    if (pItemEx->id == id) {
                        if (VirtualProtect(&pItemEx->style, sizeof(pItemEx->style), PAGE_READWRITE, &dwOldProtect)) {
                            pItemEx->style |= addStyle;
                            pItemEx->style &= ~removeStyle;
                            VirtualProtect(&pItemEx->style, sizeof(pItemEx->style), dwOldProtect, &tp);
                        }
                    }
                } else {
                    if (pItem->id == id) {
                        if (VirtualProtect(&pItem->style, sizeof(pItem->style), PAGE_READWRITE, &dwOldProtect)) {
                            pItem->style |= addStyle;
                            pItem->style &= ~removeStyle;
                            VirtualProtect(&pItem->style, sizeof(pItem->style), dwOldProtect, &tp);
                        }
                    }
                }
                pItem = pNextItem;
            }
        }
    }
    return true;
}

HBRUSH CMPCThemeUtil::getCtlColorFileDialog(HDC hDC, UINT nCtlColor)
{
    initHelperObjects();
    if (CTLCOLOR_EDIT == nCtlColor) {
        ::SetTextColor(hDC, CMPCTheme::W10DarkThemeFileDialogInjectedTextColor);
        ::SetBkColor(hDC, CMPCTheme::W10DarkThemeFileDialogInjectedBGColor);
        return W10DarkThemeFileDialogInjectedBGBrush;
    } else if (CTLCOLOR_STATIC == nCtlColor) {
        ::SetTextColor(hDC, CMPCTheme::W10DarkThemeFileDialogInjectedTextColor);
        ::SetBkColor(hDC, CMPCTheme::W10DarkThemeFileDialogInjectedBGColor);
        return W10DarkThemeFileDialogInjectedBGBrush;
    } else if (CTLCOLOR_BTN == nCtlColor) {
        ::SetTextColor(hDC, CMPCTheme::W10DarkThemeFileDialogInjectedTextColor);
        ::SetBkColor(hDC, CMPCTheme::W10DarkThemeFileDialogInjectedBGColor);
        return W10DarkThemeFileDialogInjectedBGBrush;
    } else {
        return NULL;
    }
}

HBRUSH CMPCThemeUtil::getCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
    if (AppNeedsThemedControls()) {
        initHelperObjects();
        LRESULT lResult;
        if (pWnd->SendChildNotifyLastMsg(&lResult)) {
            return (HBRUSH)lResult;
        }
        if (CTLCOLOR_LISTBOX == nCtlColor) {
            pDC->SetTextColor(CMPCTheme::TextFGColor);
            pDC->SetBkColor(CMPCTheme::ContentBGColor);
            return contentBrush;
        } else {
            pDC->SetTextColor(CMPCTheme::TextFGColor);
            pDC->SetBkColor(CMPCTheme::WindowBGColor);
            return windowBrush;
        }
    }
    return nullptr;
}

bool CMPCThemeUtil::MPCThemeEraseBkgnd(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
    if (AppNeedsThemedControls()) {
        CRect rect;
        pWnd->GetClientRect(rect);
        if (CTLCOLOR_DLG == nCtlColor) { //only supported "class" for now
            pDC->FillSolidRect(rect, CMPCTheme::WindowBGColor);
        } else {
            return false;
        }
        return true;
    } else {
        return false;
    }
}

bool CMPCThemeUtil::getFontByFaceForDpi(CFont& font, const wchar_t* fontName, int size, UINT dpi, LONG weight)
{
    LOGFONT lf;
    memset(&lf, 0, sizeof(LOGFONT));

    lf.lfHeight = -MulDiv(size, dpi, 72);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcsncpy_s(lf.lfFaceName, fontName, LF_FACESIZE);

    return font.CreateFontIndirect(&lf);
}

bool CMPCThemeUtil::getFontByFace(CFont& font, CWnd* wnd, const wchar_t* fontName, int size, LONG weight)
{
    if (!wnd) {
        wnd = AfxGetMainWnd();
    }

    DpiHelper dpiWindow;
    dpiWindow.Override(wnd->GetSafeHwnd());

    return getFontByFaceForDpi(font, fontName, size, dpiWindow.DPIY(), weight);
}

bool CMPCThemeUtil::getFixedFont(CFont& font, CDC* pDC, CWnd* wnd)
{
    if (!wnd) {
        wnd = AfxGetMainWnd();
    }

    DpiHelper dpiWindow;
    dpiWindow.Override(wnd->GetSafeHwnd());

    LOGFONT tlf;
    memset(&tlf, 0, sizeof(LOGFONT));
    tlf.lfHeight = -MulDiv(10, dpiWindow.DPIY(), 72);
    tlf.lfQuality = CLEARTYPE_QUALITY;
    tlf.lfWeight = FW_REGULAR;
    wcsncpy_s(tlf.lfFaceName, _T("Consolas"), LF_FACESIZE);
    return font.CreateFontIndirect(&tlf);
}

bool CMPCThemeUtil::getFontByType(CFont& font, CWnd* wnd, int type, bool underline, bool bold)
{
    if (!wnd) {
        wnd = AfxGetMainWnd();
    }

    DpiHelper dpiWindow;
    dpiWindow.Override(wnd->GetSafeHwnd());

    return getFontByTypeForDpi(font, type, dpiWindow.DPIY(), underline, bold);
}

bool CMPCThemeUtil::getFontByTypeForDpi(CFont& font, int type, UINT dpi, bool underline, bool bold)
{
    /* adipose: works poorly for dialogs as they cannot be scaled to fit zoomed fonts, only use for menus and status bars*/
    GetMetrics();

    //metrics will have the right fonts for the main window, but current window may be on another screen
    DpiHelper dpiMain;
    dpiMain.Override(AfxGetMainWnd()->GetSafeHwnd());

    LOGFONT* lf;
    if (type == CaptionFont) {
        lf = &nonClientMetrics.lfCaptionFont;
    } else if (type == SmallCaptionFont) {
        lf = &nonClientMetrics.lfSmCaptionFont;
    } else if (type == MenuFont) {
        lf = &nonClientMetrics.lfMenuFont;
    } else if (type == StatusFont) {
        lf = &nonClientMetrics.lfStatusFont;
    } else if (type == MessageFont || type == DialogFont) {
        lf = &nonClientMetrics.lfMessageFont;
#if 0
    } else if (type == DialogFont) { //hack for compatibility with MS SHell Dlg (8) used in dialogs
        DpiHelper dpiWindow;
        dpiWindow.Override(AfxGetMainWnd()->GetSafeHwnd());

        LOGFONT tlf;
        memset(&tlf, 0, sizeof(LOGFONT));
        tlf.lfHeight = -MulDiv(8, dpiWindow.DPIY(), 72);
        tlf.lfQuality = CLEARTYPE_QUALITY;
        tlf.lfWeight = FW_REGULAR;
        wcsncpy_s(tlf.lfFaceName, m.lfMessageFont.lfFaceName, LF_FACESIZE);
        //wcsncpy_s(tlf.lfFaceName, _T("MS Shell Dlg"), LF_FACESIZE);
        lf = &tlf;
#endif
    } else {
        lf = &nonClientMetrics.lfMessageFont;
    }

    int newHeight = MulDiv(lf->lfHeight, dpi, dpiMain.DPIY());
    if (underline || bold || newHeight != lf->lfHeight) {
        LOGFONT tlf;
        memset(&tlf, 0, sizeof(LOGFONT));
        tlf.lfHeight = newHeight;
        tlf.lfQuality = lf->lfQuality;
        tlf.lfWeight = lf->lfWeight;
        wcsncpy_s(tlf.lfFaceName, lf->lfFaceName, LF_FACESIZE);
        tlf.lfUnderline = underline;
        if (bold) {
            tlf.lfWeight = FW_BOLD;
        }
        return font.CreateFontIndirect(&tlf);
    } else {
        return font.CreateFontIndirect(lf);
    }
}

CSize CMPCThemeUtil::GetTextSize(CString str, CDC* pDC, CFont* font)
{
    CFont* pOldFont = pDC->SelectObject(font);

    CRect r = { 0, 0, 0, 0 };
    pDC->DrawTextW(str, r, DT_SINGLELINE | DT_CALCRECT);
    CSize cs = r.Size();
    pDC->SelectObject(pOldFont);
    return cs;
}

CSize CMPCThemeUtil::GetTextSize(CString str, HDC hDC, CFont* font)
{
    CDC* pDC = CDC::FromHandle(hDC);
    return GetTextSize(str, pDC, font);
}

CSize CMPCThemeUtil::GetTextSize(CString str, HDC hDC, CWnd *wnd, int type)
{
    CDC* pDC = CDC::FromHandle(hDC);
    CFont font;
    getFontByType(font, wnd, type);

    return GetTextSize(str, pDC, &font);
}

CSize CMPCThemeUtil::GetTextSizeDiff(CString str, HDC hDC, CWnd* wnd, int type, CFont* curFont)
{
    CSize cs = GetTextSize(str, hDC, wnd, type);
    CDC* cDC = CDC::FromHandle(hDC);
    CFont* pOldFont = cDC->SelectObject(curFont);
    CSize curCs = cDC->GetTextExtent(str);
    cDC->SelectObject(pOldFont);

    return cs - curCs;
}

void CMPCThemeUtil::GetMetrics(bool reset /* = false */)
{
    NONCLIENTMETRICS *m = &nonClientMetrics;
    if (m->cbSize == 0 || metricsNeedCalculation || reset) {
        m->cbSize = sizeof(NONCLIENTMETRICS);
        ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(NONCLIENTMETRICS), m, 0);
        if (AfxGetMainWnd() == nullptr) {//this used to happen when CPreView::OnCreate was calling ScaleFont, should no longer occur
            return; //we can do nothing more if main window not found yet, and metricsNeedCalculation will remain set
        }

        DpiHelper dpi, dpiWindow;
        dpiWindow.Override(AfxGetMainWnd()->GetSafeHwnd());

        //getclientmetrics is ignorant of per window DPI
        if (dpi.ScaleFactorY() != dpiWindow.ScaleFactorY()) {
            m->lfCaptionFont.lfHeight = dpiWindow.ScaleSystemToOverrideY(m->lfCaptionFont.lfHeight);
            m->lfSmCaptionFont.lfHeight = dpiWindow.ScaleSystemToOverrideY(m->lfSmCaptionFont.lfHeight);
            m->lfMenuFont.lfHeight = dpiWindow.ScaleSystemToOverrideY(m->lfMenuFont.lfHeight);
            m->lfStatusFont.lfHeight = dpiWindow.ScaleSystemToOverrideY(m->lfStatusFont.lfHeight);
            m->lfMessageFont.lfHeight = dpiWindow.ScaleSystemToOverrideY(m->lfMessageFont.lfHeight);
        }
        metricsNeedCalculation = false;
    }
}

void CMPCThemeUtil::initMemDC(CDC* pDC, CDC& dcMem, CBitmap& bmMem, CRect rect)
{
    dcMem.CreateCompatibleDC(pDC);
    dcMem.SetBkColor(pDC->GetBkColor());
    dcMem.SetTextColor(pDC->GetTextColor());
    dcMem.SetBkMode(pDC->GetBkMode());
    dcMem.SelectObject(pDC->GetCurrentFont());

    bmMem.CreateCompatibleBitmap(pDC, rect.Width(), rect.Height());
    dcMem.SelectObject(&bmMem);
    dcMem.BitBlt(0, 0, rect.Width(), rect.Height(), pDC, rect.left, rect.top, SRCCOPY);
}

void CMPCThemeUtil::flushMemDC(CDC* pDC, CDC& dcMem, CRect rect)
{
    pDC->BitBlt(rect.left, rect.top, rect.Width(), rect.Height(), &dcMem, 0, 0, SRCCOPY);
}


void CMPCThemeUtil::DrawBufferedText(CDC* pDC, CString text, CRect rect, UINT format)
{
    CDC dcMem;
    dcMem.CreateCompatibleDC(pDC);
    dcMem.SetBkColor(pDC->GetBkColor());
    dcMem.SetTextColor(pDC->GetTextColor());
    dcMem.SetBkMode(pDC->GetBkMode());
    dcMem.SelectObject(pDC->GetCurrentFont());

    CBitmap bmMem;
    bmMem.CreateCompatibleBitmap(pDC, rect.Width(), rect.Height());
    dcMem.SelectObject(&bmMem);
    dcMem.BitBlt(0, 0, rect.Width(), rect.Height(), pDC, rect.left, rect.top, SRCCOPY);

    CRect tr = rect;
    tr.OffsetRect(-tr.left, -tr.top);
    dcMem.DrawTextW(text, tr, format);

    pDC->BitBlt(rect.left, rect.top, rect.Width(), rect.Height(), &dcMem, 0, 0, SRCCOPY);
}

void CMPCThemeUtil::Draw2BitTransparent(CDC& dc, int left, int top, int width, int height, CBitmap& bmp, COLORREF fgColor)
{
    COLORREF crOldTextColor = dc.GetTextColor();
    COLORREF crOldBkColor = dc.GetBkColor();

    CDC dcBMP;
    dcBMP.CreateCompatibleDC(&dc);

    dcBMP.SelectObject(bmp);
    dc.BitBlt(left, top, width, height, &dcBMP, 0, 0, SRCINVERT); //SRCINVERT works to create mask from 2-bit image. same result as bitblt with text=0 and bk=0xffffff
    dc.SetBkColor(fgColor);        //paint: foreground color (1 in 2 bit)
    dc.SetTextColor(RGB(0, 0, 0)); //paint: black where transparent
    dc.BitBlt(left, top, width, height, &dcBMP, 0, 0, SRCPAINT);

    dc.SetTextColor(crOldTextColor);
    dc.SetBkColor(crOldBkColor);
}

#if 0
void CMPCThemeUtil::dbg(CString text, ...)
{
    va_list args;
    va_start(args, text);
    CString output;
    output.FormatV(text, args);
    OutputDebugString(output);
    OutputDebugString(_T("\n"));
    va_end(args);
}
#endif

float CMPCThemeUtil::getConstantFByDPI(CWnd* window, const float* constants)
{
    int index;
    DpiHelper dpiWindow;
    dpiWindow.Override(window->GetSafeHwnd());
    int dpi = dpiWindow.DPIX();

    if (dpi < 120) {
        index = 0;
    } else if (dpi < 144) {
        index = 1;
    } else if (dpi < 168) {
        index = 2;
    } else if (dpi < 192) {
        index = 3;
    } else {
        index = 4;
    }

    return constants[index];
}

int CMPCThemeUtil::getConstantByDPI(CWnd* window, const int* constants)
{
    int index;
    DpiHelper dpiWindow;
    dpiWindow.Override(window->GetSafeHwnd());
    int dpi = dpiWindow.DPIX();

    if (dpi < 120) {
        index = 0;
    } else if (dpi < 144) {
        index = 1;
    } else if (dpi < 168) {
        index = 2;
    } else if (dpi < 192) {
        index = 3;
    } else {
        index = 4;
    }

    return constants[index];
}

UINT CMPCThemeUtil::getResourceByDPI(CWnd* window, CDC* pDC, const UINT* resources)
{
    int index;
    //int dpi = pDC->GetDeviceCaps(LOGPIXELSX);
    DpiHelper dpiWindow;
    dpiWindow.Override(window->GetSafeHwnd());
    int dpi = dpiWindow.DPIX();

    if (dpi < 120) {
        index = 0;
    } else if (dpi < 144) {
        index = 1;
    } else if (dpi < 168) {
        index = 2;
    } else if (dpi < 192) {
        index = 3;
    } else {
        index = 4;
    }

    return resources[index];
}

const std::vector<CMPCTheme::pathPoint> CMPCThemeUtil::getIconPathByDPI(CWnd* wnd, WPARAM buttonType) {
    DpiHelper dpiWindow;
    dpiWindow.Override(wnd->GetSafeHwnd());

    int dpi = dpiWindow.DPIX();
    switch (buttonType) {
    case SC_MINIMIZE:
        if (dpi < 120) {
            return CMPCTheme::minimizeIcon96;
        } else if (dpi < 144) {
            return CMPCTheme::minimizeIcon120;
        } else if (dpi < 168) {
            return CMPCTheme::minimizeIcon144;
        } else if (dpi < 192) {
            return CMPCTheme::minimizeIcon168;
        } else {
            return CMPCTheme::minimizeIcon192;
        }
    case SC_RESTORE:
        if (dpi < 120) {
            return CMPCTheme::restoreIcon96;
        } else if (dpi < 144) {
            return CMPCTheme::restoreIcon120;
        } else if (dpi < 168) {
            return CMPCTheme::restoreIcon144;
        } else if (dpi < 192) {
            return CMPCTheme::restoreIcon168;
        } else {
            return CMPCTheme::restoreIcon192;
        }
    case SC_MAXIMIZE:
        if (dpi < 120) {
            return CMPCTheme::maximizeIcon96;
        } else if (dpi < 144) {
            return CMPCTheme::maximizeIcon120;
        } else if (dpi < 168) {
            return CMPCTheme::maximizeIcon144;
        } else if (dpi < 192) {
            return CMPCTheme::maximizeIcon168;
        } else {
            return CMPCTheme::maximizeIcon192;
        }
    case TOOLBAR_HIDE_ICON:
        if (dpi < 120) {
            return CMPCTheme::hideIcon96;
        } else if (dpi < 144) {
            return CMPCTheme::hideIcon120;
        } else if (dpi < 168) {
            return CMPCTheme::hideIcon144;
        } else if (dpi < 192) {
            return CMPCTheme::hideIcon168;
        } else {
            return CMPCTheme::hideIcon192;
        }
    case SC_CLOSE:
    default:
        if (dpi < 120) {
            return CMPCTheme::closeIcon96;
        } else if (dpi < 144) {
            return CMPCTheme::closeIcon120;
        } else if (dpi < 168) {
            return CMPCTheme::closeIcon144;
        } else if (dpi < 192) {
            return CMPCTheme::closeIcon168;
        } else {
            return CMPCTheme::closeIcon192;
        }
    }
}

//MapDialogRect deficiencies:
// 1. Caches results for windows even after they receive a DPI change
// 2. for templateless dialogs (e.g., MessageBoxDialog.cpp), the caching requires a reboot to fix
// 3. Does not honor selected font
// 4. For PropSheet, always uses "MS Shell Dlg" no matter what the sheet has selected in the .rc

void CMPCThemeUtil::MapDialogRectInternal(CDialog* wnd, CRect& r, CFont* font) {
    if (!font || !wnd) {
        return;
    }

    CDC* pDC;
    if ((pDC = wnd->GetDC())) {
        CFont* oldFont = pDC->SelectObject(font);

        //average character dimensions: https://web.archive.org/web/20131208002908/http://support.microsoft.com/kb/125681
        TEXTMETRICW tm;
        SIZE size;
        pDC->GetTextMetricsW(&tm);
        GetTextExtentPoint32W(pDC->GetSafeHdc(), L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 52, &size);
        pDC->SelectObject(oldFont);
        wnd->ReleaseDC(pDC);

        int avgWidth = (size.cx / 26 + 1) / 2;
        int avgHeight = (WORD)(tm.tmHeight + tm.tmExternalLeading); //adipose: added tmExternalLeading which was not mentioned in kb125681, but see GetFontDimensions()

        //MapDialogRect definition: https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-mapdialogrect
        r.left = MulDiv(r.left, avgWidth, 4);
        r.right = MulDiv(r.right, avgWidth, 4);
        r.top = MulDiv(r.top, avgHeight, 8);
        r.bottom = MulDiv(r.bottom, avgHeight, 8);
    }
}

void CMPCThemeUtil::MapDialogRectMessageFont(CDialog* wnd, CRect& r) {
    CFont msgFont;
    if (!getFontByType(msgFont, wnd, CMPCThemeUtil::MessageFont)) {
        return;
    }
    MapDialogRectInternal(wnd, r, &msgFont);
}

const std::vector<CMPCTheme::pathPoint> CMPCThemeUtil::getIconPathByDPI(CMPCThemeTitleBarControlButton* button)
{
    return getIconPathByDPI(button, button->getButtonType());
}

void CMPCThemeUtil::drawToolbarHideButton(CDC* pDC, CWnd* window, CRect iconRect, std::vector<CMPCTheme::pathPoint> icon, double dpiScaling, bool antiAlias, bool hover) {
    int iconWidth = CMPCThemeUtil::getConstantByDPI(window, CMPCTheme::ToolbarIconPathDimension);
    int iconHeight = iconWidth;
    float penThickness = 1;
    CPoint ul(iconRect.left + (iconRect.Width() - iconWidth) / 2, iconRect.top + (iconRect.Height() - iconHeight) / 2);
    CRect pathRect = {
        ul.x,
        ul.y,
        ul.x + iconWidth,
        ul.y + iconHeight
    };

    Gdiplus::Graphics gfx(pDC->m_hDC);
    if (antiAlias) {
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias8x8);
    }
    Gdiplus::Color lineClr;

    if (hover) { //draw like a win10 icon
        lineClr.SetFromCOLORREF(CMPCTheme::W10DarkThemeTitlebarIconPenColor);
    } else { //draw in fg color as there is no button bg
        lineClr.SetFromCOLORREF(CMPCTheme::TextFGColor);
    }
    Gdiplus::Pen iPen(lineClr, penThickness);
    if (penThickness >= 2) {
        iPen.SetLineCap(Gdiplus::LineCapSquare, Gdiplus::LineCapSquare, Gdiplus::DashCapFlat);
    }
    Gdiplus::REAL lastX = 0, lastY = 0;
    for (u_int i = 0; i < icon.size(); i++) {
        CMPCTheme::pathPoint p = icon[i];
        Gdiplus::REAL x = (Gdiplus::REAL)(pathRect.left + p.x);
        Gdiplus::REAL y = (Gdiplus::REAL)(pathRect.top + p.y);
        if (p.state == CMPCTheme::newPath) {
            lastX = x;
            lastY = y;
        } else if ((p.state == CMPCTheme::linePath || p.state == CMPCTheme::closePath) && i > 0) {
            gfx.DrawLine(&iPen, lastX, lastY, x, y);
            if (antiAlias && penThickness < 2) {
                gfx.DrawLine(&iPen, lastX, lastY, x, y); //draw again to brighten the AA diagonals
            }
            lastX = x;
            lastY = y;
        }
    }
}

void CMPCThemeUtil::drawGripper(CWnd* window, CWnd* dpiRefWnd, CRect rectGripper, CDC* pDC, bool rot90) {
    CPngImage image;
    image.Load(getResourceByDPI(dpiRefWnd, pDC, CMPCTheme::ThemeGrippers), AfxGetInstanceHandle());
    CImage gripperTemplate, gripperColorized;
    gripperTemplate.Attach((HBITMAP)image.Detach());
    ImageGrayer::Colorize(gripperTemplate, gripperColorized, CMPCTheme::GripperPatternColor, CMPCTheme::WindowBGColor, rot90);

    CDC mDC;
    mDC.CreateCompatibleDC(pDC);
    mDC.SelectObject(gripperColorized);

    CDC dcMem;
    CBitmap bmMem;
    initMemDC(pDC, dcMem, bmMem, rectGripper);
    if (rot90) {
        for (int a = 0; a < rectGripper.Height(); a += gripperColorized.GetHeight()) {
            dcMem.BitBlt(0, a, gripperColorized.GetWidth(), gripperColorized.GetHeight(), &mDC, 0, 0, SRCCOPY);
        }
    } else {
        for (int a = 0; a < rectGripper.Width(); a += gripperColorized.GetWidth()) {
            dcMem.BitBlt(a, 0, gripperColorized.GetWidth(), gripperColorized.GetHeight(), &mDC, 0, 0, SRCCOPY);
        }
    }
    flushMemDC(pDC, dcMem, rectGripper);
}

inline void FastFrameRect(CDC* pDC, const CRect& rect, COLORREF color) {
    // Top
    pDC->FillSolidRect(rect.left, rect.top, rect.Width(), 1, color);
    // Bottom
    pDC->FillSolidRect(rect.left, rect.bottom - 1, rect.Width(), 1, color);
    // Left
    pDC->FillSolidRect(rect.left, rect.top, 1, rect.Height(), color);
    // Right
    pDC->FillSolidRect(rect.right - 1, rect.top, 1, rect.Height(), color);
}

//windows 11 style: a fluent check box or radio, drawn instead of the windows 10 images, which exist because windows 10
//had no clean way to draw dark ones. it keeps the image's size for this dpi, so the gap to the label is unchanged
static void drawFluentCheckOrRadio(UINT checkState, bool isHover, CRect rect, CDC* pDC, bool isRadio, int size, bool isDisabled) {
    const int side = (std::min)({ size > 0 ? size : INT_MAX, rect.Width(), rect.Height() });
    CRect box(CPoint(rect.left, rect.top + (rect.Height() - side) / 2), CSize(side, side));

    //the top left pixel lies outside both the rounded box and the circle, so it holds the background. repaint the square
    //with it first, or antialiased edges drawn over the previous frame would darken with every repaint
    COLORREF bg = pDC->GetPixel(box.left, box.top);
    if (bg != CLR_INVALID) {
        pDC->FillSolidRect(box, bg);
    }

    const bool on = checkState != BST_UNCHECKED;
    auto gdip = [](COLORREF c) { return Gdiplus::Color(GetRValue(c), GetGValue(c), GetBValue(c)); };
    Gdiplus::Graphics gfx(pDC->m_hDC);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias8x8);
    gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf); //pixel edges on whole coordinates, or the stroke straddles two rows and the bottom one is cut

    const Gdiplus::REAL x = (Gdiplus::REAL)box.left, y = (Gdiplus::REAL)box.top, d = (Gdiplus::REAL)side;
    const Gdiplus::REAL half = 0.5f, inner = d - 1.0f; //1px stroke centred on the pixel grid
    COLORREF fillClr, borderClr, glyphClr;
    if (isDisabled) {
        fillClr = on ? CMPCTheme::CheckboxDisabledCheckedColor : CMPCTheme::WindowBGColor;
        borderClr = on ? CMPCTheme::CheckboxDisabledCheckedColor : CMPCTheme::CheckboxDisabledBorderColor;
        glyphClr = CMPCTheme::CheckboxDisabledGlyphColor;
    } else {
        fillClr = on ? CMPCTheme::CheckboxCheckedColor : isHover ? CMPCTheme::CheckboxBGHoverColor : CMPCTheme::CheckboxBGColor;
        borderClr = on ? CMPCTheme::CheckboxCheckedColor : isHover ? CMPCTheme::CheckboxBorderHoverColor : CMPCTheme::CheckboxBorderColor;
        glyphClr = CMPCTheme::CheckboxGlyphColor;
    }
    Gdiplus::SolidBrush fill(gdip(fillClr));
    Gdiplus::Pen border(gdip(borderClr), 1.0f);
    Gdiplus::Pen glyph(gdip(glyphClr), (std::max)(1.3f, d * 0.11f));
    glyph.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    glyph.SetLineJoin(Gdiplus::LineJoinRound);

    if (isRadio) {
        gfx.FillEllipse(&fill, x + half, y + half, inner, inner);
        gfx.DrawEllipse(&border, x + half, y + half, inner, inner);
        if (on) {
            Gdiplus::SolidBrush dot(gdip(glyphClr));
            const Gdiplus::REAL dd = d * 0.42f;
            gfx.FillEllipse(&dot, x + (d - dd) / 2, y + (d - dd) / 2, dd, dd);
        }
    } else {
        const Gdiplus::REAL e = 2 * (std::max)(2.0f, d * 0.2f); //corner diameter; fluent rounds a 20px box by 4px
        const Gdiplus::REAL l = x + half, t = y + half;
        Gdiplus::GraphicsPath path;
        path.AddArc(l, t, e, e, 180, 90);
        path.AddArc(l + inner - e, t, e, e, 270, 90);
        path.AddArc(l + inner - e, t + inner - e, e, e, 0, 90);
        path.AddArc(l, t + inner - e, e, e, 90, 90);
        path.CloseFigure();
        gfx.FillPath(&fill, &path);
        gfx.DrawPath(&border, &path);
        if (checkState == BST_CHECKED) {
            Gdiplus::PointF pts[] = { { x + d * 0.25f, y + d * 0.52f }, { x + d * 0.43f, y + d * 0.70f }, { x + d * 0.76f, y + d * 0.33f } };
            gfx.DrawLines(&glyph, pts, 3);
        } else if (checkState == BST_INDETERMINATE) {
            gfx.DrawLine(&glyph, x + d * 0.3f, y + d * 0.5f, x + d * 0.7f, y + d * 0.5f);
        }
    }
}

void CMPCThemeUtil::drawCheckBoxInternal(UINT checkState, bool isHover, bool useSystemSize, CRect rectCheck, CDC* pDC, bool isRadio, HBITMAP image, int size, bool isDisabled) {
    if (CMPCTheme::isWindows11Style) {
        drawFluentCheckOrRadio(checkState, isHover, rectCheck, pDC, isRadio, size, isDisabled);
        return;
    }
    COLORREF borderClr, bgClr, glyphClr;
    COLORREF oldBkClr = pDC->GetBkColor(), oldTextClr = pDC->GetTextColor();
    isHover = isHover && !isDisabled; //a disabled control never renders its hover state, nor picks the hover frame below
    if (isDisabled) {
        borderClr = CMPCTheme::CheckboxDisabledBorderColor;
        bgClr = CMPCTheme::CheckboxBGColor;
        glyphClr = CMPCTheme::CheckboxDisabledGlyphColor;
    } else if (isHover) {
        borderClr = CMPCTheme::CheckboxBorderHoverColor;
        bgClr = CMPCTheme::CheckboxBGHoverColor;
        glyphClr = CMPCTheme::CheckColor;
    } else {
        borderClr = CMPCTheme::CheckboxBorderColor;
        bgClr = CMPCTheme::CheckboxBGColor;
        glyphClr = CMPCTheme::CheckColor;
    }
    if (useSystemSize) {
        int index;
        if (isRadio) {
            index = RadioRegular;
            if (checkState) {
                index += 1;
            }
            if (isHover) {
                index += 2;
            }
        } else {
            index = CheckBoxRegular;
            if (isHover) {
                index += 1;
            }
        }
        CRect drawRect(0, 0, size, size);
        drawRect.OffsetRect(rectCheck.left, rectCheck.top + (rectCheck.Height() - size) / 2);
        if (!isRadio && checkState != BST_CHECKED) {
            FastFrameRect(pDC, drawRect, borderClr);
            drawRect.DeflateRect(1, 1);
            pDC->FillSolidRect(drawRect, bgClr);
            if (checkState == BST_INDETERMINATE) {
                drawRect.DeflateRect(2, 2);
                pDC->FillSolidRect(drawRect, glyphClr);
            }
        } else {
            CDC mDC;
            mDC.CreateCompatibleDC(pDC);
            mDC.SelectObject(image);

            int left = index * size;
            pDC->BitBlt(drawRect.left, drawRect.top, drawRect.Width(), drawRect.Height(), &mDC, left, 0, SRCCOPY);
        }
    } else {
        FastFrameRect(pDC, rectCheck, borderClr);
        rectCheck.DeflateRect(1, 1);
        pDC->FillSolidRect(rectCheck, bgClr);
        if (BST_CHECKED == checkState) {
            CBitmap checkBMP;
            CDC dcCheckBMP;
            dcCheckBMP.CreateCompatibleDC(pDC);

            int left, top, width, height;
            width = CMPCTheme::CheckWidth;
            height = CMPCTheme::CheckHeight;
            left = rectCheck.left + (rectCheck.Width() - width) / 2;
            top = rectCheck.top + (rectCheck.Height() - height) / 2;
            checkBMP.CreateBitmap(width, height, 1, 1, CMPCTheme::CheckBits);
            dcCheckBMP.SelectObject(&checkBMP);

            pDC->SetBkColor(glyphClr);
            pDC->SetTextColor(bgClr);
            pDC->BitBlt(left, top, width, height, &dcCheckBMP, 0, 0, SRCCOPY);
        } else if (BST_INDETERMINATE == checkState) {
            rectCheck.DeflateRect(2, 2);
            pDC->FillSolidRect(rectCheck, glyphClr);
        }
    }
    pDC->SetBkColor(oldBkClr);
    pDC->SetTextColor(oldTextClr);
}

//the windows 10 check box and radio strips hold only a regular and a hover frame, so a disabled one is greyed at
//runtime, with the same treatment a disabled toolbar icon gets
static bool grayCheckBoxStrip(CPngImage& source, CImage& dest) {
    BITMAP bm;
    if (!source.GetBitmap(&bm)) {
        return false;
    }

    CImage strip; //ImageGrayer only handles 32bpp, and the strips load at whatever depth the png has
    if (!strip.Create(bm.bmWidth, bm.bmHeight, 32, CImage::createAlphaChannel)) {
        return false;
    }

    CDC srcDC;
    srcDC.CreateCompatibleDC(nullptr);
    CBitmap* oldBM = srcDC.SelectObject(&source);
    CDC::FromHandle(strip.GetDC())->BitBlt(0, 0, bm.bmWidth, bm.bmHeight, &srcDC, 0, 0, SRCCOPY);
    strip.ReleaseDC();
    srcDC.SelectObject(oldBM);

    BYTE* bits = static_cast<BYTE*>(strip.GetBits());
    for (int y = 0; y < strip.GetHeight(); y++, bits += strip.GetPitch()) {
        RGBQUAD* p = reinterpret_cast<RGBQUAD*>(bits);
        for (int x = 0; x < strip.GetWidth(); x++) {
            p[x].rgbReserved = 255; //the blit leaves the alpha byte at zero, which Gray() would multiply the result away with
        }
    }

    return ImageGrayer::Gray(strip, dest, 0.5f); //the brightness UpdateColor() uses for a disabled image
}

void CMPCThemeUtil::drawCheckBox(CWnd* window, UINT checkState, bool isHover, bool useSystemSize, CRect rectCheck, CDC* pDC, bool isRadio /*= false*/, UINT resourceID /*= 0*/, bool isDisabled /*= false*/) {
    struct ImageCache {
        CPngImage image;
        CImage disabledImage; //built on first use; both the png and the greying are fixed, so no theme change can stale it
        int size;
    };
    static std::map<UINT, ImageCache> cache;

    if (!resourceID) {
        resourceID = getResourceByDPI(window, pDC, isRadio ? CMPCTheme::ThemeRadios : CMPCTheme::ThemeCheckBoxes);
    }

    if (!cache.count(resourceID)) {
        ImageCache& newCache = cache[resourceID];
        newCache.image.Load(resourceID, AfxGetInstanceHandle());
        BITMAP bm;
        newCache.image.GetBitmap(&bm);
        newCache.size = bm.bmHeight;
    }

    ImageCache& entry = cache[resourceID];
    if (isDisabled && entry.disabledImage.IsNull()) {
        grayCheckBoxStrip(entry.image, entry.disabledImage); //on failure we fall back to the regular strip below
    }
    HBITMAP strip = (isDisabled && !entry.disabledImage.IsNull()) ? (HBITMAP)entry.disabledImage : (HBITMAP)entry.image;

    drawCheckBoxInternal(checkState, isHover, useSystemSize, rectCheck, pDC, isRadio, strip, entry.size, isDisabled);
}

//themed controls in dark mode on an os with the dark explorer theme: such windows get DarkMode_Explorer and the dark frame
bool CMPCThemeUtil::canUseWin10DarkTheme()
{
    if (AppNeedsThemedControls() && CMPCTheme::EffectiveThemeMode() == CMPCTheme::ModernThemeMode::DARK) {
        //        return false; //FIXME.  return false to test behavior for OS < Win10 1809
        RTL_OSVERSIONINFOW osvi = GetRealOSVersion();
        bool ret = (osvi.dwMajorVersion >= 10 && osvi.dwBuildNumber >= 17763); //dark theme first available in win 10 1809
        return ret;
    }
    return false;
}

//the explorer visual style for the controls the theme dresses but does not fully draw (tree, list box, combo list, edit):
//the dark one where canUseWin10DarkTheme, the light one where the light palette draws the controls (Windows 11 style),
//and none where the controls are drawn without a visual style
bool CMPCThemeUtil::canUseExplorerTheme()
{
    return canUseWin10DarkTheme() || (AppNeedsThemedControls() && CMPCTheme::EffectiveThemeMode() == CMPCTheme::ModernThemeMode::LIGHT);
}

LPCWSTR CMPCThemeUtil::explorerThemeName()
{
    return canUseWin10DarkTheme() ? L"DarkMode_Explorer" : canUseExplorerTheme() ? L"Explorer" : L"";
}

//the explorer style where the theme dresses the control, otherwise the default style back
//(nullptr restores the default, where L"" would turn visual styles off)
void CMPCThemeUtil::applyExplorerTheme(HWND hWnd)
{
    SetWindowTheme(hWnd, AppNeedsThemedControls() ? explorerThemeName() : nullptr, nullptr);
}

bool CMPCThemeUtil::IsBasicMode()
{
    // Returns true if DWM composition is disabled (Windows 7 basic mode, not classic)
    BOOL bCompositionEnabled = FALSE;
    DwmIsCompositionEnabled(&bCompositionEnabled);
    if (!bCompositionEnabled) {
        static BOOL tuIsThemeActive = IsThemeActive();
        return tuIsThemeActive;
    }
    return false;
}

UINT CMPCThemeUtil::defaultLogo()
{
    return IDF_LOGO4;
}

struct AFX_CTLCOLOR {
    HWND hWnd;
    HDC hDC;
    UINT nCtlType;
};

HBRUSH CMPCThemeUtil::getParentDialogBGClr(CWnd* wnd, CDC* pDC) {
    WPARAM w = (WPARAM)pDC;
    AFX_CTLCOLOR ctl;
    ctl.hWnd = wnd->GetSafeHwnd();
    ctl.nCtlType = CTLCOLOR_DLG;
    ctl.hDC = pDC->GetSafeHdc();
    CWnd* parent = wnd->GetParent();
    if (nullptr == parent) {
        parent = wnd;
    }
    HBRUSH bg = (HBRUSH)parent->SendMessage(WM_CTLCOLORDLG, w, (LPARAM)&ctl);
    return bg;
}

void CMPCThemeUtil::drawParentDialogBGClr(CWnd* wnd, CDC* pDC, CRect r, bool fill)
{
    CBrush brush;
    HBRUSH bg = getParentDialogBGClr(wnd, pDC);
    brush.Attach(bg);
    if (fill) {
        pDC->FillRect(r, &brush);
    } else {
        pDC->FrameRect(r, &brush);
    }
    brush.Detach();
}

void CMPCThemeUtil::fulfillThemeReqs(CProgressCtrl* ctl)
{
    if (AppNeedsThemedControls()) {
        SetWindowTheme(ctl->GetSafeHwnd(), _T(""), _T(""));
        ctl->SetBarColor(CMPCTheme::ProgressBarColor);
        ctl->SetBkColor(CMPCTheme::ProgressBarBGColor);
    }
    ctl->UpdateWindow();
}

void CMPCThemeUtil::enableWindows10DarkFrame(CWnd* window)
{
    if (canUseWin10DarkTheme()) {
        HMODULE hUser = GetModuleHandleA("user32.dll");
        if (hUser) {
            pfnSetWindowCompositionAttribute setWindowCompositionAttribute = (pfnSetWindowCompositionAttribute)GetProcAddress(hUser, "SetWindowCompositionAttribute");
            if (setWindowCompositionAttribute) {
                ACCENT_POLICY accent = { ACCENT_ENABLE_BLURBEHIND, 0, 0, 0 };
                WINDOWCOMPOSITIONATTRIBDATA data;
                data.Attrib = WCA_USEDARKMODECOLORS;
                data.pvData = &accent;
                data.cbData = sizeof(accent);
                setWindowCompositionAttribute(window->GetSafeHwnd(), &data);
            }
        }
    }
}

//unlike enableWindows10DarkFrame, this also turns the dark frame off, for windows that outlive a theme change
void CMPCThemeUtil::refreshWindows10DarkFrame(HWND hWnd)
{
    RTL_OSVERSIONINFOW osvi = GetRealOSVersion();
    if (osvi.dwMajorVersion < 10 || osvi.dwBuildNumber < 17763) {
        return;
    }
    HMODULE hUser = GetModuleHandleA("user32.dll");
    if (hUser) {
        pfnSetWindowCompositionAttribute setWindowCompositionAttribute = (pfnSetWindowCompositionAttribute)GetProcAddress(hUser, "SetWindowCompositionAttribute");
        if (setWindowCompositionAttribute) {
            BOOL dark = canUseWin10DarkTheme();
            WINDOWCOMPOSITIONATTRIBDATA data;
            data.Attrib = WCA_USEDARKMODECOLORS;
            data.pvData = &dark;
            data.cbData = sizeof(dark);
            setWindowCompositionAttribute(hWnd, &data);
            //the attribute alone leaves a caption that was already dark as it is; dwm needs telling too
            const DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_19 = 19, DWMWA_USE_IMMERSIVE_DARK_MODE_20 = 20; //the value moved in windows 10 20h1
            if (FAILED(DwmSetWindowAttribute(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE_20, &dark, sizeof(dark)))) {
                DwmSetWindowAttribute(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE_19, &dark, sizeof(dark));
            }
            ::SetWindowPos(hWnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            //the caption is only repainted in the new colours on an activation change, so fake one;
            //straight to DefWindowProc, as mfc keeps its own track of activation
            BOOL active = ::GetForegroundWindow() == hWnd;
            ::DefWindowProc(hWnd, WM_NCACTIVATE, !active, 0);
            ::DefWindowProc(hWnd, WM_NCACTIVATE, active, 0);
        }
    }
}

//brushes created from the palette on first use; drop them so the next use picks up the new colours
void CMPCThemeUtil::resetThemeCaches()
{
    contentBrush.DeleteObject();
    windowBrush.DeleteObject();
    controlAreaBrush.DeleteObject();
    W10DarkThemeFileDialogInjectedBGBrush.DeleteObject();
    if (AppIsThemeLoaded()) {
        initHelperObjects();
    }
    CMPCThemeMenu::resetBrushes();
    CMPCThemePropPageFrame::resetBrush();
}

static BOOL CALLBACK collectWindowProc(HWND hWnd, LPARAM lParam)
{
    reinterpret_cast<std::vector<HWND>*>(lParam)->push_back(hWnd);
    return TRUE;
}

//tells every window of the ui thread that the theme changed, so the ones that set themselves up once at
//creation (visual styles, colours handed to common controls, subclassed children) can do it again.
//children hear it before their parents, so a parent can still override what a child picked for itself
void CMPCThemeUtil::broadcastThemeChange()
{
    std::vector<HWND> topLevel;
    ::EnumThreadWindows(GetCurrentThreadId(), collectWindowProc, (LPARAM)&topLevel);
    for (HWND hWnd : topLevel) {
        if (!::IsWindow(hWnd)) {
            continue;
        }
        std::vector<HWND> windows = { hWnd };
        ::EnumChildWindows(hWnd, collectWindowProc, (LPARAM)&windows); //parents come before their children
        for (auto it = windows.rbegin(); it != windows.rend(); ++it) {
            if (::IsWindow(*it)) {
                ::SendMessage(*it, WM_MPCTHEMECHANGED, 0, 0);
            }
        }
        if (WS_CAPTION == (::GetWindowLong(hWnd, GWL_STYLE) & WS_CAPTION)) {
            refreshWindows10DarkFrame(hWnd);
        }
        ::RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
}

void CMPCThemeUtil::applyNativeMenuMode()
{
    static bool applied = false;
    bool nativeMenus = static_cast<CMPlayerCApp*>(AfxGetApp())->m_bNativeMenus;
    if (!nativeMenus && !applied) {
        return;
    }
    //undocumented uxtheme exports. native menus are only offered on windows 11, where these ordinals are stable
    enum PreferredAppMode { Default, AllowDark, ForceDark, ForceLight };
    typedef PreferredAppMode(WINAPI* pfnSetPreferredAppMode)(PreferredAppMode);
    typedef void (WINAPI* pfnFlushMenuThemes)();
    HMODULE hUxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (hUxtheme) {
        pfnSetPreferredAppMode setPreferredAppMode = (pfnSetPreferredAppMode)GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135));
        pfnFlushMenuThemes flushMenuThemes = (pfnFlushMenuThemes)GetProcAddress(hUxtheme, MAKEINTRESOURCEA(136));
        if (setPreferredAppMode && flushMenuThemes) {
            if (nativeMenus) {
                //force rather than allow, so menus follow the player theme even when it differs from the os
                setPreferredAppMode(CMPCTheme::EffectiveThemeMode() == CMPCTheme::ModernThemeMode::DARK ? ForceDark : ForceLight);
            } else { //turned off since, so hand the menus back to the os
                setPreferredAppMode(Default);
            }
            flushMenuThemes();
            applied = nativeMenus;
        }
    }
}

int CALLBACK PropSheetCallBackRTL(HWND hWnd, UINT message, LPARAM lParam) {
    switch (message) {
    case PSCB_PRECREATE:
    {
        //arabic or hebrew
        if (Translations::IsLangRTL(AfxGetAppSettings().language)) {
            LPDLGTEMPLATE lpTemplate = (LPDLGTEMPLATE)lParam;
            lpTemplate->dwExtendedStyle |= WS_EX_LAYOUTRTL;
        }
    }
    break;
    }
    return 0;
}

void CMPCThemeUtil::PreDoModalRTL(LPPROPSHEETHEADERW m_psh) {
    //see RTLWindowsLayoutCbtFilterHook and Translations::SetLanguage.
    //We handle here to avoid Windows 11 bug with SetWindowLongPtr
    m_psh->dwFlags |= PSH_USECALLBACK;
    m_psh->pfnCallback = PropSheetCallBackRTL;
}

bool CMPCThemeUtil::IsRTL(CWnd* window) {
    if (window->GetExStyle() & WS_EX_LAYOUTRTL) return true;
    CWnd* parent = window;
    while (parent = parent->GetParent()) {
        DWORD styleEx = parent->GetExStyle();

        if (styleEx & WS_EX_NOINHERITLAYOUT) { //child does not inherit layout, so we can drop out
            break;
        }

        if (styleEx & WS_EX_LAYOUTRTL) {
            return true;
        }
    }

    return false;
}

//Regions are relative to upper left of WINDOW rect (not client)
//Note: RTL calculation of offset is from the right
CPoint CMPCThemeUtil::GetClientRectOffset(CWnd* window) {
    CRect twr, tcr;
    window->GetWindowRect(twr);
    window->GetClientRect(tcr);
    ::MapWindowPoints(window->GetSafeHwnd(), HWND_DESKTOP, (LPPOINT)&tcr, 2);
    CPoint offset = tcr.TopLeft() - twr.TopLeft();
    if (IsRTL(window)) {
        offset.x = twr.right - tcr.right; //if the window is RTL, the client offset in absolute screen coordinates must be measured from the right of the rects
    }
    return offset;
}

namespace {
    struct DynamicWidgetRow {
        CWnd* leftW;
        CWnd* rightW;
        CMPCThemeUtil::WidgetPairType lType;
        CMPCThemeUtil::WidgetPairType rType;
        CRect l, r;
        LONG leftWantsRight, rightWantsLeft;
    };

    bool MeasureDynamicWidgetRow(CWnd* window, int leftWidget, int rightWidget, DpiHelper& dpiWindow, DynamicWidgetRow& row) {
        CWnd* leftW = window->GetDlgItem(leftWidget);
        CWnd* rightW = window->GetDlgItem(rightWidget);
        if (!leftW || !rightW || !IsWindow(leftW->m_hWnd) || !IsWindow(rightW->m_hWnd)) {
            return false;
        }
        row.leftW = leftW;
        row.rightW = rightW;

        // Always auto-detect left widget type
        LRESULT lRes = leftW->SendMessage(WM_GETDLGCODE, 0, 0);
        DWORD buttonType = (leftW->GetStyle() & BS_TYPEMASK);

        if (DLGC_BUTTON == (lRes & DLGC_BUTTON) && (buttonType == BS_CHECKBOX || buttonType == BS_AUTOCHECKBOX)) {
            row.lType = CMPCThemeUtil::WidgetPairCheckBox;
        } else { //we only support checkbox or text on the left, just assume it's text now
            row.lType = CMPCThemeUtil::WidgetPairText;
        }

        // Always auto-detect right widget type
        TCHAR windowClass[MAX_PATH];
        ::GetClassName(rightW->GetSafeHwnd(), windowClass, _countof(windowClass));

        if (0 == _tcsicmp(windowClass, WC_COMBOBOX)) {
            row.rType = CMPCThemeUtil::WidgetPairCombo;
        } else { //we only support combo or edit on the right, just assume it's edit now
            row.rType = CMPCThemeUtil::WidgetPairEdit;
        }

        leftW->GetWindowRect(row.l);
        leftW->GetOwner()->ScreenToClient(row.l);
        rightW->GetWindowRect(row.r);
        rightW->GetOwner()->ScreenToClient(row.r);
        row.leftWantsRight = row.l.right;
        row.rightWantsLeft = row.r.left;
        {
            CDC* lpDC = leftW->GetDC();
            CFont* pFont = leftW->GetFont();
            int left = row.l.left;
            if (row.lType == CMPCThemeUtil::WidgetPairCheckBox) {
                left += dpiWindow.GetSystemMetricsDPI(SM_CXMENUCHECK) + 2;
            }

            CFont* pOldFont = lpDC->SelectObject(pFont);
            TEXTMETRIC tm;
            lpDC->GetTextMetricsW(&tm);

            CString str;
            leftW->GetWindowTextW(str);
            CSize szText = lpDC->GetTextExtent(str);
            lpDC->SelectObject(pOldFont);

            row.leftWantsRight = left + szText.cx + tm.tmAveCharWidth;
            leftW->ReleaseDC(lpDC);
        }

        if (row.rType == CMPCThemeUtil::WidgetPairCombo) {
            //int wantWidth = (int)::SendMessage(rightW->m_hWnd, CB_GETDROPPEDWIDTH, 0, 0);
            CComboBox* cb = DYNAMIC_DOWNCAST(CComboBox, rightW);
            if (cb) {
                int wantWidth = CorrectComboListWidth(*cb);
                if (wantWidth != CB_ERR) {
                    //the list width already reserves a scrollbar when the list scrolls, which is as wide as the closed
                    //combo's drop-down button; reserve the button only when the list width did not
                    bool listScrolls = cb->GetCount() > cb->GetMinVisible() || (cb->GetStyle() & CBS_DISABLENOSCROLL);
                    row.rightWantsLeft = row.r.right - wantWidth - (listScrolls ? 0 : dpiWindow.GetSystemMetricsDPI(SM_CXVSCROLL));
                }
            }
        }
        return true;
    }
}

void CMPCThemeUtil::AdjustDynamicWidgetPair(CWnd* window, int leftWidget, int rightWidget, bool allowShrinkRight) {
    AdjustDynamicWidgetGroup(window, { { leftWidget, rightWidget } }, allowShrinkRight);
}

//rows sharing a column are sized together, so the widest label or widest combo list moves the whole column
//and one row cannot cross the resize threshold alone (#4076)
void CMPCThemeUtil::AdjustDynamicWidgetGroup(CWnd* window, std::initializer_list<std::pair<int, int>> pairs, bool allowShrinkRight) {
    if (window && IsWindow(window->m_hWnd)) {
        DpiHelper dpiWindow;
        dpiWindow.Override(window->GetSafeHwnd());
        LONG dynamicSpace = dpiWindow.ScaleX(5);

        std::vector<DynamicWidgetRow> rows;
        for (const auto& pair : pairs) {
            DynamicWidgetRow row;
            if (MeasureDynamicWidgetRow(window, pair.first, pair.second, dpiWindow, row)) {
                rows.push_back(row);
            }
        }
        if (rows.empty()) {
            return;
        }

        LONG leftWantsRight = rows[0].leftWantsRight, rightWantsLeft = rows[0].rightWantsLeft;
        for (const auto& row : rows) {
            leftWantsRight = std::max(leftWantsRight, row.leftWantsRight);
            rightWantsLeft = std::min(rightWantsLeft, row.rightWantsLeft);
        }

        for (auto& row : rows) {
            CRect& l = row.l;
            CRect& r = row.r;
            CRect cl = l, cr = r;
            if (row.lType == WidgetPairText && DT_RIGHT == (row.leftW->GetStyle() & DT_RIGHT)) //right aligned text not supported, as the right edge is fixed
            {
                //do nothing
            } else if (allowShrinkRight) {
                //the left widget always gets the width its text needs, and the right widget yields from its left edge
                //a combo box still lists full width text when the dropdown is opened, so a narrower closed state
                //is an acceptable trade for a label which is not overdrawn
                //never shrink the right widget below a usable minimum: the drop-down arrow plus a readable
                //sample of its text, and never past half the width the template gave it
                LONG minWidth = std::max(dpiWindow.GetSystemMetricsDPI(SM_CXVSCROLL) + dpiWindow.ScaleX(40), cr.Width() / 2);
                minWidth = std::min(minWidth, (LONG)cr.Width()); //a widget that is already narrower than the floor just keeps its size
                LONG want = std::min(leftWantsRight, r.right - minWidth - dynamicSpace);
                if (want > l.left) { //a pathological translation clips the label rather than collapsing the right widget
                    l.right = want;
                    r.left = std::max(l.right + dynamicSpace, r.left); //only ever shrinks the right widget, never widens it
                }
            } else if (leftWantsRight > rightWantsLeft - dynamicSpace //overlaps; we will assume defaults are best
                || (leftWantsRight < l.right && rightWantsLeft > r.left) ) // there is no need to resize
            {
                //do nothing
            } else {
                l.right = leftWantsRight;
                //if necessary space would shrink the right widget, instead get as close to original size as possible
                //this minimizes noticeable layout changes
                r.left = std::min(rightWantsLeft, std::max(l.right + dynamicSpace, r.left));
            }
            if ((row.lType == WidgetPairText || row.lType == WidgetPairCheckBox) && (row.rType == WidgetPairCombo || row.rType == WidgetPairEdit)) {
                l.top = r.top;
                l.bottom += r.Height() - l.Height();
                if (row.lType == WidgetPairText) {
                    row.leftW->ModifyStyle(0, SS_CENTERIMAGE);
                }
            }

            if (l != cl) {
                row.leftW->MoveWindow(l);
            }
            if (r != cr) {
                row.rightW->MoveWindow(r);
            }
        }
    }
}

void CMPCThemeUtil::UpdateAnalogCaptureDeviceSlider(CScrollBar* pScrollBar) {
    if (pScrollBar && ::IsWindow(pScrollBar->m_hWnd)) {
        if (CSliderCtrl* slider = DYNAMIC_DOWNCAST(CSliderCtrl, pScrollBar)) {
            slider->SendMessage(WM_KEYUP, VK_LEFT, 1); //does not move the slider, only forces current position to be registered
        }
    }
}

bool CMPCThemeUtil::IsWindowVisibleAndRendered(CWnd* window) {
    if (!window || !IsWindow(window->m_hWnd) || !window->IsWindowVisible()) {
        return false;
    } else {
        CRect r;
        CWindowDC dc(window); // released on scope exit, a raw GetWindowDC here was never released
        GetClipBox(dc, &r);
        if (r.IsRectEmpty()) {
            return false;
        }
    }
    return true;
}

