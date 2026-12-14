// SyncRenderer contributors modified this file on 2026-12-14. Licensed under GNU GPL v3 or later.
/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2015, 2017 see Authors.txt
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

#include <d3d9.h>
#include <dxva.h>
#include <dxva2api.h>
#include <strsafe.h>
#include <cstring>
#include <cmath>
#include <dxgi1_5.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <vector>
#include <algorithm>
#include <memory>
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <chrono>
#include <climits>
#include <cstdint>
#include <mfobjects.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#include <mfidl.h>
#include <evr.h>
#include "../../../thirdparty/LAVFilters/src/include/IMediaSideData.h"
#include "moreuuids.h"

#include "IPinHook.h"
#include "AllocatorCommon.h"

#include "../../../mpc-hc/FGFilterLAV.h"
#include "Variables.h"

REFERENCE_TIME g_tSegmentStart = 0;
REFERENCE_TIME g_tSampleStart = 0;
extern double g_dRate;

IPinCVtbl* g_pPinCVtbl_NewSegment = nullptr;
IPinCVtbl* g_pPinCVtbl_ReceiveConnection = nullptr;
IMemInputPinCVtbl* g_pMemInputPinCVtbl = nullptr;
IPinC* g_pPinC_NewSegment = nullptr;

struct D3DFORMAT_TYPE {
    int Format;
    LPCTSTR Description;
};

const D3DFORMAT_TYPE D3DFormatType[] = {
    { D3DFMT_UNKNOWN, _T("D3DFMT_UNKNOWN      ") },
    { D3DFMT_R8G8B8, _T("D3DFMT_R8G8B8       ") },
    { D3DFMT_A8R8G8B8, _T("D3DFMT_A8R8G8B8     ") },
    { D3DFMT_X8R8G8B8, _T("D3DFMT_X8R8G8B8     ") },
    { D3DFMT_R5G6B5, _T("D3DFMT_R5G6B5       ") },
    { D3DFMT_X1R5G5B5, _T("D3DFMT_X1R5G5B5     ") },
    { D3DFMT_A1R5G5B5, _T("D3DFMT_A1R5G5B5     ") },
    { D3DFMT_A4R4G4B4, _T("D3DFMT_A4R4G4B4     ") },
    { D3DFMT_R3G3B2, _T("D3DFMT_R3G3B2       ") },
    { D3DFMT_A8, _T("D3DFMT_A8           ") },
    { D3DFMT_A8R3G3B2, _T("D3DFMT_A8R3G3B2     ") },
    { D3DFMT_X4R4G4B4, _T("D3DFMT_X4R4G4B4     ") },
    { D3DFMT_A2B10G10R10, _T("D3DFMT_A2B10G10R10  ") },
    { D3DFMT_A8B8G8R8, _T("D3DFMT_A8B8G8R8     ") },
    { D3DFMT_X8B8G8R8, _T("D3DFMT_X8B8G8R8     ") },
    { D3DFMT_G16R16, _T("D3DFMT_G16R16       ") },
    { D3DFMT_A2R10G10B10, _T("D3DFMT_A2R10G10B10  ") },
    { D3DFMT_A16B16G16R16, _T("D3DFMT_A16B16G16R16 ") },
    { D3DFMT_A8P8, _T("D3DFMT_A8P8         ") },
    { D3DFMT_P8, _T("D3DFMT_P8           ") },
    { D3DFMT_L8, _T("D3DFMT_L8           ") },
    { D3DFMT_A8L8, _T("D3DFMT_A8L8         ") },
    { D3DFMT_A4L4, _T("D3DFMT_A4L4         ") },
    { D3DFMT_X8L8V8U8, _T("D3DFMT_X8L8V8U8     ") },
    { D3DFMT_Q8W8V8U8, _T("D3DFMT_Q8W8V8U8     ") },
    { D3DFMT_V16U16, _T("D3DFMT_V16U16       ") },
    { D3DFMT_A2W10V10U10, _T("D3DFMT_A2W10V10U10  ") },
    { D3DFMT_UYVY, _T("D3DFMT_UYVY         ") },
    { D3DFMT_R8G8_B8G8, _T("D3DFMT_R8G8_B8G8    ") },
    { D3DFMT_YUY2, _T("D3DFMT_YUY2         ") },
    { D3DFMT_G8R8_G8B8, _T("D3DFMT_G8R8_G8B8    ") },
    { D3DFMT_DXT1, _T("D3DFMT_DXT1         ") },
    { D3DFMT_DXT2, _T("D3DFMT_DXT2         ") },
    { D3DFMT_DXT3, _T("D3DFMT_DXT3         ") },
    { D3DFMT_DXT4, _T("D3DFMT_DXT4         ") },
    { D3DFMT_DXT5, _T("D3DFMT_DXT5         ") },
    { D3DFMT_D16_LOCKABLE, _T("D3DFMT_D16_LOCKABLE ") },
    { D3DFMT_D32, _T("D3DFMT_D32          ") },
    { D3DFMT_D15S1, _T("D3DFMT_D15S1        ") },
    { D3DFMT_D24S8, _T("D3DFMT_D24S8        ") },
    { D3DFMT_D24X8, _T("D3DFMT_D24X8        ") },
    { D3DFMT_D24X4S4, _T("D3DFMT_D24X4S4      ") },
    { D3DFMT_D16, _T("D3DFMT_D16          ") },
    { D3DFMT_D32F_LOCKABLE, _T("D3DFMT_D32F_LOCKABLE") },
    { D3DFMT_D24FS8, _T("D3DFMT_D24FS8       ") },
    { D3DFMT_L16, _T("D3DFMT_L16          ") },
    { D3DFMT_VERTEXDATA, _T("D3DFMT_VERTEXDATA   ") },
    { D3DFMT_INDEX16, _T("D3DFMT_INDEX16      ") },
    { D3DFMT_INDEX32, _T("D3DFMT_INDEX32      ") },
    { D3DFMT_Q16W16V16U16, _T("D3DFMT_Q16W16V16U16 ") },

    { MAKEFOURCC('N', 'V', '1', '2'), _T("D3DFMT_NV12") },
    { MAKEFOURCC('N', 'V', '2', '4'), _T("D3DFMT_NV24") },
};

LPCTSTR FindD3DFormat(const D3DFORMAT Format)
{
    for (int i = 0; i < _countof(D3DFormatType); i++) {
        if (Format == D3DFormatType[i].Format) {
            return D3DFormatType[i].Description;
        }
    }

    return D3DFormatType[0].Description;
}

// === DirectShow hooks
static volatile LONG g_hdr6gSegment=0;
static volatile LONG g_hdr6hFlushing=0, g_hdr6hPQ=0, g_hdr6hSDR=0;
bool SyncHdr6HGeneral(){static const bool on=[](){wchar_t f[2]{};return GetEnvironmentVariableW(L"SYNC_HDR6H_GENERAL",f,_countof(f))==1&&f[0]==L'1';}();return on;}
bool SyncHdr6HShouldPresentPQ(){return !SyncHdr6HGeneral()||InterlockedCompareExchange(&g_hdr6hPQ,0,0)!=0;}
bool SyncHdr6HShouldPresentSDR(){return SyncHdr6HGeneral()&&InterlockedCompareExchange(&g_hdr6hSDR,0,0)!=0;}
static HRESULT(STDMETHODCALLTYPE* BeginFlushOrg)(IPinC*)=nullptr;
static HRESULT(STDMETHODCALLTYPE* EndFlushOrg)(IPinC*)=nullptr;
static HRESULT STDMETHODCALLTYPE BeginFlushMine(IPinC* This){
    if(This==g_pPinC_NewSegment&&SyncHdr6HGeneral()){
        InterlockedExchange(&g_hdr6hFlushing,1);
        InterlockedIncrement(&g_hdr6gSegment);
    }
    return BeginFlushOrg(This);
}
static HRESULT STDMETHODCALLTYPE EndFlushMine(IPinC* This){
    const HRESULT hr=EndFlushOrg(This);
    if(This==g_pPinC_NewSegment&&SUCCEEDED(hr))InterlockedExchange(&g_hdr6hFlushing,0);
    return hr;
}
static HRESULT(STDMETHODCALLTYPE* NewSegmentOrg)(IPinC* This, /* [in] */ REFERENCE_TIME tStart, /* [in] */ REFERENCE_TIME tStop, /* [in] */ double dRate) = nullptr;

static HRESULT STDMETHODCALLTYPE NewSegmentMine(IPinC* This, /* [in] */ REFERENCE_TIME tStart, /* [in] */ REFERENCE_TIME tStop, /* [in] */ double dRate)
{
    if (g_pPinC_NewSegment == This) {
        InterlockedIncrement(&g_hdr6gSegment);
        InterlockedExchange(&g_hdr6hFlushing,0);
        g_tSegmentStart = tStart;
        g_dRate = dRate;
    }

    return NewSegmentOrg(This, tStart, tStop, dRate);
}

static HRESULT(STDMETHODCALLTYPE* ReceiveConnectionOrg)(IPinC* This, /* [in] */ IPinC* pConnector, /* [in] */ const AM_MEDIA_TYPE* pmt) = nullptr;

static HRESULT STDMETHODCALLTYPE ReceiveConnectionMine(IPinC* This, /* [in] */ IPinC* pConnector, /* [in] */ const AM_MEDIA_TYPE* pmt)
{
    // Force-reject P010 and P016 pixel formats due to Microsoft bug ...
    if (pmt && (pmt->subtype == MEDIASUBTYPE_P010 || pmt->subtype == MEDIASUBTYPE_P016)) {
        // ... but allow LAV Video Decoder to do that itself in order to support 10bit DXVA.
        if (GetCLSID((IPin*)pConnector) != GUID_LAVVideo) {
            return VFW_E_TYPE_NOT_ACCEPTED;
        }
    }

    return ReceiveConnectionOrg(This, pConnector, pmt);
}


static HRESULT(STDMETHODCALLTYPE* ReceiveOrg)(IMemInputPinC* This, IMediaSample* pSample) = nullptr;

// Stage 4G: bounded, read-only diagnostic for the supplied 3840x2160 P010 clip.
static void SyncHdr4GInputProbe(IMemInputPinC* self, IMediaSample* sample)
{
    wchar_t flag[2] = {};
    if (!sample || !g_pPinC_NewSegment || GetEnvironmentVariableW(L"SYNC_HDR4G_INPUT", flag, _countof(flag)) != 1 || flag[0] != L'1') return;
    static LONG count = 0;
    if (InterlockedCompareExchange(&count, 0, 0) >= 36) return;
    CComPtr<IPin> pin;
    if (FAILED(reinterpret_cast<IMemInputPin*>(self)->QueryInterface(IID_PPV_ARGS(&pin))) || (IPinC*)(IPin*)pin != g_pPinC_NewSegment) return;
    const LONG ordinal = InterlockedIncrement(&count);
    if (ordinal != 1 && ordinal != 8 && ordinal != 16 && ordinal != 24 && ordinal != 36) return;
    wchar_t path[MAX_PATH] = {};
    const DWORD len = GetTempPathW(_countof(path), path);
    if (!len || len >= _countof(path) || FAILED(StringCchCatW(path, _countof(path), L"SyncRenderer_HDR10_stage4g-input.log"))) return;
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    auto log = [&](const char* msg) { DWORD written = 0; WriteFile(file, msg, static_cast<DWORD>(strlen(msg)), &written, nullptr); };
    CMediaType mt;
    const HRESULT typeHr = pin->ConnectionMediaType(&mt);
    REFERENCE_TIME start = 0, stop = 0;
    const HRESULT timeHr = sample->GetTime(&start, &stop);
    const long actual = sample->GetActualDataLength();
    const long capacity = sample->GetSize();
    char line[256] = {};
    StringCchPrintfA(line, _countof(line), "Stage 4G input sample=%ld PTS=%lld timeHr=0x%08lX typeHr=0x%08lX subtype=0x%08lX actual=%ld capacity=%ld\r\n",
        ordinal, start, static_cast<unsigned long>(timeHr), static_cast<unsigned long>(typeHr), mt.subtype.Data1, actual, capacity);
    log(line);
    constexpr unsigned w = 3840, h = 2160;
    constexpr long required = w * h * 3;
    if (FAILED(typeHr) || mt.subtype != MEDIASUBTYPE_P010 || mt.formattype != FORMAT_VideoInfo2 || mt.cbFormat < sizeof(VIDEOINFOHEADER2) || !mt.pbFormat) {
        log("SKIP: not verified P010 VideoInfo2\r\n");
    } else {
        const auto* vi = reinterpret_cast<const VIDEOINFOHEADER2*>(mt.pbFormat);
        BYTE* data = nullptr;
        if (vi->bmiHeader.biWidth != w || vi->bmiHeader.biHeight != h || actual != required || capacity < required) {
            log("SKIP: not verified tightly packed 3840x2160 P010 software buffer\r\n");
        } else if (FAILED(sample->GetPointer(&data)) || !data) {
            log("SKIP: CPU sample pointer unavailable\r\n");
        } else {
            auto word = [&](size_t offset) { WORD value = 0; std::memcpy(&value, data + offset, sizeof(value)); return static_cast<unsigned>(value >> 6); };
            for (unsigned i = 0; i < 16; ++i) {
                const unsigned x = (2 * (i % 4) + 1) * w / 8;
                const unsigned y = (2 * (i / 4) + 1) * h / 8;
                const size_t uv = (static_cast<size_t>(w) * h + (y / 2) * w + (x & ~1u)) * 2;
                StringCchPrintfA(line, _countof(line), "InputP010 patch %02u: Y=%u Cb=%u Cr=%u\r\n", i,
                    word((static_cast<size_t>(y) * w + x) * 2), word(uv), word(uv + 2));
                log(line);
            }
        }
    }
    CloseHandle(file);
}


