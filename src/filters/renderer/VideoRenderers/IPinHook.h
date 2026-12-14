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

#pragma once

interface IPinC;

typedef struct IPinCVtbl {
    BEGIN_INTERFACE
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(IPinC* This, /* [in] */ REFIID riid, /* [iid_is][out] */ void** ppvObject);
    ULONG(STDMETHODCALLTYPE* AddRef)(IPinC* This);
    ULONG(STDMETHODCALLTYPE* Release)(IPinC* This);
    HRESULT(STDMETHODCALLTYPE* Connect)(IPinC* This, /* [in] */ IPinC* pReceivePin, /* [in] */ const AM_MEDIA_TYPE* pmt);
    HRESULT(STDMETHODCALLTYPE* ReceiveConnection)(IPinC* This, /* [in] */ IPinC* pConnector, /* [in] */ const AM_MEDIA_TYPE* pmt);
    HRESULT(STDMETHODCALLTYPE* Disconnect)(IPinC* This);
    HRESULT(STDMETHODCALLTYPE* ConnectedTo)(IPinC* This, /* [out] */ IPinC** pPin);
    HRESULT(STDMETHODCALLTYPE* ConnectionMediaType)(IPinC* This, /* [out] */ AM_MEDIA_TYPE* pmt);
    HRESULT(STDMETHODCALLTYPE* QueryPinInfo)(IPinC* This, /* [out] */ PIN_INFO* pInfo);
    HRESULT(STDMETHODCALLTYPE* QueryDirection)(IPinC* This, /* [out] */ PIN_DIRECTION* pPinDir);
    HRESULT(STDMETHODCALLTYPE* QueryId)(IPinC* This, /* [out] */ LPWSTR* Id);
    HRESULT(STDMETHODCALLTYPE* QueryAccept)(IPinC* This, /* [in] */ const AM_MEDIA_TYPE* pmt);
    HRESULT(STDMETHODCALLTYPE* EnumMediaTypes)(IPinC* This, /* [out] */ IEnumMediaTypes** ppEnum);
    HRESULT(STDMETHODCALLTYPE* QueryInternalConnections)(IPinC* This, /* [out] */ IPinC** apPin, /* [out][in] */ ULONG* nPin);
    HRESULT(STDMETHODCALLTYPE* EndOfStream)(IPinC* This);
    HRESULT(STDMETHODCALLTYPE* BeginFlush)(IPinC* This);
    HRESULT(STDMETHODCALLTYPE* EndFlush)(IPinC* This);
    HRESULT(STDMETHODCALLTYPE* NewSegment)(IPinC* This, /* [in] */ REFERENCE_TIME tStart, /* [in] */ REFERENCE_TIME tStop, /* [in] */ double dRate);
    END_INTERFACE
} IPinCVtbl;

interface IPinC
{
    CONST_VTBL struct IPinCVtbl* lpVtbl;
};

interface IMemInputPinC;

typedef struct IMemInputPinCVtbl {
    BEGIN_INTERFACE
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(IPinC* This, /* [in] */ REFIID riid, /* [iid_is][out] */ void** ppvObject);
    ULONG(STDMETHODCALLTYPE* AddRef)(IPinC* This);
    ULONG(STDMETHODCALLTYPE* Release)(IPinC* This);
    HRESULT(STDMETHODCALLTYPE* GetAllocator)(IMemInputPinC* This, IMemAllocator** ppAllocator);
    HRESULT(STDMETHODCALLTYPE* NotifyAllocator)(IMemInputPinC* This, IMemAllocator* pAllocator, BOOL bReadOnly);
    HRESULT(STDMETHODCALLTYPE* GetAllocatorRequirements)(IMemInputPinC* This, ALLOCATOR_PROPERTIES* pProps);
    HRESULT(STDMETHODCALLTYPE* Receive)(IMemInputPinC* This, IMediaSample* pSample);
    HRESULT(STDMETHODCALLTYPE* ReceiveMultiple)(IMemInputPinC* This, IMediaSample** pSamples, long nSamples, long* nSamplesProcessed);
    HRESULT(STDMETHODCALLTYPE* ReceiveCanBlock)(IMemInputPinC* This);
    END_INTERFACE
} IMemInputPinCVtbl;

interface IMemInputPinC
{
    CONST_VTBL struct IMemInputPinCVtbl* lpVtbl;
};

extern bool HookNewSegment(IPinC* pPinC);
extern bool HookReceive(IMemInputPinC* pMemInputPin);
extern void UnhookNewSegment();
extern void UnhookReceive();
extern REFERENCE_TIME g_tSegmentStart, g_tSampleStart, g_rtTimePerFrame;

extern bool HookReceiveConnection(IBaseFilter* pBF);
extern void UnhookReceiveConnection();

// Stage 6A static HDR10 snapshot, one test stream per process.
struct DXGI_HDR_METADATA_HDR10;
extern bool SyncHdr6AEnabled();
extern void SyncHdr6AReset();
extern bool SyncHdr6AGetMetadata(DXGI_HDR_METADATA_HDR10& out);

// Stage 6G opt-in reference-only replacement.
struct IDirect3DSurface9;
extern bool SyncHdr6GEnabled();
extern bool SyncHdr7CParallelEnabled();
extern bool SyncHdr7CRequiresCorrection();
extern bool SyncHdr6GReplace(IDirect3DSurface9* dest, REFERENCE_TIME pts);

// Stage 6H stream gate and metadata generation.
extern bool SyncHdr6HGeneral();
extern bool SyncHdr6HShouldPresentPQ();
extern bool SyncHdr6HShouldPresentSDR();
extern LONG SyncHdr6AMetadataRevision();

// Native receiver shares the validated 6H media-type gate and metadata path.
extern void SyncHdr7BCaptureMetadata(IMediaSample* sample);
extern void SyncHdr7BSetOutputMode(bool pq, bool sdr);
extern bool SyncHdr7BParseType(const AM_MEDIA_TYPE& mt, UINT& w, UINT& h, UINT& chroma, bool& sdr);