// Stage 6A: bounded static side-data capture, no pixel or timestamp changes.
namespace {
SRWLOCK hdr6Lock = SRWLOCK_INIT;
DXGI_HDR_METADATA_HDR10 hdr6Data{};
volatile LONG hdr6Ready = 0, hdr6Attempts = 0, hdr6Revision = 0;
bool hdr6Master = false, hdr6Light = false;
constexpr GUID hdr6MasterGuid = {0x53820dbc,0xa7b8,0x49c4,{0xb1,0x7b,0xe5,0x11,0x59,0x1a,0x79,0x0c}};
constexpr GUID hdr6LightGuid = {0xed6ae576,0x7cbe,0x41a6,{0x9d,0xc3,0x07,0xc3,0x5d,0xc1,0x3e,0xf9}};
void Hdr6Log(const char* line) {
    wchar_t path[MAX_PATH] = {};
    DWORD n = GetTempPathW(_countof(path), path);
    if (!n || n >= _countof(path) || FAILED(StringCchCatW(path, _countof(path), L"SyncRenderer_HDR10_stage6a.log"))) return;
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) { DWORD written = 0; WriteFile(f,line,static_cast<DWORD>(strlen(line)),&written,nullptr); CloseHandle(f); }
}
bool Hdr6Valid(double v, double max) { return std::isfinite(v) && v >= 0 && v <= max; }
}
bool SyncHdr6AEnabled() {
    static const bool enabled = [] { wchar_t f[2] = {}; return GetEnvironmentVariableW(L"SYNC_HDR6A_METADATA", f, _countof(f)) == 1 && f[0] == L'1'; }();
    return enabled;
}
void SyncHdr6AReset() {
    AcquireSRWLockExclusive(&hdr6Lock);
    hdr6Data = {}; hdr6Master = hdr6Light = false;
    InterlockedIncrement(&hdr6Revision);
    InterlockedExchange(&hdr6Ready,0); InterlockedExchange(&hdr6Attempts,0);
    ReleaseSRWLockExclusive(&hdr6Lock);
}
LONG SyncHdr6AMetadataRevision(){return InterlockedCompareExchange(&hdr6Revision,0,0);}
bool SyncHdr6AGetMetadata(DXGI_HDR_METADATA_HDR10& out) {
    if (!SyncHdr6AEnabled() || !InterlockedCompareExchange(&hdr6Ready,0,0)) return false;
    AcquireSRWLockShared(&hdr6Lock);
    const bool ready = hdr6Master && (hdr6Light || InterlockedCompareExchange(&hdr6Attempts,0,0) >= 120);
    if (ready) out = hdr6Data;
    ReleaseSRWLockShared(&hdr6Lock);
    return ready;
}
void SyncHdr7BCaptureMetadata(IMediaSample* sample) {
    if (!SyncHdr6AEnabled() || !sample || InterlockedCompareExchange(&hdr6Ready,0,0) || InterlockedCompareExchange(&hdr6Attempts,0,0) >= 120) return;
    const LONG attempt = InterlockedIncrement(&hdr6Attempts);
    CComPtr<IMediaSideData> side;
    const HRESULT sideHr = sample->QueryInterface(IID_PPV_ARGS(&side));
    AcquireSRWLockExclusive(&hdr6Lock);
    const BYTE* data = nullptr; size_t size = 0;
    HRESULT masterHr = E_NOINTERFACE, lightHr = E_NOINTERFACE;
    size_t masterSize = 0, lightSize = 0;
    bool masterPtr = false, lightPtr = false, masterValid = false;
    if (side && !hdr6Master) masterHr = side->GetSideData(hdr6MasterGuid,&data,&size);
    masterSize = size; masterPtr = data != nullptr;
    if (side && !hdr6Master && SUCCEEDED(masterHr) && data && size == sizeof(MediaSideDataHDR)) {
        MediaSideDataHDR m{}; std::memcpy(&m,data,sizeof(m));
        bool valid = Hdr6Valid(m.white_point_x,1) && Hdr6Valid(m.white_point_y,1) && m.white_point_x > 0 && m.white_point_y > 0 && Hdr6Valid(m.max_display_mastering_luminance,10000) && Hdr6Valid(m.min_display_mastering_luminance,10000) && m.max_display_mastering_luminance > 0 && m.max_display_mastering_luminance >= m.min_display_mastering_luminance;
        for (unsigned i=0;i<3;++i) valid = valid && Hdr6Valid(m.display_primaries_x[i],1) && Hdr6Valid(m.display_primaries_y[i],1) && (m.display_primaries_x[i] + m.display_primaries_y[i] > 0);
        masterValid = valid;
        if (valid) {
            auto xy = [](double v) { return static_cast<UINT16>(v*50000.0+0.5); };
            UINT16* prim[] = {hdr6Data.GreenPrimary,hdr6Data.BluePrimary,hdr6Data.RedPrimary};
            for (unsigned i=0;i<3;++i) { prim[i][0]=xy(m.display_primaries_x[i]); prim[i][1]=xy(m.display_primaries_y[i]); }
            hdr6Data.WhitePoint[0]=xy(m.white_point_x); hdr6Data.WhitePoint[1]=xy(m.white_point_y);
            hdr6Data.MaxMasteringLuminance=static_cast<UINT>(m.max_display_mastering_luminance+0.5);
            hdr6Data.MinMasteringLuminance=static_cast<UINT>(m.min_display_mastering_luminance*10000.0+0.5);
            hdr6Master=true;
        }
    }
    data=nullptr; size=0;
    if (side && !hdr6Light) lightHr = side->GetSideData(hdr6LightGuid,&data,&size);
    lightSize = size; lightPtr = data != nullptr;
    if (side && !hdr6Light && SUCCEEDED(lightHr) && data && size == sizeof(MediaSideDataHDRContentLightLevel)) {
        MediaSideDataHDRContentLightLevel m{}; std::memcpy(&m,data,sizeof(m));
        if (m.MaxCLL <= 65535 && m.MaxFALL <= 65535) { hdr6Data.MaxContentLightLevel=static_cast<UINT16>(m.MaxCLL); hdr6Data.MaxFrameAverageLightLevel=static_cast<UINT16>(m.MaxFALL); hdr6Light=true; }
    }
    if (attempt == 1 || attempt == 8 || attempt == 32 || attempt == 120 || (hdr6Master && hdr6Light)) {
        char diagnostic[512] = {};
        StringCchPrintfA(diagnostic, _countof(diagnostic), "Stage 6B sample=%ld IMediaSideData QI=0x%08lX masterHr=0x%08lX masterBytes=%llu expectedMasterBytes=%llu masterPtr=%d masterValid=%d lightHr=0x%08lX lightBytes=%llu expectedLightBytes=%llu lightPtr=%d masterCaptured=%d lightCaptured=%d\r\n", attempt, (unsigned long)sideHr, (unsigned long)masterHr, (unsigned long long)masterSize, (unsigned long long)sizeof(MediaSideDataHDR), (int)masterPtr, (int)masterValid, (unsigned long)lightHr, (unsigned long long)lightSize, (unsigned long long)sizeof(MediaSideDataHDRContentLightLevel), (int)lightPtr, (int)hdr6Master, (int)hdr6Light);
        Hdr6Log(diagnostic);
    }
    if ((hdr6Master && hdr6Light) || attempt == 120) {
        char line[512] = {};
        StringCchPrintfA(line,_countof(line),"Stage 6A capture: samples=%ld master=%d light=%d R=%u,%u G=%u,%u B=%u,%u WP=%u,%u maxNits=%u minNits_x10000=%u MaxCLL=%u MaxFALL=%u\r\n",attempt,(int)hdr6Master,(int)hdr6Light,(unsigned)hdr6Data.RedPrimary[0],(unsigned)hdr6Data.RedPrimary[1],(unsigned)hdr6Data.GreenPrimary[0],(unsigned)hdr6Data.GreenPrimary[1],(unsigned)hdr6Data.BluePrimary[0],(unsigned)hdr6Data.BluePrimary[1],(unsigned)hdr6Data.WhitePoint[0],(unsigned)hdr6Data.WhitePoint[1],hdr6Data.MaxMasteringLuminance,hdr6Data.MinMasteringLuminance,(unsigned)hdr6Data.MaxContentLightLevel,(unsigned)hdr6Data.MaxFrameAverageLightLevel);
        Hdr6Log(line);
        if (hdr6Master) InterlockedExchange(&hdr6Ready,1);
    }
    ReleaseSRWLockExclusive(&hdr6Lock);
}
static void SyncHdr6ACapture(IMemInputPinC* self, IMediaSample* sample) {
    if (!SyncHdr6AEnabled() || !sample || !g_pPinC_NewSegment || InterlockedCompareExchange(&hdr6Ready,0,0) || InterlockedCompareExchange(&hdr6Attempts,0,0) >= 120) return;
    CComPtr<IPin> pin;
    if (FAILED(reinterpret_cast<IMemInputPin*>(self)->QueryInterface(IID_PPV_ARGS(&pin))) || (IPinC*)(IPin*)pin != g_pPinC_NewSegment) return;
    SyncHdr7BCaptureMetadata(sample);
}
void SyncHdr7BSetOutputMode(bool pq, bool sdr) {
    InterlockedExchange(&g_hdr6hPQ,pq?1:0);
    InterlockedExchange(&g_hdr6hSDR,sdr?1:0);
}
// Stage 6E: isolated one-shot live native sample conversion. Never replaces the presented image.
static void SyncHdr6EConvert(IDirect3DSurface9* source, const D3DSURFACE_DESC& d)
{
    using Microsoft::WRL::ComPtr;
    constexpr UINT w=3840,h=2160;
    char line[512]{};
    auto result=[](const char* label,HRESULT hr) {
        char b[256]{}; StringCchPrintfA(b,_countof(b),"Stage 6E %s: 0x%08lX\r\n",label,static_cast<unsigned long>(hr)); Hdr6Log(b); return SUCCEEDED(hr);
    };
    LARGE_INTEGER freq{}; QueryPerformanceFrequency(&freq);
    auto now=[](){LARGE_INTEGER t{};QueryPerformanceCounter(&t);return t.QuadPart;};
    auto ms=[&](LONGLONG start){return freq.QuadPart?1000.0*(now()-start)/freq.QuadPart:0.0;};
    ComPtr<IDirect3DDevice9> d9; ComPtr<IDirect3D9> api; ComPtr<IDirect3D9Ex> apiEx;
    D3DDEVICE_CREATION_PARAMETERS cp{}; LUID luid{};
    if(!result("GetDevice",source->GetDevice(d9.GetAddressOf())) || !result("GetDirect3D",d9->GetDirect3D(api.GetAddressOf())) || !result("IDirect3D9Ex",api.As(&apiEx)) || !result("creation parameters",d9->GetCreationParameters(&cp)) || !result("adapter LUID",apiEx->GetAdapterLUID(cp.AdapterOrdinal,&luid))) return;
    ComPtr<IDXGIFactory1> factory; ComPtr<IDXGIAdapter1> adapter;
    if(!result("DXGI factory",CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return;
    for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> a; HRESULT hr=factory->EnumAdapters1(i,a.GetAddressOf());if(hr==DXGI_ERROR_NOT_FOUND)break;if(FAILED(hr))return;DXGI_ADAPTER_DESC1 ad{};if(SUCCEEDED(a->GetDesc1(&ad))&&ad.AdapterLuid.LowPart==luid.LowPart&&ad.AdapterLuid.HighPart==luid.HighPart){adapter=a;break;}}
    if(!adapter){Hdr6Log("Stage 6E no matching adapter\r\n");return;}
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx; D3D_FEATURE_LEVEL level{};
    if(!result("D3D11 device",D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,dev.GetAddressOf(),&level,ctx.GetAddressOf()))||level<D3D_FEATURE_LEVEL_11_0)return;
    static const char shader[]=R"HLSL(
Texture2D<uint> YPlane : register(t0);
Texture2D<uint2> UVPlane : register(t1);
float4 VS(uint id : SV_VertexID) : SV_Position {
    float2 p = id==0 ? float2(-1,-1) : (id==1 ? float2(-1,3) : float2(3,-1));
    return float4(p,0,1);
}
float4 PS(float4 pos : SV_Position) : SV_Target {
    uint2 p = uint2(pos.xy);
    uint y10 = YPlane.Load(int3(p,0)) >> 6;
    uint2 uv10 = UVPlane.Load(int3(p>>1,0)) >> 6;
    float y = (float(y10)-64.0)/876.0;
    float cb = (float(uv10.x)-512.0)/896.0;
    float cr = (float(uv10.y)-512.0)/896.0;
    // BT.2020 non-constant luminance, nonlinear PQ code values. No EOTF or tone mapping.
    return float4(saturate(float3(y+1.4746*cr,y-0.1645531268*cb-0.5713531268*cr,y+1.8814*cb)),1.0);
}
)HLSL";
    auto compile=[&](const char* entry,const char* profile,ComPtr<ID3DBlob>& blob){ComPtr<ID3DBlob> errors;HRESULT hr=D3DCompile(shader,sizeof(shader)-1,"Stage6E",nullptr,nullptr,entry,profile,D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,blob.GetAddressOf(),errors.GetAddressOf());return result(entry,hr);};
    ComPtr<ID3DBlob> vb,pb; ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps;
    if(!compile("VS","vs_5_0",vb)||!compile("PS","ps_5_0",pb)||!result("vertex shader",dev->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,vs.GetAddressOf()))||!result("pixel shader",dev->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.GetAddressOf())))return;
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=1;td.Format=DXGI_FORMAT_R10G10B10A2_UNORM;td.SampleDesc.Count=1;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target,staging;ComPtr<ID3D11RenderTargetView> rtv;
    if(!result("RGB10 target",dev->CreateTexture2D(&td,nullptr,target.GetAddressOf()))||!result("RGB10 RTV",dev->CreateRenderTargetView(target.Get(),nullptr,rtv.GetAddressOf())))return;
    td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(!result("RGB10 staging",dev->CreateTexture2D(&td,nullptr,staging.GetAddressOf())))return;
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;ComPtr<ID3D11RasterizerState> rs;
    if(!result("rasterizer",dev->CreateRasterizerState(&rd,rs.GetAddressOf())))return;
    constexpr unsigned reference[16][3]={{0,0,0},{1,1,1},{2,2,2},{4,4,4},{75,75,75},{76,76,76},{77,77,77},{78,78,78},{224,224,224},{523,523,523},{822,822,822},{1023,1023,1023},{653,484,284},{332,569,690},{653,440,511},{512,477,690}};
    auto convert=[&](const char* name,ID3D11ShaderResourceView* y,ID3D11ShaderResourceView* uv){
        auto t=now(); D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};ctx->RSSetViewports(1,&vp);ctx->RSSetState(rs.Get());ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
        ID3D11ShaderResourceView* views[]={y,uv};ctx->PSSetShaderResources(0,2,views);ID3D11RenderTargetView* out=rtv.Get();ctx->OMSetRenderTargets(1,&out,nullptr);ctx->Draw(3,0);ctx->OMSetRenderTargets(0,nullptr,nullptr);ID3D11ShaderResourceView* clear[2]={};ctx->PSSetShaderResources(0,2,clear);ctx->CopyResource(staging.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE map{};if(!result("Map RGB10",ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)))return false;
        double elapsed=ms(t);unsigned exact=0,tol=0;for(unsigned i=0;i<16;++i){unsigned x=(2*(i%4)+1)*w/8,ypos=(2*(i/4)+1)*h/8;DWORD v=0;std::memcpy(&v,static_cast<const BYTE*>(map.pData)+size_t(ypos)*map.RowPitch+x*4,4);unsigned rgb[]={v&1023u,(v>>10)&1023u,(v>>20)&1023u};bool e=true,ok=true;for(unsigned k=0;k<3;++k){int delta=int(rgb[k])-int(reference[i][k]);e&=delta==0;ok&=std::abs(delta)<=1;}exact+=e;tol+=ok;StringCchPrintfA(line,_countof(line),"Stage 6E %s patch %02u: RGB=%u,%u,%u expected=%u,%u,%u %s\r\n",name,i,rgb[0],rgb[1],rgb[2],reference[i][0],reference[i][1],reference[i][2],e?"EXACT":ok?"WITHIN_1":"FAIL");Hdr6Log(line);}
        ctx->Unmap(staging.Get(),0);StringCchPrintfA(line,_countof(line),"Stage 6E %s conversion: exact=%u/16 within1=%u/16 drawAndReadbackMs=%.3f %s\r\n",name,exact,tol,elapsed,tol==16?"PASS":"FAIL");Hdr6Log(line);return tol==16;
    };
    // Unsupported cross-API P010 sharing is attempted only in this reference-only probe.
    auto gpuBridge=[&](){
        ComPtr<IDirect3DTexture9> tex;HANDLE handle=nullptr;
        if(!result("experimental shared P010 CreateTexture",d9->CreateTexture(d.Width,d.Height,1,D3DUSAGE_RENDERTARGET,d.Format,D3DPOOL_DEFAULT,tex.GetAddressOf(),&handle))||!handle)return false;
        ComPtr<ID3D11Texture2D> shared;if(!result("experimental P010 OpenSharedResource",dev->OpenSharedResource(handle,IID_PPV_ARGS(shared.GetAddressOf()))))return false;
        D3D11_TEXTURE2D_DESC sd{};shared->GetDesc(&sd);if(sd.Format!=DXGI_FORMAT_P010||sd.Width!=d.Width||sd.Height!=d.Height){Hdr6Log("Stage 6E shared P010 descriptor mismatch\r\n");return false;}
        ComPtr<IDirect3DSurface9> dst;ComPtr<IDirect3DQuery9> query;
        if(!result("P010 shared surface",tex->GetSurfaceLevel(0,dst.GetAddressOf()))||!result("P010 event",d9->CreateQuery(D3DQUERYTYPE_EVENT,query.GetAddressOf())))return false;
        auto t=now();if(!result("P010 StretchRect",d9->StretchRect(source,nullptr,dst.Get(),nullptr,D3DTEXF_NONE))||!result("P010 query issue",query->Issue(D3DISSUE_END)))return false;
        HRESULT hr;do{hr=query->GetData(nullptr,0,D3DGETDATA_FLUSH);if(hr!=S_FALSE)break;Sleep(1);}while(ms(t)<1000.0);
        if(hr!=S_OK){result("P010 query wait",hr);return false;}
        StringCchPrintfA(line,_countof(line),"Stage 6E P010 GPU copy and wait Ms=%.3f\r\n",ms(t));Hdr6Log(line);
        ComPtr<ID3D11ShaderResourceView> y,uv;D3D11_SHADER_RESOURCE_VIEW_DESC vd{};vd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;vd.Texture2D.MipLevels=1;vd.Format=DXGI_FORMAT_R16_UINT;
        if(!result("shared P010 Y SRV",dev->CreateShaderResourceView(shared.Get(),&vd,y.GetAddressOf())))return false;vd.Format=DXGI_FORMAT_R16G16_UINT;
        if(!result("shared P010 UV SRV",dev->CreateShaderResourceView(shared.Get(),&vd,uv.GetAddressOf())))return false;
        return convert("GPU shared",y.Get(),uv.Get());
    };
    if(gpuBridge()){Hdr6Log("Stage 6E GPU bridge verified on this adapter (experimental only)\r\n");return;}
    Hdr6Log("Stage 6E GPU bridge unavailable or unverified; trying CPU copy and upload\r\n");
    // Use preallocated memory and textures before measuring copy/upload. No decoder surface is retained.
    std::vector<BYTE> data(size_t(w)*h*3);ComPtr<ID3D11Texture2D> yt,uvt;ComPtr<ID3D11ShaderResourceView> yv,uvv;
    auto plane=[&](UINT width,UINT height,DXGI_FORMAT format,ComPtr<ID3D11Texture2D>& texture,ComPtr<ID3D11ShaderResourceView>& view){D3D11_TEXTURE2D_DESC x{};x.Width=width;x.Height=height;x.MipLevels=x.ArraySize=1;x.Format=format;x.SampleDesc.Count=1;x.Usage=D3D11_USAGE_DEFAULT;x.BindFlags=D3D11_BIND_SHADER_RESOURCE;return result("plane texture",dev->CreateTexture2D(&x,nullptr,texture.GetAddressOf()))&&result("plane SRV",dev->CreateShaderResourceView(texture.Get(),nullptr,view.GetAddressOf()));};
    if(!plane(w,h,DXGI_FORMAT_R16_UINT,yt,yv)||!plane(w/2,h/2,DXGI_FORMAT_R16G16_UINT,uvt,uvv))return;
    D3DLOCKED_RECT lr{};auto t=now();if(!result("native LockRect",source->LockRect(&lr,nullptr,D3DLOCK_READONLY)))return;double lockMs=ms(t);t=now();
    const bool valid=lr.pBits&&lr.Pitch>=static_cast<INT>(w*2)&&!(lr.Pitch&1);BYTE* uvdata=data.data()+size_t(w)*h*2;
    if(valid){const auto* ptr=static_cast<const BYTE*>(lr.pBits);size_t pitch=static_cast<size_t>(lr.Pitch);for(UINT row=0;row<h;++row)std::memcpy(data.data()+size_t(row)*w*2,ptr+size_t(row)*pitch,w*2);for(UINT row=0;row<h/2;++row)std::memcpy(uvdata+size_t(row)*w*2,ptr+(size_t(d.Height)+row)*pitch,w*2);}
    HRESULT ur=source->UnlockRect();double copyMs=ms(t);if(!result("native UnlockRect",ur)||!valid)return;
    t=now();ctx->UpdateSubresource(yt.Get(),0,nullptr,data.data(),w*2,0);ctx->UpdateSubresource(uvt.Get(),0,nullptr,uvdata,w*2,0);double uploadMs=ms(t);
    StringCchPrintfA(line,_countof(line),"Stage 6E CPU bridge lockMs=%.3f copyAndUnlockMs=%.3f uploadSubmitMs=%.3f (not GPU completion)\r\n",lockMs,copyMs,uploadMs);Hdr6Log(line);
    convert("CPU upload",yv.Get(),uvv.Get());
}

// Stage 6D2: one-shot, opt-in native decoder surface access test.
// Do not retain a decoder surface or alter samples, timestamps or presentation.
static void SyncHdr6DNativeProbe(IMemInputPinC* self, IMediaSample* sample)
{
    static const bool enabled = [] { wchar_t f[2] = {}; return GetEnvironmentVariableW(L"SYNC_HDR6D_NATIVE", f, _countof(f)) == 1 && f[0] == L'1'; }();
    static volatile LONG done = 0;
    if (!enabled || !sample || !g_pPinC_NewSegment || InterlockedCompareExchange(&done, 0, 0)) return;
    CComPtr<IPin> pin;
    if (FAILED(reinterpret_cast<IMemInputPin*>(self)->QueryInterface(IID_PPV_ARGS(&pin))) || (IPinC*)(IPin*)pin != g_pPinC_NewSegment) return;
    if (InterlockedExchange(&done, 1)) return;
    auto result = [](const char* name, HRESULT hr) {
        char line[256] = {};
        StringCchPrintfA(line, _countof(line), "Stage 6D2 %s: 0x%08lX\r\n", name, static_cast<unsigned long>(hr)); Hdr6Log(line);
    };
    CComPtr<IMFGetService> service;
    HRESULT hr = sample->QueryInterface(IID_PPV_ARGS(&service));
    result("IMFGetService QI", hr);
    if (FAILED(hr) || !service) return;
    CComPtr<IDirect3DSurface9> source;
    hr = service->GetService(MR_BUFFER_SERVICE, IID_PPV_ARGS(&source));
    result("MR_BUFFER_SERVICE surface", hr);
    if (FAILED(hr) || !source) return;
    D3DSURFACE_DESC d{};
    hr = source->GetDesc(&d); result("native GetDesc", hr);
    if (FAILED(hr)) return;
    char line[384] = {};
    REFERENCE_TIME pts = 0, stop = 0;
    const HRESULT th = sample->GetTime(&pts, &stop);
    StringCchPrintfA(line, _countof(line), "Stage 6D2 native format=0x%08X size=%ux%u usage=0x%08lX pool=%u PTS=%lld timeHr=0x%08lX\r\n", static_cast<unsigned>(d.Format), d.Width,d.Height,static_cast<unsigned long>(d.Usage),static_cast<unsigned>(d.Pool),pts,static_cast<unsigned long>(th)); Hdr6Log(line);
    constexpr unsigned w=3840,h=2160;
    const auto p010=static_cast<D3DFORMAT>(MAKEFOURCC('P','0','1','0'));
    if (d.Format != p010 || d.Width != w || (d.Height != h && d.Height != 2176)) { Hdr6Log("Stage 6D2 SKIP: not the supported reference P010 surface (3840x2160 or 3840x2176)\r\n"); return; }
    wchar_t convertFlag[2]{};
    if (GetEnvironmentVariableW(L"SYNC_HDR6E_CONVERT", convertFlag, _countof(convertFlag)) == 1 && convertFlag[0] == L'1') {
        try { SyncHdr6EConvert(source, d); } catch (...) { Hdr6Log("Stage 6E probe exception; original playback unchanged\r\n"); }
        return;
    }
    auto read = [&](const char* name, IDirect3DSurface9* surface) {
        D3DSURFACE_DESC rd{};
        const HRESULT dh=surface->GetDesc(&rd); result("read surface GetDesc",dh);
        if (FAILED(dh) || rd.Format != p010 || rd.Width != w || (rd.Height != h && rd.Height != 2176)) return false;
        StringCchPrintfA(line,_countof(line),"Stage 6D2 %s visible=%ux%u allocated=%ux%u UV base row=%u\r\n",name,w,h,rd.Width,rd.Height,rd.Height); Hdr6Log(line);
        D3DLOCKED_RECT lock{};
        LARGE_INTEGER t0{},t1{},freq{}; QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&t0);
        const HRESULT lr=surface->LockRect(&lock,nullptr,D3DLOCK_READONLY);
        QueryPerformanceCounter(&t1);
        StringCchPrintfA(line,_countof(line),"Stage 6D2 %s LockRect: 0x%08lX pitch=%d lockMs=%.3f\r\n",name,static_cast<unsigned long>(lr),lock.Pitch,freq.QuadPart?1000.0*(t1.QuadPart-t0.QuadPart)/freq.QuadPart:0.0); Hdr6Log(line);
        if (FAILED(lr)) return false;
        unsigned values[16][3] = {};
        const bool valid=lock.pBits && lock.Pitch >= static_cast<INT>(w*2) && !(lock.Pitch & 1);
        if (valid) {
            const auto* data=static_cast<const BYTE*>(lock.pBits);
            const size_t pitch=static_cast<size_t>(lock.Pitch);
            auto word=[&](size_t off){ WORD v=0; std::memcpy(&v,data+off,sizeof(v)); return static_cast<unsigned>(v>>6); };
            for (unsigned i=0;i<16;++i) {
                const unsigned x=(2*(i%4)+1)*w/8,y=(2*(i/4)+1)*h/8;
                const size_t uv=(static_cast<size_t>(rd.Height)+y/2)*pitch+(x&~1u)*2;
                values[i][0]=word(static_cast<size_t>(y)*pitch+x*2); values[i][1]=word(uv); values[i][2]=word(uv+2);
            }
        }
        const HRESULT ur=surface->UnlockRect(); result("UnlockRect",ur);
        if (!valid || FAILED(ur)) return false;
        constexpr unsigned expected[16][3]={{64,512,512},{65,512,512},{66,512,512},{67,512,512},{128,512,512},{129,512,512},{130,512,512},{131,512,512},{256,512,512},{512,512,512},{768,512,512},{940,512,512},{506,404,593},{504,594,404},{492,517,603},{491,601,520}};
        unsigned exact=0;
        for (unsigned i=0;i<16;++i) {
            const bool match=values[i][0]==expected[i][0]&&values[i][1]==expected[i][1]&&values[i][2]==expected[i][2]; if(match) ++exact;
            StringCchPrintfA(line,_countof(line),"Stage 6D2 %s patch %02u Y=%u Cb=%u Cr=%u %s\r\n",name,i,values[i][0],values[i][1],values[i][2],match?"EXACT":"DIFF"); Hdr6Log(line);
        }
        StringCchPrintfA(line,_countof(line),"Stage 6D2 %s reference matches=%u/16\r\n",name,exact); Hdr6Log(line);
        return exact==16;
    };
    if (read("native",source)) { Hdr6Log("Stage 6D2 direct native access verified\r\n"); return; }
    CComPtr<IDirect3DDevice9> dev;
    hr=source->GetDevice(&dev); result("GetDevice",hr); if (FAILED(hr)||!dev) return;
    CComPtr<IDirect3DSurface9> copy;
    hr=dev->CreateOffscreenPlainSurface(w,d.Height,p010,D3DPOOL_DEFAULT,&copy,nullptr); result("CreateOffscreenPlainSurface P010",hr);
    if (SUCCEEDED(hr)&&copy) {
        // Copy identical allocated dimensions, not a scaled 2176-to-2160 image.
        hr=dev->StretchRect(source,nullptr,copy,nullptr,D3DTEXF_NONE); result("StretchRect P010 -> P010",hr);
        if (SUCCEEDED(hr)&&read("offscreen",copy)) { Hdr6Log("Stage 6D2 P010 copy access verified\r\n"); return; }
    }
    Hdr6Log("Stage 6D2 no verified CPU-accessible P010 path\r\n");
}

// Stage 6F: bounded, reference-only sustained CPU bridge benchmark. No display changes.
namespace {
using Microsoft::WRL::ComPtr;
constexpr UINT hdr6fW=3840, hdr6fH=2160, hdr6fCount=120;
struct Hdr6FState {
    UINT width=hdr6fW,height=hdr6fH;
    UINT chroma=0; // 0=legacy nearest; 1=left; 2=center; 3=top-left
    bool sdr709=false; // default preserves the original HDR10 shader
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11Texture2D> y,uv,target,staging;
    ComPtr<ID3D11ShaderResourceView> yv,uvv;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11RasterizerState> rs;
    std::vector<BYTE> data;
    double total[hdr6fCount]{},lock[hdr6fCount]{},copy[hdr6fCount]{},upload[hdr6fCount]{},draw[hdr6fCount]{};
    UINT count=0;
    bool done=false, direct=true;
    LARGE_INTEGER freq{};
    static LONGLONG Now(){LARGE_INTEGER t{}; QueryPerformanceCounter(&t);return t.QuadPart;}
    double Ms(LONGLONG start) const {return freq.QuadPart?1000.0*(Now()-start)/freq.QuadPart:0.0;}
    static bool Result(const char* label,HRESULT hr) {
        char b[256]{};StringCchPrintfA(b,_countof(b),"Stage 6F %s: 0x%08lX\r\n",label,static_cast<unsigned long>(hr));Hdr6Log(b);return SUCCEEDED(hr);
    }
    void Stop(){done=true;rs.Reset();ps.Reset();vs.Reset();rtv.Reset();staging.Reset();target.Reset();yv.Reset();uvv.Reset();y.Reset();uv.Reset();ctx.Reset();dev.Reset();std::vector<BYTE>().swap(data);}
    bool Init(IDirect3DSurface9* source){
        QueryPerformanceFrequency(&freq);if(!freq.QuadPart)return false;
        wchar_t flag[2]{};direct=!(GetEnvironmentVariableW(L"SYNC_HDR6F_COPY",flag,_countof(flag))==1&&flag[0]==L'1');
        ComPtr<IDirect3DDevice9> d9;ComPtr<IDirect3D9> api;ComPtr<IDirect3D9Ex> apiEx;
        D3DDEVICE_CREATION_PARAMETERS cp{};LUID luid{};
        if(!Result("GetDevice",source->GetDevice(d9.GetAddressOf()))||!Result("GetDirect3D",d9->GetDirect3D(api.GetAddressOf()))||!Result("IDirect3D9Ex",api.As(&apiEx))||!Result("creation parameters",d9->GetCreationParameters(&cp))||!Result("adapter LUID",apiEx->GetAdapterLUID(cp.AdapterOrdinal,&luid)))return false;
        ComPtr<IDXGIFactory1> factory;ComPtr<IDXGIAdapter1> adapter;
        if(!Result("DXGI factory",CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return false;
        for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> a;HRESULT hr=factory->EnumAdapters1(i,a.GetAddressOf());if(hr==DXGI_ERROR_NOT_FOUND)break;if(FAILED(hr))return false;DXGI_ADAPTER_DESC1 ad{};if(SUCCEEDED(a->GetDesc1(&ad))&&ad.AdapterLuid.LowPart==luid.LowPart&&ad.AdapterLuid.HighPart==luid.HighPart){adapter=a;break;}}
        if(!adapter)return false;
        D3D_FEATURE_LEVEL level{};
        if(!Result("D3D11 device",D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,dev.GetAddressOf(),&level,ctx.GetAddressOf()))||level<D3D_FEATURE_LEVEL_11_0)return false;
        static const char shader[]=R"HLSL(
Texture2D<uint> YPlane : register(t0);
Texture2D<uint2> UVPlane : register(t1);
float4 VS(uint id : SV_VertexID) : SV_Position {
    float2 p = id==0 ? float2(-1,-1) : (id==1 ? float2(-1,3) : float2(3,-1));
    return float4(p,0,1);
}
float4 PS(float4 pos : SV_Position) : SV_Target {
    uint2 p = uint2(pos.xy);
    uint y10 = YPlane.Load(int3(p,0)) >> 6;
#if CHROMA_MODE != 0
    uint cw,ch; UVPlane.GetDimensions(cw,ch);
    float2 offset=float2(CHROMA_MODE==2?0.5:0.0,CHROMA_MODE==3?0.0:0.5);
    float2 uvp=clamp((float2(p)-offset)*0.5,float2(0,0),float2(cw-1,ch-1));
    int2 lo=int2(floor(uvp)); int2 hi=min(lo+1,int2(cw-1,ch-1));
    float2 f=frac(uvp);
    float2 a=float2(UVPlane.Load(int3(lo,0)) >> 6);
    float2 b=float2(UVPlane.Load(int3(hi.x,lo.y,0)) >> 6);
    float2 c=float2(UVPlane.Load(int3(lo.x,hi.y,0)) >> 6);
    float2 d=float2(UVPlane.Load(int3(hi,0)) >> 6);
    float2 uv10=lerp(lerp(a,b,f.x),lerp(c,d,f.x),f.y);
#else
    uint2 uv10 = UVPlane.Load(int3(p>>1,0)) >> 6;
#endif
    float y = (float(y10)-64.0)/876.0;
    float cb = (float(uv10.x)-512.0)/896.0;
    float cr = (float(uv10.y)-512.0)/896.0;
#if SDR_709
    // BT.709 limited-range P010 -> full-range nonlinear R'G'B'.
    // Neutral chroma maps to equal channels, including legal black.
    return float4(saturate(float3(y+1.5748*cr,y-0.1873242729*cb-0.4681242729*cr,y+1.8556*cb)),1.0);
#else
    // BT.2020 non-constant luminance, nonlinear PQ code values. No EOTF or tone mapping.
    return float4(saturate(float3(y+1.4746*cr,y-0.1645531268*cb-0.5713531268*cr,y+1.8814*cb)),1.0);
#endif
}
)HLSL";
        const char* modes[]={"0","1","2","3"};
        const D3D_SHADER_MACRO macros[]={{"CHROMA_MODE",modes[chroma]},{"SDR_709",sdr709?"1":"0"},{nullptr,nullptr}};
        auto compile=[&](const char* entry,const char* profile,ComPtr<ID3DBlob>& blob){ComPtr<ID3DBlob> errors;return Result(entry,D3DCompile(shader,sizeof(shader)-1,"Stage6F",macros,nullptr,entry,profile,D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,blob.GetAddressOf(),errors.GetAddressOf()));};
        ComPtr<ID3DBlob> vb,pb;
        if(!compile("VS","vs_5_0",vb)||!compile("PS","ps_5_0",pb)||!Result("vertex shader",dev->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,vs.GetAddressOf()))||!Result("pixel shader",dev->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.GetAddressOf())))return false;
        D3D11_TEXTURE2D_DESC td{};td.Width=width;td.Height=height;td.MipLevels=td.ArraySize=1;td.Format=DXGI_FORMAT_R10G10B10A2_UNORM;td.SampleDesc.Count=1;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_RENDER_TARGET;
        if(!Result("RGB10 target",dev->CreateTexture2D(&td,nullptr,target.GetAddressOf()))||!Result("RGB10 RTV",dev->CreateRenderTargetView(target.Get(),nullptr,rtv.GetAddressOf())))return false;
        td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(!SyncHdr6GEnabled()&&!Result("RGB10 staging",dev->CreateTexture2D(&td,nullptr,staging.GetAddressOf())))return false;
        D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
        if(!Result("rasterizer",dev->CreateRasterizerState(&rd,rs.GetAddressOf())))return false;
        auto plane=[&](UINT pw,UINT ph,DXGI_FORMAT format,ComPtr<ID3D11Texture2D>& texture,ComPtr<ID3D11ShaderResourceView>& view){D3D11_TEXTURE2D_DESC x{};x.Width=pw;x.Height=ph;x.MipLevels=x.ArraySize=1;x.Format=format;x.SampleDesc.Count=1;x.Usage=D3D11_USAGE_DEFAULT;x.BindFlags=D3D11_BIND_SHADER_RESOURCE;return Result("plane texture",dev->CreateTexture2D(&x,nullptr,texture.GetAddressOf()))&&Result("plane SRV",dev->CreateShaderResourceView(texture.Get(),nullptr,view.GetAddressOf()));};
        if(!plane(width,height,DXGI_FORMAT_R16_UINT,y,yv)||!plane(width/2,height/2,DXGI_FORMAT_R16G16_UINT,uv,uvv))return false;
        if(!direct)data.resize(size_t(width)*height*3);
        Hdr6Log(direct?"Stage 6F mode=DIRECT locked pointer upload; persistent resources\r\n":"Stage 6F mode=COPY intermediate buffer; persistent resources\r\n");return true;
    }
    bool Verify(){
        constexpr unsigned ref[16][3]={{0,0,0},{1,1,1},{2,2,2},{4,4,4},{75,75,75},{76,76,76},{77,77,77},{78,78,78},{224,224,224},{523,523,523},{822,822,822},{1023,1023,1023},{653,484,284},{332,569,690},{653,440,511},{512,477,690}};
        auto t=Now();ctx->CopyResource(staging.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE map{};
        if(!Result("reference Map",ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)))return false;
        unsigned exact=0,tol=0;for(unsigned i=0;i<16;++i){unsigned x=(2*(i%4)+1)*hdr6fW/8,yp=(2*(i/4)+1)*hdr6fH/8;DWORD v=0;std::memcpy(&v,static_cast<const BYTE*>(map.pData)+size_t(yp)*map.RowPitch+x*4,4);unsigned rgb[]={v&1023u,(v>>10)&1023u,(v>>20)&1023u};bool e=true,ok=true;for(unsigned k=0;k<3;++k){int delta=int(rgb[k])-int(ref[i][k]);e&=delta==0;ok&=std::abs(delta)<=1;}exact+=e;tol+=ok;}
        ctx->Unmap(staging.Get(),0);char b[256]{};StringCchPrintfA(b,_countof(b),"Stage 6F reference frame=%u exact=%u/16 within1=%u/16 readbackMs=%.3f %s\r\n",count,exact,tol,Ms(t),tol==16?"PASS":"FAIL");Hdr6Log(b);return tol==16;
    }
    void Summary(const char* label,double* a){
        double sum=0;unsigned over4=0,over41=0;for(UINT i=0;i<count;++i){sum+=a[i];over4+=a[i]>4.1667;over41+=a[i]>41.7083;}
        std::sort(a,a+count);char b[256]{};StringCchPrintfA(b,_countof(b),"Stage 6F %s mean=%.3f p95=%.3f max=%.3f ms over4.17=%u over41.71=%u n=%u\r\n",label,sum/count,a[(count*95+99)/100-1],a[count-1],over4,over41,count);Hdr6Log(b);
    }
    bool Frame(IDirect3DSurface9* source,const D3DSURFACE_DESC& d,REFERENCE_TIME pts){
        if(!dev&&!Init(source))return false;
        const UINT i=count;auto begin=Now(),t=begin;D3DLOCKED_RECT lr{};
        HRESULT hr=source->LockRect(&lr,nullptr,D3DLOCK_READONLY);lock[i]=Ms(t);if(FAILED(hr)){Result("LockRect",hr);return false;}
        const bool valid=lr.pBits&&lr.Pitch>=static_cast<INT>(hdr6fW*2)&&!(lr.Pitch&1);
        const auto* ptr=static_cast<const BYTE*>(lr.pBits);const UINT pitch=valid?static_cast<UINT>(lr.Pitch):0;
        const BYTE* srcUV=valid?ptr+size_t(d.Height)*pitch:nullptr;
        t=Now();
        if(valid&&direct){ctx->UpdateSubresource(y.Get(),0,nullptr,ptr,pitch,0);ctx->UpdateSubresource(uv.Get(),0,nullptr,srcUV,pitch,0);upload[i]=Ms(t);t=Now();}
        if(valid&&!direct){BYTE* destUV=data.data()+size_t(hdr6fW)*hdr6fH*2;for(UINT row=0;row<hdr6fH;++row)std::memcpy(data.data()+size_t(row)*hdr6fW*2,ptr+size_t(row)*pitch,hdr6fW*2);for(UINT row=0;row<hdr6fH/2;++row)std::memcpy(destUV+size_t(row)*hdr6fW*2,srcUV+size_t(row)*pitch,hdr6fW*2);}
        hr=source->UnlockRect();copy[i]=Ms(t);if(FAILED(hr)||!valid){Result("UnlockRect",hr);return false;}
        if(!direct){t=Now();ctx->UpdateSubresource(y.Get(),0,nullptr,data.data(),hdr6fW*2,0);ctx->UpdateSubresource(uv.Get(),0,nullptr,data.data()+size_t(hdr6fW)*hdr6fH*2,hdr6fW*2,0);upload[i]=Ms(t);}
        t=Now();D3D11_VIEWPORT vp{0,0,float(hdr6fW),float(hdr6fH),0,1};ctx->RSSetViewports(1,&vp);ctx->RSSetState(rs.Get());ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);ID3D11ShaderResourceView* views[]={yv.Get(),uvv.Get()};ctx->PSSetShaderResources(0,2,views);ID3D11RenderTargetView* out=rtv.Get();ctx->OMSetRenderTargets(1,&out,nullptr);ctx->Draw(3,0);ctx->OMSetRenderTargets(0,nullptr,nullptr);ID3D11ShaderResourceView* clear[2]={};ctx->PSSetShaderResources(0,2,clear);ctx->Flush();draw[i]=Ms(t);total[i]=Ms(begin);++count;
        if(count==1||count%30==0){char b[256]{};StringCchPrintfA(b,_countof(b),"Stage 6F frame=%u PTS=%lld lock=%.3f copyUnlock=%.3f upload=%.3f drawSubmit=%.3f total=%.3f ms\r\n",count,pts,lock[i],copy[i],upload[i],draw[i],total[i]);Hdr6Log(b);}
        if((count==1||count==hdr6fCount)&&!Verify())return false;
        if(count==hdr6fCount){if(!Result("device status",dev->GetDeviceRemovedReason()))return false;Summary("total CPU path",total);Summary("lock",lock);Summary("copy/unlock",copy);Summary("upload submit",upload);Summary("draw/flush submit",draw);Hdr6Log("Stage 6F BENCHMARK COMPLETE 120/120; reference first and last PASS; displayed image unchanged\r\n");Stop();}
        return true;
    }
};
}
static void SyncHdr6FBenchmark(IMemInputPinC* self,IMediaSample* sample){
    static const bool enabled=[](){wchar_t f[2]{};return GetEnvironmentVariableW(L"SYNC_HDR6F_BENCH",f,_countof(f))==1&&f[0]==L'1';}();
    if(!enabled||!sample||!g_pPinC_NewSegment)return;
    CComPtr<IPin> pin;if(FAILED(reinterpret_cast<IMemInputPin*>(self)->QueryInterface(IID_PPV_ARGS(&pin)))||(IPinC*)(IPin*)pin!=g_pPinC_NewSegment)return;
    static SRWLOCK guard=SRWLOCK_INIT;AcquireSRWLockExclusive(&guard);
    struct Unlock {SRWLOCK* lock;~Unlock(){ReleaseSRWLockExclusive(lock);}} unlock{&guard};
    static Hdr6FState state;if(state.done)return;
    try{
        CComPtr<IMFGetService> service;CComPtr<IDirect3DSurface9> source;D3DSURFACE_DESC d{};REFERENCE_TIME pts=0,stop=0;
        if(FAILED(sample->QueryInterface(IID_PPV_ARGS(&service)))||FAILED(service->GetService(MR_BUFFER_SERVICE,IID_PPV_ARGS(&source)))||FAILED(source->GetDesc(&d))||FAILED(sample->GetTime(&pts,&stop))||d.Format!=static_cast<D3DFORMAT>(MAKEFOURCC('P','0','1','0'))||d.Width!=hdr6fW||(d.Height!=hdr6fH&&d.Height!=2176)){Hdr6Log("Stage 6F ABORT: expected timed 4K native P010 reference sample\r\n");state.Stop();return;}
        if(!state.Frame(source,d,pts)){Hdr6Log("Stage 6F ABORT: conversion or reference validation failed; original playback unchanged\r\n");state.Stop();}
    }catch(...){Hdr6Log("Stage 6F ABORT: exception; original playback unchanged\r\n");state.Stop();}
}

// Stage 6G: reference-only live replacement, matched by exact PTS before scheduling.
// Producer (Receive) and consumer (MixerThread) own separate GPU contexts.
namespace {
using Microsoft::WRL::ComPtr;
constexpr UINT hdr6gSlots=32; // Stage 6G2: allow decoder/mixer lookahead without blocking Receive
// Stage 6H5: optional D3D9 hardware video-processor path. Its RGB10 output
// is accepted only after a full-pixel comparison against the same 6H4
// limited-range matrix and chroma reconstruction, on synthetic AND real data.
// DXVA2's documented matrix enum predates BT.2020: never assume support.
struct Hdr6H5Gpu9 {
    ComPtr<IDirectXVideoProcessor> processor;
    DXVA2_VideoDesc desc{};
    UINT width=0,height=0,chroma=0,allocatedW=0,allocatedH=0;
    bool sdr709=false;
    static bool Enabled(){wchar_t f[2]{};return SyncHdr6HGeneral()&&GetEnvironmentVariableW(L"SYNC_HDR6H5_GPU_VP",f,_countof(f))==1&&f[0]==L'1';}
    static bool Result(const char* label,HRESULT hr){char b[240]{};StringCchPrintfA(b,_countof(b),"Stage 6H5 GPU9 %s: 0x%08lX\r\n",label,static_cast<unsigned long>(hr));Hdr6Log(b);return SUCCEEDED(hr);}
    HRESULT Blit(IDirect3DSurface9* src,IDirect3DSurface9* dst,REFERENCE_TIME start,REFERENCE_TIME end){
        DXVA2_VideoSample sample{};sample.Start=start;sample.End=end>start?end:start+416667;
        sample.SampleFormat=desc.SampleFormat;sample.SrcSurface=src;
        sample.SrcRect=sample.DstRect=RECT{0,0,static_cast<LONG>(width),static_cast<LONG>(height)};
        sample.PlanarAlpha=DXVA2_Fixed32OpaqueAlpha();
        DXVA2_VideoProcessBltParams p{};p.TargetFrame=start;p.TargetRect=sample.DstRect;
        p.ConstrictionSize=SIZE{static_cast<LONG>(width),static_cast<LONG>(height)};
        p.BackgroundColor.Y=4096;p.BackgroundColor.Cb=p.BackgroundColor.Cr=32768;p.BackgroundColor.Alpha=65535;
        p.DestFormat=desc.SampleFormat;p.DestFormat.NominalRange=DXVA2_NominalRange_0_255;
        p.DestFormat.VideoTransferMatrix=DXVA2_VideoTransferMatrix_Unknown;p.DestFormat.VideoChromaSubsampling=DXVA2_VideoChromaSubsampling_Unknown;
        p.ProcAmpValues.Contrast=DXVA2FloatToFixed(1.0f);p.ProcAmpValues.Saturation=DXVA2FloatToFixed(1.0f);
        p.Alpha=DXVA2_Fixed32OpaqueAlpha();
        return processor->VideoProcessBlt(dst,&p,&sample,1,nullptr);
    }
    // One-time reference checks only. No readback in the accelerated path.
    bool Compare(IDirect3DDevice9* dev,IDirect3DSurface9* src,IDirect3DSurface9* dst,const char* label){
        ComPtr<IDirect3DSurface9> readback;
        if(!Result("RGB10 readback surface",dev->CreateOffscreenPlainSurface(width,height,D3DFMT_A2R10G10B10,D3DPOOL_SYSTEMMEM,readback.GetAddressOf(),nullptr))||
           !Result("reference GetRenderTargetData",dev->GetRenderTargetData(dst,readback.Get())))return false;
        D3DLOCKED_RECT in{},out{};
        if(!Result("reference input lock",src->LockRect(&in,nullptr,D3DLOCK_READONLY)))return false;
        if(!Result("reference output lock",readback->LockRect(&out,nullptr,D3DLOCK_READONLY))){src->UnlockRect();return false;}
        bool valid=in.pBits&&out.pBits&&in.Pitch>=static_cast<INT>(allocatedW*2)&&!(in.Pitch&1)&&out.Pitch>=static_cast<INT>(width*4)&&!(out.Pitch&3);
        UINT bad=0,neutralBad=0,blackBad=0,alphaBad=0,maxDelta=0;
        if(valid){
            const BYTE* ybase=static_cast<const BYTE*>(in.pBits);const BYTE* uvbase=ybase+size_t(allocatedH)*in.Pitch;
            const UINT cw=width/2,ch=height/2;
            auto uv=[&](UINT x,UINT y,UINT k){const auto* row=reinterpret_cast<const uint16_t*>(uvbase+size_t(y)*in.Pitch);return float(row[2*x+k]>>6);};
            auto clampf=[](float v,float lo,float hi){return (std::max)(lo,(std::min)(hi,v));};
            auto q=[&](float v){return static_cast<int>(std::lround(clampf(v,0.f,1.f)*1023.f));};
            for(UINT y=0;y<height;++y){
                const auto* inrow=reinterpret_cast<const uint16_t*>(ybase+size_t(y)*in.Pitch);
                const auto* outrow=reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(out.pBits)+size_t(y)*out.Pitch);
                for(UINT x=0;x<width;++x){
                    float cb10=0,cr10=0;
                    if(!chroma){cb10=uv(x/2,y/2,0);cr10=uv(x/2,y/2,1);}
                    else {
                        const float xx=clampf((float(x)-(chroma==2?0.5f:0.f))*0.5f,0.f,float(cw-1));
                        const float yy=clampf((float(y)-(chroma==3?0.f:0.5f))*0.5f,0.f,float(ch-1));
                        const UINT x0=static_cast<UINT>(xx),y0=static_cast<UINT>(yy),x1=(std::min)(x0+1,cw-1),y1=(std::min)(y0+1,ch-1);
                        const float fx=xx-x0,fy=yy-y0;
                        auto lerp=[](float a,float b,float f){return a+(b-a)*f;};
                        auto sample=[&](UINT k){return lerp(lerp(uv(x0,y0,k),uv(x1,y0,k),fx),lerp(uv(x0,y1,k),uv(x1,y1,k),fx),fy);};
                        cb10=sample(0);cr10=sample(1);
                    }
                    const float yy=(float(inrow[x]>>6)-64.f)/876.f,cb=(cb10-512.f)/896.f,cr=(cr10-512.f)/896.f;
                    const int ref[]={q(yy+(sdr709?1.5748f:1.4746f)*cr),q(yy-(sdr709?0.1873242729f:0.1645531268f)*cb-(sdr709?0.4681242729f:0.5713531268f)*cr),q(yy+(sdr709?1.8556f:1.8814f)*cb)};
                    const DWORD v=outrow[x];alphaBad+=(v>>30)!=3u;const int got[]={int((v>>20)&1023u),int((v>>10)&1023u),int(v&1023u)};
                    bool pixelBad=false;for(UINT k=0;k<3;++k){const UINT delta=static_cast<UINT>(std::abs(got[k]-ref[k]));maxDelta=(std::max)(maxDelta,delta);pixelBad|=delta>1;}
                    bad+=pixelBad;
                    const bool neutral=cb10==512.f&&cr10==512.f;
                    neutralBad+=neutral&&(got[0]!=got[1]||got[1]!=got[2]);
                    blackBad+=neutral&&(inrow[x]>>6)<=64&&(got[0]||got[1]||got[2]);
                }
            }
        }
        const HRESULT o=readback->UnlockRect(),i=src->UnlockRect();
        const bool pass=valid&&SUCCEEDED(o)&&SUCCEEDED(i)&&!bad&&!neutralBad&&!blackBad&&!alphaBad;
        char b[300]{};StringCchPrintfA(b,_countof(b),"Stage 6H5 GPU9 %s %s pixels=%u badBeyond1=%u neutralBad=%u blackBad=%u alphaBad=%u maxDelta=%u\r\n",label,pass?"PASS":"FAIL",width*height,bad,neutralBad,blackBad,alphaBad,maxDelta);Hdr6Log(b);return pass;
    }
    bool Validate(IDirect3DDevice9* dev,IDirect3DSurface9* real){
        ComPtr<IDirect3DSurface9> pattern,out;
        if(!Result("synthetic P010 surface",dev->CreateOffscreenPlainSurface(allocatedW,allocatedH,desc.Format,D3DPOOL_DEFAULT,pattern.GetAddressOf(),nullptr))||
           !Result("RGB10 test target",dev->CreateRenderTarget(width,height,D3DFMT_A2R10G10B10,D3DMULTISAMPLE_NONE,0,FALSE,out.GetAddressOf(),nullptr)))return false;
        D3DLOCKED_RECT l{};if(!Result("synthetic P010 lock",pattern->LockRect(&l,nullptr,0)))return false;
        const bool valid=l.pBits&&l.Pitch>=static_cast<INT>(allocatedW*2)&&!(l.Pitch&1);
        if(valid){
            BYTE* base=static_cast<BYTE*>(l.pBits);
            for(UINT y=0;y<allocatedH;++y){auto* row=reinterpret_cast<uint16_t*>(base+size_t(y)*l.Pitch);
                for(UINT x=0;x<allocatedW;++x){const UINT v=y<height/2?(x%1024):((x*7+y*13)%1024);row[x]=static_cast<uint16_t>(v<<6);}}
            BYTE* uvbase=base+size_t(allocatedH)*l.Pitch;
            for(UINT y=0;y<allocatedH/2;++y){auto* row=reinterpret_cast<uint16_t*>(uvbase+size_t(y)*l.Pitch);
                for(UINT x=0;x<allocatedW/2;++x){const bool grey=2*y<height/2;row[2*x]=static_cast<uint16_t>((grey?512:64+((x/8*97+y/8*43)%897))<<6);row[2*x+1]=static_cast<uint16_t>((grey?512:64+((x/8*31+y/8*113)%897))<<6);}}
        }
        const HRESULT unlock=pattern->UnlockRect();if(!valid||FAILED(unlock))return false;
        // Test both reference surfaces. No activation on partial/near-black mismatch.
        if(!Result("synthetic VideoProcessBlt",Blit(pattern.Get(),out.Get(),0,416667))||!Compare(dev,pattern.Get(),out.Get(),"synthetic"))return false;
        if(!Result("native VideoProcessBlt",Blit(real,out.Get(),0,416667))||!Compare(dev,real,out.Get(),"native"))return false;
        return true;
    }
    bool Init(IDirect3DDevice9* dev,IDirect3DSurface9* src,UINT w,UINT h,UINT c,bool sdr,REFERENCE_TIME duration){
        D3DSURFACE_DESC d{};if(FAILED(src->GetDesc(&d)))return false;
        width=w;height=h;chroma=c;sdr709=sdr;allocatedW=d.Width;allocatedH=d.Height;
        // The module is process-lifetime, as the COM processor may outlive this call.
        static HMODULE dll=LoadLibraryExW(L"dxva2.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        using CreateFn=HRESULT (WINAPI*)(IDirect3DDevice9*,REFIID,void**);
        const auto create=dll?reinterpret_cast<CreateFn>(GetProcAddress(dll,"DXVA2CreateVideoService")):nullptr;
        ComPtr<IDirectXVideoProcessorService> service;
        if(!create||!Result("create service",create(dev,IID_PPV_ARGS(service.GetAddressOf()))))return false;
        desc.SampleWidth=w;desc.SampleHeight=h;desc.Format=d.Format;
        desc.SampleFormat.SampleFormat=DXVA2_SampleProgressiveFrame;
        desc.SampleFormat.VideoChromaSubsampling=c==1?DXVA2_VideoChromaSubsampling_MPEG2:c==2?DXVA2_VideoChromaSubsampling_MPEG1:c==3?DXVA2_VideoChromaSubsampling_Cosited:DXVA2_VideoChromaSubsampling_Unknown;
        desc.SampleFormat.NominalRange=DXVA2_NominalRange_16_235;
        // Values 4/9/15 are Media Foundation's BT2020/PQ values; only an exact test can accept this experimental legacy-driver use.
        desc.SampleFormat.VideoTransferMatrix=sdr?1u:4u;desc.SampleFormat.VideoPrimaries=sdr?2u:9u;desc.SampleFormat.VideoTransferFunction=sdr?5u:15u;
        desc.InputSampleFreq.Numerator=duration>0&&duration<=10000000?10000000u:24u;
        desc.InputSampleFreq.Denominator=duration>0&&duration<=10000000?static_cast<UINT>(duration):1u;desc.OutputFrameFreq=desc.InputSampleFreq;
        UINT count=0;GUID* guids=nullptr;
        const HRESULT get=service->GetVideoProcessorDeviceGuids(&desc,&count,&guids);
        if(!Result("enumerate processors",get)){CoTaskMemFree(guids);return false;}
        UINT tested=0;
        for(UINT i=0;i<count&&tested<2;++i){
            DXVA2_VideoProcessorCaps caps{};
            if(FAILED(service->GetVideoProcessorCaps(guids[i],&desc,D3DFMT_A2R10G10B10,&caps))||
               !(caps.DeviceCaps&DXVA2_VPDev_HardwareDevice)||caps.NumForwardRefSamples||caps.NumBackwardRefSamples||
               !(caps.VideoProcessorOperations&(DXVA2_VideoProcess_YUV2RGB|DXVA2_VideoProcess_YUV2RGBExtended)))continue;
            if(!Result("create hardware RGB10 processor",service->CreateVideoProcessor(guids[i],&desc,D3DFMT_A2R10G10B10,0,processor.ReleaseAndGetAddressOf())))continue;
            ++tested;
            if(Validate(dev,src)){CoTaskMemFree(guids);return true;}
            processor.Reset();
        }
        CoTaskMemFree(guids);return false;
    }
};

enum class Hdr6GUse { Free, Writing, GpuPending, GpuDiscard, Ready, Reading, Pending, Dead };
struct Hdr6GSlot {
    ComPtr<IDirect3DTexture9> texture9;
    ComPtr<IDirect3DSurface9> surface9;
    ComPtr<IDirect3DQuery9> fence9;
    ComPtr<ID3D11Texture2D> texture11;
    ComPtr<ID3D11RenderTargetView> directRTV;
    ComPtr<ID3D11Query> writeFence;
    ComPtr<IDirect3DSurface9> gpuTarget9;
    ComPtr<IDirect3DQuery9> gpuWrite9;
    bool gpuProduced=false;
    Hdr6GUse use=Hdr6GUse::Free;
    REFERENCE_TIME pts=0;
    LONG segment=0;
};
struct Hdr6GState {
    Hdr6FState shader;
    Hdr6H5Gpu9 gpu9;
    bool gpu9Active=false,cpuResources=false;
    UINT gpuFrames=0,cpuFrames=0;
    double gpuSubmitSum=0; // includes D3D9 completion wait
    ComPtr<IDirect3DDevice9> device9;
    ComPtr<ID3D11Query> fence11;
    Hdr6GSlot slots[hdr6gSlots];
    SRWLOCK queue=SRWLOCK_INIT;
    SRWLOCK producer=SRWLOCK_INIT;
    SRWLOCK contextLock=SRWLOCK_INIT; // serialize immediate-context calls across producer and mixer
    bool asyncFence=false;
    bool hybridWarmup=false;
    static constexpr UINT warmupFrames=24;
    LONG warmupSegment=0;
    UINT warmupDone=0;
    bool warmupSegmentValid=false;
    UINT late=0, busy=0, queryErrors=0; // queue lock protects counters
    volatile LONG initialized=0;
    bool failed=false;
    UINT produced=0, matched=0, misses=0, full=0, stale=0;
    UINT destinationMismatch=0;
    UINT highWater=0; // producer-owned; observed occupied slots after fence polling
    bool directTarget=false;
    double sumLock=0, sumUpload=0, sumWait=0, maxWait=0;
    UINT converted=0;
    double totalMs=0, maxMs=0;
    bool Init(IDirect3DSurface9* source,REFERENCE_TIME duration) {
        if(!shader.Init(source))return false;
        if(!Hdr6FState::Result("6G GetDevice",source->GetDevice(device9.GetAddressOf())))return false;
        wchar_t asyncFlag[2]{};
        asyncFence=GetEnvironmentVariableW(L"SYNC_HDR6G4_ASYNC",asyncFlag,_countof(asyncFlag))==1&&asyncFlag[0]==L'1';
        wchar_t warmupFlag[2]{};
        hybridWarmup=asyncFence&&GetEnvironmentVariableW(L"SYNC_HDR6G5_WARMUP",warmupFlag,_countof(warmupFlag))==1&&warmupFlag[0]==L'1';
        if(hybridWarmup)Hdr6Log("Stage 6G5 hybrid warmup: first 24 successful frames per segment synchronous\r\n");
        for(auto& s:slots)if(!Hdr6FState::Result("6G D3D9 event",device9->CreateQuery(D3DQUERYTYPE_EVENT,s.fence9.GetAddressOf())))return false;
        if(Hdr6H5Gpu9::Enabled()){
            gpu9Active=gpu9.Init(device9.Get(),source,shader.width,shader.height,shader.chroma,shader.sdr709,duration);
            if(gpu9Active){
                for(auto& s:slots){
                    if(!Hdr6H5Gpu9::Result("RGB10 GPU slot",device9->CreateRenderTarget(shader.width,shader.height,D3DFMT_A2R10G10B10,D3DMULTISAMPLE_NONE,0,FALSE,s.gpuTarget9.GetAddressOf(),nullptr))||
                       !Hdr6H5Gpu9::Result("GPU slot event",device9->CreateQuery(D3DQUERYTYPE_EVENT,s.gpuWrite9.GetAddressOf()))){gpu9Active=false;break;}
                }
                if(!gpu9Active)for(auto& s:slots){s.gpuTarget9.Reset();s.gpuWrite9.Reset();}
            }
            Hdr6Log(gpu9Active?"Stage 6H5 GPU9 ACTIVE; validated hardware conversion; synchronous D3D9 event; no per-frame CPU upload\r\n":"Stage 6H5 GPU9 rejected; using unchanged Hybrid path\r\n");
        }
        if(!gpu9Active&&!EnsureCpuResources())return false;
        if(!gpu9Active)Hdr6Log(asyncFence?"Stage 6G4 ASYNC_FENCE active; no producer completion loop\r\n":"Stage 6G4 synchronous reference\r\n");
        InterlockedExchange(&initialized,1);
        char b[180]{};StringCchPrintfA(b,_countof(b),"Stage 6H initialized %ux%u, 32 RGB10 slots, chromaMode=%u; exact PTS matching\r\n",shader.width,shader.height,shader.chroma);Hdr6Log(b);return true;
    }
    bool EnsureCpuResources(){
        if(cpuResources)return true;
        D3D11_QUERY_DESC q{};q.Query=D3D11_QUERY_EVENT;
        if(!Hdr6FState::Result("6G D3D11 event",shader.dev->CreateQuery(&q,fence11.GetAddressOf())))return false;
        for(auto& s:slots){
            HANDLE handle=nullptr;
            HRESULT hr=device9->CreateTexture(shader.width,shader.height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A2B10G10R10,D3DPOOL_DEFAULT,s.texture9.GetAddressOf(),&handle);
            if(FAILED(hr)||!handle){Hdr6FState::Result("6G shared RGB10 CreateTexture",FAILED(hr)?hr:E_FAIL);return false;}
            if(!Hdr6FState::Result("6G shared surface",s.texture9->GetSurfaceLevel(0,s.surface9.GetAddressOf()))||
               !Hdr6FState::Result("6G OpenSharedResource",shader.dev->OpenSharedResource(handle,IID_PPV_ARGS(s.texture11.GetAddressOf()))))return false;
            if(asyncFence&&!Hdr6FState::Result("6G4 per-slot write fence",shader.dev->CreateQuery(&q,s.writeFence.GetAddressOf())))return false;
            D3D11_TEXTURE2D_DESC d{};s.texture11->GetDesc(&d);
            if(d.Width!=shader.width||d.Height!=shader.height||d.Format!=DXGI_FORMAT_R10G10B10A2_UNORM)return false;
        }
        wchar_t flag[2]{};
        directTarget=GetEnvironmentVariableW(L"SYNC_HDR6G3_RTV",flag,_countof(flag))==1&&flag[0]==L'1';
        if(directTarget){
            for(auto& s:slots){
                HRESULT hr=shader.dev->CreateRenderTargetView(s.texture11.Get(),nullptr,s.directRTV.GetAddressOf());
                if(FAILED(hr)){Hdr6FState::Result("6G3 shared RTV",hr);directTarget=false;break;}
            }
            if(!directTarget)for(auto& s:slots)s.directRTV.Reset();
        }
        Hdr6Log(directTarget?"Stage 6G3 DIRECT_RTV active; no intermediate CopyResource\r\n":"Stage 6G3 COPY_TARGET active (reference or RTV unsupported)\r\n");
        cpuResources=true;return true;
    }
    bool ConvertGpu9(IDirect3DSurface9* source,const D3DSURFACE_DESC& d,Hdr6GSlot& slot,REFERENCE_TIME pts,REFERENCE_TIME stop){
        if(d.Width!=gpu9.allocatedW||d.Height!=gpu9.allocatedH)return false;
        if(!slot.gpuTarget9&&!Hdr6H5Gpu9::Result("live RGB10 target",device9->CreateRenderTarget(shader.width,shader.height,D3DFMT_A2R10G10B10,D3DMULTISAMPLE_NONE,0,FALSE,slot.gpuTarget9.GetAddressOf(),nullptr)))return false;
        if(!slot.gpuWrite9&&!Hdr6H5Gpu9::Result("live write query",device9->CreateQuery(D3DQUERYTYPE_EVENT,slot.gpuWrite9.GetAddressOf())))return false;
        // Wait on the producer, never on the render thread. Keep the decoder sample
        // alive via the caller until this finishes, without pinning allocator samples
        // across graph flush/disconnect. On failure the existing CPU LockRect path
        // synchronizes source access before the sample is returned to EVR.
        const auto start=Hdr6FState::Now();
        const HRESULT blit=gpu9.Blit(source,slot.gpuTarget9.Get(),pts,stop);
        if(FAILED(blit)){Hdr6H5Gpu9::Result("live blit",blit);return false;}
        HRESULT hr=slot.gpuWrite9->Issue(D3DISSUE_END);
        if(FAILED(hr)){Hdr6H5Gpu9::Result("live write fence",hr);return false;}
        const ULONGLONG deadline=GetTickCount64()+100;
        while((hr=slot.gpuWrite9->GetData(nullptr,0,D3DGETDATA_FLUSH))==S_FALSE){
            if(GetTickCount64()>=deadline){Hdr6Log("Stage 6H5 GPU9 write fence timeout\r\n");return false;}
            Sleep(0);
        }
        if(hr!=S_OK){Hdr6H5Gpu9::Result("live write completion",hr);return false;}
        slot.gpuProduced=true;++gpuFrames;gpuSubmitSum+=shader.Ms(start);
        if(gpuFrames==1||gpuFrames%240==0){char b[240]{};StringCchPrintfA(b,_countof(b),"Stage 6H5 GPU9 frames=%u cpuFrames=%u blitAndFenceMeanMs=%.3f; no LockRect/upload\r\n",gpuFrames,cpuFrames,gpuSubmitSum/gpuFrames);Hdr6Log(b);}
        return true;
    }
    // Caller owns queue lock. Context lock must never be held while acquiring queue.
    // Poll only; never access an unfinished shared texture from D3D9.
    void PollWrite(Hdr6GSlot& s){
        if(s.use!=Hdr6GUse::GpuPending&&s.use!=Hdr6GUse::GpuDiscard)return;
        const HRESULT hr=shader.ctx->GetData(s.writeFence.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_OK)s.use=s.use==Hdr6GUse::GpuDiscard?Hdr6GUse::Free:Hdr6GUse::Ready;
        else if(hr!=S_FALSE){s.use=Hdr6GUse::Dead;++queryErrors;}
    }
    Hdr6GSlot* Reserve(LONG segment){
        AcquireSRWLockExclusive(&queue);
        Hdr6GSlot* out=nullptr;
        // Producer has completed its previous submission. No wait for GPU completion.
        if(asyncFence){
            AcquireSRWLockExclusive(&contextLock);
            for(auto& s:slots){
                if(s.use==Hdr6GUse::GpuPending&&s.segment!=segment){s.use=Hdr6GUse::GpuDiscard;++stale;}
                PollWrite(s);
            }
            ReleaseSRWLockExclusive(&contextLock);
        }
        for(auto& s:slots){
            if(s.use==Hdr6GUse::Ready&&s.segment!=segment){s.use=Hdr6GUse::Free;++stale;}
            if(s.use==Hdr6GUse::Pending){const HRESULT hr=s.fence9->GetData(nullptr,0,D3DGETDATA_FLUSH);if(hr==S_OK)s.use=Hdr6GUse::Free;else if(FAILED(hr))s.use=Hdr6GUse::Dead;}
            if(!out&&s.use==Hdr6GUse::Free){out=&s;s.use=Hdr6GUse::Writing;s.gpuProduced=false;}
        }
        if(!out)++full;
        UINT ready=0, pending=0, reading=0, writing=0, dead=0;
        for(const auto& s:slots){
            switch(s.use){
                case Hdr6GUse::Ready: ++ready; break;
                case Hdr6GUse::GpuPending: case Hdr6GUse::GpuDiscard: case Hdr6GUse::Pending: ++pending; break;
                case Hdr6GUse::Reading: ++reading; break;
                case Hdr6GUse::Writing: ++writing; break;
                case Hdr6GUse::Dead: ++dead; break;
                default: break;
            }
        }
        const UINT occupied=ready+pending+reading+writing+dead;
        const bool newHigh=occupied>highWater;
        if(newHigh)highWater=occupied;
        ReleaseSRWLockExclusive(&queue);
        if(newHigh||!out){char b[240]{};StringCchPrintfA(b,_countof(b),"Stage 6G2 queue occupied=%u/%u highWater=%u ready=%u pending=%u reading=%u writing=%u dead=%u full=%u\r\n",occupied,hdr6gSlots,highWater,ready,pending,reading,writing,dead,full);Hdr6Log(b);}
        return out;
    }
    void Finish(Hdr6GSlot& s,Hdr6GUse use,REFERENCE_TIME pts,LONG segment){
        AcquireSRWLockExclusive(&queue);s.pts=pts;s.segment=segment;s.use=use;ReleaseSRWLockExclusive(&queue);
    }
    bool Convert(IDirect3DSurface9* source,const D3DSURFACE_DESC& d,Hdr6GSlot& slot,bool waitForCompletion,REFERENCE_TIME pts,REFERENCE_TIME stop,const BYTE* packed=nullptr,double captureMs=0){
        if(gpu9Active&&!packed){
            if(ConvertGpu9(source,d,slot,pts,stop))return true;
            gpu9Active=false;Hdr6Log("Stage 6H5 GPU9 live failure; switching to unchanged Hybrid path\r\n");
        }
        if(!EnsureCpuResources())return false;
        ++cpuFrames;
        const auto lockStart=Hdr6FState::Now();
        D3DLOCKED_RECT lr{};HRESULT hr=S_OK;
        // The 7C worker never accesses an EVR/decoder surface: packed P010 is private CPU memory.
        if(!packed){
            hr=source?source->LockRect(&lr,nullptr,D3DLOCK_READONLY):E_POINTER;
            if(FAILED(hr)){Hdr6FState::Result("6G LockRect",hr);return false;}
        }
        const double lockMs=packed?captureMs:shader.Ms(lockStart);
        const auto uploadStart=Hdr6FState::Now();
        struct ContextGuard { SRWLOCK* p; ~ContextGuard(){if(p)ReleaseSRWLockExclusive(p);} } contextGuard{asyncFence?&contextLock:nullptr};
        if(contextGuard.p)AcquireSRWLockExclusive(contextGuard.p);
        const bool valid=packed||(lr.pBits&&lr.Pitch>=static_cast<INT>(d.Width*2)&&!(lr.Pitch&1));
        auto* c=shader.ctx.Get();
        if(valid){
            const auto* ptr=packed?packed:static_cast<const BYTE*>(lr.pBits);
            const UINT pitch=packed?shader.width*2:static_cast<UINT>(lr.Pitch);
            const UINT planeHeight=packed?shader.height:d.Height;
            c->UpdateSubresource(shader.y.Get(),0,nullptr,ptr,pitch,0);
            c->UpdateSubresource(shader.uv.Get(),0,nullptr,ptr+size_t(planeHeight)*pitch,pitch,0);
        }
        if(!packed)hr=source->UnlockRect();
        if(FAILED(hr)||!valid){Hdr6FState::Result("6G UnlockRect or layout",FAILED(hr)?hr:E_INVALIDARG);return false;}
        const double uploadMs=shader.Ms(uploadStart);
        D3D11_VIEWPORT vp{0,0,float(shader.width),float(shader.height),0,1};c->RSSetViewports(1,&vp);c->RSSetState(shader.rs.Get());c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(shader.vs.Get(),nullptr,0);c->PSSetShader(shader.ps.Get(),nullptr,0);
        ID3D11ShaderResourceView* views[]={shader.yv.Get(),shader.uvv.Get()};c->PSSetShaderResources(0,2,views);
        ID3D11RenderTargetView* target=directTarget?slot.directRTV.Get():shader.rtv.Get();c->OMSetRenderTargets(1,&target,nullptr);c->Draw(3,0);
        c->OMSetRenderTargets(0,nullptr,nullptr);ID3D11ShaderResourceView* clear[2]={};c->PSSetShaderResources(0,2,clear);
        if(!directTarget)c->CopyResource(slot.texture11.Get(),shader.target.Get());
        const auto waitStart=Hdr6FState::Now();
        ID3D11Query* completion=asyncFence?slot.writeFence.Get():fence11.Get();
        c->End(completion);c->Flush();
        if(waitForCompletion){
            const ULONGLONG start=GetTickCount64();
            while((hr=c->GetData(completion,nullptr,0,0))==S_FALSE){if(GetTickCount64()-start>100)return false;Sleep(0);}
            if(hr!=S_OK)return false;
        }
        if(FAILED(shader.dev->GetDeviceRemovedReason()))return false;
        const double waitMs=shader.Ms(waitStart);
        sumLock+=lockMs;sumUpload+=uploadMs;sumWait+=waitMs;if(waitMs>maxWait)maxWait=waitMs;
        ++converted;
        if(converted%(SyncHdr6HGeneral()?240u:120u)==0){char line[256]{};StringCchPrintfA(line,_countof(line),"Stage 6G4 producer async=%u n=%u lockMean=%.3f uploadUnlockMean=%.3f fenceSubmitOrWaitMean=%.3f fenceMax=%.3f ms\r\n",asyncFence?1u:0u,converted,sumLock/converted,sumUpload/converted,sumWait/converted,maxWait);Hdr6Log(line);}
        return true;
    }
};
std::shared_ptr<Hdr6GState> hdr6gState;
struct Hdr6HFormat {
    UINT w=0,h=0,chroma=0;
    bool valid=false,sdr709=false;
    bool operator==(const Hdr6HFormat& o) const {return w==o.w&&h==o.h&&chroma==o.chroma&&valid==o.valid&&sdr709==o.sdr709;}
};
// Only the upstream Receive thread reads/writes this format cache. Graph teardown
// happens after worker shutdown; the segment counter also invalidates the cache.
Hdr6HFormat hdr6hFormat;
LONG hdr6hFormatSegment=-1;
UINT hdr6hTypeAttempts=0;
bool Hdr6H4SDR709Enabled(){
    wchar_t flag[2]{},precision[2]{};
    return GetEnvironmentVariableW(L"SYNC_HDR6H4_SDR_709",flag,_countof(flag))==1&&flag[0]==L'1'&&
        GetEnvironmentVariableW(L"SYNC_HDR6H3_SDR_FP16",precision,_countof(precision))==1&&precision[0]==L'1';
}
Hdr6HFormat Hdr6HParse(const AM_MEDIA_TYPE& mt){
    Hdr6HFormat f;
    if(mt.majortype!=MEDIATYPE_Video||mt.subtype!=MEDIASUBTYPE_P010||!mt.pbFormat||
       (mt.formattype!=FORMAT_VideoInfo2&&mt.formattype!=FORMAT_MPEG2_VIDEO)||mt.cbFormat<sizeof(VIDEOINFOHEADER2))return f;
    const auto& v=*reinterpret_cast<const VIDEOINFOHEADER2*>(mt.pbFormat);
    if(!(v.dwControlFlags&AMCONTROL_COLORINFO_PRESENT)||(v.dwInterlaceFlags&AMINTERLACE_IsInterlaced))return f;
    DXVA2_ExtendedFormat x{};x.value=v.dwControlFlags;
    const bool pq=x.VideoTransferFunction==MFVideoTransFunc_2084&&x.VideoPrimaries==MFVideoPrimaries_BT2020&&
        x.VideoTransferMatrix==MFVideoTransferMatrix_BT2020_10;
    const bool sdr709=Hdr6H4SDR709Enabled()&&x.VideoTransferFunction==MFVideoTransFunc_709&&
        x.VideoPrimaries==MFVideoPrimaries_BT709&&x.VideoTransferMatrix==MFVideoTransferMatrix_BT709;
    if((!pq&&!sdr709)||x.NominalRange!=DXVA2_NominalRange_16_235)return f;
    const LONG bw=v.bmiHeader.biWidth,bh=v.bmiHeader.biHeight;
    if(bw<=0||bh==0||bh==LONG_MIN)return f;
    const LONG ah=bh<0?-bh:bh;
    LONG w=bw,h=ah;
    if(v.rcSource.right>v.rcSource.left&&v.rcSource.bottom>v.rcSource.top){
        if(v.rcSource.left||v.rcSource.top)return f; // non-zero crop is not supported
        w=v.rcSource.right;h=v.rcSource.bottom;
    }
    if(w<2||h<2||w>4096||h>2304||w>bw||h>ah||(w&1)||(h&1))return f;
    f.w=static_cast<UINT>(w);f.h=static_cast<UINT>(h);f.valid=true;f.sdr709=sdr709;
    const UINT c=x.VideoChromaSubsampling;
    if(c==DXVA2_VideoChromaSubsampling_Cosited)f.chroma=3;
    else if(c==DXVA2_VideoChromaSubsampling_MPEG1)f.chroma=2;
    else if(c==DXVA2_VideoChromaSubsampling_MPEG2)f.chroma=1;
    else f.chroma=0; // unspecified/other siting: keep validated legacy nearest, log explicitly
    wchar_t flag[2]{};if(GetEnvironmentVariableW(L"SYNC_HDR6H_NEAREST",flag,_countof(flag))==1&&flag[0]==L'1')f.chroma=0;
    return f;
}
// Legacy untagged video and conventional Rec.709-family transfers are SDR.
// Do not label explicit PQ, HLG, log or wide-gamut input as Rec.709.
bool Hdr6HIsConventionalSDR(const AM_MEDIA_TYPE& mt){
    if(mt.majortype!=MEDIATYPE_Video||!mt.pbFormat)return false;
    if(mt.formattype==FORMAT_VideoInfo)return mt.cbFormat>=sizeof(VIDEOINFOHEADER);
    if((mt.formattype!=FORMAT_VideoInfo2&&mt.formattype!=FORMAT_MPEG2_VIDEO)||mt.cbFormat<sizeof(VIDEOINFOHEADER2))return false;
    const auto& v=*reinterpret_cast<const VIDEOINFOHEADER2*>(mt.pbFormat);
    if(!(v.dwControlFlags&AMCONTROL_COLORINFO_PRESENT))return true;
    DXVA2_ExtendedFormat x{};x.value=v.dwControlFlags;
    const UINT t=x.VideoTransferFunction;
    // Unknown transfer follows the conventional SDR default; known wide gamut is excluded.
    return (t==MFVideoTransFunc_Unknown||t==MFVideoTransFunc_709||t==MFVideoTransFunc_sRGB||t==MFVideoTransFunc_22||t==MFVideoTransFunc_240M)
        && x.VideoPrimaries<MFVideoPrimaries_BT2020;
}
void Hdr6HUpdateFormat(IPin* pin,IMediaSample* sample,LONG segment){
    AM_MEDIA_TYPE* changed=nullptr;
    const HRESULT typeHr=sample->GetMediaType(&changed);
    if(hdr6hFormatSegment!=segment)hdr6hTypeAttempts=0;
    if(typeHr!=S_OK&&hdr6hFormatSegment==segment&&(hdr6hFormat.valid||hdr6hTypeAttempts>=8)){if(changed)DeleteMediaType(changed);return;}
    ++hdr6hTypeAttempts;
    CMediaType connected;
    Hdr6HFormat next;
    const AM_MEDIA_TYPE* mt=nullptr;
    if(typeHr==S_OK&&changed)mt=changed;
    else if(SUCCEEDED(pin->ConnectionMediaType(&connected)))mt=&connected;
    if(mt)next=Hdr6HParse(*mt);
    const bool conventionalSDR=mt&&Hdr6HIsConventionalSDR(*mt);
    if(mt&&mt->pbFormat&&(mt->formattype==FORMAT_VideoInfo2||mt->formattype==FORMAT_MPEG2_VIDEO)&&mt->cbFormat>=sizeof(VIDEOINFOHEADER2)&&
       (hdr6hTypeAttempts==1||typeHr==S_OK||next.valid!=hdr6hFormat.valid)){
        const auto& v=*reinterpret_cast<const VIDEOINFOHEADER2*>(mt->pbFormat);DXVA2_ExtendedFormat x{};x.value=v.dwControlFlags;
        char line[280]{};StringCchPrintfA(line,_countof(line),"Stage 6H input type subtype=%08lX size=%ldx%ld flags=%08lX transfer=%u primaries=%u matrix=%u range=%u chroma=%u interlace=%08lX\r\n",static_cast<unsigned long>(mt->subtype.Data1),v.bmiHeader.biWidth,v.bmiHeader.biHeight,static_cast<unsigned long>(v.dwControlFlags),x.VideoTransferFunction,x.VideoPrimaries,x.VideoTransferMatrix,x.NominalRange,x.VideoChromaSubsampling,static_cast<unsigned long>(v.dwInterlaceFlags));Hdr6Log(line);
    }
    if(changed)DeleteMediaType(changed);
    const bool different=!(hdr6hFormat==next);
    if((different||typeHr==S_OK)&&hdr6hFormatSegment!=-1){
        if(different)InterlockedExchange(&g_hdr6hPQ,0);
        InterlockedIncrement(&g_hdr6gSegment);
        segment=InterlockedCompareExchange(&g_hdr6gSegment,0,0);
        SyncHdr6AReset();
        if(different)std::atomic_store(&hdr6gState,std::shared_ptr<Hdr6GState>{});
    }
    const bool logGate=different||typeHr==S_OK||hdr6hFormatSegment!=segment||hdr6hTypeAttempts==1;
    hdr6hFormat=next;hdr6hFormatSegment=segment;
    if(!next.valid||next.sdr709)InterlockedExchange(&g_hdr6hPQ,0);
    InterlockedExchange(&g_hdr6hSDR,conventionalSDR?1:0);
    if(!logGate)return;
    char line[240]{};StringCchPrintfA(line,_countof(line),"Stage 6H input gate: %s %ux%u chromaMode=%u segment=%ld\r\n",next.valid?(next.sdr709?"P010 SDR BT709 limited candidate (6H4)":"P010 PQ BT2020 limited candidate"):"original renderer (SDR or unsupported input)",next.w,next.h,next.chroma,segment);Hdr6Log(line);
}
struct Hdr6GUnlock { SRWLOCK* p;~Hdr6GUnlock(){ReleaseSRWLockExclusive(p);} };
}
bool SyncHdr7BParseType(const AM_MEDIA_TYPE& mt, UINT& w, UINT& h, UINT& chroma, bool& sdr) {
    const auto f=Hdr6HParse(mt); w=f.w;h=f.h;chroma=f.chroma;sdr=f.sdr709;return f.valid;
}
bool SyncHdr6GEnabled(){static const bool on=[](){wchar_t f[2]{};return GetEnvironmentVariableW(L"SYNC_HDR6G_LIVE",f,_countof(f))==1&&f[0]==L'1';}();return on;}
// Stage 7C deliberately uses the original EVR graph, mixer and correlated clock.
// Only pixel correction is offloaded. Copy P010 while on the original Receive thread.
bool SyncHdr7CParallelEnabled(){
    static const bool on=[](){wchar_t f[2]{};return GetEnvironmentVariableW(L"SYNC_HDR7C_PARALLEL",f,_countof(f))==1&&f[0]==L'1';}();
    return on&&SyncHdr6GEnabled()&&SyncHdr6HGeneral();
}
static std::atomic<bool> hdr7cExpected{false};
bool SyncHdr7CRequiresCorrection(){return SyncHdr7CParallelEnabled()&&hdr7cExpected.load()&&!InterlockedCompareExchange(&g_hdr6hFlushing,0,0);}

static void Hdr7CConvertFrame(const std::shared_ptr<Hdr6GState>& state,IDirect3DSurface9* source,const D3DSURFACE_DESC& d,REFERENCE_TIME pts,REFERENCE_TIME stop,LONG segment,const BYTE* packed=nullptr,double captureMs=0){
    auto& st=*state;AcquireSRWLockExclusive(&st.producer);Hdr6GUnlock unlock{&st.producer};
    if(st.failed)return;
    if(segment!=InterlockedCompareExchange(&g_hdr6gSegment,0,0)||InterlockedCompareExchange(&g_hdr6hFlushing,0,0))return;
    auto* slot=st.Reserve(segment);if(!slot){char b[180]{};StringCchPrintfA(b,_countof(b),"Stage 6G POOL FULL PTS=%lld count=%u; original mixer fallback\r\n",pts,st.full);Hdr6Log(b);return;}
    if(!st.warmupSegmentValid||st.warmupSegment!=segment){
        st.warmupSegment=segment;st.warmupDone=0;st.warmupSegmentValid=true;
    }
    const bool warmup=st.hybridWarmup&&st.warmupDone<Hdr6GState::warmupFrames;
    const bool waitForCompletion=!st.asyncFence||warmup;
    const auto t=Hdr6FState::Now();
    if(!st.Convert(source,d,*slot,waitForCompletion,pts,stop,packed,captureMs)){st.Finish(*slot,Hdr6GUse::Dead,pts,segment);Hdr6Log("Stage 6G ABORT: conversion or GPU fence failed\r\n");st.failed=true;return;}
    const double ms=st.shader.Ms(t)+captureMs;st.totalMs+=ms;if(ms>st.maxMs)st.maxMs=ms;++st.produced;
    st.Finish(*slot,(slot->gpuProduced||waitForCompletion)?Hdr6GUse::Ready:Hdr6GUse::GpuPending,pts,segment);
    if(SyncHdr6HGeneral()&&segment==InterlockedCompareExchange(&g_hdr6gSegment,0,0)&&!InterlockedCompareExchange(&g_hdr6hFlushing,0,0))InterlockedExchange(&g_hdr6hPQ,st.shader.sdr709?0:1);
    if(!slot->gpuProduced&&warmup&&++st.warmupDone==Hdr6GState::warmupFrames){
        char b[180]{};StringCchPrintfA(b,_countof(b),"Stage 6G5 warmup complete segment=%ld PTS=%lld frames=%u; switching to async\r\n",segment,pts,st.warmupDone);Hdr6Log(b);
    }
    if(st.produced<=8||st.produced%(SyncHdr6HGeneral()?240u:30u)==0){char b[240]{};StringCchPrintfA(b,_countof(b),"Stage 6G produced=%u PTS=%lld segment=%ld meanMs=%.3f maxMs=%.3f poolFull=%u\r\n",st.produced,pts,segment,st.totalMs/st.produced,st.maxMs,st.full);Hdr6Log(b);}
}
// Bounded parallel queue. No graph calls from the worker, no queue lock during GPU work.
namespace {
struct Hdr7CJob {
    std::shared_ptr<Hdr6GState> state;
    std::unique_ptr<BYTE[]> pixels;
    size_t pixelBytes=0;
    double captureMs=0;
    D3DSURFACE_DESC desc{};
    REFERENCE_TIME pts=0,stop=0;
    LONG segment=0;
};
struct Hdr7CWorker {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<std::shared_ptr<Hdr7CJob>> queued;
    std::shared_ptr<Hdr7CJob> running;
    struct CachedBuffer {std::unique_ptr<BYTE[]> pixels;size_t size=0;} cache[5];
    std::thread thread;
    bool stopping=false;
    unsigned submitted=0,finished=0,skipped=0,queueTimeout=0,waits=0,waitTimeout=0,highWater=0;
    double waitSum=0,waitMax=0;
    std::atomic<LONG> firstSegment{-1};
    static bool Current(LONG segment){return segment==InterlockedCompareExchange(&g_hdr6gSegment,0,0)&&!InterlockedCompareExchange(&g_hdr6hFlushing,0,0);}
    std::unique_ptr<BYTE[]> TakeBuffer(size_t size){
        {
            std::lock_guard<std::mutex> lock(mutex);
            for(auto& b:cache)if(b.pixels&&b.size==size){b.size=0;return std::move(b.pixels);}
        }
        return std::unique_ptr<BYTE[]>(new BYTE[size]);
    }
    // Caller holds mutex. Keep a bounded reuse pool, not an allocation per frame.
    void Recycle(Hdr7CJob& job){
        for(auto& b:cache)if(!b.pixels||b.size!=job.pixelBytes){b.pixels=std::move(job.pixels);b.size=job.pixelBytes;return;}
        job.pixels.reset();
    }
    void Run(){
        const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        for(;;){
            std::shared_ptr<Hdr7CJob> job;
            bool cancel=false;
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock,[&]{return stopping||!queued.empty();});
                if(queued.empty()&&stopping)break;
                job=queued.front();queued.pop_front();running=job;cancel=stopping;
            }
            const bool valid=!cancel&&SUCCEEDED(com)&&Current(job->segment);
            if(valid){
                try{Hdr7CConvertFrame(job->state,nullptr,job->desc,job->pts,job->stop,job->segment,job->pixels.get(),job->captureMs);}
                catch(...){Hdr6Log("Stage 7C ERROR worker conversion exception\r\n");}
            }
            job->state.reset();
            {
                std::lock_guard<std::mutex> lock(mutex);
                Recycle(*job);
                if(valid)++finished;else ++skipped;
                running.reset();
            }
            cv.notify_all();
        }
        if(SUCCEEDED(com))CoUninitialize();
    }
    bool Submit(const std::shared_ptr<Hdr7CJob>& job){
        std::unique_lock<std::mutex> lock(mutex);
        if(!thread.joinable()){
            try{thread=std::thread([this]{Run();});}
            catch(...){Hdr6Log("Stage 7C ERROR cannot create worker\r\n");return false;}
            Hdr6Log("Stage 7C parallel EVR correction worker started; bounded four private P010 buffers\r\n");
        }
        if(!cv.wait_for(lock,std::chrono::milliseconds(100),[&]{return stopping||!Current(job->segment)||queued.size()+(running?1:0)<4;})){
            ++queueTimeout;Hdr6Log("Stage 7C ERROR producer queue timeout\r\n");return false;
        }
        if(stopping||!Current(job->segment))return false;
        queued.push_back(job);++submitted;
        const unsigned occupancy=static_cast<unsigned>(queued.size()+(running?1:0));
        highWater=(std::max)(highWater,occupancy);
        lock.unlock();cv.notify_all();return true;
    }
    bool Wait(REFERENCE_TIME pts,LONG segment){
        std::unique_lock<std::mutex> lock(mutex);
        auto pending=[&]{
            if(running&&running->pts==pts&&running->segment==segment)return true;
            for(const auto& j:queued)if(j->pts==pts&&j->segment==segment)return true;
            return false;
        };
        if(!pending())return Current(segment);
        const auto start=std::chrono::steady_clock::now();
        ++waits;
        const bool ok=cv.wait_for(lock,std::chrono::milliseconds(100),[&]{return stopping||!Current(segment)||!pending();});
        const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        waitSum+=elapsed;waitMax=(std::max)(waitMax,elapsed);
        if(!ok){++waitTimeout;Hdr6Log("Stage 7C ERROR mixer wait timeout\r\n");}
        return ok&&!stopping&&Current(segment);
    }
    void Stop(){
        {std::lock_guard<std::mutex> lock(mutex);stopping=true;}
        cv.notify_all();
        if(thread.joinable())thread.join();
        std::lock_guard<std::mutex> lock(mutex);
        if(submitted||waits){
            char b[320]{};StringCchPrintfA(b,_countof(b),"Stage 7C worker summary submitted=%u finished=%u cancelled=%u highWater=%u queueTimeout=%u mixerWaits=%u waitMeanMs=%.3f waitMaxMs=%.3f waitTimeout=%u\r\n",submitted,finished,skipped,highWater,queueTimeout,waits,waits?waitSum/waits:0.0,waitMax,waitTimeout);Hdr6Log(b);
        }
        for(auto& b:cache){b.pixels.reset();b.size=0;}
        stopping=false;firstSegment=-1;submitted=finished=skipped=queueTimeout=waits=waitTimeout=highWater=0;waitSum=waitMax=0;
    }
    ~Hdr7CWorker(){Stop();}
};
Hdr7CWorker hdr7cWorker;
}
static void SyncHdr6GInput(IMemInputPinC* self,IMediaSample* sample){
    if(!SyncHdr6GEnabled()||!sample||!g_pPinC_NewSegment)return;
    CComPtr<IPin> pin;if(FAILED(reinterpret_cast<IMemInputPin*>(self)->QueryInterface(IID_PPV_ARGS(&pin)))||(IPinC*)(IPin*)pin!=g_pPinC_NewSegment)return;
    if(SyncHdr6HGeneral()&&InterlockedCompareExchange(&g_hdr6hFlushing,0,0))return;
    LONG segment=InterlockedCompareExchange(&g_hdr6gSegment,0,0);
    Hdr6HFormat format;format.w=hdr6fW;format.h=hdr6fH;format.valid=true;
    if(SyncHdr6HGeneral()){
        Hdr6HUpdateFormat(pin,sample,segment);
        segment=InterlockedCompareExchange(&g_hdr6gSegment,0,0);
        format=hdr6hFormat;
        if(SyncHdr7CParallelEnabled())hdr7cExpected.store(format.valid);
        if(!format.valid||InterlockedCompareExchange(&g_hdr6hFlushing,0,0))return;
    }
    CComPtr<IMFGetService> service;CComPtr<IDirect3DSurface9> source;D3DSURFACE_DESC d{};REFERENCE_TIME pts=0,stop=0;
    if(FAILED(sample->QueryInterface(IID_PPV_ARGS(&service)))||FAILED(service->GetService(MR_BUFFER_SERVICE,IID_PPV_ARGS(&source)))||FAILED(source->GetDesc(&d))||FAILED(sample->GetTime(&pts,&stop))||d.Format!=static_cast<D3DFORMAT>(MAKEFOURCC('P','0','1','0'))||d.Width<format.w||d.Height<format.h||d.Width-format.w>128||d.Height-format.h>128||(d.Width&1)||(d.Height&1)){
        static LONG loggedSegment=-1;if(loggedSegment!=segment){loggedSegment=segment;Hdr6Log("Stage 6H unsupported native P010 surface or missing PTS; original mixer fallback\r\n");}return;
    }
    ComPtr<IDirect3DDevice9> device;if(FAILED(source->GetDevice(device.GetAddressOf())))return;
    auto state=std::atomic_load(&hdr6gState);
    if(!state||state->shader.width!=format.w||state->shader.height!=format.h||state->shader.chroma!=format.chroma||state->shader.sdr709!=format.sdr709||state->device9.Get()!=device.Get()){
        // Never reuse surfaces from another device or size. A consumer that already
        // took a snapshot retains the old allocation until its copy returns.
        state=std::make_shared<Hdr6GState>();state->shader.width=format.w;state->shader.height=format.h;state->shader.chroma=format.chroma;state->shader.sdr709=format.sdr709;
        if(!state->Init(source,stop-pts)){Hdr6Log("Stage 6H initialization failed; original mixer fallback\r\n");state->failed=true;state->device9=device;}
        else if(format.sdr709)Hdr6Log("Stage 6H4 SDR BT709 conversion initialized; RGB10 before FP16 presentation\r\n");
        std::atomic_store(&hdr6gState,state);
    }
    if(!SyncHdr7CParallelEnabled()||hdr7cWorker.firstSegment.load()!=segment){
        // First frame is synchronous: initialize color mode and metadata before EVR sees it.
        if(SyncHdr7CParallelEnabled())hdr7cWorker.firstSegment.store(segment);
        Hdr7CConvertFrame(state,source.p,d,pts,stop,segment);
        return;
    }
    // Capture the raw P010 planes before ReceiveOrg, never lock the same decoder
    // surface concurrently with EVR's mixer. Only the CPU snapshot crosses threads.
    try {
        auto job=std::make_shared<Hdr7CJob>();
        job->state=state;job->desc=d;job->pts=pts;job->stop=stop;job->segment=segment;
        const UINT rowBytes=format.w*2;
        const size_t lumaBytes=size_t(rowBytes)*format.h;
        job->pixelBytes=lumaBytes+lumaBytes/2;
        job->pixels=hdr7cWorker.TakeBuffer(job->pixelBytes);
        const auto begin=Hdr6FState::Now();
        D3DLOCKED_RECT lock{};
        const HRESULT lockHr=source->LockRect(&lock,nullptr,D3DLOCK_READONLY);
        if(FAILED(lockHr)){Hdr6FState::Result("7C capture LockRect",lockHr);return;}
        const bool valid=lock.pBits&&lock.Pitch>=static_cast<INT>(d.Width*2)&&!(lock.Pitch&1);
        if(valid){
            const BYTE* in=static_cast<const BYTE*>(lock.pBits);
            const size_t pitch=static_cast<size_t>(lock.Pitch);
            for(UINT y=0;y<format.h;++y)std::memcpy(job->pixels.get()+size_t(y)*rowBytes,in+size_t(y)*pitch,rowBytes);
            const BYTE* uv=in+size_t(d.Height)*pitch;
            for(UINT y=0;y<format.h/2;++y)std::memcpy(job->pixels.get()+lumaBytes+size_t(y)*rowBytes,uv+size_t(y)*pitch,rowBytes);
        }
        const HRESULT unlockHr=source->UnlockRect();
        if(!valid||FAILED(unlockHr)){Hdr6FState::Result("7C capture UnlockRect/layout",FAILED(unlockHr)?unlockHr:E_INVALIDARG);return;}
        job->captureMs=state->shader.Ms(begin);
        // If enqueue fails, the mixer rejects an uncorrected sample instead of showing incorrect colors.
        if(!hdr7cWorker.Submit(job))Hdr6Log("Stage 7C input not queued; corrected sample required\r\n");
    } catch(...) {Hdr6Log("Stage 7C ERROR capture allocation or enqueue exception\r\n");}
}
bool SyncHdr6GReplace(IDirect3DSurface9* dest,REFERENCE_TIME pts){
    if(!SyncHdr6GEnabled()||!dest)return false;
    if(SyncHdr6HGeneral()&&InterlockedCompareExchange(&g_hdr6hFlushing,0,0))return false;
    const LONG requestedSegment=InterlockedCompareExchange(&g_hdr6gSegment,0,0);
    if(SyncHdr7CParallelEnabled()&&!hdr7cWorker.Wait(pts,requestedSegment))return false;
    const bool pq=SyncHdr6HShouldPresentPQ();
    const bool sdr=SyncHdr6HGeneral()&&SyncHdr6HShouldPresentSDR()&&Hdr6H4SDR709Enabled();
    if(SyncHdr6HGeneral()&&!pq&&!sdr)return false;
    auto state=std::atomic_load(&hdr6gState);
    if(!state){static LONG logged=-1;const LONG seg=InterlockedCompareExchange(&g_hdr6gSegment,0,0);if(logged!=seg){logged=seg;Hdr6Log("Stage 6H mixer before converter initialization; fallback\r\n");}return false;}
    auto& st=*state;
    if(SyncHdr6HGeneral()&&(st.shader.sdr709?(!sdr||pq):!pq))return false;
    if(!InterlockedCompareExchange(&st.initialized,0,0)){Hdr6Log("Stage 6G mixer before initialization; original mixer fallback\r\n");return false;}
    D3DSURFACE_DESC d{};ComPtr<IDirect3DDevice9> device;
    if(FAILED(dest->GetDesc(&d))||d.Width!=st.shader.width||d.Height!=st.shader.height||d.Format!=D3DFMT_A2R10G10B10||FAILED(dest->GetDevice(device.GetAddressOf()))||device.Get()!=st.device9.Get()){if(++st.destinationMismatch<=8||st.destinationMismatch%240==0)Hdr6Log("Stage 6G mixer destination/device mismatch; original mixer fallback\r\n");return false;}
    const LONG segment=InterlockedCompareExchange(&g_hdr6gSegment,0,0);
    if(SyncHdr7CParallelEnabled()&&segment!=requestedSegment)return false;
    AcquireSRWLockExclusive(&st.queue);Hdr6GSlot* slot=nullptr;
    for(auto& s:st.slots){
        if(s.use==Hdr6GUse::GpuPending){
            if(s.segment!=segment||s.pts<pts){s.use=Hdr6GUse::GpuDiscard;++st.stale;continue;}
            if(s.pts==pts&&!slot){
                if(TryAcquireSRWLockExclusive(&st.contextLock)){
                    st.PollWrite(s);ReleaseSRWLockExclusive(&st.contextLock);
                }else ++st.busy;
                if(s.use==Hdr6GUse::GpuPending){s.use=Hdr6GUse::GpuDiscard;++st.late;}
            }
        }
        if(s.use!=Hdr6GUse::Ready)continue;
        if(s.segment!=segment||s.pts<pts){s.use=Hdr6GUse::Free;++st.stale;continue;}
        if(!slot&&s.pts==pts){slot=&s;s.use=Hdr6GUse::Reading;}
    }
    if(!slot)++st.misses;
    const UINT missed=st.misses,stale=st.stale,late=st.late,busy=st.busy,errors=st.queryErrors;
    ReleaseSRWLockExclusive(&st.queue);
    if(!slot){char b[256]{};StringCchPrintfA(b,_countof(b),"Stage 6G4 MISS PTS=%lld segment=%ld misses=%u stale=%u gpuLate=%u contextBusy=%u queryErrors=%u; original mixer fallback\r\n",pts,segment,missed,stale,late,busy,errors);Hdr6Log(b);return false;}
    // Ready means the corresponding D3D11 or D3D9 producer event completed.
    // D3D9 orders the copy before Paint, and its read fence gates reuse.
    if(segment!=InterlockedCompareExchange(&g_hdr6gSegment,0,0)||InterlockedCompareExchange(&g_hdr6hFlushing,0,0)){
        st.Finish(*slot,Hdr6GUse::Free,pts,segment);return false;
    }
    IDirect3DSurface9* rgb=slot->gpuProduced?slot->gpuTarget9.Get():slot->surface9.Get();
    HRESULT hr=rgb?device->StretchRect(rgb,nullptr,dest,nullptr,D3DTEXF_NONE):E_POINTER;
    if(FAILED(hr)){st.Finish(*slot,Hdr6GUse::Dead,pts,segment);Hdr6FState::Result("6G mixer StretchRect",hr);return false;}
    const HRESULT fence=slot->fence9->Issue(D3DISSUE_END);
    st.Finish(*slot,SUCCEEDED(fence)?Hdr6GUse::Pending:Hdr6GUse::Dead,pts,segment);
    if(FAILED(fence))Hdr6FState::Result("6G D3D9 fence Issue",fence);
    ++st.matched;
    if(st.shader.sdr709&&st.matched==1)Hdr6Log("Stage 6H4 SDR BT709 first corrected mixer frame; exact PTS match\r\n");
    if(st.matched<=8||st.matched%(SyncHdr6HGeneral()?240u:30u)==0){char b[300]{};StringCchPrintfA(b,_countof(b),"Stage 6G MATCH=%u PTS=%lld segment=%ld misses=%u stale=%u gpuLate=%u contextBusy=%u queryErrors=%u; corrected RGB10 copied into mixer surface\r\n",st.matched,pts,segment,missed,stale,late,busy,errors);Hdr6Log(b);}
    return true;
}

static HRESULT STDMETHODCALLTYPE ReceiveMine(IMemInputPinC* This, IMediaSample* pSample)
{
    if(SyncHdr6HGeneral()){
        SyncHdr6GInput(This,pSample);
        if(SyncHdr6HShouldPresentPQ())SyncHdr6ACapture(This,pSample);
    }else{
        SyncHdr6ACapture(This,pSample);
        SyncHdr6GInput(This,pSample);
    }
    SyncHdr6FBenchmark(This, pSample);
    SyncHdr6DNativeProbe(This, pSample);
    SyncHdr4GInputProbe(This, pSample);
    REFERENCE_TIME rtStart, rtStop;
    if (pSample && SUCCEEDED(pSample->GetTime(&rtStart, &rtStop))) {
        g_tSampleStart = rtStart;
    }
    return ReceiveOrg(This, pSample);
}

bool HookReceiveConnection(IBaseFilter* pBF)
{
    if (!pBF || g_pPinCVtbl_ReceiveConnection) {
        return false;
    }

    if (CComPtr<IPin> pPin = GetFirstPin(pBF)) {
        IPinC* pPinC = (IPinC*)(IPin*)pPin;

        DWORD flOldProtect = 0;
        if (VirtualProtect(pPinC->lpVtbl, sizeof(IPinCVtbl), PAGE_EXECUTE_WRITECOPY, &flOldProtect)) {
            if (ReceiveConnectionOrg == nullptr) {
                ReceiveConnectionOrg = pPinC->lpVtbl->ReceiveConnection;
            }
            pPinC->lpVtbl->ReceiveConnection = ReceiveConnectionMine;
            FlushInstructionCache(GetCurrentProcess(), pPinC->lpVtbl, sizeof(IPinCVtbl));
            VirtualProtect(pPinC->lpVtbl, sizeof(IPinCVtbl), flOldProtect, &flOldProtect);
            g_pPinCVtbl_ReceiveConnection = pPinC->lpVtbl;
            return true;
        } else {
            TRACE(_T("HookWorkAroundVideoDriversBug: Could not hook the VTable"));
            ASSERT(FALSE);
        }
    }
    return false;
}

void UnhookReceiveConnection()
{
    // Unhook previous VTable
    if (g_pPinCVtbl_ReceiveConnection) {
        DWORD flOldProtect = 0;
        if (VirtualProtect(g_pPinCVtbl_ReceiveConnection, sizeof(IPinCVtbl), PAGE_EXECUTE_WRITECOPY, &flOldProtect)) {
            if (g_pPinCVtbl_ReceiveConnection->ReceiveConnection == ReceiveConnectionMine) {
                g_pPinCVtbl_ReceiveConnection->ReceiveConnection = ReceiveConnectionOrg;
            }
            ReceiveConnectionOrg = nullptr;
            FlushInstructionCache(GetCurrentProcess(), g_pPinCVtbl_ReceiveConnection, sizeof(IPinCVtbl));
            VirtualProtect(g_pPinCVtbl_ReceiveConnection, sizeof(IPinCVtbl), flOldProtect, &flOldProtect);
            g_pPinCVtbl_ReceiveConnection = nullptr;
        } else {
            TRACE(_T("UnhookReceiveConnection: Could not unhook previous VTable"));
            ASSERT(FALSE);
        }
    }
}

void UnhookNewSegment()
{
    // Unhook previous VTables
    if (g_pPinCVtbl_NewSegment) {
        DWORD flOldProtect = 0;
        if (VirtualProtect(g_pPinCVtbl_NewSegment, sizeof(IPinCVtbl), PAGE_EXECUTE_WRITECOPY, &flOldProtect)) {
            if (g_pPinCVtbl_NewSegment->NewSegment == NewSegmentMine) {
                g_pPinCVtbl_NewSegment->NewSegment = NewSegmentOrg;
            }
            if(g_pPinCVtbl_NewSegment->BeginFlush==BeginFlushMine)g_pPinCVtbl_NewSegment->BeginFlush=BeginFlushOrg;
            if(g_pPinCVtbl_NewSegment->EndFlush==EndFlushMine)g_pPinCVtbl_NewSegment->EndFlush=EndFlushOrg;
            BeginFlushOrg=nullptr;EndFlushOrg=nullptr;
            FlushInstructionCache(GetCurrentProcess(), g_pPinCVtbl_NewSegment, sizeof(IPinCVtbl));
            VirtualProtect(g_pPinCVtbl_NewSegment, sizeof(IPinCVtbl), flOldProtect, &flOldProtect);
            g_pPinCVtbl_NewSegment = nullptr;
            g_pPinC_NewSegment = nullptr;
            NewSegmentOrg = nullptr;
        } else {
            TRACE(_T("UnhookNewSegment: Could not unhook g_pPinCVtbl VTable"));
            ASSERT(FALSE);
        }
    }
}

void UnhookReceive()
{
    if(SyncHdr7CParallelEnabled()){
        InterlockedExchange(&g_hdr6hFlushing,1);InterlockedIncrement(&g_hdr6gSegment);
        hdr7cWorker.Stop();hdr7cExpected.store(false);
    }
    auto state=std::atomic_load(&hdr6gState);
    if(state){
        AcquireSRWLockExclusive(&state->producer);
        AcquireSRWLockExclusive(&state->queue);
        char line[300]{};StringCchPrintfA(line,_countof(line),"Stage 6H graph closed: produced=%u matched=%u misses=%u poolFull=%u stale=%u gpuLate=%u contextBusy=%u queryErrors=%u destinationMismatch=%u\r\n",state->produced,state->matched,state->misses,state->full,state->stale,state->late,state->busy,state->queryErrors,state->destinationMismatch);Hdr6Log(line);
        if(Hdr6H5Gpu9::Enabled()){char gpuLine[220]{};StringCchPrintfA(gpuLine,_countof(gpuLine),"Stage 6H5 final GPU9=%u CPU=%u gpuBlitAndFenceMeanMs=%.3f\r\n",state->gpuFrames,state->cpuFrames,state->gpuFrames?state->gpuSubmitSum/state->gpuFrames:0.0);Hdr6Log(gpuLine);}
        ReleaseSRWLockExclusive(&state->queue);ReleaseSRWLockExclusive(&state->producer);
    }
    std::atomic_store(&hdr6gState,std::shared_ptr<Hdr6GState>{});
    InterlockedExchange(&g_hdr6hPQ,0);
    InterlockedExchange(&g_hdr6hSDR,0);
    InterlockedExchange(&g_hdr6hFlushing,0);
    InterlockedIncrement(&g_hdr6gSegment);
    hdr6hFormatSegment=-1;hdr6hTypeAttempts=0;hdr6hFormat=Hdr6HFormat{};
    // Unhook previous VTables
    if (g_pMemInputPinCVtbl) {
        DWORD flOldProtect = 0;
        if (VirtualProtect(g_pMemInputPinCVtbl, sizeof(IMemInputPinCVtbl), PAGE_EXECUTE_WRITECOPY, &flOldProtect)) {
            if (g_pMemInputPinCVtbl->Receive == ReceiveMine) {
                g_pMemInputPinCVtbl->Receive = ReceiveOrg;
            }
            FlushInstructionCache(GetCurrentProcess(), g_pMemInputPinCVtbl, sizeof(IMemInputPinCVtbl));
            VirtualProtect(g_pMemInputPinCVtbl, sizeof(IMemInputPinCVtbl), flOldProtect, &flOldProtect);
            g_pMemInputPinCVtbl = nullptr;
            ReceiveOrg = nullptr;
        } else {
            TRACE(_T("UnhookReceive: Could not unhook g_pMemInputPinCVtbl VTable"));
            ASSERT(FALSE);
        }
    }
}

bool HookNewSegment(IPinC* pPinC)
{
    if (!pPinC || g_pPinCVtbl_NewSegment) {
        return false;
    }

    DWORD flOldProtect = 0;
    if (VirtualProtect(pPinC->lpVtbl, sizeof(IPinCVtbl), PAGE_EXECUTE_WRITECOPY, &flOldProtect)) {
        g_tSegmentStart = 0;
        g_dRate = 1.0;
        if (NewSegmentOrg == nullptr) {
            NewSegmentOrg = pPinC->lpVtbl->NewSegment;
        }
        pPinC->lpVtbl->NewSegment = NewSegmentMine; // Function sets global variable(s)
        if(SyncHdr6HGeneral()){
            BeginFlushOrg=pPinC->lpVtbl->BeginFlush;
            pPinC->lpVtbl->BeginFlush=BeginFlushMine;
            EndFlushOrg=pPinC->lpVtbl->EndFlush;
            pPinC->lpVtbl->EndFlush=EndFlushMine;
        }
        FlushInstructionCache(GetCurrentProcess(), pPinC->lpVtbl, sizeof(IPinCVtbl));
        VirtualProtect(pPinC->lpVtbl, sizeof(IPinCVtbl), flOldProtect, &flOldProtect);
        g_pPinCVtbl_NewSegment = pPinC->lpVtbl;
        g_pPinC_NewSegment = pPinC;
        return true;
    } else {
        TRACE(_T("HookNewSegment: Could not unhook VTable"));
        ASSERT(FALSE);
    }

    return false;
}

bool HookReceive(IMemInputPinC* pMemInputPinC)
{
    if (!pMemInputPinC || g_pMemInputPinCVtbl) {
        return false;
    }

    DWORD flOldProtect = 0;
    if (VirtualProtect(pMemInputPinC->lpVtbl, sizeof(IMemInputPinCVtbl), PAGE_EXECUTE_WRITECOPY, &flOldProtect)) {
        g_tSampleStart = 0;
        if (ReceiveOrg == nullptr) {
            ReceiveOrg = pMemInputPinC->lpVtbl->Receive;
        }
        pMemInputPinC->lpVtbl->Receive = ReceiveMine; // Function sets global variable(s)
        FlushInstructionCache(GetCurrentProcess(), pMemInputPinC->lpVtbl, sizeof(IMemInputPinCVtbl));
        VirtualProtect(pMemInputPinC->lpVtbl, sizeof(IMemInputPinCVtbl), flOldProtect, &flOldProtect);
        g_pMemInputPinCVtbl = pMemInputPinC->lpVtbl;
        return true;
    } else {
        TRACE(_T("HookReceive: Could not unhook VTable"));
        ASSERT(FALSE);
    }

    return false;
}
